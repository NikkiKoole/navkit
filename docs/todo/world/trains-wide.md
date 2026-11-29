# 2-wide track and carts (spike)

> Status: spike (2026-11-29). Branch `cursor/widetrack-spike-06c2`. Not saved, dev only.
> Next to the 1-wide track of `trains.md`, which stays as the minecart gauge (trains, subway,
> freight untouched). Placeholder drawing: no tiles yet.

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
| Tests: cells of straights and curves, positions along a loop, bodies on cells, coupling, running, not saved | `tests/test_widetrack.c` |

Cleared with every new grid (`InitGrid...`), scenario reset, game start and load: nothing reaches a save.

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
5. **The square shove works** for crossing people (~900 shoves in 3000 ticks with 12 wanderers, no one
   stuck), but it teleports them: fine for a spike, not for a game where carts should stop or hit.

## Open questions

- **Car width**: 2.0 (exactly the track, corners clip) or ~1.8 (clean envelope, looks narrower)?
- **Curve ends**: an easement piece (a short gentler bend before the 90) would cut the corner swing;
  or accept a 3-wide clearance at curve ends.
- **Which radii**: each radius is its own tile set. Fix two (e.g. 4 and 8)?
- **Diagonals**: a 45-degree straight between vertices (1,1) apart fits this model; it covers a
  3-cell staircase per step, and needs 45-degree curve pieces.
- **Switches**: a straight and a curve leaving one vertex; their bands overlap for several cells,
  so a switch reserves an area; its state as a mechanism target (`MechWrite` 0/1 like a valve).
- **Slopes**: a ramp piece 2 wide and several cells long; carts change `z` along it.
- **People**: shove, stop for them, or hit them? Track cost for walkers (`nav.h` extra cost) so they
  cross at crossings; level-crossing gates as doors driven by a plate or lever.
- **Wide and 1-wide crossing** each other; two wide lines crossing.

## Next phases

1. **Look**: tiles for straight + one curve radius, cart sprite; decide car width and radii.
2. **Save** (version bump, lines as pieces, carts as line + s), stations and freight carried over from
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
