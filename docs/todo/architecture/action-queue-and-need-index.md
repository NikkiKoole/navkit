# Action queue and need index: player control and needs at scale

> Status: step 1 done; steps 2 and 3 started: the queue, sit-then-eat, player commands (2026-11-25);
> object menu (2026-12-14); **design for a Sims-style interaction queue (2026-12-14), not built yet:
> "The Sims model" below.** Decided with the user after the toolbar talk:
> City 1999 and Dollhouse need a way for the player to tell one person what to do, and the
> design for that (the action queue, `../dollhouse-domestic-life.md` "Future Systems") was never
> built. This doc checks it against the code of today and against thousands of agents.

## Why

- **Player control.** "Steer directly or suggest (Sims style)?" stops being a choice of two
  systems: the player's commands go into the person's queue (click a thing = do that, Shift
  = then also do that), and when the queue is empty the person fills it themselves. How much
  they do on their own is a dial per game: City 1999 low (you're in charge, but a cold person
  still looks for warmth), Dollhouse high (you nudge), Survival: jobs as now, the queue only
  for freetime.
- **The toolbar** follows from it: "act on a thing" = put an action in someone's queue (see
  `../ui/game-structure.md`, toolbars per game).

## What is there today (2026-11-25)

- Freetime is **23 states** in `src/simulation/needs.c` (11 when the queue was designed). Every
  "seeking X" state repeats the same steps (target still there? arrived within reach? timed
  out? mark unreachable); every "doing X" state counts a duration. One decision point: no
  need active -> the needs in a fixed order (starving ... chilly) -> a search.
- Partial interrupt: a critical need unassigns the job and keeps the designation's progress;
  no resume inside freetime.
- A Mover is 368 bytes now (paths live outside the struct; the 12 KB note is old). A queue of 8
  steps adds ~200 bytes: 2 MB for 10,000 movers.

## Measured: what needs cost with many movers

Island, `spawnmovers 2000 add` (~940 active after bad spawn cells), one game day (50400 ticks),
`--profile`:

| section | avg ms/tick | worst tick | ticks over 5 ms |
|---|---|---|---|
| Freetime | **1.6** | **83** | 5751 |
| Move | 0.5 | 76 | 67 |
| Jobs | 0.08 | 26 | 2 |

Everyone starved by the evening (the island can't feed 2000), so this is a harsh test, but it
shows where the cost sits: **not in the state machine, in the searches.** A food search scans
every item in the world (`FindNearestEdibleOnGround`, `FindNearestEdibleInStockpile`), the bed
search every furniture slot, and hungry movers who find nothing search again each time their
cooldown ends: movers x items, all at once when everyone gets hungry together.

### Step 1, first finding (2026-11-25): it was the berry search

Profiled per search (`--profile` now has summed sections per need search: FoodSearch,
Forage, Scrounge, FoodInStockpile, FoodOnGround, DrinkSearch, RestSearch, BladderSearch,
WarmthSearch, StaleReservations, FreetimeDecide, FreetimeStates). The plain item scans hardly
show; nearly all of it was **foraging**: hungry movers with no food flood-search ~48 cells
for a free ripe bush, and when none is free (all taken, none ripe) every search walks its
whole budget, again after every cooldown. Fixes: count free ripe bushes once per tick and
skip the flood at zero; who forages which bush is a claim table built once per tick (was:
every bush check went through every mover). Same island run, built side by side on one
commit (behaviour identical: 26984 arrivals both):

| | before | after |
|---|---|---|
| Freetime avg | 1.80 ms | 0.55 ms |
| Forage | 1.30 ms | 0.02 ms |
| Freetime ticks over 5 ms | 6943 | 1202 |
| whole run | 184 s | 122 s |

Then the ongoing states (timed per state): nearly all of it was **resting**: a starving
sleeper checks every cooldown whether there is food to wake for, and that check called the
berry flood directly (past the new gate). The gate now sits in the berry search itself:
resting 21 s -> 0.2 s over the run. Same run after both fixes:

| | start | now |
|---|---|---|
| Freetime avg | 1.80 ms | **0.11 ms** |
| Freetime ticks over 5 ms | 6943 | **57** |
| arrivals | 26984 | 26984 |

What is left in freetime is deciding (no need active) at ~0.06 ms. The plain item scans
(FindNearestEdibleOnGround / InStockpile, bins) never showed in this run; they are the next
thing to index when a run with many items shows them (a city block with full bins and
shops). So the "need index" of step 1 became two targeted fixes; a general index waits for a
measurement that needs it.

## What that means for the design

1. **The queue itself scales**: per tick a mover looks at its current step (walk on, or count
   down): fixed work per mover. It also replaces most of the 23 copies of the same code.
2. **Choosing is what costs**: "where is the nearest food / bed / heat?" must not scan the world.
   - A **need index**: per chunk (or item spatial grid cell), what is there for each need.
     A search walks the buckets nearest first and stops early.
   - **Spread decisions**: plan only when the queue is empty or interrupted; a cap on plans per
     tick, the rest wait a tick.
   - **Remember "nothing here"**: a chunk with no food isn't searched again until something
     changes in it.
3. **Pathfinding stays the biggest cost per step**: one path per walk step, never extra repaths
   because of the queue; check "close enough" before planning another walk.
4. **Movers out of view** (`chunked-world-plan.md` step 7, "the hardest problem"): a queue of
   steps with known durations can be fast-forwarded coarsely ("arrives in 40 s, eats for 30 s"),
   much easier than 23 hand-written states.
5. **Player commands are cheap**: one step into one mover's queue.

## The Sims model: a queue of interactions (design, 2026-12-14)

> Proposed by the user 2026-12-14, after the object menu: "in the Sims the current activity is
> just the head of the queue; the player adds or removes things; little in-between steps (walk
> to your bed before sleeping) are put in where needed." Not built. Check this before code.

### What is wrong with today's queue

The queue holds **small steps**: a meal is four entries (`Walk to Bread > Pick up > Eat >
Wait`), so 8 slots are about two orders, "remove the meal" means removing four entries and
knowing they belong together, and sleep didn't fit: the object menu hands sleep / toilet / tap
over to the need's own states (`NeedStartUseAt`), so nothing can be queued after a Sleep and
the plan's "you asked" colour is lost after a load. Needs themselves (23 freetime states) are
outside the queue altogether.

### The model

1. **The queue is a list of interactions**: "Eat Bread", "Sleep in Double Bed", "Use Toilet",
   "Sit on Sofa", "Go to 12,4", "Search the bin". That is what the plan panel shows and what the
   player adds to (click, Shift = after), removes (cancel) and later reorders.
2. **The head is what the person is doing now.** Only the head is expanded into steps, and only
   when it starts (walk there, pick up, lie down, sleep until rested, get up). Targets are checked
   then, not when it was queued: a bed taken in the meantime is noticed at the start, and the
   interaction picks another or fails with a reason ("Kira: the bed is taken").
3. **Each interaction has its own end**: sleep until rested (and lying in until light), eat until
   the unit is eaten (then linger, then the wrapper to a bin, all inside Eat), sit for half a
   game hour, go until there.
4. **Who put it there** is on each interaction: you (order), own need, own idea (home life,
   games later), work later. The plan's colours come from it, saved with the queue: no side
   table, nothing lost after a load.
5. **Needs use the same queue.** When the queue is empty the person picks something and puts it
   in, as the need search does today ("tired: go to bed" pushes Sleep with source need). A
   critical need goes **in front** of the player's orders (setting `queueYieldsToNeeds`, the
   autonomy dial); the interaction it pushed aside is not lost: it waits behind it and is
   expanded again when it is the head once more (replaces `QueueSuspend` / `QueueResume`).
6. **Cancel ends gracefully**: removing the head runs its interaction's end steps (get up from
   the bed, put the food down), which release its seat, furniture and reserved items. Removing
   any other entry just drops it.

### Data (sketch)

```c
typedef struct {            // one entry the player sees
    uint8_t kind;           // InteractionKind: EAT, SIT, SLEEP, TOILET, DRINK_TAP, GO, PICK_UP,
                            // SEARCH_BIN, CASH_IN, TIDY, RIDE_WIDE, ... (append only: saved)
    uint8_t source;         // order / need / own idea / work (PlanSource)
    uint8_t targetKind;     // cell / item / furniture (as today's ActionTargetKind)
    int target; int16_t x, y, z;
} Interaction;

typedef struct {
    Interaction items[MAX_INTERACTIONS];   // the queue; items[0] = the head (8, as the Sims)
    uint8_t count;
    MoverAction steps[MAX_MOVER_ACTIONS];  // the head, expanded (today's steps, unchanged)
    uint8_t stepCount, current;
    int heldItem, seat;                    // what the head holds (released on its end / cancel)
} MoverQueue;
```

One table row per kind (`InteractionDef`: name, label, `expand(mover, it, steps)`, `end(mover)`
for a graceful cancel, `whyNot(mover, it)` for the menu's greyed rows), as the rest of the
project is tables. Today's step code (walk, pick up, sit, eat, wait, search bin, cash in, tidy,
ride) stays as the inside of an interaction; new steps where a need has no step yet
(`ACT_SLEEP`: rest until rested / lying in, starvation wake, sleep moodlets, all moved out of
needs.c into shared functions, not copied). The object menu's commands become "push this
interaction" (`QueueCommandsAt` keeps its shape; `NeedStartUseAt` goes away).

### What to be careful with (and how to check)

- **Speed.** The queue is fixed work per mover per tick; the cost is in choosing (searches) and
  paths. Rule: one path per walk step, never an extra repath because of the queue; expanding the
  head plans one walk. Measure before and after each step on the same commit and seed:
  `--profile` (freetime, pathfinding sections) on a big run (`--scenario world --set scenarioSize
  512`, a town year), as this doc's measurements were made.
- **Behaviour.** `--day-budget` (hours sleeping / eating / toilet / walking per day) on
  `dayrhythm`, dollhouse, island and a town run, before and after: a move that changes how people
  live shows there even when nothing got slower. Plus `make test`, `make scenarios-check`.
- **"Is sleeping" is read in 8 files** besides needs.c (`FREETIME_RESTING`: rendering faces,
  social, describe, plan, day_budget, furniture, mover, scenarios). First add helpers
  (`MoverIsSleeping`, `MoverOnToilet`, `MoverSeekingRest`) and switch those files to them with no
  change in behaviour; then the move only changes the helpers.
- **The needs' small rules** must survive: lying in until light, waking to eat when starving,
  sleep moodlets, seek timeouts and search cooldowns, toilet floor dirt and flushing, town beds
  (`TownMayUseFurniture`), places (`MayUse`). Each has a test or gets one before it moves.
- **What interrupts what**: one rule (critical need in front, the rest waits behind), tested for
  the stuck cases: a queue that never resumes, a need that pushes itself in front again and again.
- **Releasing what was held**: beds use `ReserveFurniture`, toilets and taps set `occupant`
  directly. One way for all (the furniture API), and a furniture check in the state audit (F7)
  before the move: a bed left "taken" forever must show there.
- **Saves**: the queue's layout changes (save version bump, `MoverQueue` migration); a save made
  mid-sleep must load into a sleeping person.
- **Scope**: free time only (needs, the object menu, home life, City 1999). Jobs stay their own
  system for now; "work as an interaction" is a later, bigger question.

### Baseline (step 0, measured 2026-12-14)

Commit f741c4f5 plus two measuring fixes made for it: the console held 64 commands, so the last
table rows (`spawnmovers`, `find`) silently weren't commands and `--exec "spawnmovers ..."` did
nothing headless (now 128, a static assert in commands.c); the day budget counted every second
in an action queue as eating and counted no meal eaten through the queue (now: the queue's eat
and linger steps are eat, walking to a meal still in the queue is walking to food, the rest is a
new column `free`; a queue reaching its eat step is a meal). Every run: `--headless --seed 7`.
The same seed gives the same numbers (dollhouse and the island stress run, each twice: identical).

**Behaviour** (`--day-budget`, game hours per person per day, averaged over full days):

| run | sleep | work | >work | >needs | eat | drink | toilet | idle | free | meals | drinks | toilet uses |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| dollhouse, 3 days (`--game dollhouse --ticks 151200`) | 6.2 | 0.0 | 0.2 | 3.5 | 0.4 | 1.3 | 0.4 | 12.0 | 0.0 | 0.8 | 4.2 | 4.4 |
| dayrhythm, 1 day (`--scenario dayrhythm --ticks 50400`) | 8.0 | 10.9 | 1.7 | 1.4 | 2.0 | 0.0 | 0.0 | 0.0 | 0.0 | 4.0 | 0.0 | 0.0 |
| town, 14 days (`--game town --set townStarter 6 --ticks 302400`) | 7.4 | 4.6 | 3.5 | 3.9 | 0.7 | 1.3 | 0.5 | 2.2 | 0.0 | 1.4 | 4.2 | 4.5 |
| town, 14 days, again at 3dedf233 (2026-12-17: social need on, going out, more farmhands) | 7.4 | 4.4 | 3.2 | 4.0 | 0.7 | 1.3 | 0.5 | 2.6 | 0.0 | 1.4 | 4.2 | 4.5 |
| island, 3 settlers, 3 days (`--game island --ticks 151200`) | 9.6 | 0.0 | 0.1 | 4.8 | 0.8 | 1.5 | 0.3 | 6.7 | 0.0 | 1.5 | 3.9 | 1.7 |

Town at 3dedf233: 2891 arrivals, 0.19 ms/tick, walking to food 0.7 drink 0.7 toilet 0.7 bed 1.9;
**use this row as Town's "before"**. Dollhouse and dayrhythm at 3dedf233: identical to the first
runs. Going out for company (`social.c`, 2026-12-16) is a new queue user (walk to a seat, sit,
`ACT_SOCIALISE`): step 1 has to carry it over too.
Walking to needs by target (h/day): dollhouse food 0.3 drink 1.2 toilet 1.2 bed 0.8; town food
0.7 drink 0.6 toilet 0.7 bed 1.9; island food 1.2 drink 3.6. Arrivals: dollhouse 721, dayrhythm
301, town 2828, island 219. Unattended, the island's 3 settlers starve on day 4 (nobody plays
them): the island row is days 1-3 only. Dollhouse: idle 12 h a day, free 0.0 (home life doesn't
run in this setup), 0.8 meals a day.

**Speed** (`--profile`, ms per tick, average / worst):

| run | whole tick | Freetime | FreetimeDecide | FreetimeStates | Forage | Move | Repath |
|---|---|---|---|---|---|---|---|
| dollhouse, 3 days | 0.08 | - | - | - | - | - | - |
| town, 14 days | 0.17 | - | - | - | - | 0.003 | 0.003 |
| world 512, 100 movers, 1200 ticks (`--scenario world --set scenarioSize 512`) | 5.46 | 0.044 / 0.24 | 0.015 | - | - | 0.161 / 16.2 | 0.304 / 11.2 |
| island + 2000 (`--exec "spawnmovers 2000 add" --ticks 50400`) | 13.1 | **10.5 / 298** | 6.7 | 3.7 / 99 | **6.6 / 298** | 0.64 / 41 | 0.087 |

(-: under the profiler's floor.) The island stress run is the doc's harsh test: ~1120 of the 2003
are removed at spawn (stuck in rock), ~845 starve during the day, 34 are left; 14104 arrivals,
identical on both runs (the second run's one 12-minute tick was the machine pausing, not the
game: its other numbers match the first).

**Found on the way: freetime had got slow again (fixed the same day).** In 2025-11 this run went
from 1.80 to 0.11 ms of freetime per tick (the berry search fixes above); on 2026-12-14 it was
**10.5 ms**, nearly all the berry search (Forage 6.6 ms) and the ongoing states (3.7 ms, the
starving sleeper's "food to wake for?" check calls the same search). Cause: the wider second bush
search (`forageFarCells` 160, added 2026-11-26 for the island settlers) runs whenever the near one
finds nothing, and the gate only asked "is there a free ripe bush anywhere". Counted over the day:
66,289 searches; the near one found a bush 3 times, the far one 98; of the 66,141 far searches that
failed, **every one had free bushes in range that the mover could not walk to** (across water, on a
cut-off patch); ~1 ms a near search, ~6.5 ms a far one. Fix (`FreeBushWithin`, needs.c): each
flood only when a free ripe bush lies within its range in a straight line and in the mover's
connected area (`IsReachable`, O(1); its "no" is always right), so only floods that could not
find anything are skipped. Same run, same commit otherwise:

| island + 2000, one day | before | after |
|---|---|---|
| Freetime avg ms / ticks over 5 ms | 10.5 / 20953 | **0.24 / 97** |
| Forage | 6.6 | 0.03 |
| FreetimeStates | 3.7 | 0.04 |
| whole tick | 13.1 ms | 2.8 ms |
| run | 660 s | 140 s |
| arrivals | 14104 | 14104 (identical) |

The island's 3-settler day budget is identical to the decimal before and after; tests and the 109
scenarios pass. The island + 2000 row in the speed table above is the "before".

### Order

0. ~~**Measure** the baseline~~: done 2026-12-14, "Baseline" above.
1. ~~**Interactions over the steps**, no new behaviour~~: done 2026-12-17 (save v147; merged 2026-12-29). Today's
   users (player commands, sit-then-eat, home life `adverts.c`, going out for company `social.c`,
   wide-cart rides; town and the bottle run go through the player commands) push interactions
   (`QueueAdd`, `Interaction` in `action_queue.h`, 8 at most); only the head is expanded into
   steps (`QExpandHead`: the same steps each caller pushed before), the next one when its steps
   run out. A Shift-appended order is now a waiting interaction, not more steps. Raw steps
   (`QueuePush` + `QueueStart`, tests, a v112-v141 save) become one `INT_STEPS` head. Waiting
   interactions keep their item reserved (released by `QueueEnd`, reserved again after a load:
   `QueueReserveAfterLoad`); the plan and the queue's describe line show them. Lingering stays
   inside sit-then-eat; trash did not move (not needed for step 2). Check: base build (afd0874a)
   and new build side by side, seed 7, all output but timing identical: dollhouse 3 days,
   dayrhythm, Town 14 days, island, bottlerun, townsocial. `make test`, scenarios-check 111 green.
2. **The plan panel shows interactions**; removing one (an x on its row) cancels it gracefully.
3. **Sleep as the pilot**: the helpers first, then `ACT_SLEEP`, then the rest search pushes a
   Sleep interaction (source need). Measure again.
4. **Toilet, tap**, then the other freetime states one at a time, measuring each.
5. Later: advertisements and the autonomy dial per game (step 4 below), cook at THIS stove.

### Decided (the user, 2026-12-14)

- **Queue length: 8 interactions**, as the Sims.
- **The person's own picks show in the queue** (in their own colour) and **the player may remove
  them**; if the need is still there the person may pick it again later.
- **A critical need in front of your orders is a per-game dial**: a game rule set by each game's
  `start()` (default on, as `queueYieldsToNeeds` today: Dollhouse on; City 1999 and direct-control
  games may set it lower).

## Steps

1. **Need index**, today's freetime searches use it. Measure before / after with the run above
   (same commit, same seed). Started 2026-11-25.
2. **Action queue + freetime on it** (executor + migration; jobs untouched). First new behaviour:
   sit-then-eat `[pick up food, walk to a chair (optional), sit (optional), eat]`. Interrupt and
   resume inside freetime come with it. Save: the queue is saved (Mover migration).
   **Built 2026-11-25 (first part):** `src/entities/action_queue.c/.h`: per mover a queue of up
   to 8 steps (walk to an item / furniture / cell, pick up one unit, sit, eat, wait), optional
   steps skipped, a failing required step ends it; freetime runs it in `FREETIME_QUEUE` (not
   idle: no jobs, no talk); saved (v112, after the mover paths). Sit-then-eat: at its food, a
   mover with a free hand and a free seat (CAP_SEATING) within 10 cells takes one unit there
   (`[pick up, walk to seat (opt), sit (opt), eat]`), setting `sitToEat`. In the dollhouse
   every meal of a day was eaten at the chair. Lingering (navkit-6f's idea, for table talk):
   after the meal an optional `ACT_LINGER` keeps the diner seated while someone at the same
   table (CAP_FLAT_SURFACE next to the seat) still eats, at most half a game hour. Fixed with
   it: eating ends with "get rid of the trash", which reset the freetime state, so steps after
   a meal were dropped; now the queue keeps going and the trash goes to a bin when the queue
   is done. Tests: `tests/test_action_queue.c`. Not yet:
   the other 23 freetime states moved onto it (one at a time), interrupt-resume.
3. **Player commands into the queue**: act on a hovered or selected thing (hover + key or the
   inspector; no right mouse button needed), Shift appends; the queue shown in the character
   panel.
   **Built 2026-11-25 (first part):** select a mover, point at a cell, press **E**: food = walk
   there, pick one up, eat (hungry or not); another item = walk there, pick it up; a seat =
   walk there, sit half a game hour; ground = walk there. **Shift+E** appends to a running player
   queue (one seat per queue, 8 steps). A command drops the job or need it was busy with
   (reservations released). The description shows the queue: "Queue: [Walk to Chair] > Sit >
   Wait". `QueueCommandAt` in action_queue.c; tests in `tests/test_action_queue.c`. Not yet:
   needs interrupting a player queue (a starving mover follows orders to the end), commands
   in the inspector / palette, the queue drawn in the world, cancel / reorder steps, more step
   kinds (drop, put into a container, use a bed, search a bin: City 1999).
   **Insert, follow-ups and interrupts (2026-11-25, the Sims way):** `QueueInsert(mover, pos,
   steps)`. Follow-up: after eating, the wrapper / can goes away as steps of the queue right
   after the meal (after lingering, before what was queued next): walk to a bin + throw it in
   (`ACT_PUT_TRASH_IN`), or drop it (`ACT_DROP_TRASH`). Interrupt and resume: a critical need
   (starving unless the queue is about to eat, dehydrating, desperate, exhausted, freezing)
   puts a running queue aside (`QueueSuspend`), freetime handles the need as usual, then the
   queue carries on at the step it was on (`QueueResume`); setting `queueYieldsToNeeds` (the
   start of the autonomy dial; per game later). Not yet: the player removing / reordering
   queued steps.
   **City 1999 steps (2026-11-25):** `ACT_SEARCH_BIN` (rummage 0.2 game hours, then stow the
   empty cans until nothing more fits: pockets, backpack, a held bag, a hand) and `ACT_STOW`
   (from the hand into the bag). E on a bin = walk there + search it; E on a loose item = walk,
   pick up, put away. A meal resumed after an interrupt walks back to its seat first. Scenario
   `bottlerun`: five bins with cans on a street, a person with a backpack; the setup queues
   four bins as E / Shift+E would (6 cans), the fifth is left for the player.
4. **Advertisements + autonomy per game**: objects say which need they serve; the dial per game.
5. Later: coarse fast-forward for movers out of view.

Coordinate with the noticing work (`notice.c`: movers notice each other, talk groups, doorway
yielding): it is behaviour too and belongs in the same queue eventually (step 2).

Related: `../dollhouse-domestic-life.md` (the original design: queue, planner, advertisements),
`../../vision/city-1999.md` (milestone 1 step 2), `../ui-redesign.md` (queue in the character
panel, Shift+click), `chunked-world-plan.md` (movers out of view).
