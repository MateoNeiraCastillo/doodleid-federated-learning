#include "network.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(Condition, Message)                       \
    do {                                                \
        if (!(Condition)) {                             \
            fprintf(stderr, "FAIL: %s\n", Message);     \
            return 1;                                   \
        }                                               \
    } while (0)

static float lossOf(Network *Net, const float *Input, int Label, float *Probabilities)
{
    predict(Net, Input, Probabilities);
    return -logf(fmaxf(Probabilities[Label], 1e-7f));
}

static int testRejectsInvalidSizes(void)
{
    CHECK(createNetwork(0, 128, 35) == NULL, "accepted zero inputs");
    CHECK(createNetwork(784, -1, 35) == NULL, "accepted negative hidden size");
    CHECK(createNetwork(784, 128, 0) == NULL, "accepted zero outputs");
    return 0;
}

static int testParamCount(void)
{
    Network *Net = createNetwork(784, 128, 35);
    CHECK(Net != NULL, "could not create network");

    int Count = Net->ParamCount;
    freeNetwork(Net);

    CHECK(Count == 104995, "wrong number of parameters");
    return 0;
}

static int testProbabilitiesSumToOne(void)
{
    Network *Net = createNetwork(16, 8, 4);
    CHECK(Net != NULL, "could not create network");

    float Input[16];
    for (int i = 0; i < 16; i++) {
        Input[i] = (float)rand() / (float)RAND_MAX;
    }

    float Probabilities[4];
    predict(Net, Input, Probabilities);
    freeNetwork(Net);

    float Sum = 0.0f;
    for (int i = 0; i < 4; i++) {
        CHECK(Probabilities[i] >= 0.0f && Probabilities[i] <= 1.0f, "probability out of range");
        Sum += Probabilities[i];
    }

    CHECK(fabsf(Sum - 1.0f) < 1e-5f, "probabilities do not sum to 1");
    return 0;
}

static int testGradientCheck(void)
{
    const int Label = 1;
    const float Rate = 0.01f;
    const float Epsilon = 1e-3f;

    Network *Net = createNetwork(6, 5, 3);
    CHECK(Net != NULL, "could not create network");

    float Input[6];
    for (int i = 0; i < 6; i++) {
        Input[i] = (float)rand() / (float)RAND_MAX;
    }

    float *Saved = malloc((size_t)Net->ParamCount * sizeof(float));
    float *Analytic = malloc((size_t)Net->ParamCount * sizeof(float));
    if (Saved == NULL || Analytic == NULL) {
        free(Saved);
        free(Analytic);
        freeNetwork(Net);
        CHECK(0, "out of memory");
    }

    memcpy(Saved, Net->Params, (size_t)Net->ParamCount * sizeof(float));
    trainStep(Net, Input, Label, Rate);
    for (int i = 0; i < Net->ParamCount; i++) {
        Analytic[i] = (Saved[i] - Net->Params[i]) / Rate;
    }
    memcpy(Net->Params, Saved, (size_t)Net->ParamCount * sizeof(float));

    float Probabilities[3];
    int Mismatches = 0;

    for (int i = 0; i < Net->ParamCount; i++) {
        float Original = Net->Params[i];

        Net->Params[i] = Original + Epsilon;
        float LossPlus = lossOf(Net, Input, Label, Probabilities);

        Net->Params[i] = Original - Epsilon;
        float LossMinus = lossOf(Net, Input, Label, Probabilities);

        Net->Params[i] = Original;

        float Numeric = (LossPlus - LossMinus) / (2.0f * Epsilon);
        float Tolerance = 1e-3f + 0.05f * fmaxf(fabsf(Numeric), fabsf(Analytic[i]));

        if (fabsf(Numeric - Analytic[i]) > Tolerance) {
            Mismatches++;
        }
    }

    free(Saved);
    free(Analytic);
    freeNetwork(Net);

    CHECK(Mismatches == 0, "backpropagation does not match numerical gradient");
    return 0;
}

int main(void)
{
    srand(42);

    int Failures = 0;
    Failures += testRejectsInvalidSizes();
    Failures += testParamCount();
    Failures += testProbabilitiesSumToOne();
    Failures += testGradientCheck();

    if (Failures == 0) {
        printf("All network tests passed\n");
        return 0;
    }

    printf("%d test(s) failed\n", Failures);
    return 1;
}
