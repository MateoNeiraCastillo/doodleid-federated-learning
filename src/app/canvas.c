#include "canvas.h"

#include "dataset.h"

#include <stddef.h>

#define BRUSH_RADIUS 9.0f

int createCanvas(Canvas *Board, float X, float Y)
{
    Board->Texture = LoadRenderTexture(CANVAS_SIZE, CANVAS_SIZE);
    if (Board->Texture.id == 0) {
        return -1;
    }

    Board->Area = (Rectangle){ X, Y, CANVAS_SIZE, CANVAS_SIZE };
    Board->LastPoint = (Vector2){ 0.0f, 0.0f };
    Board->WasDrawing = 0;
    clearCanvas(Board);
    return 0;
}

void freeCanvas(Canvas *Board)
{
    UnloadRenderTexture(Board->Texture);
}

void clearCanvas(Canvas *Board)
{
    BeginTextureMode(Board->Texture);
    ClearBackground(WHITE);
    EndTextureMode();
}

int paintCanvas(Canvas *Board)
{
    Vector2 Mouse = GetMousePosition();
    Vector2 Point = { Mouse.x - Board->Area.x, Mouse.y - Board->Area.y };
    int IsDrawing = IsMouseButtonDown(MOUSE_BUTTON_LEFT)
                 && CheckCollisionPointRec(Mouse, Board->Area);

    if (IsDrawing) {
        BeginTextureMode(Board->Texture);
        DrawCircleV(Point, BRUSH_RADIUS, BLACK);
        if (Board->WasDrawing) {
            DrawLineEx(Board->LastPoint, Point, BRUSH_RADIUS * 2.0f, BLACK);
        }
        EndTextureMode();
        Board->LastPoint = Point;
    }

    Board->WasDrawing = IsDrawing;
    return IsDrawing;
}

void drawCanvas(const Canvas *Board)
{
    DrawTextureRec(Board->Texture.texture,
                   (Rectangle){ 0, 0, CANVAS_SIZE, -CANVAS_SIZE },
                   (Vector2){ Board->Area.x, Board->Area.y }, WHITE);
    DrawRectangleLinesEx(Board->Area, 2, DARKGRAY);
}

int readCanvasDoodle(const Canvas *Board, float *Doodle)
{
    static unsigned char Ink[CANVAS_SIZE * CANVAS_SIZE];

    Image Picture = LoadImageFromTexture(Board->Texture.texture);
    if (Picture.data == NULL) {
        return -1;
    }

    ImageFlipVertical(&Picture);
    Color *Pixels = LoadImageColors(Picture);
    UnloadImage(Picture);

    if (Pixels == NULL) {
        return -1;
    }

    for (int i = 0; i < CANVAS_SIZE * CANVAS_SIZE; i++) {
        Ink[i] = (unsigned char)(255 - Pixels[i].r);
    }

    UnloadImageColors(Pixels);
    return centerDoodle(Ink, CANVAS_SIZE, Doodle);
}
