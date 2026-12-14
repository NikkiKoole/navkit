# UI Redesign: Bottom Panel + Icon Toolbar

> Status: partial (2026-11-21: selection model, inspector panels and the tab bar exist; see `ui/game-structure.md` step 6)

> Replace the text-heavy bottom bar and dev sidebar with a RimWorld/Prison Architect style bottom panel. Context-sensitive: shows toolbar when building, info when selecting. "Huisje, boompje, beestje" tab structure.

---

## Plan 2026-12-04: the left tool column (built the same day)

The bottom bar felt clunky (a deep tree read bottom-up, words over pictures, now/order looking
like a tab). User decisions, in the order they came:

- **Dollhouse/Sims play and sandbox on one UI**: the game decides what's offered and how
  (now / order / buy), the interaction stays the same.
- **Tools in a column on the left** (draw program / SimCity), always-visible icons with flyouts;
  **orders in the same column**. Icons are **fixed per category** (not the last tool used) and
  the flyout has the **category name** on top.
- **The chain stays visible**: group list stays open while a tool from it is in hand, its
  choices (material, dir, ...) open right of the tool's row. Click the lit tool or the group's
  icon (or Esc) to put it down. Mouse hints along the bottom edge.
- **A small UI layer**: `src/ui/dock.c` (dock to an edge, popover beside a rect, click blocking
  from what was docked, one look: `DOCK_*` colours and widgets).
- **Now/order for every order tool** with the dev UI (not only Draw/Work twins).
- **The dev sidebar tree is gone**: the find palette (`/`) has every setting and command.
- **Speed bar above the clock** in every game; **Z and idle bottom left** under the column;
  front view is the `frontview` command; **game menu on Esc** and a button top left, as most
  games do (pauses; new game with descriptions, save, load, keys, dev tools, quit). FPS and the
  profiler only with the dev UI.

Still to do (proposed, not decided): click the world for what fits there (the context menu;
built for dollhouse 2026-12-14, `src/ui/object_menu.c`, see `ui/game-structure.md` step 7.4);
regroup Structure (building / floors & levels / utilities); tool shape as its own choice (line,
rect, brush, single); real icons for the stand-ins; the inspector and clock onto the dock; a
start screen with the game list.

## Plan 2026-11-30: one bottom bar

Two bars today: the dev bar (Draw / Work / Sandbox, `InputMode_GetBarItems` in
`src/core/input_mode.c`, drawn in `main.c`) and the play HUD tabs (`src/render/play_hud.c`).
Different looks, two code paths. Problems seen in screenshots: the path (`WORK > BUILD >`)
is drawn like the choices; a tool with many options wraps to two rows and runs under
`[V] Front View` and the "tool: ..." message; mouse hints sit between buttons; `I:order`
is an item on every tool and "(now)" tools show the Work path; text only; the bottom-left
readouts (Idle, Z) sit under the Huisje tab.

**Decisions (user, 2026-11-30):**

- One tree for both, plus a **Dev** tab only with the dev UI (TAB) on.
- **Four tabs (changed later the same day):** a tab says *what* a tool is, the game says *how*
  it happens (now in the dev UI, by order in survival, bought in dollhouse, which is to become
  Sims-like with furniture to buy):
  - **Huisje**: structure (wall, floor, door, ladder, ramp, belt, pipes, elevator), zones
    (stockpile, refuse, gather, farm), transport and town (dev).
  - **Spulletjes**: objects: furniture and workshops / stations.
  - **Klusje**: orders: dig, nature (chop, gather, harvest, knap, plant), clean, doors,
    explore, hunt.
  - **Beestje**: who: the faces, the roster, animals.
  - **Dev**: the sandbox tools and soil.
  (First pick that morning: Huisje / Boompje / Beestje with soil in Boompje as dev, farm in
  Boompje, hunt in Beestje; replaced by the above.)
- Games keep choosing: some games don't offer some tools (the `availableIn` of
  `game-structure.md` step 3).
- Icons on the choices (`ui/icon-list.md`), text as fallback.

- **English names (user, later the same day):** the tabs are **Build / Objects / Orders /
  People** (+ Dev); the structure group is "Structure". The Dutch names below (Huisje,
  Spulletjes, Klusje, Beestje) are what they were called while planning.
- **No breadcrumb (user):** the groups row stays when a tool is picked; the tool's name goes
  before its choices; mouse hints are right-aligned above the view strip, the bar stops short.

**Layout:**

```
 Huisje > Build > Wall                        [now | order]   path: flat text, click = back
 [# Stone] [= Wood] [. Dirt] [| Oak] [| Birch] ...  >         choices only, never wraps
 LMB drag place - RMB erase - Esc back                         hints, dim
 [Huisje] [Boompje] [Beestje] [Dev]  (:)(:|)(:)      Z 1/15 - idle 0
```

**Steps:**

1. Corners - **done**: `DrawViewStrip` (play_hud.c) bottom right = Z, idle, Front View, help;
   the dev bar from the left edge up to it; messages top centre (`DrawMessagesTop`).
2. One tree in data - **done**: `ActionPlace()` (action_registry.c) gives each tool a tab,
   group, category and dev flag, worked out from mode / submode / twin / parent; only 12 rows
   set `.tab` / `.group` / `.devOnly`. `GameDef.allTools` (dollhouse, sandbox, field: every
   non-dev tool) and `GameOffersAction()`; survival, island and town keep their lists.
   Console `tooltree [all]` prints it. Tests: `tool_places` in tests/test_action_registry.c.
   User picks: dollhouse / sandbox get the full tree; the four tabs above.
3. One renderer - **3a done**: play_hud.c draws the bar from the tree with the dev UI on and
   off (old dev bar drawing in main.c gone): tabs, groups, tools (locked = greyed with
   "Needs ..."), a picked tool's path / choices (its option, filtered by the game's recipes) /
   hints; a one-tool group with recipes (Furniture) lists the recipes; the now/order switch with
   the dev UI. The old keys (W, B, ...) still work and the bar opens where they lead.
   **3b done**: keys follow the tree: b o r p d open a tab (again: its next group), a tool's
   letter in its group is underlined (`ToolKey`: first free letter of its label, else a free
   letter shown in the corner; fixed per tool, every game), 1-9 the picked tool's choice, I
   now/order, Esc puts the tool down then closes the tab. The old key chains (W B W ...),
   `InputMode_GetBarItems`, `InputMode_Back`, the pending-key path are gone (user: mostly
   clicks, OK to drop). The find palette lists tools as Tools/<tab>/<group> with the new keys;
   the `?` panel has a "Bottom bar" section. Next: icons (step 4). Was open: a game list entry with a recipe (survival's
   "Build Railing" = Wall + railing) must limit the tool's option to that recipe (done in 3a);
   town puts its Farm lot in Boompje (GameTool.tab) while the tree says Huisje / Town: the tree
   wins, `GameTool.tab` is no longer read.
4. Icons, starting with the ~40 that can come from existing sprites.

---

## Current Problems

- **Bottom bar** is text-only, keyboard-first, hard to scan
- **Sidebar** (dev mode) has too many accordion sections, most are debug-only
- **Workshop interaction** is hover + keyboard combos — works but not discoverable
- **Mover info** is tooltip-only, can't pin it, movers feel interchangeable
- **No selection model** — nothing persists after moving the mouse
- **Draw vs Work distinction** confuses players — they just want to build a wall

---

## Tab Structure: Huisje, Boompje, Beestje

Three player-facing tabs, organized by *what things are*, not by mode:

```
[🏠 Huisje]  [🌳 Boompje]  [🐑 Beestje]
```

### 🏠 Huisje (Build) — everything constructed

```
[🏠 Huisje]                          [✏️ Draw | 🔨 Work]
┌─────────────────────────────────────────────────┐
│ Structure: [Wall] [Floor] [Door] [Window] ...   │
│ Workshops: [Stove] [Counter] [Kiln] [Sawmill] ..│
│ Furniture: [Bed] [Chair] [Toilet]               │
│ Zones:     [Stockpile] [Refuse] [Gather]        │
│ Dig:       [Mine] [Channel] [Ramp] [Remove]     │
│ Jobs:      [Clean] [Explore]                    │
└─────────────────────────────────────────────────┘
```

### 🌳 Boompje (Nature) — terrain, plants, water, farming

```
[🌳 Boompje]                         [✏️ Draw | 🔨 Work]
┌─────────────────────────────────────────────────┐
│ Terrain: [Dirt] [Clay] [Sand] [Gravel] [Rock]   │
│ Plants:  [Tree] [Bush] [Grass] [Reeds]          │
│ Water:   [Place water] [Remove]                 │
│ Harvest: [Chop] [Gather] [Dig Roots] [Knap]    │
│ Farming: [Till] [Plant] [Harvest] [Compost]     │
└─────────────────────────────────────────────────┘
```

### 🐑 Beestje (Creatures) — movers, animals, character focus

Two states — overview when no mover selected, character panel when one is:

**No selection (overview):**
```
[🐑 Beestje]                          [+ Mover] [+ Animal]
┌─────────────────────────────────────────────────┐
│ [Kira ☺]  [Thrak 😐]  [Enna ☺]                 │  ← roster, click to select+follow
│ [Hunt designation]                              │
└─────────────────────────────────────────────────┘
```

**Mover selected (character panel):**
```
[🐑 Beestje]                          [+ Mover] [+ Animal]
┌─────────────────────────────────────────────────┐
│ [Kira ☺]  [Thrak 😐]  [Enna ☺]                 │  ← roster stays, switch movers
├─────────────────────────────────────────────────┤
│ Kira (age 54)                   Mood: 72% ☺    │
│ Hunger [========  ] 80%   Bladder [====== ] 60% │
│ Thirst [=======   ] 70%  Energy  [========] 95% │
│ Moodlets: +Hot meal (3.2h)  +Nice room (2.1h)   │
│ Action: Hauling log → stockpile                 │
│ Queue: [haul log] → [eat bread] → [sit chair]   │
└─────────────────────────────────────────────────┘
```

Roster strip always visible for quick switching. Spawn buttons always in corner (small). Character detail fills the panel when someone is selected.

### Dev tools — behind TAB toggle (unchanged)

Pathfinding debug, profiler, sim controls, sculpt, fire/smoke/heat/cold, light presets. Only visible when `devUI = true`.

---

## Draw vs Designate

Both available within each tab. Two approaches (open question):

**Option A: Toggle switch** — corner toggle between Draw (instant) and Work (designation). Same icons, different behavior. Draw places instantly, Work creates blueprint/designation for movers.

**Option B: Visual groups** — two rows per category. Top row is instant draw (lighter icons), bottom row is designate (filled icons). Both visible, pick what you need.

**Option C: Modifier key** — normal click = designate (survival default), Shift+click = instant draw (power user). No visual toggle.

**Option D: Game mode decides** — in sandbox, clicks are instant. In survival, clicks create designations. Player doesn't choose. Simplest, but less flexible.

---

## Context Panel: Bottom Area

One panel area at the bottom. What it shows depends on what's selected:

### Nothing selected → Toolbar (tabs above)

The icon tabs and submenu rows. Default state.

### Mover selected → Character Panel

```
┌─────────────────────────────────────────────────┐
│ Kira (age 54)                    Mood: 72% ☺    │
│                                                 │
│ Hunger [========  ] 80%    Bladder [======  ] 60%│
│ Thirst [=======   ] 70%    Energy  [========] 95%│
│                                                 │
│ Moodlets: +Hot meal (3.2h)  +Nice room (2.1h)   │
│ Traits: Hardy, Outdoorsy                        │
│                                                 │
│ Action: Hauling log → stockpile                 │
│ Queue:  [haul log] → [eat bread] → [sit chair]  │
│ Carrying: Oak Log    Equipped: Stone Axe        │
└─────────────────────────────────────────────────┘
```

- Click mover to select → camera follows, panel shows full info
- Action queue visible (when implemented) — see what they plan to do
- Click another mover in roster or world to switch
- ESC to deselect

### Workshop selected → Bill Panel

```
┌─────────────────────────────────────────────────┐
│ Stove                                [X Delete] │
│                                                 │
│ Recipes:  [Cook Meat] [Bake Bread] [Boil Water] │
│                                                 │
│ Bills:                                          │
│  1. Bake Bread — Do Forever        [Pause] [Del]│
│  2. Cook Meat  — Do 5x (3/5)       [Pause] [Del]│
│                                                 │
│ Status: Working (Kira crafting)                  │
└─────────────────────────────────────────────────┘
```

- Click workshop to select
- Recipe buttons: click to add bill
- Bills: clickable management (pause, delete, change mode)
- Replaces hover + keyboard combo system

### Cell selected → Info Panel

```
┌─────────────────────────────────────────────────┐
│ Cell (14, 9, z1) — Stone Wall                   │
│ Room: Kitchen (quality: +0.45)                  │
│ Light: 80%   Temp: 22°C   Dirt: 12%             │
│ Items: Bread (warm), Cooked Meat x3              │
└─────────────────────────────────────────────────┘
```

---

## Mover Roster: Colony vs Character View

The game has two levels of caring about movers:

**Colony view** (survival, many movers): movers are interchangeable workers. You manage jobs and infrastructure. "Someone chop that tree." Mover info is secondary.

**Character view** (dollhouse, few movers): movers are individuals. You watch Kira specifically — her mood, her meals, her daily routine. The game is about *them*.

The Beestje tab adapts to population size:

### 2-5 movers (dollhouse) — portraits

```
[Kira ☺]  [Thrak 😐]  [Enna ☺]
```
Click portrait → select, follow, character panel. This is the Sims feel.

### 10-30 movers (colony) — roster table

```
┌───────────────────────────────────────────────────────────┐
│ Name        Role        Mood  Shift     Top skill         │
│ Kira        Farmer      ☺     Day       ████░ farming     │
│ Thrak       Builder     😐    Day       ███░░ construct   │
│ Enna        Cook        ☺     Day       █████ cooking     │
│ Varn        Guard       😟    Night     ██░░░ combat      │
│ [Sort: Name | Role | Mood | Skill]  [Filter: ☺😐😟]      │
└───────────────────────────────────────────────────────────┘
```
Click row → select mover, zoom in. Click Role column → reassign. One role per mover, not 30 labor toggles (the DF pain). Skills grow from practice, no micromanagement.

### 50-200 movers (village) — dashboard

```
┌───────────────────────────────────────────────────────────┐
│ Population: 127    Avg mood: 74%                          │
│ ☺ 84  😐 28  😟 12  😡 3                                 │
│                                                           │
│ Activity: Working 84  Idle 12  Eating 18  Sleeping 13     │
│ Roles:  [Farmers: 24] [Crafters: 18] [Builders: 12]      │
│         [Haulers: 30] [Guards: 8]  [Unassigned: 5]       │
│                                                           │
│ Alerts: 3 movers starving, 2 homeless, 1 stuck            │
└───────────────────────────────────────────────────────────┘
```
Click occupation group → filtered roster of those movers. Click alert → zoom to the problem. Individual selection still works (click in world), but the default view is management overview.

### Role assignment vs DF labor toggles

DF's approach: 30+ individual labor checkmarks per dwarf. Painful, doesn't scale, most players use external tools (Dwarf Therapist). RimWorld improved it with priority numbers (1-4 per labor) but it's still a spreadsheet.

Our approach: **one role per mover** (Farmer, Crafter, Builder, Hauler, Guard, Cook, Unassigned). The role sets soft preferences in WorkGivers — a farmer *prefers* farm jobs but hauls when idle. No hard gates, no micromanagement. Reassign a role with one click in the roster.

Schedule per role, not per mover: farmers work dawn-dusk, guards work night shift. Change a role's schedule → all movers with that role adjust. Individual schedule overrides possible but not required.

### The character panel still works at any scale

Even with 200 movers, clicking one in the world (or in the roster) opens the full character panel — needs, mood, moodlets, action queue. The dashboard is for management, the character panel is for investigation. "Kira is unhappy — why?" Click her → see moodlets → "No privacy (-1), Ate raw food (-1)". Fix the problem.

---

## Pie Menu: Object Interaction (Sims 2 style)

Right-click (or click with no tool active) on any world object opens a context-sensitive radial pie menu. `pie_menu.c` already exists with ring rendering and click region detection — just needs to be wired up.

### What shows for each object type

**Workshop (e.g. Stove):**
```
        [Bake Bread]
           /
   [Cook Meat]    [Boil Water]
      |               |
   ───●───  (STOVE)
      |               |
   [Brew Tea]    [Manage Bills]
           \
        [Deconstruct]
```
Click a recipe slice → adds a bill (Do Forever). "Manage Bills" opens the bill panel below. Replaces hover + keyboard combos.

**Mover:**
```
      [Follow]
        /
  [Draft]    [Check Needs]
     |            |
   ──●──  (KIRA)
     |            |
  [Undraft]  [Inventory]
        \
      [Cancel Job]
```
"Follow" selects + zooms. "Check Needs" opens character panel. Context-dependent slices (Draft only shows if not drafted, etc.).

**Furniture (e.g. Chair):**
```
   [Sit Here]    [Remove]
      ──●──
```
"Sit Here" could direct a selected mover to sit (future: when movers can be given commands).

**Ground/Cell:**
```
      [Build Wall]
         /
  [Place Floor]    [Mine]
      ──●──
  [Stockpile]    [Info]
         \
       [Channel]
```
Context-sensitive — shows build options appropriate for the cell. Underground cell shows Mine/Channel, surface shows Build/Plant.

### Interaction flow

1. **No tool active, click world object** → pie menu opens
2. **Select slice** → action executes (add bill, follow mover, place blueprint)
3. **Click away or ESC** → pie menu closes
4. **Tool active** → normal click uses tool, no pie menu (tool overrides)

### Shift-click for queuing (Sims 2 pattern)

When a mover is selected and has an action queue:
- **Click** object → replaces queue with new action
- **Shift-click** object → appends to queue without canceling current action

This is future (needs action queue), but the pie menu structure supports it from day one.

### Why pie menu over list menu

- **Faster with muscle memory** — "Cook Meat is always the left slice on a stove." Players learn positions.
- **Context-sensitive** — only valid actions appear. No greyed-out options.
- **Works for everything** — movers, workshops, furniture, ground. One interaction pattern for the whole game.
- **Already partially built** — `pie_menu.c` has ring rendering, slice detection, action registry lookup.

---

## Selection Model

Currently no persistent selection. Adding:

- **Left-click** mover (in world or roster portrait) → select, camera follows + zooms in, panel shows info
- **Left-click** workshop → select, panel shows bills
- **Left-click** ground (no tool) → select cell, panel shows info
- **Left-click** with active tool → use tool (place, designate)
- **ESC** → deselect, camera returns to previous view/zoom, return to toolbar
- **Click roster portrait** → select that mover, smooth zoom to their location

One selection at a time. Selection persists until clicked elsewhere or ESC.

Zooming creates the natural transition: zoomed out = colony management, zoomed in following a mover = character view. Same game, different perspective, driven by what you select in Beestje.

---

## What Goes Away

- **Bottom text bar** → replaced by icon tabs + context panel
- **Dev sidebar** → stays behind TAB toggle (unchanged)
- **Hover-only workshop interaction** → click-to-select + bill panel
- **Hover-only mover info** → click-to-select + character panel
- **MODE_DRAW vs MODE_WORK** → merged under tab + draw/designate toggle

## What Stays

- **TAB** toggles dev UI
- **Keyboard hotkeys** as accelerators
- **Hover tooltips** for quick glances (panel is primary)
- **Action registry** — same data, new rendering
- **Z/X** for z-levels, scroll for zoom

---

## Incremental Build Order

1. ~~**Selection model**~~ — done: click a mover, animal, workshop, stockpile or blueprint; fixed panel bottom right (`src/core/selection.c`, `src/render/inspector.c`). Cell selection not yet.
2. ~~**Mover roster**~~ — done as text buttons in the Beestje tab (movers + animals). Portraits and population-adaptive views not yet.
3. **Icon toolbar** — tabs done in the play HUD (`src/render/play_hud.c`), still text; icons: `ui/icon-list.md`. The dev UI keeps the old text bar.
4. ~~**Workshop bill panel**~~ — done (and a stockpile panel: steppers + filter toggles). Hover keys still work and call the same actions.
5. **Remove old UI** — drop text bar.

---

## Open Questions

1. **Draw vs designate presentation** — toggle, visual groups, modifier key, or game-mode-decides?
2. **Panel height** — fixed or variable? ~1/4 screen?
3. **Icon art** — atlas sprites for workshops/items, but abstract actions (mine, channel) need icons. Draw new or use text labels with small icon?
4. **Roster position** — in Beestje tab, or always-visible strip at top (RimWorld style)?
5. **Drag selection** — current drag-to-designate might conflict with drag-to-select.
6. **Resolution scaling** — icon size at different zoom levels?
