// test_describe.c - Entity descriptions (src/core/describe.c): labels, tones, levels
#include "../vendor/c89spec.h"
#include "../vendor/raylib.h"
#include "../src/game_state.h"
#include "../src/world/grid.h"
#include "../src/entities/mover.h"
#include "../src/entities/items.h"
#include "../src/entities/jobs.h"
#include "../src/simulation/balance.h"
#include "../src/simulation/mood.h"
#include "../src/simulation/temperature.h"
#include "../src/entities/animals.h"
#include "../src/entities/workshops.h"
#include "../src/entities/tool_quality.h"
#include "../src/world/designations.h"
#include "../src/world/construction.h"
#include "../src/world/material.h"
#include "../src/simulation/water.h"
#include "../src/core/describe.h"
#include "../src/core/selection.h"
#include "../src/entities/stockpiles.h"
#include "test_helpers.h"
#include <string.h>

static bool test_verbose = false;

static void SetupFlat(void) {
    InitTestGrid(10, 10);
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 10; x++) {
            GRID(x, y, 0) = CELL_WALL;
            GRID(x, y, 1) = CELL_AIR;
        }
    ClearMovers();
    ClearItems();
    ClearJobs();
    InitBalance();
    bladderEnabled = false;
    moodEnabled = true;
}

static int SpawnTestMover(void) {
    int idx = moverCount++;
    Point goal = {3, 3, 1};
    InitMover(&movers[idx], 3 * CELL_SIZE + CELL_SIZE * 0.5f, 3 * CELL_SIZE + CELL_SIZE * 0.5f, 1.0f, goal, 100.0f);
    return idx;
}

// Line that starts with `prefix`, or NULL
static const DescLine* FindLine(const DescLines* d, const char* prefix) {
    for (int i = 0; i < d->count; i++)
        if (strncmp(d->lines[i].text, prefix, strlen(prefix)) == 0) return &d->lines[i];
    return NULL;
}

static void Dump(const DescLines* d) {
    if (!test_verbose) return;
    for (int i = 0; i < d->count; i++) printf("    [%d] %s\n", d->lines[i].tone, d->lines[i].text);
}

describe(need_labels) {
    it("names the four hunger levels with rising urgency") {
        DescTone t;
        expect(strcmp(HungerLabel(0.9f, &t), "Full") == 0 && t == DESC_GOOD);
        expect(strcmp(HungerLabel(0.4f, &t), "Peckish") == 0 && t == DESC_MILD);
        expect(strcmp(HungerLabel(0.2f, &t), "Hungry") == 0 && t == DESC_WARN);
        expect(strcmp(HungerLabel(0.05f, &t), "Starving") == 0 && t == DESC_BAD);
    }

    it("uses the same thresholds for thirst, bladder and energy") {
        DescTone t;
        expect(strcmp(ThirstLabel(0.2f, &t), "Thirsty") == 0 && t == DESC_WARN);
        expect(strcmp(BladderLabel(0.05f, &t), "Desperate") == 0 && t == DESC_BAD);
        expect(strcmp(EnergyLabel(0.4f, &t), "Drowsy") == 0 && t == DESC_MILD);
    }

    it("reads body temperature against the balance thresholds") {
        InitBalance();
        DescTone t;
        expect(strcmp(BodyTempLabel(37.0f, &t), "Normal") == 0 && t == DESC_GOOD);
        expect(strcmp(BodyTempLabel(balance.severeColdThreshold - 1.0f, &t), "Hypothermic") == 0 && t == DESC_COLD);
    }
}

describe(describe_mover) {
    it("describes needs with label and tone") {
        SetupFlat();
        int m = SpawnTestMover();
        movers[m].hunger = 0.2f;
        DescLines d;
        DescribeMover(m, DESC_PLAYER, &d);
        Dump(&d);
        const DescLine* h = FindLine(&d, "Hunger: 20% (Hungry)");
        expect(h != NULL);
        if (h) expect(h->tone == DESC_WARN);
        expect(FindLine(&d, "Now: Idle") != NULL);   // the plan (plan.h); "Job:" is debug-only now
    }

    it("keeps path and position out of the player view") {
        SetupFlat();
        int m = SpawnTestMover();
        DescLines player, debug;
        DescribeMover(m, DESC_PLAYER, &player);
        DescribeMover(m, DESC_DEBUG, &debug);
        expect(FindLine(&player, "Pos:") == NULL);
        expect(FindLine(&player, "Path:") == NULL);
        expect(FindLine(&debug, "Pos:") != NULL);
        expect(FindLine(&debug, "Path:") != NULL);
        expect(debug.count > player.count);
    }

    it("shows bladder only when bladder needs are on") {
        SetupFlat();
        int m = SpawnTestMover();
        DescLines d;
        DescribeMover(m, DESC_PLAYER, &d);
        expect(FindLine(&d, "Bladder:") == NULL);
        bladderEnabled = true;
        DescribeMover(m, DESC_PLAYER, &d);
        expect(FindLine(&d, "Bladder:") != NULL);
        bladderEnabled = false;
    }

    it("lays a person out as a card: who, need bars, plan, and only what there is") {
        SetupFlat();
        int m = SpawnTestMover();
        movers[m].thirst = 0.2f;
        static DescMoverCard c;
        DescribeMoverCard(m, &c);
        expect(c.title.text[0] != 0);
        expect(c.mood.text[0] != 0);                 // mood is on in SetupFlat
        expect(c.barCount >= 4);                     // food, drink, energy, body (no bladder)
        const DescBar* drink = NULL;
        for (int i = 0; i < c.barCount; i++) if (strcmp(c.bars[i].label, "Drink") == 0) drink = &c.bars[i];
        expect(drink != NULL);
        if (drink) {
            expect(drink->tone == DESC_WARN);
            expect(strcmp(drink->word, "Thirsty") == 0);
            expect(strncmp(drink->detail, "Thirst: 20% (Thirsty)", 21) == 0);   // the tooltip = the text view's line
        }
        expect(FindLine(&c.plan, "Now: Idle") != NULL);
        // the tabs: each says something, no empty "none" lines, nothing the bars or the plan say
        for (int t = 0; t < DESC_CARD_TAB_COUNT; t++) {
            expect(c.tabs[t].count > 0);
            for (int i = 0; i < c.tabs[t].count; i++) {
                if (test_verbose) printf("    tab %d: %s\n", t, c.tabs[t].lines[i].text);
                expect(strstr(c.tabs[t].lines[i].text, "none") == NULL);
                expect(strstr(c.tabs[t].lines[i].text, "free") == NULL);
                expect(strncmp(c.tabs[t].lines[i].text, "Thirst", 6) != 0);
                expect(strncmp(c.tabs[t].lines[i].text, "Now:", 4) != 0);
            }
        }
        expect(strcmp(c.tabs[DESC_CARD_GEAR].lines[0].text, "Empty-handed") == 0);
        DescribeMoverCard(-1, &c);
        expect(c.title.text[0] == 0 && c.barCount == 0);
    }

    it("returns no lines for an inactive or out-of-range mover") {
        SetupFlat();
        DescLines d;
        DescribeMover(0, DESC_DEBUG, &d);
        expect(d.count == 0);
        DescribeMover(-1, DESC_DEBUG, &d);
        expect(d.count == 0);
    }
}

describe(describe_cell) {
    it("titles the cell and reports its temperature") {
        SetupFlat();
        gameMode = GAME_MODE_SANDBOX;   // everything explored
        InitTemperature();
        DescLines d;
        DescribeCell(4, 4, 1, &d);
        Dump(&d);
        expect(d.count > 0);
        if (d.count > 0) {
            expect(strcmp(d.lines[0].text, "Cell (4, 4, z1)") == 0);
            expect(d.lines[0].tone == DESC_TITLE);
        }
        expect(FindLine(&d, "Temp:") != NULL);
        expect(FindLine(&d, "Insulation:") != NULL);
    }

    it("marks a heat source in red tone") {
        SetupFlat();
        gameMode = GAME_MODE_SANDBOX;
        InitTemperature();
        SetHeatSource(4, 4, 1, true);
        DescLines d;
        DescribeCell(4, 4, 1, &d);
        const DescLine* h = FindLine(&d, "HEAT SOURCE");
        expect(h != NULL);
        if (h) expect(h->tone == DESC_BAD);
    }

    it("says only Unexplored under fog of war") {
        SetupFlat();
        gameMode = GAME_MODE_SURVIVAL;
        CLEAR_GRID_LAYER(unexploredGrid, 1);   // all unexplored
        DescLines d;
        DescribeCell(4, 4, 1, &d);
        expect(d.count == 1);
        if (d.count == 1) expect(strcmp(d.lines[0].text, "Unexplored") == 0);
        gameMode = GAME_MODE_SANDBOX;
    }

    it("returns nothing outside the map") {
        SetupFlat();
        DescLines d;
        DescribeCell(-1, 0, 0, &d);
        expect(d.count == 0);
        DescribeCell(0, 0, 99, &d);
        expect(d.count == 0);
    }
}

describe(describe_items_and_animals) {
    it("counts units on a cell and lists each item") {
        SetupFlat();
        float px = 4 * CELL_SIZE + CELL_SIZE * 0.5f, py = 4 * CELL_SIZE + CELL_SIZE * 0.5f;
        int a = SpawnItem(px, py, 1.0f, ITEM_ROCK);
        int b = SpawnItem(px, py, 1.0f, ITEM_STICKS);
        expect(a >= 0 && b >= 0);
        if (a < 0 || b < 0) return;
        items[b].stackCount = 3;
        int idx[2] = {a, b};
        DescLines d;
        DescribeItemsAt(idx, 2, 4, 4, &d);
        Dump(&d);
        expect(d.count == 3);
        expect(FindLine(&d, "Cell (4,4): 4 units") != NULL);
    }

    it("tints rotten food") {
        SetupFlat();
        int f = SpawnItem(CELL_SIZE * 2.5f, CELL_SIZE * 2.5f, 1.0f, ITEM_BERRIES);
        expect(f >= 0);
        if (f < 0) return;
        items[f].condition = CONDITION_ROTTEN;
        DescLines d = {0};
        DescribeItemLine(f, &d);
        expect(d.count == 1);
        if (d.count == 1) {
            expect(strstr(d.lines[0].text, "Rotten") != NULL);
            expect(d.lines[0].tone == DESC_SOFT_BAD);
        }
    }

    it("returns nothing for an inactive animal") {
        SetupFlat();
        DescLines d;
        DescribeAnimal(0, &d);
        expect(d.count == 0);
    }
}

describe(stockpile_card) {
    it("says how full a stockpile is and that it is empty") {
        SetupFlat();
        ClearStockpiles();
        int sp = CreateStockpile(2, 2, 1, 3, 2);
        DescStockpileCard c;
        DescribeStockpileCard(sp, &c);
        expect(c.cells == 6);
        expect(c.used == 0);
        expect(c.capacity == 6 * stockpiles[sp].maxStackSize);
        expect(strcmp(c.holds.text, "Empty") == 0);
        DescribeStockpileCard(-1, &c);
        expect(c.title.text[0] == 0);
    }

    it("sets filters from a preset and knows which preset they match") {
        SetupFlat();
        ClearStockpiles();
        int sp = CreateStockpile(2, 2, 1, 3, 2);
        StockpileApplyPreset(sp, SP_PRESET_FOOD);
        expect(stockpiles[sp].allowedTypes[ITEM_BERRIES]);   // edible, though its kind is Plant
        expect(stockpiles[sp].allowedTypes[ITEM_BREAD]);     // edible, kind Farm
        expect(!stockpiles[sp].allowedTypes[ITEM_ROCK]);
        expect(StockpileMatchesPreset(sp, SP_PRESET_FOOD));
        expect(!StockpileMatchesPreset(sp, SP_PRESET_EVERYTHING));
        StockpileApplyPreset(sp, SP_PRESET_BUILDING);
        expect(stockpiles[sp].allowedTypes[ITEM_BLOCKS]);
        expect(!stockpiles[sp].allowedTypes[ITEM_BREAD]);
        StockpileApplyPreset(sp, SP_PRESET_NOTHING);
        expect(StockpileMatchesPreset(sp, SP_PRESET_NOTHING));
        expect(!stockpiles[sp].allowedTypes[ITEM_RED]);      // debug items never come from a preset
        StockpileApplyPreset(sp, SP_PRESET_EVERYTHING);
        expect(StockpileMatchesPreset(sp, SP_PRESET_EVERYTHING));
        expect(!stockpiles[sp].allowedTypes[ITEM_RED]);        ClearStockpiles();
    }
}

describe(workshop_card) {
    it("says what a workshop is doing and counts a bill") {
        SetupFlat();
        ClearWorkshops();
        int ws = CreateWorkshop(5, 5, 1, WORKSHOP_STONECUTTER);
        expect(ws >= 0);
        if (ws < 0) return;
        static DescWorkshopCard c;
        DescribeWorkshopCard(ws, &c);
        expect(strcmp(c.title.text, "Workshop") != 0 && c.title.text[0] != 0);
        expect(strncmp(c.status.text, "Idle", 4) == 0);   // no bills yet
        expect(c.billCount == 0);
        expect(c.progress < 0.0f);
        expect(strcmp(c.links.text, "Takes from any stockpile") == 0);

        WorkshopAddBill(ws, 0);
        DescribeWorkshopCard(ws, &c);
        expect(c.billCount == 1);
        expect(c.bills[0].count.text[0] == 0);           // forever: no count
        WorkshopSetBillMode(ws, 0, BILL_DO_X_TIMES);
        expect(workshops[ws].bills[0].targetCount == 5);
        DescribeWorkshopCard(ws, &c);
        expect(strcmp(c.bills[0].count.text, "0/5") == 0);
        WorkshopToggleBillPause(ws, 0);
        DescribeWorkshopCard(ws, &c);
        expect(strcmp(c.bills[0].paused.text, "Paused") == 0);
        DescribeWorkshopCard(-1, &c);
        expect(c.title.text[0] == 0);
        ClearWorkshops();   // leave the map clear for the next tests
    }
}

describe(describe_world_things) {
    it("names every designation kind") {
        for (int t = DESIGNATION_NONE + 1; t < DESIGNATION_TYPE_COUNT; t++) {
            if (strcmp(DesignationDisplayName(t), "Unknown") == 0) printf("  no name for designation %d\n", t);
            expect(strcmp(DesignationDisplayName(t), "Unknown") != 0);
        }
    }

    it("describes a mining designation waiting for a miner") {
        SetupFlat();
        gameMode = GAME_MODE_SANDBOX;
        InitDesignations();
        GRID(5, 5, 1) = CELL_WALL;
        SetWallMaterial(5, 5, 1, MAT_GRANITE);
        toolRequirementsEnabled = false;
        expect(DesignateMine(5, 5, 1));
        DescLines d;
        DescribeDesignation(5, 5, 1, &d);
        Dump(&d);
        expect(d.count >= 3);
        if (d.count > 0) expect(strncmp(d.lines[0].text, "Mining (5,5,1)", 14) == 0);
        const DescLine* w = FindLine(&d, "Waiting for Miner");
        expect(w != NULL);
        if (w) expect(w->tone == DESC_MUTED);
        DescribeDesignation(6, 6, 1, &d);   // no designation there
        expect(d.count == 0);
    }

    it("describes water only where there is some") {
        SetupFlat();
        gameMode = GAME_MODE_SANDBOX;
        InitWater();
        DescLines d;
        DescribeWater(3, 3, 1, &d);
        expect(d.count == 0);
        SetWaterLevel(3, 3, 1, 5);
        DescribeWater(3, 3, 1, &d);
        Dump(&d);
        expect(FindLine(&d, "Level: 5/7") != NULL);
    }

    it("shows a new workshop blueprint as awaiting materials") {
        SetupFlat();
        InitDesignations();
        int bp = CreateWorkshopBlueprint(2, 2, 1, GetConstructionRecipeForWorkshopType(WORKSHOP_CAMPFIRE));
        expect(bp >= 0);
        if (bp < 0) return;
        DescLines d;
        DescribeBlueprint(bp, &d);
        Dump(&d);
        const DescLine* s = FindLine(&d, "Status: Awaiting materials");
        expect(s != NULL);
        if (s) expect(s->tone == DESC_WARN);
        expect(FindLine(&d, "Waiting for hauler") != NULL);
    }

    it("returns nothing for an unknown station") {
        DescLines d;
        DescribeStation(-1, &d);
        expect(d.count == 0);
    }
}

// Selection (src/core/selection.c): what a click picks and keeps
describe(click_selection) {
    it("picks the mover under the click, else nothing") {
        SetupFlat();
        int m = SpawnTestMover();   // centered in cell (3,3), z1
        Selection s = PickSelectionAt(3 * CELL_SIZE + CELL_SIZE * 0.5f, 3 * CELL_SIZE + CELL_SIZE * 0.5f, 1);
        expect(s.kind == SEL_MOVER && s.idx == m);
        s = PickSelectionAt(8 * CELL_SIZE, 8 * CELL_SIZE, 1);
        expect(s.kind == SEL_NONE);
        s = PickSelectionAt(3 * CELL_SIZE + CELL_SIZE * 0.5f, 3 * CELL_SIZE + CELL_SIZE * 0.5f, 2);   // other level
        expect(s.kind == SEL_NONE);
    }

    it("picks a blueprint by its cell") {
        SetupFlat();
        InitDesignations();
        int bp = CreateWorkshopBlueprint(6, 6, 1, GetConstructionRecipeForWorkshopType(WORKSHOP_CAMPFIRE));
        expect(bp >= 0);
        Selection s = PickSelectionAt(6 * CELL_SIZE + 2, 6 * CELL_SIZE + 2, 1);
        expect(s.kind == SEL_BLUEPRINT && s.idx == bp);
    }

    it("clears itself when the selected mover is gone") {
        SetupFlat();
        int m = SpawnTestMover();
        Select(SEL_MOVER, m);
        expect(SelectionValid());
        movers[m].active = false;
        expect(!SelectionValid());
        expect(selection.kind == SEL_NONE);
    }

    it("picks a workshop anywhere on its footprint") {
        SetupFlat();
        ClearWorkshops();
        int ws = CreateWorkshop(5, 5, 1, WORKSHOP_STONECUTTER);
        expect(ws >= 0);
        if (ws < 0) return;
        int w = workshops[ws].width, h = workshops[ws].height;
        Selection s = PickSelectionAt((5 + w - 1) * CELL_SIZE + 2, (5 + h - 1) * CELL_SIZE + 2, 1);
        expect(s.kind == SEL_WORKSHOP && s.idx == ws);
        Select(s.kind, s.idx);
        expect(SelectionValid());
    }

    it("edits bills through the shared workshop actions") {
        SetupFlat();
        ClearWorkshops();
        int ws = CreateWorkshop(5, 5, 1, WORKSHOP_STONECUTTER);
        expect(ws >= 0);
        if (ws < 0) return;
        WorkshopAddBill(ws, 0);
        expect(workshops[ws].billCount == 1);
        expect(workshops[ws].bills[0].mode == BILL_DO_FOREVER);
        WorkshopCycleBillMode(ws, 0);                  // forever -> X times
        expect(workshops[ws].bills[0].mode == BILL_DO_X_TIMES);
        expect(workshops[ws].bills[0].targetCount == 5);
        WorkshopAdjustBillTarget(ws, 0, -10);          // clamps at 1
        expect(workshops[ws].bills[0].targetCount == 1);
        WorkshopAdjustBillTarget(ws, 0, 2);
        expect(workshops[ws].bills[0].targetCount == 3);
        WorkshopToggleBillPause(ws, 0);
        expect(workshops[ws].bills[0].suspended);
        DescLines d = {0};
        DescribeWorkshopBill(ws, 0, false, &d);
        expect(d.count >= 1);
        if (d.count >= 1) expect(strstr(d.lines[0].text, "[PAUSED]") != NULL && d.lines[0].tone == DESC_BAD);
        WorkshopRemoveBill(ws, 0);
        expect(workshops[ws].billCount == 0);
        WorkshopToggleDeconstruct(ws);
        expect(workshops[ws].markedForDeconstruct);
        WorkshopToggleDeconstruct(ws);
        expect(!workshops[ws].markedForDeconstruct);
    }

    it("describes a waiting compost pile's bill (its input is a kind, not an item type)") {
        int ws = CreateWorkshop(10, 10, 1, WORKSHOP_COMPOST_PILE);
        expect(ws >= 0);
        if (ws < 0) return;
        WorkshopAddBill(ws, 0);
        DescLines d = {0};
        DescribeWorkshopBill(ws, 0, false, &d);   // crashed: strncat of a NULL item name
        expect(d.count == 2 && strstr(d.lines[1].text, "Compostables") != NULL);
        DeleteWorkshop(ws);
    }

    it("picks a stockpile and edits it through the shared stockpile actions") {
        SetupFlat();
        ClearStockpiles();
        int sp = CreateStockpile(2, 6, 1, 3, 2);
        expect(sp >= 0);
        if (sp < 0) return;
        Selection s = PickSelectionAt(4 * CELL_SIZE + 2, 7 * CELL_SIZE + 2, 1);
        expect(s.kind == SEL_STOCKPILE && s.idx == sp);

        stockpiles[sp].priority = 5;
        StockpileAdjustPriority(sp, 10);
        expect(stockpiles[sp].priority == 9);
        StockpileAdjustPriority(sp, -20);
        expect(stockpiles[sp].priority == 1);

        int before = stockpiles[sp].maxStackSize;
        StockpileAdjustStackSize(sp, -1);
        expect(stockpiles[sp].maxStackSize == before - 1);
        StockpileAdjustStackSize(sp, 99);              // out of range: unchanged
        expect(stockpiles[sp].maxStackSize == before - 1);

        // Category: all on, then all off
        int cat = STOCKPILE_FILTERS[0].category, on, total;
        StockpileToggleAll(sp);                        // whatever it was: flip to one state
        StockpileToggleAll(sp);
        for (int i = 0; i < ITEM_TYPE_COUNT; i++) stockpiles[sp].allowedTypes[i] = false;
        StockpileToggleCategory(sp, cat);
        StockpileCategoryCounts(sp, cat, &on, &total);
        expect(total > 0 && on == total);
        StockpileToggleCategory(sp, cat);
        StockpileCategoryCounts(sp, cat, &on, &total);
        expect(on == 0);

        // A wood type switches its item on too
        if (STOCKPILE_MATERIAL_FILTER_COUNT > 0) {
            const StockpileMaterialFilterDef* mf = &STOCKPILE_MATERIAL_FILTERS[0];
            stockpiles[sp].allowedMaterials[mf->material] = false;
            stockpiles[sp].allowedTypes[mf->parentItem] = false;
            StockpileToggleMaterial(sp, 0);
            expect(stockpiles[sp].allowedMaterials[mf->material]);
            expect(stockpiles[sp].allowedTypes[mf->parentItem]);
        }

        DescLines d;
        DescribeStockpile(sp, &d);
        Dump(&d);
        expect(FindLine(&d, "Priority: 1") != NULL);
        expect(FindLine(&d, "Fill: [") != NULL);
    }

    it("drafts and undrafts a mover") {
        SetupFlat();
        int m = SpawnTestMover();
        expect(!movers[m].isDrafted);
        ToggleMoverDraft(m);
        expect(movers[m].isDrafted);
        ToggleMoverDraft(m);
        expect(!movers[m].isDrafted);
    }
}

int main(int argc, char* argv[]) {
    test_verbose = c89spec_parse_args(argc, argv);
    if (!test_verbose) SetTraceLogLevel(LOG_NONE);
    test(need_labels);
    test(describe_mover);
    test(stockpile_card);
    test(workshop_card);
    test(describe_cell);
    test(describe_items_and_animals);
    test(describe_world_things);
    test(click_selection);
    return summary();
}
