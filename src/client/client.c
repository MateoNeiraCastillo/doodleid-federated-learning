#include "dataset.h"
#include "network.h"
#include "protocol.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CATEGORIES_PER_LAPTOP 2
#define TRAIN_PER_CATEGORY 1000
#define TEST_PER_CATEGORY 200
#define TEST_PER_PERSON 3
#define MAX_DOODLES 1000
#define QUICKDRAW_LOCAL_EPOCHS 1
#define DOODLE_LOCAL_EPOCHS 5
#define LEARNING_RATE 0.01f
#define DOODLES_PATH "data/doodles.bin"
#define PEOPLE_PATH "data/people.txt"

static const char *CategoryNames[] = {
    "star", "house", "umbrella", "lightning",
    "fish", "eyeglasses", "mushroom", "envelope"
};

#define CATEGORY_COUNT (int)(sizeof(CategoryNames) / sizeof(CategoryNames[0]))

static int fileExists(const char *Path)
{
    FILE *File = fopen(Path, "rb");
    if (File == NULL) {
        return 0;
    }
    fclose(File);
    return 1;
}

static int readPeople(const char *Path, Person *People, int MaxCount)
{
    FILE *File = fopen(Path, "r");
    if (File == NULL) {
        return -1;
    }

    int Count = 0;
    int Label;
    char Name[PERSON_NAME_SIZE];

    while (Count < MaxCount && fscanf(File, "%d %31[^\n]", &Label, Name) == 2) {
        if (Label < 0) {
            fclose(File);
            return -1;
        }

        People[Count].Label = (uint32_t)Label;
        memset(People[Count].Name, 0, PERSON_NAME_SIZE);
        strncpy(People[Count].Name, Name, PERSON_NAME_SIZE - 1);
        Count++;
    }

    fclose(File);
    return Count;
}

static int connectToServer(const char *Ip, const char *PortText)
{
    char *End;
    long Port = strtol(PortText, &End, 10);
    if (*PortText == '\0' || *End != '\0' || Port <= 0 || Port > 65535) {
        return -1;
    }

    struct sockaddr_in Address;
    memset(&Address, 0, sizeof(Address));
    Address.sin_family = AF_INET;
    Address.sin_port = htons((uint16_t)Port);

    if (inet_pton(AF_INET, Ip, &Address.sin_addr) != 1) {
        return -1;
    }

    int Socket = socket(AF_INET, SOCK_STREAM, 0);
    if (Socket < 0) {
        return -1;
    }

    if (connect(Socket, (struct sockaddr *)&Address, sizeof(Address)) != 0) {
        close(Socket);
        return -1;
    }

    return Socket;
}

static int joinServer(int Socket, const Person *People, int PeopleInFile,
                      uint32_t *ClientId, uint32_t *PeopleCount)
{
    if (sendJoin(Socket, People, (uint32_t)PeopleInFile) != 0) {
        return -1;
    }

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t PayloadSize;

    if (receiveMessage(Socket, &Type, &Payload, &PayloadSize) != 0) {
        return -1;
    }

    int Result = -1;
    if (Type == MESSAGE_WELCOME) {
        Result = parseWelcome(Payload, PayloadSize, ClientId, PeopleCount);
    }

    free(Payload);
    return Result;
}

static int loadQuickDrawData(uint32_t ClientId, uint32_t PeopleCount, Dataset *Train, Dataset *Test)
{
    int FirstCategory = ((int)ClientId - 1) * CATEGORIES_PER_LAPTOP;
    char Path[256];

    if (ClientId == 0 || FirstCategory + CATEGORIES_PER_LAPTOP > CATEGORY_COUNT
        || FirstCategory + CATEGORIES_PER_LAPTOP > (int)PeopleCount) {
        fprintf(stderr, "No categories available for laptop %u\n", ClientId);
        return -1;
    }

    for (int i = 0; i < CATEGORIES_PER_LAPTOP; i++) {
        int Label = FirstCategory + i;
        snprintf(Path, sizeof(Path), "data/quickdraw/%s.npy", CategoryNames[Label]);

        if (loadQuickDraw(Train, Path, Label, 0, TRAIN_PER_CATEGORY) != 0
            || loadQuickDraw(Test, Path, Label, TRAIN_PER_CATEGORY, TEST_PER_CATEGORY) != 0) {
            fprintf(stderr, "Could not load %s\n", Path);
            return -1;
        }

        printf("Training on Quick, Draw! %s\n", CategoryNames[Label]);
    }

    return 0;
}

static int copySample(const Dataset *Source, int Index, Dataset *Target)
{
    if (Target->Count >= Target->Capacity) {
        return -1;
    }

    memcpy(Target->Images + (size_t)Target->Count * IMAGE_SIZE,
           Source->Images + (size_t)Index * IMAGE_SIZE,
           sizeof(float) * IMAGE_SIZE);
    Target->Labels[Target->Count] = Source->Labels[Index];
    Target->Count++;
    return 0;
}

static int loadDoodleData(uint32_t PeopleCount, Dataset *Train, Dataset *Test)
{
    Dataset *All = createDataset(IMAGE_SIZE, MAX_DOODLES);
    int *Total = calloc(PeopleCount, sizeof(int));
    int *Seen = calloc(PeopleCount, sizeof(int));
    int Status = -1;

    if (All == NULL || Total == NULL || Seen == NULL) {
        fprintf(stderr, "Out of memory\n");
        goto Cleanup;
    }

    if (loadDoodles(All, DOODLES_PATH) != 0) {
        fprintf(stderr, "Could not read %s\n", DOODLES_PATH);
        goto Cleanup;
    }

    for (int i = 0; i < All->Count; i++) {
        if (All->Labels[i] >= (int)PeopleCount) {
            fprintf(stderr, "Doodle for unknown person %d\n", All->Labels[i]);
            goto Cleanup;
        }
        Total[All->Labels[i]]++;
    }

    for (int i = 0; i < All->Count; i++) {
        int Label = All->Labels[i];
        Seen[Label]++;
        Dataset *Target = Seen[Label] > Total[Label] - TEST_PER_PERSON ? Test : Train;

        if (copySample(All, i, Target) != 0) {
            fprintf(stderr, "Too many doodles\n");
            goto Cleanup;
        }
    }

    if (Train->Count == 0) {
        fprintf(stderr, "Not enough doodles to train\n");
        goto Cleanup;
    }

    printf("Using %d doodles to train and %d to test\n", Train->Count, Test->Count);
    Status = 0;

Cleanup:
    free(Seen);
    free(Total);
    freeDataset(All);
    return Status;
}

static void shuffle(int *Order, int Count)
{
    for (int i = Count - 1; i > 0; i--) {
        int Other = rand() % (i + 1);
        int Temporary = Order[i];
        Order[i] = Order[Other];
        Order[Other] = Temporary;
    }
}

static int argmax(const float *Values, int Count)
{
    int Best = 0;
    for (int i = 1; i < Count; i++) {
        if (Values[i] > Values[Best]) {
            Best = i;
        }
    }
    return Best;
}

static float evaluate(Network *Net, const Dataset *Data, float *Probabilities)
{
    if (Data->Count == 0) {
        return 0.0f;
    }

    int Correct = 0;

    for (int i = 0; i < Data->Count; i++) {
        predict(Net, Data->Images + (size_t)i * IMAGE_SIZE, Probabilities);
        if (argmax(Probabilities, Net->OutputSize) == Data->Labels[i]) {
            Correct++;
        }
    }

    return (float)Correct / (float)Data->Count;
}

static void trainLocally(Network *Net, const Dataset *Data, int *Order, int Epochs)
{
    for (int i = 0; i < Data->Count; i++) {
        Order[i] = i;
    }

    for (int Epoch = 0; Epoch < Epochs; Epoch++) {
        shuffle(Order, Data->Count);

        for (int i = 0; i < Data->Count; i++) {
            int Index = Order[i];
            trainStep(Net, Data->Images + (size_t)Index * IMAGE_SIZE,
                      Data->Labels[Index], LEARNING_RATE);
        }
    }
}

int main(int ArgumentCount, char **Arguments)
{
    if (ArgumentCount != 3) {
        fprintf(stderr, "Usage: %s <server-ip> <port>\n", Arguments[0]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    srand((unsigned)time(NULL));

    int UseDoodles = fileExists(DOODLES_PATH);
    Person People[MAX_PEOPLE_PER_LAPTOP];
    int PeopleInFile = 0;

    if (UseDoodles) {
        PeopleInFile = readPeople(PEOPLE_PATH, People, MAX_PEOPLE_PER_LAPTOP);
        if (PeopleInFile <= 0) {
            fprintf(stderr, "Found %s but no names in %s\n", DOODLES_PATH, PEOPLE_PATH);
            return 1;
        }
    }

    int Socket = connectToServer(Arguments[1], Arguments[2]);
    if (Socket < 0) {
        fprintf(stderr, "Could not connect to %s:%s\n", Arguments[1], Arguments[2]);
        return 1;
    }

    uint32_t ClientId = 0;
    uint32_t PeopleCount = 0;
    Network *Net = NULL;
    Dataset *Train = NULL;
    Dataset *Test = NULL;
    int *Order = NULL;
    float *Probabilities = NULL;
    int Status = 1;

    if (joinServer(Socket, People, PeopleInFile, &ClientId, &PeopleCount) != 0) {
        fprintf(stderr, "The server did not welcome us\n");
        goto Cleanup;
    }

    printf("Joined as laptop %u (%u people in total)\n", ClientId, PeopleCount);

    int TrainCapacity = CATEGORIES_PER_LAPTOP * TRAIN_PER_CATEGORY;
    Net = createNetwork(IMAGE_SIZE, HIDDEN_SIZE, (int)PeopleCount);
    Train = createDataset(IMAGE_SIZE, TrainCapacity);
    Test = createDataset(IMAGE_SIZE, MAX_DOODLES);
    Order = malloc(sizeof(int) * (size_t)TrainCapacity);
    Probabilities = malloc(sizeof(float) * PeopleCount);

    if (Net == NULL || Train == NULL || Test == NULL || Order == NULL || Probabilities == NULL) {
        fprintf(stderr, "Out of memory\n");
        goto Cleanup;
    }

    int Loaded = UseDoodles
               ? loadDoodleData(PeopleCount, Train, Test)
               : loadQuickDrawData(ClientId, PeopleCount, Train, Test);
    if (Loaded != 0) {
        goto Cleanup;
    }

    int Epochs = UseDoodles ? DOODLE_LOCAL_EPOCHS : QUICKDRAW_LOCAL_EPOCHS;

    for (;;) {
        MessageType Type;
        uint8_t *Payload = NULL;
        uint32_t PayloadSize;

        if (receiveMessage(Socket, &Type, &Payload, &PayloadSize) != 0) {
            fprintf(stderr, "Lost connection to the server\n");
            break;
        }

        if (Type == MESSAGE_SHUTDOWN) {
            free(Payload);
            printf("Training finished\n");
            Status = 0;
            break;
        }

        uint32_t Round;
        int IsValid = Type == MESSAGE_MODEL
                   && parseModel(Payload, PayloadSize, &Round,
                                 Net->Params, (uint32_t)Net->ParamCount) == 0;
        free(Payload);

        if (!IsValid) {
            fprintf(stderr, "Unexpected message from the server\n");
            break;
        }

        float Accuracy = evaluate(Net, Test, Probabilities);
        trainLocally(Net, Train, Order, Epochs);

        if (sendUpdate(Socket, (uint32_t)Train->Count, Accuracy,
                       Net->Params, (uint32_t)Net->ParamCount) != 0) {
            fprintf(stderr, "Could not send the update\n");
            break;
        }

        printf("Round %u: shared model accuracy on my test doodles %.1f%%\n",
               Round, 100.0f * Accuracy);
    }

Cleanup:
    free(Probabilities);
    free(Order);
    freeDataset(Train);
    freeDataset(Test);
    freeNetwork(Net);
    close(Socket);
    return Status;
}
