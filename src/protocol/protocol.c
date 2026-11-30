#include "protocol.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>

#define PERSON_ENTRY_SIZE (4 + PERSON_NAME_SIZE)

static int sendAll(int Socket, const uint8_t *Buffer, size_t Length)
{
    size_t Sent = 0;

    while (Sent < Length) {
        ssize_t Result = send(Socket, Buffer + Sent, Length - Sent, 0);
        if (Result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        Sent += (size_t)Result;
    }

    return 0;
}

static int receiveAll(int Socket, uint8_t *Buffer, size_t Length)
{
    size_t Received = 0;

    while (Received < Length) {
        ssize_t Result = recv(Socket, Buffer + Received, Length - Received, 0);
        if (Result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (Result == 0) {
            return -1;
        }
        Received += (size_t)Result;
    }

    return 0;
}

static void writeU32(uint8_t *Buffer, uint32_t Value)
{
    uint32_t NetValue = htonl(Value);
    memcpy(Buffer, &NetValue, sizeof(NetValue));
}

static uint32_t readU32(const uint8_t *Buffer)
{
    uint32_t NetValue;
    memcpy(&NetValue, Buffer, sizeof(NetValue));
    return ntohl(NetValue);
}

static void writeFloats(uint8_t *Buffer, const float *Values, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; i++) {
        uint32_t Bits;
        memcpy(&Bits, &Values[i], sizeof(Bits));
        writeU32(Buffer + 4 * i, Bits);
    }
}

static void readFloats(const uint8_t *Buffer, float *Values, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; i++) {
        uint32_t Bits = readU32(Buffer + 4 * i);
        memcpy(&Values[i], &Bits, sizeof(Bits));
    }
}

static int isKnownType(uint32_t Type)
{
    return Type >= (uint32_t)MESSAGE_JOIN && Type <= (uint32_t)MESSAGE_SHUTDOWN;
}

int sendMessage(int Socket, MessageType Type, const uint8_t *Payload, uint32_t PayloadSize)
{
    if (PayloadSize > MAX_PAYLOAD_SIZE || (PayloadSize > 0 && Payload == NULL)) {
        return -1;
    }

    uint8_t Header[8];
    writeU32(Header, (uint32_t)Type);
    writeU32(Header + 4, PayloadSize);

    if (sendAll(Socket, Header, sizeof(Header)) != 0) {
        return -1;
    }

    if (PayloadSize > 0 && sendAll(Socket, Payload, PayloadSize) != 0) {
        return -1;
    }

    return 0;
}

int receiveMessage(int Socket, MessageType *Type, uint8_t **Payload, uint32_t *PayloadSize)
{
    if (Type == NULL || Payload == NULL || PayloadSize == NULL) {
        return -1;
    }

    *Payload = NULL;
    *PayloadSize = 0;

    uint8_t Header[8];
    if (receiveAll(Socket, Header, sizeof(Header)) != 0) {
        return -1;
    }

    uint32_t RawType = readU32(Header);
    uint32_t Size = readU32(Header + 4);

    if (!isKnownType(RawType) || Size > MAX_PAYLOAD_SIZE) {
        return -1;
    }

    uint8_t *Buffer = NULL;
    if (Size > 0) {
        Buffer = malloc(Size);
        if (Buffer == NULL) {
            return -1;
        }

        if (receiveAll(Socket, Buffer, Size) != 0) {
            free(Buffer);
            return -1;
        }
    }

    *Type = (MessageType)RawType;
    *Payload = Buffer;
    *PayloadSize = Size;
    return 0;
}

int sendJoin(int Socket, const Person *People, uint32_t Count)
{
    if (Count > MAX_PEOPLE_PER_LAPTOP || (Count > 0 && People == NULL)) {
        return -1;
    }

    uint8_t Payload[4 + MAX_PEOPLE_PER_LAPTOP * PERSON_ENTRY_SIZE];
    writeU32(Payload, Count);

    for (uint32_t i = 0; i < Count; i++) {
        uint8_t *Entry = Payload + 4 + i * PERSON_ENTRY_SIZE;
        writeU32(Entry, People[i].Label);
        memcpy(Entry + 4, People[i].Name, PERSON_NAME_SIZE);
        Entry[4 + PERSON_NAME_SIZE - 1] = '\0';
    }

    return sendMessage(Socket, MESSAGE_JOIN, Payload, 4 + Count * PERSON_ENTRY_SIZE);
}

int sendWelcome(int Socket, uint32_t ClientId, uint32_t PeopleCount)
{
    uint8_t Payload[8];
    writeU32(Payload, ClientId);
    writeU32(Payload + 4, PeopleCount);
    return sendMessage(Socket, MESSAGE_WELCOME, Payload, sizeof(Payload));
}

int sendModel(int Socket, uint32_t Round, const float *Params, uint32_t ParamCount)
{
    if (Params == NULL || ParamCount > (MAX_PAYLOAD_SIZE - 4) / 4) {
        return -1;
    }

    uint32_t Size = 4 + 4 * ParamCount;
    uint8_t *Payload = malloc(Size);
    if (Payload == NULL) {
        return -1;
    }

    writeU32(Payload, Round);
    writeFloats(Payload + 4, Params, ParamCount);

    int Result = sendMessage(Socket, MESSAGE_MODEL, Payload, Size);
    free(Payload);
    return Result;
}

int sendUpdate(int Socket, uint32_t SampleCount, float Accuracy,
               const float *Params, uint32_t ParamCount)
{
    if (Params == NULL || ParamCount > (MAX_PAYLOAD_SIZE - 8) / 4) {
        return -1;
    }

    uint32_t Size = 8 + 4 * ParamCount;
    uint8_t *Payload = malloc(Size);
    if (Payload == NULL) {
        return -1;
    }

    writeU32(Payload, SampleCount);
    writeFloats(Payload + 4, &Accuracy, 1);
    writeFloats(Payload + 8, Params, ParamCount);

    int Result = sendMessage(Socket, MESSAGE_UPDATE, Payload, Size);
    free(Payload);
    return Result;
}

int parseJoin(const uint8_t *Payload, uint32_t PayloadSize,
              Person *People, uint32_t MaxCount, uint32_t *Count)
{
    if (Payload == NULL || People == NULL || Count == NULL || PayloadSize < 4) {
        return -1;
    }

    uint32_t Received = readU32(Payload);
    if (Received > MaxCount || PayloadSize != 4 + Received * PERSON_ENTRY_SIZE) {
        return -1;
    }

    for (uint32_t i = 0; i < Received; i++) {
        const uint8_t *Entry = Payload + 4 + i * PERSON_ENTRY_SIZE;
        People[i].Label = readU32(Entry);
        memcpy(People[i].Name, Entry + 4, PERSON_NAME_SIZE);
        People[i].Name[PERSON_NAME_SIZE - 1] = '\0';
    }

    *Count = Received;
    return 0;
}

int parseWelcome(const uint8_t *Payload, uint32_t PayloadSize,
                 uint32_t *ClientId, uint32_t *PeopleCount)
{
    if (Payload == NULL || ClientId == NULL || PeopleCount == NULL || PayloadSize != 8) {
        return -1;
    }

    *ClientId = readU32(Payload);
    *PeopleCount = readU32(Payload + 4);
    return 0;
}

int parseModel(const uint8_t *Payload, uint32_t PayloadSize, uint32_t *Round,
               float *Params, uint32_t ParamCount)
{
    if (Payload == NULL || Round == NULL || Params == NULL
        || PayloadSize != 4 + 4 * ParamCount) {
        return -1;
    }

    *Round = readU32(Payload);
    readFloats(Payload + 4, Params, ParamCount);
    return 0;
}

int parseUpdate(const uint8_t *Payload, uint32_t PayloadSize, uint32_t *SampleCount,
                float *Accuracy, float *Params, uint32_t ParamCount)
{
    if (Payload == NULL || SampleCount == NULL || Accuracy == NULL || Params == NULL
        || PayloadSize != 8 + 4 * ParamCount) {
        return -1;
    }

    *SampleCount = readU32(Payload);
    readFloats(Payload + 4, Accuracy, 1);
    readFloats(Payload + 8, Params, ParamCount);
    return 0;
}
