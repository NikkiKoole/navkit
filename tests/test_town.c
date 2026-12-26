// Town (docs/vision/town.md): roads pave the ground; a lot along a road gets a building at once,
// its door facing the road, furniture inside; removing a lot or road puts the grass back.
#include "../vendor/c89spec.h"
#include "../vendor/raylib.h"

static bool test_verbose = false;

#include "../src/game_state.h"
#include "../src/world/grid.h"
#include "../src/world/material.h"
#include "../src/world/cell_defs.h"
#include "../src/world/pathfinding.h"
#include "../src/entities/mover.h"
#include "../src/entities/furniture.h"
#include "../src/entities/town.h"
#include "../src/entities/social.h"
#include "../src/entities/shoes.h"
#include "../src/entities/clothes.h"
#include "../src/entities/action_queue.h"
#include "../src/entities/tool_quality.h"
#include "../src/entities/bottles.h"
#include "../src/simulation/mood.h"
#include "../src/entities/animals.h"
#include "../src/entities/items.h"
#include "../src/entities/jobs.h"
#include "../src/simulation/balance.h"
#include "../src/simulation/needs.h"
#include "../src/entities/stockpiles.h"
#include "../src/entities/workshops.h"
#include "../src/core/time.h"
#include "../src/core/describe.h"
#include "../src/core/selection.h"
#include "../src/simulation/farming.h"
#include "../src/simulation/weather.h"
#include "../src/world/designations.h"
#include <stdlib.h>
#include "test_helpers.h"
#include <string.h>
#include <math.h>

#define TW 40
bool SaveWorld(const char* filename);
bool LoadWorld(const char* filename);

static void SetupTown(void) {
    InitTestGrid(TW, TW);
    for (int y = 0; y < TW; y++)
        for (int x = 0; x < TW; x++) {
            GRID(x, y, 0) = CELL_WALL;
            SetWallMaterial(x, y, 0, MAT_DIRT);
            SetWallNatural(x, y, 0);
            for (int z = 1; z < gridDepth; z++) GRID(x, y, z) = CELL_AIR;
        }
    ClearMovers();
    ClearFurniture();
    ClearItems();
    ClearStockpiles();
    ClearWorkshops();
    ClearTown();
}

static int CountFurnitureIn(int x1, int y1, int x2, int y2) {
    int n = 0;
    for (int i = 0; i < furnitureHighWater; i++)
        if (furniture[i].active && furniture[i].x >= x1 && furniture[i].x <= x2 && furniture[i].y >= y1 && furniture[i].y <= y2) n++;
    return n;
}

static int CountFurnitureType(FurnitureType t) {
    int n = 0;
    for (int i = 0; i < furnitureHighWater; i++) n += furniture[i].active && furniture[i].type == t;
    return n;
}

describe(town_roads) {
    it("paves the ground under a road and knows its cells") {
        SetupTown();
        int r = TownAddRoad(0, 10, 20, 12, 1, NULL);
        expect(r == 0);
        expect(TownIsRoad(5, 11, 1));
        expect(!TownIsRoad(5, 13, 1));
        expect(GetWallMaterial(5, 11, 0) == MAT_CONCRETE);
        expect(IsCellWalkableAt(1, 11, 5));
    }
    it("removing a road puts the dirt back, but not under another road") {
        SetupTown();
        TownAddRoad(0, 10, 20, 12, 1, NULL);
        TownAddRoad(10, 0, 12, 30, 1, NULL);   // crosses the first
        expect(TownRemoveRoadsIn(2, 11, 2, 11, 1) == 1);
        expect(GetWallMaterial(2, 11, 0) == MAT_DIRT);
        expect(GetWallMaterial(11, 11, 0) == MAT_CONCRETE);   // the crossing: still the other road
        expect(townRoadCount == 1);
    }
    it("a road is quicker to walk than grass; a tilled field slower") {
        SetupTown();
        TownAddRoad(0, 10, 20, 12, 1, NULL);
        expect(GetCellMoveCost(5, 11, 1) == MIN_CELL_COST);
        expect(GetCellMoveCost(5, 20, 1) == 10);
        FARM_MUT(5, 20, 1).tilled = 1;
        farmActiveCells++;
        expect(GetCellMoveCost(5, 20, 1) == fieldMoveCost && fieldMoveCost > 10);
        FARM_MUT(5, 20, 1).tilled = 0;
        farmActiveCells--;
    }
}

describe(town_lots) {
    it("refuses a lot that is not along a road") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        const char* why = NULL;
        expect(TownAddLot(LOT_HOME, 2, 20, 8, 26, 1, &why) < 0);
        expect(why != NULL);
        expect(TownAddLot(LOT_HOME, 2, 2, 3, 9, 1, &why) < 0);    // too small
        expect(TownAddLot(LOT_HOME, 2, 9, 8, 15, 1, &why) < 0);   // on the road
    }
    it("builds a home whose door faces the road, for every side") {
        // Road in the middle both ways; one lot on each side of it
        static const struct { int x1, y1, x2, y2; TownSide front; } lots[] = {
            { 22,  2, 28,  8, SIDE_W },   // east of the north-south road
            {  2, 22,  8, 28, SIDE_N },   // south of the east-west road
            { 22, 22, 28, 28, SIDE_N },   // also south (touches both roads: more road along N)
            {  2, 12,  8, 18, SIDE_S },   // north of the east-west road
        };
        for (int k = 0; k < 4; k++) {
            SetupTown();
            TownAddRoad(0, 19, 39, 21, 1, NULL);   // east-west
            TownAddRoad(19, 0, 21, 18, 1, NULL);   // north-south (north half)
            int lot = TownAddLot(LOT_HOME, lots[k].x1, lots[k].y1, lots[k].x2, lots[k].y2, 1, NULL);
            expect(lot >= 0);
            if (lot < 0) continue;
            const TownLot* L = &townLots[lot];
            expect(L->front == lots[k].front);
            expect(GRID(L->doorX, L->doorY, 1) == CELL_DOOR);
            expect(L->beds >= 1);
            expect(CountFurnitureType(FURNITURE_PLANK_BED) == L->beds);
            expect(CountFurnitureType(FURNITURE_TAP) == 1);
            // all furniture inside the lot, none on the door
            expect(CountFurnitureIn(L->x1, L->y1, L->x2, L->y2) == L->furnCount);
            expect(GetFurnitureAt(L->doorX, L->doorY, 1) < 0);
            // every bed reachable from the road
            BuildEntrances();
            BuildGraph();
            Point road = { L->front == SIDE_W ? 20 : 5, L->front == SIDE_W ? 5 : 20, 1 };
            for (int i = 0; i < L->furnCount; i++) {
                const Furniture* f = &furniture[L->furn[i]];
                if (f->type != FURNITURE_PLANK_BED) continue;
                Point bed = { f->x, f->y, 1 };
                expect(IsReachable(road, bed));
            }
        }
    }
    it("a work lot (bakery) gets work spots (stoves)") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 19, 1, NULL);
        expect(lot >= 0);
        expect(townLots[lot].beds >= 3);
        expect(TownLotCount(LOT_WORK) == 1);
    }
    it("removing a lot clears its building and furniture") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_HOME, 2, 13, 9, 19, 1, NULL);
        expect(lot >= 0);
        expect(TownRemoveLotsIn(5, 15, 5, 15, 1) == 1);
        expect(TownLotAt(5, 15, 1) < 0);
        expect(CountFurnitureIn(2, 13, 9, 19) == 0);
        bool clear = true;
        for (int y = 13; y <= 19; y++)
            for (int x = 2; x <= 9; x++)
                if (GRID(x, y, 1) != CELL_AIR || HAS_FLOOR(x, y, 1) || HAS_FLOOR(x, y, 2)) clear = false;
        expect(clear);
        // and the lot can be built again
        expect(TownAddLot(LOT_HOME, 2, 13, 9, 19, 1, NULL) >= 0);
    }
}

// A street from the west edge, one home lot on it with `beds` beds wanted (lot size picks it)
static int SetupStreetWithHome(void) {
    SetupTown();
    ClearItems();
    ClearStockpiles();
    ClearWorkshops();
    ClearJobs();
    InitBalance();
    TownAddRoad(0, 10, 39, 12, 1, NULL);
    int lot = TownAddLot(LOT_HOME, 10, 13, 16, 17, 1, NULL);   // 7x5: inside 5x2 = 1 bed
    BuildEntrances();
    BuildGraph();
    return lot;
}

describe(town_residents) {
    it("a free bed draws a newcomer from the edge road, who gets that home") {
        int lot = SetupStreetWithHome();
        expect(lot >= 0);
        expect(townLots[lot].beds == 1);
        expect(TownFreeBeds() == 1);
        townArrivalGH = 0.05f;
        for (int t = 0; t < 600; t++) TownTick(1.0f);   // 10 game minutes in 1 s steps
        expect(moverCount == 1);
        expect(TownHomeOf(0) == lot);
        expect(TownResidents(lot) == 1);
        expect(TownFreeBeds() == 0);
        expect((int)(movers[0].x / CELL_SIZE) == 0);    // arrived at the map edge
    }
    it("only one newcomer per free bed") {
        SetupStreetWithHome();
        townArrivalGH = 0.05f;
        for (int t = 0; t < 6000; t++) TownTick(1.0f);
        expect(moverCount == 1);
    }
    it("someone else's bed is not for resting; a public bed is") {
        int lot = SetupStreetWithHome();
        townArrivalGH = 0.05f;
        for (int t = 0; t < 600; t++) TownTick(1.0f);
        int bed = -1;
        for (int i = 0; i < townLots[lot].furnCount; i++)
            if (furniture[townLots[lot].furn[i]].type == FURNITURE_PLANK_BED) bed = townLots[lot].furn[i];
        expect(bed >= 0);
        expect(TownMayUseFurniture(bed, 0));
        expect(!TownMayUseFurniture(bed, 1));
        int pub = SpawnFurniture(30, 30, 1, FURNITURE_PLANK_BED, MAT_OAK);
        expect(TownMayUseFurniture(pub, 1));
    }
    it("a home's fridge is a stockpile for bread only") {
        int lot = SetupStreetWithHome();
        int sp = townLots[lot].stockpile;
        expect(sp >= 0 && stockpiles[sp].active);
        const Furniture* f = &furniture[townLots[lot].fridge];
        expect(stockpiles[sp].x == f->x && stockpiles[sp].y == f->y);
        expect(stockpiles[sp].allowedTypes[ITEM_BREAD]);
        expect(!stockpiles[sp].allowedTypes[ITEM_FLOUR]);
        TownRemoveLot(lot);
        expect(!stockpiles[sp].active);
    }
    it("a barracks has many beds, a tap and a pantry, no toilet; newcomers move in") {
        SetupTown();
        ClearItems();
        ClearStockpiles();
        ClearWorkshops();
        ClearJobs();
        InitBalance();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_BARRACKS, 10, 13, 20, 22, 1, NULL);   // 11x10
        expect(lot >= 0);
        BuildEntrances();
        BuildGraph();
        int beds = 0, toilets = 0, taps = 0;
        for (int i = 0; i < townLots[lot].furnCount; i++) {
            FurnitureType t = furniture[townLots[lot].furn[i]].type;
            beds += t == FURNITURE_PLANK_BED;
            toilets += t == FURNITURE_TOILET;
            taps += t == FURNITURE_TAP;
        }
        expect(beds == townLots[lot].beds);
        expect(beds > 6);                      // more than a home's most
        expect(toilets == 0);
        expect(taps >= 2 && taps * 10 >= beds);   // a tap per ~8 beds: one tap for a dormitory was a queue
        expect(townLots[lot].stockpile >= 0);  // the fridge pantry
        expect(TownFreeBeds() == beds);
        townArrivalGH = 0.05f;
        for (int t = 0; t < 600; t++) TownTick(1.0f);
        expect(moverCount >= 1);
        expect(TownHomeOf(0) == lot);
    }
    it("removing a home makes its residents homeless") {
        int lot = SetupStreetWithHome();
        townArrivalGH = 0.05f;
        for (int t = 0; t < 600; t++) TownTick(1.0f);
        TownRemoveLot(lot);
        expect(TownHomeOf(0) == -1);
        expect(TownHomeless() == 1);
    }
}

describe(town_bakery) {
    it("a bakery gets stoves that bake until the pantries are stocked, each with a counter within 2") {
        SetupTown();
        ClearItems();
        ClearStockpiles();
        ClearWorkshops();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        int stoves = 0, counters = 0;
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            if (w->type == WORKSHOP_COUNTER) counters++;
            if (w->type != WORKSHOP_STOVE) continue;
            stoves++;
            expect(w->billCount == 1 && w->bills[0].mode == BILL_DO_UNTIL_X && w->bills[0].targetCount > 0);
            expect(strcmp(stoveRecipes[w->bills[0].recipeIdx].name, "Bake Loaves") == 0);
            bool near = false;
            for (int j = 0; j < L->wsCount; j++) {
                const Workshop* c = &workshops[L->ws[j]];
                if (c->type == WORKSHOP_COUNTER && abs(c->x - w->x) <= 2 && abs(c->y - w->y) <= 2) near = true;
            }
            expect(near);
        }
        expect(stoves >= 2);
        expect(counters >= stoves - 1);
        expect(L->beds == stoves);
    }
    it("flour is imported only when the whole town has run out, and counted") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        townFlourDelivery = 20;
        townArrivalGH = 24.0f;
        for (int t = 0; t < 60; t++) TownTick(1.0f);
        int fl = townLots[lot].supplyItem;
        expect(fl >= 0 && items[fl].type == ITEM_FLOUR && items[fl].stackCount == 20);
        expect((int)(items[fl].x / CELL_SIZE) == townLots[lot].supplyX);
        expect(townImported[ITEM_FLOUR] == 20);
        items[fl].stackCount = 5;                      // used, but the town still has 5: no import
        for (int t = 0; t < 60; t++) TownTick(1.0f);
        expect(townImported[ITEM_FLOUR] == 20);
        items[fl].stackCount = 2;                      // a stack too small for a batch (4) ...
        int elsewhere = SpawnItem(35 * CELL_SIZE, 35 * CELL_SIZE, 1, ITEM_FLOUR);   // ... but a usable one across town
        items[elsewhere].stackCount = 5;
        for (int t = 0; t < 60; t++) TownTick(1.0f);
        expect(townImported[ITEM_FLOUR] == 20);
        items[elsewhere].stackCount = 3;               // two stacks (2 + 3), neither enough for a batch: import
        for (int t = 0; t < 60; t++) TownTick(1.0f);
        expect(townImported[ITEM_FLOUR] == 40);
    }
    it("removing a bakery removes its stoves and counters") {
        SetupTown();
        ClearItems();
        ClearStockpiles();
        ClearWorkshops();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        int ws0 = townLots[lot].ws[0];
        expect(workshops[ws0].active);
        TownRemoveLot(lot);
        expect(!workshops[ws0].active);
        int active = 0;
        for (int i = 0; i < MAX_WORKSHOPS; i++) active += workshops[i].active;
        expect(active == 0);
    }
}

describe(town_waste) {
    it("rotten food in a town lot is thrown out and counted; elsewhere it stays") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        townFlourDelivery = 0;
        townArrivalGH = 24.0f;
        const TownLot* L = &townLots[lot];
        int in = SpawnItem((L->x1 + 3) * CELL_SIZE + 16, (L->y1 + 3) * CELL_SIZE + 16, 1, ITEM_BREAD);
        int out = SpawnItem(35 * CELL_SIZE + 16, 35 * CELL_SIZE + 16, 1, ITEM_BREAD);
        int fresh = SpawnItem((L->x1 + 4) * CELL_SIZE + 16, (L->y1 + 3) * CELL_SIZE + 16, 1, ITEM_BREAD);
        items[in].stackCount = 4;
        items[in].condition = CONDITION_ROTTEN;
        items[out].condition = CONDITION_ROTTEN;
        for (int t = 0; t < 60; t++) TownTick(1.0f);
        expect(!items[in].active);
        expect(items[out].active);
        expect(items[fresh].active);
        expect(townWasted[ITEM_BREAD] == 4);
    }
}

// A "make until N" bill counts what it made that still lies on its output tile: with nobody free to
// carry it off, the dairy's counter made cheese all summer (the shelf stayed empty, 70 on the floor)
describe(town_bill_counts_output) {
    it("an until-N bill stops when N lie on the output tile, unstored") {
        SetupTown();
        ClearItems();
        ClearStockpiles();
        ClearWorkshops();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        Workshop* w = NULL;
        for (int i = 0; i < L->wsCount && !w; i++)
            if (workshops[L->ws[i]].type == WORKSHOP_STOVE && workshops[L->ws[i]].billCount > 0) w = &workshops[L->ws[i]];
        expect(w != NULL);
        if (!w) return;
        w->bills[0].targetCount = 5;
        expect(ShouldBillRun(w, &w->bills[0]));
        int made = SpawnItem(w->outputTileX * CELL_SIZE + 16, w->outputTileY * CELL_SIZE + 16, (float)w->z, ITEM_BREAD);
        items[made].stackCount = 5;
        BuildItemSpatialGrid();   // the game rebuilds it every tick
        expect(!ShouldBillRun(w, &w->bills[0]));
        items[made].stackCount = 4;
        expect(ShouldBillRun(w, &w->bills[0]));
    }
}

describe(town_grain) {
    it("a mill gets querns that grind until N flour is in store, a granary, a flour store, a miller per two querns") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_MILL, 2, 13, 9, 18, 1, NULL);
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        int querns = 0;
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            expect(w->type == WORKSHOP_QUERN);
            expect(w->billCount == 1 && w->bills[0].mode == BILL_DO_UNTIL_X);
            expect(strcmp(quernRecipes[w->bills[0].recipeIdx].name, "Mill Flour") == 0);
            expect(quernRecipes[w->bills[0].recipeIdx].inputCount == 8 && quernRecipes[w->bills[0].recipeIdx].outputCount == 4);
            querns++;
        }
        expect(querns >= 2 && L->beds == (querns + 1) / 2);   // a miller per two querns
        expect(L->storeCount == 2);
        const Stockpile* g = &stockpiles[L->stores[0]];
        expect(g->allowedTypes[ITEM_WHEAT] && !g->allowedTypes[ITEM_FLOUR]);
        const Stockpile* fs = &stockpiles[L->stores[1]];
        expect(fs->allowedTypes[ITEM_FLOUR] && !fs->allowedTypes[ITEM_WHEAT] && fs->priority < 7);
        expect(TownIsWorkplace(L->kind));
    }
    it("a farm marks its field for wheat, a barn row and a seed store with a seed per field cell") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);   // 7x5 = 35 cells
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        int marked = 0;
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++)
                if (HasFarmDesignation(x, y, 1)) {
                    marked++;
                    expect(FARM(x, y, 1).desiredCropType == CROP_WHEAT);
                }
        expect(marked == 25);   // every cell but the road-side row (seed store + barn), the compost pile and its store
        int seeds = 0;
        for (int i = 0; i < itemHighWaterMark; i++)
            if (items[i].active && items[i].type == ITEM_WHEAT_SEEDS) seeds += items[i].stackCount;
        expect(seeds == 25);
        expect(L->storeCount == 3 && stockpiles[L->stores[0]].allowedTypes[ITEM_WHEAT_SEEDS]);
        const Stockpile* barn = &stockpiles[L->stores[1]];
        expect(barn->allowedTypes[ITEM_WHEAT] && barn->width * barn->height == 5);   // the row minus seed store and tap
        expect(CountFurnitureType(FURNITURE_TAP) == 1 && CountFurnitureType(FURNITURE_TOILET) == 0);   // toilets: a Toilets lot
        expect(GRID(L->x1 + 3, L->y1 + 2, 1) == CELL_AIR);   // no building on a farm
        expect(TownIsWorkplace(L->kind));
        expect(L->beds == 2);   // a farmhand per 24 field cells (25 cells)
    }
    it("weeds grow slower on a town farm, normal elsewhere") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        townWeedRate = 0.2f;
        expect(TownWeedFactor(townLots[lot].x1 + 2, townLots[lot].y1 + 2, 1) == 0.2f);
        expect(TownWeedFactor(30, 30, 1) == 1.0f);
    }
    it("removing a farm takes its field back to grass") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        int store = townLots[lot].stores[0], barn = townLots[lot].stores[1];
        TownRemoveLot(lot);
        expect(!stockpiles[barn].active);
        bool clean = true;
        for (int y = 13; y <= 17; y++)
            for (int x = 2; x <= 8; x++)
                if (HasFarmDesignation(x, y, 1) || FARM(x, y, 1).desiredCropType) clean = false;
        expect(clean);
        expect(!stockpiles[store].active);
    }
    it("a granary's floor stores wheat and flour, ranked between barn and mill, no jobs") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_GRANARY, 2, 13, 10, 18, 1, NULL);   // inside 7x3 (yard row + walls), aisle in the middle
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        expect(L->storeCount == 2);
        int cells = 0;
        for (int i = 0; i < L->storeCount; i++) {
            const Stockpile* sp = &stockpiles[L->stores[i]];
            expect(sp->allowedTypes[ITEM_WHEAT] && sp->allowedTypes[ITEM_FLOUR] && !sp->allowedTypes[ITEM_BREAD]);
            expect(sp->priority == 5);
            cells += sp->width * sp->height;
        }
        expect(cells == 6 * 3);   // 7 wide minus the aisle, 3 deep
        expect(L->beds == 0 && !TownIsWorkplace(L->kind));
        expect(TownStoreCapacity() == cells * MAX_STACK_SIZE);
        int sp0 = L->stores[0];
        TownRemoveLot(lot);
        expect(!stockpiles[sp0].active);
    }
    it("a town farm's harvest is noted; harvests elsewhere are not") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        expect(!TownMakesWheat());
        TownNoteHarvest(30, 30, 1);
        expect(!TownMakesWheat());
        TownNoteHarvest(townLots[lot].x1 + 2, townLots[lot].y1 + 2, 1);
        expect(TownMakesWheat());
    }
}

// Units of a type lying on (or stored in) one cell
static int StockAtCell(ItemType type, int x, int y) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && items[i].type == type && (items[i].state == ITEM_ON_GROUND || items[i].state == ITEM_IN_STOCKPILE)
            && (int)(items[i].x / CELL_SIZE) == x && (int)(items[i].y / CELL_SIZE) == y) n += items[i].stackCount;
    return n;
}

static int FieldFertility(const TownLot* L) {
    int n = 0;
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++)
            if (FARM(x, y, L->z).tilled) n += FARM(x, y, L->z).fertility;
    return n;
}

describe(town_compost) {
    it("a farm's field ends in a compost corner: a pile that makes compost in heaps, a compost store") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);   // front row y 13: the corner is x 2-3, y 16-17
        const TownLot* L = &townLots[lot];
        expect(L->wsCount == 1);
        const Workshop* w = &workshops[L->ws[0]];
        expect(w->type == WORKSHOP_COMPOST_PILE && w->workTileX == 2 && w->workTileY == 16 && w->outputTileX == 3);
        expect(w->billCount == 1 && w->bills[0].mode == BILL_DO_FOREVER);
        const Recipe* r = &compostPileRecipes[w->bills[0].recipeIdx];
        expect(strcmp(r->name, "Compost Heap") == 0 && r->inputCount == 9 && r->outputType == ITEM_COMPOST && r->outputCount == 3);
        expect(L->storeCount == 3);
        const Stockpile* compost = &stockpiles[L->stores[2]];
        expect(compost->x == 3 && compost->y == 17 && compost->allowedTypes[ITEM_COMPOST] && !compost->allowedTypes[ITEM_STRAW]);
        expect(!HasFarmDesignation(2, 16, 1) && !HasFarmDesignation(3, 16, 1) && !HasFarmDesignation(3, 17, 1));
        expect(HasFarmDesignation(2, 17, 1));   // under the work tile: field
        int ws = L->ws[0];
        TownRemoveLot(lot);
        expect(!workshops[ws].active);
    }
    it("the compost corner is at the back of the field on every side of the road") {
        SetupTown();
        TownAddRoad(0, 0, 2, 39, 1, NULL);     // a road along the west edge: the farm's front is W
        int lot = TownAddLot(LOT_FARM, 3, 5, 9, 11, 1, NULL);
        expect(lot >= 0 && townLots[lot].front == SIDE_W);
        const Workshop* w = &workshops[townLots[lot].ws[0]];
        expect(w->x == 8 && w->y == 5);        // the back two columns (x 8-9), the seed store's end (y 5)
        expect(!HasFarmDesignation(9, 6, 1) && HasFarmDesignation(8, 6, 1) && HasFarmDesignation(7, 5, 1));
    }
    it("a wheat harvest on a town farm leaves straw, up to two heaps' worth lying in the farm") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        townStraw = 2;
        int fx = 5, fy = 15;   // a field cell
        TownNoteHarvest(fx, fy, 1);
        expect(StockAtCell(ITEM_STRAW, fx, fy) == 2);
        for (int i = 0; i < 40; i++) TownNoteHarvest(fx, fy, 1);
        expect(TownLotStock(lot, ITEM_STRAW) == 2 * 9);   // the rest is left on the stubble
        TownNoteHarvest(30, 30, 1);                      // not a town farm
        expect(StockAtCell(ITEM_STRAW, 30, 30) == 0);
        townStraw = 0;
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        TownNoteHarvest(fx, fy, 1);
        expect(StockAtCell(ITEM_STRAW, fx, fy) == 0);
        townStraw = 2;
    }
    it("town farm cells take compost while a whole load soaks in; elsewhere below the farming threshold") {
        SetupTown();
        expect(TownFertilizeBelow(5, 15, 1) == FERTILITY_LOW);   // no town
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        expect(TownFertilizeBelow(5, 15, 1) == 255 - FERTILIZE_AMOUNT + 1);
        expect(TownFertilizeBelow(30, 30, 1) == FERTILITY_LOW);
    }
    it("a pasture has a muck corner: a dung heap (cows drop manure up to its room and 4 lying) and a manure-only compost pile") {
        SetupTown();
        expect(TownDungRoom(5, 15, 1) == -1);   // no town: animals.c's own rule
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_PASTURE, 2, 13, 12, 21, 1, NULL);
        expect(lot >= 0);
        int heapRoom = 0;
        for (int i = 0; i < townLots[lot].storeCount; i++) {
            const Stockpile* s = &stockpiles[townLots[lot].stores[i]];
            if (s->allowedTypes[ITEM_MANURE]) {
                expect(!s->allowedTypes[ITEM_STRAW]);
                heapRoom += s->width * s->height * s->maxStackSize;
            }
        }
        expect(heapRoom > 0);
        expect(TownDungRoom(6, 17, 1) == heapRoom + 4);
        int m = SpawnItem(6 * CELL_SIZE + 16, 17 * CELL_SIZE + 16, 1, ITEM_MANURE);
        items[m].stackCount = 3;
        expect(TownDungRoom(6, 17, 1) == heapRoom + 1);
        expect(TownDungRoom(30, 30, 1) == -1);   // outside the pasture
        // the muck heap beside it composts manure only; the pasture's manure is for it alone
        int muck = -1;
        for (int i = 0; i < townLots[lot].wsCount; i++)
            if (workshops[townLots[lot].ws[i]].type == WORKSHOP_COMPOST_PILE) muck = townLots[lot].ws[i];
        expect(muck >= 0);
        const Recipe* r = &compostPileRecipes[workshops[muck].bills[0].recipeIdx];
        expect(r->inputType == ITEM_MANURE && r->inputItemMatch == ITEM_MATCH_EXACT);
        expect(TownWorkshopMayTake(workshops[muck].workTileX, workshops[muck].workTileY, 1, m));
        expect(!TownWorkshopMayTake(30, 30, 1, m));
    }
    it("the herd is company at work: a tame animal within a few cells, while working") {
        SetupTown();
        ClearAnimals();
        int cow = SpawnLivestockAt(SPECIES_COW, 5, 15, 1, true);
        expect(cow >= 0);
        Mover* m = &movers[0];
        InitMover(m, 7 * CELL_SIZE + 16, 15 * CELL_SIZE + 16, 1.0f, (Point){7, 15, 1}, 200.0f);
        moverCount = 1;
        expect(SocialHerdCompany(0) == -1);   // not at work
        m->currentJobId = 0;                  // filling the trough, say
        expect(SocialHerdCompany(0) == cow);
        m->x = 12 * CELL_SIZE + 16;           // too far from it
        expect(SocialHerdCompany(0) == -1);
        m->x = 7 * CELL_SIZE + 16;
        animalLife[cow].tame = 0;             // a wild one isn't
        expect(SocialHerdCompany(0) == -1);
        m->currentJobId = -1;
        ClearAnimals();
    }
    it("compost restores a worn-out town field: straw goes on the pile, the heap rots, the compost is spread") {
        SetupTown();
        moverPathAlgorithm = PATH_ALGO_ASTAR;
        ClearJobs();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_FARM, 2, 13, 8, 17, 1, NULL);
        const TownLot* L = &townLots[lot];
        for (int y = L->y1; y <= L->y2; y++)   // a field worn out by many harvests, nothing sown
            for (int x = L->x1; x <= L->x2; x++) {
                if (!HasFarmDesignation(x, y, 1)) continue;
                CancelDesignation(x, y, 1);
                FarmCell* fc = GetFarmCell(x, y, 1);
                fc->tilled = 1;
                fc->fertility = 20;
                fc->desiredCropType = CROP_NONE;
                farmActiveCells++;
            }
        int s = SpawnItem(6 * CELL_SIZE + 16, 15 * CELL_SIZE + 16, 1, ITEM_STRAW);   // left by a harvest
        items[s].stackCount = 9;
        townComposted = 0;
        Mover* m = &movers[0];
        InitMover(m, 20 * CELL_SIZE + 16, 15 * CELL_SIZE + 16, 1.0f, (Point){20, 15, 1}, 200.0f);
        m->capabilities.canHaul = true;
        m->capabilities.canPlant = true;
        moverCount = 1;
        int before = FieldFertility(L);
        for (int i = 0; i < 60000 && townComposted < 3; i++) {
            Tick();
            RebuildIdleMoverList();
            BuildItemSpatialGrid();
            BuildMoverSpatialGrid();
            AssignJobs();
            JobsTick();
        }
        expect(townComposted == 3);   // a heap of 9 straw = 3 loads
        expect(FieldFertility(L) == before + 3 * FERTILIZE_AMOUNT);
        expect(TownLotStock(lot, ITEM_STRAW) == 0 && TownTotalStock(ITEM_COMPOST) == 0);
        expect(workshops[L->ws[0]].bills[0].completedCount == 1);
    }
}

// A street, one 1-bed home and a bakery; time of day set by the caller
static int SetupHomeAndBakery(int* bakery) {
    int home = SetupStreetWithHome();
    *bakery = TownAddLot(LOT_WORK, 20, 13, 30, 18, 1, NULL);
    BuildEntrances();
    BuildGraph();
    townArrivalGH = 0.05f;
    for (int t = 0; t < 600; t++) TownTick(1.0f);   // the newcomer arrives, gets home and job
    return home;
}

describe(town_jobs) {
    it("a resident takes a job at the bakery, as many jobs as stoves") {
        int bakery;
        SetupHomeAndBakery(&bakery);
        expect(bakery >= 0);
        expect(TownJobOf(0) == bakery);
        expect(TownWorkers(bakery) == 1);
        expect(TownFreeJobs() == townLots[bakery].beds - 1);
        expect(TownUnemployed() == 0);
    }
    it("the bakery's stoves are for its workers while it is open; other workshops for anyone") {
        int bakery;
        SetupHomeAndBakery(&bakery);
        int stove = -1;
        for (int i = 0; i < townLots[bakery].wsCount; i++)
            if (workshops[townLots[bakery].ws[i]].type == WORKSHOP_STOVE) stove = townLots[bakery].ws[i];
        expect(stove >= 0);
        townOpenHour = 7; townCloseHour = 17;
        timeOfDay = 12.0f;
        expect(TownMayCraftAt(stove, 0));
        expect(!TownMayCraftAt(stove, 5));          // not a worker there
        timeOfDay = 20.0f;
        expect(!TownMayCraftAt(stove, 0));          // closed
        townOpenHour = 22; townCloseHour = 6;       // open through midnight
        timeOfDay = 23.0f;
        expect(TownMayCraftAt(stove, 0));
        timeOfDay = 12.0f;
        expect(!TownMayCraftAt(stove, 0));
        townOpenHour = 0; townCloseHour = 24;       // the default: round the clock
        timeOfDay = 3.0f;
        expect(TownMayCraftAt(stove, 0));
        int other = CreateWorkshop(35, 35, 1, WORKSHOP_STOVE);
        expect(other >= 0 && TownMayCraftAt(other, 5));
    }
    it("the bakery bakes loaves in batches") {
        int bakery;
        SetupHomeAndBakery(&bakery);
        const Workshop* w = &workshops[townLots[bakery].ws[0]];
        const Recipe* r = &stoveRecipes[w->bills[0].recipeIdx];
        expect(strcmp(r->name, "Bake Loaves") == 0);
        expect(r->outputType == ITEM_BREAD && r->outputCount == 4 && r->inputCount == 4);
    }
    it("a newcomer brings groceries for the pantry") {
        townGroceries = 2;
        int bakery;
        int home = SetupHomeAndBakery(&bakery);
        const Furniture* f = &furniture[townLots[home].fridge];
        int bread = 0;
        for (int i = 0; i < itemHighWaterMark; i++)
            if (items[i].active && items[i].type == ITEM_BREAD && (int)(items[i].x / CELL_SIZE) == f->x
                && (int)(items[i].y / CELL_SIZE) == f->y) bread += items[i].stackCount;
        expect(bread == 2);
    }
    it("closing the bakery puts its workers out of work") {
        int bakery;
        SetupHomeAndBakery(&bakery);
        TownRemoveLot(bakery);
        expect(TownJobOf(0) == -1);
        expect(TownUnemployed() == 1);
    }
}

static bool DescHas(const DescLines* d, const char* text) {
    for (int i = 0; i < d->count; i++) if (strstr(d->lines[i].text, text)) return true;
    return false;
}

describe(town_inspector) {
    it("a click inside a lot selects the lot, even on its stove or store") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        const Workshop* w = &workshops[townLots[lot].ws[0]];
        Selection sel = PickSelectionAt(w->x * CELL_SIZE + 16, w->y * CELL_SIZE + 16, 1);
        expect(sel.kind == SEL_LOT && sel.idx == lot);
        sel = PickSelectionAt(30 * CELL_SIZE + 16, 30 * CELL_SIZE + 16, 1);   // open ground
        expect(sel.kind == SEL_NONE);
    }
    it("describes a home: beds, who lives there, the pantry") {
        int lot = SetupStreetWithHome();
        townArrivalGH = 0.05f;
        for (int t = 0; t < 600; t++) TownTick(1.0f);
        DescLines d;
        DescribeLot(lot, &d);
        expect(DescHas(&d, "Home #"));
        expect(DescHas(&d, "Beds: 1 (0 free)"));
        expect(DescHas(&d, "Pantry:"));
        expect(d.count >= 5);   // title, size, beds, one resident, pantry
    }
    it("describes a bakery, a mill, a farm and a granary") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int bakery = TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL);
        int mill = TownAddLot(LOT_MILL, 14, 13, 20, 18, 1, NULL);
        int farm = TownAddLot(LOT_FARM, 22, 13, 28, 17, 1, NULL);
        int granary = TownAddLot(LOT_GRANARY, 2, 0, 10, 9, 1, NULL);
        DescLines d;
        DescribeLot(bakery, &d);
        expect(DescHas(&d, "Bakery #") && DescHas(&d, "Jobs: 0 of") && DescHas(&d, "Flour in store"));
        DescribeLot(mill, &d);
        expect(DescHas(&d, "Mill #") && DescHas(&d, "Wheat in the granary"));
        DescribeLot(farm, &d);
        expect(DescHas(&d, "Farm #") && DescHas(&d, "Field: 25 cells") && DescHas(&d, "Seed: 25"));
        expect(DescHas(&d, "Compost pile: 0 straw, 0 manure, 0 compost"));
        DescribeLot(granary, &d);
        expect(DescHas(&d, "Granary #") && DescHas(&d, "Holds 0 wheat, 0 flour"));
        char line[256];
        DescribeTownOverview(line, sizeof(line));
        expect(strstr(line, "people") != NULL && strstr(line, "imported") != NULL);
    }
}

describe(town_amenities) {
    it("workplaces have no toilet; a Toilets lot is a row of toilets and taps, no jobs") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        expect(TownAddLot(LOT_WORK, 2, 13, 12, 18, 1, NULL) >= 0);
        expect(TownAddLot(LOT_MILL, 14, 13, 20, 18, 1, NULL) >= 0);
        expect(TownAddLot(LOT_FARM, 22, 13, 28, 17, 1, NULL) >= 0);
        expect(CountFurnitureType(FURNITURE_TOILET) == 0);
        int lot = TownAddLot(LOT_TOILETS, 2, 0, 10, 9, 1, NULL);
        expect(lot >= 0 && townLots[lot].beds == 0);
        expect(CountFurnitureType(FURNITURE_TOILET) >= 4);
        expect(CountFurnitureType(FURNITURE_TAP) >= 4);   // 2 at the toilets + bakery + mill + farm
        DescLines d;
        DescribeLot(lot, &d);
        expect(DescHas(&d, "Toilets #") && DescHas(&d, "in use"));
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);   // the farm's designations outlive SetupTown
    }
    it("a supermarket takes all the bread: pantries stop storing it while one stands") {
        int home = SetupStreetWithHome();
        int pantry = townLots[home].stockpile;
        expect(stockpiles[pantry].allowedTypes[ITEM_BREAD]);
        int market = TownAddLot(LOT_MARKET, 20, 13, 26, 19, 1, NULL);
        expect(market >= 0 && townLots[market].storeCount == 3);   // bread either side, the drink shelf at the back
        const Stockpile* sp = &stockpiles[townLots[market].stores[0]];
        expect(sp->allowedTypes[ITEM_BREAD] && !sp->allowedTypes[ITEM_FLOUR] && sp->priority == 7);
        expect(CAPABILITY(sp->x, sp->y, sp->z) & CAP_COLD_STORAGE);   // chilled shelves
        expect(townLots[market].fridge < 0 && townLots[market].stockpile < 0);   // not a pantry
        for (int t = 0; t < 20; t++) TownTick(GameHoursToGameSeconds(0.1f));
        expect(!stockpiles[pantry].allowedTypes[ITEM_BREAD]);
        DescLines d;
        DescribeLot(market, &d);
        expect(DescHas(&d, "Supermarket #") && DescHas(&d, "Bread on the shelves"));
        TownRemoveLot(market);
        for (int t = 0; t < 20; t++) TownTick(GameHoursToGameSeconds(0.1f));
        expect(stockpiles[pantry].allowedTypes[ITEM_BREAD]);
    }
}

static int CountTanneryWorkshops(const TownLot* L, WorkshopType type) {
    int n = 0;
    for (int i = 0; i < L->wsCount; i++) n += workshops[L->ws[i]].active && workshops[L->ws[i]].type == type;
    return n;
}

describe(town_shoes) {
    it("a tannery gets two tanning racks and a cobbler's bench, a hide store, a shoe shelf and a worker") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_TANNERY, 2, 13, 9, 19, 1, NULL);
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        expect(CountTanneryWorkshops(L, WORKSHOP_TANNING_RACK) == 2);
        expect(CountTanneryWorkshops(L, WORKSHOP_TAILOR) == 1);
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            expect(w->billCount == 1);
            const char* name = w->type == WORKSHOP_TAILOR ? tailorRecipes[w->bills[0].recipeIdx].name
                                                          : tanningRackRecipes[w->bills[0].recipeIdx].name;
            expect(strcmp(name, w->type == WORKSHOP_TAILOR ? "Make Shoes" : "Tan Hide Slowly") == 0);
        }
        bool hides = false, shelf = false;
        for (int i = 0; i < L->storeCount; i++) {
            const Stockpile* sp = &stockpiles[L->stores[i]];
            hides |= sp->allowedTypes[ITEM_HIDE] && sp->allowedTypes[ITEM_LEATHER];
            shelf |= sp->allowedTypes[ITEM_SHOES];
        }
        expect(hides && shelf);
        expect(L->beds == 1 && TownIsWorkplace(L->kind));
    }
    it("its racks and bench fit along a wall that runs north-south too") {
        SetupTown();
        TownAddRoad(10, 0, 12, 39, 1, NULL);
        int lot = TownAddLot(LOT_TANNERY, 13, 2, 19, 9, 1, NULL);
        expect(lot >= 0);
        expect(CountTanneryWorkshops(&townLots[lot], WORKSHOP_TANNING_RACK) == 2);
        expect(CountTanneryWorkshops(&townLots[lot], WORKSHOP_TAILOR) == 1);
    }
    it("shoes wear by walking in a town; worn through is barefoot; a pair put on is new") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        expect(TownAddLot(LOT_TANNERY, 2, 13, 9, 19, 1, NULL) >= 0);
        Mover* m = &movers[0];
        InitMover(m, 5 * CELL_SIZE + 16, 11 * CELL_SIZE + 16, 1.0f, (Point){5, 11, 1}, 200.0f);
        moverCount = 1;
        moverShoes[0] = 0.5f;
        unsigned long tick0 = currentTick;
        currentTick = 0;
        ShoesTick(0.01f);                    // where it is
        m->x += 10 * CELL_SIZE;              // ten cells along the road
        ShoesTick(0.01f);
        expect(fabsf(moverShoes[0] - (0.5f - 10.0f / shoeLifeCells)) < 1e-4f);
        moverShoes[0] = 0.0f;
        ShoesTick(0.01f);
        expect(HasMoodlet(m, MOODLET_BAREFOOT));
        ShoesPutOn(0, -1);
        expect(moverShoes[0] == 1.0f && HasMoodlet(m, MOODLET_NEW_SHOES));
        currentTick = tick0;
    }
}

static int TownLotWorkshopOf(const TownLot* L, WorkshopType type, ItemType output) {
    for (int i = 0; i < L->wsCount; i++) {
        const Workshop* w = &workshops[L->ws[i]];
        if (!w->active || w->type != type || w->billCount == 0) continue;
        int n;
        const Recipe* rs = GetRecipesForWorkshop(w->type, &n);
        if (rs[w->bills[0].recipeIdx].outputType == output) return L->ws[i];
    }
    return -1;
}

static int StoreAllowing(const TownLot* L, ItemType type) {
    for (int i = 0; i < L->storeCount; i++)
        if (stockpiles[L->stores[i]].active && stockpiles[L->stores[i]].allowedTypes[type]) return L->stores[i];
    return -1;
}

static int CountItems(ItemType type) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == type) n += items[i].stackCount;
    return n;
}

static void DropOn(int x, int y, ItemType type, int count) {
    int it = SpawnItem(x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, type);
    items[it].stackCount = count;
}

describe(town_brewery) {
    it("a brewery gets a beer vat and a cola vat by a tap, an empties rack with the starter crate, a drinks store and a worker") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_BREWERY, 2, 13, 10, 19, 1, NULL);
        expect(lot >= 0);
        const TownLot* L = &townLots[lot];
        int beer = TownLotWorkshopOf(L, WORKSHOP_BREWING_VAT, ITEM_BEER), cola = TownLotWorkshopOf(L, WORKSHOP_BREWING_VAT, ITEM_COLA);
        expect(beer >= 0 && cola >= 0);
        expect(workshops[beer].bills[0].mode == BILL_DO_UNTIL_X && workshops[beer].bills[0].targetCount == townBeerTarget);
        expect(workshops[cola].bills[0].targetCount == townColaTarget);
        expect(HasNearbyCapability(workshops[beer].x, workshops[beer].y, 1, CAP_WATER_SOURCE, 3));
        expect(HasNearbyCapability(workshops[cola].x, workshops[cola].y, 1, CAP_WATER_SOURCE, 3));
        int rack = StoreAllowing(L, ITEM_EMPTY_BOTTLE), drinks = StoreAllowing(L, ITEM_BEER);
        expect(rack >= 0 && drinks >= 0 && rack != drinks && stockpiles[drinks].allowedTypes[ITEM_COLA]);
        expect(stockpiles[rack].priority > stockpiles[drinks].priority);
        expect(TownLotStock(lot, ITEM_EMPTY_BOTTLE) == townBottleCrate);
        expect(L->beds == 1 && TownIsWorkplace(L->kind));
    }
    it("a beet farm sows sugar beet: a beet seed store with a seed a cell, a beet barn, the field wants sugar beet") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_BEET_FARM, 22, 13, 28, 17, 1, NULL);   // 7x5, as the wheat farm's test
        expect(lot >= 0 && TownFarmCrop(lot) == CROP_SUGAR_BEET && TownIsFarm(townLots[lot].kind));
        const TownLot* L = &townLots[lot];
        expect(StoreAllowing(L, ITEM_BEET_SEEDS) >= 0 && StoreAllowing(L, ITEM_SUGAR_BEET) >= 0 && StoreAllowing(L, ITEM_WHEAT) < 0);
        int wants = 0;
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++) wants += FARM(x, y, 1).desiredCropType == CROP_SUGAR_BEET;
        expect(wants == 25 && TownLotStock(lot, ITEM_BEET_SEEDS) == 25);
        expect(L->beds == 2);   // a farmhand per 24 cells (a wheat farm this size: 2 per 16)
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
        int small = TownAddLot(LOT_BEET_FARM, 22, 13, 27, 17, 1, NULL);   // 6x5: 22 cells, one hand
        expect(small >= 0 && townLots[small].beds == 1);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);   // the field's designations outlive SetupTown
    }
    it("sugar beet: its seed, grows spring to autumn, not in winter") {
        expect(SeedTypeForCrop(CROP_SUGAR_BEET) == ITEM_BEET_SEEDS && CropTypeForSeed(ITEM_BEET_SEEDS) == CROP_SUGAR_BEET);
        expect(CropSeasonModifier(CROP_SUGAR_BEET, 1) > CropSeasonModifier(CROP_SUGAR_BEET, 0));
        expect(CropSeasonModifier(CROP_SUGAR_BEET, 2) > 0.0f && CropSeasonModifier(CROP_SUGAR_BEET, 3) == 0.0f);
    }
    it("diners and supermarkets get chilled drink shelves") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int diner = TownAddLot(LOT_DINER, 2, 13, 10, 20, 1, NULL), market = TownAddLot(LOT_MARKET, 12, 13, 18, 19, 1, NULL);
        expect(diner >= 0 && market >= 0);
        int db = StoreAllowing(&townLots[diner], ITEM_BEER), dc = StoreAllowing(&townLots[diner], ITEM_COLA);
        int mb = StoreAllowing(&townLots[market], ITEM_BEER);
        expect(db >= 0 && dc >= 0 && db != dc && mb >= 0 && stockpiles[mb].allowedTypes[ITEM_COLA]);
        expect(!stockpiles[mb].allowedTypes[ITEM_BREAD]);
        expect(stockpiles[db].priority > stockpiles[mb].priority);   // the diner is stocked first (with a keg tap too, until the town has kegs)
        const Stockpile* sp = &stockpiles[dc];
        expect(CAPABILITY(sp->x, sp->y, 1) & CAP_COLD_STORAGE);
    }
    it("a vat brews only with every input on it: six bottles and wheat make six beer, the bottles used up") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        townBottleCrate = 0;
        int lot = TownAddLot(LOT_BREWERY, 2, 13, 10, 19, 1, NULL);
        townBottleCrate = 32;
        int v = TownLotWorkshopOf(&townLots[lot], WORKSHOP_BREWING_VAT, ITEM_BEER);
        Workshop* w = &workshops[v];
        const Recipe* r = &brewingVatRecipes[w->bills[0].recipeIdx];
        DropOn(w->workTileX, w->workTileY, ITEM_EMPTY_BOTTLE, 6);
        expect(!WorkshopHasPassiveInputs(w, r));   // no wheat yet
        w->passiveReady = true;
        PassiveWorkshopsTick(GameHoursToGameSeconds(13.0f));
        expect(w->bills[0].completedCount == 0 && CountItems(ITEM_BEER) == 0);
        DropOn(w->workTileX, w->workTileY, ITEM_WHEAT, 3);
        expect(WorkshopHasPassiveInputs(w, r));
        w->passiveReady = true;
        PassiveWorkshopsTick(GameHoursToGameSeconds(13.0f));
        expect(w->bills[0].completedCount == 1);
        expect(CountItems(ITEM_BEER) == 6 && CountItems(ITEM_EMPTY_BOTTLE) == 0 && CountItems(ITEM_WHEAT) == 0);
    }
    it("a bottle is a treat: cola while it's light, beer after dark, one a person a while, near by for the thirsty") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        TownAddLot(LOT_MARKET, 12, 13, 18, 19, 1, NULL);
        BottlesResetAll();
        Mover* m = &movers[0];
        InitMover(m, 15.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){15, 11, 1}, 200.0f);
        moverCount = 1;
        DropOn(15, 15, ITEM_COLA, 2);
        DropOn(15, 16, ITEM_BEER, 2);
        DropOn(38, 11, ITEM_COLA, 1);
        int cola = -1, beer = -1, far = -1;
        for (int i = 0; i < itemHighWaterMark; i++) {
            if (!items[i].active) continue;
            if (items[i].type == ITEM_BEER) beer = i;
            else if (items[i].type == ITEM_COLA) { if ((int)(items[i].x / CELL_SIZE) == 38) far = i; else cola = i; }
        }
        float tod = timeOfDay;
        timeOfDay = 12.0f;
        expect(BottleDrinkOk(0, cola, true) && !BottleDrinkOk(0, beer, true));
        expect(!BottleDrinkOk(0, far, true) && BottleDrinkOk(0, far, false));   // 23 cells: not for a drink
        timeOfDay = 23.0f;
        expect(!BottleDrinkOk(0, cola, true) && BottleDrinkOk(0, beer, true));
        BottleDrunk(0, ITEM_BEER);
        expect(!BottleDrinkOk(0, beer, true));   // had one just now
        timeOfDay = tod;
    }
    it("a cola drunk at the supermarket: thirst, a lift, counted there, the empty bottle set down (no bin)") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int market = TownAddLot(LOT_MARKET, 12, 13, 18, 19, 1, NULL);
        BottlesResetAll();
        InitBalance();
        Mover* m = &movers[0];
        InitMover(m, 15.5f * CELL_SIZE, 15.5f * CELL_SIZE, 1.0f, (Point){15, 15, 1}, 200.0f);
        moverCount = 1;
        m->thirst = 0.3f;
        m->energy = 0.5f;
        DropOn(15, 15, ITEM_COLA, 1);
        int cola = -1;
        for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == ITEM_COLA) cola = i;
        MoverDrinkItem(m, 0, cola);
        expect(m->thirst > 0.6f && HasMoodlet(m, MOODLET_COLA));
        expect(!energyEnabled || m->energy > 0.5f);
        expect(bottlesDrunk[1][BOTTLE_AT_MARKET] == 1 && bottlesDropped == 1);
        expect(CountItems(ITEM_COLA) == 0 && CountItems(ITEM_EMPTY_BOTTLE) == 1);
        expect(TownBottlesOut() == 1 && TownBottlesReturned() == 0);
        (void)market;
    }
    it("a thirsty person by a supermarket's drink shelf takes a bottle there instead of the tap") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int market = TownAddLot(LOT_MARKET, 12, 13, 18, 19, 1, NULL);
        BottlesResetAll();
        InitBalance();
        thirstEnabled = true; hungerEnabled = energyEnabled = bladderEnabled = bodyTempEnabled = false;
        int shelf = StoreAllowing(&townLots[market], ITEM_COLA);
        const Stockpile* sp = &stockpiles[shelf];
        int it = SpawnItem(sp->x * CELL_SIZE + CELL_SIZE * 0.5f, sp->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, ITEM_COLA);
        items[it].stackCount = 3;
        PlaceItemInStockpile(shelf, sp->x, sp->y, it);
        Mover* m = &movers[0];
        InitMover(m, sp->x * CELL_SIZE + CELL_SIZE * 0.5f, sp->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, (Point){sp->x, sp->y, 1}, 200.0f);
        moverCount = 1;
        m->thirst = 0.2f;
        float tod = timeOfDay;
        timeOfDay = 12.0f;
        gameDeltaTime = TICK_DT;
        for (int t = 0; t < 20000 && bottlesDrunk[1][BOTTLE_AT_MARKET] == 0; t++) { NeedsTick(); ProcessFreetimeNeeds(); }
        expect(bottlesDrunk[1][BOTTLE_AT_MARKET] == 1);
        expect(TownLotStock(market, ITEM_COLA) == 2);
        timeOfDay = tod;
        thirstEnabled = false;
    }
    it("drinks leave an empty bottle, never a can; a brewery's bottles are not for the taking") {
        expect(ItemLeavesBehind(ITEM_BEER) == ITEM_EMPTY_BOTTLE && ItemLeavesBehind(ITEM_COLA) == ITEM_EMPTY_BOTTLE);
        expect(ItemLeavesBehind(ITEM_SODA) == ITEM_EMPTY_CAN);
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_BREWERY, 2, 13, 10, 19, 1, NULL);
        int drinks = StoreAllowing(&townLots[lot], ITEM_BEER);
        const Stockpile* sp = &stockpiles[drinks];
        DropOn(sp->x, sp->y, ITEM_BEER, 1);
        int beer = -1;
        for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == ITEM_BEER) beer = i;
        expect(!TownMayEat(beer, ITEM_BEER));
    }
    it("a brewery and a beet farm survive a save and load (v143)") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int brew = TownAddLot(LOT_BREWERY, 2, 13, 10, 19, 1, NULL);
        int farm = TownAddLot(LOT_BEET_FARM, 12, 13, 18, 17, 1, NULL);
        expect(brew >= 0 && farm >= 0);
        int storesBefore = townLots[brew].storeCount;
        expect(SaveWorld("/tmp/test_town_brewery.bin"));
        ClearItems(); ClearStockpiles(); ClearWorkshops(); ClearTown();
        expect(LoadWorld("/tmp/test_town_brewery.bin"));
        expect(townLots[brew].active && townLots[brew].kind == LOT_BREWERY && townLots[farm].kind == LOT_BEET_FARM);
        expect(townLots[brew].storeCount == storesBefore);
        expect(TownLotWorkshopOf(&townLots[brew], WORKSHOP_BREWING_VAT, ITEM_BEER) >= 0);
        expect(TownLotWorkshopOf(&townLots[brew], WORKSHOP_BREWING_VAT, ITEM_COLA) >= 0);
        int rack = StoreAllowing(&townLots[brew], ITEM_EMPTY_BOTTLE);
        expect(rack >= 0 && !stockpiles[rack].allowedTypes[ITEM_COLA]);
        expect(TownLotStock(brew, ITEM_EMPTY_BOTTLE) == townBottleCrate);
        expect(StoreAllowing(&townLots[farm], ITEM_SUGAR_BEET) >= 0 && TownFarmCrop(farm) == CROP_SUGAR_BEET);
        expect(TownLotStock(farm, ITEM_BEET_SEEDS) > 0);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
}

static int CountMineDesignationsIn(const TownLot* L) {
    int n = 0;
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) n += HasMineDesignation(x, y, L->z);
    return n;
}

static int CountSeam(const TownLot* L, MaterialType mat) {
    int n = 0;
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++)
            n += GRID(x, y, L->z) == CELL_WALL && GetWallMaterial(x, y, L->z) == mat && IsWallNatural(x, y, L->z);
    return n;
}

static int KilnOf(const TownLot* L) {
    for (int i = 0; i < L->wsCount; i++)
        if (workshops[L->ws[i]].active && workshops[L->ws[i]].type == WORKSHOP_KILN) return L->ws[i];
    return -1;
}

static const Recipe* KilnRecipe(const char* name) {
    for (int r = 0; r < kilnRecipeCount; r++) if (strcmp(kilnRecipes[r].name, name) == 0) return &kilnRecipes[r];
    return NULL;
}

static void TownHousekeep(void) { TownTick(GameHoursToGameSeconds(0.2f)); }

describe(town_glass_kiln) {
    it("a peat pit is an open lot: a natural peat seam along the back, peat ground, a peat store in front, a digger") {
        SetupTown();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_PEAT_PIT, 2, 13, 7, 17, 1, NULL);   // 6x5, the road on its north side
        expect(lot >= 0 && TownIsPit(townLots[lot].kind) && TownIsWorkplace(townLots[lot].kind));
        const TownLot* L = &townLots[lot];
        expect(L->beds == 1);
        for (int x = 2; x <= 7; x++) {
            expect(GRID(x, 17, 1) == CELL_WALL && GetWallMaterial(x, 17, 1) == MAT_PEAT && IsWallNatural(x, 17, 1));
            expect(GetWallMaterial(x, 15, 0) == MAT_PEAT);   // the pit's floor
            expect(GRID(x, 14, 1) == CELL_AIR);              // no building
        }
        expect(CountSeam(L, MAT_PEAT) == 6);
        int store = StoreAllowing(L, ITEM_PEAT);
        expect(store >= 0 && stockpiles[store].y == 13 && stockpiles[store].width == 6 && !stockpiles[store].allowedTypes[ITEM_SAND]);
        expect(stockpiles[store].priority == 3);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
        expect(GRID(2, 17, 1) == CELL_AIR && GetWallMaterial(2, 15, 0) == MAT_DIRT);   // gone again
    }
    it("a sand pit on sand ground keeps its sand; its seam is sand") {
        SetupTown();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        for (int y = 13; y <= 17; y++) for (int x = 2; x <= 7; x++) SetWallMaterial(x, y, 0, MAT_SAND);
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_SAND_PIT, 2, 13, 7, 17, 1, NULL);
        expect(lot >= 0 && CountSeam(&townLots[lot], MAT_SAND) == 6 && CountSeam(&townLots[lot], MAT_PEAT) == 0);
        expect(GetWallMaterial(4, 15, 0) == MAT_SAND && StoreAllowing(&townLots[lot], ITEM_SAND) >= 0);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a pit marks as much seam to dig as it is short, mined cells give its soil, and the seam grows back once clear") {
        SetupTown();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_SAND_PIT, 2, 13, 7, 17, 1, NULL);
        const TownLot* L = &townLots[lot];
        int keep = townPitStock;
        townPitStock = 4;
        TownHousekeep();
        expect(CountMineDesignationsIn(L) == 4 && !L->slack);
        int x = -1;
        for (int cx = 2; cx <= 7 && x < 0; cx++) if (HasMineDesignation(cx, 17, 1)) x = cx;
        CompleteMineDesignation(x, 17, 1);
        TownNoteDug(x, 17, 1);
        expect(GRID(x, 17, 1) == CELL_AIR && CountItems(ITEM_SAND) == 1 && townSandDug == 1);
        TownHousekeep();
        expect(GRID(x, 17, 1) == CELL_AIR);   // the sand still lies there
        expect(CountMineDesignationsIn(L) == 3);   // 4 short of 4, less the dug one lying in the pit
        for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == ITEM_SAND) DeleteItem(i);
        TownHousekeep();
        expect(GRID(x, 17, 1) == CELL_WALL && GetWallMaterial(x, 17, 1) == MAT_SAND && IsWallNatural(x, 17, 1));
        expect(CountMineDesignationsIn(L) == 4);
        DropOn(3, 13, ITEM_SAND, 4);   // the store holds enough: no more digging, the digger is free
        TownHousekeep();
        expect(CountMineDesignationsIn(L) == 0 && L->slack);
        townPitStock = keep;
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
        expect(CountMineDesignationsIn(L) == 0);
    }
    it("a pit's digger works only the pit on shift, anywhere once the pit has enough") {
        SetupTown();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        TownAddLot(LOT_HOME, 20, 13, 26, 18, 1, NULL);
        int lot = TownAddLot(LOT_PEAT_PIT, 2, 13, 7, 17, 1, NULL);
        InitMover(&movers[0], 22.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){22, 11, 1}, 200.0f);
        moverCount = 1;
        TownHousekeep();
        expect(TownJobOf(0) == lot);
        expect(TownJobAllowed(0, 4, 16, 1) && !TownJobAllowed(0, 30, 11, 1));
        DropOn(3, 13, ITEM_PEAT, townPitStock);
        TownHousekeep();
        expect(townLots[lot].slack && TownJobAllowed(0, 30, 11, 1));
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a glass kiln gets a 3x3 kiln off the aisle with a way in, its bills (burn peat, blow bottles, make glass), fuel, sand and glass stores, a worker") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int lot = TownAddLot(LOT_GLASS_KILN, 2, 13, 10, 19, 1, NULL);   // 9x7
        expect(lot >= 0 && TownIsWorkplace(townLots[lot].kind));
        const TownLot* L = &townLots[lot];
        int k = KilnOf(L);
        expect(k >= 0 && workshops[k].width == 3 && workshops[k].height == 3);
        expect(workshops[k].x + 2 < L->doorX || workshops[k].x > L->doorX);   // not across the door's aisle
        const Workshop* w = &workshops[k];
        expect(w->billCount == 3);
        expect(strcmp(kilnRecipes[w->bills[0].recipeIdx].name, "Burn Peat") == 0);
        expect(strcmp(kilnRecipes[w->bills[1].recipeIdx].name, "Blow Bottles") == 0);
        expect(strcmp(kilnRecipes[w->bills[2].recipeIdx].name, "Make Glass") == 0);
        expect(w->bills[0].mode == BILL_DO_UNTIL_X && w->bills[0].targetCount == townCharcoalTarget);
        expect(w->bills[2].targetCount == townGlassTarget);
        int fuel = StoreAllowing(L, ITEM_PEAT), sand = StoreAllowing(L, ITEM_SAND), glass = StoreAllowing(L, ITEM_GLASS);
        expect(fuel >= 0 && stockpiles[fuel].allowedTypes[ITEM_CHARCOAL] && sand >= 0 && sand != fuel && glass >= 0);
        expect(StoreAllowing(L, ITEM_EMPTY_BOTTLE) < 0);   // bottles go to a brewery's rack
        expect(stockpiles[fuel].priority > 3 && stockpiles[sand].priority > 3);   // above a pit's store
        expect(L->beds == 1);
        int pathLen = 0;
        Point path[MAX_PATH];
        BuildEntrances(); BuildGraph();
        pathLen = FindPath(moverPathAlgorithm, (Point){L->doorX, L->doorY - 1, 1}, (Point){w->workTileX, w->workTileY, 1}, path, MAX_PATH);
        expect(pathLen > 0);   // the kiln can be worked from the door
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a glass kiln too small for its kiln is refused") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        const char* why = NULL;
        expect(TownAddLot(LOT_GLASS_KILN, 2, 13, 6, 17, 1, &why) < 0 && why != NULL);
        expect(TownLotAt(3, 15, 1) < 0 && GRID(2, 14, 1) == CELL_AIR);   // nothing left standing
    }
    it("the kiln's recipes: burn peat (no fuel) to 3 charcoal, 3 sand and a fuel to a glass, a glass and a fuel to 4 bottles") {
        const Recipe* burn = KilnRecipe("Burn Peat");
        const Recipe* melt = KilnRecipe("Make Glass");
        const Recipe* blow = KilnRecipe("Blow Bottles");
        expect(burn && melt && blow);
        expect(burn->inputType == ITEM_PEAT && burn->inputCount == 1 && burn->fuelRequired == 0 && burn->outputType == ITEM_CHARCOAL && burn->outputCount == 3);
        expect(melt->inputType == ITEM_SAND && melt->inputCount == 3 && melt->fuelRequired == 1 && melt->outputType == ITEM_GLASS && melt->outputCount == 1);
        expect(blow->inputType == ITEM_GLASS && blow->inputCount == 1 && blow->fuelRequired == 1 && blow->outputType == ITEM_EMPTY_BOTTLE && blow->outputCount == 4);
        expect(blow == &kilnRecipes[kilnRecipeCount - 1]);   // appended: bills store the index
        expect(ItemIsFuel(ITEM_PEAT) && ItemIsFuel(ITEM_CHARCOAL));
    }
    it("a glass kiln blows bottles while the town has fewer than townBottleTarget a brewery") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int kiln = TownAddLot(LOT_GLASS_KILN, 2, 13, 10, 19, 1, NULL);
        const Workshop* w = &workshops[KilnOf(&townLots[kiln])];
        TownHousekeep();
        expect(w->bills[1].targetCount == 0);   // no brewery: no bottles wanted
        int brew = TownAddLot(LOT_BREWERY, 12, 13, 20, 19, 1, NULL);
        expect(brew >= 0 && TownBottlesInTown() == townBottleCrate);
        TownHousekeep();
        expect(w->bills[1].targetCount == CountItemsInStockpiles(ITEM_EMPTY_BOTTLE) + townBottleTarget - townBottleCrate);
        DropOn(25, 11, ITEM_COLA, townBottleTarget);   // full bottles count too
        TownHousekeep();
        expect(w->bills[1].targetCount == CountItemsInStockpiles(ITEM_EMPTY_BOTTLE));
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a glass kiln burns its charcoal first, though peat lies nearer; elsewhere the nearest fuel") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int kiln = TownAddLot(LOT_GLASS_KILN, 2, 13, 10, 19, 1, NULL);
        Workshop* w = &workshops[KilnOf(&townLots[kiln])];
        expect(TownPreferredFuel(w->x, w->y, 1) == ITEM_CHARCOAL && TownPreferredFuel(30, 20, 1) == ITEM_NONE);
        DropOn(w->x, w->y - 1 >= 13 ? w->y - 1 : w->y + 3, ITEM_PEAT, 2);
        DropOn(25, 25, ITEM_CHARCOAL, 2);
        int f = FindNearestFuelItem(w, 0);
        expect(f >= 0 && items[f].type == ITEM_CHARCOAL);
        for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == ITEM_CHARCOAL) DeleteItem(i);
        f = FindNearestFuelItem(w, 0);
        expect(f >= 0 && items[f].type == ITEM_PEAT);   // out of charcoal: peat
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("one bottle in fifty breaks when drunk: no empty is left") {
        SetupTown();
        BottlesResetAll();
        InitBalance();
        float keep = bottleBreakRate;
        bottleBreakRate = 0.02f;
        Mover* m = &movers[0];
        InitMover(m, 15.5f * CELL_SIZE, 15.5f * CELL_SIZE, 1.0f, (Point){15, 15, 1}, 200.0f);
        moverCount = 1;
        for (int k = 0; k < 100; k++) {
            DropOn(15, 15, ITEM_COLA, 1);
            int cola = -1;
            for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == ITEM_COLA) cola = i;
            m->thirst = 0.2f;
            MoverDrinkItem(m, 0, cola);
        }
        expect(bottlesBroken == 2 && bottlesDropped == 98 && CountItems(ITEM_EMPTY_BOTTLE) == 98);
        bottleBreakRate = 0.0f;
        BottlesResetAll();
        DropOn(15, 15, ITEM_BEER, 1);
        int beer = -1;
        for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == ITEM_BEER) beer = i;
        MoverDrinkItem(m, 0, beer);
        expect(bottlesBroken == 0 && bottlesDropped == 1);
        expect(!BottleBreaks(0));
        bottleBreakRate = keep;
    }
    it("a craft called away part done keeps its progress on the workshop for the next crafter of that bill") {
        SetupTown();
        int ws = CreateWorkshop(5, 5, 1, WORKSHOP_KILN);
        int r = (int)(KilnRecipe("Make Glass") - kilnRecipes);
        AddBill(ws, 0, BILL_DO_FOREVER, 0);
        AddBill(ws, r, BILL_DO_FOREVER, 0);
        WorkshopKeepPartialCraft(ws, 1, r, 0.6f);
        expect(WorkshopTakePartialCraft(ws, 0, 0) == 0.0f);   // another bill: nothing
        expect(fabsf(WorkshopTakePartialCraft(ws, 1, r) - 0.6f) < 1e-6f);
        expect(WorkshopTakePartialCraft(ws, 1, r) == 0.0f);   // taken up once
        WorkshopKeepPartialCraft(ws, 1, r, 0.5f);
        RemoveBill(ws, 0);   // the bill moves: forgotten
        expect(WorkshopTakePartialCraft(ws, 0, r) == 0.0f && WorkshopTakePartialCraft(ws, 1, r) == 0.0f);
        WorkshopKeepPartialCraft(ws, 0, r, 0.5f);
        DeleteWorkshop(ws);
        ws = CreateWorkshop(5, 5, 1, WORKSHOP_KILN);
        expect(WorkshopTakePartialCraft(ws, 0, r) == 0.0f);
    }
    it("pits and a glass kiln survive a save and load (v144)") {
        SetupTown();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int kiln = TownAddLot(LOT_GLASS_KILN, 2, 13, 10, 19, 1, NULL);
        int peat = TownAddLot(LOT_PEAT_PIT, 12, 13, 17, 17, 1, NULL);
        int sand = TownAddLot(LOT_SAND_PIT, 18, 13, 23, 17, 1, NULL);
        int brew = TownAddLot(LOT_BREWERY, 24, 13, 32, 19, 1, NULL);
        expect(kiln >= 0 && peat >= 0 && sand >= 0 && brew >= 0);
        TownHousekeep();
        int marked = CountMineDesignationsIn(&townLots[peat]);
        expect(marked > 0);
        int stores = townLots[kiln].storeCount;
        expect(SaveWorld("/tmp/test_town_kiln.bin"));
        ClearItems(); ClearStockpiles(); ClearWorkshops(); ClearTown();
        expect(LoadWorld("/tmp/test_town_kiln.bin"));
        expect(townLots[kiln].kind == LOT_GLASS_KILN && townLots[peat].kind == LOT_PEAT_PIT && townLots[sand].kind == LOT_SAND_PIT);
        expect(townLots[kiln].storeCount == stores && townLots[kiln].beds == 1 && townLots[peat].beds == 1);
        int k = KilnOf(&townLots[kiln]);
        expect(k >= 0 && workshops[k].billCount == 3 && strcmp(kilnRecipes[workshops[k].bills[1].recipeIdx].name, "Blow Bottles") == 0);
        expect(CountSeam(&townLots[peat], MAT_PEAT) == 6 && CountSeam(&townLots[sand], MAT_SAND) == 6);
        expect(CountMineDesignationsIn(&townLots[peat]) == marked);
        expect(StoreAllowing(&townLots[peat], ITEM_PEAT) >= 0 && StoreAllowing(&townLots[sand], ITEM_SAND) >= 0);
        expect(TownLotStock(brew, ITEM_EMPTY_BOTTLE) == townBottleCrate);
        TownHousekeep();
        expect(!townLots[peat].slack && workshops[k].bills[1].targetCount == CountItemsInStockpiles(ITEM_EMPTY_BOTTLE) + townBottleTarget - townBottleCrate);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
}

static int WorkshopOfType(const TownLot* L, WorkshopType type, int nth) {
    for (int i = 0; i < L->wsCount; i++)
        if (workshops[L->ws[i]].active && workshops[L->ws[i]].type == type && nth-- == 0) return L->ws[i];
    return -1;
}

static int CountCellsIn(const TownLot* L, CellType c) {
    int n = 0;
    for (int y = L->y1; y <= L->y2; y++)
        for (int x = L->x1; x <= L->x2; x++) n += GRID(x, y, L->z) == c;
    return n;
}

static int ItemAt(int x, int y, ItemType type) {
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && items[i].type == type && (int)(items[i].x / CELL_SIZE) == x && (int)(items[i].y / CELL_SIZE) == y) return i;
    return -1;
}

static void DeleteAll(ItemType type) {
    for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].type == type) DeleteItem(i);
}

// The keg town of most tests below: a road along y 10-12, a woodlot, a woodshop, a brewery with keg
// vats, a diner with a keg tap
static int kegWoodlot, kegShop, kegBrew, kegDiner;
static void SetupKegTown(void) {
    SetupTown();
    gameMode = GAME_MODE_SANDBOX;
    InitDesignations();
    TownAddRoad(0, 10, 39, 12, 1, NULL);
    TownAddRoad(0, 22, 39, 22, 1, NULL);   // a second street for lots y 23 on
    kegWoodlot = TownAddLot(LOT_WOODLOT, 1, 13, 7, 19, 1, NULL);   // 7x7
    kegShop = TownAddLot(LOT_WOODSHOP, 8, 13, 16, 19, 1, NULL);    // 9x7
    kegBrew = TownAddLot(LOT_BREWERY, 17, 13, 25, 19, 1, NULL);    // 9x7
    kegDiner = TownAddLot(LOT_DINER, 26, 13, 34, 20, 1, NULL);     // 9x8
}

describe(town_kegs) {
    it("a woodlot is an open lot: pines on every other cell of every other row off its edges, half grown, a log store in front, a forester") {
        SetupKegTown();
        expect(kegWoodlot >= 0 && TownIsWorkplace(LOT_WOODLOT));
        const TownLot* L = &townLots[kegWoodlot];
        expect(L->beds == 1 && L->storeCount == 1);
        int grown = CountCellsIn(L, CELL_TREE_TRUNK), young = CountCellsIn(L, CELL_SAPLING);
        expect(grown == 3 && young == 3);   // 7x7: u 1,3,5 x v 5,3
        for (int x = L->x1; x <= L->x2; x++) {
            expect(GRID(x, L->y1, 1) != CELL_TREE_TRUNK && GRID(x, L->y2, 1) != CELL_TREE_TRUNK);   // not on the edge rows
            expect(GRID(x, L->y1 + 1, 1) == CELL_AIR);                                              // the path row
        }
        for (int y = L->y1; y <= L->y2; y++) { expect(GRID(L->x1, y, 1) != CELL_TREE_TRUNK && GRID(L->x2, y, 1) != CELL_TREE_TRUNK); }
        int store = StoreAllowing(L, ITEM_LOG);
        expect(store >= 0 && stockpiles[store].y == L->y1 && stockpiles[store].width == 7 && stockpiles[store].priority == 3);
        expect(GRID(2, 14, 1) == CELL_AIR && !HAS_FLOOR(2, 14, 1));   // no building
        TownRemoveLot(kegWoodlot);
        expect(CountCellsIn(L, CELL_TREE_TRUNK) == 0 && CountCellsIn(L, CELL_SAPLING) == 0);
        int trunks = 0;
        for (int z = 1; z < gridDepth; z++) for (int y = 13; y <= 19; y++) for (int x = 1; x <= 7; x++) trunks += GRID(x, y, z) == CELL_TREE_TRUNK;
        expect(trunks == 0);   // the whole grove gone, not floating crowns
    }
    it("a woodlot fells its tallest grown pine while the town is short of logs: logs at the stump, no felled trunk, then a sapling on the stump") {
        SetupKegTown();
        TownLot* L = &townLots[kegWoodlot];
        int keep = townLogStock;
        townLogStock = 8;
        TownHousekeep();
        int cx = -1, cy = -1;
        for (int y = L->y1; y <= L->y2; y++) for (int x = L->x1; x <= L->x2; x++) if (HasChopDesignation(x, y, 1)) { cx = x; cy = y; }
        expect(cx >= 0 && !L->slack);
        TownHousekeep();
        int marked = 0;
        for (int y = L->y1; y <= L->y2; y++) for (int x = L->x1; x <= L->x2; x++) marked += HasChopDesignation(x, y, 1);
        expect(marked == 1);   // one at a time
        int logs = 0;
        while (GRID(cx, cy, 1 + logs) == CELL_TREE_TRUNK) logs++;
        CompleteChopDesignation(cx, cy, 1, -1);
        int it = ItemAt(cx, cy, ITEM_LOG);
        expect(it >= 0 && items[it].stackCount == logs && items[it].material == MAT_PINE);
        expect(townTreesFelled == 1 && townLogsFelled == logs);
        expect(CountCellsIn(L, CELL_TREE_FELLED) == 0 && CountItems(ITEM_SAPLING) == 0 && CountItems(ITEM_LEAVES) == 0);
        TownHousekeep();
        expect(GRID(cx, cy, 1) == CELL_AIR);   // the logs still lie there
        DeleteItem(it);
        TownHousekeep();
        expect(GRID(cx, cy, 1) == CELL_SAPLING && GetWallMaterial(cx, cy, 1) == MAT_PINE);
        int holes = 0;
        for (int y = L->y1; y <= L->y2; y++) for (int x = L->x1; x <= L->x2; x++) holes += !CellIsSolid(GRID(x, y, 0));
        expect(holes == 0);   // pulled roots filled in
        DropOn(4, 13, ITEM_LOG, townLogStock);   // enough logs in town: nothing more marked, the forester is free
        for (int y = L->y1; y <= L->y2; y++) for (int x = L->x1; x <= L->x2; x++) if (HasChopDesignation(x, y, 1)) CancelDesignation(x, y, 1);
        TownHousekeep();
        marked = 0;
        for (int y = L->y1; y <= L->y2; y++) for (int x = L->x1; x <= L->x2; x++) marked += HasChopDesignation(x, y, 1);
        expect(marked == 0 && L->slack);
        townLogStock = keep;
    }
    it("a woodlot's trees grow townWoodlotGrowth times the wild pace; elsewhere the wild pace") {
        SetupKegTown();
        const TownLot* L = &townLots[kegWoodlot];
        expect(TownTreeGrowth(L->x1 + 1, L->y1 + 3, 1) == townWoodlotGrowth && TownTreeGrowth(L->x1 + 1, L->y1 + 3, 6) == townWoodlotGrowth);
        expect(TownTreeGrowth(38, 30, 1) == 1.0f && TownTreeGrowth(L->x1 + 1, L->y1 + 3, 0) == 1.0f);
        expect(!TownWoodlotFell(38, 30, 1, 4, MAT_OAK) && CountItems(ITEM_LOG) == 0);   // a wild tree: the engine's felled trunk
    }
    it("a woodshop gets a sawmill and a carpenter's bench either side of the aisle, its bills in order, log and plank stores, a worker; too small is refused") {
        SetupKegTown();
        expect(kegShop >= 0 && TownIsWorkplace(LOT_WOODSHOP));
        const TownLot* L = &townLots[kegShop];
        int saw = WorkshopOfType(L, WORKSHOP_SAWMILL, 0), bench = WorkshopOfType(L, WORKSHOP_CARPENTER, 0);
        expect(saw >= 0 && bench >= 0 && L->beds == 1);
        expect(workshops[saw].x + 2 < L->doorX || workshops[saw].x > L->doorX);
        expect(workshops[bench].x + 2 < L->doorX || workshops[bench].x > L->doorX);
        expect(workshops[saw].billCount == 1 && strcmp(workshopDefs[WORKSHOP_SAWMILL].recipes[workshops[saw].bills[0].recipeIdx].name, "Saw Planks") == 0);
        expect(workshops[bench].billCount == 2);
        expect(strcmp(workshopDefs[WORKSHOP_CARPENTER].recipes[workshops[bench].bills[0].recipeIdx].name, "Carve Cups") == 0);
        expect(strcmp(workshopDefs[WORKSHOP_CARPENTER].recipes[workshops[bench].bills[1].recipeIdx].name, "Make Keg") == 0);
        int logs = StoreAllowing(L, ITEM_LOG), planks = StoreAllowing(L, ITEM_PLANKS);
        expect(logs >= 0 && planks >= 0 && logs != planks && stockpiles[logs].priority == 7 && stockpiles[planks].priority == 7);
        expect(StoreAllowing(L, ITEM_EMPTY_KEG) < 0 && StoreAllowing(L, ITEM_WOODEN_CUP) < 0);   // kegs and cups go on
        BuildEntrances(); BuildGraph();
        Point path[MAX_PATH];
        expect(FindPath(moverPathAlgorithm, (Point){L->doorX, L->doorY - 1, 1}, (Point){workshops[saw].workTileX, workshops[saw].workTileY, 1}, path, MAX_PATH) > 0);
        expect(FindPath(moverPathAlgorithm, (Point){L->doorX, L->doorY - 1, 1}, (Point){workshops[bench].workTileX, workshops[bench].workTileY, 1}, path, MAX_PATH) > 0);
        const char* why = NULL;
        expect(TownAddLot(LOT_WOODSHOP, 2, 23, 8, 28, 1, &why) < 0 && why != NULL && strstr(why, "sawmill") != NULL);   // 7x6: no room for both
    }
    it("the carpenter's Make Keg and Carve Cups are appended (bills keep their index); the brewing vat fills kegs of 8 servings") {
        expect(strcmp(workshopDefs[WORKSHOP_CARPENTER].recipes[0].name, "Craft Plank Bed") == 0);
        const Recipe* keg = &workshopDefs[WORKSHOP_CARPENTER].recipes[workshopDefs[WORKSHOP_CARPENTER].recipeCount - 2];
        const Recipe* cups = &workshopDefs[WORKSHOP_CARPENTER].recipes[workshopDefs[WORKSHOP_CARPENTER].recipeCount - 1];
        expect(strcmp(keg->name, "Make Keg") == 0 && keg->inputType == ITEM_PLANKS && keg->inputCount == 4 && keg->outputType == ITEM_EMPTY_KEG && keg->outputCount == 1);
        expect(fabsf(keg->workRequired - 4.0f) < 1e-6f);
        expect(strcmp(cups->name, "Carve Cups") == 0 && cups->inputType == ITEM_PLANKS && cups->inputCount == 1 && cups->outputType == ITEM_WOODEN_CUP && cups->outputCount == 4);
        expect(fabsf(cups->workRequired - 1.5f) < 1e-6f);
        expect(strcmp(brewingVatRecipes[0].name, "Brew Beer") == 0 && strcmp(brewingVatRecipes[1].name, "Brew Cola") == 0);
        const Recipe* bk = &brewingVatRecipes[2];
        const Recipe* ck = &brewingVatRecipes[3];
        expect(bk->inputType == ITEM_EMPTY_KEG && bk->inputType2 == ITEM_WHEAT && bk->outputType == ITEM_BEER_KEG && bk->outputCount == 1);
        expect(ck->inputType == ITEM_EMPTY_KEG && ck->inputType2 == ITEM_SUGAR_BEET && ck->outputType == ITEM_COLA_KEG);
        expect(KEG_SERVINGS == 8 && kegTapRecipes[0].outputCount == KEG_SERVINGS && kegTapRecipes[0].outputType2 == ITEM_EMPTY_KEG);
        expect(kegTapRecipes[0].inputType2 == ITEM_WOODEN_CUP && kegTapRecipes[0].inputCount2 == KEG_SERVINGS);
        expect(ItemIsDrinkable(ITEM_DRAFT_BEER) && ItemIsDrinkable(ITEM_DRAFT_COLA) && !ItemIsDrinkable(ITEM_BEER_KEG));
        expect(ItemLeavesBehind(ITEM_DRAFT_COLA) == ITEM_WOODEN_CUP && ItemLeavesBehind(ITEM_DRAFT_BEER) == ITEM_WOODEN_CUP);
        expect(GetItemHydration(ITEM_DRAFT_BEER) > 0.0f && GetItemHydration(ITEM_DRAFT_COLA) > 0.0f);
    }
    it("a 9x7 brewery gets keg vats beside its bottle vats and keg racks; a smaller one stays bottles only") {
        SetupKegTown();
        const TownLot* L = &townLots[kegBrew];
        int vats = 0, kegVats = 0;
        for (int i = 0; i < L->wsCount; i++) {
            const Workshop* w = &workshops[L->ws[i]];
            if (!w->active || w->type != WORKSHOP_BREWING_VAT) continue;
            vats++;
            kegVats += brewingVatRecipes[w->bills[0].recipeIdx].inputType == ITEM_EMPTY_KEG;
            if (brewingVatRecipes[w->bills[0].recipeIdx].inputType == ITEM_EMPTY_KEG) {
                expect(w->bills[0].targetCount == townFullKegTarget);
            }
        }
        expect(vats == 4 && kegVats == 2 && TownKegBreweries() == 1);
        int empties = StoreAllowing(L, ITEM_EMPTY_KEG), full = StoreAllowing(L, ITEM_BEER_KEG);
        expect(empties >= 0 && full >= 0 && empties != full && stockpiles[full].allowedTypes[ITEM_COLA_KEG]);
        expect(stockpiles[empties].priority == 7);
        expect(TownLotStock(kegBrew, ITEM_EMPTY_BOTTLE) == townBottleCrate);   // the bottles as before
        int small = TownAddLot(LOT_BREWERY, 2, 23, 8, 29, 1, NULL);   // 7x7
        expect(small >= 0 && StoreAllowing(&townLots[small], ITEM_EMPTY_KEG) < 0 && TownKegBreweries() == 1);
    }
    it("a diner gets a keg tap, a cup rack and draft cells; its bottle cells rank under the supermarket's") {
        SetupKegTown();
        const TownLot* L = &townLots[kegDiner];
        int tap = WorkshopOfType(L, WORKSHOP_KEG_TAP, 0);
        expect(tap >= 0 && workshops[tap].billCount == 2 && TownTapDiners() == 1);
        expect(workshops[tap].bills[0].targetCount == townDraftRefill);
        int cups = StoreAllowing(L, ITEM_WOODEN_CUP), beer = StoreAllowing(L, ITEM_DRAFT_BEER), cola = StoreAllowing(L, ITEM_DRAFT_COLA);
        expect(cups >= 0 && beer >= 0 && cola >= 0 && beer != cola && cups != beer);
        expect(stockpiles[cups].priority == 8 && stockpiles[beer].priority == 8);
        int bottles = StoreAllowing(L, ITEM_BEER);
        expect(bottles >= 0 && stockpiles[bottles].priority == 8 && !stockpiles[bottles].allowedTypes[ITEM_DRAFT_BEER]);
        TownHousekeep();
        expect(stockpiles[bottles].priority == 8);   // no keg in town: the diner's bottles first, as before
        DropOn(30, 11, ITEM_EMPTY_KEG, 1);
        TownHousekeep();
        expect(stockpiles[bottles].priority == 6);   // kegs going round: the bottles go out through the supermarket
        int burgers = StoreAllowing(L, ITEM_BURGER);
        expect(burgers >= 0 && stockpiles[burgers].priority == 7);   // the rest as before
        uint8_t mat = MAT_PINE;
        int sx, sy;
        expect(FindStockpileForItem(ITEM_WOODEN_CUP, mat, &sx, &sy) == cups);
        expect(FindStockpileForItem(ITEM_EMPTY_KEG, MAT_NONE, &sx, &sy) == StoreAllowing(&townLots[kegBrew], ITEM_EMPTY_KEG));
    }
    it("a woodshop makes kegs and cups only for a brewery with keg vats and a diner with a tap; planks as they need, capped") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        int shop = TownAddLot(LOT_WOODSHOP, 8, 13, 16, 19, 1, NULL);
        const TownLot* L = &townLots[shop];
        const Workshop* saw = &workshops[WorkshopOfType(L, WORKSHOP_SAWMILL, 0)];
        const Workshop* bench = &workshops[WorkshopOfType(L, WORKSHOP_CARPENTER, 0)];
        TownHousekeep();
        expect(saw->bills[0].targetCount == 0 && bench->bills[0].targetCount == 0 && bench->bills[1].targetCount == 0 && L->slack);
        TownAddLot(LOT_BREWERY, 17, 13, 25, 19, 1, NULL);
        TownAddLot(LOT_DINER, 26, 13, 34, 20, 1, NULL);
        TownHousekeep();
        expect(bench->bills[1].targetCount == townKegsPerBrewery && bench->bills[0].targetCount == townCupsPerDiner);
        int planks = 4 * townKegsPerBrewery + townCupsPerDiner / 4;
        expect(saw->bills[0].targetCount == (planks < townPlankTarget ? planks : townPlankTarget));
        expect(L->slack);   // no logs or planks yet: nothing it could make
        DropOn(10, 13, ITEM_LOG, 2);
        TownHousekeep();
        expect(!L->slack);
        DropOn(30, 11, ITEM_BEER_KEG, townKegsPerBrewery);   // full kegs count
        DropOn(31, 11, ITEM_DRAFT_COLA, townCupsPerDiner);   // and cups of draft
        TownHousekeep();
        expect(bench->bills[1].targetCount == 0 && bench->bills[0].targetCount == 0 && saw->bills[0].targetCount == 0);
    }
    it("a keg tap pours a keg into eight cups: draft on the shelf, the empty keg back; one keg in twenty wears out") {
        SetupKegTown();
        const TownLot* L = &townLots[kegDiner];
        Workshop* tap = &workshops[WorkshopOfType(L, WORKSHOP_KEG_TAP, 0)];
        BottlesResetAll();
        float keep = kegWearRate;
        kegWearRate = 0.05f;
        TownHousekeep();
        expect(tap->bills[0].suspended && tap->bills[1].suspended);   // no keg in town
        int kegsBack = 0;
        for (int k = 0; k < 20; k++) {
            DropOn(tap->workTileX, tap->workTileY, ITEM_COLA_KEG, 1);
            DropOn(tap->workTileX, tap->workTileY, ITEM_WOODEN_CUP, KEG_SERVINGS);
            TownHousekeep();
            expect(!tap->bills[1].suspended && tap->bills[0].suspended);
            PassiveWorkshopsTick(GameHoursToGameSeconds(0.2f));
            expect(CountItems(ITEM_DRAFT_COLA) == KEG_SERVINGS && CountItems(ITEM_COLA_KEG) == 0 && CountItems(ITEM_WOODEN_CUP) == 0);
            kegsBack += CountItems(ITEM_EMPTY_KEG);
            DeleteAll(ITEM_DRAFT_COLA);
            DeleteAll(ITEM_EMPTY_KEG);
        }
        expect(kegsBack == 19 && kegsWorn == 1);
        kegWearRate = keep;
    }
    it("a passive workshop holds the inputs of a bill it runs where they lie, not what it made: a tap's empty keg can be carried off") {
        SetupKegTown();
        Workshop* tap = &workshops[WorkshopOfType(&townLots[kegDiner], WORKSHOP_KEG_TAP, 0)];
        DropOn(tap->workTileX, tap->workTileY, ITEM_EMPTY_KEG, 1);
        DropOn(tap->workTileX, tap->workTileY, ITEM_WOODEN_CUP, 3);
        DropOn(30, 11, ITEM_COLA_KEG, 1);   // a keg in town: the cola bill runs
        TownHousekeep();
        int keg = ItemAt(tap->workTileX, tap->workTileY, ITEM_EMPTY_KEG), cups = ItemAt(tap->workTileX, tap->workTileY, ITEM_WOODEN_CUP);
        expect(!tap->bills[1].suspended && ShouldBillRun(tap, &tap->bills[1]));
        expect(!PassiveWorkshopHoldsItem(keg) && PassiveWorkshopHoldsItem(cups));
        DeleteAll(ITEM_COLA_KEG);
        TownHousekeep();   // no keg of either drink: both bills suspended, the cups go back to the rack too
        expect(tap->bills[0].suspended && tap->bills[1].suspended && !PassiveWorkshopHoldsItem(cups));
    }
    it("at the table a diner's draft comes first, a bottle when nothing is on tap; draft follows the treat rules") {
        SetupKegTown();
        BottlesResetAll();
        Mover* m = &movers[0];
        InitMover(m, 30.5f * CELL_SIZE, 17.5f * CELL_SIZE, 1.0f, (Point){30, 17, 1}, 200.0f);
        moverCount = 1;
        const TownLot* L = &townLots[kegDiner];
        int beerCell = StoreAllowing(L, ITEM_BEER), colaDraft = StoreAllowing(L, ITEM_DRAFT_COLA);
        timeOfDay = 12.0f;   // a cola by day
        DropOn(stockpiles[beerCell].x, stockpiles[beerCell].y, ITEM_COLA, 1);
        PlaceItemInStockpile(beerCell, stockpiles[beerCell].x, stockpiles[beerCell].y, ItemAt(stockpiles[beerCell].x, stockpiles[beerCell].y, ITEM_COLA));
        int b = BottleForTable(0, kegDiner);
        expect(b >= 0 && items[b].type == ITEM_COLA);   // nothing on tap: the bottle
        DropOn(stockpiles[colaDraft].x, stockpiles[colaDraft].y, ITEM_DRAFT_COLA, 1);
        PlaceItemInStockpile(colaDraft, stockpiles[colaDraft].x, stockpiles[colaDraft].y, ItemAt(stockpiles[colaDraft].x, stockpiles[colaDraft].y, ITEM_DRAFT_COLA));
        b = BottleForTable(0, kegDiner);
        expect(b >= 0 && items[b].type == ITEM_DRAFT_COLA);   // draft first
        expect(TownMayEat(b, ITEM_DRAFT_COLA));
        timeOfDay = 23.0f;   // dark: no cola, draft or bottled
        expect(!BottleDrinkOk(0, b, false));
        timeOfDay = 12.0f;
    }
    it("drinking a cup of draft leaves the cup (never binned); one cup in a hundred wears out; draft and bottles counted apart") {
        SetupTown();
        BottlesResetAll();
        InitBalance();
        float keep = cupWearRate;
        cupWearRate = 0.01f;
        Mover* m = &movers[0];
        InitMover(m, 15.5f * CELL_SIZE, 15.5f * CELL_SIZE, 1.0f, (Point){15, 15, 1}, 200.0f);
        moverCount = 1;
        for (int k = 0; k < 100; k++) {
            DropOn(15, 15, ITEM_DRAFT_BEER, 1);
            int d = ItemAt(15, 15, ITEM_DRAFT_BEER);
            m->thirst = 0.2f;
            MoverDrinkItem(m, 0, d);
        }
        expect(cupsWorn == 1 && cupsDropped == 99 && CountItems(ITEM_WOODEN_CUP) == 99);
        expect(DraftsDrunkTotal() == 100 && BottlesDrunkTotal() == 0 && bottlesDropped == 0);
        expect(FindTrashBinFor(0, ITEM_WOODEN_CUP) < 0);
        cupWearRate = keep;
    }
    it("a woodshop's planks are its own: a kiln doesn't burn them, logs it may") {
        SetupKegTown();
        int kiln = TownAddLot(LOT_GLASS_KILN, 2, 23, 10, 29, 1, NULL);
        expect(kiln >= 0);
        Workshop* w = &workshops[KilnOf(&townLots[kiln])];
        DropOn(10, 13, ITEM_PLANKS, 4);   // the woodshop's log store side: a plank lying in the woodshop
        int f = FindNearestFuelItem(w, 0);
        expect(f < 0 || items[f].type != ITEM_PLANKS);
        DropOn(12, 30, ITEM_LOG, 1);
        f = FindNearestFuelItem(w, 0);
        expect(f >= 0 && items[f].type == ITEM_LOG);
        int bench = WorkshopOfType(&townLots[kegShop], WORKSHOP_CARPENTER, 0);
        int pl = ItemAt(10, 13, ITEM_PLANKS);
        expect(WorkshopTakesInputFrom(&workshops[bench], pl));
    }
    it("a workplace short of hands is helped by someone without a job or whose workplace is slack") {
        SetupKegTown();
        TownAddLot(LOT_HOME, 2, 23, 8, 28, 1, NULL);
        InitMover(&movers[0], 22.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){22, 11, 1}, 200.0f);
        moverCount = 1;
        float arrive = townArrivalGH;
        townArrivalGH = 1000.0f;   // nobody else moves in: the woodshop stays without hands
        TownHousekeep();
        townArrivalGH = arrive;
        int job = TownJobOf(0);
        expect(job == kegWoodlot);   // the first workplace drawn
        int bench = WorkshopOfType(&townLots[kegShop], WORKSHOP_CARPENTER, 0);
        townOpenHour = 0; townCloseHour = 24;
        townLots[kegWoodlot].slack = false;
        expect(!TownMayCraftAt(bench, 0));
        townLots[kegWoodlot].slack = true;
        expect(TownMayCraftAt(bench, 0));   // the woodshop has nobody of its own
    }
    it("a keg town survives a save and load (v145)") {
        SetupKegTown();
        TownHousekeep();
        DropOn(30, 11, ITEM_WOODEN_CUP, 3);
        DropOn(31, 11, ITEM_BEER_KEG, 1);
        int dinerStores = townLots[kegDiner].storeCount, brewStores = townLots[kegBrew].storeCount;
        int grown = CountCellsIn(&townLots[kegWoodlot], CELL_TREE_TRUNK);
        expect(SaveWorld("/tmp/test_town_kegs.bin"));
        ClearItems(); ClearStockpiles(); ClearWorkshops(); ClearTown();
        expect(LoadWorld("/tmp/test_town_kegs.bin"));
        expect(townLots[kegWoodlot].kind == LOT_WOODLOT && townLots[kegShop].kind == LOT_WOODSHOP);
        expect(townLots[kegDiner].storeCount == dinerStores && townLots[kegBrew].storeCount == brewStores);
        expect(CountCellsIn(&townLots[kegWoodlot], CELL_TREE_TRUNK) == grown);
        expect(WorkshopOfType(&townLots[kegDiner], WORKSHOP_KEG_TAP, 0) >= 0 && WorkshopOfType(&townLots[kegShop], WORKSHOP_CARPENTER, 0) >= 0);
        expect(CountItems(ITEM_WOODEN_CUP) == 3 && CountItems(ITEM_BEER_KEG) == 1);
        expect(StoreAllowing(&townLots[kegDiner], ITEM_WOODEN_CUP) >= 0 && StoreAllowing(&townLots[kegBrew], ITEM_EMPTY_KEG) >= 0);
        expect(TownKegBreweries() == 1 && TownTapDiners() == 1);
        TownHousekeep();
        const Workshop* bench = &workshops[WorkshopOfType(&townLots[kegShop], WORKSHOP_CARPENTER, 0)];
        expect(bench->bills[1].targetCount == CountItemsInStockpiles(ITEM_EMPTY_KEG) + townKegsPerBrewery - 1);
    }
}


// The clothes town of the tests below: a road along y 10-12, a home, a tannery, a flax farm and a tailor
static int clothHome, clothTannery, clothFarm, clothTailor;
static void SetupClothesTown(void) {
    SetupTown();
    gameMode = GAME_MODE_SANDBOX;
    InitDesignations();
    TownAddRoad(0, 10, 39, 12, 1, NULL);
    clothHome = TownAddLot(LOT_HOME, 1, 13, 7, 18, 1, NULL);
    clothTannery = TownAddLot(LOT_TANNERY, 8, 13, 14, 19, 1, NULL);
    clothFarm = TownAddLot(LOT_FLAX_FARM, 15, 13, 20, 17, 1, NULL);   // 6x5 along its long side: 21 cells, one hand
    clothTailor = TownAddLot(LOT_TAILOR, 22, 13, 28, 19, 1, NULL);    // 7x7
}

static int TailorBill(const TownLot* L, ItemType output) {
    for (int i = 0; i < L->wsCount; i++) {
        const Workshop* w = &workshops[L->ws[i]];
        if (!w->active) continue;
        int n;
        const Recipe* rs = GetRecipesForWorkshop(w->type, &n);
        for (int b = 0; b < w->billCount; b++)
            if (rs[w->bills[b].recipeIdx].outputType == output) return L->ws[i] * 16 + b;
    }
    return -1;
}
#define TAILOR_BILL(L, out) (&workshops[TailorBill(L, out) / 16].bills[TailorBill(L, out) % 16])

static void PutOnRack(int lot, ItemType type) {
    int rack = StoreAllowing(&townLots[lot], ITEM_FLAX_TUNIC);
    const Stockpile* sp = &stockpiles[rack];
    int it = SpawnItem(sp->x * CELL_SIZE + CELL_SIZE * 0.5f, sp->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, type);
    PlaceItemInStockpile(rack, sp->x, sp->y, it);
}

describe(town_clothes) {
    it("a flax farm sows flax: a flax seed store with a seed a cell, a flax fibre barn, a farmhand per 24 cells") {
        SetupClothesTown();
        expect(clothFarm >= 0 && TownFarmCrop(clothFarm) == CROP_FLAX && TownIsFarm(townLots[clothFarm].kind));
        const TownLot* L = &townLots[clothFarm];
        expect(StoreAllowing(L, ITEM_FLAX_SEEDS) >= 0 && StoreAllowing(L, ITEM_FLAX_FIBER) >= 0 && StoreAllowing(L, ITEM_WHEAT) < 0);
        int wants = 0;
        for (int y = L->y1; y <= L->y2; y++)
            for (int x = L->x1; x <= L->x2; x++) wants += FARM(x, y, 1).desiredCropType == CROP_FLAX;
        expect(wants == 21 && TownLotStock(clothFarm, ITEM_FLAX_SEEDS) == 21);
        expect(L->beds == 1);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);   // the field's designations outlive SetupTown
    }
    it("a flax harvest is counted apart: no straw, and it doesn't end the wheat import") {
        SetupClothesTown();
        int straw = CountItems(ITEM_STRAW);
        TownNoteHarvest(16, 15, 1);
        expect(townFlaxHarvests == 1 && !TownMakesWheat() && CountItems(ITEM_STRAW) == straw);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a farm's stalks and sods are its own compost pile's: another farm's pile doesn't fetch them") {
        SetupClothesTown();
        int wheat = TownAddLot(LOT_FARM, 30, 13, 36, 17, 1, NULL);
        expect(wheat >= 0);
        int flaxPile = WorkshopOfType(&townLots[clothFarm], WORKSHOP_COMPOST_PILE, 0);
        int wheatPile = WorkshopOfType(&townLots[wheat], WORKSHOP_COMPOST_PILE, 0);
        DropOn(33, 15, ITEM_GRASS, 1);
        DropOn(34, 15, ITEM_STRAW, 1);
        int sod = ItemAt(33, 15, ITEM_GRASS), stalk = ItemAt(34, 15, ITEM_STRAW);
        const Workshop* fp = &workshops[flaxPile];
        const Workshop* wp = &workshops[wheatPile];
        expect(!TownWorkshopMayTake(fp->x, fp->y, 1, sod) && !TownWorkshopMayTake(fp->x, fp->y, 1, stalk));
        expect(TownWorkshopMayTake(wp->x, wp->y, 1, sod) && TownWorkshopMayTake(wp->x, wp->y, 1, stalk));
        DropOn(30, 20, ITEM_GRASS, 1);   // off the farms: anyone's
        expect(TownWorkshopMayTake(fp->x, fp->y, 1, ItemAt(30, 20, ITEM_GRASS)));
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a tailor gets a loom and a tailor's bench, its bills in order, a fibre and linen store, a clothes rack and a worker") {
        SetupClothesTown();
        expect(clothTailor >= 0 && TownIsWorkplace(LOT_TAILOR));
        const TownLot* L = &townLots[clothTailor];
        int loom = WorkshopOfType(L, WORKSHOP_LOOM, 0), bench = WorkshopOfType(L, WORKSHOP_TAILOR, 0);
        expect(loom >= 0 && bench >= 0 && L->beds == 1);
        expect(workshops[loom].billCount == 1 && strcmp(loomRecipes[workshops[loom].bills[0].recipeIdx].name, "Weave Linen") == 0);
        expect(workshops[loom].bills[0].mode == BILL_DO_UNTIL_X && workshops[loom].bills[0].targetCount == townLinenTarget);
        expect(workshops[bench].billCount == 2);
        expect(strcmp(tailorRecipes[workshops[bench].bills[0].recipeIdx].name, "Sew Flax Tunic") == 0);
        expect(strcmp(tailorRecipes[workshops[bench].bills[1].recipeIdx].name, "Sew Leather Vest") == 0);
        expect(workshops[bench].bills[0].targetCount == townClothesTarget && workshops[bench].bills[1].targetCount == townVestTarget);
        int cloth = StoreAllowing(L, ITEM_FLAX_FIBER), linen = StoreAllowing(L, ITEM_LINEN), rack = StoreAllowing(L, ITEM_FLAX_TUNIC);
        expect(cloth >= 0 && linen >= 0 && rack >= 0 && cloth != linen && cloth != rack && linen != rack);   // the fibre can't crowd out the linen
        expect(!stockpiles[cloth].allowedTypes[ITEM_LEATHER] && !stockpiles[linen].allowedTypes[ITEM_FLAX_FIBER]);
        expect(stockpiles[rack].allowedTypes[ITEM_LEATHER_VEST] && !stockpiles[rack].allowedTypes[ITEM_LINEN]);
        expect(stockpiles[rack].width * stockpiles[rack].height >= townClothesTarget);   // clothes don't stack: a cell each
        int barn = StoreAllowing(&townLots[clothFarm], ITEM_FLAX_FIBER);
        expect(stockpiles[cloth].priority > stockpiles[barn].priority);   // the fibre moves on to the tailor
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("its loom and bench fit along a wall that runs north-south too; a lot too small is refused") {
        SetupTown();
        TownAddRoad(10, 0, 12, 39, 1, NULL);
        int lot = TownAddLot(LOT_TAILOR, 13, 2, 19, 8, 1, NULL);
        expect(lot >= 0 && WorkshopOfType(&townLots[lot], WORKSHOP_LOOM, 0) >= 0 && WorkshopOfType(&townLots[lot], WORKSHOP_TAILOR, 0) >= 0);
        expect(TownAddLot(LOT_TAILOR, 13, 20, 17, 24, 1, NULL) >= 0);   // 5x5 fits there: one row in beside the wall
        TownAddRoad(20, 30, 39, 32, 1, NULL);
        const char* why = NULL;
        expect(TownAddLot(LOT_TAILOR, 30, 33, 34, 37, 1, &why) < 0 && why != NULL);   // 5x5 along the road: a cell either side of the door
    }
    it("vests only from leather the tannery can spare: its shoe shelf at its target and a leather more") {
        SetupClothesTown();
        const TownLot* L = &townLots[clothTailor];
        int hides = StoreAllowing(&townLots[clothTannery], ITEM_LEATHER);
        const Stockpile* hs = &stockpiles[hides];
        int lea = SpawnItem(hs->x * CELL_SIZE + CELL_SIZE * 0.5f, hs->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, ITEM_LEATHER);
        items[lea].stackCount = 3;
        PlaceItemInStockpile(hides, hs->x, hs->y, lea);
        TownHousekeep();
        expect(!TownSpareLeather() && TAILOR_BILL(L, ITEM_LEATHER_VEST)->suspended);   // no shoes made yet
        int shelf = StoreAllowing(&townLots[clothTannery], ITEM_SHOES);
        const Stockpile* ss = &stockpiles[shelf];
        int pairs = SpawnItem(ss->x * CELL_SIZE + CELL_SIZE * 0.5f, ss->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, ITEM_SHOES);
        items[pairs].stackCount = townShoesTarget;
        PlaceItemInStockpile(shelf, ss->x, ss->y, pairs);
        TownHousekeep();
        expect(TownSpareLeather() && !TAILOR_BILL(L, ITEM_LEATHER_VEST)->suspended);
        items[lea].stackCount = 2;   // a vest's worth, none for the next pair
        TownHousekeep();
        expect(!TownSpareLeather() && TAILOR_BILL(L, ITEM_LEATHER_VEST)->suspended);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a tailor is slack while nothing can be made, busy once fibre is in town") {
        SetupClothesTown();
        TownHousekeep();
        expect(townLots[clothTailor].slack);
        int cloth = StoreAllowing(&townLots[clothTailor], ITEM_FLAX_FIBER);
        const Stockpile* sp = &stockpiles[cloth];
        int f = SpawnItem(sp->x * CELL_SIZE + CELL_SIZE * 0.5f, sp->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, ITEM_FLAX_FIBER);
        items[f].stackCount = 6;
        PlaceItemInStockpile(cloth, sp->x, sp->y, f);
        TownHousekeep();
        expect(!townLots[clothTailor].slack);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("town people arrive dressed, part worn; nothing on and threadbare are moodlets, a piece put on is new") {
        SetupClothesTown();
        ClothesResetAll();
        InitMover(&movers[0], 4.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){4, 11, 1}, 200.0f);
        InitMover(&movers[1], 5.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){5, 11, 1}, 200.0f);
        moverCount = 2;
        TownHousekeep();
        expect(TownHomeOf(0) == clothHome && TownHomeOf(1) == clothHome);
        int t0 = movers[0].equippedClothing, t1 = movers[1].equippedClothing;
        expect(t0 >= 0 && t1 >= 0 && items[t0].type == ITEM_FLAX_TUNIC && items[t0].state == ITEM_CARRIED && items[t0].reservedBy == 0);
        float c0 = ClothesCondition(t0), c1 = ClothesCondition(t1);
        expect(c0 >= 0.4f && c0 <= 1.0f && c1 >= 0.4f && c1 <= 1.0f && c0 != c1);   // spread by the slot
        unsigned long tick0 = currentTick;
        currentTick = 0;
        ClothesSetCondition(t0, 0.1f);
        ClothesTick(0.01f);
        expect(HasMoodlet(&movers[0], MOODLET_WORN_CLOTHES));
        int fresh = SpawnItem(movers[0].x, movers[0].y, 1.0f, ITEM_FLAX_TUNIC);
        ClothesPutOn(0, fresh);
        expect(movers[0].equippedClothing == fresh && !items[t0].active && clothesThrownOut == 1 && clothesPutOn == 1);
        expect(HasMoodlet(&movers[0], MOODLET_NEW_CLOTHES));
        DropEquippedClothing(0);
        ClothesTick(0.01f);
        expect(HasMoodlet(&movers[0], MOODLET_NO_CLOTHES));
        currentTick = tick0;
        ClothesDressTown();   // an older town save: the unclad are dressed, the dressed keep theirs
        expect(movers[0].equippedClothing >= 0 && movers[1].equippedClothing == t1);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a free town person with worn clothes fetches a piece from a tailor's rack and puts it on") {
        SetupClothesTown();
        ClothesResetAll();
        InitBalance();
        hungerEnabled = thirstEnabled = energyEnabled = bladderEnabled = bodyTempEnabled = false;
        PutOnRack(clothTailor, ITEM_FLAX_TUNIC);
        int rack = StoreAllowing(&townLots[clothTailor], ITEM_FLAX_TUNIC);
        const Stockpile* sp = &stockpiles[rack];
        InitMover(&movers[0], sp->x * CELL_SIZE + CELL_SIZE * 0.5f, sp->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, (Point){sp->x, sp->y, 1}, 200.0f);
        moverCount = 1;
        float arrive = townArrivalGH;
        townArrivalGH = 1000.0f;
        TownHousekeep();
        townArrivalGH = arrive;
        expect(TownHomeOf(0) == clothHome);
        QueueEnd(0);   // not the walk home: it stands at the rack
        int old = movers[0].equippedClothing;
        ClothesSetCondition(old, 0.2f);
        unsigned long tick0 = currentTick;
        gameDeltaTime = TICK_DT;
        currentTick = 0;
        for (int t = 0; t < 4000 && clothesPutOn == 0; t++, currentTick++) { ClothesTick(TICK_DT); NeedsTick(); ProcessFreetimeNeeds(); }
        currentTick = tick0;
        expect(clothesPutOn == 1 && !items[old].active);
        int now = movers[0].equippedClothing;
        expect(now >= 0 && ClothesCondition(now) == 1.0f && items[now].state == ITEM_CARRIED);
        expect(TownLotStock(clothTailor, ITEM_FLAX_TUNIC) == 0);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("without a tailor nobody fetches: the worn clothes stay on") {
        SetupTown();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        TownAddLot(LOT_HOME, 1, 13, 7, 18, 1, NULL);
        ClothesResetAll();
        InitMover(&movers[0], 4.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){4, 11, 1}, 200.0f);
        moverCount = 1;
        TownHousekeep();
        QueueEnd(0);   // not the walk home
        int old = movers[0].equippedClothing;
        ClothesSetCondition(old, 0.2f);
        DropOn(6, 11, ITEM_FLAX_TUNIC, 1);   // lying about: the equip job leaves town people to the racks
        InitJobSystem(moverCount);
        RebuildIdleMoverList();
        expect(WorkGiver_EquipClothing(0) < 0);
        FreeJobSystem();
        unsigned long tick0 = currentTick;
        currentTick = 0;
        ClothesTick(0.01f);
        currentTick = tick0;
        expect(movers[0].equippedClothing == old && !QueueBusy(0));
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a farm with nothing growing and nothing worth sowing is slack: its hands work anywhere till spring") {
        SetupClothesTown();
        int day = dayNumber, perSeason = daysPerSeason;
        daysPerSeason = 7;
        dayNumber = 1;   // spring: flax is sown
        TownHousekeep();
        expect(!townLots[clothFarm].slack);
        dayNumber = 15;  // autumn: too late for flax, nothing on the field
        TownHousekeep();
        expect(townLots[clothFarm].slack);
        FarmCell* fc = &FARM_MUT(16, 15, 1);   // something still growing: its hand stays
        fc->tilled = 1; fc->cropType = CROP_FLAX; fc->growthStage = CROP_STAGE_SPROUTED;
        TownHousekeep();
        expect(!townLots[clothFarm].slack);
        dayNumber = day; daysPerSeason = perSeason;
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a workplace with nobody and work to do takes over the worker of a slack one") {
        SetupTown();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        TownAddRoad(0, 10, 39, 12, 1, NULL);
        TownAddLot(LOT_HOME, 1, 13, 7, 18, 1, NULL);
        int farm = TownAddLot(LOT_FLAX_FARM, 15, 13, 20, 17, 1, NULL);
        int tailor = TownAddLot(LOT_TAILOR, 22, 13, 28, 19, 1, NULL);
        int day = dayNumber, perSeason = daysPerSeason;
        daysPerSeason = 7;
        dayNumber = 1;
        InitMover(&movers[0], 4.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){4, 11, 1}, 200.0f);
        moverCount = 1;
        float arrive = townArrivalGH;
        townArrivalGH = 1000.0f;
        TownHousekeep();
        expect(TownJobOf(0) == farm);   // the first workplace drawn
        int cloth = StoreAllowing(&townLots[tailor], ITEM_FLAX_FIBER);
        const Stockpile* sp = &stockpiles[cloth];
        int f = SpawnItem(sp->x * CELL_SIZE + CELL_SIZE * 0.5f, sp->y * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, ITEM_FLAX_FIBER);
        items[f].stackCount = 6;
        PlaceItemInStockpile(cloth, sp->x, sp->y, f);
        TownHousekeep();
        expect(TownJobOf(0) == farm);   // spring: the farm has work, the tailor waits
        dayNumber = 15;
        TownHousekeep();
        expect(townLots[farm].slack && TownJobOf(0) == tailor);   // autumn: off to the tailor
        dayNumber = 1;
        TownHousekeep();
        expect(TownJobOf(0) == tailor);   // the tailor isn't slack: nobody moves back
        townArrivalGH = arrive;
        dayNumber = day; daysPerSeason = perSeason;
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
    it("a clothes town survives a save and load (v146): the lots, their bills and stores, the wear on a worn tunic") {
        SetupClothesTown();
        InitMover(&movers[0], 4.5f * CELL_SIZE, 11.5f * CELL_SIZE, 1.0f, (Point){4, 11, 1}, 200.0f);
        moverCount = 1;
        TownHousekeep();
        ClothesSetCondition(movers[0].equippedClothing, 0.37f);
        PutOnRack(clothTailor, ITEM_LEATHER_VEST);
        int tailorStores = townLots[clothTailor].storeCount;
        expect(SaveWorld("/tmp/test_town_clothes.bin"));
        ClearMovers(); ClearItems(); ClearStockpiles(); ClearWorkshops(); ClearTown();
        expect(LoadWorld("/tmp/test_town_clothes.bin"));
        expect(townLots[clothTailor].kind == LOT_TAILOR && townLots[clothFarm].kind == LOT_FLAX_FARM);
        expect(townLots[clothTailor].storeCount == tailorStores && TownFarmCrop(clothFarm) == CROP_FLAX);
        expect(WorkshopOfType(&townLots[clothTailor], WORKSHOP_LOOM, 0) >= 0 && WorkshopOfType(&townLots[clothTailor], WORKSHOP_TAILOR, 0) >= 0);
        int c = movers[0].equippedClothing;
        expect(c >= 0 && fabsf(ClothesCondition(c) - 0.37f) < 1e-4f);
        expect(TownLotStock(clothTailor, ITEM_LEATHER_VEST) == 1);
        TownHousekeep();
        expect(TAILOR_BILL(&townLots[clothTailor], ITEM_FLAX_TUNIC)->targetCount == townClothesTarget);
        TownRemoveLotsIn(0, 0, TW - 1, TW - 1, 1);
    }
}

int main(int argc, char* argv[]) {
    test_verbose = c89spec_parse_args(argc, argv);
    if (!test_verbose) SetTraceLogLevel(LOG_NONE);
    test(town_roads);
    test(town_lots);
    test(town_residents);
    test(town_bakery);
    test(town_jobs);
    test(town_bill_counts_output);
    test(town_grain);
    test(town_compost);
    test(town_waste);
    test(town_inspector);
    test(town_amenities);
    test(town_shoes);
    test(town_brewery);
    test(town_glass_kiln);
    test(town_kegs);
    test(town_clothes);
    return summary();
}
