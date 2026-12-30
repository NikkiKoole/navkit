// The action queue (src/entities/action_queue.c): a mover's list of small steps, run by freetime.
// First user: sit-then-eat (at its food, a hungry mover with a free hand and a seat nearby takes
// one unit to the seat and eats there). docs/todo/architecture/action-queue-and-need-index.md
#include "../vendor/c89spec.h"
#include "../vendor/raylib.h"
#include "../src/game_state.h"
#include "../src/world/grid.h"
#include "../src/entities/mover.h"
#include "../src/entities/items.h"
#include "../src/entities/item_defs.h"
#include "../src/entities/jobs.h"
#include "../src/entities/stockpiles.h"
#include "../src/entities/furniture.h"
#include "../src/entities/inventory.h"
#include "../src/entities/containers.h"
#include "../src/entities/action_queue.h"
#include "../src/entities/plan.h"
#include "../src/core/describe.h"
#include "../src/simulation/plants.h"
#include "../src/simulation/needs.h"
#include "../src/simulation/balance.h"
#include "../src/core/time.h"
#include "../src/core/state_audit.h"
#include "test_helpers.h"
#include <string.h>

static bool test_verbose = false;
bool SaveWorld(const char* filename);
bool LoadWorld(const char* filename);

// A 16x5 floor at z=0, one hungry mover at (1,2), a stack of 3 berries at (3,2)
static int food;
static int Setup(const char* ascii) {
    InitTestGridFromAscii(ascii);
    moverPathAlgorithm = PATH_ALGO_ASTAR;
    ClearMovers(); ClearItems(); ClearStockpiles(); ClearJobs(); ClearPlants(); ClearFurniture();
    InitBalance();
    hungerEnabled = true; energyEnabled = false; bodyTempEnabled = false;
    thirstEnabled = false; bladderEnabled = false;
    dayLength = 60.0f;
    gameDeltaTime = TICK_DT;
    currentTick = 1;
    sitToEat = true;
    food = SpawnItem(3 * CELL_SIZE + CELL_SIZE * 0.5f, 2 * CELL_SIZE + CELL_SIZE * 0.5f, 0.0f, ITEM_BERRIES);
    items[food].stackCount = 3;
    Point goal = {1, 2, 0};
    InitMover(&movers[0], 1.5f * CELL_SIZE, 2.5f * CELL_SIZE, 0.0f, goal, MOVER_SPEED);
    moverCount = 1;
    movers[0].hunger = 0.25f;
    return 0;
}

static const char* openFloor =
    "................\n"
    "................\n"
    "................\n"
    "................\n"
    "................\n";

typedef struct { bool queued, ateStanding, ate; int ateX, ateY; } Run;

// Run until the mover ate (hunger went up) or the time is up
static Run RunUntilFed(int maxTicks) {
    Run r = {0};
    float before = movers[0].hunger;
    for (int t = 0; t < maxTicks; t++) {
        Tick();
        NeedsTick();
        ProcessFreetimeNeeds();
        if (movers[0].freetimeState == FREETIME_QUEUE) r.queued = true;
        if (movers[0].freetimeState == FREETIME_EATING) r.ateStanding = true;
        if (movers[0].hunger > before + 0.05f) {
            r.ate = true;
            r.ateX = (int)(movers[0].x / CELL_SIZE);
            r.ateY = (int)(movers[0].y / CELL_SIZE);
            break;
        }
        before = movers[0].hunger;
    }
    return r;
}

describe(sit_then_eat) {
    it("takes one berry to the chair, sits and eats there; the seat and the rest are free after") {
        Setup(openFloor);
        int chair = SpawnFurniture(9, 2, 0, FURNITURE_CHAIR, MAT_OAK);
        Run r = RunUntilFed(20000);
        expect(r.ate && r.queued && !r.ateStanding);
        expect(r.ateX == 9 && r.ateY == 2);   // at the chair
        // A tick later the queue is over: idle again, seat free, hands empty, two berries left
        Tick(); NeedsTick(); ProcessFreetimeNeeds();
        expect(movers[0].freetimeState != FREETIME_QUEUE);
        expect(FurnitureHasRoom(chair));
        expect(movers[0].hands[0] == -1 && movers[0].hands[1] == -1);
        expect(items[food].active && items[food].stackCount == 2 && items[food].reservedBy == -1);
        expect(RunStateAudit(test_verbose) == 0);
    }

    it("no seat nearby: eats standing where the food lies, as before") {
        Setup(openFloor);
        Run r = RunUntilFed(20000);
        expect(r.ate && !r.queued && r.ateStanding);
        expect(r.ateX >= 2 && r.ateX <= 3 && r.ateY == 2);   // within reach of the berries
    }

    it("a seat it can't reach: the walk and the sitting are skipped, it still eats") {
        Setup("................\n"
              "........###.....\n"
              "........#.#.....\n"
              "........###.....\n"
              "................\n");
        SpawnFurniture(9, 2, 0, FURNITURE_CHAIR, MAT_OAK);   // walled in
        Run r = RunUntilFed(60000);
        expect(r.ate && r.queued);
        expect(!(r.ateX == 9 && r.ateY == 2));
        expect(movers[0].hands[0] == -1 && movers[0].hands[1] == -1);
    }

    it("setting off (sitToEat 0): eats standing") {
        Setup(openFloor);
        SpawnFurniture(9, 2, 0, FURNITURE_CHAIR, MAT_OAK);
        sitToEat = false;
        Run r = RunUntilFed(20000);
        expect(r.ate && !r.queued && r.ateStanding);
        sitToEat = true;
    }
}

describe(action_queue_basics) {
    it("optional steps that can't happen are skipped, a required one ends the queue") {
        Setup(openFloor);
        QueueReset(0);
        QueuePush(0, ActSit(5, true));          // no such furniture: skipped
        QueuePush(0, ActWait(0.5f));
        QueueStart(0, QUEUE_FROM_PLAYER);
        for (int t = 0; t < 120 && QueueBusy(0); t++) { Tick(); ProcessFreetimeNeeds(); }
        expect(!QueueBusy(0));                  // waited and finished
        QueueReset(0);
        QueuePush(0, ActPickUp(12345, false));  // required, impossible
        QueuePush(0, ActWait(100.0f));
        QueueStart(0, QUEUE_FROM_PLAYER);
        ProcessFreetimeNeeds();
        expect(!QueueBusy(0) && movers[0].freetimeState == FREETIME_NONE);
    }

    it("a queue is saved and loaded (v112)") {
        Setup(openFloor);
        int chair = SpawnFurniture(9, 2, 0, FURNITURE_CHAIR, MAT_OAK);
        for (int t = 0; t < 20000 && movers[0].freetimeState != FREETIME_QUEUE; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
        }
        expect(movers[0].freetimeState == FREETIME_QUEUE);
        int count = moverQueues[0].count, current = moverQueues[0].current;
        expect(SaveWorld("/tmp/test_action_queue_save.bin"));
        ClearItems(); ClearMovers();
        expect(LoadWorld("/tmp/test_action_queue_save.bin"));
        expect(movers[0].freetimeState == FREETIME_QUEUE);
        expect(moverQueues[0].count == count && moverQueues[0].current == current);
        expect(moverQueues[0].seat == chair);
        // and it carries on: eats at the chair
        Run r = RunUntilFed(20000);
        expect(r.ate && r.ateX == 9 && r.ateY == 2);
    }

    it("orders waiting behind the head are saved and loaded, and done after it (v147)") {
        Setup(openFloor);
        movers[0].hunger = 0.6f;
        char said[128];
        expect(QueueCommandAt(0, 12, 4, 0, false, said, sizeof(said)));   // go there
        expect(QueueCommandAt(0, 3, 2, 0, true, said, sizeof(said)));     // then eat the berries
        expect(QueueCommandAt(0, 6, 1, 0, true, said, sizeof(said)));     // then go there
        expect(moverQueues[0].itemCount == 3);
        expect(SaveWorld("/tmp/test_action_queue_save2.bin"));
        ClearItems(); ClearMovers();
        expect(LoadWorld("/tmp/test_action_queue_save2.bin"));
        const MoverQueue* q = &moverQueues[0];
        expect(q->itemCount == 3 && q->items[0].kind == INT_GO && q->items[1].kind == INT_EAT && q->items[2].kind == INT_GO);
        expect(items[food].reservedBy == 0);   // the waiting meal still holds its berries
        bool wasThere = false;
        for (int t = 0; t < 60000 && QueueBusy(0); t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if ((int)(movers[0].x / CELL_SIZE) == 12 && (int)(movers[0].y / CELL_SIZE) == 4) wasThere = true;
        }
        expect(wasThere && movers[0].hunger > 0.6f);
        expect((int)(movers[0].x / CELL_SIZE) == 6 && (int)(movers[0].y / CELL_SIZE) == 1);
    }

    it("ending a queue lets go of what a waiting order reserved") {
        Setup(openFloor);
        char said[128];
        expect(QueueCommandAt(0, 12, 4, 0, false, said, sizeof(said)));
        expect(QueueCommandAt(0, 3, 2, 0, true, said, sizeof(said)));
        expect(items[food].reservedBy == 0);
        QueueEnd(0);
        expect(items[food].reservedBy == -1 && moverQueues[0].itemCount == 0);
    }
}

// Run until the queue is done (or the time is up); true = it finished
static bool RunQueue(int maxTicks) {
    for (int t = 0; t < maxTicks; t++) {
        Tick(); NeedsTick(); ProcessFreetimeNeeds();
        if (!QueueBusy(0)) return true;
    }
    return false;
}
static int CellX(void) { return (int)(movers[0].x / CELL_SIZE); }
static int CellY(void) { return (int)(movers[0].y / CELL_SIZE); }

describe(player_commands) {
    it("ground: walks there") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        char said[128];
        expect(QueueCommandAt(0, 12, 4, 0, false, said, sizeof(said)));
        expect(strstr(said, "go to 12,4") != NULL);
        expect(movers[0].freetimeState == FREETIME_QUEUE);
        expect(RunQueue(20000));
        expect(CellX() == 12 && CellY() == 4);
    }
    it("food: walks there, picks one up and eats it (even when not hungry)") {
        Setup(openFloor);
        movers[0].hunger = 0.6f;
        char said[128];
        expect(QueueCommandAt(0, 3, 2, 0, false, said, sizeof(said)));
        expect(strstr(said, "eat") != NULL);
        expect(RunQueue(20000));
        expect(movers[0].hunger > 0.6f);
        expect(items[food].active && items[food].stackCount == 2 && items[food].reservedBy == -1);
    }
    it("food lying at the far edge of its cell: still in reach when it arrives from the other side") {
        // Bug: walking stops as soon as the mover is in the item's cell; with the item 4 px
        // into the cell from the west and the mover coming from the east it stood ~0.85
        // cells away, the pick-up wanted 0.75: the command failed (needs: seek timed out)
        Setup(openFloor);
        movers[0].hunger = 0.6f;
        items[food].x = 3 * CELL_SIZE + 4.0f;
        movers[0].x = 12.5f * CELL_SIZE;
        char said[128];
        expect(QueueCommandAt(0, 3, 2, 0, false, said, sizeof(said)));
        expect(RunQueue(20000));
        expect(movers[0].hunger > 0.6f);
        expect(items[food].active && items[food].stackCount == 2);
    }
    it("a seat: walks there, sits a while, then the seat is free again") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        int chair = SpawnFurniture(9, 2, 0, FURNITURE_CHAIR, MAT_OAK);
        char said[128];
        expect(QueueCommandAt(0, 9, 2, 0, false, said, sizeof(said)));
        expect(!FurnitureHasRoom(chair));   // reserved for it
        bool satThere = false;
        for (int t = 0; t < 40000 && QueueBusy(0); t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if (moverQueues[0].current == 2 && CellX() == 9 && CellY() == 2) satThere = true;
        }
        expect(satThere && !QueueBusy(0));
        expect(FurnitureHasRoom(chair));
    }
    it("Shift appends: go there, then eat") {
        Setup(openFloor);
        movers[0].hunger = 0.6f;
        char said[128];
        expect(QueueCommandAt(0, 12, 4, 0, false, said, sizeof(said)));
        expect(QueueCommandAt(0, 3, 2, 0, true, said, sizeof(said)));
        expect(strstr(said, "then eat") != NULL);
        expect(moverQueues[0].itemCount == 2 && moverQueues[0].count == 1);   // go (the head, 1 step), then eat waits
        expect(moverQueues[0].items[1].kind == INT_EAT);
        bool wasThere = false;
        for (int t = 0; t < 40000 && QueueBusy(0); t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if (CellX() == 12 && CellY() == 4) wasThere = true;
        }
        expect(wasThere && movers[0].hunger > 0.6f);
    }
    it("eat, then walk on: the queue carries on after the meal; the wrapper is dealt with after") {
        Setup(openFloor);
        movers[0].hunger = 0.6f;
        SpawnItem(5 * CELL_SIZE + CELL_SIZE * 0.5f, 2 * CELL_SIZE + CELL_SIZE * 0.5f, 0.0f, ITEM_SNACK);
        char said[128];
        expect(QueueCommandAt(0, 5, 2, 0, false, said, sizeof(said)));
        expect(strstr(said, "Snack") != NULL || strstr(said, "snack") != NULL);
        expect(QueueCommandAt(0, 12, 4, 0, true, said, sizeof(said)));
        expect(RunQueue(40000));
        expect(CellX() == 12 && CellY() == 4);   // walked on after eating
        expect(movers[0].hunger > 0.6f);
        // no bin here: the wrapper is dropped once the queue is done
        for (int t = 0; t < 600 && movers[0].heldTrash != ITEM_NONE; t++) { Tick(); NeedsTick(); ProcessFreetimeNeeds(); }
        expect(movers[0].heldTrash == ITEM_NONE);
    }
    it("a command replaces what it was doing (here: on its way to food)") {
        Setup(openFloor);
        for (int t = 0; t < 200 && movers[0].freetimeState != FREETIME_SEEKING_FOOD; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
        }
        expect(movers[0].freetimeState == FREETIME_SEEKING_FOOD);
        expect(items[food].reservedBy == 0);
        char said[128];
        expect(QueueCommandAt(0, 12, 4, 0, false, said, sizeof(said)));
        expect(movers[0].freetimeState == FREETIME_QUEUE);
        expect(items[food].reservedBy == -1);   // the food it was going for is free again
        expect(RunQueue(20000));
        expect(CellX() == 12 && CellY() == 4);
    }
    it("a wall: nothing to do there") {
        Setup("................\n"
              "........#.......\n"
              "................\n");
        char said[128];
        expect(!QueueCommandAt(0, 8, 1, 0, false, said, sizeof(said)));
        expect(!QueueBusy(0));
    }
}

describe(linger) {
    it("lingers at the table while a tablemate still eats, then gets up") {
        Setup(openFloor);
        SpawnFurniture(9, 2, 0, FURNITURE_TABLE, MAT_OAK);
        SpawnFurniture(9, 1, 0, FURNITURE_CHAIR, MAT_OAK);
        int chair1 = SpawnFurniture(9, 3, 0, FURNITURE_CHAIR, MAT_OAK);
        // A second diner with food in hand sits at the other chair and waits (until the first one
        // is eating, then it starts eating too: it finishes a moment later)
        Point g = {9, 3, 0};
        InitMover(&movers[1], 9.5f * CELL_SIZE, 3.5f * CELL_SIZE, 0.0f, g, MOVER_SPEED);
        moverCount = 2;
        movers[1].hunger = 1.0f;   // not hungry: it doesn't eat the snack on its own
        int snack = SpawnItem(9.5f * CELL_SIZE, 3.5f * CELL_SIZE, 0.0f, ITEM_BERRIES);
        expect(MoverHold(1, snack));
        QueueReset(1);
        QueuePush(1, ActWalkToFurniture(chair1, false));
        QueuePush(1, ActSit(chair1, false));
        QueuePush(1, ActWait(1e9f));
        QueuePush(1, ActEatHeld());
        ReserveFurniture(chair1, 1);
        moverQueues[1].seat = chair1;
        moverQueues[1].heldItem = snack;
        QueueStart(1, QUEUE_FROM_FREETIME);
        bool secondStarted = false, lingered = false;
        int lingeredAlone = 0;   // ticks lingering with nobody else eating (1 allowed: the order within a tick)
        for (int t = 0; t < 40000; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            const MoverQueue* q0 = &moverQueues[0];
            MoverQueue* q1 = &moverQueues[1];
            bool zeroEating = QueueBusy(0) && q0->current < q0->count && q0->steps[q0->current].type == ACT_EAT;
            if (zeroEating && !secondStarted && QueueBusy(1) && q1->steps[q1->current].type == ACT_WAIT) {
                q1->steps[q1->current].duration = 0;   // done waiting: eat
                secondStarted = true;
            }
            bool zeroLingering = QueueBusy(0) && q0->current < q0->count && q0->steps[q0->current].type == ACT_LINGER;
            bool oneEating = QueueBusy(1) && q1->steps[q1->current].type == ACT_EAT;
            if (zeroLingering) { lingered = true; if (!oneEating) lingeredAlone++; }
            if (secondStarted && !QueueBusy(0) && !QueueBusy(1)) break;
        }
        expect(secondStarted && lingered && lingeredAlone <= 1);
        expect(!QueueBusy(0) && !QueueBusy(1));
    }
    it("alone at the table: no lingering") {
        Setup(openFloor);
        SpawnFurniture(9, 2, 0, FURNITURE_TABLE, MAT_OAK);
        SpawnFurniture(9, 1, 0, FURNITURE_CHAIR, MAT_OAK);
        bool lingered = false;
        for (int t = 0; t < 40000; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            const MoverQueue* q0 = &moverQueues[0];
            if (QueueBusy(0) && q0->current < q0->count && q0->steps[q0->current].type == ACT_LINGER) lingered = true;
            if (movers[0].hunger > 0.5f && !QueueBusy(0)) break;
        }
        expect(!lingered && movers[0].hunger > 0.5f);
    }
}

describe(follow_ups_and_interrupts) {
    it("after eating, the wrapper goes in the bin next (inserted), before walking on") {
        Setup(openFloor);
        movers[0].hunger = 0.6f;
        SpawnItem(5 * CELL_SIZE + CELL_SIZE * 0.5f, 2 * CELL_SIZE + CELL_SIZE * 0.5f, 0.0f, ITEM_SNACK);
        int bin = SpawnItem(7 * CELL_SIZE + CELL_SIZE * 0.5f, 3 * CELL_SIZE + CELL_SIZE * 0.5f, 0.0f, ITEM_TRASH_BIN);
        char said[128];
        expect(QueueCommandAt(0, 5, 2, 0, false, said, sizeof(said)));
        expect(QueueCommandAt(0, 14, 4, 0, true, said, sizeof(said)));
        bool sawThrow = false, binBeforeArrival = false;
        for (int t = 0; t < 40000 && QueueBusy(0); t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            const MoverQueue* q = &moverQueues[0];
            // walking to the bin (the throw itself is instant on arrival)
            if (QueueBusy(0) && q->steps[q->current].type == ACT_WALK_TO && q->steps[q->current].target == bin) sawThrow = true;
            if (CellX() == 14 && CellY() == 4 && FirstInContainer(bin) >= 0) binBeforeArrival = true;
        }
        expect(sawThrow);
        expect(binBeforeArrival);
        expect(movers[0].heldTrash == ITEM_NONE);
        expect(CellX() == 14 && CellY() == 4);
    }

    it("a desperate bladder puts a long walk aside: toilet first, then it walks on") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        bladderEnabled = true;
        SpawnFurniture(6, 4, 0, FURNITURE_TOILET, MAT_OAK);
        char said[128];
        expect(QueueCommandAt(0, 15, 0, 0, false, said, sizeof(said)));
        bool suspended = false, usedToilet = false;
        for (int t = 0; t < 60000; t++) {
            if (t == 30) movers[0].bladder = 0.01f;   // desperate, on the way
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if (QueueSuspended(0)) suspended = true;
            if (movers[0].freetimeState == FREETIME_USING_TOILET) usedToilet = true;
            if (!QueueBusy(0) && !QueueSuspended(0) && t > 30) break;
        }
        expect(suspended && usedToilet);
        expect(CellX() == 15 && CellY() == 0);   // and then it finished the walk
        bladderEnabled = false;
    }

    it("queueYieldsToNeeds off: the order comes first") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        bladderEnabled = true;
        queueYieldsToNeeds = false;
        SpawnFurniture(6, 4, 0, FURNITURE_TOILET, MAT_OAK);
        char said[128];
        expect(QueueCommandAt(0, 15, 0, 0, false, said, sizeof(said)));
        bool suspended = false;
        for (int t = 0; t < 60000 && (QueueBusy(0) || t < 31); t++) {
            if (t == 30) movers[0].bladder = 0.01f;
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if (QueueSuspended(0)) suspended = true;
        }
        expect(!suspended && CellX() == 15 && CellY() == 0);
        queueYieldsToNeeds = true;
        bladderEnabled = false;
    }
}

static int SpawnAt(int x, int y, ItemType t) {
    return SpawnItem(x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, 0.0f, t);
}
static int CountIn(int container, ItemType t) {
    int n = 0;
    for (int c = FirstInContainer(container); c >= 0; c = NextInContainer(c)) if (items[c].type == t) n += items[c].stackCount;
    return n;
}
static int CansOnMover(void) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++)
        if (items[i].active && items[i].type == ITEM_EMPTY_CAN && ItemIsInMoverInventory(0, i)) n += items[i].stackCount;
    return n;
}

describe(bottle_run) {
    it("E on a bin: walks there, searches, the cans go in the backpack") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        int pack = SpawnAt(1, 2, ITEM_BACKPACK);
        expect(MoverWear(0, pack));
        int bin = SpawnAt(8, 3, ITEM_TRASH_BIN);
        for (int k = 0; k < 3; k++) PutItemInContainer(SpawnAt(8, 3, ITEM_EMPTY_CAN), bin);
        PutItemInContainer(SpawnAt(8, 3, ITEM_WRAPPER), bin);   // not worth taking
        char said[128];
        expect(QueueCommandAt(0, 8, 3, 0, false, said, sizeof(said)));
        expect(strstr(said, "search the bin") != NULL);
        expect(RunQueue(20000));
        expect(CountIn(pack, ITEM_EMPTY_CAN) == 3);
        expect(CountIn(bin, ITEM_EMPTY_CAN) == 0 && CountIn(bin, ITEM_WRAPPER) == 1);
        expect(items[bin].reservedBy == -1);
        expect(movers[0].hands[0] == -1 && movers[0].hands[1] == -1);
    }
    it("no bag: the cans go in a hand (stacked), none get lost") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        int bin = SpawnAt(8, 3, ITEM_TRASH_BIN);
        for (int k = 0; k < 4; k++) PutItemInContainer(SpawnAt(8, 3, ITEM_EMPTY_CAN), bin);
        char said[128];
        expect(QueueCommandAt(0, 8, 3, 0, false, said, sizeof(said)));
        expect(RunQueue(20000));
        expect(CansOnMover() >= 2 && CansOnMover() + CountIn(bin, ITEM_EMPTY_CAN) == 4);
        expect(movers[0].hands[0] >= 0);
    }
    it("two bins in a row (Shift): both searched") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        expect(MoverWear(0, SpawnAt(1, 2, ITEM_BACKPACK)));
        int binA = SpawnAt(6, 1, ITEM_TRASH_BIN), binB = SpawnAt(13, 3, ITEM_TRASH_BIN);
        PutItemInContainer(SpawnAt(6, 1, ITEM_EMPTY_CAN), binA);
        PutItemInContainer(SpawnAt(13, 3, ITEM_EMPTY_CAN), binB);
        PutItemInContainer(SpawnAt(13, 3, ITEM_EMPTY_CAN), binB);
        char said[128];
        expect(QueueCommandAt(0, 6, 1, 0, false, said, sizeof(said)));
        expect(QueueCommandAt(0, 13, 3, 0, true, said, sizeof(said)));
        expect(RunQueue(40000));
        expect(CansOnMover() == 3);
    }
    it("E on a can on the ground: picked up and put in the backpack") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        int pack = SpawnAt(1, 2, ITEM_BACKPACK);
        expect(MoverWear(0, pack));
        int can = SpawnAt(10, 1, ITEM_EMPTY_CAN);
        char said[128];
        expect(QueueCommandAt(0, 10, 1, 0, false, said, sizeof(said)));
        expect(RunQueue(20000));
        expect(CountIn(pack, ITEM_EMPTY_CAN) == 1);
        expect(movers[0].hands[0] == -1 && movers[0].hands[1] == -1);
    }
}

describe(resume_back_to_seat) {
    it("a meal put aside for the toilet: back to the chair, the meal finished there") {
        Setup(openFloor);
        bladderEnabled = true;
        int chair = SpawnFurniture(9, 2, 0, FURNITURE_CHAIR, MAT_OAK);
        SpawnFurniture(14, 4, 0, FURNITURE_TOILET, MAT_OAK);
        bool suspended = false, usedToilet = false, ate = false;
        int ateX = -1, ateY = -1;
        float before = movers[0].hunger;
        for (int t = 0; t < 60000 && !ate; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            const MoverQueue* q = &moverQueues[0];
            bool eating = QueueBusy(0) && q->steps[q->current].type == ACT_EAT && q->steps[q->current].progress > 0.1f;
            if (eating && !suspended && movers[0].bladder > 0.5f) movers[0].bladder = 0.01f;   // mid-meal
            if (QueueSuspended(0)) suspended = true;
            if (movers[0].freetimeState == FREETIME_USING_TOILET) usedToilet = true;
            if (movers[0].hunger > before + 0.05f) { ate = true; ateX = CellX(); ateY = CellY(); }
            before = movers[0].hunger;
        }
        expect(suspended && usedToilet && ate);
        expect(ateX == furniture[chair].x && ateY == furniture[chair].y);
        bladderEnabled = false;
    }
}

// The plan (plan.h): one read-only list per mover, need / you asked / work / own idea
// The object menu's commands (src/ui/object_menu.c): every verb that fits a cell, the needs'
// uses aimed at THIS bed / toilet / tap
static int FindCmd(const CellCommand* c, int n, int verb) {
    for (int i = 0; i < n; i++) if (c[i].verb == verb) return i;
    return -1;
}
static bool RunUntilFree(int maxTicks) {
    for (int t = 0; t < maxTicks; t++) {
        Tick(); NeedsTick(); ProcessFreetimeNeeds();
        if (movers[0].freetimeState == FREETIME_NONE && !QueueBusy(0)) return true;
    }
    return false;
}

describe(object_menu_commands) {
    it("a cell with two kinds of food: one eat and one pick up per kind, go here last") {
        Setup(openFloor);
        SpawnItem(3 * CELL_SIZE + 4.0f, 2 * CELL_SIZE + 4.0f, 0.0f, ITEM_BREAD);
        CellCommand c[MAX_CELL_COMMANDS];
        int n = QueueCommandsAt(0, 3, 2, 0, false, c, MAX_CELL_COMMANDS);
        int eats = 0;
        for (int i = 0; i < n; i++) if (c[i].verb == CMD_EAT) eats++;
        expect(eats == 2);
        expect(n > 0 && c[n - 1].verb == CMD_GO);
        expect(strcmp(c[0].label, "Eat Berries") == 0 || strcmp(c[0].label, "Eat Bread") == 0);
    }

    it("a bed: Sleep greyed 'not tired' when rested; tired, it sleeps in THAT bed, not the nearer one") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        energyEnabled = true;
        movers[0].energy = 1.0f;
        int near = SpawnFurniture(2, 2, 0, FURNITURE_PLANK_BED, MAT_OAK);
        int far = SpawnFurniture(12, 2, 0, FURNITURE_PLANK_BED, MAT_OAK);
        (void)near;
        CellCommand c[MAX_CELL_COMMANDS];
        int n = QueueCommandsAt(0, 12, 2, 0, false, c, MAX_CELL_COMMANDS);
        int s = FindCmd(c, n, CMD_SLEEP);
        expect(s >= 0 && c[s].why && strcmp(c[s].why, "not tired") == 0);
        char said[128];
        expect(!QueueCommandRun(0, 12, 2, 0, &c[s], false, said, sizeof said));
        expect(strstr(said, "not tired") != NULL);

        movers[0].energy = 0.3f;
        n = QueueCommandsAt(0, 12, 2, 0, false, c, MAX_CELL_COMMANDS);
        s = FindCmd(c, n, CMD_SLEEP);
        expect(s >= 0 && c[s].why == NULL);
        expect(QueueCommandRun(0, 12, 2, 0, &c[s], false, said, sizeof said));
        expect(strstr(said, "sleep in the Plank Bed") != NULL);
        expect(movers[0].freetimeState == FREETIME_SEEKING_REST && movers[0].needTarget == far);
        expect(NeedOrdered(0));
        bool slept = false;
        for (int t = 0; t < 20000 && !slept; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            slept = movers[0].freetimeState == FREETIME_RESTING;
        }
        expect(slept && movers[0].needTarget == far && CellX() == 12);
        MoverPlan p;
        expect(BuildMoverPlan(0, &p) >= 1 && p.steps[0].source == PLAN_ORDER);   // you asked, not its own need
    }

    it("a toilet: used when told, even before the need would send it; 'in use' when someone is on it") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        bladderEnabled = true;
        movers[0].bladder = 0.6f;
        int wc = SpawnFurniture(9, 3, 0, FURNITURE_TOILET, MAT_OAK);
        CellCommand c[MAX_CELL_COMMANDS];
        int n = QueueCommandsAt(0, 9, 3, 0, false, c, MAX_CELL_COMMANDS);
        int s = FindCmd(c, n, CMD_TOILET);
        expect(s >= 0 && c[s].why == NULL);
        furniture[wc].occupant = 5;
        n = QueueCommandsAt(0, 9, 3, 0, false, c, MAX_CELL_COMMANDS);
        s = FindCmd(c, n, CMD_TOILET);
        expect(s >= 0 && c[s].why && strcmp(c[s].why, "in use") == 0);
        furniture[wc].occupant = -1;
        n = QueueCommandsAt(0, 9, 3, 0, false, c, MAX_CELL_COMMANDS);
        s = FindCmd(c, n, CMD_TOILET);
        char said[128];
        expect(QueueCommandRun(0, 9, 3, 0, &c[s], false, said, sizeof said));
        expect(RunUntilFree(20000));
        expect(movers[0].bladder == 1.0f && furniture[wc].occupant == -1);
        expect(!NeedOrdered(0));
    }

    it("a tap: drinks there when thirsty") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        thirstEnabled = true;
        movers[0].thirst = 0.4f;
        SpawnFurniture(10, 1, 0, FURNITURE_TAP, MAT_GRANITE);
        CellCommand c[MAX_CELL_COMMANDS];
        int n = QueueCommandsAt(0, 10, 1, 0, false, c, MAX_CELL_COMMANDS);
        int s = FindCmd(c, n, CMD_DRINK_TAP);
        expect(s >= 0 && c[s].why == NULL);
        char said[128];
        expect(QueueCommandRun(0, 10, 1, 0, &c[s], false, said, sizeof said));
        expect(RunUntilFree(20000));
        expect(movers[0].thirst > 0.4f);
    }

    it("Shift: sit first, then sleep; nothing can be added after the sleep") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        energyEnabled = true;
        movers[0].energy = 0.3f;
        SpawnFurniture(5, 2, 0, FURNITURE_CHAIR, MAT_OAK);
        int bed = SpawnFurniture(12, 3, 0, FURNITURE_PLANK_BED, MAT_OAK);
        char said[128];
        expect(QueueCommandAt(0, 5, 2, 0, false, said, sizeof said));   // E on the chair: sit
        CellCommand c[MAX_CELL_COMMANDS];
        int n = QueueCommandsAt(0, 12, 3, 0, true, c, MAX_CELL_COMMANDS);
        int s = FindCmd(c, n, CMD_SLEEP);
        expect(s >= 0 && QueueCommandRun(0, 12, 3, 0, &c[s], true, said, sizeof said));
        expect(strstr(said, "then sleep") != NULL);
        expect(moverQueues[0].items[moverQueues[0].itemCount - 1].kind == INT_USE_FURNITURE);
        n = QueueCommandsAt(0, 3, 2, 0, true, c, MAX_CELL_COMMANDS);
        expect(!QueueCommandRun(0, 3, 2, 0, &c[0], true, said, sizeof said));
        bool sat = false, slept = false;
        for (int t = 0; t < 40000 && !slept; t++) {
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if (QueueBusy(0) && CellX() == 5) sat = true;
            slept = movers[0].freetimeState == FREETIME_RESTING && movers[0].needTarget == bed;
        }
        expect(sat && slept);
    }

    it("E on a bed it can't use now goes there (as before the menu)") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        energyEnabled = true;
        movers[0].energy = 1.0f;
        SpawnFurniture(12, 2, 0, FURNITURE_PLANK_BED, MAT_OAK);
        char said[128];
        expect(QueueCommandAt(0, 12, 2, 0, false, said, sizeof said));
        expect(strstr(said, "go to 12,2") != NULL);
    }
}

describe(mover_plan) {
    it("nothing to do: one idle step") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        MoverPlan p;
        expect(BuildMoverPlan(0, &p) == 1);
        expect(p.steps[0].source == PLAN_IDLE && p.steps[0].current && !p.steps[0].hasTarget);
    }

    it("an order to eat: the steps are 'you asked', the first walks to the food") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        char said[128];
        expect(QueueCommandAt(0, 3, 2, 0, false, said, sizeof(said)));
        MoverPlan p;
        expect(BuildMoverPlan(0, &p) >= 3);   // walk, pick up, eat
        for (int i = 0; i < p.count; i++) { expect(p.steps[i].source == PLAN_ORDER && !p.steps[i].waiting); }
        expect(p.steps[0].current && p.steps[0].hasTarget && p.steps[0].x == 3 && p.steps[0].y == 2);
        DescLines d;
        DescribeMover(0, DESC_PLAYER, &d);
        bool now = false;
        for (int i = 0; i < d.count; i++)
            if (strncmp(d.lines[i].text, "Now: Walk to", 12) == 0 && strstr(d.lines[i].text, "(you asked)")) now = true;
        expect(now);
    }

    it("a need cuts in front: toilet first, the order waits after it") {
        Setup(openFloor);
        movers[0].hunger = 1.0f;
        bladderEnabled = true;
        SpawnFurniture(6, 4, 0, FURNITURE_TOILET, MAT_OAK);
        char said[128];
        expect(QueueCommandAt(0, 15, 0, 0, false, said, sizeof(said)));
        bool seen = false;
        for (int t = 0; t < 2000 && !seen; t++) {
            if (t == 30) movers[0].bladder = 0.01f;
            Tick(); NeedsTick(); ProcessFreetimeNeeds();
            if (!QueueSuspended(0) || movers[0].freetimeState != FREETIME_SEEKING_TOILET) continue;
            MoverPlan p;
            BuildMoverPlan(0, &p);
            expect(p.count >= 2);
            expect(p.steps[0].source == PLAN_NEED && p.steps[0].need == PLAN_NEED_BLADDER && p.steps[0].current);
            expect(p.steps[0].hasTarget && p.steps[0].x == 6 && p.steps[0].y == 4);
            expect(p.steps[1].source == PLAN_ORDER && p.steps[1].waiting && !p.steps[1].current);
            seen = true;
        }
        expect(seen);
        bladderEnabled = false;
    }
}

int main(int argc, char* argv[]) {
    test_verbose = c89spec_parse_args(argc, argv);
    if (!test_verbose) SetTraceLogLevel(LOG_NONE);
    test(sit_then_eat);
    test(action_queue_basics);
    test(player_commands);
    test(linger);
    test(follow_ups_and_interrupts);
    test(bottle_run);
    test(resume_back_to_seat);
    test(object_menu_commands);
    test(mover_plan);
    return summary();
}
