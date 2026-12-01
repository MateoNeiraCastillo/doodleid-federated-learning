#include "dashboard.h"
#include "dataset.h"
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
#define MIN_ROUND_SECONDS 1.5
#define MAX_DEMO_PEOPLE 256
#define MODEL_PATH "data/model.bin"
#define NAMES_PATH "data/names.txt"
#define DATA_FOLDER "data"

_Static_assert(PERSON_NAME_SIZE == DASHBOARD_NAME_SIZE, "Name sizes must match");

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
    double ModelSentAt;
    double UpdateReceivedAt;
    char Ip[INET_ADDRSTRLEN];
    char People[DASHBOARD_TEXT_SIZE];
    pthread_t Thread;
} Client;

struct Server {
    pthread_mutex_t Lock;
    pthread_cond_t RoundStarted;
    pthread_cond_t UpdateReceived;
    Network *Model;
    Client *Clients;
    int ClientCount;
    int Joined;
    int PeopleCount;
    char (*Names)[PERSON_NAME_SIZE];
    int *ClaimedBy;
    float *History;
    int HistoryCount;
    int Port;
    int Round;
    int RoundCount;
    int IsFinished;
    DashboardPhase Phase;
    int NetworkDone;
    int Status;
};

static double nowSeconds(void)
{
    struct timespec Time;
    clock_gettime(CLOCK_MONOTONIC, &Time);
    return (double)Time.tv_sec + (double)Time.tv_nsec / 1e9;
}

static void sleepSeconds(double Seconds)
{
    struct timespec Duration;
    Duration.tv_sec = (time_t)Seconds;
    Duration.tv_nsec = (long)((Seconds - (double)Duration.tv_sec) * 1e9);
    nanosleep(&Duration, NULL);
}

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
    Server *Owner = Self->Owner;
    Network *Model = Owner->Model;
    uint32_t ParamCount = (uint32_t)Model->ParamCount;

    if (sendModel(Self->Socket, (uint32_t)Round, Model->Params, ParamCount) != 0) {
        return -1;
    }

    pthread_mutex_lock(&Owner->Lock);
    Self->ModelSentAt = nowSeconds();
    pthread_mutex_unlock(&Owner->Lock);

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
            Self->UpdateReceivedAt = nowSeconds();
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
        double RoundStart = nowSeconds();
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
        if (Accuracy >= 0.0f && Owner->HistoryCount < Owner->RoundCount) {
            Owner->History[Owner->HistoryCount] = Accuracy;
            Owner->HistoryCount++;
        }
        pthread_mutex_unlock(&Owner->Lock);

        if (Accuracy < 0.0f) {
            printf("Round %d: no updates received\n", Round);
        } else {
            printf("Round %d/%d: %d laptop(s), accuracy %.1f%%\n",
                   Round, Owner->RoundCount, Active, 100.0f * Accuracy);
        }

        double Elapsed = nowSeconds() - RoundStart;
        if (Elapsed < MIN_ROUND_SECONDS) {
            sleepSeconds(MIN_ROUND_SECONDS - Elapsed);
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

static void releasePeople(Server *Owner, int Id)
{
    for (int i = 0; i < Owner->PeopleCount; i++) {
        if (Owner->ClaimedBy[i] == Id) {
            Owner->ClaimedBy[i] = 0;
            snprintf(Owner->Names[i], PERSON_NAME_SIZE, "Person %d", i + 1);
        }
    }
}

static void describePeople(const Server *Owner, const Person *People, uint32_t Count,
                           char *Text, size_t TextSize)
{
    size_t Used = 0;
    Text[0] = '\0';

    for (uint32_t i = 0; i < Count && Used < TextSize; i++) {
        int Written = snprintf(Text + Used, TextSize - Used, "%s%s",
                               i == 0 ? "" : ", ", Owner->Names[People[i].Label]);
        if (Written < 0) {
            break;
        }
        Used += (size_t)Written;
    }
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

static int loadNames(const char *Path, char (*Names)[PERSON_NAME_SIZE], int MaxCount)
{
    FILE *File = fopen(Path, "r");
    if (File == NULL) {
        return -1;
    }

    int Count = 0;
    int Label;
    char Name[PERSON_NAME_SIZE];

    while (Count < MaxCount && fscanf(File, "%d %31[^\n]", &Label, Name) == 2) {
        if (Label != Count) {
            fclose(File);
            return -1;
        }

        snprintf(Names[Count], PERSON_NAME_SIZE, "%s", Name);
        Count++;
    }

    fclose(File);
    return Count;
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

static int acceptLaptop(Server *Owner, int Listener, Client *Slot, int Id)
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
               && parseJoin(Payload, PayloadSize, People, MAX_PEOPLE_PER_LAPTOP, &PeopleCount) == 0;
    free(Payload);

    if (IsValid) {
        pthread_mutex_lock(&Owner->Lock);
        IsValid = claimPeople(Owner, People, PeopleCount, Id) == 0;
        if (IsValid) {
            describePeople(Owner, People, PeopleCount, Slot->People, sizeof(Slot->People));
        }
        pthread_mutex_unlock(&Owner->Lock);
    }

    if (IsValid && sendWelcome(Socket, (uint32_t)Id, (uint32_t)Owner->PeopleCount) != 0) {
        pthread_mutex_lock(&Owner->Lock);
        releasePeople(Owner, Id);
        pthread_mutex_unlock(&Owner->Lock);
        IsValid = 0;
    }

    if (!IsValid) {
        printf("Rejected a laptop with an invalid JOIN\n");
        close(Socket);
        return -1;
    }

    inet_ntop(AF_INET, &Address.sin_addr, Slot->Ip, sizeof(Slot->Ip));
    printf("Laptop %d joined from %s: %s\n", Id, Slot->Ip, Slot->People);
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

static void finishNetwork(Server *Owner, int Status)
{
    pthread_mutex_lock(&Owner->Lock);
    Owner->Phase = PHASE_FINISHED;
    Owner->NetworkDone = 1;
    Owner->Status = Status;
    pthread_mutex_unlock(&Owner->Lock);
}

static void *networkThread(void *Argument)
{
    Server *Owner = Argument;

    int Listener = createListener(Owner->Port);
    if (Listener < 0) {
        perror("Could not listen");
        finishNetwork(Owner, 1);
        return NULL;
    }

    printf("Waiting for %d laptop(s) on port %d...\n", Owner->ClientCount, Owner->Port);

    int Joined = 0;
    while (Joined < Owner->ClientCount) {
        Client *Current = &Owner->Clients[Joined];

        int Socket = acceptLaptop(Owner, Listener, Current, Joined + 1);
        if (Socket < 0) {
            continue;
        }

        pthread_mutex_lock(&Owner->Lock);
        Current->Owner = Owner;
        Current->Id = Joined + 1;
        Current->Socket = Socket;
        Current->IsActive = 1;
        Current->ModelSentAt = -1000.0;
        Current->UpdateReceivedAt = -1000.0;
        Joined++;
        Owner->Joined = Joined;
        pthread_mutex_unlock(&Owner->Lock);
    }

    close(Listener);

    pthread_mutex_lock(&Owner->Lock);
    Owner->Phase = PHASE_TRAINING;
    pthread_mutex_unlock(&Owner->Lock);

    pthread_t Coordinator;
    int Failed = startThreads(Owner, &Coordinator);

    if (Failed >= 0) {
        fprintf(stderr, "Could not start threads\n");
        pthread_mutex_lock(&Owner->Lock);
        Owner->IsFinished = 1;
        pthread_cond_broadcast(&Owner->RoundStarted);
        pthread_mutex_unlock(&Owner->Lock);

        for (int i = 0; i < Failed && i < Owner->ClientCount; i++) {
            pthread_join(Owner->Clients[i].Thread, NULL);
        }
        for (int i = Failed; i < Owner->ClientCount; i++) {
            close(Owner->Clients[i].Socket);
        }

        finishNetwork(Owner, 1);
        return NULL;
    }

    pthread_join(Coordinator, NULL);
    for (int i = 0; i < Owner->ClientCount; i++) {
        pthread_join(Owner->Clients[i].Thread, NULL);
    }

    int Status = 1;
    if (saveNetwork(Owner->Model, MODEL_PATH) == 0 && saveNames(Owner, NAMES_PATH) == 0) {
        printf("Model saved to %s and names to %s\n", MODEL_PATH, NAMES_PATH);
        Status = 0;
    } else {
        fprintf(stderr, "Could not save the model or the names\n");
    }

    finishNetwork(Owner, Status);
    return NULL;
}

static void snapshot(void *Context, DashboardView *View)
{
    Server *Owner = Context;
    double Now = nowSeconds();

    pthread_mutex_lock(&Owner->Lock);
    View->Phase = Owner->Phase;
    View->ExpectedLaptops = Owner->ClientCount;
    View->LaptopCount = Owner->Joined;
    View->Round = Owner->Round;
    View->RoundCount = Owner->RoundCount;
    View->HistoryCount = Owner->HistoryCount;
    memcpy(View->History, Owner->History, sizeof(float) * (size_t)Owner->HistoryCount);

    for (int i = 0; i < Owner->Joined; i++) {
        const Client *Current = &Owner->Clients[i];
        LaptopView *Laptop = &View->Laptops[i];
        Laptop->Id = Current->Id;
        Laptop->IsConnected = Current->IsActive;
        Laptop->ModelAge = (float)(Now - Current->ModelSentAt);
        Laptop->UpdateAge = (float)(Now - Current->UpdateReceivedAt);
        snprintf(Laptop->Ip, sizeof(Laptop->Ip), "%s", Current->Ip);
        snprintf(Laptop->People, sizeof(Laptop->People), "%s", Current->People);
    }
    pthread_mutex_unlock(&Owner->Lock);
}

static void demoSnapshot(void *Context, DashboardView *View)
{
    (void)Context;
    memset(View, 0, sizeof(*View));
    View->Phase = PHASE_RECOGNIZING;
}

static int runDemo(void)
{
    static char Names[MAX_DEMO_PEOPLE][PERSON_NAME_SIZE];

    int PeopleCount = loadNames(NAMES_PATH, Names, MAX_DEMO_PEOPLE);
    if (PeopleCount <= 0) {
        fprintf(stderr, "Could not read %s\n", NAMES_PATH);
        return 1;
    }

    Network *Model = createNetwork(IMAGE_SIZE, HIDDEN_SIZE, PeopleCount);
    if (Model == NULL) {
        fprintf(stderr, "Out of memory\n");
        return 1;
    }

    if (loadNetwork(Model, MODEL_PATH) != 0) {
        fprintf(stderr, "Could not load %s for %d people\n", MODEL_PATH, PeopleCount);
        freeNetwork(Model);
        return 1;
    }

    printf("Demo mode: loaded a model for %d people\n", PeopleCount);

    Recognizer Brain = { Model, PeopleCount, Names };
    runDashboard(demoSnapshot, NULL, &Brain);

    freeNetwork(Model);
    return 0;
}

static void freeServer(Server *Owner)
{
    if (Owner->Clients != NULL) {
        for (int i = 0; i < Owner->ClientCount; i++) {
            free(Owner->Clients[i].Params);
        }
    }

    free(Owner->History);
    free(Owner->ClaimedBy);
    free(Owner->Names);
    free(Owner->Clients);
    freeNetwork(Owner->Model);
}

static int allocateServer(Server *Owner)
{
    Owner->Model = createNetwork(IMAGE_SIZE, HIDDEN_SIZE, Owner->PeopleCount);
    Owner->Clients = calloc((size_t)Owner->ClientCount, sizeof(Client));
    Owner->Names = calloc((size_t)Owner->PeopleCount, sizeof(*Owner->Names));
    Owner->ClaimedBy = calloc((size_t)Owner->PeopleCount, sizeof(int));
    Owner->History = calloc((size_t)Owner->RoundCount, sizeof(float));

    if (Owner->Model == NULL || Owner->Clients == NULL || Owner->Names == NULL
        || Owner->ClaimedBy == NULL || Owner->History == NULL) {
        return -1;
    }

    for (int i = 0; i < Owner->ClientCount; i++) {
        Owner->Clients[i].Params = malloc((size_t)Owner->Model->ParamCount * sizeof(float));
        if (Owner->Clients[i].Params == NULL) {
            return -1;
        }
    }

    for (int i = 0; i < Owner->PeopleCount; i++) {
        snprintf(Owner->Names[i], PERSON_NAME_SIZE, "Person %d", i + 1);
    }

    return 0;
}

int main(int ArgumentCount, char **Arguments)
{
    if (ArgumentCount == 2 && strcmp(Arguments[1], "--demo") == 0) {
        return runDemo();
    }

    Server Owner;
    memset(&Owner, 0, sizeof(Owner));

    if (ArgumentCount != 5
        || parsePositive(Arguments[1], &Owner.Port) != 0
        || parsePositive(Arguments[2], &Owner.ClientCount) != 0
        || parsePositive(Arguments[3], &Owner.PeopleCount) != 0
        || parsePositive(Arguments[4], &Owner.RoundCount) != 0
        || Owner.ClientCount > DASHBOARD_MAX_LAPTOPS
        || Owner.RoundCount > DASHBOARD_MAX_ROUNDS) {
        fprintf(stderr, "Usage: %s <port> <laptops (max %d)> <people> <rounds (max %d)>\n"
                        "       %s --demo\n",
                Arguments[0], DASHBOARD_MAX_LAPTOPS, DASHBOARD_MAX_ROUNDS, Arguments[0]);
        return 1;
    }

    if (ensureFolder(DATA_FOLDER) != 0) {
        fprintf(stderr, "Could not create the %s folder\n", DATA_FOLDER);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    srand((unsigned)time(NULL));

    if (allocateServer(&Owner) != 0) {
        fprintf(stderr, "Out of memory\n");
        freeServer(&Owner);
        return 1;
    }

    pthread_mutex_init(&Owner.Lock, NULL);
    pthread_cond_init(&Owner.RoundStarted, NULL);
    pthread_cond_init(&Owner.UpdateReceived, NULL);
    Owner.Phase = PHASE_WAITING;

    pthread_t NetworkThread;
    if (pthread_create(&NetworkThread, NULL, networkThread, &Owner) != 0) {
        fprintf(stderr, "Could not start the network thread\n");
        freeServer(&Owner);
        return 1;
    }

    Recognizer Brain = { Owner.Model, Owner.PeopleCount, Owner.Names };
    runDashboard(snapshot, &Owner, &Brain);

    pthread_mutex_lock(&Owner.Lock);
    int IsDone = Owner.NetworkDone;
    int Status = Owner.Status;
    pthread_mutex_unlock(&Owner.Lock);

    if (!IsDone) {
        printf("Window closed before training finished, stopping the server\n");
        return 1;
    }

    pthread_join(NetworkThread, NULL);
    pthread_cond_destroy(&Owner.UpdateReceived);
    pthread_cond_destroy(&Owner.RoundStarted);
    pthread_mutex_destroy(&Owner.Lock);
    freeServer(&Owner);
    return Status;
}
