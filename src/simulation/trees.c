// trees.c - Tree growth cellular automaton
// Saplings grow into trunks, trunks grow upward, branches/leaves spawn by type

#include <string.h>
#include "trees.h"
#include "balance.h"
#include "weather.h"
#include "../core/sim_manager.h"
#include "../world/grid.h"
#include "../world/cell_defs.h"
#include "../entities/items.h"
#include "../entities/town.h"
#include "../world/material.h"
#include <stdlib.h>
#include <math.h>

// Growth parameters - runtime configurable (game-hours)
// 2 game-years ≈ 2688 GH. ~12-15 growth events → ~200 GH per stage.
// Seasonal modulation (dormant in winter) stretches effective time.
float saplingGrowGH = 200.0f;    // Game-hours before sapling becomes young tree
float trunkGrowGH = 200.0f;      // Game-hours between growth stages (young + mature)
float youngToMatureGH = 400.0f;  // Game-hours young tree waits at full height before maturing

// Growth parameters - compile-time constants (game-hours)
#define LEAF_DECAY_GH 0.2f       // Game-hours before orphan leaf decays
#define LEAF_TRUNK_CHECK_DIST 4   // Max distance to check for trunk connection

// Simple timer grid for growth (could be optimized with a list later)
float* growthTimer = NULL;   // allocated in grid_layers.c

// Target height per tree (set when sapling becomes trunk, based on position)
uint8_t* targetHeight = NULL;   // allocated in grid_layers.c

// Harvest state per cell (only meaningful on trunk base cells)
uint8_t* treeHarvestState = NULL;   // allocated in grid_layers.c

// Simple hash for position-based randomness (deterministic)
static unsigned int PositionHash(int x, int y, int z) {
    unsigned int h = (unsigned int)(x * 374761393 + y * 668265263 + z * 2147483647);
    h = (h ^ (h >> 13)) * 1274126177;
    return h ^ (h >> 16);
}

static MaterialType NormalizeTreeType(MaterialType mat) {
    if (!IsWoodMaterial(mat)) return MAT_OAK;
    return mat;
}

const char* TreeTypeName(MaterialType mat) {
    return MaterialName(mat);
}

ItemType SaplingItemFromTreeType(MaterialType mat) {
    (void)mat;  // Material stored on item, not in type
    return ITEM_SAPLING;
}

ItemType LeafItemFromTreeType(MaterialType mat) {
    (void)mat;  // Material stored on item, not in type
    return ITEM_LEAVES;
}

// Forward declaration (defined later, needed by young tree helpers)
static void PlaceLeavesDisk(int cx, int cy, int z, int radius, int skipChance, MaterialType treeMat);

// Young tree max height per species (before maturation into CELL_TREE_TRUNK)
int GetYoungTreeHeight(MaterialType treeMat) {
    switch (treeMat) {
        case MAT_PINE:   return 3;
        case MAT_BIRCH:  return 2;
        case MAT_WILLOW: return 2;
        case MAT_OAK:
        default:         return 3;
    }
}

// Check if cell is the base of a young tree (CELL_TREE_BRANCH column on ground)
bool IsYoungTreeBase(int x, int y, int z) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return false;
    if (GRID(x, y, z) != CELL_TREE_BRANCH) return false;
    if (z == 0) return true;
    // Young tree base: sitting on ground, like the sapling it grew from. Not on its own
    // trunk/branch column, and not on air or leaves: a mature tree's side branches are
    // CELL_TREE_BRANCH too, and must not "grow" into floating trees.
    CellType below = GRID(x, y, z - 1);
    if (below == CELL_TREE_TRUNK || below == CELL_TREE_BRANCH) return false;
    return CellIsSolid(below);
}

// Top trunk cell of a mature tree that is still growing upward. Finishing tapers the
// top trunk cells into branches, so a finished tree has a branch right above it.
static bool IsGrowingTrunkTop(int x, int y, int z) {
    if (GRID(x, y, z) != CELL_TREE_TRUNK) return false;
    if (z + 1 >= gridDepth) return true;       // finishes on its next growth step
    CellType above = GRID(x, y, z + 1);
    return above != CELL_TREE_TRUNK && above != CELL_TREE_BRANCH;
}

// Cells that keep the tree sim busy (treeActiveCells): saplings, young tree bases and
// growing trunk tops. Must match the live ++/-- bookkeeping (place, mature, finish, chop).
// Trunk base still regrowing what was harvested (treeRegenCells)
bool IsRegrowingTreeCell(int x, int y, int z) {
    return GRID(x, y, z) == CELL_TREE_TRUNK &&
           (z == 0 || GRID(x, y, z - 1) != CELL_TREE_TRUNK) &&
           TREE_HARVEST(x, y, z) < TREE_HARVEST_MAX;
}

bool IsGrowingTreeCell(int x, int y, int z) {
    CellType cell = GRID(x, y, z);
    if (cell == CELL_SAPLING) return true;
    if (cell == CELL_TREE_BRANCH) return IsYoungTreeBase(x, y, z);
    if (cell == CELL_TREE_TRUNK) return IsGrowingTrunkTop(x, y, z);
    return false;
}

// Find base of a young tree branch column
static int FindYoungTreeBaseZ(int x, int y, int z) {
    int baseZ = z;
    while (baseZ > 0 && GRID(x, y, baseZ - 1) == CELL_TREE_BRANCH) {
        baseZ--;
    }
    // Must not have trunk below to be a young tree
    if (baseZ > 0 && GRID(x, y, baseZ - 1) == CELL_TREE_TRUNK) return -1;
    return baseZ;
}

// Get height of young tree branch column from base
static int GetYoungTreeHeightFromBase(int x, int y, int baseZ) {
    int height = 0;
    for (int checkZ = baseZ; checkZ < gridDepth; checkZ++) {
        if (GRID(x, y, checkZ) == CELL_TREE_BRANCH) {
            height++;
        } else {
            break;
        }
    }
    return height;
}

// Place sparse young tree leaves at top
static void PlaceYoungTreeLeaves(int x, int y, int topZ, MaterialType treeMat) {
    int leafZ = topZ + 1;
    if (leafZ >= gridDepth) return;
    PlaceLeavesDisk(x, y, leafZ, 1, 60, treeMat);
}

// Remove leaves around a young tree top (before moving them up)
static void ClearYoungTreeLeaves(int x, int y, int topZ, MaterialType treeMat) {
    int leafZ = topZ + 1;
    if (leafZ < 0 || leafZ >= gridDepth) return;
    // Clear radius-1 disk
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx, ny = y + dy;
            if (nx < 0 || nx >= gridWidth || ny < 0 || ny >= gridHeight) continue;
            if (GRID(nx, ny, leafZ) == CELL_TREE_LEAVES && GetWallMaterial(nx, ny, leafZ) == treeMat) {
                GRID(nx, ny, leafZ) = CELL_AIR;
                SetWallMaterial(nx, ny, leafZ, MAT_NONE);
                MarkChunkDirty(nx, ny, leafZ);
            }
        }
    }
}

static void GetTreeHeightRange(MaterialType treeMat, int* outMin, int* outMax) {
    switch (treeMat) {
        case MAT_PINE:
            *outMin = 5; *outMax = 8; break;
        case MAT_BIRCH:
            *outMin = 4; *outMax = 7; break;
        case MAT_WILLOW:
            *outMin = 4; *outMax = 6; break;
        case MAT_OAK:
        default:
            *outMin = 4; *outMax = 6; break;
    }
}

// Big maps: a full scan every tick costs ~8 ms at 512x512x16, so each tick visits one
// band of rows (all z levels) and hands it the time that built up since its last turn
// (growth thresholds are game-hours, far longer than a sweep). Maps up to
// TREE_CELLS_PER_TICK cells are one band: every cell, every tick, as before.
// The cap only binds above 1024x1024x16 (64 bands there): 2048x2048x16 uses 256, i.e.
// each cell every 256 ticks (~4 s), which was 4.4 ms/tick at 64 on a forested map.
#define TREE_CELLS_PER_TICK (256 * 1024)
#define TREE_MAX_BANDS 256
static float treeBandDt[TREE_MAX_BANDS], treeBandSeasonalDt[TREE_MAX_BANDS];
static int treeBandCount = 0, treeBandNext = 0;
// The sweep keeps treeActiveCells / treeRegenCells: it counts growing and regrowing
// cells as it passes them and sets the totals at the end of each full sweep, plus what
// was added meanwhile (PlaceSapling, TreeGrowYoung, harvesting still ++ to wake the
// sweep up). Nothing else decrements them: trees change in too many ways (chopping,
// neighbours growing into each other, removal tools) to keep an exact count by hand,
// and a count that drops to 0 too early stops all growth for good. Errors are only
// ever too high, and the next sweep end corrects them.
static int treeSweepActive, treeSweepRegen, treeSweepStartActive, treeSweepStartRegen;

// Leaf decay checks (IsConnectedToTrunk) only where a trunk/branch nearby changed.
// Every leaf used to check every LEAF_DECAY_GH (~55K checks per tick on a 2048 forest
// map, nearly all "still connected"). A leaf can only lose its trunk when a trunk or
// branch cell within 3 cells changes, and every such change goes through MarkChunkDirty
// (they're solid: the pathfinder must know), which calls TreesNoteCellChanged. That
// marks the 16x16 chunk and its 8 neighbours for one decay period plus two sweeps: a
// leaf orphaned then reaches its next check within that window, exactly as before.
// Elsewhere a leaf whose timer runs out just restarts it (what a passing check did).
#define LEAF_CHUNK 16
static float* leafCheckUntil = NULL;     // [chunk] tree clock until which leaves check
static int leafCheckCX = 0, leafCheckCY = 0;
static double treeClock = 0.0;           // game seconds seen by TreesTick
static double leafCheckAllUntil = 0.0;   // every chunk checks until then (new/loaded world)
static float treeLastTickDt = 1.0f / 60.0f;

static int TreeBandsForMap(void) {
    long cells = (long)gridWidth * gridHeight * gridDepth;
    int bands = (int)((cells + TREE_CELLS_PER_TICK - 1) / TREE_CELLS_PER_TICK);
    if (bands < 1) bands = 1;
    if (bands > TREE_MAX_BANDS) bands = TREE_MAX_BANDS;
    if (bands > gridHeight) bands = gridHeight;
    return bands;
}

// One leaf decay period plus two full sweeps (a sweep takes `bands` ticks)
static double LeafCheckWindow(void) {
    return GameHoursToGameSeconds(LEAF_DECAY_GH) + 2.0 * TreeBandsForMap() * treeLastTickDt + 1.0;
}

static bool LeafCheckGrid(void) {
    int cx = (gridWidth + LEAF_CHUNK - 1) / LEAF_CHUNK, cy = (gridHeight + LEAF_CHUNK - 1) / LEAF_CHUNK;
    if (leafCheckUntil && cx == leafCheckCX && cy == leafCheckCY) return true;
    free(leafCheckUntil);
    leafCheckUntil = calloc((size_t)cx * cy, sizeof(float));
    leafCheckCX = cx; leafCheckCY = cy;
    leafCheckAllUntil = treeClock + LeafCheckWindow();   // new map size: check everything once
    return leafCheckUntil != NULL;
}

void TreesNoteCellChanged(int x, int y, int z) {
    (void)z;
    if (!LeafCheckGrid() || x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) return;
    float until = (float)(treeClock + LeafCheckWindow());
    int cx = x / LEAF_CHUNK, cy = y / LEAF_CHUNK;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int nx = cx + dx, ny = cy + dy;
            if (nx < 0 || ny < 0 || nx >= leafCheckCX || ny >= leafCheckCY) continue;
            if (leafCheckUntil[ny * leafCheckCX + nx] < until) leafCheckUntil[ny * leafCheckCX + nx] = until;
        }
}

// The world changed without cell notifications (generated, loaded): check every leaf
void TreesNoteWorldChanged(void) {
    leafCheckAllUntil = treeClock + LeafCheckWindow();
}

static inline bool LeafCheckActive(int x, int y) {
    if (treeClock <= leafCheckAllUntil || !leafCheckUntil) return true;
    return treeClock <= leafCheckUntil[(y / LEAF_CHUNK) * leafCheckCX + x / LEAF_CHUNK];
}

void InitTrees(void) {
    treeBandCount = 0;   // new world: restart the sweep
    TreesNoteWorldChanged();
    // Whole-layer zero clears (fresh zero pages; writing 0 per cell would dirty every page)
    CLEAR_GRID_LAYER(growthTimer, 0);
    CLEAR_GRID_LAYER(targetHeight, 0);
    CLEAR_GRID_LAYER(treeHarvestState, 0);
}

// Check if a leaf cell is connected to a trunk of the same type within distance
static bool IsConnectedToTrunk(int x, int y, int z, int maxDist, MaterialType treeMat) {
    int horizRadius = 3;
    MaterialType mat = treeMat;

    for (int checkZ = z; checkZ >= 0 && checkZ >= z - maxDist; checkZ--) {
        for (int dy = -horizRadius; dy <= horizRadius; dy++) {
            for (int dx = -horizRadius; dx <= horizRadius; dx++) {
                int nx = x + dx;
                int ny = y + dy;
                if (nx < 0 || nx >= gridWidth || ny < 0 || ny >= gridHeight) continue;
                CellType c = GRID(nx, ny, checkZ);
                if ((c == CELL_TREE_TRUNK || c == CELL_TREE_BRANCH) &&
                    GetWallMaterial(nx, ny, checkZ) == mat) {
                    return true;
                }
            }
        }
    }
    return false;
}

// Find base of main trunk column (CELL_TREE_TRUNK only)
static int FindTrunkBaseZ(int x, int y, int z) {
    int baseZ = z;
    while (baseZ > 0 &&
           GRID(x, y, baseZ - 1) == CELL_TREE_TRUNK) {
        baseZ--;
    }
    return baseZ;
}

// Get the height of the main trunk column from baseZ upward
static int GetTrunkHeightFromBase(int x, int y, int baseZ) {
    int height = 0;
    for (int checkZ = baseZ; checkZ < gridDepth; checkZ++) {
        if (GRID(x, y, checkZ) == CELL_TREE_TRUNK) {
            height++;
        } else {
            break;
        }
    }
    return height;
}

// Convert topmost trunk cells to branches for visual taper
// height >= 4: top 2 become branches; height >= 2: top 1; height < 2: none
static void TaperTrunkTop(int x, int y, int baseZ, int height, MaterialType treeMat) {
    (void)treeMat;  // Material already set on trunk cells
    int taperCount = (height >= 4) ? 2 : (height >= 2) ? 1 : 0;
    int topZ = baseZ + height - 1;
    for (int i = 0; i < taperCount; i++) {
        int z = topZ - i;
        if (GRID(x, y, z) == CELL_TREE_TRUNK) {
            GRID(x, y, z) = CELL_TREE_BRANCH;
            MarkChunkDirty(x, y, z);
        }
    }
}

static __attribute__((unused)) void PlaceLeafCell(int x, int y, int z, MaterialType treeMat) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    if (GRID(x, y, z) != CELL_AIR) return;
    GRID(x, y, z) = CELL_TREE_LEAVES;
    SetWallMaterial(x, y, z, treeMat);
    MarkChunkDirty(x, y, z);
}

static void PlaceBranchCell(int x, int y, int z, MaterialType treeMat) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    if (GRID(x, y, z) != CELL_AIR && GRID(x, y, z) != CELL_TREE_LEAVES) return;
    GRID(x, y, z) = CELL_TREE_BRANCH;
    SetWallMaterial(x, y, z, treeMat);
    MarkChunkDirty(x, y, z);
}

static void PlaceRootCell(int x, int y, int z, MaterialType treeMat) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    if (!CellIsSolid(GRID(x, y, z))) return;
    GRID(x, y, z) = CELL_TREE_ROOT;
    SetWallMaterial(x, y, z, treeMat);
    MarkChunkDirty(x, y, z);
}

static void PlaceLeavesDisk(int cx, int cy, int z, int radius, int skipChance, MaterialType treeMat) {
    if (radius <= 0 || z < 0 || z >= gridDepth) return;
    int radiusSq = radius * radius;
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            int nx = cx + dx;
            int ny = cy + dy;
            if (nx < 0 || nx >= gridWidth || ny < 0 || ny >= gridHeight) continue;
            int distSq = dx * dx + dy * dy;
            if (distSq > radiusSq + 1) continue;

            unsigned int h = PositionHash(nx, ny, z);
            if ((int)(h % 100) < skipChance) continue;

            if (GRID(nx, ny, z) == CELL_AIR) {
                GRID(nx, ny, z) = CELL_TREE_LEAVES;
                SetWallMaterial(nx, ny, z, treeMat);
                MarkChunkDirty(nx, ny, z);
            }
        }
    }
}

static void SpawnLeavesForType(MaterialType treeMat, int trunkX, int trunkY, int topZ) {
    unsigned int hash = PositionHash(trunkX, trunkY, topZ);

    if (treeMat == MAT_OAK) {
        int radius = 2 + (hash % 2);  // 2-3
        int levels = 1 + ((hash >> 4) % 2); // 1-2
        for (int i = 0; i <= levels; i++) {
            int z = topZ + 1 + i;
            int r = radius - (i == levels ? 1 : 0);
            if (r < 1) r = 1;
            PlaceLeavesDisk(trunkX, trunkY, z, r, 20, treeMat);
        }
        // skirt at trunk top
        PlaceLeavesDisk(trunkX, trunkY, topZ, radius, 40, treeMat);
        return;
    }

    if (treeMat == MAT_PINE) {
        int levels = 3;
        int radius = 2;
        for (int i = 0; i < levels; i++) {
            int z = topZ + i;
            int r = radius - i;
            if (r < 1) r = 1;
            PlaceLeavesDisk(trunkX, trunkY, z, r, 35, treeMat);
        }
        return;
    }

    if (treeMat == MAT_BIRCH) {
        int radius = 1 + (hash % 2);  // 1-2
        PlaceLeavesDisk(trunkX, trunkY, topZ, radius, 50, treeMat);
        PlaceLeavesDisk(trunkX, trunkY, topZ + 1, radius - 1, 55, treeMat);
        return;
    }

    // Willow (drooping)
    int radius = 2 + (hash % 2);  // 2-3
    for (int i = 0; i < 3; i++) {
        int z = topZ - i;
        PlaceLeavesDisk(trunkX, trunkY, z, radius, 50, treeMat);
    }
    // small puff above
    PlaceLeavesDisk(trunkX, trunkY, topZ + 1, radius - 1, 60, treeMat);
}

static void SpawnBranchesForType(MaterialType treeMat, int trunkX, int trunkY, int baseZ, int topZ) {
    int height = topZ - baseZ + 1;
    unsigned int hash = PositionHash(trunkX, trunkY, baseZ);

    int dxs[4] = {1, -1, 0, 0};
    int dys[4] = {0, 0, 1, -1};

    if (treeMat == MAT_OAK) {
        int levels[3] = { baseZ + 2, baseZ + 3, baseZ + 4 };
        for (int i = 0; i < 3; i++) {
            int z = levels[i];
            if (z >= topZ) continue;
            int branchCount = 2 + ((hash >> (i * 3)) % 2); // 2-3 branches per level
            for (int b = 0; b < branchCount; b++) {
                int dir = (hash >> (b * 5 + i * 2)) % 4;
                int nx = trunkX + dxs[dir];
                int ny = trunkY + dys[dir];
                PlaceBranchCell(nx, ny, z, treeMat);
                if (((hash >> (b * 7 + 1)) % 100) < 60 && z + 1 < gridDepth) {
                    PlaceBranchCell(nx, ny, z + 1, treeMat);
                }
            }
        }
        return;
    }

    if (treeMat == MAT_PINE) {
        if ((hash % 100) < 30) {
            int z = baseZ + (height - 2);
            if (z > baseZ && z < topZ) {
                int dir = (hash >> 6) % 4;
                PlaceBranchCell(trunkX + dxs[dir], trunkY + dys[dir], z, treeMat);
            }
        }
        return;
    }

    if (treeMat == MAT_BIRCH) {
        if ((hash % 100) < 40) {
            int z = baseZ + 2;
            if (z < topZ) {
                int dir = (hash >> 5) % 4;
                PlaceBranchCell(trunkX + dxs[dir], trunkY + dys[dir], z, treeMat);
            }
        }
        return;
    }

    // Willow
    if ((hash % 100) < 60) {
        int z = baseZ + (height / 2);
        if (z < topZ) {
            int dir = (hash >> 4) % 4;
            PlaceBranchCell(trunkX + dxs[dir], trunkY + dys[dir], z, treeMat);
        }
    }
}

static void PlaceRootsForTree(int baseX, int baseY, int baseZ, MaterialType treeMat) {
    if (baseZ <= 0) return;
    unsigned int hash = PositionHash(baseX, baseY, baseZ);

    int rootZ = baseZ - 1;
    int rootCount = 1 + (hash % 3);  // 1-3
    int dxs[4] = {1, -1, 0, 0};
    int dys[4] = {0, 0, 1, -1};

    for (int i = 0; i < rootCount; i++) {
        int dir = (hash >> (i * 3)) % 4;
        int nx = baseX + dxs[dir];
        int ny = baseY + dys[dir];
        PlaceRootCell(nx, ny, rootZ, treeMat);
    }

    // Optional exposed root adjacent to base (only for oak/willow)
    if ((treeMat == MAT_OAK || treeMat == MAT_WILLOW) && (hash % 100) < 25) {
        int dir = (hash >> 9) % 4;
        int nx = baseX + dxs[dir];
        int ny = baseY + dys[dir];
        if (nx >= 0 && nx < gridWidth && ny >= 0 && ny < gridHeight) {
            if (GRID(nx, ny, baseZ) == CELL_AIR && baseZ > 0 && CellIsSolid(GRID(nx, ny, baseZ - 1))) {
                GRID(nx, ny, baseZ) = CELL_TREE_ROOT;
                SetWallMaterial(nx, ny, baseZ, treeMat);
                MarkChunkDirty(nx, ny, baseZ);
            }
        }
    }
}

// Single growth tick for one cell
static void GrowCell(int x, int y, int z) {
    CellType cell = GRID(x, y, z);

    if (cell == CELL_SAPLING) {
        // Block growth if items are on this tile
        if (QueryItemAtTile(x, y, z) >= 0) {
            return;  // Item present, don't grow
        }

        MaterialType treeMat = (GetWallMaterial(x, y, z));
        treeMat = NormalizeTreeType(treeMat);

        // Sapling grows into young tree (CELL_TREE_BRANCH, thin sprite)
        GRID(x, y, z) = CELL_TREE_BRANCH;
        SetWallMaterial(x, y, z, treeMat);
        MarkChunkDirty(x, y, z);

        // Set target height to young tree height (1-3 per species)
        TARGET_HEIGHT(x, y, z) = GetYoungTreeHeight(treeMat);

        // Stagger growth timer
        unsigned int hash = PositionHash(x, y, z);
        GROWTH_TIMER(x, y, z) = fmodf((float)(hash % 10000) / 10000.0f * GameHoursToGameSeconds(trunkGrowGH), GameHoursToGameSeconds(trunkGrowGH));

        // Place small leaf cluster on top
        PlaceYoungTreeLeaves(x, y, z, treeMat);
    } else if (cell == CELL_TREE_BRANCH && IsYoungTreeBase(x, y, z)) {
        // Young tree growth: grow upward or mature into trunk
        int baseZ = FindYoungTreeBaseZ(x, y, z);
        if (baseZ < 0) return;
        MaterialType treeMat = GetWallMaterial(x, y, baseZ);
        treeMat = NormalizeTreeType(treeMat);
        int youngMaxH = TARGET_HEIGHT(x, y, baseZ);
        if (youngMaxH <= 0) youngMaxH = GetYoungTreeHeight(treeMat);
        int height = GetYoungTreeHeightFromBase(x, y, baseZ);
        int topZ = baseZ + height - 1;

        if (height < youngMaxH && topZ + 1 < gridDepth) {
            // Grow upward: add another branch cell, move leaves
            CellType above = GRID(x, y, topZ + 1);
            if (above == CELL_AIR || above == CELL_TREE_LEAVES) {
                ClearYoungTreeLeaves(x, y, topZ, treeMat);
                GRID(x, y, topZ + 1) = CELL_TREE_BRANCH;
                SetWallMaterial(x, y, topZ + 1, treeMat);
                MarkChunkDirty(x, y, topZ + 1);
                PlaceYoungTreeLeaves(x, y, topZ + 1, treeMat);
                GROWTH_TIMER(x, y, z) = 0.0f;
            }
        } else {
            // Young tree at full height — mature into trunk tree
            // Clear young leaves first
            ClearYoungTreeLeaves(x, y, topZ, treeMat);

            // Convert all CELL_TREE_BRANCH in column to CELL_TREE_TRUNK
            for (int cz = baseZ; cz <= topZ; cz++) {
                if (GRID(x, y, cz) == CELL_TREE_BRANCH) {
                    GRID(x, y, cz) = CELL_TREE_TRUNK;
                    MarkChunkDirty(x, y, cz);
                }
            }

            // Set mature target height and reset timer for continued growth
            unsigned int hash = PositionHash(x, y, baseZ);
            int minH, maxH;
            GetTreeHeightRange(treeMat, &minH, &maxH);
            int heightRange = maxH - minH + 1;
            TARGET_HEIGHT(x, y, baseZ) = minH + (hash % heightRange);
            GROWTH_TIMER(x, y, topZ) = 0.0f;

            // Tree starts fully harvestable
            TREE_HARVEST(x, y, baseZ) = TREE_HARVEST_MAX;

            // Roots on maturation
            PlaceRootsForTree(x, y, baseZ, treeMat);

            // treeActiveCells stays the same — still growing as trunk now
        }
    } else if (cell == CELL_TREE_TRUNK) {
        // Check if we should grow upward
        int baseZ = FindTrunkBaseZ(x, y, z);
        MaterialType treeMat = (GetWallMaterial(x, y, baseZ));
        treeMat = NormalizeTreeType(treeMat);
        int maxHeight = TARGET_HEIGHT(x, y, baseZ);
        if (maxHeight == 0) {
            int minH, maxH;
            GetTreeHeightRange(treeMat, &minH, &maxH);
            maxHeight = maxH;
        }

        int height = GetTrunkHeightFromBase(x, y, baseZ);

        if (height < maxHeight && z + 1 < gridDepth) {
            CellType above = GRID(x, y, z + 1);
            if (above == CELL_AIR || above == CELL_TREE_LEAVES) {
                GRID(x, y, z + 1) = CELL_TREE_TRUNK;
                SetWallMaterial(x, y, z + 1, treeMat);
                MarkChunkDirty(x, y, z + 1);
                GROWTH_TIMER(x, y, z + 1) = 0.0f;
            }
        } else {
            // Reached target height or blocked - taper top, spawn branches and leaves
            TaperTrunkTop(x, y, baseZ, height, treeMat);
            int topZ = baseZ + height - 1;
            SpawnBranchesForType(treeMat, x, y, baseZ, topZ);
            SpawnLeavesForType(treeMat, x, y, topZ);
            // (treeActiveCells: the sweep recounts, see TreesTick)
        }
    } else if (cell == CELL_TREE_LEAVES) {
        MaterialType treeMat = (GetWallMaterial(x, y, z));
        treeMat = NormalizeTreeType(treeMat);
        if (!IsConnectedToTrunk(x, y, z, LEAF_TRUNK_CHECK_DIST, treeMat)) {
            GRID(x, y, z) = CELL_AIR;
            SetWallMaterial(x, y, z, MAT_NONE);
            MarkChunkDirty(x, y, z);
        }
    }
}

// Run one tick of tree growth simulation
// Does a 16-cell run of the grid layer hold any tree cell (CELL_SAPLING..CELL_TREE_LEAVES)?
// Tests 8 cells per 64-bit word ("has byte between m and n", valid for m <= 127, n <= 128).
// Almost every run of a big map has none: the sweep skips them without looking at each cell.
#define TREE_HAS_BYTE_BETWEEN(x, m, n) \
    ((((~0ULL / 255 * (127 + (n))) - ((x) & ~0ULL / 255 * 127)) & ~(x) & \
      (((x) & ~0ULL / 255 * 127) + ~0ULL / 255 * (127 - (m)))) & ~0ULL / 255 * 128)
_Static_assert(CELL_TREE_LEAVES + 1 <= 128 && STORE_CHUNK == 16, "tree run test needs small cell ids and 16-cell runs");
static inline bool TreeCellsInRun(const uint8_t* p) {
    uint64_t a, b;
    memcpy(&a, p, 8);
    memcpy(&b, p + 8, 8);
    return (TREE_HAS_BYTE_BETWEEN(a, CELL_SAPLING - 1, CELL_TREE_LEAVES + 1)
          | TREE_HAS_BYTE_BETWEEN(b, CELL_SAPLING - 1, CELL_TREE_LEAVES + 1)) != 0;
}

void TreesTick(float tickDt) {
    bool hasGrowing = (treeActiveCells > 0);
    bool hasRegen = (treeRegenCells > 0);

    // Early exit: nothing to grow and nothing to regenerate
    if (!hasGrowing && !hasRegen) { treeBandCount = 0; return; }

    treeClock += tickDt;
    treeLastTickDt = tickDt > 0.0f ? tickDt : treeLastTickDt;
    LeafCheckGrid();

    // Seasonal modulation: trees grow in spurts (fast spring, dormant winter)
    float seasonMod = GetVegetationGrowthRate();

    int bands = TreeBandsForMap();
    if (bands != treeBandCount) {          // first tick, map size changed, or was idle
        treeBandCount = bands; treeBandNext = 0;
        for (int b = 0; b < TREE_MAX_BANDS; b++) treeBandDt[b] = treeBandSeasonalDt[b] = 0.0f;
    }
    for (int b = 0; b < bands; b++) { treeBandDt[b] += tickDt; treeBandSeasonalDt[b] += tickDt * seasonMod; }
    int band = treeBandNext;
    treeBandNext = (treeBandNext + 1) % bands;
    float dt = treeBandDt[band], seasonalDt = treeBandSeasonalDt[band];
    treeBandDt[band] = treeBandSeasonalDt[band] = 0.0f;
    int yStart = (int)((long)gridHeight * band / bands);
    int yEnd = (int)((long)gridHeight * (band + 1) / bands);
    if (band == 0) {
        treeSweepActive = treeSweepRegen = 0;
        treeSweepStartActive = treeActiveCells; treeSweepStartRegen = treeRegenCells;
    }

    float saplingThreshold = GameHoursToGameSeconds(saplingGrowGH);
    float trunkThreshold = GameHoursToGameSeconds(trunkGrowGH);
    float youngMatureThreshold = GameHoursToGameSeconds(youngToMatureGH);
    float regenThreshold = GameHoursToGameSeconds(TREE_HARVEST_REGEN_GH);
    float leafThreshold = GameHoursToGameSeconds(LEAF_DECAY_GH);

    for (int z = 0; z < gridDepth; z++) {
        for (int y = yStart; y < yEnd; y++) {
          for (int xs = 0; xs < gridWidth; xs += STORE_CHUNK) {
            int xe = xs + STORE_CHUNK < gridWidth ? xs + STORE_CHUNK : gridWidth;
            int ci0 = CellIndex(xs, y, z);
            if (xe - xs == STORE_CHUNK && !TreeCellsInRun(&LAYER_AT(grid, ci0))) continue;
            for (int x = xs, ci = ci0; x < xe; x++, ci++) {
                CellType cell = LAYER_AT(grid, ci);
                // Only sapling/branch/trunk/leaves do anything below (growth here, counting at
                // `counted:`); every other cell type falls through both. Skip them in one test.
                _Static_assert(CELL_TREE_BRANCH == CELL_SAPLING + 2 && CELL_TREE_TRUNK == CELL_SAPLING + 1 &&
                               CELL_TREE_LEAVES == CELL_SAPLING + 5, "tree cell types must stay contiguous");
                if ((unsigned)(cell - CELL_SAPLING) > (unsigned)(CELL_TREE_LEAVES - CELL_SAPLING)) continue;

                if (cell == CELL_SAPLING) {
                    if (!hasGrowing) goto counted;
                    GROWTH_TIMER(x, y, z) += seasonalDt * TownTreeGrowth(x, y, z);
                    if (GROWTH_TIMER(x, y, z) >= saplingThreshold) {
                        GrowCell(x, y, z);
                    }
                } else if (cell == CELL_TREE_BRANCH && IsYoungTreeBase(x, y, z)) {
                    // Young tree: grow upward or mature
                    if (!hasGrowing) goto counted;
                    int baseZ = FindYoungTreeBaseZ(x, y, z);
                    if (baseZ < 0) goto counted;
                    int height = GetYoungTreeHeightFromBase(x, y, baseZ);
                    int youngMaxH = TARGET_HEIGHT(x, y, baseZ);
                    if (youngMaxH <= 0) {
                        MaterialType treeMat = NormalizeTreeType(GetWallMaterial(x, y, baseZ));
                        youngMaxH = GetYoungTreeHeight(treeMat);
                    }

                    if (height < youngMaxH) {
                        // Still growing upward — use trunkGrowGH timer on base
                        GROWTH_TIMER(x, y, z) += seasonalDt * TownTreeGrowth(x, y, z);
                        if (GROWTH_TIMER(x, y, z) >= trunkThreshold) {
                            GrowCell(x, y, z);
                        }
                    } else {
                        // At full young height — wait youngToMatureGH then mature
                        GROWTH_TIMER(x, y, z) += seasonalDt * TownTreeGrowth(x, y, z);
                        if (GROWTH_TIMER(x, y, z) >= youngMatureThreshold) {
                            GrowCell(x, y, z);
                        }
                    }
                } else if (cell == CELL_TREE_TRUNK) {
                    // Growth: only the top of a still-growing trunk (finished trees have
                    // their taper branch above), only when trees are growing
                    if (hasGrowing && IsGrowingTrunkTop(x, y, z)) {
                        GROWTH_TIMER(x, y, z) += seasonalDt * TownTreeGrowth(x, y, z);
                        if (GROWTH_TIMER(x, y, z) >= trunkThreshold) {
                            GrowCell(x, y, z);
                            GROWTH_TIMER(x, y, z) = 0.0f;
                        }
                    }

                    // Harvest regen on trunk base cells only (not seasonal)
                    if (hasRegen && (z == 0 || GRID(x, y, z - 1) != CELL_TREE_TRUNK)) {
                        if (TREE_HARVEST(x, y, z) < TREE_HARVEST_MAX) {
                            GROWTH_TIMER(x, y, z) += dt;
                            if (GROWTH_TIMER(x, y, z) >= regenThreshold) {
                                TREE_HARVEST(x, y, z)++;
                                GROWTH_TIMER(x, y, z) = 0.0f;
                            }
                        }
                    }
                } else if (cell == CELL_TREE_LEAVES) {
                    if (!hasGrowing) goto counted;
                    GROWTH_TIMER(x, y, z) += dt;  // Leaf decay not seasonal
                    if (GROWTH_TIMER(x, y, z) >= leafThreshold) {
                        if (LeafCheckActive(x, y)) GrowCell(x, y, z);   // else: still connected
                        GROWTH_TIMER(x, y, z) = 0.0f;
                    }
                }
            counted:
                // count what is left to do here (after this tick's growth)
                cell = LAYER_AT(grid, ci);
                if (cell == CELL_SAPLING || cell == CELL_TREE_BRANCH || cell == CELL_TREE_TRUNK) {
                    if (IsGrowingTreeCell(x, y, z)) treeSweepActive++;
                    if (IsRegrowingTreeCell(x, y, z)) treeSweepRegen++;
                }
            }
          }
        }
    }
    if (band == bands - 1) {   // full sweep done: the counts, plus what was added meanwhile
        int addedActive = treeActiveCells - treeSweepStartActive;
        int addedRegen = treeRegenCells - treeSweepStartRegen;
        treeActiveCells = treeSweepActive + (addedActive > 0 ? addedActive : 0);
        treeRegenCells = treeSweepRegen + (addedRegen > 0 ? addedRegen : 0);
    }
}

// Instantly grow a full mature tree (skips young tree stage)
void TreeGrowFull(int x, int y, int z, MaterialType treeMat) {
    treeMat = NormalizeTreeType(treeMat);

    // Don't grow on cells that already have a tree (re-growing corrupts taper/leaves)
    CellType existing = GRID(x, y, z);
    if (existing == CELL_TREE_TRUNK || existing == CELL_TREE_BRANCH ||
        existing == CELL_TREE_LEAVES || existing == CELL_TREE_ROOT) {
        return;
    }

    // Place trunk directly at base (skip sapling/young tree stages)
    GRID(x, y, z) = CELL_TREE_TRUNK;
    SetWallMaterial(x, y, z, treeMat);
    MarkChunkDirty(x, y, z);

    // Set target height
    unsigned int hash = PositionHash(x, y, z);
    int minH, maxH;
    GetTreeHeightRange(treeMat, &minH, &maxH);
    int heightRange = maxH - minH + 1;
    int treeTargetHeight = minH + (hash % heightRange);
    TARGET_HEIGHT(x, y, z) = treeTargetHeight;

    // Tree starts fully harvestable
    TREE_HARVEST(x, y, z) = TREE_HARVEST_MAX;

    // Place roots
    PlaceRootsForTree(x, y, z, treeMat);

    // Grow trunk upward
    int currentZ = z;
    for (int i = 0; i < treeTargetHeight; i++) {
        if (currentZ + 1 >= gridDepth) break;

        CellType above = GRID(x, y, currentZ + 1);
        if (above != CELL_AIR && above != CELL_TREE_LEAVES) break;

        GRID(x, y, currentZ + 1) = CELL_TREE_TRUNK;
        SetWallMaterial(x, y, currentZ + 1, treeMat);
        MarkChunkDirty(x, y, currentZ + 1);
        currentZ++;
    }

    int fullHeight = currentZ - z + 1;
    TaperTrunkTop(x, y, z, fullHeight, treeMat);
    SpawnBranchesForType(treeMat, x, y, z, currentZ);
    SpawnLeavesForType(treeMat, x, y, currentZ);
}

// Instantly grow a young tree (1-3 CELL_TREE_BRANCH cells + sparse leaves) for worldgen
void TreeGrowYoung(int x, int y, int z, MaterialType treeMat) {
    treeMat = NormalizeTreeType(treeMat);

    CellType existing = GRID(x, y, z);
    if (existing == CELL_TREE_TRUNK || existing == CELL_TREE_BRANCH ||
        existing == CELL_TREE_LEAVES || existing == CELL_TREE_ROOT) {
        return;
    }

    int youngMaxH = GetYoungTreeHeight(treeMat);
    // Use hash to pick a height 1..youngMaxH
    unsigned int hash = PositionHash(x, y, z);
    int height = 1 + (int)(hash % (unsigned int)youngMaxH);

    // Place branch column
    for (int i = 0; i < height; i++) {
        int cz = z + i;
        if (cz >= gridDepth) break;
        if (i == 0 && GRID(x, y, cz) != CELL_AIR && GRID(x, y, cz) != CELL_SAPLING) break;
        if (i > 0 && GRID(x, y, cz) != CELL_AIR) break;
        GRID(x, y, cz) = CELL_TREE_BRANCH;
        SetWallMaterial(x, y, cz, treeMat);
        MarkChunkDirty(x, y, cz);
    }

    // Store young target height for future growth
    TARGET_HEIGHT(x, y, z) = youngMaxH;

    // Place leaves on top
    int topZ = z + height - 1;
    PlaceYoungTreeLeaves(x, y, topZ, treeMat);

    // Mark as active so TreesTick processes it (will continue growing/maturing)
    treeActiveCells++;
}

// Place a sapling that will grow over time
void PlaceSapling(int x, int y, int z, MaterialType treeMat) {
    if (GRID(x, y, z) != CELL_AIR && !CellIsSolid(GRID(x, y, z))) return;

    // Need solid ground below in DF mode
    if (z > 0 && !CellIsSolid(GRID(x, y, z - 1))) return;

    treeMat = NormalizeTreeType(treeMat);
    GRID(x, y, z) = CELL_SAPLING;
    SetWallMaterial(x, y, z, treeMat);

    unsigned int hash = PositionHash(x, y, z);
    GROWTH_TIMER(x, y, z) = fmodf((float)(hash % 10000) / 10000.0f * GameHoursToGameSeconds(saplingGrowGH), GameHoursToGameSeconds(saplingGrowGH));
    treeActiveCells++;
    MarkChunkDirty(x, y, z);
}
