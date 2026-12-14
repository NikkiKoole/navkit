# Game structure: one engine, several games

> Status: partial (steps 1-6 started 2026-11-21; step 7, the colony + sims cross, started 2026-11-29)

NavKit grew from a pathfinding demo into a colony sim, a free-draw sandbox and a survival game,
with no "game" concept: ~25 global `*Enabled` flags, setup code in `ui_panels.c`, one big input
switch, tooltips that formatted fields themselves. This plan gives the engine a structure that
can host several games, with the dev UI as an overlay over any of them.

**Decisions (2026-11-20):**

- Games to keep first-class: Survival, Dollhouse, Sandbox; maybe a pathfinding/nav lab later.
- The dev UI (TAB) is a cheat/inspector overlay in every game, not a mode.
- Pie menu (`ui/pie-menu.md`): parked, feels too big for now.

The player-facing layout this works toward is in `../ui-redesign.md` (bottom panel, Huisje /
Boompje / Beestje tabs, selection model).

---

## The six steps

### 1. Games table — done

`src/core/games.c`: one `GameDef` row per game (name, label, description, `start()`, dev
overlay on start, play-HUD tools). Started from the play HUD, the dev UI, console `game <name>`,
`--game <name>` (also headless). TAB no longer switches the game to sandbox rules.

### 2. Settings table — done

`src/core/settings.c`: ~166 tunables, each row = console variable (clamped, with help) + dev
sidebar row (`DrawSettingsGroup`). Types bool / int / float / choice, optional `onChange`.

**Left:** saved settings are still a separate list (`SETTINGS_TABLE` in `saveload.c`); folding
it in touches the save format.

### 3. Actions with behaviour — mostly done

- `toolHandlers[]` in `input.c` (apply / erase / param / shift-drag per action) replaced the
  mouse-release switch; recipe cycling is a table.
- Hotkey clashes fixed; `tests/test_action_registry.c` guards duplicate keys and underlines.
- `GameDef.tools` drives the play HUD; each tool names its tab (`GameTool.tab`).

**Left:** the front-view input switch is still hand-written; actions don't yet say which games
they are available in (`availableIn`), so every game offers the same dev tools.

### 4. Describe layer — done

`src/core/describe.c`: an entity's text as lines with a tone (good / warn / bad / info ...),
no drawing. Used by the hover tooltips, the inspector panel and `--describe-mover`.
Covers movers, animals, items, cells, water, blueprints, designations, stations, workshops
(status, bills, links) and stockpiles (header, fill meter).

**Left (small):** the stockpile tooltip's filter list is still built by hand.

### 5. SimStep — core done

`src/core/sim_step.c`: one `SimStep(dt)` used by the GUI and headless loops (behaviour
byte-identical, same profile section names). Games are repeatable with `--seed` / headless
(`worldSeedFixed`).

**Left:**
- Per-game system selection (a game says which simulations run).
- ~~`gameMode` save migration~~: done 2026-11-25 (save v115): a save records the running game
  (`runningGameName`, its play bar comes back on load) and the rules each game's start sets that
  weren't saved: `talkEnabled`, `autoGatherings`, `moodEnabled`, `jobDistanceWeight`,
  `toiletsPlumbed`. Older survival saves get survival's rules.

### 6. Selection, inspector panel, tabbed HUD — first version done

- `src/core/selection.c`: click selects a mover, animal, workshop, stockpile or blueprint.
  Actions behind the buttons live there (`ToggleMoverDraft`, `WorkshopAddBill`,
  `StockpileToggleCategory`, ...), and the old hover keys call the same functions.
- `src/render/inspector.c`: outline in the world + fixed panel bottom right. Movers: Follow /
  Draft. Workshops: bills (mode, target, pause, remove), add-bill per recipe, link stockpile,
  deconstruct. Stockpiles: priority / stack / containers steppers, filter toggles per
  category and item, wood types.
- `src/render/play_hud.c`: play-HUD tab bar bottom left. Huisje (build) and Boompje (nature)
  show the game's tools for that tab; Beestje lists movers (select + follow) and animals
  (select + go there).
- Survival starts at zoom 0.5.

**Left:**
- Cell selection (click ground: cell info in the panel).
- Panel scrolling for very tall content (big workshops / stockpile with a category open).
- Tab hotkeys; camera follow for animals.
- Beestje roster that adapts to population (portraits / table / dashboard, see `../ui-redesign.md`).
- The dev UI still uses the old text bar at the bottom; Draw vs Work is still two modes.
- Icons instead of text buttons (`icon-list.md`).

### 7. The colony + sims cross, and its keystone: the plan — started 2026-11-29

**Decision (the user, 2026-11-29):** the way of playing we usually want is the cross of colony and
sims: a small group where every person matters (faces, needs, what each one is up to) steered
with colony tools (designations, jobs, an area toolbar), plus a direct order to one person when you
want it. Pure colony (a spreadsheet of workers) and pure sims (one household) are the edges. Source:
the dreamengine sketches (`docs/design/navkit-ui-sketches.md` there; carts `nk-dials`, `nk-sims`,
`nk-colony`, `nk-survival`, `nk-toolbar`).

**The plan (built 2026-11-29).** `src/entities/plan.c`: `BuildMoverPlan(i, &plan)` gives one
read-only list per mover, "what will this person do next, and why", built fresh from what already
drives it. Each step has a source (`PLAN_NEED` own need, `PLAN_ORDER` you asked, `PLAN_WORK` a
claimed job, `PLAN_OWN` its own idea, `PLAN_IDLE`), a label, the need it serves, and a place:

1. a need it sees to (any `FREETIME_SEEKING_*` / doing state) cuts in front;
2. its action queue, running or put aside for that need (steps then marked `waiting`);
3. its job ("Haul Log", "Mine");
4. else free time (a game, a talk), drafted, or idle.

Nothing new is stored or saved. Shown as: the describe lines (`DescribeMoverPlan`: "Now: Going to a
tap (Parched)", "Then: Walk to Chair (you asked, after that)", tone per source: soft red / blue /
yellow / white), so the inspector, tooltips and `--describe-mover` all show it; and a dotted line
from the selected mover through each step's place, a ring on each, in the source's colour
(`DrawMoverPlanLine` in `inspector.c`). The old "Job:" and "Queue:" lines are debug-only now.
Tests: `mover_plan` in `tests/test_action_queue.c`.

**The person panel as blocks (built 2026-11-30).** The inspector's player view of a person was one
long list (~20 lines, "none" rows, needs said twice). Now `DescribeMoverCard` (describe.c) gives it
in blocks and `MoverCardContent` (inspector.c) draws them: who (face, name, mood word, drafted +
traits), the plan (a filled dot for now, rings for later steps, in the source's colour), the needs
as bars two per row (body temperature as a word; hover a bar for its full line), then the rest,
only what there is. The Debug verb still gives the full text list. Next for the panel: the rest
behind small tabs (Mood / People / Gear) so its height stays put.

1. The user plays with it (dollhouse, island, `island-colony`) and says whether the wording and
   colours read.
2. Labels: some job names read badly ("Deliver To Ws Carcass"); a `JobPlanLabel` per job type.
   A job has one step today; a haul could show "pick up Log" then "to the stockpile".
3. ~~The face strip~~: built 2026-11-30 (bottom, beside the tabs; see above).
4. ~~Object verbs as a menu on the thing clicked~~: built 2026-12-14 for dollhouse
   (`GameDef.objectMenu`, `src/ui/object_menu.c`). With a person selected, a left click on a thing
   lists what fits (`QueueCommandsAt`: eat / pick up per kind of thing, sit, sleep in THIS bed, use
   THIS toilet, drink at THIS tap, go here); greyed rows say why ("not tired", "in use"); Shift
   appends to the plan. Sleep / toilet / tap hand over to the need's own states aimed at that
   furniture (`NeedStartUseAt`, needs.c; plan shows them as "you asked"). E still does the first
   fitting command without the menu. Console `objectmenu X Y`. Next: cook at THIS stove (a craft
   as a queue step), washing (no hygiene need yet), the menu in other games (island, survival).
5. Plan editing: drag to reorder your own (blue) steps, remove one (`nk-sims` queue).
6. Sticky unlocks (`nk-toolbar` finding): `GameTool.available()` decides discovery once and the
   button stays (greyed with what it needs before); the cost stays with the order, which waits
   for materials. Today a button vanishes when you spend below it.
7. Later, past ~16 people: crews, one concept at a time (`nk-tribe` didn't land all at once).

---

## Open decisions (the user's call)

- What each game's toolset should differ in (for example Survival's Campfire as a blueprint
  rather than instant).
- Draw vs designate presentation (`../ui-redesign.md` options A-D).
- Whether a pathfinding/nav lab becomes a fourth game.
