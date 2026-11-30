#include "dashboard.h"

#include "canvas.h"
#include "raylib.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 720
#define MESSAGE_TRAVEL_SECONDS 0.6f
#define PREDICTION_INTERVAL 0.1
#define PULSE_STAGE_SECONDS 0.6
#define DOODLE_SIDE 28
#define ZONE_SIDE 7
#define ZONES_PER_ROW (DOODLE_SIDE / ZONE_SIDE)
#define ZONE_COUNT (ZONES_PER_ROW * ZONES_PER_ROW)
#define VISIBLE_HIDDEN 24
#define MAX_VISIBLE_PEOPLE 12
#define MIN_VISIBLE_SIGNAL 0.08f
#define PULSE_THRESHOLD 0.3f
#define INPUT_X 440.0f
#define HIDDEN_X 760.0f
#define OUTPUT_X 1060.0f
#define LAYER_TOP 180.0f
#define LAYER_HEIGHT 440.0f

static const Color ServerColor = { 127, 119, 221, 255 };
static const Color WaitingFill = { 250, 225, 225, 255 };
static const Color TrainingNode = { 226, 75, 74, 255 };
static const Color FinishedNode = { 29, 158, 117, 255 };
static const Color ModelColor = { 239, 159, 39, 255 };
static const Color UpdateColor = { 29, 158, 117, 255 };
static const Color GridColor = { 225, 225, 225, 255 };
static const Color NeonBackground = { 20, 19, 43, 255 };
static const Color NeonAmber = { 239, 159, 39, 255 };
static const Color NeonBlue = { 55, 138, 221, 255 };
static const Color NeonMint = { 93, 202, 165, 255 };
static const Color NeonLavender = { 175, 169, 236, 255 };
static const Color NeuronOff = { 68, 68, 65, 255 };
static const Color SoftText = { 180, 178, 169, 255 };

typedef struct {
    Canvas Board;
    int IsReady;
    int IsDirty;
    int HasPrediction;
    double LastPrediction;
    double PulseStart;
    float *Doodle;
    float *Probabilities;
    float *Hidden;
    float Zones[ZONE_COUNT];
    int Picked[VISIBLE_HIDDEN];
    int PickedCount;
    float ZoneSignal[ZONE_COUNT][VISIBLE_HIDDEN];
    float OutputSignal[VISIBLE_HIDDEN][MAX_VISIBLE_PEOPLE];
} RecognizeState;

static void drawCentered(const char *Text, float X, float Y, int Size, Color Tint)
{
    DrawText(Text, (int)X - MeasureText(Text, Size) / 2, (int)Y, Size, Tint);
}

static Vector2 lerpPoint(Vector2 From, Vector2 To, float Progress)
{
    return (Vector2){ From.x + (To.x - From.x) * Progress, From.y + (To.y - From.y) * Progress };
}

static Color mixColor(Color From, Color To, float Amount)
{
    float T = fminf(fmaxf(Amount, 0.0f), 1.0f);
    return (Color){
        (unsigned char)((float)From.r + ((float)To.r - (float)From.r) * T),
        (unsigned char)((float)From.g + ((float)To.g - (float)From.g) * T),
        (unsigned char)((float)From.b + ((float)To.b - (float)From.b) * T),
        255
    };
}

static int argmax(const float *Values, int Count)
{
    int Best = 0;
    for (int i = 1; i < Count; i++) {
        if (Values[i] > Values[Best]) {
            Best = i;
        }
    }
    return Best;
}

static void drawHeader(const DashboardView *View, const char *Status, Color StatusColor)
{
    DrawText("DoodleID", 60, 40, 48, DARKBLUE);
    DrawText(Status, 60, 100, 28, StatusColor);

    if (View->Phase == PHASE_WAITING || View->Phase == PHASE_RECOGNIZING
        || View->RoundCount <= 0) {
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

static void freeRecognizeState(RecognizeState *State)
{
    if (State->IsReady) {
        freeCanvas(&State->Board);
    }

    free(State->Doodle);
    free(State->Probabilities);
    free(State->Hidden);
    memset(State, 0, sizeof(*State));
}

static int createRecognizeState(RecognizeState *State, const Recognizer *Brain)
{
    memset(State, 0, sizeof(*State));

    if (Brain == NULL || Brain->Model == NULL
        || Brain->Model->InputSize != DOODLE_SIDE * DOODLE_SIDE) {
        return -1;
    }

    State->Doodle = malloc(sizeof(float) * (size_t)Brain->Model->InputSize);
    State->Probabilities = malloc(sizeof(float) * (size_t)Brain->Model->OutputSize);
    State->Hidden = malloc(sizeof(float) * (size_t)Brain->Model->HiddenSize);

    if (State->Doodle == NULL || State->Probabilities == NULL || State->Hidden == NULL
        || createCanvas(&State->Board, 60.0f, 220.0f) != 0) {
        freeRecognizeState(State);
        return -1;
    }

    State->PulseStart = -100.0;
    State->IsReady = 1;
    return 0;
}

static void computeZones(RecognizeState *State)
{
    for (int i = 0; i < ZONE_COUNT; i++) {
        int Top = (i / ZONES_PER_ROW) * ZONE_SIDE;
        int Left = (i % ZONES_PER_ROW) * ZONE_SIDE;
        float Sum = 0.0f;

        for (int Row = Top; Row < Top + ZONE_SIDE; Row++) {
            for (int Column = Left; Column < Left + ZONE_SIDE; Column++) {
                Sum += State->Doodle[Row * DOODLE_SIDE + Column];
            }
        }

        State->Zones[i] = Sum / (float)(ZONE_SIDE * ZONE_SIDE);
    }
}

static void pickActiveHidden(RecognizeState *State, const Network *Model)
{
    int Count = Model->HiddenSize < VISIBLE_HIDDEN ? Model->HiddenSize : VISIBLE_HIDDEN;
    State->PickedCount = 0;

    for (int k = 0; k < Count; k++) {
        int Best = -1;

        for (int i = 0; i < Model->HiddenSize; i++) {
            int IsPicked = 0;
            for (int j = 0; j < State->PickedCount; j++) {
                IsPicked |= State->Picked[j] == i;
            }

            if (!IsPicked && (Best < 0 || State->Hidden[i] > State->Hidden[Best])) {
                Best = i;
            }
        }

        State->Picked[State->PickedCount] = Best;
        State->PickedCount++;
    }

    for (int i = 1; i < State->PickedCount; i++) {
        int Value = State->Picked[i];
        int j = i - 1;
        while (j >= 0 && State->Picked[j] > Value) {
            State->Picked[j + 1] = State->Picked[j];
            j--;
        }
        State->Picked[j + 1] = Value;
    }
}

static void computeSignals(RecognizeState *State, const Recognizer *Brain)
{
    const Network *Model = Brain->Model;
    int Visible = Brain->PeopleCount < MAX_VISIBLE_PEOPLE ? Brain->PeopleCount : MAX_VISIBLE_PEOPLE;

    for (int i = 0; i < ZONE_COUNT; i++) {
        int Top = (i / ZONES_PER_ROW) * ZONE_SIDE;
        int Left = (i % ZONES_PER_ROW) * ZONE_SIDE;

        for (int k = 0; k < State->PickedCount; k++) {
            const float *Row = Model->Weights1 + State->Picked[k] * Model->InputSize;
            float Signal = 0.0f;

            for (int Y = Top; Y < Top + ZONE_SIDE; Y++) {
                for (int X = Left; X < Left + ZONE_SIDE; X++) {
                    int Pixel = Y * DOODLE_SIDE + X;
                    Signal += State->Doodle[Pixel] * Row[Pixel];
                }
            }

            State->ZoneSignal[i][k] = Signal;
        }
    }

    for (int k = 0; k < State->PickedCount; k++) {
        int Neuron = State->Picked[k];

        for (int j = 0; j < Visible; j++) {
            State->OutputSignal[k][j] = State->Hidden[Neuron]
                                      * Model->Weights2[j * Model->HiddenSize + Neuron];
        }
    }
}

static void updateRecognizer(RecognizeState *State, const Recognizer *Brain)
{
    if (paintCanvas(&State->Board)) {
        State->IsDirty = 1;
    }

    if (IsKeyPressed(KEY_C)) {
        clearCanvas(&State->Board);
        State->IsDirty = 0;
        State->HasPrediction = 0;
    }

    if (!State->IsDirty || GetTime() - State->LastPrediction < PREDICTION_INTERVAL) {
        return;
    }

    State->LastPrediction = GetTime();
    State->IsDirty = 0;

    if (readCanvasDoodle(&State->Board, State->Doodle) != 0) {
        State->HasPrediction = 0;
        return;
    }

    predict(Brain->Model, State->Doodle, State->Probabilities);
    memcpy(State->Hidden, Brain->Model->Hidden, sizeof(float) * (size_t)Brain->Model->HiddenSize);
    computeZones(State);
    pickActiveHidden(State, Brain->Model);
    computeSignals(State, Brain);
    State->HasPrediction = 1;

    if (GetTime() - State->PulseStart > 2.0 * PULSE_STAGE_SECONDS) {
        State->PulseStart = GetTime();
    }
}

static Vector2 inputPosition(int Index)
{
    return (Vector2){ INPUT_X, LAYER_TOP + LAYER_HEIGHT * (float)Index / (float)(ZONE_COUNT - 1) };
}

static Vector2 hiddenPosition(int Index, int Count)
{
    float Fraction = Count > 1 ? (float)Index / (float)(Count - 1) : 0.5f;
    return (Vector2){ HIDDEN_X, LAYER_TOP + LAYER_HEIGHT * Fraction };
}

static Vector2 outputPosition(int Index, int Count)
{
    float Fraction = Count > 1 ? (float)Index / (float)(Count - 1) : 0.5f;
    return (Vector2){ OUTPUT_X, LAYER_TOP + 40.0f + (LAYER_HEIGHT - 80.0f) * Fraction };
}

static void drawNeuron(Vector2 Position, float Level, Color On, float Radius)
{
    float Clamped = fminf(fmaxf(Level, 0.0f), 1.0f);

    if (Clamped > 0.05f) {
        DrawCircleV(Position, Radius * (1.6f + 1.4f * Clamped), Fade(On, 0.12f + 0.2f * Clamped));
    }

    DrawCircleV(Position, Radius, mixColor(NeuronOff, On, Clamped));
}

static void drawConnection(Vector2 From, Vector2 To, float Signal, float Max)
{
    if (Max <= 0.0f) {
        return;
    }

    float Strength = fabsf(Signal) / Max;
    if (Strength < MIN_VISIBLE_SIGNAL) {
        return;
    }

    Color Base = Signal > 0.0f ? NeonAmber : NeonBlue;
    DrawLineEx(From, To, 1.0f + 3.0f * Strength, Fade(Base, 0.15f + 0.75f * Strength));
}

static float maxAbsolute(const float *Values, int Count)
{
    float Max = 0.0f;
    for (int i = 0; i < Count; i++) {
        Max = fmaxf(Max, fabsf(Values[i]));
    }
    return Max;
}

static void drawPulses(const RecognizeState *State, int Visible, float MaxZone, float MaxOutput)
{
    double Age = GetTime() - State->PulseStart;
    if (Age < 0.0 || Age >= 2.0 * PULSE_STAGE_SECONDS) {
        return;
    }

    int IsFirstStage = Age < PULSE_STAGE_SECONDS;
    float Progress = (float)((IsFirstStage ? Age : Age - PULSE_STAGE_SECONDS) / PULSE_STAGE_SECONDS);

    for (int k = 0; k < State->PickedCount; k++) {
        Vector2 Hidden = hiddenPosition(k, State->PickedCount);

        if (IsFirstStage) {
            for (int i = 0; i < ZONE_COUNT; i++) {
                float Strength = MaxZone > 0.0f ? State->ZoneSignal[i][k] / MaxZone : 0.0f;
                if (Strength > PULSE_THRESHOLD) {
                    DrawCircleV(lerpPoint(inputPosition(i), Hidden, Progress),
                                3.0f + 2.0f * Strength, Fade(NeonAmber, 0.9f));
                }
            }
        } else {
            for (int j = 0; j < Visible; j++) {
                float Strength = MaxOutput > 0.0f ? State->OutputSignal[k][j] / MaxOutput : 0.0f;
                if (Strength > PULSE_THRESHOLD) {
                    DrawCircleV(lerpPoint(Hidden, outputPosition(j, Visible), Progress),
                                3.0f + 2.0f * Strength, Fade(NeonMint, 0.9f));
                }
            }
        }
    }
}

static void drawRecognizer(const RecognizeState *State, const Recognizer *Brain)
{
    int Visible = Brain->PeopleCount < MAX_VISIBLE_PEOPLE ? Brain->PeopleCount : MAX_VISIBLE_PEOPLE;
    int Winner = argmax(State->Probabilities, Brain->PeopleCount);
    float MaxZone = State->HasPrediction
                  ? maxAbsolute(&State->ZoneSignal[0][0], ZONE_COUNT * VISIBLE_HIDDEN) : 0.0f;
    float MaxOutput = State->HasPrediction
                    ? maxAbsolute(&State->OutputSignal[0][0], VISIBLE_HIDDEN * MAX_VISIBLE_PEOPLE) : 0.0f;
    float MaxHidden = 0.0f;

    if (State->HasPrediction) {
        for (int k = 0; k < State->PickedCount; k++) {
            MaxHidden = fmaxf(MaxHidden, State->Hidden[State->Picked[k]]);
        }
    }

    DrawText("DoodleID", 60, 40, 48, NeonLavender);
    DrawText("Draw your doodle - press C to clear", 60, 100, 22, SoftText);

    if (State->HasPrediction) {
        const char *Result = TextFormat("You are %s - %.0f%%", Brain->Names[Winner],
                                        100.0f * State->Probabilities[Winner]);
        DrawText(Result, 1220 - MeasureText(Result, 40), 50, 40, NeonMint);

        for (int i = 0; i < ZONE_COUNT; i++) {
            for (int k = 0; k < State->PickedCount; k++) {
                drawConnection(inputPosition(i), hiddenPosition(k, State->PickedCount),
                               State->ZoneSignal[i][k], MaxZone);
            }
        }

        for (int k = 0; k < State->PickedCount; k++) {
            for (int j = 0; j < Visible; j++) {
                drawConnection(hiddenPosition(k, State->PickedCount), outputPosition(j, Visible),
                               State->OutputSignal[k][j], MaxOutput);
            }
        }

        drawPulses(State, Visible, MaxZone, MaxOutput);
    } else {
        DrawText("Draw something!", 1220 - MeasureText("Draw something!", 40), 50, 40, SoftText);
    }

    for (int i = 0; i < ZONE_COUNT; i++) {
        float Level = State->HasPrediction ? State->Zones[i] * 2.0f : 0.0f;
        drawNeuron(inputPosition(i), Level, NeonAmber, 8.0f);
    }

    for (int k = 0; k < VISIBLE_HIDDEN; k++) {
        float Level = State->HasPrediction && MaxHidden > 0.0f
                    ? State->Hidden[State->Picked[k]] / MaxHidden : 0.0f;
        drawNeuron(hiddenPosition(k, VISIBLE_HIDDEN), Level, NeonAmber, 8.0f);
    }

    for (int j = 0; j < Visible; j++) {
        int IsWinner = State->HasPrediction && j == Winner;
        float Probability = State->HasPrediction ? State->Probabilities[j] : 0.0f;
        Vector2 Position = outputPosition(j, Visible);

        drawNeuron(Position, Probability, NeonMint, IsWinner ? 14.0f : 10.0f);
        DrawText(TextFormat("%s %.0f%%", Brain->Names[j], 100.0f * Probability),
                 (int)Position.x + 26, (int)Position.y - 9, IsWinner ? 22 : 18,
                 IsWinner ? RAYWHITE : SoftText);
    }

    DrawText("Your doodle", 60, 195, 16, SoftText);
    drawCanvas(&State->Board);

    drawCentered("Input", INPUT_X, 650.0f, 16, SoftText);
    drawCentered("Hidden", HIDDEN_X, 650.0f, 16, SoftText);
    drawCentered("Output", OUTPUT_X, 650.0f, 16, SoftText);
}

void runDashboard(SnapshotFunction Snapshot, void *Context, const Recognizer *Brain)
{
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "DoodleID");
    SetTargetFPS(60);

    RecognizeState State;
    int CanRecognize = createRecognizeState(&State, Brain) == 0;
    int IsRecognizing = 0;
    DashboardView View;

    while (!WindowShouldClose()) {
        Snapshot(Context, &View);

        if (View.Phase == PHASE_RECOGNIZING) {
            IsRecognizing = CanRecognize;
        } else if (View.Phase == PHASE_FINISHED && CanRecognize && IsKeyPressed(KEY_SPACE)) {
            IsRecognizing = 1;
        }

        if (IsRecognizing) {
            updateRecognizer(&State, Brain);
        }

        BeginDrawing();
        ClearBackground(IsRecognizing ? NeonBackground : RAYWHITE);

        if (IsRecognizing) {
            drawRecognizer(&State, Brain);
        } else {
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
                if (CanRecognize) {
                    DrawText("Press SPACE to recognize doodles", 760, 120, 20, DARKGREEN);
                }
                break;
            case PHASE_RECOGNIZING:
                drawHeader(&View, "Could not start the recognizer", MAROON);
                break;
            }
        }

        EndDrawing();
    }

    freeRecognizeState(&State);
    CloseWindow();
}
