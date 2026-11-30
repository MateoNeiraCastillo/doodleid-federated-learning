#include "dashboard.h"

#include "raylib.h"

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 720

static void drawLaptopCards(const DashboardView *View)
{
    int IsFinished = View->Phase == PHASE_FINISHED;
    Color ActiveFill = IsFinished ? (Color){ 225, 245, 238, 255 } : (Color){ 250, 225, 225, 255 };
    Color ActiveTitle = IsFinished ? DARKGREEN : MAROON;

    for (int i = 0; i < View->LaptopCount; i++) {
        const LaptopView *Laptop = &View->Laptops[i];
        float X = 60.0f + (float)(i % 2) * 590.0f;
        float Y = 190.0f + (float)(i / 2) * 76.0f;
        Color Fill = Laptop->IsConnected ? ActiveFill : LIGHTGRAY;
        Color Title = Laptop->IsConnected ? ActiveTitle : GRAY;

        DrawRectangleRounded((Rectangle){ X, Y, 560.0f, 62.0f }, 0.3f, 8, Fill);
        DrawText(TextFormat("Laptop %d", Laptop->Id), (int)X + 20, (int)Y + 8, 24, Title);
        DrawText(TextFormat("%s   %s", Laptop->Ip, Laptop->People),
                 (int)X + 20, (int)Y + 38, 16, DARKGRAY);
    }
}

static void drawWaiting(const DashboardView *View)
{
    DrawText("DoodleID", 60, 50, 48, DARKBLUE);
    DrawText(TextFormat("Waiting for laptops: %d of %d connected",
                        View->LaptopCount, View->ExpectedLaptops),
             60, 120, 28, DARKGRAY);
    drawLaptopCards(View);
}

static void drawTraining(const DashboardView *View)
{
    DrawText("DoodleID", 60, 50, 48, DARKBLUE);
    DrawText("Training...", 60, 120, 28, DARKGRAY);
    drawLaptopCards(View);
}

static void drawFinished(const DashboardView *View)
{
    DrawText("DoodleID", 60, 50, 48, DARKBLUE);
    DrawText("Training finished", 60, 120, 28, DARKGREEN);
    drawLaptopCards(View);
}

void runDashboard(SnapshotFunction Snapshot, void *Context)
{
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "DoodleID");
    SetTargetFPS(60);

    DashboardView View;

    while (!WindowShouldClose()) {
        Snapshot(Context, &View);

        BeginDrawing();
        ClearBackground(RAYWHITE);

        switch (View.Phase) {
        case PHASE_WAITING:
            drawWaiting(&View);
            break;
        case PHASE_TRAINING:
            drawTraining(&View);
            break;
        case PHASE_FINISHED:
            drawFinished(&View);
            break;
        }

        EndDrawing();
    }

    CloseWindow();
}
