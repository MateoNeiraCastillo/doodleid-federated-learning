#include "raylib.h"

#define CANVAS_SIZE 280
#define BRUSH_RADIUS 9.0f
#define MARGIN 40
#define WINDOW_WIDTH (CANVAS_SIZE + 2 * MARGIN)
#define WINDOW_HEIGHT (CANVAS_SIZE + 2 * MARGIN + 40)

static void clearCanvas(RenderTexture2D Canvas)
{
    BeginTextureMode(Canvas);
    ClearBackground(WHITE);
    EndTextureMode();
}

int main(void)
{
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "DoodleID - Draw");
    SetTargetFPS(60);

    RenderTexture2D Canvas = LoadRenderTexture(CANVAS_SIZE, CANVAS_SIZE);
    clearCanvas(Canvas);

    Rectangle Area = { MARGIN, MARGIN, CANVAS_SIZE, CANVAS_SIZE };
    Vector2 LastPoint = { 0.0f, 0.0f };
    int WasDrawing = 0;

    while (!WindowShouldClose()) {
        Vector2 Mouse = GetMousePosition();
        Vector2 Point = { Mouse.x - MARGIN, Mouse.y - MARGIN };
        int IsDrawing = IsMouseButtonDown(MOUSE_BUTTON_LEFT)
                     && CheckCollisionPointRec(Mouse, Area);

        if (IsDrawing) {
            BeginTextureMode(Canvas);
            DrawCircleV(Point, BRUSH_RADIUS, BLACK);
            if (WasDrawing) {
                DrawLineEx(LastPoint, Point, BRUSH_RADIUS * 2.0f, BLACK);
            }
            EndTextureMode();
            LastPoint = Point;
        }
        WasDrawing = IsDrawing;

        if (IsKeyPressed(KEY_C)) {
            clearCanvas(Canvas);
        }

        BeginDrawing();
        ClearBackground(RAYWHITE);
        DrawTextureRec(Canvas.texture,
                       (Rectangle){ 0, 0, CANVAS_SIZE, -CANVAS_SIZE },
                       (Vector2){ MARGIN, MARGIN }, WHITE);
        DrawRectangleLinesEx(Area, 2, DARKGRAY);
        DrawText("Draw with the mouse - press C to clear",
                 MARGIN, MARGIN + CANVAS_SIZE + 15, 14, DARKGRAY);
        EndDrawing();
    }

    UnloadRenderTexture(Canvas);
    CloseWindow();
    return 0;
}
