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
// Saved (v129): lines as their pieces, carts, stops, riders and the wide track settings.
// Built by the Wide track tool, console (`widetrack`) or scenario `widetrack-loop`. Walkability is unchanged: people cross freely and a cart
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
    uint8_t crossing;  // a straight crossing another straight at right angles (derived, drawn wtrack_nesw)
    int16_t crossX, crossY;   // the crossing's 2x2 block, top-left cell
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

#define WT_MAX_SEATS 16        // per car: one per frame tile (2 across x the car's length in cells)
#define WT_MAX_STOPS 16        // (a uint16_t bit per stop in widetrack.c's halt masks)
#define WT_STOP_WAITERS 16
#define WT_DOOR_TIME 2.0f      // seconds a cart stands at a stop (game speed scales it, as trains)

typedef struct {
    bool active;
    int line;
    float s;           // the nose of the first car, along the line (cells)
    int dirSign;       // +1: runs toward larger s; -1: back (open lines reverse at their ends)
    int cars;          // coupled cars, 1..WT_MAX_CARS
    float travelled;   // cells, in all (headless stats)
    int atStop;        // standing at this stop (doors open), -1 = running
    float doorTimer;   // seconds left standing there
    int seat[WT_MAX_CARS][WT_MAX_SEATS];   // the mover on each seat, -1 = free
} WtCart;

// A stop: where on a line carts halt (the middle of the train stands at s) and the platform
// beside it: the walkable cells next to the track along the train's length, both sides.
typedef struct {
    bool active;
    int line;
    float s;
    int waiting[WT_STOP_WAITERS];   // movers waiting here, in arrival order
    int waitingCount;
} WtStop;

extern WtLine wtLines[WT_MAX_LINES];
extern WtCart wtCarts[WT_MAX_CARTS];
extern WtStop wtStops[WT_MAX_STOPS];

// Settings (rows in settings.c, group "Experiments/Wide track"; not saved)
extern float wideCartSpeed;     // cells/s
extern int   wideCurveRadius;   // cells: curves laid from now on
extern float wideCarLength;     // cells
extern float wideCarWidth;      // cells
extern float wideCarBogies;     // cells between a car's two bogies
extern float wideCarGap;        // cells along the line between coupled cars
extern bool  wideTrackEnvelope; // draw the cells the cars sweep outside the track

void ClearWideTrack(void);
// Save / load (saveload.c, v129+): lines are laid again from their pieces; false = file cut short
#include <stdio.h>
void WideTrackSave(FILE* f);
bool WideTrackLoad(FILE* f);
bool WideTrackAny(void);   // any line or cart: callers skip the rest when false

// Lay a line from vertex (x, y) heading dir: spec is straights and curves, e.g. "6R4R6R4R"
// (a number = that many one-cell straights, R / L = a right / left curve). Returns the line,
// or -1 with err filled (bad spec, off the map, too many points).
int  WideTrackLay(int x, int y, int z, int dir, const char* spec, char* err, int errLen);
// A closed loop whose centre line has its top-left corner at vertex (x, y): w x h cells
// (corner curves of wideCurveRadius included; w, h >= 2 * radius)
int  WideTrackLoop(int x, int y, int z, int w, int h, char* err, int errLen);
bool WideTrackRemove(int line);

// Drawing with the mouse (the Wide track tool, input.c): a route between two grid vertices is a
// straight, one curve (wideCurveRadius) and a straight, the first leg along the longer side.
// Starting on an open line's end continues that line (its first leg goes the way the line runs
// out there); ending where that line starts (the right way round) closes it into a loop.
typedef struct {
    bool ok;              // can be laid
    char why[64];         // why not
    int line;             // the line it extends, -1 = a new line
    bool atStart;         // extends that line at its start
    bool closes;          // and closes it into a loop
    int endX, endY;       // the vertex the route ends on
    const WtLine* shape;  // the route alone, laid (for drawing); NULL = nothing to lay
} WtRoute;
bool WideTrackPlanRoute(int x0, int y0, int x1, int y1, int z, WtRoute* out);   // false: nothing to lay
int  WideTrackApplyRoute(const WtRoute* r, char* err, int errLen);   // the line, or -1
bool WideTrackOpenEndAt(int x, int y, int z);   // an open line ends (or starts) on this vertex
// Lines may cross: a straight over a perpendicular straight, both right across one 2x2 block (no
// switching: carts run straight through). Anything else touching track is refused.
// Remove the pieces touching cells x1..x2, y1..y2 on level z: a line cut in the middle becomes two;
// carts and stops on what's left stay. Returns the pieces removed.
int  WideTrackErase(int x1, int y1, int x2, int y2, int z);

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

// Stops and rides. A ride is a queue step (action_queue.h ActRideWide): walk to the platform,
// wait in line, board onto a free seat when a cart stands at the stop, sit there while it
// runs, get off onto the platform of the stop it was going to.
int  WideStopAdd(int line, float s);   // index or -1
int  WideStopCount(void);
int  WideStopPlatform(int stop, int16_t* outX, int16_t* outY, int max);   // walkable platform cells
bool WideStopNearestPlatform(int stop, int fromX, int fromY, int* x, int* y);
int  WideCarSeats(void);               // seats per car at the current car length
void WideSeatPose(int cart, int car, int seat, float* x, float* y, float* heading);   // cells
// BOARDING / ALIGHTING: stepping between its platform spot and its seat at walking pace (over the
// side, to the free seat nearest it; off to the platform cell beside the seat); the cart stands until
// everyone is on or off. Appended: saves store the number.
typedef enum { WT_RIDE_NONE, WT_RIDE_WAITING, WT_RIDE_RIDING, WT_RIDE_ARRIVED, WT_RIDE_WALKING,
               WT_RIDE_BOARDING, WT_RIDE_ALIGHTING } WtRideState;
int  WideRideState(int moverIdx);
bool WideRideJoin(int moverIdx, int fromStop, int toStop);   // into the stop's line; false: can't
void WideRideClear(int moverIdx);      // arrived: forget the ride
void WideRideCancel(int moverIdx);     // out of the line, or off the cart where it is (queue ended)
bool WideTrackRiding(int moverIdx);    // sitting on a seat: drawn seated by the cart (drawing skips it)
// Own choice (setting wideRideChoice): right after a mover got a path, if walking to a stop, the
// expected wait, the ride and the walk on from the other stop beat walking the path by 10%, it
// takes the cart. The ride is a leg of its trip, under its goal: the goal stays where it was going
// (a job's target, a wander goal), only its path leads to the platform (WT_RIDE_WALKING), it waits,
// rides, gets off and plans on to the goal. Gives up (walks) after waiting WT_WAIT_MAX, or when
// its goal, job or need changes, or drafting takes it over.
#define WT_WAIT_MAX 60.0f          // seconds in line before walking after all
#define WT_GAVE_UP_COOLDOWN 30.0f  // seconds before a mover that gave up considers a cart again
extern bool wideRideChoice;
// Workers too (setting wideRideJobs): any job's walk chooses the cart the same way; jobs are not
// told. While the mover is on the leg its walk isn't over (WideRideLeg: jobs.c IsPathExhausted
// says no, so no job resets its goal or calls it stuck), and while it waits or rides its job is
// paused (WideRideHolds: JobsTick skips the driver, carried items follow). A job that ends or is
// cancelled takes it off the cart or out of the line (WideRideJobEnded, from CancelJob / done).
extern bool wideRideJobs;
extern int wideRideWorkers, wideRideLoaded;   // job walks that chose a cart, of those carrying (headless stats)
// Needs too (setting wideRideNeeds): a walk to what a need wants (food, drink, a bed, a toilet, ...)
// chooses the cart the same way; the need's state machine pauses while it waits or rides (needs.c
// ProcessMoverFreetime), so a cart passing the food doesn't count as getting there.
extern bool wideRideNeeds;
extern int wideRideNeedWalks;   // need walks that chose a cart (headless stats)
bool WideRideOnJob(int moverIdx);   // on a cart leg of its current job
bool WideRideLeg(int moverIdx);     // on a cart leg of its own trip (walking to the platform, waiting, riding)
bool WideRideHolds(int moverIdx);   // waiting in line or on a seat (any ride): it doesn't walk
bool WideRidePathTarget(int moverIdx, int* x, int* y, int* z);   // walking to the platform: true + its cell
void WideRideNoWay(int moverIdx);   // the platform can't be reached: give the ride up (mover.c repath)
// Job search along the line (hauls): an item near a stop with no idle hauler in the usual radius also looks
// for idle haulers near the other stops of that line (jobs.c FindNearestIdleHauler), so a hauler who
// delivered at the far end rides back for the next one. Only with wideRideJobs and stops.
#define WT_JOB_REACH 16.0f   // cells from a stop's centre that count as "near" it
int  WideStopNear(float x, float y, int z);        // the nearest stop within WT_JOB_REACH, -1 none
void WideStopPoint(int stop, float* x, float* y);  // where it stands (cells)
void WideRideJobEnded(int moverIdx);
bool WideRideMaybeTake(int moverIdx);   // true: its path will lead to a stop (the goal stays)
// The best stop pair for walking from the mover to goal, and that trip's seconds; false: none
bool WideRideBestTrip(int moverIdx, int goalX, int goalY, int goalZ, int* from, int* to, float* seconds);
extern int wideRideChosen, wideRideGaveUp;
// Own rides that ended at their stop: the seconds expected (walk to the stop, wait, ride) and taken
extern double wideRideExpectSec, wideRideTookSec, wideRideErrSec;   // ... and |took - expected| summed
extern int wideRideOwnArrivals;
void WideRidePrintEstimate(void);
float TrainLengthForTest(int cars);   // cells from the first car's nose to the last one's tail   // headless: those per ride

void WideTrackTick(float dt);

// Headless stats
extern int wideTrackShoves;      // ticks a mover was slid out of a cart's way
extern int wideTrackMaxOffTrack; // most body cells of one car outside the footprint, seen while running
extern int wideRideBoardings, wideRideArrivals, wideRideStops;   // boarded, got off at their stop, halts

// The Wide track tool (input.c): the grid corner under the mouse, the route being dragged
void WideTrackMouseVertex(int* vx, int* vy);
bool WideTrackDragRoute(WtRoute* r);

// Drawing (render/widetrack_draw.c): the user's tiles where they exist, placeholder shapes elsewhere
void DrawWideTrackRoute(const WtRoute* r);   // the tool's drag preview
void DrawWideTrackCursor(int vx, int vy);     // the tool's grid corner + open line ends
void DrawWideTrack(void);    // ground: before movers
void DrawWideCarts(void);    // after movers and trains

#endif
