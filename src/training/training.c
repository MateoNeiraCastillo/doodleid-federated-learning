#include "training.h"

#include <stdlib.h>

static void shuffle(int *Order, int Count)
{
    for (int i = Count - 1; i > 0; i--) {
        int Other = rand() % (i + 1);
        int Temporary = Order[i];
        Order[i] = Order[Other];
        Order[Other] = Temporary;
    }
}

float evaluate(Network *Net, const Dataset *Data)
{
    if (Net == NULL || Data == NULL || Data->ImageSize != Net->InputSize) {
        return -1.0f;
    }

    if (Data->Count == 0) {
        return 0.0f;
    }

    float *Probabilities = malloc(sizeof(float) * (size_t)Net->OutputSize);
    if (Probabilities == NULL) {
        return -1.0f;
    }

    int Correct = 0;
    for (int i = 0; i < Data->Count; i++) {
        predict(Net, Data->Images + (size_t)i * (size_t)Data->ImageSize, Probabilities);
        if (argmax(Probabilities, Net->OutputSize) == Data->Labels[i]) {
            Correct++;
        }
    }

    free(Probabilities);
    return (float)Correct / (float)Data->Count;
}

float trainEpoch(Network *Net, const Dataset *Data, float LearningRate)
{
    if (Net == NULL || Data == NULL || Data->ImageSize != Net->InputSize) {
        return -1.0f;
    }

    if (Data->Count == 0) {
        return 0.0f;
    }

    int *Order = malloc(sizeof(int) * (size_t)Data->Count);
    if (Order == NULL) {
        return -1.0f;
    }

    for (int i = 0; i < Data->Count; i++) {
        Order[i] = i;
    }
    shuffle(Order, Data->Count);

    float TotalLoss = 0.0f;
    for (int i = 0; i < Data->Count; i++) {
        int Index = Order[i];
        TotalLoss += trainStep(Net, Data->Images + (size_t)Index * (size_t)Data->ImageSize,
                               Data->Labels[Index], LearningRate);
    }

    free(Order);
    return TotalLoss / (float)Data->Count;
}
