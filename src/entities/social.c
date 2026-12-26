// social.c - the social need: company (see social.h)
#include "social.h"
#include "bottles.h"
#include "talk.h"
#include "activity.h"
#include "relations.h"
#include "../core/time.h"
#include "../simulation/balance.h"
#include "action_queue.h"
#include "chase.h"
#include "furniture.h"
#include "places.h"
#include "town.h"
#include "animals.h"
#include "../core/event_log.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

float moverSocial[MAX_MOVERS];
double socialCompanySeconds = 0.0;      // game seconds anyone spent in company (not saved): a measure
double socialOutCompanySeconds = 0.0;   // of it, out for company
double socialLightSeconds = 0.0;        // in light company only (work, home; not saved)
double socialHerdSeconds = 0.0;         // of it, with the herd only (not saved)
bool socialLightOn = true;              // setting socialLight
bool socialNeedEnabled = false;   // off until lonely movers go out to find company (joint-activities step 2b): town citizens ended at 0% (all very lonely, mood 53% -> 45%)
float socialDrainGH = 72.0f;   // lonely (0.3) after ~50 hours awake alone, about three days: a day working alone takes a fifth (24: lonely after a day, the one-person shops were)
float socialGainGH = 1.0f;     // an hour with a friend: from very lonely to plenty

#define SOCIAL_EVERY 10        // ticks between updates per mover (staggered by index)

void SocialResetMover(int i) { if (i >= 0 && i < MAX_MOVERS) moverSocial[i] = 1.0f; }
void SocialResetAll(void) { for (int i = 0; i < MAX_MOVERS; i++) moverSocial[i] = 1.0f; }
// Someone to have company with: a lone survivor isn't punished for what it can't change
static bool socialOthers = false;   // two or more active movers (counted each SocialTick)
bool SocialActive(void) { return socialNeedEnabled && talkEnabled && socialOthers; }

static void SocialAdd(int* out, int* n, int max, int j) {
    for (int k = 0; k < *n; k++) if (out[k] == j) return;
    if (*n < max) out[(*n)++] = j;
}

#define SOCIAL_NEAR_CELLS 5   // seated at tables this close: in company

bool SocialSeatedNear(int i, int j) {
    if (i == j || i < 0 || j < 0 || i >= moverCount || j >= moverCount) return false;
    int ti = MoverDiningAt(i), tj = MoverDiningAt(j);
    if (ti < 0 || tj < 0) return false;
    if (ti == tj) return true;
    const Furniture* a = &furniture[ti];
    const Furniture* b = &furniture[tj];
    return a->z == b->z && abs(a->x - b->x) <= SOCIAL_NEAR_CELLS && abs(a->y - b->y) <= SOCIAL_NEAR_CELLS;
}

int SocialCompany(int i, int* out, int max) {
    int n = 0;
    if (i < 0 || i >= moverCount || !movers[i].active) return 0;
    int t = MoverTalk(i);   // a talk, a gathering (onlookers, the one they watch), a walk
    if (t >= 0) {
        const Talk* tk = &talks[t];
        for (int k = 0; k < tk->count; k++) if (tk->members[k] != i) SocialAdd(out, &n, max, tk->members[k]);
        if (tk->focus >= 0 && tk->focus != i && tk->focus < moverCount && movers[tk->focus].active) SocialAdd(out, &n, max, tk->focus);
    }
    // Seated at a table, eating or out for company, with others seated at tables near by (the
    // same table or one across the room: out among people; at one table only, two at a diner's
    // two tables sat alone)
    if (MoverDiningAt(i) >= 0)
        for (int j = 0; j < moverCount; j++) if (j != i && SocialSeatedNear(i, j)) SocialAdd(out, &n, max, j);
    int a = MoverActivity(i);   // a game
    if (a >= 0)
        for (int j = 0; j < moverCount; j++) if (j != i && ActivityHas(a, j)) SocialAdd(out, &n, max, j);
    return n;
}

// Light company: working alongside someone, or housemates both at home and awake. Counts
// SOCIAL_LIGHT of the real thing (they mostly get on with it). A town measured 0.05 h of company a
// day without it (talks and games only), and 0.33 with outings: work and home are where a town's
// people are near each other most.
#define SOCIAL_SIDE_CELLS 4

static bool SocialAwake(int i) { return movers[i].freetimeState != FREETIME_RESTING; }

static bool SocialAtHomeTogether(int i, int j) {
    const Mover* a = &movers[i];
    const Mover* b = &movers[j];
    int ax = (int)(a->x / CELL_SIZE), ay = (int)(a->y / CELL_SIZE), az = (int)a->z;
    int bx = (int)(b->x / CELL_SIZE), by = (int)(b->y / CELL_SIZE), bz = (int)b->z;
    int home = TownHomeOf(i);
    if (home >= 0) return TownHomeOf(j) == home && TownLotAt(ax, ay, az) == home && TownLotAt(bx, by, bz) == home;
    int g = MoverHousehold(i);
    if (g <= 0 || MoverHousehold(j) != g) return false;
    int place = HomeOfGroup(g);
    return place > 0 && PlaceContains(place, ax, ay, az) && PlaceContains(place, bx, by, bz);
}

// The town workplace a mover is in and works at (-1: none): its cook in the diner, its worker in
// the dairy
static int SocialAtWorkLot(const Mover* m, int idx) {
    int lot = TownJobOf(idx);
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return -1;
    const TownLot* L = &townLots[lot];
    int x = (int)(m->x / CELL_SIZE), y = (int)(m->y / CELL_SIZE);
    return ((int)m->z == L->z && x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2) ? lot : -1;
}

static bool SocialInLot(const Mover* m, int lot) {
    const TownLot* L = &townLots[lot];
    int x = (int)(m->x / CELL_SIZE), y = (int)(m->y / CELL_SIZE);
    return (int)m->z == L->z && x >= L->x1 && x <= L->x2 && y >= L->y1 && y <= L->y2;
}

int SocialLightCompany(int i, int* out, int max) {
    int n = 0;
    if (i < 0 || i >= moverCount || !movers[i].active || !SocialAwake(i)) return 0;
    const Mover* m = &movers[i];
    bool working = m->currentJobId >= 0;
    int workLot = SocialAtWorkLot(m, i);   // serving: anyone else in my workplace, customers too
    for (int j = 0; j < moverCount && n < max; j++) {
        if (j == i || !movers[j].active || !SocialAwake(j)) continue;
        const Mover* o = &movers[j];
        if (workLot >= 0 && SocialInLot(o, workLot)) { out[n++] = j; continue; }
        int theirs = SocialAtWorkLot(o, j);   // a customer: served by whoever works there
        if (theirs >= 0 && SocialInLot(m, theirs)) { out[n++] = j; continue; }
        if (working && o->currentJobId >= 0 && (int)o->z == (int)m->z &&
            fabsf(o->x - m->x) <= SOCIAL_SIDE_CELLS * CELL_SIZE && fabsf(o->y - m->y) <= SOCIAL_SIDE_CELLS * CELL_SIZE) {
            out[n++] = j;
            continue;
        }
        if (SocialAtHomeTogether(i, j)) out[n++] = j;
    }
    return n;
}

// The herd as company: at work (a town workplace, or a job) with a tame animal within a few cells.
// Counts like light company with a stranger: a herder alone in the pasture isn't quite alone.
// Returns the animal, or -1
#define SOCIAL_HERD_CELLS 4
#define SOCIAL_HERD_SCALE 0.5f
int SocialHerdCompany(int i) {
    if (i < 0 || i >= moverCount || !movers[i].active || !SocialAwake(i)) return -1;
    const Mover* m = &movers[i];
    if (m->currentJobId < 0 && SocialAtWorkLot(m, i) < 0) return -1;
    int best = -1;
    float bestD = 0.0f, r = SOCIAL_HERD_CELLS * CELL_SIZE;
    for (int a = 0; a < animalCount; a++) {
        const Animal* an = &animals[a];
        if (!an->active || !AnimalTame(a) || (int)an->z != (int)m->z) continue;
        float dx = fabsf(an->x - m->x), dy = fabsf(an->y - m->y);
        if (dx > r || dy > r) continue;
        if (best < 0 || dx + dy < bestD) { best = a; bestD = dx + dy; }
    }
    return best;
}

// Stranger (like 0): x0.5, friend (like 50): x1, close (100): x1.5, disliked: nothing
float SocialCompanyScale(int i, const int* others, int n) {
    if (n <= 0) return 0.0f;
    float like = 0.0f;
    for (int k = 0; k < n; k++) like += RelationLike(i, others[k]);
    float s = 0.5f + (like / n) / 100.0f;
    return s < 0.0f ? 0.0f : (s > 1.5f ? 1.5f : s);
}

void SocialTick(void) {
    int alive = 0;
    for (int i = 0; i < moverCount && alive < 2; i++) if (movers[i].active) alive++;
    socialOthers = alive >= 2;
    if (!SocialActive()) return;
    float dt = gameDeltaTime * SOCIAL_EVERY;
    float drain = dt / GameHoursToGameSeconds(socialDrainGH);
    float gain = dt / GameHoursToGameSeconds(socialGainGH);
    for (int i = (int)(currentTick % SOCIAL_EVERY); i < moverCount; i += SOCIAL_EVERY) {
        const Mover* m = &movers[i];
        if (!m->active) continue;
        int others[16];
        int n = SocialCompany(i, others, 16);
        float v = moverSocial[i];
        if (n > 0) {
            v += gain * SocialCompanyScale(i, others, n);
            socialCompanySeconds += dt;
            if (SocialGoOutBusy(i)) socialOutCompanySeconds += dt;
        } else if (socialLightOn && (n = SocialLightCompany(i, others, 16)) > 0) {
            v += gain * SOCIAL_LIGHT * SocialCompanyScale(i, others, n);
            socialLightSeconds += dt;
        } else if (socialLightOn && SocialHerdCompany(i) >= 0) {
            v += gain * SOCIAL_LIGHT * SOCIAL_HERD_SCALE;
            socialLightSeconds += dt;
            socialHerdSeconds += dt;
        }
        else if (m->freetimeState != FREETIME_RESTING) v -= drain;   // (asleep: neither)
        moverSocial[i] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    }
}

// ---------------------------------------------------------------------------
// Going out for company
// ---------------------------------------------------------------------------

bool socialGoOut = true;
float socialGoOutBelow = 0.4f;
long socialOutings = 0;
float socialDropInGH = 0.5f;   // setting dropIn: chances a game hour of dropping in where people sit
long socialDropIns = 0;        // outings that were drop-ins (not saved)

#define GO_OUT_RANGE   64       // cells it looks round for a table worth going to
#define GO_OUT_MIN_GH  0.75f    // how long it stays at most, with company (game hours)
#define GO_OUT_MAX_GH  1.5f
#define GO_OUT_GAP_GH  0.5f     // before it goes out again (or looks again, nothing found)

static bool goingOut[MAX_MOVERS];
static float goOutGap[MAX_MOVERS];
static int goOutTable[MAX_MOVERS];   // the table it goes to (for others choosing: company on its way)
static bool goOutMet[MAX_MOVERS];    // found company on this outing
long socialOutingsMet = 0;             // outings that found company (not saved)

void SocialGoOutClear(void) {
    memset(goingOut, 0, sizeof(goingOut));
    memset(goOutGap, 0, sizeof(goOutGap));
}

bool SocialGoOutBusy(int i) { return i >= 0 && i < moverCount && goingOut[i] && QueueBusy(i); }

bool SocialGoOutDescribe(int i, char* buf, int len) {
    if (!SocialGoOutBusy(i)) return false;
    snprintf(buf, (size_t)len, "Out for company");
    return true;
}

static float GoOutRand(float lo, float hi) { return lo + (hi - lo) * (float)GetRandomValue(0, 10000) / 10000.0f; }

// Free, nothing pressing; still (asking someone along: idle wandering is free too)
static bool GoOutFree(int i, bool still) {
    const Mover* m = &movers[i];
    if (!m->active || m->currentJobId >= 0 || m->freetimeState != FREETIME_NONE || m->isDrafted) return false;
    if (m->transportState != TRANSPORT_NONE || (still && (m->pathIndex >= 0 || m->needsRepath))) return false;
    if (townLotHighWater > 0 && TownHomeOf(i) < 0) return false;   // a newcomer: the town walks it home first
    if (MoverTalk(i) >= 0 || MoverInActivity(i) || QueueBusy(i) || QueueSuspended(i)) return false;
    return !PlayWantsToStop(i);
}

// The seat most worth going to: people it likes at the table, a meeting place, not too far.
// -1: none (no table with anyone, no meeting place in reach). withCompany (dropping in): only a
// meeting place or a table where someone already sits
static int GoOutPickSeat(int i, bool withCompany) {
    const Mover* m = &movers[i];
    int mx = (int)(m->x / CELL_SIZE), my = (int)(m->y / CELL_SIZE), mz = (int)m->z;
    int best = -1;
    float bestScore = 0.0f;
    for (int f = 0; f < furnitureHighWater; f++) {
        const Furniture* s = &furniture[f];
        if (!s->active || s->z != mz || !(GetFurnitureDef(s->type)->capabilities & CAP_SEATING)) continue;
        int dx = s->x - mx, dy = s->y - my;
        if (dx * dx + dy * dy > GO_OUT_RANGE * GO_OUT_RANGE || !FurnitureHasRoom(f)) continue;
        float place = TownMeetingPlace(i, s->x, s->y, s->z);   // < 0: not a place to go (someone's home)
        if (place < 0.0f || !MayUse(i, s->x, s->y, s->z)) continue;
        int table = QueueTableOfSeat(f);
        if (table < 0) continue;
        float company = 0.0f;
        for (int j = 0; j < moverCount; j++) {   // at a table near by, or on the way to one for company
            if (j == i) continue;
            int tj = MoverDiningAt(j);
            if (tj < 0 && SocialGoOutBusy(j)) tj = goOutTable[j];
            if (tj < 0 || tj >= MAX_FURNITURE || !furniture[tj].active || furniture[tj].z != s->z) continue;
            if (abs(furniture[tj].x - furniture[table].x) > SOCIAL_NEAR_CELLS || abs(furniture[tj].y - furniture[table].y) > SOCIAL_NEAR_CELLS) continue;
            float like = 0.5f + RelationLike(i, j) / 100.0f;
            if (like > 0.0f) company += like;
        }
        if (withCompany && company <= 0.0f && place <= 0.0f) continue;   // a meeting place: worth it empty
        float attraction = company + place;
        if (attraction <= 0.0f) continue;
        float score = attraction / (1.0f + sqrtf((float)(dx * dx + dy * dy)) / 16.0f);
        if (score > bestScore) { bestScore = score; best = f; }
    }
    return best;
}

long socialInvites = 0;   // outings someone was asked along to (not saved)

static void GoOutStart(int i, int seat, int with) {
    QueueDrop(i);
    // Out at the diner: a bottle from its drink shelf to the table (bottles.h)
    int lot = TownLotAt(furniture[seat].x, furniture[seat].y, furniture[seat].z);
    int drink = lot >= 0 && townLots[lot].kind == LOT_DINER && MoverFreeHands(i) >= 1 ? BottleForTable(i, lot) : -1;
    if (drink >= 0) {
        QueuePush(i, ActWalkToItem(drink, true));
        QueuePush(i, ActPickUp(drink, true));
        ReserveItem(drink, i);
    }
    QueuePush(i, ActWalkToFurniture(seat, false));
    QueuePush(i, ActSit(seat, false));
    if (drink >= 0) QueuePush(i, ActDrinkHeld());
    QueuePush(i, ActSocialise(GameHoursToGameSeconds(GoOutRand(GO_OUT_MIN_GH, GO_OUT_MAX_GH))));
    ReserveFurniture(seat, i);
    moverQueues[i].seat = seat;
    QueueStart(i, QUEUE_FROM_FREETIME);
    goingOut[i] = true;
    goOutTable[i] = QueueTableOfSeat(seat);
    goOutMet[i] = false;
    socialOutings++;
    if (with >= 0) EventLog("Mover %d comes along with %d for company: seat %d at %d,%d", i, with, seat, furniture[seat].x, furniture[seat].y);
    else EventLog("Mover %d goes out for company: seat %d at %d,%d (social %.0f%%)", i, seat,
                  furniture[seat].x, furniture[seat].y, moverSocial[i] * 100.0f);
}

#define GO_OUT_ASK_CELLS 20   // whom it may ask along: this close

// Someone to ask along, -1 none. Says yes by how lonely it is and how much it likes the asker.
static int GoOutCompanion(int i) {
    const Mover* m = &movers[i];
    int best = -1;
    float bestLike = -1e9f;
    for (int c = 0; c < moverCount; c++) {
        if (c == i || goingOut[c] || !GoOutFree(c, false)) continue;
        const Mover* o = &movers[c];
        if ((int)o->z != (int)m->z) continue;
        float dx = (o->x - m->x) / CELL_SIZE, dy = (o->y - m->y) / CELL_SIZE;
        if (dx * dx + dy * dy > GO_OUT_ASK_CELLS * GO_OUT_ASK_CELLS) continue;
        float like = RelationLike(c, i);
        if (like < 0.0f || moverSocial[c] >= SOCIAL_GOOD_COMPANY) continue;
        if (like > bestLike) { bestLike = like; best = c; }
    }
    if (best < 0) return -1;
    float yes = (1.0f - moverSocial[best]) * 0.7f + bestLike / 200.0f;
    return GoOutRand(0.0f, 1.0f) < yes ? best : -1;
}

static void GoOutDone(int i) {
    goingOut[i] = false;
    goOutGap[i] = GameHoursToGameSeconds(GO_OUT_GAP_GH);
}

void SocialGoOutTick(float dt) {
    for (int i = 0; i < moverCount; i++) {
        if (goingOut[i]) {
            if (!goOutMet[i] && QueueBusy(i)) {
                int others[4];
                if (SocialCompany(i, others, 4) > 0) { goOutMet[i] = true; socialOutingsMet++; }
            }
            if (!QueueBusy(i) && !QueueSuspended(i)) GoOutDone(i);   // done (a need puts it aside: the queue's)
            continue;
        }
        if (goOutGap[i] > 0.0f) goOutGap[i] -= dt;
    }
    if (!socialGoOut || !SocialActive()) return;
    // Starting: each free, lonely mover looks round once a second. One not lonely drops in now
    // and then at a meeting place (a town's diner) or where people already sit. With slow
    // loneliness nobody fell under 80% and nobody sat at tables: drop-ins only for those short
    // of plenty, or only to people already sitting, never happened: the lonely start a table, the others
    // join it (alone, a lonely one met nobody in 75 of 86 outings: it came to an empty diner)
    float dropIn = socialDropInGH * dt * TICK_RATE / GameHoursToGameSeconds(1.0f);
    for (int i = (int)(currentTick % TICK_RATE); i < moverCount; i += TICK_RATE) {
        if (goingOut[i] || goOutGap[i] > 0.0f) continue;
        bool lonely = moverSocial[i] < socialGoOutBelow;
        if (!lonely && GoOutRand(0.0f, 1.0f) >= dropIn) continue;
        if (!GoOutFree(i, true)) continue;
        int seat = GoOutPickSeat(i, !lonely);
        if (seat < 0) { if (lonely) goOutGap[i] = GameHoursToGameSeconds(GO_OUT_GAP_GH); continue; }
        if (!lonely) socialDropIns++;
        GoOutStart(i, seat, -1);
        // Asks someone along: a free mover close by (a housemate, a neighbour) that doesn't
        // dislike it and hasn't had plenty of company; it picks a seat by the same rule, and the
        // one just leaving counts as company there. Alone, outings met nobody (13 of 109)
        int c = GoOutCompanion(i);
        if (c >= 0) {
            int cs = GoOutPickSeat(c, false);
            if (cs >= 0) { GoOutStart(c, cs, i); socialInvites++; }
        }
    }
}
