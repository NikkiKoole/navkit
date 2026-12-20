// shoes.c - shoes wear out by walking (see shoes.h)
#include "shoes.h"
#include "talk.h"
#include "activity.h"
#include "chase.h"
#include "action_queue.h"
#include "town.h"
#include "items.h"
#include "stockpiles.h"
#include "../simulation/mood.h"
#include "../core/time.h"
#include "../simulation/balance.h"
#include "../core/event_log.h"
#include <math.h>
#include <string.h>

float moverShoes[MAX_MOVERS];
float shoeLifeCells = 30000.0f;   // ~50 days: a town person walks ~560 cells a day (2026-12-20)
float shoesFetchBelow = 0.25f;
long shoesBought = 0;
double shoesCellsWalked = 0.0;

// Where each mover was at its last sample (not saved: the first sample after a load starts over)
static float shoesLastX[MAX_MOVERS], shoesLastY[MAX_MOVERS];
static int shoesLastZ[MAX_MOVERS];
static bool shoesLastValid[MAX_MOVERS];
static float shoesFetchGap[MAX_MOVERS];   // game seconds before it looks for a pair again
static bool shoesFetching[MAX_MOVERS];    // its queue is the fetch (for the log)

// Part worn, spread by the slot (no random numbers: the sim's sequence stays as it was): a town's
// first people don't all need shoes the same week
void ShoesResetMover(int i) {
    if (i < 0 || i >= MAX_MOVERS) return;
    float h = sinf((float)i * 12.9898f + 4.1414f) * 43758.5453f;
    h -= floorf(h);
    moverShoes[i] = 0.35f + 0.65f * h;
    shoesLastValid[i] = false;
    shoesFetchGap[i] = 0.0f;
    shoesFetching[i] = false;
}

void ShoesResetAll(void) {
    for (int i = 0; i < MAX_MOVERS; i++) ShoesResetMover(i);
    shoesBought = 0;
    shoesCellsWalked = 0.0;
}

const char* ShoesLabel(float s) {
    if (s <= 0.0f) return "Barefoot";
    if (s < SHOES_WORN) return "Worn through";
    if (s < 0.4f) return "Worn";
    if (s < 0.8f) return "Broken in";
    return "New";
}

// Free, nothing pressing (as going out for company, social.c)
static bool ShoesFree(int i) {
    const Mover* m = &movers[i];
    if (!m->active || m->currentJobId >= 0 || m->freetimeState != FREETIME_NONE || m->isDrafted) return false;
    if (m->transportState != TRANSPORT_NONE) return false;
    if (TownHomeOf(i) < 0) return false;   // a newcomer: the town walks it home first
    if (MoverTalk(i) >= 0 || MoverInActivity(i) || QueueBusy(i) || QueueSuspended(i)) return false;
    return !PlayWantsToStop(i);
}

// The nearest pair on a tannery's shelf this mover could take, -1 none
static int ShoesFindPair(int i) {
    const Mover* m = &movers[i];
    int best = -1;
    float bestD = 1e30f;
    for (int it = 0; it < itemHighWaterMark; it++) {
        const Item* p = &items[it];
        if (!p->active || p->type != ITEM_SHOES || p->state != ITEM_IN_STOCKPILE || p->reservedBy != -1) continue;
        if ((int)p->z != (int)m->z || p->unreachableCooldown > 0.0f) continue;
        int lot = TownLotAt((int)(p->x / CELL_SIZE), (int)(p->y / CELL_SIZE), (int)p->z);
        if (lot < 0 || townLots[lot].kind != LOT_TANNERY) continue;
        float dx = p->x - m->x, dy = p->y - m->y, d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = it; }
    }
    return best;
}

#define SHOES_FETCH_GAP_GH 1.0f   // after a look that found no pair, or a fetch that failed

static void ShoesFetch(int i, int pair) {
    QueueDrop(i);
    QueuePush(i, ActWalkToItem(pair, false));
    QueuePush(i, ActPickUp(pair, false));
    QueuePush(i, (MoverAction){ .type = ACT_PUT_ON_SHOES, .target = -1 });
    ReserveItem(pair, i);
    QueueStart(i, QUEUE_FROM_FREETIME);
    shoesFetching[i] = true;
    EventLog("Mover %d fetches new shoes: item %d (shoes %.0f%%)", i, pair, moverShoes[i] * 100.0f);
}

void ShoesPutOn(int i, int item) {
    if (i < 0 || i >= MAX_MOVERS) return;
    if (item >= 0 && item < MAX_ITEMS && items[item].active) DeleteItem(item);
    moverShoes[i] = 1.0f;
    shoesBought++;
    AddMoodlet(&movers[i], MOODLET_NEW_SHOES);
    EventLog("Mover %d put on new shoes", i);
}

void ShoesTick(float dt) {
    if (townLotHighWater == 0) return;
    bool tannery = TownLotCount(LOT_TANNERY) > 0;
    // Each mover once a second (staggered, as going out): the way walked since, its moodlets, a fetch
    for (int i = (int)(currentTick % TICK_RATE); i < moverCount; i += TICK_RATE) {
        Mover* m = &movers[i];
        if (!m->active) { shoesLastValid[i] = false; continue; }
        if (shoesLastValid[i] && shoesLastZ[i] == (int)m->z) {
            float dx = (m->x - shoesLastX[i]) / CELL_SIZE, dy = (m->y - shoesLastY[i]) / CELL_SIZE;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < 30.0f) {   // more in a second: carried, a ride, a load: not walked
                shoesCellsWalked += d;
                if (moverShoes[i] > 0.0f && shoeLifeCells > 0.0f) {
                    moverShoes[i] -= d / shoeLifeCells;
                    if (moverShoes[i] < 0.0f) moverShoes[i] = 0.0f;
                }
            }
        }
        shoesLastX[i] = m->x; shoesLastY[i] = m->y; shoesLastZ[i] = (int)m->z; shoesLastValid[i] = true;
        if (moverShoes[i] <= 0.0f) AddMoodlet(m, MOODLET_BAREFOOT);
        else if (moverShoes[i] < SHOES_WORN) AddMoodlet(m, MOODLET_WORN_SHOES);
        if (shoesFetching[i] && !QueueBusy(i) && !QueueSuspended(i)) {
            shoesFetching[i] = false;
            if (moverShoes[i] < shoesFetchBelow) shoesFetchGap[i] = GameHoursToGameSeconds(SHOES_FETCH_GAP_GH);   // it failed
        }
        if (shoesFetchGap[i] > 0.0f) { shoesFetchGap[i] -= dt * TICK_RATE; continue; }
        if (!tannery || moverShoes[i] >= shoesFetchBelow || shoesFetching[i] || !ShoesFree(i)) continue;
        int pair = ShoesFindPair(i);
        if (pair < 0) { shoesFetchGap[i] = GameHoursToGameSeconds(SHOES_FETCH_GAP_GH); continue; }
        ShoesFetch(i, pair);
    }
}
