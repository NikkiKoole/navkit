// 2-wide track spike (src/entities/widetrack.c, docs/todo/world/trains-wide.md): the centre line on
// cell corners, the cells straights and curves cover, positions along a loop, car bodies on cells,
// carts running and reversing, stops and riders on seats, and saving it all.
#include "../vendor/c89spec.h"
#include "../vendor/raylib.h"

static bool test_verbose = false;

#include "../src/game_state.h"
#include "../src/world/grid.h"
#include "../src/entities/widetrack.h"
#include "../src/entities/mover.h"
#include "../src/entities/jobs.h"
#include "../src/entities/items.h"
#include "../src/entities/stockpiles.h"
#include "../src/world/cell_defs.h"
#include "../src/core/time.h"
#include "test_helpers.h"
#include <math.h>
#include <string.h>

bool SaveWorld(const char* filename);
bool LoadWorld(const char* filename);

static void Fresh(void) {
    InitTestGrid(48, 40);   // a new grid clears the wide track too
    wideCurveRadius = 4;
    wideCarLength = 3.0f;
    wideCarWidth = 2.0f;
    wideCarBogies = 2.0f;
    wideCarGap = 1.0f;
    wideCartSpeed = 6.0f;
}

static bool LineHas(int line, int x, int y) {
    const WtLine* L = &wtLines[line];
    for (int i = 0; i < L->footCount; i++) if (L->footX[i] == x && L->footY[i] == y) return true;
    return false;
}

static bool Near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

// Stepping on over the side takes a moment (walking pace): tick until mover mi sits
static void UntilSeated(int mi) {
    for (int t = 0; t < 400 && !WideTrackRiding(mi); t++) WideTrackTick(0.05f);
}

describe(widetrack_cells) {
    it("a straight on the line between two rows covers exactly those two rows") {
        Fresh();
        char err[96];
        int li = WideTrackLay(5, 10, 1, 0, "3", err, sizeof(err));   // east from corner (5,10)
        expect(li >= 0);
        expect(wtLines[li].footCount == 6);
        for (int x = 5; x <= 7; x++) { expect(LineHas(li, x, 9)); expect(LineHas(li, x, 10)); }
        expect(!wtLines[li].closed);
        expect(Near(wtLines[li].length, 3.0f, 1e-4f));
    }

    it("straights going south and west cover the two cells either side too") {
        Fresh();
        char err[96];
        int s = WideTrackLay(10, 5, 1, 1, "2", err, sizeof(err));    // south: columns 9 and 10
        expect(s >= 0 && wtLines[s].footCount == 4);
        expect(LineHas(s, 9, 5) && LineHas(s, 10, 5) && LineHas(s, 9, 6) && LineHas(s, 10, 6));
        int w = WideTrackLay(30, 20, 1, 2, "2", err, sizeof(err));   // west: x 28, 29, rows 19 and 20
        expect(w >= 0 && wtLines[w].footCount == 4);
        expect(LineHas(w, 28, 19) && LineHas(w, 29, 19) && LineHas(w, 28, 20) && LineHas(w, 29, 20));
    }

    it("a radius 4 curve covers a ring of 12 cells that meets the straights on both sides") {
        Fresh();
        char err[96];
        int li = WideTrackLay(10, 10, 1, 0, "R", err, sizeof(err));   // east, then turn south about (10,14)
        expect(li >= 0);
        const WtPiece* p = &wtLines[li].pieces[0];
        int16_t xs[64], ys[64];
        expect(WideTrackPieceCells(p, xs, ys, 64) == 12);
        expect(wtLines[li].footCount == 12);
        // where it starts: the two rows of an east-west straight on y = 10
        expect(LineHas(li, 10, 9) && LineHas(li, 10, 10));
        // where it ends: corner (14,14) heading south, the two columns of a north-south straight
        expect(LineHas(li, 13, 13) && LineHas(li, 14, 13));
        // every cell's centre lies within 1 cell of the centre line (radius 4 about (10,14))
        for (int i = 0; i < 12; i++) {
            float d = hypotf(xs[i] + 0.5f - 10.0f, ys[i] + 0.5f - 14.0f);
            expect(fabsf(d - 4.0f) < 1.0f);
        }
        // the band at 45 degrees is a 2x2 block of cells
        expect(LineHas(li, 12, 10) && LineHas(li, 13, 10) && LineHas(li, 12, 11) && LineHas(li, 13, 11));
    }

    it("curve cells grow with the radius") {
        static const int expected[][2] = { { 2, 7 }, { 3, 10 }, { 4, 12 }, { 6, 19 }, { 8, 25 } };
        for (int k = 0; k < 5; k++) {
            Fresh();
            wideCurveRadius = expected[k][0];
            char err[96];
            int li = WideTrackLay(10, 10, 1, 0, "L", err, sizeof(err));   // a left turn: north about (10,10-R)
            expect(li >= 0);
            expect(wtLines[li].footCount == expected[k][1]);
        }
    }

    it("a radius 1 corner fills one 2x2 block (one 16x16 tile), and four make a 4x4 ring") {
        Fresh();
        wideCurveRadius = 1;
        char err[96];
        int li = WideTrackLay(10, 10, 1, 0, "R", err, sizeof(err));   // east, then turn south about (10,11)
        expect(li >= 0);
        expect(wtLines[li].footCount == 4);
        expect(LineHas(li, 10, 9) && LineHas(li, 11, 9) && LineHas(li, 10, 10) && LineHas(li, 11, 10));
        // the smallest loop: centre line a 2x2 square with rounded corners, the track the 4x4 around it
        int ring = WideTrackLoop(10, 20, 1, 2, 2, err, sizeof(err));
        expect(ring >= 0 && wtLines[ring].closed);
        expect(wtLines[ring].footCount == 16);
        int ringCells = 0;
        for (int y = 19; y <= 22; y++)
            for (int x = 9; x <= 12; x++) { if (LineHas(ring, x, y)) ringCells++; }
        expect(ringCells == 16);
        expect(Near(wtLines[ring].length, 2.0f * PI, 0.05f));
    }

    it("a bad spec or track off the map is refused") {
        Fresh();
        char err[96] = "";
        expect(WideTrackLay(5, 5, 1, 0, "3X", err, sizeof(err)) < 0);
        expect(strlen(err) > 0);
        expect(WideTrackLay(46, 5, 1, 0, "6", err, sizeof(err)) < 0);   // runs off the east edge
        expect(WideTrackLay(5, 5, 1, 0, "", err, sizeof(err)) < 0);
        expect(!WideTrackAny());   // a refused line leaves nothing behind
    }
}

describe(widetrack_loop) {
    it("a loop closes, and its length is the straights plus a circle") {
        Fresh();
        char err[96];
        int li = WideTrackLoop(8, 6, 1, 30, 16, err, sizeof(err));
        expect(li >= 0);
        expect(wtLines[li].closed);
        float want = 2.0f * (30 - 8) + 2.0f * (16 - 8) + 2.0f * 3.14159265f * 4.0f;
        expect(Near(wtLines[li].length, want, 0.05f));
        // 60 straights of 2 cells + 4 curves of 12
        expect(wtLines[li].footCount == 60 * 2 + 4 * 12);
    }

    it("positions along the loop: start, end of the first straight, the middle of a curve, wrapping") {
        Fresh();
        char err[96];
        int li = WideTrackLoop(8, 6, 1, 30, 16, err, sizeof(err));
        float x, y, h;
        WideTrackPointAt(li, 0.0f, &x, &y, &h);
        expect(Near(x, 12.0f, 1e-3f) && Near(y, 6.0f, 1e-3f) && Near(h, 0.0f, 1e-3f));
        WideTrackPointAt(li, 22.0f, &x, &y, &h);                  // the first straight is 22 long
        expect(Near(x, 34.0f, 1e-3f) && Near(y, 6.0f, 1e-3f));
        float quarter = 2.0f * 3.14159265f * 4.0f / 4.0f;
        WideTrackPointAt(li, 22.0f + quarter * 0.5f, &x, &y, &h);  // halfway round the first curve, centre (34,10)
        expect(Near(hypotf(x - 34.0f, y - 10.0f), 4.0f, 0.01f));
        expect(Near(x - 34.0f, 4.0f * 0.7071f, 0.05f) && Near(y - 10.0f, -4.0f * 0.7071f, 0.05f));
        expect(Near(h, 3.14159265f / 4.0f, 0.1f));                 // heading south-east
        WideTrackPointAt(li, 22.0f + quarter, &x, &y, &h);         // out of the curve: corner (38,10) going south
        expect(Near(x, 38.0f, 0.01f) && Near(y, 10.0f, 0.01f));
        float x2, y2, h2;
        WideTrackPointAt(li, 5.0f, &x, &y, &h);
        WideTrackPointAt(li, wtLines[li].length + 5.0f, &x2, &y2, &h2);
        expect(Near(x, x2, 1e-3f) && Near(y, y2, 1e-3f));
        WideTrackPointAt(li, -1.0f, &x2, &y2, &h2);
        WideTrackPointAt(li, wtLines[li].length - 1.0f, &x, &y, &h);
        expect(Near(x, x2, 1e-3f) && Near(y, y2, 1e-3f));
    }
}

describe(widetrack_cars) {
    it("a 3x2 body lying on a straight covers its 6 cells, turned 45 degrees it touches more") {
        Fresh();
        int16_t xs[64], ys[64];
        expect(WideCarCells(6.5f, 10.0f, 0.0f, 3.0f, 2.0f, xs, ys, 64) == 6);
        expect(WideCarCells(10.0f, 6.5f, 3.14159265f * 0.5f, 3.0f, 2.0f, xs, ys, 64) == 6);
        expect(WideCarCells(10.0f, 10.0f, 3.14159265f * 0.25f, 3.0f, 2.0f, xs, ys, 64) > 6);
    }

    it("on a straight no car leaves the track; round a curve a corner does") {
        Fresh();
        char err[96];
        int li = WideTrackLoop(8, 6, 1, 30, 16, err, sizeof(err));
        int c = WideCartSpawn(li, 12.0f, 2);
        expect(c >= 0);
        expect(WideCarCellsOffTrack(c, 0) == 0 && WideCarCellsOffTrack(c, 1) == 0);
        float quarter = 2.0f * 3.14159265f * 4.0f / 4.0f;
        wtCarts[c].s = 22.0f + quarter * 0.5f + 1.5f;   // the first car centred in the first curve
        expect(WideCarCellsOffTrack(c, 0) > 0);
        int touched, covered;
        int env = WideTrackEnvelope(li, &touched, &covered);
        expect(env > wtLines[li].footCount);
        expect(touched > covered);   // most of it is corners clipping cells, not overhang
    }

    it("coupled cars follow the line one car plus the gap apart, and don't overlap with gap 1 on radius 4") {
        Fresh();
        char err[96];
        int li = WideTrackLoop(8, 6, 1, 30, 16, err, sizeof(err));
        int c = WideCartSpawn(li, 10.0f, 2);
        float x0, y0, h0, x1, y1, h1;
        WideCarPose(c, 0, &x0, &y0, &h0);
        WideCarPose(c, 1, &x1, &y1, &h1);
        expect(Near(x0 - x1, 4.0f, 1e-3f) && Near(y0, y1, 1e-3f));   // length 3 + gap 1
        bool overlap = false;
        for (float s = 0.0f; s < wtLines[li].length; s += 0.1f) {
            wtCarts[c].s = s;
            if (WideCarsOverlap(c)) overlap = true;
        }
        expect(!overlap);
        wideCarGap = 0.3f;   // too tight for a radius 4 curve: inner corners meet
        overlap = false;
        for (float s = 0.0f; s < wtLines[li].length; s += 0.1f) {
            wtCarts[c].s = s;
            if (WideCarsOverlap(c)) overlap = true;
        }
        expect(overlap);
    }

    it("a cart runs round a loop and back and forth on an open line") {
        Fresh();
        gameSpeed = 1.0f;
        char err[96];
        int loop = WideTrackLoop(8, 6, 1, 30, 16, err, sizeof(err));
        int open = WideTrackLay(8, 36, 1, 0, "12", err, sizeof(err));
        int a = WideCartSpawn(loop, 0.0f, 2);
        int b = WideCartSpawn(open, 0.0f, 1);
        expect(Near(wtCarts[b].s, 3.0f, 1e-4f));   // the whole car on the line
        WideTrackTick(1.0f);
        expect(Near(wtCarts[a].s, 6.0f, 1e-3f));
        expect(Near(wtCarts[b].s, 9.0f, 1e-3f) && wtCarts[b].dirSign == 1);
        WideTrackTick(0.5f);                        // nose to 12: the end
        expect(wtCarts[b].dirSign == -1);
        expect(Near(wtCarts[b].s, 9.0f, 1e-3f));    // the other end of the car leads now
        for (int i = 0; i < 30; i++) WideTrackTick(1.0f);
        expect(wtCarts[a].travelled > wtLines[loop].length);
        expect(wtCarts[a].s >= 0.0f && wtCarts[a].s < wtLines[loop].length);
        expect(wtCarts[b].s >= 0.0f && wtCarts[b].s <= wtLines[open].length);
    }
}

// A straight east along the grid line y = 10 from x = 4 (rows 9 and 10 are track), stops at 4 and
// 16 cells along, one 3-cell car (6 seats); mover 0 on stop A's platform
static int RideSetup(int* stopA, int* stopB) {
    Fresh();
    gameSpeed = 1.0f;
    ClearMovers();
    char err[96];
    int li = WideTrackLay(4, 10, 0, 0, "20", err, sizeof(err));
    *stopA = WideStopAdd(li, 4.0f);
    *stopB = WideStopAdd(li, 16.0f);
    Point goal = { 7, 8, 0 };
    InitMover(&movers[0], 7.5f * CELL_SIZE, 8.5f * CELL_SIZE, 0.0f, goal, MOVER_SPEED);
    moverCount = 1;
    return li;
}

describe(widetrack_rides) {
    it("a stop's platform is the cells just past the track along the train, both sides") {
        int a, b;
        RideSetup(&a, &b);
        WideCartSpawn(wtStops[a].line, 0.0f, 1);
        int16_t px[64], py[64];
        int n = WideStopPlatform(a, px, py, 64);
        expect(n == 6);   // x 7..9 (the car's 3 cells round x = 8), rows 8 and 11
        for (int i = 0; i < n; i++) {
            expect(py[i] == 8 || py[i] == 11);
            expect(px[i] >= 7 && px[i] <= 9);
        }
    }

    it("only a mover on the platform can wait, for another stop on the same line") {
        int a, b;
        RideSetup(&a, &b);
        Point goal = { 20, 3, 0 };
        InitMover(&movers[1], 20.5f * CELL_SIZE, 3.5f * CELL_SIZE, 0.0f, goal, MOVER_SPEED);
        moverCount = 2;
        expect(!WideRideJoin(0, a, a));
        expect(!WideRideJoin(1, a, b));            // far from the platform
        expect(WideRideJoin(0, a, b));
        expect(WideRideState(0) == WT_RIDE_WAITING && wtStops[a].waitingCount == 1);
        WideRideCancel(0);
        expect(WideRideState(0) == WT_RIDE_NONE && wtStops[a].waitingCount == 0);
    }

    it("the cart halts at the stop, the waiter boards a seat, rides along and gets off at the other stop") {
        int a, b;
        int li = RideSetup(&a, &b);
        int c = WideCartSpawn(li, 0.0f, 1);        // nose at 3: the middle at 1.5, the stop at 4
        expect(WideRideJoin(0, a, b));
        WideTrackTick(1.0f);                       // 6 cells would pass it: it halts with its middle there
        expect(wtCarts[c].atStop == a);
        expect(Near(wtCarts[c].s, 5.5f, 1e-3f));
        expect(WideRideState(0) == WT_RIDE_BOARDING && wtStops[a].waitingCount == 0);   // stepping on
        int car = wtCarts[c].seat[0][0] == 0 ? 0 : -1, seat = 0;
        for (int s2 = 0; s2 < WT_MAX_SEATS && car < 0; s2++) if (wtCarts[c].seat[0][s2] == 0) { car = 0; seat = s2; }
        expect(car == 0);
        float sx, sy, sh;
        WideSeatPose(c, 0, seat, &sx, &sy, &sh);
        float x0 = movers[0].x;
        WideTrackTick(0.05f);
        expect(fabsf(movers[0].x - x0) < CELL_SIZE * 0.5f);   // a step, not a jump
        UntilSeated(0);
        expect(WideTrackRiding(0));
        expect(Near(movers[0].x, sx * CELL_SIZE, 0.01f) && Near(movers[0].y, sy * CELL_SIZE, 0.01f));
        WideTrackTick(WT_DOOR_TIME * 0.25f);       // still standing (the doors stay open WT_DOOR_TIME)
        expect(wtCarts[c].atStop == a && Near(wtCarts[c].s, 5.5f, 1e-3f));
        for (int t = 0; t < 80 && WideRideState(0) != WT_RIDE_ARRIVED; t++) {
            WideTrackTick(0.25f);
            if (WideTrackRiding(0)) {              // carried along on its seat
                WideSeatPose(c, 0, seat, &sx, &sy, &sh);
                expect(Near(movers[0].x, sx * CELL_SIZE, 0.01f));
            }
        }
        expect(WideRideState(0) == WT_RIDE_ARRIVED);
        expect(wtCarts[c].atStop == b);
        int mx = (int)(movers[0].x / CELL_SIZE), my = (int)(movers[0].y / CELL_SIZE);
        expect((my == 8 || my == 11) && mx >= 19 && mx <= 21);   // on stop B's platform
        expect(wtCarts[c].seat[0][0] == -1);
        expect(wideRideBoardings == 1 && wideRideArrivals == 1);
        WideRideClear(0);
        expect(WideRideState(0) == WT_RIDE_NONE);
    }

    it("each waiter steps onto the free seat nearest it, its own side first") {
        int a, b;
        int li = RideSetup(&a, &b);
        int c = WideCartSpawn(li, 0.0f, 1);
        // mover 0 at the car's west end above the track (y 8), mover 1 at its east end below (y 11)
        Point g = { 7, 8, 0 };
        InitMover(&movers[1], 9.5f * CELL_SIZE, 11.5f * CELL_SIZE, 0.0f, g, MOVER_SPEED);
        moverCount = 2;
        movers[0].x = 7.5f * CELL_SIZE;
        expect(WideRideJoin(0, a, b) && WideRideJoin(1, a, b));
        WideTrackTick(1.0f);
        expect(WideRideState(0) == WT_RIDE_BOARDING && WideRideState(1) == WT_RIDE_BOARDING);
        for (int mi = 0; mi < 2; mi++) {
            int seat = -1;
            for (int k = 0; k < WT_MAX_SEATS; k++) if (wtCarts[c].seat[0][k] == mi) seat = k;
            expect(seat >= 0);
            float sx, sy, sh;
            WideSeatPose(c, 0, seat, &sx, &sy, &sh);
            expect(fabsf(sx - movers[mi].x / CELL_SIZE) < 1.2f);       // the seat in front of it
            expect((sy < 10.0f) == (movers[mi].y / CELL_SIZE < 10.0f));  // on its side of the line
        }
    }

    it("the cart stands until a slow boarder is on") {
        int a, b;
        int li = RideSetup(&a, &b);
        int c = WideCartSpawn(li, 0.0f, 1);
        movers[0].speed = MOVER_SPEED * 0.04f;   // very slow: the step on outlasts the doors
        expect(WideRideJoin(0, a, b));
        WideTrackTick(1.0f);
        expect(WideRideState(0) == WT_RIDE_BOARDING);
        for (int t = 0; t < 10; t++) WideTrackTick(WT_DOOR_TIME * 0.2f);   // the door time is over
        expect(WideRideState(0) == WT_RIDE_BOARDING && wtCarts[c].atStop == a);   // still waiting for it
        UntilSeated(0);
        expect(WideTrackRiding(0));
        WideTrackTick(WT_DOOR_TIME);
        expect(wtCarts[c].atStop != a);   // seated: off it goes
    }

    it("a cart with nobody to pick up or drop off runs past a stop") {
        int a, b;
        int li = RideSetup(&a, &b);
        int c = WideCartSpawn(li, 0.0f, 1);
        WideTrackTick(1.0f);
        expect(wtCarts[c].atStop == -1 && Near(wtCarts[c].s, 9.0f, 1e-3f));
        expect(wideRideStops == 0);
    }

    it("removing the line puts riders back on their feet") {
        int a, b;
        int li = RideSetup(&a, &b);
        WideCartSpawn(li, 0.0f, 1);
        expect(WideRideJoin(0, a, b));
        WideTrackTick(1.0f);
        UntilSeated(0);
        expect(WideTrackRiding(0));
        expect(WideTrackRemove(li));
        expect(WideRideState(0) == WT_RIDE_NONE);
    }
}

// A 40-cell straight east along y = 10 from x = 4, stops at 4 (x = 8) and 36 (x = 40), cart speed
// 25; mover 0 on stop A's platform walking slowly toward (41, 8), with a path
static int ChoiceSetup(int* stopA, int* stopB) {
    Fresh();
    gameSpeed = 1.0f;
    gameTime = 100.0;
    wideCartSpeed = 25.0f;
    wideRideChoice = true;
    ClearMovers();
    char err[96];
    int li = WideTrackLay(4, 10, 0, 0, "40", err, sizeof(err));
    *stopA = WideStopAdd(li, 4.0f);
    *stopB = WideStopAdd(li, 36.0f);
    Point goal = { 41, 8, 0 };
    InitMover(&movers[0], 8.5f * CELL_SIZE, 8.5f * CELL_SIZE, 0.0f, goal, MOVER_SPEED * 0.25f);
    moverCount = 1;
    movers[0].pathLength = 1;   // it has a way: the choice is made right after a path
    movers[0].pathIndex = -1;
    return li;
}

describe(widetrack_choice) {
    it("a slow walker with a far goal takes the cart, rides, and walks on to its goal") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        int c = WideCartSpawn(li, 0.0f, 1);
        expect(WideRideMaybeTake(0));
        expect(WideRideState(0) == WT_RIDE_WALKING);
        expect(movers[0].goal.x == 41 && movers[0].goal.y == 8);   // the goal stays: the ride is a leg under it
        int px, py, pz;
        expect(WideRidePathTarget(0, &px, &py, &pz) && px == 8 && py == 8);   // its path leads to the platform
        movers[0].pathLength = 0;
        for (int t = 0; t < 80 && wideRideArrivals == 0; t++) WideTrackTick(0.1f);
        expect(wideRideBoardings == 1 && wideRideArrivals == 1);
        expect(WideRideState(0) == WT_RIDE_NONE);
        expect(movers[0].goal.x == 41 && movers[0].goal.y == 8 && movers[0].needsRepath);
        expect(wtCarts[c].seat[0][0] == -1);
        int mx = (int)(movers[0].x / CELL_SIZE);
        expect(mx >= 39 && mx <= 41);   // got off at stop B
    }

    it("the wait is priced from where the cart is: just coming beats just gone") {
        int a, b;
        int li = ChoiceSetup(&a, &b);   // stops at s 4 and 36 on a 40-cell line, the walker by stop A
        wideCartSpeed = 4.0f;
        int c = WideCartSpawn(li, 0.0f, 1);
        int from, to;
        float soon, gone;
        // its middle 2 cells before stop A, going up (toward B): here when the walker is
        wtCarts[c].s = 4.0f - 2.0f + TrainLengthForTest(1) * 0.5f;
        wtCarts[c].dirSign = 1;
        expect(WideRideBestTrip(0, 41, 8, 0, &from, &to, &soon) && from == a && to == b);
        // just past stop A going up: it goes to the end and back and out again first
        wtCarts[c].s = 4.0f + 2.0f + TrainLengthForTest(1) * 0.5f;
        expect(WideRideBestTrip(0, 41, 8, 0, &from, &to, &gone) && from == a);
        float line = wtLines[li].length - TrainLengthForTest(1);   // cells the middle runs one way
        expect(gone - soon > 1.5f * line / 4.0f);   // most of a round more (minus the 4 cells' difference)
    }

    it("nobody takes the cart for a short walk, or with the setting off") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        WideCartSpawn(li, 0.0f, 1);
        movers[0].goal = (Point){ 14, 8, 0 };
        expect(!WideRideMaybeTake(0));
        movers[0].goal = (Point){ 41, 8, 0 };
        wideRideChoice = false;
        expect(!WideRideMaybeTake(0));
        wideRideChoice = true;
        movers[0].currentJobId = 3;   // a job that isn't a haul (here: no job at all in slot 3) walks
        expect(!WideRideMaybeTake(0));
    }

    it("a rider waits for a cart going its way on an open line") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        int c = WideCartSpawn(li, wtLines[li].length, 1);   // at the far end, coming back west
        wtCarts[c].dirSign = -1;
        expect(WideRideJoin(0, a, b));
        for (int t = 0; t < 400 && wtCarts[c].dirSign < 0; t++) {
            WideTrackTick(0.05f);
            expect(!WideTrackRiding(0));   // passes stop A heading west: not its way
        }
        for (int t = 0; t < 100 && !WideTrackRiding(0); t++) WideTrackTick(0.05f);
        expect(WideTrackRiding(0) && wtCarts[c].dirSign > 0);   // on its way back east
    }

    it("a mover that waited too long walks after all, and not straight back to the cart") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        WideCartSpawn(li, 0.0f, 1);
        expect(WideRideMaybeTake(0));
        movers[0].pathLength = 0;
        wideCartSpeed = 0.0f;                        // the cart doesn't come
        WideTrackTick(0.1f);
        expect(WideRideState(0) == WT_RIDE_WAITING);
        gameTime += WT_WAIT_MAX + 1.0;
        WideTrackTick(0.1f);
        expect(WideRideState(0) == WT_RIDE_NONE && wideRideGaveUp == 1);
        expect(movers[0].goal.x == 41 && wtStops[a].waitingCount == 0);
        wideCartSpeed = 25.0f;
        movers[0].pathLength = 1;
        expect(!WideRideMaybeTake(0));               // cooling down
    }
}

// After ChoiceSetup: a haul job for mover 0, a rock at `rockX` on row 8, a 1x1 rock stockpile at (41, 8)
static int HaulSetup(int rockX, bool carrying) {
    ClearItems();
    ClearStockpiles();
    ClearJobs();
    int sp = CreateStockpile(41, 8, 0, 1, 1);
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == ITEM_ROCK);
    int it = SpawnItem((rockX + 0.5f) * CELL_SIZE, 8.5f * CELL_SIZE, 0.0f, ITEM_ROCK);
    int j = CreateJob(JOBTYPE_HAUL);
    jobs[j].assignedMover = 0;
    jobs[j].targetStockpile = sp;
    jobs[j].targetSlotX = 41;
    jobs[j].targetSlotY = 8;
    if (carrying) {
        items[it].state = ITEM_CARRIED;
        jobs[j].carryingItem = it;
        jobs[j].targetItem = -1;
        jobs[j].step = STEP_CARRYING;
    } else {
        items[it].reservedBy = 0;
        jobs[j].targetItem = it;
        jobs[j].carryingItem = -1;
        jobs[j].step = STEP_MOVING_TO_PICKUP;
        movers[0].goal = (Point){ rockX, 8, 0 };
    }
    movers[0].currentJobId = j;
    return j;
}

describe(widetrack_haul) {
    it("a hauler carrying a rock far takes the cart with it, rides, and walks on to the stockpile") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        int j = HaulSetup(8, true);
        int c = WideCartSpawn(li, 0.0f, 1);
        expect(WideRideMaybeTake(0));
        expect(wideRideWorkers == 1 && wideRideLoaded == 1);
        expect(WideRideOnJob(0));
        movers[0].pathLength = 0;
        for (int t = 0; t < 80 && wideRideArrivals == 0; t++) {
            WideTrackTick(0.1f);
            if (WideTrackRiding(0)) expect(wtCarts[c].atStop >= 0 || jobs[j].carryingItem >= 0);
        }
        expect(wideRideArrivals == 1 && WideRideState(0) == WT_RIDE_NONE);
        expect(movers[0].currentJobId == j && jobs[j].step == STEP_CARRYING);   // still its job
        expect(movers[0].goal.x == 41 && movers[0].goal.y == 8);
        expect(!WideRideOnJob(0));
    }

    it("a hauler going for a far rock rides out to it too") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        movers[0].x = 40.5f * CELL_SIZE;   // at the east end, the rock at the west end
        HaulSetup(6, false);
        WideCartSpawn(li, wtLines[li].length, 1);
        expect(WideRideMaybeTake(0));
        expect(wideRideWorkers == 1 && wideRideLoaded == 0);
        int px, py, pz;
        expect(WideRideState(0) == WT_RIDE_WALKING && WideRidePathTarget(0, &px, &py, &pz) && px >= 39);   // stop B's platform
        expect(movers[0].goal.x == 6 && movers[0].goal.y == 8);   // still the rock
    }

    it("any job rides (the job isn't told), and none with the setting off") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        int j = HaulSetup(8, true);
        WideCartSpawn(li, 0.0f, 1);
        wideRideJobs = false;
        expect(!WideRideMaybeTake(0));
        wideRideJobs = true;
        jobs[j].type = JOBTYPE_HAUL_TO_BLUEPRINT;
        expect(WideRideMaybeTake(0));
        expect(wideRideWorkers == 1 && wideRideLoaded == 1);
        WideRideCancel(0);
        jobs[j].type = JOBTYPE_HAUL;
        expect(WideRideMaybeTake(0));
    }

    it("a walk to food rides too, and none with the setting off or from the action queue") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        WideCartSpawn(li, 0.0f, 1);
        movers[0].freetimeState = FREETIME_SEEKING_FOOD;
        wideRideNeeds = false;
        expect(!WideRideMaybeTake(0));
        movers[0].freetimeState = FREETIME_QUEUE;
        wideRideNeeds = true;
        expect(!WideRideMaybeTake(0));
        movers[0].freetimeState = FREETIME_SEEKING_FOOD;
        expect(WideRideMaybeTake(0));
        expect(wideRideNeedWalks == 1);
        movers[0].freetimeState = FREETIME_NONE;   // the need ended (ate something else, gave up)
        WideTrackTick(0.1f);
        expect(WideRideState(0) == WT_RIDE_NONE && wideRideGaveUp == 1);
    }

    it("while it waits for the cart its job is paused and not called stuck") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        int j = HaulSetup(8, true);
        WideCartSpawn(li, wtLines[li].length, 1);   // the cart starts at the far end
        expect(WideRideMaybeTake(0));
        wideCartSpeed = 0.0f;                        // ... and doesn't come: it waits
        movers[0].x = 8.5f * CELL_SIZE;              // on the platform
        movers[0].pathLength = 0;
        movers[0].pathIndex = -1;
        WideTrackTick(0.1f);
        expect(WideRideState(0) == WT_RIDE_WAITING && WideRideHolds(0));
        movers[0].timeWithoutProgress = 100.0f;      // long past JOB_STUCK_TIME
        for (int t = 0; t < 30; t++) JobsTick();
        expect(movers[0].currentJobId == j && jobs[j].active);
        int it = jobs[j].carryingItem;
        movers[0].x += CELL_SIZE * 0.3f;             // milling about: the load stays in hand
        JobsTick();
        expect(Near(items[it].x, movers[0].x, 0.01f));
    }

    it("a haul cancelled on the cart takes the hauler off, onto its feet") {
        int a, b;
        int li = ChoiceSetup(&a, &b);
        HaulSetup(8, true);
        int c = WideCartSpawn(li, 0.0f, 1);
        expect(WideRideMaybeTake(0));
        movers[0].pathLength = 0;
        for (int t = 0; t < 80 && !WideTrackRiding(0); t++) WideTrackTick(0.1f);
        expect(WideTrackRiding(0));
        for (int t = 0; t < 10; t++) WideTrackTick(0.1f);   // under way
        CancelJob(&movers[0], 0);
        expect(WideRideState(0) == WT_RIDE_NONE && !WideRideOnJob(0));
        expect(wtCarts[c].seat[0][0] == -1);
        int mx = (int)(movers[0].x / CELL_SIZE), my = (int)(movers[0].y / CELL_SIZE);
        expect(IsCellWalkableAt(0, my, mx));
        expect(movers[0].currentJobId == -1);
    }
}

static int RouteLay(int x0, int y0, int x1, int y1) {
    WtRoute r;
    char err[96];
    if (!WideTrackPlanRoute(x0, y0, x1, y1, 0, &r) || !r.ok) return -1;
    return WideTrackApplyRoute(&r, err, sizeof(err));
}

describe(widetrack_draw_routes) {
    it("a drag lays a straight, one corner and a straight, the first leg along the longer side") {
        Fresh();
        wideCurveRadius = 1;
        WtRoute r;
        expect(WideTrackPlanRoute(4, 4, 10, 9, 0, &r) && r.ok && r.line == -1);
        expect(r.shape->pieceCount == 5 + 1 + 4);
        expect(r.shape->pieces[0].dir == 0 && r.shape->pieces[5].kind == WT_CURVE && r.shape->pieces[5].turn == 1);
        expect(r.endX == 10 && r.endY == 9);
        expect(WideTrackPlanRoute(4, 4, 6, 14, 0, &r) && r.ok);   // longer down: south first
        expect(r.shape->pieces[0].dir == 1 && r.endX == 6 && r.endY == 14);
        expect(WideTrackPlanRoute(4, 4, 12, 4, 0, &r) && r.shape->pieceCount == 8);   // straight only
        expect(!WideTrackPlanRoute(4, 4, 4, 4, 0, &r));   // a click lays nothing
    }

    it("a drag from a line's open end continues that line; behind it is refused") {
        Fresh();
        wideCurveRadius = 1;
        int li = RouteLay(4, 4, 12, 4);   // east, 8 pieces
        expect(li >= 0 && WideTrackOpenEndAt(12, 4, 0) && WideTrackOpenEndAt(4, 4, 0));
        int c = WideCartSpawn(li, 5.0f, 1);
        WtRoute r;
        expect(!WideTrackPlanRoute(12, 4, 8, 4, 0, &r) || !r.ok);   // back over itself
        expect(RouteLay(12, 4, 16, 10) == li);                      // on and round a corner, south
        expect(wtLines[li].pieceCount == 8 + 3 + 1 + 5);
        expect(Near(wtCarts[c].s, 5.0f, 1e-4f));                    // the cart stays where it was
    }

    it("a drag from a line's start leads into it: the line gets longer at the front, carts and stops move along") {
        Fresh();
        wideCurveRadius = 1;
        int li = RouteLay(10, 4, 18, 4);   // east from (10, 4)
        int c = WideCartSpawn(li, 5.0f, 1);
        int st = WideStopAdd(li, 6.0f);
        expect(RouteLay(10, 4, 4, 4) == li);   // 6 cells west of its start
        expect(wtLines[li].pieceCount == 14);
        expect(wtLines[li].pieces[0].x == 4 && wtLines[li].pieces[0].y == 4 && wtLines[li].pieces[0].dir == 0);
        expect(Near(wtCarts[c].s, 11.0f, 1e-3f) && Near(wtStops[st].s, 12.0f, 1e-3f));
        float x, y, h;
        WideTrackPointAt(li, wtStops[st].s, &x, &y, &h);
        expect(Near(x, 16.0f, 1e-3f) && Near(y, 4.0f, 1e-3f));   // the stop is where it was
    }

    it("four drags close a loop (one corner per drag)") {
        Fresh();
        wideCurveRadius = 1;
        int li = RouteLay(5, 4, 14, 9);                 // east, corner, south: ends (14, 9) heading south
        expect(li >= 0 && !wtLines[li].closed);
        expect(RouteLay(14, 9, 4, 14) == li);           // on south, corner, west: (4, 14) heading west
        expect(RouteLay(4, 14, 3, 5) == li);            // corner, north: (3, 5) heading north
        WtRoute r;
        expect(WideTrackPlanRoute(3, 5, 5, 4, 0, &r) && r.ok && r.closes);   // corner, east into the start
        expect(RouteLay(3, 5, 5, 4) == li);
        expect(wtLines[li].closed);
        expect(!WideTrackOpenEndAt(5, 4, 0));
    }

    it("a straight may cross a straight at right angles: both get the crossing block") {
        Fresh();
        wideCurveRadius = 1;
        int a = RouteLay(4, 10, 30, 10);           // east-west on y = 10: rows 9, 10
        WtRoute r;
        expect(WideTrackPlanRoute(15, 4, 15, 16, 0, &r) && r.ok);   // north-south on x = 15: columns 14, 15
        int b = WideTrackApplyRoute(&r, NULL, 0);
        expect(b >= 0 && b != a);
        int crossA = 0, crossB = 0;
        for (int k = 0; k < wtLines[a].pieceCount; k++)
            if (wtLines[a].pieces[k].crossing) {
                crossA++;
                expect(wtLines[a].pieces[k].crossX == 14 && wtLines[a].pieces[k].crossY == 9);
            }
        for (int k = 0; k < wtLines[b].pieceCount; k++) if (wtLines[b].pieces[k].crossing) crossB++;
        expect(crossA == 2 && crossB == 2);
        WideTrackRemove(b);                        // the crossing goes with it
        crossA = 0;
        for (int k = 0; k < wtLines[a].pieceCount; k++) if (wtLines[a].pieces[k].crossing) crossA++;
        expect(crossA == 0);
    }

    it("ending on another track, crossing a corner, or off the map is refused") {
        Fresh();
        wideCurveRadius = 1;
        RouteLay(4, 10, 30, 10);
        RouteLay(34, 4, 40, 10);                   // east, corner at (39..40, 4..5), south
        WtRoute r;
        expect(WideTrackPlanRoute(15, 4, 15, 10, 0, &r) && !r.ok);   // stops half way across the track
        expect(WideTrackPlanRoute(15, 16, 15, 10, 0, &r) && !r.ok);  // from the other side, also half way
        expect(WideTrackPlanRoute(15, 16, 15, 9, 0, &r) && r.ok);    // right across: ends at the far edge
        expect(WideTrackPlanRoute(39, 1, 39, 8, 0, &r) && !r.ok);    // through the corner
        expect(!WideTrackPlanRoute(40, 20, 60, 20, 0, &r) || !r.ok); // off the 48-wide map
    }

    it("erasing the middle of a line leaves two lines; a cart and a stop on what's left stay") {
        Fresh();
        wideCurveRadius = 1;
        int li = RouteLay(4, 10, 40, 10);   // 36 pieces east along y = 10
        int c = WideCartSpawn(li, 30.0f, 1);   // nose at 30, tail at 27: in the far part
        int st = WideStopAdd(li, 5.0f);
        int lost = WideCartSpawn(li, 22.0f, 1);   // across the cut
        expect(WideTrackErase(24, 9, 25, 10, 0) == 2);   // cells x 24-25: pieces 20 and 21
        int lines = 0;
        for (int i = 0; i < WT_MAX_LINES; i++) if (wtLines[i].active) lines++;
        expect(lines == 2);
        expect(wtCarts[c].active && Near(wtCarts[c].s, 8.0f, 1e-3f));   // 30 - 22
        expect(!wtCarts[lost].active);
        expect(wtStops[st].active && Near(wtStops[st].s, 5.0f, 1e-3f));
        expect(wtLines[wtCarts[c].line].pieces[0].x == 26);
    }

    it("erasing a piece of a loop opens it into one line") {
        Fresh();
        wideCurveRadius = 1;
        int li = WideTrackLoop(8, 6, 0, 20, 10, NULL, 0);
        expect(li >= 0 && wtLines[li].closed);
        int pieces = wtLines[li].pieceCount;
        expect(WideTrackErase(14, 5, 14, 6, 0) == 1);
        int lines = 0, open = -1;
        for (int i = 0; i < WT_MAX_LINES; i++) if (wtLines[i].active) { lines++; open = i; }
        expect(lines == 1 && !wtLines[open].closed && wtLines[open].pieceCount == pieces - 1);
    }
}

// A long line: the rock by the west stop, the only hauler idle by the east stop, 80 cells away (the
// job search looks 50 cells round an item); the spatial grids built, as in the game
static int LongHaulSetup(void) {
    InitTestGrid(100, 20);
    gameSpeed = 1.0f;
    gameTime = 100.0;
    wideCartSpeed = 25.0f;
    wideCurveRadius = 1;
    wideRideChoice = true;
    ClearMovers();
    ClearItems();
    ClearStockpiles();
    ClearJobs();
    char err[96];
    int li = WideTrackLay(4, 10, 0, 0, "90", err, sizeof(err));
    WideStopAdd(li, 4.0f);
    WideStopAdd(li, 86.0f);
    WideCartSpawn(li, 45.0f, 1);
    int sp = CreateStockpile(12, 4, 0, 1, 1);
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == ITEM_ROCK);
    int it = SpawnItem(8.5f * CELL_SIZE, 7.5f * CELL_SIZE, 0.0f, ITEM_ROCK);
    Point goal = { 88, 7, 0 };
    InitMover(&movers[0], 88.5f * CELL_SIZE, 7.5f * CELL_SIZE, 0.0f, goal, MOVER_SPEED);
    moverCount = 1;
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
    BuildMoverSpatialGrid();
    InitItemSpatialGrid(gridWidth, gridHeight, gridDepth);
    BuildItemSpatialGrid();
    return it;
}

describe(widetrack_job_search) {
    it("a rock by one stop goes to an idle hauler by the other stop of the line, out of the usual reach") {
        int it = LongHaulSetup();
        wideRideJobs = true;
        AssignJobs();
        expect(movers[0].currentJobId >= 0);
        expect(movers[0].currentJobId >= 0 && jobs[movers[0].currentJobId].targetItem == it);
    }

    it("without haulers riding the search stays round the item") {
        LongHaulSetup();
        wideRideJobs = false;
        AssignJobs();
        expect(movers[0].currentJobId < 0);
        wideRideJobs = true;
    }

    it("a hauler far from every stop is not found") {
        LongHaulSetup();
        movers[0].x = 60.5f * CELL_SIZE;   // 52 cells from the rock, 26 from the east stop
        BuildMoverSpatialGrid();
        wideRideJobs = true;
        AssignJobs();
        expect(movers[0].currentJobId < 0);
    }
}

describe(widetrack_saved) {
    it("a save keeps the lines, carts and stops; a load lays the lines again the same") {
        Fresh();
        char err[96];
        int li = WideTrackLoop(8, 6, 1, 30, 16, err, sizeof(err));
        int lj = WideTrackLay(4, 30, 1, 0, "12", err, sizeof(err));
        int c = WideCartSpawn(li, 7.5f, 2);
        int st = WideStopAdd(lj, 6.0f);
        wideCarGap = 1.25f;
        float len = wtLines[li].length;
        int foot = wtLines[li].footCount, pieces = wtLines[li].pieceCount;
        expect(SaveWorld("/tmp/test_widetrack_save.bin"));
        ClearWideTrack();
        wideCarGap = 1.0f;
        expect(LoadWorld("/tmp/test_widetrack_save.bin"));
        expect(wtLines[li].active && wtLines[li].closed && wtLines[lj].active && !wtLines[lj].closed);
        expect(wtLines[li].pieceCount == pieces && wtLines[li].footCount == foot);
        expect(Near(wtLines[li].length, len, 1e-4f));
        expect(wtCarts[c].active && wtCarts[c].line == li && wtCarts[c].cars == 2 && Near(wtCarts[c].s, 7.5f, 1e-4f));
        expect(wtStops[st].active && wtStops[st].line == lj && Near(wtStops[st].s, 6.0f, 1e-4f));
        expect(Near(wideCarGap, 1.25f, 1e-6f));
        remove("/tmp/test_widetrack_save.bin");
    }

    it("a rider on its seat at the save rides on after the load and gets off at its stop") {
        int a, b;
        int li = RideSetup(&a, &b);
        int c = WideCartSpawn(li, 0.0f, 1);
        expect(WideRideJoin(0, a, b));
        WideTrackTick(1.0f);
        UntilSeated(0);
        expect(WideTrackRiding(0));
        expect(SaveWorld("/tmp/test_widetrack_save.bin"));
        ClearWideTrack();
        expect(!WideTrackRiding(0));
        expect(LoadWorld("/tmp/test_widetrack_save.bin"));
        bool seated = false;
        for (int k = 0; k < WT_MAX_SEATS; k++) seated = seated || wtCarts[c].seat[0][k] == 0;
        expect(WideTrackRiding(0) && seated);
        for (int t = 0; t < 80 && WideRideState(0) != WT_RIDE_ARRIVED; t++) WideTrackTick(0.25f);
        expect(WideRideState(0) == WT_RIDE_ARRIVED && wtCarts[c].atStop == b);
        remove("/tmp/test_widetrack_save.bin");
    }

    it("a world without wide track loads none") {
        Fresh();
        expect(SaveWorld("/tmp/test_widetrack_save.bin"));
        char err[96];
        WideTrackLay(4, 10, 0, 0, "5", err, sizeof(err));
        expect(LoadWorld("/tmp/test_widetrack_save.bin"));
        expect(!WideTrackAny() && WideCartCount() == 0);
        remove("/tmp/test_widetrack_save.bin");
    }
}

int main(int argc, char* argv[]) {
    test_verbose = c89spec_parse_args(argc, argv);
    if (!test_verbose) SetTraceLogLevel(LOG_NONE);
    test(widetrack_cells);
    test(widetrack_loop);
    test(widetrack_cars);
    test(widetrack_rides);
    test(widetrack_choice);
    test(widetrack_haul);
    test(widetrack_job_search);
    test(widetrack_draw_routes);
    test(widetrack_saved);
    return summary();
}
