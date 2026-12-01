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

int centerDoodle(const unsigned char *Ink, int CanvasSize, float *Output);
int appendDoodle(const char *Path, int Label, const float *Image, int ImageSize);
int loadDoodles(Dataset *Data, const char *Path);
int appendPerson(const char *Path, int Label, const char *Name);
int ensureFolder(const char *Path);

#endif
