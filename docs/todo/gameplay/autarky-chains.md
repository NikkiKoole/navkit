# Autarky chains: burgers, cola and clothing from your own land

Status: **partial** (written 2026-12-04; livestock, pens, calmer breeding and milk built the same day; cola in Town: brewery, beet farm and bottles 2026-12-26; the glass kiln and its peat and sand pits the same day (v144); wooden kegs and cups, a woodlot and a woodshop, draft at the diner the same day (v145); clothes that wear out, a flax farm and a tailor the same day (v146): burgers, cola and clothing all close in Town).

The user asked: how far are we from a 20th-century bio-industry autarky that grows its own
hamburgers, cola and simple clothing? This doc says what closes today, what's missing, and a
proposed order. Rules for adding items: `../../vision/autarky.md` (every item needs a source,
a sink, and feeds a loop). The destination picture it serves: `../endgame-village-vision.md`
(a 20th-century village, "not industrial": worth settling against the factory-scale question below).

## Where we are (2026-12-04)

Checked against the recipe tables (`src/entities/workshops.c`), crops (`src/simulation/farming.c`),
harvest yields (`src/entities/jobs.c` ~3498), butchering (`src/entities/butchering.c`) and animals
(`src/entities/animals.c`). "Closed" means the recipes and jobs exist end to end; not yet checked
that a colony keeps a chain running over many days.

| product | chain today | closed? |
|---|---|---|
| **Bread** | wheat field (till, plant, water, harvest, seed back) -> quern -> flour -> stove -> bread. Town runs it by itself: farm -> mill -> bakery -> market (`src/entities/town.c`, batch recipes "Mill Flour", "Bake Loaves") | yes |
| **"Hamburger"** | sandwich = bread + cooked meat (counter). Meat: hunt a wild grazer (`JOBTYPE_HUNT`) -> butcher (3 raw meat + 1 hide) -> stove. `ITEM_BURGER` exists only as City 1999 shop stock | half: meat is hunted, not farmed. Wild grazers respawn at the map edge (`animals.c` ~1037, z 1 only); no breeding, pens, livestock |
| **Cola** | `ITEM_SODA` / `ITEM_EMPTY_CAN` exist only as City 1999 shop stock and trash. Real drinks: herbal tea, berry juice, boiled water | no: no sugar crop, no syrup or fizz, no bottles or cans made. **Since 2026-12-26 (v143): yes in Town**, see "Brewery, sugar beet and the bottle loop"; the bottles themselves from the town's own sand and peat since v144 ("Glass kiln, peat and sand pits") |
| **Simple clothing** | flax field -> flax fibre (+ seed) -> loom -> linen -> tailor -> flax tunic; grass -> cloth -> grass tunic; hide -> tanning rack -> leather -> vest / coat. Workers dress (`JOBTYPE_EQUIP_CLOTHING`) | yes, field to body. But clothes never wear out: no lasting demand. **Since 2026-12-26 (v146): they wear out, and in Town a flax farm and a tailor keep the town dressed**, see "Clothes wear, a flax farm and a tailor" |

## What's missing

1. **Livestock** (biggest gap). Animals that breed, pens to keep them (fences / gates; doors
   already stop animals), feed from your own fields or grazing, slaughter on order. Closes the
   burger, gives hides (leather), manure (the compost / fertilise step exists), and needs feed
   crops: ties farm and animals into one loop.
2. **Wear and tear.** Clothes and tools wear out (tools have quality, `tool_quality.c`, but no
   wear), so chains keep running instead of finishing once. Built since: shoes (v142), bottles
   break, cups and kegs wear (v144-v145), clothes (v146). Tools still don't.
3. **Cola.** A sugar crop (sugar beet suits a Dutch setting), press / boil -> syrup, a fizz step
   (or start without: lemonade), a container: glass bottles from the kiln (`ITEM_GLASS` exists),
   rinsed and reused; City 1999's bottle machine is the return end.
4. **Scale, the "industry".** Today one worker crafts one batch. Belts, levers, pipes exist; nothing
   drives a machine (no engine, waterwheel, power) and no workshop runs itself. Town's batch
   recipes are the first hint.
5. **Small ones:** a real burger (patty + bun) as its own recipe; keeping food cold (food spoils,
   `IF_SPOILS`; there's no cooling).

## Livestock (investigated 2026-12-04)

**What it is:** a tame animal the colony owns. It lives in a pen or pasture, eats what you grow,
has young, and gives meat, hides, milk / eggs and manure. Field -> animal -> kitchen -> compost ->
field: one loop.

**Already in the repo:**
- Wild grazers and predators (`src/entities/animals.c`): steering + flocking (no A*), avoid walls.
- Grazing eats vegetation and grass grows back (`groundwear.c`): an overstocked pen is grazed bare
  by itself, so carrying capacity emerges from the sim.
- Closed doors stop animals (`AnimalCellBlocked`), movers open them: already "a gate animals
  can't open and people can".
- Hunting (`markedForHunt`, `JOBTYPE_HUNT`) -> carcass -> butcher (3 raw meat + 1 hide).
- Per-species butcher yield table stubbed in `butchering.c`, keyed by carcass material.
- Straw and dried grass (hay) exist; the compost pile takes compostables.
- Animals saved (v42+), selectable, described, drawn.
- Design notes: `../../done/animals.md` (2-cell cows, 1-cell chickens, per-species movement:
  cows can't climb ladders), `../world/infrastructure.md` ("gates and fences for animals").

**Missing:**
- Species (only grazer / predator); tame / owned animals (all are wild, flee, respawn at the edge,
  on z 1 only).
- Animal hunger, age, death (other than being killed); breeding.
- Fences / pens; doors movers open stay open, so animals walk out.
- Milk, eggs, wool and the jobs to collect them; straw from the wheat harvest (only Town spawns it).
- `MAX_ANIMALS` is 256.

**First version (proposed):**
1. **A tame cow**: species + tame flag; tame animals don't flee, don't count for wild respawn.
2. **A pen**: a fence that blocks animals; a gate that closes behind people (or a door with a
   close-behind rule); the pen as a place (`places.c`) so the colony owns what's in it.
3. **Hunger**: grass in the pen or hay from a trough; fed animals calve now and then, unfed ones
   thin out and die.
4. **Slaughter by order**: a worker walks up (no chase), yields from the species table.

Then milk (clay pot), eggs (chickens), manure -> compost; then straw from the wheat harvest as
winter feed. Estimate for 1-4: a few sessions; the gate is the trickiest (movers leave doors open).

## Livestock: built (2026-12-04, slice 1, save v130)

- **Cows** (`SPECIES_COW`): tame animals the colony owns. `AnimalLife` beside `Animal` (species,
  tame, fullness, starve hours, age, breed timer), saved as its own block after the animals (v130;
  older saves: every animal wild). `SpawnLivestockAt`, `MakeLivestock`, console `animal cow [n]`.
- **Hunger**: fullness empties in `livestockHungerHours` (24); a bite of grass gives 0.2; empty for
  `livestockStarveHours` (72) and it dies (carcass). Full cows stop grazing.
- **Young**: a fed (60%+) grown cow with another grown cow within 6 cells has a calf every
  `livestockBreedDays` (6); calves grow up in 4 days.
- **Tame**: doesn't flee people or a hunter coming for it; not counted by the wild respawn.
- **Slaughter**: mark it like a hunt; the worker walks up (no stones) and kills it -> carcass ->
  butcher.
- **Grass that grows back** (`GrazeGround`, groundwear.c): a bite lowers the grass a level and sets
  ground wear so it regrows after `grazeRegrowHours` (48) per level (seasons, dry soil apply).
  Worn non-dirt soils recover too now.
- **Fixed on the way** (wild grazers too): grazers read grass on their own cell, but it lives on
  the ground cell below (z - 1): on island / field maps they never grazed. The grass scan took the
  first tallest cell (all walked into the top-left corner) and grass behind walls (penned cows
  starved pushing into the wall): now taller + nearer + random ties, in sight first. Animals
  trampled their cell every tick even standing still (a resting herd wore its pasture to dirt):
  now only while moving, as movers.
- **Scenario `pasture`**: three walled pens. The roomy one booms and busts on its own (2 -> 8 cows,
  grass grazed bare, starving down to 4, grass back, calves again: carrying capacity emerges); the
  overstocked one dies out, its grass returns ~2 weeks later; a worker slaughters a marked cow.
  `--check` (in scenarios-check): slaughtered without stones; from 15 days also grew / starved.

## Pens and gates (built 2026-12-04, save v131)

- **Pen = railings.** `CELL_RAILING` already stopped animals (it blocks walking); no fence type needed.
- **Gate** (`CELL_GATE`, recipe "Gate" in the Door tool's choices: 3 sticks or 3 planks, placed
  like a door, beside a railing or wall): walkable for people, a wall to animals
  (`AnimalCellBlocked`; also the grass scan and target checks, so a cow doesn't aim at grass
  beyond a gate). No open / shut state: people "shut it behind them", a pen never leaks. Not
  solid: a floor under it stays. Drawn with the rail tiles: the straight rail turned across the
  gap, tinted warmer than its railing (`GateSpriteAt`); railings join up to gates.
- **Scenario `pengate`**: a 10x10 railing pen with a gate west and east, on the only way across
  the map; 5 people wander (endless mode) through it, 4 cows inside, one marked. 20 game days: no
  cow ever out, ~2000 gate passings, the marked cow slaughtered by a worker who walked in.
  `--check`: no escape; after a game minute also passings and the slaughter.
- **Seen**: the 10x10 pen with a path through it booms to 6 cows and the herd then starves out
  together (all within 3 game hours). Same boom-bust as `pasture`, harsher on a small pen:
  breeding doesn't look at how much grass is left. Worth a calmer rule (breed only when the
  grass around is plenty, or hay) before players see it.

## Calmer breeding (built 2026-12-04, save v132)

- A cow has young only when the grass in sight within 8 cells (levels: short 1 .. taller 4, open
  cells, line clear, so not past a railing) is at least `livestockBreedGrass` (60) per head of the
  herd in that square, one more included (`LivestockGrassForYoung`, animals.c); else it looks again
  in 12 game hours. The describe line says so ("Too little grass for young (120, wants 300 for 5)").
  Saved after the other livestock settings (v132); older saves get 0 = as before.
- `pasture`, 125 game days: the roomy pen (14x14, 2 cows) grows to 4 and stays there, ~90% full,
  grass ~160 of 588 (before: boom to 8, grass bare for 80 days, the herd dead on day 93).
- **Still seen:** a pen that starts with more than its grass feeds empties all the same: pen 2 of
  `pasture` (8x8, 2 cows + a worker walking) loses one cow on day 17; `pengate` (10x10, 3 cows,
  ~53000 people crossings trampling the grass) starves all three on day 7. No calves in either.
  Carrying capacity without traffic is roughly one cow per 40-50 cells; trampling lowers it a lot.
  The answers are hay (below) or slaughtering down; perhaps also faster regrowth
  (`grazeRegrowHours` 48) if pens feel too big.

## Milk (built 2026-12-04, save v133)

- **A cow gives milk after a calf**, for `livestockMilkDays` (10). While fed (over 30% full) its
  udder fills in `livestockUdderHours` (12). `AnimalLife.milkHours` / `udder`; `LivestockStartMilk`.
- **Milking** (`JOBTYPE_MILK`, phase P2h, any hauler): an empty clay pot to a cow with a full
  udder, 15 game minutes of milking, 4 `ITEM_MILK` into the pot, the pot back to a free stockpile
  slot. The cow is the job's (`reservedByHunter`, as a hunt; never a cow marked for slaughter)
  and stands still once the worker has the pot. Describe: "Milk ready", "Udder 40%", "Being milked".
- **Milk** is a drink (hydration 0.5, as juice) and spoils in 2 game days; thirsty people drink it
  from the pot. No cheese / butter yet.
- **Pots are the limit:** a cow waits until an empty pot comes back (milk is drunk out of it).
  `dairy`: 3 cows, 3 pots, 2 thirsty workers: ~6 milkings a day when pots are free.
- **Fixed on the way** (the water pot job too, they share the code now): the return slot was
  "reserved" by counting the pot as already in it, so a hauler could merge another pot into the
  one being carried; now a real slot reservation (`ReserveStockpileSlot`) on an empty slot. A
  stack of empty pots was carried and filled as one; now one pot is split off.
- **Scenario `dairy`** (in scenarios-check): `--check` after half a day: 3+ milkings, milk drunk,
  no cow out of the pen, state audit clean.
- **Next for dairy:** cheese or butter (keeps longer: a churn / press in a workshop), a milk
  stand-in for hay-fed winter cows, and a calf drinking from its mother (less milk for people).

**Building tool** (2026-12-04, user's call "their own thing, for now"): Build > Structure >
Fence (`ACTION_WORK_FENCE`, key n): railing or gate; the wall and door tools no longer list them.
Survival / island offer it with sticks or planks.

## Hay and the trough (built 2026-12-05, save v134)

- **Trough** (`FURNITURE_TROUGH`, recipe "Trough" in Furniture: 2 planks or 2 logs; survival /
  island offer it with logs or planks): holds 20 bites of hay (`furnitureFeed[]`, saved after the
  furniture fuel). Walked round; hover says "Trough: hay for 12 of 20 bites".
- **Filling it** is the barrel's refuel job (`JOBTYPE_REFUEL`): a trough under half full gets
  fodder instead of fuel: dried grass or straw (`ItemIsFodder`), 4 bites an item.
- **Cows** (tame, hungry) go to a trough with hay when no grass is in reach or when under 30% full,
  stand by it and eat a bite at a time (`LivestockTroughFor`, `AnimalAtTrough`, animals.c).
  Grass first otherwise. Hay doesn't count for young (breeding still looks at grass only).
- **Scenario `hay`** (in scenarios-check): a bare pen, 3 cows, a trough, 40 dried grass outside, one
  worker. 6 game days: all 3 alive, ~92% full, 118 bites from the trough, 8 dried grass left
  (without hay they starve in about 4 days). `--check`: bites within half a day, nobody dies or
  gets out.
- **Not yet:** making hay at scale (today: gather grass -> drying rack -> dried grass, or Town's
  straw), a hay barn / stack, seasons in a scenario (winter: no regrowth, cows live on hay).

**Next**: Town's pasture (lens: Town, hamburgerland), cheese / butter, butcher yields per
species, cow / calf look. Plan below.

## Sexes (built 2026-12-12, save v135)

- `AnimalLife.male` (one of its pad bytes: no layout change). A grown cow has a calf only with a
  grown bull of her kind within 6 cells (and the grass rule above); bulls give no milk. Calves are
  bull or cow at random; spawned adults are cows unless set (`LivestockSetMale`). Console
  `animal bull`. Names: Cow / Bull / Calf. Older saves: every other grown tame animal that isn't
  giving milk becomes a bull, so their herds still calve.
- Stand-in look: cows light, bulls dark brown, calves drawn small.
- `pasture` (a bull in every pen of two or more): the roomy pen (a cow and a bull) grows to 5 and
  holds there for 500+ days, ~85% full, grass grazed as it grows (~20). One more than before:
  two cows check the grass rule in the same hour and both calve. Nobody starves.
- Test: `test_butchering` "livestock_sexes".

## Town pasture lot (built 2026-12-12, step 1 of the plan below, save v136)

- `LOT_PASTURE` (town.c `TownFurnishPasture`; tool Pasture next to Farm, key p; console
  `town pasture x1 y1 x2 y2`; at least 7x7). The whole lot is grass in a railing ring, a gate in
  the middle of the road side; just inside it a trough, a tap and a 2-cell hay store (dried grass,
  straw). Starts with a herd: a bull, then cows, one head per `townPastureCellsPerCow` (50) grass
  cells, two at least. Herders are its workers, one per six head. The inspector: herd (cows, bulls,
  calves; "No bull: no calves"), grass cells, trough, hay store (`TownHerdOf`).
- Three things killed the first herds, all fixed or parked:
  - **Drought**: town weather is off (no rain), so the soil went parched and drought wore the
    grass to dirt in days. Pastures are kept wet like the farms (`townIrrigation`).
  - **Wolves**: wild animals respawn at the map edge; predators hunted the herd through the
    railings (scared cows don't eat). The town game now turns wild animal respawn off.
  - **Winter**: a town year is 28 days; grass hardly grows back from mid-autumn into winter, and a
    herd of 6 on 208 cells eats it bare and starves around day 18. Fixed by step 2 (hay, below).
- Scenario `townpasture` (in scenarios-check; grass grows all year in it): a 18x15 pasture and
  a home for two. 120 days: 4 head grow to 5 and hold, ~90% full, none out, a herder hired.
- Debug: headless `--describe-animal N|all`.

## Hay for the pasture's winter (built 2026-12-13, step 2 of the plan below)

- The hay store sits in the front row inside the railings, either side of the tap and trough,
  sized to the herd the spring grass grows it to: 2 cells (20 straw) a head, one head per ~35
  grass cells (an 18x14 pasture: 10 cells, 100 straw; a cow eats ~5 bites a day, a straw is 4: 20
  straw is ~16 days on hay alone). The first version filled the whole front row: 180 straw for 2
  cows on a long narrow lot (the user's screenshot). Pastures drawn before keep their store.
- A town farm's wheat harvest leaves `townHayStraw` (2) straw on top of the compost straw while
  the pastures' hay stores have room (`TownHayRoom`: their room minus the fodder in pastures and
  the straw lying in farms past what their compost piles keep). Haulers carry it over; the trough
  is topped up from it by the refuel job (herders on shift, anyone off shift).
- A pasture's hay is the herd's: no workshop off the pasture takes fodder lying in it
  (`TownWorkshopMayTake`, asked by `WorkshopTakesInputFrom`). Without it the farm's compost pile
  emptied the hay store before winter (123 -> 25 straw from day 10 to day 24).
- The split is not a hard one: haulers also carry spare compost straw to the hay stores, so
  `townHayStraw 0` still fills them, only slower (94 against 133 by day 25 in `townhay`). The
  compost piles still get theirs: a farm keeps two heaps' worth lying and refills it.
- Scenario `townhay` (in scenarios-check, 3000 ticks): mid-autumn, a grazed-down pasture next to a
  farm with ripe wheat. 45000 ticks (to spring, day 29): 4 head the whole way, ~90% full, 299
  bites from the trough, 88 straw left.
- Starter town + an 18x14 pasture on the street (`--game town --set townStarter 6 --exec "town
  pasture 33 49 50 62"`): 3 head through the first winter into spring (day 29). Hay store 123
  (day 10), 116 (day 18), 99 (day 24), 83 (day 29); compost loads spread as before (126 by day 18).
- **Why the town's grass went bare (fixed):** trampling. A moving animal added wear every tick,
  grass grows back per game hour, and animals walk at a pace per game hour: on the town's 360 s
  day a cow spends 6x the ticks on each cell it crosses than on the 60 s day the pasture balance
  was set on. Same pasture, same 5 game days: 157 grass cells on a 60 s day, 50 on a 360 s day.
  Animals now trample with a chance of 60 / dayLength per tick (`AnimalTrample`): 163 on 360 s.
  Movers have the same thing (paths wear in 6x faster per cell crossed on a 360 s day); left as is,
  every game's paths are tuned on it.
- Starter town + the 18x14 pasture after the fix, one year:

  | day | season | herd | grass (of 192) | hay store |
  |---|---|---|---|---|
  | 7 | spring | 3 + 2 calves | 161 | 81 |
  | 14 | summer | 5 | 67 | 81 |
  | 21 | autumn | 5 | 1 | 65 |
  | 29 | spring | 5 | 21, growing back | 38 |

  Grass feeds the herd in spring and early summer (it calves to 5), the grass fades out through
  summer into autumn (growth is lowest mid-autumn) and the herd lives on hay from about day 14 to
  the next spring; the autumn harvests top the store up. Bread, imports and compost as before.
  The calves both happened to be bulls (3 bulls, 2 cows): culling (step 3) has work to do.

## Town butcher and culling (built 2026-12-13, step 3 of the plan below, save v137)

- User's call (2026-12-13): culling is automatic ("the whole town should run without me but
  designating places"), steered like a "do until" bill, with a way to never kill too many.
- `LOT_BUTCHER` (tool Butcher in the town's build group, key u; console `town butcher x1 y1 x2
  y2`): butcher blocks and stoves along the back wall (Butcher Cow, Butcher Carcass forever; Cook
  Meat until `townMeatTarget`), a carcass store left of the door (priority 7), a meat store right
  of it (cooked and raw meat, hides), a tap. One worker: on shift a worker stays on the lot and a
  butcher has work only now and then; with two, both sat idle and the town lost the hands (211
  harvests by day 21 instead of ~320).
- `ITEM_COW_CARCASS`: a grown tame cow or bull killed leaves one (`KillAnimal`); the butcher gets
  8 raw meat and a hide (`GetButcherYieldFor`; other carcasses 3 meat, a hide).
- Culling (`TownCull`, each housekeeping pass, only while the town has a butcher): while the town
  holds less meat than `townMeatTarget` (24; raw and cooked, a cow carcass counts 8, an animal
  already marked 8), a pasture whose herd is over its keep gets one animal marked for slaughter
  at a time: a spare bull first (one bull per ~6 cows is kept; already once the herd is at its
  keep: he eats what a cow would calve on), then the oldest cow (only past the keep). Never a
  calf, never a cow giving milk (she has a calf), never under a bull and two cows. Anyone free
  (a herder on shift, anyone off shift) does the hunt job; haulers bring the carcass over.
- A pasture's keep: a bit under what its grass feeds (one head per ~45 grass cells; the grass
  feeds one per ~35), or the player's number. At the grass's own number the herd never got past
  it (cows stop calving when the grass is short): a year in the starter town ran at 5 head, keep 5,
  nothing culled, no calves after spring. The player's number: Keep + / - on the pasture's panel, console `town keep LOT N` (0 = from the
  grass). Saved per lot (v137, after the town section). The panel shows keep, how many are
  marked, and why nothing is culled (no butcher / the town has its meat).
- A fodder rule fix: a pasture's hay is the herd's, but a carcass in the pasture may go to the
  butcher (`TownWorkshopMayTake` now only guards fodder).
- **Fixed on the way (older than the butcher):** a craft that took fewer units than a stack on the
  ground held took the whole stack and deleted it: the butcher's 8 raw meat on the floor, picked up
  for a 1-meat Cook Meat, made 1 cooked meat (`CraftTakeUnits` in jobs.c splits off what the recipe
  needs; stockpile stacks already were split). Deliveries to passive workshops (compost) still
  take whole ground stacks: they count units.
- Scenario `townbutcher` (in scenarios-check): an 18x15 pasture keeping 4 holds 8 (3 bulls, 5
  cows), a butcher, two homes, meat target 40. The town marks the two spare bulls and the two
  oldest cows and stops at the keep: 1 bull, 3 cows. (With the first rules, keep 5 and target 24:
  6000 ticks gave 17 cooked meat, 7 raw, 3 hides.)
- Starter town + pasture (33,49-50,62) + butcher (33,66-39,72), one year: herd 3 + 2 calves (day
  7), the spare bull culled, then a cow when a calf took the herd past its keep: 2 culled, 16 meat,
  2 hides; 4 head (a bull, 3 cows) through winter, hay 88 left in spring. Harvests 243 by day 21
  (hay-only run: 323, but there 3 people had no job and here 2): the town economy is sensitive to
  free hands, and every workplace worker on shift stays on the lot.
- Until burgers (step 4) nobody eats the meat: it rots (cooked meat keeps 5 days; it lay by the
  stove instead of going to the meat store), culling starts again as it goes. Wanted: a cold store,
  and the diner to eat it.

## Town diner and burgers (built 2026-12-13, step 4 of the plan below, save v138)

- `LOT_DINER` (tool Diner, key d; console `town diner x1 y1 x2 y2`): counters along the back
  wall (Make Burger: a loaf and a cooked meat -> a burger, until `townBurgerTarget` 12), a
  chilled kitchen store left of the door (bread and cooked meat, priority 8, stacks of 5), a
  chilled burger shelf right of it (people pick a burger up, like bread at the supermarket),
  tables with chairs on the side walls, a tap. One cook.
- Rules that made it work:
  - **The kitchen isn't a larder** (`TownMayEat`): nobody eats from a diner's kitchen or from a
    butcher's lot (the town has no ownership places: before, every stockpile was free food).
  - **Kitchen first** (priority 8): at 7 the bread went to the pantries next door instead.
  - **Bread only while there is cooked meat** (`TownTick`): with none, 15 loaves waited and
    rotted while the bakery sent more (138 loaves wasted in a year); now the bread goes back out.
  - **Burgers on a plate** (game rule `burgerWrappers`, off in the town, restored by scenarios):
    City 1999's burger leaves a wrapper and leftovers; the town has no bins or garbage round.
  - Burgers are good food (`IsGoodFood`). `mealsEaten[]` counts meals per food (not saved);
    `town list` prints them.
- Balance on the way (the user: "a cow would give more meat"):
  - A cow carcass gives 40 meat (setting `cowMeat`). At 8, a town of 12 (~16 meals a day) with
    one pasture culling a cow every two weeks ate 8 burgers in a year.
  - The butcher's stores are chilled (fridges: spoiling at a quarter of the pace), its stove cooks
    4 at a time (Cook Meat Batch).
  - Butcher Cow takes 2.5 h (was 5): a town craft is dropped at the end of the shift and its
    progress lost, so a 5 h job never finished; the carcass rotted, went round between the block
    and the store, and counted as meat, so nothing more was culled. Rotten carcasses are now thrown
    out and not counted. (A general catch: a town craft longer than a shift never finishes.)
  - Culling counts carcasses and marked animals at their yield.
- Scenario `townburger` (in scenarios-check): a diner with 6 bread and 6 cooked meat in its kitchen,
  two homes, four hungry people: 6 burgers made, all eaten, the kitchen untouched, no litter.
- Starter town + pasture (33,49-50,62) + butcher (33,66-39,72) + diner (41,66-49,72), one year:

  | day | burgers eaten | bread meals | culled | meat in town | bread wasted |
  |---|---|---|---|---|---|
  | 10 | 10 | 147 | 1 | 29 | 0 |
  | 20 | 60 | 248 | 2 | 2 | 49 |
  | 29 | 65 | 394 | 2 | 0 | 49 |

  Burgers are ~1 meal in 7. One 18x14 pasture gives ~2 cows a year (the herd calves in spring,
  holds at its keep of 4 through the rest): more burgers want more or bigger pastures.
- Food waste (2026-12-13, after the user's "conserve food better"): each lot counts the rotten
  food thrown out on it (`townLotWasted`, describe "Rotted here: N", event log names the lot).
  The 49 loaves were 33 on the supermarket's shelves and 14 in the diner's kitchen. Fixes:
  - **Baking to demand**: the bakeries bake up to `townBreadDays` (2) days of what the town used
    lately (loaves eaten + burgers, a day's average), capped by Bread per home. The bakery
    describes its target. A plain town with this: 0 wasted, enough bread.
  - **Kitchen cells apart**: the kitchen shared one store for bread and meat; the bread filled
    every slot, the butcher's cooked meat never fitted in, the loaves rotted waiting. The last
    kitchen cell is the meat's now.
  - **Town saves keep burgers on a plate** (`TownLoad` sets `burgerWrappers` from whether the save
    has town lots): loaded town saves left leftovers at the diner again.
  - Tried and reverted: the butcher cooking all its raw meat (32 rotted against 13: the chilled
    meat store holds 10 cooked, the rest lies by the stove).
  - A year now: 26 loaves wasted (was 49; supermarket 11, was 33), 76 burgers.
- **Bigger meat store and the smokehouse** (2026-12-13, save v139; the user picked both):
  - The butcher has a second chilled meat row behind the front stores (left of the door): 25
    meat instead of 10. Right of the door, the smokehouse's straw store.
  - `WORKSHOP_SMOKEHOUSE` (1x1, in the butcher's back row instead of a second block): Smoke Meat,
    4 raw meat + 2 straw -> 4 `ITEM_SMOKED_MEAT` (keeps 30 days; cooked 5), 2 h of work (a town
    craft must fit a shift). Up to `townSmokedTarget` (40), and only raw the stove won't use
    (`TownTick` suspends the bill unless raw > what cooking to `townMeatTarget` still needs).
    Culling doesn't count smoked meat: the herd stays at its keep.
  - Straw: the farms' compost piles used theirs and the pastures' is the herds', so the first
    smokehouse never smoked. Harvests send straw to the butcher's straw store while it has room
    (`TownSmokeStrawRoom`, like the hay), and no other workshop takes a butcher's straw.
  - The diner's counters have a second bill, Make Smoked Burger (bread + smoked meat), run when
    the first has no fresh meat; the kitchen's meat cell takes smoked meat.
  - Scenario `townsmoke` (scenarios-check): a butcher with 20 raw and straw, cooking target 0, a
    diner with bread only: 16 smoked, 6 smoked burgers. Scenarios now restore the town targets
    (meat, burgers, smoked): townbutcher's 200 leaked into later runs.
  - A year: 96 burgers (49 before), 18 meat rotted at the butcher (31). The diner served smoked
    burgers into the winter.
- Open: bread waste swings between runs of the same town (0, 26, 0, 42 loaves a year; 42 in late
  autumn, while the diner was busiest). Next ways to keep food longer: spoiling by temperature
  (cellars, winter), cheese with the dairy (step 5). Herd turnover is slow (no calves from summer
  on: the grass).

## Town dairy (built 2026-12-13, step 5 of the plan below, save v140)

- `LOT_DAIRY` (tool Dairy, key y; console `town dairy x1 y1 x2 y2`): a chilled pot shelf left of
  the door (the empty clay pots stacked on its first cell, the other cells free for full pots
  coming back), a counter at the back (Make Cheese: a pot's milk -> a wedge of `ITEM_CHEESE`,
  until `townCheeseTarget` 30), a chilled cheese shelf right of the door (people pick a wedge up),
  a tap. One worker.
- Milking: the existing `JOBTYPE_MILK` (a pot to a cow giving milk, the pot back to a slot). A
  dairy's worker on shift may work in the pastures (`TownJobAllowed`); off-shift people milk too.
  Cows give milk for `livestockMilkDays` (10) after a calf, the udder fills in 12 h: the town's
  milk comes in late spring and summer (the herd calves in spring). Cheese keeps 60 days.
- Rules: nobody drinks or eats from a dairy but its cheese (`TownMayEat`); the craft takes milk
  out of a pot (`FindItemInContainers`, existing). Cheese and smoked meat count as good food.
- Fixed on the way: the state audit counted only haul jobs on a stockpile slot; milk and
  water-pot jobs hold their pot's return slot too (false "leaked reservation").
- First try left the full pots in the pasture: with a pot on every shelf cell the job found no
  cell to bring it back to (`FindPotReturnSlot`). Now the pots are one stack.
- Scenario `towndairy` (scenarios-check): pasture with two cows in milk, a dairy, two homes, four
  hungry people: 5 milkings, 15 cheese made, 12 eaten, no milk drunk.
- A year, starter town + pasture + butcher + diner + dairy:
  - 12 people: 126 cheese meals, but the dairy took the town's last jobless person (the hauler):
    285 loaves rotted at the bakery, harvests 213 -> 169. **The town is short of hands.**
  - One home more (14 people): 94 cheese meals, 97 burgers, 35 bread wasted, 243 harvests
    (261 without the dairy). Each new workplace wants homes with it.
- Open: milk only after calving (10 days a calf): a real dairy cow gives milk most of the year
  (setting `livestockMilkDays`, shared with survival). Milk to drink at the market (the plan's
  first idea) not done: all milk goes to cheese.

## Rot follows the temperature (built 2026-12-13, game rule, no save change)

- Game rule `tempSpoilage` (setting `tempSpoil`, "Rot Follows Temperature"): food rots at
  `SpoilageTempFactor(cell temperature)` times the normal rate: x1 at 20 C, doubling every 10 C
  above and halving every 10 C below (Q10 of 2), capped at x4; frozen (below 0 C) x0.05. On a
  fridge the colder of the fridge's 0.25 and the cell counts. Clay pots still halve it on top.
- The town game turns it on (and a loaded town save); every other game keeps the old flat rate
  (survival's 15 +- 25 C climate would rot summer food 3x faster: not decided). Scenarios restore it.
- The town's climate (12 +- 10 C, +-4 by day): about x0.3 in winter, x1.1 on a summer day.
- `town list` now names every food that rotted ("rotted: 4 Raw Meat, 8 Cooked Meat").
- A town year (14 people, pasture, butcher, diner, dairy; same run with the rule off / on):
  rotted 58 -> 36 (bread 35 -> 24; butcher 23 -> 11, supermarket 15 -> 4, diner 16 -> 20, the
  diner's being kitchen bread), harvests 243 / 242.
- Stack ages are averaged (stacking.c `MergeItemIntoStack`): merging units into a stack used to
  give it the older unit's age, so a stack that is eaten from and topped up (the diner's kitchen
  bread, on a fridge) never got fresher and rotted whole. Now the age is the average over the
  units; rotten mixed in still makes the stack rotten; fresh / stale follow the new age.
  The same year: bread wasted 24 -> 0, rotted in all 36 -> 16 (12 cooked + 4 raw meat, all at the
  butcher); harvests 236.
- The dairy's cheese past its target (74 with "makes until 30"): the wedges lay on the counter's
  floor, the bill counted only the (empty) shelf, and nobody carried them. Three faults, fixed
  2026-12-14:
  - The stockpile slot cache (`stockpileSlotCache`) learned of room only when stockpiles were
    added, moved or re-prioritised. A shelf eaten empty stayed "full" for its type for good: the
    haul phase skips types with no room, so no haul refreshed it. Now a stockpile that gets room
    (`NoteStockpileRoomFreed`: a unit taken, a slot cleared, a stack shrunk) has the cache's
    "no room" entries for its types and materials looked up again on the next rebuild.
  - An "until N" bill also counts its output lying on its output tile (`WorkshopOutputLying`):
    made, not put away yet. The crafter stops and is free to carry it.
  - The nearest idle hauler a town worker on shift elsewhere: the item was called out of range
    and nobody further away was asked. The idle-mover search skips movers `TownJobAllowed` refuses.
  - Found on the way: picking up a unit split off a stockpiled stack (a seed to plant, a load of
    compost) cleared the whole slot (`TakeItemFromStockpileSlot` keeps the stack's count), and
    the split unit was marked as a loose ground item on the stockpile cell (`SplitStack` unmarks).
    Both showed as freeSlotCount audit violations (towncompost).
  - Debug: console `whyhaul ITEM` / `whyhaul X Y [Z]` (why an item is or isn't carried: the haul
    checks, the stockpile, the slot cache, each idle mover), `--describe-cell` lists the items and
    the stockpile there, `town list` says what was eaten ("eaten: 345 Bread, 92 Burger, 134
    Cheese"), the butcher's straw, a mover's workplace by its kind (every one was "bakery").
  - A year: cheese eaten 135 (94 before), no cheese past the target, no bread wasted, audit clean.
- Tried and dropped: cooking meat to demand (as the bread). Rot moved from cooked to raw meat
  (12 cooked + 4 raw -> 24 raw): one butcher works a cow's 40 raw in ~5 days (2 h a batch of 4
  at the stove or the smokehouse), raw keeps 2 days off the fridge and the chilled raw store holds
  10. Measured with meat in town only, the target stayed 11-16.
- Open: raw meat rot swings between runs of the same town (4 to 28 a year) like the bread did;
  the butcher's hands (one worker) and its chilled raw room are the limit. Harvests 224-243.
- **Cellar: parked (user 2026-12-15: Town first, fridges solve it there).** What it would take,
  looked at 2026-12-15: (1) ground temperature: today `GetAmbientTemperature(z)` counts depth from
  the top of the map and `ambientDepthDecay` is 0, so a dug room has the outside air's season and
  day swing; a cell with ground over and round it should drift to the year's mean (survival 15 C),
  the day swing gone a level or two down, the seasons a few deeper, depth counted from the
  terrain's surface there, doors letting outside air in. (2) `tempSpoilage` on in survival and
  the island (a balance call: survival summers reach 40 C = 4x rot, winters freeze it nearly
  still). (3) Later: haulers bring spoiling food to the coolest store, a "Cellar" room name,
  frost damage to stored crops (else winter food keeps best outdoors). Brings: a reason to dig,
  summer food at ~10 C keeps 8x longer than at 40 C (a clay pot in it = a fridge), a lean season
  to store for, a place for livestock meat and cheese in survival. Survival has no buildable
  fridge today (only dollhouse and town place them).
- 2026-12-14, the butcher's raw meat (28 a year, the last waste): not the one worker (a second
  butcher full time: 16 rotted from 2 cows instead of 28 from 3, and the town lost harvests and
  burgers). `town rotlog` (new: the last 64 throw-outs, when, where, stored or on the floor, on a
  fridge or not, the temperature) showed it: 24 of the 28 in one stack on the floor by the
  butcher block on day 13, the fridges with half-empty raw slots beside it. The slot cache said
  "no room for raw meat": a stove taking part of a stack (`TakeFromStockpileSlot` ->
  `SyncStockpileSlotCountForItem`) lowered the slot's count without telling the cache, same as
  the dairy's cheese before (only other writers were covered). All the count writers that can
  lower a count now go through `SetSlotCountNoting`. Year: raw meat rotted 28 -> 8, bread 0,
  harvests 225. Still small: the butcher's four meat fridge cells (raw, hide, raw, smoked) hold
  little next to a 40-meat cow and a smoked target of 40.
- 2026-12-15, a third chilled meat row (approved by the user): in front of the workshops, both
  sides of the door's aisle (the workshops are single cells, worked standing on them); meat
  cells 4 -> 8, `TOWN_MAX_LOT_STORES` 4 -> 6 (not saved: relinked from the lot's stockpiles).
  Year: 3 cows culled, 111 burgers eaten (92), meat rotted 9 (4 raw, 5 cooked; it was 28 raw from
  3 cows), bread 0, harvests 222. Open, small: single pieces of meat rot on the floor of a farm
  lot (4 of the 9 at 74,54): carried there by someone, not traced yet.

## Manure into the compost (built 2026-12-15, save v141)

- `ITEM_MANURE` (compostable, stacks of 10). Tame animals drop a pat after a bite (grass or the
  trough) one in `livestockDungBites` (5: a pat a cow-day; 0 = none), where they stand, never on
  a store's cell. Not while plenty lies about: a town pasture keeps its dung heap's room and 4
  more (`TownDungRoom`), elsewhere 4 within 6 cells. Works in every game, not just the Town.
- A town pasture's muck corner at the back: a compost pile with the "Manure Heap" bill (9 manure
  -> 3 compost, 8 h, manure only) and a 2-cell dung heap beside it. Haulers gather the pats on the
  heap, anyone turns it, haulers carry the compost to the farms' compost stores. The pasture's
  manure is only for its own pile (`TownWorkshopMayTake`, as its hay).
- First try had the farms' own piles fetch the manure: deliveries carry one unit and rank above
  the harvest, so every pat was a farmhand's trip across the town (14 days: 164 harvests vs 176,
  fewer loads spread). Composting where the dung lies: haulers carry 3 compost a trip.
- `town list`: manure (dropped), a field line per farm (fertility, growing, weedy, straw,
  compost), cows culled. Lot inspector: pasture manure, compost pile manure.
- Scenario `townmanure` (scenarios-check): worn-out farm, no straw, a pasture: pats dropped, a
  muck heap made on the pasture (none on the farm), loads spread.
- 28 days, starter town + pasture + butcher + diner + dairy, without / with manure: field
  fertility 172 -> 207, loads spread 108 -> 147, 144 pats dropped, harvests 227 -> 219. The
  compost is there; spreading it is the farmhands' last job (after harvest, sowing, tending), so
  the field is short of hands, not compost (33 compost waiting at day 28). Burgers swing between
  runs (68 / 74 here, 116 in another build of the same town): not a signal at this length.

## Hay grows the herd (2026-12-16, no save change)

Burgers were short: ~1 a day for 18 people. The chain from meat to burger was fine (one cow, 40
meat: 32 burgers, 8 rotted; a run with 200 meat a cow rotted 129 on the butcher's floor, but only
because the fridges hold ~40). The limit was calves: the starter pasture's grass (168 levels in
sight, 300 wanted for a fifth head) kept the herd at 4 with hardly a calf, so a cow was culled a
month, while 101 hay sat in the pasture's store. Now a town pasture's hay counts
`TOWN_HAY_GRASS` (2) grass levels a unit for young (`TownHayGrass`, animals.c's grass check;
describe "Too little grass and hay"). 28 days, 18 people:

| 28 days | cows culled | burgers | cheese | rotted raw meat | harvests |
|---|---|---|---|---|---|
| grass only | 1 | 32 | 100 | 8 | 384 |
| grass and hay | 3 | 86 | 154 | 16 | 372 |

At the end the grass was down to 17 of 192 cells, hay 86 left. Still ~3 burgers a day: a busy
diner (eating out, `social/joint-activities.md`) wants ~10. Next levers: a bigger pasture or a
second one (the player's), the keep from grass and hay, more meat per cow.

A second pasture (2026-12-18, same size, on the street extended east): 28 days, 18 people:
culled 3 -> 4, burgers 86 -> 104, cheese 154 -> 183 (harvests 372 -> 317: one more herder, and
noise). Not the doubling: at the end the town held 24 cooked meat (= `townMeatTarget`, so no more
culls) and the diner's shelf 4 burgers of 12, with 14 loaves in its kitchen. Meat waits between
the butcher's fridges and the diner's counter now. And the second pasture had 2 cows and 5 bulls
on bare grass: spare bulls are culled only while the town wants meat, so they stand and eat what
cows would calve on.

**The burger chain per day (2026-12-18)**: console `town days` (the day log: herd, culls, raw and
cooked meat in town, the diners' kitchen meat and bread and burger shelf, averaged over each day;
burgers eaten). It showed the kitchen holding 4-8 meat and ~11 loaves while the shelf stayed at
1-4 of 12: the cook. A trace of the cook (`--trace-mover`): 4 burger jobs a day of 1-1.5 h each:
the counter recipes took a game hour. Now a quarter hour (Make Burger, Make Smoked Burger, Make
Sandwich). And spare bulls are culled whatever the meat stock. Two pastures, 28 days:

| 28 days | culled | burgers | raw meat rotted | mood |
|---|---|---|---|---|
| before | 4 | 104 | 4 | 47.8% |
| bulls culled always | 6 | 98 | 56 | |
| and quarter-hour burgers | 7 | 163 | 112 | 51.1% |

Up to 15 burgers on a good day. The limit moved to the butcher: raw meat stood at 100-145 for a
week and rotted. One worker butchers (2.5 h a cow), cooks (2 h for 4) and smokes (2 h for 4): a
cow's 40 meat is ~22 h of work. Seen too: the cook sleeps on the diner's chairs (1-5 h at a time).

**The butcher unburdened (2026-12-18)**: the smokehouse is semi-passive (light it a quarter hour,
it smokes 4 hours; a town butcher's bill "Smoke Meat Batch": 12 raw and 2 straw, 6 hours: haulers
bring them), Cook Meat Batch an hour for 4 (was 2), a butcher's lot has two jobs once the town
has two pastures (TownTick), and town people don't rest on a workplace's chairs
(`TownMayRestOn`). Two pastures, 28 days:

| 28 days | burgers | raw meat rotted | culled | mood |
|---|---|---|---|---|
| before | 163 | 112 | 7 | 51.1% |
| after | 249 | 4 | 7 | 50.9% |

10-18 burgers eaten a day once the culls start (day 10), the shelf 10-20 most days. Real company
is still ~0.16 h a day: whether eaters at the diner sit at its tables together is the next thing
to look at.

**Cheese sandwiches (2026-12-18, no save change)**: the diner's counters have a third bill, "Make
Cheese Sandwich" (a loaf and the dairy's cheese, a quarter hour, `ITEM_SANDWICH`) until
`townSandwichTarget` (4); the cheese waits on a chilled cell on the back wall past the counters
(priority 8, like the kitchen's bread and meat), the sandwiches on the burger shelf. A diner's
sandwich is a meal there like its burger (`TownMayEat`, `TownFoodAppeal`); the kitchen takes bread
while there is meat or cheese in town. `town days` has a column for them. Two pastures, 28 days
(one run each):

| 28 days | burgers | sandwiches | cheese eaten plain | diner meals (seated) | mood |
|---|---|---|---|---|---|
| target 0 | 194 | 0 | 132 | 290 (181) | 51.4% |
| target 4 | 181 | 59 | 77 | 292 (219) | 50.3% |

The cheese moved into sandwiches; the diner serves no more meals than before: its shelf was
never empty, so how many people come is the limit, not what it has. Nothing rewards a varied
diet yet (a sandwich, a burger and cheese are all "good food"): the sandwich is variety and a
diner meal when the meat runs out. A variety moodlet (tired of the same meal) would give it weight.

**Tired of the same food (2026-12-19, no save change)**: each mover remembers its last three meals
(needs.c, not saved: after a load it has eaten nothing yet). The third meal of the same food
running is a moodlet, "Same food again" (-1 for a day: townspeople eat ~1.5 meals a day, so it
lasts to the next; a picky eater twice). Food a mover ate the last two meals counts
`sameMealFarther` (1.6) times farther in its food search: it takes something else when there is
something else. Two pastures, 28 days, sandwiches on, one run each:

| 28 days | bread | burgers | sandwiches | cheese | diner meals (seated) | mood | harvests |
|---|---|---|---|---|---|---|---|
| before | 323 | 181 | 59 | 77 | 292 (219) | 50.3% | 307 |
| moodlet only (`sameMealFarther` 1) | 357 | 168 | 38 | 90 | 278 (172) | 52.4% | 292 |
| moodlet and choosing | 277 | 217 | 64 | 70 | 325 (219) | 52.2% | 284 |

Choosing is what changes the town: 46 fewer loaves, 36 more burgers, diner meals +11%. Mood moves
within run noise: most people already vary their meals (2 to 7 of 18 have the moodlet at the end).

## Leather: a tannery and shoes (2026-12-20, v142)

The butcher kept a hide per cow and nothing used them. What leather could be for in a town
(asked 2026-12-19): shoes (everyone walks, they wear out: steady demand), work gear (aprons,
gloves), upholstered chairs (nicer rooms), bags (haulers carry more), harness (needs draft
animals), winter coats (needs body temperature on in the Town). Shoes first (user: yes).

- **Shoes are a number on the mover** (`moverShoes`, shoes.c, saved after the social need):
  1 new, 0 worn through. Walking wears them, `shoeLife` 30000 cells a pair (a town person walks
  ~600 cells a day: ~50 days). Only in a town. People start part worn (0.35-1, spread by slot, no
  random numbers). Under 15% "Worn shoes" (-0.5), at 0 "Barefoot" (-1.5), a new pair "New shoes"
  (+1 for two days).
- **Tannery lot** (`town tannery`, tool key n): two tanning racks ("Tan Hide Slowly": half an
  hour's work, two days in the liquor), a cobbler's bench (`WORKSHOP_TAILOR`, "Make Shoes": a
  leather, two pairs, 3 hours) until `townShoesTarget` (6), a hide and leather store left of the
  door (priority 6: the butcher's hides come here), the shoe shelf right of it. One worker. The
  racks and bench are two cells: `TownLotWorkshopWide` puts them along the wall, or one row in
  where the wall runs north-south. A lot 5 wide has no room (its description says so).
- **Fetching a pair**: a free person whose shoes are under `shoesFetchBelow` (25%) walks to the
  nearest tannery shelf, takes a pair and puts it on (queue: walk, pick up, `ACT_PUT_ON_SHOES`).
- `town list` has a shoes line (average, worn, barefoot, pairs put on, cells walked a day).

Two pastures, 28 days, the tannery at the east end of town:

| 28 days | pairs put on | barefoot at the end | mood | harvests |
|---|---|---|---|---|
| no tannery | 0 | 8 of 18 | 47.6% | 275 |
| tannery | 11 | 0 | 55.8% | 265 |

All 7 hides became leather, 14 pairs (11 worn, 3 on the shelf); 18 people need ~10 pairs a
month, so the culls keep the town shod. The tanner was a hauler before (harvests -4%).
A town without a tannery now goes barefoot after two to seven weeks.
Next on the same tannery: aprons and gloves for the butcher and farmhands, leather chairs.

## Brewery, sugar beet and the bottle loop (2026-12-26, v143)

The user's design (2026-12-26): beer and cola from one Brewery lot (semi-passive, like the
smokehouse and the tannery), a Sugar Beet Farm lot of its own, reusable glass bottles that come
back to the brewery (a starter crate so the loop runs before any glass is made), beer and cola on
chilled shelves at the diner and the supermarket, and a reason to drink them over the free tap.

- **Sugar beet** (`CROP_SUGAR_BEET`, farming.c): 84 h to grow, spring 0.9 / summer 1.3 / autumn
  1.0 / winter 0, a little thirstier than wheat, -25 fertility a harvest; 3 beets (1 after frost)
  and a seed back. `ITEM_BEET_SEEDS`, `ITEM_SUGAR_BEET` (keeps; not food). The farm tool's crop
  choice 4 sows it anywhere.
- **Beet Farm lot** (`LOT_BEET_FARM`, tool Beet Farm in the nature group, key e; console `town
  beetfarm x1 y1 x2 y2`): the wheat farm's layout and rules (`TownIsFarm`: field designations,
  seed store with a seed a cell, barn, compost corner, irrigation, slow weeds, seed set aside from
  the stored harvest), sugar beet instead of wheat, and a farmhand per 24 cells, not 16
  (`TOWN_BEET_CELLS_PER_HAND`, tuning below: a 6x5 lot is one hand). Beet harvests leave
  no straw and don't end the town's wheat imports (`townBeetHarvests`, not `townHarvests`).
- **Brewery lot** (`LOT_BREWERY`, tool Brewery, key w; console `town brewery`): two brewing vats on
  the back wall with a tap between them, the empties rack left of the door (priority 7; a new
  brewery starts with `townBottleCrate` 32 empty bottles on it), the drinks right of it (priority 3:
  they move on to the shops). One worker.
  - `WORKSHOP_BREWING_VAT` (1x1, semi-passive): "Brew Beer" 6 empty bottles + 3 wheat -> 6 beer,
    half an hour's work then 12 h; "Brew Cola" 6 empty bottles + 2 sugar beet -> 6 cola, half an
    hour then 4 h (syrup). Water: the tap within 3 cells (`requiredNearbyCapability`). One vat a
    drink, bills "until N" (`townBeerTarget`, `townColaTarget`, 12 each, counted in every store).
  - **Passive workshops that use every input** (shared engine, `WorkshopDef.passiveAllInputs`):
    until now a passive workshop delivered, checked and used up only its first input (the
    smokehouse's straw is still never taken; left as it was). A vat gets every input delivered,
    starts only with all of them on its tile and uses them all. A batch delivery carries what the
    vat is short of in one trip (`job->targetAdjX` units: six bottles, not six trips), deliveries
    fill whichever input has something to fetch, and a batch that can't be made (no wheat in
    town) gets nothing: first try, the beer vat held six bottles waiting for wheat while the
    cola vat waited for bottles.
- **Bottles** (`bottles.c`): `ITEM_BEER`, `ITEM_COLA` (drinkable, hydration 0.4; keep),
  `ITEM_EMPTY_BOTTLE`. Drinking one leaves an empty bottle (`ItemLeavesBehind`), set down where it
  was drunk, never in a bin (`FindTrashBinFor`); haulers carry it to the brewery's rack; the vats
  refill from there. No returns, no batches. City 1999's `ITEM_SODA` is untouched (a can, a price,
  a bottle machine): cola is its own item.
- **Shelves**: the supermarket's back row right of the aisle is a chilled drink shelf (priority 7);
  the diner has a chilled beer cell and a cola cell on the back wall past the cheese (priority 8:
  stocked first, the rest goes to the supermarket). Nobody takes drinks from a brewery
  (`TownMayEat`). Tried and dropped: stacks of 5 on the diner's cells (a hauled stack bigger than
  the room was left on the floor).
- **Why drink one** (`BottleDrinkOk`, `BottleDrunk`): a treat, not anyone's water: a cola while
  it's light ("Had a cola" +2 for 4 h and `colaEnergy` 0.1 energy), a beer once the sky is dark
  (`IsSkyDark`: off work; "A beer after work" +2 for 6 h, with company "A beer with company" +3
  and +0.1 social; first version +1 / +1 / +2, tuning below), at most one each `bottleTreatGap` (6) game hours.
  - A meal at the diner: a bottle from its drink shelf to the table in the other hand, drunk
    after the meal (queue step `ACT_DRINK`, `QueueSitThenEat`); dropping in at the diner for
    company the same (`GoOutStart`).
  - A thirsty person within `bottleWalk` (16) cells of a drink shelf takes a bottle instead of the
    tap (`FindBestDrinkableItem`).
- `town list` lines `drinks:` (brewed, drunk where, in stock) and `bottles:` (set down, returned,
  out, at the brewery, beets, mood now and averaged over the run: the day log samples mood now,
  `town days` has a mood column). Inspector lines for the brewery (vats, empties, returned),
  beet farm, and the diner's and supermarket's drink shelves.
- Scenario `townbrewery` (scenarios-check): a brewery with an empty rack and a beer batch half
  brewed, a beet farm with ripe beets, a diner and a supermarket with colas, eight people; 3000
  ticks (a 45 s day: 27 game hours): beets lifted, colas drunk at the diner, the empties set down
  and carried back, a cola batch brewed from the returned bottles. Supermarket drinks aren't
  required there (the diner's shelf ranks higher and pulls the colas over as it empties); a test
  covers a thirsty person picking a bottle up at a supermarket (`test_town` "town_brewery").

28 days (604800 ticks, deterministic), the starter town (townStarter 6) + pasture (33,49-50,62),
butcher, diner, dairy, a home, the street extended east, a second pasture (100,49-117,62), a
tannery and four homes: 23 people. Brewery at 113,66-121,72, beet farm at 118,57-124,62 (2
farmhands). The third run has one more home (25 people). Same build for control and brewery:

| 28 days | beer brewed / drunk | cola brewed / drunk | drunk at diner / supermarket / elsewhere | empties set down / returned | mood (run average) | harvests | wheat imported | ms/tick |
|---|---|---|---|---|---|---|---|---|
| master (v142) | - | - | - | - | - | 352 | 200 | 0.73 |
| control (no brewery) | - | - | - | - | 48.9% | 359 | 200 | 0.71 |
| brewery + beet farm | 150 / 144 | 186 / 179 | 168 / 140 / 15 | 323 / 312 | 48.3% | 301 | 440 | 0.70 |
| and one more home | 168 / 156 | 252 / 241 | 225 / 137 / 35 | 397 / 397 | 48.7% | 327 | 400 | 0.71 |

The loop runs: 32 bottles go round about ten times in a month, 97-100% of the empties come back,
nobody runs dry of bottles. Every second person has a bottle a day (0.5-0.6). Mood doesn't move
(48.9 -> 48.3 / 48.7%, within what a run's chaos gives): the moodlets are there, but the brewer and
two beet farmhands are three haulers fewer (harvests -16%, -9% with the extra home; cheese eaten
151 -> 69 / 100, raw meat rotted 0 -> 56 / 12) and beer takes 3 wheat a batch (imports 200 ->
440). The end-of-run snapshot (06:00, the evening's beer moodlets gone) said 49.9 -> 46.5%: that
figure hangs on the hour; the run average is the one to compare from now on. Beer is mostly drunk
at the supermarket after dark by thirsty people near it (113 of 144), cola at the diner with a meal.
The beet field is twice what the cola needs (200 beets lifted, 84 used): a smaller field or
bigger cola targets.

**Tuning (2026-12-26, approved by the user):** a beet farm hires a farmhand per 24 cells (at 16
even the smallest lot, 5x5 with 17 field cells, took two) and the measured beet farm is 6x5 (22
cells: one hand); the drink moodlets doubled: cola +2, beer +2, +3 in company. The wheat farm is
left as it is (beer pressing on the wheat is wanted). Same 28 days, same layout but the beet farm
at 118,58-123,62:

| 28 days | beer brewed / drunk | cola brewed / drunk | drunk at diner / supermarket / elsewhere | empties set down / returned | mood (run average) | harvests | wheat imported | ms/tick |
|---|---|---|---|---|---|---|---|---|
| control (no brewery) | - | - | - | - | 48.9% | 359 | 200 | 0.71 |
| brewery + beet farm | 156 / 154 | 168 / 152 | 144 / 147 / 15 | 306 / 301 | 49.3% | 315 | 420 | 0.67 |
| and one more home | 168 / 160 | 258 / 254 | 242 / 147 / 25 | 414 / 413 | 49.3% | 333 | 360 | 0.72 |

Mood is now a little above the control (48.9 -> 49.3% both ways) instead of a little under, with
one worker more back on hauling (4 jobless instead of 3; harvests -12% instead of -16%, -7% with
the extra home; cheese eaten 151 -> 128 / 135). One farmhand still lifts more than enough beets
(133 lifted, ~56 used for 168 cola), and the cola stock never ran out. Raw meat rotted at the
butcher with one home fewer (64; 8 with it): the town's haulers are still the thin part.

## Glass kiln, peat and sand pits (2026-12-26, v144)

The user's ask (2026-12-26): close the bottle loop with a Peat Pit, a Sand Pit and a Glass Kiln,
without a forester on small maps, reusing the engine's peat, sand, charcoal and glass and the kiln's
recipes; a Blow Bottles recipe for every lens; gentle breakage so the kiln keeps lasting work.

- **Blow Bottles** (appended to `kilnRecipes[]`, any kiln in any lens): a glass and a fuel -> 4
  empty bottles, 2 h. Beside the existing Burn Peat (a peat, no fuel -> 3 charcoal, 2 h) and Make
  Glass (3 sand and a fuel -> a glass, 8 h).
- **Breakage** (`bottles.c` `BottleBreaks`, setting `bottleBreak` 0.02): one bottle in fifty
  breaks when drunk, anywhere (no empty is left; `bottlesBroken`). Counted out (every 50th), not
  rolled: a roll per drink would shift the run's random sequence.
- **Peat Pit / Sand Pit lots** (`LOT_PEAT_PIT`, `LOT_SAND_PIT`, tools in the nature group, keys t
  and a: every other letter of the two names was taken, so Toilets moved from t to o; console
  `town peatpit|sandpit x1 y1 x2 y2`): open lots like a farm, no building. The back
  row is stamped as a natural peat or sand seam whatever the ground (a flat town has none; on
  sand or peat ground it is that ground), the pit's floor turned to the same soil; the front row
  a store (priority 3: it moves on to a kiln). One digger. `TownTick` marks as many seam walls to
  mine (the engine's mine designations: a wall of `MAT_SAND` drops `ITEM_SAND`) as the **town**
  is short of `townPitStock` (20) of that soil, and puts a dug cell back as seam once nothing lies
  or stands on it (the seam goes on underground). Counting only the pit's own store was tried
  first: the pit refilled it every time the haulers took it to the kiln (72 sand dug in 28 days
  for 21 used, 51 lying about). `town list` line `glass:` counts what was dug (`TownNoteDug`).
- **Glass Kiln lot** (`LOT_GLASS_KILN`, build group, key l; `town kiln`): a building with the
  engine's 3x3 kiln inside (`TownLotWorkshopBlock`: the template doesn't turn, so it goes where it
  fits, every cell off the door's aisle and the front row, with a cell to work it from; a lot
  without room is refused: 9x7 fits), the fuel store (peat, charcoal) left of the door, the sand
  right of it (priority 7: they come from the pits), a glass cell and the staff's tap inside. Its
  bills, in the order the crafter tries them:
  1. Burn Peat until `townCharcoalTarget` (6): the fuel first. With it last the kiln never burnt
     any (a glass was always wanted).
  2. Blow Bottles while the town has fewer than `townBottleTarget` (48) bottles per brewery,
     empty or full (`TownBottlesInTown`; `TownTick` sets the "until" to what is stored plus what is
     missing). Before the melt, so a new glass becomes bottles at once.
  3. Make Glass until `townGlassTarget` (2).
  The kiln burns charcoal while there is any, peat after (`TownPreferredFuel`, asked by
  `FindNearestFuelItem`): a peat burnt to charcoal is three fuels. No bottle store: the bottles go
  straight to a brewery's rack (a kiln cell ranked under the rack held them for hours for a second
  haul); with the racks full the bill stops for want of room. A town without a brewery wants no
  bottles. A brewery built before the kiln still starts with its crate of 32.
- **Slack** (`TownLot.slack`, not saved): a pit with the town's stock full, a kiln with nothing
  it could make: their worker works anywhere (`TownJobAllowed`), so the three jobs don't hold
  three hands. Checked: the same town with the lots and nothing for them to do harvested 311 in
  28 days, the brewery alone 315.
- **Crafts keep their progress** (engine, every lens): a craft whose crafter is called away by a
  need (`UnassignJob`) leaves its progress on the workshop; the next craft of that bill goes on
  from there (`WorkshopKeepPartialCraft` / `WorkshopTakePartialCraft`, not saved). Without it the
  kiln's worker never finished an 8-hour melt: a drink, a meal or bed every few hours, back to 0.
  The carpenter's 8-hour bed had the same problem.
- Inspector lines for the pits (stock here and in town, seam, marked, dug) and the kiln (each
  bill's count and "until", fuel, sand, glass, bottles in town against the target, broken).
- Scenario `townkiln` (scenarios-check): a peat pit, a sand pit, a kiln with its first cart (3
  sand, 2 peat) and a brewery with an empty rack on flat ground, three homes, six people without
  needs (with them the 27 game hours went on drink walks and a food search with no food), a 45 s
  day: peat and sand dug, charcoal, a glass and 4 bottles made, the bottles at the brewery.
- Save v144: the lot kinds and the recipe appended, no layout change (a v143 build must not read
  lot kinds and a bill it doesn't know). Checked: a v142 town save (master) and a v143 town with a
  brewery and beet farm (the brewery build) load, take a kiln and pits, save as v144 and load
  again, `--inspect --audit` 0 every time; the 28-day kiln run's own v144 save loads and the kiln
  goes on (bills' counts kept: 7 -> 8 glass, 24 -> 32 bottles with breakage raised to 20%).

28 days (604800 ticks, deterministic, seed 1), townStarter 6 and: pasture 33,49-50,62, butcher
33,66-39,72, diner 41,66-49,72, dairy 51,66-57,72, homes 51,56-57,62 / 97,66-103,71 /
105,66-111,71 / 89,57-95,62 / 122,66-127,71, the street extended (road 99,63-127,65), a second
pasture 100,49-117,62, tannery 89,66-95,72, a side road 97,38-98,62: 23 people. Brewery
113,66-121,72 and beet farm 118,58-123,62; glass kiln 89,47-96,55, peat pit 99,42-104,48 (6x7),
sand pit 89,40-96,46 (8x7), both off the side road. Each lot is an `--exec "town <kind> x1 y1 x2 y2"`
on `--headless --game town --set townStarter 6 --seed 1 ... --ticks 604800 --exec-end "town list"`.
Same build for every row:

| 28 days | harvests | wheat imported | mood (run avg) | bottles drunk / broken / returned | bottles in town at the end | dug peat / sand | made charcoal / glass / bottles | ms/tick |
|---|---|---|---|---|---|---|---|---|
| control (no brewery) | 360 | 200 | 49.2% | - | - | - | - | 0.65 |
| brewery + beet farm | 315 | 600 | 48.3% | 318 / 6 / 312 | 26 (32 - 6 broken) | - | - | 0.69 |
| + pits + glass kiln | 275 | 780 | 48.0% | 327 / 6 / 316 | 50 | 28 / 41 | 24 / 7 / 24 | 0.78 |
| ... with nothing for them to do (targets 0) | 311 | 580 | 48.6% | 330 / 6 / 322 | 26 | 0 / 0 | 0 / 0 / 0 | 0.71 |
| ... `townBottleTarget` 36 | 283 | 720 | 48.9% | 334 / 6 / 318 | 38 | 26 / 32 | 18 / 4 / 12 | 0.74 |

The loop closes: without a kiln the town is down to 26 bottles after a month (6 broken, never
replaced); with one it melted 7 glass from 21 sand, blew 24 bottles from 6 of them (24 charcoal
from the peat for fuel) and holds 50,
the 48 it was asked for. The pits dug 28 peat and 41 sand and keep 20 of each in town. The cost is
hands: harvests 315 -> 275 (-13%), wheat imported 600 -> 780, mood 48.3 -> 48.0% (in the noise).
The lots doing nothing cost nothing (311 harvests), so it is the work itself. Asked for 36
bottles (the crate and a few spare: 12 blown, three melts fewer) the town harvests 283 instead
of 275, so growing the float is the smaller part; the rest is the digging (the pits first fill
the town's 20 peat and 20 sand, then top it up) and hauling peat, sand and bottles across town.
After the first days the kiln only replaces what breaks (6 a month: two melts). Levers if the hands
matter more than the bottles: `townPitStock` (less soil kept in town), `townBottleTarget`.

**Next: wooden kegs and cups** (user, 2026-12-26): bottle-free draft for the diner. Built the same
day, below.

## Wooden kegs and cups (2026-12-26, v145)

The user's ask: a Woodlot and a Woodshop (sawmill and carpenter in one lot) so the diner pours beer
and cola on draft from wooden kegs into wooden cups, without glass; bottles stay the supermarket's
grab-and-go; slow, counted wear so the woodshop keeps some work; multi-week balance numbers.

- **Recipes for every lens** (appended, bills keep their index): the carpenter's **Make Keg** (4
  planks -> an empty keg, 4 h) and **Carve Cups** (a plank -> 4 wooden cups, 1.5 h); the brewing
  vat's **Fill Beer Keg** (a keg and 4 wheat, 12 h) and **Fill Cola Keg** (a keg and 3 sugar beet,
  4 h): a keg is `KEG_SERVINGS` (8) servings, the bottles' half a wheat and a third of a beet each.
  A new 1x1 passive workshop, the **keg tap** (`WORKSHOP_KEG_TAP`): a full keg and 8 cups on it
  -> 8 cups of draft (`ITEM_DRAFT_BEER` / `ITEM_DRAFT_COLA`) and the empty keg, a tenth of an hour,
  no crafter. Items: `ITEM_EMPTY_KEG`, `ITEM_BEER_KEG`, `ITEM_COLA_KEG`, `ITEM_WOODEN_CUP` and the
  two drafts (drinkable, as bottles: 0.4).
- **Woodlot lot** (`LOT_WOODLOT`, nature tools; `town woodlot x1 y1 x2 y2`): an open lot. Pines on
  every other cell of every other row, off the lot's edge (on the edge a pine's roots went under
  the road and felling pulled them out of it), half grown and half saplings when drawn; a log store
  along the front row. One forester. While the **town** holds fewer than `townLogStock` (8) logs
  (counting the logs standing in a tree already marked) it marks its tallest grown pine to fell,
  one at a time. A woodlot's tree is cut into logs where it stands (`TownWoodlotFell`, asked by
  `FellTree`): no felled trunk falling across the grove (it hit the next tree and lost logs), no
  brash or seedlings lying about. Its stump gets a sapling once nothing lies there; the holes the
  pulled roots leave are filled. A woodlot's trees grow `townWoodlotGrowth` (12) times the wild
  pace (`TownTreeGrowth` in `TreesTick`: a wild pine is ~1400 game hours, two town years; here about
  a week, none in winter). Slack (its forester works anywhere) while no tree is marked. Logs are
  fuel too: a kiln may burn them.
- **Woodshop lot** (`LOT_WOODSHOP`, build tools; `town woodshop`): the engine's 3x3 sawmill and
  carpenter's bench placed like the glass kiln's kiln (`TownLotWorkshopBlock`: a 9x7 lot holds both
  either side of the aisle, smaller is refused), a log store and a plank store by the door. Bills,
  in the order tried: Saw Planks (as many as the kegs and cups still short need, at most
  `townPlankTarget` 8), Carve Cups (until the town has `townCupsPerDiner` 16 cups, empty or full,
  per diner with a tap), Make Keg (until `townKegsPerBrewery` 6 kegs, empty or full, per brewery
  with keg vats). No keg or cup store: kegs go to a brewery's keg rack, cups to a diner's rack. One
  worker, slack while nothing can be made. A woodshop's planks are its own (no kiln burns them).
- **Brewery**: a 9x7 (or wider) brewery gets a second trio on its back wall, beer keg vat, tap,
  cola keg vat (until `townFullKegTarget` 2 full kegs of each), an empty-keg rack and a full-keg
  store right of the door. A smaller brewery, and every brewery from an older save, stays bottles
  only.
- **Diner**: a keg tap on the back wall past the drinks, then (after the tables) a cup rack and a
  cell for each draft on cells left free inside (priority 8). The tap pours a keg of a drink when
  fewer than `townDraftRefill` (2) cups of it are on the shelf; `TownTick` suspends the drink's bill
  while the town has no keg of it. At the table people take a draft before a bottle
  (`BottleForTable`); draft follows the bottles' rules (cola by light, beer after dark, the treat
  gap, the walk for a thirsty person). A drunk cup is set down and carried back to the rack. With a
  tap the diner's bottle cells rank under the supermarket's shelf (6): the bottles go out through
  the supermarket, the diner keeps the overflow for when nothing is on tap. Diners from older saves
  keep their bottles only.
- **Wear, counted out like breakage** (no random rolls): one cup in a hundred wears out when drunk
  from (`cupWear` 0.01), one keg in twenty when a tap empties it (`kegWear` 0.05).
- **Engine, every lens** (found on the way):
  - A passive workshop held everything lying on its tile while any bill could run, suspended or
    not. A keg tap waiting for a cola keg that never came kept its empty kegs for good, and a vat's
    finished keg could not be carried off until its "until" was met: the kegs-only town's draft
    stopped on day 10 (5 empties on the tap, the town out of kegs). Now it holds only the inputs of
    a bill it runs or of the batch on the go (`PassiveWorkshopHoldsItem`); what it made is free to
    carry. Compost piles and the smokehouse let their output go sooner too: the control town
    harvested 355 -> 375 in 28 days with it.
  - A town workplace short of hands (more jobs than people: the last lot drawn got nobody, here the
    woodshop) is helped at its benches by someone without a job or whose own lot is slack
    (`TownMayCraftAt`). Without it the full-stack town never sawed a plank.
- `town list` lines `wood:` (felled, sawn, made, in town) and `draft:` (kegs filled, drafts drunk,
  cups set down and worn, kegs worn, bottles drunk); inspector lines for the woodlot, the woodshop,
  the brewery's keg vats and kegs, and the diner's tap and cup rack. Headless `--exec-at TICK "cmd"`
  runs a console command after that tick (a 28-day `town list` inside a 56-day run).
- Scenario `townkegs` (scenarios-check): a woodlot, a woodshop, a brewery with keg vats (an empty
  keg to start, sugar beet), a diner with a tap (a tapping's cups) on flat ground, 45 s days from
  1 am: a pine felled, planks sawn, cups carved, a cola keg filled and tapped, draft drunk, a cup
  set down. The whole chain from tree to cup takes ~28 game hours there (walks are long on a 45 s
  day), longer than the run: hence the starter keg and cups.
- Save v145: the six items appended (stockpile headers v143-v144 read as `StockpileV144`), the lot
  kinds, the tap workshop and the recipes. Checked: town saves made by the v142 (master), v143
  (brewery) and v144 (kiln) binaries load, take a woodlot and a woodshop, run, save as v145 and load
  again; `--inspect --audit` 0 every time.

**Measured** (seed 1, deterministic): the same 23-person town as the glass kiln's table, plus a
road stub 97,26-98,37 in every row; brewery and beet farm as there; kiln 89,47-96,55, peat pit
99,42-104,48, sand pit 89,40-96,46; woodlot 99,30-105,36 (7x7), woodshop 90,30-96,38 (9x7). One
56-day run per row (1209600 ticks) with the 28-day `town list` taken at tick 604800; all rows on
the same build, run four at a time on a 4-core VM (ms/tick includes that). Drinks: cups of draft /
bottles (bottles at the diner / the supermarket). Kegs: made / filled (beer + cola) / worn.

| 28 days | mood (run avg) | harvests | wheat imported | drinks: draft / bottles (diner / supermarket) | kegs made / filled / worn | cups carved / worn | bottles blown / broken / in town | logs felled / planks sawn / peat / sand dug | ms/tick |
|---|---|---|---|---|---|---|---|---|---|
| control (no brewery) | 48.7% | 375 | 220 | - | - | - | - | - | 0.73 |
| brewery + beet farm (reference) | 48.7% | 306 | 660 | 0 / 370 (205 / 143) | - | - | 0 / 7 / 25 | - | 0.72* |
| bottles + kiln | 48.2% | 285 | 700 | 0 / 343 (138 / 193) | - | - | 24 / 6 / 50 | - / - / 29 / 41 | 0.83 |
| kegs + woodlot | 49.3% | 276 | 800 | 231 / 310 (59 / 244) | 7 / 19+15 / 1 | 16 / 2 | 0 / 6 / 26 | 21 / 36 / - / - | 0.80 |
| both | 49.4% | 276 | 780 | 194 / 268 (76 / 180) | 7 / 16+13 / 1 | 20 / 1 | 24 / 5 / 51 | 23 / 40 / 29 / 41 | 0.88 |

| 56 days | mood (run avg) | harvests | wheat imported | drinks: draft / bottles (diner / supermarket) | kegs made / filled / worn | cups carved / worn | bottles blown / broken / in town | logs felled / planks sawn / peat / sand dug | ms/tick |
|---|---|---|---|---|---|---|---|---|---|
| control (no brewery) | 48.8% | 839 | 240 | - | - | - | - | - | 0.65 |
| brewery + beet farm (reference) | 48.3% | 650 | 1020 | 0 / 728 (478 / 190) | - | - | 0 / 14 / 18 | - | 0.65* |
| bottles + kiln | 48.4% | 638 | 1060 | 0 / 766 (300 / 426) | - | - | 32 / 15 / 49 | - / - / 29 / 47 | 0.71 |
| kegs + woodlot | 49.7% | 625 | 1100 | 551 / 647 (90 / 543) | 9 / 39+35 / 3 | 24 / 5 | 0 / 12 / 20 | 21 / 44 / - / - | 0.73 |
| both | 49.9% | 623 | 1220 | 500 / 586 (163 / 398) | 9 / 33+34 / 3 | 20 / 5 | 28 / 11 / 49 | 23 / 48 / 30 / 47 | 0.76 |

(* the reference row ran after the others, partly beside the test suite: its ms/tick is rougher.)

- **Run noise first**: the last fix before this table (the diner's bottle rank, which only changes
  the days before the first keg) moved 28-day harvests by 20-30 in the wood and bottle rows (bottles
  265 -> 285, kegs 307 -> 276). Harvest differences under ~10% between the drink rows are chaos, not
  the lots.
- **Draft is the bigger drink for the same hands.** Every drink town harvests about a quarter less
  than the control (-23% to -26% at 56 days), most of it the brewery and the beet farm themselves
  (the reference: 650). On top of them the woodlot and woodshop cost 650 -> 625 harvests in 56 days
  (306 -> 276 in 28, within the noise above), the kiln and pits 650 -> 638; the kegs-only town
  serves 1198 drinks in 56 days against the bottle town's 766 and the brewery alone's 728 (541,
  343, 370 in 28). Two lots (a woodlot slack most days, a woodshop slack once the kegs and cups
  exist) where the glass needs three (a kiln and two pits that dig the town's 20 peat and 20 sand
  first). Mood is highest with draft (49.3-49.9% against
  48.2-48.8%), small but the same way at 28 and 56 days. The bottle town also ate the fewest
  burgers (280 in 56 days against 409-492).
- **The diner goes over to draft, the supermarket keeps the bottles**: in the full stack the diner
  pours 500 cups of draft in 56 days next to 163 bottles; the supermarket sells 398 bottles. In the
  bottle town the diner sells 300 bottles. Most draft beer is drunk at night by thirsty people near
  the diner (the walk rule), cola with meals by day.
- **Kegs and cups go round**: 6 kegs filled 34 times in 28 days (272 servings, 231 drunk), one keg
  worn a month and replaced; ~1 cup in 100 drinks wears out (5 in 56 days) and a plank of cups
  replaces them. The woodlot felled 4 pines (21-23 logs) in the first fortnight and nothing after;
  the woodshop sawed 9-10 logs into 36-40 planks for 7 kegs and 16-20 cups, then a keg or a plank of
  cups now and then.
- **Wheat**: beer kegs take 4 wheat a keg: the draft towns import 780-800 wheat in 28 days, the
  bottle town 700, the control 220.
- **Speed**: 0.65 ms/tick for the control over 56 days, 0.71 bottles, 0.73 kegs, 0.76 both.
- **Tried and dropped, `townLogStock` 4** (on the build before the bottle-rank fix, against its own
  8: 307 harvests, 246 drafts in 28 days): fewer logs lie unused (17 felled instead of 21) but the
  woodshop got its logs later: 180 drafts by day 28, 293 harvests; 56 days 648 against 652. The
  ~10 logs left lying cost the forester an hour or two: kept at 8.
- **Nothing else is clearly off**: kegs and cups never ran short (2 full kegs of each waiting most
  of the time); the full stack's 24 jobs for 23 people is the thin part (no jobless haulers; the
  helping rule keeps the woodshop going).

Open after this: the brewery's spent grain as feed or compost, the beet field's size, a second tap
per diner (two kegs on at once), kegs and cups for homes.

## Clothes wear, a flax farm and a tailor (2026-12-26, v146)

The user's ask (2026-12-26): close the third pillar ("simple clothing from your own land") the way
the shoes did: clothes that wear out while worn, so a town needs new ones over a multi-week run; a
Flax Farm lot and a Tailor lot (loom and bench, vests from the tannery's spare leather), people who
fetch fresh clothes from the tailor's rack; the engine's flax, loom and tailor recipes reused.

- **Clothes wear while worn** (`clothes.c`, every lens). The wear is kept on the item, in
  `Item.spoilageTimer` (clothing never spoils: no layout change), 0 new .. 1 worn through. A flax
  tunic lasts `clothesLife` (40) game days worn every day; a grass tunic half that, a pocket jacket
  1.5x, a leather vest 2x, a leather coat 2.5x (`ClothesLifeFactor`). Worn through it is thrown out
  and the mover has nothing on (no warmth: body temperature reads `GetClothingCoolingReduction`).
  Outside a town the equip job (`JOBTYPE_EQUIP_CLOTHING`) also swaps clothes below
  `clothesFetchBelow` (25%) for a piece at least as warm and at least half left; the worn piece is
  thrown out, a good one dropped as before.
- **Town**: people arrive dressed (a flax tunic, part worn: 40-100% spread by the slot, no random
  numbers, as shoes); a town save from before v146 gets its residents dressed on load. Under 15%
  "Threadbare clothes" (-0.5), nothing on "Nothing to wear" (-1.5), a fresh piece "New clothes" (+1
  for two days). A free person below 25% walks to the nearest tailor's rack, takes a piece and puts
  it on (queue: walk, pick up, `ACT_PUT_ON_CLOTHES`); the old one is thrown out. The Town has body
  temperature off, so there clothes are mood, not warmth. The equip job leaves town people to the
  racks.
- **Flax Farm lot** (`LOT_FLAX_FARM`, nature tools, key x; `town flaxfarm x1 y1 x2 y2`): the beet
  farm's layout and rules with flax (`TownIsFarm`): a hand per 24 cells (`TOWN_FLAX_CELLS_PER_HAND`:
  a 6x5 lot is one), flax fibre in its barn, harvests counted apart (`townFlaxHarvests`: no straw, the
  wheat import untouched). Flax grows in spring and summer only (60 h): the fibre keeps and carries
  the town through autumn and winter.
- **Tailor lot** (`LOT_TAILOR`, build tools, key v; `town tailor`; 7x6 or 7x7, a 5-wide lot along
  the road is refused): a loom and a tailor's bench on the back wall either side of the door (two
  cells each, `TownLotWorkshopWide`). Bills: Weave Linen (3 fibre, 1.2 h) until `townLinenTarget`
  (4), Sew Flax Tunic (2 linen, 2 h) until `townClothesTarget` (4), Sew Leather Vest (2 leather,
  2.5 h) until `townVestTarget` (2), only while the tannery can spare leather (`TownSpareLeather`:
  its shoe shelves at their target and a vest's leather and one more in town; the leather stays in
  the tannery's store until a vest is sewn). Fibre and linen a cell each left of the door (priority
  7: the farm's barn is 4), the clothes rack two rows right of it (clothes don't stack), the staff's
  tap. One worker, slack while nothing can be made.
- **Engine, found on the way** (every town lot):
  - Farm work went to the nearest cell in any farm, then the work giver gave up if that cell wasn't
    this worker's: a flax farm's one farmhand idled with ripe flax whenever a wheat cell lay nearer
    (28 harvests in the 14-day season). Till, tend, fertilize, water, plant and harvest now skip
    cells the worker may not work while they look (78 after). The beet farm had the same.
  - A farm's stalks and sods are its own compost pile's: the flax farm's pile fetched the wheat
    farm's tilled grass a sod a trip across town, its farmhand walking it the whole first day.
  - The loom drops linen one at a time and a tunic takes a stack of two: with the town's haulers
    busy the singles lay by the loom for days while the tailor, "nothing to make", worked elsewhere.
    A tailor counts units for its slack test, so its worker stays and stacks them. Fibre and linen
    got a cell each: in a shared store the fibre filled it and the linen bill stopped for want of room.
  - **Hands go where the work is**: a farm with nothing growing or ripe and nothing worth sowing this
    season is slack (flax and beet from autumn, wheat in winter: its hands work anywhere), and a
    workplace with nobody and work to do takes over the worker of a slack lot
    (`TownLendSlackHands`). With 26 jobs for 23 people the lots drawn last got nobody: the full
    town's flax farm was never sown (0 flax harvests in 28 days, 13 people with nothing on; 27 and 6
    after).
- `town list` lines `clothes:` (average, threadbare, nothing on, put on, worn through, thrown out,
  on racks) and `tailor:` (flax harvests, linen, tunics, vests, fibre, leather, spare); inspector
  lines for the tailor (bills, fibre, linen, rack, leather to spare) and a farm out of season; the
  mover's clothing line shows its condition.
- Scenario `townclothing` (scenarios-check): a flax farm with ripe flax, a tailor with a cart of
  fibre, a tannery with spare leather, three homes, six people without needs, a 45 s day, clothes
  that last a day: flax pulled, linen woven, tunics sewn, worn clothes swapped at the rack.
- Save v146: the lot kinds, the queue step and three moodlets appended, the wear in a field the
  items already saved. Checked: town saves made by the v142 (master), v143 (brewery), v144 (kiln)
  and v145 (kegs) binaries audit clean, load with every resident dressed, take a flax farm and a
  tailor, run a day, save as v146 and load again; `--inspect --audit` 0 every time.

**Measured** (seed 1, deterministic): the 23-person town of the kegs' table (road stub 97,26-98,37)
plus a road stub 97,16-98,25 in every row; flax farm 99,37-104,41 (6x5, 22 field cells, one hand),
tailor 90,23-96,29 (7x7); the full town adds the brewery, beet farm, kiln, pits, woodlot and
woodshop of that table (26 jobs for 23 people), "and a home" one more at 90,16-96,21 (25 people).
One 56-day run per row, the 28-day `town list` taken at tick 604800, four at a time on a 4-core VM.
"PR #9 build" rows: the same layout on the v145 binary (no clothes wear). Clothes at the end:
nothing on / threadbare; put on from a rack / worn through / thrown out worn. No row sewed a vest:
the shoes take all the leather (about 7 hides a month).

| 28 days | mood (run avg) | harvests | wheat imported | nothing on / threadbare | flax harvests | linen / tunics | put on / worn through / thrown out | drinks: draft / bottles | ms/tick |
|---|---|---|---|---|---|---|---|---|---|
| PR #9 build, control | 49.2% | 357 | 180 | - | - | - | - | - | 0.70 |
| control (no clothing lots) | 47.7% | 358 | 200 | 13 / 6 | - | - | 0 / 13 / 0 | - | 0.69 |
| + flax farm + tailor | 48.9% | 339 | 220 | 0 / 1 | 55 | 36 / 18 | 18 / 0 / 18 | - | 0.71 |
| PR #9 build, full drinks town | 48.6% | 244 | 960 | - | - | - | - | 171 / 285 | 0.81 |
| full autarky town | 48.6% | 254 | 800 | 6 / 5 | 27 | 16 / 8 | 8 / 6 / 8 | 189 / 287 | 0.89 |
| ... and a home (25 people) | 49.7% | 267 | 840 | 0 / 6 | 47 | 29 / 14 | 14 / 0 / 14 | 226 / 309 | 0.90 |

| 56 days | mood (run avg) | harvests | wheat imported | nothing on / threadbare | flax harvests | linen / tunics | put on / worn through / thrown out | drinks: draft / bottles | ms/tick |
|---|---|---|---|---|---|---|---|---|---|
| PR #9 build, control | 49.5% | 839 | 280 | - | - | - | - | - | 0.60 |
| control (no clothing lots) | 45.4% | 781 | 320 | 23 / 0 | - | - | 0 / 23 / 0 | - | 0.59 |
| + flax farm + tailor | 48.9% | 691 | 340 | 1 / 0 | 135 | 89 / 44 | 40 / 2 / 39 | - | 0.60 |
| PR #9 build, full drinks town | 49.0% | 600 | 1360 | - | - | - | - | 455 / 593 | 0.73 |
| full autarky town | 48.2% | 526 | 1480 | 3 / 6 | 75 | 45 / 22 | 22 / 15 / 10 | 503 / 611 | 0.77 |
| ... and a home (25 people) | 49.1% | 591 | 1520 | 1 / 0 | 120 | 77 / 38 | 38 / 10 / 29 | 525 / 667 | 0.82 |
| tried: `clothesLife` 56, flax farm + tailor | 49.3% | 714 | 400 | 0 / 0 | 145 | 58 / 27 | 23 / 0 / 23 | - | 0.62 |
| tried: `clothesLife` 56, full town | 48.9% | 524 | 1440 | 3 / 0 | 69 | 41 / 20 | 20 / 7 / 16 | 483 / 630 | 0.81 |

- **Without a tailor the town goes unclad**: 13 of 23 by day 28, all of them by day 56. Mood
  49.5 -> 45.4% over 56 days against the PR #9 build, and harvests -7% (mood slows work,
  `GetMoodSpeedMult`). Like the shoes before a tannery.
- **One flax farm and a tailor keep 23 people dressed**: 44 tunics sewn and 40 put on in 56 days,
  1 person unclad at the end, mood 48.9% (3.5 points over the control at 56 days, 0.6 under the PR
  #9 build's control, where clothes never wore). The cost is the two hands: harvests 781 -> 691
  (-12%). Flax is the limit: 135 harvests (55 in the first season), the fibre used up by the end of
  each winter.
- **The full town**: with 26 jobs for 23 people the clothing lots run on borrowed hands (slack pit,
  kiln, woodlot and farm workers): 75 flax harvests, 22 tunics, 3 unclad and 6 threadbare at day 56,
  mood 48.2% (the PR #9 build's drinks town 49.0%). One more home (25 people) staffs every lot: 120
  flax harvests, 38 tunics, 1 unclad, mood 49.1%, harvests back to 591. Drinks and burgers are not
  hurt by the clothing lots (503 / 611 drinks against 455 / 593).
- **Tuning tried, `clothesLife` 56** (two town years): the clothing town wants 27 tunics instead of
  44 and leaves 113 fibre unused (the flax farm is then twice what it needs); the full town is short
  all the same (its flax hands are the limit, not the wear). Kept at 40: one flax farm just covers 23
  people. Levers if the full town matters: a second flax farm, a home more, `clothesLife`.
- **Speed**: the clothes tick looks at a few movers a tick (as shoes): the control runs 0.59-0.60
  ms/tick over 56 days in both builds.

Open after this: vests need leather to spare (a second tannery, or more culls), a coat (leather and
cloth), clothes for the season once the Town has body temperature, a second use for flax (sacks,
rope), tools wearing out.

**With this, burgers, cola and simple clothing all close in Town.** Next: machines and power (a
waterwheel first, #4 of the proposed order below), and Town coins and prices.

## Plan: livestock in Town, toward a hamburgerland (2026-12-12)

Goal: a town that raises its own burger by itself, like farm -> mill -> bakery -> market
already runs. Each step is a new lot kind (`LotKind` in `town.h`, appended: it is saved as a
number) or a rule in `TownTick`, each with a scenario in `scenarios-check`. What exists to build
on: tame cows (`SpawnLivestockAt`, `MakeLivestock`), breeding capped by grass, pens of railings +
`CELL_GATE`, troughs filled by the refuel job, `JOBTYPE_MILK`, slaughter by marking, the
butcher workshop and its yield table (`butchering.c`, one default row today), Cook Meat,
`ITEM_BURGER` (City 1999 stock only), Town's straw (`townStraw`, now all to compost).

0. **Baseline.** Headless starter town, 56 days, `--day-budget` + `town list`: bread, hunger,
   imports, straw and compost. Numbers to compare every later step against.
1. **Pasture lot** (`LOT_PASTURE`). Stamped like the farm: a railing ring with a gate on the road
   side, a trough near the gate, a hay store (straw, dried grass), a tap. Starts with a few cows;
   the grass rule keeps the herd to what the lot feeds. Herders are its workers (`beds` from the
   pasture size): fill the trough, milk, only inside their lot on shift (`TownJobAllowed`).
   Scenario `townpasture`: 30 days, herd steady, no cow out, trough used when grass runs low.
2. **Hay from the farms.** Straw goes to the pasture's hay store first, the rest to compost (a
   setting for the split). Winter check: a season with no regrowth, cows live on straw, compost
   still keeps the fields fed. Later maybe a hay crop (mown grass field).
3. **Butcher lot** (`LOT_BUTCHER`): butcher workshop + stove + a cold store. The town culls by
   itself: a `TownTick` rule marks a cow for slaughter when the herd is over what the pasture
   feeds (oldest adult first; setting for the margin), so the herd stays steady and meat comes
   out at the grass's pace. Per-species yields: a cow gives more than a rabbit (cow ~8 meat + 1
   hide; tune against the herd's growth). Meat cooked at the stove.
4. **Burgers.** Recipe "Make Burgers": bread + cooked meat -> burger (at the butcher's counter or a
   diner lot). The market sells more than bread: its bread-only rule becomes a list of town foods
   (bread, burger, milk), so people pick one up. Check: burgers eaten per day, bread imports,
   nobody hungrier than the baseline.
5. **Milk to the market.** Herders' pots go to the market's chilled shelves, empty pots back (pot
   return exists). Milk spoils in 2 days: later a dairy (cheese, butter) to keep it.
6. **Later:** hides -> tanning -> leather (exists; pays off with wear and tear), cow / calf look,
   manure into the compost (built 2026-12-15, "Manure into the compost").

**Step 0, baseline (2026-12-12, before any of it):** `--headless --game town --set townStarter 6
--ticks 1209600 --day-budget --exec-end "town list"` (56 days, 21 min wall clock, 1.06 ms/tick).
12 people, nobody starved or stuck, 4 without a job (the lots offer 8 jobs, 0 free), 607 harvests, stock 1718 wheat / 26 flour / 34 bread, imported 320
wheat + **2700 flour** (the mill can't keep up while wheat piles up: 1718 in stock), 0 bread
wasted, 6 straw, 231 compost loads spread. Day budget per person (avg): sleep 7.2 h, work 2.9,
walking to work 1.8, walking to needs 4.0 (bed 1.6), eat 0.7, idle 5.7; meals 1.4 / drinks
4.3 a day. Worth its own look: the flour imports with a full barn.

Order: 0-1-2 first (a pasture that lasts a year is the base of everything else), then 3-4 (the
burger), then 5.

**The user's answers (2026-12-12):**
- The player draws the pasture, the butcher and later a milker / cheesemaker lot: the starter
  street doesn't get them.
- Culling: not decided yet (automatic or marked by hand). Build the butcher so both can work
  (a lot setting), decide when step 3 is played.
- Livestock gets sexes: a calf needs a bull in the herd. Goes with step 1 (the pasture's
  starting herd: cows and a bull).
- Burgers are made at their own place (a diner lot), not at the butcher's.
- Cow, bull and calf: stand-in looks for now.

## Proposed order

1. **Livestock**: largest loop for its size, the kind of interlocking system the vision is about.
2. **Wear**: gives every chain lasting demand. Built for shoes (v142), bottles, cups and kegs
   (v144-v145) and clothes (v146, with a flax farm and a tailor in Town: the third pillar closes).
3. **Cola** (sugar beet, syrup, bottles): built in Town 2026-12-26 (v143, brewery, beet farm,
   returnable bottles; v144 the glass kiln, peat and sand pits: bottles from the town's own sand;
   v145 wooden kegs and cups from a woodlot and a woodshop: the diner on draft).
4. **Machines and power** (waterwheel first: water already flows). **Next**, with Town coins and
   prices (the town's shops free today; standing decision: whole neutral coins, price 0 = free).

Before any of it: a headless run of the Town and island games with `--day-budget` to see which of
today's chains a colony actually keeps going.

## Open questions for the user

- ~~Which lens is this for?~~ **Answered 2026-12-04: Town first, heading for a "hamburgerland"**
  (a town that grows, raises and makes its own burger). Next livestock steps should land in Town
  (a farm lot with a pasture, a dairy, a butcher shop), not only in scenarios.
- How 20th century: farm-scale (tractor-free, horses) or factory-scale (bottling line, belts)?
