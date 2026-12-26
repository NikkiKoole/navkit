// bottles.c - bottled drinks and the glass bottle loop (see bottles.h)
#include "bottles.h"
#include "town.h"
#include "items.h"
#include "social.h"
#include "../simulation/mood.h"
#include "../simulation/needs.h"
#include "../core/time.h"
#include "../core/event_log.h"
#include <math.h>
#include <string.h>

float bottleTreatGapGH = 6.0f;
int bottleWalkCells = 16;
float colaEnergy = 0.1f;
int townBottleCrate = 32;   // the diner's two drink cells hold 20: the rest stocks the supermarket
float bottleBreakRate = 0.02f;
long bottlesDrunk[2][BOTTLE_PLACES];
long bottlesDropped = 0;
long bottlesBroken = 0;

static float bottleLastGH[MAX_MOVERS];   // game hour of each mover's last bottle (not saved: -1 none)
// Breakage is counted out, not rolled: every 1/bottleBreakRate-th bottle drunk breaks. A random roll
// would shift the run's random sequence (and every later choice) on each drink.
static long bottleBreakDrinks = 0;

void BottlesResetAll(void) {
    for (int i = 0; i < MAX_MOVERS; i++) bottleLastGH[i] = -1.0f;
    memset(bottlesDrunk, 0, sizeof(bottlesDrunk));
    bottlesDropped = 0;
    bottlesBroken = 0;
    bottleBreakDrinks = 0;
}

bool BottleBreaks(int moverIdx) {
    if (bottleBreakRate <= 0.0f) return false;
    double rate = bottleBreakRate;
    long before = (long)(bottleBreakDrinks * rate + 1e-6);
    bottleBreakDrinks++;
    if ((long)(bottleBreakDrinks * rate + 1e-6) == before) return false;
    bottlesBroken++;
    EventLog("Mover %d broke an empty bottle", moverIdx);
    return true;
}

bool ItemIsBottledDrink(int type) { return type == ITEM_BEER || type == ITEM_COLA; }

static float BottleNowGH(void) { return (float)dayNumber * 24.0f + timeOfDay; }

bool BottleDrinkOk(int moverIdx, int itemIdx, bool thirstSearch) {
    if (townLotHighWater == 0 || itemIdx < 0 || itemIdx >= MAX_ITEMS || !items[itemIdx].active) return true;
    int type = items[itemIdx].type;
    if (!ItemIsBottledDrink(type)) return true;
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS) return false;
    // A beer once it's dark (off work), a cola while it's light
    if ((type == ITEM_BEER) != IsSkyDark()) return false;
    if (bottleLastGH[moverIdx] >= 0.0f && BottleNowGH() - bottleLastGH[moverIdx] < bottleTreatGapGH) return false;
    if (thirstSearch) {
        const Mover* m = &movers[moverIdx];
        float dx = (items[itemIdx].x - m->x) / CELL_SIZE, dy = (items[itemIdx].y - m->y) / CELL_SIZE;
        if ((int)items[itemIdx].z != (int)m->z || dx * dx + dy * dy > (float)(bottleWalkCells * bottleWalkCells)) return false;
    }
    return true;
}

int BottleForTable(int moverIdx, int lot) {
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active || moverIdx < 0 || moverIdx >= moverCount) return -1;
    const TownLot* L = &townLots[lot];
    const Mover* m = &movers[moverIdx];
    int best = -1;
    float bestD = 1e30f;
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || !ItemIsBottledDrink(it->type) || it->state != ITEM_IN_STOCKPILE || it->reservedBy != -1) continue;
        if ((int)it->z != L->z || it->unreachableCooldown > 0.0f) continue;
        int x = (int)(it->x / CELL_SIZE), y = (int)(it->y / CELL_SIZE);
        if (x < L->x1 || x > L->x2 || y < L->y1 || y > L->y2) continue;
        if (!BottleDrinkOk(moverIdx, i, false)) continue;
        float dx = it->x - m->x, dy = it->y - m->y, d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void BottleDrunk(int moverIdx, int type) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS || !ItemIsBottledDrink(type)) return;
    Mover* m = &movers[moverIdx];
    bottleLastGH[moverIdx] = BottleNowGH();
    int lot = TownLotAt((int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), (int)m->z);
    BottlePlace at = BOTTLE_ELSEWHERE;
    if (lot >= 0 && townLots[lot].kind == LOT_DINER) at = BOTTLE_AT_DINER;
    else if (lot >= 0 && townLots[lot].kind == LOT_MARKET) at = BOTTLE_AT_MARKET;
    bottlesDrunk[type == ITEM_BEER ? 0 : 1][at]++;
    if (type == ITEM_COLA) {
        AddMoodlet(m, MOODLET_COLA);
        if (energyEnabled) m->energy = fminf(1.0f, m->energy + colaEnergy);
    } else {
        // A beer with someone counts for company: a little of what an evening together gives
        int with[4];
        bool company = SocialActive() && SocialCompany(moverIdx, with, 4) > 0;
        AddMoodlet(m, company ? MOODLET_BEER_IN_COMPANY : MOODLET_BEER);
        if (company) moverSocial[moverIdx] = fminf(1.0f, moverSocial[moverIdx] + 0.1f);
    }
    EventLog("Mover %d drank a %s (%s)", moverIdx, ItemName(type),
             at == BOTTLE_AT_DINER ? "diner" : at == BOTTLE_AT_MARKET ? "supermarket" : "elsewhere");
}

void BottleNoteDropped(void) { bottlesDropped++; }

int TownBottlesOut(void) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || it->type != ITEM_EMPTY_BOTTLE) continue;
        int lot = TownLotAt((int)(it->x / CELL_SIZE), (int)(it->y / CELL_SIZE), (int)it->z);
        if (lot >= 0 && (townLots[lot].kind == LOT_BREWERY || townLots[lot].kind == LOT_GLASS_KILN)) continue;   // new ones at a kiln were never out
        n += it->stackCount;
    }
    return n;
}

long TownBottlesReturned(void) {
    long r = bottlesDropped - TownBottlesOut();
    return r > 0 ? r : 0;
}
