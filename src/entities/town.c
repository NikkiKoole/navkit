// town.c - Town: roads, lots and the buildings stamped on them (town.h, docs/vision/town.md)

#include "town.h"
#include "social.h"
#include "../world/grid.h"
#include "../world/material.h"
#include <stdlib.h>
#include "furniture.h"
#include "mover.h"
#include "items.h"
#include "stockpiles.h"
#include "workshops.h"
#include "../simulation/farming.h"
#include "../simulation/moisture.h"
#include "../world/designations.h"
#include "action_queue.h"
#include "../simulation/balance.h"
#include "../core/time.h"
#include "../simulation/mood.h"
#include <string.h>
#include "animals.h"
#include "../simulation/needs.h"
#include "bottles.h"
#include "../simulation/trees.h"
#include "clothes.h"

TownRoad townRoads[TOWN_MAX_ROADS];
int townRoadCount = 0;
TownLot townLots[TOWN_MAX_LOTS];
int townLotHighWater = 0;
float townArrivalGH = 0.5f;
int townFlourDelivery = 20;
int townImported[ITEM_TYPE_COUNT];
int townWasted[ITEM_TYPE_COUNT];
int townLotWasted[TOWN_MAX_LOTS];   // rotten food thrown out per lot (not saved): where the waste is
// The last throw-outs, for `town rotlog` (not saved): when, what, where it lay, on a fridge or not
TownRotEntry townRotLog[TOWN_ROT_LOG];
int townRotLogCount = 0;
int townSeedKept = 0;   // wheat set aside as seed (not saved)
int townStraw = 2;
int townComposted = 0;  // loads of compost spread on town farms (not saved)
int townWheatDelivery = 20;
int townStarter = 0;
int townTerrain = 0;
const char* const townTerrainNames[2] = { "flat", "field" };
int townGroceries = 2;
int townBreadPerHome = 8;
int townFlourTarget = 40;
bool townIrrigation = true;
float townWeedRate = 0.2f;
int townOpenHour = 0;     // round the clock: people work when they are awake (the rhythm comes from
int townCloseHour = 24;   // their needs, not clock rules; shop hours let afternoon sleepers miss the day)

static short townFurnOwner[MAX_FURNITURE];   // TOWN_OWNER_* or a mover index (beds of homes)
static short townHome[MAX_MOVERS];           // lot a mover lives in, -1 none
static short townJob[MAX_MOVERS];            // lot a mover works at, -1 none (not saved: re-handed out)
static short townWsLot[MAX_WORKSHOPS];       // lot a workshop belongs to, -1 none
static float townHousekeepTimer = 0.0f;
static float townArrivalTimer = 0.0f;
static int townHarvests = 0;   // harvests on town farms (not saved: after a load the wheat import runs until the next)
// A snapshot of mood at the end of a run hangs on the hour it ends (evening moodlets gone by
// morning): the day log's samples, averaged over the run, compare runs (not saved)
static double townMoodSum = 0.0;
static long townMoodSamples = 0;

const char* TownLotKindName(LotKind k) {
    switch (k) {
        case LOT_HOME: return "Home";
        case LOT_WORK: return "Bakery";
        case LOT_MILL: return "Mill";
        case LOT_FARM: return "Farm";
        case LOT_GRANARY: return "Granary";
        case LOT_BARRACKS: return "Barracks";
        case LOT_TOILETS: return "Toilets";
        case LOT_MARKET: return "Supermarket";
        case LOT_PASTURE: return "Pasture";
        case LOT_BUTCHER: return "Butcher";
        case LOT_DINER: return "Diner";
        case LOT_DAIRY: return "Dairy";
        case LOT_TANNERY: return "Tannery";
        case LOT_BREWERY: return "Brewery";
        case LOT_BEET_FARM: return "Beet Farm";
        case LOT_PEAT_PIT: return "Peat Pit";
        case LOT_SAND_PIT: return "Sand Pit";
        case LOT_GLASS_KILN: return "Glass Kiln";
        case LOT_WOODLOT: return "Woodlot";
        case LOT_WOODSHOP: return "Woodshop";
        case LOT_FLAX_FARM: return "Flax Farm";
        case LOT_TAILOR: return "Tailor";
        default: return "?";
    }
}

void ClearTown(void) {
    townRoadCount = 0;
    townLotHighWater = 0;
    memset(townLots, 0, sizeof(townLots));
    for (int i = 0; i < MAX_FURNITURE; i++) townFurnOwner[i] = TOWN_OWNER_PUBLIC;
    for (int i = 0; i < MAX_MOVERS; i++) { townHome[i] = -1; townJob[i] = -1; }
    for (int i = 0; i < MAX_WORKSHOPS; i++) townWsLot[i] = -1;
    townHousekeepTimer = 0.0f;
    townArrivalTimer = 0.0f;
    townDayLogCount = 0;
    townMoodSum = 0.0;
    townMoodSamples = 0;
    townHarvests = 0;
    townCulled = 0;
    memset(townImported, 0, sizeof(townImported));
    memset(townWasted, 0, sizeof(townWasted));
    memset(townLotWasted, 0, sizeof(townLotWasted));
    townRotLogCount = 0;
    townSeedKept = 0;
    townComposted = 0;
    townBeetHarvests = 0;
    townPeatDug = townSandDug = 0;
    townTreesFelled = townLogsFelled = 0;
    townFlaxHarvests = 0;
}

static void TownNormRect(int* x1, int* y1, int* x2, int* y2) {
    if (*x1 > *x2) { int t = *x1; *x1 = *x2; *x2 = t; }
    if (*y1 > *y2) { int t = *y1; *y1 = *y2; *y2 = t; }
}

static bool TownRectsTouch(int ax1, int ay1, int ax2, int ay2, int bx1, int by1, int bx2, int by2) {
    return ax1 <= bx2 && bx1 <= ax2 && ay1 <= by2 && by1 <= ay2;
}

// Flat ground a road or lot can go on: air at z on a solid block
static bool TownGroundOk(int x, int y, int z) {
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight || z < 1 || z >= gridDepth) return false;
    return GRID(x, y, z) == CELL_AIR && !HAS_FLOOR(x, y, z) && GRID(x, y, z - 1) == CELL_WALL
        && GetFurnitureAt(x, y, z) < 0;
}

static bool TownMoverIn(int x1, int y1, int x2, int y2, int z) {
    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active || (int)movers[i].z != z) continue;
        int mx = (int)(movers[i].x / CELL_SIZE), my = (int)(movers[i].y / CELL_SIZE);
        if (mx >= x1 && mx <= x2 && my >= y1 && my <= y2) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Roads
// ---------------------------------------------------------------------------

bool TownIsRoad(int x, int y, int z) {
    for (int r = 0; r < townRoadCount; r++) {
        const TownRoad* rd = &townRoads[r];
        if (rd->z == z && x >= rd->x1 && x <= rd->x2 && y >= rd->y1 && y <= rd->y2) return true;
    }
    return false;
}

static void TownPave(int x, int y, int z) {
    SetWallMaterial(x, y, z - 1, MAT_CONCRETE);
    ClearWallNatural(x, y, z - 1);
    SetWallFinish(x, y, z - 1, FINISH_SMOOTH);
    SetVegetation(x, y, z - 1, VEG_NONE);
}

static void TownUnpave(int x, int y, int z) {
    SetWallMaterial(x, y, z - 1, MAT_DIRT);
    SetWallNatural(x, y, z - 1);
    SetWallFinish(x, y, z - 1, FINISH_ROUGH);
    SetVegetation(x, y, z - 1, VEG_GRASS_SHORT);
}

int TownAddRoad(int x1, int y1, int x2, int y2, int z, const char** why) {
    const char* dummy;
    if (!why) why = &dummy;
    TownNormRect(&x1, &y1, &x2, &y2);
    if (townRoadCount >= TOWN_MAX_ROADS) { *why = "too many roads"; return -1; }
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 >= gridWidth) x2 = gridWidth - 1;
    if (y2 >= gridHeight) y2 = gridHeight - 1;
    if (x1 > x2 || y1 > y2) { *why = "off the map"; return -1; }
    for (int y = y1; y <= y2; y++)
        for (int x = x1; x <= x2; x++) {
            if (TownLotAt(x, y, z) >= 0) { *why = "a lot is in the way"; return -1; }
            if (!TownIsRoad(x, y, z) && !TownGroundOk(x, y, z)) { *why = "not flat open ground"; return -1; }
        }
    for (int y = y1; y <= y2; y++)
        for (int x = x1; x <= x2; x++) TownPave(x, y, z);
    townRoads[townRoadCount] = (TownRoad){x1, y1, x2, y2, z};
    return townRoadCount++;
}

int TownRemoveRoadsIn(int x1, int y1, int x2, int y2, int z) {
    TownNormRect(&x1, &y1, &x2, &y2);
    int removed = 0;
    for (int r = townRoadCount - 1; r >= 0; r--) {
        TownRoad rd = townRoads[r];
        if (rd.z != z || !TownRectsTouch(x1, y1, x2, y2, rd.x1, rd.y1, rd.x2, rd.y2)) continue;
        townRoads[r] = townRoads[--townRoadCount];
        for (int y = rd.y1; y <= rd.y2; y++)
            for (int x = rd.x1; x <= rd.x2; x++)
                if (!TownIsRoad(x, y, z)) TownUnpave(x, y, z);   // another road may cover it
        removed++;
    }
    return removed;
}

// ---------------------------------------------------------------------------
// Lots: local coordinates u (along the front wall, 0..w-1) and v (depth from the
// front wall's inside, 0..d-1) of the building's inside, turned to face the road.
// ---------------------------------------------------------------------------

// The building: the lot minus the front (yard) row
static void TownBuildingRect(const TownLot* L, int* bx1, int* by1, int* bx2, int* by2) {
    *bx1 = L->x1; *by1 = L->y1; *bx2 = L->x2; *by2 = L->y2;
    switch (L->front) {
        case SIDE_N: (*by1)++; break;
        case SIDE_S: (*by2)--; break;
        case SIDE_W: (*bx1)++; break;
        case SIDE_E: (*bx2)--; break;
    }
}

static void TownInsideSize(const TownLot* L, int* w, int* d) {
    int bx1, by1, bx2, by2;
    TownBuildingRect(L, &bx1, &by1, &bx2, &by2);
    int iw = bx2 - bx1 - 1, ih = by2 - by1 - 1;   // inside the walls
    bool frontNS = L->front == SIDE_N || L->front == SIDE_S;
    *w = frontNS ? iw : ih;
    *d = frontNS ? ih : iw;
}

static void TownLocalToWorld(const TownLot* L, int u, int v, int* x, int* y) {
    int bx1, by1, bx2, by2;
    TownBuildingRect(L, &bx1, &by1, &bx2, &by2);
    int ix1 = bx1 + 1, iy1 = by1 + 1, ix2 = bx2 - 1, iy2 = by2 - 1;
    switch (L->front) {
        case SIDE_N: *x = ix1 + u; *y = iy1 + v; break;
        case SIDE_S: *x = ix2 - u; *y = iy2 - v; break;
        case SIDE_W: *x = ix1 + v; *y = iy2 - u; break;
        case SIDE_E: default: *x = ix2 - v; *y = iy1 + u; break;
    }
}

// Road cells just outside one side of the rect
static int TownRoadAlong(int x1, int y1, int x2, int y2, int z, TownSide s) {
    int n = 0;
    if (s == SIDE_N || s == SIDE_S) {
        int y = s == SIDE_N ? y1 - 1 : y2 + 1;
        for (int x = x1; x <= x2; x++) n += TownIsRoad(x, y, z);
    } else {
        int x = s == SIDE_W ? x1 - 1 : x2 + 1;
        for (int y = y1; y <= y2; y++) n += TownIsRoad(x, y, z);
    }
    return n;
}

int TownLotAt(int x, int y, int z) {
    for (int i = 0; i < townLotHighWater; i++) {
        const TownLot* L = &townLots[i];
        if (L->active && L->z == z && x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2) return i;
    }
    return -1;
}

int TownLotCount(LotKind kind) {
    int n = 0;
    for (int i = 0; i < townLotHighWater; i++) n += townLots[i].active && townLots[i].kind == kind;
    return n;
}

static void TownLotFurn(TownLot* L, int u, int v, FurnitureType type, uint8_t mat) {
    if (L->furnCount >= TOWN_MAX_LOT_FURN) return;
    int x, y;
    TownLocalToWorld(L, u, v, &x, &y);
    if (GetFurnitureAt(x, y, L->z) >= 0) return;
    int f = SpawnFurniture(x, y, L->z, type, mat);
    if (f < 0) return;
    L->furn[L->furnCount++] = f;
    townFurnOwner[f] = (TownIsResidence(L->kind) && GetFurnitureDef(type)->restRate >= 1.0f) ? TOWN_OWNER_NOBODY : TOWN_OWNER_PUBLIC;
    if (type == FURNITURE_FRIDGE) L->fridge = f;
}

// Walls, door, windows, floor, roof
static void TownStampShell(TownLot* L) {
    int bx1, by1, bx2, by2, z = L->z;
    TownBuildingRect(L, &bx1, &by1, &bx2, &by2);
    MaterialType wallMat = TownIsResidence(L->kind) ? MAT_BRICK : (L->kind == LOT_MILL || L->kind == LOT_GRANARY) ? MAT_SANDSTONE : MAT_CONCRETE;
    for (int y = by1; y <= by2; y++)
        for (int x = bx1; x <= bx2; x++) {
            SET_FLOOR(x, y, z);
            SetFloorMaterial(x, y, z, TownIsResidence(L->kind) ? MAT_OAK : MAT_CONCRETE);
            ClearFloorNatural(x, y, z);
            SetVegetation(x, y, z - 1, VEG_NONE);
            if (z + 1 < gridDepth) {
                SET_FLOOR(x, y, z + 1);
                SetFloorMaterial(x, y, z + 1, MAT_SLATE);
                ClearFloorNatural(x, y, z + 1);
                MarkChunkDirty(x, y, z + 1);
            }
            bool edge = x == bx1 || x == bx2 || y == by1 || y == by2;
            if (!edge) { MarkChunkDirty(x, y, z); continue; }
            CellPlacementSpec spec = {
                .cellType = CELL_WALL, .wallMat = wallMat, .wallNatural = false,
                .wallFinish = FINISH_SMOOTH, .clearFloor = false, .clearWater = true,
                .surfaceType = SURFACE_BARE
            };
            PlaceCellFull(x, y, z, spec);
        }
    // Door in the middle of the front wall; windows every third cell of the other walls
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, dx, dy;
    TownLocalToWorld(L, doorU, 0, &dx, &dy);
    switch (L->front) {   // one step out of the inside = the wall cell
        case SIDE_N: dy--; break;
        case SIDE_S: dy++; break;
        case SIDE_W: dx--; break;
        case SIDE_E: dx++; break;
    }
    GRID(dx, dy, z) = CELL_DOOR;
    L->doorX = dx; L->doorY = dy;
    // Pave the yard cell in front of the door (a path to the road)
    int px = dx, py = dy;
    switch (L->front) {
        case SIDE_N: py--; break;
        case SIDE_S: py++; break;
        case SIDE_W: px--; break;
        case SIDE_E: px++; break;
    }
    TownPave(px, py, z);
    for (int y = by1; y <= by2; y++)
        for (int x = bx1; x <= bx2; x++) {
            bool corner = (x == bx1 || x == bx2) && (y == by1 || y == by2);
            if (corner || GRID(x, y, z) != CELL_WALL) continue;
            if ((x + y) % 3 != 0) continue;
            if (abs(x - dx) + abs(y - dy) <= 1) continue;
            GRID(x, y, z) = CELL_WINDOW;
            SetWallMaterial(x, y, z, MAT_GLASS);
        }
}

// Furniture. The aisle (u = doorU) stays free from the door to the back wall.
static void TownFurnishHome(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2;
    // Beds along the back wall (every other cell), then up the side walls
    int beds = (w * d) / 6;
    if (beds < 1) beds = 1;
    if (beds > 6) beds = 6;
    int placed = 0;
    for (int u = 0; u < w && placed < beds; u += 2) {
        if (u == doorU) { u--; continue; }
        TownLotFurn(L, u, d - 1, FURNITURE_PLANK_BED, MAT_OAK); placed++;
    }
    for (int v = d - 3; v >= 1 && placed < beds; v -= 2) {
        if (doorU != 0) { TownLotFurn(L, 0, v, FURNITURE_PLANK_BED, MAT_OAK); placed++; }
        if (placed < beds && doorU != w - 1) { TownLotFurn(L, w - 1, v, FURNITURE_PLANK_BED, MAT_OAK); placed++; }
    }
    L->beds = placed;
    // Kitchen and toilet along the front wall, either side of the door
    TownLotFurn(L, doorU - 1 >= 0 ? doorU - 1 : w - 1, 0, FURNITURE_TAP, MAT_GRANITE);
    TownLotFurn(L, doorU + 1 < w ? doorU + 1 : 0, 0, FURNITURE_FRIDGE, MAT_IRON);
    if (w >= 5) TownLotFurn(L, w - 1, 0, FURNITURE_TOILET, MAT_GRANITE);
    else if (d >= 3) TownLotFurn(L, w - 1, 1, FURNITURE_TOILET, MAT_GRANITE);
    if (w >= 5 && d >= 3) {
        TownLotFurn(L, 0, 0, FURNITURE_TABLE, MAT_OAK);
        TownLotFurn(L, 0, 1, FURNITURE_CHAIR, MAT_OAK);
    }
}

// A barracks: a dormitory. Tap and fridge by the door, an aisle from the door to the back
// wall, and beds in pairs of rows with an aisle row between (beds slow walking, they don't
// block it). As many beds as fit (TOWN_MAX_LOT_FURN less the taps and fridge); no toilet.
static void TownFurnishBarracks(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2;
    TownLotFurn(L, doorU - 1 >= 0 ? doorU - 1 : w - 1, 0, FURNITURE_TAP, MAT_GRANITE);
    TownLotFurn(L, doorU + 1 < w ? doorU + 1 : 0, 0, FURNITURE_FRIDGE, MAT_IRON);
    // More taps along the front wall, one per ~8 beds: with one tap for 62 people the line at it
    // kept the dormitory thirsty (a drink takes a while)
    int wantTaps = (w - 1) * (d - 1) * 2 / 3 / 8;
    for (int u = 0, taps = 1; u < w && taps < wantTaps; u += 2) {
        if (u >= doorU - 1 && u <= doorU + 1) continue;
        int before = L->furnCount;
        TownLotFurn(L, u, 0, FURNITURE_TAP, MAT_GRANITE);
        taps += L->furnCount > before;
    }
    int placed = 0;
    for (int v = d - 1; v >= 1; v--) {
        if ((d - 1 - v) % 3 == 2) continue;   // aisle row after every two bed rows
        for (int u = 0; u < w && L->furnCount < TOWN_MAX_LOT_FURN; u++) {
            if (u == doorU) continue;          // the aisle up from the door
            int before = L->furnCount;
            TownLotFurn(L, u, v, FURNITURE_PLANK_BED, MAT_OAK);
            placed += L->furnCount > before;
        }
    }
    L->beds = placed;
}

// The home's fridge holds the household's bread: a one-cell stockpile that takes only bread
static void TownHomePantry(TownLot* L) {
    if (L->fridge < 0) return;
    const Furniture* f = &furniture[L->fridge];
    int sp = CreateStockpile(f->x, f->y, f->z, 1, 1);
    if (sp < 0) return;
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == ITEM_BREAD);
    SetStockpilePriority(sp, 7);   // above the bakery's shelf: bread moves on home
    L->stockpile = sp;
}

static int TownRecipeIndex(WorkshopType type, const char* name) {
    const WorkshopDef* def = &workshopDefs[type];
    for (int r = 0; r < def->recipeCount; r++)
        if (strcmp(def->recipes[r].name, name) == 0) return r;
    return -1;
}

// Bread the bakeries bake up to (counted in stockpiles: the pantries): townBreadPerHome per home
static int TownBreadTarget(void) {
    int t = (TownLotCount(LOT_HOME) + TownLotCount(LOT_BARRACKS)) * townBreadPerHome;
    return t > 0 ? t : townBreadPerHome;
}

// Baking to demand: loaves the town used a day (bread eaten + burgers, each a loaf), averaged over
// the last days, times townBreadDays of stock, capped by the per-home target. With a diner people
// ate fewer loaves, the bakery still baked to the per-home stock and 33 loaves rotted on the
// supermarket's shelves by day 20. Not saved: after a load it starts again from the per-home target.
int townBreadDays = 2;
static float townBreadPerDay = -1.0f;
static int townBreadDayMark = -1, townBreadUsedMark = 0;
static int TownBreadUsed(void) { return mealsEaten[ITEM_BREAD] + mealsEaten[ITEM_BURGER] + mealsEaten[ITEM_SANDWICH]; }
static void TownTrackBreadUse(void) {
    if (townBreadDayMark < 0 || TownBreadUsed() < townBreadUsedMark) {   // first tick, or a reset
        townBreadDayMark = dayNumber; townBreadUsedMark = TownBreadUsed(); townBreadPerDay = -1.0f;
        return;
    }
    if (dayNumber == townBreadDayMark) return;
    float used = (float)(TownBreadUsed() - townBreadUsedMark) / (float)(dayNumber - townBreadDayMark);
    townBreadPerDay = townBreadPerDay < 0.0f ? used : 0.6f * townBreadPerDay + 0.4f * used;
    townBreadDayMark = dayNumber; townBreadUsedMark = TownBreadUsed();
}
static int TownBakeTarget(void) {
    int cap = TownBreadTarget();
    if (townBreadPerDay < 0.0f) return cap;   // no full day measured yet
    int t = (int)ceilf(townBreadPerDay * (float)townBreadDays);
    if (t < townBreadPerHome) t = townBreadPerHome;   // a floor: a quiet day mustn't stop the ovens
    return t < cap ? t : cap;
}
int TownBakeTargetNow(void) { return TownBakeTarget(); }

static void TownLotWorkshop(TownLot* L, int u, int v, WorkshopType type) {
    if (L->wsCount >= TOWN_MAX_LOT_WS) return;
    int x, y;
    TownLocalToWorld(L, u, v, &x, &y);
    if (GetFurnitureAt(x, y, L->z) >= 0) return;
    int ws = CreateWorkshop(x, y, L->z, type);
    if (ws < 0) return;
    L->ws[L->wsCount++] = ws;
    townWsLot[ws] = (short)(L - townLots);
    if (type == WORKSHOP_STOVE) {
        int r = TownRecipeIndex(WORKSHOP_STOVE, "Bake Loaves");
        if (r >= 0) AddBill(ws, r, BILL_DO_UNTIL_X, TownBreadTarget());   // until the pantries hold enough
    }
}

// A tap for the staff, right of the door one row in (behind the front row of stores): a miller
// without one walked 35 game minutes to a tap in the middle of a shift. No toilet: the staff use
// the town's public toilets (a Toilets lot), or a bush.
static void TownStaffAmenities(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, v = d >= 3 ? 1 : 0;
    if (w - 1 > doorU) TownLotFurn(L, w - 1, v, FURNITURE_TAP, MAT_GRANITE);
}

static void TownLotStore(TownLot* L, int u1, int v1, int u2, int v2, ItemType type);

// Public toilets: a row of toilets along the back wall and up the side walls (every cell but the
// aisle from the door), a tap (washbasin) either side of the door
static void TownFurnishToilets(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, n = 0;
    if (doorU - 1 >= 0) TownLotFurn(L, doorU - 1, 0, FURNITURE_TAP, MAT_GRANITE);
    if (doorU + 1 < w) TownLotFurn(L, doorU + 1, 0, FURNITURE_TAP, MAT_GRANITE);
    for (int u = 0; u < w; u++) {
        if (u == doorU) continue;
        int before = L->furnCount;
        TownLotFurn(L, u, d - 1, FURNITURE_TOILET, MAT_GRANITE);
        n += L->furnCount > before;
    }
    for (int v = d - 3; v >= 1; v -= 2) {   // up the sides, a cell apart (walked round, not through)
        int before = L->furnCount;
        if (doorU != 0) TownLotFurn(L, 0, v, FURNITURE_TOILET, MAT_GRANITE);
        if (doorU != w - 1) TownLotFurn(L, w - 1, v, FURNITURE_TOILET, MAT_GRANITE);
        n += L->furnCount - before;
    }
    L->beds = 0;   // no jobs
    (void)n;
}

// Supermarket: bread shelves either side of the aisle, the front row left free (the way in).
// Priority 7, like the pantries: bread moves on from the bakery's shelf (3) to here. While a
// town has a supermarket the pantries take no bread (TownTick), so every loaf ends up here and
// people come to pick theirs up (free for now: no till).
static void TownLotDrinkShelf(TownLot* L, int u1, int v1, int u2, int v2, int priority);
static void TownFurnishMarket(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, v1 = d >= 3 ? 1 : 0;
    int sides[2][2] = { {0, doorU - 1}, {doorU + 1, w - 1} };
    // The chilled drink shelf: the back row right of the aisle (beer and cola from a brewery,
    // bottles.h), when the right side has a row to spare
    bool drinks = doorU + 1 <= w - 1 && d - 1 > v1;
    for (int k = 0; k < 2; k++) {
        if (sides[k][0] > sides[k][1]) continue;
        int before = L->storeCount;
        TownLotStore(L, sides[k][0], v1, sides[k][1], k == 1 && drinks ? d - 2 : d - 1, ITEM_BREAD);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
        // Chilled shelves (fridges, as the pantries): on open shelves a tenth of the bread rotted
        // in a week. A huge market runs out of furniture slots: its last shelves stay unchilled.
        for (int v = v1; v <= d - 1; v++)
            for (int u = sides[k][0]; u <= sides[k][1]; u++) TownLotFurn(L, u, v, FURNITURE_FRIDGE, MAT_IRON);
    }
    if (drinks) TownLotDrinkShelf(L, doorU + 1, d - 1, w - 1, d - 1, 7);
    L->fridge = -1;   // not a pantry
    L->beds = 0;   // no jobs: the haulers stock it
}

// A store inside a lot: a stockpile over local cells (u1,v1)-(u2,v2) that takes only one item type
static void TownLotStore(TownLot* L, int u1, int v1, int u2, int v2, ItemType type) {
    if (L->storeCount >= TOWN_MAX_LOT_STORES) return;
    int ax, ay, bx, by;
    TownLocalToWorld(L, u1, v1, &ax, &ay);
    TownLocalToWorld(L, u2, v2, &bx, &by);
    TownNormRect(&ax, &ay, &bx, &by);
    int sp = CreateStockpile(ax, ay, L->z, bx - ax + 1, by - ay + 1);
    if (sp < 0) return;
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == type);
    L->stores[L->storeCount++] = sp;
}

// Granary: the floor either side of the aisle stores wheat and flour (priority 5: above the farm's
// barn, below the mill's granary and the bakery's flour store)
static void TownFurnishGranary(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2;
    int sides[2][2] = { {0, doorU - 1}, {doorU + 1, w - 1} };
    for (int k = 0; k < 2; k++) {
        if (sides[k][0] > sides[k][1]) continue;
        TownLotStore(L, sides[k][0], 0, sides[k][1], d - 1, ITEM_WHEAT);
        int sp = L->stores[L->storeCount - 1];
        SetStockpileFilter(sp, ITEM_FLOUR, true);
        SetStockpilePriority(sp, 5);
    }
    L->beds = 0;   // no jobs: the haulers fill and empty it
}

// Everything of a type lying in the lot, stored or not (new seed waits on its store's cell
// until someone carries it in)
int TownLotStock(int lot, int itemType) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return 0;
    const TownLot* L = &townLots[lot];
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || it->type != itemType || (int)it->z != L->z) continue;
        if (it->state != ITEM_ON_GROUND && it->state != ITEM_IN_STOCKPILE) continue;
        int x = (int)(it->x / CELL_SIZE), y = (int)(it->y / CELL_SIZE);
        if (x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2) n += it->stackCount;
    }
    return n;
}

int TownLotStoreRoom(int lot) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return 0;
    const TownLot* L = &townLots[lot];
    int n = 0;
    if (L->stockpile >= 0 && stockpiles[L->stockpile].active) n += stockpiles[L->stockpile].maxStackSize;
    for (int i = 0; i < L->storeCount; i++) {
        const Stockpile* s = &stockpiles[L->stores[i]];
        if (s->active) n += s->width * s->height * s->maxStackSize;
    }
    return n;
}

TownFarmStats TownFarmStatsOf(int lot) {
    TownFarmStats st = {0};
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active || !TownIsFarm(townLots[lot].kind)) return st;
    const TownLot* L = &townLots[lot];
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) {
            FarmCell fc = FARM(x, y, L->z);
            if (fc.desiredCropType == CROP_NONE && !HasFarmDesignation(x, y, L->z)) continue;
            st.fields++;
            if (fc.tilled) { st.tilled++; st.fertilitySum += fc.fertility; }
            if (fc.weedLevel >= WEED_THRESHOLD) st.heavyWeeds++;
            if (fc.cropType == CROP_NONE) st.waiting++;
            else if (fc.growthStage == CROP_STAGE_RIPE) st.ripe++;
            else st.growing++;
        }
    return st;
}

static int TownStockAll(ItemType type);
int TownTotalStock(int itemType) { return TownStockAll((ItemType)itemType); }

// Wheat and flour a town's stores can hold (barns, granaries, the mill's and bakeries' stores)
int TownStoreCapacity(void) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active) continue;
        for (int i = 0; i < L->storeCount; i++) {
            const Stockpile* sp = &stockpiles[L->stores[i]];
            if (sp->active && (sp->allowedTypes[ITEM_WHEAT] || sp->allowedTypes[ITEM_FLOUR]))
                n += sp->width * sp->height * sp->maxStackSize;
        }
    }
    return n;
}

// Bakery: stoves and counters along the back wall (Bake Loaves needs a prep surface within 2),
// the flour delivery spot left of the door, a tap and a toilet on the right
static void TownFurnishBakery(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, stoves = 0, k = 0;
    for (int u = 0; u < w; u++) {
        if (u == doorU) continue;
        bool stove = (k++ % 2) == 0;
        if (stove && u == w - 1 && k > 1) stove = false;   // a lone stove at the end would lack a counter
        TownLotWorkshop(L, u, d - 1, stove ? WORKSHOP_STOVE : WORKSHOP_COUNTER);
        stoves += stove;
    }
    if (stoves > 0 && (k % 2) == 1) {   // the last one was a stove: give it a counter in front
        int lastU = w - 1 == doorU ? w - 2 : w - 1;
        if (d >= 3) TownLotWorkshop(L, lastU, d - 2, WORKSHOP_COUNTER);
    }
    L->beds = stoves;
    int supplyU = doorU - 1 >= 0 ? doorU - 1 : doorU + 1;
    TownLocalToWorld(L, supplyU, 0, &L->supplyX, &L->supplyY);
    if (doorU - 2 >= 0) {   // the flour store, left of the delivery spot: ranks high, flour comes here
        TownLotStore(L, 0, 0, doorU - 2, 0, ITEM_FLOUR);
        if (L->storeCount > 0) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    // The bread shelf right of the door: bread goes a few cells, not across town, before it can
    // rot by the stoves (it did: a third of the bread rotted there in autumn, when the harvest kept
    // every hauler busy). It counts for the bakers' "until N"; the pantries rank higher, so bread
    // moves on from the shelf to the homes.
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 0, w - 1, 0, ITEM_BREAD);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 3);
    }
    TownStaffAmenities(L);
}

// Mill: querns along the back wall (Grind Wheat: 2 wheat -> 1 flour), a granary in the front
// half left of the door, the wheat delivery spot right of the door
static void TownFurnishMill(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, querns = 0;
    int r = TownRecipeIndex(WORKSHOP_QUERN, "Mill Flour");
    for (int u = 0; u < w; u++) {
        if (u == doorU) continue;
        int before = L->wsCount;
        TownLotWorkshop(L, u, d - 1, WORKSHOP_QUERN);
        if (L->wsCount > before) {
            if (r >= 0) AddBill(L->ws[L->wsCount - 1], r, BILL_DO_UNTIL_X, townFlourTarget);   // until the bakeries hold enough
            querns++;
        }
    }
    L->beds = (querns + 1) / 2;   // a miller minds two querns (the grind is slow, the stones wait)
    if (doorU - 1 >= 0) {   // the granary ranks above the farm's barn: wheat moves on to the mill
        TownLotStore(L, 0, 0, doorU - 1, d >= 3 ? d - 2 : 0, ITEM_WHEAT);
        if (L->storeCount > 0) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    int supplyU = doorU + 1 < w ? doorU + 1 : doorU - 1;
    TownLocalToWorld(L, supplyU, 0, &L->supplyX, &L->supplyY);
    // The flour store, front row right of the delivery spot: flour is stacked where it is ground
    // (a quern drops single flour; a bake needs a stack of 4), counts for "until N" (the mill stops
    // instead of covering its floor), and ranks below the bakery's store so it moves on. Without it,
    // when every resident had a job, nobody was free to carry the singles and the town starved.
    if (doorU + 2 < w) {
        TownLotStore(L, doorU + 2, 0, w - 1, 0, ITEM_FLOUR);
        if (L->storeCount > 0) SetStockpilePriority(L->stores[L->storeCount - 1], 3);
    }
    TownStaffAmenities(L);
}

// The cell of a farm's front row at its corner (where the seed store goes)
static void TownFarmCorner(const TownLot* L, int* x, int* y) {
    switch (L->front) {
        case SIDE_N: *x = L->x1; *y = L->y1; break;
        case SIDE_S: *x = L->x1; *y = L->y2; break;
        case SIDE_W: *x = L->x1; *y = L->y1; break;
        case SIDE_E: default: *x = L->x2; *y = L->y1; break;
    }
}

// The top-left cell of the 2x2 compost corner: the back of the field, on the seed store's side
static void TownFarmCompostCorner(const TownLot* L, int* x, int* y) {
    switch (L->front) {
        case SIDE_N: *x = L->x1; *y = L->y2 - 1; break;
        case SIDE_S: *x = L->x1; *y = L->y1; break;
        case SIDE_W: *x = L->x2 - 1; *y = L->y1; break;
        case SIDE_E: default: *x = L->x1; *y = L->y1; break;
    }
}

// The compost corner: a compost pile (work tile, output tile) with a compost store under its
// output. Harvests leave straw where they drop the wheat (TownNoteHarvest) and tilling grass
// leaves sods: the pile's deliveries fetch them straight from the field (no straw store: that is
// one more haul per harvest, and deliveries rank above hauling, so the harvest waits), anyone
// turns the heap, farmhands spread the compost. The bill runs only while the compost store has
// room (a passive bill stops itself when no stockpile takes its output).
static void TownFarmCompost(TownLot* L, int cx, int cy) {
    int ws = CreateWorkshop(cx, cy, L->z, WORKSHOP_COMPOST_PILE);
    if (ws >= 0) {
        if (L->wsCount < TOWN_MAX_LOT_WS) L->ws[L->wsCount++] = ws;
        townWsLot[ws] = (short)(L - townLots);
        int r = TownRecipeIndex(WORKSHOP_COMPOST_PILE, "Compost Heap");
        if (r >= 0) AddBill(ws, r, BILL_DO_FOREVER, 0);
    }
    if (L->storeCount >= TOWN_MAX_LOT_STORES) return;
    int sp = CreateStockpile(cx + 1, cy + 1, L->z, 1, 1);
    if (sp < 0) return;
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == ITEM_COMPOST);
    L->stores[L->storeCount++] = sp;
}

int townBeetHarvests = 0;

int TownFarmCrop(int lot) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return CROP_NONE;
    if (townLots[lot].kind == LOT_FARM) return CROP_WHEAT;
    if (townLots[lot].kind == LOT_BEET_FARM) return CROP_SUGAR_BEET;
    if (townLots[lot].kind == LOT_FLAX_FARM) return CROP_FLAX;
    return CROP_NONE;
}

// What a town farm's barn keeps: its crop's harvest
static ItemType TownFarmHarvestItem(CropType crop) {
    return crop == CROP_SUGAR_BEET ? ITEM_SUGAR_BEET : crop == CROP_FLAX ? ITEM_FLAX_FIBER : ITEM_WHEAT;
}

// Farm: a field (the farming designations: till, plant, tend, harvest) of wheat, sugar beet on a
// beet farm or flax on a flax farm, behind a barn row along the road, a seed store in the front corner with a seed per
// field cell to start with, a compost corner at the back of the field
static void TownFurnishFarm(TownLot* L) {
    int sx, sy, fields = 0;
    CropType crop = (CropType)TownFarmCrop((int)(L - townLots));
    ItemType seed = (ItemType)SeedTypeForCrop(crop), harvest = TownFarmHarvestItem(crop);
    TownFarmCorner(L, &sx, &sy);
    L->doorX = sx; L->doorY = sy;
    int sp = CreateStockpile(sx, sy, L->z, 1, 1);
    if (sp >= 0) {
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == (int)seed);
        L->stores[L->storeCount++] = sp;
    }
    // The barn: the rest of the road-side row stores the harvest. A quern grinds from a stack
    // of 2, and a harvest drops single wheat: only stored wheat stacks, so the barn feeds the mill
    bool frontNS = L->front == SIDE_N || L->front == SIDE_S;
    int bx1 = frontNS ? L->x1 + 1 : sx, bx2 = frontNS ? L->x2 : sx;
    int by1 = frontNS ? sy : L->y1 + 1, by2 = frontNS ? sy : L->y2;
    if (L->front == SIDE_E) { by1 = L->y1 + 1; by2 = L->y2; }
    // The far end of the row: a tap for the farmhands (they walked home to drink). No toilet:
    // the town's public toilets (a Toilets lot), or a bush.
    int tx = frontNS ? bx2 : bx1, ty = frontNS ? by1 : by2;
    int tap = SpawnFurniture(tx, ty, L->z, FURNITURE_TAP, MAT_GRANITE);
    if (tap >= 0 && L->furnCount < TOWN_MAX_LOT_FURN) { L->furn[L->furnCount++] = tap; townFurnOwner[tap] = TOWN_OWNER_PUBLIC; }
    if (frontNS) bx2 -= 1; else by2 -= 1;
    int barn = CreateStockpile(bx1, by1, L->z, bx2 - bx1 + 1, by2 - by1 + 1);
    if (barn >= 0) {
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(barn, (ItemType)t, t == (int)harvest);
        SetStockpilePriority(barn, 4);   // below the mill's granary
        L->stores[L->storeCount++] = barn;
    }
    int cx, cy;
    TownFarmCompostCorner(L, &cx, &cy);
    TownFarmCompost(L, cx, cy);
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) {
            if (x >= bx1 && x <= bx2 && y >= by1 && y <= by2) continue;   // barn
            if (x == tx && y == ty) continue;                               // tap
            if (x == sx && y == sy) continue;                               // seed store
            if ((y == cy && (x == cx || x == cx + 1)) || (x == cx + 1 && y == cy + 1)) continue;   // compost pile, store
            if (!DesignateFarm(x, y, L->z)) continue;
            FarmCell* fc = GetFarmCell(x, y, L->z);
            if (fc) fc->desiredCropType = (uint8_t)crop;
            fields++;
        }
    // Farmhands: on shift they work the field (tend, sow, harvest); off shift anyone idle helps
    int perHand = crop == CROP_SUGAR_BEET ? TOWN_BEET_CELLS_PER_HAND : crop == CROP_FLAX ? TOWN_FLAX_CELLS_PER_HAND : TOWN_FARM_CELLS_PER_HAND;
    L->beds = (fields + perHand - 1) / perHand;
    if (L->beds < 1) L->beds = 1;
    for (int left = fields; left > 0; left -= ItemMaxStack(seed)) {
        int idx = SpawnItem(sx * CELL_SIZE + CELL_SIZE * 0.5f, sy * CELL_SIZE + CELL_SIZE * 0.5f, (float)L->z, seed);
        if (idx >= 0) items[idx].stackCount = left < ItemMaxStack(seed) ? left : ItemMaxStack(seed);
    }
}

// ---------------------------------------------------------------------------
// Pasture: the whole lot is grass in a railing ring, a gate in the middle of the road side. Just
// inside the gate: a trough on one side, a tap on the other, a hay store in the front corner.
// Cells counted from the road: u along the front, v into the lot (0 = the ring on the road side).
// ---------------------------------------------------------------------------

#define TOWN_HAY_CELLS_PER_HEAD 2
int townPastureCellsPerCow = 50;   // ~one cow per 40-50 grass cells without traffic (pasture scenario)

static void TownLotCell(const TownLot* L, int u, int v, int* x, int* y) {
    switch (L->front) {
        case SIDE_N: *x = L->x1 + u; *y = L->y1 + v; break;
        case SIDE_S: *x = L->x2 - u; *y = L->y2 - v; break;
        case SIDE_W: *x = L->x1 + v; *y = L->y2 - u; break;
        case SIDE_E: default: *x = L->x2 - v; *y = L->y1 + u; break;
    }
}

// A pasture's muck corner (TownFurnishPasture): the pile's two cells along x at the back corner,
// the dung heap's two beside them, one row further in
static void TownPastureMuck(TownLot* L, int w, int d) {
    if (w < 5 || d < 5) return;
    int bx, by;
    TownLotCell(L, 1, d - 2, &bx, &by);
    int cx = bx + 1 <= L->x2 - 1 ? bx : bx - 1, cy = by;
    int hy = cy + 1 <= L->y2 - 1 ? cy + 1 : cy - 1;
    if (L->wsCount < TOWN_MAX_LOT_WS) {
        int ws = CreateWorkshop(cx, cy, L->z, WORKSHOP_COMPOST_PILE);
        if (ws >= 0) {
            L->ws[L->wsCount++] = ws;
            townWsLot[ws] = (short)(L - townLots);
            int r = TownRecipeIndex(WORKSHOP_COMPOST_PILE, "Manure Heap");
            if (r >= 0) AddBill(ws, r, BILL_DO_FOREVER, 0);
        }
    }
    if (L->storeCount >= TOWN_MAX_LOT_STORES) return;
    int sp = CreateStockpile(cx, hy, L->z, 2, 1);
    if (sp < 0) return;
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == ITEM_MANURE);
    L->stores[L->storeCount++] = sp;
}

static void TownFurnishPasture(TownLot* L) {
    int z = L->z;
    bool frontNS = L->front == SIDE_N || L->front == SIDE_S;
    int w = frontNS ? L->x2 - L->x1 + 1 : L->y2 - L->y1 + 1;   // along the road
    int d = frontNS ? L->y2 - L->y1 + 1 : L->x2 - L->x1 + 1;   // into the lot
    int gateU = w / 2, gx, gy;
    TownLotCell(L, gateU, 0, &gx, &gy);
    L->doorX = gx; L->doorY = gy;
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) {
            bool ring = x == L->x1 || x == L->x2 || y == L->y1 || y == L->y2;
            if (!ring) {   // fresh grass on the ground below the walking level
                if (z > 0 && GetVegetation(x, y, z - 1) < VEG_GRASS_TALL) SetVegetation(x, y, z - 1, VEG_GRASS_TALL);
                continue;
            }
            GRID(x, y, z) = (x == gx && y == gy) ? CELL_GATE : CELL_RAILING;
            SetWallMaterial(x, y, z, MAT_OAK);
            ClearWallNatural(x, y, z);
            MarkChunkDirty(x, y, z);
        }
    int tx, ty, px, py;
    TownLotCell(L, gateU + 1, 1, &tx, &ty);
    int trough = SpawnFurniture(tx, ty, z, FURNITURE_TROUGH, MAT_OAK);
    if (trough >= 0 && L->furnCount < TOWN_MAX_LOT_FURN) { L->furn[L->furnCount++] = trough; townFurnOwner[trough] = TOWN_OWNER_PUBLIC; }
    TownLotCell(L, gateU - 1, 1, &px, &py);
    int tap = SpawnFurniture(px, py, z, FURNITURE_TAP, MAT_GRANITE);
    if (tap >= 0 && L->furnCount < TOWN_MAX_LOT_FURN) { L->furn[L->furnCount++] = tap; townFurnOwner[tap] = TOWN_OWNER_PUBLIC; }
    // The starting herd: a bull and cows, one per townPastureCellsPerCow grass cells (two at least)
    int inside = (w - 2) * (d - 2);
    int herd = townPastureCellsPerCow > 0 ? inside / townPastureCellsPerCow : 2;
    if (herd < 2) herd = 2;
    // The hay stores: in the front row inside the ring, either side of the tap and trough, sized to
    // the herd the spring grass grows it to (one head per ~35 grass cells: an 18x14 pasture went from
    // 3 to 5 in the town): TOWN_HAY_CELLS_PER_HEAD cells a head, a cell holds a stack of 10 straw
    // (FEED_BITES_PER_ITEM bites each), a cow eats ~5 bites a day: 20 straw is ~16 days on hay
    // alone, the autumn and winter the grass hardly grows in, topped up by the autumn harvests
    int grown = inside / 35;
    if (grown < herd + 1) grown = herd + 1;
    int want = grown * TOWN_HAY_CELLS_PER_HEAD;
    int room[2] = { gateU - 2, (w - 2) - (gateU + 2) + 1 };   // cells free left of the tap, right of the trough
    int take[2] = { want / 2, want - want / 2 };
    for (int s = 0; s < 2; s++) if (take[s] > room[s]) { take[1 - s] += take[s] - room[s]; take[s] = room[s]; }
    for (int s = 0; s < 2; s++) if (take[s] > room[s]) take[s] = room[s];
    int spans[2][2] = {{gateU - 1 - take[0], gateU - 2}, {gateU + 2, gateU + 1 + take[1]}};
    for (int s = 0; s < 2 && L->storeCount < TOWN_MAX_LOT_STORES; s++) {
        int u1 = spans[s][0], u2 = spans[s][1];
        if (take[s] <= 0 || u2 < u1) continue;
        int hx1, hy1, hx2, hy2;
        TownLotCell(L, u1, 1, &hx1, &hy1);
        TownLotCell(L, u2, 1, &hx2, &hy2);
        int sx = hx1 < hx2 ? hx1 : hx2, sy = hy1 < hy2 ? hy1 : hy2;
        int sp = CreateStockpile(sx, sy, z, abs(hx2 - hx1) + 1, abs(hy2 - hy1) + 1);
        if (sp < 0) continue;
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, ItemIsFodder((ItemType)t));
        L->stores[L->storeCount++] = sp;
    }
    // The muck corner, at the back: a compost pile that takes only manure and the dung heap beside
    // it. The cows drop their pats where they graze (animals.c), haulers gather them on the dung
    // heap, anyone turns the heap, and haulers carry the compost to the farms' compost stores:
    // three a trip, where the farms' own piles fetched pat by pat from across the town (deliveries
    // carry one unit, and rank above the harvest).
    TownPastureMuck(L, w, d);
    for (int c = 0; c < herd; c++) {
        int cx, cy;
        TownLotCell(L, 1 + (c * 3) % (w - 2), 2 + (c * 2) % (d - 3 > 0 ? d - 3 : 1), &cx, &cy);
        int idx = SpawnLivestockAt(SPECIES_COW, cx, cy, z, true);
        if (c == 0) LivestockSetMale(idx, true);
    }
    // Herders: one per six head
    L->beds = (herd + 5) / 6;
}

// A store for several item types (TownLotStore takes one)
static void TownLotStoreTypes(TownLot* L, int u1, int v1, int u2, int v2, const ItemType* types, int n) {
    int before = L->storeCount;
    TownLotStore(L, u1, v1, u2, v2, types[0]);
    if (L->storeCount == before) return;
    for (int i = 1; i < n; i++) SetStockpileFilter(L->stores[L->storeCount - 1], types[i], true);
}

// Butcher: butcher blocks and stoves along the back wall (Butcher Cow: a cow carcass -> cowMeatYield
// raw meat and a hide; Cook Meat Batch at the stove until townMeatTarget: cooking all of it was tried
// and rotted more (32 against 13 in a year): the chilled meat store holds 10, the rest lay by the stove), the carcass store left of the
// door (ranks high: the slaughtered cow comes here from the pasture), the meat store right of it
int townMeatTarget = 24;
// Smoked meat the smokehouse makes up to (setting townSmokedTarget). It smokes only raw meat the
// stove won't get to (TownTick): a cow's 40 raw against a 24 cooked target left the rest to rot.
// Smoked it keeps a month: the diner makes burgers from it when there is no fresh meat (winter).
int townSmokedTarget = 40;
static void TownFurnishButcher(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, blocks = 0, stoves = 0, k = 0;
    int rCow = TownRecipeIndex(WORKSHOP_BUTCHER, "Butcher Cow");
    int rCarcass = TownRecipeIndex(WORKSHOP_BUTCHER, "Butcher Carcass");
    int rCook = TownRecipeIndex(WORKSHOP_STOVE, "Cook Meat Batch");
    int rSmoke = TownRecipeIndex(WORKSHOP_SMOKEHOUSE, "Smoke Meat Batch");
    // Along the back wall: a block, a stove, a smokehouse, a stove (one worker: one block is enough)
    for (int u = 0; u < w && blocks + stoves < 4; u++) {
        if (u == doorU) continue;
        int slot = k++ % 4;
        bool block = slot == 0;
        int before = L->wsCount;
        if (slot == 2) {
            TownLotWorkshop(L, u, d - 1, WORKSHOP_SMOKEHOUSE);
            if (L->wsCount == before) continue;
            if (rSmoke >= 0) AddBill(L->ws[L->wsCount - 1], rSmoke, BILL_DO_UNTIL_X, townSmokedTarget);
            stoves++;   // counts as a cooking place
        } else if (block) {
            TownLotWorkshop(L, u, d - 1, WORKSHOP_BUTCHER);
            if (L->wsCount == before) continue;
            int ws = L->ws[L->wsCount - 1];
            if (rCow >= 0) AddBill(ws, rCow, BILL_DO_FOREVER, 0);
            if (rCarcass >= 0) AddBill(ws, rCarcass, BILL_DO_FOREVER, 0);
            blocks++;
        } else {
            // A stove here bakes nothing: TownLotWorkshop gives it a bread bill, taken off again
            TownLotWorkshop(L, u, d - 1, WORKSHOP_STOVE);
            if (L->wsCount == before) continue;
            int ws = L->ws[L->wsCount - 1];
            while (workshops[ws].billCount > 0) RemoveBill(ws, 0);
            if (rCook >= 0) AddBill(ws, rCook, BILL_DO_UNTIL_X, townMeatTarget);
            stoves++;
        }
    }
    // One butcher (a second with two pastures: TownTick): on shift a worker stays on the lot, and a butcher has work only now and then; two
    // sat idle and the town lost the hands (a third fewer harvests in a year). Tried again for
    // company, 2026-12-16, with homes for them: harvests 357 -> 267 in 28 days, and slower
    // loneliness (socialDrainGH 72) already kept the lone shopkeepers content
    L->beds = blocks + stoves > 0 ? 1 : 0;
    static const ItemType carcasses[] = { ITEM_COW_CARCASS, ITEM_CARCASS };
    static const ItemType meat[] = { ITEM_COOKED_MEAT, ITEM_RAW_MEAT, ITEM_SMOKED_MEAT, ITEM_HIDE };
    // Both stores chilled (fridges, as the supermarket's shelves): meat on open shelves rotted
    // before the town ate it (cooked meat keeps 5 days, raw 2, a carcass 1)
    if (doorU - 1 >= 0) {
        int before = L->storeCount;
        TownLotStoreTypes(L, 0, 0, doorU - 1, 0, carcasses, 2);
        if (L->storeCount > before) {
            SetStockpilePriority(L->stores[L->storeCount - 1], 7);
            for (int u = 0; u <= doorU - 1; u++) TownLotFurn(L, u, 0, FURNITURE_FRIDGE, MAT_IRON);
        }
    }
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStoreTypes(L, doorU + 1, 0, w - 1, 0, meat, 4);
        if (L->storeCount > before) {
            SetStockpilePriority(L->stores[L->storeCount - 1], 3);
            for (int u = doorU + 1; u < w; u++) TownLotFurn(L, u, 0, FURNITURE_FRIDGE, MAT_IRON);
        }
    }
    // A second chilled row of meat behind the front stores, left of the door: a cow is 40 meat,
    // the front row held 10 and the rest rotted by the stove (~30 a year). Right of the door (not
    // the tap's cell) the smokehouse's straw: the farms' compost piles used all theirs and the
    // pastures' is the herds', so the smokehouse never smoked (harvests send straw here, as hay).
    // Only when the lot has a free row in front of the back wall's workshops.
    if (d >= 4) {
        if (doorU - 1 >= 0) {
            int before = L->storeCount;
            TownLotStoreTypes(L, 0, 1, doorU - 1, 1, meat, 3);   // meat only: hides stay in front
            if (L->storeCount > before) {
                SetStockpilePriority(L->stores[L->storeCount - 1], 3);
                for (int u = 0; u <= doorU - 1; u++) TownLotFurn(L, u, 1, FURNITURE_FRIDGE, MAT_IRON);
            }
        }
        if (doorU + 1 <= w - 2) {
            int before = L->storeCount;
            TownLotStore(L, doorU + 1, 1, w - 2, 1, ITEM_STRAW);
            if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 5);
        }
    }
    // A third chilled row in front of the workshops, both sides of the door's aisle (the workshops
    // are single cells, worked standing on them): four meat cells held raw, a hide, raw and smoked
    // in small stacks, and the rest of a cow lay by the block (2026-12-15). Only the row behind the
    // second one, never the workshops' own row.
    if (d >= 4) {
        for (int side = 0; side < 2; side++) {
            int u1 = side == 0 ? 0 : doorU + 1, u2 = side == 0 ? doorU - 1 : w - 1;
            if (u2 < u1) continue;
            int before = L->storeCount;
            TownLotStoreTypes(L, u1, d - 2, u2, d - 2, meat, 3);   // meat only
            if (L->storeCount > before) {
                SetStockpilePriority(L->stores[L->storeCount - 1], 3);
                for (int u = u1; u <= u2; u++) TownLotFurn(L, u, d - 2, FURNITURE_FRIDGE, MAT_IRON);
            }
        }
    }
    L->fridge = -1;   // not a pantry
    TownStaffAmenities(L);
}

// Dairy: counters along the back wall (Make Cheese: a pot's milk -> a wedge, until
// townCheeseTarget), clay pots on a chilled shelf left of the door (the empty ones stacked on its
// first cell, the rest free: a full pot comes back to an empty cell, it doesn't stack; with a pot on
// every cell the milkers found no cell and left the full pots in the pasture), a chilled cheese
// shelf right of it, a tap. One worker:
// milks the pastures' cows (TownJobAllowed lets them in) and makes the cheese. Milk keeps 2 days,
// in a pot on a fridge 16; cheese two months.
int townCheeseTarget = 30;
static void TownFurnishDairy(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, counters = 0;
    int r = TownRecipeIndex(WORKSHOP_COUNTER, "Make Cheese");
    for (int u = 0; u < w && counters < 1; u++) {
        if (u == doorU) continue;
        int before = L->wsCount;
        TownLotWorkshop(L, u, d - 1, WORKSHOP_COUNTER);
        if (L->wsCount == before) continue;
        if (r >= 0) AddBill(L->ws[L->wsCount - 1], r, BILL_DO_UNTIL_X, townCheeseTarget);
        counters++;
    }
    L->beds = counters > 0 ? 1 : 0;
    if (doorU - 1 >= 0) {
        int before = L->storeCount;
        TownLotStore(L, 0, 0, doorU - 1, 0, ITEM_CLAY_POT);
        if (L->storeCount > before) {
            SetStockpilePriority(L->stores[L->storeCount - 1], 8);
            for (int u = 0; u <= doorU - 1; u++) TownLotFurn(L, u, 0, FURNITURE_FRIDGE, MAT_IRON);
            int pots = doorU - 1 > 0 ? doorU - 1 : 1, x, y;   // as many as there are cells to come back to
            TownLocalToWorld(L, 0, 0, &x, &y);
            int p = SpawnItem(x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, (float)L->z, ITEM_CLAY_POT);
            if (p >= 0) items[p].stackCount = pots;
        }
    }
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 0, w - 1, 0, ITEM_CHEESE);
        if (L->storeCount > before) {
            SetStockpilePriority(L->stores[L->storeCount - 1], 7);
            for (int u = doorU + 1; u < w; u++) TownLotFurn(L, u, 0, FURNITURE_FRIDGE, MAT_IRON);
        }
    }
    L->fridge = -1;   // not a pantry
    TownStaffAmenities(L);
}

// A two-cell workshop (a tanning rack, a cobbler's bench: "XO" along world x) at local (u, v) and
// a neighbour cell beside it along the wall or, in a lot whose wall runs north-south, one row in.
// Both cells inside the lot, off the door's aisle, free. False: no room.
static bool TownLotWorkshopWide(TownLot* L, int u, int v, WorkshopType type) {
    if (L->wsCount >= TOWN_MAX_LOT_WS) return false;
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, x, y;
    TownLocalToWorld(L, u, v, &x, &y);
    if (u == doorU || GetFurnitureAt(x, y, L->z) >= 0) return false;
    static const int nu[4] = { 1, -1, 0, 0 }, nv[4] = { 0, 0, -1, 1 };
    for (int k = 0; k < 4; k++) {
        int u2 = u + nu[k], v2 = v + nv[k], x2, y2;
        if (u2 < 0 || u2 >= w || v2 < 0 || v2 >= d || u2 == doorU) continue;
        TownLocalToWorld(L, u2, v2, &x2, &y2);
        if (y2 != y || abs(x2 - x) != 1 || GetFurnitureAt(x2, y2, L->z) >= 0) continue;
        int ws = CreateWorkshop(x < x2 ? x : x2, y, L->z, type);
        if (ws < 0) continue;
        L->ws[L->wsCount++] = ws;
        townWsLot[ws] = (short)(L - townLots);
        return true;
    }
    return false;
}

// Tannery (2026-12-20): two tanning racks and a cobbler's bench along the back wall, the hides
// and leather left of the door, the shoe shelf right of it, a tap. One worker: lays the butcher's
// hides in the racks (half an hour, then two days in the liquor: Tan Hide Slowly) and makes shoes
// (a leather, two pairs) until townShoesTarget. People whose shoes wear through take a pair
// from the shelf (shoes.c).
int townShoesTarget = 6;
static void TownFurnishTannery(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, racks = 0, benches = 0;
    int rTan = TownRecipeIndex(WORKSHOP_TANNING_RACK, "Tan Hide Slowly");
    int rShoes = TownRecipeIndex(WORKSHOP_TAILOR, "Make Shoes");
    for (int u = 0; u < w && (racks < 2 || benches < 1); u++) {
        bool bench = racks >= 1 && benches == 0;   // rack, bench, rack
        int before = L->wsCount;
        if (!TownLotWorkshopWide(L, u, d - 1, bench ? WORKSHOP_TAILOR : WORKSHOP_TANNING_RACK)) continue;
        int ws = L->ws[before];
        if (bench) { if (rShoes >= 0) AddBill(ws, rShoes, BILL_DO_UNTIL_X, townShoesTarget); benches++; }
        else { if (rTan >= 0) AddBill(ws, rTan, BILL_DO_FOREVER, 0); racks++; }
        if (u + 1 < w) u++;   // the rack took the next cell along the wall (or one row in)
    }
    L->beds = racks + benches > 0 ? 1 : 0;
    static const ItemType hides[] = { ITEM_HIDE, ITEM_LEATHER };
    if (doorU - 1 >= 0) {
        int before = L->storeCount;
        TownLotStoreTypes(L, 0, 0, doorU - 1, 0, hides, 2);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 6);   // above the butcher's (3)
    }
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 0, w - 1, 0, ITEM_SHOES);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    L->fridge = -1;   // not a pantry
    TownStaffAmenities(L);
}

// A shelf of beer and cola over local cells (u1,v1)-(u2,v2), on fridges (a cold drink)
static void TownLotDrinkShelf(TownLot* L, int u1, int v1, int u2, int v2, int priority) {
    static const ItemType drinks[] = { ITEM_BEER, ITEM_COLA };
    int before = L->storeCount;
    TownLotStoreTypes(L, u1, v1, u2, v2, drinks, 2);
    if (L->storeCount == before) return;
    SetStockpilePriority(L->stores[L->storeCount - 1], priority);
    for (int v = v1; v <= v2; v++)
        for (int u = u1; u <= u2; u++) TownLotFurn(L, u, v, FURNITURE_FRIDGE, MAT_IRON);
}

// Brewery (2026-12-26): two brewing vats on the back wall with a tap between them (the water), the
// empties rack left of the door (a starter crate of townBottleCrate bottles on it: the loop runs
// before any glass is made), the drinks right of it (priority 3: they move on to the diners' and
// supermarkets' drink shelves). One worker: washes the bottles and starts a batch (half an hour),
// the vat brews by itself (beer 12 h, cola 4 h). Haulers bring bottles, wheat and beets to the
// vats and the drunk bottles back to the rack (bottles.h).
int townBeerTarget = 12;
int townColaTarget = 12;
static void TownFurnishBrewery(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, vats = 0, k = 0, u = 0;
    int rBeer = TownRecipeIndex(WORKSHOP_BREWING_VAT, "Brew Beer");
    int rCola = TownRecipeIndex(WORKSHOP_BREWING_VAT, "Brew Cola");
    for (; u < w && k < 3; u++) {   // beer vat, tap, cola vat
        if (u == doorU) continue;
        if (k == 1) { TownLotFurn(L, u, d - 1, FURNITURE_TAP, MAT_GRANITE); k++; continue; }
        int before = L->wsCount;
        TownLotWorkshop(L, u, d - 1, WORKSHOP_BREWING_VAT);
        if (L->wsCount == before) continue;
        bool beer = k == 0;
        int r = beer ? rBeer : rCola;
        if (r >= 0) AddBill(L->ws[L->wsCount - 1], r, BILL_DO_UNTIL_X, beer ? townBeerTarget : townColaTarget);
        vats++; k++;
    }
    // The kegs (2026-12-26): a second trio on the rest of the back wall (beer keg vat, tap, cola keg
    // vat) where there is room for it and its racks right of the door: empty kegs one row in (they
    // come back here from the diners' taps), the full ones in front of the vats. A smaller brewery
    // stays bottles only.
    int kegCells = 0;
    for (int uu = u; uu < w; uu++) kegCells += uu != doorU;
    bool kegs = vats == 2 && kegCells >= 3 && d >= 4 && doorU + 2 <= w - 1;
    int rBeerKeg = TownRecipeIndex(WORKSHOP_BREWING_VAT, "Fill Beer Keg");
    int rColaKeg = TownRecipeIndex(WORKSHOP_BREWING_VAT, "Fill Cola Keg");
    for (k = 0; kegs && u < w && k < 3; u++) {
        if (u == doorU) continue;
        if (k == 1) { TownLotFurn(L, u, d - 1, FURNITURE_TAP, MAT_GRANITE); k++; continue; }
        int before = L->wsCount;
        TownLotWorkshop(L, u, d - 1, WORKSHOP_BREWING_VAT);
        if (L->wsCount == before) continue;
        int r = k == 0 ? rBeerKeg : rColaKeg;
        if (r >= 0) AddBill(L->ws[L->wsCount - 1], r, BILL_DO_UNTIL_X, townFullKegTarget);
        k++;
    }
    if (kegs) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 1, w - 2, 1, ITEM_EMPTY_KEG);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
        static const ItemType full[] = { ITEM_BEER_KEG, ITEM_COLA_KEG };
        before = L->storeCount;
        TownLotStoreTypes(L, doorU + 1, d - 2, w - 1, d - 2, full, 2);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 3);
    }
    L->beds = vats > 0 ? 1 : 0;
    if (doorU - 1 >= 0) {   // the rack: the front row, and the row behind it where there is one
        int before = L->storeCount;
        TownLotStore(L, 0, 0, doorU - 1, d >= 4 ? 1 : 0, ITEM_EMPTY_BOTTLE);
        if (L->storeCount > before) {
            int rack = L->stores[L->storeCount - 1];
            SetStockpilePriority(rack, 7);
            int left = townBottleCrate;
            for (int u = 0; u <= doorU - 1 && left > 0; u++)
                for (int v = 0; v <= (d >= 4 ? 1 : 0) && left > 0; v++) {
                    int x, y;
                    TownLocalToWorld(L, u, v, &x, &y);
                    int b = SpawnItem(x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, (float)L->z, ITEM_EMPTY_BOTTLE);
                    if (b < 0) break;
                    int n = left < ItemMaxStack(ITEM_EMPTY_BOTTLE) ? left : ItemMaxStack(ITEM_EMPTY_BOTTLE);
                    items[b].stackCount = n;
                    left -= n;
                }
        }
    }
    if (doorU + 1 < w) {
        static const ItemType drinks[] = { ITEM_BEER, ITEM_COLA };
        int before = L->storeCount;
        TownLotStoreTypes(L, doorU + 1, 0, w - 1, 0, drinks, 2);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 3);
    }
    L->fridge = -1;   // not a pantry
    TownStaffAmenities(L);
}

// Peat and sand pits (2026-12-26): open lots (no building) for the glass kiln. The back row is a
// seam of natural peat or sand, stamped whatever the ground (a flat town has none) with the pit's
// floor turned to the same soil (on peat or sand ground it already is), the front row a store
// (priority 3: it moves on to a kiln's). One digger mines the seam while the town holds fewer than
// townPitStock of it (counting only the pit's own store, the pit refilled it each time the haulers
// took it to the kiln: 72 sand dug in 28 days for 21 used); a dug cell grows back once it is clear
// (TownTick: the seam goes on underground).
int townPitStock = 20;
int townPeatDug = 0, townSandDug = 0;
static ItemType TownPitItem(LotKind k) { return k == LOT_PEAT_PIT ? ITEM_PEAT : ITEM_SAND; }
static MaterialType TownPitMat(LotKind k) { return k == LOT_PEAT_PIT ? MAT_PEAT : MAT_SAND; }

// A whole lot's size: w along the road, d into it (TownLotCell's u and v)
static void TownLotSpan(const TownLot* L, int* w, int* d) {
    bool frontNS = L->front == SIDE_N || L->front == SIDE_S;
    *w = frontNS ? L->x2 - L->x1 + 1 : L->y2 - L->y1 + 1;
    *d = frontNS ? L->y2 - L->y1 + 1 : L->x2 - L->x1 + 1;
}

static void TownPitSeamCell(const TownLot* L, int x, int y) {
    PlaceCellFull(x, y, L->z, NaturalTerrainSpec(CELL_WALL, TownPitMat(L->kind), SURFACE_BARE, true, true));
    InvalidatePathsThroughCell(x, y, L->z);
}

static void TownFurnishPit(TownLot* L) {
    int w, d;
    TownLotSpan(L, &w, &d);
    MaterialType mat = TownPitMat(L->kind);
    if (L->z > 0)
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++) {
                SetWallMaterial(x, y, L->z - 1, mat);
                SetWallNatural(x, y, L->z - 1);
                SetVegetation(x, y, L->z - 1, VEG_NONE);
                MarkChunkDirty(x, y, L->z - 1);
            }
    for (int u = 0; u < w; u++) {
        int x, y;
        TownLotCell(L, u, d - 1, &x, &y);
        TownPitSeamCell(L, x, y);
    }
    int ax, ay, bx, by;
    TownLotCell(L, 0, 0, &ax, &ay);
    TownLotCell(L, w - 1, 0, &bx, &by);
    TownNormRect(&ax, &ay, &bx, &by);
    int sp = CreateStockpile(ax, ay, L->z, bx - ax + 1, by - ay + 1);
    if (sp >= 0) {
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == (int)TownPitItem(L->kind));
        SetStockpilePriority(sp, 3);
        L->stores[L->storeCount++] = sp;
    }
    TownLotCell(L, w / 2, 0, &L->doorX, &L->doorY);
    L->fridge = -1;
    L->beds = 1;
}

// The pit's seam (TownTick): mine designations on as many seam walls as the town is short of
// townPitStock, dug cells back to seam once nothing lies or stands on them. Slack while the town has
// enough: its digger works anywhere then.
static void TownPitTick(TownLot* L) {
    int w, d;
    TownLotSpan(L, &w, &d);
    int want = townPitStock - TownStockAll(TownPitItem(L->kind));
    bool occupied[TOWN_LOT_MAX * TOWN_LOT_MAX] = { false };
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || (int)it->z != L->z || (it->state != ITEM_ON_GROUND && it->state != ITEM_IN_STOCKPILE)) continue;
        int x = (int)(it->x / CELL_SIZE), y = (int)(it->y / CELL_SIZE);
        if (x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2) occupied[(y - L->y1) * TOWN_LOT_MAX + (x - L->x1)] = true;
    }
    int marked = 0;
    for (int u = 0; u < w; u++) {
        int x, y;
        TownLotCell(L, u, d - 1, &x, &y);
        if (HasMineDesignation(x, y, L->z)) marked++;
    }
    for (int u = 0; u < w; u++) {
        int x, y;
        TownLotCell(L, u, d - 1, &x, &y);
        bool wall = GRID(x, y, L->z) == CELL_WALL;
        if (!wall && marked < want && !occupied[(y - L->y1) * TOWN_LOT_MAX + (x - L->x1)] && !TownMoverIn(x, y, x, y, L->z)) {
            TownPitSeamCell(L, x, y);
            wall = true;
        }
        if (!wall) continue;
        if (HasMineDesignation(x, y, L->z)) {
            if (marked > want && DESIGNATION(x, y, L->z).assignedMover < 0) { CancelDesignation(x, y, L->z); marked--; }
        } else if (marked < want && DesignateMine(x, y, L->z)) marked++;
    }
    L->slack = want <= 0;
}

void TownNoteDug(int x, int y, int z) {
    int lot = TownLotAt(x, y, z);
    if (lot < 0) return;
    if (townLots[lot].kind == LOT_PEAT_PIT) townPeatDug++;
    else if (townLots[lot].kind == LOT_SAND_PIT) townSandDug++;
}

// Glass kiln (2026-12-26): a kiln (3x3, its own template) inside, its bills in the order the crafter
// tries them: Burn Peat (a peat -> 3 charcoal, until townCharcoalTarget: the fuel first), Blow
// Bottles (a glass -> 4 empty bottles, while the town has fewer than townBottleTarget bottles a
// brewery: TownTick sets the "until"; before the melt, so a new glass becomes bottles at once) and
// Make Glass (3 sand -> a glass, until townGlassTarget). With Make Glass before Burn Peat the kiln
// never burnt any: a glass was always wanted. The kiln burns charcoal while there is any,
// peat after (TownPreferredFuel). The fuel store (peat, charcoal) left of the door, the sand right
// of it (priority 7: both come here from the pits), a glass cell and a tap inside. No bottle store:
// the bottles go straight to a brewery's rack (a bottle cell here, ranked below the rack, held them
// hours for a second haul), and with the racks full the bill stops for want of room. One worker;
// slack while the kiln has nothing it could make, so a kiln that has blown the town's bottles
// doesn't hold a hand.
int townCharcoalTarget = 6;
int townGlassTarget = 2;
int townBottleTarget = 48;

static void TownInsideRect(const TownLot* L, int* ix1, int* iy1, int* ix2, int* iy2) {
    int bx1, by1, bx2, by2;
    TownBuildingRect(L, &bx1, &by1, &bx2, &by2);
    *ix1 = bx1 + 1; *iy1 = by1 + 1; *ix2 = bx2 - 1; *iy2 = by2 - 1;
}

// TownLocalToWorld's inverse for a cell inside the building; false outside it
static bool TownWorldToLocal(const TownLot* L, int x, int y, int* u, int* v) {
    int ix1, iy1, ix2, iy2;
    TownInsideRect(L, &ix1, &iy1, &ix2, &iy2);
    if (x < ix1 || x > ix2 || y < iy1 || y > iy2) return false;
    switch (L->front) {
        case SIDE_N: *u = x - ix1; *v = y - iy1; break;
        case SIDE_S: *u = ix2 - x; *v = iy2 - y; break;
        case SIDE_W: *u = iy2 - y; *v = x - ix1; break;
        case SIDE_E: default: *u = y - iy1; *v = ix2 - x; break;
    }
    return true;
}

// Nothing on this inside cell: no furniture, workshop or store, not the door's aisle
static bool TownInsideCellFree(const TownLot* L, int x, int y) {
    int u, v, w, d;
    if (!TownWorldToLocal(L, x, y, &u, &v)) return false;
    TownInsideSize(L, &w, &d);
    if (u == w / 2) return false;
    return GetFurnitureAt(x, y, L->z) < 0 && FindWorkshopAt(x, y, L->z) < 0
        && !IsPositionInStockpile((x + 0.5f) * CELL_SIZE, (y + 0.5f) * CELL_SIZE, L->z, NULL);
}

// An inside cell one can stand on: no furniture or workshop (a store or the aisle is fine)
static bool TownInsideCellOpen(const TownLot* L, int x, int y) {
    int u, v;
    return TownWorldToLocal(L, x, y, &u, &v) && GetFurnitureAt(x, y, L->z) < 0 && FindWorkshopAt(x, y, L->z) < 0;
}

// A cell just outside one of the lot's big workshops, beside a cell of it that isn't machinery:
// where it is worked from (or its fuel put in)
static bool TownKilnWayIn(const TownLot* L, int x, int y) {
    static const int nx[4] = { 1, -1, 0, 0 }, ny[4] = { 0, 0, 1, -1 };
    for (int i = 0; i < L->wsCount; i++) {
        const Workshop* w = &workshops[L->ws[i]];
        if (!w->active || w->width * w->height <= 2) continue;
        for (int ty = 0; ty < w->height; ty++)
            for (int tx = 0; tx < w->width; tx++) {
                if (w->template[ty * w->width + tx] == WT_BLOCK) continue;
                for (int k = 0; k < 4; k++) {
                    int ax = tx + nx[k], ay = ty + ny[k];
                    if (ax >= 0 && ax < w->width && ay >= 0 && ay < w->height) continue;
                    if (w->x + ax == x && w->y + ay == y) return true;
                }
            }
    }
    return false;
}

// A workshop bigger than a cell (the kiln: a template that doesn't turn) where it fits inside:
// every cell free and off the front row, and a cell it is worked from (beside a cell of the
// template that isn't machinery) free inside, the deepest place first. False: no room.
static bool TownLotWorkshopBlock(TownLot* L, WorkshopType type) {
    if (L->wsCount >= TOWN_MAX_LOT_WS) return false;
    const WorkshopDef* def = &workshopDefs[type];
    int ix1, iy1, ix2, iy2, bestX = -1, bestY = -1, bestV = -1;
    TownInsideRect(L, &ix1, &iy1, &ix2, &iy2);
    for (int y = iy1; y + def->height - 1 <= iy2; y++)
        for (int x = ix1; x + def->width - 1 <= ix2; x++) {
            bool ok = true, reached = false;
            int minV = 1 << 20;
            for (int ty = 0; ty < def->height && ok; ty++)
                for (int tx = 0; tx < def->width && ok; tx++) {
                    int u, v;
                    if (!TownInsideCellFree(L, x + tx, y + ty) || !TownWorldToLocal(L, x + tx, y + ty, &u, &v) || v == 0) ok = false;
                    else if (v < minV) minV = v;
                }
            for (int ty = 0; ty < def->height && ok && !reached; ty++)
                for (int tx = 0; tx < def->width && !reached; tx++) {
                    if (def->template[ty * def->width + tx] == WT_BLOCK) continue;
                    static const int nx[4] = { 1, -1, 0, 0 }, ny[4] = { 0, 0, 1, -1 };
                    for (int k = 0; k < 4 && !reached; k++) {
                        int ax = tx + nx[k], ay = ty + ny[k];
                        if (ax >= 0 && ax < def->width && ay >= 0 && ay < def->height) continue;   // inside the footprint
                        reached = TownInsideCellOpen(L, x + ax, y + ay);
                    }
                }
            if (ok && reached && minV > bestV) { bestV = minV; bestX = x; bestY = y; }
        }
    if (bestX < 0) return false;
    int ws = CreateWorkshop(bestX, bestY, L->z, type);
    if (ws < 0) return false;
    L->ws[L->wsCount++] = ws;
    townWsLot[ws] = (short)(L - townLots);
    return true;
}

// The first free inside cell from row v1 on (TownInsideCellFree, and not beside the kiln's
// work cells: they are its way in); false: none
static bool TownLotFreeInside(TownLot* L, int v1, int* ou, int* ov) {
    int w, d;
    TownInsideSize(L, &w, &d);
    for (int v = v1; v < d; v++)
        for (int u = 0; u < w; u++) {
            int x, y;
            TownLocalToWorld(L, u, v, &x, &y);
            if (!TownInsideCellFree(L, x, y) || TownKilnWayIn(L, x, y)) continue;
            *ou = u; *ov = v;
            return true;
        }
    return false;
}

static void TownFurnishGlassKiln(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2;
    if (!TownLotWorkshopBlock(L, WORKSHOP_KILN)) return;   // TownAddLot refuses the lot
    int ws = L->ws[L->wsCount - 1];
    int rBlow = TownRecipeIndex(WORKSHOP_KILN, "Blow Bottles"), rGlass = TownRecipeIndex(WORKSHOP_KILN, "Make Glass");
    int rPeat = TownRecipeIndex(WORKSHOP_KILN, "Burn Peat");
    if (rPeat >= 0) AddBill(ws, rPeat, BILL_DO_UNTIL_X, townCharcoalTarget);
    if (rBlow >= 0) AddBill(ws, rBlow, BILL_DO_UNTIL_X, 0);   // TownTick: what the town is short of
    if (rGlass >= 0) AddBill(ws, rGlass, BILL_DO_UNTIL_X, townGlassTarget);
    L->beds = 1;
    static const ItemType fuel[] = { ITEM_PEAT, ITEM_CHARCOAL };
    if (doorU - 1 >= 0) {
        int before = L->storeCount;
        TownLotStoreTypes(L, 0, 0, doorU - 1, 0, fuel, 2);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 0, w - 1, 0, ITEM_SAND);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    int u, v;
    if (TownLotFreeInside(L, 1, &u, &v)) {
        int before = L->storeCount;
        TownLotStore(L, u, v, u, v, ITEM_GLASS);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    if (TownLotFreeInside(L, 1, &u, &v)) TownLotFurn(L, u, v, FURNITURE_TAP, MAT_GRANITE);   // the staff's
    L->fridge = -1;
}

int TownKilnMade(int itemType) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || L->kind != LOT_GLASS_KILN) continue;
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            if (!w->active || w->type != WORKSHOP_KILN) continue;
            for (int b = 0; b < w->billCount; b++) {
                int r = w->bills[b].recipeIdx;
                if (r >= 0 && r < kilnRecipeCount && kilnRecipes[r].outputType == itemType)
                    n += w->bills[b].completedCount * kilnRecipes[r].outputCount;
            }
        }
    }
    return n;
}

int TownBottlesInTown(void) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (it->active && (it->type == ITEM_EMPTY_BOTTLE || ItemIsBottledDrink(it->type))) n += it->stackCount;
    }
    for (int i = 0; i < moverCount; i++) n += movers[i].active && movers[i].heldTrash == ITEM_EMPTY_BOTTLE;   // on the way to being set down
    return n;
}

// The kiln's "until"s (Blow Bottles: the bottles stored now plus what the town is short of), and
// whether it has anything it could make now (a bill that runs, its input in town, fuel)
static int TownUsableStock(ItemType type, int minStack);
static void TownGlassKilnTick(TownLot* L) {
    int missing = townBottleTarget * TownLotCount(LOT_BREWERY) - TownBottlesInTown();
    if (missing < 0) missing = 0;
    int stored = CountItemsInStockpiles(ITEM_EMPTY_BOTTLE);
    bool fuel = TownStockAll(ITEM_CHARCOAL) + TownStockAll(ITEM_PEAT) > 0, work = false;
    for (int i = 0; i < L->wsCount; i++) {
        Workshop* w = &workshops[L->ws[i]];
        if (!w->active || w->type != WORKSHOP_KILN) continue;
        if (w->assignedCrafter >= 0) work = true;
        for (int b = 0; b < w->billCount; b++) {
            Bill* bill = &w->bills[b];
            if (bill->recipeIdx < 0 || bill->recipeIdx >= kilnRecipeCount) continue;
            const Recipe* r = &kilnRecipes[bill->recipeIdx];
            if (bill->mode == BILL_DO_UNTIL_X) {
                if (r->outputType == ITEM_EMPTY_BOTTLE) bill->targetCount = stored + missing;
                else if (r->outputType == ITEM_GLASS) bill->targetCount = townGlassTarget;
                else if (r->outputType == ITEM_CHARCOAL) bill->targetCount = townCharcoalTarget;
            }
            if (!bill->suspended && ShouldBillRun(w, bill) && TownUsableStock(r->inputType, r->inputCount) > 0 && (r->fuelRequired == 0 || fuel))
                work = true;
        }
    }
    L->slack = !work;
}

int TownPreferredFuel(int wsX, int wsY, int wsZ) {
    if (townLotHighWater == 0) return ITEM_NONE;
    int lot = TownLotAt(wsX, wsY, wsZ);
    return lot >= 0 && townLots[lot].kind == LOT_GLASS_KILN ? ITEM_CHARCOAL : ITEM_NONE;
}

// ---------------------------------------------------------------------------
// Wooden kegs and cups (2026-12-26, gameplay/autarky-chains.md "Wooden kegs and cups"): a woodlot
// grows and fells pines into logs, a woodshop saws them into planks and makes kegs and cups, a
// brewery's keg vats fill the kegs, a diner's keg tap pours them into the cups (bottles.h).
// ---------------------------------------------------------------------------
int townLogStock = 8;
float townWoodlotGrowth = 12.0f;
int townPlankTarget = 8;
int townKegsPerBrewery = 6;
int townCupsPerDiner = 16;
int townFullKegTarget = 2;
int townDraftRefill = 2;
int townTreesFelled = 0, townLogsFelled = 0;

// A woodlot's tree spots: every other cell of every other row, off the lot's edge (a pine's roots
// reach a cell round its trunk: on the edge they went under the road, and felling pulled them out
// of it) and behind the store row. TownLotCell's u, v.
static bool TownWoodlotSpot(const TownLot* L, int u, int v) {
    int w, d;
    TownLotSpan(L, &w, &d);
    return u >= 1 && u <= w - 2 && u % 2 == 1 && v >= 2 && v <= d - 2 && (d - 2 - v) % 2 == 0;
}

static int TownTrunkLogs(int x, int y, int z) {
    int n = 0;
    while (z + n < gridDepth && GRID(x, y, z + n) == CELL_TREE_TRUNK) n++;
    return n;
}

// Woodlot: an open lot (no building). A grove of pines on its spots, every other one grown when
// drawn and the rest saplings; a log store along the front row (priority 3: the logs move on to a
// woodshop's store). One forester.
static void TownFurnishWoodlot(TownLot* L) {
    int w, d, k = 0;
    TownLotSpan(L, &w, &d);
    for (int v = d - 2; v >= 2; v--)
        for (int u = 0; u < w; u++) {
            if (!TownWoodlotSpot(L, u, v)) continue;
            int x, y;
            TownLotCell(L, u, v, &x, &y);
            if (k++ % 2 == 0) TreeGrowFull(x, y, L->z, MAT_PINE);
            else PlaceSapling(x, y, L->z, MAT_PINE);
        }
    int ax, ay, bx, by;
    TownLotCell(L, 0, 0, &ax, &ay);
    TownLotCell(L, w - 1, 0, &bx, &by);
    TownNormRect(&ax, &ay, &bx, &by);
    int sp = CreateStockpile(ax, ay, L->z, bx - ax + 1, by - ay + 1);
    if (sp >= 0) {
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) SetStockpileFilter(sp, (ItemType)t, t == ITEM_LOG);
        SetStockpilePriority(sp, 3);
        L->stores[L->storeCount++] = sp;
    }
    TownLotCell(L, w / 2, 0, &L->doorX, &L->doorY);
    L->fridge = -1;
    L->beds = 1;
}

// The woodlot (TownTick): fell the tallest grown pine while the town is short of townLogStock logs
// (counting the logs still standing in a marked tree), one at a time; plant a sapling on a stump
// once nothing lies or stands there; fill the holes felling leaves in the ground (a pine's pulled
// roots). Slack while no tree is marked: its forester works anywhere then.
static void TownWoodlotTick(TownLot* L) {
    int w, d;
    TownLotSpan(L, &w, &d);
    if (L->z > 0)
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++)
                if (GRID(x, y, L->z - 1) == CELL_AIR) {
                    PlaceCellFull(x, y, L->z - 1, NaturalTerrainSpec(CELL_WALL, MAT_DIRT, SURFACE_BARE, true, true));
                    InvalidatePathsThroughCell(x, y, L->z);
                }
    bool occupied[TOWN_LOT_MAX * TOWN_LOT_MAX] = { false };   // a stump with logs or anything else on it isn't planted
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || (int)it->z != L->z || (it->state != ITEM_ON_GROUND && it->state != ITEM_IN_STOCKPILE)) continue;
        int x = (int)(it->x / CELL_SIZE), y = (int)(it->y / CELL_SIZE);
        if (x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2) occupied[(y - L->y1) * TOWN_LOT_MAX + (x - L->x1)] = true;
    }
    int marked = 0, standing = 0, bestX = -1, bestY = -1, bestLogs = 0;
    for (int v = 2; v < d; v++)
        for (int u = 0; u < w; u++) {
            if (!TownWoodlotSpot(L, u, v)) continue;
            int x, y;
            TownLotCell(L, u, v, &x, &y);
            CellType c = GRID(x, y, L->z);
            if (c == CELL_TREE_TRUNK) {
                int logs = TownTrunkLogs(x, y, L->z);
                if (HasChopDesignation(x, y, L->z)) { marked++; standing += logs; }
                else if (!IsGrowingTreeCell(x, y, L->z + logs - 1) && logs > bestLogs) { bestLogs = logs; bestX = x; bestY = y; }
            } else if (c == CELL_AIR && L->z > 0 && CellIsSolid(GRID(x, y, L->z - 1)) && !occupied[(y - L->y1) * TOWN_LOT_MAX + (x - L->x1)]
                       && !TownMoverIn(x, y, x, y, L->z)) {
                PlaceSapling(x, y, L->z, MAT_PINE);
            }
        }
    if (marked == 0 && bestX >= 0 && TownStockAll(ITEM_LOG) + standing < townLogStock && DesignateChop(bestX, bestY, L->z)) marked++;
    L->slack = marked == 0;
}

float TownTreeGrowth(int x, int y, int z) {
    if (townLotHighWater == 0) return 1.0f;
    for (int i = 0; i < townLotHighWater; i++) {
        const TownLot* L = &townLots[i];
        if (L->active && L->kind == LOT_WOODLOT && z >= L->z && x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2)
            return townWoodlotGrowth;
    }
    return 1.0f;
}

bool TownWoodlotFell(int x, int y, int z, int logs, int treeMat) {
    if (townLotHighWater == 0) return false;
    int lot = TownLotAt(x, y, z);
    if (lot < 0 || townLots[lot].kind != LOT_WOODLOT) return false;
    if (logs < 1) logs = 1;
    int it = SpawnItemWithMaterial(x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, (float)z, ITEM_LOG, (uint8_t)treeMat);
    if (it >= 0) items[it].stackCount = logs;
    townTreesFelled++;
    townLogsFelled += logs;
    EventLog("Town: woodlot %d felled a tree at %d,%d: %d logs", lot, x, y, logs);
    return true;
}

int TownKegsInTown(void) {
    return TownStockAll(ITEM_EMPTY_KEG) + TownStockAll(ITEM_BEER_KEG) + TownStockAll(ITEM_COLA_KEG);
}

int TownCupsInTown(void) {
    int n = TownStockAll(ITEM_WOODEN_CUP) + TownStockAll(ITEM_DRAFT_BEER) + TownStockAll(ITEM_DRAFT_COLA);
    for (int i = 0; i < moverCount; i++) n += movers[i].active && movers[i].heldTrash == ITEM_WOODEN_CUP;   // on the way to being set down
    return n;
}

// A lot has a workshop of this type whose first bill's recipe makes this (ITEM_NONE: any)
static bool TownLotHasMaker(const TownLot* L, WorkshopType type, ItemType out) {
    for (int i = 0; i < L->wsCount; i++) {
        const Workshop* w = &workshops[L->ws[i]];
        if (!w->active || w->type != type) continue;
        if (out == ITEM_NONE) return true;
        int n = 0;
        const Recipe* rec = GetRecipesForWorkshop(w->type, &n);
        if (w->billCount > 0 && w->bills[0].recipeIdx >= 0 && w->bills[0].recipeIdx < n && rec[w->bills[0].recipeIdx].outputType == out) return true;
    }
    return false;
}

int TownKegBreweries(void) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++)
        n += townLots[l].active && townLots[l].kind == LOT_BREWERY && TownLotHasMaker(&townLots[l], WORKSHOP_BREWING_VAT, ITEM_BEER_KEG);
    return n;
}

int TownTapDiners(void) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++)
        n += townLots[l].active && townLots[l].kind == LOT_DINER && TownLotHasMaker(&townLots[l], WORKSHOP_KEG_TAP, ITEM_NONE);
    return n;
}

// What the bills of a kind of lot's workshops of a type made of an item so far
static int TownLotsMade(LotKind kind, WorkshopType type, int itemType) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || L->kind != kind) continue;
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            if (!w->active || w->type != type) continue;
            int nr = 0;
            const Recipe* rec = GetRecipesForWorkshop(w->type, &nr);
            for (int b = 0; b < w->billCount; b++) {
                int r = w->bills[b].recipeIdx;
                if (r >= 0 && r < nr && rec[r].outputType == itemType) n += w->bills[b].completedCount * rec[r].outputCount;
            }
        }
    }
    return n;
}

int TownWoodMade(int itemType) {
    return TownLotsMade(LOT_WOODSHOP, WORKSHOP_SAWMILL, itemType) + TownLotsMade(LOT_WOODSHOP, WORKSHOP_CARPENTER, itemType);
}

int TownKegsFilled(int itemType) { return TownLotsMade(LOT_BREWERY, WORKSHOP_BREWING_VAT, itemType); }

// Woodshop: a sawmill and a carpenter's bench (the engine's 3x3 workshops, placed where they fit
// like the glass kiln's kiln: a 9x7 lot holds both either side of the aisle), its bills in the order
// the crafter tries them: Saw Planks (a log -> 4 planks, as many as the kegs and cups still need, up
// to townPlankTarget), Carve Cups (a plank -> 4 cups, until the town has townCupsPerDiner a diner
// with a keg tap), Make Keg (4 planks -> a keg, until it has townKegsPerBrewery a brewery that fills
// kegs): TownTick sets the "until"s. The log store left of the door, the planks right of it (priority
// 7). No keg or cup store: kegs go straight to a brewery's keg rack, cups to a diner's cup rack. One
// worker, slack while nothing can be made.
static void TownFurnishWoodshop(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2;
    if (!TownLotWorkshopBlock(L, WORKSHOP_SAWMILL)) return;   // TownAddLot refuses the lot
    int saw = L->ws[L->wsCount - 1];
    if (!TownLotWorkshopBlock(L, WORKSHOP_CARPENTER)) return;
    int bench = L->ws[L->wsCount - 1];
    int rSaw = TownRecipeIndex(WORKSHOP_SAWMILL, "Saw Planks");
    int rCups = TownRecipeIndex(WORKSHOP_CARPENTER, "Carve Cups"), rKeg = TownRecipeIndex(WORKSHOP_CARPENTER, "Make Keg");
    if (rSaw >= 0) AddBill(saw, rSaw, BILL_DO_UNTIL_X, 0);
    if (rCups >= 0) AddBill(bench, rCups, BILL_DO_UNTIL_X, 0);
    if (rKeg >= 0) AddBill(bench, rKeg, BILL_DO_UNTIL_X, 0);
    L->beds = 1;
    if (doorU - 1 >= 0) {
        int before = L->storeCount;
        TownLotStore(L, 0, 0, doorU - 1, 0, ITEM_LOG);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 0, w - 1, 0, ITEM_PLANKS);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    int u, v;
    if (TownLotFreeInside(L, 1, &u, &v)) TownLotFurn(L, u, v, FURNITURE_TAP, MAT_GRANITE);   // the staff's, where there is room
    L->fridge = -1;
}

// The woodshop's "until"s (kegs and cups: what is stored plus what the town is short of; planks:
// what the kegs and cups still short need, at most townPlankTarget) and whether anything can be made
static void TownWoodshopTick(TownLot* L) {
    int kegsShort = TownTapDiners() > 0 ? townKegsPerBrewery * TownKegBreweries() - TownKegsInTown() : 0;
    int cupsShort = TownKegBreweries() > 0 ? townCupsPerDiner * TownTapDiners() - TownCupsInTown() : 0;
    if (kegsShort < 0) kegsShort = 0;
    if (cupsShort < 0) cupsShort = 0;
    int planks = 4 * kegsShort + (cupsShort + 3) / 4;
    if (planks > townPlankTarget) planks = townPlankTarget;
    bool work = false;
    for (int i = 0; i < L->wsCount; i++) {
        Workshop* w = &workshops[L->ws[i]];
        if (!w->active || (w->type != WORKSHOP_SAWMILL && w->type != WORKSHOP_CARPENTER)) continue;
        if (w->assignedCrafter >= 0) work = true;
        int nr = 0;
        const Recipe* rec = GetRecipesForWorkshop(w->type, &nr);
        for (int b = 0; b < w->billCount; b++) {
            Bill* bill = &w->bills[b];
            if (bill->recipeIdx < 0 || bill->recipeIdx >= nr) continue;
            const Recipe* r = &rec[bill->recipeIdx];
            if (bill->mode == BILL_DO_UNTIL_X) {
                if (r->outputType == ITEM_EMPTY_KEG) bill->targetCount = CountItemsInStockpiles(ITEM_EMPTY_KEG) + kegsShort;
                else if (r->outputType == ITEM_WOODEN_CUP) bill->targetCount = CountItemsInStockpiles(ITEM_WOODEN_CUP) + cupsShort;
                else if (r->outputType == ITEM_PLANKS) bill->targetCount = planks;
            }
            if (!bill->suspended && ShouldBillRun(w, bill) && TownUsableStock(r->inputType, r->inputCount) > 0) work = true;
        }
    }
    L->slack = !work;
}

// ---------------------------------------------------------------------------
// Clothes (2026-12-26): a flax farm (TownFurnishFarm with flax) and a tailor
// ---------------------------------------------------------------------------

int townClothesTarget = 4;
int townLinenTarget = 4;
int townVestTarget = 2;
int townFlaxHarvests = 0;

int TownTailorMade(int itemType) {
    return TownLotsMade(LOT_TAILOR, WORKSHOP_LOOM, itemType) + TownLotsMade(LOT_TAILOR, WORKSHOP_TAILOR, itemType);
}

// Leather the tanneries' cobblers can spare: their shoe shelves are at their target and the town
// holds a vest's two leather and one more for the next pair. Without a tannery any leather is spare.
bool TownSpareLeather(void) {
    int tanneries = TownLotCount(LOT_TANNERY);
    if (tanneries > 0 && TownStockAll(ITEM_SHOES) < townShoesTarget * tanneries) return false;
    return TownUsableStock(ITEM_LEATHER, 1) >= (tanneries > 0 ? 3 : 2);
}

// Tailor: a loom and a tailor's bench on the back wall either side of the door, the flax fibre and
// the linen left of the door (priority 7: the flax farm's barn is 4), the clothes rack right of it.
// One worker: weaves linen (3 fibre, 1.2 h) until townLinenTarget, sews flax tunics (2 linen, 2 h)
// until townClothesTarget are on the rack and, from leather the tannery can spare, leather vests
// (2 leather, 2.5 h; they last twice as long) until townVestTarget. The leather stays in the
// tannery's store until a vest is sewn. Slack while nothing can be made.
static void TownFurnishTailor(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, looms = 0, benches = 0;
    int rLinen = TownRecipeIndex(WORKSHOP_LOOM, "Weave Linen");
    int rTunic = TownRecipeIndex(WORKSHOP_TAILOR, "Sew Flax Tunic"), rVest = TownRecipeIndex(WORKSHOP_TAILOR, "Sew Leather Vest");
    for (int u = 0; u < w && (looms < 1 || benches < 1); u++) {
        bool bench = looms >= 1;   // loom, then bench
        int before = L->wsCount;
        if (!TownLotWorkshopWide(L, u, d - 1, bench ? WORKSHOP_TAILOR : WORKSHOP_LOOM)) continue;
        int ws = L->ws[before];
        if (bench) {
            if (rTunic >= 0) AddBill(ws, rTunic, BILL_DO_UNTIL_X, townClothesTarget);
            if (rVest >= 0) AddBill(ws, rVest, BILL_DO_UNTIL_X, townVestTarget);
            benches++;
        } else {
            if (rLinen >= 0) AddBill(ws, rLinen, BILL_DO_UNTIL_X, townLinenTarget);
            looms++;
        }
        if (u + 1 < w) u++;   // it took the next cell along the wall (or one row in)
    }
    L->beds = looms && benches ? 1 : 0;
    // Fibre and linen a cell each at least: in one shared store the fibre filled it and the loom's
    // linen had nowhere to go (its bill stopped for want of room)
    if (doorU >= 2) {
        int before = L->storeCount;
        TownLotStore(L, 0, 0, doorU - 2, 0, ITEM_FLAX_FIBER);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
        before = L->storeCount;
        TownLotStore(L, doorU - 1, 0, doorU - 1, 0, ITEM_LINEN);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    } else if (doorU == 1) {
        static const ItemType cloth[] = { ITEM_FLAX_FIBER, ITEM_LINEN };
        int before = L->storeCount;
        TownLotStoreTypes(L, 0, 0, 0, 0, cloth, 2);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    // The rack: clothes don't stack, so two rows right of the door where the back wall leaves room
    static const ItemType clothes[] = { ITEM_FLAX_TUNIC, ITEM_LEATHER_VEST, ITEM_LEATHER_COAT, ITEM_GRASS_TUNIC };
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStoreTypes(L, doorU + 1, 0, w - 1, d >= 3 ? 1 : 0, clothes, 4);
        if (L->storeCount > before) SetStockpilePriority(L->stores[L->storeCount - 1], 7);
    }
    L->fridge = -1;   // not a pantry
    if (d >= 3) TownLotFurn(L, 0, 1, FURNITURE_TAP, MAT_GRANITE);   // the staff's, left of the door one row in
}

// The tailor's "until"s, the vest bill while leather is spare, and whether anything can be made
static void TownTailorTick(TownLot* L) {
    bool spare = TownSpareLeather(), work = false;
    for (int i = 0; i < L->wsCount; i++) {
        Workshop* w = &workshops[L->ws[i]];
        if (!w->active || (w->type != WORKSHOP_LOOM && w->type != WORKSHOP_TAILOR)) continue;
        if (w->assignedCrafter >= 0) work = true;
        int nr = 0;
        const Recipe* rec = GetRecipesForWorkshop(w->type, &nr);
        for (int b = 0; b < w->billCount; b++) {
            Bill* bill = &w->bills[b];
            if (bill->recipeIdx < 0 || bill->recipeIdx >= nr) continue;
            const Recipe* r = &rec[bill->recipeIdx];
            if (bill->mode == BILL_DO_UNTIL_X)
                bill->targetCount = r->outputType == ITEM_LINEN ? townLinenTarget
                                  : r->outputType == ITEM_LEATHER_VEST ? townVestTarget : townClothesTarget;
            if (r->outputType == ITEM_LEATHER_VEST && !bill->suspendedNoStorage) bill->suspended = !spare;
            // Units, not stacks: the loom drops linen one at a time and a tunic takes a stack of two;
            // its own worker stacks them (the town's haulers were busy elsewhere for days)
            if (!bill->suspended && ShouldBillRun(w, bill) && TownUsableStock(r->inputType, 1) >= r->inputCount) work = true;
        }
    }
    L->slack = !work;
}

// Diner: counters along the back wall (Make Burger: a loaf and a cooked meat -> a burger, until
// townBurgerTarget), the bread and meat store left of the door (priority 8: both come here first
// from the bakery's shelf and the butcher's store), the burger shelf right of it on fridges (people
// pick a burger up there like bread at the supermarket), tables with a chair on the side walls.
// Cheese sandwiches too (2026-12-18): a loaf and the dairy's cheese, from a chilled cheese store
// on the back wall beside the counters; a diner without meat still serves a meal.
int townBurgerTarget = 12;
int townSandwichTarget = 4;
static void TownFurnishDiner(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, counters = 0;
    int r = TownRecipeIndex(WORKSHOP_COUNTER, "Make Burger");
    int rSmoked = TownRecipeIndex(WORKSHOP_COUNTER, "Make Smoked Burger");   // when there is no fresh meat
    int rCheese = TownRecipeIndex(WORKSHOP_COUNTER, "Make Cheese Sandwich");
    int cheeseU = 0;   // past the counters: the cheese's cell
    for (; cheeseU < w && counters < 2; cheeseU++) {
        int u = cheeseU;
        if (u == doorU) continue;
        int before = L->wsCount;
        TownLotWorkshop(L, u, d - 1, WORKSHOP_COUNTER);
        if (L->wsCount == before) continue;
        if (r >= 0) AddBill(L->ws[L->wsCount - 1], r, BILL_DO_UNTIL_X, townBurgerTarget);
        if (rSmoked >= 0) AddBill(L->ws[L->wsCount - 1], rSmoked, BILL_DO_UNTIL_X, townBurgerTarget);
        if (rCheese >= 0) AddBill(L->ws[L->wsCount - 1], rCheese, BILL_DO_UNTIL_X, townSandwichTarget);
        counters++;
    }
    L->beds = counters > 0 ? 1 : 0;   // a cook
    // The kitchen store ranks above the supermarket and the pantries (8): bread and meat come here
    // first (at 7 the bread went to the pantries next door and was eaten as bread). Stacks of 5:
    // a diner without meat holds a few loaves, not the town's bread. Bread and meat on cells of
    // their own (the last kitchen cell is the meat's): sharing, the bread filled every slot, the
    // butcher's 20 cooked meat never fitted in and the loaves rotted waiting (30 by day 20).
    // The bread store is the lot's first store (TownTick finds it there).
    static const ItemType inputs[] = { ITEM_BREAD, ITEM_COOKED_MEAT };
    if (doorU - 1 >= 0) {
        int meatU = doorU - 1 >= 1 ? doorU - 1 : -1;   // one cell only: shared, as before
        int breadEnd = meatU >= 0 ? meatU - 1 : doorU - 1;
        int before = L->storeCount;
        TownLotStoreTypes(L, 0, 0, breadEnd, 0, inputs, meatU >= 0 ? 1 : 2);
        if (meatU >= 0) {
            int b2 = L->storeCount;
            TownLotStore(L, meatU, 0, meatU, 0, ITEM_COOKED_MEAT);
            if (L->storeCount > b2) SetStockpileFilter(L->stores[L->storeCount - 1], ITEM_SMOKED_MEAT, true);
        } else if (L->storeCount > before) SetStockpileFilter(L->stores[L->storeCount - 1], ITEM_SMOKED_MEAT, true);
        for (int s = before; s < L->storeCount; s++) {
            SetStockpilePriority(L->stores[s], 8);
            SetStockpileMaxStackSize(L->stores[s], 5);
        }
        if (L->storeCount > before)
            for (int u = 0; u <= doorU - 1; u++) TownLotFurn(L, u, 0, FURNITURE_FRIDGE, MAT_IRON);   // chilled
    }
    if (doorU + 1 < w) {
        int before = L->storeCount;
        TownLotStore(L, doorU + 1, 0, w - 1, 0, ITEM_BURGER);
        if (L->storeCount > before) {
            SetStockpileFilter(L->stores[L->storeCount - 1], ITEM_SANDWICH, true);
            SetStockpilePriority(L->stores[L->storeCount - 1], 7);
            for (int u = doorU + 1; u < w; u++) TownLotFurn(L, u, 0, FURNITURE_FRIDGE, MAT_IRON);   // chilled
        }
    }
    // The cheese: the next back-wall cell past the counters (the tables stop a row short of it),
    // on a fridge, after the bread store (TownTick finds that as the lot's first), ranked with the
    // kitchen's other stores so it comes here from the dairy's shelf
    for (; cheeseU < w && counters > 0; cheeseU++) {
        if (cheeseU == doorU) continue;
        int before = L->storeCount;
        TownLotStore(L, cheeseU, d - 1, cheeseU, d - 1, ITEM_CHEESE);
        if (L->storeCount == before) continue;
        SetStockpilePriority(L->stores[L->storeCount - 1], 8);
        SetStockpileMaxStackSize(L->stores[L->storeCount - 1], 5);
        TownLotFurn(L, cheeseU, d - 1, FURNITURE_FRIDGE, MAT_IRON);
        break;
    }
    // The drinks (2026-12-26): the next back-wall cells, a chilled cell of beer and one of cola
    // (bottles.h), ranked above the supermarket's shelf: people eating here take one to the table.
    // Stacks of 5 were tried: a hauled stack bigger than the room left the rest on the floor
    static const ItemType drinkCells[2] = { ITEM_BEER, ITEM_COLA };
    for (int k = 0; k < 2 && counters > 0; k++)
        for (cheeseU++; cheeseU < w; cheeseU++) {
            int x, y;
            TownLocalToWorld(L, cheeseU, d - 1, &x, &y);
            if (cheeseU == doorU || GetFurnitureAt(x, y, L->z) >= 0) continue;
            int before = L->storeCount;
            TownLotStore(L, cheeseU, d - 1, cheeseU, d - 1, drinkCells[k]);
            if (L->storeCount == before) break;
            SetStockpilePriority(L->stores[L->storeCount - 1], 8);
            TownLotFurn(L, cheeseU, d - 1, FURNITURE_FRIDGE, MAT_IRON);
            break;
        }
    L->fridge = -1;   // not a pantry
    TownStaffAmenities(L);
    // Shared tables, one in each block 3 wide either side of the door's aisle, chairs round it
    // (2026-12-15): with one chair a table nobody ever ate or sat with anyone, and people going
    // out for company (social.c) sat alone one after another. A block is 3 rows deep where the
    // room has them (a table for four), else 2 (for three: the back row is the counters'); the
    // tap's cell gets no chair.
    int tables4 = 0;
    for (int side = 0; side < 2; side++) {
        int uLo = side == 0 ? 0 : doorU + 1, uHi = side == 0 ? doorU - 1 : w - 1;
        for (int u0 = uLo; u0 + 2 <= uHi; u0 += 3)
            for (int v0 = 1; v0 + 1 <= d - 2; v0 += 3) {
                int vEnd = v0 + 2 <= d - 2 ? v0 + 2 : v0 + 1;
                int cu = u0 + 1, cv = vEnd == v0 + 2 ? v0 + 1 : v0;
                int x, y;
                TownLocalToWorld(L, cu, cv, &x, &y);
                if (GetFurnitureAt(x, y, L->z) >= 0) continue;
                int chairU[4] = { cu - 1, cu + 1, cu, cu }, chairV[4] = { cv, cv, cv - 1, cv + 1 }, free = 0;
                bool ok[4];
                for (int k = 0; k < 4; k++) {
                    ok[k] = chairV[k] >= v0 && chairV[k] <= vEnd;
                    if (ok[k]) {
                        TownLocalToWorld(L, chairU[k], chairV[k], &x, &y);
                        ok[k] = GetFurnitureAt(x, y, L->z) < 0;
                    }
                    free += ok[k];
                }
                if (free < 2) continue;
                TownLotFurn(L, cu, cv, FURNITURE_TABLE, MAT_OAK);
                for (int k = 0; k < 4; k++) if (ok[k]) TownLotFurn(L, chairU[k], chairV[k], FURNITURE_CHAIR, MAT_OAK);
                tables4++;
            }
    }
    if (tables4 > 0) return;
    // A diner too small for that: tables along the side walls, a chair in front of each
    for (int v = 1; v + 1 <= d - 2; v += 2)
        for (int side = 0; side < 2; side++) {
            int u = side == 0 ? 0 : w - 1, cu = side == 0 ? 1 : w - 2;
            if (u == doorU || cu == doorU || cu < 0 || cu >= w) continue;
            int tx, ty, cx, cy;
            TownLocalToWorld(L, u, v, &tx, &ty);
            TownLocalToWorld(L, cu, v, &cx, &cy);
            if (GetFurnitureAt(tx, ty, L->z) >= 0 || GetFurnitureAt(cx, cy, L->z) >= 0) continue;
            TownLotFurn(L, u, v, FURNITURE_TABLE, MAT_OAK);
            TownLotFurn(L, cu, v, FURNITURE_CHAIR, MAT_OAK);
        }
}

// The diner's draft (2026-12-26): a keg tap on the back wall past the drinks, then (after the tables)
// a cell for each draft and a cup rack on cells left free inside (priority 8, no fridge: a cup is
// poured to be drunk). Haulers bring a full keg from a brewery and eight cups from the rack to the
// tap, it pours them (Tap Beer Keg / Tap Cola Keg, until fewer than townDraftRefill cups of that
// draft are on the shelf; TownTick suspends a bill while the town has no keg of it) and the empty keg
// goes back to a brewery (TownDinerBottleRank: its bottles then). A diner without the room keeps its
// bottles only.
static void TownDinerDraft(TownLot* L) {
    int w, d;
    TownInsideSize(L, &w, &d);
    int doorU = w / 2, tapU = -1;
    if (L->wsCount == 0) return;   // no counters
    for (int u = w - 1; u >= 0 && tapU < 0; u--) {
        int x, y;
        TownLocalToWorld(L, u, d - 1, &x, &y);
        if (u != doorU && TownInsideCellFree(L, x, y)) tapU = u;
    }
    if (tapU < 0) return;
    int before = L->wsCount;
    TownLotWorkshop(L, tapU, d - 1, WORKSHOP_KEG_TAP);
    if (L->wsCount == before) return;
    int tap = L->ws[L->wsCount - 1];
    int cells[3][2], n = 0;
    while (n < 3 && L->storeCount < TOWN_MAX_LOT_STORES) {
        int u, v;
        if (!TownLotFreeInside(L, 1, &u, &v)) break;
        int x, y;
        TownLocalToWorld(L, u, v, &x, &y);
        bool dup = false;
        for (int k = 0; k < n; k++) dup |= cells[k][0] == u && cells[k][1] == v;
        if (dup) break;
        cells[n][0] = u; cells[n][1] = v; n++;
        // keep it from being found again: a store goes on it below, one at a time
        if (n == 1) { TownLotStore(L, u, v, u, v, ITEM_WOODEN_CUP); SetStockpilePriority(L->stores[L->storeCount - 1], 8); }
        else {
            static const ItemType both[] = { ITEM_DRAFT_BEER, ITEM_DRAFT_COLA };
            TownLotStoreTypes(L, u, v, u, v, n == 2 ? both : &both[1], n == 2 ? 2 : 1);
            SetStockpilePriority(L->stores[L->storeCount - 1], 8);
        }
    }
    if (n < 2) {   // no room for the cups and a draft cell: no tap
        for (int k = 0; k < n; k++) { DeleteStockpile(L->stores[L->storeCount - 1]); L->storeCount--; }
        DeleteWorkshop(tap);
        townWsLot[tap] = -1;
        L->wsCount--;
        return;
    }
    if (n == 3) SetStockpileFilter(L->stores[L->storeCount - 2], ITEM_DRAFT_COLA, false);   // beer's cell and cola's
    int rBeer = TownRecipeIndex(WORKSHOP_KEG_TAP, "Tap Beer Keg"), rCola = TownRecipeIndex(WORKSHOP_KEG_TAP, "Tap Cola Keg");
    if (rBeer >= 0) AddBill(tap, rBeer, BILL_DO_UNTIL_X, townDraftRefill);
    if (rCola >= 0) AddBill(tap, rCola, BILL_DO_UNTIL_X, townDraftRefill);
}

// A diner with a keg tap in a town that has kegs ranks its bottle cells under the supermarket's
// shelf (6): the bottles go out through the supermarket, the diner keeps the overflow for when
// nothing is on tap. Without kegs (no woodshop yet, or none at all) it is stocked first (8), as
// before: a tap with nothing to pour mustn't empty the diner of bottles.
static void TownDinerBottleRank(TownLot* L, bool kegs) {
    bool tap = false;
    for (int i = 0; i < L->wsCount; i++) tap |= workshops[L->ws[i]].active && workshops[L->ws[i]].type == WORKSHOP_KEG_TAP;
    int want = tap && kegs ? 6 : 8;
    for (int i = 0; i < L->storeCount; i++) {
        int sp = L->stores[i];
        if (!stockpiles[sp].active || stockpiles[sp].allowedTypes[ITEM_DRAFT_BEER] || stockpiles[sp].allowedTypes[ITEM_DRAFT_COLA]) continue;
        if ((stockpiles[sp].allowedTypes[ITEM_BEER] || stockpiles[sp].allowedTypes[ITEM_COLA]) && stockpiles[sp].priority != want)
            SetStockpilePriority(sp, want);
    }
}

// The herd a pasture is culled down to: the player's keep, else a bit under what the spring grass
// feeds (one head per ~45 grass cells; the grass feeds one per ~35 and the hay store is sized for
// that), never under a bull and two cows. At the grass's own number the herd never got past it:
// cows stop calving when the grass is short, so nothing was culled and no calves came (a year in
// the starter town: 5 head, keep 5, no meat). Under it the herd keeps calving and the calves
// become meat.
int TownPastureKeep(int lot) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active || townLots[lot].kind != LOT_PASTURE) return 0;
    const TownLot* L = &townLots[lot];
    if (L->keep > 0) return L->keep;
    int inside = (L->x2 - L->x1 - 1) * (L->y2 - L->y1 - 1);
    int keep = inside / 45;
    return keep < 3 ? 3 : keep;
}

void TownPastureAdjustKeep(int lot, int delta) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active || townLots[lot].kind != LOT_PASTURE) return;
    int keep = TownPastureKeep(lot) + delta;
    if (keep < 3) keep = 3;
    if (keep > 99) keep = 99;
    townLots[lot].keep = keep;
}

// Culling (needs a butcher lot): a pasture gets one animal marked for slaughter at a time: a spare
// bull (one serves ~6 cows; already when the herd is at its keep) whenever there is one, and while
// the town holds less meat than townMeatTarget (meat in stores, carcasses and animals already
// marked at what the butcher will get from them) and the herd is over its keep, the oldest cow. Never a calf, never a cow with a calf (giving milk), never under a bull and two cows.
int townCulled = 0;
static bool TownHasLot(LotKind kind) {
    for (int l = 0; l < townLotHighWater; l++) if (townLots[l].active && townLots[l].kind == kind) return true;
    return false;
}
static int TownStockAll(ItemType type);
static void TownCull(void) {
    if (!TownHasLot(LOT_BUTCHER)) return;
    int meat = TownStockAll(ITEM_RAW_MEAT) + TownStockAll(ITEM_COOKED_MEAT);
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && (items[i].type == ITEM_COW_CARCASS || items[i].type == ITEM_CARCASS) && items[i].condition != CONDITION_ROTTEN)
            meat += GetButcherYieldFor(items[i].type, (MaterialType)items[i].material)->products[0].count;
    int perCow = GetButcherYieldFor(ITEM_COW_CARCASS, MAT_NONE)->products[0].count;
    for (int i = 0; i < animalCount; i++) if (animals[i].active && animals[i].markedForHunt) meat += perCow;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || L->kind != LOT_PASTURE) continue;
        bool wantMeat = meat < townMeatTarget;
        TownHerd h = TownHerdOf(l);
        int head = h.cows + h.bulls + h.young, keep = TownPastureKeep(l);
        if (head < keep) continue;
        int bullsKeep = (h.cows + 5) / 6;
        if (bullsKeep < 1) bullsKeep = 1;
        // A spare bull goes once the herd is at its keep (he eats what a cow would calve on), a cow
        // only past it
        // A spare bull goes whether or not the town wants meat (its meat is smoked, keeps a month):
        // only while it wanted meat, a second pasture stood with 2 cows and 5 bulls on bare grass
        bool spareBull = h.bulls > bullsKeep, spareCow = wantMeat && h.cows > 2 && head > keep;
        if (!spareBull && !spareCow) continue;
        int best = -1;
        float bestAge = -1.0f;
        bool marked = false;
        for (int i = 0; i < animalCount && !marked; i++) {
            if (!animals[i].active || !AnimalTame(i) || (int)animals[i].z != L->z) continue;
            int x = (int)(animals[i].x / CELL_SIZE), y = (int)(animals[i].y / CELL_SIZE);
            if (x < L->x1 || x > L->x2 || y < L->y1 || y > L->y2) continue;
            if (animals[i].markedForHunt) { marked = true; break; }   // one at a time per pasture
            if (AnimalIsYoung(i)) continue;
            bool male = AnimalIsMale(i);
            if (male ? !spareBull : (spareBull || !spareCow || animalLife[i].milkHours > 0.0f)) continue;
            if (animalLife[i].ageHours > bestAge) { bestAge = animalLife[i].ageHours; best = i; }
        }
        if (marked || best < 0) continue;
        animals[best].markedForHunt = true;
        townCulled++;
        meat += perCow;
        EventLog("Town: pasture %d culls animal %d (%s, herd %d over keep %d)", l, best,
                 AnimalIsMale(best) ? "spare bull" : "oldest cow", h.cows + h.bulls + h.young, TownPastureKeep(l));
    }
}

TownHerd TownHerdOf(int lot) {
    TownHerd h = {0, 0, 0};
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return h;
    const TownLot* L = &townLots[lot];
    for (int i = 0; i < animalCount; i++) {
        if (!animals[i].active || !AnimalTame(i) || (int)animals[i].z != L->z) continue;
        int x = (int)(animals[i].x / CELL_SIZE), y = (int)(animals[i].y / CELL_SIZE);
        if (x < L->x1 || x > L->x2 || y < L->y1 || y > L->y2) continue;
        if (AnimalIsYoung(i)) h.young++;
        else if (AnimalIsMale(i)) h.bulls++;
        else h.cows++;
    }
    return h;
}

int TownAddLot(LotKind kind, int x1, int y1, int x2, int y2, int z, const char** why) {
    const char* dummy;
    if (!why) why = &dummy;
    TownNormRect(&x1, &y1, &x2, &y2);
    int w = x2 - x1 + 1, h = y2 - y1 + 1;
    if (w < TOWN_LOT_MIN || h < TOWN_LOT_MIN) { *why = "a lot is at least 5x5"; return -1; }
    if (w > TOWN_LOT_MAX || h > TOWN_LOT_MAX) { *why = "a lot is at most 24x24"; return -1; }
    for (int y = y1; y <= y2; y++)
        for (int x = x1; x <= x2; x++) {
            if (TownIsRoad(x, y, z)) { *why = "a road is in the way"; return -1; }
            if (TownLotAt(x, y, z) >= 0) { *why = "another lot is in the way"; return -1; }
            if (!TownGroundOk(x, y, z)) { *why = "not flat open ground"; return -1; }
            if (TownIsFarm(kind) && !IsFarmableSoil(x, y, z)) { *why = "not farmable soil"; return -1; }
        }
    if (kind == LOT_PASTURE && (w < 7 || h < 7)) { *why = "a pasture is at least 7x7"; return -1; }
    if (TownMoverIn(x1, y1, x2, y2, z)) { *why = "someone is standing there"; return -1; }
    // Front: the side with the most road along it
    TownSide best = SIDE_N;
    int bestN = 0;
    for (int s = SIDE_N; s <= SIDE_W; s++) {
        int n = TownRoadAlong(x1, y1, x2, y2, z, (TownSide)s);
        if (n > bestN) { bestN = n; best = (TownSide)s; }
    }
    if (bestN == 0) { *why = "a lot must lie along a road"; return -1; }
    int slot = -1;
    for (int i = 0; i < townLotHighWater; i++) if (!townLots[i].active) { slot = i; break; }
    if (slot < 0) {
        if (townLotHighWater >= TOWN_MAX_LOTS) { *why = "too many lots"; return -1; }
        slot = townLotHighWater++;
    }
    TownLot* L = &townLots[slot];
    memset(L, 0, sizeof(*L));
    *L = (TownLot){ .active = true, .kind = kind, .x1 = x1, .y1 = y1, .x2 = x2, .y2 = y2, .z = z, .front = best,
                    .fridge = -1, .stockpile = -1, .supplyItem = -1 };
    if (!TownIsFarm(kind) && kind != LOT_PASTURE && !TownIsPit(kind) && kind != LOT_WOODLOT) TownStampShell(L);
    if (kind == LOT_HOME) { TownFurnishHome(L); TownHomePantry(L); }
    else if (kind == LOT_BARRACKS) { TownFurnishBarracks(L); TownHomePantry(L); }
    else if (kind == LOT_WORK) TownFurnishBakery(L);
    else if (kind == LOT_MILL) TownFurnishMill(L);
    else if (kind == LOT_GRANARY) TownFurnishGranary(L);
    else if (kind == LOT_TOILETS) TownFurnishToilets(L);
    else if (kind == LOT_MARKET) TownFurnishMarket(L);
    else if (kind == LOT_PASTURE) TownFurnishPasture(L);
    else if (kind == LOT_BUTCHER) TownFurnishButcher(L);
    else if (kind == LOT_DINER) { TownFurnishDiner(L); TownDinerDraft(L); }
    else if (kind == LOT_DAIRY) TownFurnishDairy(L);
    else if (kind == LOT_TANNERY) TownFurnishTannery(L);
    else if (kind == LOT_BREWERY) TownFurnishBrewery(L);
    else if (TownIsPit(kind)) TownFurnishPit(L);
    else if (kind == LOT_GLASS_KILN) TownFurnishGlassKiln(L);
    else if (kind == LOT_WOODLOT) TownFurnishWoodlot(L);
    else if (kind == LOT_WOODSHOP) TownFurnishWoodshop(L);
    else if (kind == LOT_TAILOR) TownFurnishTailor(L);
    else TownFurnishFarm(L);
    if (kind == LOT_GLASS_KILN && L->wsCount == 0) {
        TownRemoveLot(slot);
        *why = "no room inside for the 3x3 kiln and a way to it (try 9x7)";
        return -1;
    }
    if (kind == LOT_WOODSHOP && L->wsCount < 2) {
        TownRemoveLot(slot);
        *why = "no room inside for the 3x3 sawmill and bench either side of the aisle (try 9x7)";
        return -1;
    }
    if (kind == LOT_TAILOR && L->wsCount < 2) {
        TownRemoveLot(slot);
        *why = "no room on the back wall for a loom and a tailor's bench either side of the door (try 7x6)";
        return -1;
    }
    return slot;
}

void TownRemoveLot(int lot) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return;
    TownLot* L = &townLots[lot];
    for (int i = 0; i < MAX_MOVERS; i++) {
        if (townHome[i] == lot) townHome[i] = -1;   // homeless now
        if (townJob[i] == lot) townJob[i] = -1;     // out of work
    }
    for (int i = 0; i < L->furnCount; i++) {
        int f = L->furn[i];
        townFurnOwner[f] = TOWN_OWNER_PUBLIC;
        if (!furniture[f].active) continue;
        if (furniture[f].occupant >= 0) ReleaseFurniture(f, furniture[f].occupant);
        RemoveFurniture(f);
    }
    for (int i = 0; i < L->wsCount; i++) {
        townWsLot[L->ws[i]] = -1;
        if (workshops[L->ws[i]].active) DeleteWorkshop(L->ws[i]);
    }
    if (L->stockpile >= 0 && stockpiles[L->stockpile].active) DeleteStockpile(L->stockpile);
    for (int i = 0; i < L->storeCount; i++)
        if (stockpiles[L->stores[i]].active) DeleteStockpile(L->stores[i]);
    int z = L->z;
    if (TownIsPit(L->kind))   // the seam's digging orders
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++)
                if (HasMineDesignation(x, y, z)) CancelDesignation(x, y, z);
    if (L->kind == LOT_WOODLOT)   // the grove: felling orders, trunks, crowns (a cell past the lot too) and roots
        for (int y = L->y1 - 2; y <= L->y2 + 2; y++)
            for (int x = L->x1 - 2; x <= L->x2 + 2; x++) {
                if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) continue;
                bool inside = x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2;
                if (inside && HasChopDesignation(x, y, z)) CancelDesignation(x, y, z);
                for (int zz = z; zz < gridDepth; zz++) {
                    CellType c = GRID(x, y, zz);
                    bool tree = inside ? (c == CELL_SAPLING || c == CELL_TREE_TRUNK || c == CELL_TREE_BRANCH || c == CELL_TREE_LEAVES ||
                                          c == CELL_TREE_FELLED || c == CELL_TREE_ROOT)
                                       : (c == CELL_TREE_LEAVES && GetWallMaterial(x, y, zz) == MAT_PINE && zz > z);
                    if (!tree) continue;
                    GRID(x, y, zz) = CELL_AIR;
                    SetWallMaterial(x, y, zz, MAT_NONE);
                    MarkChunkDirty(x, y, zz);
                }
                if (inside && z > 0 && GRID(x, y, z - 1) == CELL_TREE_ROOT) {
                    PlaceCellFull(x, y, z - 1, NaturalTerrainSpec(CELL_WALL, MAT_DIRT, SURFACE_BARE, true, true));
                }
            }
    if (TownIsFarm(L->kind))   // the field goes back to grass: no designations, no farm state
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++) {
                if (HasFarmDesignation(x, y, z)) CancelDesignation(x, y, z);
                FarmCell fc = FARM(x, y, z);
                if (!fc.tilled && !fc.desiredCropType && !fc.cropType) continue;
                if (fc.tilled && farmActiveCells > 0) farmActiveCells--;
                memset(&FARM_MUT(x, y, z), 0, sizeof(FarmCell));
            }
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) {
            if (GRID(x, y, z) != CELL_AIR || HAS_FLOOR(x, y, z)) {
                CellPlacementSpec spec = {
                    .cellType = CELL_AIR, .wallMat = MAT_NONE, .wallNatural = false,
                    .wallFinish = FINISH_ROUGH, .clearFloor = true, .floorMat = MAT_NONE,
                    .clearWater = false, .surfaceType = SURFACE_BARE
                };
                PlaceCellFull(x, y, z, spec);
            }
            if (z + 1 < gridDepth && HAS_FLOOR(x, y, z + 1)) {
                CLEAR_FLOOR(x, y, z + 1);
                SetFloorMaterial(x, y, z + 1, MAT_NONE);
                MarkChunkDirty(x, y, z + 1);
            }
            TownUnpave(x, y, z);
        }
    L->active = false;
    while (townLotHighWater > 0 && !townLots[townLotHighWater - 1].active) townLotHighWater--;
}

int TownRemoveLotsIn(int x1, int y1, int x2, int y2, int z) {
    TownNormRect(&x1, &y1, &x2, &y2);
    int removed = 0;
    for (int i = townLotHighWater - 1; i >= 0; i--) {
        const TownLot* L = &townLots[i];
        if (!L->active || L->z != z || !TownRectsTouch(x1, y1, x2, y2, L->x1, L->y1, L->x2, L->y2)) continue;
        TownRemoveLot(i);
        removed++;
    }
    return removed;
}

// ---------------------------------------------------------------------------
// Residents
// ---------------------------------------------------------------------------

int TownHomeOf(int moverIdx) {
    if (townLotHighWater == 0) return -1;   // no town (the table is only cleared by ClearTown)
    return (moverIdx >= 0 && moverIdx < MAX_MOVERS) ? townHome[moverIdx] : -1;
}

// A bed or seat to rest on: not in a workplace (the diner's cook slept on its chairs, 1-5 hours at
// a time, the seats eaters and company wanted). Homes and furniture outside lots yes.
bool TownMayRestOn(int furnIdx) {
    if (townLotHighWater == 0 || furnIdx < 0 || furnIdx >= MAX_FURNITURE) return true;
    int lot = TownLotAt(furniture[furnIdx].x, furniture[furnIdx].y, furniture[furnIdx].z);
    return lot < 0 || TownIsResidence(townLots[lot].kind);
}

bool TownMayUseFurniture(int furnIdx, int moverIdx) {
    if (townLotHighWater == 0 || furnIdx < 0 || furnIdx >= MAX_FURNITURE) return true;
    int owner = townFurnOwner[furnIdx];
    return owner == TOWN_OWNER_PUBLIC || owner == moverIdx;
}

int TownResidents(int lot) {
    const TownLot* L = &townLots[lot];
    int n = 0;
    for (int i = 0; i < L->furnCount; i++) n += townFurnOwner[L->furn[i]] >= 0;
    return n;
}

int TownFreeBeds(void) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || !TownIsResidence(L->kind)) continue;
        for (int i = 0; i < L->furnCount; i++) n += townFurnOwner[L->furn[i]] == TOWN_OWNER_NOBODY;
    }
    return n;
}

int TownHomeless(void) {
    int n = 0;
    for (int i = 0; i < moverCount; i++) n += movers[i].active && townHome[i] < 0;
    return n;
}

// A walkable road cell on the map edge: where newcomers arrive
static bool TownEntryCell(int* ox, int* oy, int* oz) {
    for (int r = 0; r < townRoadCount; r++) {
        const TownRoad* rd = &townRoads[r];
        for (int y = rd->y1; y <= rd->y2; y++)
            for (int x = rd->x1; x <= rd->x2; x++) {
                if (x != 0 && y != 0 && x != gridWidth - 1 && y != gridHeight - 1) continue;
                if (!IsCellWalkableAt(rd->z, y, x)) continue;
                *ox = x; *oy = y; *oz = rd->z;
                return true;
            }
    }
    return false;
}

// Give a mover a home: the first unowned bed. Returns the lot or -1.
static int TownGiveHome(int moverIdx) {
    for (int l = 0; l < townLotHighWater; l++) {
        TownLot* L = &townLots[l];
        if (!L->active || !TownIsResidence(L->kind)) continue;
        for (int i = 0; i < L->furnCount; i++) {
            if (townFurnOwner[L->furn[i]] != TOWN_OWNER_NOBODY) continue;
            townFurnOwner[L->furn[i]] = (short)moverIdx;
            townHome[moverIdx] = (short)l;
            ClothesDress(moverIdx);   // town people arrive dressed (part worn, clothes.h)
            return l;
        }
    }
    return -1;
}

// Walk home: to the cell just inside the front door
static void TownSendHome(int moverIdx, int lot) {
    const TownLot* L = &townLots[lot];
    int x, y, w, d;
    TownInsideSize(L, &w, &d);
    TownLocalToWorld(L, w / 2, 0, &x, &y);
    char said[96];
    QueueCommandAt(moverIdx, x, y, L->z, false, said, sizeof(said));
}

// A newcomer brings a little food for the pantry: a new town doesn't starve before the first
// bake (townGroceries loaves, put on the fridge; the pantry stockpile takes them in)
static void TownBringGroceries(TownLot* L) {
    if (townGroceries <= 0 || L->fridge < 0 || !furniture[L->fridge].active) return;
    const Furniture* f = &furniture[L->fridge];
    int idx = SpawnItem(f->x * CELL_SIZE + CELL_SIZE * 0.5f, f->y * CELL_SIZE + CELL_SIZE * 0.5f, (float)f->z, ITEM_BREAD);
    if (idx >= 0) items[idx].stackCount = townGroceries;
}

// Spawning a newcomer: the game's SpawnMoverAt (names, looks: main.c sets the hook); the
// tests, which don't build main.c, get a plain mover
static void TownSpawnFallback(int x, int y, int z) {
    if (moverCount >= MAX_MOVERS || !IsCellWalkableAt(z, y, x)) return;
    Mover* m = &movers[moverCount];
    InitMover(m, x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, (float)z, (Point){x, y, z}, balance.baseMoverSpeed);
    AssignRandomTraits(m);
    moverCount++;
}
void (*townSpawnMover)(int x, int y, int z) = TownSpawnFallback;

static void TownArrive(void) {
    int ex, ey, ez;
    if (TownFreeBeds() == 0 || !TownEntryCell(&ex, &ey, &ez)) return;
    int before = moverCount;
    townSpawnMover(ex, ey, ez);
    if (moverCount == before) return;
    int m = moverCount - 1;
    int lot = TownGiveHome(m);
    if (lot >= 0) {
        TownSendHome(m, lot);
        TownBringGroceries(&townLots[lot]);
    }
    EventLog("Town: mover %d arrives, home lot %d", m, lot);
}

// Emergency imports from outside town: when the town has run out of flour (for a bakery) or wheat
// (for a mill), a
// batch of `want` is put on its delivery spot. Counted in townImported[]: a working chain keeps
// that near 0, a broken one (too small a farm, winter) shows. Without them a town that runs dry
// locks up: starving haulers drop their jobs to look for food, so nothing reaches the bakery.

static int TownStockAll(ItemType type);

// What the town can use of a type: not rotten, in stacks of at least minStack (a quern needs one
// stack of 2; 20 loose single grains blocked the wheat import while the mill stood still)
static int TownUsableStock(ItemType type, int minStack) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || it->type != type || it->condition == CONDITION_ROTTEN) continue;
        if (it->stackCount >= minStack) n += it->stackCount;
    }
    return n;
}

// Seed grain: a harvest gives back one seed, so a field that lost seed (crops the season killed)
// never got its planted area back. Each farm keeps a seed per field cell waiting to be planted:
// wheat from the town's stores is set aside as seed onto the farm's seed store.
static void TownKeepSeed(void) {
    for (int l = 0; l < townLotHighWater; l++) {
        TownLot* L = &townLots[l];
        if (!L->active || !TownIsFarm(L->kind) || L->storeCount == 0) continue;
        CropType crop = (CropType)TownFarmCrop(l);
        ItemType seed = (ItemType)SeedTypeForCrop(crop), harvest = TownFarmHarvestItem(crop);
        int waiting = 0;
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++) {
                FarmCell fc = FARM(x, y, L->z);
                if (fc.desiredCropType != CROP_NONE && fc.cropType == CROP_NONE) waiting++;
            }
        int seeds = 0;
        for (int i = 0; i < itemHighWaterMark; i++)
            if (items[i].active && items[i].type == seed) seeds += items[i].stackCount;
        int want = waiting - seeds;
        if (want <= 0) continue;
        if (want > ItemMaxStack(seed)) want = ItemMaxStack(seed);
        // Take it from a stored, unreserved stack of the harvest (wheat; beets stand in for beet seed)
        for (int i = 0; i < itemHighWaterMark && want > 0; i++) {
            Item* it = &items[i];
            if (!it->active || it->type != harvest || it->reservedBy >= 0 || it->state != ITEM_IN_STOCKPILE) continue;
            int take = it->stackCount < want ? it->stackCount : want;
            const Stockpile* seedStore = &stockpiles[L->stores[0]];
            int si = SpawnItem(seedStore->x * CELL_SIZE + CELL_SIZE * 0.5f, seedStore->y * CELL_SIZE + CELL_SIZE * 0.5f,
                               (float)L->z, seed);
            if (si < 0) return;
            items[si].stackCount = take;
            townSeedKept += take;
            want -= take;
            if (take == it->stackCount) DeleteItem(i);
            else {
                it->stackCount -= take;
                SyncStockpileSlotCount(it->x, it->y, (int)it->z);   // the slot counts units: keep it in step
            }
        }
    }
}

// Rotten food in the town's lots (pantries, shelves, floors) is thrown out, a stand-in for bins
// and a garbage truck (City 1999). Left in place it filled every pantry slot, and "Do Until X"
// counted it: the bakers stopped at 48 rotten loaves while the whole town starved.
static void TownThrowOutRotten(void) {
    for (int i = 0; i < itemHighWaterMark; i++) {
        Item* it = &items[i];
        bool carcass = it->type == ITEM_COW_CARCASS || it->type == ITEM_CARCASS;   // not edible, rots all the same
        if (!it->active || it->condition != CONDITION_ROTTEN || (!ItemIsEdible(it->type) && !carcass)) continue;
        if (it->reservedBy >= 0 || (it->state != ITEM_ON_GROUND && it->state != ITEM_IN_STOCKPILE)) continue;
        int lot = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
        if (lot < 0) continue;
        townWasted[it->type] += it->stackCount;
        townLotWasted[lot] += it->stackCount;
        {
            TownRotEntry* e = &townRotLog[townRotLogCount++ % TOWN_ROT_LOG];
            int cx = (int)(it->x / CELL_SIZE), cy = (int)(it->y / CELL_SIZE), cz = (int)it->z;
            e->day = dayNumber; e->hour = timeOfDay; e->type = it->type; e->count = it->stackCount;
            e->x = cx; e->y = cy; e->z = cz; e->lot = lot;
            e->fridge = (CAPABILITY(cx, cy, cz) & CAP_COLD_STORAGE) != 0;
            e->stored = it->state == ITEM_IN_STOCKPILE;
            e->celsius = GetTemperature(cx, cy, cz);
        }
        EventLog("Town: %d rotten %s thrown out at lot %d", it->stackCount, ItemName(it->type), lot);
        DeleteItem(i);
    }
}

static void TownDeliver(TownLot* L, ItemType type, int want, int runOutBelow) {
    if (want <= 0 || L->wsCount == 0) return;
    if (TownUsableStock(type, runOutBelow) >= runOutBelow) return;   // the town still has some it can use
    // ... or plenty in small stacks (a harvest bigger than the stores lies on the field in 4s;
    // haulers stack it into the granary as room frees): not running out
    if (TownUsableStock(type, 1) >= 4 * runOutBelow) return;
    int idx = SpawnItem(L->supplyX * CELL_SIZE + CELL_SIZE * 0.5f, L->supplyY * CELL_SIZE + CELL_SIZE * 0.5f, (float)L->z, type);
    if (idx < 0) return;
    items[idx].stackCount = want;
    L->supplyItem = idx;
    townImported[type] += want;
    EventLog("Town: %d %s imported for lot %d", want, ItemName(type), (int)(L - townLots));
}

// Imports run until the town makes the thing itself: flour once a mill has ground some (the
// quern bills' counts are saved), wheat once a town farm has harvested
bool TownMakesFlour(void) {
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || L->kind != LOT_MILL) continue;
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            if (w->active && w->billCount > 0 && w->bills[0].completedCount > 0) return true;
        }
    }
    return false;
}

static int TownStockAll(ItemType type) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && items[i].type == type) n += items[i].stackCount;
    return n;
}

void TownSummary(char* buf, int len) {
    int people = 0;
    for (int i = 0; i < moverCount; i++) people += movers[i].active;
    snprintf(buf, len, "Town: %d people (%d homeless, %d without a job, %d free jobs, %d free beds); "
             "stock: %d wheat, %d flour, %d bread (stores hold %d grain); imported: %d wheat, %d flour; wasted: %d bread; %d harvests, %d wheat kept as seed; "
             "%d straw, %d manure (%d dropped), %d compost, %d loads spread",
             people, TownHomeless(), TownUnemployed(), TownFreeJobs(), TownFreeBeds(),
             TownStockAll(ITEM_WHEAT), TownStockAll(ITEM_FLOUR), TownStockAll(ITEM_BREAD), TownStoreCapacity(),
             townImported[ITEM_WHEAT], townImported[ITEM_FLOUR], townWasted[ITEM_BREAD], townHarvests, townSeedKept,
             TownStockAll(ITEM_STRAW), TownStockAll(ITEM_MANURE), dungDropped, TownStockAll(ITEM_COMPOST), townComposted);
    // What people ate, by kind
    {
        int at0 = (int)strlen(buf);
        bool first0 = true;
        for (int t = 0; t < ITEM_TYPE_COUNT && at0 < len - 1; t++) {
            if (mealsEaten[t] <= 0) continue;
            at0 += snprintf(buf + at0, len - at0, "%s %d %s", first0 ? "; eaten:" : ",", mealsEaten[t], ItemName(t));
            first0 = false;
            if (at0 > len - 1) at0 = len - 1;
        }
    }
    // Every other food that rotted, by kind (bread is above)
    int at = (int)strlen(buf);
    bool first = true;
    for (int t = 0; t < ITEM_TYPE_COUNT && at < len - 1; t++) {
        if (t == ITEM_BREAD || townWasted[t] <= 0) continue;
        at += snprintf(buf + at, len - at, "%s %d %s", first ? "; rotted:" : ",", townWasted[t], ItemName(t));
        first = false;
        if (at > len - 1) at = len - 1;
    }
}

bool TownMakesWheat(void) {
    return townHarvests > 0 && TownLotCount(LOT_FARM) > 0;
}

// Straw a farm keeps lying about: two heaps' worth for its compost pile. Past that the straw is
// left on the stubble (no item): bounded, and only as much as the pile will use.
static int TownFarmStrawRoom(const TownLot* L) {
    for (int i = 0; i < L->wsCount; i++) {
        const Workshop* w = &workshops[L->ws[i]];
        if (w->active && w->type == WORKSHOP_COMPOST_PILE && w->billCount > 0)
            return 2 * compostPileRecipes[w->bills[0].recipeIdx].inputCount;
    }
    return 0;   // no pile (a farm from an older save): no straw
}

// Straw the pastures' hay stores still have room for: their room minus the fodder in the
// pastures and the straw lying in farms past what their compost piles keep (on its way over)
int townHayStraw = 2;
// Straw a butcher's smokehouse still has room for (its straw store), while it has a smokehouse
static int TownSmokeStrawRoom(void) {
    int room = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || L->kind != LOT_BUTCHER) continue;
        for (int i = 0; i < L->storeCount; i++) {
            int sp = L->stores[i];
            if (!stockpiles[sp].active || !stockpiles[sp].allowedTypes[ITEM_STRAW]) continue;
            room += stockpiles[sp].width * stockpiles[sp].height * stockpiles[sp].maxStackSize;
        }
        room -= TownLotStock(l, ITEM_STRAW);
    }
    return room > 0 ? room : 0;
}

static int TownHayRoom(void) {
    int room = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active) continue;
        if (L->kind == LOT_PASTURE)
            room += TownLotStoreRoom(l) - TownLotStock(l, ITEM_STRAW) - TownLotStock(l, ITEM_DRIED_GRASS);
        else if (L->kind == LOT_FARM) {
            int extra = TownLotStock(l, ITEM_STRAW) - TownFarmStrawRoom(L);
            if (extra > 0) room -= extra;
        }
    }
    return room;
}

// Food a hungry townsperson may take where it lies: not a butcher's meat (it goes to the diners)
// nor what a diner's kitchen holds (its bread and meat become burgers); a diner's burgers yes.
// Cheap when there is no town.
bool TownMayEat(int itemIdx, int type) {
    if (townLotHighWater == 0 || itemIdx < 0 || itemIdx >= MAX_ITEMS || !items[itemIdx].active) return true;
    const Item* it = &items[itemIdx];
    int lot = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
    if (lot < 0) return true;
    if (townLots[lot].kind == LOT_BUTCHER) return false;
    if (townLots[lot].kind == LOT_DINER) return type == ITEM_BURGER || type == ITEM_SANDWICH || ItemIsTreatDrink(type);
    if (townLots[lot].kind == LOT_BREWERY) return false;   // its bottles go on to the diners and supermarkets
    if (townLots[lot].kind == LOT_DAIRY) return type == ITEM_CHEESE;   // the pots' milk is the cheese's
    return true;
}

// Eating out: a diner's burger counts townEatOut times nearer than it is, so people walk to the
// diner for a meal and eat at its tables (company: whoever else is eating or sitting there). Only
// while it has burgers: with none, the bread at home is nearest again.
float townEatOut = 3.0f;

float TownFoodAppeal(int itemIdx) {
    if (townLotHighWater == 0 || townEatOut <= 1.0f || itemIdx < 0 || itemIdx >= MAX_ITEMS) return 1.0f;
    const Item* it = &items[itemIdx];
    if (!it->active || (it->type != ITEM_BURGER && it->type != ITEM_SANDWICH)) return 1.0f;
    int lot = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
    return (lot >= 0 && townLots[lot].kind == LOT_DINER) ? townEatOut : 1.0f;
}

// A pasture's hay is the herd's: no workshop off the pasture takes it (the farms' compost piles
// emptied the hay stores before winter), and its manure is its muck heap's (the farms' piles fetched
// it pat by pat across the town). Likewise a butcher's straw is its smokehouse's. Cheap when there
// is no town.
bool TownWorkshopMayTake(int wsX, int wsY, int wsZ, int itemIdx) {
    if (townLotHighWater == 0 || itemIdx < 0 || itemIdx >= MAX_ITEMS || !items[itemIdx].active) return true;
    const Item* it = &items[itemIdx];
    if (it->type == ITEM_PLANKS) {   // a woodshop's planks are its kegs and cups (a kiln burnt them)
        int at = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
        return at < 0 || townLots[at].kind != LOT_WOODSHOP || TownLotAt(wsX, wsY, wsZ) == at;
    }
    // A farm's stalks and sods are its own compost pile's: a flax farm's pile fetched the wheat farm's
    // tilled grass one sod a trip across town, its only farmhand walking it the whole first day
    if (it->type == ITEM_STRAW || it->type == ITEM_GRASS) {
        int at = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
        if (at >= 0 && TownIsFarm(townLots[at].kind)) return TownLotAt(wsX, wsY, wsZ) == at;
    }
    // a carcass in the pasture goes to the butcher; its manure is its own muck heap's
    if (!ItemIsFodder(it->type) && it->type != ITEM_MANURE) return true;
    int lot = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
    if (lot < 0 || (townLots[lot].kind != LOT_PASTURE && townLots[lot].kind != LOT_BUTCHER)) return true;
    return TownLotAt(wsX, wsY, wsZ) == lot;
}

// Manure a cow may still drop here: a town pasture keeps what its dung heap holds and
// TOWN_DUNG_LYING pats more (lying in the grass until a hauler takes them). -1 = not a town
// pasture (animals.c's own rule then). Called after a tame animal's bite: cheap when no town.
#define TOWN_DUNG_LYING 4
int TownDungRoom(int x, int y, int z) {
    if (townLotHighWater == 0) return -1;
    int lot = TownLotAt(x, y, z);
    if (lot < 0 || townLots[lot].kind != LOT_PASTURE) return -1;
    const TownLot* L = &townLots[lot];
    int room = TOWN_DUNG_LYING;
    for (int i = 0; i < L->storeCount; i++) {
        const Stockpile* s = &stockpiles[L->stores[i]];
        if (s->active && s->allowedTypes[ITEM_MANURE]) room += s->width * s->height * s->maxStackSize;
    }
    return room - TownLotStock(lot, ITEM_MANURE);
}

// A town pasture's hay as grass for young: each hay or straw in its stores counts TOWN_HAY_GRASS
// grass levels. The grass alone kept a herd at 4 on the starter pasture (168 levels, 300 wanted
// for a fifth) while 101 hay sat in its store: few calves, a cow culled a month, a burger a day
// for 18 people. With the hay the farm's straw grows the herd; the calves eat the grass short,
// the trough takes the hay, and with the hay gone they stop. 0 = not a town pasture.
#define TOWN_HAY_GRASS 2
int TownHayGrass(int x, int y, int z) {
    if (townLotHighWater == 0) return 0;
    int lot = TownLotAt(x, y, z);
    if (lot < 0 || townLots[lot].kind != LOT_PASTURE) return 0;
    return TOWN_HAY_GRASS * (TownLotStock(lot, ITEM_DRIED_GRASS) + TownLotStock(lot, ITEM_STRAW));
}

void TownNoteHarvest(int x, int y, int z) {
    int lot = TownLotAt(x, y, z);
    if (lot >= 0 && townLots[lot].kind == LOT_BEET_FARM) { townBeetHarvests++; return; }   // no straw from beets
    if (lot >= 0 && townLots[lot].kind == LOT_FLAX_FARM) { townFlaxHarvests++; return; }   // nor from flax
    if (lot < 0 || townLots[lot].kind != LOT_FARM) return;
    townHarvests++;
    // The wheat's stalks: one stack per harvest, for the farm's compost pile
    if (townStraw <= 0 || FARM(x, y, z).desiredCropType != CROP_WHEAT) return;
    int keep = TownFarmStrawRoom(&townLots[lot]) - TownLotStock(lot, ITEM_STRAW);
    int n = townStraw < keep ? townStraw : keep;
    if (n < 0) n = 0;
    // and hay for the pastures, while their hay stores have room (haulers carry it over)
    int hay = TownHayRoom();
    n += townHayStraw < hay ? townHayStraw : (hay > 0 ? hay : 0);
    int smoke = TownSmokeStrawRoom();   // and for the butchers' smokehouses
    n += townHayStraw < smoke ? townHayStraw : smoke;
    if (n <= 0) return;
    int idx = SpawnItem(x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, (float)z, ITEM_STRAW);
    if (idx >= 0) items[idx].stackCount = n;
}

// Town farm cells get compost while a whole load soaks in (a load is FERTILIZE_AMOUNT): the
// farming system's own threshold (FERTILITY_LOW, 64) holds a field near half growth. Elsewhere
// FERTILITY_LOW. Called per tilled cell by the farm work cache: cheap when no town.
int TownFertilizeBelow(int x, int y, int z) {
    if (townLotHighWater == 0) return FERTILITY_LOW;
    int lot = TownLotAt(x, y, z);
    return (lot >= 0 && TownIsFarm(townLots[lot].kind)) ? 255 - FERTILIZE_AMOUNT + 1 : FERTILITY_LOW;
}

void TownNoteCompost(int x, int y, int z) {
    if (townLotHighWater == 0) return;
    int lot = TownLotAt(x, y, z);
    if (lot >= 0 && TownIsFarm(townLots[lot].kind)) townComposted++;
}

// ---------------------------------------------------------------------------
// Jobs
// ---------------------------------------------------------------------------

int TownJobOf(int moverIdx) {
    return (moverIdx >= 0 && moverIdx < MAX_MOVERS) ? townJob[moverIdx] : -1;
}

int TownWorkers(int lot) {
    int n = 0;
    for (int i = 0; i < moverCount; i++) n += townJob[i] == lot;
    return n;
}

int TownFreeJobs(void) {
    int n = 0;
    for (int l = 0; l < townLotHighWater; l++)
        if (townLots[l].active && TownIsWorkplace(townLots[l].kind)) {
            int free = townLots[l].beds - TownWorkers(l);
            if (free > 0) n += free;
        }
    return n;
}

int TownUnemployed(void) {
    int n = 0;
    for (int i = 0; i < moverCount; i++) n += movers[i].active && townHome[i] >= 0 && townJob[i] < 0;
    return n;
}

bool TownLotOpen(int lot) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return false;
    float h = timeOfDay;
    if (townOpenHour <= townCloseHour) return h >= townOpenHour && h < townCloseHour;
    return h >= townOpenHour || h < townCloseHour;   // open through midnight
}

bool TownMayCraftAt(int workshopIdx, int moverIdx) {
    if (townLotHighWater == 0 || workshopIdx < 0 || workshopIdx >= MAX_WORKSHOPS) return true;
    int lot = townWsLot[workshopIdx];
    if (lot < 0) return true;   // not a town workplace: anyone, any time
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS || !TownLotOpen(lot)) return false;
    if (townJob[moverIdx] == lot) return true;
    // A workplace short of hands (more jobs than people: the last lot drawn got nobody) is helped
    // out by someone without a job or whose own workplace has nothing to do (TownLot.slack)
    int own = townJob[moverIdx];
    if (moverIdx >= moverCount || !movers[moverIdx].active || townHome[moverIdx] < 0) return false;   // townspeople only
    return (own < 0 || townLots[own].slack) && TownWorkers(lot) < townLots[lot].beds;
}

// Weeds on a town farm grow at townWeedRate of the pace: the farming system's weeds go heavy a
// day after weeding (tuned for small survival plots), so a 96-cell field needed ~4 people
// weeding full time; a grain field gets weeded about once a crop (user's call, 2026-11-25)
float TownWeedFactor(int x, int y, int z) {
    if (townLotHighWater == 0) return 1.0f;
    int lot = TownLotAt(x, y, z);
    return (lot >= 0 && TownIsFarm(townLots[lot].kind)) ? townWeedRate : 1.0f;
}

float TownMeetingPlace(int moverIdx, int x, int y, int z) {
    if (townLotHighWater == 0) return 0.0f;
    int lot = TownLotAt(x, y, z);
    if (lot < 0) return 0.0f;
    if (townLots[lot].kind == LOT_DINER) return 2.0f;   // the town's place to meet: worth going to alone
    if (TownIsResidence(townLots[lot].kind) && TownHomeOf(moverIdx) != lot) return -1.0f;   // a neighbour's
    return 0.0f;
}

bool TownJobAllowed(int moverIdx, int x, int y, int z) {
    if (townLotHighWater == 0 || moverIdx < 0 || moverIdx >= MAX_MOVERS) return true;
    int lot = townJob[moverIdx];
    if (lot < 0 || !TownLotOpen(lot)) return true;   // no job, or off shift: any work
    const TownLot* L = &townLots[lot];
    if (L->slack) return true;   // a pit with its store full, a kiln with nothing to make
    if (z == L->z && x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2) return true;
    // A dairy's worker milks the pastures' cows (and brings the pot back to the dairy)
    if (L->kind == LOT_DAIRY) {
        int at = TownLotAt(x, y, z);
        if (at >= 0 && townLots[at].kind == LOT_PASTURE) return true;
    }
    return false;
}

// Hand out jobs: residents without one take a free job, the workplace with the most room first
static void TownHandOutJobs(void) {
    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active || townHome[i] < 0 || townJob[i] >= 0) continue;
        int best = -1, bestFree = 0;
        for (int l = 0; l < townLotHighWater; l++) {
            if (!townLots[l].active || !TownIsWorkplace(townLots[l].kind)) continue;
            int free = townLots[l].beds - TownWorkers(l);
            if (free > bestFree) { bestFree = free; best = l; }
        }
        if (best < 0) return;   // no free jobs left
        townJob[i] = (short)best;
        EventLog("Town: mover %d works at lot %d", i, best);
    }
}

// A workplace with nobody and work to do takes over the worker of a slack one (a pit with its stock,
// an idle kiln or woodshop, a farm with nothing to grow): with more jobs than people the lots drawn
// last got nobody, and a flax farm was never sown while the pits' diggers stood about
static void TownLendSlackHands(void) {
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        if (!L->active || !TownIsWorkplace(L->kind) || L->slack || L->beds <= 0 || TownWorkers(l) > 0) continue;
        for (int i = 0; i < moverCount; i++) {
            int own = townJob[i];
            if (own < 0 || own == l || !movers[i].active || !townLots[own].slack) continue;
            townJob[i] = (short)l;
            EventLog("Town: mover %d moves from slack lot %d to lot %d (nobody there)", i, own, l);
            break;
        }
    }
}

// A farm is slack while nothing grows or ripens on it and nothing is worth sowing this season
// (flax and beet from autumn, wheat in winter): its farmhands work anywhere till spring
static void TownFarmSlackTick(TownLot* L) {
    int lot = (int)(L - townLots);
    TownFarmStats st = TownFarmStatsOf(lot);
    L->slack = st.growing == 0 && st.ripe == 0 && !CropWorthPlantingNow((CropType)TownFarmCrop(lot));
}

// The day log (debug: console `town days`): the meat-to-burger chain averaged over each game day,
// to see where meat waits (a snapshot at the end of a run said too little). Not saved.
TownDayRow townDayLog[TOWN_DAY_LOG];
int townDayLogCount = 0;
static int townDayStartBurgers, townDayStartCulled;
static int townDayDinerMeals, townDayDinerSeated, townDayBurgersAway, townDayStartSandwiches;

void TownNoteMeal(int moverIdx, int type) {
    if (townLotHighWater == 0 || moverIdx < 0 || moverIdx >= moverCount) return;
    const Mover* m = &movers[moverIdx];
    int lot = TownLotAt((int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), (int)m->z);
    bool diner = lot >= 0 && townLots[lot].kind == LOT_DINER;
    if (diner) { townDayDinerMeals++; if (MoverDiningAt(moverIdx) >= 0) townDayDinerSeated++; }
    else if (type == ITEM_BURGER) townDayBurgersAway++;
}

float TownMoodAverage(void) { return townMoodSamples > 0 ? (float)(townMoodSum / townMoodSamples) : 0.0f; }

static void TownDayLogSample(void) {
    TownDayRow* r = townDayLogCount > 0 ? &townDayLog[(townDayLogCount - 1) % TOWN_DAY_LOG] : NULL;
    if (!r || r->day != dayNumber) {
        r = &townDayLog[townDayLogCount++ % TOWN_DAY_LOG];
        memset(r, 0, sizeof(*r));
        r->day = dayNumber;
        townDayStartBurgers = mealsEaten[ITEM_BURGER];
        townDayStartSandwiches = mealsEaten[ITEM_SANDWICH];
        townDayStartCulled = townCulled;
        townDayDinerMeals = townDayDinerSeated = townDayBurgersAway = 0;
    }
    float kitchenMeat = 0, kitchenBread = 0, shelf = 0, herd = 0;
    for (int l = 0; l < townLotHighWater; l++) {
        if (!townLots[l].active || townLots[l].kind != LOT_DINER) continue;
        kitchenMeat += TownLotStock(l, ITEM_COOKED_MEAT) + TownLotStock(l, ITEM_SMOKED_MEAT);
        kitchenBread += TownLotStock(l, ITEM_BREAD);
        shelf += TownLotStock(l, ITEM_BURGER) + TownLotStock(l, ITEM_SANDWICH);
    }
    for (int i = 0; i < animalCount; i++) herd += animals[i].active && AnimalTame(i);
    float mood = 0.0f;
    int people = 0;
    for (int i = 0; i < moverCount; i++) if (movers[i].active) { mood += movers[i].mood; people++; }
    if (people > 0) { mood /= people; townMoodSum += mood; townMoodSamples++; }
    float n = (float)r->samples, k = 1.0f / (n + 1.0f);
    r->mood += (mood - r->mood) * k;
    r->cookedMeat += (TownStockAll(ITEM_COOKED_MEAT) - r->cookedMeat) * k;
    r->rawMeat += (TownStockAll(ITEM_RAW_MEAT) - r->rawMeat) * k;
    r->kitchenMeat += (kitchenMeat - r->kitchenMeat) * k;
    r->kitchenBread += (kitchenBread - r->kitchenBread) * k;
    r->shelf += (shelf - r->shelf) * k;
    r->herd += (herd - r->herd) * k;
    r->samples++;
    r->burgersEaten = mealsEaten[ITEM_BURGER] - townDayStartBurgers;
    r->sandwichesEaten = mealsEaten[ITEM_SANDWICH] - townDayStartSandwiches;
    r->culled = townCulled - townDayStartCulled;
    r->dinerMeals = townDayDinerMeals;
    r->dinerSeated = townDayDinerSeated;
    r->burgersAway = townDayBurgersAway;
}

void TownTick(float dt) {
    if (townLotHighWater == 0) return;
    townArrivalTimer += dt;
    townHousekeepTimer += dt;
    float housekeep = GameHoursToGameSeconds(0.1f);
    if (townHousekeepTimer < housekeep) return;
    townHousekeepTimer = 0.0f;
    TownDayLogSample();
    // Owners who are gone free their bed
    for (int l = 0; l < townLotHighWater; l++) {
        TownLot* L = &townLots[l];
        if (!L->active || !TownIsResidence(L->kind)) continue;
        for (int i = 0; i < L->furnCount; i++) {
            int o = townFurnOwner[L->furn[i]];
            if (o >= 0 && (o >= moverCount || !movers[o].active)) {
                townFurnOwner[L->furn[i]] = TOWN_OWNER_NOBODY;
                if (o < MAX_MOVERS) townHome[o] = -1;
            }
        }
    }
    for (int i = 0; i < moverCount; i++)
        if (townJob[i] >= 0 && !movers[i].active) townJob[i] = -1;   // gone: the job is free again
    // Homeless movers already in town take a free bed first, then newcomers arrive
    for (int i = 0; i < moverCount && TownFreeBeds() > 0; i++)
        if (movers[i].active && townHome[i] < 0) {
            int lot = TownGiveHome(i);
            if (lot >= 0) TownSendHome(i, lot);
        }
    if (townArrivalTimer >= GameHoursToGameSeconds(townArrivalGH)) {
        townArrivalTimer = 0.0f;
        TownArrive();
    }
    TownHandOutJobs();
    TownCull();
    TownThrowOutRotten();
    TownKeepSeed();
    // Bakeries' targets follow the number of homes; irrigated farms stay wet (a stand-in for a
    // well and watering: rain alone leaves the soil dry, wheat then grows at a third of its pace)
    TownTrackBreadUse();
    int breadTarget = TownBakeTarget();
    int cookedMeat = TownStockAll(ITEM_COOKED_MEAT), smokedMeat = TownStockAll(ITEM_SMOKED_MEAT);
    int rawMeat = TownStockAll(ITEM_RAW_MEAT);
    // The smokehouse takes only what the stove won't: raw meat past what cooking to the target uses
    bool smokeSurplus = rawMeat > (townMeatTarget > cookedMeat ? townMeatTarget - cookedMeat : 0);
    // A supermarket takes all the bread: the pantries stop storing it (what they hold moves on
    // there), and people pick a loaf up at the shop. Without one, the haulers fill the pantries.
    bool market = TownLotCount(LOT_MARKET) > 0;
    bool kegsInTown = TownKegsInTown() > 0;
    for (int l = 0; l < townLotHighWater; l++) {
        TownLot* L = &townLots[l];
        if (!L->active || L->stockpile < 0 || !stockpiles[L->stockpile].active) continue;
        if (stockpiles[L->stockpile].allowedTypes[ITEM_BREAD] == market) SetStockpileFilter(L->stockpile, ITEM_BREAD, !market);
    }
    for (int l = 0; l < townLotHighWater; l++) {
        TownLot* L = &townLots[l];
        if (!L->active) continue;
        if (L->kind == LOT_WORK || L->kind == LOT_MILL)
            for (int i = 0; i < L->wsCount; i++) {
                Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->billCount == 0 || w->bills[0].mode != BILL_DO_UNTIL_X) continue;
                w->bills[0].targetCount = L->kind == LOT_WORK ? breadTarget : townFlourTarget;
            }
        if (L->kind == LOT_TANNERY)
            for (int i = 0; i < L->wsCount; i++) {
                Workshop* w = &workshops[L->ws[i]];
                if (w->active && w->type == WORKSHOP_TAILOR && w->billCount > 0 && w->bills[0].mode == BILL_DO_UNTIL_X)
                    w->bills[0].targetCount = townShoesTarget;
            }
        if (L->kind == LOT_BREWERY)
            for (int i = 0; i < L->wsCount; i++) {
                Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->type != WORKSHOP_BREWING_VAT || w->billCount == 0 || w->bills[0].mode != BILL_DO_UNTIL_X) continue;
                int r = w->bills[0].recipeIdx;
                ItemType out = r >= 0 && r < brewingVatRecipeCount ? brewingVatRecipes[r].outputType : ITEM_BEER;
                w->bills[0].targetCount = out == ITEM_COLA ? townColaTarget : out == ITEM_BEER ? townBeerTarget : townFullKegTarget;
            }
        if (L->kind == LOT_DAIRY)
            for (int i = 0; i < L->wsCount; i++) {
                Workshop* w = &workshops[L->ws[i]];
                if (w->active && w->billCount > 0 && w->bills[0].mode == BILL_DO_UNTIL_X) w->bills[0].targetCount = townCheeseTarget;
            }
        if (TownIsPit(L->kind)) TownPitTick(L);
        if (L->kind == LOT_GLASS_KILN) TownGlassKilnTick(L);
        if (L->kind == LOT_WOODLOT) TownWoodlotTick(L);
        if (L->kind == LOT_WOODSHOP) TownWoodshopTick(L);
        if (L->kind == LOT_TAILOR) TownTailorTick(L);
        if (TownIsFarm(L->kind)) TownFarmSlackTick(L);
        // A butcher per pasture, up to two (2026-12-18): two pastures' culls were ~22 hours of a
        // butcher's work a cow and the raw meat rotted; with one pasture a second sat idle
        if (L->kind == LOT_BUTCHER && L->wsCount > 0) L->beds = TownLotCount(LOT_PASTURE) >= 2 ? 2 : 1;
        if (L->kind == LOT_BUTCHER)
            for (int i = 0; i < L->wsCount; i++) {
                Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->type != WORKSHOP_SMOKEHOUSE || w->billCount == 0) continue;
                w->bills[0].targetCount = townSmokedTarget;
                if (!w->bills[0].suspendedNoStorage) w->bills[0].suspended = !smokeSurplus;
            }
        if (L->kind == LOT_DINER) {
            for (int i = 0; i < L->wsCount; i++) {
                Workshop* w = &workshops[L->ws[i]];
                if (w->active && w->type == WORKSHOP_KEG_TAP) {
                    // A keg of each drink is tapped when its cups run low, while the town has a keg of it
                    for (int b = 0; b < w->billCount; b++) {
                        Bill* bill = &w->bills[b];
                        if (bill->recipeIdx < 0 || bill->recipeIdx > 1) continue;
                        if (bill->mode == BILL_DO_UNTIL_X) bill->targetCount = townDraftRefill;
                        if (!bill->suspendedNoStorage) bill->suspended = TownStockAll(kegTapRecipes[bill->recipeIdx].inputType) == 0;
                    }
                    continue;
                }
                int nRec = 0;
                const Recipe* rec = w->active ? GetRecipesForWorkshop(w->type, &nRec) : NULL;
                for (int b = 0; w->active && b < w->billCount; b++) {
                    if (w->bills[b].mode != BILL_DO_UNTIL_X) continue;
                    int ri = w->bills[b].recipeIdx;
                    bool sandwich = rec && ri >= 0 && ri < nRec && rec[ri].outputType == ITEM_SANDWICH;
                    w->bills[b].targetCount = sandwich ? townSandwichTarget : townBurgerTarget;
                }
            }
            TownDinerBottleRank(L, kegsInTown);
            // The kitchen takes bread only while there is cooked meat to put in it: with none, its
            // loaves rotted waiting (138 wasted in a year) while the bakery sent more. Without
            // meat the bread goes back out to the shop. Cheese counts too (a cheese sandwich).
            bool meatAround = cookedMeat + smokedMeat > 0 || (townSandwichTarget > 0 && TownStockAll(ITEM_CHEESE) > 0);
            int sp = L->storeCount > 0 ? L->stores[0] : -1;   // the kitchen's bread store
            if (sp >= 0 && stockpiles[sp].active && !stockpiles[sp].allowedTypes[ITEM_BURGER] &&
                stockpiles[sp].allowedTypes[ITEM_BREAD] != meatAround)
                SetStockpileFilter(sp, ITEM_BREAD, meatAround);
        }
        if (TownIsFarm(L->kind) && townIrrigation)
            for (int y = L->y1; y <= L->y2; y++)
                for (int x = L->x1; x <= L->x2; x++)
                    if (FARM(x, y, L->z).tilled && L->z > 0) SoilWetAtLeast(x, y, L->z - 1, WATER_POUR_MOISTURE);   // the soil below the farm cell
        // A pasture's grass the same way: without rain (town weather is off) the soil goes parched
        // and drought wears the grass to bare dirt in days: the whole herd starved by day 12
        if (L->kind == LOT_PASTURE && townIrrigation && L->z > 0)
            for (int y = L->y1 + 1; y < L->y2; y++)
                for (int x = L->x1 + 1; x < L->x2; x++) SoilWetAtLeast(x, y, L->z - 1, WATER_POUR_MOISTURE);
    }
    TownLendSlackHands();
    for (int l = 0; l < townLotHighWater; l++) {
        if (!townLots[l].active) continue;
        if (townLots[l].kind == LOT_WORK) TownDeliver(&townLots[l], ITEM_FLOUR, townFlourDelivery, 4);   // a batch: Bake Loaves
        if (townLots[l].kind == LOT_MILL) TownDeliver(&townLots[l], ITEM_WHEAT, townWheatDelivery, 8);   // Mill Flour
    }
}

// ---------------------------------------------------------------------------
// Save / load
// ---------------------------------------------------------------------------

typedef struct {
    bool active;
    int kind;
    int x1, y1, x2, y2, z;
    int front, doorX, doorY, beds, supplyX, supplyY;
} TownLotSave;

// A lot's furniture in cell order (row-major over the lot): the same order before and after a
// load, whatever indices the furniture gets
static int TownLotFurnitureInCellOrder(const TownLot* L, int* out, int max) {
    int n = 0;
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) {
            int f = GetFurnitureAt(x, y, L->z);
            if (f >= 0 && n < max) out[n++] = f;
        }
    return n;
}

void TownSave(FILE* f) {
    fwrite(&townRoadCount, sizeof(int), 1, f);
    fwrite(townRoads, sizeof(TownRoad), townRoadCount, f);
    fwrite(&townLotHighWater, sizeof(int), 1, f);
    for (int l = 0; l < townLotHighWater; l++) {
        const TownLot* L = &townLots[l];
        TownLotSave ls = { L->active, (int)L->kind, L->x1, L->y1, L->x2, L->y2, L->z,
                           (int)L->front, L->doorX, L->doorY, L->beds, L->supplyX, L->supplyY };
        fwrite(&ls, sizeof(ls), 1, f);
        int furn[TOWN_MAX_LOT_FURN];
        int n = L->active ? TownLotFurnitureInCellOrder(L, furn, TOWN_MAX_LOT_FURN) : 0;
        fwrite(&n, sizeof(int), 1, f);
        for (int i = 0; i < n; i++) {
            short owner = townFurnOwner[furn[i]];
            fwrite(&owner, sizeof(short), 1, f);
        }
    }
}

// After the lot's geometry is back: its furniture, workshops, pantry and flour stack from the cells
static void TownRelinkLot(TownLot* L) {
    L->furnCount = TownLotFurnitureInCellOrder(L, L->furn, TOWN_MAX_LOT_FURN);
    L->fridge = -1;
    for (int i = 0; i < L->furnCount; i++)
        if (furniture[L->furn[i]].type == FURNITURE_FRIDGE && TownIsResidence(L->kind)) L->fridge = L->furn[i];   // a pantry (a supermarket's are shelves)
    L->wsCount = 0;
    for (int w = 0; w < MAX_WORKSHOPS && L->wsCount < TOWN_MAX_LOT_WS; w++)
        if (workshops[w].active && workshops[w].z == L->z && workshops[w].x >= L->x1 && workshops[w].x <= L->x2
            && workshops[w].y >= L->y1 && workshops[w].y <= L->y2) {
            townWsLot[w] = (short)(L - townLots);
            L->ws[L->wsCount++] = w;
        }
    L->storeCount = 0;
    for (int sp = 0; sp < stockpileHighWater && L->storeCount < TOWN_MAX_LOT_STORES; sp++) {
        const Stockpile* st = &stockpiles[sp];
        if (!st->active || st->z != L->z || st->x < L->x1 || st->x > L->x2 || st->y < L->y1 || st->y > L->y2) continue;
        if (TownIsResidence(L->kind)) continue;   // a home's only stockpile is the pantry (below)
        L->stores[L->storeCount++] = sp;
    }
    L->stockpile = -1;
    if (L->fridge >= 0) {
        const Furniture* fr = &furniture[L->fridge];
        for (int sp = 0; sp < stockpileHighWater; sp++)
            if (stockpiles[sp].active && stockpiles[sp].x == fr->x && stockpiles[sp].y == fr->y && stockpiles[sp].z == fr->z)
                { L->stockpile = sp; break; }
    }
    L->supplyItem = -1;
    ItemType supplyType = L->kind == LOT_WORK ? ITEM_FLOUR : ITEM_WHEAT;
    if (L->kind == LOT_WORK || L->kind == LOT_MILL)
        for (int i = 0; i < itemHighWaterMark; i++)
            if (items[i].active && items[i].type == supplyType && items[i].state == ITEM_ON_GROUND && (int)items[i].z == L->z
                && (int)(items[i].x / CELL_SIZE) == L->supplyX && (int)(items[i].y / CELL_SIZE) == L->supplyY)
                { L->supplyItem = i; break; }
}

static bool TownReadSection(FILE* f, bool apply) {
    int roads = 0, lots = 0;
    if (fread(&roads, sizeof(int), 1, f) != 1 || roads < 0 || roads > TOWN_MAX_ROADS) return false;
    TownRoad roadBuf[1];
    for (int r = 0; r < roads; r++) {
        if (fread(apply ? &townRoads[r] : roadBuf, sizeof(TownRoad), 1, f) != 1) return false;
    }
    if (fread(&lots, sizeof(int), 1, f) != 1 || lots < 0 || lots > TOWN_MAX_LOTS) return false;
    if (apply) { ClearTown(); townRoadCount = roads; }
    for (int l = 0; l < lots; l++) {
        TownLotSave ls;
        int n = 0;
        if (fread(&ls, sizeof(ls), 1, f) != 1 || fread(&n, sizeof(int), 1, f) != 1) return false;
        if (n < 0 || n > TOWN_MAX_LOT_FURN) return false;
        short owners[TOWN_MAX_LOT_FURN];
        if (n > 0 && fread(owners, sizeof(short), n, f) != (size_t)n) return false;
        if (!apply) continue;
        TownLot* L = &townLots[l];
        *L = (TownLot){ .active = ls.active, .kind = (LotKind)ls.kind, .x1 = ls.x1, .y1 = ls.y1, .x2 = ls.x2, .y2 = ls.y2,
                        .z = ls.z, .front = (TownSide)ls.front, .doorX = ls.doorX, .doorY = ls.doorY, .beds = ls.beds,
                        .supplyX = ls.supplyX, .supplyY = ls.supplyY, .fridge = -1, .stockpile = -1, .supplyItem = -1 };
        townLotHighWater = l + 1;
        if (!L->active) continue;
        TownRelinkLot(L);
        for (int i = 0; i < L->furnCount && i < n; i++) {
            townFurnOwner[L->furn[i]] = owners[i];
            if (owners[i] >= 0 && owners[i] < MAX_MOVERS) townHome[owners[i]] = (short)l;
        }
    }
    if (apply) {
        townLotHighWater = lots;
        while (townLotHighWater > 0 && !townLots[townLotHighWater - 1].active) townLotHighWater--;
    }
    return true;
}

// The rule isn't in the save: a save with town lots is a town (burgers on a plate, as StartTown
// sets it); any other save gets the default back. Loaded town saves had their diner burgers
// leaving leftovers again (30 rotted at the diner).
bool TownLoad(FILE* f) {
    bool ok = TownReadSection(f, true);
    burgerWrappers = townLotHighWater == 0;
    tempSpoilage = townLotHighWater > 0;
    socialNeedEnabled = townLotHighWater > 0;   // company: at work, at home, out at the diner (social.c)
    return ok;
}

void TownSaveKeeps(FILE* f) {
    fwrite(&townLotHighWater, sizeof(int), 1, f);
    for (int l = 0; l < townLotHighWater; l++) fwrite(&townLots[l].keep, sizeof(int), 1, f);
}

bool TownLoadKeeps(FILE* f, bool apply) {
    int n = 0;
    if (fread(&n, sizeof(int), 1, f) != 1 || n < 0 || n > TOWN_MAX_LOTS) return false;
    for (int l = 0; l < n; l++) {
        int keep = 0;
        if (fread(&keep, sizeof(int), 1, f) != 1) return false;
        if (apply && l < townLotHighWater) townLots[l].keep = keep;
    }
    return true;
}
bool TownSkipSave(FILE* f) { return TownReadSection(f, false); }
