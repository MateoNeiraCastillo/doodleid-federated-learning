#include "dashboard.h"

#include "raylib.h"

#include <math.h>

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 720
#define MESSAGE_TRAVEL_SECONDS 0.6f

static const Color ServerColor = { 127, 119, 221, 255 };
static const Color WaitingFill = { 250, 225, 225, 255 };
static const Color TrainingNode = { 226, 75, 74, 255 };
static const Color FinishedNode = { 29, 158, 117, 255 };
static const Color ModelColor = { 239, 159, 39, 255 };
static const Color UpdateColor = { 29, 158, 117, 255 };
static const Color GridColor = { 225, 225, 225, 255 };

static void drawCentered(const char *Text, float X, float Y, int Size, Color Tint)
{
    DrawText(Text, (int)X - MeasureText(Text, Size) / 2, (int)Y, Size, Tint);
}

static Vector2 lerpPoint(Vector2 From, Vector2 To, float Progress)
{
    return (Vector2){ From.x + (To.x - From.x) * Progress, From.y + (To.y - From.y) * Progress };
}

static void drawHeader(const DashboardView *View, const char *Status, Color StatusColor)
{
    DrawText("DoodleID", 60, 40, 48, DARKBLUE);
    DrawText(Status, 60, 100, 28, StatusColor);

    if (View->Phase == PHASE_WAITING || View->RoundCount <= 0) {
        return;
    }

    float Progress = (float)View->HistoryCount / (float)View->RoundCount;
    DrawText(TextFormat("Round %d of %d", View->Round, View->RoundCount), 760, 50, 28, DARKGRAY);
    DrawRectangle(760, 90, 460, 14, GridColor);
    DrawRectangle(760, 90, (int)(460.0f * Progress), 14, ServerColor);
}

static void drawLaptopCards(const DashboardView *View)
{
    for (int i = 0; i < View->LaptopCount; i++) {
        const LaptopView *Laptop = &View->Laptops[i];
        float X = 60.0f + (float)(i % 2) * 590.0f;
        float Y = 190.0f + (float)(i / 2) * 76.0f;
        Color Fill = Laptop->IsConnected ? WaitingFill : LIGHTGRAY;
        Color Title = Laptop->IsConnected ? MAROON : GRAY;

        DrawRectangleRounded((Rectangle){ X, Y, 560.0f, 62.0f }, 0.3f, 8, Fill);
        DrawText(TextFormat("Laptop %d", Laptop->Id), (int)X + 20, (int)Y + 8, 24, Title);
        DrawText(TextFormat("%s   %s", Laptop->Ip, Laptop->People),
                 (int)X + 20, (int)Y + 38, 16, DARKGRAY);
    }
}

static void drawNetworkPanel(const DashboardView *View)
{
    Vector2 Center = { 330.0f, 420.0f };
    float Radius = 210.0f;
    Vector2 Positions[DASHBOARD_MAX_LAPTOPS];
    Color ActiveNode = View->Phase == PHASE_FINISHED ? FinishedNode : TrainingNode;

    for (int i = 0; i < View->LaptopCount; i++) {
        float Angle = -PI / 2.0f + 2.0f * PI * (float)i / (float)View->LaptopCount;
        Positions[i] = (Vector2){ Center.x + Radius * cosf(Angle), Center.y + Radius * sinf(Angle) };
        DrawLineEx(Center, Positions[i], 2.0f, View->Laptops[i].IsConnected ? DARKGRAY : LIGHTGRAY);
    }

    for (int i = 0; i < View->LaptopCount; i++) {
        const LaptopView *Laptop = &View->Laptops[i];
        DrawCircleV(Positions[i], 42.0f, Laptop->IsConnected ? ActiveNode : LIGHTGRAY);
        drawCentered(TextFormat("Laptop %d", Laptop->Id), Positions[i].x, Positions[i].y - 8.0f, 16, WHITE);
        drawCentered(Laptop->People, Positions[i].x, Positions[i].y + 50.0f, 16, DARKGRAY);
    }

    for (int i = 0; i < View->LaptopCount; i++) {
        const LaptopView *Laptop = &View->Laptops[i];
        if (!Laptop->IsConnected) {
            continue;
        }

        if (Laptop->ModelAge >= 0.0f && Laptop->ModelAge < MESSAGE_TRAVEL_SECONDS) {
            float Progress = Laptop->ModelAge / MESSAGE_TRAVEL_SECONDS;
            DrawCircleV(lerpPoint(Center, Positions[i], Progress), 9.0f, ModelColor);
        }

        if (Laptop->UpdateAge >= 0.0f && Laptop->UpdateAge < MESSAGE_TRAVEL_SECONDS) {
            float Progress = Laptop->UpdateAge / MESSAGE_TRAVEL_SECONDS;
            DrawCircleV(lerpPoint(Positions[i], Center, Progress), 9.0f, UpdateColor);
        }
    }

    DrawCircleV(Center, 52.0f, ServerColor);
    drawCentered("Server", Center.x, Center.y - 10.0f, 20, WHITE);

    DrawCircle(80, 690, 7.0f, ModelColor);
    DrawText("MODEL", 94, 682, 16, DARKGRAY);
    DrawCircle(190, 690, 7.0f, UpdateColor);
    DrawText("UPDATE", 204, 682, 16, DARKGRAY);
}

static void drawChart(const DashboardView *View)
{
    Rectangle Plot = { 720.0f, 220.0f, 500.0f, 380.0f };

    DrawText("Accuracy per round", (int)Plot.x, 170, 24, DARKGRAY);

    for (int i = 0; i <= 4; i++) {
        float Y = Plot.y + Plot.height - Plot.height * (float)i / 4.0f;
        DrawLineEx((Vector2){ Plot.x, Y }, (Vector2){ Plot.x + Plot.width, Y }, 1.0f, GridColor);
        DrawText(TextFormat("%d%%", i * 25), (int)Plot.x - 56, (int)Y - 8, 16, GRAY);
    }

    DrawText("Round", (int)(Plot.x + Plot.width) - 50, (int)(Plot.y + Plot.height) + 12, 16, GRAY);

    Vector2 Previous = { 0.0f, 0.0f };
    for (int i = 0; i < View->HistoryCount; i++) {
        float Fraction = View->RoundCount > 1 ? (float)i / (float)(View->RoundCount - 1) : 0.5f;
        Vector2 Point = { Plot.x + Plot.width * Fraction,
                          Plot.y + Plot.height * (1.0f - View->History[i]) };

        if (i > 0) {
            DrawLineEx(Previous, Point, 3.0f, ServerColor);
        }
        DrawCircleV(Point, 5.0f, ServerColor);
        Previous = Point;
    }

    if (View->HistoryCount > 0) {
        float Last = View->History[View->HistoryCount - 1];
        DrawText(TextFormat("%.0f%%", 100.0f * Last), (int)(Plot.x + Plot.width) - 110, 150, 48, ServerColor);
    }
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
            drawHeader(&View, TextFormat("Waiting for laptops: %d of %d connected",
                                         View.LaptopCount, View.ExpectedLaptops), DARKGRAY);
            drawLaptopCards(&View);
            break;
        case PHASE_TRAINING:
            drawHeader(&View, "Training...", DARKGRAY);
            drawNetworkPanel(&View);
            drawChart(&View);
            break;
        case PHASE_FINISHED:
            drawHeader(&View, "Training finished", DARKGREEN);
            drawNetworkPanel(&View);
            drawChart(&View);
            break;
        }

        EndDrawing();
    }

    CloseWindow();
}
