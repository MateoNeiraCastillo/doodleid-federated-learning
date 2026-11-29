#include "network.h"

#include <math.h>
#include <stdlib.h>

static void initializeWeights(float *Weights, int Count, int FanIn)
{
    float Limit = sqrtf(6.0f / (float)FanIn);

    for (int i = 0; i < Count; i++) {
        float Random = (float)rand() / (float)RAND_MAX;
        Weights[i] = (Random * 2.0f - 1.0f) * Limit;
    }
}

Network *createNetwork(int InputSize, int HiddenSize, int OutputSize)
{
    if (InputSize <= 0 || HiddenSize <= 0 || OutputSize <= 0) {
        return NULL;
    }

    Network *Net = calloc(1, sizeof(Network));
    if (Net == NULL) {
        return NULL;
    }

    Net->InputSize = InputSize;
    Net->HiddenSize = HiddenSize;
    Net->OutputSize = OutputSize;
    Net->ParamCount = InputSize * HiddenSize + HiddenSize
                    + HiddenSize * OutputSize + OutputSize;

    Net->Params = calloc((size_t)Net->ParamCount, sizeof(float));
    Net->Hidden = calloc((size_t)HiddenSize, sizeof(float));
    Net->Output = calloc((size_t)OutputSize, sizeof(float));

    if (Net->Params == NULL || Net->Hidden == NULL || Net->Output == NULL) {
        freeNetwork(Net);
        return NULL;
    }

    Net->Weights1 = Net->Params;
    Net->Biases1 = Net->Weights1 + InputSize * HiddenSize;
    Net->Weights2 = Net->Biases1 + HiddenSize;
    Net->Biases2 = Net->Weights2 + HiddenSize * OutputSize;

    initializeWeights(Net->Weights1, InputSize * HiddenSize, InputSize);
    initializeWeights(Net->Weights2, HiddenSize * OutputSize, HiddenSize);

    return Net;
}

void freeNetwork(Network *Net)
{
    if (Net == NULL) {
        return;
    }

    free(Net->Params);
    free(Net->Hidden);
    free(Net->Output);
    free(Net);
}
