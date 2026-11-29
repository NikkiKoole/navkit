#include "grid.h"
#include "cell_defs.h"
#include "material.h"
#include "pathfinding.h"
#include "pipes.h"
#include "soil_mix.h"
#include "pumps.h"
#include "mechanisms.h"
#include "../entities/widetrack.h"
#include "../simulation/water.h"
#include "../simulation/fire.h"
#include "../core/event_log.h"
#include "../simulation/rooms.h"
#include "../simulation/smoke.h"
#include "../simulation/steam.h"
#include "../simulation/temperature.h"
#include "../simulation/lighting.h"
#include "../entities/places.h"
#include <string.h>
#include <stdio.h>

uint8_t* grid = NULL;   // allocated in grid_layers.c
uint8_t* cellFlags = NULL;   // allocated in grid_layers.c
uint8_t* vegetationGrid = NULL;   // allocated in grid_layers.c
uint8_t* trackConnections = NULL;   // allocated in grid_layers.c
uint8_t* unexploredGrid = NULL;   // allocated in grid_layers.c


// Runtime dimensions - default to max
int gridWidth = MAX_GRID_WIDTH;
int gridHeight = MAX_GRID_HEIGHT;
int gridDepth = MAX_GRID_DEPTH;
int chunkWidth = DEFAULT_CHUNK_SIZE;
int chunkHeight = DEFAULT_CHUNK_SIZE;
int chunksX = MAX_GRID_WIDTH / DEFAULT_CHUNK_SIZE;
int rampCount = 0;
int chunksY = MAX_GRID_HEIGHT / DEFAULT_CHUNK_SIZE;

void InitGridWithSizeAndChunkSize(int width, int height, int chunkW, int chunkH) {
    // Default depth is MAX_GRID_DEPTH on purpose: terrain generators size their
    // heightmaps from gridDepth (e.g. hills: maxHeight = gridDepth - 2 - rand(0..3)),
    // and InitGrid() re-inits through here, so generated worlds rely on 16 levels.
    // Use InitGridWithDimensions() when you want a specific depth.
    InitGridWithDimensions(width, height, MAX_GRID_DEPTH, chunkW, chunkH);
}

// High-water marks for the [MAX_GRID_HEIGHT][MAX_GRID_WIDTH] scratch planes (static arrays):
// columns/rows any map has used, incl. a one-cell margin. Beyond them nothing was written.
static int clearW, clearH;

static void GrowClearRegion(void) {
    int w = gridWidth + 1, h = gridHeight + 1;
    if (w > MAX_GRID_WIDTH) w = MAX_GRID_WIDTH;
    if (h > MAX_GRID_HEIGHT) h = MAX_GRID_HEIGHT;
    if (w > clearW) clearW = w;
    if (h > clearH) clearH = h;
}

#ifdef NAVKIT_CELL_CHECK
// One report per call site; counts total hits. See CELL_AT in grid.h.
int CellIndexChecked(int x, int y, int z, const char* file, int line) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) {
        static const char* seenFile[512];
        static int seenLine[512];
        static int seenCount;
        int known = 0;
        for (int i = 0; i < seenCount; i++) {
            if (seenLine[i] == line && seenFile[i] == file) { known = 1; break; }
        }
        if (!known && seenCount < 512) {
            seenFile[seenCount] = file; seenLine[seenCount] = line; seenCount++;
            fprintf(stderr, "CELLCHECK %s:%d out of range (%d,%d,%d) grid %dx%dx%d\n",
                    file, line, x, y, z, gridWidth, gridHeight, gridDepth);
        }
        // Keep the old behaviour where it was harmless (margin), but never index outside the array.
        if (x < 0 || y < 0 || z < 0 || z >= MAX_GRID_DEPTH ||
            x >= storeChunksX * STORE_CHUNK || y >= storeChunksY * STORE_CHUNK) {
            return (int)(gridLayerCells - 1);
        }
    }
    return CellIndex(x, y, z);
}
#endif

void ClearGridPlane(void* plane, size_t elemSize, int fillByte) {
    GrowClearRegion();
    unsigned char* base = (unsigned char*)plane;
    size_t rowBytes = (size_t)MAX_GRID_WIDTH * elemSize;
    for (int y = 0; y < clearH; y++) {
        memset(base + (size_t)y * rowBytes, fillByte, (size_t)clearW * elemSize);
    }
}

void ClearGridLayer(void* layer, size_t elemSize, int fillByte) {
    size_t bytes = gridLayerCells * elemSize;
    // Zero: give the layer fresh zero pages instead of writing (keeps untouched memory free).
    if (fillByte == 0 && GridLayerZeroFast(layer, bytes)) return;
    memset(layer, fillByte, bytes);
}

void FillGridLayer(void* layer, size_t elemSize, const void* pattern) {
    unsigned char* base = (unsigned char*)layer;
    for (size_t i = 0; i < gridLayerCells; i++) memcpy(base + i * elemSize, pattern, elemSize);
}

unsigned gridGeneration = 0;   // counts the worlds made (InitGridWithDimensions)

void InitGridWithDimensions(int width, int height, int depth, int chunkW, int chunkH) {
    // Clamp to max dimensions
    if (depth > MAX_GRID_DEPTH) depth = MAX_GRID_DEPTH;
    if (depth < 1) depth = 1;
    if (width > MAX_GRID_WIDTH) width = MAX_GRID_WIDTH;
    if (height > MAX_GRID_HEIGHT) height = MAX_GRID_HEIGHT;
    if (width < 1) width = 1;
    if (height < 1) height = 1;

    // Clamp chunk size
    if (chunkW < 1) chunkW = width;
    if (chunkH < 1) chunkH = height;
    if (chunkW > width) chunkW = width;
    if (chunkH > height) chunkH = height;

    gridWidth = width;
    gridHeight = height;
    gridDepth = depth;
    chunkWidth = chunkW;
    chunkHeight = chunkH;
    chunksX = (gridWidth + chunkWidth - 1) / chunkWidth;   // ceiling division
    chunksY = (gridHeight + chunkHeight - 1) / chunkHeight;
    rampCount = 0;
    gridGeneration++;    // a new world (scenarios.c: a scenario's live hook stops with its world)
    AllocGridLayers();   // layers sized to this map (no-op when the size is unchanged)

    // Clear the grid (all z-levels), cell flags, vegetation, and materials
    CLEAR_GRID_LAYER(cellFlags, 0);
    CLEAR_GRID_LAYER(vegetationGrid, 0);
    CLEAR_GRID_LAYER(unexploredGrid, 0);  // Default: all explored (sandbox)
    SparseLayerClear(&oneWayLayer);
    ClearPlaces();          // a new world has no owners or places (places.h)
    ClearPipes();           // ... and no pipes (pipes.h)
    ClearSoilMixes();       // ... and no soil mixes: every soil its plain row (soil_mix.h)
    ClearPumps();           // ... or pumps (pumps.h)
    ClearMechanisms();      // ... no levers, plates or links (mechanisms.h)
    ClearWideTrack();       // ... and no 2-wide track (widetrack.h, not saved)
    InitMaterials();
    
    for (int z = 0; z < gridDepth; z++) {
        for (int y = 0; y < gridHeight; y++) {
            for (int x = 0; x < gridWidth; x++) {
                // All air (z=0 walkable via implicit bedrock)
                GRID(x, y, z) = CELL_AIR;
            }
        }
    }

    needsRebuild = true;
    NavRegionsInvalidate(NavGame());   // same-size re-init keeps the nav world: drop stale regions
}

void InitGridWithSize(int width, int height) {
    InitGridWithSizeAndChunkSize(width, height, DEFAULT_CHUNK_SIZE, DEFAULT_CHUNK_SIZE);
}

void FillGroundLevel(void) {
    for (int y = 0; y < gridHeight; y++) {
        for (int x = 0; x < gridWidth; x++) {
            GRID(x, y, 0) = CELL_WALL;
            SetWallMaterial(x, y, 0, MAT_DIRT);
            SetWallNatural(x, y, 0);
            SetVegetation(x, y, 0, VEG_GRASS_TALLER);
        }
    }
}

int InitGridFromAsciiWithChunkSize(const char* ascii, int chunkW, int chunkH) {
    // First pass: find dimensions
    int width = 0;
    int height = 0;
    int currentWidth = 0;

    for (const char* p = ascii; *p; p++) {
        if (*p == '\n') {
            if (currentWidth > width) width = currentWidth;
            if (currentWidth > 0) height++;
            currentWidth = 0;
        } else {
            currentWidth++;
        }
    }
    // Handle last line without newline
    if (currentWidth > 0) {
        if (currentWidth > width) width = currentWidth;
        height++;
    }

    if (width == 0 || height == 0) return 0;

    // If chunk size is 0, use grid dimensions (1 chunk = whole grid)
    if (chunkW <= 0) chunkW = width;
    if (chunkH <= 0) chunkH = height;

    // Initialize grid with these dimensions
    InitGridWithSizeAndChunkSize(width, height, chunkW, chunkH);

    // Second pass: fill grid (z=0 layer)
    int x = 0, y = 0;
    for (const char* p = ascii; *p; p++) {
        if (*p == '\n') {
            x = 0;
            y++;
        } else {
            if (x < gridWidth && y < gridHeight) {
                if (*p == '#') {
                    GRID(x, y, 0) = CELL_WALL;
                } else if (*p == 'B') {
                    GRID(x, y, 0) = CELL_BUSH;
                } else {
                    GRID(x, y, 0) = CELL_AIR;
                }
            }
            x++;
        }
    }

    SyncMaterialsToTerrain();
    return 1;
}

// ============== LADDER PLACEMENT/ERASURE ==============

// Forward declarations for cascade functions
static void CascadeBreakDown(int x, int y, int z);
static void CascadeBreakUp(int x, int y, int z);

static bool CanReceiveFromBelow(CellType c) {
    return c == CELL_LADDER_DOWN || c == CELL_LADDER_BOTH || c == CELL_LADDER_BOTH;
}

static bool CanReceiveFromAbove(CellType c) {
    return c == CELL_LADDER_UP || c == CELL_LADDER_BOTH || c == CELL_LADDER_BOTH;
}

static bool IsEmptyCell(CellType c) {
    return c == CELL_AIR;
}

void RecalculateLadderColumn(int x, int y) {
    for (int z = 0; z < gridDepth; z++) {
        if (!IsLadderCell(GRID(x, y, z))) continue;
        
        bool up = (z + 1 < gridDepth) && CanReceiveFromBelow(GRID(x, y, z+1));
        bool down = (z > 0) && CanReceiveFromAbove(GRID(x, y, z-1));
        
        CellType newType = up ? (down ? CELL_LADDER_BOTH : CELL_LADDER_UP) 
                              : (down ? CELL_LADDER_DOWN : CELL_LADDER_UP);
        
        if (GRID(x, y, z) != newType) {
            GRID(x, y, z) = newType;
            MarkChunkDirty(x, y, z);
        }
    }
}

// A non-ladder cell keeps no one-way direction: a ladder built later starts both ways
// (pieces added to a one-way ladder still follow it: a step is one-way if either end is)
static void ClearStaleOneWay(int x, int y) {
    if (!SparseLayerHasBlock(&oneWayLayer, x, y)) return;
    for (int z = 0; z < gridDepth; z++)
        if (ONE_WAY(x, y, z) != ONEWAY_NONE && !IsLadderCell(GRID(x, y, z)) && !CellIsDoor(GRID(x, y, z)))
            ONE_WAY_MUT(x, y, z) = ONEWAY_NONE;
}

int SetLadderOneWay(int x, int y, int z, OneWay dir) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return 0;
    if (!IsLadderCell(GRID(x, y, z))) return 0;
    int lo = z, hi = z;
    while (lo > 0 && IsLadderCell(GRID(x, y, lo - 1))) lo--;
    while (hi + 1 < gridDepth && IsLadderCell(GRID(x, y, hi + 1))) hi++;
    for (int k = lo; k <= hi; k++) {
        if (ONE_WAY(x, y, k) == (uint8_t)dir) continue;
        ONE_WAY_MUT(x, y, k) = (uint8_t)dir;
        MarkChunkDirty(x, y, k);
    }
    return hi - lo + 1;
}

bool SetDoorOneWay(int x, int y, int z, OneWay dir) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return false;
    if (!CellIsDoor(GRID(x, y, z)) || dir == ONEWAY_UP || dir == ONEWAY_DOWN) return false;
    if (ONE_WAY(x, y, z) != (uint8_t)dir) {
        ONE_WAY_MUT(x, y, z) = (uint8_t)dir;
        MarkChunkDirty(x, y, z);
    }
    return true;
}

float doorOpenSeconds = 0.5f;

bool SetDoorOpen(int x, int y, int z, bool open) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return false;
    CellType c = GRID(x, y, z);
    if (!CellIsDoor(c)) return false;
    if (c == CELL_DOOR_LOCKED) return !open;   // locked: shut already, can't be opened
    CellType want = open ? CELL_DOOR_OPEN : CELL_DOOR;
    if (c == want) return true;
    GRID(x, y, z) = want;
    // Air, water and heat on both sides can now meet (or are cut off): wake them
    DestabilizeWater(x, y, z);
    DestabilizeSmoke(x, y, z);
    DestabilizeSteam(x, y, z);
    DestabilizeTemperature(x, y, z);
    InvalidateLightingAt(x, y, z);
    EventLog("Door %d,%d,%d %s", x, y, z, open ? "opened" : "closed");
    return true;
}

extern void PushMoversOutOfCell(int x, int y, int z);        // mover.c
extern void InvalidatePathsThroughCell(int x, int y, int z); // mover.c

bool SetDoorLocked(int x, int y, int z, bool locked) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return false;
    CellType c = GRID(x, y, z);
    if (!CellIsDoor(c)) return false;
    if ((c == CELL_DOOR_LOCKED) == locked) return true;
    if (locked) {
        SetDoorOpen(x, y, z, false);           // shut first (wakes the sims if it was open)
        GRID(x, y, z) = CELL_DOOR_LOCKED;
        PushMoversOutOfCell(x, y, z);
    } else {
        GRID(x, y, z) = CELL_DOOR;
    }
    MarkChunkDirty(x, y, z);                   // walkable <-> not: a local rebuild, like a wall
    InvalidatePathsThroughCell(x, y, z);
    EventLog("Door %d,%d,%d %s", x, y, z, locked ? "locked" : "unlocked");
    return true;
}

void PlaceLadder(int x, int y, int z) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;

    CellType current = GRID(x, y, z);
    if (IsWallCell(current) && !IsWallNatural(x, y, z)) return;
    ClearStaleOneWay(x, y);
    
    // If there's a ramp here, erase it first
    if (CellIsDirectionalRamp(current)) {
        EraseRamp(x, y, z);
        current = GRID(x, y, z);  // Update after erase
    }
    
    // If already a ladder, only extend if clicking on the TOP piece (DOWN)
    if (IsLadderCell(current)) {
        if (current == CELL_LADDER_DOWN && z + 1 < gridDepth && IsEmptyCell(GRID(x, y, z+1))) {
            GRID(x, y, z + 1) = CELL_LADDER_DOWN;
            MarkChunkDirty(x, y, z + 1);
            RecalculateLadderColumn(x, y);
        }
        return;
    }
    
    CellType above = (z + 1 < gridDepth) ? GRID(x, y, z+1) : CELL_WALL;
    CellType below = (z > 0) ? GRID(x, y, z-1) : CELL_WALL;
    
    bool connectAbove = CanReceiveFromBelow(above);
    bool connectBelow = CanReceiveFromAbove(below);
    bool extendDown = (above == CELL_LADDER_UP);
    
    if (connectAbove && connectBelow) {
        GRID(x, y, z) = CELL_LADDER_BOTH;
    } else if (connectAbove) {
        GRID(x, y, z) = CELL_LADDER_DOWN;
    } else if (extendDown) {
        GRID(x, y, z) = CELL_LADDER_UP;
    } else if (connectBelow) {
        GRID(x, y, z) = CELL_LADDER_UP;
        if (z + 1 < gridDepth && IsEmptyCell(above)) {
            GRID(x, y, z+1) = CELL_LADDER_DOWN;
            MarkChunkDirty(x, y, z+1);
        }
    } else {
        // New shaft - UP here, DOWN above if room
        GRID(x, y, z) = CELL_LADDER_UP;
        if (z + 1 < gridDepth && IsEmptyCell(above)) {
            GRID(x, y, z+1) = CELL_LADDER_DOWN;
            MarkChunkDirty(x, y, z+1);
        }
        MarkChunkDirty(x, y, z);
        return;  // Don't recalculate - would incorrectly merge separate shafts
    }
    MarkChunkDirty(x, y, z);
    RecalculateLadderColumn(x, y);
}

// Called when the cell below lost its upward connection - iterates upward
static void CascadeBreakDown(int x, int y, int z) {
    while (z >= 0 && z < gridDepth) {
        CellType cell = GRID(x, y, z);
        if (!IsLadderCell(cell)) return;
        
        MarkChunkDirty(x, y, z);
        
        if (cell == CELL_LADDER_BOTH) {
            // Lost connection below: BOTH → UP
            GRID(x, y, z) = CELL_LADDER_UP;
            return;  // BOTH→UP doesn't cascade further
        } else if (cell == CELL_LADDER_DOWN) {
            // DOWN with no connection below: remove and continue up
            GRID(x, y, z) = CELL_AIR;
            z++;  // Continue upward
        } else {
            // UP stays UP (still has its upward connection)
            return;
        }
    }
}

// Called when the cell above lost its downward connection - iterates downward
static void CascadeBreakUp(int x, int y, int z) {
    while (z >= 0 && z < gridDepth) {
        CellType cell = GRID(x, y, z);
        if (!IsLadderCell(cell)) return;
        
        MarkChunkDirty(x, y, z);
        
        if (cell == CELL_LADDER_BOTH) {
            // Lost connection above: BOTH → DOWN
            GRID(x, y, z) = CELL_LADDER_DOWN;
            return;  // BOTH→DOWN doesn't cascade further
        } else if (cell == CELL_LADDER_UP) {
            // UP with no connection above: remove and continue down
            GRID(x, y, z) = CELL_AIR;
            z--;  // Continue downward
        } else {
            // DOWN stays DOWN (still has its downward connection)
            return;
        }
    }
}

void EraseLadder(int x, int y, int z) {
    // Bounds check
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    
    CellType cell = GRID(x, y, z);
    if (!IsLadderCell(cell)) return;
    
    MarkChunkDirty(x, y, z);
    
    if (cell == CELL_LADDER_BOTH) {
        // Break upward connection: BOTH → DOWN
        GRID(x, y, z) = CELL_LADDER_DOWN;
        // Cascade upward: break the cell above's downward connection
        CascadeBreakDown(x, y, z + 1);
        
    } else if (cell == CELL_LADDER_UP) {
        // Remove completely, cascade upward
        GRID(x, y, z) = CELL_AIR;
        CascadeBreakDown(x, y, z + 1);
        
    } else if (cell == CELL_LADDER_DOWN) {
        // Remove completely, cascade downward
        GRID(x, y, z) = CELL_AIR;
        CascadeBreakUp(x, y, z - 1);
    }
}

// ============== RAMP PLACEMENT/ERASURE ==============
//
// NOTE: Our ramps use explicit directions (CELL_RAMP_N/E/S/W). Dwarf Fortress
// uses omnidirectional ramps where a single ramp tile can connect to multiple
// z+1 exits simultaneously (any adjacent wall with walkable space above).
// 
// We chose directional ramps for simpler HPA* graph handling:
// - 1 ramp = 1 RampLink = 2 entrances (predictable)
// - DF model would need N RampLinks per ramp (up to 4)
// - DF model requires rebuilding ramp links when any neighbor wall changes
//
// We auto-detect the direction at placement time based on terrain.
// If multiple directions are valid, we pick the first valid one (N→E→S→W).

// Forward declaration for push functions (defined in mover.c and items.c)
extern void PushMoversOutOfCell(int x, int y, int z);
extern void PushItemsOutOfCell(int x, int y, int z);

bool CanPlaceRamp(int x, int y, int z, CellType rampType) {
    // Bounds check
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return false;
    
    // Current cell must be walkable (not a wall)
    if (!IsCellWalkableAt(z, y, x)) return false;
    
    // Current cell must not already be a ramp or ladder
    CellType current = GRID(x, y, z);
    if (CellIsDirectionalRamp(current) || CellIsLadder(current)) return false;
    
    // Get high side offset
    int highDx, highDy;
    GetRampHighSideOffset(rampType, &highDx, &highDy);
    int exitX = x + highDx;
    int exitY = y + highDy;
    
    // Check z+1 bounds
    if (z + 1 >= gridDepth) return false;
    
    // Check exit tile bounds
    if (exitX < 0 || exitX >= gridWidth || exitY < 0 || exitY >= gridHeight) return false;
    
    // Exit tile at z+1 must be walkable
    if (!IsCellWalkableAt(z + 1, exitY, exitX)) return false;
    
    // Low side at same z should be walkable (so you can enter the ramp)
    // OR there should be a ramp below that exits here (diagonal staircase)
    int lowX = x - highDx;
    int lowY = y - highDy;
    if (lowX >= 0 && lowX < gridWidth && lowY >= 0 && lowY < gridHeight) {
        bool lowSideWalkable = IsCellWalkableAt(z, lowY, lowX);
        
        // Check if there's a ramp below that provides access via its exit
        // A ramp at z-1 with same direction would exit at this ramp's low side at z
        bool rampBelowProvideAccess = false;
        if (z > 0) {
            CellType cellBelow = GRID(lowX, lowY, z-1);
            if (CellIsRamp(cellBelow)) {
                // Check if the ramp below exits toward this cell
                int belowHighDx, belowHighDy;
                GetRampHighSideOffset(cellBelow, &belowHighDx, &belowHighDy);
                int belowExitX = lowX + belowHighDx;
                int belowExitY = lowY + belowHighDy;
                // If the ramp below's exit is at our position (x, y), allow it
                if (belowExitX == x && belowExitY == y) {
                    rampBelowProvideAccess = true;
                }
            }
        }
        
        if (!lowSideWalkable && !rampBelowProvideAccess) return false;
    }
    
    return true;
}

CellType AutoDetectRampDirection(int x, int y, int z) {
    // Try each direction in priority order: N → E → S → W
    // Returns the first valid direction, or CELL_AIR if none valid
    if (CanPlaceRamp(x, y, z, CELL_RAMP_N)) return CELL_RAMP_N;
    if (CanPlaceRamp(x, y, z, CELL_RAMP_E)) return CELL_RAMP_E;
    if (CanPlaceRamp(x, y, z, CELL_RAMP_S)) return CELL_RAMP_S;
    if (CanPlaceRamp(x, y, z, CELL_RAMP_W)) return CELL_RAMP_W;
    return CELL_AIR;  // No valid direction
}

void PlaceRamp(int x, int y, int z, CellType rampType) {
    if (!CanPlaceRamp(x, y, z, rampType)) return;
    
    // Push movers and items out of the cell
    PushMoversOutOfCell(x, y, z);
    PushItemsOutOfCell(x, y, z);
    
    // Place the ramp
    GRID(x, y, z) = rampType;
    rampCount++;
    MarkChunkDirty(x, y, z);
}

void EraseRamp(int x, int y, int z) {
    // Bounds check
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    
    CellType cell = GRID(x, y, z);
    if (!CellIsDirectionalRamp(cell)) return;
    
    GRID(x, y, z) = CELL_AIR;
    
    rampCount--;
    MarkChunkDirty(x, y, z);
}

// Check if an existing ramp is still valid
// A ramp is valid if its high side (exit at z+1) has solid ground below it
bool IsRampStillValid(int x, int y, int z) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return false;
    
    CellType cell = GRID(x, y, z);
    if (!CellIsDirectionalRamp(cell)) return false;
    
    // Get the exit position (high side at z+1)
    int highDx, highDy;
    GetRampHighSideOffset(cell, &highDx, &highDy);
    int exitX = x + highDx;
    int exitY = y + highDy;
    int exitZ = z + 1;
    
    // Check bounds for exit
    if (exitX < 0 || exitX >= gridWidth || exitY < 0 || exitY >= gridHeight || exitZ >= gridDepth) {
        return false;
    }
    
    // The exit cell must have solid support below it (at z, the same level as the ramp)
    // This means the cell adjacent to the ramp in the high direction must be solid OR a ramp
    CellType exitBase = GRID(exitX, exitY, z);
    
    // Valid if the exit has solid ground at the same z-level as the ramp
    // (wall, dirt, etc. - something you can stand on top of)
    if (CellIsSolid(exitBase)) return true;
    
    // Also valid if exit base is a ramp - ramp-to-ramp connections are allowed
    // When the exit base is a ramp, you can stand on it at z+1 (the exit level)
    if (CellIsRamp(exitBase)) return true;
    
    return false;
}

// Remove a ramp and convert to floor, spawning debris
static void RemoveInvalidRamp(int x, int y, int z) {
    CellType cell = GRID(x, y, z);
    if (!CellIsDirectionalRamp(cell)) return;
    
    // Convert to floor
    GRID(x, y, z) = CELL_AIR;
    SET_FLOOR(x, y, z);
    
    rampCount--;
    MarkChunkDirty(x, y, z);
}

// Validate and cleanup invalid ramps in a region
// Call this after terrain changes (channeling, mining) that might invalidate ramps
int ValidateAndCleanupRamps(int minX, int minY, int minZ, int maxX, int maxY, int maxZ) {
    int removedCount = 0;
    
    // Clamp bounds
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (minZ < 0) minZ = 0;
    if (maxX >= gridWidth) maxX = gridWidth - 1;
    if (maxY >= gridHeight) maxY = gridHeight - 1;
    if (maxZ >= gridDepth) maxZ = gridDepth - 1;
    
    // Multiple passes may be needed since removing one ramp might invalidate another
    // (e.g., ramp A's exit was on top of ramp B, removing B invalidates A)
    bool changed = true;
    while (changed) {
        changed = false;
        for (int z = minZ; z <= maxZ; z++) {
            for (int y = minY; y <= maxY; y++) {
                for (int x = minX; x <= maxX; x++) {
                    CellType cell = GRID(x, y, z);
                    if (CellIsDirectionalRamp(cell) && !IsRampStillValid(x, y, z)) {
                        RemoveInvalidRamp(x, y, z);
                        removedCount++;
                        changed = true;
                    }
                }
            }
        }
    }
    
    return removedCount;
}

// Validate all ramps in the entire grid
int ValidateAllRamps(void) {
    return ValidateAndCleanupRamps(0, 0, 0, gridWidth - 1, gridHeight - 1, gridDepth - 1);
}

// ============================================================================
// Cell Placement Helper
// ============================================================================

// Clean up special cell types (ramps/ladders) before overwriting
// This ensures rampCount stays in sync and ladder cascades are triggered
void ClearCellCleanup(int x, int y, int z) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    
    CellType current = GRID(x, y, z);
    
    // Check for ramps
    if (CellIsDirectionalRamp(current)) {
        EraseRamp(x, y, z);
        return;  // EraseRamp already marks dirty
    }
    
    // Check for ladders
    if (IsLadderCell(current)) {
        EraseLadder(x, y, z);
        return;  // EraseLadder already marks dirty
    }
    
    // No special cleanup needed for other cell types
}

void PlaceCellFull(int x, int y, int z, CellPlacementSpec spec) {
    // Clean up existing cell before overwriting
    ClearCellCleanup(x, y, z);
    
    // Set cell type
    GRID(x, y, z) = spec.cellType;
    
    // Set wall properties
    SetWallMaterial(x, y, z, spec.wallMat);
    if (spec.wallNatural) {
        SetWallNatural(x, y, z);
    } else {
        ClearWallNatural(x, y, z);
    }
    SetWallFinish(x, y, z, spec.wallFinish);
    
    // Set floor properties
    if (spec.clearFloor) {
        CLEAR_FLOOR(x, y, z);
        SetFloorMaterial(x, y, z, spec.floorMat);
        if (spec.floorNatural) {
            SetFloorNatural(x, y, z);
        } else {
            ClearFloorNatural(x, y, z);
        }
    }
    
    // Clear water if requested
    if (spec.clearWater) {
        SetWaterLevel(x, y, z, 0);
        SetWaterSource(x, y, z, false);
        SetWaterDrain(x, y, z, false);
        DestabilizeWater(x, y, z);
    }
    
    // Set surface type
    SET_CELL_SURFACE(x, y, z, spec.surfaceType);
    
    // Clear flags and mark dirty
    CLEAR_CELL_FLAG(x, y, z, CELL_FLAG_BURNED);
    MarkChunkDirty(x, y, z);
    InvalidateRooms();
}

int InitGridFromAscii(const char* ascii) {
    return InitGridFromAsciiWithChunkSize(ascii, DEFAULT_CHUNK_SIZE, DEFAULT_CHUNK_SIZE);
}

int InitMultiFloorGridFromAscii(const char* ascii, int chunkW, int chunkH) {
    // Parse format: "floor:0\n...\nfloor:1\n..."
    // floor:0 becomes solid ground (CELL_DIRT), floor:1+ becomes walkable air with HAS_FLOOR flag
    
    // First pass: find dimensions and floor count
    int width = 0;
    int height = 0;
    int maxFloor = -1;
    int currentWidth = 0;
    int currentHeight = 0;
    int currentFloor = -1;
    
    const char* p = ascii;
    while (*p) {
        // Check for "floor:N" marker
        if (strncmp(p, "floor:", 6) == 0) {
            // Save height from previous floor
            if (currentFloor >= 0 && currentHeight > height) {
                height = currentHeight;
            }
            currentHeight = 0;
            
            // Parse floor number
            p += 6;
            currentFloor = 0;
            while (*p >= '0' && *p <= '9') {
                currentFloor = currentFloor * 10 + (*p - '0');
                p++;
            }
            if (currentFloor > maxFloor) maxFloor = currentFloor;
            // Skip newline after floor marker
            if (*p == '\n') p++;
            continue;
        }
        
        if (*p == '\n') {
            if (currentWidth > width) width = currentWidth;
            if (currentWidth > 0) currentHeight++;
            currentWidth = 0;
        } else {
            currentWidth++;
        }
        p++;
    }
    // Handle last line without newline
    if (currentWidth > 0) {
        if (currentWidth > width) width = currentWidth;
        currentHeight++;
    }
    // Save height from last floor
    if (currentFloor >= 0 && currentHeight > height) {
        height = currentHeight;
    }
    
    if (width == 0 || height == 0 || maxFloor < 0) return 0;
    if (maxFloor >= MAX_GRID_DEPTH) return 0;
    
    // If chunk size is 0, use grid dimensions
    if (chunkW <= 0) chunkW = width;
    if (chunkH <= 0) chunkH = height;
    
    // Initialize grid
    InitGridWithSizeAndChunkSize(width, height, chunkW, chunkH);
    gridDepth = maxFloor + 1;
    
    // Second pass: fill grid
    p = ascii;
    currentFloor = -1;
    int x = 0, y = 0;
    
    while (*p) {
        // Check for "floor:N" marker
        if (strncmp(p, "floor:", 6) == 0) {
            p += 6;
            currentFloor = 0;
            while (*p >= '0' && *p <= '9') {
                currentFloor = currentFloor * 10 + (*p - '0');
                p++;
            }
            if (*p == '\n') p++;
            x = 0;
            y = 0;
            continue;
        }
        
        if (*p == '\n') {
            x = 0;
            y++;
        } else if (currentFloor >= 0) {
            if (x < gridWidth && y < gridHeight && currentFloor < gridDepth) {
                if (*p == '#') {
                    GRID(x, y, currentFloor) = CELL_WALL;
                } else if (*p == 'L') {
                    GRID(x, y, currentFloor) = CELL_LADDER_BOTH;  // Legacy
                } else if (*p == '<') {
                    GRID(x, y, currentFloor) = CELL_LADDER_UP;
                } else if (*p == '>') {
                    GRID(x, y, currentFloor) = CELL_LADDER_DOWN;
                } else if (*p == 'X') {
                    GRID(x, y, currentFloor) = CELL_LADDER_BOTH;
                } else if (*p == 'N') {
                    GRID(x, y, currentFloor) = CELL_RAMP_N;
                    rampCount++;
                } else if (*p == 'E') {
                    GRID(x, y, currentFloor) = CELL_RAMP_E;
                    rampCount++;
                } else if (*p == 'S') {
                    GRID(x, y, currentFloor) = CELL_RAMP_S;
                    rampCount++;
                } else if (*p == 'W') {
                    GRID(x, y, currentFloor) = CELL_RAMP_W;
                    rampCount++;
                } else {
                    // All floors are CELL_AIR
                    //   - floor 0 is walkable via implicit bedrock at z=-1
                    //   - floor 1+ gets HAS_FLOOR flag for walkability
                    GRID(x, y, currentFloor) = CELL_AIR;
                    if (currentFloor > 0) {
                        SET_FLOOR(x, y, currentFloor);  // Constructed floor for walkability
                    }
                }
            }
            x++;
        }
        p++;
    }

    SyncMaterialsToTerrain();
    return 1;
}

// Discovery tracking for RevealAroundPoint
typedef struct {
    int waterSources;
    int firstWaterX, firstWaterY, firstWaterZ;
    int bushes;
    int fires;
    int firstFireX, firstFireY, firstFireZ;
} RevealDiscoveries;

static void CheckDiscoveriesAtCell(int x, int y, int z, RevealDiscoveries *d) {
    if (WATER(x, y, z).isSource) {
        if (d->waterSources == 0) { d->firstWaterX = x; d->firstWaterY = y; d->firstWaterZ = z; }
        d->waterSources++;
    }
    if (GRID(x, y, z) == CELL_BUSH) {
        d->bushes++;
    }
    if (FIRE(x, y, z).fuel > 0) {
        if (d->fires == 0) { d->firstFireX = x; d->firstFireY = y; d->firstFireZ = z; }
        d->fires++;
    }
}

static void LogDiscoveries(const RevealDiscoveries *d) {
    if (d->waterSources > 0)
        EventLog("Discovered water source at (%d,%d,z%d)%s",
                 d->firstWaterX, d->firstWaterY, d->firstWaterZ,
                 d->waterSources > 1 ? " (and more)" : "");
    if (d->bushes > 0)
        EventLog("Discovered %d berry bush%s", d->bushes, d->bushes > 1 ? "es" : "");
    if (d->fires > 0)
        EventLog("Discovered fire at (%d,%d,z%d)%s",
                 d->firstFireX, d->firstFireY, d->firstFireZ,
                 d->fires > 1 ? " (and more)" : "");
}

// Reveal cells around a point — circular x,y within radius,
// then extends vertically through air (upward and downward until solid)
void RevealAroundPoint(int cx, int cy, int cz, int radius) {
    // Fast path: sample 8 boundary points at cz level.
    // If all already explored, the area was revealed on a previous call — skip.
    {
        int r7 = radius * 7 / 10;  // ~cos(45°) * radius
        const int offsets[8][2] = {
            {radius, 0}, {-radius, 0}, {0, radius}, {0, -radius},
            {r7, r7}, {-r7, r7}, {r7, -r7}, {-r7, -r7}
        };
        bool allExplored = true;
        for (int i = 0; i < 8; i++) {
            int sx = cx + offsets[i][0];
            int sy = cy + offsets[i][1];
            if (sx >= 0 && sx < gridWidth && sy >= 0 && sy < gridHeight) {
                if (!EXPLORED(sx, sy, cz)) { allExplored = false; break; }
            }
        }
        if (allExplored) return;
    }

    int r2 = radius * radius;
    int minX = cx - radius; if (minX < 0) minX = 0;
    int maxX = cx + radius; if (maxX >= gridWidth) maxX = gridWidth - 1;
    int minY = cy - radius; if (minY < 0) minY = 0;
    int maxY = cy + radius; if (maxY >= gridHeight) maxY = gridHeight - 1;

    RevealDiscoveries disc = {0};

    for (int y = minY; y <= maxY; y++) {
        int dy = y - cy;
        for (int x = minX; x <= maxX; x++) {
            int dx = x - cx;
            if (dx * dx + dy * dy > r2) continue;

            // Reveal at mover's z-level
            if (!EXPLORED(x, y, cz)) {
                SET_EXPLORED(x, y, cz);
                MarkChunkDirty(x, y, cz);
                CheckDiscoveriesAtCell(x, y, cz, &disc);
            }

            // Reveal upward through air until solid or top
            for (int z = cz + 1; z < gridDepth; z++) {
                if (!EXPLORED(x, y, z)) {
                    SET_EXPLORED(x, y, z);
                    MarkChunkDirty(x, y, z);
                    CheckDiscoveriesAtCell(x, y, z, &disc);
                }
                if (CellIsSolid(GRID(x, y, z))) break;
            }

            // Reveal downward through air until solid or bottom
            for (int z = cz - 1; z >= 0; z--) {
                if (!EXPLORED(x, y, z)) {
                    SET_EXPLORED(x, y, z);
                    MarkChunkDirty(x, y, z);
                    CheckDiscoveriesAtCell(x, y, z, &disc);
                }
                if (CellIsSolid(GRID(x, y, z))) break;
            }
        }
    }

    LogDiscoveries(&disc);
}
