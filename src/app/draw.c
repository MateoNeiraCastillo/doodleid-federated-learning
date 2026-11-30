#include "dataset.h"
#include "raylib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CANVAS_SIZE 280
#define BRUSH_RADIUS 9.0f
#define MARGIN 40
#define WINDOW_WIDTH (CANVAS_SIZE + 2 * MARGIN)
#define WINDOW_HEIGHT (CANVAS_SIZE + 2 * MARGIN + 60)
#define PEOPLE_PER_LAPTOP 2
#define DOODLES_PER_PERSON 15
#define MAX_NAME_LENGTH 31
#define DOODLE_SIZE 784
#define DOODLES_PATH "data/doodles.bin"
#define PEOPLE_PATH "data/people.txt"

typedef enum {
    STAGE_NAME,
    STAGE_DRAW,
    STAGE_DONE
} Stage;

static void clearCanvas(RenderTexture2D Canvas)
{
    BeginTextureMode(Canvas);
    ClearBackground(WHITE);
    EndTextureMode();
}

static int readInk(RenderTexture2D Canvas, unsigned char *Ink)
{
    Image Picture = LoadImageFromTexture(Canvas.texture);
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
    return 0;
}

static int saveCurrentDoodle(RenderTexture2D Canvas, int Label)
{
    static unsigned char Ink[CANVAS_SIZE * CANVAS_SIZE];
    float Doodle[DOODLE_SIZE];

    if (readInk(Canvas, Ink) != 0 || centerDoodle(Ink, CANVAS_SIZE, Doodle) != 0) {
        return -1;
    }

    return appendDoodle(DOODLES_PATH, Label, Doodle, DOODLE_SIZE);
}

static void paint(RenderTexture2D Canvas, Rectangle Area, Vector2 *LastPoint, int *WasDrawing)
{
    Vector2 Mouse = GetMousePosition();
    Vector2 Point = { Mouse.x - Area.x, Mouse.y - Area.y };
    int IsDrawing = IsMouseButtonDown(MOUSE_BUTTON_LEFT)
                 && CheckCollisionPointRec(Mouse, Area);

    if (IsDrawing) {
        BeginTextureMode(Canvas);
        DrawCircleV(Point, BRUSH_RADIUS, BLACK);
        if (*WasDrawing) {
            DrawLineEx(*LastPoint, Point, BRUSH_RADIUS * 2.0f, BLACK);
        }
        EndTextureMode();
        *LastPoint = Point;
    }

    *WasDrawing = IsDrawing;
}

static void typeName(char *Name, int *Length)
{
    int Key = GetCharPressed();
    while (Key > 0) {
        if (Key >= 32 && Key <= 126 && *Length < MAX_NAME_LENGTH) {
            Name[*Length] = (char)Key;
            (*Length)++;
            Name[*Length] = '\0';
        }
        Key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE) && *Length > 0) {
        (*Length)--;
        Name[*Length] = '\0';
    }
}

int main(int ArgumentCount, char **Arguments)
{
    char *End;
    long Laptop = ArgumentCount == 2 ? strtol(Arguments[1], &End, 10) : 0;

    if (ArgumentCount != 2 || *End != '\0' || Laptop < 1 || Laptop > 64) {
        fprintf(stderr, "Usage: %s <laptop-number>\n", Arguments[0]);
        return 1;
    }

    int FirstLabel = ((int)Laptop - 1) * PEOPLE_PER_LAPTOP;
    Stage Current = STAGE_NAME;
    int PersonIndex = 0;
    int DoodleCount = 0;
    char Name[MAX_NAME_LENGTH + 1] = "";
    int NameLength = 0;
    const char *Message = "";

    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "DoodleID - Draw");
    SetTargetFPS(60);

    RenderTexture2D Canvas = LoadRenderTexture(CANVAS_SIZE, CANVAS_SIZE);
    clearCanvas(Canvas);

    Rectangle Area = { MARGIN, MARGIN, CANVAS_SIZE, CANVAS_SIZE };
    Vector2 LastPoint = { 0.0f, 0.0f };
    int WasDrawing = 0;

    while (!WindowShouldClose()) {
        int Label = FirstLabel + PersonIndex;

        if (Current == STAGE_NAME) {
            typeName(Name, &NameLength);

            if (IsKeyPressed(KEY_ENTER) && NameLength > 0) {
                if (appendPerson(PEOPLE_PATH, Label, Name) == 0) {
                    Current = STAGE_DRAW;
                    DoodleCount = 0;
                    Message = "";
                    clearCanvas(Canvas);
                } else {
                    Message = "Could not save the name";
                }
            }
        } else if (Current == STAGE_DRAW) {
            paint(Canvas, Area, &LastPoint, &WasDrawing);

            if (IsKeyPressed(KEY_C)) {
                clearCanvas(Canvas);
            }

            if (IsKeyPressed(KEY_ENTER)) {
                if (saveCurrentDoodle(Canvas, Label) == 0) {
                    DoodleCount++;
                    Message = "";
                    clearCanvas(Canvas);

                    if (DoodleCount == DOODLES_PER_PERSON) {
                        PersonIndex++;
                        Name[0] = '\0';
                        NameLength = 0;
                        Current = PersonIndex == PEOPLE_PER_LAPTOP ? STAGE_DONE : STAGE_NAME;
                    }
                } else {
                    Message = "Draw something first";
                }
            }
        }

        BeginDrawing();
        ClearBackground(RAYWHITE);

        int TextY = MARGIN + CANVAS_SIZE + 12;

        if (Current == STAGE_NAME) {
            DrawText(TextFormat("Person %d: type your name", PersonIndex + 1),
                     MARGIN, MARGIN, 18, DARKGRAY);
            DrawRectangleLines(MARGIN, MARGIN + 40, CANVAS_SIZE, 36, DARKGRAY);
            DrawText(Name, MARGIN + 8, MARGIN + 48, 20, BLACK);
            DrawText("Press Enter to continue", MARGIN, MARGIN + 90, 14, GRAY);
        } else if (Current == STAGE_DRAW) {
            DrawTextureRec(Canvas.texture,
                           (Rectangle){ 0, 0, CANVAS_SIZE, -CANVAS_SIZE },
                           (Vector2){ MARGIN, MARGIN }, WHITE);
            DrawRectangleLinesEx(Area, 2, DARKGRAY);
            DrawText(TextFormat("%s: doodle %d of %d", Name, DoodleCount + 1, DOODLES_PER_PERSON),
                     MARGIN, 12, 16, DARKGRAY);
            DrawText("Enter to save, C to clear", MARGIN, TextY, 14, GRAY);
        } else {
            DrawText("All doodles saved!", MARGIN, MARGIN, 20, DARKGREEN);
            DrawText("You can close this window", MARGIN, MARGIN + 30, 14, GRAY);
        }

        DrawText(Message, MARGIN, TextY + 22, 14, MAROON);
        EndDrawing();
    }

    UnloadRenderTexture(Canvas);
    CloseWindow();
    return 0;
}
