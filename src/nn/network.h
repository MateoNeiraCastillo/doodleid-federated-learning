#ifndef NETWORK_H
#define NETWORK_H

typedef struct {
    int InputSize;
    int HiddenSize;
    int OutputSize;
    int ParamCount;
    float *Params;
    float *Weights1;
    float *Biases1;
    float *Weights2;
    float *Biases2;
    float *Hidden;
    float *Output;
    float *HiddenDelta;
} Network;

Network *createNetwork(int InputSize, int HiddenSize, int OutputSize);
void freeNetwork(Network *Net);
void predict(Network *Net, const float *Input, float *Probabilities);
int argmax(const float *Values, int Count);
float trainStep(Network *Net, const float *Input, int Label, float LearningRate);
int saveNetwork(const Network *Net, const char *Path);
int loadNetwork(Network *Net, const char *Path);

#endif
