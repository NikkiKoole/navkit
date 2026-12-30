// plan.c - what a mover will do next, and why (plan.h). Read-only: built from the need it sees
// to, its action queue, its job and its free time; changes nothing, saves nothing.
#include "plan.h"
#include "mover.h"
#include "jobs.h"
#include "items.h"
#include "item_defs.h"
#include "furniture.h"
#include "action_queue.h"
#include "talk.h"
#include "../simulation/needs.h"
#include "../world/grid.h"
#include <stdio.h>
#include <string.h>

const char* PlanSourceName(PlanSource s) {
    switch (s) {
        case PLAN_NEED:  return "own need";
        case PLAN_ORDER: return "you asked";
        case PLAN_WORK:  return "work";
        case PLAN_OWN:   return "own idea";
        case PLAN_IDLE:  return "idle";
        default:         return "?";
    }
}

// A need state as a plan step: what it says, which need, and whether it is still on its way
typedef struct { const char* what; uint8_t need; bool seeking; uint8_t source; } PlanNeedRow;

static bool PlanNeedRowFor(int state, PlanNeedRow* r) {
    switch (state) {
        case FREETIME_SEEKING_FOOD:          *r = (PlanNeedRow){"Going to eat",            PLAN_NEED_HUNGER,  true,  PLAN_NEED}; return true;
        case FREETIME_EATING:                *r = (PlanNeedRow){"Eating",                  PLAN_NEED_HUNGER,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_FORAGE:        *r = (PlanNeedRow){"Going to pick berries",   PLAN_NEED_HUNGER,  true,  PLAN_NEED}; return true;
        case FREETIME_FORAGING:              *r = (PlanNeedRow){"Picking berries",         PLAN_NEED_HUNGER,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_SCROUNGE:      *r = (PlanNeedRow){"Going to a bin for food", PLAN_NEED_HUNGER,  true,  PLAN_NEED}; return true;
        case FREETIME_SCROUNGING:            *r = (PlanNeedRow){"Scrounging in a bin",     PLAN_NEED_HUNGER,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_DRINK:         *r = (PlanNeedRow){"Going for a drink",       PLAN_NEED_THIRST,  true,  PLAN_NEED}; return true;
        case FREETIME_DRINKING:              *r = (PlanNeedRow){"Drinking",                PLAN_NEED_THIRST,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_NATURAL_WATER: *r = (PlanNeedRow){"Going to the water",      PLAN_NEED_THIRST,  true,  PLAN_NEED}; return true;
        case FREETIME_DRINKING_NATURAL:      *r = (PlanNeedRow){"Drinking from the water", PLAN_NEED_THIRST,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_TAP:           *r = (PlanNeedRow){"Going to a tap",          PLAN_NEED_THIRST,  true,  PLAN_NEED}; return true;
        case FREETIME_DRINKING_TAP:          *r = (PlanNeedRow){"Drinking at a tap",       PLAN_NEED_THIRST,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_REST:          *r = (PlanNeedRow){"Going to rest",           PLAN_NEED_ENERGY,  true,  PLAN_NEED}; return true;
        case FREETIME_RESTING:               *r = (PlanNeedRow){"Resting",                 PLAN_NEED_ENERGY,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_WARMTH:        *r = (PlanNeedRow){"Going to warm up",        PLAN_NEED_WARMTH,  true,  PLAN_NEED}; return true;
        case FREETIME_WARMING:               *r = (PlanNeedRow){"Warming up",              PLAN_NEED_WARMTH,  false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_TOILET:        *r = (PlanNeedRow){"Going to the toilet",     PLAN_NEED_BLADDER, true,  PLAN_NEED}; return true;
        case FREETIME_USING_TOILET:          *r = (PlanNeedRow){"On the toilet",           PLAN_NEED_BLADDER, false, PLAN_NEED}; return true;
        case FREETIME_SEEKING_BUSH:          *r = (PlanNeedRow){"Going behind a bush",     PLAN_NEED_BLADDER, true,  PLAN_NEED}; return true;
        case FREETIME_USING_BUSH:            *r = (PlanNeedRow){"Behind a bush",           PLAN_NEED_BLADDER, false, PLAN_NEED}; return true;
        // not a need, but its own errand
        case FREETIME_SEEKING_BIN:           *r = (PlanNeedRow){"Taking trash to a bin",   PLAN_NEED_NONE,    true,  PLAN_OWN};  return true;
        case FREETIME_FETCHING_OWN:          *r = (PlanNeedRow){"Fetching its things",     PLAN_NEED_NONE,    true,  PLAN_OWN};  return true;
        default: return false;
    }
}

static PlanStep* PlanAdd(MoverPlan* p, PlanSource src, const char* what) {
    if (p->count >= PLAN_MAX_STEPS) return NULL;
    PlanStep* s = &p->steps[p->count++];
    memset(s, 0, sizeof(*s));
    s->source = (uint8_t)src;
    s->current = (p->count == 1);
    snprintf(s->what, sizeof(s->what), "%s", what);
    return s;
}

static void PlanSetTarget(PlanStep* s, int x, int y, int z) {
    if (!s || x < 0 || y < 0 || z < 0 || x >= gridWidth || y >= gridHeight || z >= gridDepth) return;
    s->hasTarget = true;
    s->x = (int16_t)x; s->y = (int16_t)y; s->z = (int16_t)z;
}

// The mover's goal as the step's place, unless it is already standing there
static void PlanTargetGoal(PlanStep* s, const Mover* m) {
    int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE), cz = (int)m->z;
    if (m->goal.x == cx && m->goal.y == cy && m->goal.z == cz) return;
    PlanSetTarget(s, m->goal.x, m->goal.y, m->goal.z);
}

static void PlanTargetAction(PlanStep* s, const MoverAction* a) {
    switch (a->targetKind) {
        case ATGT_CELL: PlanSetTarget(s, a->x, a->y, a->z); break;
        case ATGT_ITEM:
            if (a->target >= 0 && a->target < itemHighWaterMark && items[a->target].active)
                PlanSetTarget(s, (int)(items[a->target].x / CELL_SIZE), (int)(items[a->target].y / CELL_SIZE),
                              (int)items[a->target].z);
            break;
        case ATGT_FURNITURE:
            if (a->target >= 0 && a->target < MAX_FURNITURE && furniture[a->target].active)
                PlanSetTarget(s, furniture[a->target].x, furniture[a->target].y, furniture[a->target].z);
            break;
        default: break;
    }
}

int BuildMoverPlan(int moverIdx, MoverPlan* out) {
    out->count = 0;
    if (moverIdx < 0 || moverIdx >= moverCount || !movers[moverIdx].active) return 0;
    const Mover* m = &movers[moverIdx];

    // 1. A need it is seeing to cuts in front of everything
    PlanNeedRow nr;
    if (PlanNeedRowFor(m->freetimeState, &nr)) {
        PlanSource src = NeedOrdered(moverIdx) ? PLAN_ORDER : (PlanSource)nr.source;   // you sent it (object menu)
        PlanStep* s = PlanAdd(out, src, nr.what);
        if (s) { s->need = nr.need; if (nr.seeking) PlanTargetGoal(s, m); }
    }

    // 2. Its action queue: running, or put aside until that need is seen to
    bool queued = QueueBusy(moverIdx) || QueueSuspended(moverIdx);
    if (queued) {
        const MoverQueue* q = &moverQueues[moverIdx];
        PlanSource src = q->source == QUEUE_FROM_PLAYER ? PLAN_ORDER : PLAN_OWN;
        bool waiting = out->count > 0;
        for (int i = q->current; i < q->count; i++) {
            PlanStep* s = PlanAdd(out, src, QueueActionLabel(&q->steps[i]));
            if (!s) break;
            s->waiting = waiting;
            PlanTargetAction(s, &q->steps[i]);
            // a walk with no target of its own (the first step already started): the mover's goal
            if (s->current && !s->hasTarget && q->steps[i].type == ACT_WALK_TO) PlanTargetGoal(s, m);
        }
        for (int k = 1; k < q->itemCount; k++) {   // what waits behind the head: one row each
            const Interaction* it = &q->items[k];
            PlanStep* s = PlanAdd(out, it->source == QUEUE_FROM_PLAYER ? PLAN_ORDER : PLAN_OWN, InteractionLabel(it));
            if (!s) break;
            s->waiting = true;
        }
    }

    // 3. The job it claimed
    if (m->currentJobId >= 0) {
        const Job* job = GetJob(m->currentJobId);
        if (job) {
            // "HAUL" -> "Haul", plus what it carries or goes for ("Haul Log")
            char what[48];
            snprintf(what, sizeof(what), "%s", JobTypeName(job->type));
            for (int c = 1; what[c]; c++) {
                if (what[c] >= 'A' && what[c] <= 'Z' && what[c - 1] != ' ') what[c] = (char)(what[c] - 'A' + 'a');
                if (what[c] == '_') what[c] = ' ';
            }
            int item = job->carryingItem >= 0 ? job->carryingItem : job->targetItem;
            if (item >= 0 && item < itemHighWaterMark && items[item].active) {
                size_t n = strlen(what);
                snprintf(what + n, sizeof(what) - n, " %s", ItemName(items[item].type));
            }
            PlanStep* s = PlanAdd(out, PLAN_WORK, what);
            if (s) { s->waiting = out->count > 1; if (s->current) PlanTargetGoal(s, m); }
        }
    }

    // 4. Nothing above: its free time, or nothing at all
    if (out->count == 0) {
        if (m->freetimeState == FREETIME_PLAY) PlanAdd(out, PLAN_OWN, "Playing a game");
        else if (TalkPartner(moverIdx) >= 0) PlanAdd(out, PLAN_OWN, "Talking");
        else if (m->isDrafted) PlanAdd(out, PLAN_ORDER, "Drafted: waiting for orders");
        else PlanAdd(out, PLAN_IDLE, "Idle");
    }
    return out->count;
}
