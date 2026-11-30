#ifndef CANVAS_H
#define CANVAS_H

#include "raylib.h"

#define CANVAS_SIZE 280

typedef struct {
    RenderTexture2D Texture;
    Rectangle Area;
    Vector2 LastPoint;
    int WasDrawing;
} Canvas;

int createCanvas(Canvas *Board, float X, float Y);
void freeCanvas(Canvas *Board);
void clearCanvas(Canvas *Board);
void paintCanvas(Canvas *Board);
void drawCanvas(const Canvas *Board);
int readCanvasDoodle(const Canvas *Board, float *Doodle);

#endif
