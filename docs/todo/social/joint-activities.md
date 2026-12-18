# Joint activities: a few movers doing something together

Status: **partial** (2026-11-25): step 1 done (the games are activities, `src/entities/activity.c`); step 2a done (the social need, off by default); 2b + 2c done (games start by themselves, describe lines); next: step 3 (effects)

Several movers doing one thing together, each with a part, sometimes in a set order: a chat, a
gathering round the fire, a walk together, tag, hide and seek, follow the leader, the pack hunt;
later a meal together, cooking together, carrying a sofa. Today that is built three times over
in three shapes. Starting games in real play (instead of from scenarios) would make a fourth.
This doc pulls out the shared part first, using the two real cases.

Related: `noticing.md` (what's built), `../architecture/action-queue-and-need-index.md`
(the queue, advertisements step 4), `../dollhouse-domestic-life.md` (advertisements, planner),
`../../vision/city-1999.md` "Free time with meaning".

## What exists

| | talk.c (chat, gathering, walk) | chase.c (tag, hide and seek, follow, pack) | action_queue.c |
|---|---|---|---|
| Group record | `Talk` (512 of them): members, slots, kind, timers | file globals per game: `tagIt`, `hsSeeker`, `flOrder[]`, `packHunters[]`: **one of each in the world** | one queue per mover |
| Roles | speaker / onlooker / focus / leader + follower | it, seeker / hider, leader / place in line, driver / cutter / flanker / runner | none |
| Busy state | none: in a talk the mover stays `FREETIME_NONE`, talk.c holds it (`moverTalkIdx`) | `FREETIME_PLAY` | `FREETIME_QUEUE` |
| Who may join | `CanTalk` (free, no cooldown, not playing, ...) | `PlayerFree` | (commands, needs) |
| Starting | **yes**: `TryStartTalk`, a roll per check scored by affinity (relations), joining a running one | **no**: only scenarios / console | needs, player commands |
| Leaving | `CanStayInTalk` each tick | `PlaySweep`: state no longer `FREETIME_PLAY` | `QueueEnd`, suspend for a need |
| Running it | slots + turns, `TalkMoverTick` | per-tick goals, `ChaseMoverTick`, `HideControls` | steps in order |
| After | cooldown | none | none |
| Saved | no (transient) | no | yes (v112) |

The same five questions are answered in each: who may join, who does what, who leaves and why,
when it ends, what it leaves behind. Two of them also have their own "free?" test, and talk.c
asks chase.c (`ChaseIsPlaying`) and the queue (`QueueSuspended`) by name; every new kind would
add a name to every other kind's test.

## The shape

### A row per kind

```c
typedef struct {
    const char* name;            // "tag"
    const char* label;           // "Playing tag" (describe)
    uint8_t minMembers, maxMembers;
    uint8_t roleCount;           // roles[] below: "it", "runner"
    const char* roles[4];
    ActivityRun run;             // ACT_RUN_STEERED or ACT_RUN_STEPS
    uint8_t busy;                // what it counts as: ACT_BUSY_FREE (a chat: a job or need may
                                 // still pick it) or ACT_BUSY_PLAY (no jobs, no chat, needs end it)
    float minLiking;             // won't do it with someone it likes less than this
    // hooks (NULL = none)
    bool  (*canStart)(int proposer, int* invite, int* n);   // picks who to ask, where
    void  (*start)(int a);       // set up: roles, spots, the first goals
    void  (*tick)(int a, float dt);          // the game logic (per activity)
    bool  (*moverTick)(int a, int k, float dt);   // the movement loop hands it over (true = handled)
    void  (*memberLeft)(int a, int k);       // a new "it" / seeker / leader, or nothing
    void  (*end)(int a);         // effects: mood, liking
    float (*appeal)(int mover, int a);       // for joining a running one and for starting (see below)
} ActivityDef;
```

One table, `activityDefs[]` in a new `src/entities/activity.c`, the way games, settings,
commands and scenarios are tables.

### An instance

```c
typedef struct {
    bool active;
    uint8_t def;                 // activityDefs[] index
    int members[ACT_MAX_MEMBERS]; uint8_t role[ACT_MAX_MEMBERS]; int count;
    float age, timeLeft;
    int x, y, z;                 // where it is (a home, a centre, a place: the fire)
    union { TagState tag; HideState hide; FollowState follow; PackState pack; TalkState talk; } s;
} Activity;
```

The per-kind state moves from chase.c's globals into the union, so **two games of tag can run at
once** in different rooms (today they can't). `moverActivity[i]` (index + 1, 0 = none)
replaces `playing[]` and `moverTalkIdx[]`.

### One lifecycle

1. **Propose**: a free mover's check (staggered, like `TryStartTalk`) asks the defs whose
   `canStart` finds partners nearby, scores them, rolls. Or a scenario / console / player starts
   one directly (as now).
2. **Accept**: each invited mover accepts by its own `appeal` (liking for the others, mood,
   whether a need is close to its threshold) or declines; too few accept: nothing starts (a
   describe line "Mara didn't feel like it" later).
3. **Run**: `tick` per activity; the movement loop hands members over through `moverTick`
   (one hook in the mover loop instead of `TalkMoverTick` + `ChaseMoverTick`).
4. **Leave**: one sweep for every kind: a member whose state was taken over (a need, a job,
   drafting, a command) is dropped; `memberLeft` lets the game carry on.
5. **End**: below `minMembers` or out of time; `end` gives the effects, a cooldown per member.

### One "free?" test

`MoverFree(i)`: active, no job, `FREETIME_NONE`, not drafted, not travelling, not on a ladder,
no suspended queue, not in an activity. `CanTalk`, `PlayerFree` and the idle checks call it;
no module names another.

### Two ways to run

- **Steered** (`ACT_RUN_STEERED`): tag, the pack hunt, walks, follow the leader. Goals every
  tick from the game logic; the queue doesn't fit (a step "run from it" never finishes).
- **Steps** (`ACT_RUN_STEPS`): a meal together (each walks to a chair, sits, waits until
  everyone sits, eats, lingers until the others are done), cooking together, carrying something
  big. Each member gets action-queue steps; the activity adds the joins: a step
  `ACT_WAIT_FOR_GROUP` that finishes when every member got to the same step. The lingering that
  table talk does now by peeking at the others' queues becomes that step.

Talks are steered too (a slot to stand in, turns), but simple enough that they could later be
steps ("go to slot, face the middle, talk until the timer").

## Starting: what makes a mover want to

There is no "fun" or "company" need today. Options, smallest first:

1. **No new need**: the chance per check rises with liking for the ones nearby, good mood,
   time since its last activity, and falls with any need near its threshold (the way
   `talkChance x affinity` works now). Enough to see games start in the dollhouse.
2. **A soft "company" value** per mover, slowly going down when alone and up in activities;
   it scores activities like hunger scores food. This is the advertisement idea
   (`action-queue-and-need-index.md` step 4) applied to people: an activity advertises
   company / fun, a fire advertises warmth and company.
3. Traits: a loner scores company low, a playful one games high (`mood.c` traits).

Start with 1; 2 belongs with the advertisements work and City 1999's free-time scoring.

## Effects

At the end, per member: a moodlet ("Played tag", "Had a nice chat"), and liking up a little
between those who took part (relations.c). Being caught a lot could sting a little (later).
Today a talk leaves only a cooldown and a game leaves nothing.

## Not saved

As now: a load ends every activity and sets its members free (`FREETIME_PLAY` already does
this). Saving them later needs the per-kind state saved; not worth it yet.

## Moving over: steps, each with numbers unchanged

1. `activity.c` with the table, instances, the lifecycle, `MoverFree`, one movement hook,
   one busy state. Games move over: the four games' globals into instances, `ChaseJoin` /
   `PlaySweep` into the shared ones. Check: the game scenarios (`tag`, `hideseek`,
   `follow-leader`, `pack-hunt`, `hunt-cover`, `cover`, `play-hungry`) give the same numbers,
   `test_notice` passes. The chase / flee building blocks stay in chase.c (animals later).
   **Done 2026-11-25.** `activity.c/.h`: a pool of 64 activities (kind, member count, age, the
   kind's own state), which one each mover is in, `ActivityAdd` / `ActivityLeave`, one sweep,
   one tick, one movement hook; `ActivityDef` rows of hooks (tick, moverTick, speedScale,
   memberLeft, tooSmall, end). The four games' globals became `TagState`, `HideState`,
   `FollowState`, `PackState` in chase.c: **several games can run at once**. The old calls stay:
   `ChaseJoin` waits to play, `ChaseSetIt` / `HideSeekStart` start a game with the ones waiting.
   All seven game scenarios give identical output (same seed, every line but timings);
   `test_notice` 264 unchanged + 13 new (two games of tag at once, waiting, moving players into
   another game). Not yet: talk.c's own "free?" test (`CanTalk` names `ChaseIsPlaying`) moves to
   one shared test in step 4; members are counted, not listed (iterate movers by index: keeps
   the random order and the numbers).
2. Starting games, driven by a **social need** (user, 2026-11-25: "our movers have needs right?
   sounds like social"; option 2 above instead of a bare chance):
   - **2a, done 2026-11-25** (`src/entities/social.c`, save v120): `moverSocial[i]` 0..1. Awake
     and alone: down (`socialDrainGH` 24 h full to empty); in company (talk, gathering, walk,
     table talk, game): up (`socialGainGH` 1 h), x0.5 stranger .. x1 friend .. x1.5 close,
     nothing with someone disliked; asleep: neither. Only with `talkEnabled` and someone else
     alive (a lone survivor isn't punished for what it can't change). Moodlets Lonely (-1, below
     30%), Very lonely (-2, below 10%), Good company (+1, above 80% in company). Describe line
     "Social: 72% (Content)" + "In company (with Mara)". Setting `socialNeed` **off by default**:
     measured over 3 days, town (12 citizens) ended at 0% for everyone (mood 52.8% -> 44.5%):
     they have 1-4 idle hours a day but spend them apart, nobody goes looking for company.
     Dollhouse (2): 93%, Good company, mood 64% vs 60%. Survival (1 settler): unchanged.
   - **2b, done 2026-11-25** (games start by themselves; activity.c `ActPropose`): a free, idle
     mover (no cooldown, no pressing need, not in a talk) checks ~4x/s; with free movers near by
     (6 cells) that it likes, it proposes with chance `gameChance` x liking/50 (x 1.5 - social,
     with the social need on); each asked says yes by its liking/30 (x 1.5 - social). Two
     players: tag; 3+: tag, hide and seek or follow the leader (each kind's `minPlayers`,
     `maxPlayers`, `begin`: the proposer is it / seeks / leads). Ends after 40-90 s
     (`Activity.timeLeft`; scenario games 0 = no end), then `gameCooldown` 120 s. Game rule
     `autoGames`: on in survival, island, dollhouse, town; scenarios off unless they ask. Event
     log: "Mover 3 proposes tag: 2 players, 44 s" / "Game over: ...". Scenario `playtime`
     (6 friends, 4 game days): 13 games (11 tag, 1 hide and seek, 1 follow the leader), 40 s
     each, playing 13% of the time, meals 91 vs 89 with games off, lowest hunger 0.20 vs 0.19;
     dollhouse (2): 3 games in 2 days. The seven older game scenarios: identical output.
     **Joining (2026-11-25):** a free mover that sees a game the movers started (8 cells),
     with players it likes and nobody minding it, may join (`gameJoinChance` x liking; the
     kind's `join` hook: tag a runner, hide and seek off to hide while the seeker counts or
     "found" till the next round, follow the leader at the back), up to `maxPlayers`, not
     in its last 15 s. Hide and seek and follow the leader take two now (they grow by
     joining). `playtime`, 4 days: 9 games (4 tag, 3 hide and seek, 2 follow the leader; was
     11 of 13 tag), 9 joins, 3.1 players per game (was 2.2), meals 91 vs 89 off.
     **Going out for company: built 2026-12-15** (user picked it for the Town: "the diner as a
     place to go"), the social need still off everywhere (see "Going out" below).
   - **2c, done 2026-11-25**: describe lines for every role (`ChaseDescribe`): "Playing tag: it,
     counting to three / it, after Mara / running from Ben", "Hide and seek: counting, eyes shut
     / seeking / running off to hide / hiding / found", "Follow the leader: leading / behind
     Mara", "Pack hunt: driving it / cutting it off / flanking / searching", "Hunted: lying
     low"; debug: players and time.
   - Check: a scenario where friends start games by themselves; how often, how long, social and
     mood on/off, nobody misses a meal.
3. Effects: moodlet + liking at the end.
4. Talks, gatherings and walks move over (talk.c keeps the drawing-side getters).
   Check: `talk`, `gathering`, `walks`, `garden-party`, `mingle`, ... unchanged.
5. The first steps-run one: a meal together (`ACT_WAIT_FOR_GROUP`), replacing table talk's
   peeking.

## Going out (built 2026-12-15) and company at work and home (on in the Town)

What it does (`social.c` `SocialGoOutTick`, setting `goOut`, `goOutBelow` 0.4):
- A lonely (social under `goOutBelow`), free, still mover picks the seat most worth going to:
  people it likes seated at tables near by (5 cells) or on their way there, plus a meeting
  place bonus (`TownMeetingPlace`: a town diner 2, a neighbour's home off limits), over distance.
  It walks there, sits, and stays (`ACT_SOCIALISE`, action_queue.c) 0.75-1.5 h while someone
  seated at a table near by keeps it company; alone it gives up after 1 h. Newcomers without a
  town home don't go (the town walks them home with a player command).
- It asks someone along: a free mover within 20 cells (idle wandering counts) that doesn't
  dislike it and hasn't had plenty of company says yes by loneliness and liking, and picks a seat
  by the same rule (the one just leaving counts as company there).
- An outing gives way to any need a free mover would see to (a drink, the toilet, a meal) and is
  taken up again after, back to the seat (`QueueSoft`): ending it at the first drink, those
  asked along got up before the one who asked arrived.
- Company at tables is wider now: seated at tables within 5 cells of each other, not only the
  same table (`SocialSeatedNear`). Table talk (turns, liking) is still per table.
- The diner's tables are shared (town.c): a table in each 3-wide block beside the aisle, chairs
  round it (3 + 2 at the usual 9x7 diner; the tap takes a chair's place). Each table had one
  chair before: nobody ever ate or sat with anyone there.
- Debug: `town list` prints "social: average, lonely, outings (asked along), found company, hours
  in company a day (out)"; describe "Out for company"; scenario `townsocial` (in scenarios-check).

Measured, starter town + pasture, butcher, diner, dairy, social need on (24 h alone to empty):
| | in company h/day each | outings found company | average social |
|---|---|---|---|
| no going out | 0.05 | - | 0% |
| going out, one chair a table | - | - | 0% (102 outings, all alone at one seat) |
| shared tables | 0.12 | 13 of 109 | 5% |
| + tables near by count, wait 1 h | 0.17 | 31 of 108 | 0% |
| + asking along, outings resume after needs | 0.33 | 51 of 91 | 2% |
| same, drain 72 h | 0.13 | 21 of 41 | 25% (going out off: 7%) |

Mood (12 days): social need off ~49%, on ~39-43%. Harvests unchanged (139-140 in 12 days).

Outings alone weren't enough: at 24 h to empty and 1 h with a friend to full (2 h with a
stranger) a townsperson needs ~1.3 h a day in company; outings gave 0.33. Options put to the
user: slower loneliness, more kinds of company, a shared rhythm. The user: go on (with my
recommendation, more kinds of company first).

**Light company (2026-12-15, setting `socialLight`, `SocialLightCompany`)**: working within 4
cells of someone else working, or housemates both at home and awake (a town home lot, or a
household's home place), counts half (`SOCIAL_LIGHT`). Describe: "Working alongside Mara", "At
home with Ben". With it the default drain (24 h) holds, and the **Town turns the social need on**
(`StartTown`, `TownLoad`):

| 6 days | light company h/day | average social | lonely | mood |
|---|---|---|---|---|
| drain 24 h | 2.70 | 59% | 4 of 14 | 48% |
| drain 48 h | 2.66 | 74% | 1 of 14 | 47% |

12 days, the Town as it starts now: average social 59%, 10 of 14 content; mood 46% (need off:
~49%); 149 harvests (144 off), burgers 16 (17), idle 2.0 h a day (3.2) and 0.9 h out. **The
lonely four are the ones working alone**: the herder, the butcher, the diner's cook and the
dairy's worker (one-person workplaces); the outings are theirs.

**At your workplace with others (2026-12-15)**: light company also counts being in your town
workplace (the lot you work at) with anyone else in it, both ways: the cook and the diner's
customers, the dairy's worker and whoever comes for cheese. Describe: "At work with Mara", "At the
Diner with Ben, who works there". 12 days, the same town:

| 12 days | light company h/day | average social | lonely | mood | harvests |
|---|---|---|---|---|---|
| before | 2.57 | 58% | 4 of 14 | 44.6% | 149 |
| workplace company | 4.10 | 83% | 1 of 14 | 51.2% | 148 |

The one still lonely is the herder (26%): alone in the pasture with the cows.

**The herd as company (2026-12-16)**: at work (a town workplace, or any job) with a tame animal
within 4 cells counts as light company at a stranger's rate (half of light company:
`SocialHerdCompany`, describe "At work with the herd"). 28 days: the herder 54% and 91% content
in two runs (26% before). Still lonely over 28 days: the one-person shops (butcher, cook, dairy)
in the quiet hours.

**Slower loneliness, drop-ins (2026-12-16)**. User: "if someone is working a day alone he should
not get deeply lonely; if that is his life, then yes". `socialDrainGH` 24 -> 72: a day working
alone takes about a fifth, lonely after about three days alone. And drop-ins (setting `dropIn`,
0.5 a free game hour): someone not lonely now and then goes to a meeting place (the diner) or a
table where people sit. 28 days, 18 people (two more homes than the usual test town):

| 28 days, 18 people | average social | lonely | harvests | mood |
|---|---|---|---|---|
| drain 24 (before) | 68-92% | 1-5 | 270-377 | 43-44% |
| drain 72, no drop-ins | 100% | 0 | 369 | 45.8% |
| drain 72, drop-ins | 95% | 0 | 386 | 48.1% |

Tried and dropped: a second worker in the one-person shops (butcher, diner, dairy) for company:
harvests 357 -> 267 (the spare people stopped helping the farm), burgers 101 -> 110, and slow
loneliness already kept the shopkeepers content.

Still open: the diner isn't busy. Drop-ins come one at a time (39 in 28 days, 7 of 44 outings
met someone): people seldom stand free and still. Real company (talks, tables, games) is
0.14 h a day each; nearly all company is light. Next: eating out (a meal at the diner, with
whoever is there) would put people at its tables when others come by.

**Eating out (2026-12-16, built, waiting on burgers)**: a diner's burger counts `townEatOut` (3)
times nearer in a hungry person's food search (`TownFoodAppeal`, needs.c), so people walk to the
diner for a meal. Measured: no change, because there are no burgers to go for. 28 days, 18
people: 32 burgers eaten with eating out at 1, 3 or 6 (the shelf empty at the end; a herd of 4 on
the test pasture gives one cow a month, 40 meat). With five times the meat (`cowMeat 200`): 44-52
burgers and ~150 raw meat rotted, so the meat-to-burger chain (butcher's stoves, one cook) is
the limit too. People eat ~1.4 meals a day: a busy diner needs ~10 burgers a day, now ~1-2.
(2026-12-18: the burger chain fixed, `gameplay/autarky-chains.md`: 10-18 a day.)

**Staying on after a diner meal (2026-12-18, setting `dinerStay`)**. With burgers plenty, eaters
sat at the diner's tables but lingered only while someone at their table still ate: burgers go
quickly, meals seldom overlapped, 0.16 h of company a day each. Now after a meal at a meeting
place they stay (`ActSocialiseAlone`): a quarter hour alone, up to an hour in company. Two bugs
on the way, both in the action queue: a queue with a stay ahead counted as soft (any need puts it
aside), so the hunger it went to eat for put it aside at its first step and the eater looped;
now a meal ahead makes it hard (`QueueSoft`). And a queue put aside and then replaced (a new
sit-to-eat, an outing, a home activity) kept its seat reserved for good (`QueueDrop` lets go).
The day log (`town days`) counts meals eaten in the diner, seated, and burgers eaten elsewhere.
28 days, two pastures, 18 people:

| 28 days | real company h/day | drop-ins that met someone | mood | burgers | harvests |
|---|---|---|---|---|---|
| dinerStay off | 0.17 | 7 of 27 | 47.6% | 236 | 301 |
| dinerStay on | 0.25 | 14 of 38 | 56.7% | 214 | 286 |

## Seen in the game (2026-11-26)

The user watched `playtime`: "it wasn't very clear yet, but that is ok". From the outside a
game looks like people walking a bit faster; only hovering tells what is going on. Ideas, to try
together in the game rather than guess:
- a small mark over "it" / the seeker (and the hiders' crouch a bit stronger);
- a speech-bubble icon when someone proposes a game ("Tag?") and when one joins;
- players who aren't running stay near the game (they wander off now and look unrelated);
- the start: everyone turns to the one who proposed it, a moment before they scatter.

The social need: user, "a good start, we will have to tune this when more relevant". Its
numbers (24 h alone to empty, 1 h with a friend to full, the moodlet thresholds) are first
guesses; tune them when a game leans on it, not before.

## Decisions (user, 2026-11-25)

- **Only free movers start or join by themselves.** A mover on a job isn't asked; it doesn't
  pause or abandon work to play. (Kids dropping chores: not now.)
- **The player can start one**: select some movers, "play tag" (inspector button / verb, console).
  That is a command like E: it drops what they were doing the way commands do today
  (`DropCurrentBusiness` in action_queue.c: the job is cancelled and goes back to the pool,
  carried things are put down), then they join.
- **How many at once: no cap decided.** Walks and talks are already many; see how it looks
  once games start by themselves, and whether the abstraction holds, before picking a level.
