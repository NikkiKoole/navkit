# core/

Save/load, input handling, time, inspector, simulation manager.

## Save System

**Save version**: see `CURRENT_SAVE_VERSION` in `save_migrations.h` (v112 as of 2026-11-25; each version's change is listed in the comments there); saves from `MIN_SAVE_VERSION` up load through migrations.

**Grid layers are run-length coded since v95** (`save_rle.h`): each layer is one stream in
`[z][y][x]` order, written/read row by row through `SAVE_ROW`/`LOAD_ROW` (the stream starts at
the layer's first row and ends after its last). Keep every layer loop a full `z` x `y` loop, and
`inspect.c` must read the same streams (`InspReadLayer` / `InspSkipLayer`).

### Grid Write Order (saveload.c)

Grids are written/read in this exact order. **inspect.c must match this order exactly** or data silently corrupts:

```
grid, waterGrid, fireGrid, smokeGrid, steamGrid, cellFlags,
wallMaterial, floorMaterial, wallNatural, floorNatural,
wallFinish, floorFinish, wallSourceItem, floorSourceItem,
vegetationGrid, snowGrid, temperatureGrid, designations,
wearGrid, growthTimer, targetHeight, treeHarvestState, floorDirtGrid
```

### Stockpiles in a save (v123)

`StockpilesSave` / `StockpilesLoad` (saveload.c) write and read them for every version;
`--inspect` calls the same `StockpilesLoad`. Since v123 each stockpile below
`stockpileHighWater` is its header plus its own `width * height` cells; older saves hold 64
fixed 32x32 structs, read as (or migrated into) `StockpileV122`, then `StockpileFromV122`.

### Section Markers

Save files use hex markers for readability: `MARKER_GRIDS` (0x47524944), `MARKER_ENTITIES` (0x454E5449), `MARKER_VIEW`, `MARKER_SETTINGS`, `MARKER_END`.

### Adding a New Grid

1. Add grid declaration in the appropriate header
2. Add `fwrite` in `SaveWorld()` — after the last grid, before `MARKER_ENTITIES`
3. Add matching `fread` in `LoadWorld()` — same position
4. Add matching read in `inspect.c` — same position
5. Bump `CURRENT_SAVE_VERSION`
6. Add migration if old saves need default values

### Adding New Saved Fields

1. Bump `CURRENT_SAVE_VERSION` in `save_migrations.h`
2. If struct changed (Mover, Item, Stockpile): add `StructVxx` typedef in `save_migrations.h`
3. In `LoadWorld()`: `if (version >= xx) { fread new struct } else { fread old struct, migrate }`
4. Mirror in `inspect.c`

### Settings X-Macro

`SETTINGS_TABLE(X)` in saveload.c auto-generates save/load for all tweakable float/int vars. To add a new setting: add one line to the table.

## Input System

- Action registry: one row per tool in `ACTION_REGISTRY[]` (mode/submode/parent still say what
  kind of tool it is: the handlers and the twin pairs use them). Where it sits in the tool
  column (render/play_hud.c) and its key: `ActionPlace` / `ToolKey` (section, group, letter;
  docs/todo/ui-redesign.md). The old key chains (W B W ...) and the Draw/Work/Sandbox bar are
  gone (2026-11-30); the bottom bar became the left column (2026-12-04).
- Esc steps back: tool in hand, the open group list, the selection, then the game menu
  (`GameMenuSetOpen`, play_hud.c; it pauses the game and takes the input while open). With it
  open, Esc again quits and Space continues (user's call 2026-12-04).
- Tool options (draw material 1-9, recipe R, ramp/belt direction, brush, torch, crop, tree T):
  one `ActionOption` per tool in `input.c` `actionOptions[]`; the option bar and the keys are
  made from it. Draw materials: the `drawMaterials` table (`DrawMaterialFor`). Mouse hints per
  tool: `ActionDef.hints` in the registry. See docs/todo/ui/find-palette.md.
- Build tools with a Draw/Work twin (`ActionDef.twin`) are one tool with a "how": the bar lists
  the Work side, done now (Draw) or by order (Work) per `buildNow` with the dev UI on (player
  bars always order); `InputMode_HowOf` picks the side, I or the bar's now/order switch flips it
  (`InputMode_FlipHow`). Games set it (`GameDef.buildNow`).
  Order tools without a twin (belt, door, mine, chop, ...) get the same switch (`ActionHasHow`):
  done now, `FinishOrdersIn` (input.c) finishes what the drag just marked with the job's own
  completion (`FinishDesignationNow` / `FinishBlueprintNow`, designations.c), no worker.

## Time System

- `gameTime`: real seconds elapsed
- `timeOfDay`: 0.0-24.0 (wraps)
- `dayNumber`: integer day count
- `currentTick`: 60fps fixed timestep counter
- Fixed timestep uses accumulator pattern — don't call `Tick()` from render loop

## Event Log (`event_log.c` / `event_log.h`)

Ring buffer (4096 entries × 200 chars) with game-time timestamps (`[Season Day HH:MM]`).

- `EventLog(fmt, ...)` — record an event
- `EventLogDump(filepath)` — write all entries oldest→newest to file
- `EventLogClear()` / `EventLogCount()` / `EventLogGet(index)` — query API
- **Instrumented** (Phase 1): job lifecycle (create/done/fail/cancel), item deletion, mover death/starvation, needs transitions (seeking food/rest, eating, waking), stockpile create/delete/place
- **Not yet instrumented**: item state transitions, blueprint stages, pathfinding failures, weather transitions
- F8 dumps to `navkit_events.log`, F5 auto-dumps on save

## State Audit (`state_audit.c` / `state_audit.h`)

6 invariant checks that return violation counts:

1. `AuditItemStockpileConsistency()` — ITEM_IN_STOCKPILE items match active stockpile slots
2. `AuditItemReservations()` — reserved items have matching active jobs
3. `AuditMoverJobConsistency()` — mover↔job pointers are bidirectional
4. `AuditBlueprintReservations()` — blueprint reservedCount matches active haul-to-blueprint jobs
5. `AuditStockpileSlotReservations()` — slot reservedBy matches active haul jobs
6. `AuditStockpileFreeSlotCounts()` — recomputed freeSlotCount matches stored value

- `SetAuditOutputStdout(bool)` — toggles CLI printf vs in-game TraceLog output
- `RunStateAudit(bool verbose)` — runs all 6, returns total violations
- CLI: `--inspect save.bin --audit` (restores save data into globals, runs audits)
- Runtime: F7 key, also auto-runs on F5 save

## Gotchas

- **Grid read/write order mismatch** between saveload.c and inspect.c causes silent data corruption
- **Enum shifts break saves**: adding MaterialType/ItemType shifts array sizes in Stockpile — needs migration struct
- **Missing save version bump**: if you change any saved struct without bumping version, old and new saves silently load wrong data
