#include "mover.h"
#include "widetrack.h"
#include "action_queue.h"
#include "money.h"
#include "social.h"
#include "shoes.h"
#include "clothes.h"
#include "bottles.h"
#include "inventory.h"
#include "trains.h"
#include "elevators.h"
#include "namegen.h"
#include "animals.h"
#include "notice.h"
#include "talk.h"
#include "relations.h"
#include "chase.h"
#include "../core/time.h"
#include "../world/grid.h"
#include "../world/cell_defs.h"
#include "../world/pathfinding.h"
#include "items.h"
#include "containers.h"
#include "jobs.h"
#include "stockpiles.h"
#include "workshops.h"
#include "furniture.h"
#include "../world/designations.h"
#include "../simulation/water.h"
#include "../simulation/fire.h"
#include "../simulation/smoke.h"
#include "../simulation/steam.h"
#include "../simulation/groundwear.h"
#include "../simulation/floordirt.h"
#include "../simulation/temperature.h"
#include "../simulation/trees.h"
#include "../simulation/explosion.h"
#include "../simulation/lighting.h"
#include "../simulation/weather.h"
#include "../simulation/plants.h"
#include "../simulation/farming.h"
#include "../simulation/balance.h"
#include "../simulation/rooms.h"
#include "../simulation/needs.h"
#include "../../shared/profiler.h"
#include "../../shared/ui.h"
#include "../../vendor/raylib.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "adverts.h"
#include "visit.h"
#include "places.h"

// Fast inverse square root (Quake III algorithm)
// Uses memcpy to avoid undefined behavior from type-punning
static inline float fastInvSqrt(float x) {
    float xhalf = 0.5f * x;
    int i;
    memcpy(&i, &x, sizeof(i));
    i = 0x5f375a86 - (i >> 1);  // Initial guess
    memcpy(&x, &i, sizeof(x));
    x = x * (1.5f - xhalf * x * x);  // Newton-Raphson iteration
    return x;
}

// Globals
Mover movers[MAX_MOVERS];
Point moverPaths[MAX_MOVERS][MAX_MOVER_PATH];
Point moverRoutes[MAX_MOVERS][MAX_MOVER_ROUTE];
int moverRouteLen[MAX_MOVERS], moverRouteNext[MAX_MOVERS];
unsigned char moverRepathFails[MAX_MOVERS];
static Point moverRouteGoal[MAX_MOVERS];    // goal the route was planned for
static Point moverWindowEnd[MAX_MOVERS];    // last cell of the window refined from the route
int coarseRoutesPlanned = 0, coarseWindowRefills = 0, coarseLegFails = 0;   // stats
int moverCount = 0;
int repathFallbackCount = 0;
// Round-robin cursor for ProcessMoverRepaths: each frame resumes after the last
// mover that got a repath, so with more than MAX_REPATHS_PER_FRAME movers waiting
// nobody starves (the old loop always started at mover 0). Reset by ClearMovers.
static int repathCursor = 0;
// Seconds each mover has been waiting at a narrow passage (not saved; reset by ClearMovers)
static float moverYieldTime[MAX_MOVERS];
static float moverDoorTime[MAX_MOVERS];    // opening a closed door just ahead (sim s, doorOpenSeconds)
static Point moverYieldCell[MAX_MOVERS];   // where the current wait started
// Waiting at a narrow passage this tick: others' avoidance ignores it, or a crowd waiting at
// the far end walls off the very mover it waits for (no hard bodies: walk through them)
static bool moverYielding[MAX_MOVERS];
static int moverYieldFor[MAX_MOVERS];      // who it waits for (valid while moverYielding)
bool yieldLetPass = true;                  // waiting at a narrow entrance: keep waiting until the one it let out has got past

static bool moverWasYielding[MAX_MOVERS];  // waited at a narrow entrance last tick
static float moverNodTimer[MAX_MOVERS];    // "after you": nod at the one it let through (sim s)
static float moverThanksTimer[MAX_MOVERS]; // was let through: smiles back (sim s)
#define NOD_TIME 0.6f
float MoverYieldWaitTime(int i) { return MoverYieldingFor(i) >= 0 ? moverYieldTime[i] : 0.0f; }
float MoverNodTime(int i) { return (i >= 0 && i < moverCount) ? moverNodTimer[i] : 0.0f; }
float MoverThanksTime(int i) { return (i >= 0 && i < moverCount) ? moverThanksTimer[i] : 0.0f; }
int MoverYieldingFor(int i) { return (i >= 0 && i < moverCount && moverYielding[i]) ? moverYieldFor[i] : -1; }

bool MoverCanReach(const Mover* m, float x, float y, int z) {
    if ((int)m->z != z) return false;
    if ((int)(m->x / CELL_SIZE) == (int)(x / CELL_SIZE) && (int)(m->y / CELL_SIZE) == (int)(y / CELL_SIZE)) return true;
    float dx = m->x - x, dy = m->y - y;
    return dx * dx + dy * dy < MOVER_REACH * MOVER_REACH;
}
int repathHpaSuccessCount = 0;
unsigned long currentTick = 0;
bool useStringPulling = true;
bool endlessMoverMode = true;
bool useMoverAvoidance = true;
bool preferDifferentZ = true;
float moverWanderPause = 0.0f;   // seconds a wanderer stands at its goal before the next (+-50%)
static bool moverWanderRested[MAX_MOVERS];
int moverWanderRadius = 256;   // wandering/spawned movers: goals within this many cells (0 = anywhere)
bool allowFallingFromAvoidance = false;
bool useKnotFix = true;
bool useWallRepulsion = true;
float wallRepulsionStrength = 0.5f;
bool useWallSliding = true;
float avoidStrengthOpen = 0.5f;
float avoidStrengthClosed = 0.0f;
bool useDirectionalAvoidance = true;
bool useTunnelYielding = true;       // single-lane rule for 1-wide passages (see MoverShouldYield)
// Optional goal chooser for endless-mode movers (scenarios; NULL = random cell)
bool (*moverGoalPicker)(int moverIdx, Point* goal) = NULL;
PathAlgorithm moverPathAlgorithm = PATH_ALGO_HPA;  // Default to HPA*
bool useRandomizedCooldowns = true;   // Default on for demo perf, tests can disable
bool useStaggeredUpdates = true;      // Default on for demo perf, tests can disable

// Spatial grid
MoverSpatialGrid moverGrid = {0};

static inline int clampi(int v, int lo, int hi) {
    return (v < lo) ? lo : (v > hi) ? hi : v;
}

// Try to make a mover fall to ground. Returns true if mover fell.
// Searches downward from current z for a walkable cell, stops at walls.
// A mover in a non-walkable cell it can't fall out of, with water around it (a basin
// that flooded under it, a 1-wide river it was pushed over): wade toward the nearest dry
// cell at half speed. Breadth-first over cells that would be walkable without their
// water, up to WADE_RADIUS cells away, on its own level and up a ramp to the level above:
// a flooded ramp leads up even when its top is under water too (a thawed pond: the dry
// bank was one level up, past a flooded ramp top, and the mover was removed as walled in).
// A bank one level up (solid, dry ground on top) is a way out too: it clambers onto it.
// swim (trait Swimmer, MoverSwimOut): water with nothing under it can be crossed too.
// false = no way out found (stays put as before).
// 24, not 8: the tide floods wide mud flats around movers out there (tide.c); within 8 cells
// there is often no dry cell and they stood in deep water until it ebbed.
#define WADE_RADIUS 24
static bool WadeTowardDryCell(Mover* m, int cx, int cy, int cz, float dt, bool swim) {
    enum { W = 2 * WADE_RADIUS + 1 };
    static bool seen[2][W][W];              // [level - cz][y][x] around the start
    static Point queue[2 * W * W + 1];      // (+1: the bank to clamber onto)
    static int parent[2 * W * W + 1];
    memset(seen, 0, sizeof(seen));
    static const int ddx[4] = {1, -1, 0, 0}, ddy[4] = {0, 0, 1, -1};
    int head = 0, tail = 0, found = -1;
    int climbFrom = -1;                     // a bank to clamber onto: from this queue entry
    Point climb = {-1, -1, -1};
    queue[tail] = (Point){cx, cy, cz};
    parent[tail++] = -1;
    seen[0][WADE_RADIUS][WADE_RADIUS] = true;
    while (head < tail && found < 0) {
        int at = head++;
        Point p = queue[at];
        Point next[5];
        int n = 0;
        for (int d = 0; d < 4; d++) next[n++] = (Point){p.x + ddx[d], p.y + ddy[d], p.z};
        CellType pc = GRID(p.x, p.y, p.z);
        if (p.z == cz && cz + 1 < gridDepth && CellIsDirectionalRamp(pc)) {
            int hx, hy;
            GetRampHighSideOffset(pc, &hx, &hy);
            next[n++] = (Point){p.x + hx, p.y + hy, cz + 1};   // up the ramp
        }
        for (int k = 0; k < n; k++) {
            Point q = next[k];
            int lx = q.x - cx + WADE_RADIUS, ly = q.y - cy + WADE_RADIUS, lz = q.z - cz;
            if (lx < 0 || lx >= W || ly < 0 || ly >= W || seen[lz][ly][lx]) continue;
            if (q.x < 0 || q.y < 0 || q.x >= gridWidth || q.y >= gridHeight) continue;
            // A bank one level up: clamber out of the water onto the ground beside it (a
            // pond with steep sides had no way out but a ramp; movers stood in it for good).
            // Natural ground only, not up a built wall; and only when wading finds no dry
            // cell (the nearest bank seen is kept for that)
            if (q.z == cz && cz + 1 < gridDepth && CellIsSolid(GRID(q.x, q.y, cz)) &&
                IsWallNatural(q.x, q.y, cz) && IsCellWalkableAt(cz + 1, q.y, q.x)) {
                if (climbFrom < 0) { climbFrom = at; climb = (Point){q.x, q.y, cz + 1}; }
                continue;
            }
            bool dry = IsCellWalkableAt(q.z, q.y, q.x);
            bool wet = WATER(q.x, q.y, q.z).level > 0;
            bool wade = wet && IsCellWalkableAtEx(q.z, q.y, q.x, true);
            bool swimHere = swim && wet && !WATER(q.x, q.y, q.z).isFrozen && !CellBlocksMovement(GRID(q.x, q.y, q.z));
            if (!dry && !wade && !swimHere) continue;
            seen[lz][ly][lx] = true;
            queue[tail] = q;
            parent[tail++] = at;
            if (dry) { found = tail - 1; break; }
        }
    }
    if (found < 0 && climbFrom >= 0) {
        queue[tail] = climb;
        parent[tail] = climbFrom;
        found = tail++;
    }
    if (found < 0) return false;
    // The first step out of the start cell: back along the search
    int f = found;
    while (parent[f] != 0) f = parent[f];
    Point step = queue[f];
    float tx = step.x * CELL_SIZE + CELL_SIZE * 0.5f, ty = step.y * CELL_SIZE + CELL_SIZE * 0.5f;
    float dx = tx - m->x, dy = ty - m->y, dist = sqrtf(dx * dx + dy * dy);
    float move = m->speed * (60.0f / dayLength) * 0.5f * dt;   // half walking speed (wading or swimming)
    if (dist <= move || dist < 0.01f) { m->x = tx; m->y = ty; }
    else { m->x += dx / dist * move; m->y += dy / dist * move; }
    if (step.z > cz && (int)(m->x / CELL_SIZE) == step.x && (int)(m->y / CELL_SIZE) == step.y)
        m->z = (float)step.z;               // off the ramp's top onto the next level
    m->needsRepath = true;                  // plans again once it stands on dry ground
    return true;
}

// A swimmer (trait Swimmer) in water it can't stand in: up to the top of the water in its
// column (it doesn't sink to the bottom and wade), then swim toward the nearest way out:
// dry ground on that level, a ramp up, a bank to clamber onto. None in reach: it treads
// water where it is. Others wade along the bottom or wait (WadeTowardDryCell).
// true = handled (the mover is a swimmer in open water).
static bool MoverSwimOut(Mover* m, int cx, int cy, int cz, float dt) {
    if (!MoverHasTrait(m, TRAIT_SWIMMER)) return false;
    if (CellBlocksMovement(GRID(cx, cy, cz))) return false;
    if (WATER(cx, cy, cz).level <= 0 || WATER(cx, cy, cz).isFrozen) return false;
    int sz = cz;
    while (sz + 1 < gridDepth && !CellBlocksMovement(GRID(cx, cy, sz + 1)) &&
           WATER(cx, cy, sz + 1).level > 0 && !WATER(cx, cy, sz + 1).isFrozen) sz++;
    m->z = (float)sz;
    WadeTowardDryCell(m, cx, cy, sz, dt, true);
    m->needsRepath = true;                  // plans again once it stands on dry ground
    return true;
}

static bool TryFallToGround(Mover* m, int cellX, int cellY) {
    int currentZ = (int)m->z;
    
    // First, try to fall straight down
    for (int checkZ = currentZ - 1; checkZ >= 0; checkZ--) {
        if (IsCellWalkableAt(checkZ, cellY, cellX)) {
            m->z = (float)checkZ;
            m->fallTimer = 1.0f;
            // Clear path so mover gets a new goal at the new z-level
            m->pathLength = 0;
            m->pathIndex = -1;
            return true;
        }
        // Deep water with ground under it: fall in (the wading in UpdateMovers takes it out
        // from there). Without this a mover in the air over a lake - on ice that thawed, or
        // carried past the shore by a long step at high game speed - could not fall, and
        // wading looked for a way out at the air level: it hung there for good.
        // (a swimmer lands on the water, whatever is under it: MoverSwimOut takes it from there)
        if (WATER(cellX, cellY, checkZ).level > 0 && !WATER(cellX, cellY, checkZ).isFrozen &&
            (MoverHasTrait(m, TRAIT_SWIMMER) || IsCellWalkableAtEx(checkZ, cellY, cellX, true))) {
            m->z = (float)checkZ;
            m->fallTimer = 1.0f;
            m->pathLength = 0;
            m->pathIndex = -1;
            return true;
        }
        if (IsWallCell(GRID(cellX, cellY, checkZ))) {
            break;  // Can't fall through walls
        }
    }
    
    // If no walkable cell directly below, search adjacent cells at each z-level
    // This handles the case where a mover falls through a channel but their position
    // is near the edge and they'd land in solid ground
    for (int checkZ = currentZ - 1; checkZ >= 0; checkZ--) {
        // Check the 4 adjacent cells
        int dx[] = {0, 0, -1, 1};
        int dy[] = {-1, 1, 0, 0};
        for (int d = 0; d < 4; d++) {
            int adjX = cellX + dx[d];
            int adjY = cellY + dy[d];
            if (adjX >= 0 && adjX < gridWidth && adjY >= 0 && adjY < gridHeight) {
                if (IsCellWalkableAt(checkZ, adjY, adjX)) {
                    m->z = (float)checkZ;
                    m->x = adjX * CELL_SIZE + CELL_SIZE * 0.5f;
                    m->y = adjY * CELL_SIZE + CELL_SIZE * 0.5f;
                    m->fallTimer = 1.0f;
                    // Clear path so mover gets a new goal at the new z-level
                    m->pathLength = 0;
                    m->pathIndex = -1;
                    return true;
                }
            }
        }
    }
    
    return false;
}

void InitMoverSpatialGrid(int worldPixelWidth, int worldPixelHeight) {
    FreeMoverSpatialGrid();
    
    moverGrid.invCellSize = 1.0f / MOVER_GRID_CELL_SIZE;
    moverGrid.gridW = (int)ceilf(worldPixelWidth * moverGrid.invCellSize);
    moverGrid.gridH = (int)ceilf(worldPixelHeight * moverGrid.invCellSize);
    moverGrid.cellCount = moverGrid.gridW * moverGrid.gridH;
    
    moverGrid.cellCounts = (int*)calloc(moverGrid.cellCount, sizeof(int));
    moverGrid.cellStarts = (int*)calloc(moverGrid.cellCount + 1, sizeof(int));
    moverGrid.moverIndices = (int*)malloc(MAX_MOVERS * sizeof(int));
}

void FreeMoverSpatialGrid(void) {
    free(moverGrid.cellCounts);
    free(moverGrid.cellStarts);
    free(moverGrid.moverIndices);
    moverGrid.cellCounts = NULL;
    moverGrid.cellStarts = NULL;
    moverGrid.moverIndices = NULL;
}

void BuildMoverSpatialGrid(void) {
    if (!moverGrid.cellCounts) return;
    
    // Clear counts
    memset(moverGrid.cellCounts, 0, moverGrid.cellCount * sizeof(int));
    
    // Count movers per cell
    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active) continue;
        
        int cx = (int)(movers[i].x * moverGrid.invCellSize);
        int cy = (int)(movers[i].y * moverGrid.invCellSize);
        cx = clampi(cx, 0, moverGrid.gridW - 1);
        cy = clampi(cy, 0, moverGrid.gridH - 1);
        
        moverGrid.cellCounts[cy * moverGrid.gridW + cx]++;
    }
    
    // Build prefix sum
    moverGrid.cellStarts[0] = 0;
    for (int c = 0; c < moverGrid.cellCount; c++) {
        moverGrid.cellStarts[c + 1] = moverGrid.cellStarts[c] + moverGrid.cellCounts[c];
    }
    
    // Reset counts to use as write cursors
    for (int c = 0; c < moverGrid.cellCount; c++) {
        moverGrid.cellCounts[c] = moverGrid.cellStarts[c];
    }
    
    // Scatter mover indices into cells
    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active) continue;
        
        int cx = (int)(movers[i].x * moverGrid.invCellSize);
        int cy = (int)(movers[i].y * moverGrid.invCellSize);
        cx = clampi(cx, 0, moverGrid.gridW - 1);
        cy = clampi(cy, 0, moverGrid.gridH - 1);
        
        int cellIdx = cy * moverGrid.gridW + cx;
        moverGrid.moverIndices[moverGrid.cellCounts[cellIdx]++] = i;
    }
}



Vec2 ComputeMoverAvoidance(int moverIndex) {
    Vec2 avoidance = {0.0f, 0.0f};
    
    // Guard: return early if spatial grid not initialized
    if (!moverGrid.cellCounts) return avoidance;
    
    Mover* m = &movers[moverIndex];
    if (!m->active) return avoidance;
    
    float radius = MOVER_AVOID_RADIUS;
    float radiusSq = radius * radius;
    float invRadius = 1.0f / radius;
    
    int found = 0;
    int scanned = 0;
    
    // Compute cell range to search
    int radCells = (int)ceilf(radius * moverGrid.invCellSize);
    int cx = (int)(m->x * moverGrid.invCellSize);
    int cy = (int)(m->y * moverGrid.invCellSize);
    
    int minCx = clampi(cx - radCells, 0, moverGrid.gridW - 1);
    int maxCx = clampi(cx + radCells, 0, moverGrid.gridW - 1);
    int minCy = clampi(cy - radCells, 0, moverGrid.gridH - 1);
    int maxCy = clampi(cy + radCells, 0, moverGrid.gridH - 1);
    
    for (int gy = minCy; gy <= maxCy; gy++) {
        for (int gx = minCx; gx <= maxCx; gx++) {
            int cellIdx = gy * moverGrid.gridW + gx;
            int start = moverGrid.cellStarts[cellIdx];
            int end = moverGrid.cellStarts[cellIdx + 1];
            
            for (int t = start; t < end; t++) {
                int j = moverGrid.moverIndices[t];
                if (j == moverIndex) continue;
                // Only movers on the same level push each other (as for animals and trains)
                if ((int)movers[j].z != (int)m->z) continue;
                if (moverYielding[j]) continue;
                
                scanned++;
                if (scanned >= AVOID_MAX_SCAN) {
                    return avoidance;
                }
                
                float dx = m->x - movers[j].x;
                float dy = m->y - movers[j].y;
                float distSq = dx * dx + dy * dy;
                
                if (distSq < 1e-10f || distSq >= radiusSq) continue;
                
                float invDist = fastInvSqrt(distSq);
                float dist = distSq * invDist;
                
                // Strength increases quadratically as distance decreases
                float u = 1.0f - dist * invRadius;
                float strength = u * u;
                
                // Add repulsion (direction * strength / distance)
                float k = strength * invDist * 2.0f;
                avoidance.x += dx * k;
                avoidance.y += dy * k;
                
                found++;
                if (found >= AVOID_MAX_NEIGHBORS) {
                    return avoidance;
                }
            }
        }
    }

    // Also avoid animals (simple linear scan — small count)
    for (int j = 0; j < animalCount && found < AVOID_MAX_NEIGHBORS; j++) {
        if (!animals[j].active) continue;
        if ((int)animals[j].z != (int)m->z) continue;

        float dx = m->x - animals[j].x;
        float dy = m->y - animals[j].y;
        float distSq = dx * dx + dy * dy;

        if (distSq < 1e-10f || distSq >= radiusSq) continue;

        float invDist = fastInvSqrt(distSq);
        float dist = distSq * invDist;
        float u = 1.0f - dist * invRadius;
        float strength = u * u;
        float k = strength * invDist * 4.0f;  // 4x stronger than mover-mover avoidance
        avoidance.x += dx * k;
        avoidance.y += dy * k;
        found++;
    }

    // Avoid trains (skip if mover is waiting to board or riding)
    if (m->transportState != TRANSPORT_WAITING && m->transportState != TRANSPORT_RIDING) {
        for (int j = 0; j < MAX_TRAINS && found < AVOID_MAX_NEIGHBORS; j++) {
            Train* t = &trains[j];
            if (!t->active || t->z != (int)m->z) continue;

            // Check locomotive + each trailing car
            for (int car = -1; car < t->trailCount && found < AVOID_MAX_NEIGHBORS; car++) {
                float carX, carY;
                if (car < 0) {
                    carX = t->x;
                    carY = t->y;
                } else {
                    carX = t->trailCellX[car] * CELL_SIZE + CELL_SIZE * 0.5f;
                    carY = t->trailCellY[car] * CELL_SIZE + CELL_SIZE * 0.5f;
                }

                float dx = m->x - carX;
                float dy = m->y - carY;
                float distSq = dx * dx + dy * dy;

                if (distSq < 1e-10f || distSq >= radiusSq) continue;

                float invDist = fastInvSqrt(distSq);
                float dist = distSq * invDist;
                float u = 1.0f - dist * invRadius;
                float strength = u * u;
                float k = strength * invDist * 8.0f;  // 8x stronger — get off the tracks!
                avoidance.x += dx * k;
                avoidance.y += dy * k;
                found++;
            }
        }
    }

    return avoidance;
}

// =============================================================================
// Single-lane passages (yielding)
// =============================================================================
// A narrow cell has walls on both sides (left+right or above+below). A mover
// about to enter a stretch of narrow cells waits at the entrance while someone
// inside is coming the other way, or while someone with priority is about to
// enter from the far end. Whoever is already inside always goes first, so
// nobody has to back out, and exactly one of two simultaneous arrivals waits.
// Movers have no hard bodies: if two still meet, they pass through as before.

#define YIELD_LOOKAHEAD_CELLS 24
#define YIELD_TIMEOUT 6.0f      // give up waiting (e.g. someone stands still inside)

static bool IsNarrowCell(int x, int y, int z) {
    if (!IsCellWalkableAt(z, y, x)) return false;
    bool eastWest = !IsCellWalkableAt(z, y, x - 1) && !IsCellWalkableAt(z, y, x + 1);
    bool northSouth = !IsCellWalkableAt(z, y - 1, x) && !IsCellWalkableAt(z, y + 1, x);
    return eastWest || northSouth;
}

// Cells the mover will walk through next on its current level, following its
// (string-pulled) waypoints cell by cell. Returns the count.
static int UpcomingRouteCells(int i, Point* out, int maxCells) {
    const Mover* m = &movers[i];
    int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE), z = (int)m->z;
    int n = 0;
    for (int k = m->pathIndex; k >= 0 && n < maxCells; k--) {
        Point wp = moverPaths[i][k];
        if (wp.z != z) break;                       // ladder/ramp: stop at the level change
        int x0 = cx, y0 = cy, dx = abs(wp.x - x0), dy = -abs(wp.y - y0);
        int sx = x0 < wp.x ? 1 : -1, sy = y0 < wp.y ? 1 : -1, err = dx + dy;
        while (n < maxCells && (x0 != wp.x || y0 != wp.y)) {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
            out[n++] = (Point){x0, y0, z};
        }
        cx = wp.x; cy = wp.y;
    }
    return n;
}

static inline bool PointsEqual(Point a, Point b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// Does mover a have priority over mover b? Busy (job) beats idle; then the one the other likes
// more goes first (you let a friend through, relations.c); then lower index.
static bool MoverHasPriority(int a, int b) {
    bool aBusy = movers[a].currentJobId >= 0, bBusy = movers[b].currentJobId >= 0;
    if (aBusy != bBusy) return aBusy;
    float bLikesA = RelationLike(b, a), aLikesB = RelationLike(a, b);
    if (fabsf(bLikesA - aLikesB) >= 10.0f) return bLikesA > aLikesB;
    return a < b;
}

typedef struct { int* idx; int n, cap; } YieldCand;
static void YieldCollect(int j, float distSq, void* user) {
    (void)distSq;
    YieldCand* c = user;
    if (c->n < c->cap) c->idx[c->n++] = j;
}

// "No narrow stretch to enter" depends only on the mover's cell, the next two waypoints
// (UpcomingRouteCells(i, .., 2) reads no further) and walkability: remember it per mover
// with exactly those as the key, so most movers skip the walkability lookups each tick.
typedef struct { int cx, cy, z; Point wp0, wp1; unsigned walkCount; bool valid; } YieldClearKey;
static YieldClearKey yieldClear[MAX_MOVERS];

static YieldClearKey YieldKeyFor(int i, int cx, int cy, int z) {
    const Mover* m = &movers[i];
    YieldClearKey k = {cx, cy, z, moverPaths[i][m->pathIndex],
                       m->pathIndex > 0 ? moverPaths[i][m->pathIndex - 1] : (Point){-1, -1, -1},
                       walkabilityChangeCount, true};
    return k;
}

static bool YieldKeyEqual(const YieldClearKey* a, const YieldClearKey* b) {
    return a->valid && b->valid && a->cx == b->cx && a->cy == b->cy && a->z == b->z &&
           a->wp0.x == b->wp0.x && a->wp0.y == b->wp0.y && a->wp0.z == b->wp0.z &&
           a->wp1.x == b->wp1.x && a->wp1.y == b->wp1.y && a->wp1.z == b->wp1.z &&
           a->walkCount == b->walkCount;
}

static void CountNeighborCb(int j, float distSq, void* user) { (void)j; (void)distSq; (*(int*)user)++; }

static bool MoverShouldYield(int i) {
    Mover* m = &movers[i];
    int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE), z = (int)m->z;
    if (m->pathIndex < 0) return false;
    YieldClearKey key = YieldKeyFor(i, cx, cy, z);
    if (YieldKeyEqual(&yieldClear[i], &key)) return false;
    if (IsNarrowCell(cx, cy, z)) { yieldClear[i] = key; return false; }   // already inside: keep going

    Point route[YIELD_LOOKAHEAD_CELLS + 2];
    // Cheap check first: at an entrance, the narrow stretch starts within the next 2 cells
    int n = UpcomingRouteCells(i, route, 2);
    int start = -1;
    for (int k = 0; k < n; k++) if (IsNarrowCell(route[k].x, route[k].y, z)) { start = k; break; }
    if (start < 0) { yieldClear[i] = key; return false; }
    n = UpcomingRouteCells(i, route, YIELD_LOOKAHEAD_CELLS + 2);
    int end = start;
    while (end + 1 < n && IsNarrowCell(route[end + 1].x, route[end + 1].y, z)) end++;
    int beyond = end + 1 < n ? end + 1 : -1;                          // cell just past the far end

    float myDx = moverPaths[i][m->pathIndex].x * CELL_SIZE + CELL_SIZE * 0.5f - m->x;
    float myDy = moverPaths[i][m->pathIndex].y * CELL_SIZE + CELL_SIZE * 0.5f - m->y;

    // Candidates from the spatial grid: only movers standing on route[start..beyond] matter,
    // so a circle around those cells (plus a grid cell of slack for movers that moved since
    // the grid was built this tick), else everyone
    static int* cand = NULL;
    static int candCap = 0;
    int nc = 0;
    if (moverGrid.cellCounts) {
        if (candCap < moverCount) { free(cand); candCap = moverCount; cand = malloc((size_t)candCap * sizeof(int)); }
        int last = beyond >= 0 ? beyond : end;
        int bx0 = route[start].x, bx1 = bx0, by0 = route[start].y, by1 = by0;
        for (int k = start + 1; k <= last; k++) {
            if (route[k].x < bx0) bx0 = route[k].x;
            if (route[k].x > bx1) bx1 = route[k].x;
            if (route[k].y < by0) by0 = route[k].y;
            if (route[k].y > by1) by1 = route[k].y;
        }
        float qx = (bx0 + bx1 + 1) * 0.5f * CELL_SIZE, qy = (by0 + by1 + 1) * 0.5f * CELL_SIZE;
        float hw = (bx1 - bx0 + 1) * 0.5f * CELL_SIZE, hh = (by1 - by0 + 1) * 0.5f * CELL_SIZE;
        float r = sqrtf(hw * hw + hh * hh) + MOVER_GRID_CELL_SIZE;
        YieldCand yc = {cand, 0, candCap};
        QueryMoverNeighbors(qx, qy, r, i, YieldCollect, &yc);
        nc = yc.n;
    } else nc = -1;
    for (int c = 0; nc < 0 ? c < moverCount : c < nc; c++) {
        int j = nc < 0 ? c : cand[c];
        if (j == i) continue;
        const Mover* o = &movers[j];
        if (!o->active || o->pathIndex < 0 || (int)o->z != z) continue;
        int ox = (int)(o->x / CELL_SIZE), oy = (int)(o->y / CELL_SIZE);
        if (abs(ox - cx) > YIELD_LOOKAHEAD_CELLS + 2 || abs(oy - cy) > YIELD_LOOKAHEAD_CELLS + 2) continue;
        Point oc = {ox, oy, z};
        // Coming the other way?
        float oDx = moverPaths[j][o->pathIndex].x * CELL_SIZE + CELL_SIZE * 0.5f - o->x;
        float oDy = moverPaths[j][o->pathIndex].y * CELL_SIZE + CELL_SIZE * 0.5f - o->y;
        if (myDx * oDx + myDy * oDy >= 0.0f) continue;

        for (int k = start; k <= end; k++)
            if (PointsEqual(route[k], oc)) { moverYieldFor[i] = j; return true; }   // oncoming, inside the stretch
        if (beyond >= 0 && PointsEqual(route[beyond], oc) && MoverHasPriority(j, i)) {
            moverYieldFor[i] = j;                                     // about to enter from the far end, has priority
            return true;
        }
    }
    return false;
}

// How long a mover puts up with waiting in lines (ladders, train stations),
// relative to normal: Patient 2x, Impatient 0.4x
float MoverPatience(const Mover* m) {
    float p = 1.0f;
    for (int t = 0; t < MAX_TRAITS; t++) {
        if (m->traits[t] == TRAIT_PATIENT) p *= 2.0f;
        if (m->traits[t] == TRAIT_IMPATIENT) p *= 0.4f;
    }
    return p;
}

static void AssignNewMoverGoal(Mover* m);

// Moving into another cell on the same level: not into or out of a one-way door the wrong way
// Never into a door that is still closed: one on the way gets opened first (the door-ahead
// step below), so this only stops a sideways push (polite passing, avoidance) into a doorway
static inline bool MoverDoorStepOk(int fromX, int fromY, int toX, int toY, int z) {
    if (fromX == toX && fromY == toY) return true;
    if (GRID(toX, toY, z) == CELL_DOOR) return false;
    return CanStepThroughDoors(fromX, fromY, toX, toY, z);
}

// A straight move from (x0, y0) to (x1, y1) on level z, starting in cell (cx, cy): does it
// cross a cell a mover can't stand on (or a door it can't step through)? Walked in half
// cells; true = blocked, and (*stopX, *stopY) is the first point inside that cell: a move
// cut there meets the cell as a short step at speed 1 would (a wall: slide along it; air:
// step in and fall; deep water: fall in, wade out). At high game speed one tick moves a
// mover 2-11 cells (and a waypoint that close is reached by a snap): checking only where
// the move ends let movers jump over thawed ice, gaps and closed doors
// (docs/bugs/high-speed-stuck.md). The end cell itself is not checked here.
static bool MoverMoveBlocked(int cx, int cy, int z, float x0, float y0, float x1, float y1,
                             float* stopX, float* stopY) {
    float sx = x1 - x0, sy = y1 - y0;
    float len = sqrtf(sx * sx + sy * sy);
    if (len <= CELL_SIZE * 0.5f) return false;
    int samples = (int)ceilf(len / (CELL_SIZE * 0.5f));
    int px = cx, py = cy;
    for (int k = 1; k < samples; k++) {
        float t = (float)k / (float)samples;
        int qx = (int)((x0 + sx * t) / CELL_SIZE), qy = (int)((y0 + sy * t) / CELL_SIZE);
        if (qx == px && qy == py) continue;
        if (!IsCellWalkableAt(z, qy, qx) || !MoverDoorStepOk(px, py, qx, qy, z)) {
            if (stopX) *stopX = x0 + sx * t;
            if (stopY) *stopY = y0 + sy * t;
            return true;
        }
        px = qx;
        py = qy;
    }
    return false;
}
static void MaybeTakeTrain(int i);
static bool TrainPathTarget(int i, Point* p);
static void MoverAbandonTrain(int i, const char* why);
// Seconds this mover needs to walk one cell on plain ground right now: its speed
// at the current day length, slowed by what it carries (same factor as movement)
float MoverWalkSecondsPerCell(int i) {
    const Mover* m = &movers[i];
    float mult = CarriedSpeedFactor(i);   // a job's load + what it holds and wears (inventory.c)
    float pxPerSec = m->speed * (60.0f / dayLength) * mult;
    return pxPerSec > 0.0f ? (float)CELL_SIZE / pxPerSec : 1.0f;
}

// For ladders.c: an idle mover that gave up on a line picks a new goal
void MoverPickNewGoal(Mover* m) { AssignNewMoverGoal(m); }

bool IsMoverInOpenArea(float x, float y, int z) {
    // Convert pixel position to grid cell
    int cellX = (int)(x / CELL_SIZE);
    int cellY = (int)(y / CELL_SIZE);
    
    // Check 3x3 area around the mover's cell
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int cx = cellX + dx;
            int cy = cellY + dy;
            
            // Non-walkable (wall, air, out of bounds) = not open
            if (!IsCellWalkableAt(z, cy, cx)) {
                return false;
            }
        }
    }
    
    return true;
}

// Check if there's clearance in a direction
// Checks a 3x2 strip: current cell + neighbor in that direction, for 3 rows
// dir: 0=up (-y), 1=right (+x), 2=down (+y), 3=left (-x)
bool HasClearanceInDirection(float x, float y, int z, int dir) {
    int cellX = (int)(x / CELL_SIZE);
    int cellY = (int)(y / CELL_SIZE);
    
    // Direction offsets for the "forward" cell
    int fdx[] = {0, 1, 0, -1};  // up, right, down, left
    int fdy[] = {-1, 0, 1, 0};
    
    // Perpendicular offsets (to check 3 cells along the edge)
    int pdx[] = {1, 0, 1, 0};   // perpendicular x
    int pdy[] = {0, 1, 0, 1};   // perpendicular y
    
    int fx = fdx[dir];
    int fy = fdy[dir];
    int px = pdx[dir];
    int py = pdy[dir];
    
    // Check 3 cells in the forward direction (at -1, 0, +1 perpendicular)
    for (int p = -1; p <= 1; p++) {
        int cx = cellX + fx + p * px;
        int cy = cellY + fy + p * py;
        
        // Non-walkable (wall, air, out of bounds) = no clearance
        if (!IsCellWalkableAt(z, cy, cx)) {
            return false;
        }
    }
    
    return true;
}

// Compute wall repulsion force - pushes mover away from blocked cells (walls, workshops)
// Air cells do NOT repel - movers can be pushed into air and will fall
Vec2 ComputeWallRepulsion(float x, float y, int z) {
    Vec2 repulsion = {0.0f, 0.0f};
    
    int cellX = (int)(x / CELL_SIZE);
    int cellY = (int)(y / CELL_SIZE);
    
    // Check 3x3 area around mover for blocked cells (walls, workshops)
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int cx = cellX + dx;
            int cy = cellY + dy;
            
            // Skip out of bounds
            if (cx < 0 || cx >= gridWidth || cy < 0 || cy >= gridHeight) continue;
            
            // Only repel from blocked cells (walls, workshops), not traversable air
            CellType cell = GRID(cx, cy, z);
            bool isBlocked = CellBlocksMovement(cell) || (CELL_FLAGS(cx, cy, z) & CELL_FLAG_WORKSHOP_BLOCK);
            if (!isBlocked) continue;
            
            // Wall cell center
            float wallX = cx * CELL_SIZE + CELL_SIZE * 0.5f;
            float wallY = cy * CELL_SIZE + CELL_SIZE * 0.5f;
            
            // Vector from wall to mover
            float dirX = x - wallX;
            float dirY = y - wallY;
            float distSq = dirX * dirX + dirY * dirY;
            
            if (distSq < 1e-10f) continue;
            
            // Only repel within radius (compare squared to avoid sqrt)
            if (distSq >= WALL_REPULSION_RADIUS * WALL_REPULSION_RADIUS) continue;
            
            float invDist = fastInvSqrt(distSq);
            float dist = distSq * invDist;
            
            // Strength increases as mover gets closer (quadratic falloff)
            float t = 1.0f - dist / WALL_REPULSION_RADIUS;
            float strength = t * t;
            
            // Add repulsion (normalized direction * strength)
            repulsion.x += dirX * invDist * strength;
            repulsion.y += dirY * invDist * strength;
        }
    }
    
    return repulsion;
}

Vec2 FilterAvoidanceByWalls(float x, float y, int z, Vec2 avoidance) {
    // If falling from avoidance is allowed, don't filter - let them fall
    if (allowFallingFromAvoidance) {
        return avoidance;
    }
    
    Vec2 result = avoidance;
    
    // Check if avoidance pushes in a direction without clearance
    // and zero that component if so
    
    if (avoidance.x > 0.01f) {
        // Pushing right
        if (!HasClearanceInDirection(x, y, z, 1)) {
            result.x = 0.0f;
        }
    } else if (avoidance.x < -0.01f) {
        // Pushing left
        if (!HasClearanceInDirection(x, y, z, 3)) {
            result.x = 0.0f;
        }
    }
    
    if (avoidance.y > 0.01f) {
        // Pushing down
        if (!HasClearanceInDirection(x, y, z, 2)) {
            result.y = 0.0f;
        }
    } else if (avoidance.y < -0.01f) {
        // Pushing up
        if (!HasClearanceInDirection(x, y, z, 0)) {
            result.y = 0.0f;
        }
    }
    
    return result;
}

int QueryMoverNeighbors(float x, float y, float radius, int excludeIndex,
                        MoverNeighborCallback callback, void* userData) {
    if (!moverGrid.cellCounts) return 0;
    
    float radiusSq = radius * radius;
    int found = 0;
    
    // Compute cell range to search
    int radCells = (int)ceilf(radius * moverGrid.invCellSize);
    int cx = (int)(x * moverGrid.invCellSize);
    int cy = (int)(y * moverGrid.invCellSize);
    
    int minCx = clampi(cx - radCells, 0, moverGrid.gridW - 1);
    int maxCx = clampi(cx + radCells, 0, moverGrid.gridW - 1);
    int minCy = clampi(cy - radCells, 0, moverGrid.gridH - 1);
    int maxCy = clampi(cy + radCells, 0, moverGrid.gridH - 1);
    
    for (int gy = minCy; gy <= maxCy; gy++) {
        for (int gx = minCx; gx <= maxCx; gx++) {
            int cellIdx = gy * moverGrid.gridW + gx;
            int start = moverGrid.cellStarts[cellIdx];
            int end = moverGrid.cellStarts[cellIdx + 1];
            
            for (int t = start; t < end; t++) {
                int moverIdx = moverGrid.moverIndices[t];
                if (moverIdx == excludeIndex) continue;
                
                float dx = movers[moverIdx].x - x;
                float dy = movers[moverIdx].y - y;
                float distSq = dx * dx + dy * dy;
                
                if (distSq < radiusSq) {
                    if (callback) {
                        callback(moverIdx, distSq, userData);
                    }
                    found++;
                }
            }
        }
    }
    
    return found;
}

// Check if there's line-of-sight between two points (Bresenham)
bool HasLineOfSight(int x0, int y0, int x1, int y1, int z) {
    // Bounds check
    if (x0 < 0 || x0 >= gridWidth || y0 < 0 || y0 >= gridHeight ||
        x1 < 0 || x1 >= gridWidth || y1 < 0 || y1 >= gridHeight) {
        return false;
    }
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    int x = x0, y = y0;
    while (1) {
        if (!IsCellWalkableAt(z, y, x)) return false;
        if (x == x1 && y == y1) return true;

        int e2 = 2 * err;

        // For diagonal movement, check corner cutting
        if (e2 > -dy && e2 < dx) {
            // Moving diagonally - check both adjacent cells
            int nx = x + sx;
            int ny = y + sy;
            if (!IsCellWalkableAt(z, y, nx) || !IsCellWalkableAt(z, ny, x)) {
                return false;
            }
        }

        int px = x, py = y;
        if (e2 > -dy) {
            err -= dy;
            x += sx;
        }
        if (e2 < dx) {
            err += dx;
            y += sy;
        }
        // One-way doors: the line may only pass through one its way (cardinal, right side)
        if (!CanStepThroughDoors(px, py, x, y, z)) return false;
    }
}

// Check if there's a clear corridor between two points (for string pulling).
// Instead of just checking center-to-center LOS (which can graze corners),
// we verify LOS from all 4 cardinal neighbors of the start point.
// This ensures the path is safe regardless of sub-cell mover position.
// The runtime check (HasLineOfSightLenient) is the inverse: it passes if
// ANY neighbor has LOS, preventing movers from getting stuck on valid paths.
static bool HasClearCorridor(int x0, int y0, int x1, int y1, int z) {
    // First check the center line
    if (!HasLineOfSight(x0, y0, x1, y1, z)) return false;
    
    int dx = x1 - x0;
    int dy = y1 - y0;
    
    // Skip extra checks for short cardinal moves (1 cell orthogonal)
    if ((dx == 0 && abs(dy) <= 1) || (dy == 0 && abs(dx) <= 1)) {
        return true;
    }
    
    // Check LOS from all 4 cardinal neighbors of start point
    int ndx[] = {0, 0, -1, 1};
    int ndy[] = {-1, 1, 0, 0};
    
    for (int i = 0; i < 4; i++) {
        int nx = x0 + ndx[i];
        int ny = y0 + ndy[i];
        if (IsCellWalkableAt(z, ny, nx)) {
            if (!HasLineOfSight(nx, ny, x1, y1, z)) return false;
        }
    }
    
    return true;
}

// Lenient LOS check for runtime - returns true if LOS exists from current cell
// OR any cardinal neighbor. Matches the corridor check used in string pulling.
static bool HasLineOfSightLenient(int x0, int y0, int x1, int y1, int z) {
    // First try from current position
    if (HasLineOfSight(x0, y0, x1, y1, z)) return true;
    
    // Try from all 4 cardinal neighbors - if ANY has LOS, we're okay
    int ndx[] = {0, 0, -1, 1};
    int ndy[] = {-1, 1, 0, 0};
    
    for (int i = 0; i < 4; i++) {
        int nx = x0 + ndx[i];
        int ny = y0 + ndy[i];
        if (IsCellWalkableAt(z, ny, nx)) {
            if (HasLineOfSight(nx, ny, x1, y1, z)) return true;
        }
    }
    
    return false;
}

// Sum terrain cost along a Bresenham line (same trace as HasLineOfSight)
static int LineCost(int x0, int y0, int x1, int y1, int z) {
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    int cost = 0;
    int x = x0, y = y0;
    while (1) {
        cost += GetCellMoveCost(x, y, z);
        if (x == x1 && y == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
    return cost;
}

// Sum terrain cost along a path segment (indices from→to inclusive)
static int PathSegmentCost(Point* pathArr, int from, int to) {
    int cost = 0;
    int step = (to > from) ? 1 : -1;
    for (int i = from; i != to; i += step) {
        cost += GetCellMoveCost(pathArr[i].x, pathArr[i].y, pathArr[i].z);
    }
    cost += GetCellMoveCost(pathArr[to].x, pathArr[to].y, pathArr[to].z);
    return cost;
}

// Check that a straight-line shortcut isn't more expensive than the original path
// Returns true if the shortcut cost is <= path segment cost * 1.1 (10% tolerance)
static bool CorridorCostNotWorse(Point* pathArr, int from, int to, int z) {
    int lineCostVal = LineCost(pathArr[from].x, pathArr[from].y,
                               pathArr[to].x, pathArr[to].y, z);
    int pathCostVal = PathSegmentCost(pathArr, from, to);
    return lineCostVal <= (pathCostVal * 11) / 10;  // 10% tolerance
}

// String pulling: remove unnecessary waypoints from path
// Uses HasClearCorridor instead of HasLineOfSight to avoid corner-grazing paths
void StringPullPath(Point* pathArr, int* pathLen) {
    if (*pathLen <= 2) return;

    Point result[MAX_PATH];
    int resultLen = 0;

    result[resultLen++] = pathArr[*pathLen - 1];
    int current = *pathLen - 1;

    while (current > 0) {
        int furthest = current - 1;
        for (int i = 0; i < current; i++) {
            // Don't string-pull across z-level changes (would skip ladder waypoints)
            if (pathArr[current].z != pathArr[i].z) continue;
            
            if (HasClearCorridor(pathArr[current].x, pathArr[current].y,
                                 pathArr[i].x, pathArr[i].y, pathArr[current].z) &&
                CorridorCostNotWorse(pathArr, current, i, pathArr[current].z)) {
                furthest = i;
                break;
            }
        }
        result[resultLen++] = pathArr[furthest];
        current = furthest;
    }

    for (int i = 0; i < resultLen; i++) {
        pathArr[i] = result[resultLen - 1 - i];
    }
    *pathLen = resultLen;
}

void InitMover(Mover* m, float x, float y, float z, Point goal, float speed) {
    ClearMoverRelations((int)(m - movers));   // a new mover in this slot knows nobody
    PlacesResetMover((int)(m - movers));      // ... belongs to no household, is nobody's guest
    QueueReset((int)(m - movers));            // ... and has nothing queued (action_queue.h)
    moverCoins[m - movers] = 0;               // ... and an empty purse (money.h)
    SocialResetMover((int)(m - movers));      // ... and isn't lonely (social.h)
    MealMemoryReset((int)(m - movers));       // ... and has eaten nothing yet (needs.c)
    ShoesResetMover((int)(m - movers));       // ... and shoes part worn (shoes.h)
    m->x = x;
    m->y = y;
    m->z = z;
    m->goal = goal;
    m->speed = speed;
    m->active = true;
    m->needsRepath = false;
    m->repathCooldown = 0;
    m->pathLength = 0;
    m->pathIndex = -1;
    m->timeNearWaypoint = 0.0f;
    m->lastX = x;
    m->lastY = y;
    m->lastZ = z;
    m->timeWithoutProgress = 0.0f;
    // Hunger / needs
    m->hunger = 1.0f;
    m->energy = 1.0f;
    m->freetimeState = FREETIME_NONE;
    m->needTarget = -1;
    m->needProgress = 0.0f;
    m->needSearchCooldown = 0.0f;
    m->starvationTimer = 0.0f;
    m->thirst = 1.0f;
    m->dehydrationTimer = 0.0f;
    m->bodyTemp = balance.bodyTempNormal;
    m->hypothermiaTimer = 0.0f;
    m->bladder = 1.0f;
    m->heldTrash = ITEM_NONE;
    m->hands[0] = m->hands[1] = -1;
    m->wornBack = -1;
    // Job system
    m->currentJobId = -1;
    // Tool system
    m->equippedTool = -1;
    // Clothing system
    m->equippedClothing = -1;
    MoverResetInventoryCache((int)(m - movers));   // the slot may have carried / set things aside before
    // Identity
    m->name[0] = '\0';
    m->gender = 0;
    m->age = 0;
    m->appearanceSeed = 0;
    m->isDrafted = false;
    // Mood system
    m->mood = 0.0f;
    m->moodletCount = 0;
    memset(m->moodlets, 0, sizeof(m->moodlets));
    m->traits[0] = TRAIT_NONE;
    m->traits[1] = TRAIT_NONE;
    // Transport system
    m->transportState = TRANSPORT_NONE;
    m->transportStation = -1;
    m->transportExitStation = -1;
    m->transportTrainIdx = -1;
    m->transportFinalGoal = (Point){0, 0, 0};
    // Capabilities - default to all enabled
    m->capabilities.canHaul = true;
    m->capabilities.canMine = true;
    m->capabilities.canBuild = true;
    m->capabilities.canPlant = true;
    m->capabilities.canHunt = true;
}

void InitMoverWithPath(Mover* m, float x, float y, float z, Point goal, float speed, Point* pathArr, int pathLen) {
    InitMover(m, x, y, z, goal, speed);
    m->pathLength = (pathLen > MAX_MOVER_PATH) ? MAX_MOVER_PATH : pathLen;
    
    // Path is stored goal-to-start: path[0]=goal, path[pathLen-1]=start
    // If truncating, keep the START end (high indices), not the goal end
    int moverIdx = (int)(m - movers);
    int srcOffset = pathLen - m->pathLength;
    for (int i = 0; i < m->pathLength; i++) {
        moverPaths[moverIdx][i] = pathArr[srcOffset + i];
    }
    m->pathIndex = m->pathLength - 1;
    moverRouteLen[moverIdx] = moverRouteNext[moverIdx] = 0;
}

// ---- Coarse paths ----

static bool SameCell(Point a, Point b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// Window from `from` along the route: as many legs as fit in MOVER_WINDOW_CELLS (a leg
// longer than that is cut; the next window goes on toward the same waypoint). Sets the
// mover's path (goal-first, like a full path). 0 = the first leg has no way.
static int FillRouteWindow(int i, Point from) {
    static Point buf[MOVER_WINDOW_CELLS];
    int n = 0;
    buf[n++] = from;
    Point at = from;
    while (moverRouteNext[i] < moverRouteLen[i] && n < MOVER_WINDOW_CELLS) {
        Point to = moverRoutes[i][moverRouteNext[i]];
        int got = RefineLeg(at, to, buf + n, MOVER_WINDOW_CELLS - n);
        if (got < 0) {                      // no way (terrain changed): walk what we have
            if (n == 1) return 0;
            break;
        }
        if (got > 0 && !SameCell(buf[n + got - 1], to)) {   // didn't fit
            if (n > 1) break;               // start it in the next window
            n += got;                       // a long first leg: its first part
            break;
        }
        n += got;
        at = to;
        moverRouteNext[i]++;
    }
    Mover* m = &movers[i];
    for (int k = 0; k < n; k++) moverPaths[i][k] = buf[n - 1 - k];
    m->pathLength = n;
    moverWindowEnd[i] = buf[n - 1];
    if (useStringPulling && m->pathLength > 2) StringPullPath(moverPaths[i], &m->pathLength);
    m->pathIndex = m->pathLength - 1;
    return n;
}

int moverPlanExplored = 0;     // nodes the last MoverPlanPath explored (search + first legs)
int pathExploredThisTick = 0;  // nodes explored by mover path planning this tick (budget)

int MoverPlanPath(int i, Point start, Point goal) {
    static Point cells[MAX_PATH];
    static Point route[MAX_MOVER_ROUTE];
    Mover* m = &movers[i];
    int routeLen = 0;
    elevatorPlanningMover = i;   // a mover in an elevator line weighs its own line differently
    int len = FindPathOrRoute(moverPathAlgorithm, start, goal, cells, MAX_PATH, route, MAX_MOVER_ROUTE, &routeLen);
    elevatorPlanningMover = -1;
    moverPlanExplored = NavGame()->explored;   // (refining the first legs resets the counter)
    pathExploredThisTick += moverPlanExplored;
    moverRouteLen[i] = moverRouteNext[i] = 0;
    if (routeLen >= 2) {
        memcpy(moverRoutes[i], route, (size_t)routeLen * sizeof(Point));
        moverRouteLen[i] = routeLen;
        moverRouteNext[i] = 1;              // route[0] is the start
        moverRouteGoal[i] = goal;
        coarseRoutesPlanned++;
        if (FillRouteWindow(i, start) > 0) return m->pathLength;
        moverRouteLen[i] = 0;
        len = 0;
    }
    // Full path (other algorithms, shared-goal fields): goal-first; if too long keep
    // the START end (high indices), the mover plans again when it gets there
    m->pathLength = (len > MAX_MOVER_PATH) ? MAX_MOVER_PATH : len;
    int srcOffset = len - m->pathLength;
    for (int j = 0; j < m->pathLength; j++) moverPaths[i][j] = cells[srcOffset + j];
    if (useStringPulling && m->pathLength > 2) StringPullPath(moverPaths[i], &m->pathLength);
    m->pathIndex = m->pathLength - 1;
    return m->pathLength;
}

// The window is used up (pathIndex < 0, path not cleared): refine the next legs if
// it came from the route still being followed
static void MoverContinueRoute(int i) {
    Mover* m = &movers[i];
    if (moverRouteNext[i] >= moverRouteLen[i]) return;
    if (!SameCell(moverRouteGoal[i], m->goal) || !SameCell(moverPaths[i][0], moverWindowEnd[i])) {
        moverRouteLen[i] = 0;               // the path was replaced since: not ours
        return;
    }
    coarseWindowRefills++;
    if (FillRouteWindow(i, moverWindowEnd[i]) == 0) {   // the next leg is blocked now
        coarseLegFails++;
        moverRouteLen[i] = 0;
        m->pathLength = 0;
        m->pathIndex = -1;
        m->needsRepath = true;
    }
}

// elevators.c: the window ends at an elevator shaft and the route goes on (the ride is
// in the next legs): refine them now, so the mover can line up for the car. The new
// window starts at the shaft cell. False if there is no route to continue.
bool MoverRefillRouteNow(int i) {
    if (movers[i].pathLength <= 0 || moverRouteNext[i] >= moverRouteLen[i]) return false;
    MoverContinueRoute(i);
    return movers[i].pathIndex >= 0 && !movers[i].needsRepath;
}

float MoverRouteCellsLeft(int i) {
    const Mover* m = &movers[i];
    if (moverRouteNext[i] >= moverRouteLen[i] || !SameCell(moverRouteGoal[i], m->goal)) return 0.0f;
    float cells = 0.0f;
    Point a = moverWindowEnd[i];
    for (int k = moverRouteNext[i]; k < moverRouteLen[i]; k++) {
        Point b = moverRoutes[i][k];
        int dx = abs(b.x - a.x), dy = abs(b.y - a.y);
        int mn = dx < dy ? dx : dy, mx = dx > dy ? dx : dy;
        cells += (float)(mx - mn) + 1.414f * (float)mn;
        a = b;
    }
    return cells;
}

void ClearMovers(void) {
    QueueResetAll();
    MoneyResetAll();
    SocialResetAll();
    MealMemoryResetAll();
    ShoesResetAll();
    ClothesResetAll();
    BottlesResetAll();
    ClearNotices();
    ClearTalks();
    ClearRelations();
    ClearChase();
    ClearVisits();
    ClearAdverts();
    SocialGoOutClear();
    ClearExplosions();   // knocked movers, fuses, flying items (indices go stale)
    memset(moverRouteLen, 0, sizeof(moverRouteLen));
    memset(moverRouteNext, 0, sizeof(moverRouteNext));
    repathCursor = 0;
    LaddersClear();
    for (int i = 0; i < MAX_MOVERS; i++) ElevatorForgetMover(i);
    memset(moverYieldTime, 0, sizeof(moverYieldTime));
    memset(moverDoorTime, 0, sizeof(moverDoorTime));
    memset(moverYielding, 0, sizeof(moverYielding));
    // Drop carried items on the ground at mover's position
    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active) continue;
        Mover* m = &movers[i];
        
        // Check if mover has a job with a carried item
        if (m->currentJobId >= 0) {
            Job* job = GetJob(m->currentJobId);
            if (job && job->carryingItem >= 0 && job->carryingItem < MAX_ITEMS) {
                Item* item = &items[job->carryingItem];
                if (item->active && item->state == ITEM_CARRIED) {
                    item->x = m->x;
                    item->y = m->y;
                    item->z = m->z;
                    item->state = ITEM_ON_GROUND;
                    item->reservedBy = -1;
                    if (item->contentCount > 0) {
                        MoveContainer(job->carryingItem, m->x, m->y, m->z);
                    }
                }
            }
        }
        
        ReleaseAllSlotsForMover(i);
        ReleaseFurnitureForMover(i);
    }
    
    // Clear all item reservations
    for (int i = 0; i < itemHighWaterMark; i++) {
        if (items[i].active) {
            items[i].reservedBy = -1;
        }
    }
    
    // Reset all designation progress and assignments
    for (int z = 0; z < gridDepth; z++) {
        for (int y = 0; y < gridHeight; y++) {
            for (int x = 0; x < gridWidth; x++) {
                if (DESIGNATION(x, y, z).type != DESIGNATION_NONE) {
                    DESIGNATION_MUT(x, y, z).assignedMover = -1;
                    DESIGNATION_MUT(x, y, z).progress = 0.0f;
                }
            }
        }
    }
    
    // Reset all blueprint progress and assignments
    for (int i = 0; i < MAX_BLUEPRINTS; i++) {
        if (blueprints[i].active) {
            blueprints[i].assignedBuilder = -1;
            blueprints[i].progress = 0.0f;
            // Reset recipe delivery reservedCounts (in-transit items are released on load)
            for (int s = 0; s < MAX_INPUTS_PER_STAGE; s++) {
                blueprints[i].stageDeliveries[s].reservedCount = 0;
            }
            // Revert building state to ready (if it was being built)
            if (blueprints[i].state == BLUEPRINT_BUILDING) {
                blueprints[i].state = BLUEPRINT_READY_TO_BUILD;
                EventLog("Blueprint %d at (%d,%d,z%d) -> READY_TO_BUILD (mover deactivated)",
                         i, blueprints[i].x, blueprints[i].y, blueprints[i].z);
            }
        }
    }
    
    // Reset all workshop crafter assignments
    for (int i = 0; i < MAX_WORKSHOPS; i++) {
        if (workshops[i].active) {
            workshops[i].assignedCrafter = -1;
        }
    }
    
    // Clear all jobs (resets job pool)
    ClearJobs();
    
    moverCount = 0;
    currentTick = 0;
    // Initialize spatial grid if grid dimensions are set
    if (gridWidth > 0 && gridHeight > 0) {
        InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
    }
    // Initialize job system idle mover cache
    InitJobSystem(MAX_MOVERS);
    ResetMoverDirtTracking();
}

int CountActiveMovers(void) {
    int count = 0;
    for (int i = 0; i < moverCount; i++) {
        if (movers[i].active) count++;
    }
    return count;
}

// A mover dies: drop its job, tools and clothing, and give back whatever its need was
// holding. needTarget means a different thing per freetime state (item, furniture,
// workshop, encoded cell), so release by state; the furniture scan also catches a bed or
// toilet still marked as this mover's after needTarget was cleared.
static void KillMover(Mover* m, int i) {
    if (m->currentJobId >= 0) CancelJob(m, i);
    int t = m->needTarget;
    switch (m->freetimeState) {
        case FREETIME_SEEKING_FOOD: case FREETIME_EATING:
        case FREETIME_SEEKING_DRINK: case FREETIME_DRINKING:
        case FREETIME_SEEKING_SCROUNGE: case FREETIME_SCROUNGING:   // the reserved bin
            if (t >= 0 && t < MAX_ITEMS && items[t].active && items[t].reservedBy == i)
                ReleaseItemReservation(t);
            break;
        default: break;   // furniture: below; workshop / water / bush cells hold nothing
    }
    ReleaseFurnitureForMover(i);
    m->needTarget = -1;
    DropEquippedTool(i);
    MoverDropAll(i);   // hands and back, contents along (inventory.c)
    DropEquippedClothing(i);
    if (m->heldTrash > ITEM_NONE && m->heldTrash < ITEM_TYPE_COUNT) SpawnItem(m->x, m->y, m->z, (ItemType)m->heldTrash);
    m->heldTrash = ITEM_NONE;
    m->freetimeState = FREETIME_NONE;
    m->active = false;
}

void NeedsTick(void) {
    float dt = gameDeltaTime;
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active) continue;

        // Skip freetime transitions for movers riding trains (they can't seek food/rest/etc.)
        if (m->transportState == TRANSPORT_RIDING) continue;

        // Drain hunger
        if (hungerEnabled) {
            m->hunger -= RatePerGameSecond(MoverHungerDrainPerGH(i)) * dt;
            if (m->hunger < 0.0f) m->hunger = 0.0f;

            // Starvation death (survival mode only)
            if (m->hunger == 0.0f && gameMode == GAME_MODE_SURVIVAL) {
                m->starvationTimer += dt;
                if (m->starvationTimer >= GameHoursToGameSeconds(balance.starvationDeathGH)) {
                    KillMover(m, i);
                    EventLog("%s (#%d) died of starvation (timer=%.1fs)", MoverDisplayName(i), i, m->starvationTimer);
                    TraceLog(LOG_WARNING, "%s (#%d) died of starvation", MoverDisplayName(i), i);
                    AddMessage("Your mover starved to death.", RED);
                    continue;
                }
            } else {
                m->starvationTimer = 0.0f;
            }
        } else {
            m->hunger = 1.0f;
            m->starvationTimer = 0.0f;
        }

        // Drain thirst
        if (thirstEnabled) {
            m->thirst -= RatePerGameSecond(MoverThirstDrainPerGH(i)) * dt;
            if (m->thirst < 0.0f) m->thirst = 0.0f;

            // Dehydration death (survival mode only)
            if (m->thirst == 0.0f && gameMode == GAME_MODE_SURVIVAL) {
                m->dehydrationTimer += dt;
                if (m->dehydrationTimer >= GameHoursToGameSeconds(balance.dehydrationDeathGH)) {
                    KillMover(m, i);
                    EventLog("%s (#%d) died of dehydration (timer=%.1fs)", MoverDisplayName(i), i, m->dehydrationTimer);
                    TraceLog(LOG_WARNING, "%s (#%d) died of dehydration", MoverDisplayName(i), i);
                    AddMessage("Your mover died of thirst.", RED);
                    continue;
                }
            } else {
                m->dehydrationTimer = 0.0f;
            }
        } else {
            m->thirst = 1.0f;
            m->dehydrationTimer = 0.0f;
        }

        // Drain bladder
        if (bladderEnabled) {
            m->bladder -= RatePerGameSecond(balance.bladderDrainPerGH) * dt;
            if (m->bladder < 0.0f) m->bladder = 0.0f;
        } else {
            m->bladder = 1.0f;
        }

        // Drain energy
        if (energyEnabled) {
            if (m->freetimeState != FREETIME_RESTING) {
                m->energy -= RatePerGameSecond(MoverEnergyDrainPerGH(i)) * dt;
                if (m->energy < 0.0f) m->energy = 0.0f;
            }
        } else {
            m->energy = 1.0f;
        }

        // Update body temperature
        if (bodyTempEnabled) {
            int cx = (int)(m->x / CELL_SIZE);
            int cy = (int)(m->y / CELL_SIZE);
            int cz = (int)m->z;
            float cellTemp = (float)GetTemperature(cx, cy, cz);
            bool exposed = IsExposedToSky(cx, cy, cz);
            float effectiveAmbient = GetWindChillTemp(cellTemp, weatherState.windStrength, exposed);
            // Radiant heat from a grate, barrel or fire right there beats cold air
            float felt = (float)FeltHeatAt(cx, cy, cz);
            if (felt > 0.0f && felt > effectiveAmbient) effectiveAmbient = felt;
            // Baseline body heat (even starving bodies generate some warmth)
            // plus hunger-scaled metabolic bonus on top
            float baseHeat = balance.baseMetabolicHeat;
            float hungerHeat = balance.metabolicHeatBonus * m->hunger;
            float metaboTarget = effectiveAmbient + baseHeat + hungerHeat;
            if (metaboTarget > balance.bodyTempNormal) metaboTarget = balance.bodyTempNormal;
            if (metaboTarget > effectiveAmbient) effectiveAmbient = metaboTarget;

            float diff = effectiveAmbient - m->bodyTemp;
            float rate = (diff > 0) ? balance.bodyTempWarmingRatePerGH : balance.bodyTempCoolingRatePerGH;
            // Clothing slows heat loss (cooling only)
            if (diff < 0 && m->equippedClothing >= 0 && m->equippedClothing < MAX_ITEMS
                && items[m->equippedClothing].active) {
                float reduction = GetClothingCoolingReduction(items[m->equippedClothing].type);
                rate *= (1.0f - reduction);
            }
            float maxChange = RatePerGameSecond(rate) * dt;
            if (diff > 0) {
                m->bodyTemp += (diff < maxChange) ? diff : maxChange;
            } else if (diff < 0) {
                m->bodyTemp += (diff > -maxChange) ? diff : -maxChange;
            }
            if (m->bodyTemp < 20.0f) m->bodyTemp = 20.0f;
            if (m->bodyTemp > 42.0f) m->bodyTemp = 42.0f;

            // Hypothermia death (survival mode only)
            if (m->bodyTemp < balance.severeColdThreshold && gameMode == GAME_MODE_SURVIVAL) {
                m->hypothermiaTimer += dt;
                if (m->hypothermiaTimer >= GameHoursToGameSeconds(balance.hypothermiaDeathGH)) {
                    KillMover(m, i);
                    EventLog("%s (#%d) died of hypothermia (bodyTemp=%.1f)", MoverDisplayName(i), i, m->bodyTemp);
                    TraceLog(LOG_WARNING, "%s (#%d) died of hypothermia", MoverDisplayName(i), i);
                    AddMessage("Your mover froze to death.", RED);
                    continue;
                }
            } else {
                m->hypothermiaTimer = 0.0f;
            }
        } else {
            m->bodyTemp = balance.bodyTempNormal;
            m->hypothermiaTimer = 0.0f;
        }

        // Sync equipped tool position with mover
        if (m->equippedTool >= 0 && items[m->equippedTool].active) {
            items[m->equippedTool].x = m->x;
            items[m->equippedTool].y = m->y;
            items[m->equippedTool].z = m->z;
        }
        MoverSyncInventory(i);   // held and worn items too

        // Tick search cooldown
        if (m->needSearchCooldown > 0.0f) {
            m->needSearchCooldown -= dt;
            if (m->needSearchCooldown < 0.0f) m->needSearchCooldown = 0.0f;
        }
    }
}

void PushMoversOutOfCell(int x, int y, int z) {
    int dx[] = {0, 0, -1, 1};
    int dy[] = {-1, 1, 0, 0};
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active) continue;
        int mx = (int)(m->x / CELL_SIZE);
        int my = (int)(m->y / CELL_SIZE);
        int mz = (int)m->z;
        if (mx == x && my == y && mz == z) {
            for (int d = 0; d < 4; d++) {
                int nx = x + dx[d];
                int ny = y + dy[d];
                if (IsCellWalkableAt(z, ny, nx)) {
                    m->x = nx * CELL_SIZE + CELL_SIZE * 0.5f;
                    m->y = ny * CELL_SIZE + CELL_SIZE * 0.5f;
                    m->needsRepath = true;
                    break;
                }
            }
        }
    }
}

// Does walking straight from cell a to cell b (same level) cross cell (x, y)? Movers
// walk string-pulled paths as straight lines between the stored points, so a cell
// between two points is on the way without being a point itself. Exact test for a
// line through a unit square, within the segment's box.
static bool SegmentCrossesCell(Point a, Point b, int x, int y) {
    if (x < (a.x < b.x ? a.x : b.x) || x > (a.x > b.x ? a.x : b.x)) return false;
    if (y < (a.y < b.y ? a.y : b.y) || y > (a.y > b.y ? a.y : b.y)) return false;
    long dx = b.x - a.x, dy = b.y - a.y;
    long cross = (long)(x - a.x) * dy - (long)(y - a.y) * dx;
    if (cross < 0) cross = -cross;
    return 2 * cross <= labs(dx) + labs(dy);
}

void InvalidatePathsThroughCell(int x, int y, int z) {
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active) continue;
        if (m->pathLength == 0 || m->pathIndex < 0) continue;
        
        // Any remaining point of the path, or the straight walk between two of them
        // (from where the mover is now to its next point, then point to point)
        Point prev = {(int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), (int)m->z};
        for (int j = m->pathIndex; j >= 0; j--) {
            Point p = moverPaths[i][j];
            bool hit = (p.x == x && p.y == y && p.z == z) ||
                       (p.z == z && prev.z == z && SegmentCrossesCell(prev, p, x, y));
            if (hit) {
                m->needsRepath = true;
                break;
            }
            prev = p;
        }
    }
}

// Assign a new random goal to a mover and compute path
static void AssignNewMoverGoal(Mover* m) {
    Point newGoal;
    int cx = (int)(m->x / CELL_SIZE);
    int cy = (int)(m->y / CELL_SIZE);
    int cz = (int)m->z;

    // TODO: GetRandomReachableCell(cx, cy, cz) respects walls/rooms but disabled for testing
    bool hasZConnections = (ladderLinkCount > 0 || rampCount > 0);
    int sgx, sgy, sgz;
    if (moverGoalPicker && moverGoalPicker((int)(m - movers), &newGoal)) {
        // scenario-chosen goal
    } else if (NoticeSocialWanderGoal((int)(m - movers), &sgx, &sgy, &sgz)) {
        newGoal = (Point){sgx, sgy, sgz};   // near someone it likes (notice.c)
    } else if (MoverWanderLocal()) {
        // big map: cross-map paths cost tens of ms each, wander nearby instead
        newGoal = GetRandomGoalNear((Point){cx, cy, cz}, moverWanderRadius,
                                    preferDifferentZ && gridDepth > 1 && hasZConnections);
    } else if (preferDifferentZ && gridDepth > 1 && hasZConnections) {
        newGoal = GetRandomWalkableCellDifferentZ(cz);
    } else {
        newGoal = GetRandomWalkableCellOnZ(cz);
    }
    // Not near someone it dislikes (notice.c): try a couple of other random goals
    for (int retry = 0; retry < 3 && NoticeGoalNearDisliked((int)(m - movers), newGoal.x, newGoal.y, newGoal.z); retry++) {
        if (MoverWanderLocal()) newGoal = GetRandomGoalNear((Point){cx, cy, cz}, moverWanderRadius, false);
        else newGoal = GetRandomWalkableCellOnZ(cz);
    }
    // Not in a home that isn't its own (places.h): another random goal, else stay put
    for (int retry = 0; retry < 4 && !MayEnter((int)(m - movers), newGoal.x, newGoal.y, newGoal.z); retry++) {
        newGoal = MoverWanderLocal() ? GetRandomGoalNear((Point){cx, cy, cz}, moverWanderRadius, false)
                                     : GetRandomWalkableCellOnZ(cz);
        if (retry == 3 && !MayEnter((int)(m - movers), newGoal.x, newGoal.y, newGoal.z)) newGoal = (Point){cx, cy, cz};
    }
    if (newGoal.x < 0 || newGoal.y < 0) {   // nowhere to wander to (the helpers found no cell): stay put
        m->goal = (Point){cx, cy, cz};
        m->pathLength = 0;
        m->pathIndex = -1;
        moverRouteLen[m - movers] = 0;
        m->needsRepath = false;
        return;   // (the caller waits a while before trying again)
    }
    m->goal = newGoal;

    int currentX = (int)(m->x / CELL_SIZE);
    int currentY = (int)(m->y / CELL_SIZE);
    int currentZ = (int)m->z;
    Point start = {currentX, currentY, currentZ};

    // HPA* has native ramp support via RampLink edges
    PathAlgorithm algo = moverPathAlgorithm;

    (void)algo;
    int moverIdx = (int)(m - movers);
    if (pathExploredThisTick >= REPATH_EXPLORE_BUDGET) {
        // this tick's path budget is spent: the repath queue plans it in a later tick
        m->pathLength = 0;
        m->pathIndex = -1;
        moverRouteLen[moverIdx] = 0;
        m->needsRepath = true;
        return;
    }
    MoverPlanPath(moverIdx, start, newGoal);
    m->needsRepath = false;
    if (m->pathLength > 0) MaybeTakeTrain(moverIdx);   // a far goal may be quicker by train
    if (m->pathLength > 0) WideRideMaybeTake(moverIdx);   // ... or by 2-wide cart (widetrack.h)
}

// Walking to something a need wants (food, a bed, a toilet, ...): it keeps its goal, so a
// cleared path must be planned again (nothing else gives it a new one)
static bool MoverWalkingToNeed(const Mover* m) {
    switch (m->freetimeState) {
        case FREETIME_SEEKING_FOOD: case FREETIME_SEEKING_REST: case FREETIME_SEEKING_WARMTH:
        case FREETIME_SEEKING_DRINK: case FREETIME_SEEKING_NATURAL_WATER:
        case FREETIME_SEEKING_TOILET: case FREETIME_SEEKING_BUSH: case FREETIME_SEEKING_TAP:
        case FREETIME_SEEKING_FORAGE: case FREETIME_SEEKING_BIN: case FREETIME_SEEKING_SCROUNGE:
        case FREETIME_FETCHING_OWN:
            return true;
        default:
            return false;
    }
}

// Blocked = it has somewhere to go (a job, a need, a path) and isn't there, yet hasn't moved for
// STUCK_REPATH_TIME. Movers sitting, sleeping, drinking or idle have no path and are not blocked
// (the old "N movers blocked" message counted every pathless mover: 26 in a quiet town).
bool MoverLooksBlocked(int moverIdx) {
    const Mover* m = &movers[moverIdx];
    if (!m->active) return false;
    bool wantsToGo = m->currentJobId >= 0 || MoverWalkingToNeed(m) || m->pathLength > 0;
    if (!wantsToGo) return false;
    int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE), cz = (int)m->z;
    if (m->goal.x == cx && m->goal.y == cy && m->goal.z == cz) return false;   // there: working / using it
    if (MoverYieldingFor(moverIdx) >= 0 || MoverHeldByTransit(moverIdx)) return false;   // waiting on purpose
    return m->timeWithoutProgress > STUCK_REPATH_TIME;
}

int CountBlockedMovers(void) {
    int n = 0;
    for (int i = 0; i < moverCount; i++) if (MoverLooksBlocked(i)) n++;
    return n;
}

void UpdateMovers(void) {
    float dt = gameDeltaTime;  // Use game time so movers scale with gameSpeed
    float dayLengthSpeedScale = 60.0f / dayLength;  // Normalize movement per game-hour
    
    // Phase 1: LOS checks (optionally staggered - each mover checks every 3 frames)
    PROFILE_BEGIN(LOS);
    for (int i = 0; i < moverCount; i++) {
        // Stagger: each mover checks on a different frame (if enabled)
        if (useStaggeredUpdates && (currentTick % 3) != (i % 3)) continue;
        
        Mover* m = &movers[i];
        if (!m->active || m->needsRepath) continue;
        if (m->pathIndex < 0 || m->pathLength == 0) continue;
        
        int currentX = (int)(m->x / CELL_SIZE);
        int currentY = (int)(m->y / CELL_SIZE);
        int currentZ = (int)m->z;
        
        // Skip movers in non-walkable positions (handled in phase 3)
        // In DF mode, air cells above solid ARE walkable, so check walkability
        if (!IsCellWalkableAt(currentZ, currentY, currentX)) continue;
        
        Point target = moverPaths[i][m->pathIndex];
        if (target.z == currentZ) {
            if (!HasLineOfSightLenient(currentX, currentY, target.x, target.y, currentZ)) {
                m->needsRepath = true;
            }
        } else {
            // Z-transition: check if next waypoint after z-trans is reachable
            // This is needed for ramp transitions where we can't do LOS at current z
            TraceLog(LOG_DEBUG, "Mover %d: z-trans path, cur=(%d,%d,z%d) target=(%d,%d,z%d)", 
                     i, currentX, currentY, currentZ, target.x, target.y, target.z);
        }
    }
    PROFILE_END(LOS);
    
    // Phase 2: Avoidance computation (just compute, don't move yet)
    // Only recompute every 3 frames per mover, staggered by mover index
    static Vec2 avoidVectors[MAX_MOVERS];
    PROFILE_BEGIN(Avoid);
    if (useMoverAvoidance || useWallRepulsion) {
        for (int i = 0; i < moverCount; i++) {
            Mover* m = &movers[i];
            
            if (!m->active || m->needsRepath) {
                avoidVectors[i] = (Vec2){0, 0};
                continue;
            }
            if ((m->pathIndex < 0 || m->pathLength == 0) &&
                !(m->transportState == TRANSPORT_WAITING && !trainQueueEnabled)) {
                avoidVectors[i] = (Vec2){0, 0};
                continue;
            }
            
            // Stagger: each mover recomputes on a different frame (based on index, if enabled)
            if (!useStaggeredUpdates || (currentTick % 3) == (i % 3)) {
                // Recompute and cache
                Vec2 avoid = {0, 0};
                if (useMoverAvoidance) {
                    avoid = ComputeMoverAvoidance(i);
                    int moverZ = (int)m->z;
                    if (useDirectionalAvoidance) {
                        avoid = FilterAvoidanceByWalls(m->x, m->y, moverZ, avoid);
                    }
                }
                if (useWallRepulsion) {
                    Vec2 wallRepel = ComputeWallRepulsion(m->x, m->y, (int)m->z);
                    avoid.x += wallRepel.x * wallRepulsionStrength;
                    avoid.y += wallRepel.y * wallRepulsionStrength;
                }
                m->avoidX = avoid.x;
                m->avoidY = avoid.y;
            }
            
            // Use cached value
            avoidVectors[i] = (Vec2){m->avoidX, m->avoidY};
        }
    }
    PROFILE_END(Avoid);
    
    // Phase 3: Movement (all the rest)
    PROFILE_BEGIN(Move);
    if (useSingleFileLadders) LaddersUpdate(dt);
    ElevatorsUpdate(dt);
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        moverYielding[i] = false;
        if (!m->active) continue;
        if (ElevatorRiderTick(i, dt)) continue;   // in an elevator car: it carries the mover
        if (ElevatorQueueTick(i, dt)) continue;   // in the line at an elevator door
        if (ExplosionMoverTick(i, dt)) continue;  // knocked back by a blast, dazed (explosion.c)
        if (TalkMoverTick(i, dt)) continue;       // standing in a conversation (talk.c)
        if (ChaseMoverTick(i, dt)) continue;      // tag: "it" counting to three (chase.c)
        
        // Decrement fall timer for visual feedback
        if (moverNodTimer[i] > 0.0f) moverNodTimer[i] -= dt;
        if (moverThanksTimer[i] > 0.0f) moverThanksTimer[i] -= dt;
        if (m->fallTimer > 0) {
            m->fallTimer -= dt;
        }
        
        int currentX = (int)(m->x / CELL_SIZE);
        int currentY = (int)(m->y / CELL_SIZE);
        int currentZ = (int)m->z;

        // Check if mover is in a non-walkable cell
        if (!IsCellWalkableAt(currentZ, currentY, currentX)) {
            if (MoverSwimOut(m, currentX, currentY, currentZ, dt)) continue;   // a swimmer in water
            CellType currentCell = GRID(currentX, currentY, currentZ);
            bool isWorkshopBlock = CELL_FLAGS(currentX, currentY, currentZ) & CELL_FLAG_WORKSHOP_BLOCK;
            
            bool steppedDown = false;   // onto a ramp below: done, not a wall to be pushed out of
            // If it's a non-blocking cell (like air) without workshop flag, try to fall
            if (!CellBlocksMovement(currentCell) && !isWorkshopBlock) {
                // Check if there's a ramp below we can descend to
                // A ramp's exit is a platform only on solid ground: over thawed ice or air
                // (its support gone) the mover falls in and wades out instead of being
                // treated as walled in below.
                bool isRampExit = (currentZ > 0) && HasRampPointingTo(currentX, currentY, currentZ - 1) &&
                                  CellIsSolid(GRID(currentX, currentY, currentZ - 1));
                bool isAboveRamp = (currentZ > 0) && CellIsDirectionalRamp(GRID(currentX, currentY, currentZ - 1));
                
                if (isAboveRamp) {
                    // Descend onto the ramp - NOT a fall, just z-transition
                    m->z = (float)(currentZ - 1);
                    m->needsRepath = true;
                    steppedDown = true;
                    // Don't continue - let them move on the ramp. The wall handling below
                    // must not run for this: it looked for a neighbour at the old level and
                    // pushed the mover sideways, or removed it as walled in when there was
                    // none (air over a valley; frequent at high game speed).
                } else if (!isRampExit) {
                    // Actual fall
                    if (!TryFallToGround(m, currentX, currentY)) {
                        // Couldn't fall - maybe stuck inside solid ground
                        // Try to move up if the cell above is walkable. Frozen in (the water
                        // it waded in froze round it): up through the ice onto its top.
                        int upZ = currentZ + 1;
                        while (upZ < gridDepth && WATER(currentX, currentY, upZ - 1).isFrozen &&
                               WATER(currentX, currentY, upZ).isFrozen) upZ++;
                        if (upZ < gridDepth && IsCellWalkableAt(upZ, currentY, currentX)) {
                            m->z = (float)upZ;
                            m->needsRepath = true;
                        } else {
                            WadeTowardDryCell(m, currentX, currentY, currentZ, dt, false);
                        }
                    }
                    continue;
                }
                // If isRampExit, they're on a valid platform, continue normally
            }
            
            // Check if this is a ramp z-transition: mover is at the exit cell (wall at z)
            // but should transition to z+1 where it's walkable (air above solid)
            int rampX, rampY;
            bool handledByRamp = steppedDown;
            if (!steppedDown && currentZ + 1 < gridDepth && IsCellWalkableAt(currentZ + 1, currentY, currentX) &&
                FindRampPointingTo(currentX, currentY, currentZ, &rampX, &rampY)) {
                // Found a ramp pointing to us - transition to z+1
                m->z = (float)(currentZ + 1);

                handledByRamp = true;
            }
            
            if (handledByRamp) {
                // Successfully transitioned via ramp, continue normal processing
                // (don't push back or set needsRepath)
            } else {
                // It's a blocked structure (wall or workshop) - push to adjacent walkable cell
                int dx[] = {0, 0, -1, 1};
                int dy[] = {-1, 1, 0, 0};
                bool pushed = false;
                for (int d = 0; d < 4; d++) {
                    int nx = currentX + dx[d];
                    int ny = currentY + dy[d];
                    if (IsCellWalkableAt(currentZ, ny, nx)) {
                        m->x = nx * CELL_SIZE + CELL_SIZE * 0.5f;
                        m->y = ny * CELL_SIZE + CELL_SIZE * 0.5f;
                        pushed = true;
                        break;
                    }
                }
                // Flooded rather than walled in (deep water on a ramp that is also a ramp's
                // top comes down this path): wade out instead. Survival seed 6 lost its
                // settler here, asleep on a river-bank ramp when the water rose.
                // No way out seen yet: wait in the water rather than be removed as walled in.
                // Water moves: a pond sloshing round the deep threshold (3 <-> 4 of 7) shows
                // a dry cell again a tick later.
                if (!pushed && WATER(currentX, currentY, currentZ).level > 0) {
                    WadeTowardDryCell(m, currentX, currentY, currentZ, dt, false);
                    m->needsRepath = true;
                    continue;
                }
                if (!pushed) {
                    m->active = false;
                    EventLog("%s (#%d) deactivated: trapped in wall at (%d,%d,%d)", MoverDisplayName(i), i, currentX, currentY, currentZ);
                    TraceLog(LOG_WARNING, "Mover %d deactivated: stuck in blocked cell with no escape", i);
                    AddMessage(TextFormat("Mover %d lost: trapped in wall at (%d,%d,%d)",
                                         i, currentX, currentY, currentZ), RED);
                }
                m->needsRepath = true;
                continue;
            }
        }
        
        // Don't move movers that are waiting for a repath - they'd walk on stale paths
        // But still accumulate stuck time for job stuck detection. Counted in ticks, not game
        // time: the repath queue serves a few movers per tick whatever the game speed, so at
        // 10x a fresh job's first path could take longer than JOB_STUCK_TIME of game time and
        // the job failed before the mover took a step (a town's farms were never tilled).
        if (m->needsRepath) {
            if (m->currentJobId >= 0 && m->pathLength == 0) {
                m->timeWithoutProgress += TICK_DT;
            }
            continue;
        }

        // Clear stale paths on stuck jobless movers. An idle one picks a new goal below; one
        // walking to a need keeps its goal and plans again from here (it stood on a building
        // corner with no path until the need gave up: "had to go in the open").
        if (m->currentJobId < 0 && m->pathLength > 0 && m->timeWithoutProgress > STUCK_REPATH_TIME) {
            ClearMoverPath(i);
            m->timeWithoutProgress = 0.0f;
            if (MoverWalkingToNeed(m)) {
                m->needsRepath = true;
                continue;
            }
        }

        // A train trip under a goal that changed (a job's next step, a need, a new wander goal): on
        // foot, or out of the line, it walks to the new goal instead; riding, it gets off where it planned
        if ((m->transportState == TRANSPORT_WALKING_TO_STATION || m->transportState == TRANSPORT_WAITING) &&
            !PointsEqual(m->goal, m->transportFinalGoal)) {
            MoverAbandonTrain(i, "goal changed");
            continue;
        }

        // Transport: RIDING movers are moved by TrainsTick (on a 2-wide cart's seat: WideTrackTick)
        // — skip all normal movement
        if (m->transportState == TRANSPORT_RIDING || WideRideHolds(i)) {   // (2-wide: in line, stepping, seated)
            m->timeWithoutProgress = 0.0f;
            continue;
        }

        // Transport: WAITING movers mill around on platform using avoidance
        if (m->transportState == TRANSPORT_WAITING) {
            m->timeWithoutProgress = 0.0f;
            // Check timeout
            if (m->transportStation >= 0 && m->transportStation < stationCount) {
                TrainStation* s = &stations[m->transportStation];
                for (int w = 0; w < s->waitingCount; w++) {
                    if (s->waitingMovers[w] == i) {
                        float waited = (float)gameTime - s->waitingSince[w];
                        if (waited > TRANSPORT_WAIT_TIMEOUT * MoverPatience(m)) {
                            // Timeout — abandon transport, walk directly
                            EventLog("Mover %d (%s) transport TIMEOUT at station %d (waited %.1fs)", i, m->name, m->transportStation, waited);
                            TrainsNoteGaveUp(i);   // walk; don't come straight back for a train
                            MoverAbandonTrain(i, "waited too long");
                        }
                        break;
                    }
                }
            }
            if (m->transportStation >= 0 && m->transportStation < stationCount) {
                TrainStation* s = &stations[m->transportStation];
                if (trainQueueEnabled) {
                    // Line in boarding order: the front glides to the boarding spot
                    // (slot 0); everyone else keeps a gap to the one directly ahead,
                    // so the line takes its shape from where people came from (as
                    // at ladders), never stepping onto the track
                    int queueIdx = -1;
                    for (int w = 0; w < s->waitingCount; w++) {
                        if (s->waitingMovers[w] == i) { queueIdx = w; break; }
                    }
                    if (queueIdx == 0) {
                        float targetX, targetY;
                        StationGetQueuePosition(m->transportStation, 0, &targetX, &targetY);
                        float lerpRate = 3.0f;
                        m->x += (targetX - m->x) * lerpRate * dt;
                        m->y += (targetY - m->y) * lerpRate * dt;
                    } else if (queueIdx > 0) {
                        const Mover* ahead = &movers[s->waitingMovers[queueIdx - 1]];
                        float ax = ahead->x - m->x, ay = ahead->y - m->y;
                        float d = sqrtf(ax * ax + ay * ay);
                        const float spacing = CELL_SIZE * 0.6f;
                        float mvx = 0.0f, mvy = 0.0f;
                        float walk = m->speed * dayLengthSpeedScale;
                        if (d > spacing * 1.1f) {                   // catch up
                            float spd = walk * fminf(1.0f, (d - spacing) / (CELL_SIZE * 0.5f));
                            mvx = ax / d * spd;
                            mvy = ay / d * spd;
                        }
                        // Keep apart from everyone waiting here (incl. the one ahead
                        // when too close); waiting movers get no avoidance vectors
                        for (int w = 0; w < s->waitingCount; w++) {
                            int o = s->waitingMovers[w];
                            if (o == i) continue;
                            float ox = m->x - movers[o].x, oy = m->y - movers[o].y;
                            float od = sqrtf(ox * ox + oy * oy);
                            if (od >= spacing * 0.9f) continue;
                            if (od < 0.01f) { ox = (float)((i % 3) - 1) + 0.5f; oy = (float)((i % 2) * 2 - 1); od = sqrtf(ox * ox + oy * oy); }
                            float push = walk * 0.5f * (1.0f - od / (spacing * 0.9f));
                            mvx += ox / od * push;
                            mvy += oy / od * push;
                        }
                        float nx = m->x + mvx * dt, ny = m->y + mvy * dt;
                        int mz = (int)m->z;
                        #define STATION_LINE_OK(px, py) (IsCellWalkableAt(mz, (int)((py) / CELL_SIZE), (int)((px) / CELL_SIZE)) && \
                            GRID((int)((px) / CELL_SIZE), (int)((py) / CELL_SIZE), mz) != CELL_TRACK)
                        if (STATION_LINE_OK(nx, ny)) { m->x = nx; m->y = ny; }
                        else if (STATION_LINE_OK(nx, m->y)) m->x = nx;
                        else if (STATION_LINE_OK(m->x, ny)) m->y = ny;
                        #undef STATION_LINE_OK
                    }
                } else {
                    // Spread-out avoidance: gentle tether to platform center
                    float platCX = s->platX * CELL_SIZE + CELL_SIZE * 0.5f;
                    float platCY = s->platY * CELL_SIZE + CELL_SIZE * 0.5f;
                    float tetherX = (platCX - m->x) * 0.5f;
                    float tetherY = (platCY - m->y) * 0.5f;
                    float ax = avoidVectors[i].x * m->speed * 0.8f;
                    float ay = avoidVectors[i].y * m->speed * 0.8f;
                    float newX = m->x + (tetherX + ax) * dt;
                    float newY = m->y + (tetherY + ay) * dt;
                    float minX = s->platX * CELL_SIZE + CELL_SIZE * 0.1f;
                    float maxX = (s->platX + 1) * CELL_SIZE - CELL_SIZE * 0.1f;
                    float minY = s->platY * CELL_SIZE + CELL_SIZE * 0.1f;
                    float maxY = (s->platY + 1) * CELL_SIZE - CELL_SIZE * 0.1f;
                    if (newX < minX) newX = minX;
                    if (newX > maxX) newX = maxX;
                    if (newY < minY) newY = minY;
                    if (newY > maxY) newY = maxY;
                    m->x = newX;
                    m->y = newY;
                }
            }
            continue;
        }

        // Handle movers that need a new goal (reached destination or have no path)
        // Coarse path: the window is used up but the route goes on: refine the next legs
        if (m->pathIndex < 0 && m->pathLength > 0) {
            MoverContinueRoute(i);
            if (m->needsRepath) continue;
        }

        if (m->pathIndex < 0 || m->pathLength == 0) {
            // Transport: WALKING_TO_STATION mover arrived at platform → transition to WAITING
            if (m->transportState == TRANSPORT_WALKING_TO_STATION) {
                int stIdx = m->transportStation;
                Point plat;
                if (TrainPathTarget(i, &plat) && (abs(plat.x - currentX) > 1 || abs(plat.y - currentY) > 1 ||
                                                  plat.z != currentZ)) {
                    m->needsRepath = true;   // the path ran out short of the platform: plan there again
                    continue;
                }
                if (stIdx >= 0 && stIdx < stationCount && stations[stIdx].active) {
                    m->transportState = TRANSPORT_WAITING;
                    EventLog("Mover %d (%s) arrived at station %d, now WAITING", i, m->name, stIdx);
                    StationAddWaiter(stIdx, i);
                    // Line mode: stay where it arrived and line up from there (no
                    // teleport to a slot). Spread-out mode: start at the platform centre.
                    if (!trainQueueEnabled) {
                        TrainStation* s = &stations[stIdx];
                        m->x = s->platX * CELL_SIZE + CELL_SIZE * 0.5f;
                        m->y = s->platY * CELL_SIZE + CELL_SIZE * 0.5f;
                    }
                } else {
                    MoverAbandonTrain(i, "the station went");
                }
                continue;
            }

            // On a cart leg (widetrack.h): at the platform it gets in line (WideTrackTick); short of
            // it, plan there again. Not a wanderer's arrival, not a job without a path.
            if (WideRideLeg(i)) {
                int px, py, pz;
                if (WideRidePathTarget(i, &px, &py, &pz) && !(currentX == px && currentY == py && currentZ == pz))
                    m->needsRepath = true;
                continue;
            }

            // The path ran out short of a need's goal (a bed, food): plan again rather than
            // stand there until the need's timeout (saves made before the arrival fix above)
            // (or a path that was cleared while walking to one: saves made before the fix above)
            if (m->freetimeState != FREETIME_NONE && m->currentJobId < 0 &&
                (m->pathLength > 0 || MoverWalkingToNeed(m)) &&
                !PointsEqual(m->goal, (Point){currentX, currentY, currentZ})) {
                m->needsRepath = true;
                continue;
            }

            // Track stuck time for movers with jobs but no path
            // This allows job stuck detection to work (it checks timeWithoutProgress > JOB_STUCK_TIME)
            if (m->currentJobId >= 0) {
                m->timeWithoutProgress += dt;
                // Trigger periodic repaths while stuck
                if (m->timeWithoutProgress > STUCK_REPATH_TIME &&
                    fmodf(m->timeWithoutProgress, STUCK_REPATH_TIME) < dt) {
                    m->needsRepath = true;
                }
            }

            if (HideControls(i)) {
                // hide and seek (chase.c) gives this player its goals
            } else if (endlessMoverMode && m->currentJobId < 0 && m->freetimeState == FREETIME_NONE) {
                // Only assign random goals to idle movers without jobs or active needs
                if (m->repathCooldown > 0) {
                    if (NoticeDislikedClose(i)) {   // someone it dislikes came close: leave now (notice.c)
                        m->repathCooldown = 0;
                        moverWanderRested[i] = true;
                    } else {
                        m->repathCooldown--;
                        continue;
                    }
                }
                // Stand a while at the goal before the next one (setting wanderPause)
                if (moverWanderPause > 0.0f && !moverWanderRested[i]) {
                    moverWanderRested[i] = true;
                    m->repathCooldown = (int)(moverWanderPause * TICK_RATE * GetRandomValue(50, 150) / 100.0f);
                    continue;
                }
                moverWanderRested[i] = false;
                AssignNewMoverGoal(m);
                if (m->pathLength == 0) {
                    // No path found, wait before retrying
                    if (useRandomizedCooldowns) {
                        // Randomize to avoid synchronized retries causing spikes
                        m->repathCooldown = TICK_RATE + GetRandomValue(0, TICK_RATE - 1);
                    } else {
                        // Deterministic for tests
                        m->repathCooldown = REPATH_COOLDOWN_FRAMES;
                    }
                }
            }
            // Endless mode off: an idle mover stays where it is (it used to be removed here, a
            // leftover from the pathfinding demos; a mover you give orders to vanished)
            continue;
        }

        Point target = moverPaths[i][m->pathIndex];

        // Skip if marked for repath (by LOS check in phase 1, or wall-push above)
        if (m->needsRepath) continue;
        float tx = target.x * CELL_SIZE + CELL_SIZE * 0.5f;
        float ty = target.y * CELL_SIZE + CELL_SIZE * 0.5f;

        float dxf = tx - m->x;
        float dyf = ty - m->y;
        float distSq = dxf*dxf + dyf*dyf;
        float dist = distSq * fastInvSqrt(distSq);

        // Effective speed — hoisted so both the climb interpolation and XY movement use it
        float effectiveSpeed;
        {
            int terrainCost = GetCellMoveCost(currentX, currentY, currentZ);
            float terrainSpeedMult = 10.0f / (float)terrainCost;
            // Built stairs (a built ramp) are walked up and down slowly
            if (CellIsDirectionalRamp(GRID(currentX, currentY, currentZ)))
                terrainSpeedMult *= StairsSpeedFactor(currentX, currentY, currentZ, target.z >= currentZ ? 1 : -1);
            // Wading: the current helps downstream and holds you back upstream
            terrainSpeedMult *= WaterCurrentSpeedFactor(currentX, currentY, currentZ, dxf, dyf);

            terrainSpeedMult *= CarriedSpeedFactor(i);   // a job's load + held and worn things (inventory.c)
            if (m->hunger < balance.hungerPenaltyThreshold) {
                float t = m->hunger / balance.hungerPenaltyThreshold;
                float hungerMult = balance.hungerSpeedPenaltyMin + t * (1.0f - balance.hungerSpeedPenaltyMin);
                terrainSpeedMult *= hungerMult;
            }
            if (m->bodyTemp < balance.mildColdThreshold) {
                float range = balance.mildColdThreshold - balance.moderateColdThreshold;
                float t = (m->bodyTemp - balance.moderateColdThreshold) / range;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                float coldMult = balance.coldSpeedPenaltyMin + t * (1.0f - balance.coldSpeedPenaltyMin);
                terrainSpeedMult *= coldMult;
            }
            if (m->bodyTemp > balance.heatThreshold) {
                float range = 42.0f - balance.heatThreshold;
                float t = (42.0f - m->bodyTemp) / range;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                float heatMult = balance.heatSpeedPenaltyMin + t * (1.0f - balance.heatSpeedPenaltyMin);
                terrainSpeedMult *= heatMult;
            }
            effectiveSpeed = m->speed * dayLengthSpeedScale * terrainSpeedMult * TalkWalkSpeedScale(i) * ChaseSpeedScale(i);
        }

        // Waypoint arrival check
        // Original: snap to waypoint when very close (m->speed * dt, ~1.67px)
        // Knot fix: advance to next waypoint at larger radius without snapping position
        // (the step this tick, when that is longer: on a fast path 250 px/s against 200, a
        // mover 101 px from a waypoint at 30x stepped 125 px, past it into a cell it can't
        // stand on, was refused and stood there repathing to the same waypoint for good)
        float arrivalRadius = fmaxf(m->speed * dayLengthSpeedScale, effectiveSpeed) * dt;
        bool shouldSnap = true;

        // The goal itself counts only once the mover is in its cell: from the next cell
        // over, 16 px (and fastInvSqrt's error) used to end the path one cell short, and
        // needs that check the cell (a bed) then waited until their timeout
        bool atGoalWaypoint = PointsEqual(target, m->goal) &&
                              (currentX != target.x || currentY != target.y);
        if (useKnotFix && dist < KNOT_FIX_ARRIVAL_RADIUS && !atGoalWaypoint) {
            arrivalRadius = KNOT_FIX_ARRIVAL_RADIUS;
            shouldSnap = false;
        }
        // At high game speed the radius is many cells (speed * dt: ~10 at 100x) and arriving
        // snaps the mover onto the waypoint: not across a cell it can't stand on. Not arrived
        // then; the step below stops before that cell.
        if (dist < arrivalRadius && target.z == currentZ && useWallSliding &&
            MoverMoveBlocked(currentX, currentY, currentZ, m->x, m->y, tx, ty, NULL, NULL)) {
            arrivalRadius = 0.0f;
        }

        if (dist < arrivalRadius) {
            bool didClimb = false;
            if (fabsf(m->z - (float)target.z) > 0.0001f) {
                // Level the move starts from: mid-climb, z is fractional, and (int)z
                // already equals the target when going DOWN (1.87 -> 1), which used to
                // end descents after one step and leave movers at z = 1.87
                int cellZ = (float)target.z > m->z ? (int)floorf(m->z) : (int)ceilf(m->z - 0.0001f);
                bool isLadderTransition = IsLadderCell(GRID(target.x, target.y, cellZ)) &&
                                          IsLadderCell(GRID(target.x, target.y, target.z));
                // Elevator shaft: wait for the car on this level, board it (it carries the
                // mover from the next tick on). Without a car (none found) climb like a ladder.
                if (CellIsShaft(GRID(target.x, target.y, cellZ)) && CellIsShaft(GRID(target.x, target.y, target.z))) {
                    if (m->z == (float)cellZ && ElevatorWaitAt(i, target, cellZ)) continue;
                    isLadderTransition = true;
                }

                bool isRampTransition = false;
                if (target.z > cellZ) {
                    // On the ramp up to the target, or already in the target's cell below it.
                    // (Comparing with FindRampPointingTo's one answer missed exits with two
                    // ramps pointing at them: the mover was snapped into the solid cell under
                    // the exit without climbing.)
                    if (RampAtPointsTo(currentX, currentY, cellZ, target.x, target.y) ||
                        (currentX == target.x && currentY == target.y &&
                         HasRampPointingTo(target.x, target.y, cellZ))) {
                        isRampTransition = true;
                    }
                } else {
                    if (CellIsDirectionalRamp(GRID(target.x, target.y, target.z))) {
                        isRampTransition = true;
                    }
                }

                // Single file: don't start up/down a ladder segment someone is on
                // (wait at the foot/top; a started climb reserves it for this tick)
                int segLow = target.z > cellZ ? cellZ : target.z;
                bool startingClimb = isLadderTransition && m->z == (float)cellZ;
                if (startingClimb && useSingleFileLadders &&
                    LadderHoldAtFoot(i, target, segLow, dist, dxf, dyf, effectiveSpeed, dt))
                    continue;   // waiting its turn at the foot (or the top)
                if (isLadderTransition || isRampTransition) {
                    // Lock XY at waypoint and interpolate Z over time
                    m->x = target.x * CELL_SIZE + CELL_SIZE * 0.5f;
                    m->y = target.y * CELL_SIZE + CELL_SIZE * 0.5f;
                    float zDir = (target.z > cellZ) ? 1.0f : -1.0f;
                    float zRate = effectiveSpeed / (float)CELL_SIZE;
                    if (isLadderTransition) zRate *= LadderClimbSpeedFactor();   // climbing is slower than walking
                    // (built stairs: effectiveSpeed is already slowed on the ramp cell)
                    m->z += zDir * zRate * dt;
                    bool zArrived = (zDir > 0.0f) ? (m->z >= (float)target.z)
                                                   : (m->z <= (float)target.z);
                    if (zArrived) {
                        m->z = (float)target.z;
                        m->pathIndex--;
                        m->timeNearWaypoint = 0.0f;
                        if (isLadderTransition) LadderClimbDone(i);
                    }
                    didClimb = true;
                }
            }
            if (!didClimb) {
                if (shouldSnap) {
                    m->x = tx;
                    m->y = ty;
                }
                m->pathIndex--;
                m->timeNearWaypoint = 0.0f;
            }
        } else {
            // Track time near waypoint (for knot detection)
            if (dist < KNOT_NEAR_RADIUS) {
                m->timeNearWaypoint += dt;
            } else {
                m->timeNearWaypoint = 0.0f;  // Reset when far from waypoint
            }
            // A closed door just ahead: stop, open it (a short operate step) and walk on. The door
            // stays open behind it until someone closes it (infrastructure.md: doors don't close
            // by themselves), so smoke, cold and water get through.
            if (target.z == currentZ && dist > 0.001f) {
                float look = CELL_SIZE * 0.6f / dist;
                int ax = (int)((m->x + dxf * look) / CELL_SIZE);
                int ay = (int)((m->y + dyf * look) / CELL_SIZE);
                if (ax >= 0 && ay >= 0 && ax < gridWidth && ay < gridHeight &&
                    (ax != currentX || ay != currentY) && GRID(ax, ay, currentZ) == CELL_DOOR) {
                    moverDoorTime[i] += dt;
                    if (moverDoorTime[i] < doorOpenSeconds) {
                        m->timeWithoutProgress = 0.0f;     // opening a door is not being stuck
                        m->lastX = m->x;
                        m->lastY = m->y;
                        continue;
                    }
                    SetDoorOpen(ax, ay, currentZ, true);
                }
                moverDoorTime[i] = 0.0f;
            }

            // In a ladder line behind someone: line up behind the one ahead
            float followVx = 0.0f, followVy = 0.0f;
            bool lineFollow = useSingleFileLadders && LadderFollowLine(i, effectiveSpeed, &followVx, &followVy);

            // Single-lane passage ahead with oncoming traffic: wait at the entrance
            if (useTunnelYielding && !lineFollow) {
                // The wait clock runs until the mover reaches another cell. (It used to reset
                // whenever the answer was "go" for one tick: in a crowd at a busy gap that
                // flickers, so the timeout never fired and dozens waited at both ends.)
                Point here = {currentX, currentY, currentZ};
                if (moverYieldTime[i] > 0.0f && !PointsEqual(moverYieldCell[i], here)) moverYieldTime[i] = 0.0f;
                float patience = MoverPatience(m);           // Patient waits twice as long, Impatient 0.4x
                float timeout = YIELD_TIMEOUT * patience;
                bool wait = moverYieldTime[i] < timeout && MoverShouldYield(i);
                // Polite: someone it let out of the passage hasn't got past it yet -> keep waiting
                // (not the impatient: they squeeze past)
                if (!wait && yieldLetPass && patience >= 1.0f && moverYieldTime[i] > 0.0f && moverYieldTime[i] < timeout) {
                    int j = moverYieldFor[i];
                    if (j >= 0 && j < moverCount && movers[j].active && (int)movers[j].z == currentZ) {
                        float ox = movers[j].x - m->x, oy = movers[j].y - m->y;
                        float ahead = (ox * dxf + oy * dyf) / dist;
                        float lateral = (ox * -dyf + oy * dxf) / dist;   // already beside me: go
                        if (ahead > -CELL_SIZE * 0.25f && ahead < CELL_SIZE * 1.5f && fabsf(lateral) < CELL_SIZE * 0.6f) {
                            // ...unless it's a crowd: then people squeeze past rather than queue longer
                            int crowd = 0;
                            QueryMoverNeighbors(m->x, m->y, CELL_SIZE * 1.5f, i, CountNeighborCb, &crowd);
                            wait = crowd < (patience > 1.0f ? 6 : 3);   // the patient wait in a crowd too
                        }
                    }
                }
                // The wait is over and the one it waited for is right here: "after you" (a nod), and
                // they smile back
                if (!wait && moverWasYielding[i]) {
                    int j = moverYieldFor[i];
                    if (j >= 0 && j < moverCount && movers[j].active) {
                        float ox = movers[j].x - m->x, oy = movers[j].y - m->y;
                        if (ox * ox + oy * oy < (CELL_SIZE * 2.0f) * (CELL_SIZE * 2.0f)) {
                            moverNodTimer[i] = NOD_TIME;
                            moverThanksTimer[j] = NOD_TIME * 1.5f;
                            RelationAdd(i, j, 1.0f, 1.0f);   // a small kindness, both ways
                            RelationAdd(j, i, 1.0f, 1.0f);
                        }
                    }
                }
                moverWasYielding[i] = wait;
                if (wait) {
                    if (moverYieldTime[i] == 0.0f) moverYieldCell[i] = here;
                    moverYieldTime[i] += dt;
                    moverYielding[i] = true;
                    m->timeWithoutProgress = 0.0f;     // waiting in line is not being stuck
                    m->lastX = m->x;
                    m->lastY = m->y;
                    continue;
                }
            }

            float invDist = 1.0f / dist;

            // Base velocity toward waypoint (effectiveSpeed computed above)
            float vx = lineFollow ? followVx : dxf * invDist * effectiveSpeed;
            float vy = lineFollow ? followVy : dyf * invDist * effectiveSpeed;

            // Social steering, sideways drifts: passing politely (notice.c: someone noticed coming
            // at us), giving a conversation room (talk.c: a talk's circle ahead), keeping away
            // from someone disliked (notice.c)
            if (!lineFollow && target.z == (int)m->z && !ChaseIsPlaying(i)) {   // (not in a game of tag)
                float sideX = 0.0f, sideY = 0.0f, passScale = 1.0f, roomX, roomY;
                bool steer = politePassing &&
                             NoticePassSteer(i, dxf * invDist, dyf * invDist, &sideX, &sideY, &passScale);
                if (TalkGiveRoomSteer(i, dxf * invDist, dyf * invDist, &roomX, &roomY)) {
                    sideX += roomX;
                    sideY += roomY;
                    steer = true;
                }
                if (NoticeAvoidSteer(i, dxf * invDist, dyf * invDist, &roomX, &roomY)) {   // round someone disliked
                    sideX += roomX;
                    sideY += roomY;
                    steer = true;
                }
                if (steer) {
                    // Never drift toward a drop: walls are fine (wall sliding stops it there), but
                    // moving into open air is allowed as a fall, so a drift could push it off an edge
                    float sl = sqrtf(sideX * sideX + sideY * sideY);
                    if (sl > 0.001f) {
                        int px = (int)((m->x + sideX / sl * CELL_SIZE * 0.6f) / CELL_SIZE);
                        int py = (int)((m->y + sideY / sl * CELL_SIZE * 0.6f) / CELL_SIZE);
                        int pz = (int)m->z;
                        if (px < 0 || py < 0 || px >= gridWidth || py >= gridHeight ||
                            (!IsCellWalkableAt(pz, py, px) && !CellBlocksMovement(GRID(px, py, pz))))
                            steer = false;
                    }
                }
                if (steer) {
                    float near = 1.0f;   // ease off close to the waypoint so it can still reach it
                    if (dist < KNOT_FIX_ARRIVAL_RADIUS * 2.0f) {
                        float t = dist / (KNOT_FIX_ARRIVAL_RADIUS * 2.0f);
                        near = t * t;
                    }
                    vx += sideX * effectiveSpeed * passStrength * near;
                    vy += sideY * effectiveSpeed * passStrength * near;
                    float len = sqrtf(vx * vx + vy * vy);
                    float want = effectiveSpeed * passScale;
                    if (len > 0.001f) { vx *= want / len; vy *= want / len; }
                }
            }
            
            // Apply precomputed avoidance from phase 2
            if (useMoverAvoidance || useWallRepulsion) {
                float avoidScale = m->speed * dayLengthSpeedScale * avoidStrengthOpen;
                
                // Knot fix: reduce avoidance near waypoint so mover can reach it
                if (useKnotFix && dist < KNOT_FIX_ARRIVAL_RADIUS * 2.0f) {
                    float t = dist / (KNOT_FIX_ARRIVAL_RADIUS * 2.0f);
                    avoidScale *= t * t;
                }
                
                vx += avoidVectors[i].x * avoidScale;
                vy += avoidVectors[i].y * avoidScale;
            }
            
            // Apply movement with wall sliding (but allow falling through air)
            float newX = m->x + vx * dt;
            float newY = m->y + vy * dt;
            int mz = (int)m->z;
            
            // For z-level transitions, check if target cell is a ladder or ramp
            bool targetIsZTransition = (target.z != mz);

            // A long step (high game speed) ends in the first cell on its way a mover can't
            // stand on: the end-cell handling below then meets it as at speed 1 (slide along
            // a wall, fall into a gap). Level changes keep their own rules.
            if (useWallSliding && !targetIsZTransition)
                MoverMoveBlocked(currentX, currentY, mz, m->x, m->y, newX, newY, &newX, &newY);

            if (useWallSliding) {
                int newCellX = (int)(newX / CELL_SIZE);
                int newCellY = (int)(newY / CELL_SIZE);
                
                // Check walkability - for z transitions, also accept ladder/ramp cells. A one-way
                // door is a wall from its wrong side (a push in a crowd can't nudge anyone back
                // over the threshold either)
                bool canMove = IsCellWalkableAt(mz, newCellY, newCellX) &&
                               MoverDoorStepOk(currentX, currentY, newCellX, newCellY, mz);
                
                if (!canMove && targetIsZTransition) {
                    // Moving toward a z-transition cell - check if movement should be allowed
                    
                    // Allow if it's a ladder on target z-level
                    if (IsLadderCell(GRID(newCellX, newCellY, target.z))) {
                        canMove = true;
                    }
                    // Going UP via ramp
                    else if (target.z > mz) {
                        // Check 1: Current cell is a ramp pointing to newCell
                        CellType rampCell = GRID(currentX, currentY, mz);
                        if (CellIsDirectionalRamp(rampCell)) {
                            int highDx, highDy;
                            GetRampHighSideOffset(rampCell, &highDx, &highDy);
                            if (newCellX == currentX + highDx && newCellY == currentY + highDy) {
                                canMove = true;
                            }
                        }
                        // Check 2: newCell is exit with ramp pointing to it (that one can stand
                        // on top of: a wide ramp's neighbour can end under solid ground)
                        if (!canMove && HasRampPointingTo(newCellX, newCellY, mz) &&
                            IsCellWalkableAt(mz + 1, newCellY, newCellX)) {
                            canMove = true;
                        }
                        // Check 3: stepping onto the target's ramp, or on it toward the target.
                        // (It allowed any step while on that ramp: a sideways push off a wide
                        // ramp put movers in the wall beside the exit, and they were removed.)
                        if (!canMove &&
                            (RampAtPointsTo(newCellX, newCellY, mz, target.x, target.y) ||
                             (RampAtPointsTo(currentX, currentY, mz, target.x, target.y) &&
                              ((newCellX == currentX && newCellY == currentY) ||
                               (newCellX == target.x && newCellY == target.y))))) {
                            canMove = true;
                        }
                    }
                    // Going DOWN onto a ramp
                    else if (target.z < mz) {
                        bool rampAtTarget = CellIsDirectionalRamp(GRID(newCellX, newCellY, target.z));
                        bool rampBelow = (mz > 0) && CellIsDirectionalRamp(GRID(newCellX, newCellY, mz-1));
                        if (rampAtTarget || rampBelow) {
                            canMove = true;
                        }
                    }
                }
                
                if (canMove) {
                    // Normal movement
                    m->x = newX;
                    m->y = newY;
                    // Going up a ramp: rise while crossing the ramp cell (level =
                    // progress toward the high side) and reach the new level as we
                    // cross into the exit cell. The cell below the exit is solid;
                    // rising only at the exit's centre put movers inside it.
                    if (targetIsZTransition && target.z == mz + 1) {
                        if (newCellX == target.x && newCellY == target.y && HasRampPointingTo(target.x, target.y, mz)) {
                            m->z = (float)target.z;
                        } else if (CellIsDirectionalRamp(GRID(newCellX, newCellY, mz))) {
                            int hdx, hdy;
                            GetRampHighSideOffset(GRID(newCellX, newCellY, mz), &hdx, &hdy);
                            if (newCellX + hdx == target.x && newCellY + hdy == target.y) {
                                float cx = newCellX * CELL_SIZE + CELL_SIZE * 0.5f, cy = newCellY * CELL_SIZE + CELL_SIZE * 0.5f;
                                float prog = 0.5f + ((newX - cx) * hdx + (newY - cy) * hdy) / CELL_SIZE;
                                if (prog < 0.0f) prog = 0.0f;
                                if (prog > 0.999f) prog = 0.999f;
                                m->z = (float)mz + prog;
                            }
                        }
                    }
                    // If we're descending onto a ramp, also transition z
                    if (targetIsZTransition && target.z < mz) {
                        bool rampBelow = (mz > 0) && CellIsDirectionalRamp(GRID(newCellX, newCellY, mz-1));
                        if (rampBelow) {
                            m->z = (float)(mz - 1);
                        }
                    }
                } else if (!CellBlocksMovement(GRID(newCellX, newCellY, mz)) &&
                           !IsCellWalkableAt(mz, newCellY, newCellX) &&
                           // Air above a ramp is only a way down when the path goes down:
                           // cutting a corner over a ramp's top on the upper level used to
                           // drop movers back onto the ramp, repath, climb, drop... forever
                           !(mz > 0 && CellIsDirectionalRamp(GRID(newCellX, newCellY, mz-1)) &&
                             target.z >= mz)) {
                    // Moving into non-blocking, non-walkable cell (e.g., air without solid below)
                    // Check if there's a ramp below - if so, this is a ramp descent, not a fall
                    bool hasRampBelow = (mz > 0) && CellIsDirectionalRamp(GRID(newCellX, newCellY, mz-1));
                    m->x = newX;
                    m->y = newY;
                    if (hasRampBelow) {
                        // Ramp descent - transition to ramp z-level without fall penalty
                        m->z = (float)(mz - 1);
                        m->needsRepath = true;
                    } else {
                        // Actual fall - find ground
                        TryFallToGround(m, newCellX, newCellY);
                    }
                } else {
                    // Wall or out of bounds - try sliding
                    int xOnlyCellY = (int)(m->y / CELL_SIZE);
                    int yOnlyCellX = (int)(m->x / CELL_SIZE);
                    bool xOnlyOk = IsCellWalkableAt(mz, xOnlyCellY, newCellX) &&
                                   MoverDoorStepOk(currentX, currentY, newCellX, xOnlyCellY, mz);
                    bool yOnlyOk = IsCellWalkableAt(mz, newCellY, yOnlyCellX) &&
                                   MoverDoorStepOk(currentX, currentY, yOnlyCellX, newCellY, mz);
                    
                    if (xOnlyOk && yOnlyOk) {
                        if (fabsf(vx) > fabsf(vy)) {
                            m->x = newX;
                        } else {
                            m->y = newY;
                        }
                    } else if (xOnlyOk) {
                        m->x = newX;
                    } else if (yOnlyOk) {
                        m->y = newY;
                    }
                }
            } else {
                m->x = newX;
                m->y = newY;
            }
            
            // Trample ground where mover is standing (creates paths over time)
            int trampleCellX = (int)(m->x / CELL_SIZE);
            int trampleCellY = (int)(m->y / CELL_SIZE);
            int trampleCellZ = (int)m->z;
            TrampleGround(trampleCellX, trampleCellY, trampleCellZ);
            MoverTrackDirt(i, trampleCellX, trampleCellY, trampleCellZ);

            // Fog of war: reveal around mover when entering a new cell
            if (trampleCellX != currentX || trampleCellY != currentY || trampleCellZ != currentZ) {
                RevealAroundPoint(trampleCellX, trampleCellY, trampleCellZ, balance.moverVisionRadius);
            }
            
            // Track progress for stuck detection
            float dx = m->x - m->lastX;
            float dy = m->y - m->lastY;
            float movedDistSq = dx * dx + dy * dy;
            
            if (movedDistSq >= STUCK_MIN_DISTANCE * STUCK_MIN_DISTANCE) {
                // Made progress, reset timer and update last position
                m->timeWithoutProgress = 0.0f;
                m->lastX = m->x;
                m->lastY = m->y;
            } else {
                // No significant movement, accumulate stuck time
                m->timeWithoutProgress += dt;
                
                // If stuck too long, trigger repath
                // Note: we don't reset timeWithoutProgress here - it gets reset only
                // when the mover actually makes progress. This allows job stuck
                // detection to work properly (it checks timeWithoutProgress > JOB_STUCK_TIME).
                if (m->timeWithoutProgress > STUCK_REPATH_TIME && 
                    fmodf(m->timeWithoutProgress, STUCK_REPATH_TIME) < dt) {
                    // Trigger repath periodically while stuck (every STUCK_REPATH_TIME seconds)
                    m->needsRepath = true;
                    m->lastX = m->x;
                    m->lastY = m->y;
                }
            }
        }
    }
    PROFILE_END(Move);
}

// After a mover got a walking path: take the train instead if ShouldUseTrain
// says so (it picks the entry/exit stations): remember the real goal and walk to
// the entry platform first.
// Transit legs (1-wide train, 2-wide cart): the mover keeps its goal; only its path leads to the
// platform, and while it waits or rides it doesn't walk and its job / need waits (jobs.c, needs.c).
bool MoverOnTransitLeg(int i) {
    return movers[i].transportState != TRANSPORT_NONE || WideRideLeg(i);
}

bool MoverHeldByTransit(int i) {
    int ts = movers[i].transportState;
    return ts == TRANSPORT_WAITING || ts == TRANSPORT_RIDING || WideRideHolds(i);
}

// Walking to a train station: the platform cell its path leads to
static bool TrainPathTarget(int i, Point* p) {
    const Mover* m = &movers[i];
    if (m->transportState != TRANSPORT_WALKING_TO_STATION) return false;
    int st = m->transportStation;
    if (st < 0 || st >= stationCount || !stations[st].active) return false;
    int px, py;
    GetNearestPlatformCell(st, (int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), &px, &py);
    *p = (Point){ px, py, stations[st].z };
    return true;
}

// Walk after all (the goal it kept): out of the station's line, plan to the goal
static void MoverAbandonTrain(int i, const char* why) {
    Mover* m = &movers[i];
    if (m->transportState == TRANSPORT_WAITING && m->transportStation >= 0) StationRemoveWaiter(m->transportStation, i);
    EventLog("Mover %d (%s) gives up on the train (%s)", i, m->name, why);
    m->transportState = TRANSPORT_NONE;
    m->transportStation = -1;
    m->transportExitStation = -1;
    m->transportTrainIdx = -1;
    m->pathLength = 0;
    m->pathIndex = -1;
    moverRouteLen[i] = 0;
    m->needsRepath = true;
}

static void MaybeTakeTrain(int i) {
    Mover* m = &movers[i];
    if (m->transportState != TRANSPORT_NONE || !ShouldUseTrain(i)) return;
    int entryStation, exitStation;
    TrainChosenStations(&entryStation, &exitStation);
    if (entryStation < 0 || exitStation < 0 || entryStation == exitStation) return;
    // A hauler with an item: leave it at the boarding stop's cargo stockpile if the
    // train will carry it on (freight), instead of riding along
    if (TrainCargoRedirectHaul(i, entryStation)) return;
    TrainNoteDecision(i, entryStation, exitStation);   // stats: train vs walking time
    TrainsMarkPersonalTrip(i, m->currentJobId < 0);
    m->transportFinalGoal = m->goal;   // = its goal, which stays (a goal that changes ends the trip)
    m->transportState = TRANSPORT_WALKING_TO_STATION;
    m->transportStation = entryStation;
    m->transportExitStation = exitStation;
    m->transportTrainIdx = -1;
    EventLog("Mover %d (%s) using train: entry=%d exit=%d, goal=(%d,%d,z%d)",
             i, m->name, entryStation, exitStation,
             m->transportFinalGoal.x, m->transportFinalGoal.y, m->transportFinalGoal.z);
    m->needsRepath = true;   // the repath plans to the platform (TrainPathTarget)
    m->repathCooldown = 0;
}

void ProcessMoverRepaths(void) {
    int repathsThisFrame = 0;
    pathExploredThisTick = 0;   // a new tick's budget (UpdateMovers spends the rest on new goals)
    if (moverCount <= 0) return;
    if (repathCursor >= moverCount) repathCursor = 0;
    int lastServed = -1;

    for (int n = 0; n < moverCount; n++) {
        int i = (repathCursor + n) % moverCount;
        Mover* m = &movers[i];
        if (!m->active || !m->needsRepath) continue;
        if (MoverHeldByTransit(i)) { m->needsRepath = false; continue; }   // in line or riding: no walking

        // Cooldowns tick for every waiting mover, also once this frame's budget is spent
        if (m->repathCooldown > 0) {
            m->repathCooldown--;
            continue;
        }
        if (repathsThisFrame >= MAX_REPATHS_PER_FRAME || pathExploredThisTick >= REPATH_EXPLORE_BUDGET)
            continue;   // served in a later frame (the first is always served)
        lastServed = i;

        int currentX = (int)(m->x / CELL_SIZE);
        int currentY = (int)(m->y / CELL_SIZE);
        int currentZ = (int)m->z;

        Point start = {currentX, currentY, currentZ};
        
        // HPA* now supports ramp links for cross-z paths, no need to force A*
        PathAlgorithm algo = moverPathAlgorithm;
        
        (void)algo;
        // On a transit leg (train, 2-wide cart): the path leads to the platform; the goal stays
        Point target = m->goal;
        int platX, platY, platZ;
        bool toStation = TrainPathTarget(i, &target);
        bool toPlatform = !toStation && WideRidePathTarget(i, &platX, &platY, &platZ);
        if (toPlatform) target = (Point){ platX, platY, platZ };
        double pathStart = GetTime();
        int len = MoverPlanPath(i, start, target);
        double pathTime = (GetTime() - pathStart) * 1000.0;
        if ((toPlatform || toStation) && m->pathLength == 0) {   // can't get to the platform: walk after all
            if (toStation) { TrainsNoteGaveUp(i); MoverAbandonTrain(i, "no way to the station"); }
            else WideRideNoWay(i);
            m->needsRepath = true;
            repathsThisFrame++;
            continue;
        }

        // A* fallback disabled: HPA* handles ramps correctly now.
        // It used to burn 6-14s on large grids confirming unreachable paths (RunAStar had no
        // priority queue). That's fixed — an unreachable 512x512 search is now ~30-50ms —
        // but that's still too costly per failed repath, so it stays off.
        // Re-enable if HPA* misses valid ramp paths (check test_pathfinding.c hpa_fallback).
        // if (len == 0 && algo == PATH_ALGO_HPA && rampCount > 0) {
        //     repathFallbackCount++;
        //     double astarStart = GetTime();
        //     len = FindPath(PATH_ALGO_ASTAR, start, m->goal, tempPath, MAX_PATH);
        //     double astarTime = (GetTime() - astarStart) * 1000.0;
        //     if (astarTime > 50.0) {
        //         TraceLog(LOG_WARNING, "SLOW A* fallback: mover %d, %.1fms, start(%d,%d,z%d)->goal(%d,%d,z%d), len=%d",
        //             i, astarTime, start.x, start.y, start.z, m->goal.x, m->goal.y, m->goal.z, len);
        //     }
        // } else
        if (len > 0) {
            repathHpaSuccessCount++;
        }
        
        if (pathTime > 50.0) {
            TraceLog(LOG_WARNING, "SLOW HPA: mover %d, %.1fms, start(%d,%d,z%d)->goal(%d,%d,z%d), len=%d",
                i, pathTime, start.x, start.y, start.z, m->goal.x, m->goal.y, m->goal.z, len);
        }

        if (m->pathLength == 0) {
            if (moverRepathFails[i] < 255) moverRepathFails[i]++;
            // Repath failed - check if goal cell itself is now a wall. A wanderer (no job,
            // no need) picks a new goal too: retrying one that shares a region but has no
            // path (regions ignore deep water) searched the whole graph every cooldown. A
            // mover walking to food, drink or a bed is not a wanderer: it keeps its goal
            // and the need gives up on its own (a random goal here sent the survival mover
            // wandering in "seeking drink" all day).
            bool wanderer = endlessMoverMode && m->currentJobId < 0 && len == 0 &&
                            m->freetimeState == FREETIME_NONE;
            if (!IsCellWalkableAt(m->goal.z, m->goal.y, m->goal.x) || wanderer) {
                // Goal is unwalkable (wall placed on it)
                // Only assign new random goal if mover has no job and no need - otherwise
                // the job system or the need handles it
                if (m->currentJobId < 0 && m->freetimeState == FREETIME_NONE) {
                    Point oldGoal = m->goal;
                    AssignNewMoverGoal(m);
                    if (m->pathLength > 0) {
                        if (!IsCellWalkableAt(oldGoal.z, oldGoal.y, oldGoal.x))
                            AddMessage(TextFormat("Mover %d: goal (%d,%d) became wall, reassigned",
                                                  i, oldGoal.x, oldGoal.y), ORANGE);
                        m->needsRepath = false;
                        repathsThisFrame++;
                        continue;
                    }
                }
                // Mover has job or new goal unreachable - fall through to retry logic
            }
            
            // Goal is still walkable but path blocked - retry after cooldown
            m->pathIndex = -1;
            m->needsRepath = true;  // Keep trying
            if (useRandomizedCooldowns) {
                m->repathCooldown = TICK_RATE + GetRandomValue(0, TICK_RATE - 1);
            } else {
                m->repathCooldown = REPATH_COOLDOWN_FRAMES;
            }
            repathsThisFrame++;
            continue;
        }

        m->needsRepath = false;
        m->repathCooldown = REPATH_COOLDOWN_FRAMES;
        moverRepathFails[i] = 0;

        // Transport check: after successful pathfind, consider using train (or a 2-wide cart)
        MaybeTakeTrain(i);
        WideRideMaybeTake(i);

        repathsThisFrame++;
    }
    if (lastServed >= 0) repathCursor = lastServed + 1;
}

void TickWithDt(float dt) {
    // Update game time (handles pause)
    if (!UpdateTime(dt)) {
        return;  // Paused - skip simulation
    }
    
    // Update HPA* graph if any chunks are dirty (do this first, before any pathfinding)
    PROFILE_BEGIN(HPA);
    if (moverPathAlgorithm == PATH_ALGO_HPA && hpaNeedsRebuild) {
        UpdateDirtyChunks();
    }
    PROFILE_END(HPA);
    
    // Weather state machine (drives rain, wetness, wind)
    PROFILE_BEGIN(Weather);
    UpdateWeather();
    PROFILE_END(Weather);
    
    // Snow accumulation and melting
    PROFILE_BEGIN(Snow);
    UpdateSnow();
    PROFILE_END(Snow);
    
    // Lightning strikes during thunderstorms
    UpdateLightning(gameDeltaTime);

    // Water simulation
    PROFILE_BEGIN(Water);
    UpdateRain();
    UpdateWater();
    PROFILE_END(Water);
    
    // Fire simulation
    PROFILE_BEGIN(Fire);
    UpdateFire();
    PROFILE_END(Fire);
    
    // Smoke simulation
    PROFILE_BEGIN(Smoke);
    UpdateSmoke();
    PROFILE_END(Smoke);
    
    // Steam simulation
    PROFILE_BEGIN(Steam);
    UpdateSteam();
    PROFILE_END(Steam);
    
    // Temperature simulation
    PROFILE_BEGIN(Temperature);
    FurnitureHeatTick();
    FurnitureFuelTick();   // burning barrels burn down (movers top them up: JOBTYPE_REFUEL)
    UpdateTemperature();
    PROFILE_BEGIN(Freezing);
    UpdateWaterFreezing();
    PROFILE_END(Freezing);
    PROFILE_END(Temperature);
    
    // Ground wear (emergent paths)
    PROFILE_BEGIN(GroundWear);
    UpdateGroundWear();
    PROFILE_END(GroundWear);
    PROFILE_BEGIN(SoilMoisture);
    UpdateSoilMoisture();   // soil dries (moisture.c)
    PROFILE_END(SoilMoisture);

    // Lighting (recompute if terrain changed)
    PROFILE_BEGIN(Lighting);
    UpdateLighting();
    PROFILE_END(Lighting);

    // Room detection (recompute if walls/furniture changed)
    PROFILE_BEGIN(Rooms);
    UpdateRooms();
    PROFILE_END(Rooms);

    // Tree growth
    PROFILE_BEGIN(Trees);
    TreesTick(gameDeltaTime);   // game time: grows faster at 2x..10x like the clock
    PROFILE_END(Trees);
    
    // Plant growth (berry bushes, future crops)
    PROFILE_BEGIN(Plants);
    PlantsTick(gameDeltaTime);   // game time: grows faster at 2x..10x like the clock
    PROFILE_END(Plants);

    // Farm tick (weed accumulation)
    PROFILE_BEGIN(Farm);
    FarmTick(gameDeltaTime);   // game time: grows faster at 2x..10x like the clock
    PROFILE_END(Farm);

    PROFILE_BEGIN(Grid);
    BuildMoverSpatialGrid();
    BuildItemSpatialGrid();
    PROFILE_END(Grid);
    
    PROFILE_BEGIN(Repath);
    ProcessMoverRepaths();
    PROFILE_END(Repath);
    
    UpdateMovers();  // Already profiled internally (LOS, Avoid, Move)
    
    currentTick++;
}

void Tick(void) {
    TickWithDt(TICK_DT);
}

void RunTicks(int count) {
    for (int i = 0; i < count; i++) {
        Tick();
    }
}
