#include "dataset.h"
#include "network.h"
#include "training.h"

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
    int Status = 1;

    if (Train == NULL || Test == NULL || Net == NULL) {
        fprintf(stderr, "Out of memory\n");
        goto Cleanup;
    }

    if (loadAll(Train, Test) != 0) {
        goto Cleanup;
    }

    printf("Loaded %d training and %d test doodles\n", Train->Count, Test->Count);
    printf("Before training: test accuracy %.1f%%\n", 100.0f * evaluate(Net, Test));

    for (int Epoch = 1; Epoch <= EPOCHS; Epoch++) {
        float Loss = trainEpoch(Net, Train, LEARNING_RATE);
        if (Loss < 0.0f) {
            fprintf(stderr, "Out of memory\n");
            goto Cleanup;
        }

        printf("Epoch %d: loss %.4f, test accuracy %.1f%%\n",
               Epoch, Loss, 100.0f * evaluate(Net, Test));
    }

    Status = 0;

Cleanup:
    freeNetwork(Net);
    freeDataset(Train);
    freeDataset(Test);
    return Status;
}
