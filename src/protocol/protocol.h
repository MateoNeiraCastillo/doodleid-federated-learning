#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

#define IMAGE_SIZE 784
#define HIDDEN_SIZE 128
#define MAX_PAYLOAD_SIZE (4u * 1024u * 1024u)

typedef enum {
    MESSAGE_JOIN = 1,
    MESSAGE_WELCOME = 2,
    MESSAGE_MODEL = 3,
    MESSAGE_UPDATE = 4,
    MESSAGE_SHUTDOWN = 5
} MessageType;

int sendMessage(int Socket, MessageType Type, const uint8_t *Payload, uint32_t PayloadSize);
int receiveMessage(int Socket, MessageType *Type, uint8_t **Payload, uint32_t *PayloadSize);

int sendWelcome(int Socket, uint32_t ClientId, uint32_t PeopleCount);
int sendModel(int Socket, uint32_t Round, const float *Params, uint32_t ParamCount);
int sendUpdate(int Socket, uint32_t SampleCount, float Accuracy,
               const float *Params, uint32_t ParamCount);

int parseWelcome(const uint8_t *Payload, uint32_t PayloadSize,
                 uint32_t *ClientId, uint32_t *PeopleCount);
int parseModel(const uint8_t *Payload, uint32_t PayloadSize, uint32_t *Round,
               float *Params, uint32_t ParamCount);
int parseUpdate(const uint8_t *Payload, uint32_t PayloadSize, uint32_t *SampleCount,
                float *Accuracy, float *Params, uint32_t ParamCount);

#endif
