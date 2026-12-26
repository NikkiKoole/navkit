# NavKit now

> Read this first: what the project is today, in one minute. Keep it short and current
> (rewrite it, don't append; the changelog is "Recently active" in `todo/INDEX.md`).
> Last updated 2026-12-26.

## What this is

NavKit started as a 3D grid pathfinding library (`nav/`: A*, HPA*). A Dwarf-Fortress-like
colony sim grew on top of it: movers, jobs, items, stockpiles, workshops, water, fire, heat,
needs, social behaviour.

**The heart is `vision/vision.md`** (Koyaanisqatsi: watch systems interact, no fantasy, a closed
loop by necessity, logistics and entropy instead of combat, industrial pastoral). The user
confirmed on 2026-11-26 that it still holds.

**There is no single "the game" yet, on purpose.** The games and scenarios are *lenses*: each
one is a way of playing that pulls systems out of the engine and tests them. Two directions
meet in the middle:

- **bottom-up**, from bare survival (Cataclysm-like: one person, hunger, cold, scrounging)
- **top-down**, from a whole city (Town, City 1999, cars and roads)

The design is still in flux. Pick work that makes the engine better for *every* lens, not one.

## The lenses

| Lens | What it is | State | Where we are |
|---|---|---|---|
| Survival | One settler, 128x128 wilderness, fog of war | live | `todo/gameplay/` (survival-*), INDEX |
| Island | Three settlers on a generated island; survival rules | live | `todo/world/island.md` |
| Dollhouse | Two people in an apartment: needs, mood, stations | live | `todo/dollhouse-domestic-life.md` |
| Sandbox | Empty map, every tool, draw freely | live | - |
| Town | City builder where every citizen is a mover; growing its own food (livestock, dairy, smokehouse), drinks (brewery: beer, cola in returnable bottles blown at its own glass kiln, on draft at the diner from wooden kegs) and clothes (flax farm, tailor; clothes and shoes wear out) | live, active | `vision/town.md` "Where we are" |
| City 1999 | One homeless person in a city: bins, cans, coins | paused (scenarios `trash`, `bottlerun`) | `vision/city-1999.md` "Where we are" |
| Cars | 2x2 steering cars on a lane network, road tool | experiment, branch `cars-experiment` | `research/cars-experiment.md` (on that branch) |
| Galerij | A block of flats: 8 households, front doors, friends visiting | scenarios `galerij`, `visiting` (newest) | `todo/architecture/ownership-and-access.md` "Where we are" |
| Scenarios | ~80 dev/test setups (`--scenario list`) | dev | `src/core/scenarios.c` |

Engine threads that the lenses share (each doc has its own state):
social behaviour (`todo/social/noticing.md`), action queue (`todo/architecture/action-queue-and-need-index.md`),
explosions (`todo/world/explosions.md`, paused), throwing (`todo/gameplay/throwing.md`),
water and tide (`todo/world/water.md`, `todo/world/tide.md` parked), belts and trains
(`todo/world/conveyors.md`, `todo/world/trains.md`; 2-wide track spike `todo/world/trains-wide.md`), big worlds (`todo/architecture/chunked-world-plan.md`),
infrastructure: doors, locks, mechanisms, pipes (`todo/world/infrastructure.md`: doors open / closed / locked
and the door chore built, visiting built, levers / pressure plates / links built (save v125, built and
linked in play, the user's tiles), pipes laid by movers; gates built: livestock pens, `todo/gameplay/autarky-chains.md`), ownership and access: who may enter, use, take
what, where (`todo/architecture/ownership-and-access.md`: core + households built; Town's beds and City 1999's
shops to move onto it). Behaviours we hope to see emerge: `vision/hoped-for-behaviours.md`.

## Next

Two threads are live. Pick by what the user asks for; both serve every lens.

### Town autarky chains (active since 2026-12-12)

"Hamburgerland": a town that grows, raises and makes its own burger from field and herd.
Built: livestock in Town, the smokehouse (v139), the dairy (v140), rot that follows the
temperature (`tempSpoil`), stack ages averaged on merge, and the hauling fixes the dairy's cheese
turned up (slot cache, "until N" bills, town workers on shift). A town year: no bread wasted,
cheese on target, audit clean; butcher meat rot 28 -> 9 a year (slot cache fix + a third
chilled meat row, 2026-12-15), 111 burgers. Cellar parked (Town first, fridges do it there).
Manure (v141, 2026-12-15): cows drop it, the pasture's muck heap composts it, haulers take the
compost to the farms: fields richer (172 -> 207 in 28 days). A farmhand per 16 field cells, not 24
(2026-12-16): 28 days harvests 220 -> 297.
Society (2026-12-15): the social need is on in the Town: company at work and at home, and lonely
people go out to the diner (shared tables) and ask someone along (`social/joint-activities.md`
"Going out"); the herd is company for its herder; loneliness comes over days, not a day
(2026-12-16: nobody lonely in a month). The diner is still quiet: eating out is built (`townEatOut`) but
with two pastures, quick burgers and an unburdened butcher the town eats 10-18 a day (was 1;
`town days` shows the chain per day). Eaters stay on at the diner for company (mood 47.6 -> 56.7%); the diner makes cheese sandwiches from the dairy's cheese too, and people tire of the same food (they pick something else: diner meals +11%). Shoes wear by walking; a tannery tans the butcher's hides and makes shoes (v142: nobody barefoot, mood 47.6 -> 55.8%).
Drinks (v143, 2026-12-26): a Brewery lot brews beer (wheat) and cola (sugar beet from a Beet Farm
lot) into reusable glass bottles (a starter crate of 32); the diner and supermarket shelve them,
people take one as a treat (cola by day, beer after dark, with a meal at the diner), drop the
empty where they drank, haulers bring it back to be refilled. 28 days: ~300-400 bottles drunk,
98-100% of the empties back; after tuning (one beet farmhand, drink moodlets +2 / +3 in company)
mood 48.9 -> 49.3% over the run, harvests -12%.
Glass (v144, 2026-12-26): Peat Pit and Sand Pit lots (a seam stamped on any ground, dug while the
town is short) and a Glass Kiln lot (burn peat to charcoal, melt sand to glass, blow bottles while
the town has fewer than 48 a brewery); one bottle in fifty breaks when drunk. 28 days: without a
kiln the town is down to 26 bottles, with one it holds 50 (24 blown, 6 broken), harvests -13%
for the work. Crafts now keep their progress when a need calls the crafter away (every lens).
Draft (v145, 2026-12-26): a Woodlot lot (a managed grove of pines, felled into logs while the
town is short) and a Woodshop lot (sawmill and carpenter: planks, wooden kegs, wooden cups); the
brewery fills kegs (8 servings), the diner's keg tap pours them into cups, people drink draft
before bottles there and the bottles go out through the supermarket. Cups and kegs wear slowly
(1 in 100, 1 in 20). 56 days: the kegs-only town serves 1198 drinks against the glass town's 766
for the same harvests (both about -25% on the control), mood 49.7 against 48.4%. Engine fix on
the way: passive workshops no longer hold their own output (a tap kept its empty kegs for good).
Clothes (v146, 2026-12-26): clothes wear while worn (every lens: a flax tunic 40 game days, leather
longer); town people arrive dressed and fetch fresh clothes from a Tailor lot's rack (loom: linen
from a Flax Farm lot's fibre; bench: tunics, vests from leather the tannery can spare). 56 days, 23
people: without a tailor all unclad, mood 45.4%; with a flax farm and a tailor 1 unclad, 48.9%,
harvests -12% for the two hands. Engine on the way: farm work goes to the farm's own hands, farms
out of season and other slack lots lend their workers to a workplace with nobody.
**Burgers, cola and simple clothing now all close in Town.** Next: machines and power (a
waterwheel, autarky #4) and Town coins and prices. Where we are: `todo/gameplay/autarky-chains.md`.

### One UI for many ways of playing

**The default to design around (the user, 2026-11-29): the colony + sims cross.** A small group
where every person matters, steered with colony tools plus direct orders to one person.

Built: the **plan** per person ("what will she do next, and why", steps coloured by source,
`src/entities/plan.c`, 2026-11-29), the **face strip** (2026-11-30), the games table, settings /
commands / verbs as table rows, the find palette (home of every dev setting and command),
selection + inspector, and on 2026-12-04 the left tool column (group > tool > choice, now / order
for every order tool), the dock layer (`src/ui/dock.c`), speed bar, game menu (Esc), Fence tool,
locked tools greyed with what they need.

**Left, roughly in order:**
1. **Object menu on the thing clicked**: built for dollhouse 2026-12-14 (sleep / toilet / drink /
   sit / eat / pick up / go, Shift appends). Next for it: cook at THIS stove, other games.
2. **Sticky unlocks**: once a tool was available it stays (greyed with what it needs); today
   `GameToolStateOf` asks `available()` every frame, so a button locks again when you spend below it.
3. Job labels that read badly ("Deliver To Ws Carcass"): a `JobPlanLabel` per job type.
4. Plan editing: drag to reorder your own steps, remove one.
5. From `todo/ui-redesign.md` "Plan 2026-12-04": regroup Structure, tool shape (line / rect /
   brush / single), real icons, inspector and clock onto the dock, a start screen.

Plans: `todo/ui/game-structure.md` step 7, `todo/ui-redesign.md`, `todo/ui/find-palette.md`.
Sketches live in **dreamengine**: `docs/design/navkit-ui-sketches.md`,
`docs/design/nk-navkit-wishlist.md`, and the playable `tools/carts/nk-*.c` carts.

## Standing decisions (the user's calls)

- The dev UI (TAB) is an overlay over any game, never a mode; it doesn't change the rules.
- A game's `start()` sets every rule toggle it relies on.
- Belts are core, as long as games without belts pay about nothing for them.
- The daily rhythm is soft: it comes from world facts (light, needs), not clock rules.
- Movers stay naive about the tide (being cut off by it is a feature).
- Explosions: no injuries, no grenades.
- Money is whole neutral coins (no guilders, no cents); price 0 = free.
- Pie menu: parked.
- Livestock / dairy / the autarky chains are for Town first, heading for a "hamburgerland": a
  town that grows, raises and makes its own burger from field and herd (2026-12-04).
- Railings and gates are their own build tool (Fence), not wall / door recipes, for now (2026-12-04).
- Esc on the open game menu quits, Space continues (2026-12-04).

## Ground rules for sessions

- Several sessions work in parallel on master: commit only your own files, by explicit list.
- Before committing: `make test` and `make scenarios-check`.
- When you finish something: one line under "Recently active" in `todo/INDEX.md`, and update
  this page if the lenses, their states or the next focus changed.
