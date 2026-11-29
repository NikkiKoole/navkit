// widetrack.h - 2-wide track and carts, spike (docs/todo/world/trains-wide.md)
//
// Next to the 1-wide track of trains.c (the minecart gauge), not instead of it.
//
// The centre line runs on cell CORNERS (grid vertices, integer coordinates in cells), so a
// straight covers exactly the two cells either side of it. Track is laid as fixed pieces by a
// turtle: a straight is one cell long, a curve is a quarter circle of radius wideCurveRadius
// about a grid vertex. The pieces become one polyline per line (in cells, with arc length);
// a cart is a distance s along it.
//
// A car rides on two bogies on the line; its body is the chord between them, so on a curve
// the middle cuts inside the curve and the ends swing outside. Which cells a body covers is
// the exact rotated rectangle against cell squares (WideCarCells).
//
// Spike: not saved (cleared on every new world and on load), built by console (`widetrack`)
// or scenario `widetrack-loop`. Walkability is unchanged: people cross freely and a cart
// shoves them aside.
#ifndef WIDETRACK_H
#define WIDETRACK_H

#include <stdbool.h>
#include <stdint.h>

#define WT_MAX_LINES 8
#define WT_MAX_PIECES 512
#define WT_MAX_POINTS 4096
#define WT_MAX_FOOT 2048
#define WT_MAX_ENVELOPE 4096
#define WT_MAX_CARTS 16
#define WT_MAX_CARS 4

typedef enum { WT_STRAIGHT, WT_CURVE } WtPieceKind;

// Headings: 0 east (+x), 1 south (+y, screen down), 2 west, 3 north
typedef struct {
    uint8_t kind;      // WtPieceKind
    int8_t turn;       // curve: +1 right, -1 left
    uint8_t dir;       // heading at the start of the piece
    int16_t x, y;      // start vertex
    int16_t radius;    // curve radius (cells)
    int p0, p1;        // its points in the line's polyline (p0 = start, p1 = end)
} WtPiece;

typedef struct {
    bool active;
    bool closed;       // the turtle came back to where and how it started
    int z;
    WtPiece pieces[WT_MAX_PIECES];
    int pieceCount;
    float ptX[WT_MAX_POINTS], ptY[WT_MAX_POINTS], ptS[WT_MAX_POINTS];   // cells
    int pointCount;
    float length;      // cells
    int16_t footX[WT_MAX_FOOT], footY[WT_MAX_FOOT];   // cells the track covers (2-wide band)
    int footCount;
} WtLine;

typedef struct {
    bool active;
    int line;
    float s;           // the nose of the first car, along the line (cells)
    int dirSign;       // +1: runs toward larger s; -1: back (open lines reverse at their ends)
    int cars;          // coupled cars, 1..WT_MAX_CARS
    float travelled;   // cells, in all (headless stats)
} WtCart;

extern WtLine wtLines[WT_MAX_LINES];
extern WtCart wtCarts[WT_MAX_CARTS];

// Settings (rows in settings.c, group "Experiments/Wide track"; not saved)
extern float wideCartSpeed;     // cells/s
extern int   wideCurveRadius;   // cells: curves laid from now on
extern float wideCarLength;     // cells
extern float wideCarWidth;      // cells
extern float wideCarBogies;     // cells between a car's two bogies
extern float wideCarGap;        // cells along the line between coupled cars
extern bool  wideTrackEnvelope; // draw the cells the cars sweep outside the track

void ClearWideTrack(void);
bool WideTrackAny(void);   // any line or cart: callers skip the rest when false

// Lay a line from vertex (x, y) heading dir: spec is straights and curves, e.g. "6R4R6R4R"
// (a number = that many one-cell straights, R / L = a right / left curve). Returns the line,
// or -1 with err filled (bad spec, off the map, too many points).
int  WideTrackLay(int x, int y, int z, int dir, const char* spec, char* err, int errLen);
// A closed loop whose centre line has its top-left corner at vertex (x, y): w x h cells
// (corner curves of wideCurveRadius included; w, h >= 2 * radius)
int  WideTrackLoop(int x, int y, int z, int w, int h, char* err, int errLen);
bool WideTrackRemove(int line);

// Geometry (cells)
void WideTrackPointAt(int line, float s, float* x, float* y, float* heading);   // heading radians, 0 = east
int  WideTrackPieceCells(const WtPiece* p, int16_t* outX, int16_t* outY, int max);
int  WideTrackLineAt(int x, int y, int z);   // line whose footprint has the cell, or -1
int  WideCarCells(float cx, float cy, float heading, float length, float width,
                  int16_t* outX, int16_t* outY, int max);

// Carts
int  WideCartSpawn(int line, float s, int cars);   // index or -1
int  WideCartCount(void);
void WideCarPose(int cart, int car, float* cx, float* cy, float* heading);   // body centre (cells), heading
int  WideCarCellsOffTrack(int cart, int car);      // body cells outside its line's footprint
bool WideCarsOverlap(int cart);                    // two coupled bodies overlap (gap too small for a curve)
// Cells one car's body touches going once along the line (sampled every 0.05 cells).
// offTouched: how many are outside the track's cells; offCovered: of those, how many the body
// covers the centre of at some point (real overhang, not a corner clipping a sliver).
// Cached per line until the car settings change.
int  WideTrackEnvelope(int line, int* offTouched, int* offCovered);
// The same cells; off: 0 on the track, 1 touched outside it, 2 covered outside it
int  WideTrackEnvelopeCells(int line, const int16_t** xs, const int16_t** ys, const uint8_t** off);

void WideTrackTick(float dt);

// Headless stats
extern int wideTrackShoves;      // ticks a mover was slid out of a cart's way
extern int wideTrackMaxOffTrack; // most body cells of one car outside the footprint, seen while running

// Drawing (render/widetrack_draw.c): placeholder shapes until there are tiles
void DrawWideTrack(void);    // ground: before movers
void DrawWideCarts(void);    // after movers and trains

#endif
