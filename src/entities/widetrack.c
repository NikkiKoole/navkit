// widetrack.c - 2-wide track and carts, spike (see widetrack.h, docs/todo/world/trains-wide.md)
#include "widetrack.h"
#include "mover.h"
#include "../world/grid.h"
#include "../world/cell_defs.h"
#include "../core/time.h"
#include "action_queue.h"
#include "trains.h"
#include "jobs.h"
#include "../simulation/needs.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

WtLine wtLines[WT_MAX_LINES];
WtCart wtCarts[WT_MAX_CARTS];
WtStop wtStops[WT_MAX_STOPS];

float wideCartSpeed = 6.0f;
int   wideCurveRadius = 1;      // the tile look: tight corners (one 16x16 tile)
float wideCarLength = 3.0f;
float wideCarWidth = 2.0f;
float wideCarBogies = 1.5f;
float wideCarGap = 1.75f;      // enough for 3-cell cars round radius-1 corners
bool  wideTrackEnvelope = false;

int wideTrackShoves = 0;
int wideTrackMaxOffTrack = 0;
int wideRideBoardings = 0, wideRideArrivals = 0, wideRideStops = 0;
int wideRideChosen = 0, wideRideGaveUp = 0;
double wideRideExpectSec = 0.0, wideRideTookSec = 0.0, wideRideErrSec = 0.0;
int wideRideOwnArrivals = 0;
bool wideRideChoice = true;
bool wideRideJobs = true;
bool wideRideNeeds = true;
int wideRideWorkers = 0, wideRideLoaded = 0, wideRideNeedWalks = 0;

// Per mover ride state (saved: WideTrackSave)
static uint8_t wtRideState[MAX_MOVERS];        // WtRideState
static int8_t  wtRideFrom[MAX_MOVERS], wtRideTo[MAX_MOVERS];
static int8_t  wtRideCart[MAX_MOVERS], wtRideCar[MAX_MOVERS], wtRideSeat[MAX_MOVERS];
static uint8_t wtRideOwn[MAX_MOVERS];          // its own choice (not a queue step): walks on to wtRideGoal after
static Point   wtRideGoal[MAX_MOVERS];         // where it was going
static Point   wtRidePlat[MAX_MOVERS];         // the platform cell it walks to
static float   wtRideSince[MAX_MOVERS];        // gameTime it got in line
static float   wtRideGaveUpAt[MAX_MOVERS];     // gameTime it last gave up (0 = never)
static float   wtRideChoseAt[MAX_MOVERS];      // gameTime it chose the cart
static float   wtRideExpect[MAX_MOVERS];       // seconds it expected to the other stop
static uint8_t wtRideFree[MAX_MOVERS];         // its free-time state when it chose (a need's walk; changes: taken over)
static int     wtRideJob[MAX_MOVERS];          // the job whose carrying leg this own ride is (-1: none)
// Stepping on or off (WT_RIDE_BOARDING / ALIGHTING): from where, to the platform cell (off), how far
static float   wtStepFromX[MAX_MOVERS], wtStepFromY[MAX_MOVERS], wtStepT[MAX_MOVERS], wtStepDur[MAX_MOVERS];
static int16_t wtStepToX[MAX_MOVERS], wtStepToY[MAX_MOVERS];
static int     wtStepping;                     // movers stepping on or off (skip the pass when 0)
static int     wtOwnRides;                     // movers on an own-choice ride (skip the pass when 0)

static const int wtDx[4] = { 1, 0, -1, 0 };
static const int wtDy[4] = { 0, 1, 0, -1 };

#define WT_CURVE_STEP 0.25f   // cells of arc per polyline segment
#define WT_PI 3.14159265f
#define WT_EPS 0.01f          // a body edge lying exactly on a cell edge doesn't cover that cell

// Envelope cache (per line), redone when the line or the car shape changes
typedef struct {
    int gen;
    float length, width, bogies;
    int16_t x[WT_MAX_ENVELOPE], y[WT_MAX_ENVELOPE];
    uint8_t off[WT_MAX_ENVELOPE];
    int count, offCount, offCovered;
} WtEnvelope;
static WtEnvelope wtEnv[WT_MAX_LINES];
static int wtLineGen[WT_MAX_LINES];

void ClearWideTrack(void) {
    for (int i = 0; i < WT_MAX_LINES; i++) {
        wtLines[i].active = false;
        wtLineGen[i]++;
    }
    memset(wtCarts, 0, sizeof(wtCarts));
    memset(wtStops, 0, sizeof(wtStops));
    memset(wtRideState, 0, sizeof(wtRideState));
    memset(wtRideOwn, 0, sizeof(wtRideOwn));
    memset(wtRideGaveUpAt, 0, sizeof(wtRideGaveUpAt));
    for (int i = 0; i < MAX_MOVERS; i++) wtRideJob[i] = -1;
    wtOwnRides = 0;
    wtStepping = 0;
    wideTrackShoves = 0;
    wideTrackMaxOffTrack = 0;
    wideRideBoardings = wideRideArrivals = wideRideStops = 0;
    wideRideChosen = wideRideGaveUp = wideRideWorkers = wideRideLoaded = wideRideNeedWalks = 0;
    wideRideExpectSec = wideRideTookSec = wideRideErrSec = 0.0;
    wideRideOwnArrivals = 0;
}

bool WideTrackAny(void) {
    for (int i = 0; i < WT_MAX_LINES; i++) if (wtLines[i].active) return true;
    return false;
}

static void SetErr(char* err, int errLen, const char* msg) {
    if (err && errLen > 0) snprintf(err, (size_t)errLen, "%s", msg);
}

// ---------------------------------------------------------------------------
// Pieces
// ---------------------------------------------------------------------------

static void PieceEnd(const WtPiece* p, int* ex, int* ey, int* edir) {
    int dx = wtDx[p->dir], dy = wtDy[p->dir];
    if (p->kind == WT_STRAIGHT) {
        *ex = p->x + dx; *ey = p->y + dy; *edir = p->dir;
        return;
    }
    // side: right of heading (-dy, dx) on screen (y down), left (dy, -dx)
    int sx = p->turn > 0 ? -dy : dy, sy = p->turn > 0 ? dx : -dx;
    *ex = p->x + p->radius * (dx + sx);
    *ey = p->y + p->radius * (dy + sy);
    *edir = (p->dir + (p->turn > 0 ? 1 : 3)) % 4;
}

static void CurveCentre(const WtPiece* p, int* cx, int* cy) {
    int dx = wtDx[p->dir], dy = wtDy[p->dir];
    int sx = p->turn > 0 ? -dy : dy, sy = p->turn > 0 ? dx : -dx;
    *cx = p->x + p->radius * sx;
    *cy = p->y + p->radius * sy;
}

// Cells whose centre lies within the 2-wide band (|distance to the centre line| < 1).
// A straight: the two cells either side. A curve: the ring of cells round its centre vertex.
int WideTrackPieceCells(const WtPiece* p, int16_t* outX, int16_t* outY, int max) {
    int n = 0;
    if (p->kind == WT_STRAIGHT) {
        int dx = wtDx[p->dir], dy = wtDy[p->dir];
        // the unit square the piece runs along: top-left corner (mx, my)
        int mx = dx < 0 ? p->x - 1 : p->x, my = dy < 0 ? p->y - 1 : p->y;
        if (dy == 0) {   // east-west on the horizontal line y: rows y-1 and y
            if (n < max) { outX[n] = (int16_t)mx; outY[n] = (int16_t)(p->y - 1); n++; }
            if (n < max) { outX[n] = (int16_t)mx; outY[n] = (int16_t)p->y; n++; }
        } else {         // north-south on the vertical line x: columns x-1 and x
            if (n < max) { outX[n] = (int16_t)(p->x - 1); outY[n] = (int16_t)my; n++; }
            if (n < max) { outX[n] = (int16_t)p->x; outY[n] = (int16_t)my; n++; }
        }
        return n;
    }
    int cx, cy, ex, ey, ed;
    CurveCentre(p, &cx, &cy);
    PieceEnd(p, &ex, &ey, &ed);
    int qx = (p->x - cx) + (ex - cx), qy = (p->y - cy) + (ey - cy);   // the quadrant it sweeps
    int sgx = qx > 0 ? 1 : -1, sgy = qy > 0 ? 1 : -1;
    int R = p->radius;
    for (int j = 0; j <= R; j++)
        for (int i = 0; i <= R; i++) {
            float d = hypotf(i + 0.5f, j + 0.5f);
            // radius 1: the corner is the whole 2x2 block (one 16x16 tile); its outer cell is
            // only clipped by the arc but the tile covers it
            if (R > 1 && fabsf(d - (float)R) >= 1.0f) continue;
            if (n >= max) return n;
            outX[n] = (int16_t)(cx + (sgx > 0 ? i : -1 - i));
            outY[n] = (int16_t)(cy + (sgy > 0 ? j : -1 - j));
            n++;
        }
    return n;
}

// ---------------------------------------------------------------------------
// Laying
// ---------------------------------------------------------------------------

static bool AddPoint(WtLine* L, float x, float y) {
    if (L->pointCount >= WT_MAX_POINTS) return false;
    int i = L->pointCount++;
    L->ptX[i] = x; L->ptY[i] = y;
    L->ptS[i] = i == 0 ? 0.0f : L->ptS[i - 1] + hypotf(x - L->ptX[i - 1], y - L->ptY[i - 1]);
    return true;
}

static bool CompilePiece(WtLine* L, WtPiece* p) {
    p->p0 = L->pointCount - 1;
    int ex, ey, ed;
    PieceEnd(p, &ex, &ey, &ed);
    if (p->kind == WT_STRAIGHT) {
        if (!AddPoint(L, (float)ex, (float)ey)) return false;
    } else {
        int cx, cy;
        CurveCentre(p, &cx, &cy);
        float a0 = atan2f((float)(p->y - cy), (float)(p->x - cx));
        float sweep = (p->turn > 0 ? 1.0f : -1.0f) * WT_PI * 0.5f;   // right = clockwise on screen
        int segs = (int)ceilf((float)p->radius * WT_PI * 0.5f / WT_CURVE_STEP);
        for (int k = 1; k <= segs; k++) {
            float a = a0 + sweep * (float)k / (float)segs;
            float x = k == segs ? (float)ex : cx + p->radius * cosf(a);
            float y = k == segs ? (float)ey : cy + p->radius * sinf(a);
            if (!AddPoint(L, x, y)) return false;
        }
    }
    p->p1 = L->pointCount - 1;
    return true;
}

static bool BuildFootprint(WtLine* L, char* err, int errLen) {
    uint8_t* seen = calloc((size_t)gridWidth * (size_t)gridHeight, 1);
    if (!seen) { SetErr(err, errLen, "out of memory"); return false; }
    L->footCount = 0;
    int16_t cx[64], cy[64];
    for (int i = 0; i < L->pieceCount; i++) {
        int n = WideTrackPieceCells(&L->pieces[i], cx, cy, 64);
        for (int k = 0; k < n; k++) {
            if (cx[k] < 0 || cy[k] < 0 || cx[k] >= gridWidth || cy[k] >= gridHeight) {
                free(seen);
                SetErr(err, errLen, "the track runs off the map");
                return false;
            }
            size_t idx = (size_t)cy[k] * (size_t)gridWidth + (size_t)cx[k];
            if (seen[idx]) continue;
            if (L->footCount >= WT_MAX_FOOT) { free(seen); SetErr(err, errLen, "track too long"); return false; }
            seen[idx] = 1;
            L->footX[L->footCount] = cx[k];
            L->footY[L->footCount] = cy[k];
            L->footCount++;
        }
    }
    free(seen);
    return true;
}

// A piece to lay: what it is; where comes from laying
typedef struct { uint8_t kind; int8_t turn; int16_t radius; } WtProto;

// Lay pieces from vertex (x, y) heading dir into L (not a live line: the caller copies it in)
static bool BuildLine(WtLine* L, int x, int y, int z, int dir, const WtProto* pr, int n, char* err, int errLen) {
    if (z < 0 || z >= gridDepth || x < 0 || y < 0 || x > gridWidth || y > gridHeight) {
        SetErr(err, errLen, "start is off the map");
        return false;
    }
    if (dir < 0 || dir > 3) { SetErr(err, errLen, "heading must be 0-3 (e, s, w, n)"); return false; }
    if (n <= 0) { SetErr(err, errLen, "empty spec"); return false; }
    if (n > WT_MAX_PIECES) { SetErr(err, errLen, "too many pieces"); return false; }
    L->active = false;
    L->pieceCount = 0;
    L->pointCount = 0;
    L->z = z;
    int px = x, py = y, pd = dir;
    AddPoint(L, (float)px, (float)py);
    for (int k = 0; k < n; k++) {
        WtPiece* p = &L->pieces[L->pieceCount++];
        memset(p, 0, sizeof(*p));
        p->kind = pr[k].kind;
        p->turn = pr[k].turn;
        p->radius = pr[k].radius;
        p->x = (int16_t)px; p->y = (int16_t)py; p->dir = (uint8_t)pd;
        if (!CompilePiece(L, p)) { SetErr(err, errLen, "track too long"); return false; }
        PieceEnd(p, &px, &py, &pd);
    }
    if (!BuildFootprint(L, err, errLen)) return false;
    L->length = L->ptS[L->pointCount - 1];
    L->closed = (px == x && py == y && pd == dir);
    return true;
}

static WtLine wtBuild;   // a line being built (big: not on the stack)

// Copy a built line into slot li (live)
static void RecomputeCrossings(void);

static void PutLine(int li, const WtLine* L) {
    wtLines[li] = *L;
    wtLines[li].active = true;
    wtLineGen[li]++;
    RecomputeCrossings();
}

static int FreeLineSlot(void) {
    for (int i = 0; i < WT_MAX_LINES; i++) if (!wtLines[i].active) return i;
    return -1;
}

int WideTrackLay(int x, int y, int z, int dir, const char* spec, char* err, int errLen) {
    static WtProto pr[WT_MAX_PIECES];
    int n = 0;
    int R = wideCurveRadius < 1 ? 1 : wideCurveRadius;
    for (const char* c = spec; *c; c++) {
        int count = 0;
        WtProto proto = { 0 };
        if (*c >= '0' && *c <= '9') {
            while (c[0] >= '0' && c[0] <= '9') { count = count * 10 + (c[0] - '0'); c++; }
            c--;
            proto.kind = WT_STRAIGHT;
        } else if (*c == 'R' || *c == 'r' || *c == 'L' || *c == 'l') {
            count = 1;
            proto.kind = WT_CURVE;
            proto.turn = (*c == 'R' || *c == 'r') ? 1 : -1;
            proto.radius = (int16_t)R;
        } else if (*c == ' ' || *c == ',') {
            continue;
        } else {
            SetErr(err, errLen, "spec: numbers (straights), R and L (curves) only");
            return -1;
        }
        for (int k = 0; k < count; k++) {
            if (n >= WT_MAX_PIECES) { SetErr(err, errLen, "too many pieces"); return -1; }
            pr[n++] = proto;
        }
    }
    int li = FreeLineSlot();
    if (li < 0) { SetErr(err, errLen, "too many lines"); return -1; }
    if (!BuildLine(&wtBuild, x, y, z, dir, pr, n, err, errLen)) return -1;
    PutLine(li, &wtBuild);
    return li;
}

int WideTrackLoop(int x, int y, int z, int w, int h, char* err, int errLen) {
    int R = wideCurveRadius < 1 ? 1 : wideCurveRadius;
    if (w < 2 * R || h < 2 * R) { SetErr(err, errLen, "loop smaller than two curves"); return -1; }
    char spec[64];
    snprintf(spec, sizeof(spec), "%dR%dR%dR%dR", w - 2 * R, h - 2 * R, w - 2 * R, h - 2 * R);
    return WideTrackLay(x + R, y, z, 0, spec, err, errLen);
}

static void UnseatAll(int ci);
static void RemoveStop(int stop);
static float TrainLength(int cars);
static bool LineHasCell(const WtLine* L, int x, int y);

// ---------------------------------------------------------------------------
// Drawing with the mouse: routes and erasing
// ---------------------------------------------------------------------------

// Two straights crossing at right angles: the 2x2 block they share (top-left cell)
static bool CrossBlock(const WtPiece* a, const WtPiece* b, int* bx, int* by) {
    if (a->kind != WT_STRAIGHT || b->kind != WT_STRAIGHT) return false;
    bool aEW = (a->dir & 1) == 0, bEW = (b->dir & 1) == 0;
    if (aEW == bEW) return false;
    const WtPiece* hz = aEW ? a : b;
    const WtPiece* vt = aEW ? b : a;
    int col = wtDx[hz->dir] < 0 ? hz->x - 1 : hz->x;   // the column the east-west piece is
    int row = wtDy[vt->dir] < 0 ? vt->y - 1 : vt->y;   // the row the north-south piece is
    if (col < vt->x - 1 || col > vt->x || row < hz->y - 1 || row > hz->y) return false;
    *bx = vt->x - 1;
    *by = hz->y - 1;
    return true;
}

// Mark L's straights that cross a straight of a live line (or another piece of L itself)
static void MarkCrossings(WtLine* L, int self) {
    for (int k = 0; k < L->pieceCount; k++) {
        WtPiece* a = &L->pieces[k];
        a->crossing = 0;
        if (a->kind != WT_STRAIGHT) continue;
        for (int li = 0; li < WT_MAX_LINES && !a->crossing; li++) {
            const WtLine* O = &wtLines[li];
            if (!O->active || O->z != L->z) continue;
            for (int j = 0; j < O->pieceCount; j++) {
                if (li == self && j == k) continue;
                int bx, by;
                if (!CrossBlock(a, &O->pieces[j], &bx, &by)) continue;
                a->crossing = 1;
                a->crossX = (int16_t)bx;
                a->crossY = (int16_t)by;
                break;
            }
        }
    }
}

static void RecomputeCrossings(void) {
    for (int li = 0; li < WT_MAX_LINES; li++)
        if (wtLines[li].active) MarkCrossings(&wtLines[li], li);
}

static WtLine wtRouteShape;    // the planned route alone (WtRoute.shape)
static WtProto wtRouteProtos[WT_MAX_PIECES];
static int wtRouteCount, wtRouteX0, wtRouteY0, wtRouteZ, wtRouteDir0;

static void LineStart(const WtLine* L, int* x, int* y, int* dir) {
    *x = L->pieces[0].x; *y = L->pieces[0].y; *dir = L->pieces[0].dir;
}

static void LineEnd(const WtLine* L, int* x, int* y, int* dir) {
    PieceEnd(&L->pieces[L->pieceCount - 1], x, y, dir);
}

static int HeadingOf(int dx, int dy) {   // a unit step -> 0 e, 1 s, 2 w, 3 n
    return dx > 0 ? 0 : dy > 0 ? 1 : dx < 0 ? 2 : 3;
}

// An open line with an end on (x, y, z): the line, and the heading leaving the line there
static int OpenEndAt(int x, int y, int z, int* outDir, bool* atStart) {
    for (int i = 0; i < WT_MAX_LINES; i++) {
        const WtLine* L = &wtLines[i];
        if (!L->active || L->closed || L->z != z || L->pieceCount == 0) continue;
        int ex, ey, ed;
        LineEnd(L, &ex, &ey, &ed);
        if (ex == x && ey == y) { *outDir = ed; *atStart = false; return i; }
        LineStart(L, &ex, &ey, &ed);
        if (ex == x && ey == y) { *outDir = (ed + 2) % 4; *atStart = true; return i; }
    }
    return -1;
}

bool WideTrackOpenEndAt(int x, int y, int z) {
    int d;
    bool s;
    return OpenEndAt(x, y, z, &d, &s) >= 0;
}

static bool ProtoPush(WtProto p) {
    if (wtRouteCount >= WT_MAX_PIECES) return false;
    wtRouteProtos[wtRouteCount++] = p;
    return true;
}

// The pieces from (x0, y0) toward (x1, y1): the first leg along dir0 (or along the longer side when
// dir0 < 0), then a curve toward the rest, then the second leg. False with *why: can't.
static bool RouteProtos(int x0, int y0, int x1, int y1, int dir0, int* firstDir, char* why, int whyLen) {
    int R = wideCurveRadius < 1 ? 1 : wideCurveRadius;
    int dx = x1 - x0, dy = y1 - y0;
    wtRouteCount = 0;
    if (dir0 < 0) {
        if (dx == 0 && dy == 0) { snprintf(why, (size_t)whyLen, "drag to lay track"); return false; }
        dir0 = abs(dx) >= abs(dy) ? HeadingOf(dx > 0 ? 1 : -1, 0) : HeadingOf(0, dy > 0 ? 1 : -1);
    }
    *firstDir = dir0;
    int fx = wtDx[dir0], fy = wtDy[dir0];
    int fwd = dx * fx + dy * fy;                 // along the first leg
    int lat = dx * (-fy) + dy * fx;              // to its right (screen: y down)
    if (fwd < 0) { snprintf(why, (size_t)whyLen, "behind the end of the line"); return false; }
    if (abs(lat) < R) {                          // too little sideways for a curve: straight on
        if (fwd == 0) { snprintf(why, (size_t)whyLen, "drag along the line"); return false; }
        for (int k = 0; k < fwd; k++) if (!ProtoPush((WtProto){ WT_STRAIGHT, 0, 0 })) goto toolong;
        return true;
    }
    if (fwd < R) { snprintf(why, (size_t)whyLen, "too close for a curve"); return false; }
    for (int k = 0; k < fwd - R; k++) if (!ProtoPush((WtProto){ WT_STRAIGHT, 0, 0 })) goto toolong;
    if (!ProtoPush((WtProto){ WT_CURVE, (int8_t)(lat > 0 ? 1 : -1), (int16_t)R })) goto toolong;
    for (int k = 0; k < abs(lat) - R; k++) if (!ProtoPush((WtProto){ WT_STRAIGHT, 0, 0 })) goto toolong;
    return true;
toolong:
    snprintf(why, (size_t)whyLen, "too long");
    return false;
}

static bool PieceHasCell(const WtPiece* p, int x, int y) {
    int16_t xs[64], ys[64];
    int n = WideTrackPieceCells(p, xs, ys, 64);
    for (int k = 0; k < n; k++) if (xs[k] == x && ys[k] == y) return true;
    return false;
}

// The route's cells: walkable, and off other track except at proper crossings: a straight over a
// perpendicular straight, both tracks right across the 2x2 block
static bool RouteCellsFree(const WtLine* shape, char* why, int whyLen) {
    for (int k = 0; k < shape->footCount; k++) {
        int x = shape->footX[k], y = shape->footY[k];
        if (!IsCellWalkableAt(shape->z, y, x)) { snprintf(why, (size_t)whyLen, "blocked at %d,%d", x, y); return false; }
    }
    for (int k = 0; k < shape->pieceCount; k++) {
        const WtPiece* p = &shape->pieces[k];
        int16_t xs[64], ys[64];
        int n = WideTrackPieceCells(p, xs, ys, 64);
        for (int c = 0; c < n; c++) {
            for (int li = 0; li < WT_MAX_LINES; li++) {
                const WtLine* O = &wtLines[li];
                if (!O->active || O->z != shape->z || !LineHasCell(O, xs[c], ys[c])) continue;
                for (int j = 0; j < O->pieceCount; j++) {
                    if (!PieceHasCell(&O->pieces[j], xs[c], ys[c])) continue;
                    int bx, by;
                    if (!CrossBlock(p, &O->pieces[j], &bx, &by)) {
                        snprintf(why, (size_t)whyLen, "crosses track at %d,%d (straight over straight only)", xs[c], ys[c]);
                        return false;
                    }
                    for (int q = 0; q < 4; q++) {
                        int cx = bx + (q & 1), cy = by + (q >> 1);
                        if (!LineHasCell(shape, cx, cy) || !LineHasCell(O, cx, cy)) {
                            snprintf(why, (size_t)whyLen, "a crossing needs both tracks right across");
                            return false;
                        }
                    }
                }
            }
        }
    }
    return true;
}

bool WideTrackPlanRoute(int x0, int y0, int x1, int y1, int z, WtRoute* out) {
    memset(out, 0, sizeof(*out));
    out->line = -1;
    out->endX = x1; out->endY = y1;
    int dir0 = -1;
    out->line = OpenEndAt(x0, y0, z, &dir0, &out->atStart);
    if (out->line < 0) dir0 = -1;
    int first;
    if (!RouteProtos(x0, y0, x1, y1, dir0, &first, out->why, sizeof(out->why))) return false;
    char err[64];
    if (!BuildLine(&wtRouteShape, x0, y0, z, first, wtRouteProtos, wtRouteCount, err, sizeof(err))) {
        snprintf(out->why, sizeof(out->why), "%s", err);
        return false;
    }
    wtRouteX0 = x0; wtRouteY0 = y0; wtRouteZ = z; wtRouteDir0 = first;
    out->shape = &wtRouteShape;
    int ex, ey, ed;
    LineEnd(&wtRouteShape, &ex, &ey, &ed);
    out->endX = ex; out->endY = ey;
    if (out->line >= 0) {   // does it come back round to the line's other end, the right way?
        const WtLine* L = &wtLines[out->line];
        int ox, oy, od;
        if (out->atStart) { LineEnd(L, &ox, &oy, &od); od = (od + 2) % 4; }
        else LineStart(L, &ox, &oy, &od);
        out->closes = ex == ox && ey == oy && ed == od;
    }
    out->ok = RouteCellsFree(&wtRouteShape, out->why, sizeof(out->why));
    MarkCrossings(&wtRouteShape, -1);
    if (out->ok && out->line < 0 && FreeLineSlot() < 0) {
        out->ok = false;
        snprintf(out->why, sizeof(out->why), "too many lines");
    }
    return true;
}

static void ProtosOf(const WtLine* L, WtProto* out) {
    for (int k = 0; k < L->pieceCount; k++)
        out[k] = (WtProto){ L->pieces[k].kind, L->pieces[k].turn, L->pieces[k].radius };
}

int WideTrackApplyRoute(const WtRoute* r, char* err, int errLen) {
    if (!r->ok || !r->shape || r->shape != &wtRouteShape) { SetErr(err, errLen, r->why[0] ? r->why : "nothing to lay"); return -1; }
    if (r->line < 0) {
        int li = FreeLineSlot();
        if (li < 0) { SetErr(err, errLen, "too many lines"); return -1; }
        PutLine(li, &wtRouteShape);
        return li;
    }
    static WtProto pr[WT_MAX_PIECES];
    const WtLine* L = &wtLines[r->line];
    int n = L->pieceCount, add = wtRouteCount;
    if (n + add > WT_MAX_PIECES) { SetErr(err, errLen, "too many pieces"); return -1; }
    int sx, sy, sd;
    float shift = 0.0f;
    if (!r->atStart) {   // the route runs on from the end
        ProtosOf(L, pr);
        for (int k = 0; k < add; k++) pr[n + k] = wtRouteProtos[k];
        LineStart(L, &sx, &sy, &sd);
    } else {             // the route, turned round, leads into the start
        for (int k = 0; k < add; k++) {
            WtProto p = wtRouteProtos[add - 1 - k];
            p.turn = (int8_t)-p.turn;
            pr[k] = p;
        }
        ProtosOf(L, pr + add);
        int ex, ey, ed;
        LineEnd(&wtRouteShape, &ex, &ey, &ed);
        sx = ex; sy = ey; sd = (ed + 2) % 4;
        shift = wtRouteShape.length;
    }
    if (!BuildLine(&wtBuild, sx, sy, L->z, sd, pr, n + add, err, errLen)) return -1;
    int li = r->line;
    PutLine(li, &wtBuild);
    if (shift != 0.0f) {   // what was on the line moves along with its start
        for (int i = 0; i < WT_MAX_CARTS; i++) if (wtCarts[i].active && wtCarts[i].line == li) wtCarts[i].s += shift;
        for (int i = 0; i < WT_MAX_STOPS; i++) if (wtStops[i].active && wtStops[i].line == li) wtStops[i].s += shift;
    }
    return li;
}

static bool PieceInRect(const WtPiece* p, int x1, int y1, int x2, int y2) {
    int16_t xs[64], ys[64];
    int n = WideTrackPieceCells(p, xs, ys, 64);
    for (int k = 0; k < n; k++)
        if (xs[k] >= x1 && xs[k] <= x2 && ys[k] >= y1 && ys[k] <= y2) return true;
    return false;
}

// s on the old line -> distance into a part that starts at s0 (a loop wraps), or -1 if not in it
static float IntoRun(float sv, float s0, float runLen, bool closed, float len) {
    float d = sv - s0;
    if (closed) { d = fmodf(d, len); if (d < 0.0f) d += len; }
    return (d >= 0.0f && d <= runLen) ? d : -1.0f;
}

int WideTrackErase(int x1, int y1, int x2, int y2, int z) {
    int removed = 0;
    static WtProto pr[WT_MAX_PIECES];
    static uint8_t hit[WT_MAX_PIECES];
    static WtLine old;
    for (int li = 0; li < WT_MAX_LINES; li++) {
        WtLine* L = &wtLines[li];
        if (!L->active || L->z != z) continue;
        int n = L->pieceCount, hits = 0, firstHit = -1;
        for (int k = 0; k < n; k++) {
            hit[k] = PieceInRect(&L->pieces[k], x1, y1, x2, y2);
            if (hit[k]) { hits++; if (firstHit < 0) firstHit = k; }
        }
        if (hits == 0) continue;
        removed += hits;
        old = *L;   // to place carts and stops on the parts that stay
        bool closed = old.closed;
        float len = old.length;
        L->active = false;
        wtLineGen[li]++;
        bool cartMoved[WT_MAX_CARTS] = { 0 }, stopMoved[WT_MAX_STOPS] = { 0 };
        // runs of pieces that stay, in line order (a loop: starting after a removed piece)
        int start = closed ? firstHit + 1 : 0;
        int k = 0;
        while (k < n) {
            if (hit[(start + k) % n]) { k++; continue; }
            int run0 = k;
            while (k < n && !hit[(start + k) % n]) k++;
            int runN = k - run0;
            int p0 = (start + run0) % n;
            for (int j = 0; j < runN; j++) {
                const WtPiece* p = &old.pieces[(p0 + j) % n];
                pr[j] = (WtProto){ p->kind, p->turn, p->radius };
            }
            const WtPiece* first = &old.pieces[p0];
            char err[64];
            int slot = FreeLineSlot();
            if (slot < 0 || !BuildLine(&wtBuild, first->x, first->y, z, first->dir, pr, runN, err, sizeof(err))) continue;
            PutLine(slot, &wtBuild);
            float s0 = old.ptS[first->p0], runLen = wtBuild.length;
            for (int i = 0; i < WT_MAX_STOPS; i++) {
                WtStop* st = &wtStops[i];
                if (!st->active || st->line != li || stopMoved[i]) continue;
                float d = IntoRun(st->s, s0, runLen, closed, len);
                if (d < 0.0f) continue;
                st->line = slot; st->s = d; stopMoved[i] = true;
            }
            for (int i = 0; i < WT_MAX_CARTS; i++) {   // a cart whose whole train is on this part stays
                WtCart* c = &wtCarts[i];
                if (!c->active || c->line != li || cartMoved[i]) continue;
                float total = TrainLength(c->cars);
                float nose = IntoRun(c->s, s0, runLen, closed, len);
                float tail = IntoRun(c->s - c->dirSign * total, s0, runLen, closed, len);
                if (nose < 0.0f || tail < 0.0f) continue;
                c->line = slot; c->s = nose; c->atStop = -1; cartMoved[i] = true;
            }
        }
        for (int i = 0; i < WT_MAX_CARTS; i++)   // carts on removed pieces go (riders stand up)
            if (wtCarts[i].active && wtCarts[i].line == li && !cartMoved[i]) { UnseatAll(i); wtCarts[i].active = false; }
        for (int i = 0; i < WT_MAX_STOPS; i++)   // and stops
            if (wtStops[i].active && wtStops[i].line == li && !stopMoved[i]) RemoveStop(i);
    }
    if (removed > 0) RecomputeCrossings();
    return removed;
}

bool WideTrackRemove(int line) {
    if (line < 0 || line >= WT_MAX_LINES || !wtLines[line].active) return false;
    wtLines[line].active = false;
    wtLineGen[line]++;
    for (int i = 0; i < WT_MAX_CARTS; i++)
        if (wtCarts[i].active && wtCarts[i].line == line) { UnseatAll(i); wtCarts[i].active = false; }
    RecomputeCrossings();
    return true;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

void WideTrackPointAt(int line, float s, float* x, float* y, float* heading) {
    const WtLine* L = &wtLines[line];
    if (L->pointCount < 2) { *x = L->ptX[0]; *y = L->ptY[0]; *heading = 0.0f; return; }
    if (L->closed) {
        s = fmodf(s, L->length);
        if (s < 0.0f) s += L->length;
    } else {
        if (s < 0.0f) s = 0.0f;
        if (s > L->length) s = L->length;
    }
    int lo = 0, hi = L->pointCount - 2;
    while (lo < hi) {   // last segment i with ptS[i] <= s
        int mid = (lo + hi + 1) / 2;
        if (L->ptS[mid] <= s) lo = mid; else hi = mid - 1;
    }
    float segLen = L->ptS[lo + 1] - L->ptS[lo];
    float t = segLen > 0.0f ? (s - L->ptS[lo]) / segLen : 0.0f;
    float dx = L->ptX[lo + 1] - L->ptX[lo], dy = L->ptY[lo + 1] - L->ptY[lo];
    *x = L->ptX[lo] + dx * t;
    *y = L->ptY[lo] + dy * t;
    *heading = atan2f(dy, dx);
}

static bool LineHasCell(const WtLine* L, int x, int y) {
    for (int i = 0; i < L->footCount; i++)
        if (L->footX[i] == x && L->footY[i] == y) return true;
    return false;
}

int WideTrackLineAt(int x, int y, int z) {
    for (int i = 0; i < WT_MAX_LINES; i++)
        if (wtLines[i].active && wtLines[i].z == z && LineHasCell(&wtLines[i], x, y)) return i;
    return -1;
}

// Rotated rectangle against unit cell squares: separating axes x, y, heading, normal
int WideCarCells(float cx, float cy, float heading, float length, float width,
                 int16_t* outX, int16_t* outY, int max) {
    float hx = cosf(heading), hy = sinf(heading), nx = -hy, ny = hx;
    float hl = length * 0.5f - WT_EPS, hw = width * 0.5f - WT_EPS;
    float ex = hl * fabsf(hx) + hw * fabsf(nx), ey = hl * fabsf(hy) + hw * fabsf(ny);
    int x0 = (int)floorf(cx - ex), x1 = (int)floorf(cx + ex);
    int y0 = (int)floorf(cy - ey), y1 = (int)floorf(cy + ey);
    float sqH = 0.5f * (fabsf(hx) + fabsf(hy)), sqN = 0.5f * (fabsf(nx) + fabsf(ny));
    int n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (fabsf(dx) >= 0.5f + ex || fabsf(dy) >= 0.5f + ey) continue;
            if (fabsf(dx * hx + dy * hy) >= hl + sqH) continue;
            if (fabsf(dx * nx + dy * ny) >= hw + sqN) continue;
            if (n >= max) return n;
            outX[n] = (int16_t)x; outY[n] = (int16_t)y;
            n++;
        }
    return n;
}

static bool BodyCoversCentre(float cx, float cy, float heading, float length, float width, int x, int y) {
    float dx = x + 0.5f - cx, dy = y + 0.5f - cy, hx = cosf(heading), hy = sinf(heading);
    return fabsf(dx * hx + dy * hy) < length * 0.5f && fabsf(-dx * hy + dy * hx) < width * 0.5f;
}

static float CarBogies(void) {
    return wideCarBogies > wideCarLength ? wideCarLength : wideCarBogies;
}

// A car centred at sc along the line: bogies at sc +- bogies/2, body along the chord
static void CarPoseAt(int line, float sc, float* cx, float* cy, float* heading) {
    float b = CarBogies() * 0.5f;
    float fx, fy, rx, ry, h;
    WideTrackPointAt(line, sc + b, &fx, &fy, &h);
    WideTrackPointAt(line, sc - b, &rx, &ry, &h);
    *cx = (fx + rx) * 0.5f;
    *cy = (fy + ry) * 0.5f;
    if (b > 0.0f && (fabsf(fx - rx) > 1e-5f || fabsf(fy - ry) > 1e-5f)) *heading = atan2f(fy - ry, fx - rx);
    else WideTrackPointAt(line, sc, cx, cy, heading);
}

int WideCartSpawn(int line, float s, int cars) {
    if (line < 0 || line >= WT_MAX_LINES || !wtLines[line].active) return -1;
    if (cars < 1) cars = 1;
    if (cars > WT_MAX_CARS) cars = WT_MAX_CARS;
    for (int i = 0; i < WT_MAX_CARTS; i++) {
        if (wtCarts[i].active) continue;
        WtCart* c = &wtCarts[i];
        memset(c, 0, sizeof(*c));
        c->active = true;
        c->line = line;
        c->dirSign = 1;
        c->cars = cars;
        c->atStop = -1;
        memset(c->seat, 0xff, sizeof(c->seat));
        float total = cars * wideCarLength + (cars - 1) * wideCarGap;
        const WtLine* L = &wtLines[line];
        if (!L->closed) {   // keep the whole train on an open line
            if (s < total) s = total;
            if (s > L->length) s = L->length;
        }
        c->s = s;
        return i;
    }
    return -1;
}

int WideCartCount(void) {
    int n = 0;
    for (int i = 0; i < WT_MAX_CARTS; i++) if (wtCarts[i].active) n++;
    return n;
}

void WideCarPose(int cart, int car, float* cx, float* cy, float* heading) {
    const WtCart* c = &wtCarts[cart];
    float sc = c->s - c->dirSign * (wideCarLength * 0.5f + car * (wideCarLength + wideCarGap));
    CarPoseAt(c->line, sc, cx, cy, heading);
}

int WideCarCellsOffTrack(int cart, int car) {
    float cx, cy, h;
    WideCarPose(cart, car, &cx, &cy, &h);
    int16_t xs[128], ys[128];
    int n = WideCarCells(cx, cy, h, wideCarLength, wideCarWidth, xs, ys, 128);
    const WtLine* L = &wtLines[wtCarts[cart].line];
    int off = 0;
    for (int i = 0; i < n; i++) if (!LineHasCell(L, xs[i], ys[i])) off++;
    return off;
}

static void RectCorners(float cx, float cy, float h, float hl, float hw, float* xs, float* ys) {
    float hx = cosf(h), hy = sinf(h), nx = -hy, ny = hx;
    for (int k = 0; k < 4; k++) {
        float a = (k == 0 || k == 3) ? hl : -hl, b = (k < 2) ? hw : -hw;
        xs[k] = cx + a * hx + b * nx;
        ys[k] = cy + a * hy + b * ny;
    }
}

bool WideCarsOverlap(int cart) {
    const WtCart* c = &wtCarts[cart];
    float hl = wideCarLength * 0.5f - WT_EPS, hw = wideCarWidth * 0.5f - WT_EPS;
    for (int k = 0; k + 1 < c->cars; k++) {
        float ax[4], ay[4], bx[4], by[4], cx, cy, h1, h2;
        WideCarPose(cart, k, &cx, &cy, &h1);
        RectCorners(cx, cy, h1, hl, hw, ax, ay);
        WideCarPose(cart, k + 1, &cx, &cy, &h2);
        RectCorners(cx, cy, h2, hl, hw, bx, by);
        bool separated = false;
        float axes[4] = { h1, h1 + WT_PI * 0.5f, h2, h2 + WT_PI * 0.5f };
        for (int a = 0; a < 4 && !separated; a++) {
            float ux = cosf(axes[a]), uy = sinf(axes[a]);
            float amin = 1e9f, amax = -1e9f, bmin = 1e9f, bmax = -1e9f;
            for (int i = 0; i < 4; i++) {
                float pa = ax[i] * ux + ay[i] * uy, pb = bx[i] * ux + by[i] * uy;
                amin = fminf(amin, pa); amax = fmaxf(amax, pa);
                bmin = fminf(bmin, pb); bmax = fmaxf(bmax, pb);
            }
            if (amax <= bmin || bmax <= amin) separated = true;
        }
        if (!separated) return true;
    }
    return false;
}

int WideTrackEnvelope(int line, int* offTouched, int* offCovered) {
    if (line < 0 || line >= WT_MAX_LINES || !wtLines[line].active) {
        if (offTouched) *offTouched = 0;
        if (offCovered) *offCovered = 0;
        return 0;
    }
    WtEnvelope* e = &wtEnv[line];
    if (e->gen != wtLineGen[line] || e->length != wideCarLength || e->width != wideCarWidth || e->bogies != wideCarBogies) {
        const WtLine* L = &wtLines[line];
        size_t cells = (size_t)gridWidth * (size_t)gridHeight;
        uint8_t* onTrack = calloc(cells, 1);
        int* slot = malloc(cells * sizeof(int));
        e->count = e->offCount = e->offCovered = 0;
        if (onTrack && slot) {
            for (size_t i = 0; i < cells; i++) slot[i] = -1;
            for (int i = 0; i < L->footCount; i++) onTrack[(size_t)L->footY[i] * gridWidth + L->footX[i]] = 1;
            float start = L->closed ? 0.0f : wideCarLength * 0.5f;
            float end = L->closed ? L->length : L->length - wideCarLength * 0.5f;
            int16_t xs[128], ys[128];
            for (float sc = start; sc <= end; sc += 0.05f) {
                float cx, cy, h;
                CarPoseAt(line, sc, &cx, &cy, &h);
                int n = WideCarCells(cx, cy, h, wideCarLength, wideCarWidth, xs, ys, 128);
                for (int k = 0; k < n; k++) {
                    if (xs[k] < 0 || ys[k] < 0 || xs[k] >= gridWidth || ys[k] >= gridHeight) continue;
                    size_t idx = (size_t)ys[k] * gridWidth + xs[k];
                    int si = slot[idx];
                    if (si < 0) {
                        if (e->count >= WT_MAX_ENVELOPE) continue;
                        si = slot[idx] = e->count++;
                        e->x[si] = xs[k]; e->y[si] = ys[k];
                        e->off[si] = onTrack[idx] ? 0 : 1;
                        if (e->off[si]) e->offCount++;
                    }
                    if (e->off[si] == 1 && BodyCoversCentre(cx, cy, h, wideCarLength, wideCarWidth, xs[k], ys[k])) {
                        e->off[si] = 2;
                        e->offCovered++;
                    }
                }
            }
        }
        free(onTrack);
        free(slot);
        e->gen = wtLineGen[line];
        e->length = wideCarLength; e->width = wideCarWidth; e->bogies = wideCarBogies;
    }
    if (offTouched) *offTouched = e->offCount;
    if (offCovered) *offCovered = e->offCovered;
    return e->count;
}

int WideTrackEnvelopeCells(int line, const int16_t** xs, const int16_t** ys, const uint8_t** off) {
    int n = WideTrackEnvelope(line, NULL, NULL);
    *xs = wtEnv[line].x;
    *ys = wtEnv[line].y;
    *off = wtEnv[line].off;
    return n;
}

// ---------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------

#define WT_SHOVE_RADIUS 0.25f   // cells: a mover's half width for the shove

// A mover inside a car's body (grown by its radius) steps out sideways, to the nearer side
// (the other one if that is a wall), as a quick slide: at most WT_SHOVE_SPEED cells per second,
// never further than the body's edge. Placing it at the edge in one tick made movers jump.
#define WT_SHOVE_SPEED 8.0f
// ---------------------------------------------------------------------------
// Stops, seats and rides
// ---------------------------------------------------------------------------

// Cells per game second: wideCartSpeed at the default day length, scaled with it as trains and
// walking are (a longer day: everything moves slower per game second)
static float CartCellsPerSec(void) {
    return wideCartSpeed * (60.0f / dayLength);
}

static float TrainLength(int cars) {
    return cars * wideCarLength + (cars - 1) * wideCarGap;
}
float TrainLengthForTest(int cars) { return TrainLength(cars); }

int WideStopAdd(int line, float s) {
    if (line < 0 || line >= WT_MAX_LINES || !wtLines[line].active) return -1;
    const WtLine* L = &wtLines[line];
    if (L->closed) { s = fmodf(s, L->length); if (s < 0.0f) s += L->length; }
    else if (s < 0.0f || s > L->length) return -1;
    for (int i = 0; i < WT_MAX_STOPS; i++) {
        if (wtStops[i].active) continue;
        memset(&wtStops[i], 0, sizeof(wtStops[i]));
        wtStops[i].active = true;
        wtStops[i].line = line;
        wtStops[i].s = s;
        return i;
    }
    return -1;
}

// Job search along the track: where a stop stands (cells), and the stop nearest (x, y) on level z
// within WT_JOB_REACH cells (-1: none)
void WideStopPoint(int stop, float* x, float* y) {
    float h;
    WideTrackPointAt(wtStops[stop].line, wtStops[stop].s, x, y, &h);
}

int WideStopNear(float x, float y, int z) {
    int best = -1;
    float bestD = WT_JOB_REACH * WT_JOB_REACH;
    for (int i = 0; i < WT_MAX_STOPS; i++) {
        if (!wtStops[i].active || wtLines[wtStops[i].line].z != z) continue;
        float sx, sy;
        WideStopPoint(i, &sx, &sy);
        float d = (sx - x) * (sx - x) + (sy - y) * (sy - y);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

int WideStopCount(void) {
    int n = 0;
    for (int i = 0; i < WT_MAX_STOPS; i++) if (wtStops[i].active) n++;
    return n;
}

static bool StopValid(int stop) {
    return stop >= 0 && stop < WT_MAX_STOPS && wtStops[stop].active && wtLines[wtStops[stop].line].active;
}

// The platform: cells 1.5 cells out from the centre line (just past the track), both sides,
// along the longest train on the line, walkable and not track
int WideStopPlatform(int stop, int16_t* outX, int16_t* outY, int max) {
    if (!StopValid(stop)) return 0;
    const WtStop* st = &wtStops[stop];
    const WtLine* L = &wtLines[st->line];
    int cars = 1;
    for (int i = 0; i < WT_MAX_CARTS; i++)
        if (wtCarts[i].active && wtCarts[i].line == st->line && wtCarts[i].cars > cars) cars = wtCarts[i].cars;
    float half = TrainLength(cars) * 0.5f;
    int n = 0;
    for (float t = -half + 0.5f; t < half && n < max; t += 1.0f) {
        float x, y, h;
        WideTrackPointAt(st->line, st->s + t, &x, &y, &h);
        float nx = -sinf(h), ny = cosf(h);
        for (int side = -1; side <= 1 && n < max; side += 2) {
            int cx = (int)floorf(x + nx * side * 1.5f), cy = (int)floorf(y + ny * side * 1.5f);
            if (cx < 0 || cy < 0 || cx >= gridWidth || cy >= gridHeight) continue;
            if (LineHasCell(L, cx, cy) || !IsCellWalkableAt(L->z, cy, cx)) continue;
            bool dup = false;
            for (int k = 0; k < n && !dup; k++) dup = outX[k] == cx && outY[k] == cy;
            if (dup) continue;
            outX[n] = (int16_t)cx;
            outY[n] = (int16_t)cy;
            n++;
        }
    }
    return n;
}

bool WideStopNearestPlatform(int stop, int fromX, int fromY, int* x, int* y) {
    int16_t px[64], py[64];
    int n = WideStopPlatform(stop, px, py, 64);
    int best = -1, bestD = 1 << 30;
    for (int i = 0; i < n; i++) {
        int d = (px[i] - fromX) * (px[i] - fromX) + (py[i] - fromY) * (py[i] - fromY);
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best < 0) return false;
    *x = px[best];
    *y = py[best];
    return true;
}

static bool OnPlatform(int stop, const Mover* m) {
    int16_t px[64], py[64];
    int n = WideStopPlatform(stop, px, py, 64);
    int mx = (int)(m->x / CELL_SIZE), my = (int)(m->y / CELL_SIZE);
    if ((int)m->z != wtLines[wtStops[stop].line].z) return false;
    for (int i = 0; i < n; i++)
        if (abs(px[i] - mx) <= 1 && abs(py[i] - my) <= 1) return true;
    return false;
}

static int CarColumns(void) {
    int cols = (int)lroundf(wideCarLength);
    return cols < 2 ? 2 : cols;
}

int WideCarSeats(void) {
    int n = CarColumns() * 2;
    return n > WT_MAX_SEATS ? WT_MAX_SEATS : n;
}

// Seat k: column k / 2 from the car's +s end, k % 2 left / right of the line (a frame tile's
// centre). Fixed to the body: a cart that reverses keeps its riders where they sat.
void WideSeatPose(int cart, int car, int seat, float* x, float* y, float* heading) {
    float cx, cy, h;
    WideCarPose(cart, car, &cx, &cy, &h);
    int cols = CarColumns();
    float lu = wideCarLength / cols, lv = wideCarWidth * 0.5f;
    float u = wideCarLength * 0.5f - lu * (seat / 2 + 0.5f);
    float v = (seat % 2 ? 0.5f : -0.5f) * lv;
    float ch = cosf(h), sh = sinf(h);
    *x = cx + ch * u - sh * v;
    *y = cy + sh * u + ch * v;
    *heading = h;
}

int WideRideState(int moverIdx) {
    return (moverIdx >= 0 && moverIdx < MAX_MOVERS) ? wtRideState[moverIdx] : WT_RIDE_NONE;
}

bool WideTrackRiding(int moverIdx) {
    return WideRideState(moverIdx) == WT_RIDE_RIDING;
}

static void StopRemoveWaiter(int stop, int moverIdx) {
    WtStop* st = &wtStops[stop];
    for (int w = 0; w < st->waitingCount; w++) {
        if (st->waiting[w] != moverIdx) continue;
        memmove(&st->waiting[w], &st->waiting[w + 1], (size_t)(st->waitingCount - w - 1) * sizeof(int));
        st->waitingCount--;
        return;
    }
}

static bool WtJoinLine(int moverIdx, int fromStop, int toStop) {
    WtStop* st = &wtStops[fromStop];
    if (st->waitingCount >= WT_STOP_WAITERS) return false;
    st->waiting[st->waitingCount++] = moverIdx;
    wtRideState[moverIdx] = WT_RIDE_WAITING;
    wtRideFrom[moverIdx] = (int8_t)fromStop;
    wtRideTo[moverIdx] = (int8_t)toStop;
    wtRideSince[moverIdx] = (float)gameTime;
    EventLog("Mover %d waits at wide stop %d for stop %d", moverIdx, fromStop, toStop);
    return true;
}

bool WideRideJoin(int moverIdx, int fromStop, int toStop) {
    if (moverIdx < 0 || moverIdx >= moverCount || !movers[moverIdx].active) return false;
    if (wtRideState[moverIdx] == WT_RIDE_WAITING && wtRideFrom[moverIdx] == fromStop) return true;
    if (wtRideState[moverIdx] != WT_RIDE_NONE) return false;
    if (!StopValid(fromStop) || !StopValid(toStop) || fromStop == toStop) return false;
    if (wtStops[fromStop].line != wtStops[toStop].line) return false;
    if (!OnPlatform(fromStop, &movers[moverIdx])) return false;
    return WtJoinLine(moverIdx, fromStop, toStop);
}

void WideRideClear(int moverIdx) {
    if (moverIdx >= 0 && moverIdx < MAX_MOVERS && wtRideState[moverIdx] == WT_RIDE_ARRIVED)
        wtRideState[moverIdx] = WT_RIDE_NONE;
}

// Off the seat, standing where it was (track cells stay walkable)
static void LeaveSeat(int moverIdx) {
    int ci = wtRideCart[moverIdx], car = wtRideCar[moverIdx], seat = wtRideSeat[moverIdx];
    if (ci >= 0 && ci < WT_MAX_CARTS && car >= 0 && car < WT_MAX_CARS && seat >= 0 && seat < WT_MAX_SEATS &&
        wtCarts[ci].seat[car][seat] == moverIdx)
        wtCarts[ci].seat[car][seat] = -1;
    wtRideCart[moverIdx] = -1;
}

void WideRideCancel(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS) return;
    if (wtRideState[moverIdx] == WT_RIDE_WAITING && StopValid(wtRideFrom[moverIdx]))
        StopRemoveWaiter(wtRideFrom[moverIdx], moverIdx);
    if (wtRideState[moverIdx] == WT_RIDE_RIDING || wtRideState[moverIdx] == WT_RIDE_BOARDING) {
        LeaveSeat(moverIdx);
        movers[moverIdx].needsRepath = true;
        EventLog("Mover %d got off a wide cart between stops", moverIdx);
    }
    if (wtRideState[moverIdx] == WT_RIDE_BOARDING || wtRideState[moverIdx] == WT_RIDE_ALIGHTING) {
        wtStepping--;
        wtRideCart[moverIdx] = -1;
        movers[moverIdx].needsRepath = true;
    }
    if (wtRideOwn[moverIdx]) { wtRideOwn[moverIdx] = 0; wtOwnRides--; }
    wtRideState[moverIdx] = WT_RIDE_NONE;
}

static void PlaceMover(Mover* m, float cx, float cy, int z) {
    m->x = cx * CELL_SIZE;
    m->y = cy * CELL_SIZE;
    m->z = (float)z;
    m->lastX = m->x;
    m->lastY = m->y;
    m->lastZ = m->z;
    m->timeWithoutProgress = 0.0f;
}

// An open line's cart takes only riders for stops ahead of it (the other way: wait for the next
// one, or for this one coming back); on a loop every cart gets there
static bool GoesToward(const WtCart* c, int from, int to) {
    if (wtLines[c->line].closed) return true;
    float d = wtStops[to].s - wtStops[from].s;
    return (d > 0.0f) == (c->dirSign > 0);
}

static bool FreeSeat(const WtCart* c, int* car, int* seat) {
    int seats = WideCarSeats();
    for (int k = 0; k < c->cars; k++)
        for (int s = 0; s < seats; s++)
            if (c->seat[k][s] < 0) { *car = k; *seat = s; return true; }
    return false;
}

static bool RidersFor(const WtCart* c, int stop) {
    for (int k = 0; k < c->cars; k++)
        for (int s = 0; s < WT_MAX_SEATS; s++) {
            int mi = c->seat[k][s];
            if (mi >= 0 && wtRideTo[mi] == stop) return true;
        }
    return false;
}

// The free seat nearest m, its own side of the cart first (it steps on over the side)
static bool NearestFreeSeat(int ci, const Mover* m, int* car, int* seat) {
    const WtCart* c = &wtCarts[ci];
    int seats = WideCarSeats();
    float mx = m->x / CELL_SIZE, my = m->y / CELL_SIZE, best = 1e30f;
    *car = *seat = -1;
    for (int k = 0; k < c->cars; k++) {
        float cx, cy, h;
        WideCarPose(ci, k, &cx, &cy, &h);
        float side = (mx - cx) * -sinf(h) + (my - cy) * cosf(h);   // > 0: on the seats' odd side
        for (int s = 0; s < seats; s++) {
            if (c->seat[k][s] >= 0) continue;
            float sx, sy, sh;
            WideSeatPose(ci, k, s, &sx, &sy, &sh);
            float d = (sx - mx) * (sx - mx) + (sy - my) * (sy - my);
            if ((s % 2 == 1) != (side > 0.0f)) d += 4.0f;   // the far side: over the cart
            if (d < best) { best = d; *car = k; *seat = s; }
        }
    }
    return *car >= 0;
}

// At a stop: riders for here get off onto the platform, then waiters board while seats are free
static void ServeStop(int ci) {
    WtCart* c = &wtCarts[ci];
    int stop = c->atStop, z = wtLines[c->line].z;
    for (int k = 0; k < c->cars; k++)
        for (int s = 0; s < WT_MAX_SEATS; s++) {
            int mi = c->seat[k][s];
            if (mi < 0 || wtRideTo[mi] != stop) continue;
            float sx, sy, h;
            WideSeatPose(ci, k, s, &sx, &sy, &h);
            int px, py;
            c->seat[k][s] = -1;
            if (!WideStopNearestPlatform(stop, (int)floorf(sx), (int)floorf(sy), &px, &py)) {
                px = (int)floorf(sx); py = (int)floorf(sy);
            }
            // step off over the side to the platform cell beside its seat (WtSteppingTick)
            wtRideState[mi] = WT_RIDE_ALIGHTING;
            wtStepFromX[mi] = sx; wtStepFromY[mi] = sy;
            wtStepToX[mi] = (int16_t)px; wtStepToY[mi] = (int16_t)py;
            wtStepT[mi] = 0.0f;
            wtStepDur[mi] = fmaxf(0.2f, hypotf(px + 0.5f - sx, py + 0.5f - sy) * MoverWalkSecondsPerCell(mi));
            wtStepping++;
            (void)z;
        }
    WtStop* st = &wtStops[stop];
    for (int w = 0; w < st->waitingCount;) {
        int mi = st->waiting[w];
        int car, seat;
        if (wtRideState[mi] != WT_RIDE_WAITING || !movers[mi].active) { StopRemoveWaiter(stop, mi); continue; }
        if (!GoesToward(c, stop, wtRideTo[mi])) { w++; continue; }   // the other way: stays in line
        if (!NearestFreeSeat(ci, &movers[mi], &car, &seat)) break;
        StopRemoveWaiter(stop, mi);
        c->seat[car][seat] = mi;
        // step on over the side to that seat (WtSteppingTick), then it sits
        wtRideState[mi] = WT_RIDE_BOARDING;
        wtStepFromX[mi] = movers[mi].x / CELL_SIZE; wtStepFromY[mi] = movers[mi].y / CELL_SIZE;
        float bx, by, bh;
        WideSeatPose(ci, car, seat, &bx, &by, &bh);
        wtStepT[mi] = 0.0f;
        wtStepDur[mi] = fmaxf(0.2f, hypotf(bx - wtStepFromX[mi], by - wtStepFromY[mi]) * MoverWalkSecondsPerCell(mi));
        wtStepping++;
        wtRideCart[mi] = (int8_t)ci;
        wtRideCar[mi] = (int8_t)car;
        wtRideSeat[mi] = (int8_t)seat;
        Mover* m = &movers[mi];
        m->pathLength = 0;
        m->pathIndex = -1;
        m->needsRepath = false;
        EventLog("Mover %d steps onto wide cart %d (car %d seat %d) at stop %d", mi, ci, car, seat, stop);
    }
}

// The first stop the train's middle reaches within ds cells ahead where someone gets on or off;
// *dist = cells to it. -1 = none.
static int StopAhead(int ci, float mid, float ds, float* dist) {
    const WtCart* c = &wtCarts[ci];
    const WtLine* L = &wtLines[c->line];
    int best = -1;
    float bestD = ds;
    for (int i = 0; i < WT_MAX_STOPS; i++) {
        const WtStop* st = &wtStops[i];
        if (!st->active || st->line != c->line) continue;
        float d = c->dirSign > 0 ? st->s - mid : mid - st->s;
        if (L->closed) { d = fmodf(d, L->length); if (d < 0.0f) d += L->length; }
        if (d <= 0.0f || d > bestD) continue;
        int car, seat;
        bool boarders = false;
        if (FreeSeat(c, &car, &seat))
            for (int w = 0; w < st->waitingCount && !boarders; w++)
                boarders = GoesToward(c, i, wtRideTo[st->waiting[w]]);
        if (!boarders && !RidersFor(c, i)) continue;
        best = i;
        bestD = d;
    }
    *dist = bestD;
    return best;
}

// Own choice
static float CellDist(int ax, int ay, int bx, int by) {
    float dx = (float)(ax - bx), dy = (float)(ay - by);
    return sqrtf(dx * dx + dy * dy);
}

#define WT_WALK_DETOUR 1.3f   // a walk leg's path is about this much longer than the straight line

// Cells along the line from stop a to stop b the way carts go (a loop: their direction; open: either)
static float RideCells(int a, int b) {
    const WtLine* L = &wtLines[wtStops[a].line];
    float d = wtStops[b].s - wtStops[a].s;
    if (!L->closed) return fabsf(d);
    int dir = 1;
    for (int i = 0; i < WT_MAX_CARTS; i++)
        if (wtCarts[i].active && wtCarts[i].line == wtStops[a].line) { dir = wtCarts[i].dirSign; break; }
    d *= (float)dir;
    d = fmodf(d, L->length);
    return d < 0.0f ? d + L->length : d;
}

// May this job's walks go by cart (setting wideRideJobs)? Jobs are not told about rides (the ride
// is a leg under the mover's goal), so any job may; a kind that must never wait for a cart goes here.
static bool JobMayRide(const Mover* m) {
    const Job* j = GetJob(m->currentJobId);
    return wideRideJobs && j && j->active;
}

// May this free-time walk go by cart (setting wideRideNeeds)? Walks to something a need wants
// (food, drink, a bed, a toilet, warmth, ...): the need's own code only asks where the mover is, and
// is paused while it waits or rides (needs.c). Not the action queue (its own ride steps) or games.
static bool FreetimeMayRide(int state) {
    if (state == FREETIME_NONE) return true;
    if (!wideRideNeeds) return false;
    switch (state) {
        case FREETIME_SEEKING_FOOD: case FREETIME_SEEKING_REST: case FREETIME_SEEKING_WARMTH:
        case FREETIME_SEEKING_DRINK: case FREETIME_SEEKING_NATURAL_WATER: case FREETIME_SEEKING_TOILET:
        case FREETIME_SEEKING_BUSH: case FREETIME_SEEKING_TAP: case FREETIME_SEEKING_FORAGE:
        case FREETIME_SEEKING_BIN: case FREETIME_SEEKING_SCROUNGE: case FREETIME_FETCHING_OWN:
            return true;
        default:
            return false;
    }
}

static bool JobCarrying(const Mover* m) {
    const Job* j = GetJob(m->currentJobId);
    return j && j->active && (j->carryingItem >= 0 ||
           (j->fuelItem >= 0 && j->fuelItem < MAX_ITEMS && items[j->fuelItem].state == ITEM_CARRIED));
}

static float wtBestToStop;   // WideRideBestTrip's best: seconds to the other stop (no walk on)

// Where the train's middle is on its run, as a distance u along one full round: a loop is its own
// round (u = cells ahead along the way it goes); an open line unfolds into out and back (the middle
// bounces between lo and hi, total/2 in from the ends), so going up u = mid - lo, coming back
// u = 2D - (mid - lo).
typedef struct { bool closed; float lo, D, period; int dir; } WtRound;

static bool CartRound(const WtCart* c, WtRound* r) {
    const WtLine* L = &wtLines[c->line];
    float total = TrainLength(c->cars);
    r->closed = L->closed;
    r->dir = c->dirSign;
    if (L->closed) { r->lo = 0.0f; r->D = L->length; r->period = L->length; return L->length > 0.0f; }
    r->lo = total * 0.5f;
    r->D = L->length - total;
    r->period = 2.0f * r->D;
    return r->D > 0.0f;
}

// u of a stop as a cart going up (toward larger s) or down passes it
static float RoundU(const WtRound* r, float s, bool up) {
    if (r->closed) return 0.0f;   // (loops measure from the cart: see AheadOnRound)
    float x = s - r->lo;
    if (x < 0.0f) x = 0.0f;
    if (x > r->D) x = r->D;
    return up ? x : 2.0f * r->D - x;
}

// Cells cart c runs before its middle is at stop `stop` (going up / down on an open line), [0, period)
static float AheadOnRound(const WtCart* c, const WtRound* r, int stop, bool up) {
    float total = TrainLength(c->cars);
    float mid = c->s - c->dirSign * total * 0.5f;
    float d;
    if (r->closed) d = (wtStops[stop].s - mid) * (float)c->dirSign;
    else {
        float uC = RoundU(r, mid, c->dirSign > 0);
        d = RoundU(r, wtStops[stop].s, up) - uC;
    }
    d = fmodf(d, r->period);
    if (d < 0.0f) d += r->period;
    return d;
}

// Does a cart halt at this stop on its way past (someone waits there or rides to it)? Worked out
// once per trip pricing (WideRideBestTrip) as a bit per stop, per cart.
static uint16_t wtHaltMask[WT_MAX_CARTS];

static void ComputeHaltMasks(int z) {
    for (int ci = 0; ci < WT_MAX_CARTS; ci++) {
        wtHaltMask[ci] = 0;
        const WtCart* c = &wtCarts[ci];
        if (!c->active || wtLines[c->line].z != z) continue;
        for (int i = 0; i < WT_MAX_STOPS; i++)
            if (StopValid(i) && wtStops[i].line == c->line && (wtStops[i].waitingCount > 0 || RidersFor(c, i)))
                wtHaltMask[ci] |= (uint16_t)(1u << i);
    }
}

static bool LikelyHalt(const WtCart* c, int stop) {
    return (wtHaltMask[c - wtCarts] >> stop) & 1u;
}

// Seconds until cart ci stands at stop a going toward b, no sooner than notBefore (when the rider
// gets to the platform): where the cart is now, standing time left, halts on the way where someone
// waits or gets off, and whole rounds after that. -1: it never comes that way.
static float CartArrives(int ci, int a, int b, float notBefore) {
    const WtCart* c = &wtCarts[ci];
    float v = CartCellsPerSec();
    WtRound r;
    if (v <= 0.0f || !CartRound(c, &r)) return -1.0f;
    bool up = wtStops[b].s > wtStops[a].s;
    float standing = c->atStop >= 0 ? c->doorTimer : 0.0f;
    if (c->atStop == a && (r.closed || (c->dirSign > 0) == up)) {   // standing there now, the right way
        if (notBefore <= standing) return notBefore;
    }
    float dist = AheadOnRound(c, &r, a, up);
    if (dist < 1e-3f && c->atStop == a) dist = r.period;   // leaving it: the next time round
    float t = standing + dist / v;
    float roundHalts = 0.0f;
    for (int i = 0; i < WT_MAX_STOPS; i++) {
        if (i == a || !StopValid(i) || wtStops[i].line != c->line || !LikelyHalt(c, i)) continue;
        int passes = r.closed ? 1 : 2;
        for (int k = 0; k < passes; k++) {
            float d = AheadOnRound(c, &r, i, k == 0);
            if (d > 1e-3f && d < dist) t += WT_DOOR_TIME;
            roundHalts += WT_DOOR_TIME;
        }
    }
    float round = r.period / v + roundHalts + WT_DOOR_TIME;   // the stop itself too
    if (t < notBefore) t += ceilf((notBefore - t) / round) * round;
    return t;
}

bool WideRideBestTrip(int moverIdx, int goalX, int goalY, int goalZ, int* from, int* to, float* seconds) {
    const Mover* m = &movers[moverIdx];
    int mx = (int)(m->x / CELL_SIZE), my = (int)(m->y / CELL_SIZE), mz = (int)m->z;
    float spc = MoverWalkSecondsPerCell(moverIdx);
    float v = CartCellsPerSec();
    if (v <= 0.0f) return false;
    float best = 1e9f;
    *from = *to = -1;
    if (goalZ != mz) return false;
    ComputeHaltMasks(mz);
    for (int a = 0; a < WT_MAX_STOPS; a++) {
        if (!StopValid(a)) continue;
        int li = wtStops[a].line;
        if (wtLines[li].z != mz) continue;
        int ax, ay;
        if (!WideStopNearestPlatform(a, mx, my, &ax, &ay)) continue;
        float walkA = CellDist(mx, my, ax, ay) * WT_WALK_DETOUR * spc;
        for (int b = 0; b < WT_MAX_STOPS; b++) {
            if (b == a || !StopValid(b) || wtStops[b].line != li) continue;
            int bx, by;
            if (!WideStopNearestPlatform(b, goalX, goalY, &bx, &by)) continue;
            // the first cart there going toward b, after the walk to the platform
            float arrive = 1e9f;
            int cart = -1;
            for (int ci = 0; ci < WT_MAX_CARTS; ci++) {
                if (!wtCarts[ci].active || wtCarts[ci].line != li) continue;
                float t = CartArrives(ci, a, b, walkA);
                if (t >= 0.0f && t < arrive) { arrive = t; cart = ci; }
            }
            if (cart < 0) continue;
            // standing there, then the ride with the halts between a and b
            float ride = RideCells(a, b) / v;
            WtRound r;
            CartRound(&wtCarts[cart], &r);
            for (int i = 0; i < WT_MAX_STOPS; i++) {
                if (i == a || i == b || !StopValid(i) || wtStops[i].line != li || !LikelyHalt(&wtCarts[cart], i)) continue;
                float lo = fminf(wtStops[a].s, wtStops[b].s), hi = fmaxf(wtStops[a].s, wtStops[b].s);
                if (!wtLines[li].closed && wtStops[i].s > lo && wtStops[i].s < hi) ride += WT_DOOR_TIME;
            }
            float walkB = CellDist(bx, by, goalX, goalY) * WT_WALK_DETOUR * spc;
            float t = arrive + WT_DOOR_TIME + ride + walkB;
            if (t < best) { best = t; *from = a; *to = b; wtBestToStop = t - walkB; }
        }
    }
    *seconds = best;
    return *from >= 0;
}

bool WideRideMaybeTake(int moverIdx) {
    if (!wideRideChoice || WideStopCount() < 2) return false;
    if (moverIdx < 0 || moverIdx >= moverCount) return false;
    Mover* m = &movers[moverIdx];
    if (!m->active || m->pathLength <= 0 || m->isDrafted) return false;
    if (m->currentJobId >= 0 && !JobMayRide(m)) return false;
    if (m->transportState != TRANSPORT_NONE || wtRideState[moverIdx] != WT_RIDE_NONE || QueueBusy(moverIdx)) return false;
    if (!FreetimeMayRide(m->freetimeState)) return false;
    if (wtRideGaveUpAt[moverIdx] > 0.0f && (float)gameTime - wtRideGaveUpAt[moverIdx] < WT_GAVE_UP_COOLDOWN) return false;
    int from, to;
    float ride;
    if (!WideRideBestTrip(moverIdx, m->goal.x, m->goal.y, m->goal.z, &from, &to, &ride)) return false;
    float walk = WalkTripSeconds(moverIdx);
    if (ride >= 0.9f * walk) return false;
    int px, py;
    if (!WideStopNearestPlatform(from, (int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), &px, &py)) return false;
    wtRideGoal[moverIdx] = m->goal;
    wtRidePlat[moverIdx] = (Point){ px, py, wtLines[wtStops[from].line].z };
    wtRideFrom[moverIdx] = (int8_t)from;
    wtRideTo[moverIdx] = (int8_t)to;
    wtRideState[moverIdx] = WT_RIDE_WALKING;
    wtRideOwn[moverIdx] = 1;
    wtOwnRides++;
    wtRideJob[moverIdx] = m->currentJobId;
    wtRideFree[moverIdx] = (uint8_t)m->freetimeState;
    if (m->freetimeState != FREETIME_NONE) wideRideNeedWalks++;
    bool loaded = m->currentJobId >= 0 && JobCarrying(m);
    if (m->currentJobId >= 0) { wideRideWorkers++; if (loaded) wideRideLoaded++; }
    wideRideChosen++;
    wtRideChoseAt[moverIdx] = (float)gameTime;
    wtRideExpect[moverIdx] = wtBestToStop;
    m->needsRepath = true;   // its goal stays: the repath plans to the platform (WideRidePathTarget)
    EventLog("Mover %d takes the wide cart%s: stop %d -> %d (%.0f s against %.0f s walking), goal (%d,%d,%d)",
             moverIdx, loaded ? " with its load" : m->currentJobId >= 0 ? " for its job" : "", from, to, ride, walk,
             wtRideGoal[moverIdx].x, wtRideGoal[moverIdx].y, wtRideGoal[moverIdx].z);
    return true;
}

bool WideRideLeg(int moverIdx) {
    return moverIdx >= 0 && moverIdx < MAX_MOVERS && wtRideOwn[moverIdx] && wtRideState[moverIdx] != WT_RIDE_NONE;
}

bool WideRideHolds(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS) return false;
    int st = wtRideState[moverIdx];
    return st == WT_RIDE_WAITING || st == WT_RIDE_RIDING || st == WT_RIDE_BOARDING || st == WT_RIDE_ALIGHTING;
}

bool WideRidePathTarget(int moverIdx, int* x, int* y, int* z) {
    if (!WideRideLeg(moverIdx) || wtRideState[moverIdx] != WT_RIDE_WALKING) return false;
    *x = wtRidePlat[moverIdx].x; *y = wtRidePlat[moverIdx].y; *z = wtRidePlat[moverIdx].z;
    return true;
}

bool WideRideOnJob(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS || !wtRideOwn[moverIdx]) return false;
    return wtRideState[moverIdx] != WT_RIDE_NONE && wtRideJob[moverIdx] >= 0 &&
           wtRideJob[moverIdx] == movers[moverIdx].currentJobId;
}

void WideRideJobEnded(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS || !wtRideOwn[moverIdx] || wtRideJob[moverIdx] < 0) return;
    if (wtRideState[moverIdx] == WT_RIDE_RIDING || wtRideState[moverIdx] == WT_RIDE_BOARDING) {   // off where the cart is, into a walkable cell
        WideRideCancel(moverIdx);
        Mover* m = &movers[moverIdx];
        int x = (int)(m->x / CELL_SIZE), y = (int)(m->y / CELL_SIZE), z = (int)m->z;
        if (!IsCellWalkableAt(z, y, x)) {
            int px, py;
            if (WideStopNearestPlatform(wtRideTo[moverIdx], x, y, &px, &py)) PlaceMover(m, px + 0.5f, py + 0.5f, z);
        }
    } else {
        WideRideCancel(moverIdx);
    }
    wtRideJob[moverIdx] = -1;
}

// Walk after all: on to its goal (which it kept), and not straight back to a cart
static void GiveUpOwnRide(int moverIdx, const char* why) {
    Mover* m = &movers[moverIdx];
    if (wtRideState[moverIdx] == WT_RIDE_WAITING && StopValid(wtRideFrom[moverIdx]))
        StopRemoveWaiter(wtRideFrom[moverIdx], moverIdx);
    wtRideState[moverIdx] = WT_RIDE_NONE;
    wtRideOwn[moverIdx] = 0;
    wtOwnRides--;
    wtRideGaveUpAt[moverIdx] = (float)gameTime > 0.0f ? (float)gameTime : 0.001f;
    // Its goal is where it wants to go (its own trip's, or whatever took it over): drop the path
    // (it led to the platform) and plan there
    m->pathLength = 0;
    m->pathIndex = -1;
    m->needsRepath = true;
    wideRideGaveUp++;
    EventLog("Mover %d gives up on the wide cart (%s): walks", moverIdx, why);
}

void WideRidePrintEstimate(void) {
    if (wideRideOwnArrivals <= 0) return;
    printf("to the other stop, per own ride (%d): expected %.1f s, took %.1f s, off by %.1f s on average\n",
           wideRideOwnArrivals, wideRideExpectSec / wideRideOwnArrivals, wideRideTookSec / wideRideOwnArrivals,
           wideRideErrSec / wideRideOwnArrivals);
}

void WideRideNoWay(int moverIdx) {
    if (WideRideLeg(moverIdx) && wtRideState[moverIdx] == WT_RIDE_WALKING) GiveUpOwnRide(moverIdx, "no way to the platform");
}

// Own-choice riders on their way to the platform or in line: in line once there; give up when
// something else took them over (a job, a need, another goal), or after waiting too long
static void OwnRidesTick(void) {
    if (wtOwnRides <= 0) return;
    for (int i = 0; i < moverCount; i++) {
        if (!wtRideOwn[i]) continue;
        Mover* m = &movers[i];
        int st = wtRideState[i];
        if (!m->active) { WideRideCancel(i); continue; }
        if (st != WT_RIDE_WALKING && st != WT_RIDE_WAITING) continue;   // on the cart, or stepping on / off
        bool otherJob = m->currentJobId != wtRideJob[i] || (m->currentJobId >= 0 && !JobMayRide(m));
        if (otherJob || m->freetimeState != wtRideFree[i] || m->isDrafted ||
            !StopValid(wtRideFrom[i]) || !StopValid(wtRideTo[i])) {
            GiveUpOwnRide(i, "busy with something else");
            continue;
        }
        if (st == WT_RIDE_WALKING) {
            Point p = wtRidePlat[i], g = wtRideGoal[i];
            if (m->goal.x != g.x || m->goal.y != g.y || m->goal.z != g.z) {   // sent elsewhere
                GiveUpOwnRide(i, "goal changed");
                continue;
            }
            if (OnPlatform(wtRideFrom[i], m) && (m->pathLength == 0 || m->pathIndex < 0 ||
                ((int)(m->x / CELL_SIZE) == p.x && (int)(m->y / CELL_SIZE) == p.y))) {
                if (!WtJoinLine(i, wtRideFrom[i], wtRideTo[i])) { GiveUpOwnRide(i, "the line is full"); continue; }
                m->pathLength = 0;
                m->pathIndex = -1;
                m->needsRepath = false;
            }
        } else if (st == WT_RIDE_WAITING && (float)gameTime - wtRideSince[i] > WT_WAIT_MAX * MoverPatience(m)) {
            GiveUpOwnRide(i, "waited too long");
        }
    }
}

// A stop goes: whoever waits there walks (own choice) or its queue step fails
static void RemoveStop(int stop) {
    WtStop* st = &wtStops[stop];
    for (int w = st->waitingCount - 1; w >= 0; w--) {
        int mi = st->waiting[w];
        if (wtRideOwn[mi]) GiveUpOwnRide(mi, "the stop went");
        else wtRideState[mi] = WT_RIDE_NONE;
    }
    st->waitingCount = 0;
    st->active = false;
}

static void UnseatAll(int ci) {
    WtCart* c = &wtCarts[ci];
    for (int k = 0; k < WT_MAX_CARS; k++)
        for (int s = 0; s < WT_MAX_SEATS; s++) {
            int mi = c->seat[k][s];
            if (mi < 0) continue;
            c->seat[k][s] = -1;
            wtRideState[mi] = WT_RIDE_NONE;
            wtRideCart[mi] = -1;
            if (wtRideOwn[mi]) { wtRideOwn[mi] = 0; wtOwnRides--; }
            movers[mi].needsRepath = true;
        }
}

static void ShoveMovers(int z, float cx, float cy, float heading, float gdt) {
    float hx = cosf(heading), hy = sinf(heading), nx = -hy, ny = hx;
    float hl = wideCarLength * 0.5f + WT_SHOVE_RADIUS, hw = wideCarWidth * 0.5f + WT_SHOVE_RADIUS;
    float maxStep = WT_SHOVE_SPEED * gdt;
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active || (int)m->z != z || (wtRideState[i] != WT_RIDE_NONE && wtRideState[i] != WT_RIDE_WALKING &&
                                             wtRideState[i] != WT_RIDE_WAITING)) continue;
        float dx = m->x / CELL_SIZE - cx, dy = m->y / CELL_SIZE - cy;
        float lx = dx * hx + dy * hy, ly = dx * nx + dy * ny;
        if (fabsf(lx) >= hl || fabsf(ly) >= hw) continue;
        float side = ly >= 0.0f ? 1.0f : -1.0f;
        for (int attempt = 0; attempt < 2; attempt++, side = -side) {
            float edge = side * (hw + 0.02f);   // where it is out
            int ex = (int)floorf(cx + lx * hx + edge * nx), ey = (int)floorf(cy + lx * hy + edge * ny);
            if (ex < 0 || ey < 0 || ex >= gridWidth || ey >= gridHeight) continue;
            if (!IsCellWalkableAt(z, ey, ex)) continue;
            float need = edge - ly;   // signed sideways distance to the edge
            float step = fabsf(need) < maxStep ? need : side * maxStep;
            m->x += step * nx * CELL_SIZE;
            m->y += step * ny * CELL_SIZE;
            wideTrackShoves++;
            break;
        }
    }
}

// Is anyone stepping on or off cart ci? (it stands until they are done)
static bool CartStepping(int ci) {
    if (wtStepping <= 0) return false;
    for (int i = 0; i < moverCount; i++)
        if ((wtRideState[i] == WT_RIDE_BOARDING || wtRideState[i] == WT_RIDE_ALIGHTING) && wtRideCart[i] == ci) return true;
    return false;
}

// Off at its stop: an own trip walks on to its goal, a queue ride's step sees ARRIVED
static void FinishAlighting(int mi) {
    int stop = wtRideTo[mi];
    wtRideCart[mi] = -1;
    wtRideState[mi] = WT_RIDE_ARRIVED;
    if (wtRideOwn[mi]) {
        wideRideExpectSec += wtRideExpect[mi];
        float took = (float)gameTime - wtRideChoseAt[mi];
        wideRideTookSec += took;
        wideRideErrSec += fabsf(took - wtRideExpect[mi]);
        wideRideOwnArrivals++;
        wtRideOwn[mi] = 0;
        wtOwnRides--;
        wtRideState[mi] = WT_RIDE_NONE;
        movers[mi].needsRepath = true;   // on to its goal (it kept it)
    }
    wideRideArrivals++;
    EventLog("Mover %d got off at wide stop %d", mi, stop);
}

// Stepping on and off at walking pace: on, from where it stood to its seat (then it sits); off,
// from its seat to the platform cell beside it
static void WtSteppingTick(float gdt) {
    if (wtStepping <= 0) return;
    for (int i = 0; i < moverCount; i++) {
        int st = wtRideState[i];
        if (st != WT_RIDE_BOARDING && st != WT_RIDE_ALIGHTING) continue;
        Mover* m = &movers[i];
        int ci = wtRideCart[i];
        bool cartOk = ci >= 0 && ci < WT_MAX_CARTS && wtCarts[ci].active;
        float tx, ty;
        int z = (int)m->z;
        if (st == WT_RIDE_BOARDING) {
            if (!cartOk) { WideRideCancel(i); continue; }
            float h;
            WideSeatPose(ci, wtRideCar[i], wtRideSeat[i], &tx, &ty, &h);
            z = wtLines[wtCarts[ci].line].z;
        } else {
            tx = wtStepToX[i] + 0.5f;
            ty = wtStepToY[i] + 0.5f;
        }
        wtStepT[i] += wtStepDur[i] > 0.0f ? gdt / wtStepDur[i] : 1.0f;
        float t = fminf(wtStepT[i], 1.0f);
        PlaceMover(m, wtStepFromX[i] + (tx - wtStepFromX[i]) * t, wtStepFromY[i] + (ty - wtStepFromY[i]) * t, z);
        if (t < 1.0f) continue;
        wtStepping--;
        if (st == WT_RIDE_BOARDING) {
            wtRideState[i] = WT_RIDE_RIDING;
            m->pathLength = 0;
            m->pathIndex = -1;
            m->needsRepath = false;
            wideRideBoardings++;
            EventLog("Mover %d boarded wide cart %d (car %d seat %d)", i, ci, wtRideCar[i], wtRideSeat[i]);
        } else {
            FinishAlighting(i);
        }
    }
}

void WideTrackTick(float dt) {
    float gdt = dt * gameSpeed;
    if (gdt <= 0.0f) return;
    WtSteppingTick(gdt);
    for (int i = 0; i < WT_MAX_STOPS; i++) {   // a stop whose line went: nobody waits there
        WtStop* st = &wtStops[i];
        if (!st->active || wtLines[st->line].active) continue;
        for (int w = 0; w < st->waitingCount; w++) {
            int mi = st->waiting[w];
            if (wtRideOwn[mi]) GiveUpOwnRide(mi, "the stop went");
            wtRideState[mi] = WT_RIDE_NONE;
        }
        st->waitingCount = 0;
        st->active = false;
    }
    OwnRidesTick();
    for (int i = 0; i < WT_MAX_CARTS; i++) {
        WtCart* c = &wtCarts[i];
        if (!c->active) continue;
        const WtLine* L = &wtLines[c->line];
        if (!L->active) { UnseatAll(i); c->active = false; continue; }
        float total = TrainLength(c->cars);
        if (c->atStop >= 0) {   // standing: off and on, until the doors close
            if (StopValid(c->atStop)) ServeStop(i);
            c->doorTimer -= gdt;
            if ((c->doorTimer <= 0.0f && !CartStepping(i)) || !StopValid(c->atStop)) c->atStop = -1;
        } else {
            float ds = CartCellsPerSec() * gdt, toStop;
            int stop = (L->closed || L->length > total) ? StopAhead(i, c->s - c->dirSign * total * 0.5f, ds, &toStop) : -1;
            if (stop >= 0) {   // halt with the train's middle at the stop
                ds = toStop;
                c->atStop = stop;
                c->doorTimer = WT_DOOR_TIME;
                wideRideStops++;
            }
            if (L->closed) {
                c->s = fmodf(c->s + c->dirSign * ds, L->length);
                if (c->s < 0.0f) c->s += L->length;
                c->travelled += ds;
            } else if (L->length > total) {
                c->s += c->dirSign * ds;
                c->travelled += ds;
                if ((c->dirSign > 0 && c->s >= L->length) || (c->dirSign < 0 && c->s <= 0.0f)) {
                    float over = c->dirSign > 0 ? c->s - L->length : -c->s;
                    c->s = (c->dirSign > 0 ? L->length : 0.0f) - c->dirSign * (total + over);   // the tail leads now
                    c->dirSign = -c->dirSign;
                }
            }
            if (stop >= 0) ServeStop(i);
        }
        for (int k = 0; k < c->cars; k++) {
            float cx, cy, h;
            WideCarPose(i, k, &cx, &cy, &h);
            int off = WideCarCellsOffTrack(i, k);
            if (off > wideTrackMaxOffTrack) wideTrackMaxOffTrack = off;
            ShoveMovers(L->z, cx, cy, h, gdt);
            for (int sIdx = 0; sIdx < WT_MAX_SEATS; sIdx++) {   // riders sit where their seat is now
                int mi = c->seat[k][sIdx];
                if (mi < 0) continue;
                if (!movers[mi].active || sIdx >= WideCarSeats()) {   // gone, or the car got shorter
                    c->seat[k][sIdx] = -1;
                    if (wtRideState[mi] == WT_RIDE_BOARDING) wtStepping--;
                    wtRideState[mi] = WT_RIDE_NONE;
                    continue;
                }
                if (wtRideState[mi] == WT_RIDE_BOARDING) continue;   // still stepping on (WtSteppingTick)
                float sx, sy, sh;
                WideSeatPose(i, k, sIdx, &sx, &sy, &sh);
                PlaceMover(&movers[mi], sx, sy, L->z);
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Save / load (v129, saveload.c: after the mechanisms). Lines are kept as their pieces (start,
// heading, what each piece is) and laid again on load: the polyline, footprint and crossings are
// derived. Carts and stops are raw (their line indices stay: a line goes back into its own slot),
// riders one record per mover that is on a ride or gave one up.
typedef struct {
    uint8_t state, own;
    int8_t from, to, cart, car, seat;
    Point goal, plat;
    float since, gaveUpAt, choseAt, expect;
    int job;
} WtRideRec;

void WideTrackSave(FILE* f) {
    float fs[5] = { wideCartSpeed, wideCarLength, wideCarWidth, wideCarBogies, wideCarGap };
    fwrite(fs, sizeof(float), 5, f);
    int32_t radius = wideCurveRadius;
    fwrite(&radius, sizeof(radius), 1, f);
    uint8_t flags[2] = { wideRideChoice, wideRideJobs };
    fwrite(flags, 1, 2, f);
    static WtProto pr[WT_MAX_PIECES];
    for (int li = 0; li < WT_MAX_LINES; li++) {
        const WtLine* L = &wtLines[li];
        uint8_t active = L->active && L->pieceCount > 0;
        fwrite(&active, 1, 1, f);
        if (!active) continue;
        int32_t head[5] = { L->z, L->pieces[0].x, L->pieces[0].y, L->pieces[0].dir, L->pieceCount };
        fwrite(head, sizeof(int32_t), 5, f);
        ProtosOf(L, pr);
        fwrite(pr, sizeof(WtProto), (size_t)L->pieceCount, f);
    }
    fwrite(wtCarts, sizeof(WtCart), WT_MAX_CARTS, f);
    fwrite(wtStops, sizeof(WtStop), WT_MAX_STOPS, f);
    int32_t n = 0;
    for (int i = 0; i < moverCount; i++) if (wtRideState[i] != WT_RIDE_NONE || wtRideOwn[i] || wtRideGaveUpAt[i] > 0.0f) n++;
    fwrite(&n, sizeof(n), 1, f);
    for (int i = 0; i < moverCount; i++) {
        if (!(wtRideState[i] != WT_RIDE_NONE || wtRideOwn[i] || wtRideGaveUpAt[i] > 0.0f)) continue;
        int32_t idx = i;
        // Stepping on / off isn't saved: on counts as seated, off as got off
        uint8_t state = wtRideState[i], own = wtRideOwn[i];
        if (state == WT_RIDE_BOARDING) state = WT_RIDE_RIDING;
        if (state == WT_RIDE_ALIGHTING) { state = own ? WT_RIDE_NONE : WT_RIDE_ARRIVED; own = 0; }
        WtRideRec r = { state, own, wtRideFrom[i], wtRideTo[i], wtRideCart[i], wtRideCar[i],
                        wtRideSeat[i], wtRideGoal[i], wtRidePlat[i], wtRideSince[i], wtRideGaveUpAt[i],
                        wtRideChoseAt[i], wtRideExpect[i], wtRideJob[i] };
        fwrite(&idx, sizeof(idx), 1, f);
        fwrite(&r, sizeof(r), 1, f);
    }
}

bool WideTrackLoad(FILE* f) {
    ClearWideTrack();
    float fs[5];
    int32_t radius;
    uint8_t flags[2];
    if (fread(fs, sizeof(float), 5, f) != 5 || fread(&radius, sizeof(radius), 1, f) != 1 ||
        fread(flags, 1, 2, f) != 2) return false;
    wideCartSpeed = fs[0]; wideCarLength = fs[1]; wideCarWidth = fs[2]; wideCarBogies = fs[3]; wideCarGap = fs[4];
    wideCurveRadius = radius;
    wideRideChoice = flags[0]; wideRideJobs = flags[1];
    static WtProto pr[WT_MAX_PIECES];
    for (int li = 0; li < WT_MAX_LINES; li++) {
        uint8_t active;
        if (fread(&active, 1, 1, f) != 1) return false;
        if (!active) continue;
        int32_t head[5];
        if (fread(head, sizeof(int32_t), 5, f) != 5) return false;
        if (head[4] <= 0 || head[4] > WT_MAX_PIECES) return false;
        if (fread(pr, sizeof(WtProto), (size_t)head[4], f) != (size_t)head[4]) return false;
        char err[96];
        if (BuildLine(&wtBuild, head[1], head[2], head[0], head[3], pr, head[4], err, sizeof(err))) PutLine(li, &wtBuild);
        else { TraceLog(LOG_WARNING, "wide track line %d not restored: %s", li, err); }
    }
    if (fread(wtCarts, sizeof(WtCart), WT_MAX_CARTS, f) != WT_MAX_CARTS) return false;
    if (fread(wtStops, sizeof(WtStop), WT_MAX_STOPS, f) != WT_MAX_STOPS) return false;
    int32_t n;
    if (fread(&n, sizeof(n), 1, f) != 1 || n < 0 || n > MAX_MOVERS) return false;
    for (int k = 0; k < n; k++) {
        int32_t i;
        WtRideRec r;
        if (fread(&i, sizeof(i), 1, f) != 1 || fread(&r, sizeof(r), 1, f) != 1) return false;
        if (i < 0 || i >= MAX_MOVERS) continue;
        wtRideState[i] = r.state; wtRideOwn[i] = r.own; wtRideFrom[i] = r.from; wtRideTo[i] = r.to;
        wtRideCart[i] = r.cart; wtRideCar[i] = r.car; wtRideSeat[i] = r.seat;
        wtRideGoal[i] = r.goal; wtRidePlat[i] = r.plat; wtRideSince[i] = r.since;
        wtRideGaveUpAt[i] = r.gaveUpAt; wtRideChoseAt[i] = r.choseAt; wtRideExpect[i] = r.expect;
        wtRideJob[i] = r.job;
        wtRideFree[i] = i < moverCount ? (uint8_t)movers[i].freetimeState : 0;   // (not in the record: the same)
        if (r.own) wtOwnRides++;
        // Saved before rides were legs under the goal: the goal was the platform; it is the trip's again
        if (r.own && r.state == WT_RIDE_WALKING && i < moverCount && movers[i].goal.x == r.plat.x &&
            movers[i].goal.y == r.plat.y && movers[i].goal.z == r.plat.z) {
            movers[i].goal = r.goal;
            movers[i].needsRepath = true;
        }
    }
    // Anything on a line that did not come back goes too (riders get off where they are)
    for (int ci = 0; ci < WT_MAX_CARTS; ci++) {
        WtCart* c = &wtCarts[ci];
        if (c->active && (c->line < 0 || c->line >= WT_MAX_LINES || !wtLines[c->line].active)) {
            UnseatAll(ci);
            c->active = false;
        }
    }
    for (int s = 0; s < WT_MAX_STOPS; s++)
        if (wtStops[s].active && (wtStops[s].line < 0 || wtStops[s].line >= WT_MAX_LINES || !wtLines[wtStops[s].line].active))
            RemoveStop(s);
    return true;
}
