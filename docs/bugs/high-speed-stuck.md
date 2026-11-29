# Movers Stuck at High Game Speed

**Status: MOSTLY FIXED 2026-11-29** (reproduced headless and two causes fixed 2026-11-25; the rest 2026-11-29, see "Fixed (2026-11-29)"; left: a repath that never comes, "Still open")

## Description

At game speed 100, movers get stuck - they appear yellow and not pathing. When game speed is changed, they can find their goal again.

## Reproduce

At speed N every tick moves the sim N ticks' worth (`gameDeltaTime = tickDt * gameSpeed`,
`src/core/time.c:38`; movers use it, `src/entities/mover.c` `UpdateMovers`). Headless runs take
the same path with `--set speed N`:

```bash
./build/bin/path --headless --scenario world --set speed 100 --ticks 3000 --check
for s in 1 2 3 4 5 6; do ./build/bin/path --headless --scenario world --seed $s --set speed 100 --ticks 3000 --check; done
```

Use a scenario: `--game survival` / `--game island` reset the speed to 1 at game start
(`InitTime()` runs after `--set`). Fair comparisons need the same game time: 3000 ticks at
speed 30 = 90000 ticks at speed 1 (25 game days: winter ice forms and thaws).

## Fixed (2026-11-25, `UpdateMovers`, the "mover in a non-walkable cell" branch)

1. **Stepping down onto a ramp fell through into the wall handling.** A mover in open air
   above a ramp is lowered onto it, but the code then ran the "blocked structure" push with
   the old level: it pushed the mover one cell sideways (a pop, at any speed), or removed it
   as "stuck in blocked cell with no escape" when no neighbour at that level was walkable
   (air over a valley). Now the push is skipped after the step down.
2. **A ramp's exit over thawed ice was treated as a platform.** The cell next to a lake that
   a ramp leads up to counted as a ramp exit even with water (no ice any more) below it, so
   the mover neither fell nor was pushed, and was removed. Now an exit counts only on solid
   ground; otherwise the mover falls in and wades out.

`--scenario world`, 3000 ticks, movers removed ("deactivated: stuck in blocked cell"):

| | speed 1 | 10 | 30 | 100 | 100, seeds 1-6 |
|---|---|---|---|---|---|
| before | 0 | 0 | 5 | 14 | - |
| after | 0 | 0 | 0 | 0 | 0 |

`doorway` and `hubs` at speed 100 failed (a mover in a wall) and pass now. `make test` and
`make scenarios-check` (speed 1) unchanged.

## Fixed (2026-11-29)

Measured with `--scenario world`, 3000 ticks, `--check`, seeds 1-12 at speeds 10, 30 and 100
(36 runs; the "before" binary built from the same commit). Headless now names each mover it
counts (`Mover N in a non-walkable cell ...`, `Mover N stuck ...`), `--trace-mover` prints z
with decimals, and the cell description says "Not walkable" / "Not walkable: too deep".

| 36 runs | before | after |
|---|---|---|
| movers in a wall or in the air | 5 | 0 |
| movers removed ("trapped in wall") | 4 | 0 |
| movers stuck (no progress > 2 s) | 2 | 1 |
| movers in water too deep to walk (wading or waiting) | (counted above) | 1 |
| checks failed | 5 | 1 |
| arrivals | 92109 | 92040 |

Speed 1, seeds 1-6: identical (1571 arrivals both, nothing stuck). `make test`, `make
scenarios-check` pass. `tests/test_high_speed.c` "high_speed_terrain": 7 cases, all failing on
the old code.

What it was (all in `src/entities/mover.c` unless said):

1. **An exit two ramps lead to.** Reaching the top of a ramp asked `FindRampPointingTo`, which
   returns the *first* ramp pointing at the exit; when that was the other ramp the climb was not
   seen as one and the mover was snapped into the ground under the exit. Not speed-bound, but
   at speed 1 a mover has already risen by the time it is that close. Now `RampAtPointsTo`
   (`cell_defs.h`) asks "does the ramp I'm on point there".
2. **Long steps and big snaps crossed cells.** One tick moves a mover 2-11 cells at 30-100x, and
   the arrival radius (speed x dt, ~10 cells at 100x) snapped it onto the waypoint; only the end
   cell was checked. Paths planned over ice that thawed since, or round a tree that grew, were
   followed straight across. `MoverMoveBlocked` walks the move in half cells: a step ends in the
   first cell it can't stand on (the end-cell handling then meets it as at speed 1: slide along
   a wall, step into a gap and fall), and a waypoint behind such a cell is not "arrived".
3. **The arrival radius was shorter than the step.** It used the base speed; on a fast path
   (250 px/s against 200) a mover 101 px from a waypoint stepped 125 px, past it into a cell it
   couldn't stand on, was refused, and stood repathing to the same waypoint for good. It now
   uses the larger of the two.
4. **Ramp climbing let any step through.** While on the ramp to the target, any step was allowed
   (a sideways push off a wide ramp went into the wall beside the exit); and any cell some ramp
   points to counted as an exit, even one under solid ground. Now: on the ramp toward the
   target or onto it, and an exit only with ground to stand on above it.
5. **Water.** A mover in the air over deep water couldn't fall (deep water is not walkable) and
   hung there: it now falls in (`TryFallToGround`). Wading searched one level only: it now
   follows a ramp up even when its top is flooded too, and clambers onto a natural bank one
   level up when there is no other way out. Frozen in (the water froze round it): it climbs up
   through the ice onto its top. And a mover in water with no way out seen waits (water moves:
   a pond sloshing round the 3/4 depth line shows a way out a tick later) instead of being
   removed as walled in.

Sub-stepping the whole movement (tried 2026-11-25, dropped: more removals) was not needed: the
step and the snap check the cells they cross instead, and nothing else changes per tick.

`--check` counts movers in water too deep to walk separately and doesn't fail on them (a basin
that flooded round them is the world, not a movement bug; they used to be removed, which the
check never saw).

## Still open

- **A repath that never comes.** Speed 10, seed 7, mover 85: a tree grew into its straight
  path; it stopped at the branch as at speed 1, then stood on its ramp for 1000+ ticks with
  `needsRepath` and no path, each new goal (every ~90 ticks) giving none, though walkable ground
  is next to it. Probably not speed-bound; look at why the repath fails there (the ramp at
  65,221,7 points at air: an invalid ramp the graph may not connect).
- **Only swimmers swim.** Trait Swimmer (2026-11-29, rolled like the other traits, ~10% of
  movers): in water too deep to stand in, a swimmer floats up to the top of the water and swims
  to the nearest way out (dry ground, a ramp, a bank); one falling in lands on the water. The
  rest wade along the bottom or wait until the water drops or freezes. Getting out only: routes
  are not planned across water (that would need a per-mover walkability in `nav/`). After it,
  the 36 runs: nothing stuck, in water or in walls (the new roll also changed every seed's
  traits, so part of that is a different run). Tests: `test_mover` "swimming".
