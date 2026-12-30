// action_queue.h - a mover's queue of small steps (docs/todo/architecture/action-queue-and-need-index.md)
//
// A queue is a short list of steps a mover works through in order: walk to a thing, pick it up,
// sit, eat, wait. Optional steps are skipped when they can't happen (no chair: eat standing),
// a required step that fails ends the queue. While a queue runs the mover's freetime state is
// FREETIME_QUEUE (not idle: no jobs, no talk). Freetime runs it (needs.c); the first user is
// sit-then-eat, later the player's commands go into the same queue.
//
// Per mover, kept next to the movers like the paths (moverQueues[i]) and saved (v112).
#ifndef ACTION_QUEUE_H
#define ACTION_QUEUE_H

#include <stdbool.h>
#include <stdint.h>
#include "mover.h"

typedef enum {            // append only: saves store the number
    ACT_NONE,
    ACT_WALK_TO,          // to the target's cell (an item: within reach)
    ACT_PICK_UP,          // the target item (one unit of a stack) into a free hand
    ACT_SIT,              // on the target furniture (reserved when the queue was made; held to the end)
    ACT_EAT,              // the food picked up by this queue (or the target item), eatingDurationGH
    ACT_WAIT,             // duration game seconds
    ACT_LINGER,           // stay seated after a meal while someone at the same table still eats
                          // (at most duration game seconds; ends at once with nobody else eating)
    ACT_PUT_TRASH_IN,     // the wrapper / can / leftovers in hand into the target container (a bin);
                          // not within reach: dropped where it stands
    ACT_DROP_TRASH,       // the wrapper / can / leftovers in hand onto the ground here
    ACT_SEARCH_BIN,       // rummage in the target bin a while, then stow what's worth taking
                          // (empty cans: the deposit, City 1999) until nothing more fits
    ACT_STOW,             // the target item (or what this queue picked up) into pockets / backpack /
                          // a held bag (MoverStow); stays in the hand when nothing has room
    ACT_CASH_IN,          // at the target bottle machine: hand in the empty cans carried, one at a
                          // time, for their deposit (money.h); ends when none are left or the till is short
    ACT_TIDY,             // clean the target cell's floor: duration game seconds there, then the dirt
                          // goes down DIRT_CLEAN_AMOUNT (free time at home, adverts.h)
    ACT_RIDE_WIDE,        // a 2-wide cart (widetrack.h): walk to the platform cell (x, y, z) of stop
                          // target, wait, board, ride to stop pad, get off. duration: 1 once arrived
                          // on the platform (the walk part is done)
    ACT_USE_FURNITURE,    // hand over to the need at the target furniture (pad = NeedUse, needs.h:
                          // sleep in the bed, use the toilet, drink at the tap): the queue ends
                          // there, the need's own states walk, use and let go. Always last.
    ACT_SOCIALISE,        // out for company (social.c): seated at a table, stays while someone else
                          // sits at it, up to duration; alone it leaves after SOCIALISE_ALONE_GH;
                          // put aside for any need a free mover would see to, then taken up again
    ACT_PUT_ON_SHOES,     // the pair this queue picked up goes on the mover's feet (shoes.h)
    ACT_DRINK,            // the drink in hand (a bottle this queue picked up), drinkingDurationGH,
                          // where the mover is; its empty bottle is set down (bottles.h)
    ACT_PUT_ON_CLOTHES,   // the clothing this queue picked up goes on the body, the old off (clothes.h)
    ACT_TYPE_COUNT
} ActionType;

typedef enum {            // append only
    ATGT_NONE,
    ATGT_CELL,            // x, y, z
    ATGT_ITEM,            // target = item index
    ATGT_FURNITURE,       // target = furniture index
} ActionTargetKind;

typedef struct {
    uint8_t type;         // ActionType
    uint8_t targetKind;   // ActionTargetKind
    uint8_t optional;     // skip instead of ending the queue when it can't happen
    uint8_t started;      // set up (goal set, clock started)
    int target;           // item / furniture index
    int16_t x, y, z;      // ATGT_CELL
    int16_t pad;
    float progress;       // game seconds done (walks: the seek clock)
    float duration;       // ACT_WAIT
} MoverAction;

#define MAX_MOVER_ACTIONS 8

typedef enum { QUEUE_FROM_FREETIME, QUEUE_FROM_PLAYER } QueueSource;

// Interactions (docs/todo/architecture/action-queue-and-need-index.md "The Sims model"): the
// queue is a list of whole things to do ("Eat Bread", "Sit on the Sofa", "Go to 12,4"); the head
// is what the mover does now and is expanded into steps (above) when it becomes the head. The
// list is what the plan shows; the steps are how it is done.
typedef enum {            // append only: saves store the number
    INT_STEPS,            // steps given as they are (QueuePush; an old save's queue): only ever the head
    INT_GO,               // walk to cell x, y, z
    INT_EAT,              // walk to item target, pick one up, eat it
    INT_PICK_UP,          // walk to item target, pick one up, put it away
    INT_PICK_UP_MONEY,    // walk to item target (coins), into the purse
    INT_SIT,              // walk to furniture target, sit, stay duration game seconds (an order; relax at home)
    INT_SEARCH_BIN,       // walk to bin item target, rummage
    INT_CASH_IN,          // walk to bottle machine target, hand in the cans
    INT_USE_FURNITURE,    // hand over to the need at furniture target (aux = NeedUse): always last
    INT_RIDE_WIDE,        // a 2-wide cart from stop target to stop aux, boarding at platform x, y, z
    INT_SIT_THEN_EAT,     // pick up food target (and drink), to seat target2, sit, eat (drink), linger or stay on (a meal at a table)
    INT_TIDY,             // walk to cell x, y, z, clean its floor for duration
    INT_STAND,            // walk to cell x, y, z, stand there for duration (look out, potter)
    INT_GO_OUT,           // (fetch drink,) walk to seat target, sit, (drink,) stay for company up to duration (social.c)
    INT_KIND_COUNT
} InteractionKind;

typedef struct {
    uint8_t kind;         // InteractionKind
    uint8_t source;       // QueueSource: who put it there
    int16_t aux;          // NeedUse (use furniture), the stop it goes to (ride)
    int target;           // item / furniture / stop index (-1: none)
    int target2;          // the seat (sit-then-eat), -1: none
    int drink;            // a bottle or cup taken to the table too (sit-then-eat, go out; bottles.h), -1: none
    int16_t x, y, z;      // a cell (go, tidy, stand, a ride's platform)
    int16_t pad;
    float duration;       // game seconds (sit, tidy, stand, go out)
} Interaction;

#define MAX_INTERACTIONS 8

typedef struct {
    MoverAction steps[MAX_MOVER_ACTIONS];   // the head interaction, expanded
    uint8_t count;        // steps of the head
    uint8_t current;      // the step being done
    uint8_t source;       // QueueSource of the head
    uint8_t suspended;    // put aside for a critical need: freetime handles the need, then it resumes
    int heldItem;         // what ACT_PICK_UP took (ACT_EAT eats it), -1 = none
    int seat;             // furniture this queue reserved (released at the end), -1 = none
    Interaction items[MAX_INTERACTIONS];    // items[0] = the head (its steps above), then what waits
    uint8_t itemCount;
} MoverQueue;

extern MoverQueue moverQueues[MAX_MOVERS];

void QueueResetAll(void);                         // new world / old save: every queue empty
// After a load (item reservations aren't saved): each running or put-aside queue takes back the
// items it will pick up, its head's and what waits (saveload.c RebuildPostLoadState)
void QueueReserveAfterLoad(void);
void QueueReset(int moverIdx);                    // empty, nothing held or reserved (no releases)
void QueueDrop(int moverIdx);                     // before a new queue: an old one's seat and items let go, then empty
bool QueuePush(int moverIdx, MoverAction a);      // a step into the head (INT_STEPS); false: full
// An interaction at the end of the queue; with none there it becomes the head and is expanded
// at once (QueueStart then runs it). False: the queue is full.
bool QueueAdd(int moverIdx, Interaction it);
const char* InteractionLabel(const Interaction* it);   // "Eat Bread", "Sit on the Sofa" (TextFormat buffer)
// Builders
static inline Interaction IntAt(int kind, QueueSource src, int target) {
    return (Interaction){ .kind = (uint8_t)kind, .source = (uint8_t)src, .target = target, .target2 = -1, .drink = -1 };
}
static inline Interaction IntAtCell(int kind, QueueSource src, int x, int y, int z, float duration) {
    return (Interaction){ .kind = (uint8_t)kind, .source = (uint8_t)src, .target = -1, .target2 = -1,
                          .x = (int16_t)x, .y = (int16_t)y, .z = (int16_t)z, .duration = duration, .drink = -1 };
}
// Insert n steps at position pos (current + 1 = right after the step being done: a follow-up,
// like throwing the wrapper away after eating). False: they don't all fit (nothing inserted).
bool QueueInsert(int moverIdx, int pos, const MoverAction* steps, int n);
bool QueueBusy(int moverIdx);                     // a queue is running (freetimeState == FREETIME_QUEUE)
void QueueStart(int moverIdx, QueueSource src);   // run it: the mover's freetime state becomes FREETIME_QUEUE
void QueueEnd(int moverIdx);                      // stop: release the seat and reserved items, freetime NONE
int QueueTableOfSeat(int seat);                   // the table next to a seat (furniture index), -1 = none
void QueueTick(int moverIdx);                     // do the current step (needs.c, FREETIME_QUEUE)
// Interrupt and resume (needs.c): a critical need puts a running queue aside (QueueSuspend:
// freetime NONE, the need is handled as usual); once the mover is free again it carries on
// with the step it was on (QueueResume). setting queueYieldsToNeeds (default on).
bool QueueSuspended(int moverIdx);
void QueueSuspend(int moverIdx);
void QueueResume(int moverIdx);
bool QueueWantsInterrupt(int moverIdx);          // running, and a critical need may interrupt it
bool QueueReadyToResume(int moverIdx);           // put aside, and the need is handled (or can't be now)
extern bool queueYieldsToNeeds;
const char* QueueStepName(int moverIdx);          // "Walking to Chair", NULL when idle (describe)

// Step builders
static inline MoverAction ActWalkToItem(int item, bool optional) {
    return (MoverAction){ .type = ACT_WALK_TO, .targetKind = ATGT_ITEM, .target = item, .optional = optional };
}
static inline MoverAction ActWalkToFurniture(int f, bool optional) {
    return (MoverAction){ .type = ACT_WALK_TO, .targetKind = ATGT_FURNITURE, .target = f, .optional = optional };
}
static inline MoverAction ActWalkToCell(int x, int y, int z, bool optional) {
    return (MoverAction){ .type = ACT_WALK_TO, .targetKind = ATGT_CELL, .x = (int16_t)x, .y = (int16_t)y,
                          .z = (int16_t)z, .target = -1, .optional = optional };
}
static inline MoverAction ActPickUp(int item, bool optional) {
    return (MoverAction){ .type = ACT_PICK_UP, .targetKind = ATGT_ITEM, .target = item, .optional = optional };
}
static inline MoverAction ActSit(int f, bool optional) {
    return (MoverAction){ .type = ACT_SIT, .targetKind = ATGT_FURNITURE, .target = f, .optional = optional };
}
static inline MoverAction ActEatHeld(void) {
    return (MoverAction){ .type = ACT_EAT, .targetKind = ATGT_NONE, .target = -1 };
}
static inline MoverAction ActDrinkHeld(void) {
    return (MoverAction){ .type = ACT_DRINK, .targetKind = ATGT_NONE, .target = -1, .optional = 1 };
}
static inline MoverAction ActLinger(float maxGameSeconds) {
    return (MoverAction){ .type = ACT_LINGER, .duration = maxGameSeconds, .target = -1, .optional = 1 };
}
#define LINGER_MAX_GH 0.5f   // longest a diner lingers for a slow eater (game hours)
static inline MoverAction ActPutTrashIn(int container) {
    return (MoverAction){ .type = ACT_PUT_TRASH_IN, .targetKind = ATGT_ITEM, .target = container };
}
static inline MoverAction ActDropTrash(void) {
    return (MoverAction){ .type = ACT_DROP_TRASH, .target = -1 };
}
static inline MoverAction ActSearchBin(int bin) {
    return (MoverAction){ .type = ACT_SEARCH_BIN, .targetKind = ATGT_ITEM, .target = bin };
}
static inline MoverAction ActStowHeld(void) {
    return (MoverAction){ .type = ACT_STOW, .target = -1, .optional = 1 };
}
static inline MoverAction ActCashIn(int machine) {
    return (MoverAction){ .type = ACT_CASH_IN, .targetKind = ATGT_FURNITURE, .target = machine };
}
#define CASH_IN_PER_UNIT_GH 0.01f   // feeding one can into the machine (game hours)
#define SEARCH_BIN_GH 0.2f   // rummaging in a bin (game hours), as scrounging
static inline MoverAction ActTidy(int x, int y, int z, float gameSeconds) {
    return (MoverAction){ .type = ACT_TIDY, .targetKind = ATGT_CELL, .x = (int16_t)x, .y = (int16_t)y,
                          .z = (int16_t)z, .target = -1, .duration = gameSeconds };
}
static inline MoverAction ActRideWide(int fromStop, int toStop, int platX, int platY, int platZ) {
    return (MoverAction){ .type = ACT_RIDE_WIDE, .targetKind = ATGT_CELL, .x = (int16_t)platX, .y = (int16_t)platY,
                          .z = (int16_t)platZ, .target = fromStop, .pad = (int16_t)toStop };
}
static inline MoverAction ActUseFurniture(int f, int needUse) {
    return (MoverAction){ .type = ACT_USE_FURNITURE, .targetKind = ATGT_FURNITURE, .target = f, .pad = (int16_t)needUse };
}
#define SOCIALISE_ALONE_GH 1.0f   // how long one out for company waits at a table alone
static inline MoverAction ActSocialise(float maxGameSeconds) {
    return (MoverAction){ .type = ACT_SOCIALISE, .duration = maxGameSeconds, .target = -1 };
}
// The same, waiting alone only aloneMinutes (game minutes) before it leaves: staying on after a
// meal at a meeting place (a town's diner)
static inline MoverAction ActSocialiseAlone(float maxGameSeconds, int aloneMinutes) {
    return (MoverAction){ .type = ACT_SOCIALISE, .duration = maxGameSeconds, .target = -1, .pad = (int16_t)aloneMinutes };
}
static inline MoverAction ActWait(float gameSeconds) {
    return (MoverAction){ .type = ACT_WAIT, .duration = gameSeconds, .target = -1 };
}

// Player commands (step 3): the selected mover does what fits the cell the player points at:
// food -> walk there, pick it up, eat; another item -> walk there, pick it up; a seat (chair,
// sofa, desk) -> walk there, sit a while; a bottle machine -> walk there, cash in the cans;
// walkable ground -> walk there. append (Shift) adds it
// to a running player queue instead of replacing it. A job or a need it was busy with is
// dropped. Fills *said with what it will do ("Kira: eat Berries"). False: nothing to do there.
bool QueueCommandAt(int moverIdx, int x, int y, int z, bool append, char* said, int saidLen);
// Every command that fits the cell, in the order E would pick (the object menu lists them:
// src/ui/object_menu.c; append: as Shift would add it). A command it can't do now has why
// set ("not tired", "in use"): shown greyed with the reason. QueueCommandRun does one.
typedef enum {
    CMD_SEARCH_BIN, CMD_EAT, CMD_CASH_IN, CMD_PICK_UP_MONEY, CMD_PICK_UP, CMD_SIT,
    CMD_SLEEP, CMD_TOILET, CMD_DRINK_TAP, CMD_GO, CMD_COUNT
} CellCommandVerb;
typedef struct {
    uint8_t verb;         // CellCommandVerb
    int target;           // item / furniture index (-1: the cell)
    char label[40];       // "Eat Bread", "Sleep", "Go here"
    const char* why;      // NULL: can do it now; else why not (static text)
} CellCommand;
#define MAX_CELL_COMMANDS 8
int QueueCommandsAt(int moverIdx, int x, int y, int z, bool append, CellCommand* out, int max);
bool QueueCommandRun(int moverIdx, int x, int y, int z, const CellCommand* c, bool append, char* said, int saidLen);
// What is on the cell, for the menu's header ("Double Bed", "Bread", "Here"); "" = nothing
const char* QueueCellName(int x, int y, int z);
// "Walk to Chair > [Sit] > Wait" (the current step in brackets), "" when no queue runs
void QueueDescribe(int moverIdx, char* buf, int len);
// Ride a 2-wide cart from stop to stop (widetrack.h): a player queue (a job or need it was busy
// with is dropped). False with *said filled when it can't (no such stops, no platform).
bool QueueRideWide(int moverIdx, int fromStop, int toStop, char* said, int saidLen);
const char* QueueActionLabel(const MoverAction* a);   // "Walk to Chair", "Sit" (a TextFormat buffer)
#define QUEUE_SIT_WHILE_GH 0.5f   // a commanded sit lasts this long (game hours)

// Sit-then-eat (needs.c): at its food, a mover with a free hand and a free seat nearby takes
// one unit to the seat and eats there. True = the queue was started.
bool QueueSitThenEat(int moverIdx, int foodItem);
extern bool sitToEat;   // setting (default on)
extern bool dinerStay;  // setting: after a meal at a meeting place, stay on for company

#endif
