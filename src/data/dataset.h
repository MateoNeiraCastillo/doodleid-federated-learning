#ifndef DATASET_H
#define DATASET_H

typedef struct {
    int ImageSize;
    int Count;
    int Capacity;
    float *Images;
    int *Labels;
} Dataset;

Dataset *createDataset(int ImageSize, int Capacity);
void freeDataset(Dataset *Data);
int loadQuickDraw(Dataset *Data, const char *Path, int Label, int Skip, int Count);

#endif
