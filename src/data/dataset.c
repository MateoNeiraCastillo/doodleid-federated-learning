#include "dataset.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define DOODLE_SIDE 28
#define DOODLE_INNER 20
#define INK_THRESHOLD 32

Dataset *createDataset(int ImageSize, int Capacity)
{
    if (ImageSize <= 0 || Capacity <= 0) {
        return NULL;
    }

    Dataset *Data = calloc(1, sizeof(Dataset));
    if (Data == NULL) {
        return NULL;
    }

    Data->ImageSize = ImageSize;
    Data->Capacity = Capacity;
    Data->Images = calloc((size_t)Capacity * (size_t)ImageSize, sizeof(float));
    Data->Labels = calloc((size_t)Capacity, sizeof(int));

    if (Data->Images == NULL || Data->Labels == NULL) {
        freeDataset(Data);
        return NULL;
    }

    return Data;
}

void freeDataset(Dataset *Data)
{
    if (Data == NULL) {
        return;
    }

    free(Data->Images);
    free(Data->Labels);
    free(Data);
}

static int readNpyHeader(FILE *File, long *Rows, long *Columns)
{
    unsigned char Magic[8];
    if (fread(Magic, 1, 8, File) != 8 || memcmp(Magic, "\x93NUMPY", 6) != 0) {
        return -1;
    }

    size_t HeaderLength;
    unsigned char Bytes[4];

    if (Magic[6] == 1) {
        if (fread(Bytes, 1, 2, File) != 2) {
            return -1;
        }
        HeaderLength = (size_t)Bytes[0] | ((size_t)Bytes[1] << 8);
    } else if (Magic[6] == 2 || Magic[6] == 3) {
        if (fread(Bytes, 1, 4, File) != 4) {
            return -1;
        }
        HeaderLength = (size_t)Bytes[0] | ((size_t)Bytes[1] << 8)
                     | ((size_t)Bytes[2] << 16) | ((size_t)Bytes[3] << 24);
    } else {
        return -1;
    }

    char *Header = malloc(HeaderLength + 1);
    if (Header == NULL) {
        return -1;
    }

    if (fread(Header, 1, HeaderLength, File) != HeaderLength) {
        free(Header);
        return -1;
    }
    Header[HeaderLength] = '\0';

    const char *Shape = strstr(Header, "'shape': (");
    int IsValid = strstr(Header, "'descr': '|u1'") != NULL
               && strstr(Header, "'fortran_order': False") != NULL
               && Shape != NULL
               && sscanf(Shape, "'shape': (%ld, %ld)", Rows, Columns) == 2;

    free(Header);
    return IsValid ? 0 : -1;
}

int loadQuickDraw(Dataset *Data, const char *Path, int Label, int Skip, int Count)
{
    if (Data == NULL || Path == NULL || Label < 0 || Skip < 0 || Count <= 0
        || Data->Count + Count > Data->Capacity) {
        return -1;
    }

    FILE *File = fopen(Path, "rb");
    if (File == NULL) {
        return -1;
    }

    long Rows;
    long Columns;
    if (readNpyHeader(File, &Rows, &Columns) != 0
        || Columns != Data->ImageSize
        || (long)Skip + Count > Rows
        || fseek(File, (long)Skip * Columns, SEEK_CUR) != 0) {
        fclose(File);
        return -1;
    }

    unsigned char *Pixels = malloc((size_t)Columns);
    if (Pixels == NULL) {
        fclose(File);
        return -1;
    }

    int StartCount = Data->Count;

    for (int i = 0; i < Count; i++) {
        if (fread(Pixels, 1, (size_t)Columns, File) != (size_t)Columns) {
            Data->Count = StartCount;
            free(Pixels);
            fclose(File);
            return -1;
        }

        float *Image = Data->Images + (size_t)Data->Count * (size_t)Data->ImageSize;
        for (int j = 0; j < Columns; j++) {
            Image[j] = (float)Pixels[j] / 255.0f;
        }

        Data->Labels[Data->Count] = Label;
        Data->Count++;
    }

    free(Pixels);
    fclose(File);
    return 0;
}

int centerDoodle(const unsigned char *Ink, int CanvasSize, float *Output)
{
    if (Ink == NULL || Output == NULL || CanvasSize <= 0) {
        return -1;
    }

    int MinX = CanvasSize;
    int MinY = CanvasSize;
    int MaxX = -1;
    int MaxY = -1;

    for (int i = 0; i < CanvasSize; i++) {
        for (int j = 0; j < CanvasSize; j++) {
            if (Ink[i * CanvasSize + j] > INK_THRESHOLD) {
                if (j < MinX) MinX = j;
                if (j > MaxX) MaxX = j;
                if (i < MinY) MinY = i;
                if (i > MaxY) MaxY = i;
            }
        }
    }

    if (MaxX < 0) {
        return -1;
    }

    int Width = MaxX - MinX + 1;
    int Height = MaxY - MinY + 1;
    int Side = Width > Height ? Width : Height;
    int StartX = MinX - (Side - Width) / 2;
    int StartY = MinY - (Side - Height) / 2;
    int Offset = (DOODLE_SIDE - DOODLE_INNER) / 2;

    memset(Output, 0, sizeof(float) * DOODLE_SIDE * DOODLE_SIDE);

    for (int i = 0; i < DOODLE_INNER; i++) {
        int Top = StartY + i * Side / DOODLE_INNER;
        int Bottom = StartY + (i + 1) * Side / DOODLE_INNER;
        if (Bottom <= Top) {
            Bottom = Top + 1;
        }

        for (int j = 0; j < DOODLE_INNER; j++) {
            int Left = StartX + j * Side / DOODLE_INNER;
            int Right = StartX + (j + 1) * Side / DOODLE_INNER;
            if (Right <= Left) {
                Right = Left + 1;
            }

            float Sum = 0.0f;
            int Count = 0;

            for (int Row = Top; Row < Bottom; Row++) {
                for (int Column = Left; Column < Right; Column++) {
                    Count++;
                    if (Row >= 0 && Row < CanvasSize && Column >= 0 && Column < CanvasSize) {
                        Sum += Ink[Row * CanvasSize + Column];
                    }
                }
            }

            Output[(i + Offset) * DOODLE_SIDE + (j + Offset)] = Sum / (255.0f * (float)Count);
        }
    }

    return 0;
}

int appendDoodle(const char *Path, int Label, const float *Image, int ImageSize)
{
    if (Path == NULL || Image == NULL || Label < 0 || ImageSize <= 0) {
        return -1;
    }

    unsigned char *Bytes = malloc((size_t)ImageSize);
    if (Bytes == NULL) {
        return -1;
    }

    for (int i = 0; i < ImageSize; i++) {
        float Value = fminf(fmaxf(Image[i], 0.0f), 1.0f);
        Bytes[i] = (unsigned char)lroundf(Value * 255.0f);
    }

    FILE *File = fopen(Path, "ab");
    if (File == NULL) {
        free(Bytes);
        return -1;
    }

    int32_t StoredLabel = Label;
    int IsWritten = fwrite(&StoredLabel, sizeof(StoredLabel), 1, File) == 1
                 && fwrite(Bytes, 1, (size_t)ImageSize, File) == (size_t)ImageSize;

    free(Bytes);
    if (fclose(File) != 0 || !IsWritten) {
        return -1;
    }

    return 0;
}

int loadDoodles(Dataset *Data, const char *Path)
{
    if (Data == NULL || Path == NULL) {
        return -1;
    }

    FILE *File = fopen(Path, "rb");
    if (File == NULL) {
        return -1;
    }

    unsigned char *Bytes = malloc((size_t)Data->ImageSize);
    if (Bytes == NULL) {
        fclose(File);
        return -1;
    }

    int StartCount = Data->Count;
    int32_t Label;
    int Status = 0;

    while (fread(&Label, sizeof(Label), 1, File) == 1) {
        if (Label < 0 || Data->Count >= Data->Capacity
            || fread(Bytes, 1, (size_t)Data->ImageSize, File) != (size_t)Data->ImageSize) {
            Status = -1;
            break;
        }

        float *Image = Data->Images + (size_t)Data->Count * (size_t)Data->ImageSize;
        for (int i = 0; i < Data->ImageSize; i++) {
            Image[i] = (float)Bytes[i] / 255.0f;
        }

        Data->Labels[Data->Count] = Label;
        Data->Count++;
    }

    if (Status != 0) {
        Data->Count = StartCount;
    }

    free(Bytes);
    fclose(File);
    return Status;
}

int appendPerson(const char *Path, int Label, const char *Name)
{
    if (Path == NULL || Name == NULL || Label < 0 || Name[0] == '\0') {
        return -1;
    }

    FILE *File = fopen(Path, "a");
    if (File == NULL) {
        return -1;
    }

    int IsWritten = fprintf(File, "%d %s\n", Label, Name) > 0;
    if (fclose(File) != 0 || !IsWritten) {
        return -1;
    }

    return 0;
}

int ensureFolder(const char *Path)
{
    if (Path == NULL || Path[0] == '\0') {
        return -1;
    }

    if (mkdir(Path, 0755) == 0 || errno == EEXIST) {
        return 0;
    }

    return -1;
}
