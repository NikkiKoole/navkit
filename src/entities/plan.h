// plan.h - what a mover will do next, and why (docs/todo/ui/game-structure.md "The plan")
//
// One read-only list per mover, built fresh each time from what already drives it: a need it
// is seeing to, its action queue (running, or put aside for that need), its job, or its free
// time. Each step says where it came from, so the UI can colour it (the dreamengine sketches
// nk-dials / nk-sims / nk-colony: red own need, blue you asked, yellow work). Nothing here
// changes the mover; nothing is saved.
#ifndef PLAN_H
#define PLAN_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PLAN_NEED,      // a need it is seeing to (cuts in front of everything else)
    PLAN_ORDER,     // the player asked (a player action queue)
    PLAN_WORK,      // a job it claimed
    PLAN_OWN,       // its own idea: sit-then-eat, free time at home, a talk, a game
    PLAN_IDLE,      // nothing to do
    PLAN_SOURCE_COUNT
} PlanSource;

typedef enum { PLAN_NEED_NONE, PLAN_NEED_HUNGER, PLAN_NEED_THIRST, PLAN_NEED_ENERGY,
               PLAN_NEED_BLADDER, PLAN_NEED_WARMTH } PlanNeed;

typedef struct {
    uint8_t source;       // PlanSource
    uint8_t need;         // PlanNeed (PLAN_NEED steps): which need, for the "why" label
    bool current;         // the step being done now (the first step)
    bool waiting;         // put aside until the step before it is done (a suspended queue)
    bool hasTarget;       // x, y, z: where the step takes place (a cell)
    int16_t x, y, z;
    char what[48];        // "Going to a tap", "Walk to Chair", "Haul"
} PlanStep;

#define PLAN_MAX_STEPS 10

typedef struct {
    PlanStep steps[PLAN_MAX_STEPS];
    int count;
} MoverPlan;

// Fills *out (always at least one step for an active mover: idle is a step). Returns count.
int BuildMoverPlan(int moverIdx, MoverPlan* out);
const char* PlanSourceName(PlanSource s);   // "own need", "you asked", "work", "own idea", "idle"

#endif
