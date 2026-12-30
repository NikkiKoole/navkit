// action_queue.c - a mover's queue of small steps (see action_queue.h)
#include "action_queue.h"
#include "widetrack.h"
#include "money.h"
#include "talk.h"
#include "chase.h"
#include "social.h"
#include "town.h"
#include "items.h"
#include "item_defs.h"
#include "inventory.h"
#include "furniture.h"
#include "stockpiles.h"
#include "stacking.h"
#include "../simulation/needs.h"
#include "../simulation/balance.h"
#include "../core/event_log.h"
#include "../core/time.h"
#include "../world/pathfinding.h"
#include "../world/cell_defs.h"
#include "jobs.h"
#include "namegen.h"
#include "containers.h"
#include "places.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <stdarg.h>
#include "../simulation/floordirt.h"
#include "shoes.h"
#include "clothes.h"
#include "bottles.h"

MoverQueue moverQueues[MAX_MOVERS];
bool sitToEat = true;
bool dinerStay = true;
bool queueYieldsToNeeds = true;

#define QUEUE_WALK_SLACK      3.0f   // a walk may take 3x the straight line (detours, stairs)
#define QUEUE_WALK_MIN_GH     0.5f   // ... and at least this long before it gives up
#define QUEUE_NO_WAY_REPATHS  3      // repaths that found no path: there is no way there
#define SIT_TO_EAT_RADIUS     10     // cells: a seat further away isn't worth carrying food to
#define DINER_STAY_GH         1.0f   // after a meal at a meeting place: stays up to this in company
#define DINER_STAY_ALONE_MIN  15     // and this many game minutes alone

void QueueReset(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    memset(q, 0, sizeof(*q));
    q->heldItem = -1;
    q->seat = -1;
}

void QueueResetAll(void) {
    for (int i = 0; i < MAX_MOVERS; i++) QueueReset(i);
}

void QueueReserveAfterLoad(void) {
    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active || (!QueueBusy(i) && !QueueSuspended(i))) continue;
        const MoverQueue* q = &moverQueues[i];
        int want[MAX_MOVER_ACTIONS + 2 * MAX_INTERACTIONS], n = 0;
        for (int s = q->current; s < q->count; s++)
            if (q->steps[s].type == ACT_PICK_UP && q->steps[s].targetKind == ATGT_ITEM) want[n++] = q->steps[s].target;
        for (int k = 1; k < q->itemCount; k++) {
            int kind = q->items[k].kind;
            if (kind == INT_EAT || kind == INT_PICK_UP || kind == INT_PICK_UP_MONEY || kind == INT_SIT_THEN_EAT) want[n++] = q->items[k].target;
            if (q->items[k].drink >= 0) want[n++] = q->items[k].drink;
        }
        for (int k = 0; k < n; k++) {
            int t = want[k];
            if (t >= 0 && t < MAX_ITEMS && items[t].active && items[t].reservedBy == -1 && !ItemInMoverHands(i, t))
                ReserveItem(t, i);
        }
    }
}

bool QueuePush(int moverIdx, MoverAction a) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (q->count >= MAX_MOVER_ACTIONS) return false;
    a.started = 0;
    a.progress = 0;
    q->steps[q->count++] = a;
    return true;
}

bool QueueInsert(int moverIdx, int pos, const MoverAction* steps, int n) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (n <= 0) return true;
    if (q->count + n > MAX_MOVER_ACTIONS) return false;
    if (pos < q->current) pos = q->current;
    if (pos > q->count) pos = q->count;
    memmove(&q->steps[pos + n], &q->steps[pos], sizeof(MoverAction) * (size_t)(q->count - pos));
    for (int i = 0; i < n; i++) {
        q->steps[pos + i] = steps[i];
        q->steps[pos + i].started = 0;
        q->steps[pos + i].progress = 0;
    }
    q->count = (uint8_t)(q->count + n);
    return true;
}

bool QueueBusy(int moverIdx) { return movers[moverIdx].freetimeState == FREETIME_QUEUE; }

// The head's steps, from its kind: exactly the steps each caller used to push itself
static void QExpandHead(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    const Interaction it = q->items[0];
    q->count = 0;
    q->current = 0;
    q->source = it.source;
    int t = it.target;
    switch (it.kind) {
        case INT_GO:            QueuePush(moverIdx, ActWalkToCell(it.x, it.y, it.z, false)); break;
        case INT_EAT:           QueuePush(moverIdx, ActWalkToItem(t, false)); QueuePush(moverIdx, ActPickUp(t, false));
                                QueuePush(moverIdx, ActEatHeld()); break;
        case INT_PICK_UP:       QueuePush(moverIdx, ActWalkToItem(t, false)); QueuePush(moverIdx, ActPickUp(t, false));
                                QueuePush(moverIdx, ActStowHeld()); break;
        case INT_PICK_UP_MONEY: QueuePush(moverIdx, ActWalkToItem(t, false)); QueuePush(moverIdx, ActPickUp(t, false)); break;
        case INT_SIT:           QueuePush(moverIdx, ActWalkToFurniture(t, false)); QueuePush(moverIdx, ActSit(t, false));
                                QueuePush(moverIdx, ActWait(it.duration)); break;
        case INT_SEARCH_BIN:    QueuePush(moverIdx, ActWalkToItem(t, false)); QueuePush(moverIdx, ActSearchBin(t)); break;
        case INT_CASH_IN:       QueuePush(moverIdx, ActWalkToFurniture(t, false)); QueuePush(moverIdx, ActCashIn(t)); break;
        case INT_USE_FURNITURE: QueuePush(moverIdx, ActUseFurniture(t, it.aux)); break;
        case INT_RIDE_WIDE:     QueuePush(moverIdx, ActRideWide(t, it.aux, it.x, it.y, it.z)); break;
        case INT_SIT_THEN_EAT: {
            QueuePush(moverIdx, ActPickUp(t, false));
            if (it.drink >= 0) { QueuePush(moverIdx, ActWalkToItem(it.drink, true)); QueuePush(moverIdx, ActPickUp(it.drink, true)); }
            QueuePush(moverIdx, ActWalkToFurniture(it.target2, true));   // can't get there: eat where it stands
            QueuePush(moverIdx, ActSit(it.target2, true));
            QueuePush(moverIdx, ActEatHeld());
            if (it.drink >= 0) QueuePush(moverIdx, ActDrinkHeld());
            // At a meeting place (a town's diner) it stays on a while after the meal: a quarter hour alone,
            // up to an hour in company. Lingering only while someone at its table still ate, the diner's
            // eaters sat alone: burgers go quickly and 10-18 a day seldom overlap (0.16 h of company a day)
            const Furniture* seat = (it.target2 >= 0 && it.target2 < MAX_FURNITURE && furniture[it.target2].active) ? &furniture[it.target2] : NULL;
            if (dinerStay && seat && TownMeetingPlace(moverIdx, seat->x, seat->y, seat->z) > 0.0f)
                QueuePush(moverIdx, ActSocialiseAlone(GameHoursToGameSeconds(DINER_STAY_GH), DINER_STAY_ALONE_MIN));
            else
                QueuePush(moverIdx, ActLinger(GameHoursToGameSeconds(LINGER_MAX_GH)));   // company at the table
            break;
        }
        case INT_TIDY:          QueuePush(moverIdx, ActWalkToCell(it.x, it.y, it.z, false)); QueuePush(moverIdx, ActTidy(it.x, it.y, it.z, it.duration)); break;
        case INT_STAND:         QueuePush(moverIdx, ActWalkToCell(it.x, it.y, it.z, false)); QueuePush(moverIdx, ActWait(it.duration)); break;
        case INT_GO_OUT:
            if (it.drink >= 0) { QueuePush(moverIdx, ActWalkToItem(it.drink, true)); QueuePush(moverIdx, ActPickUp(it.drink, true)); }
            QueuePush(moverIdx, ActWalkToFurniture(t, false)); QueuePush(moverIdx, ActSit(t, false));
            if (it.drink >= 0) QueuePush(moverIdx, ActDrinkHeld());
            QueuePush(moverIdx, ActSocialise(it.duration)); break;
        default: break;         // INT_STEPS: its steps were pushed as they are
    }
}

bool QueueAdd(int moverIdx, Interaction it) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (q->itemCount >= MAX_INTERACTIONS) return false;
    q->items[q->itemCount++] = it;
    if (q->itemCount == 1) QExpandHead(moverIdx);
    return true;
}

// The head is done: the next interaction becomes the head. False: nothing waits
static bool QNextInteraction(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (q->itemCount <= 1) return false;
    memmove(&q->items[0], &q->items[1], sizeof(Interaction) * (size_t)(q->itemCount - 1));
    q->itemCount--;
    QExpandHead(moverIdx);
    return true;
}

void QueueStart(int moverIdx, QueueSource src) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (q->itemCount == 0) {   // steps pushed as they are: one interaction of its own
        q->items[0] = IntAt(INT_STEPS, src, -1);
        q->itemCount = 1;
    }
    q->current = 0;
    q->source = (uint8_t)src;
    movers[moverIdx].freetimeState = FREETIME_QUEUE;
    movers[moverIdx].needTarget = -1;
}

// Items this queue reserved but never got into a hand go back (a held one stays held: the
// mover eats it from its hands later, EatFromInventory)
static void QReleaseQueueItems(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    for (int s = 0; s < q->count; s++) {
        const MoverAction* a = &q->steps[s];
        if (a->targetKind != ATGT_ITEM || a->target < 0 || a->target >= MAX_ITEMS) continue;
        Item* it = &items[a->target];
        if (it->active && it->reservedBy == moverIdx && !ItemInMoverHands(moverIdx, a->target) &&
            !ItemIsMoverGear(moverIdx, a->target))
            ReleaseItemReservation(a->target);
    }
    for (int k = 1; k < q->itemCount; k++) {   // what waits reserved its item (and drink) when it was queued
        int kind = q->items[k].kind;
        bool hasItem = kind == INT_EAT || kind == INT_PICK_UP || kind == INT_PICK_UP_MONEY || kind == INT_SIT_THEN_EAT;
        int ts[2] = { hasItem ? q->items[k].target : -1, q->items[k].drink };
        for (int j = 0; j < 2; j++) {
            int t = ts[j];
            if (t < 0 || t >= MAX_ITEMS || !items[t].active) continue;
            if (items[t].reservedBy == moverIdx && !ItemInMoverHands(moverIdx, t) && !ItemIsMoverGear(moverIdx, t))
                ReleaseItemReservation(t);
        }
    }
}

// Before a new queue: let go of what an old one (put aside for a need) still holds, its seat and
// items, without touching the free-time state. QueueReset alone kept the seat reserved for good:
// staying on at the diner, a thirsty eater's queue was put aside, its next meal reset it, and in
// a few days every diner chair was held by nobody (0 meals seated a day, 12-15 before).
void QueueDrop(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (q->count > 0 || q->itemCount > 0) {
        if (q->seat >= 0) ReleaseFurniture(q->seat, moverIdx);
        QReleaseQueueItems(moverIdx);
    }
    QueueReset(moverIdx);
}

void QueueEnd(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    WideRideCancel(moverIdx);   // out of a stop's line, or off a cart (widetrack.h)
    if (q->seat >= 0) ReleaseFurniture(q->seat, moverIdx);
    QReleaseQueueItems(moverIdx);
    // A bottle or cup of draft it took for the table and never drank goes down here (nothing drinks
    // from the hands: it would hold it for good); a hauler takes it back to a shelf
    for (int s = 0; s < q->count; s++) {
        if (q->steps[s].type != ACT_DRINK) continue;
        for (int h = 0; h < 2; h++) {
            int it = movers[moverIdx].hands[h];
            if (it >= 0 && it < MAX_ITEMS && items[it].active && ItemIsTreatDrink(items[it].type)) MoverDropHand(moverIdx, h);
        }
        break;
    }
    Mover* m = &movers[moverIdx];
    if (m->freetimeState == FREETIME_QUEUE) m->freetimeState = FREETIME_NONE;
    m->needTarget = -1;
    QueueReset(moverIdx);
}

// ---------------------------------------------------------------------------
// Steps
// ---------------------------------------------------------------------------

typedef enum { STEP_RUNNING, STEP_DONE, STEP_FAILED } StepResult;

static int QMoverCellX(const Mover* m) { return (int)(m->x / CELL_SIZE); }
static int QMoverCellY(const Mover* m) { return (int)(m->y / CELL_SIZE); }

static bool QItemValid(int i) { return i >= 0 && i < MAX_ITEMS && items[i].active; }
static bool QFurnitureValid(int f) { return f >= 0 && f < MAX_FURNITURE && furniture[f].active; }

// Where a step's target is (false: gone)
static bool QTargetCell(const MoverAction* a, int* x, int* y, int* z) {
    switch (a->targetKind) {
        case ATGT_CELL: *x = a->x; *y = a->y; *z = a->z; return true;
        case ATGT_ITEM:
            if (!QItemValid(a->target)) return false;
            *x = (int)(items[a->target].x / CELL_SIZE); *y = (int)(items[a->target].y / CELL_SIZE);
            *z = (int)items[a->target].z;
            return true;
        case ATGT_FURNITURE:
            if (!QFurnitureValid(a->target)) return false;
            *x = furniture[a->target].x; *y = furniture[a->target].y; *z = furniture[a->target].z;
            return true;
        default: return false;
    }
}

static bool QAtCell(const Mover* m, int x, int y, int z) {
    return QMoverCellX(m) == x && QMoverCellY(m) == y && (int)m->z == z;
}

static bool QItemWithinReach(const Mover* m, int i) {
    return MoverCanReach(m, items[i].x, items[i].y, (int)items[i].z);
}

static void QStopWalking(Mover* m) {
    m->pathLength = 0;
    m->pathIndex = -1;
    m->needsRepath = false;
}

static StepResult QStepWalkTo(int moverIdx, MoverAction* a) {
    Mover* m = &movers[moverIdx];
    int x, y, z;
    if (!QTargetCell(a, &x, &y, &z)) return STEP_FAILED;
    if (a->targetKind == ATGT_ITEM && ItemInMoverHands(moverIdx, a->target)) return STEP_DONE;
    bool arrived = QAtCell(m, x, y, z) || (a->targetKind == ATGT_ITEM && QItemWithinReach(m, a->target));
    if (arrived) { if (a->started) QStopWalking(m); return STEP_DONE; }
    if (!a->started) {
        a->started = 1;
        m->goal = (Point){ x, y, z };
        m->needsRepath = true;
        moverRepathFails[moverIdx] = 0;
        // The seek clock (as needs.c): slack for the walk itself, so a far target isn't a timeout
        float dx = (x + 0.5f) * CELL_SIZE - m->x, dy = (y + 0.5f) * CELL_SIZE - m->y, dz = (z - m->z) * CELL_SIZE;
        float pxPerGameSecond = m->speed * (60.0f / dayLength);
        a->progress = pxPerGameSecond > 0 ? -QUEUE_WALK_SLACK * sqrtf(dx * dx + dy * dy + dz * dz) / pxPerGameSecond : 0;
        return STEP_RUNNING;
    }
    a->progress += gameDeltaTime;
    if (a->progress > GameHoursToGameSeconds(QUEUE_WALK_MIN_GH) || moverRepathFails[moverIdx] >= QUEUE_NO_WAY_REPATHS) {
        QStopWalking(m);
        return STEP_FAILED;
    }
    return STEP_RUNNING;
}

static StepResult QStepPickUp(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    int it = a->target;
    if (!QItemValid(it)) return STEP_FAILED;
    if (ItemInMoverHands(moverIdx, it)) { q->heldItem = it; return STEP_DONE; }
    if (items[it].reservedBy != -1 && items[it].reservedBy != moverIdx) return STEP_FAILED;
    if (!QItemWithinReach(m, it)) return STEP_FAILED;
    if (ItemIsMoney(items[it].type)) {   // coins go in the purse, all of them, no hand needed (money.h)
        MoverPocketCoins(moverIdx, it);
        a->target = -1;
        return STEP_DONE;
    }
    if (MoverFreeHands(moverIdx) < 1) return STEP_FAILED;
    if (!MoverBuy(moverIdx, it)) return STEP_FAILED;   // a shop: pay first (money.h)
    // One unit: out of a stockpile slot (the rest stays), or off a stack on the ground
    int one = it;
    if (items[it].state == ITEM_IN_STOCKPILE) one = TakeFromStockpileSlot(it, 1);
    else if (items[it].stackCount > 1) {
        one = SplitStack(it, 1);
        if (one >= 0) items[one].state = ITEM_ON_GROUND;
    }
    if (one < 0) return STEP_FAILED;
    if (one != it && items[it].reservedBy == moverIdx) ReleaseItemReservation(it);   // the rest is free again
    if (!MoverHold(moverIdx, one)) return STEP_FAILED;
    a->target = one;   // the unit in hand (QReleaseQueueItems leaves held items alone)
    q->heldItem = one;
    return STEP_DONE;
}

static StepResult QStepSit(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    int f = a->target;
    if (!QFurnitureValid(f) || !QAtCell(m, furniture[f].x, furniture[f].y, furniture[f].z)) return STEP_FAILED;
    q->seat = f;   // held until the queue ends
    QStopWalking(m);
    return STEP_DONE;
}

// Out of the mover's hands (it is about to be eaten)
static void QLetGoOfHeld(int moverIdx, int it) {
    Mover* m = &movers[moverIdx];
    if (m->hands[0] == it) m->hands[0] = -1;
    if (m->hands[1] == it) m->hands[1] = -1;
    MoverRecalcCarried(moverIdx);
}

// The first thing in the mover's hands that is food (edible) or a drink, -1 none
static int QHeldOfKind(int moverIdx, bool food) {
    for (int h = 0; h < 2; h++) {
        int it = movers[moverIdx].hands[h];
        if (!QItemValid(it)) continue;
        if (food ? ItemIsEdible(items[it].type) : (ItemIsDrinkable(items[it].type) != 0)) return it;
    }
    return -1;
}

// What eating or drinking left (a wrapper, a can, an empty bottle) goes away next, as steps of this
// queue (a follow-up, as a sim puts its plate away): after lingering at the table, before what was
// queued after. No room in the queue: dropped here.
static void QTrashFollowUp(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (!MoverHasTrash(moverIdx)) return;
    int pos = q->current + 1;
    while (pos < q->count && q->steps[pos].type == ACT_LINGER) pos++;
    int bin = FindTrashBinFor(moverIdx, MoverTrashType(moverIdx));
    MoverAction follow[2];
    int n = 0;
    if (bin >= 0) { follow[n++] = ActWalkToItem(bin, true); follow[n++] = ActPutTrashIn(bin); }
    else follow[n++] = ActDropTrash();
    if (!QueueInsert(moverIdx, pos, follow, n)) MoverThrowTrash(moverIdx, -1);   // queue full: drop it
}

static StepResult QStepEat(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    int it = a->target >= 0 ? a->target : q->heldItem;
    if (QItemValid(it) && a->target < 0 && !ItemIsEdible(items[it].type)) it = QHeldOfKind(moverIdx, true);   // picked up a drink after the food
    if (!QItemValid(it)) return STEP_FAILED;
    m->timeWithoutProgress = 0.0f;   // still on purpose
    a->progress += gameDeltaTime;
    if (a->progress < GameHoursToGameSeconds(balance.eatingDurationGH)) return STEP_RUNNING;
    bool held = ItemInMoverHands(moverIdx, it);
    if (held) QLetGoOfHeld(moverIdx, it);
    MoverEatItem(m, moverIdx, it);
    // Eating ends with "get rid of the trash", which sets the freetime state (and may send the
    // mover to a bin): the queue keeps going; the trash waits until the queue is done
    m->freetimeState = FREETIME_QUEUE;
    m->needTarget = -1;
    QStopWalking(m);
    if (q->heldItem == it) q->heldItem = -1;
    QTrashFollowUp(moverIdx);
    return STEP_DONE;
}

static StepResult QStepDrink(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    int it = QHeldOfKind(moverIdx, false);
    if (it < 0) return STEP_FAILED;
    m->timeWithoutProgress = 0.0f;   // still on purpose
    a->progress += gameDeltaTime;
    if (a->progress < GameHoursToGameSeconds(balance.drinkingDurationGH)) return STEP_RUNNING;
    QLetGoOfHeld(moverIdx, it);
    if (q->heldItem == it) q->heldItem = -1;
    MoverDrinkItem(m, moverIdx, it);
    // As eating: drinking ends with "get rid of the trash", which sets the freetime state
    m->freetimeState = FREETIME_QUEUE;
    m->needTarget = -1;
    QStopWalking(m);
    QTrashFollowUp(moverIdx);
    return STEP_DONE;
}

static StepResult QStepPutOnShoes(int moverIdx, MoverAction* a) {
    (void)a;
    MoverQueue* q = &moverQueues[moverIdx];
    int it = q->heldItem;
    if (!QItemValid(it) || items[it].type != ITEM_SHOES) return STEP_FAILED;
    QLetGoOfHeld(moverIdx, it);
    q->heldItem = -1;
    ShoesPutOn(moverIdx, it);
    return STEP_DONE;
}

static StepResult QStepPutOnClothes(int moverIdx, MoverAction* a) {
    (void)a;
    MoverQueue* q = &moverQueues[moverIdx];
    int it = q->heldItem;
    if (!QItemValid(it) || !ItemIsClothing(items[it].type)) return STEP_FAILED;
    QLetGoOfHeld(moverIdx, it);
    q->heldItem = -1;
    ClothesPutOn(moverIdx, it);
    return STEP_DONE;
}

static StepResult QStepPutTrashIn(int moverIdx, MoverAction* a) {
    Mover* m = &movers[moverIdx];
    if (!MoverHasTrash(moverIdx)) return STEP_DONE;
    bool reach = QItemValid(a->target) && QItemWithinReach(m, a->target);
    MoverThrowTrash(moverIdx, reach ? a->target : -1);   // out of reach (bin gone, no way): dropped here
    return STEP_DONE;
}

static StepResult QStepDropTrash(int moverIdx, MoverAction* a) {
    (void)a;
    if (MoverHasTrash(moverIdx)) MoverThrowTrash(moverIdx, -1);
    return STEP_DONE;
}

// What a search takes from a bin: empty cans (worth a deposit, City 1999). Food in bins is
// scrounging (needs.c), for the hungry.
static bool WorthCollecting(int it) { return items[it].type == ITEM_EMPTY_CAN; }

static StepResult QStepSearchBin(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    int bin = a->target;
    if (!QItemValid(bin) || !QItemWithinReach(m, bin)) return STEP_FAILED;
    if (!a->started) {
        if (items[bin].reservedBy != -1 && items[bin].reservedBy != moverIdx) {   // someone rummages there
            if (q->source == QUEUE_FROM_PLAYER) AddMessage(TextFormat("%s: someone is searching that bin", MoverDisplayName(moverIdx)), GRAY);
            return STEP_FAILED;
        }
        a->started = 1;
        if (items[bin].reservedBy == -1) ReserveItem(bin, moverIdx);
        QStopWalking(m);
    }
    m->timeWithoutProgress = 0.0f;
    a->progress += gameDeltaTime;
    if (a->progress < GameHoursToGameSeconds(SEARCH_BIN_GH)) return STEP_RUNNING;
    // Take what's worth it until nothing more fits
    int want[64], n = 0;
    for (int c = FirstInContainer(bin); c >= 0 && n < 64; c = NextInContainer(c))
        if (items[c].active && items[c].reservedBy == -1 && WorthCollecting(c)) want[n++] = c;
    int took = 0;
    for (int i = 0; i < n; i++) {
        if (MoverStow(moverIdx, want[i]) == INV_NONE) break;
        took++;
    }
    if (items[bin].reservedBy == moverIdx) ReleaseItemReservation(bin);
    EventLog("Mover %d searched bin %d: took %d of %d cans", moverIdx, bin, took, n);
    if (q->source == QUEUE_FROM_PLAYER) {
        const char* who = MoverDisplayName(moverIdx);
        if (took > 0) AddMessage(TextFormat("%s found %d can%s%s", who, took, took == 1 ? "" : "s", took < n ? " (no room for more)" : ""), SKYBLUE);
        else AddMessage(TextFormat(n > 0 ? "%s: no room to take anything" : "%s: nothing worth taking in that bin", who), GRAY);
    }
    return STEP_DONE;
}

static StepResult QStepCashIn(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    int f = a->target;
    if (!QFurnitureValid(f) || !QAtCell(m, furniture[f].x, furniture[f].y, furniture[f].z)) return STEP_FAILED;
    if (!a->started) {
        a->started = 1;
        a->duration = 0.0f;   // coins earned so far (for the message)
        QStopWalking(m);
        if (BottleMachineShop(f) < 0) {
            if (q->source == QUEUE_FROM_PLAYER) AddMessage(TextFormat("%s: the machine is out of order (no shop nearby to pay)", MoverDisplayName(moverIdx)), GRAY);
            return STEP_FAILED;
        }
    }
    m->timeWithoutProgress = 0.0f;
    a->progress += gameDeltaTime;
    if (a->progress < GameHoursToGameSeconds(CASH_IN_PER_UNIT_GH)) return STEP_RUNNING;
    a->progress = 0.0f;
    int before = MoverCoins(moverIdx);
    if (MoverCashInOne(moverIdx, f)) { a->duration += (float)(MoverCoins(moverIdx) - before); return STEP_RUNNING; }
    // Nothing more to hand in, or the till is short
    int got = (int)a->duration, left = MoverDepositUnits(moverIdx);
    EventLog("Mover %d cashed in at machine %d: %d coins, %d cans left", moverIdx, f, got, left);
    if (q->source == QUEUE_FROM_PLAYER) {
        char mb[24];
        if (got > 0) AddMessage(TextFormat("%s got %s for the cans%s", MoverDisplayName(moverIdx), MoneyFormat(got, mb, sizeof mb),
                                           left > 0 ? " (the till ran out)" : ""), SKYBLUE);
        else AddMessage(TextFormat(left > 0 ? "%s: the till is empty" : "%s: no cans to hand in", MoverDisplayName(moverIdx)), GRAY);
    }
    return STEP_DONE;
}

static StepResult QStepStow(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    int it = a->target >= 0 ? a->target : q->heldItem;
    if (!QItemValid(it) || !ItemInMoverHands(moverIdx, it)) return STEP_DONE;
    // MoverStow leaves a held item where it is: out of the hand first, back in if nothing has room
    QLetGoOfHeld(moverIdx, it);
    InvPlace where = MoverStow(moverIdx, it);
    if (where == INV_NONE) { MoverHold(moverIdx, it); where = INV_HAND; }
    if (where != INV_HAND && q->heldItem == it) q->heldItem = -1;
    return STEP_DONE;
}

static StepResult QStepWait(int moverIdx, MoverAction* a) {
    movers[moverIdx].timeWithoutProgress = 0.0f;
    a->progress += gameDeltaTime;
    return a->progress >= a->duration ? STEP_DONE : STEP_RUNNING;
}

// A ride on a 2-wide cart: the walk to the platform, then the cart has it (widetrack.c) until it
// got off at the stop it was going to
static StepResult QStepRideWide(int moverIdx, MoverAction* a) {
    Mover* m = &movers[moverIdx];
    switch (WideRideState(moverIdx)) {
        case WT_RIDE_ARRIVED:
            WideRideClear(moverIdx);
            return STEP_DONE;
        case WT_RIDE_WAITING:
        case WT_RIDE_RIDING:
        case WT_RIDE_BOARDING:
        case WT_RIDE_ALIGHTING:
            m->timeWithoutProgress = 0.0f;
            return STEP_RUNNING;
        default: break;
    }
    if (a->duration == 0.0f) {   // walking to the platform
        StepResult r = QStepWalkTo(moverIdx, a);
        if (r != STEP_DONE) return r;
        a->duration = 1.0f;
    }
    if (!WideRideJoin(moverIdx, a->target, a->pad)) return STEP_FAILED;
    QStopWalking(m);
    return STEP_RUNNING;
}

// Cleaning the floor where it stands (the walk before it brought it here)
static StepResult QStepTidy(int moverIdx, MoverAction* a) {
    Mover* m = &movers[moverIdx];
    if (!QAtCell(m, a->x, a->y, a->z)) return STEP_FAILED;
    m->timeWithoutProgress = 0.0f;
    a->progress += gameDeltaTime;
    if (a->progress < a->duration) return STEP_RUNNING;
    CleanFloorDirt(a->x, a->y, a->z, DIRT_CLEAN_AMOUNT);
    return STEP_DONE;
}

// The table (CAP_FLAT_SURFACE: table, desk) next to a seat, -1 = none
static int QTableOfSeat(int seat) {
    if (!QFurnitureValid(seat)) return -1;
    const Furniture* s = &furniture[seat];
    for (int f = 0; f < furnitureHighWater; f++) {
        if (!furniture[f].active || f == seat || furniture[f].z != s->z) continue;
        if (!(GetFurnitureDef(furniture[f].type)->capabilities & CAP_FLAT_SURFACE)) continue;
        if (abs(furniture[f].x - s->x) <= 1 && abs(furniture[f].y - s->y) <= 1) return f;
    }
    return -1;
}

int QueueTableOfSeat(int seat) { return QTableOfSeat(seat); }

// Someone else eating in a seat at this table right now, or sitting there for company
static bool QOtherDinerEating(int moverIdx, int table) {
    for (int j = 0; j < moverCount; j++) {
        if (j == moverIdx || !movers[j].active || !QueueBusy(j)) continue;
        const MoverQueue* q = &moverQueues[j];
        if (q->current >= q->count || q->seat < 0) continue;
        if (q->steps[q->current].type != ACT_EAT && q->steps[q->current].type != ACT_SOCIALISE) continue;
        if (QTableOfSeat(q->seat) == table) return true;
    }
    return false;
}

// Linger after the meal while a tablemate still eats (company: table talk, talk.c)
static StepResult QStepLinger(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (!a->started) { a->started = 1; a->target = QTableOfSeat(q->seat); }
    if (a->target < 0 || !QOtherDinerEating(moverIdx, a->target)) return STEP_DONE;
    movers[moverIdx].timeWithoutProgress = 0.0f;
    a->progress += gameDeltaTime;
    return a->progress >= a->duration ? STEP_DONE : STEP_RUNNING;
}

// Out for company (social.c): stays while someone seated at a table near by keeps it company
// (eating, lingering, out for company too), up to its time; alone, it gives up after
// SOCIALISE_ALONE_GH. A need puts it aside (QueueSoft): hungry, the nearest food is the diner's
// burgers, eaten at its tables.
static StepResult QStepSocialise(int moverIdx, MoverAction* a) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    if (!a->started) { a->started = 1; a->target = QTableOfSeat(q->seat); }
    if (a->target < 0) return STEP_DONE;
    m->timeWithoutProgress = 0.0f;
    a->progress += gameDeltaTime;
    bool company = false;
    for (int j = 0; j < moverCount && !company; j++) company = SocialSeatedNear(moverIdx, j);
    float alone = a->pad > 0 ? a->pad / 60.0f : SOCIALISE_ALONE_GH;
    if (!company && a->progress >= GameHoursToGameSeconds(alone)) return STEP_DONE;
    return a->progress >= a->duration ? STEP_DONE : STEP_RUNNING;
}

// ---------------------------------------------------------------------------
// Interrupt and resume
// ---------------------------------------------------------------------------

bool QueueSuspended(int moverIdx) { return moverQueues[moverIdx].suspended != 0; }

// A step still to come eats: hunger is what the queue is about, it doesn't interrupt for it
static bool QueueWillEat(int moverIdx) {
    const MoverQueue* q = &moverQueues[moverIdx];
    for (int s = q->current; s < q->count; s++) if (q->steps[s].type == ACT_EAT) return true;
    for (int k = 1; k < q->itemCount; k++)
        if (q->items[k].kind == INT_EAT || q->items[k].kind == INT_SIT_THEN_EAT) return true;
    return false;
}

// Sitting out for company is no errand: it gives way to any need a free mover would go and see
// to (a drink, the toilet, a meal), not only a critical one, and is taken up again after. Ended
// there, an outing lasted till the first drink (people drink four times a day) and those asked
// along got up before the one who asked arrived.
// Soft: a stay for company ahead and no meal before it. A meal at the diner then a stay counted
// as soft from its first step: the hunger it went to eat for put it aside at once, and the eater
// looped (find a burger, sit down, put aside) and never ate there
static bool QueueSoft(int moverIdx) {
    const MoverQueue* q = &moverQueues[moverIdx];
    for (int s = q->current; s < q->count; s++) {
        if (q->steps[s].type == ACT_EAT) return false;
        if (q->steps[s].type == ACT_SOCIALISE) return true;
    }
    return false;
}
bool QueueWantsInterrupt(int moverIdx) {
    if (!queueYieldsToNeeds || !QueueBusy(moverIdx)) return false;
    if (movers[moverIdx].needSearchCooldown > 0.0f) return false;   // looked in vain just now: carry on
    if (WideRideState(moverIdx) != WT_RIDE_NONE) return false;      // in a stop's line or on a cart: sees it through
    if (QueueSoft(moverIdx)) return PlayWantsToStop(moverIdx);
    return MoverHasCriticalNeed(moverIdx, QueueWillEat(moverIdx));
}

bool QueueReadyToResume(int moverIdx) {
    if (!moverQueues[moverIdx].suspended) return false;
    if (movers[moverIdx].needSearchCooldown > 0.0f) return true;
    if (QueueSoft(moverIdx)) return !PlayWantsToStop(moverIdx);
    return !MoverHasCriticalNeed(moverIdx, QueueWillEat(moverIdx));
}

void QueueSuspend(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    Mover* m = &movers[moverIdx];
    q->suspended = 1;
    if (q->current < q->count) q->steps[q->current].started = 0;   // a walk plans again on resume
    QStopWalking(m);
    m->freetimeState = FREETIME_NONE;
    m->needTarget = -1;
    EventLog("Mover %d queue put aside at step %d for a critical need", moverIdx, q->current);
}

void QueueResume(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    if (!q->suspended) return;
    q->suspended = 0;
    if (q->current < q->count) q->steps[q->current].started = 0;
    // A meal put aside (toilet, ...): back to the seat first, then eat / linger on
    if (q->seat >= 0 && q->current < q->count && QFurnitureValid(q->seat) &&
        (q->steps[q->current].type == ACT_EAT || q->steps[q->current].type == ACT_LINGER ||
         q->steps[q->current].type == ACT_SOCIALISE || q->steps[q->current].type == ACT_DRINK) &&
        !QAtCell(&movers[moverIdx], furniture[q->seat].x, furniture[q->seat].y, furniture[q->seat].z)) {
        MoverAction back[2] = { ActWalkToFurniture(q->seat, true), ActSit(q->seat, true) };
        QueueInsert(moverIdx, q->current, back, 2);
    }
    movers[moverIdx].freetimeState = FREETIME_QUEUE;
    movers[moverIdx].needTarget = -1;
    EventLog("Mover %d queue resumed at step %d", moverIdx, q->current);
}

// The queue ran out or a required step failed: end it, then what eating left goes to a bin
static void QueueFinish(int moverIdx) {
    QueueEnd(moverIdx);
    MoverGetRidOfTrash(&movers[moverIdx], moverIdx);
}

void QueueTick(int moverIdx) {
    MoverQueue* q = &moverQueues[moverIdx];
    // Several instant steps (pick up, sit) can finish in one tick; a running one ends the tick
    for (int guard = 0; guard < MAX_MOVER_ACTIONS * 2; guard++) {
        if (q->current >= q->count && !QNextInteraction(moverIdx)) { QueueFinish(moverIdx); return; }
        if (q->current >= q->count) continue;   // an interaction with no steps: on to the next
        MoverAction* a = &q->steps[q->current];
        if (a->type == ACT_USE_FURNITURE) {   // the need takes over (needs.c): the queue ends here
            int f = a->target;
            NeedUse use = (NeedUse)a->pad;
            bool player = q->source == QUEUE_FROM_PLAYER;
            QueueEnd(moverIdx);
            const char* why = NeedUseWhyNot(moverIdx, f, use);
            if (why || !NeedStartUseAt(moverIdx, f, use)) {
                if (player) AddMessage(TextFormat("%s: %s", MoverDisplayName(moverIdx), why ? why : "can't"), GRAY);
                MoverGetRidOfTrash(&movers[moverIdx], moverIdx);
            }
            return;
        }
        StepResult r = STEP_FAILED;
        switch (a->type) {
            case ACT_WALK_TO: r = QStepWalkTo(moverIdx, a); break;
            case ACT_PICK_UP: r = QStepPickUp(moverIdx, a); break;
            case ACT_SIT:     r = QStepSit(moverIdx, a); break;
            case ACT_EAT:     r = QStepEat(moverIdx, a); break;
            case ACT_WAIT:    r = QStepWait(moverIdx, a); break;
            case ACT_LINGER:  r = QStepLinger(moverIdx, a); break;
            case ACT_SOCIALISE: r = QStepSocialise(moverIdx, a); break;
            case ACT_PUT_TRASH_IN: r = QStepPutTrashIn(moverIdx, a); break;
            case ACT_DROP_TRASH:   r = QStepDropTrash(moverIdx, a); break;
            case ACT_SEARCH_BIN:   r = QStepSearchBin(moverIdx, a); break;
            case ACT_STOW:         r = QStepStow(moverIdx, a); break;
            case ACT_CASH_IN:      r = QStepCashIn(moverIdx, a); break;
            case ACT_TIDY:         r = QStepTidy(moverIdx, a); break;
            case ACT_RIDE_WIDE:    r = QStepRideWide(moverIdx, a); break;
            case ACT_PUT_ON_SHOES: r = QStepPutOnShoes(moverIdx, a); break;
            case ACT_DRINK:        r = QStepDrink(moverIdx, a); break;
            case ACT_PUT_ON_CLOTHES: r = QStepPutOnClothes(moverIdx, a); break;
            default: break;
        }
        if (r == STEP_RUNNING) return;
        if (r == STEP_FAILED && !a->optional) {
            EventLog("Mover %d queue step %d (type %d) failed: queue ends", moverIdx, q->current, a->type);
            QueueFinish(moverIdx);
            return;
        }
        q->current++;
    }
}

const char* QueueStepName(int moverIdx) {
    if (!QueueBusy(moverIdx)) return NULL;
    const MoverQueue* q = &moverQueues[moverIdx];
    if (q->current >= q->count) return NULL;
    const MoverAction* a = &q->steps[q->current];
    const char* what = "";
    if (a->targetKind == ATGT_ITEM && QItemValid(a->target)) what = ItemName(items[a->target].type);
    else if (a->targetKind == ATGT_FURNITURE && QFurnitureValid(a->target)) what = GetFurnitureDef(furniture[a->target].type)->name;
    switch (a->type) {
        case ACT_WALK_TO: return TextFormat("Walking to %s", a->targetKind == ATGT_CELL ? "a spot" : what);
        case ACT_PICK_UP: return TextFormat("Picking up %s", what);
        case ACT_SIT:     return TextFormat("Sitting down on %s", what);
        case ACT_EAT:     return "Eating";
        case ACT_WAIT:    return "Waiting";
        case ACT_LINGER:  return "Lingering at the table";
        case ACT_SOCIALISE: return "Sitting with company";
        case ACT_PUT_TRASH_IN: return TextFormat("Throwing trash in the %s", what);
        case ACT_DROP_TRASH:   return "Dropping trash";
        case ACT_SEARCH_BIN:   return "Searching the bin";
        case ACT_STOW:         return "Putting it away";
        case ACT_CASH_IN:      return "Cashing in cans";
        case ACT_TIDY:         return "Tidying up";
        case ACT_PUT_ON_SHOES: return "Putting on new shoes";
        case ACT_DRINK:        return "Drinking";
        case ACT_PUT_ON_CLOTHES: return "Putting on new clothes";
        case ACT_USE_FURNITURE: return TextFormat("Going to the %s", what);
        case ACT_RIDE_WIDE:
            switch (WideRideState(moverIdx)) {
                case WT_RIDE_WAITING: return TextFormat("Waiting for the cart at stop %d", a->target);
                case WT_RIDE_RIDING:  return TextFormat("Riding the cart to stop %d", a->pad);
                case WT_RIDE_BOARDING:  return "Getting on the cart";
                case WT_RIDE_ALIGHTING: return "Getting off the cart";
                default:              return TextFormat("Walking to stop %d", a->target);
            }
        default:          return NULL;
    }
}

// ---------------------------------------------------------------------------
// Player commands
// ---------------------------------------------------------------------------

static const char* StepLabel(const MoverAction* a) {
    const char* what = "";
    if (a->targetKind == ATGT_ITEM && QItemValid(a->target)) what = ItemName(items[a->target].type);
    else if (a->targetKind == ATGT_FURNITURE && QFurnitureValid(a->target)) what = GetFurnitureDef(furniture[a->target].type)->name;
    switch (a->type) {
        case ACT_WALK_TO: return a->targetKind == ATGT_CELL ? TextFormat("Walk to %d,%d", a->x, a->y) : TextFormat("Walk to %s", what);
        case ACT_PICK_UP: return TextFormat("Pick up %s", what);
        case ACT_SIT:     return "Sit";
        case ACT_EAT:     return "Eat";
        case ACT_WAIT:    return "Wait";
        case ACT_LINGER:  return "Linger";
        case ACT_SOCIALISE: return "Company";
        case ACT_PUT_TRASH_IN: return "Throw away";
        case ACT_DROP_TRASH:   return "Drop trash";
        case ACT_SEARCH_BIN:   return "Search bin";
        case ACT_STOW:         return "Put away";
        case ACT_CASH_IN:      return "Cash in";
        case ACT_TIDY:         return "Tidy";
        case ACT_PUT_ON_SHOES: return "Shoes";
        case ACT_DRINK:        return "Drink";
        case ACT_PUT_ON_CLOTHES: return "Clothes";
        case ACT_RIDE_WIDE:    return TextFormat("Ride %d>%d", a->target, a->pad);
        case ACT_USE_FURNITURE: return a->pad == NEED_USE_SLEEP ? "Sleep" : a->pad == NEED_USE_TOILET ? "Toilet" : "Drink";
        default:          return "?";
    }
}

const char* QueueActionLabel(const MoverAction* a) { return StepLabel(a); }

const char* InteractionLabel(const Interaction* it) {
    const char* item = (it->target >= 0 && it->target < MAX_ITEMS && items[it->target].active) ? ItemName(items[it->target].type) : "it";
    const char* furn = (it->target >= 0 && it->target < MAX_FURNITURE && furniture[it->target].active)
                     ? GetFurnitureDef(furniture[it->target].type)->name : "seat";
    switch (it->kind) {
        case INT_GO:            return TextFormat("Go to %d,%d", it->x, it->y);
        case INT_EAT:           return TextFormat("Eat %s", item);
        case INT_PICK_UP:       return TextFormat("Pick up %s", item);
        case INT_PICK_UP_MONEY: return "Pick up the coins";
        case INT_SIT:           return TextFormat(it->source == QUEUE_FROM_PLAYER ? "Sit on the %s" : "Relax on the %s", furn);
        case INT_SEARCH_BIN:    return "Search the bin";
        case INT_CASH_IN:       return "Cash in the cans";
        case INT_USE_FURNITURE: return it->aux == NEED_USE_SLEEP ? TextFormat("Sleep in the %s", furn)
                                     : it->aux == NEED_USE_TOILET ? "Use the toilet" : TextFormat("Drink at the %s", furn);
        case INT_RIDE_WIDE:     return TextFormat("Ride from stop %d to %d", it->target, it->aux);
        case INT_SIT_THEN_EAT:  return TextFormat("Eat %s at the table", item);
        case INT_TIDY:          return "Tidy up";
        case INT_STAND:         return "Stand a while";
        case INT_GO_OUT:        return "Go out for company";
        default:                return "Plan";
    }
}

void QueueDescribe(int moverIdx, char* buf, int len) {
    buf[0] = '\0';
    if (!QueueBusy(moverIdx)) return;
    const MoverQueue* q = &moverQueues[moverIdx];
    int n = 0;
    for (int s = q->current; s < q->count && n < len - 1; s++) {
        const char* l = StepLabel(&q->steps[s]);
        n += snprintf(buf + n, (size_t)(len - n), s == q->current ? "%s[%s]" : "%s%s", s > q->current ? " > " : "", l);
    }
    for (int k = 1; k < q->itemCount && n < len - 1; k++)   // what waits behind the head
        n += snprintf(buf + n, (size_t)(len - n), " > %s", InteractionLabel(&q->items[k]));
}

// Drop what the mover was busy with: a job, or a need's target (an item it reserved, the
// furniture it sat or lay on). Its own gear stays reserved.
static void DropCurrentBusiness(int moverIdx) {
    Mover* m = &movers[moverIdx];
    if (m->currentJobId >= 0) CancelJob(m, moverIdx);
    if (QueueBusy(moverIdx) || QueueSuspended(moverIdx)) QueueEnd(moverIdx);
    if (m->freetimeState != FREETIME_NONE) {
        ReleaseFurnitureForMover(moverIdx);
        for (int i = 0; i < itemHighWaterMark; i++)
            if (items[i].active && items[i].reservedBy == moverIdx && !ItemIsMoverGear(moverIdx, i))
                ReleaseItemReservation(i);
        m->freetimeState = FREETIME_NONE;
        m->needTarget = -1;
    }
}

static bool QItemOnCell(const Item* it, int x, int y, int z) {
    return (int)(it->x / CELL_SIZE) == x && (int)(it->y / CELL_SIZE) == y && (int)it->z == z;
}

__attribute__((format(printf, 7, 8)))
static CellCommand* QAddCommand(CellCommand* out, int* n, int max, int verb, int target, const char* why, const char* fmt, ...) {
    if (*n >= max) return NULL;
    CellCommand* c = &out[(*n)++];
    c->verb = (uint8_t)verb;
    c->target = target;
    c->why = why;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->label, sizeof c->label, fmt, ap);
    va_end(ap);
    return c;
}

// Commands for the items on a cell, one per kind of thing (two Breads: one "Eat Bread")
static void QItemCommands(int moverIdx, int x, int y, int z, int pass, CellCommand* out, int* n, int max) {
    bool seen[ITEM_TYPE_COUNT] = { false };
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || (it->state != ITEM_ON_GROUND && it->state != ITEM_IN_STOCKPILE)) continue;
        if (it->type == ITEM_TRASH_BIN || !QItemOnCell(it, x, y, z)) continue;
        if (it->reservedBy != -1 && it->reservedBy != moverIdx) continue;
        if (seen[it->type]) continue;
        bool food = ItemIsEdible(it->type) && it->condition != CONDITION_ROTTEN;
        bool money = ItemIsMoney(it->type);
        bool loose = !(itemDefs[it->type].flags & IF_FIXED);
        const char* why = MoverCanAfford(moverIdx, i) ? NULL : "can't pay";
        if (pass == 0 && food) {
            seen[it->type] = true;
            QAddCommand(out, n, max, CMD_EAT, i, why, "Eat %s", ItemName(it->type));
        } else if (pass == 1 && money) {
            char mb[24];
            seen[it->type] = true;
            QAddCommand(out, n, max, CMD_PICK_UP_MONEY, i, NULL, "Pick up %s", MoneyFormat(it->stackCount, mb, sizeof mb));
        } else if (pass == 2 && loose && !money) {
            seen[it->type] = true;
            QAddCommand(out, n, max, CMD_PICK_UP, i, why, "Pick up %s", ItemName(it->type));
        }
    }
}

int QueueCommandsAt(int moverIdx, int x, int y, int z, bool append, CellCommand* out, int max) {
    int n = 0;
    if (moverIdx < 0 || moverIdx >= moverCount || !movers[moverIdx].active) return 0;
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return 0;
    MoverQueue* q = &moverQueues[moverIdx];
    bool adding = append && QueueBusy(moverIdx) && q->source == QUEUE_FROM_PLAYER;

    // The order E picks in: a bin to search, food, a bottle machine, money, a thing, a seat,
    // the bed / toilet / tap, the ground
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && items[i].type == ITEM_TRASH_BIN && items[i].state == ITEM_ON_GROUND && QItemOnCell(&items[i], x, y, z)) {
            QAddCommand(out, &n, max, CMD_SEARCH_BIN, i, NULL, "Search the bin");
            break;
        }
    QItemCommands(moverIdx, x, y, z, 0, out, &n, max);
    int f = GetFurnitureAt(x, y, z);
    if (f >= 0 && furniture[f].type == FURNITURE_BOTTLE_MACHINE)
        QAddCommand(out, &n, max, CMD_CASH_IN, f, MoverDepositUnits(moverIdx) == 0 && !adding ? "no cans to hand in" : NULL, "Cash in the cans");
    QItemCommands(moverIdx, x, y, z, 1, out, &n, max);
    QItemCommands(moverIdx, x, y, z, 2, out, &n, max);
    if (f >= 0 && (GetFurnitureDef(furniture[f].type)->capabilities & CAP_SEATING)) {
        const char* why = NULL;
        if (!FurnitureHasRoom(f) && q->seat != f) why = "taken";
        else if (adding && q->seat >= 0 && q->seat != f) why = "one seat per plan";
        QAddCommand(out, &n, max, CMD_SIT, f, why, "Sit");
    }
    static const struct { NeedUse use; int verb; const char* label; } uses[] = {
        { NEED_USE_SLEEP, CMD_SLEEP, "Sleep" }, { NEED_USE_TOILET, CMD_TOILET, "Use the toilet" },
        { NEED_USE_TAP, CMD_DRINK_TAP, "Drink" },
    };
    for (int u = 0; u < (int)(sizeof uses / sizeof uses[0]); u++)
        if (FurnitureOffersUse(f, uses[u].use))
            QAddCommand(out, &n, max, uses[u].verb, f, NeedUseWhyNot(moverIdx, f, uses[u].use), "%s", uses[u].label);
    if (IsCellWalkableAt(z, y, x)) QAddCommand(out, &n, max, CMD_GO, -1, NULL, "Go here");
    return n;
}

const char* QueueCellName(int x, int y, int z) {
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return "";
    int f = GetFurnitureAt(x, y, z);
    if (f >= 0) return GetFurnitureDef(furniture[f].type)->name;
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && (items[i].state == ITEM_ON_GROUND || items[i].state == ITEM_IN_STOCKPILE) && QItemOnCell(&items[i], x, y, z))
            return ItemName(items[i].type);
    return IsCellWalkableAt(z, y, x) ? "Here" : "";
}

static NeedUse QVerbUse(int verb) {
    return verb == CMD_SLEEP ? NEED_USE_SLEEP : verb == CMD_TOILET ? NEED_USE_TOILET : NEED_USE_TAP;
}

bool QueueCommandRun(int moverIdx, int x, int y, int z, const CellCommand* c, bool append, char* said, int saidLen) {
    said[0] = '\0';
    if (moverIdx < 0 || moverIdx >= moverCount || !movers[moverIdx].active || !c) return false;
    MoverQueue* q = &moverQueues[moverIdx];
    bool adding = append && QueueBusy(moverIdx) && q->source == QUEUE_FROM_PLAYER;
    const char* who = MoverDisplayName(moverIdx);
    if (c->why) { snprintf(said, (size_t)saidLen, "%s: %s", who, c->why); return false; }
    if (adding && q->itemCount > 0 && q->items[q->itemCount - 1].kind == INT_USE_FURNITURE) {
        snprintf(said, (size_t)saidLen, "%s: nothing can come after that", who);
        return false;
    }

    int item = -1, f = -1;
    Interaction it = IntAt(INT_GO, QUEUE_FROM_PLAYER, c->target);
    const char* doing = "";
    switch (c->verb) {
        case CMD_SEARCH_BIN:
            it.kind = INT_SEARCH_BIN;
            doing = "search the bin";
            break;
        case CMD_EAT:
            item = c->target;
            it.kind = INT_EAT;
            doing = TextFormat("eat %s", ItemName(items[item].type));
            break;
        case CMD_CASH_IN: {
            int cans = MoverDepositUnits(moverIdx);
            it.kind = INT_CASH_IN;
            doing = cans > 0 ? TextFormat("cash in %d can%s", cans, cans == 1 ? "" : "s") : "cash in the cans";
            break;
        }
        case CMD_PICK_UP_MONEY: {
            char mb[24];
            item = c->target;
            it.kind = INT_PICK_UP_MONEY;   // straight into the purse
            doing = TextFormat("pick up %s", MoneyFormat(items[item].stackCount, mb, sizeof mb));
            break;
        }
        case CMD_PICK_UP:
            item = c->target;
            it.kind = INT_PICK_UP;   // into the bag if there's room, else it stays in the hand
            doing = TextFormat("pick up %s", ItemName(items[item].type));
            break;
        case CMD_SIT:
            f = c->target;
            it.kind = INT_SIT;
            it.duration = GameHoursToGameSeconds(QUEUE_SIT_WHILE_GH);
            doing = TextFormat("sit on the %s", GetFurnitureDef(furniture[f].type)->name);
            break;
        case CMD_SLEEP: case CMD_TOILET: case CMD_DRINK_TAP: {
            NeedUse use = QVerbUse(c->verb);
            const char* fname = GetFurnitureDef(furniture[c->target].type)->name;
            doing = use == NEED_USE_SLEEP ? TextFormat("sleep in the %s", fname)
                  : use == NEED_USE_TOILET ? "use the toilet" : TextFormat("drink at the %s", fname);
            if (!adding) {   // the need does it from here (needs.c): its walk, its use
                DropCurrentBusiness(moverIdx);
                QueueReset(moverIdx);
                if (!NeedStartUseAt(moverIdx, c->target, use)) {
                    const char* why = NeedUseWhyNot(moverIdx, c->target, use);
                    snprintf(said, (size_t)saidLen, "%s: %s", who, why ? why : "can't");
                    return false;
                }
                snprintf(said, (size_t)saidLen, "%s: %s", who, doing);
                return true;
            }
            it.kind = INT_USE_FURNITURE;   // after what was queued: the need takes over there
            it.aux = (int16_t)use;
            break;
        }
        case CMD_GO:
            it = IntAtCell(INT_GO, QUEUE_FROM_PLAYER, x, y, z, 0.0f);
            doing = TextFormat("go to %d,%d", x, y);
            break;
        default: return false;
    }
    if (item >= 0 && !MoverCanAfford(moverIdx, item)) {
        char mb[24];
        snprintf(said, (size_t)saidLen, "%s: can't pay for the %s (%s)", who, ItemName(items[item].type),
                 MoneyFormat(ItemShopPrice(item), mb, sizeof mb));
        return false;
    }
    if (adding && q->itemCount >= MAX_INTERACTIONS) { snprintf(said, (size_t)saidLen, "%s: queue is full", who); return false; }
    char doingBuf[96];   // TextFormat's buffer may be reused by what comes next
    snprintf(doingBuf, sizeof doingBuf, "%s", doing);

    if (!adding) {
        DropCurrentBusiness(moverIdx);
        QueueReset(moverIdx);
    }
    QueueAdd(moverIdx, it);
    if (item >= 0 && items[item].reservedBy == -1) ReserveItem(item, moverIdx);
    if (f >= 0 && q->seat != f) { ReserveFurniture(f, moverIdx); q->seat = f; }
    if (!adding) QueueStart(moverIdx, QUEUE_FROM_PLAYER);
    snprintf(said, (size_t)saidLen, "%s: %s%s", who, adding ? "then " : "", doingBuf);
    EventLog("Mover %d player command: %s%s", moverIdx, adding ? "then " : "", doingBuf);
    return true;
}

bool QueueCommandAt(int moverIdx, int x, int y, int z, bool append, char* said, int saidLen) {
    said[0] = '\0';
    CellCommand cmds[MAX_CELL_COMMANDS];
    int n = QueueCommandsAt(moverIdx, x, y, z, append, cmds, MAX_CELL_COMMANDS);
    if (n == 0) return false;
    // The first command, as E always picked; it passes over a taken seat and a bed / toilet /
    // tap it can't use now (to the ground: go there). Other reasons are said ("can't pay").
    int pick = 0;
    while (pick < n - 1 && cmds[pick].why &&
           ((cmds[pick].verb == CMD_SIT && strcmp(cmds[pick].why, "taken") == 0) ||
            cmds[pick].verb == CMD_SLEEP || cmds[pick].verb == CMD_TOILET || cmds[pick].verb == CMD_DRINK_TAP)) pick++;
    return QueueCommandRun(moverIdx, x, y, z, &cmds[pick], append, said, saidLen);
}

bool QueueRideWide(int moverIdx, int fromStop, int toStop, char* said, int saidLen) {
    said[0] = '\0';
    if (moverIdx < 0 || moverIdx >= moverCount || !movers[moverIdx].active) {
        snprintf(said, (size_t)saidLen, "no mover %d", moverIdx);
        return false;
    }
    const char* who = MoverDisplayName(moverIdx);
    if (fromStop < 0 || fromStop >= WT_MAX_STOPS || toStop < 0 || toStop >= WT_MAX_STOPS || fromStop == toStop ||
        !wtStops[fromStop].active || !wtStops[toStop].active || wtStops[fromStop].line != wtStops[toStop].line) {
        snprintf(said, (size_t)saidLen, "%s: stops %d and %d aren't two stops on one line", who, fromStop, toStop);
        return false;
    }
    Mover* m = &movers[moverIdx];
    int px, py;
    if (!WideStopNearestPlatform(fromStop, QMoverCellX(m), QMoverCellY(m), &px, &py)) {
        snprintf(said, (size_t)saidLen, "%s: stop %d has no platform to stand on", who, fromStop);
        return false;
    }
    DropCurrentBusiness(moverIdx);
    QueueEnd(moverIdx);
    Interaction it = IntAtCell(INT_RIDE_WIDE, QUEUE_FROM_PLAYER, px, py, wtLines[wtStops[fromStop].line].z, 0.0f);
    it.target = fromStop;
    it.aux = (int16_t)toStop;
    QueueAdd(moverIdx, it);
    QueueStart(moverIdx, QUEUE_FROM_PLAYER);
    snprintf(said, (size_t)saidLen, "%s: ride from stop %d to stop %d", who, fromStop, toStop);
    EventLog("Mover %d player command: ride wide stop %d -> %d", moverIdx, fromStop, toStop);
    return true;
}

// ---------------------------------------------------------------------------
// Sit-then-eat
// ---------------------------------------------------------------------------

// The nearest free seat (chair, sofa, desk: CAP_SEATING) on the mover's level, -1 = none
static int QFindSeatNear(const Mover* m) {
    int best = -1;
    float bestScore = 1e9f;   // distance less how nice the neighbours are (talk.c SeatPreference)
    int mx = QMoverCellX(m), my = QMoverCellY(m), mz = (int)m->z;
    for (int f = 0; f < furnitureHighWater; f++) {
        if (!furniture[f].active || furniture[f].z != mz) continue;
        if (!(GetFurnitureDef(furniture[f].type)->capabilities & CAP_SEATING)) continue;
        if (!FurnitureHasRoom(f)) continue;
        if (!MayUse((int)(m - movers), furniture[f].x, furniture[f].y, furniture[f].z)) continue;   // someone else's (places.h)
        float dx = (float)(furniture[f].x - mx), dy = (float)(furniture[f].y - my);
        float d = dx * dx + dy * dy;
        if (d > (float)(SIT_TO_EAT_RADIUS * SIT_TO_EAT_RADIUS) + 0.5f) continue;
        float score = sqrtf(d) - SeatPreference((int)(m - movers), f);
        if (score < bestScore) { bestScore = score; best = f; }
    }
    return best;
}

bool QueueSitThenEat(int moverIdx, int foodItem) {
    if (!sitToEat || !QItemValid(foodItem)) return false;
    Mover* m = &movers[moverIdx];
    if (MoverFreeHands(moverIdx) < 1 || ItemIsTwoHanded(items[foodItem].type)) return false;
    int seat = QFindSeatNear(m);
    if (seat < 0) return false;
    QueueDrop(moverIdx);
    bool meeting = TownMeetingPlace(moverIdx, furniture[seat].x, furniture[seat].y, furniture[seat].z) > 0.0f;
    // A meal at the diner: a bottle from its drink shelf to the table too, in the other hand (bottles.h)
    int drink = meeting && MoverFreeHands(moverIdx) >= 2
              ? BottleForTable(moverIdx, TownLotAt(furniture[seat].x, furniture[seat].y, furniture[seat].z)) : -1;
    Interaction it = IntAt(INT_SIT_THEN_EAT, QUEUE_FROM_FREETIME, foodItem);
    it.target2 = seat;
    it.drink = drink;
    QueueAdd(moverIdx, it);
    if (drink >= 0) ReserveItem(drink, moverIdx);
    ReserveFurniture(seat, moverIdx);
    moverQueues[moverIdx].seat = seat;
    QueueStart(moverIdx, QUEUE_FROM_FREETIME);
    EventLog("Mover %d sit-then-eat: item %d at seat %d (%s)", moverIdx, foodItem, seat, GetFurnitureDef(furniture[seat].type)->name);
    return true;
}
