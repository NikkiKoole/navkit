# 2-wide track and carts (spike)

> Status: spike, dev only, saved (v129). On master since 2026-11-30 (branch `widetrack`, worktree
> `../navkit-widetrack`, merged); started from PR #5 (`cursor/widetrack-spike-06c2`), with master (Town compost, PR #4)
> merged in. Next to the 1-wide track of `trains.md`, which stays as the minecart gauge (trains,
> subway, freight untouched). Placeholder drawing: no tiles yet.

## Where we are (2026-11-29)

- **The spike works** (PR #5): lines laid by a turtle spec, carts as a distance along a polyline,
  coupled cars on bogies, a clearance overlay. On macOS `make test` and `make scenarios-check`
  (94) pass; PR #5's Linux failures were Linux build problems, not the code.
- **The user's tile sketches set the look**: tight corners. In `worksheet8x8.ase` (main repo,
  below the font rows, not sliced yet): the smallest ring (4 corners round one cell corner, 4x4
  cells), a straight turning 90 degrees, a straight bending into a 45-degree diagonal, a diagonal
  run, a short straight. A corner fills one 2x2 block = one 16x16 tile.
- **Radius 1 built** (`79400189`): `wideCurveRadius` goes down to 1; a radius-1 corner's footprint is
  the whole 2x2 block, four make the 4x4 ring (test). Measured below ("Radius 1").
- **Shove no longer jumps** (`9c570e97`): a cart slides a mover sideways at up to 8 cells/s to its
  body's edge, instead of setting it there in one tick. Biggest one-tick move of a mover: 1.32 ->
  0.36 cells; moves over 0.3 cells: 14 -> 2 (movers 0-11, 3000 ticks).
- **Tiles drawn** (`daa90667`): the user's 16x16 `wtrack_ns`, `wtrack_ew` (a 1-cell straight takes
  the 8px half matching its cell's parity, so runs repeat seamlessly) and `wtrack_ne/se/sw/nw`
  (a radius-1 corner = one tile, named after the two sides it joins), in `WtDrawPieceTile`.
  Curves of radius > 1 and the cars keep the placeholder. Next: diagonals (tiles
  `wtrack_diag_ne/nw`, bends `wtrack_n_ne` etc.: the straight side, then the diagonal), car tiles.
- **Cars from the car-frame tiles** (`84394174`): front, a middle column per cell past two, back
  (`car-frame-2x2-*`, the user's new middle tiles), tinted, facing the way the cart runs.
- **Riding, ordered** (user's pick: ordered first, own choice later): stops (`WideStopAdd`: the train's
  middle halts at s; platform = walkable cells 1.5 out from the centre line along the longest train,
  both sides), seats (one per frame tile, `car-seat` sprite, fixed to the body), and a queue step
  `ACT_RIDE_WIDE` (walk to the platform, wait in line, board when a cart stands there, ride sitting,
  get off on the other stop's platform). A cart halts only when someone gets on or off, doors
  `WT_DOOR_TIME` 4 s. Riders skip mover movement and drawing (`WideTrackRiding`), are drawn on their
  seat over the cart, aren't shoved, and a critical need doesn't pull them out of line or off a cart.
  Console `widetrack stop line s`, `widetrack ride mover from to`; scenario `widetrack-ride` (8 movers
  commuting between two stops, liveTick re-orders; 3000 ticks: 6 halts, 48 boardings, 40 rides);
  tests `widetrack_rides`. Boarding and getting off are a jump between platform and seat.
- **Movers choose the cart** (setting `wideRideChoice`, on): right after a mover without a job gets a
  path (beside `MaybeTakeTrain`), `WideRideBestTrip` prices every stop pair on its level: walk to
  the stop (straight line x 1.3), the expected wait (half a cart's round trip / carts, plus doors),
  the ride, walk on from the other stop. Better than 90% of walking the path: it walks to the
  platform (`WT_RIDE_WALKING`), waits, rides, and walks on to its own goal once off. Gives up and
  walks after `WT_WAIT_MAX` 60 s (x patience), when a job / need / other goal takes it over, or with
  no way to the platform (30 s before it considers a cart again). On an open line a cart takes only
  riders for stops ahead of it. Riders in line or on a cart are kept out of job assignment.
  Cart speed now scales with the day length like trains and walking; doors 2 s (was 4).
  Scenario `widetrack-commute` (152-cell line, 5 stops, 2 carts at 25 cells/s, 24 wanderers):
  6000 ticks: chose 37, boarded 34, off at their stop 29, gave up 0; expected 13.4 s to the other
  stop, took 13.8 s; arrivals 311 vs 298 with `--set wideRideChoice 0`. At the default
  `wideCartSpeed` 6 (walking pace is 6.2 cells/s) nobody rides: a cart needs ~4x walking, as trains.
- **Haulers ride** (setting `wideRideHaul`, on; 2026-11-30): a stockpile haul (`JOBTYPE_HAUL`) chooses
  the cart the same way as an own trip, on both its walks: out to the item and carrying it to its
  slot (unlike the 1-wide train, which never rides to a pickup). It rides with its load (drawn on its
  seat) and walks the rest; the job stays its job. While that ride runs, `RunPickupStep` /
  `RunCarryStep` leave the goal alone (`WideRideOnJob`); a job that ends or is cancelled takes it out
  of the line or off the cart onto its feet (`WideRideJobEnded`, from `CancelJob`). Other jobs
  (blueprints, workshops, refuel, water pots) still walk: their own walking code resets the goal when
  the path runs out, which would pull a waiting rider out of line. Scenario `widetrack-haul` (108-cell
  line, a stop at each end, one 2-car cart, 45 rocks west, the stockpile east, 4 haulers), 12000 ticks:
  25 rocks in with riding against 23 walking (`--set wideRideHaul 0`); every rock went by cart, no
  empty ride back. Why: an idle hauler is matched to an item only within 50 cells of it
  (`MOVER_SEARCH_RADIUS`, item-to-hauler) or the item within 100 of the hauler (`WorkGiver_Haul`), so
  a hauler that delivered at the far end wanders until it is near enough to the next rock, and from
  there walking wins. The line makes hauls longer than the job search looks: a hauler near a stop
  should see items near the other stops (next). Tests `widetrack_haul`.
- **Job search along the line** (2026-11-30): an item with no idle hauler within the usual 50 cells
  that lies within `WT_JOB_REACH` (16) cells of a stop also looks for idle haulers within 16 cells of
  the other stops of that line (`FindNearestIdleHauler` in jobs.c; only with `wideRideHaul`). The
  hauler then prices the cart as usual and rides back empty when that wins. Cost: nothing without
  stops; with them a loop over 16 stops per unmatched item and one small radius query per other
  stop, at most once per job pass (a stop found with no idle hauler is remembered until the next
  `AssignJobs`: idle movers only get fewer within one). `widetrack-haul` now lays 168 cells (rocks
  ~140 cells from the stockpile, out of the old reach): 12000 ticks give 16 rocks with riding (36
  rides: 20 loaded, 16 going for one) against 12 walking; jobs 0.001 ms/tick on average (the one
  extra cost is the long reachability path when a match is made, 0.5 ms). On the old 108-cell line
  the empty leg walked: unloaded walking was quicker than wait + ride there. Tests `widetrack_job_search`.
  Also fixed: an own rider taken over by a job or a need while on its way to the platform walked on to
  the trip it had before (the job's goal was set only once that path ran out); now it drops the path.
- **Rides are a leg under the goal; jobs aren't told** (2026-11-30, setting `wideRideJobs`, was
  `wideRideHaul`): the mover keeps its goal (a job's target, a wander goal); only its path leads to
  the platform (`WideRidePathTarget`, used by the repath in mover.c). In line or on a seat it
  doesn't walk or repath (`WideRideHolds`). Jobs see one thing: `IsPathExhausted` (jobs.c, the only
  place job code asks whether the walk is over) says no while the mover is on a cart leg
  (`WideRideLeg`), so no job resets its goal, calls it stuck or nudges it; and `JobsTick` skips the
  driver while it waits or rides (what it carries follows), so a cart passing its target doesn't
  "arrive". So **every job rides**: no per-job code; the old checks in `RunPickupStep` /
  `RunCarryStep` are gone (the 1-wide train still has its own there). A ride gives up when the goal
  or the job changes, a need or drafting takes over, after `WT_WAIT_MAX`, or when the platform
  can't be reached (`WideRideNoWay`). A kind of job that must never wait for a cart: `JobMayRide`.
  Rule for new jobs: ask `IsPathExhausted`, never `pathLength` directly.
  Scenario `widetrack-build`: 8 dry stone walls by the east stop, rocks by the west stop, no
  stockpile: haul-to-blueprint rides (44 job rides: 24 carrying, 20 going for a rock); all 8 walls
  stand by tick 20000 riding, 2 walking (all 8 by 25000).
  Benchmark (best of 3, ms/tick, before -> after): widetrack-haul 0.007 -> 0.007 (same 16 rocks,
  same 36 rides), widetrack-commute 0.025 -> 0.025 (same 79 choices), survival 6000 ticks 0.794 ->
  0.795, world 256 1.173 -> 1.186 (noise). Riders in v129 saves made before this
  (goal = the platform) get their trip's goal back on load.
- **The wait priced from where the carts are** (2026-11-30): was half a round trip per cart, whatever
  the carts were doing. Now `CartArrives`: per cart, the cells until its middle stands at the stop
  going the right way (an open line unfolded into out-and-back, `WtRound`), its standing time left,
  a door time per stop on the way where someone waits or rides to (`wtHaltMask`, worked out once per
  pricing), and whole rounds after that until the rider can be on the platform; the first cart wins.
  Average error of the expected time to the other stop, per ride: haul 1.4 -> 0.1 s, build 2.1 ->
  0.3 s, commute 4.4 -> 2.0 s (36000 ticks: 5.7 -> 2.1 s). Commuters ride more (268 against 220 rides
  in 36000 ticks) and the rides are quicker (11.4 against 16.6 s); arrivals about the same (1643 /
  1657), haul rocks and the build's finish time unchanged. Cost: stress run with 16 stops, 16 carts,
  24 movers 0.079 -> 0.085 ms/tick; maps without track unchanged. Headless stat: "off by ... on
  average" (`WideRidePrintEstimate`). Left: expected still 1 s short in commute (full seats, halts
  of riders who board later are not foreseen).
- **Needs ride too** (2026-11-30, setting `wideRideNeeds`): a walk to what a need wants (food,
  drink, tap, natural water, a bed, a toilet or bush, warmth, foraging, a bin, scrounging, fetching
  its own bag: `FreetimeMayRide`) chooses the cart the same way; not the action queue (its own ride
  steps) or games. The need's state machine pauses while it waits or rides (one line in needs.c
  `ProcessMoverFreetime`): a cart passing the food is not getting there, the search doesn't time
  out meanwhile. The ride gives up when the free-time state changes (the need ended or another took
  over). Scenario `widetrack-lunch`: 6 hungry movers at the west end, 12 berries at the east end:
  by tick 2400 riding ate 10, walking 1. Survival (no track) timing unchanged (0.835-0.838 against
  0.836-0.840 ms/tick, interleaved runs).
- **The 1-wide train on the same seam** (2026-11-30): see `trains.md` Phase 3; `MoverOnTransitLeg` /
  `MoverHeldByTransit` (mover.c) cover both, the train checks in the pickup / carry steps are gone.
- **Getting on and off** (2026-11-30, user's picks: over the side, everyone at once): a waiter takes
  the free seat nearest it, its own side first (`NearestFreeSeat`), and steps onto it at its walking
  pace (`WT_RIDE_BOARDING`, `WtSteppingTick`); a rider steps from its seat to the platform cell
  beside it (`WT_RIDE_ALIGHTING`). The cart stands until everyone is on or off (`CartStepping`).
  Was: everyone onto seats in one tick, seats filled from the front (a 6-cell jump). Saves don't
  keep the step (on = seated, off = got off). Plan line: "Getting on / off the cart".
- **Next for riding**: E on a cart / stop for the selected mover, stops built in game, a faster
  default `wideCartSpeed`.
- **Drawn with the mouse** (user's pick: drag a route): Draw > traiN (N) > Wide track (W). Press and
  release snap to grid corners; a drag lays a straight, one corner (`wideCurveRadius`) and a
  straight, the first leg along the longer side, previewed in the tiles (green, or red with why:
  crosses track, blocked, behind the line's end, too close for a curve). Starting on an open line
  end (ringed) continues that line the way it runs out; ending on its start the right way round
  closes a loop (one corner per drag, so a loop takes four). Right-drag erases the pieces under the
  rectangle; a line cut in the middle becomes two, carts wholly on a part and stops on it stay.
  `WideTrackPlanRoute` / `WideTrackApplyRoute` / `WideTrackErase`; console `widetrack route x0 y0
  x1 y1` / `widetrack erase x1 y1 x2 y2` do the same; tests `widetrack_draw_routes`.
- **Crossings** (the user's `wtrack_nesw`): a straight may cross a perpendicular straight when both
  run right across one 2x2 block (`CrossBlock`); each piece knows its crossing block (`crossing`,
  `crossX/Y`, derived on every change) and draws its half of the tile. No switching: carts run
  straight through (and through each other: no blocking yet). Ending half across, or touching a
  curve, is still refused. Tests in `widetrack_draw_routes`.
- **T pieces need switches**: a three-way piece is a junction where a cart picks a way; lines are
  single paths now. Tile names when it comes: `wtrack_nes`, `wtrack_esw`, `wtrack_nsw`, `wtrack_new`
  (the sides that connect, n-e-s-w order, as `rail_*`).
- **Defaults are the tile look now**: radius 1, car 3 x 2, bogies 1.5, gap 1.75 (`widetrack-loop`
  still passes; the spike's numbers below were measured with `--set wideCurveRadius 4 --set
  wideCarBogies 2 --set wideCarGap 1`). Saved since v129 (see below).

## Try it

```bash
make path
./build/bin/path --scenario widetrack-loop                       # GUI (TAB: dev sidebar > Entities > Wide track)
./build/bin/path --headless --scenario widetrack-loop --ticks 3000 --check   # stats + check
./build/bin/path --headless --scenario widetrack-loop --ticks 1500 --set wideCurveRadius 8 --set wideCarGap 0.5
./build/bin/path --scenario widetrack-loop --exec "set wideTrackEnvelope 1"  # the clearance a car needs
```

Console (on the viewed level): `widetrack loop x y w h`, `widetrack lay x y e|s|w|n 6R4L2`
(numbers = one-cell straights, R / L = a 90-degree curve), `widetrack cart line [cars]`,
`widetrack remove line`, `widetrack clear`, `widetrack list`.
Settings (sidebar group *Entities/Wide track*): `wideCartSpeed`, `wideCurveRadius`, `wideCarLength`,
`wideCarWidth`, `wideCarBogies`, `wideCarGap`, `wideTrackEnvelope`.

## What's built

| Piece | Where |
|---|---|
| Lines (pieces, polyline, cells), carts, shove | `src/entities/widetrack.c/.h` |
| Placeholder drawing: `WtDrawPiece`, `WtDrawCar` are the two places tiles go | `src/render/widetrack_draw.c` |
| Console `widetrack` | `src/ui/commands.c` |
| Scenario `widetrack-loop` (loop + 2-car cart, S-bend line + 1-car cart going back and forth, 12 movers crossing) | `src/core/scenarios.c`, in `scenarios-check` |
| Tests: cells of straights and curves, positions along a loop, bodies on cells, coupling, running, save round trips (riders on a seat ride on after a load) | `tests/test_widetrack.c` |
| Scenario `widetrack-haul` (haulers ride with their load) | `src/core/scenarios.c`, in `scenarios-check` |
| Scenario `widetrack-build` (builders ride: haul-to-blueprint, no job is told) | `src/core/scenarios.c`, in `scenarios-check` |
| Scenario `widetrack-lunch` (hungry movers ride to the food) | `src/core/scenarios.c`, in `scenarios-check` |

Cleared with every new grid (`InitGrid...`), scenario reset and game start. **Saved (v129,
2026-11-30)**: `WideTrackSave`/`WideTrackLoad` after the mechanisms: the wide track settings
(speed, car shape, curve radius, choice/haul toggles), each line as its start vertex, heading and
pieces (laid again on load: polyline, footprint and crossings are derived), carts and stops raw
(lines go back into their own slots), one record per mover on a ride (or that gave one up).
Checked: `widetrack-haul` saved at tick 3000, loaded and run on: haulers board and ride.

## The model

- **Centre line on cell corners** (grid vertices). A straight between two vertices covers exactly
  the two cells either side of it; a 90-degree curve is a quarter circle about a vertex, so its
  ends land on vertices again and the next piece starts there. A centre line through cell centres
  would cover 1 + 2 halves (3 cells) or need a "which side" flag on every piece.
- **Pieces → one polyline per line**, points 0.25 cell apart on curves, with arc length. A cart is a
  distance `s` along it (the same idea as the road segments in `cars-experiment`), so curves,
  coupling and reversing are arithmetic on `s`; no cell stepping.
- **A car sits on two bogies** on the line; its body is the chord between them.
- **Track cells** = cells whose centre is within 1 cell of the centre line. The walkability doesn't change:
  people cross freely, a cart moves anyone inside its body (grown by 0.25) sideways out of it.

## What the spike shows

Defaults: radius 4, car 3 x 2 cells, bogies 2 apart, loop 30 x 16.

1. **Cells per curve** (one quarter): radius 2: 7, 3: 10, 4: 12, 6: 19, 8: 25. At 45 degrees the band
   is a 2x2 block, so a curve tile is a ring inside an (R+1) x (R+1) block.
2. **Two footprints, not one.** On a straight the body covers exactly the 2 track cells. Round the
   loop one car touches **232 cells, 64 outside the 168 track cells**, but covers the centre of only
   **8** of them (2 per curve, inside, mid-curve: the chord cutting in). The rest are corners clipping
   cells, and they gather **where a straight meets a curve**: one bogie still on the straight, one on
   the arc, the body yaws early and its corners leave both bands. Bigger radii don't help (radius 8:
   84 touched, 8 covered): longer curves, more cells at odd angles. A car 1.8 wide: 24 touched, 0 covered.
   So: track cells (2 wide) for drawing, building and "on the track"; a clearance envelope (about 3
   wide round curve ends, cached per line in `WideTrackEnvelope`) for blocking, crossings and building
   next to the track.
3. **Coupling gap depends on the radius.** 3-long cars with 0.5 gap overlap on radius 4 and 6 (inner
   corners meet), 1.0 is clear; 0.5 is clear from radius 8. 2-long cars with 0.5 overlap on radius 4.
   Default gap is now 1.0.
4. **Polyline accuracy is no issue**: chords every 0.25 cell lose < 0.05 cell per loop.
5. **The square shove works** for crossing people (12 wanderers, no one stuck). It first set a
   mover at the body's edge in one tick (jumps of up to 1.3 cells, across the car if the near side
   was a wall); now it slides them (8 cells/s, see "Where we are"). Left: a mover walking straight
   back into a cart keeps being slid out (jostle). Carts should stop for or hit people, and walkers
   wait for a passing cart; later.

## Open questions

- **Car width**: 2.0 (exactly the track, corners clip) or ~1.8 (clean envelope, looks narrower)?
- **Curve ends**: an easement piece (a short gentler bend before the 90) would cut the corner swing;
  or accept a 3-wide clearance at curve ends.
- **Which radii**: each radius is its own tile set. The user's tiles use radius 1 (one 2x2 tile per
  corner). Keep the smooth bigger radii next to it (as placeholder arcs or their own tiles), or
  drop them?
- **Car size** at radius 1: 2x2 (needs gap ~1.75) or 3x2 (gap ~2)? The ring fits a 2x2.
- **Diagonals**: a 45-degree straight between vertices (1,1) apart fits this model; it covers a
  3-cell staircase per step, and needs 45-degree curve pieces. The user sketched these (straight
  into diagonal, a diagonal run): the next track piece after the corners.
- **Switches**: a straight and a curve leaving one vertex; their bands overlap for several cells,
  so a switch reserves an area; its state as a mechanism target (`MechWrite` 0/1 like a valve).
- **Slopes**: a ramp piece 2 wide and several cells long; carts change `z` along it.
- **People**: shove, stop for them, or hit them? Track cost for walkers (`nav.h` extra cost) so they
  cross at crossings; level-crossing gates as doors driven by a plate or lever.
- **Wide and 1-wide crossing** each other; two wide lines crossing.

## Next phases

1. **Look**: the user's tiles (radius-1 corner + straight) drawn in `WtDrawPiece`; then a cart
   sprite in `WtDrawCar`; decide car size; then 45-degree diagonals (model + tiles).
2. ~~Save~~ (done, v129). Stations and freight carried over from
   1-wide (platform along a straight; cargo stockpiles), coupled cars on open lines.
3. **Switches** (mechanism targets), several carts per line with block reservation, level crossings.
4. **Building**: track pieces as blueprints with materials and a build job, play HUD tool.
5. **Slopes, diagonals**, carts stopping for / hitting people, animal-drawn or pushed carts.

## Radius 1: tight corners as 16x16 tiles (2026-11-29)

The user's sketches (`worksheet8x8.ase`, not sliced yet) use the tightest corner: the centre line
turns about a cell corner at radius 1, so one corner fills exactly one 2x2 block = one 16x16 tile,
and four corners make the smallest ring (4x4 cells). `wideCurveRadius` now goes down to 1; at 1 a
corner's footprint is the whole 2x2 block (the arc only clips its outer cell, the tile covers it).
Sketches also have 45-degree diagonals and straight-to-diagonal pieces: not in the track model yet.

`widetrack-loop` at radius 1, 3000 ticks (envelope = cells a car touches outside the track):

| car | bogies | gap | centre-covered overhang | coupled cars overlapping |
|---|---|---|---|---|
| 3x2 (radius 4, before) | 2 | 1 | 8 cells | 0 ticks |
| 3x2 | 2 | 1 / 2 | 0 | 70 / 0 |
| 2x2 | 1 | 1 / 1.5 / 1.75 | 0 | 70 / 4 / 0 |

So radius 1 never covers a cell centre outside the track (radius 4 did), but coupled cars need a
gap of about 1.75 (2x2) or 2 (3x2) on these corners, or their inner corners touch.
