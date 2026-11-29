#include "dataset.h"
#include "network.h"

#include <stdio.h>
#include <stdlib.h>

#define IMAGE_SIZE 784
#define HIDDEN_SIZE 128
#define CATEGORY_COUNT 8
#define TRAIN_PER_CATEGORY 1000
#define TEST_PER_CATEGORY 200
#define EPOCHS 5
#define LEARNING_RATE 0.01f

static const char *CategoryNames[CATEGORY_COUNT] = {
    "star", "house", "umbrella", "lightning",
    "fish", "eyeglasses", "mushroom", "envelope"
};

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

static float evaluate(Network *Net, const Dataset *Data)
{
    float Probabilities[CATEGORY_COUNT];
    int Correct = 0;

    for (int i = 0; i < Data->Count; i++) {
        const float *Image = Data->Images + (size_t)i * IMAGE_SIZE;
        predict(Net, Image, Probabilities);

        if (argmax(Probabilities, CATEGORY_COUNT) == Data->Labels[i]) {
            Correct++;
        }
    }

    return (float)Correct / (float)Data->Count;
}

static int loadAll(Dataset *Train, Dataset *Test)
{
    char Path[256];

    for (int i = 0; i < CATEGORY_COUNT; i++) {
        snprintf(Path, sizeof(Path), "data/quickdraw/%s.npy", CategoryNames[i]);

        if (loadQuickDraw(Train, Path, i, 0, TRAIN_PER_CATEGORY) != 0
            || loadQuickDraw(Test, Path, i, TRAIN_PER_CATEGORY, TEST_PER_CATEGORY) != 0) {
            fprintf(stderr, "Could not load %s\n", Path);
            return -1;
        }
    }

    return 0;
}

int main(void)
{
    srand(42);

    Dataset *Train = createDataset(IMAGE_SIZE, CATEGORY_COUNT * TRAIN_PER_CATEGORY);
    Dataset *Test = createDataset(IMAGE_SIZE, CATEGORY_COUNT * TEST_PER_CATEGORY);
    Network *Net = createNetwork(IMAGE_SIZE, HIDDEN_SIZE, CATEGORY_COUNT);
    int *Order = malloc(sizeof(int) * CATEGORY_COUNT * TRAIN_PER_CATEGORY);
    int Status = 1;

    if (Train == NULL || Test == NULL || Net == NULL || Order == NULL) {
        fprintf(stderr, "Out of memory\n");
        goto Cleanup;
    }

    if (loadAll(Train, Test) != 0) {
        goto Cleanup;
    }

    printf("Loaded %d training and %d test doodles\n", Train->Count, Test->Count);
    printf("Before training: test accuracy %.1f%%\n", 100.0f * evaluate(Net, Test));

    for (int i = 0; i < Train->Count; i++) {
        Order[i] = i;
    }

    for (int Epoch = 1; Epoch <= EPOCHS; Epoch++) {
        shuffle(Order, Train->Count);

        float TotalLoss = 0.0f;
        for (int i = 0; i < Train->Count; i++) {
            int Index = Order[i];
            const float *Image = Train->Images + (size_t)Index * IMAGE_SIZE;
            TotalLoss += trainStep(Net, Image, Train->Labels[Index], LEARNING_RATE);
        }

        printf("Epoch %d: loss %.4f, test accuracy %.1f%%\n",
               Epoch, TotalLoss / (float)Train->Count, 100.0f * evaluate(Net, Test));
    }

    Status = 0;

Cleanup:
    free(Order);
    freeNetwork(Net);
    freeDataset(Train);
    freeDataset(Test);
    return Status;
}
