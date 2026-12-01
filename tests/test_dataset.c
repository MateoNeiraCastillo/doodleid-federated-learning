#include "check.h"
#include "dataset.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CANVAS_SIZE 280
#define DOODLE_SIDE 28
#define IMAGE_SIZE (DOODLE_SIDE * DOODLE_SIDE)
#define BORDER 4
#define TEST_FILE "test_doodles.bin"
#define TEST_FOLDER "test_folder"

static void drawSquare(unsigned char *Ink, int Left, int Top, int Side)
{
    memset(Ink, 0, CANVAS_SIZE * CANVAS_SIZE);
    for (int i = Top; i < Top + Side; i++) {
        memset(Ink + i * CANVAS_SIZE + Left, 255, (size_t)Side);
    }
}

static int testEmptyCanvas(void)
{
    static unsigned char Ink[CANVAS_SIZE * CANVAS_SIZE];
    float Output[IMAGE_SIZE];

    memset(Ink, 0, sizeof(Ink));
    CHECK(centerDoodle(Ink, CANVAS_SIZE, Output) != 0, "accepted an empty canvas");
    return 0;
}

static int testCentering(void)
{
    static unsigned char Ink[CANVAS_SIZE * CANVAS_SIZE];
    float Small[IMAGE_SIZE];
    float Big[IMAGE_SIZE];

    drawSquare(Ink, 0, 0, 40);
    CHECK(centerDoodle(Ink, CANVAS_SIZE, Small) == 0, "could not center the small square");

    drawSquare(Ink, 40, 40, 200);
    CHECK(centerDoodle(Ink, CANVAS_SIZE, Big) == 0, "could not center the big square");

    for (int i = 0; i < IMAGE_SIZE; i++) {
        CHECK(fabsf(Small[i] - Big[i]) < 1e-5f, "position or size changed the result");
    }

    for (int i = 0; i < DOODLE_SIDE; i++) {
        for (int j = 0; j < DOODLE_SIDE; j++) {
            int IsBorder = i < BORDER || i >= DOODLE_SIDE - BORDER
                        || j < BORDER || j >= DOODLE_SIDE - BORDER;
            float Expected = IsBorder ? 0.0f : 1.0f;
            CHECK(fabsf(Small[i * DOODLE_SIDE + j] - Expected) < 1e-5f, "square is not centered");
        }
    }

    return 0;
}

static int testSaveAndLoad(void)
{
    float First[IMAGE_SIZE];
    float Second[IMAGE_SIZE];

    for (int i = 0; i < IMAGE_SIZE; i++) {
        First[i] = (float)(i % 256) / 255.0f;
        Second[i] = 1.0f - First[i];
    }

    remove(TEST_FILE);
    int IsSaved = appendDoodle(TEST_FILE, 2, First, IMAGE_SIZE) == 0
               && appendDoodle(TEST_FILE, 3, Second, IMAGE_SIZE) == 0;

    Dataset *Data = createDataset(IMAGE_SIZE, 10);
    int IsLoaded = Data != NULL && loadDoodles(Data, TEST_FILE) == 0;
    remove(TEST_FILE);

    if (!IsSaved || !IsLoaded) {
        freeDataset(Data);
        CHECK(0, "could not save and load doodles");
    }

    int IsSame = Data->Count == 2 && Data->Labels[0] == 2 && Data->Labels[1] == 3;
    for (int i = 0; i < IMAGE_SIZE && IsSame; i++) {
        IsSame = fabsf(Data->Images[i] - First[i]) < 1.0f / 255.0f
              && fabsf(Data->Images[IMAGE_SIZE + i] - Second[i]) < 1.0f / 255.0f;
    }

    freeDataset(Data);
    CHECK(IsSame, "loaded doodles are different from the saved ones");
    return 0;
}

static int testValidation(void)
{
    CHECK(appendPerson(TEST_FILE, 0, "") != 0, "accepted an empty name");
    CHECK(appendPerson(TEST_FILE, -1, "ana") != 0, "accepted a negative label");

    rmdir(TEST_FOLDER);
    int IsCreated = ensureFolder(TEST_FOLDER) == 0;
    int IsReused = ensureFolder(TEST_FOLDER) == 0;
    rmdir(TEST_FOLDER);

    CHECK(IsCreated, "could not create a folder");
    CHECK(IsReused, "failed when the folder already exists");
    CHECK(ensureFolder("") != 0, "accepted an empty folder name");
    return 0;
}

int main(void)
{
    int Failures = 0;
    Failures += testEmptyCanvas();
    Failures += testCentering();
    Failures += testSaveAndLoad();
    Failures += testValidation();

    if (Failures == 0) {
        printf("All dataset tests passed\n");
        return 0;
    }

    printf("%d test(s) failed\n", Failures);
    return 1;
}
