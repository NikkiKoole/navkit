// clothes.c - clothes wear out while worn (see clothes.h)
#include "clothes.h"
#include "mover.h"
#include "items.h"
#include "item_defs.h"
#include "inventory.h"
#include "tool_quality.h"
#include "talk.h"
#include "activity.h"
#include "chase.h"
#include "action_queue.h"
#include "town.h"
#include "../simulation/mood.h"
#include "../core/time.h"
#include "../core/event_log.h"
#include <math.h>

float clothesLifeDays = 40.0f;   // a flax tunic: about a town year and a half (28-day years)
float clothesFetchBelow = 0.25f;
long clothesPutOn = 0;
long clothesWornThrough = 0;
long clothesThrownOut = 0;

static float clothesFetchGap[MAX_MOVERS];   // game seconds before it looks for a piece again
static bool clothesFetching[MAX_MOVERS];    // its queue is the fetch

static bool ClothesValid(int item) {
    return item >= 0 && item < MAX_ITEMS && items[item].active && ItemIsClothing(items[item].type);
}

float ClothesLifeFactor(int itemType) {
    switch (itemType) {
        case ITEM_GRASS_TUNIC:   return 0.5f;   // woven grass
        case ITEM_FLAX_TUNIC:    return 1.0f;
        case ITEM_POCKET_JACKET: return 1.5f;
        case ITEM_LEATHER_VEST:  return 2.0f;
        case ITEM_LEATHER_COAT:  return 2.5f;
        default:                 return 1.0f;
    }
}

float ClothesCondition(int itemIdx) {
    if (!ClothesValid(itemIdx)) return 1.0f;
    float c = 1.0f - items[itemIdx].spoilageTimer;
    return c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
}

void ClothesSetCondition(int itemIdx, float condition) {
    if (!ClothesValid(itemIdx)) return;
    if (condition < 0.0f) condition = 0.0f;
    if (condition > 1.0f) condition = 1.0f;
    items[itemIdx].spoilageTimer = 1.0f - condition;
}

const char* ClothesLabel(float c) {
    if (c <= 0.0f) return "Worn through";
    if (c < CLOTHES_WORN) return "Threadbare";
    if (c < 0.4f) return "Worn";
    if (c < 0.8f) return "Worn in";
    return "New";
}

static void ClothesThrowAway(int moverIdx, int old) {
    EventLog("Mover %d throws out worn %s (item %d)", moverIdx, ItemName(items[old].type), old);
    DropEquippedClothing(moverIdx);   // a pocket jacket's pockets land with it ...
    DeleteItem(old);                  // ... and spill where it lies
}

void ClothesTakeOff(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS) return;
    int old = movers[moverIdx].equippedClothing;
    if (!ClothesValid(old)) return;
    if (ClothesCondition(old) >= clothesFetchBelow) { DropEquippedClothing(moverIdx); return; }
    ClothesThrowAway(moverIdx, old);
    clothesThrownOut++;
}

void ClothesPutOn(int moverIdx, int item) {
    if (moverIdx < 0 || moverIdx >= MAX_MOVERS || !ClothesValid(item)) return;
    ClothesTakeOff(moverIdx);
    if (!MoverWear(moverIdx, item)) return;
    clothesPutOn++;
    AddMoodlet(&movers[moverIdx], MOODLET_NEW_CLOTHES);
    EventLog("Mover %d put on %s (%.0f%%)", moverIdx, ItemName(items[item].type), ClothesCondition(item) * 100.0f);
}

// Part worn, spread by the slot (no random numbers: the sim's sequence stays as it was), as shoes:
// a town's first people don't all need clothes the same week
void ClothesDress(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= moverCount || !movers[moverIdx].active) return;
    Mover* m = &movers[moverIdx];
    if (ClothesValid(m->equippedClothing)) return;
    int idx = SpawnItem(m->x, m->y, m->z, ITEM_FLAX_TUNIC);
    if (idx < 0) return;
    float h = sinf((float)moverIdx * 78.233f + 1.7319f) * 43758.5453f;
    h -= floorf(h);
    ClothesSetCondition(idx, 0.4f + 0.6f * h);
    if (!MoverWear(moverIdx, idx)) DeleteItem(idx);
}

void ClothesDressTown(void) {
    for (int i = 0; i < moverCount; i++)
        if (movers[i].active && TownHomeOf(i) >= 0) ClothesDress(i);
}

void ClothesResetAll(void) {
    for (int i = 0; i < MAX_MOVERS; i++) { clothesFetchGap[i] = 0.0f; clothesFetching[i] = false; }
    clothesPutOn = clothesWornThrough = clothesThrownOut = 0;
}

// Free, nothing pressing (as fetching shoes)
static bool ClothesFree(int i) {
    const Mover* m = &movers[i];
    if (!m->active || m->currentJobId >= 0 || m->freetimeState != FREETIME_NONE || m->isDrafted) return false;
    if (m->transportState != TRANSPORT_NONE) return false;
    if (MoverTalk(i) >= 0 || MoverInActivity(i) || QueueBusy(i) || QueueSuspended(i)) return false;
    return !PlayWantsToStop(i);
}

// The nearest piece on a tailor's rack this mover could take, -1 none
static int ClothesFindPiece(int i) {
    const Mover* m = &movers[i];
    int best = -1;
    float bestD = 1e30f;
    for (int it = 0; it < itemHighWaterMark; it++) {
        const Item* p = &items[it];
        if (!p->active || !ItemIsClothing(p->type) || p->state != ITEM_IN_STOCKPILE || p->reservedBy != -1) continue;
        if ((int)p->z != (int)m->z || p->unreachableCooldown > 0.0f) continue;
        int lot = TownLotAt((int)(p->x / CELL_SIZE), (int)(p->y / CELL_SIZE), (int)p->z);
        if (lot < 0 || townLots[lot].kind != LOT_TAILOR) continue;
        float dx = p->x - m->x, dy = p->y - m->y, d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = it; }
    }
    return best;
}

#define CLOTHES_FETCH_GAP_GH 1.0f   // after a look that found nothing, or a fetch that failed

static void ClothesFetch(int i, int piece) {
    QueueDrop(i);
    QueuePush(i, ActWalkToItem(piece, false));
    QueuePush(i, ActPickUp(piece, false));
    QueuePush(i, (MoverAction){ .type = ACT_PUT_ON_CLOTHES, .target = -1 });
    ReserveItem(piece, i);
    QueueStart(i, QUEUE_FROM_FREETIME);
    clothesFetching[i] = true;
    EventLog("Mover %d fetches new clothes: item %d (clothes %.0f%%)", i, piece,
             ClothesCondition(movers[i].equippedClothing) * 100.0f);
}

void ClothesTick(float dt) {
    bool town = townLotHighWater > 0;
    bool tailor = town && TownLotCount(LOT_TAILOR) > 0;
    // Each mover once a second (staggered, as shoes): wear, the town's moodlets and a fetch
    for (int i = (int)(currentTick % TICK_RATE); i < moverCount; i += TICK_RATE) {
        Mover* m = &movers[i];
        if (!m->active) { clothesFetching[i] = false; continue; }
        int c = m->equippedClothing;
        if (ClothesValid(c) && clothesLifeDays > 0.0f) {
            float life = GameHoursToGameSeconds(24.0f * clothesLifeDays * ClothesLifeFactor(items[c].type));
            items[c].spoilageTimer += dt * TICK_RATE / life;
            if (items[c].spoilageTimer >= 1.0f) {
                ClothesThrowAway(i, c);
                clothesWornThrough++;
            }
        }
        if (!town || TownHomeOf(i) < 0) continue;   // the moodlets and the rack: town people
        float cond = ClothesValid(m->equippedClothing) ? ClothesCondition(m->equippedClothing) : 0.0f;
        if (!ClothesValid(m->equippedClothing)) AddMoodlet(m, MOODLET_NO_CLOTHES);
        else if (cond < CLOTHES_WORN) AddMoodlet(m, MOODLET_WORN_CLOTHES);
        if (clothesFetching[i] && !QueueBusy(i) && !QueueSuspended(i)) {
            clothesFetching[i] = false;
            cond = ClothesValid(m->equippedClothing) ? ClothesCondition(m->equippedClothing) : 0.0f;
            if (cond < clothesFetchBelow) clothesFetchGap[i] = GameHoursToGameSeconds(CLOTHES_FETCH_GAP_GH);   // it failed
        }
        if (clothesFetchGap[i] > 0.0f) { clothesFetchGap[i] -= dt * TICK_RATE; continue; }
        if (!tailor || cond >= clothesFetchBelow || clothesFetching[i] || !ClothesFree(i)) continue;
        int piece = ClothesFindPiece(i);
        if (piece < 0) { clothesFetchGap[i] = GameHoursToGameSeconds(CLOTHES_FETCH_GAP_GH); continue; }
        ClothesFetch(i, piece);
    }
}
