#include "canvas.h"
#include "dataset.h"
#include "raylib.h"

#include <stdio.h>
#include <stdlib.h>

#define MARGIN 40
#define WINDOW_WIDTH (CANVAS_SIZE + 2 * MARGIN)
#define WINDOW_HEIGHT (CANVAS_SIZE + 2 * MARGIN + 60)
#define PEOPLE_PER_LAPTOP 2
#define DOODLES_PER_PERSON 15
#define MAX_NAME_LENGTH 31
#define DOODLE_SIZE 784
#define DOODLES_PATH "data/doodles.bin"
#define PEOPLE_PATH "data/people.txt"
#define DATA_FOLDER "data"

typedef enum {
    STAGE_NAME,
    STAGE_DRAW,
    STAGE_DONE
} Stage;

static int saveDoodle(const Canvas *Board, int Label)
{
    float Doodle[DOODLE_SIZE];

    if (readCanvasDoodle(Board, Doodle) != 0) {
        return -1;
    }

    return appendDoodle(DOODLES_PATH, Label, Doodle, DOODLE_SIZE);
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

    if (ensureFolder(DATA_FOLDER) != 0) {
        fprintf(stderr, "Could not create the %s folder\n", DATA_FOLDER);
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

    Canvas Board;
    if (createCanvas(&Board, MARGIN, MARGIN) != 0) {
        CloseWindow();
        fprintf(stderr, "Could not create the canvas\n");
        return 1;
    }

    while (!WindowShouldClose()) {
        int Label = FirstLabel + PersonIndex;

        if (Current == STAGE_NAME) {
            typeName(Name, &NameLength);

            if (IsKeyPressed(KEY_ENTER) && NameLength > 0) {
                if (appendPerson(PEOPLE_PATH, Label, Name) == 0) {
                    Current = STAGE_DRAW;
                    DoodleCount = 0;
                    Message = "";
                    clearCanvas(&Board);
                } else {
                    Message = "Could not save the name";
                }
            }
        } else if (Current == STAGE_DRAW) {
            paintCanvas(&Board);

            if (IsKeyPressed(KEY_C)) {
                clearCanvas(&Board);
            }

            if (IsKeyPressed(KEY_ENTER)) {
                if (saveDoodle(&Board, Label) == 0) {
                    DoodleCount++;
                    Message = "";
                    clearCanvas(&Board);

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
            drawCanvas(&Board);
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

    freeCanvas(&Board);
    CloseWindow();
    return 0;
}
