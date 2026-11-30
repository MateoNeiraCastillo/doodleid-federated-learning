#include "network.h"
#include "protocol.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define RECEIVE_TIMEOUT_SECONDS 30
#define MODEL_PATH "data/model.bin"
#define NAMES_PATH "data/names.txt"

typedef struct Server Server;

typedef struct {
    Server *Owner;
    int Id;
    int Socket;
    int IsActive;
    int HasUpdate;
    uint32_t SampleCount;
    float Accuracy;
    float *Params;
    pthread_t Thread;
} Client;

struct Server {
    pthread_mutex_t Lock;
    pthread_cond_t RoundStarted;
    pthread_cond_t UpdateReceived;
    Network *Model;
    Client *Clients;
    int ClientCount;
    int PeopleCount;
    char (*Names)[PERSON_NAME_SIZE];
    int *ClaimedBy;
    int Round;
    int RoundCount;
    int IsFinished;
};

static int parsePositive(const char *Text, int *Value)
{
    char *End;
    long Result = strtol(Text, &End, 10);

    if (*Text == '\0' || *End != '\0' || Result <= 0 || Result > 65535) {
        return -1;
    }

    *Value = (int)Result;
    return 0;
}

static int exchangeRound(Client *Self, int Round)
{
    Network *Model = Self->Owner->Model;
    uint32_t ParamCount = (uint32_t)Model->ParamCount;

    if (sendModel(Self->Socket, (uint32_t)Round, Model->Params, ParamCount) != 0) {
        return -1;
    }

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t PayloadSize;

    if (receiveMessage(Self->Socket, &Type, &Payload, &PayloadSize) != 0) {
        return -1;
    }

    int Result = -1;
    if (Type == MESSAGE_UPDATE) {
        Result = parseUpdate(Payload, PayloadSize, &Self->SampleCount,
                             &Self->Accuracy, Self->Params, ParamCount);
    }

    free(Payload);
    return Result;
}

static void *clientThread(void *Argument)
{
    Client *Self = Argument;
    Server *Owner = Self->Owner;
    int LastRound = 0;

    for (;;) {
        pthread_mutex_lock(&Owner->Lock);
        while (!Owner->IsFinished && Owner->Round == LastRound) {
            pthread_cond_wait(&Owner->RoundStarted, &Owner->Lock);
        }

        if (Owner->IsFinished) {
            pthread_mutex_unlock(&Owner->Lock);
            break;
        }

        LastRound = Owner->Round;
        pthread_mutex_unlock(&Owner->Lock);

        int Result = exchangeRound(Self, LastRound);

        pthread_mutex_lock(&Owner->Lock);
        if (Result == 0) {
            Self->HasUpdate = 1;
        } else {
            Self->IsActive = 0;
            printf("Laptop %d disconnected\n", Self->Id);
        }
        pthread_cond_signal(&Owner->UpdateReceived);
        pthread_mutex_unlock(&Owner->Lock);

        if (Result != 0) {
            break;
        }
    }

    if (Self->IsActive) {
        sendMessage(Self->Socket, MESSAGE_SHUTDOWN, NULL, 0);
    }

    close(Self->Socket);
    return NULL;
}

static int countActive(const Server *Owner)
{
    int Count = 0;
    for (int i = 0; i < Owner->ClientCount; i++) {
        Count += Owner->Clients[i].IsActive;
    }
    return Count;
}

static int allActiveReported(const Server *Owner)
{
    for (int i = 0; i < Owner->ClientCount; i++) {
        const Client *Current = &Owner->Clients[i];
        if (Current->IsActive && !Current->HasUpdate) {
            return 0;
        }
    }
    return 1;
}

static float averageUpdates(Server *Owner)
{
    Network *Model = Owner->Model;
    double TotalSamples = 0.0;

    for (int i = 0; i < Owner->ClientCount; i++) {
        if (Owner->Clients[i].HasUpdate) {
            TotalSamples += Owner->Clients[i].SampleCount;
        }
    }

    if (TotalSamples == 0.0) {
        return -1.0f;
    }

    memset(Model->Params, 0, (size_t)Model->ParamCount * sizeof(float));
    float Accuracy = 0.0f;

    for (int i = 0; i < Owner->ClientCount; i++) {
        const Client *Current = &Owner->Clients[i];
        if (!Current->HasUpdate) {
            continue;
        }

        float Weight = (float)((double)Current->SampleCount / TotalSamples);
        for (int j = 0; j < Model->ParamCount; j++) {
            Model->Params[j] += Weight * Current->Params[j];
        }
        Accuracy += Weight * Current->Accuracy;
    }

    return Accuracy;
}

static void *coordinatorThread(void *Argument)
{
    Server *Owner = Argument;

    for (int Round = 1; Round <= Owner->RoundCount; Round++) {
        pthread_mutex_lock(&Owner->Lock);

        if (countActive(Owner) == 0) {
            pthread_mutex_unlock(&Owner->Lock);
            printf("No laptops left, stopping training\n");
            break;
        }

        for (int i = 0; i < Owner->ClientCount; i++) {
            Owner->Clients[i].HasUpdate = 0;
        }

        Owner->Round = Round;
        pthread_cond_broadcast(&Owner->RoundStarted);

        while (!allActiveReported(Owner)) {
            pthread_cond_wait(&Owner->UpdateReceived, &Owner->Lock);
        }

        float Accuracy = averageUpdates(Owner);
        int Active = countActive(Owner);
        pthread_mutex_unlock(&Owner->Lock);

        if (Accuracy < 0.0f) {
            printf("Round %d: no updates received\n", Round);
        } else {
            printf("Round %d/%d: %d laptop(s), accuracy %.1f%%\n",
                   Round, Owner->RoundCount, Active, 100.0f * Accuracy);
        }
    }

    pthread_mutex_lock(&Owner->Lock);
    Owner->IsFinished = 1;
    pthread_cond_broadcast(&Owner->RoundStarted);
    pthread_mutex_unlock(&Owner->Lock);
    return NULL;
}

static void sanitizeName(char *Name)
{
    for (int i = 0; Name[i] != '\0'; i++) {
        if (Name[i] < 32 || Name[i] > 126) {
            Name[i] = '?';
        }
    }
}

static int claimPeople(Server *Owner, Person *People, uint32_t Count, int Id)
{
    for (uint32_t i = 0; i < Count; i++) {
        uint32_t Label = People[i].Label;

        if (Label >= (uint32_t)Owner->PeopleCount || Owner->ClaimedBy[Label] != 0
            || People[i].Name[0] == '\0') {
            return -1;
        }

        for (uint32_t j = 0; j < i; j++) {
            if (People[j].Label == Label) {
                return -1;
            }
        }
    }

    for (uint32_t i = 0; i < Count; i++) {
        uint32_t Label = People[i].Label;
        sanitizeName(People[i].Name);
        Owner->ClaimedBy[Label] = Id;
        memcpy(Owner->Names[Label], People[i].Name, PERSON_NAME_SIZE);
    }

    return 0;
}

static int saveNames(const Server *Owner, const char *Path)
{
    FILE *File = fopen(Path, "w");
    if (File == NULL) {
        return -1;
    }

    for (int i = 0; i < Owner->PeopleCount; i++) {
        fprintf(File, "%d %s\n", i, Owner->Names[i]);
    }

    return fclose(File) == 0 ? 0 : -1;
}

static int createListener(int Port)
{
    int Listener = socket(AF_INET, SOCK_STREAM, 0);
    if (Listener < 0) {
        return -1;
    }

    int Yes = 1;
    setsockopt(Listener, SOL_SOCKET, SO_REUSEADDR, &Yes, sizeof(Yes));

    struct sockaddr_in Address;
    memset(&Address, 0, sizeof(Address));
    Address.sin_family = AF_INET;
    Address.sin_addr.s_addr = htonl(INADDR_ANY);
    Address.sin_port = htons((uint16_t)Port);

    if (bind(Listener, (struct sockaddr *)&Address, sizeof(Address)) != 0
        || listen(Listener, 8) != 0) {
        close(Listener);
        return -1;
    }

    return Listener;
}

static int acceptLaptop(Server *Owner, int Listener, int Id)
{
    struct sockaddr_in Address;
    socklen_t Length = sizeof(Address);

    int Socket = accept(Listener, (struct sockaddr *)&Address, &Length);
    if (Socket < 0) {
        return -1;
    }

    struct timeval Timeout = { .tv_sec = RECEIVE_TIMEOUT_SECONDS, .tv_usec = 0 };
    setsockopt(Socket, SOL_SOCKET, SO_RCVTIMEO, &Timeout, sizeof(Timeout));

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t PayloadSize;
    Person People[MAX_PEOPLE_PER_LAPTOP];
    uint32_t PeopleCount = 0;

    int IsValid = receiveMessage(Socket, &Type, &Payload, &PayloadSize) == 0
               && Type == MESSAGE_JOIN
               && parseJoin(Payload, PayloadSize, People, MAX_PEOPLE_PER_LAPTOP, &PeopleCount) == 0
               && claimPeople(Owner, People, PeopleCount, Id) == 0
               && sendWelcome(Socket, (uint32_t)Id, (uint32_t)Owner->PeopleCount) == 0;

    free(Payload);

    if (!IsValid) {
        printf("Rejected a laptop with an invalid JOIN\n");
        close(Socket);
        return -1;
    }

    char Ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &Address.sin_addr, Ip, sizeof(Ip));
    printf("Laptop %d joined from %s with %u person(s)", Id, Ip, PeopleCount);
    for (uint32_t i = 0; i < PeopleCount; i++) {
        printf("%s %s", i == 0 ? ":" : ",", Owner->Names[People[i].Label]);
    }
    printf("\n");

    return Socket;
}

static int startThreads(Server *Owner, pthread_t *Coordinator)
{
    for (int i = 0; i < Owner->ClientCount; i++) {
        if (pthread_create(&Owner->Clients[i].Thread, NULL,
                           clientThread, &Owner->Clients[i]) != 0) {
            return i;
        }
    }

    if (pthread_create(Coordinator, NULL, coordinatorThread, Owner) != 0) {
        return Owner->ClientCount;
    }

    return -1;
}

int main(int ArgumentCount, char **Arguments)
{
    int Port;
    int ClientCount;
    int PeopleCount;
    int RoundCount;

    if (ArgumentCount != 5
        || parsePositive(Arguments[1], &Port) != 0
        || parsePositive(Arguments[2], &ClientCount) != 0
        || parsePositive(Arguments[3], &PeopleCount) != 0
        || parsePositive(Arguments[4], &RoundCount) != 0) {
        fprintf(stderr, "Usage: %s <port> <laptops> <people> <rounds>\n", Arguments[0]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    srand((unsigned)time(NULL));

    Server Owner;
    memset(&Owner, 0, sizeof(Owner));
    Owner.ClientCount = ClientCount;
    Owner.PeopleCount = PeopleCount;
    Owner.RoundCount = RoundCount;
    Owner.Model = createNetwork(IMAGE_SIZE, HIDDEN_SIZE, PeopleCount);
    Owner.Clients = calloc((size_t)ClientCount, sizeof(Client));
    Owner.Names = calloc((size_t)PeopleCount, sizeof(*Owner.Names));
    Owner.ClaimedBy = calloc((size_t)PeopleCount, sizeof(int));

    int Listener = -1;
    int Joined = 0;
    int Status = 1;
    pthread_t Coordinator;

    if (Owner.Model == NULL || Owner.Clients == NULL
        || Owner.Names == NULL || Owner.ClaimedBy == NULL) {
        fprintf(stderr, "Out of memory\n");
        goto Cleanup;
    }

    for (int i = 0; i < PeopleCount; i++) {
        snprintf(Owner.Names[i], PERSON_NAME_SIZE, "Person %d", i + 1);
    }

    Listener = createListener(Port);
    if (Listener < 0) {
        perror("Could not listen");
        goto Cleanup;
    }

    printf("Waiting for %d laptop(s) on port %d...\n", ClientCount, Port);

    while (Joined < ClientCount) {
        Client *Current = &Owner.Clients[Joined];

        if (Current->Params == NULL) {
            Current->Params = malloc((size_t)Owner.Model->ParamCount * sizeof(float));
            if (Current->Params == NULL) {
                fprintf(stderr, "Out of memory\n");
                goto Cleanup;
            }
        }

        int Socket = acceptLaptop(&Owner, Listener, Joined + 1);
        if (Socket < 0) {
            continue;
        }

        Current->Owner = &Owner;
        Current->Id = Joined + 1;
        Current->Socket = Socket;
        Current->IsActive = 1;
        Joined++;
    }

    close(Listener);
    Listener = -1;

    pthread_mutex_init(&Owner.Lock, NULL);
    pthread_cond_init(&Owner.RoundStarted, NULL);
    pthread_cond_init(&Owner.UpdateReceived, NULL);

    int Failed = startThreads(&Owner, &Coordinator);
    if (Failed >= 0) {
        fprintf(stderr, "Could not start threads\n");
        pthread_mutex_lock(&Owner.Lock);
        Owner.IsFinished = 1;
        pthread_cond_broadcast(&Owner.RoundStarted);
        pthread_mutex_unlock(&Owner.Lock);

        for (int i = 0; i < Failed && i < ClientCount; i++) {
            pthread_join(Owner.Clients[i].Thread, NULL);
        }
        for (int i = Failed; i < ClientCount; i++) {
            close(Owner.Clients[i].Socket);
        }
        Joined = 0;
    } else {
        pthread_join(Coordinator, NULL);
        for (int i = 0; i < ClientCount; i++) {
            pthread_join(Owner.Clients[i].Thread, NULL);
        }
        Joined = 0;

        if (saveNetwork(Owner.Model, MODEL_PATH) == 0 && saveNames(&Owner, NAMES_PATH) == 0) {
            printf("Model saved to %s and names to %s\n", MODEL_PATH, NAMES_PATH);
            Status = 0;
        } else {
            fprintf(stderr, "Could not save the model or the names\n");
        }
    }

    pthread_cond_destroy(&Owner.UpdateReceived);
    pthread_cond_destroy(&Owner.RoundStarted);
    pthread_mutex_destroy(&Owner.Lock);

Cleanup:
    if (Listener >= 0) {
        close(Listener);
    }

    for (int i = 0; i < Joined; i++) {
        close(Owner.Clients[i].Socket);
    }

    if (Owner.Clients != NULL) {
        for (int i = 0; i < ClientCount; i++) {
            free(Owner.Clients[i].Params);
        }
    }

    free(Owner.ClaimedBy);
    free(Owner.Names);
    free(Owner.Clients);
    freeNetwork(Owner.Model);
    return Status;
}
