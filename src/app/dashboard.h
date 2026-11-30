#ifndef DASHBOARD_H
#define DASHBOARD_H

#define DASHBOARD_MAX_LAPTOPS 12
#define DASHBOARD_TEXT_SIZE 64

typedef enum {
    PHASE_WAITING,
    PHASE_TRAINING,
    PHASE_FINISHED
} DashboardPhase;

typedef struct {
    int Id;
    int IsConnected;
    char Ip[DASHBOARD_TEXT_SIZE];
    char People[DASHBOARD_TEXT_SIZE];
} LaptopView;

typedef struct {
    DashboardPhase Phase;
    int ExpectedLaptops;
    int LaptopCount;
    LaptopView Laptops[DASHBOARD_MAX_LAPTOPS];
} DashboardView;

typedef void (*SnapshotFunction)(void *Context, DashboardView *View);

void runDashboard(SnapshotFunction Snapshot, void *Context);

#endif
