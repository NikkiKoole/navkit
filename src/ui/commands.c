// commands.c - the command table and what each command does (see commands.h)
// Moved here from console.c's Cmd_* functions (behaviour kept) and from the dev sidebar's
// hand-written buttons (ui_panels.c), which now run these rows.
#include "commands.h"
#include "../entities/social.h"
#include "../entities/shoes.h"
#include "../entities/clothes.h"
#include "../entities/bottles.h"
#include "find.h"
#include "console.h"
#include "../game_state.h"
#include "../../shared/ui.h"
#include "../entities/items.h"
#include "../entities/item_defs.h"
#include "../entities/animals.h"
#include "../entities/stockpiles.h"
#include "../entities/throwing.h"
#include "../entities/visit.h"
#include "../world/cell_defs.h"
#include "../simulation/water.h"
#include "../simulation/fire.h"
#include "../simulation/smoke.h"
#include "../simulation/steam.h"
#include "../simulation/temperature.h"
#include "../simulation/groundwear.h"
#include "../simulation/lighting.h"
#include "../simulation/weather.h"
#include "../simulation/floordirt.h"
#include "../simulation/explosion.h"
#include "../simulation/vapour.h"
#include "../world/support.h"
#include "../core/time.h"
#include "../core/sim_manager.h"
#include "../world/designations.h"
#include "../core/scenarios.h"
#include "../core/games.h"
#include "../core/input_mode.h"
#include "../core/selection.h"
#include "../entities/money.h"
#include "../core/state_audit.h"
#include "../core/event_log.h"
#include "../simulation/plants.h"
#include "../simulation/farming.h"
#include "../simulation/balance.h"
#include "../world/pathfinding.h"
#include <stdlib.h>
#include <time.h>
#include <stdio.h>
#include "../entities/town.h"
#include "../entities/widetrack.h"
#include "../entities/action_queue.h"
#include "../world/pipes.h"
#include "../world/pumps.h"
#include "../world/mechanisms.h"
#include <stdarg.h>
#include <string.h>
#include <strings.h>

void SpawnMoversDemo(int count);   // main.c
void AddMoversDemo(int count);     // main.c
void SpawnAgents(int count);       // main.c
void RepathAgents(void);           // main.c
void SpawnStockpileWithFilters(bool allowRed, bool allowGreen, bool allowBlue);   // main.c
void TriggerScreenShake(float intensity, float duration);                         // main.c
void PlayTestCutscene(void);       // ui/cutscene.c
bool SaveWorld(const char* filename);
bool LoadWorld(const char* filename);

// Feedback: always in the console log; on screen too when the console is closed (a sidebar
// button pressed, a command run from elsewhere)
__attribute__((format(printf, 2, 3)))
static void Say(Color color, const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    Console_Print(buf, color);
    if (!Console_IsOpen()) AddMessage(buf, color);
}

// ---- name lists from other tables ----
static int TerrainNameCount(void) { return terrainCount; }
static const char* TerrainNameAt(int i) { return terrainNames[i]; }
static int ScenarioNameCount(void) { return ScenarioCount(); }
static const char* ScenarioNameAt(int i) { return ScenarioAt(i)->name; }
static int GameNameCount(void) { return GameCount(); }
static const char* GameNameAt(int i) { return GameAt(i)->name; }

// ---- here: the place commands act on ----
static struct { bool set; int x, y, z; } here;
void CommandSetHere(int x, int y, int z) { here.set = true; here.x = x; here.y = y; here.z = z; }
void CommandClearHere(void) { here.set = false; }
bool CommandHere(int* x, int* y, int* z) {
    if (here.set) { *x = here.x; *y = here.y; *z = here.z; }
    else {
        Vector2 g = ScreenToGrid(GetMousePosition());
        *x = (int)g.x; *y = (int)g.y; *z = currentViewZ;
    }
    return *x >= 0 && *x < gridWidth && *y >= 0 && *y < gridHeight && *z >= 0 && *z < gridDepth;
}

// ---- spawn <count> <item> ----
static void RunSpawn(const CmdValue* v) {
    int count = v[0].i;
    ItemType type = (ItemType)v[1].i;
    int mx, my, mz;
    if (!CommandHere(&mx, &my, &mz)) {
        Say(YELLOW, "Mouse position out of bounds");
        return;
    }
    int spawned = 0;
    uint8_t mat = DefaultMaterialForItemType(type);
    for (int i = 0; i < count; i++) {
        // The nearest walkable cell within 2 of the mouse, this level or one down
        int bestX = mx, bestY = my, bestZ = mz;
        float bestDist = 9999.0f;
        for (int dz = 0; dz >= -1 && dz + mz >= 0; dz--) {
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) {
                    int tx = mx + dx, ty = my + dy, tz = mz + dz;
                    if (tx < 0 || tx >= gridWidth || ty < 0 || ty >= gridHeight || tz < 0 || tz >= gridDepth) continue;
                    if (!IsCellWalkableAt(tz, ty, tx)) continue;
                    float dist = (float)(dx * dx + dy * dy + dz * dz);
                    if (dist < bestDist) { bestDist = dist; bestX = tx; bestY = ty; bestZ = tz; }
                }
            if (bestDist < 9999.0f) break;
        }
        if (bestDist < 9999.0f) {
            SpawnItemWithMaterial(bestX * CELL_SIZE + CELL_SIZE * 0.5f, bestY * CELL_SIZE + CELL_SIZE * 0.5f,
                                  (float)bestZ, type, mat);
            spawned++;
        }
    }
    Say(GREEN, "Spawned %d %s at %d,%d,%d", spawned, itemDefs[type].name, mx, my, mz);
}

// ---- clear <what> ----
static const char* const clearChoices[] = { "items", "movers", "fire", "smoke", "steam", "water", "temp",
                                            "wear", "lights", "animals", "stockpiles", "all" };
static void RunClear(const CmdValue* v) {
    switch (v[0].choice) {
        case 0: ClearItems(); Say(GREEN, "Cleared all items"); break;
        case 1: ClearMovers(); Say(GREEN, "Cleared all movers"); break;
        case 2: ClearFire(); Say(GREEN, "Cleared fire"); break;
        case 3: ClearSmoke(); Say(GREEN, "Cleared smoke"); break;
        case 4: ClearSteam(); Say(GREEN, "Cleared steam"); break;
        case 5: ClearWater(); Say(GREEN, "Cleared water"); break;
        case 6: ClearTemperature(); Say(GREEN, "Reset temperature to ambient"); break;
        case 7: ClearGroundWear(); Say(GREEN, "Cleared ground wear"); break;
        case 8: ClearLightSources(); InvalidateLighting(); Say(GREEN, "Cleared light sources"); break;
        case 9: ClearAnimals(); Say(GREEN, "Cleared animals"); break;
        case 10: ClearStockpiles(); Say(GREEN, "Cleared stockpiles"); break;
        case 11:
            ClearWater(); ClearFire(); ClearSmoke(); ClearSteam(); ClearTemperature(); ClearGroundWear();
            ClearLightSources(); InvalidateLighting();
            Say(GREEN, "Cleared all simulation state");
            break;
    }
}

// ---- tp <x> <y> [z] ----
static void RunTp(const CmdValue* v) {
    int x = v[0].i, y = v[1].i, z = v[2].given ? v[2].i : currentViewZ;
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) {
        Say(YELLOW, "Out of bounds: %d,%d,z%d (grid is %dx%dx%d)", x, y, z, gridWidth, gridHeight, gridDepth);
        return;
    }
    offset.x = GetScreenWidth() * 0.5f - (x * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
    offset.y = GetScreenHeight() * 0.5f - (y * CELL_SIZE + CELL_SIZE * 0.5f) * zoom;
    currentViewZ = z;
    Say(GREEN, "Teleported to %d, %d, z%d", x, y, z);
}

// ---- blocked ----
// Movers that want to go somewhere but haven't moved for a while (what the "N movers blocked"
// message counts): number, cell, goal, job, free-time state, seconds without progress
static void RunBlocked(const CmdValue* v) {
    (void)v;
    int n = 0;
    for (int i = 0; i < moverCount; i++) {
        if (!MoverLooksBlocked(i)) continue;
        Mover* m = &movers[i];
        Console_Printf(ORANGE, "#%d at %d,%d,%d goal %d,%d,%d job %d free %d path %d still %.1fs%s",
                       i, (int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), (int)m->z,
                       m->goal.x, m->goal.y, m->goal.z, m->currentJobId, (int)m->freetimeState,
                       m->pathLength, m->timeWithoutProgress, m->needsRepath ? " (repath)" : "");
        n++;
    }
    Say(n ? ORANGE : GREEN, "%d mover%s blocked", n, n == 1 ? "" : "s");
}

// ---- reveal ----
static void RunReveal(const CmdValue* v) {
    (void)v;
    CLEAR_GRID_LAYER(unexploredGrid, 0);
    BuildEntrances();
    BuildGraph();
    Say(GREEN, "Fog of war lifted: everything explored");
}

// ---- town road|home|work x1 y1 x2 y2 | town remove x1 y1 x2 y2 | town list ----
// Town roads and lots (town.c) at the viewed level; the play tools do the same by dragging
static void RunTown(const CmdValue* v) {
    char what[16] = "";
    int x1, y1, x2, y2;
    int n = v[0].s ? sscanf(v[0].s, "%15s %d %d %d %d", what, &x1, &y1, &x2, &y2) : 0;
    int z = currentViewZ;
    if (n >= 1 && strcasecmp(what, "list") == 0) {
        Say(WHITE, "%d roads, %d homes, %d bakeries, %d mills, %d farms", townRoadCount, TownLotCount(LOT_HOME),
            TownLotCount(LOT_WORK), TownLotCount(LOT_MILL), TownLotCount(LOT_FARM));
        char line[512];
        TownSummary(line, sizeof(line));
        Say(WHITE, "%s", line);
        int otherMeals = 0;
        for (int t = 0; t < ITEM_TYPE_COUNT; t++)
            if (t != ITEM_BREAD && t != ITEM_BURGER && t != ITEM_COOKED_MEAT) otherMeals += mealsEaten[t];
        Say(WHITE, "meals eaten: %d bread, %d burgers, %d cooked meat, %d other; meat in town %d cooked, %d raw; burgers %d; cows culled %d",
            mealsEaten[ITEM_BREAD], mealsEaten[ITEM_BURGER], mealsEaten[ITEM_COOKED_MEAT], otherMeals,
            TownTotalStock(ITEM_COOKED_MEAT), TownTotalStock(ITEM_RAW_MEAT), TownTotalStock(ITEM_BURGER), townCulled);
        if (SocialActive()) {   // company (social.h): how the town is doing, and outings to the diner
            float sum = 0.0f; int n = 0, lonely = 0;
            for (int i = 0; i < moverCount; i++) {
                if (!movers[i].active) continue;
                sum += moverSocial[i]; n++;
                lonely += moverSocial[i] < SOCIAL_LONELY;
            }
            float perDay = (n > 0 && dayNumber > 0) ? (float)(socialCompanySeconds / GameHoursToGameSeconds(1.0f)) / n / dayNumber : 0.0f;
            float outPerDay = (n > 0 && dayNumber > 0) ? (float)(socialOutCompanySeconds / GameHoursToGameSeconds(1.0f)) / n / dayNumber : 0.0f;
            float lightPerDay = (n > 0 && dayNumber > 0) ? (float)(socialLightSeconds / GameHoursToGameSeconds(1.0f)) / n / dayNumber : 0.0f;
            Say(WHITE, "social: average %.0f%%, %d of %d lonely; %ld outings for company (%ld asked along, %ld drop-ins), %ld found some; in company %.2f h a day each (%.2f out), light company (work, home) %.2f h",
                n ? 100.0f * sum / n : 0.0f, lonely, n, socialOutings, socialInvites, socialDropIns, socialOutingsMet, perDay, outPerDay, lightPerDay);
        }
        {   // shoes (shoes.h): how worn the town's are, pairs put on, how far people walk
            int n = 0, worn = 0, bare = 0;
            float sum = 0.0f;
            for (int i = 0; i < moverCount; i++) {
                if (!movers[i].active) continue;
                n++; sum += moverShoes[i];
                worn += moverShoes[i] > 0.0f && moverShoes[i] < SHOES_WORN;
                bare += moverShoes[i] <= 0.0f;
            }
            Say(WHITE, "shoes: average %.0f%%, %d worn, %d barefoot of %d; %ld pairs put on, %d on shelves, %d hides, %d leather; walked %.0f cells a day each",
                n ? 100.0f * sum / n : 0.0f, worn, bare, n, shoesBought, TownTotalStock(ITEM_SHOES), TownTotalStock(ITEM_HIDE),
                TownTotalStock(ITEM_LEATHER), (n > 0 && dayNumber > 0) ? shoesCellsWalked / n / dayNumber : 0.0);
        }
        {   // clothes (clothes.h): how worn the town's are, what the flax farms and tailors made
            int n = 0, worn = 0, bare = 0, racks = 0;
            float sum = 0.0f;
            for (int i = 0; i < moverCount; i++) {
                if (!movers[i].active) continue;
                int c = movers[i].equippedClothing;
                bool on = c >= 0 && c < MAX_ITEMS && items[c].active;
                float cond = on ? ClothesCondition(c) : 0.0f;
                n++; sum += cond;
                worn += on && cond < CLOTHES_WORN;
                bare += !on;
            }
            for (int it = 0; it < itemHighWaterMark; it++) {
                if (!items[it].active || !ItemIsClothing(items[it].type) || items[it].state != ITEM_IN_STOCKPILE) continue;
                int lot = TownLotAt((int)(items[it].x / CELL_SIZE), (int)(items[it].y / CELL_SIZE), (int)items[it].z);
                racks += lot >= 0 && townLots[lot].kind == LOT_TAILOR;
            }
            Say(WHITE, "clothes: average %.0f%%, %d threadbare, %d with nothing on of %d; %ld put on from a rack, %ld worn through, %ld worn ones thrown out; %d on racks",
                n ? 100.0f * sum / n : 0.0f, worn, bare, n, clothesPutOn, clothesWornThrough, clothesThrownOut, racks);
            if (TownLotCount(LOT_FLAX_FARM) + TownLotCount(LOT_TAILOR) > 0)
                Say(WHITE, "tailor: %d flax harvests; woven %d linen, sewn %d tunics, %d vests; in town %d flax fibre, %d linen, %d leather (spare: %s)",
                    townFlaxHarvests, TownTailorMade(ITEM_LINEN), TownTailorMade(ITEM_FLAX_TUNIC), TownTailorMade(ITEM_LEATHER_VEST),
                    TownTotalStock(ITEM_FLAX_FIBER), TownTotalStock(ITEM_LINEN), TownTotalStock(ITEM_LEATHER), TownSpareLeather() ? "yes" : "no");
        }
        {   // the brewery (bottles.h): what was brewed and drunk, where the empties are, the town's mood
            int beer = 0, cola = 0, n = 0, inBrewery = 0;
            float mood = 0.0f;
            for (int l = 0; l < townLotHighWater; l++) {
                const TownLot* L = &townLots[l];
                if (!L->active || L->kind != LOT_BREWERY) continue;
                inBrewery += TownLotStock(l, ITEM_EMPTY_BOTTLE);
                for (int k = 0; k < L->wsCount; k++) {
                    const Workshop* w = &workshops[L->ws[k]];
                    if (!w->active || w->type != WORKSHOP_BREWING_VAT || w->billCount == 0) continue;
                    int r = w->bills[0].recipeIdx, made = w->bills[0].completedCount * brewingVatRecipes[r].outputCount;
                    if (brewingVatRecipes[r].outputType == ITEM_COLA) cola += made;
                    else if (brewingVatRecipes[r].outputType == ITEM_BEER) beer += made;
                }
            }
            for (int i = 0; i < moverCount; i++) if (movers[i].active) { mood += movers[i].mood; n++; }
            Say(WHITE, "drinks: brewed %d beer, %d cola; drunk beer %ld (diner %ld, supermarket %ld, elsewhere %ld), cola %ld (%ld, %ld, %ld); in stock %d beer, %d cola",
                beer, cola, bottlesDrunk[0][0] + bottlesDrunk[0][1] + bottlesDrunk[0][2], bottlesDrunk[0][0], bottlesDrunk[0][1], bottlesDrunk[0][2],
                bottlesDrunk[1][0] + bottlesDrunk[1][1] + bottlesDrunk[1][2], bottlesDrunk[1][0], bottlesDrunk[1][1], bottlesDrunk[1][2],
                TownTotalStock(ITEM_BEER), TownTotalStock(ITEM_COLA));
            Say(WHITE, "bottles: %ld empties set down, %ld broken, %ld returned, %d out in town, %d at breweries, %d in town; %d beet harvests, %d beets; mood %.1f%% now, %.1f%% over the run",
                bottlesDropped, bottlesBroken, TownBottlesReturned(), TownBottlesOut(), inBrewery, TownBottlesInTown(), townBeetHarvests,
                TownTotalStock(ITEM_SUGAR_BEET), n ? (mood / n + 1.0f) * 50.0f : 0.0f, (TownMoodAverage() + 1.0f) * 50.0f);
        }
        if (TownLotCount(LOT_WOODLOT) + TownLotCount(LOT_WOODSHOP) + TownKegBreweries() + TownTapDiners() > 0) {   // kegs and cups (town.c, bottles.h)
            Say(WHITE, "wood: felled %d trees, %d logs; sawn %d planks; made %d kegs, %d cups; in town %d logs, %d planks, %d kegs (%d beer, %d cola full), %d cups",
                townTreesFelled, townLogsFelled, TownWoodMade(ITEM_PLANKS), TownWoodMade(ITEM_EMPTY_KEG), TownWoodMade(ITEM_WOODEN_CUP),
                TownTotalStock(ITEM_LOG), TownTotalStock(ITEM_PLANKS), TownKegsInTown(), TownTotalStock(ITEM_BEER_KEG), TownTotalStock(ITEM_COLA_KEG), TownCupsInTown());
            Say(WHITE, "draft: filled %d beer kegs, %d cola kegs; drunk %ld draft beer (diner %ld), %ld draft cola (diner %ld); cups set down %ld, worn %ld; kegs worn %ld; bottles drunk %ld",
                TownKegsFilled(ITEM_BEER_KEG), TownKegsFilled(ITEM_COLA_KEG), draftsDrunk[0][0] + draftsDrunk[0][1] + draftsDrunk[0][2], draftsDrunk[0][0],
                draftsDrunk[1][0] + draftsDrunk[1][1] + draftsDrunk[1][2], draftsDrunk[1][0], cupsDropped, cupsWorn, kegsWorn, BottlesDrunkTotal());
        }
        if (TownLotCount(LOT_GLASS_KILN) + TownLotCount(LOT_PEAT_PIT) + TownLotCount(LOT_SAND_PIT) > 0)   // the glass kiln (town.c)
            Say(WHITE, "glass: dug %d peat, %d sand; kilns made %d charcoal, %d glass, %d bottles; in town %d peat, %d sand, %d charcoal, %d glass",
                townPeatDug, townSandDug, TownKilnMade(ITEM_CHARCOAL), TownKilnMade(ITEM_GLASS), TownKilnMade(ITEM_EMPTY_BOTTLE),
                TownTotalStock(ITEM_PEAT), TownTotalStock(ITEM_SAND), TownTotalStock(ITEM_CHARCOAL), TownTotalStock(ITEM_GLASS));
        for (int i = 0; i < townLotHighWater; i++) {
            const TownLot* L = &townLots[i];
            if (!L->active) continue;
            Say(WHITE, "lot %d: %s %d,%d-%d,%d door %d,%d %s %d; wheat %d flour %d bread %d", i, TownLotKindName(L->kind),
                L->x1, L->y1, L->x2, L->y2, L->doorX, L->doorY, TownIsResidence(L->kind) ? "beds" : "jobs", L->beds,
                TownLotStock(i, ITEM_WHEAT), TownLotStock(i, ITEM_FLOUR), TownLotStock(i, ITEM_BREAD));
            // the stacks of flour and wheat lying there (a bake takes 4 flour from one stack)
            char stacks[160]; int len = 0; stacks[0] = '\0';
            for (int it = 0; it < itemHighWaterMark && len < (int)sizeof(stacks) - 16; it++) {
                const Item* item = &items[it];
                if (!item->active || (item->type != ITEM_FLOUR && item->type != ITEM_WHEAT)) continue;
                int cx = (int)(item->x / CELL_SIZE), cy = (int)(item->y / CELL_SIZE);
                if (cx < L->x1 || cx > L->x2 || cy < L->y1 || cy > L->y2 || (int)item->z != L->z) continue;
                len += snprintf(stacks + len, sizeof(stacks) - len, " %c%d%s", item->type == ITEM_FLOUR ? 'f' : 'w',
                                item->stackCount, item->reservedBy >= 0 ? "r" : "");
            }
            if (len > 0) Say(WHITE, "   stacks:%s", stacks);
            if (TownIsFarm(L->kind)) {   // how the field is doing (compost keeps it up)
                TownFarmStats st = TownFarmStatsOf(i);
                Say(WHITE, "   field: %d cells, %d tilled, fertility %d/255, %d growing, %d ripe, %d weedy; straw %d, compost %d",
                    st.fields, st.tilled, st.tilled ? st.fertilitySum / st.tilled : 0, st.growing, st.ripe, st.heavyWeeds,
                    TownLotStock(i, ITEM_STRAW), TownLotStock(i, ITEM_COMPOST));
            }
        }
        return;
    }
    if (n >= 1 && strcasecmp(what, "days") == 0) {   // the day log: the meat chain averaged per day
        int first = townDayLogCount > TOWN_DAY_LOG ? townDayLogCount - TOWN_DAY_LOG : 0;
        Say(WHITE, "day  herd culled  raw  cooked | kitchen meat bread | shelf  eaten sandw | at diner seated  burgers away | mood   (averages over the day)");
        for (int k = first; k < townDayLogCount; k++) {
            const TownDayRow* r = &townDayLog[k % TOWN_DAY_LOG];
            Say(WHITE, "%3d %5.1f %6d %5.1f %6.1f | %12.1f %5.1f | %5.1f %6d %5d | %8d %6d %13d | %4.1f%%", r->day, r->herd, r->culled, r->rawMeat,
                r->cookedMeat, r->kitchenMeat, r->kitchenBread, r->shelf, r->burgersEaten, r->sandwichesEaten, r->dinerMeals, r->dinerSeated, r->burgersAway,
                (r->mood + 1.0f) * 50.0f);
        }
        return;
    }
    if (n >= 1 && strcasecmp(what, "rotlog") == 0) {   // the last throw-outs of rotten food
        int first = townRotLogCount > TOWN_ROT_LOG ? townRotLogCount - TOWN_ROT_LOG : 0;
        if (townRotLogCount == 0) Say(WHITE, "Nothing rotted yet");
        for (int k = first; k < townRotLogCount; k++) {
            const TownRotEntry* e = &townRotLog[k % TOWN_ROT_LOG];
            Say(WHITE, "day %d %05.2f: %d %s at %d,%d,%d (lot %d %s) %s, %s, %d C", e->day, e->hour, e->count, ItemName(e->type),
                e->x, e->y, e->z, e->lot, TownLotKindName(townLots[e->lot].kind), e->stored ? "stored" : "on the floor",
                e->fridge ? "on a fridge" : "not chilled", e->celsius);
        }
        return;
    }
    if (n >= 3 && strcasecmp(what, "keep") == 0) {   // town keep LOT N: a pasture's herd size (0 = from the grass)
        if (x1 < 0 || x1 >= townLotHighWater || !townLots[x1].active || townLots[x1].kind != LOT_PASTURE) { Say(RED, "lot %d is not a pasture", x1); return; }
        townLots[x1].keep = y1 > 0 ? (y1 < 3 ? 3 : y1) : 0;
        Say(GREEN, "Pasture %d keeps %d head%s", x1, TownPastureKeep(x1), townLots[x1].keep == 0 ? " (from the grass)" : "");
        return;
    }
    if (n < 5) { Say(RED, "usage: town road|home|bakery|mill|farm|granary|barracks|toilets|market|pasture|butcher|diner|dairy|tannery|brewery|beetfarm|peatpit|sandpit|kiln|woodlot|woodshop|flaxfarm|tailor|remove x1 y1 x2 y2, town keep LOT N, town rotlog, town days, or town list"); return; }
    const char* why = NULL;
    if (strcasecmp(what, "road") == 0) {
        if (TownAddRoad(x1, y1, x2, y2, z, &why) < 0) Say(RED, "No road: %s", why);
        else Say(GREEN, "Road %d,%d-%d,%d", x1, y1, x2, y2);
    } else if (strcasecmp(what, "home") == 0 || strcasecmp(what, "work") == 0 || strcasecmp(what, "bakery") == 0
               || strcasecmp(what, "mill") == 0 || strcasecmp(what, "farm") == 0 || strcasecmp(what, "granary") == 0
               || strcasecmp(what, "barracks") == 0 || strcasecmp(what, "toilets") == 0 || strcasecmp(what, "market") == 0
               || strcasecmp(what, "pasture") == 0 || strcasecmp(what, "butcher") == 0 || strcasecmp(what, "diner") == 0
               || strcasecmp(what, "dairy") == 0 || strcasecmp(what, "tannery") == 0 || strcasecmp(what, "brewery") == 0
               || strcasecmp(what, "beetfarm") == 0 || strcasecmp(what, "peatpit") == 0 || strcasecmp(what, "sandpit") == 0
               || strcasecmp(what, "kiln") == 0 || strcasecmp(what, "woodlot") == 0 || strcasecmp(what, "woodshop") == 0
               || strcasecmp(what, "flaxfarm") == 0 || strcasecmp(what, "tailor") == 0) {
        LotKind k = strcasecmp(what, "home") == 0 ? LOT_HOME : strcasecmp(what, "mill") == 0 ? LOT_MILL
                  : strcasecmp(what, "farm") == 0 ? LOT_FARM : strcasecmp(what, "granary") == 0 ? LOT_GRANARY
                  : strcasecmp(what, "barracks") == 0 ? LOT_BARRACKS : strcasecmp(what, "toilets") == 0 ? LOT_TOILETS
                  : strcasecmp(what, "market") == 0 ? LOT_MARKET : strcasecmp(what, "pasture") == 0 ? LOT_PASTURE
                  : strcasecmp(what, "butcher") == 0 ? LOT_BUTCHER : strcasecmp(what, "diner") == 0 ? LOT_DINER
                  : strcasecmp(what, "dairy") == 0 ? LOT_DAIRY : strcasecmp(what, "tannery") == 0 ? LOT_TANNERY
                  : strcasecmp(what, "brewery") == 0 ? LOT_BREWERY : strcasecmp(what, "beetfarm") == 0 ? LOT_BEET_FARM
                  : strcasecmp(what, "peatpit") == 0 ? LOT_PEAT_PIT : strcasecmp(what, "sandpit") == 0 ? LOT_SAND_PIT
                  : strcasecmp(what, "kiln") == 0 ? LOT_GLASS_KILN : strcasecmp(what, "woodlot") == 0 ? LOT_WOODLOT
                  : strcasecmp(what, "woodshop") == 0 ? LOT_WOODSHOP : strcasecmp(what, "flaxfarm") == 0 ? LOT_FLAX_FARM
                  : strcasecmp(what, "tailor") == 0 ? LOT_TAILOR : LOT_WORK;
        int lot = TownAddLot(k, x1, y1, x2, y2, z, &why);
        if (lot < 0) Say(RED, "No %s lot: %s", what, why);
        else Say(GREEN, "%s lot %d: %d %s", TownLotKindName(k), lot, townLots[lot].beds, TownIsResidence(k) ? "beds" : "jobs");
    } else if (strcasecmp(what, "remove") == 0) {
        int lots = TownRemoveLotsIn(x1, y1, x2, y2, z), roads = TownRemoveRoadsIn(x1, y1, x2, y2, z);
        Say(ORANGE, "Removed %d lots, %d roads", lots, roads);
    } else {
        Say(RED, "town: road, home, bakery, mill, farm, granary, barracks, toilets, market, pasture, remove or list");
        return;
    }
    BuildEntrances();
    BuildGraph();
}

// ---- rain [light|medium|heavy|stop|1-100] ----
static const char* const rainChoices[] = { "light", "medium", "heavy", "stop" };
static void RunRain(const CmdValue* v) {
    static const int coverage[] = { 5, 20, 50 };
    if (v[0].choice == 3) { StopRain(); Say(GRAY, "Rain stopped"); return; }
    int c = v[0].choice >= 0 ? coverage[v[0].choice] : (v[0].given ? v[0].i : 20);   // default: medium
    SpawnSkyWater(c);
    Say(BLUE, "Rain started (%d%% coverage, 30s)", c);
}

// ---- weather <kind> ----
static const char* const weatherChoices[] = { "clear", "cloudy", "rain", "heavy", "thunder", "snow", "mist" };
static void WeatherStatus(void) {
    Console_Printf(WHITE, "Current: %s (%.0f%%)", GetWeatherName(weatherState.current), weatherState.intensity * 100.0f);
}
static void RunWeather(const CmdValue* v) {
    static const WeatherType types[] = { WEATHER_CLEAR, WEATHER_CLOUDY, WEATHER_RAIN, WEATHER_HEAVY_RAIN,
                                         WEATHER_THUNDERSTORM, WEATHER_SNOW, WEATHER_MIST };
    weatherState.current = types[v[0].choice];
    weatherState.intensity = 1.0f;
    Say(GREEN, "Weather set to %s", GetWeatherName(weatherState.current));
}

// ---- season <name> ----
static const char* const seasonChoices[] = { "spring", "summer", "autumn", "winter" };
static void SeasonStatus(void) {
    Console_Printf(WHITE, "Current: %s (day %d)", GetSeasonName(GetCurrentSeason()), dayNumber);
}
static void RunSeason(const CmdValue* v) {
    dayNumber = daysPerSeason * v[0].choice + 1;
    if (seasonalAmplitude == 0) seasonalAmplitude = 20;
    Say(GREEN, "Jumped to %s (day %d)", GetSeasonName(GetCurrentSeason()), dayNumber);
}

// ---- terrain <name> ----
static void TerrainList(void) {
    Console_Print("Available terrains:", WHITE);
    for (int i = 0; i < terrainCount; i++) Console_Printf(GRAY, "  %s", terrainNames[i]);
}
static void RunTerrain(const CmdValue* v) {
    if (v[0].i < 0) { TerrainList(); return; }   // "terrain list"
    currentTerrain = v[0].i;
    InitDesignations();   // before generating: some generators place designations (CraftTest)
    GenerateCurrentTerrain();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
    RebuildSimActivityCounts();
    InitFire(); InitSmoke(); InitSteam(); InitTemperature(); InitGroundWear(); InitFloorDirt();
    InitSnow(); InitLighting();
    BuildEntrances();
    BuildGraph();
    Say(GREEN, "Generated terrain: %s", terrainNames[currentTerrain]);
}

// ---- grid <size> ----
static const char* const gridChoices[] = { "32", "64", "128", "256" };
static void GridStatus(void) { Console_Printf(WHITE, "Current grid: %dx%d (depth %d)", gridWidth, gridHeight, gridDepth); }
static void RunGrid(const CmdValue* v) {
    static const int size[] = { 32, 64, 128, 256 }, chunk[] = { 8, 8, 16, 16 }, depth[] = { 6, 6, 6, 3 };
    int k = v[0].choice;
    InitGridWithSizeAndChunkSize(size[k], size[k], chunk[k], chunk[k]);
    gridDepth = depth[k];
    for (int z = 1; z < gridDepth; z++)
        for (int gy = 0; gy < gridHeight; gy++)
            for (int gx = 0; gx < gridWidth; gx++)
                GRID(gx, gy, z) = CELL_AIR;
    FillGroundLevel();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
    InitItemSpatialGrid(gridWidth, gridHeight, gridDepth);
    InitDesignations();
    InitSimActivity();
    InitWater(); InitFire(); InitSmoke(); InitSteam(); InitTemperature(); InitGroundWear();
    InitFloorDirt(); InitSnow(); InitLighting();
    BuildEntrances();
    BuildGraph();
    offset.x = (1280 - gridWidth * CELL_SIZE * zoom) / 2.0f;
    offset.y = (800 - gridHeight * CELL_SIZE * zoom) / 2.0f;
    Say(GREEN, "Grid resized to %dx%d (depth %d)", gridWidth, gridHeight, gridDepth);
}

// ---- scenario <name> / game <name> ----
static void ScenarioList(void) {
    Console_Print("Scenarios:", WHITE);
    for (int i = 0; i < ScenarioCount(); i++)
        Console_Printf(GRAY, "  %-11s %s", ScenarioAt(i)->name, ScenarioAt(i)->description);
}
static void RunScenarioCmd(const CmdValue* v) {
    if (v[0].i < 0) { ScenarioList(); return; }
    const char* name = ScenarioAt(v[0].i)->name;
    RunScenario(name);
    Say(GREEN, "Started scenario: %s (%d movers)", name, moverCount);
}
static void GameList(void) {
    Console_Print("Games:", WHITE);
    for (int i = 0; i < GameCount(); i++)
        Console_Printf(GRAY, "  %-10s %s", GameAt(i)->name, GameAt(i)->description);
}
static void RunGameCmd(const CmdValue* v) {
    if (v[0].i < 0) { GameList(); return; }
    const char* name = GameAt(v[0].i)->name;
    StartGame(name);
    Say(GREEN, "Started game: %s (%d movers)", name, moverCount);
}

// ---- spawnmovers <n> [add] ----
static const char* const addChoices[] = { "add" };
static void RunSpawnMovers(const CmdValue* v) {
    if (v[1].choice == 0) AddMoversDemo(v[0].i);
    else SpawnMoversDemo(v[0].i);
}
static void RunAddMovers(const CmdValue* v) { AddMoversDemo(v[0].i); }

// find: search every table row (src/ui/find.c), or browse its tree with a leading '/'
static void FindSay(const char* line) { Say(WHITE, "%s", line); printf("%s\n", line); }
static void RunFind(const CmdValue* v) {
    FindBuildIndex();
    const char* text = v[0].given ? v[0].s : "";
    char line[200];
    if (text[0] == '\0' || text[0] == '/') {
        const char* path = text[0] == '/' ? text + 1 : "";
        FindChild kids[256];
        int n = FindTreeChildren(path, kids, 256);
        snprintf(line, sizeof(line), "find /%s: %d entries (%d rows in all)", path, n, FindCount());
        FindSay(line);
        for (int i = 0; i < n; i++) {
            if (kids[i].isBranch) snprintf(line, sizeof(line), "  %s/", kids[i].name);
            else { char row[160]; FindRowLine(kids[i].row, row, sizeof(row)); snprintf(line, sizeof(line), "  %s", row); }
            FindSay(line);
        }
        return;
    }
    int hits[12];
    bool near = false;
    int n = FindSearch(text, hits, 12, &near);
    snprintf(line, sizeof(line), n == 0 ? "find %s: nothing" : near ? "find %s: did you mean" : "find %s:", text);
    FindSay(line);
    for (int i = 0; i < n; i++) {
        char row[160];
        FindRowLine(hits[i], row, sizeof(row));
        snprintf(line, sizeof(line), "  %s", row);
        FindSay(line);
    }
}

static const char* const oneWayChoices[] = { "up", "down", "both", "n", "e", "s", "w" };
// One-way ladder or door: the one at the mouse (or x y), on the viewed level (ladders: or
// the one below). Ladders take up/down/both, doors n/e/s/w (the way through) or both.
static void RunOneWay(const CmdValue* v) {
    int x, y;
    if (v[1].given && v[2].given) { x = v[1].i; y = v[2].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); x = (int)g.x; y = (int)g.y; }
    static const OneWay dirs[] = { ONEWAY_UP, ONEWAY_DOWN, ONEWAY_NONE, ONEWAY_N, ONEWAY_E, ONEWAY_S, ONEWAY_W };
    OneWay dir = dirs[v[0].choice];
    if (x >= 0 && y >= 0 && x < gridWidth && y < gridHeight && currentViewZ >= 0 && currentViewZ < gridDepth &&
        CellIsDoor(GRID(x, y, currentViewZ))) {
        if (SetDoorOneWay(x, y, currentViewZ, dir)) Say(GREEN, "Door at %d,%d: %s", x, y, oneWayChoices[v[0].choice]);
        else Say(YELLOW, "Doors take n, e, s, w or both");
        return;
    }
    if (dir != ONEWAY_UP && dir != ONEWAY_DOWN && dir != ONEWAY_NONE) { Say(YELLOW, "Ladders take up, down or both"); return; }
    int n = SetLadderOneWay(x, y, currentViewZ, dir);
    if (n == 0) n = SetLadderOneWay(x, y, currentViewZ - 1, dir);
    if (n == 0) { Say(YELLOW, "No ladder or door at %d,%d (level %d)", x, y, currentViewZ); return; }
    Say(GREEN, "Ladder at %d,%d: %s (%d pieces)", x, y, oneWayChoices[v[0].choice], n);
}

static const char* const doorChoices[] = { "open", "close", "lock", "unlock" };
// Open, close, lock or unlock the door at the mouse (or x y) on the viewed level
static void RunDoor(const CmdValue* v) {
    int x, y;
    if (v[1].given && v[2].given) { x = v[1].i; y = v[2].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); x = (int)g.x; y = (int)g.y; }
    int c = v[0].choice;
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight || currentViewZ < 0 || currentViewZ >= gridDepth ||
        !CellIsDoor(GRID(x, y, currentViewZ))) { Say(YELLOW, "No door at %d,%d (level %d)", x, y, currentViewZ); return; }
    if (c == 0 && GRID(x, y, currentViewZ) == CELL_DOOR_LOCKED) { Say(YELLOW, "That door is locked: door unlock first"); return; }
    if (c <= 1) SetDoorOpen(x, y, currentViewZ, c == 0);
    else SetDoorLocked(x, y, currentViewZ, c == 2);
    Say(GREEN, "Door at %d,%d: %s", x, y, (const char*[]){ "open", "closed", "locked", "unlocked" }[c]);
}

// ---- mech: levers, pressure plates, links (mechanisms.h), on the viewed level ----
static const char* const wideTrackChoices[] = { "loop", "lay", "cart", "remove", "clear", "list", "stop", "ride", "route", "erase" };
static void RunWideTrack(const CmdValue* v) {
    int z = currentViewZ, c = v[0].choice;
    const char* rest = v[1].given ? v[1].s : "";
    char err[96] = "";
    if (c == 0) {
        int x, y, w, h;
        if (sscanf(rest, "%d %d %d %d", &x, &y, &w, &h) != 4) { Say(YELLOW, "widetrack loop x y w h"); return; }
        int li = WideTrackLoop(x, y, z, w, h, err, sizeof(err));
        if (li < 0) Say(YELLOW, "%s", err);
        else Say(WHITE, "Line %d: loop, %.1f cells, %d cells of track", li, wtLines[li].length, wtLines[li].footCount);
    } else if (c == 1) {
        int x, y, n = 0;
        char d[8], spec[200];
        if (sscanf(rest, "%d %d %7s %n", &x, &y, d, &n) != 3 || !rest[n]) { Say(YELLOW, "widetrack lay x y e|s|w|n spec (e.g. 6R4L2)"); return; }
        snprintf(spec, sizeof(spec), "%s", rest + n);
        const char* dirs = "eswn";
        const char* p = strchr(dirs, d[0] | 32);
        int dir = (d[0] >= '0' && d[0] <= '3') ? d[0] - '0' : p ? (int)(p - dirs) : -1;
        int li = WideTrackLay(x, y, z, dir, spec, err, sizeof(err));
        if (li < 0) Say(YELLOW, "%s", err);
        else Say(WHITE, "Line %d: %s, %.1f cells, %d cells of track", li, wtLines[li].closed ? "closed" : "open",
                 wtLines[li].length, wtLines[li].footCount);
    } else if (c == 2) {
        int li = -1, cars = 2;
        if (sscanf(rest, "%d %d", &li, &cars) < 1) { Say(YELLOW, "widetrack cart line [cars]"); return; }
        int ci = WideCartSpawn(li, 0.0f, cars);
        if (ci < 0) Say(YELLOW, "No line %d, or too many carts", li);
        else Say(WHITE, "Cart %d on line %d, %d car%s", ci, li, wtCarts[ci].cars, wtCarts[ci].cars == 1 ? "" : "s");
    } else if (c == 3) {
        int li = -1;
        if (sscanf(rest, "%d", &li) != 1 || !WideTrackRemove(li)) Say(YELLOW, "widetrack remove line");
    } else if (c == 4) {
        ClearWideTrack();
        Say(WHITE, "2-wide track cleared");
    } else if (c == 6) {
        int li = -1;
        float s = 0.0f;
        if (sscanf(rest, "%d %f", &li, &s) != 2) { Say(YELLOW, "widetrack stop line s (cells along the line)"); return; }
        int st = WideStopAdd(li, s);
        if (st < 0) { Say(YELLOW, "No line %d, s off the line, or too many stops", li); return; }
        int16_t px[64], py[64];
        Say(WHITE, "Stop %d on line %d at %.1f: %d platform cells", st, li, wtStops[st].s, WideStopPlatform(st, px, py, 64));
    } else if (c == 7) {
        int mi = -1, from = -1, to = -1;
        char said[160];
        if (sscanf(rest, "%d %d %d", &mi, &from, &to) != 3) { Say(YELLOW, "widetrack ride mover fromStop toStop"); return; }
        if (QueueRideWide(mi, from, to, said, sizeof(said))) Say(WHITE, "%s", said);
        else Say(YELLOW, "%s", said);
    } else if (c == 8) {
        int x0, y0, x1, y1;
        if (sscanf(rest, "%d %d %d %d", &x0, &y0, &x1, &y1) != 4) { Say(YELLOW, "widetrack route x0 y0 x1 y1 (grid corners: what a drag of the Wide track tool lays)"); return; }
        WtRoute r;
        if (!WideTrackPlanRoute(x0, y0, x1, y1, z, &r) || !r.ok) { Say(YELLOW, "%s", r.why[0] ? r.why : "nothing to lay"); return; }
        bool ext = r.line >= 0, closes = r.closes;
        int li = WideTrackApplyRoute(&r, err, sizeof(err));
        if (li < 0) Say(YELLOW, "%s", err);
        else Say(WHITE, "Line %d %s: %d pieces, %.1f cells%s", li, ext ? "extended" : "laid", wtLines[li].pieceCount,
                 wtLines[li].length, closes ? ", closed" : "");
    } else if (c == 9) {
        int x1, y1, x2, y2;
        if (sscanf(rest, "%d %d %d %d", &x1, &y1, &x2, &y2) != 4) { Say(YELLOW, "widetrack erase x1 y1 x2 y2 (cells)"); return; }
        Say(WHITE, "Removed %d pieces", WideTrackErase(x1 < x2 ? x1 : x2, y1 < y2 ? y1 : y2, x1 > x2 ? x1 : x2, y1 > y2 ? y1 : y2, z));
    } else {
        int n = 0;
        for (int i = 0; i < WT_MAX_LINES; i++) {
            const WtLine* L = &wtLines[i];
            if (!L->active) continue;
            int touched, covered, env = WideTrackEnvelope(i, &touched, &covered);
            Say(WHITE, "Line %d (z %d): %s, %d pieces, %.1f cells, %d cells of track; a car touches %d cells, %d outside it (%d of them mostly covered)",
                i, L->z, L->closed ? "closed" : "open", L->pieceCount, L->length, L->footCount, env, touched, covered);
            n++;
        }
        for (int i = 0; i < WT_MAX_CARTS; i++)
            if (wtCarts[i].active)
                Say(WHITE, "  cart %d: line %d, %d cars, at %.1f, %.0f cells travelled", i, wtCarts[i].line,
                    wtCarts[i].cars, wtCarts[i].s, wtCarts[i].travelled);
        for (int i = 0; i < WT_MAX_STOPS; i++) {
            if (!wtStops[i].active) continue;
            int16_t px[64], py[64];
            Say(WHITE, "  stop %d: line %d at %.1f, %d platform cells, %d waiting", i, wtStops[i].line, wtStops[i].s,
                WideStopPlatform(i, px, py, 64), wtStops[i].waitingCount);
        }
        if (n == 0) Say(YELLOW, "No 2-wide track");
    }
}

static const char* const mechChoices[] = { "lever", "plate", "remove", "link", "linkinv", "unlink", "pull", "order", "list" };
static void RunMech(const CmdValue* v) {
    int z = currentViewZ, c = v[0].choice;
    if (c == 8) {
        int n = 0;
        for (int i = 0; i < MAX_MECHANISMS; i++) {
            Mechanism* m = &mechanisms[i];
            if (m->kind == MECH_NONE) continue;
            Say(WHITE, "#%d %s at %d,%d,%d: %s, %d link%s", i, MechKindName(m->kind), m->x, m->y, m->z,
                m->on ? "on" : "off", MechLinkCount(i), MechLinkCount(i) == 1 ? "" : "s");
            for (int l = 0; l < MAX_MECH_LINKS; l++) {
                MechLink* k = &mechLinks[l];
                if (k->src != i) continue;
                Say(WHITE, "    -> %d,%d,%d%s (reads %d%s)", k->x, k->y, k->z, k->invert ? " inverted" : "",
                    MechRead(k->x, k->y, k->z), MechLockWaiting(k->x, k->y, k->z) ? ", waiting to lock" : "");
            }
            n++;
        }
        if (n == 0) Say(YELLOW, "No levers or plates");
        return;
    }
    int x, y;
    if (v[1].given && v[2].given) { x = v[1].i; y = v[2].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); x = (int)g.x; y = (int)g.y; }
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) { Say(YELLOW, "%d,%d is off the map", x, y); return; }
    if (c <= 1) {
        int idx = PlaceMechanism(x, y, z, c == 0 ? MECH_LEVER : MECH_PLATE);
        if (idx < 0) Say(YELLOW, "Can't place one at %d,%d (level %d): taken or full", x, y, z);
        else Say(GREEN, "%s #%d at %d,%d (level %d)", MechKindName(mechanisms[idx].kind), idx, x, y, z);
        return;
    }
    if (c == 2) {
        if (RemoveMechanism(x, y, z)) Say(GREEN, "Removed the mechanism at %d,%d", x, y);
        else Say(YELLOW, "No lever or plate at %d,%d (level %d)", x, y, z);
        return;
    }
    int idx = MechanismAt(x, y, z);
    if (idx < 0) { Say(YELLOW, "No lever or plate at %d,%d (level %d)", x, y, z); return; }
    if (c >= 3 && c <= 5) {
        if (!v[3].given || !v[4].given) { Say(YELLOW, "mech %s x y tx ty: the mechanism at x y, the door or valve at tx ty", mechChoices[c]); return; }
        int tx = v[3].i, ty = v[4].i;
        if (c == 5) {
            if (UnlinkMechanism(idx, tx, ty, z)) Say(GREEN, "Unlinked %d,%d from %d,%d", tx, ty, x, y);
            else Say(YELLOW, "%d,%d isn't linked to %d,%d", tx, ty, x, y);
            return;
        }
        if (LinkMechanism(idx, tx, ty, z, c == 4) < 0) Say(YELLOW, "No door or valve at %d,%d (level %d), or no room for links", tx, ty, z);
        else Say(GREEN, "%s at %d,%d now %s %d,%d", MechKindName(mechanisms[idx].kind), x, y, c == 4 ? "works inverted on" : "works", tx, ty);
        return;
    }
    if (c == 6) {
        if (mechanisms[idx].kind != MECH_LEVER) { Say(YELLOW, "Only a lever can be pulled"); return; }
        PullLever(idx);
        Say(GREEN, "Lever at %d,%d: %s", x, y, mechanisms[idx].on ? "on" : "off");
        return;
    }
    if (DesignatePullLever(x, y, z)) Say(GREEN, "Lever at %d,%d marked: a worker will pull it", x, y);
    else Say(YELLOW, "Can't mark %d,%d: not a lever, or already marked", x, y);
}

// ---- pipe: the drain spike (pipes.h), on the viewed level ----
static const char* const pipeChoices[] = { "drain", "outlet", "valve", "remove", "clear", "supply" };
static void RunPipe(const CmdValue* v) {
    int z = currentViewZ, c = v[0].choice;
    if (c == 4) { ClearPipes(); Say(GREEN, "All pipes removed"); return; }
    int x1, y1;
    if (v[1].given && v[2].given) { x1 = v[1].i; y1 = v[2].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); x1 = (int)g.x; y1 = (int)g.y; }
    int x2 = v[3].given ? v[3].i : x1, y2 = v[4].given ? v[4].i : y1;
    if (x1 < 0 || y1 < 0 || x1 >= gridWidth || y1 >= gridHeight) { Say(YELLOW, "%d,%d is off the map", x1, y1); return; }
    if (c == 0 || c == 5) {
        int n = c == 0 ? LayFloorDrain(x1, y1, x2, y2, z) : LayFloorSupply(x1, y1, x2, y2, z);
        Say(GREEN, "%s laid: %d new cells, %d,%d to %d,%d (level %d)", c == 0 ? "Drain" : "Water pipe", n, x1, y1, x2, y2, z);
    } else if (c == 1 || c == 2) {
        uint8_t b = GetPipe(x1, y1, z);
        if (!(b & (PIPE_DRAIN | PIPE_SUPPLY))) { Say(YELLOW, "No pipe at %d,%d (level %d)", x1, y1, z); return; }
        if (c == 1) { SetPipe(x1, y1, z, b ^ PIPE_END); Say(GREEN, "%d,%d: %s", x1, y1, (b & PIPE_END) ? "no opening" : ((b & PIPE_DRAIN) ? "outlet" : "opening (water gets in and out here)")); }
        else {
            uint8_t nb = (b & PIPE_VALVE) ? (uint8_t)(b ^ PIPE_VALVE_CLOSED) : (uint8_t)(b | PIPE_VALVE | PIPE_VALVE_CLOSED);
            SetPipe(x1, y1, z, nb);
            Say(GREEN, "Valve at %d,%d: %s", x1, y1, (nb & PIPE_VALVE_CLOSED) ? "shut" : "open");
        }
    } else {
        int n = 0, sx = x2 >= x1 ? 1 : -1, sy = y2 >= y1 ? 1 : -1;
        for (int y = y1;; y += sy) {
            for (int x = x1;; x += sx) {
                if (GetPipe(x, y, z)) { SetPipe(x, y, z, 0); n++; }
                if (x == x2) break;
            }
            if (y == y2) break;
        }
        Say(GREEN, "Removed %d pipe cells", n);
    }
}

// ---- pump: DF-style screw pumps (pumps.h), on the viewed level ----
static const char* const pumpChoices[] = { "place", "remove", "order", "list" };
static const char* const pumpDirChoices[] = { "n", "e", "s", "w" };
static void RunPump(const CmdValue* v) {
    int z = currentViewZ, c = v[0].choice;
    if (c == 3) {
        int n = 0;
        for (int i = 0; i < MAX_PUMPS; i++) {
            if (!pumps[i].active) continue;
            const Pump* p = &pumps[i];
            Say(WHITE, "Pump %d at %d,%d,%d facing %d,%d: %d units lifted%s", i, p->x, p->y, p->z, p->dx, p->dy, p->unitsMoved,
                DESIGNATION(p->x, p->y, p->z).type == DESIGNATION_WORK_PUMP ? " (ordered)" : "");
            n++;
        }
        if (n == 0) Say(YELLOW, "No pumps");
        return;
    }
    int x, y;
    if (v[1].given && v[2].given) { x = v[1].i; y = v[2].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); x = (int)g.x; y = (int)g.y; }
    if (c == 0) {
        static const int ddx[4] = {0, 1, 0, -1}, ddy[4] = {-1, 0, 1, 0};
        int d = v[3].given ? v[3].choice : 1;
        int idx = PlacePump(x, y, z, ddx[d], ddy[d]);
        if (idx < 0) Say(YELLOW, "No pump at %d,%d (level %d): off the map, a wall there, or level 0", x, y, z);
        else Say(GREEN, "Pump %d at %d,%d: lifts from %d,%d,%d to %d,%d,%d when worked (pump order)", idx, x, y,
                 x, y, z - 1, x + ddx[d], y + ddy[d], z);
        return;
    }
    int idx = PumpAt(x, y, z);
    if (idx < 0) { Say(YELLOW, "No pump at %d,%d (level %d)", x, y, z); return; }
    if (c == 1) { RemovePump(idx); Say(GREEN, "Pump removed"); }
    else if (DesignateWorkPump(x, y, z)) Say(GREEN, "Pump at %d,%d marked: a worker will pump for %.1f game hours", x, y, pumpWorkHours);
    else Say(YELLOW, "That pump is already marked");
}

// ---- time: speed, daylength ----
static const char* const speedChoices[] = { "pause", "resume", "toggle" };
static void RunSpeed(const CmdValue* v) {
    switch (v[0].choice) {
        case 0: paused = true; break;
        case 1: paused = false; break;
        case 2: paused = !paused; break;
        default: gameSpeed = (float)v[0].i; paused = false; Say(GREEN, "Speed %dx", v[0].i); break;
    }
}
static const char* const dayChoices[] = { "fast", "normal", "slow" };
static void RunDayLength(const CmdValue* v) {
    static const float lengths[] = { 120.0f, 360.0f, 1080.0f };
    dayLength = lengths[v[0].choice];
    Say(GREEN, "Day length: %s (%.0f s)", dayChoices[v[0].choice], dayLength);
}

// ---- save / load / audit / events (F5-F8) ----
static void RunSave(const CmdValue* v) {
    (void)v;
    if (system("mkdir -p saves") != 0) { Say(RED, "Could not make saves/"); return; }
    if (!SaveWorld("saves/debug_save.bin")) return;
    Say(GREEN, "World saved");
    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char cmd[256], timestamp[32], logPath[128];
    snprintf(timestamp, sizeof(timestamp), "%04d-%02d-%02d_%02d-%02d-%02d",
             t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec);
    snprintf(cmd, sizeof(cmd), "gzip -c saves/debug_save.bin > saves/%s.bin.gz", timestamp);
    if (system(cmd) != 0) Say(YELLOW, "gzip copy failed");
    snprintf(logPath, sizeof(logPath), "saves/%s.events.log", timestamp);   // event log alongside
    EventLogDump(logPath);
    int violations = RunStateAudit(true);   // auto-audit: warn if violations found
    if (violations > 0) Say(RED, "Audit: %d violations (see console)", violations);
}
static void RunLoad(const CmdValue* v) {
    (void)v;
    if (LoadWorld("saves/debug_save.bin")) { InputMode_Reset(); GameAfterLoad(); Say(GREEN, "World loaded"); }
}
static void RunAudit(const CmdValue* v) {
    (void)v;
    int violations = RunStateAudit(true);
    if (violations == 0) Say(GREEN, "Audit: 0 violations");
    else Say(RED, "Audit: %d violations (see console)", violations);
}
static void RunWhyHaul(const CmdValue* v) {
    char buf[1024];
    if (v[1].given) {   // a cell: every item lying there
        int x = v[0].i, y = v[1].i, z = v[2].given ? v[2].i : currentViewZ, n = 0;
        for (int i = 0; i < itemHighWaterMark; i++) {
            if (!items[i].active || items[i].state != ITEM_ON_GROUND || (int)items[i].z != z) continue;
            if ((int)(items[i].x / CELL_SIZE) != x || (int)(items[i].y / CELL_SIZE) != y) continue;
            ExplainHaul(i, buf, sizeof buf);
            Say(WHITE, "%s", buf);
            n++;
        }
        if (n == 0) { Say(YELLOW, "whyhaul: nothing lies at %d,%d,%d", x, y, z); }
        return;
    }
    ExplainHaul(v[0].i, buf, sizeof buf);
    Say(WHITE, "%s", buf);
}
static void RunEvents(const CmdValue* v) {
    (void)v;
    EventLogDump("navkit_events.log");
    Say(GREEN, "Event log dumped (%d entries)", EventLogCount());
}

// ---- view: level, overlay, follow ----
static const char* const levelChoices[] = { "up", "down" };
static void RunLevel(const CmdValue* v) {
    if (v[0].choice == 0 && currentViewZ < gridDepth - 1) currentViewZ++;
    else if (v[0].choice == 1 && currentViewZ > 0) currentViewZ--;
    else if (v[0].choice < 0 && v[0].i >= 0 && v[0].i < gridDepth) currentViewZ = v[0].i;
}
// Front view: a side slice through the world (Up/Down move the slice, [ ] its depth)
static const char* const onOffChoices[] = { "on", "off" };
static void RunFrontView(const CmdValue* v) {
    bool on = v[0].given ? v[0].choice == 0 : !frontViewMode;
    if (on && !frontViewMode) frontViewY = gridHeight / 2;
    frontViewMode = on;
    Say(SKYBLUE, on ? "Front view (Up/Down: slice, [ ]: depth)" : "Top-down view");
}
static void RunMenu(const CmdValue* v) { (void)v; GameMenuSetOpen(!GameMenuIsOpen()); }   // play_hud.c
static void RunOverlay(const CmdValue* v) {
    (void)v;
    devUI = !devUI;
    if (!devUI) InputMode_ExitToNormal();   // the dev overlay sits on top of any game (games.h)
}
// select <kind> N: select it (its inspector panel opens), as a click on it does
static const char* const selectChoices[] = { "mover", "animal", "blueprint", "workshop", "stockpile", "lot", "mechanism" };
static const SelectionKind selectKinds[] = { SEL_MOVER, SEL_ANIMAL, SEL_BLUEPRINT, SEL_WORKSHOP, SEL_STOCKPILE, SEL_LOT, SEL_MECHANISM };
static void RunSelect(const CmdValue* v) {
    int k = v[0].choice, i = v[1].i;
    if (k < 0) { Say(RED, "select what? mover, animal, blueprint, workshop, stockpile, lot, mechanism"); return; }
    Select(selectKinds[k], i);
    if (!SelectionValid()) Say(RED, "No %s %d", selectChoices[k], i);
}
// The menu on the thing clicked (src/ui/object_menu.c), from the console: lists what the
// selected mover can do on the cell and opens the menu there (any game)
static void RunObjectMenu(const CmdValue* v) {
    if (selection.kind != SEL_MOVER || !SelectionValid()) { Say(RED, "objectmenu: select a mover first (select mover N)"); return; }
    int x = v[0].i, y = v[1].i, z = currentViewZ;
    CellCommand c[MAX_CELL_COMMANDS];
    int n = QueueCommandsAt(selection.idx, x, y, z, false, c, MAX_CELL_COMMANDS);
    if (n == 0) { Say(GRAY, "Nothing to do at %d,%d,%d", x, y, z); return; }
    Say(WHITE, "%s: %s", MoverDisplayName(selection.idx), QueueCellName(x, y, z));
    for (int i = 0; i < n; i++) Say(c[i].why ? GRAY : SKYBLUE, "  %s%s%s", c[i].label, c[i].why ? " - " : "", c[i].why ? c[i].why : "");
    ObjectMenuTryOpen(selection.idx, x, y, z);
}
static void RunFollow(const CmdValue* v) {
    (void)v;
    // The hovered mover, else the selected one; nothing there: follow off
    int target = (hoveredMover >= 0 && hoveredMover < moverCount) ? hoveredMover
               : (selection.kind == SEL_MOVER && SelectionValid()) ? selection.idx : -1;
    if (target >= 0) ToggleMoverFollow(target);
    else if (followMoverIdx >= 0) { followMoverIdx = -1; Say(GRAY, "Follow: off"); }
}

// ---- world editing ----
static void RunGraph(const CmdValue* v) {
    (void)v;
    BuildEntrances();
    BuildGraph();
    Say(GREEN, "HPA graph built (%d edges)", graphEdgeCount);
}
static void RunFindPath(const CmdValue* v) {
    (void)v;
    if (pathAlgorithm == 1) {
        if (graphEdgeCount == 0) { BuildEntrances(); BuildGraph(); }
        else if (needsRebuild) UpdateDirtyChunks();
    }
    switch (pathAlgorithm) {
        case 0: RunAStar(); break;
        case 1: RunHPAStar(); break;
    }
}
static const char* const seedChoices[] = { "random" };
static void RunSeed(const CmdValue* v) {
    if (v[0].choice == 0) worldSeed = (uint64_t)time(NULL) ^ ((uint64_t)GetRandomValue(0, 0x7FFFFFFF) << 16);
    else worldSeed = (uint64_t)v[0].i;
    Say(GREEN, "New seed: %llu", (unsigned long long)worldSeed);
}
static void RunRegen(const CmdValue* v) {
    (void)v;
    InitPlants();
    ClearFarming();
    InitDesignations();   // before generating: some generators place designations (CraftTest)
    GenerateCurrentTerrain();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
    InitItemSpatialGrid(gridWidth, gridHeight, gridDepth);
    RebuildSimActivityCounts();
    InitFire();
    InitSmoke();
    InitSteam();
    InitTemperature();
    InitGroundWear();
    InitFloorDirt();
    InitSnow();
    InvalidateLighting();
    BuildEntrances();
    BuildGraph();
    Say(GREEN, "Generated terrain: %s", terrainNames[currentTerrain]);
}
static void RunFillWalls(const CmdValue* v) {
    (void)v;
    for (int gy = 0; gy < gridHeight; gy++)
        for (int gx = 0; gx < gridWidth; gx++) {
            GRID(gx, gy, currentViewZ) = CELL_WALL;
            SetWaterLevel(gx, gy, currentViewZ, 0);
            SetWaterSource(gx, gy, currentViewZ, false);
            SetWaterDrain(gx, gy, currentViewZ, false);
        }
    for (int cy = 0; cy < chunksY; cy++)
        for (int cx = 0; cx < chunksX; cx++) MarkChunkDirty(cx * chunkWidth, cy * chunkHeight, currentViewZ);
    BuildEntrances();
    BuildGraph();
    InitDesignations();
    Say(GREEN, "Filled z=%d with walls", currentViewZ);
}
static void RunCopyMap(const CmdValue* v) {
    (void)v;
    int floorDataSize = gridWidth * gridHeight + gridHeight;
    int bufferSize = gridDepth * (16 + floorDataSize) + 1;
    char* buffer = malloc((size_t)bufferSize);
    if (!buffer) { Say(RED, "Failed to allocate clipboard buffer"); return; }
    int idx = 0;
    for (int z = 0; z < gridDepth; z++) {
        idx += snprintf(buffer + idx, (size_t)(bufferSize - idx), "floor:%d\n", z);
        for (int row = 0; row < gridHeight; row++) {
            for (int col = 0; col < gridWidth; col++) {
                char c;
                switch (GRID(col, row, z)) {
                    case CELL_WALL:        c = '#'; break;
                    case CELL_LADDER_UP:   c = '<'; break;
                    case CELL_LADDER_DOWN: c = '>'; break;
                    case CELL_LADDER_BOTH: c = 'X'; break;
                    default:               c = '.'; break;
                }
                buffer[idx++] = c;
            }
            buffer[idx++] = '\n';
        }
    }
    buffer[idx] = '\0';
    SetClipboardText(buffer);
    free(buffer);
    Say(ORANGE, "Map copied to clipboard (%d floors)", gridDepth);
}

// ---- entities: animals, agents, scattered items, stockpiles ----
static const char* const animalChoices[] = { "grazer", "steering", "predator", "cow", "bull" };
// SpawnAnimal picks a random dry walkable cell on one level and gives up quietly when that
// level has none (air, ladders, water): try the viewed level first, then the nearest others
static bool SpawnAnimalNear(int kind, int z0) {
    for (int d = 0; d < gridDepth; d++) {
        for (int sgn = 0; sgn < (d ? 2 : 1); sgn++) {
            int z = sgn ? z0 - d : z0 + d;
            if (z < 0 || z >= gridDepth) continue;
            int before = CountActiveAnimals();
            switch (kind) {
                case 0: SpawnAnimal(ANIMAL_GRAZER, z, BEHAVIOR_SIMPLE_GRAZER); break;
                case 1: SpawnAnimal(ANIMAL_GRAZER, z, BEHAVIOR_STEERING_GRAZER); break;
                case 2: SpawnAnimal(ANIMAL_PREDATOR, z, BEHAVIOR_PREDATOR); break;
                case 3: case 4: {
                    int idx = SpawnAnimal(ANIMAL_GRAZER, z, BEHAVIOR_STEERING_GRAZER);
                    MakeLivestock(idx, SPECIES_COW, true);
                    if (kind == 4) LivestockSetMale(idx, true);
                    break;
                }
            }
            if (CountActiveAnimals() > before) return true;
        }
    }
    return false;
}
static void RunAnimal(const CmdValue* v) {
    int n = v[1].given ? v[1].i : 1;
    int placed = 0;
    for (int i = 0; i < n; i++) if (SpawnAnimalNear(v[0].choice, currentViewZ)) placed++;
    if (placed > 0) Say(GREEN, "Spawned %d %s (the viewed level, else the nearest with dry ground)", placed, animalChoices[v[0].choice]);
    else Say(YELLOW, "No animal placed: no dry walkable cell on any level (or the animal limit is reached)");
}
static const char* const agentChoices[] = { "spawn", "repath" };
static void RunAgents(const CmdValue* v) {
    if (v[0].choice == 0) {
        if (graphEdgeCount == 0) { BuildEntrances(); BuildGraph(); }
        SpawnAgents(v[1].given ? v[1].i : 10);
    } else {
        if (pathAlgorithm == 1 && graphEdgeCount == 0) { BuildEntrances(); BuildGraph(); }
        RepathAgents();
    }
}
// scatter <count> <item>: on random walkable cells of the viewed level
static void RunScatter(const CmdValue* v) {
    ItemType type = (ItemType)v[1].i;
    int placed = 0;
    for (int i = 0; i < v[0].i; i++) {
        for (int attempts = 100; attempts > 0; attempts--) {
            int gx = GetRandomValue(0, gridWidth - 1), gy = GetRandomValue(0, gridHeight - 1);
            if (!IsCellWalkableAt(currentViewZ, gy, gx)) continue;
            SpawnItemWithMaterial(gx * CELL_SIZE + CELL_SIZE * 0.5f, gy * CELL_SIZE + CELL_SIZE * 0.5f,
                                  (float)currentViewZ, type, DefaultMaterialForItemType(type));
            placed++;
            break;
        }
    }
    Say(GREEN, "Scattered %d %s", placed, itemDefs[type].name);
}
static const char* const stockpileChoices[] = { "all", "red", "green", "blue" };
static void RunStockpile(const CmdValue* v) {
    int c = v[0].choice;
    SpawnStockpileWithFilters(c == 0 || c == 1, c == 0 || c == 2, c == 0 || c == 3);
}
static const char* const balanceChoices[] = { "reset" };
static void RunBalance(const CmdValue* v) { (void)v; InitBalance(); Say(GREEN, "Mover balance: defaults"); }

// ---- explosions ----
// Cell from x y z if given, else the mouse on the viewed level
static bool ExplodeTarget(const CmdValue* v, int* x, int* y, int* z) {
    if (v[0].given && v[1].given) { *x = v[0].i; *y = v[1].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); *x = (int)g.x; *y = (int)g.y; }
    *z = v[2].given ? v[2].i : currentViewZ;
    if (*x < 0 || *y < 0 || *z < 0 || *x >= gridWidth || *y >= gridHeight || *z >= gridDepth) {
        Say(YELLOW, "Outside the map");
        return false;
    }
    return true;
}
static void RunExplode(const CmdValue* v) {
    int x, y, z;
    if (!ExplodeTarget(v + 1, &x, &y, &z)) return;
    ExplosionResult r = Explode(x, y, z, v[0].f);
    Say(ORANGE, "Boom at %d,%d,%d (power %.0f): %d walls, %d floors, %d items, %d movers knocked, %d fires, %d gunpowder set off",
        x, y, z, v[0].f, r.cellsBroken, r.floorsBroken, r.itemsPushed, r.moversKnocked, r.cellsIgnited, r.powderSetOff);
}
static const char* const blastKindChoices[] = { "gunpowder", "dynamite" };
// blast <kind> [power] [x y z]: a blast of that kind of explosive, now
static void RunBlastKind(const CmdValue* v) {
    int x, y, z;
    if (!ExplodeTarget(v + 2, &x, &y, &z)) return;
    ExplosionResult r = ExplodeKind(x, y, z, v[1].f, (BlastKind)v[0].choice);
    Say(ORANGE, "%s at %d,%d,%d (power %.0f): %d walls, %d floors, %d items, %d movers knocked, %d fires",
        blastKinds[v[0].choice].name, x, y, z, v[1].f, r.cellsBroken, r.floorsBroken, r.itemsPushed, r.moversKnocked, r.cellsIgnited);
}
// leak [seconds] [rate] [x y z]: fuel vapour leaking out at the mouse (a petrol barrel)
static void RunLeak(const CmdValue* v) {
    int x, y, z;
    if (!ExplodeTarget(v + 2, &x, &y, &z)) return;
    if (VapourLeak(x, y, z, v[1].f, v[0].f)) Say(ORANGE, "Vapour leaking at %d,%d,%d: %.0f/s for %.0fs (it sinks: watch low ground)", x, y, z, v[1].f, v[0].f);
    else Say(YELLOW, "Too many leaks");
}
// light [x y z]: a spark at the mouse: lights fuel vapour there
static void RunLightVapour(const CmdValue* v) {
    int x, y, z;
    if (!ExplodeTarget(v, &x, &y, &z)) return;
    if (VapourIgnite(x, y, z)) Say(ORANGE, "Vapour lit at %d,%d,%d", x, y, z);
    else Say(YELLOW, "Not enough vapour at %d,%d,%d to light (%d, needs %d)", x, y, z, GetVapourLevel(x, y, z), VAPOUR_LIGHT_LEVEL);
}
static void RunCharge(const CmdValue* v) {
    int x, y, z;
    if (!ExplodeTarget(v + 2, &x, &y, &z)) return;
    if (ExplosionLightFuse(x, y, z, v[0].f, v[1].f)) Say(ORANGE, "Fuse lit at %d,%d,%d: power %.0f in %.0fs", x, y, z, v[0].f, v[1].f);
    else Say(YELLOW, "Too many lit fuses");
}

// ---- throwing ----
// throw [mover] [x y z]: the mover (else the selected one) throws something small at the cell
// (else the mouse on the viewed level)
// A mover visits another at home (the friend's household's home): knock, come in, stay, leave
static void RunVisit(const CmdValue* v) {
    int g = v[0].i, f = v[1].i;
    if (g >= moverCount || f >= moverCount || !movers[g].active || !movers[f].active) { Say(YELLOW, "No such mover"); return; }
    if (VisitStart(g, f) < 0) { Say(YELLOW, "%s can't visit %s now (busy, same household, or no home with a front door)", MoverDisplayName(g), MoverDisplayName(f)); return; }
    Say(GREEN, "%s goes to visit %s", MoverDisplayName(g), MoverDisplayName(f));
}

static void RunThrow(const CmdValue* v) {
    int mi = v[0].given ? v[0].i : (SelectionValid() && selection.kind == SEL_MOVER ? selection.idx : -1);
    if (mi < 0) { Say(YELLOW, "Which mover? Select one or give its number"); return; }
    int x, y, z;
    if (v[1].given && v[2].given) { x = v[1].i; y = v[2].i; }
    else { Vector2 g = ScreenToGrid(GetMousePosition()); x = (int)g.x; y = (int)g.y; }
    z = v[3].given ? v[3].i : currentViewZ;
    const char* why = "";
    int job = ThrowOrder(mi, -1, x, y, z, &why);
    if (job < 0) { Say(YELLOW, "Can't throw: %s", why); return; }
    int it = jobs[job].targetItem;
    Say(GREEN, "Mover %d throws %s at %d,%d,%d (range %.0f cells)", mi, ItemName(items[it].type), x, y, z, ThrowRange(it));
}

// ---- money (money.h) ----
static int CmdMover(const CmdValue* v) {
    int mi = v->given ? v->i : (SelectionValid() && selection.kind == SEL_MOVER ? selection.idx : -1);
    if (mi < 0 || mi >= moverCount || !movers[mi].active) { Say(YELLOW, "Which mover? Select one or give its number"); return -1; }
    return mi;
}
// money <coins> [mover]: into the purse (negative takes them away)
static void RunMoney(const CmdValue* v) {
    int mi = CmdMover(&v[1]);
    if (mi < 0) return;
    MoverAddCoins(mi, v[0].i);
    char mb[24];
    Say(GREEN, "%s has %s", MoverDisplayName(mi), MoneyFormat(MoverCoins(mi), mb, sizeof mb));
}
// dropmoney <coins> [mover]: out of the purse onto the ground at the mover's feet
static void RunDropMoney(const CmdValue* v) {
    int mi = CmdMover(&v[1]);
    if (mi < 0) return;
    int it = MoverDropCoins(mi, v[0].i);
    char mb[24], mb2[24];
    if (it < 0) { Say(YELLOW, "%s has no money", MoverDisplayName(mi)); return; }
    Say(GREEN, "%s dropped %s (%s left)", MoverDisplayName(mi), MoneyFormat(items[it].stackCount, mb, sizeof mb),
        MoneyFormat(MoverCoins(mi), mb2, sizeof mb2));
}

// forsale [stockpile]: a stockpile (number, else the selected one, else the one at the mouse)
// sells what lies in it, or stops selling (money.h)
static void RunForSale(const CmdValue* v) {
    int sp = v[0].given ? v[0].i : (SelectionValid() && selection.kind == SEL_STOCKPILE ? selection.idx : -1);
    if (sp < 0) {
        Vector2 g = ScreenToGrid(GetMousePosition());
        IsPositionInStockpile((g.x + 0.5f) * CELL_SIZE, (g.y + 0.5f) * CELL_SIZE, currentViewZ, &sp);
    }
    if (sp < 0 || sp >= MAX_STOCKPILES || !stockpiles[sp].active) { Say(YELLOW, "Which stockpile? Select one, point at one or give its number"); return; }
    StockpileToggleForSale(sp);
    char mb[24];
    Say(GREEN, "Stockpile %d: %s (till %s)", sp, stockpileForSale[sp] ? "for sale" : "not for sale", MoneyFormat(stockpileTill[sp], mb, sizeof mb));
}

static void RunSupport(const CmdValue* v) {
    (void)v;
    int n = SupportCountUnsupported();
    Say(n ? ORANGE : GREEN, "Unsupported structure cells: %d (collapses waiting: %d)", n, SupportPendingCount());
    printf("Unsupported structure cells: %d\n", n);
}

// ---- rendering toys ----
static void RunCutscene(const CmdValue* v) { (void)v; PlayTestCutscene(); }
static const char* const shakeChoices[] = { "small", "medium", "large" };
// Pick a tool by name, as the find palette does (best matching tool row): "tool farm"
static void RunTool(const CmdValue* v) {
    FindBuildIndex();
    int rows[64];
    bool dym = false;
    int n = FindSearch(v[0].s, rows, 64, &dym);
    for (int i = 0; i < n; i++) {
        const FindRow* r = FindRowAt(rows[i]);
        if (!r || r->kind != FIND_TOOL) continue;
        InputAction a = InputMode_HowOf((InputAction)r->ref);
        InputMode_SelectAction(a);
        FindSay(TextFormat("tool: %s", r->label));
        return;
    }
    FindSay(TextFormat("tool: no tool matches '%s'", v[0].s));
}

// tooltree: the one bottom bar's tree (docs/todo/ui-redesign.md "Plan 2026-11-30"), what the
// active game offers with the dev UI off; "tooltree all" every tool, dev ones marked
static const char* const tooltreeChoices[] = { "all" };
static void RunToolTree(const CmdValue* v) {
    bool all = v[0].choice == 0;
    const GameDef* game = GameActive();
    GameToolContext ctx = GameToolContextNow();
    FindSay(TextFormat("Tools for %s%s:", game ? game->label : "(no game)", all ? " (all, * = dev)" : ", dev UI off"));
    for (int tab = TOOLTAB_BUILD; tab < TOOLTAB_COUNT; tab++) {
        // groups in registry order; a line per group
        const char* groups[32];
        int groupCount = 0;
        for (int i = 0; i < ACTION_REGISTRY_COUNT; i++) {
            ToolPlace p = ActionPlace(ACTION_REGISTRY[i].action);
            if ((int)p.tab != tab) continue;
            bool seen = false;
            for (int g = 0; g < groupCount; g++)
                if ((groups[g] == NULL) == (p.group == NULL) && (!p.group || strcmp(groups[g], p.group) == 0)) seen = true;
            if (!seen && groupCount < 32) groups[groupCount++] = p.group;
        }
        for (int g = 0; g < groupCount; g++) {
            char line[1024];
            int len = snprintf(line, sizeof(line), "  %s / %s:", ToolTabName((ToolTab)tab), groups[g] ? groups[g] : "-");
            int shown = 0;
            for (int i = 0; i < ACTION_REGISTRY_COUNT; i++) {
                const ActionDef* d = &ACTION_REGISTRY[i];
                if (d->requiredMode == MODE_DRAW && d->twin != ACTION_NONE) continue;   // same tool as its twin
                if (!d->barDisplayText) continue;
                ToolPlace p = ActionPlace(d->action);
                if ((int)p.tab != tab || (p.group == NULL) != (groups[g] == NULL)) continue;
                if (p.group && strcmp(p.group, groups[g]) != 0) continue;
                bool isCategory = false;
                for (int k = 0; k < ACTION_REGISTRY_COUNT; k++)
                    if (ACTION_REGISTRY[k].parentAction == d->action) { isCategory = true; break; }
                if (isCategory) continue;   // the group is the category
                if (!all && !GameOffersAction(game, d->action, &ctx)) continue;
                if (len < (int)sizeof(line) - 40)
                    len += snprintf(line + len, sizeof(line) - len, " %s%s", d->barDisplayText, all && p.devOnly ? "*" : "");
                shown++;
            }
            if (shown > 0) FindSay(line);
        }
    }
}

// bar: open a bottom bar tab (and group) by name, as a click does
static void RunBar(const CmdValue* v) {
    char tab[32];
    const char* sp = strchr(v[0].s, ' ');
    int len = sp ? (int)(sp - v[0].s) : (int)strlen(v[0].s);
    snprintf(tab, sizeof(tab), "%.*s", len, v[0].s);
    const char* group = sp ? sp + 1 : NULL;
    if (!PlayHudOpen(tab, group)) FindSay(TextFormat("bar: no tab '%s'%s%s here", tab, group ? " / " : "", group ? group : ""));
}

static void RunShake(const CmdValue* v) {
    static const float strength[] = { 2.0f, 4.0f, 8.0f }, duration[] = { 0.2f, 0.4f, 0.6f };
    TriggerScreenShake(strength[v[0].choice], duration[v[0].choice]);
}

#define ARG_CHOICE(n, arr) { .name = (n), .type = CARG_CHOICE, .choices = (arr), .choiceCount = (int)(sizeof(arr) / sizeof((arr)[0])) }
#define ARG_NAME(n, cnt, at) { .name = (n), .type = CARG_NAME, .nameCount = (cnt), .nameAt = (at) }

static const CommandDef commandTable[] = {
    { "spawn", "Entities/Items", "Spawn items at the mouse",
      2, { { .name = "count", .type = CARG_INT, .lo = 1, .hi = 100 }, { .name = "item", .type = CARG_ITEM } },
      RunSpawn, NULL },
    { "clear", "World/Clear", "Clear entities or simulation state",
      1, { ARG_CHOICE("what", clearChoices) }, RunClear, NULL },
    { "tp", "View", "Centre the camera on a cell",
      3, { { .name = "x", .type = CARG_INT }, { .name = "y", .type = CARG_INT },
           { .name = "z", .type = CARG_INT, .optional = true, .def = -1 } },
      RunTp, NULL },
    { "oneway", "World/Pathfinding", "One-way ladder (up/down) or door (n/e/s/w: the way through) at the mouse or x y; both = two-way",
      3, { ARG_CHOICE("dir", oneWayChoices), { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 } },
      RunOneWay, NULL },
    { "door", "World/Doors", "Open, close, lock or unlock the door at the mouse or x y (on the viewed level). Locked: nobody passes",
      3, { ARG_CHOICE("state", doorChoices), { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 } },
      RunDoor, NULL },
    { "pipe", "World/Pipes", "Pipes: pipe drain|supply x1 y1 x2 y2 (an L of floor drain / water pipe), outlet x y (a pipe end: a drain's outlet, a water pipe's opening where real water gets in and out), valve x y (open / shut), remove x1 y1 [x2 y2], clear. On the viewed level; no x y = the mouse",
      5, { ARG_CHOICE("what", pipeChoices),
           { .name = "x1", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y1", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "x2", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y2", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 } },
      RunPipe, NULL },
    { "pump", "World/Pipes", "DF-style screw pump: pump place x y [n|e|s|w] (lifts water from the cell below to the cell beside it, one level up), remove x y, order x y (a worker pumps a while), list. On the viewed level; no x y = the mouse",
      4, { ARG_CHOICE("what", pumpChoices),
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "dir", .type = CARG_CHOICE, .optional = true, .choices = pumpDirChoices, .choiceCount = 4 } },
      RunPump, NULL },
    { "mech", "World/Mechanisms", "Levers and pressure plates: mech lever|plate|remove x y, mech link|linkinv|unlink x y tx ty (the mechanism at x y works the door or valve at tx ty; linkinv: on locks it), mech pull x y (now), mech order x y (a worker pulls it), mech list. A linked door: on = open, off = locked (it waits until nobody is in the doorway). On the viewed level; no x y = the mouse",
      5, { ARG_CHOICE("what", mechChoices),
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "tx", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "ty", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 } },
      RunMech, NULL },
    { "widetrack", "World/Wide track", "2-wide track (spike), on the viewed level: widetrack loop x y w h (centre line's top-left corner at grid corner x y, corners curve with wideCurveRadius), widetrack lay x y e|s|w|n spec (spec: numbers = straights, R / L = 90-degree curves, e.g. 6R4L2), widetrack cart line [cars], remove line, clear, list, widetrack stop line s (a stop s cells along the line, platform both sides), widetrack ride mover fromStop toStop (walk to the platform, wait, ride sitting, get off), widetrack route x0 y0 x1 y1 (what a drag of the Wide track tool lays: straight, corner, straight; from an open end it continues that line), widetrack erase x1 y1 x2 y2 (remove the pieces on those cells)",
      2, { ARG_CHOICE("what", wideTrackChoices),
           { .name = "args", .type = CARG_TEXT, .optional = true } },
      RunWideTrack, NULL },
    { "rain", "Simulation/Water", "Start or stop rain (coverage in %)",
      1, { { .name = "amount", .type = CARG_CHOICE, .optional = true, .choices = rainChoices, .choiceCount = 4, .lo = 1, .hi = 100 } },
      RunRain, NULL },
    { "town", "World/Town", "Town roads and lots at the viewed level: town road|home|bakery|mill|farm|granary|barracks|toilets|market|pasture|butcher|diner|dairy|tannery|brewery|beetfarm|peatpit|sandpit|kiln|woodlot|woodshop|flaxfarm|tailor|remove x1 y1 x2 y2, town keep LOT N (a pasture's herd, 0 = from the grass), town rotlog (what rotted where), town days (the meat chain per day), town list",
      1, { { .name = "what x1 y1 x2 y2", .type = CARG_TEXT, .optional = true } }, RunTown, NULL },
    { "reveal", "World", "Lift the fog of war: every cell explored (dev cheat; survival/island)",
      0, { { 0 } }, RunReveal, NULL },
    { "weather", "Weather & Time/Weather", "Force the weather",
      1, { ARG_CHOICE("kind", weatherChoices) }, RunWeather, WeatherStatus },
    { "season", "Weather & Time/Seasons", "Jump to the first day of a season",
      1, { ARG_CHOICE("season", seasonChoices) }, RunSeason, SeasonStatus },
    { "terrain", "World/Terrain", "Generate a terrain",
      1, { ARG_NAME("terrain", TerrainNameCount, TerrainNameAt) }, RunTerrain, TerrainList },
    { "grid", "World/Grid", "Resize the grid (empty flat world)",
      1, { ARG_CHOICE("size", gridChoices) }, RunGrid, GridStatus },
    { "scenario", "Games", "Start a demo scenario",
      1, { ARG_NAME("scenario", ScenarioNameCount, ScenarioNameAt) }, RunScenarioCmd, ScenarioList },
    { "game", "Games", "Start a game",
      1, { ARG_NAME("game", GameNameCount, GameNameAt) }, RunGameCmd, GameList },
    { "speed", "Time", "Game speed: pause, resume, toggle or a multiplier 1-50",
      1, { { .name = "x", .type = CARG_CHOICE, .choices = speedChoices, .choiceCount = 3, .lo = 1, .hi = 50 } },
      RunSpeed, NULL },
    { "daylength", "Time", "How long a day takes: fast 2 min, normal 6 min, slow 18 min",
      1, { ARG_CHOICE("length", dayChoices) }, RunDayLength, NULL },
    { "save", "Save", "Quick save (saves/debug_save.bin, a dated .gz copy, the event log, an audit)",
      0, { { 0 } }, RunSave, NULL },
    { "load", "Save", "Quick load (saves/debug_save.bin)", 0, { { 0 } }, RunLoad, NULL },
    { "audit", "Save", "Run the state audit (consistency checks, see the console)", 0, { { 0 } }, RunAudit, NULL },
    { "whyhaul", "Debug", "whyhaul ITEM or whyhaul X Y [Z] (every item lying there): why an item lying about is or isn't carried to a stockpile: the haul checks in order, the stockpile it would go to, and what keeps each idle mover from taking it",
      3, { { .name = "item|x", .type = CARG_INT, .lo = 0, .hi = 1000000 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } }, RunWhyHaul, NULL },
    { "events", "Save", "Dump the event log to navkit_events.log", 0, { { 0 } }, RunEvents, NULL },
    { "level", "View", "View level up, down or a number",
      1, { { .name = "z", .type = CARG_CHOICE, .choices = levelChoices, .choiceCount = 2, .lo = 0, .hi = 255 } },
      RunLevel, NULL },
    { "menu", "View", "The game menu (Esc): new game, save, load, keys, quit", 0, { { 0 } }, RunMenu, NULL },
    { "frontview", "View", "Front view: a side slice through the world, or back to top-down (no argument: flip)",
      1, { { .name = "on/off", .type = CARG_CHOICE, .choices = onOffChoices, .choiceCount = 2, .optional = true } },
      RunFrontView, NULL },
    { "overlay", "View", "Dev overlay on / off (tools, settings; the game's rules stay)", 0, { { 0 } }, RunOverlay, NULL },
    { "select", "View", "Select a mover, animal, workshop, stockpile, ... by number (its panel opens), as a click does",
      2, { { .name = "kind", .type = CARG_CHOICE, .choices = selectChoices, .choiceCount = 7 },
           { .name = "n", .type = CARG_INT, .lo = 0, .hi = 1000000 } }, RunSelect, NULL },
    { "objectmenu", "View", "What the selected mover can do on cell X Y (this level): lists it and opens the menu there, as a click does in dollhouse",
      2, { { .name = "x", .type = CARG_INT, .lo = 0, .hi = 100000 }, { .name = "y", .type = CARG_INT, .lo = 0, .hi = 100000 } },
      RunObjectMenu, NULL },
    { "follow", "View", "Camera follows the hovered (or selected) mover; again: off", 0, { { 0 } }, RunFollow, NULL },
    { "graph", "Pathfinding", "Build the HPA* graph", 0, { { 0 } }, RunGraph, NULL },
    { "findpath", "Pathfinding", "Find a path start -> goal with the current algorithm", 0, { { 0 } }, RunFindPath, NULL },
    { "seed", "World/Terrain", "World seed: random or a number",
      1, { { .name = "seed", .type = CARG_CHOICE, .choices = seedChoices, .choiceCount = 1, .lo = 0, .hi = 2000000000 } },
      RunSeed, NULL },
    { "regen", "World/Terrain", "Generate the current terrain again (with the current seed)", 0, { { 0 } }, RunRegen, NULL },
    { "fillwalls", "World/Map Editing", "Fill the viewed level with walls", 0, { { 0 } }, RunFillWalls, NULL },
    { "copymap", "World/Map Editing", "Copy the map as ASCII to the clipboard", 0, { { 0 } }, RunCopyMap, NULL },
    { "animal", "Entities/Animals", "Spawn animals: grazer, steering (grazer), predator, cow (the colony's, grows hungry, has calves)",
      2, { ARG_CHOICE("kind", animalChoices), { .name = "n", .type = CARG_INT, .optional = true, .lo = 1, .hi = 500 } },
      RunAnimal, NULL },
    { "agents", "Entities/Agents", "Steering agents: spawn [n] or repath",
      2, { ARG_CHOICE("what", agentChoices), { .name = "n", .type = CARG_INT, .optional = true, .lo = 1, .hi = 10000 } },
      RunAgents, NULL },
    { "scatter", "Entities/Items", "Spawn items on random walkable cells of the viewed level",
      2, { { .name = "count", .type = CARG_INT, .lo = 1, .hi = 10000 }, { .name = "item", .type = CARG_ITEM } },
      RunScatter, NULL },
    { "stockpile", "Entities/Items", "Spawn a test stockpile: all, red, green or blue",
      1, { ARG_CHOICE("filter", stockpileChoices) }, RunStockpile, NULL },
    { "balance", "Mover Balance", "Mover balance back to its defaults", 1, { ARG_CHOICE("what", balanceChoices) }, RunBalance, NULL },
    { "explode", "World/Explosions", "Blast at the mouse (or x y z): breaks walls and floors (rock too), pushes items by weight, knocks movers back",
      4, { { .name = "power", .type = CARG_FLOAT, .optional = true, .lo = 1, .hi = EXPLOSION_MAX_POWER, .def = 6 },
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } },
      RunExplode, NULL },
    { "blast", "World/Explosions", "Blast of a kind of explosive at the mouse (or x y z): dynamite shatters rock harder, less fire and smoke",
      5, { ARG_CHOICE("kind", blastKindChoices),
           { .name = "power", .type = CARG_FLOAT, .optional = true, .lo = 1, .hi = EXPLOSION_MAX_POWER, .def = 6 },
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } },
      RunBlastKind, NULL },
    { "leak", "World/Explosions", "Fuel vapour leaking out at the mouse (or x y z): heavier than air, it pools in low places; a spark or fire lights it",
      5, { { .name = "seconds", .type = CARG_FLOAT, .optional = true, .lo = 0.1f, .hi = 600, .def = 10 },
           { .name = "rate", .type = CARG_FLOAT, .optional = true, .lo = 0.1f, .hi = 200, .def = 20 },
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } },
      RunLeak, NULL },
    { "light", "World/Explosions", "A spark at the mouse (or x y z): lights fuel vapour there (the flame runs through the whole cloud)",
      3, { { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } },
      RunLightVapour, NULL },
    { "charge", "World/Explosions", "Lit charge at the mouse (or x y z): explodes after the fuse (game seconds)",
      5, { { .name = "power", .type = CARG_FLOAT, .optional = true, .lo = 1, .hi = EXPLOSION_MAX_POWER, .def = 6 },
           { .name = "fuse", .type = CARG_FLOAT, .optional = true, .lo = 0, .hi = 120, .def = 3 },
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } },
      RunCharge, NULL },
    { "money", "Entities/Movers", "Put coins in a mover's purse (negative takes them away): the mover number, else the selected one",
      2, { { .name = "coins", .type = CARG_INT, .lo = -100000, .hi = 100000 },
           { .name = "mover", .type = CARG_INT, .optional = true, .lo = 0, .hi = MAX_MOVERS - 1 } }, RunMoney },
    { "dropmoney", "Entities/Movers", "A mover (number, else the selected one) drops coins from its purse at its feet",
      2, { { .name = "coins", .type = CARG_INT, .lo = 1, .hi = 100000 },
           { .name = "mover", .type = CARG_INT, .optional = true, .lo = 0, .hi = MAX_MOVERS - 1 } }, RunDropMoney },
    { "forsale", "Entities/Stockpiles", "A stockpile (number, else the selected one, else the one at the mouse) sells what lies in it, or stops selling: taking a unit costs its price in coins",
      1, { { .name = "stockpile", .type = CARG_INT, .optional = true, .lo = 0, .hi = MAX_STOCKPILES - 1 } }, RunForSale },
    { "visit", "Entities/Movers", "A mover (guest) visits another (friend) at home: knocks, is let in, stays a while, leaves",
      2, { { .name = "guest", .type = CARG_INT, .lo = 0, .hi = MAX_MOVERS - 1 },
           { .name = "friend", .type = CARG_INT, .lo = 0, .hi = MAX_MOVERS - 1 } },
      RunVisit, NULL },
    { "throw", "Entities/Movers", "A mover (number, else the selected one) fetches something small (its hands, pockets, else the nearest) and throws it at the cell at the mouse (or x y z)",
      4, { { .name = "mover", .type = CARG_INT, .optional = true, .lo = 0, .hi = MAX_MOVERS - 1 },
           { .name = "x", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "y", .type = CARG_INT, .optional = true, .lo = 0, .hi = 4095 },
           { .name = "z", .type = CARG_INT, .optional = true, .lo = 0, .hi = 255 } },
      RunThrow, NULL },
    { "blocked", "Entities/Movers", "List movers that want to go somewhere (job, need, path) but haven't moved for 2 s",
      0, { { 0 } }, RunBlocked, NULL },
    { "support", "World/Explosions", "Count structure cells not connected to the ground (they fall when something next to them changes)",
      0, { { 0 } }, RunSupport, NULL },
    { "cutscene", "Rendering & Debug", "Play the test cutscene", 0, { { 0 } }, RunCutscene, NULL },
    { "shake", "Rendering & Debug", "Screen shake: small, medium, large", 1, { ARG_CHOICE("size", shakeChoices) }, RunShake, NULL },
    { "bar", "Dev", "Open a bottom bar tab and group by name: bar build, bar orders dig",
      1, { { .name = "tab", .type = CARG_TEXT } }, RunBar, NULL },
    { "tooltree", "Dev", "The bottom bar's tools by tab and group, as the active game offers them with the dev UI off (all: every tool, * = dev)",
      1, { { .name = "all", .type = CARG_CHOICE, .optional = true, .choices = tooltreeChoices, .choiceCount = 1 } }, RunToolTree, NULL },
    { "tool", "Dev", "Pick a tool by name, as the find palette does: tool farm, tool wall",
      1, { { .name = "name", .type = CARG_TEXT } }, RunTool, NULL },
    { "find", "Dev", "Search every tool, command, setting, item ... (find /path browses)",
      1, { { .name = "text", .type = CARG_TEXT, .optional = true } }, RunFind, NULL },
    { "spawnmovers", "Entities/Movers", "Replace all movers with N wandering ones (add: keep the current ones)",
      2, { { .name = "n", .type = CARG_INT, .lo = 1, .hi = 100000 }, { .name = "mode", .type = CARG_CHOICE, .optional = true,
           .choices = addChoices, .choiceCount = 1 } },
      RunSpawnMovers, NULL },
    { "addmovers", "Entities/Movers", "Add N wandering movers, keeping the ones there are",
      1, { { .name = "n", .type = CARG_INT, .lo = 1, .hi = 100000 } }, RunAddMovers, NULL },
};
#define COMMAND_COUNT ((int)(sizeof(commandTable) / sizeof(commandTable[0])))

int CommandCount(void) { return COMMAND_COUNT; }
const CommandDef* CommandAt(int i) { return (i >= 0 && i < COMMAND_COUNT) ? &commandTable[i] : NULL; }
const CommandDef* CommandFind(const char* name) {
    for (int i = 0; i < COMMAND_COUNT; i++) if (strcasecmp(commandTable[i].name, name) == 0) return &commandTable[i];
    return NULL;
}

// Parse argv by the row's spec and run it; a bad line prints what was wrong and the usage
static bool RunArgv(const CommandDef* d, int argc, const char** argv) {
    CmdValue v[CMD_MAX_ARGS];
    char err[160], usage[256];
    if (!CommandParse(d, argc, argv, v, err, sizeof(err))) {
        CommandUsage(d, usage, sizeof(usage));
        Say(YELLOW, "%s. Usage: %s", err, usage);
        if (d->status) d->status();
        return false;
    }
    d->run(v);
    return true;
}

static void ConsoleTrampoline(int argc, const char** argv) {
    const CommandDef* d = CommandFind(argv[0]);
    if (d) RunArgv(d, argc, argv);
}

// Past the limit the last rows were silently not commands (2026-12-14: spawnmovers, find)
_Static_assert(COMMAND_COUNT + 4 <= CON_MAX_COMMANDS, "command table outgrew the console: raise CON_MAX_COMMANDS (console.h)");

void Commands_RegisterWithConsole(void) {
    // The console keeps a pointer to the help text: usage + help, made once per row
    static char helpText[COMMAND_COUNT][320];
    for (int i = 0; i < COMMAND_COUNT; i++) {
        char usage[256];
        CommandUsage(&commandTable[i], usage, sizeof(usage));
        snprintf(helpText[i], sizeof(helpText[i]), "%s: %s", commandTable[i].help, usage);
        Console_RegisterCmd(commandTable[i].name, ConsoleTrampoline, helpText[i]);
    }
}

bool CommandRunLine(const char* line) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", line);
    const char* argv[CMD_MAX_ARGS + 8];
    int argc = 0;
    for (char* tok = strtok(buf, " \t"); tok && argc < (int)(sizeof(argv) / sizeof(argv[0])); tok = strtok(NULL, " \t"))
        argv[argc++] = tok;
    if (argc == 0) return false;
    const CommandDef* d = CommandFind(argv[0]);
    if (!d) { Say(YELLOW, "Unknown command: %s", argv[0]); return false; }
    return RunArgv(d, argc, argv);
}

bool CommandButton(float x, float y, const char* label, const char* line) {
    if (!PushButton(x, y, label)) return false;
    CommandRunLine(line);
    return true;
}

float CommandButtonInline(float x, float y, const char* label, const char* line) {
    bool clicked = false;
    float w = PushButtonInline(x, y, label, &clicked);
    if (clicked) CommandRunLine(line);
    return w;
}
