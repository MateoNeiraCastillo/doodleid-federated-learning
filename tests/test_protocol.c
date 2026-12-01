#include "check.h"
#include "protocol.h"

#include <arpa/inet.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define BIG_PARAM_COUNT 104995

typedef struct {
    int Socket;
    const float *Params;
    int Status;
} Sender;

static int openPair(int *Sockets)
{
    return socketpair(AF_UNIX, SOCK_STREAM, 0, Sockets);
}

static void closePair(const int *Sockets)
{
    close(Sockets[0]);
    close(Sockets[1]);
}

static int sendRawHeader(int Socket, uint32_t Type, uint32_t Size)
{
    uint32_t Header[2] = { htonl(Type), htonl(Size) };
    return write(Socket, Header, sizeof(Header)) == (ssize_t)sizeof(Header) ? 0 : -1;
}

static void *sendBigModel(void *Argument)
{
    Sender *Job = Argument;
    Job->Status = sendModel(Job->Socket, 7, Job->Params, BIG_PARAM_COUNT);
    return NULL;
}

static int testJoinRoundTrip(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    Person Sent[2] = { { 4, "ana" }, { 5, "mateo" } };
    int IsSent = sendJoin(Sockets[0], Sent, 2) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    int IsReceived = receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0;

    Person Received[MAX_PEOPLE_PER_LAPTOP];
    uint32_t Count = 0;
    int IsParsed = IsReceived && parseJoin(Payload, Size, Received, MAX_PEOPLE_PER_LAPTOP, &Count) == 0;

    free(Payload);
    closePair(Sockets);

    CHECK(IsSent && IsReceived && IsParsed, "JOIN was not sent and parsed");
    CHECK(Type == MESSAGE_JOIN && Count == 2, "wrong JOIN type or count");
    CHECK(Received[0].Label == 4 && strcmp(Received[0].Name, "ana") == 0, "first person changed");
    CHECK(Received[1].Label == 5 && strcmp(Received[1].Name, "mateo") == 0, "second person changed");
    return 0;
}

static int testWelcomeRoundTrip(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    int IsSent = sendWelcome(Sockets[0], 3, 8) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    uint32_t ClientId = 0;
    uint32_t PeopleCount = 0;
    int IsReceived = receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0;
    int IsParsed = IsReceived && parseWelcome(Payload, Size, &ClientId, &PeopleCount) == 0;

    free(Payload);
    closePair(Sockets);

    CHECK(IsSent && IsParsed, "WELCOME was not sent and parsed");
    CHECK(Type == MESSAGE_WELCOME && ClientId == 3 && PeopleCount == 8, "WELCOME values changed");
    return 0;
}

static int testModelRoundTrip(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    float Sent[5] = { 0.5f, -1.25f, 1e-7f, -3e8f, 0.0f };
    int IsSent = sendModel(Sockets[0], 12, Sent, 5) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    uint32_t Round = 0;
    float Received[5];
    int IsReceived = receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0;
    int IsParsed = IsReceived && parseModel(Payload, Size, &Round, Received, 5) == 0;

    free(Payload);
    closePair(Sockets);

    CHECK(IsSent && IsParsed, "MODEL was not sent and parsed");
    CHECK(Type == MESSAGE_MODEL && Round == 12, "wrong MODEL type or round");
    CHECK(memcmp(Sent, Received, sizeof(Sent)) == 0, "weights changed on the way");
    return 0;
}

static int testUpdateRoundTrip(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    float Sent[3] = { 2.0f, -0.75f, 1e-5f };
    int IsSent = sendUpdate(Sockets[0], 24, 0.875f, Sent, 3) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    uint32_t Samples = 0;
    float Accuracy = 0.0f;
    float Received[3];
    int IsReceived = receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0;
    int IsParsed = IsReceived && parseUpdate(Payload, Size, &Samples, &Accuracy, Received, 3) == 0;

    free(Payload);
    closePair(Sockets);

    CHECK(IsSent && IsParsed, "UPDATE was not sent and parsed");
    CHECK(Type == MESSAGE_UPDATE && Samples == 24 && Accuracy == 0.875f, "UPDATE values changed");
    CHECK(memcmp(Sent, Received, sizeof(Sent)) == 0, "weights changed on the way");
    return 0;
}

static int testShutdownRoundTrip(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    int IsSent = sendMessage(Sockets[0], MESSAGE_SHUTDOWN, NULL, 0) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size = 1;
    int IsReceived = receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0;

    free(Payload);
    closePair(Sockets);

    CHECK(IsSent && IsReceived, "SHUTDOWN was not sent and received");
    CHECK(Type == MESSAGE_SHUTDOWN && Size == 0, "SHUTDOWN should have no payload");
    return 0;
}

static int testBigModel(void)
{
    float *Sent = malloc(sizeof(float) * BIG_PARAM_COUNT);
    float *Received = malloc(sizeof(float) * BIG_PARAM_COUNT);
    int Sockets[2];

    if (Sent == NULL || Received == NULL || openPair(Sockets) != 0) {
        free(Sent);
        free(Received);
        CHECK(0, "could not prepare the big model test");
    }

    for (int i = 0; i < BIG_PARAM_COUNT; i++) {
        Sent[i] = (float)i * 0.001f - 50.0f;
    }

    Sender Job = { Sockets[0], Sent, -1 };
    pthread_t Thread;
    int IsStarted = pthread_create(&Thread, NULL, sendBigModel, &Job) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    uint32_t Round = 0;
    int IsParsed = IsStarted
                && receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0
                && parseModel(Payload, Size, &Round, Received, BIG_PARAM_COUNT) == 0;

    if (IsStarted) {
        pthread_join(Thread, NULL);
    }

    int IsSame = IsParsed && memcmp(Sent, Received, sizeof(float) * BIG_PARAM_COUNT) == 0;

    free(Payload);
    free(Sent);
    free(Received);
    closePair(Sockets);

    CHECK(IsStarted && Job.Status == 0, "could not send the big model");
    CHECK(IsParsed && Round == 7, "could not receive the big model");
    CHECK(IsSame, "the big model changed on the way");
    return 0;
}

static int testRejectsHugePayload(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    int IsWritten = sendRawHeader(Sockets[0], MESSAGE_MODEL, MAX_PAYLOAD_SIZE + 1) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    int Result = receiveMessage(Sockets[1], &Type, &Payload, &Size);

    free(Payload);
    closePair(Sockets);

    CHECK(IsWritten, "could not write the header");
    CHECK(Result != 0, "accepted a payload bigger than the maximum");
    return 0;
}

static int testRejectsUnknownType(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    int IsWritten = sendRawHeader(Sockets[0], 99, 0) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    int Result = receiveMessage(Sockets[1], &Type, &Payload, &Size);

    free(Payload);
    closePair(Sockets);

    CHECK(IsWritten, "could not write the header");
    CHECK(Result != 0, "accepted an unknown message type");
    return 0;
}

static int testRejectsWrongModelSize(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    float Sent[8] = { 0 };
    int IsSent = sendModel(Sockets[0], 1, Sent, 8) == 0;

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    uint32_t Round;
    float Received[10];
    int IsReceived = receiveMessage(Sockets[1], &Type, &Payload, &Size) == 0;
    int Result = parseModel(Payload, Size, &Round, Received, 10);

    free(Payload);
    closePair(Sockets);

    CHECK(IsSent && IsReceived, "MODEL was not sent and received");
    CHECK(Result != 0, "accepted a model of the wrong size");
    return 0;
}

static int testNameIsTerminated(void)
{
    uint8_t Payload[4 + 4 + PERSON_NAME_SIZE];
    uint32_t Count = htonl(1);
    uint32_t Label = htonl(0);

    memcpy(Payload, &Count, 4);
    memcpy(Payload + 4, &Label, 4);
    memset(Payload + 8, 'A', PERSON_NAME_SIZE);

    Person Received[1];
    uint32_t Parsed = 0;
    int Result = parseJoin(Payload, sizeof(Payload), Received, 1, &Parsed);

    CHECK(Result == 0 && Parsed == 1, "could not parse the JOIN");
    CHECK(Received[0].Name[PERSON_NAME_SIZE - 1] == '\0', "name is not terminated");
    CHECK(strlen(Received[0].Name) == PERSON_NAME_SIZE - 1, "name has the wrong length");
    return 0;
}

static int testDetectsClosedPeer(void)
{
    int Sockets[2];
    CHECK(openPair(Sockets) == 0, "could not create socket pair");

    close(Sockets[0]);

    MessageType Type;
    uint8_t *Payload = NULL;
    uint32_t Size;
    int Result = receiveMessage(Sockets[1], &Type, &Payload, &Size);

    free(Payload);
    close(Sockets[1]);

    CHECK(Result != 0, "did not notice the closed connection");
    return 0;
}

int main(void)
{
    int Failures = 0;
    Failures += testJoinRoundTrip();
    Failures += testWelcomeRoundTrip();
    Failures += testModelRoundTrip();
    Failures += testUpdateRoundTrip();
    Failures += testShutdownRoundTrip();
    Failures += testBigModel();
    Failures += testRejectsHugePayload();
    Failures += testRejectsUnknownType();
    Failures += testRejectsWrongModelSize();
    Failures += testNameIsTerminated();
    Failures += testDetectsClosedPeer();

    if (Failures == 0) {
        printf("All protocol tests passed\n");
        return 0;
    }

    printf("%d test(s) failed\n", Failures);
    return 1;
}
