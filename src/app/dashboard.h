#ifndef DASHBOARD_H
#define DASHBOARD_H

#include "network.h"

#define DASHBOARD_MAX_LAPTOPS 12
#define DASHBOARD_MAX_ROUNDS 200
#define DASHBOARD_TEXT_SIZE 64
#define DASHBOARD_NAME_SIZE 32

typedef enum {
    PHASE_WAITING,
    PHASE_TRAINING,
    PHASE_FINISHED,
    PHASE_RECOGNIZING
} DashboardPhase;

typedef struct {
    int Id;
    int IsConnected;
    float ModelAge;
    float UpdateAge;
    char Ip[DASHBOARD_TEXT_SIZE];
    char People[DASHBOARD_TEXT_SIZE];
} LaptopView;

typedef struct {
    DashboardPhase Phase;
    int ExpectedLaptops;
    int LaptopCount;
    int Round;
    int RoundCount;
    int HistoryCount;
    float History[DASHBOARD_MAX_ROUNDS];
    LaptopView Laptops[DASHBOARD_MAX_LAPTOPS];
} DashboardView;

typedef struct {
    Network *Model;
    int PeopleCount;
    char (*Names)[DASHBOARD_NAME_SIZE];
} Recognizer;

typedef void (*SnapshotFunction)(void *Context, DashboardView *View);

void runDashboard(SnapshotFunction Snapshot, void *Context, const Recognizer *Brain);

#endif
