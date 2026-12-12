#ifndef MOVER_H
#define MOVER_H

#include "../world/grid.h"
#include "../world/pathfinding.h"
#include "../simulation/mood.h"
#include <stdbool.h>

// Cell size in pixels (for position calculations)
#define CELL_SIZE 32

// Mover constants
#define MAX_MOVERS 10000
#define MAX_MOVER_PATH 1024
#define MOVER_SPEED 200.0f
#define MAX_REPATHS_PER_FRAME 10
// Abstract nodes the repaths of one frame may explore (~0.7 us each on a 2048 map, so
// ~7 ms): a few cross-map searches would otherwise stall the frame. At least one repath
// is always served. Nodes, not milliseconds, so runs stay reproducible.
#define REPATH_EXPLORE_BUDGET 10000
extern int moverPlanExplored;     // nodes the last MoverPlanPath explored
extern int pathExploredThisTick;  // mover path planning this tick (repaths + new goals)
#define REPATH_COOLDOWN_FRAMES 30

// Spatial grid for neighbor queries (used by avoidance)
// Cell size ~2x AVOID_RADIUS keeps cell count manageable for large worlds
#define MOVER_AVOID_RADIUS 40.0f
#define MOVER_GRID_CELL_SIZE (MOVER_AVOID_RADIUS * 2.0f)  // 80

// Fixed timestep
#define TICK_RATE 60
#define TICK_DT (1.0f / TICK_RATE)

// Mover capabilities - determines what job types a mover can do
typedef struct {
    bool canHaul;       // Can pick up and deliver items
    bool canMine;       // Can dig/mine walls
    bool canBuild;      // Can construct blueprints
    bool canPlant;      // Can plant saplings
    bool canHunt;       // Can hunt animals
} MoverCapabilities;

// Freetime state machine (for autonomous needs like eating/sleeping)
typedef enum {
    FREETIME_NONE,           // No active need — available for jobs
    FREETIME_SEEKING_FOOD,   // Walking to food item
    FREETIME_EATING,         // Consuming food item
    FREETIME_SEEKING_REST,   // Walking to furniture/ground spot
    FREETIME_RESTING,        // Sleeping/sitting, recovering energy
    FREETIME_SEEKING_WARMTH, // Walking to heat source (campfire, etc.)
    FREETIME_WARMING,        // Standing near heat source, warming up
    FREETIME_SEEKING_DRINK,  // Walking to drinkable item
    FREETIME_DRINKING,       // Consuming drinkable item
    FREETIME_SEEKING_NATURAL_WATER, // Walking to natural water cell
    FREETIME_DRINKING_NATURAL,      // Drinking from natural water (slower)
    FREETIME_SEEKING_TOILET,        // Walking to toilet furniture
    FREETIME_USING_TOILET,          // Using toilet (brief timer)
    FREETIME_SEEKING_BUSH,          // Walking to outdoor tree/bush for relief
    FREETIME_USING_BUSH,            // Relieving behind bush (brief timer)
    FREETIME_SEEKING_TAP,           // Walking to a tap (append only: saves store the number)
    FREETIME_DRINKING_TAP,          // Drinking at a tap
    FREETIME_SEEKING_FORAGE,        // Hungry, no food lying around: walking to a ripe berry bush
    FREETIME_FORAGING,              // Picking berries from the bush (then eats them)
    FREETIME_SEEKING_BIN,           // Taking the trash in hand (heldTrash) to a bin
    FREETIME_SEEKING_SCROUNGE,      // Hungry: walking to a trash bin with food in it (bin reserved)
    FREETIME_SCROUNGING,            // Rummaging in the bin (then eats what it found)
    FREETIME_FETCHING_OWN,          // Going back for something it put down for a job (a bag)
    FREETIME_QUEUE,                 // Working through its action queue (action_queue.h): sit-then-eat, ...
    FREETIME_PLAY,                  // In a game (tag, hide and seek, ...: chase.h); leaves it for a need
} FreetimeState;


// Mover struct (no Color - that's raylib specific, for rendering only)
typedef struct Mover {
    float x, y, z;              // z for future multi-level support (always 0 for now)
    Point goal;
    int pathLength;
    int pathIndex;
    bool active;
    bool needsRepath;
    int repathCooldown;
    float speed;
    // Knot detection: time spent near current waypoint without reaching it
    float timeNearWaypoint;
    // Stuck detection: track if mover is making progress
    float lastX, lastY, lastZ;  // Position at last progress check
    float timeWithoutProgress;  // Time since significant movement
    float fallTimer;            // Time since last fall (for visual feedback)
    float workAnimPhase;        // Accumulates real time for work sway/bob animation
    // Hunger / needs
    float hunger;               // 1.0=full, 0.0=starving
    float energy;               // 1.0=rested, 0.0=exhausted
    int freetimeState;          // FreetimeState (int for save compat)
    int needTarget;             // Item index for eating (-1=none)
    float needProgress;         // Eating timer (seconds)
    float needSearchCooldown;   // Cooldown between food searches (seconds)
    float starvationTimer;      // Game-seconds at hunger==0, resets when hunger > 0
    // Thirst
    float thirst;               // 1.0=hydrated, 0.0=severe dehydration
    float dehydrationTimer;     // Game-seconds at thirst==0, resets when thirst > 0
    // Body temperature
    float bodyTemp;             // Celsius, normal 37°C
    float hypothermiaTimer;     // Game-seconds at severe cold, resets when warming
    // Cached avoidance vector (recomputed every N frames)
    float avoidX, avoidY;
    // Job system
    int currentJobId;    // Job pool index, -1 = no job (idle)
    // Diagnostics: what the last job was and how it ended
    int lastJobType;     // JobType enum value
    int lastJobResult;   // 0=DONE, 1=FAIL
    int lastJobTargetX, lastJobTargetY, lastJobTargetZ;  // designation target (-1 if N/A)
    unsigned long lastJobEndTick;
    // Capabilities
    MoverCapabilities capabilities;
    // Tool system
    int equippedTool;    // Item index of carried tool, -1 = none
    // Clothing system
    int equippedClothing; // Item index of worn clothing, -1 = none
    // Identity (F10 Phase 1)
    char name[16];
    uint8_t gender;         // GENDER_MALE=0, GENDER_FEMALE=1
    uint8_t age;            // Cosmetic (50-70)
    uint32_t appearanceSeed;
    bool isDrafted;
    // Mood system
    float mood;                    // -1.0 (miserable) to 1.0 (happy)
    Moodlet moodlets[MAX_MOODLETS]; // active moodlets
    int moodletCount;              // number of active moodlets
    uint8_t traits[MAX_TRAITS];    // TraitType personality traits
    // Transport system (train riding)
    int transportState;        // TransportState (NONE/WALKING/WAITING/RIDING)
    int transportStation;      // Entry station idx, -1 = none
    int transportExitStation;  // Exit station idx, -1 = none
    int transportTrainIdx;     // Train idx when riding, -1 = none
    Point transportFinalGoal;  // Original goal before redirect
    // Bladder (v93+)
    float bladder;              // 1.0=fine, 0.0=desperate
    // Trash in hand (v104+): what the last meal/drink left behind, on its way to a bin. Not an
    // item yet: it becomes one in the bin or on the ground (ITEM_NONE = hands free)
    int heldTrash;
    // Inventory (v106+, inventory.c): what is held and worn on the back (item indices, -1 =
    // free). A two-handed item sits in both hands. The body slot is equippedClothing.
    int hands[2];
    int wornBack;
    // Put down for a job (v109+, inventory.c MoverMakeHandsFor): still its own, reserved,
    // fetched once no job comes. -1 = none
    int setAside[2];
} Mover;

// Stuck detection thresholds
#define STUCK_CHECK_INTERVAL 0.5f    // How often to check for progress (seconds)
#define STUCK_MIN_DISTANCE 1.0f      // Minimum distance to count as "progress"
#define STUCK_REPATH_TIME 2.0f       // Repath after this many seconds without progress

// Threshold for detecting "stuck" movers (knot issue)
#define KNOT_NEAR_RADIUS 30.0f      // Distance to be considered "near" waypoint
#define KNOT_STUCK_TIME 1.5f        // Seconds near waypoint before flagged as stuck

// Knot fix: larger waypoint arrival radius (Option 2 from knot-issue.md)
#define KNOT_FIX_ARRIVAL_RADIUS 16.0f  // Advance to next waypoint when within this distance
extern bool useKnotFix;                 // Toggle for knot fix

// Wall repulsion: push movers away from walls to prevent wall clipping
#define WALL_REPULSION_RADIUS 24.0f    // Distance at which wall repulsion starts
extern bool useWallRepulsion;           // Toggle for wall repulsion
extern float wallRepulsionStrength;     // Strength of wall repulsion force

// Wall sliding: slide along walls instead of penetrating them
extern bool useWallSliding;             // Toggle for wall sliding

// Globals
extern Mover movers[MAX_MOVERS];
extern Point moverPaths[MAX_MOVERS][MAX_MOVER_PATH];

// Coarse paths (useCoarsePaths in pathfinding.h): for HPA* paths, moverPaths holds only
// the next cells (a window of a few legs); the rest of the route is waypoints (chunk-
// border, ladder and ramp entrances), refined leg by leg as the mover walks. No length
// cap, and a dig ahead only changes legs not refined yet. Not saved: after a load the
// mover walks its window, then plans again.
#define MAX_MOVER_ROUTE 256          // waypoints; a longer route is cut short (plans again there)
#define MOVER_WINDOW_CELLS 256       // cells refined ahead at a time (<= MAX_MOVER_PATH)
extern Point moverRoutes[MAX_MOVERS][MAX_MOVER_ROUTE];   // start-first
extern int moverRouteLen[MAX_MOVERS], moverRouteNext[MAX_MOVERS];   // next = next waypoint to refine
// Repaths in a row that found no path to the mover's goal (0 after one that did; not
// saved). A need's seek reads it to give up at once on a target with no way to it.
extern unsigned char moverRepathFails[MAX_MOVERS];
bool MoverRefillRouteNow(int i);   // elevators.c: refine the next route legs now
int MoverPlanPath(int moverIdx, Point start, Point goal);   // sets the mover's path; its length, 0 = none
float MoverRouteCellsLeft(int moverIdx);   // octile cells of the route beyond the window (trip estimates)
extern int moverCount;
extern unsigned long currentTick;
extern bool useStringPulling;
extern bool endlessMoverMode;
extern bool useMoverAvoidance;
extern bool preferDifferentZ;  // When true, movers prefer goals on different z-levels
extern float moverWanderPause;  // seconds a wanderer stands at its goal before the next (0 = none)
extern int moverWanderRadius;  // wandering/spawned movers: goals within this many cells (0 = anywhere)
// The wander radius applies (it doesn't cover the whole map)
static inline bool MoverWanderLocal(void) {
    return moverWanderRadius > 0 && (moverWanderRadius < gridWidth || moverWanderRadius < gridHeight);
}
extern bool allowFallingFromAvoidance;  // When true, avoidance can push movers into air (they will fall)
extern PathAlgorithm moverPathAlgorithm;  // Algorithm used for mover pathfinding (default: HPA*)

// Core functions
void InitMover(Mover* m, float x, float y, float z, Point goal, float speed);
void InitMoverWithPath(Mover* m, float x, float y, float z, Point goal, float speed, Point* pathArr, int pathLen);
void UpdateMovers(void);
void ProcessMoverRepaths(void);
void Tick(void);
void TickWithDt(float dt);  // Tick with custom delta time (for variable timestep)
void RunTicks(int count);
void ClearMovers(void);

// Hunger/needs tick (drain hunger, tick cooldowns)
void NeedsTick(void);

// Utility
int CountActiveMovers(void);
bool HasLineOfSight(int x0, int y0, int x1, int y1, int z);
void StringPullPath(Point* pathArr, int* pathLen);

// Spatial grid for neighbor queries
typedef struct {
    int* cellCounts;    // Number of movers per cell
    int* cellStarts;    // Prefix sum: start index for each cell in moverIndices
    int* moverIndices;  // Mover indices sorted by cell
    int gridW, gridH;   // Grid dimensions in cells
    int cellCount;      // Total cells (gridW * gridH)
    float invCellSize;  // 1.0 / MOVER_GRID_CELL_SIZE for fast division
} MoverSpatialGrid;

extern MoverSpatialGrid moverGrid;

void InitMoverSpatialGrid(int worldPixelWidth, int worldPixelHeight);
void FreeMoverSpatialGrid(void);
void BuildMoverSpatialGrid(void);

// Query: calls callback for each mover within radius of (x, y), excluding excludeIndex
// Returns number of neighbors found
typedef void (*MoverNeighborCallback)(int moverIndex, float distSq, void* userData);
int QueryMoverNeighbors(float x, float y, float radius, int excludeIndex,
                        MoverNeighborCallback callback, void* userData);

// Check if mover is in open area (3x3 grid cells around it are all walkable)
// Returns true if full avoidance is safe, false if near walls
bool IsMoverInOpenArea(float x, float y, int z);

// Vec2 for avoidance calculations
typedef struct {
    float x, y;
} Vec2;

// Check clearance in a specific direction (for directional avoidance)
// Returns true if the cells in that direction are walkable
// dir: 0=up, 1=right, 2=down, 3=left
bool HasClearanceInDirection(float x, float y, int z, int dir);

// Filter avoidance vector based on directional clearance
// Reduces or zeroes components that would push toward walls
Vec2 FilterAvoidanceByWalls(float x, float y, int z, Vec2 avoidance);

// Avoidance settings
#define AVOID_MAX_NEIGHBORS  10
#define AVOID_MAX_SCAN       48

extern float avoidStrengthOpen;    // Avoidance strength in open areas
extern float avoidStrengthClosed;  // Avoidance strength near walls
extern bool useDirectionalAvoidance;  // Filter avoidance by wall clearance
extern bool yieldLetPass;            // waiting at a narrow entrance: keep waiting until the one it let out has got past
int MoverYieldingFor(int moverIdx);  // who it is waiting for at a narrow entrance, -1 if not waiting
// Close enough to pick up / eat / drink / use something lying at (x, y) on level z: within
// MOVER_REACH, or anywhere in its cell. Walking ends as soon as the mover is in the goal cell, so
// a thing near one edge can be ~0.9 cells from a mover that came in from the other side; a
// radius alone left it standing there until its seek timed out. Jobs instead step closer
// (TryFinalApproach in jobs.c).
#define MOVER_REACH (CELL_SIZE * 0.75f)
bool MoverCanReach(const Mover* m, float x, float y, int z);
// Wants to be somewhere else (job, need, path) but hasn't moved for STUCK_REPATH_TIME
bool MoverLooksBlocked(int moverIdx);
int CountBlockedMovers(void);
// Transit legs (1-wide train, 2-wide cart): the mover keeps its goal, its path leads to the platform.
// On a leg its walk isn't over (jobs: IsPathExhausted); held (waiting / riding) its job and need wait.
bool MoverOnTransitLeg(int moverIdx);
bool MoverHeldByTransit(int moverIdx);
float MoverYieldWaitTime(int moverIdx);   // seconds it has waited there so far (0 = not waiting)
float MoverNodTime(int moverIdx);         // > 0: nodding "after you" at the one it let through
float MoverThanksTime(int moverIdx);      // > 0: was just let through, smiles back
extern bool useTunnelYielding;       // Wait at 1-wide passages for oncoming movers
extern bool (*moverGoalPicker)(int moverIdx, Point* goal);   // endless-mode goal chooser (scenarios), NULL = random
float MoverPatience(const struct Mover* m);   // wait tolerance in lines: Patient 2x, Impatient 0.4x
void MoverPickNewGoal(struct Mover* m);
float MoverWalkSecondsPerCell(int moverIdx);  // walking pace now (load included)       // endless mode: pick a new goal and path (ladders.c)
#include "ladders.h"                          // single-file ladders: settings + hooks

// Test/debug toggles for deterministic behavior
extern bool useRandomizedCooldowns;   // When true, repath cooldowns are randomized (avoids sync spikes)
extern bool useStaggeredUpdates;      // When true, LOS/avoidance are staggered across frames

// Compute avoidance vector for a mover (boids-style separation)
// Returns a vector pointing away from nearby movers, strength based on proximity
Vec2 ComputeMoverAvoidance(int moverIndex);

// Compute wall repulsion vector (pushes mover away from walls and workshop blocks)
Vec2 ComputeWallRepulsion(float x, float y, int z);

// Mover path state getters/setters (inline for zero overhead)
static inline int GetMoverPathLength(int moverIdx) { return movers[moverIdx].pathLength; }
static inline int GetMoverPathIndex(int moverIdx) { return movers[moverIdx].pathIndex; }
static inline bool GetMoverNeedsRepath(int moverIdx) { return movers[moverIdx].needsRepath; }
static inline void SetMoverNeedsRepath(int moverIdx, bool needsRepath) { movers[moverIdx].needsRepath = needsRepath; }
static inline void ClearMoverPath(int moverIdx) { movers[moverIdx].pathLength = 0; movers[moverIdx].pathIndex = -1; }

// Push all movers out of a cell to nearest walkable neighbor
void PushMoversOutOfCell(int x, int y, int z);

// Invalidate paths of movers whose path goes through a cell
void InvalidatePathsThroughCell(int x, int y, int z);

#endif
