#ifndef TRAINING_H
#define TRAINING_H

#include "dataset.h"
#include "network.h"

float evaluate(Network *Net, const Dataset *Data);
float trainEpoch(Network *Net, const Dataset *Data, float LearningRate);

#endif
