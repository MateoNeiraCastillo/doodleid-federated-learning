#include "dataset.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
