#include "network.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void initializeWeights(float *Weights, int Count, int FanIn)
{
    float Limit = sqrtf(6.0f / (float)FanIn);

    for (int i = 0; i < Count; i++) {
        float Random = (float)rand() / (float)RAND_MAX;
        Weights[i] = (Random * 2.0f - 1.0f) * Limit;
    }
}

static void softmax(float *Values, int Count)
{
    float Max = Values[0];
    for (int i = 1; i < Count; i++) {
        if (Values[i] > Max) {
            Max = Values[i];
        }
    }

    float Sum = 0.0f;
    for (int i = 0; i < Count; i++) {
        Values[i] = expf(Values[i] - Max);
        Sum += Values[i];
    }

    for (int i = 0; i < Count; i++) {
        Values[i] /= Sum;
    }
}

static void forward(Network *Net, const float *Input)
{
    for (int i = 0; i < Net->HiddenSize; i++) {
        const float *Row = Net->Weights1 + i * Net->InputSize;
        float Sum = Net->Biases1[i];

        for (int j = 0; j < Net->InputSize; j++) {
            Sum += Row[j] * Input[j];
        }

        Net->Hidden[i] = Sum > 0.0f ? Sum : 0.0f;
    }

    for (int i = 0; i < Net->OutputSize; i++) {
        const float *Row = Net->Weights2 + i * Net->HiddenSize;
        float Sum = Net->Biases2[i];

        for (int j = 0; j < Net->HiddenSize; j++) {
            Sum += Row[j] * Net->Hidden[j];
        }

        Net->Output[i] = Sum;
    }

    softmax(Net->Output, Net->OutputSize);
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
    Net->HiddenDelta = calloc((size_t)HiddenSize, sizeof(float));

    if (Net->Params == NULL || Net->Hidden == NULL
        || Net->Output == NULL || Net->HiddenDelta == NULL) {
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
    free(Net->HiddenDelta);
    free(Net);
}

void predict(Network *Net, const float *Input, float *Probabilities)
{
    if (Net == NULL || Input == NULL || Probabilities == NULL) {
        return;
    }

    forward(Net, Input);
    memcpy(Probabilities, Net->Output, (size_t)Net->OutputSize * sizeof(float));
}

int argmax(const float *Values, int Count)
{
    int Best = 0;
    for (int i = 1; i < Count; i++) {
        if (Values[i] > Values[Best]) {
            Best = i;
        }
    }
    return Best;
}

float trainStep(Network *Net, const float *Input, int Label, float LearningRate)
{
    if (Net == NULL || Input == NULL || Label < 0 || Label >= Net->OutputSize) {
        return -1.0f;
    }

    forward(Net, Input);

    float Loss = -logf(fmaxf(Net->Output[Label], 1e-7f));

    for (int i = 0; i < Net->OutputSize; i++) {
        Net->Output[i] -= (i == Label) ? 1.0f : 0.0f;
    }

    for (int j = 0; j < Net->HiddenSize; j++) {
        float Blame = 0.0f;

        if (Net->Hidden[j] > 0.0f) {
            for (int i = 0; i < Net->OutputSize; i++) {
                Blame += Net->Weights2[i * Net->HiddenSize + j] * Net->Output[i];
            }
        }

        Net->HiddenDelta[j] = Blame;
    }

    for (int i = 0; i < Net->OutputSize; i++) {
        float *Row = Net->Weights2 + i * Net->HiddenSize;
        float Delta = Net->Output[i];

        for (int j = 0; j < Net->HiddenSize; j++) {
            Row[j] -= LearningRate * Delta * Net->Hidden[j];
        }

        Net->Biases2[i] -= LearningRate * Delta;
    }

    for (int i = 0; i < Net->HiddenSize; i++) {
        float *Row = Net->Weights1 + i * Net->InputSize;
        float Delta = Net->HiddenDelta[i];

        if (Delta == 0.0f) {
            continue;
        }

        for (int j = 0; j < Net->InputSize; j++) {
            Row[j] -= LearningRate * Delta * Input[j];
        }

        Net->Biases1[i] -= LearningRate * Delta;
    }

    return Loss;
}

int saveNetwork(const Network *Net, const char *Path)
{
    if (Net == NULL || Path == NULL) {
        return -1;
    }

    FILE *File = fopen(Path, "wb");
    if (File == NULL) {
        return -1;
    }

    int32_t Count = Net->ParamCount;
    int IsWritten = fwrite(&Count, sizeof(Count), 1, File) == 1
                 && fwrite(Net->Params, sizeof(float), (size_t)Count, File) == (size_t)Count;

    if (fclose(File) != 0 || !IsWritten) {
        return -1;
    }

    return 0;
}

int loadNetwork(Network *Net, const char *Path)
{
    if (Net == NULL || Path == NULL) {
        return -1;
    }

    FILE *File = fopen(Path, "rb");
    if (File == NULL) {
        return -1;
    }

    int32_t Count;
    if (fread(&Count, sizeof(Count), 1, File) != 1 || Count != Net->ParamCount) {
        fclose(File);
        return -1;
    }

    float *Loaded = malloc((size_t)Count * sizeof(float));
    if (Loaded == NULL) {
        fclose(File);
        return -1;
    }

    if (fread(Loaded, sizeof(float), (size_t)Count, File) != (size_t)Count) {
        free(Loaded);
        fclose(File);
        return -1;
    }

    memcpy(Net->Params, Loaded, (size_t)Count * sizeof(float));
    free(Loaded);
    fclose(File);
    return 0;
}
