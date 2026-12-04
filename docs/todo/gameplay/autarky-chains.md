# Autarky chains: burgers, cola and clothing from your own land

Status: **idea** (written 2026-12-04, from reading the code; nothing built for it yet).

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
| **Cola** | `ITEM_SODA` / `ITEM_EMPTY_CAN` exist only as City 1999 shop stock and trash. Real drinks: herbal tea, berry juice, boiled water | no: no sugar crop, no syrup or fizz, no bottles or cans made |
| **Simple clothing** | flax field -> flax fibre (+ seed) -> loom -> linen -> tailor -> flax tunic; grass -> cloth -> grass tunic; hide -> tanning rack -> leather -> vest / coat. Workers dress (`JOBTYPE_EQUIP_CLOTHING`) | yes, field to body. But clothes never wear out: no lasting demand |

## What's missing

1. **Livestock** (biggest gap). Animals that breed, pens to keep them (fences / gates; doors
   already stop animals), feed from your own fields or grazing, slaughter on order. Closes the
   burger, gives hides (leather), manure (the compost / fertilise step exists), and needs feed
   crops: ties farm and animals into one loop.
2. **Wear and tear.** Clothes and tools wear out (tools have quality, `tool_quality.c`, but no
   wear), so chains keep running instead of finishing once.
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

## Proposed order

1. **Livestock**: largest loop for its size, the kind of interlocking system the vision is about.
2. **Wear**: gives every chain lasting demand.
3. **Cola** (sugar beet, syrup, bottles).
4. **Machines and power** (waterwheel first: water already flows).

Before any of it: a headless run of the Town and island games with `--day-budget` to see which of
today's chains a colony actually keeps going.

## Open questions for the user

- Which lens is this for? Town (citizens running a food economy) and the colony + sims cross
  both fit; survival less.
- How 20th century: farm-scale (tractor-free, horses) or factory-scale (bottling line, belts)?
