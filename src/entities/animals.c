#include "animals.h"
#include "../simulation/balance.h"
#include "items.h"
#include "../world/grid.h"
#include "../world/cell_defs.h"
#include "../core/time.h"
#include "../simulation/water.h"
#include "../simulation/groundwear.h"
#include "../entities/mover.h"  // For CELL_SIZE, movers[], moverCount
#include "../../experiments/steering/steering.h"
#include <stdlib.h>
#include <string.h>
#include "../core/event_log.h"
#include "town.h"
#include "stockpiles.h"
#include <math.h>

// Globals
Animal animals[MAX_ANIMALS];
int animalCount = 0;
bool animalRespawnEnabled = true;
int animalTargetPopulation = 8;
float animalSpawnIntervalGH = 24.0f;  // one respawn attempt per game day

// Scares (ScareAnimal): transient, kept beside the saved Animal struct
float animalScareHours = 1.5f;   // ~9 cells of running
static float animalScareTimer[MAX_ANIMALS];
static float animalScareX[MAX_ANIMALS], animalScareY[MAX_ANIMALS];
float animalDazeHours = 1.5f;
static float animalDazeTimer[MAX_ANIMALS];
static float animalVelX[MAX_ANIMALS], animalVelY[MAX_ANIMALS];   // measured each tick
float animalFleeSpeed = 1.3f;

// Livestock (animals.h)
AnimalLife animalLife[MAX_ANIMALS];
const SpeciesDef speciesDefs[SPECIES_COUNT] = {
    [SPECIES_WILD] = { "Grazer", "Grazer", 0.0f, 0.25f, "Grazer" },
    [SPECIES_COW]  = { "Cow",    "Calf",   96.0f, 0.2f, "Bull" },   // grown in 4 days; 5 bites a day
};
float livestockHungerHours = 24.0f;
float livestockStarveHours = 72.0f;
float livestockBreedDays = 6.0f;
float livestockBreedGrass = 60.0f;
float livestockMilkDays = 10.0f;
float livestockUdderHours = 12.0f;
int milkingsDone = 0;
float livestockDungBites = 5.0f;
int dungDropped = 0;
int milkUnitsMade = 0;

void LivestockSetMale(int idx, bool male) {
    if (idx < 0 || idx >= MAX_ANIMALS || !animalLife[idx].tame) return;
    animalLife[idx].male = male ? 1 : 0;
    if (male) { animalLife[idx].milkHours = 0.0f; animalLife[idx].udder = 0.0f; }
}

void LivestockStartMilk(int idx) {
    if (idx < 0 || idx >= MAX_ANIMALS || !animalLife[idx].tame || animalLife[idx].male) return;
    animalLife[idx].milkHours = livestockMilkDays * 24.0f;
}

bool LivestockReadyToMilk(int idx) {
    if (idx < 0 || idx >= animalCount || !animals[idx].active) return false;
    const AnimalLife* l = &animalLife[idx];
    return l->tame && l->species == SPECIES_COW && !l->male && l->milkHours > 0.0f && l->udder >= 1.0f &&
           !AnimalIsYoung(idx) && animals[idx].reservedByHunter < 0 && !animals[idx].markedForHunt;
}
float grazeRegrowHours = 48.0f;

void AnimalLifeReset(int idx) {
    if (idx < 0 || idx >= MAX_ANIMALS) return;
    memset(&animalLife[idx], 0, sizeof(animalLife[idx]));
    animalLife[idx].fullness = 1.0f;
}

bool AnimalIsYoung(int idx) {
    if (idx < 0 || idx >= MAX_ANIMALS) return false;
    const AnimalLife* l = &animalLife[idx];
    return l->species != SPECIES_WILD && l->species < SPECIES_COUNT &&
           l->ageHours < speciesDefs[l->species].adultHours;
}

const char* AnimalName(int idx) {
    if (idx < 0 || idx >= MAX_ANIMALS) return "Animal";
    const AnimalLife* l = &animalLife[idx];
    if (l->species != SPECIES_WILD && l->species < SPECIES_COUNT)
        return AnimalIsYoung(idx) ? speciesDefs[l->species].youngName
             : l->male ? speciesDefs[l->species].maleName : speciesDefs[l->species].name;
    return animals[idx].type == ANIMAL_PREDATOR ? "Predator" : "Grazer";
}

int CountWildAnimals(void) {
    int n = 0;
    for (int i = 0; i < animalCount; i++) if (animals[i].active && !animalLife[i].tame) n++;
    return n;
}

// Grass grows on the ground cell: the dirt under an animal standing on it (z - 1), or the cell
// itself on a z 0 map (designations.c reads it the same way)
static int GrassZ(int x, int y, int z) {
    return (z > 0 && CellIsSolid(GRID(x, y, z - 1))) ? z - 1 : z;
}
static VegetationType GrassAt(int x, int y, int z) {
    VegetationType v = GetVegetation(x, y, GrassZ(x, y, z));
    return v <= VEG_GRASS_TALLER ? v : VEG_NONE;   // reeds aren't grazed
}

// Trample the ground under a moving animal: a tick's wear with a chance of 60 / dayLength. Animals
// walk at a pace per game hour (speed * 60 / dayLength), so on a longer day they spend more ticks
// on each cell: wear per tick wore a town pasture (360 s day) bare in days, where the pasture
// balance (grazing, the grass rule) was set on a 60 s day. This keeps the wear per cell crossed
// the same at every day length.
static void AnimalTrample(int cx, int cy, int cz) {
    float p = dayLength > 0.0f ? 60.0f / dayLength : 1.0f;
    if (p >= 1.0f || (float)(rand() % 10000) < p * 10000.0f) TrampleGround(cx, cy, cz);
}

// Is this animal looking for food? Wild grazers always graze; tame ones until they're full
static bool AnimalWantsGrass(const Animal* a) {
    int idx = (int)(a - animals);
    return !animalLife[idx].tame || animalLife[idx].fullness < 0.9f;
}

// What goes in comes out: after a bite a tame animal drops a pat (manure) now and then, one every
// livestockDungBites bites on average (a cow eats ~5 a day), where it stands: for the compost.
// Not while plenty lies about already: a town pasture keeps what its dung heap holds and a few
// more (TownDungRoom), elsewhere up to DUNG_NEARBY_MAX pats within DUNG_NEARBY_RADIUS cells.
#define DUNG_NEARBY_MAX 4
#define DUNG_NEARBY_RADIUS 6
static void LivestockMaybeDung(const Animal* a, int cx, int cy, int cz) {
    if (livestockDungBites <= 0.0f || !animalLife[a - animals].tame) return;
    if ((float)(rand() % 10000) >= 10000.0f / livestockDungBites) return;
    // Not on a store's cell (the hay store, the dung heap): a loose pat there blocks the slot, and
    // the store's free count only hears of it at the next job pass
    float px = cx * CELL_SIZE + CELL_SIZE * 0.5f, py = cy * CELL_SIZE + CELL_SIZE * 0.5f;
    if (IsPositionInStockpile(px, py, cz, NULL)) return;
    int room = TownDungRoom(cx, cy, cz);
    if (room < 0) {
        int near = 0;
        float r = DUNG_NEARBY_RADIUS * CELL_SIZE;
        for (int i = 0; i < itemHighWaterMark && near < DUNG_NEARBY_MAX; i++) {
            const Item* it = &items[i];
            if (!it->active || it->type != ITEM_MANURE || (int)it->z != cz) continue;
            if (fabsf(it->x - a->x) <= r && fabsf(it->y - a->y) <= r) near += it->stackCount;
        }
        room = DUNG_NEARBY_MAX - near;
    }
    if (room <= 0) return;
    if (SpawnItem(px, py, (float)cz, ITEM_MANURE) >= 0) dungDropped++;
}

// One bite: the grass goes down a level (and grows back, groundwear.c) and the animal fills up
static void AnimalBite(Animal* a, int cx, int cy, int cz) {
    int gz = GrassZ(cx, cy, cz);
    float regrowWear = grazeRegrowHours / (wearRecoveryInterval > 0 ? wearRecoveryInterval : 1.0f) * wearDecayRate;
    if (!GrazeGround(cx, cy, gz, (int)regrowWear)) return;
    AnimalLife* l = &animalLife[a - animals];
    if (l->tame && l->species < SPECIES_COUNT) {
        l->fullness += speciesDefs[l->species].fullnessPerBite;
        if (l->fullness > 1.0f) l->fullness = 1.0f;
        LivestockMaybeDung(a, cx, cy, cz);
    }
}

// Shared context steering instance (cleared per-animal per-tick)
static ContextSteering steeringCtx;
static bool steeringCtxInitialized = false;

int SpawnAnimal(AnimalType type, int spawnZ, AnimalBehavior behavior) {
    // Find a free slot
    int slot = -1;
    for (int i = 0; i < animalCount; i++) {
        if (!animals[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        if (animalCount >= MAX_ANIMALS) return -1;
        slot = animalCount++;
    }

    // Find random walkable cell on given z-level
    int attempts = 200;
    while (attempts-- > 0) {
        int cx = rand() % gridWidth;
        int cy = rand() % gridHeight;
        int cz = spawnZ;
        if (IsCellWalkableAt(cz, cy, cx) && GetWaterLevel(cx, cy, cz) == 0) {
            Animal* a = &animals[slot];
            a->x = (cx + 0.5f) * CELL_SIZE;
            a->y = (cy + 0.5f) * CELL_SIZE;
            a->z = (float)cz;
            a->type = type;
            a->state = ANIMAL_IDLE;
            a->behavior = behavior;
            a->active = true;
            a->speed = ANIMAL_SPEED;
            a->stateTimer = 0.0f;
            a->grazeTimer = 0.0f;
            a->animPhase = (float)(rand() % 1000) / 1000.0f * 6.28f;
            a->targetCellX = cx;
            a->targetCellY = cy;
            a->velX = 0.0f;
            a->velY = 0.0f;
            a->wanderAngle = (float)(rand() % 1000) / 1000.0f * 6.28f;
            a->targetAnimalIdx = -1;
            a->markedForHunt = false;
            a->reservedByHunter = -1;
            animalScareTimer[slot] = animalDazeTimer[slot] = 0.0f;
            animalVelX[slot] = animalVelY[slot] = 0.0f;
            if (type == ANIMAL_PREDATOR) a->speed = 80.0f;
            AnimalLifeReset(slot);
            return slot;
        }
    }
    if (slot == animalCount - 1 && !animals[slot].active) animalCount--;   // no cell: give the slot back
    return -1;
}

// An animal at a given cell (for maps with height, where SpawnAnimal's one z level doesn't
// fit). Returns its index, -1 when the pool is full.
int SpawnAnimalAt(AnimalType type, AnimalBehavior behavior, int cx, int cy, int cz) {
    int slot = -1;
    for (int i = 0; i < animalCount; i++) {
        if (!animals[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        if (animalCount >= MAX_ANIMALS) return -1;
        slot = animalCount++;
    }
    Animal* a = &animals[slot];
    memset(a, 0, sizeof(*a));
    a->x = (cx + 0.5f) * CELL_SIZE;
    a->y = (cy + 0.5f) * CELL_SIZE;
    a->z = (float)cz;
    a->type = type;
    a->state = ANIMAL_IDLE;
    a->behavior = behavior;
    a->active = true;
    a->speed = type == ANIMAL_PREDATOR ? 80.0f : ANIMAL_SPEED;
    a->animPhase = (float)(rand() % 1000) / 1000.0f * 6.28f;
    a->targetCellX = cx;
    a->targetCellY = cy;
    a->wanderAngle = (float)(rand() % 1000) / 1000.0f * 6.28f;
    a->targetAnimalIdx = -1;
    a->reservedByHunter = -1;
    animalScareTimer[slot] = animalDazeTimer[slot] = 0.0f;
    animalVelX[slot] = animalVelY[slot] = 0.0f;
    AnimalLifeReset(slot);
    return slot;
}

int SpawnLivestockAt(AnimalSpecies species, int cx, int cy, int cz, bool adult) {
    if (species <= SPECIES_WILD || species >= SPECIES_COUNT) return -1;
    int idx = SpawnAnimalAt(ANIMAL_GRAZER, BEHAVIOR_STEERING_GRAZER, cx, cy, cz);
    if (idx < 0) return -1;
    MakeLivestock(idx, species, adult);
    return idx;
}

void MakeLivestock(int idx, AnimalSpecies species, bool adult) {
    if (idx < 0 || idx >= animalCount || species <= SPECIES_WILD || species >= SPECIES_COUNT) return;
    animals[idx].type = ANIMAL_GRAZER;
    animals[idx].behavior = BEHAVIOR_STEERING_GRAZER;
    AnimalLife* l = &animalLife[idx];
    l->species = (uint8_t)species;
    l->tame = 1;
    l->fullness = 1.0f;
    l->ageHours = adult ? speciesDefs[species].adultHours : 0.0f;
    // A spawned adult waits a while before its first young, so a new herd doesn't calve at once
    l->breedHours = livestockBreedDays * 24.0f * (adult ? 0.5f + 0.5f * (float)(rand() % 1000) / 1000.0f : 1.0f);
}

void ClearAnimals(void) {
    animalCount = 0;
    for (int i = 0; i < MAX_ANIMALS; i++) {
        animals[i].active = false;
        animalScareTimer[i] = animalDazeTimer[i] = 0.0f;
        animalVelX[i] = animalVelY[i] = 0.0f;
        AnimalLifeReset(i);
    }
}

void ScareAnimal(int animalIdx, float fromX, float fromY) {
    if (animalIdx < 0 || animalIdx >= animalCount || !animals[animalIdx].active) return;
    animalScareTimer[animalIdx] = GameHoursToGameSeconds(animalScareHours);
    animalScareX[animalIdx] = fromX;
    animalScareY[animalIdx] = fromY;
}

bool AnimalScared(int animalIdx) {
    if (animalIdx < 0 || animalIdx >= animalCount || !animals[animalIdx].active) return false;
    return animalScareTimer[animalIdx] > 0.0f;
}

void DazeAnimal(int animalIdx, float fromX, float fromY) {
    if (animalIdx < 0 || animalIdx >= animalCount || !animals[animalIdx].active) return;
    Animal* a = &animals[animalIdx];
    animalDazeTimer[animalIdx] = GameHoursToGameSeconds(animalDazeHours);
    animalScareTimer[animalIdx] = 0.0f;   // scared once it comes to
    animalScareX[animalIdx] = fromX;
    animalScareY[animalIdx] = fromY;
    a->velX = a->velY = 0.0f;
}

bool AnimalDazed(int animalIdx) {
    if (animalIdx < 0 || animalIdx >= animalCount || !animals[animalIdx].active) return false;
    return animalDazeTimer[animalIdx] > 0.0f;
}

void AnimalVelocity(int animalIdx, float* vx, float* vy) {
    *vx = *vy = 0.0f;
    if (animalIdx < 0 || animalIdx >= animalCount || !animals[animalIdx].active) return;
    *vx = animalVelX[animalIdx];
    *vy = animalVelY[animalIdx];
}

// The scare source if this animal is scared (pixels)
// Moved last tick (pixels per game second above a slow shuffle)
static bool AnimalMoving(const Animal* a) {
    int i = (int)(a - animals);
    return animalVelX[i] * animalVelX[i] + animalVelY[i] * animalVelY[i] > 4.0f * 4.0f;
}

static bool AnimalScareFrom(const Animal* a, float* x, float* y) {
    int i = (int)(a - animals);
    if (animalScareTimer[i] <= 0.0f) return false;
    *x = animalScareX[i]; *y = animalScareY[i];
    return true;
}

// Steering a scared animal: the danger sits just behind it (on the line to where the stone came
// from, so a far thrower still counts as close) and it wants to be a few cells the other way.
static void AnimalSteerScared(ContextSteering* ctx, Vector2 pos, float fromX, float fromY) {
    float dx = fromX - pos.x, dy = fromY - pos.y;
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 0.001f) { dx = 1.0f; dy = 0.0f; d = 1.0f; }
    dx /= d; dy /= d;
    Vector2 behind = { pos.x + dx * CELL_SIZE * 2.0f, pos.y + dy * CELL_SIZE * 2.0f };
    ctx_danger_threats(ctx, pos, &behind, 1, CELL_SIZE * 6.0f, CELL_SIZE * 10.0f);
    Vector2 away = { pos.x - dx * CELL_SIZE * 4.0f, pos.y - dy * CELL_SIZE * 4.0f };
    ctx_interest_seek(ctx, pos, away, 1.0f);
}

int CountActiveAnimals(void) {
    int count = 0;
    for (int i = 0; i < animalCount; i++) {
        if (animals[i].active) count++;
    }
    return count;
}

void KillAnimal(int animalIdx) {
    if (animalIdx < 0 || animalIdx >= animalCount) return;
    Animal* a = &animals[animalIdx];
    if (!a->active) return;
    float x = a->x;
    float y = a->y;
    float z = a->z;
    a->active = false;
    // Spawn carcass at animal's death position: a grown cow or bull gives a cow carcass (more meat)
    bool cow = animalLife[animalIdx].tame && animalLife[animalIdx].species == SPECIES_COW && !AnimalIsYoung(animalIdx);
    SpawnItem(x, y, z, cow ? ITEM_COW_CARCASS : ITEM_CARCASS);
}

int GetAnimalAtGrid(int x, int y, int z) {
    for (int i = 0; i < animalCount; i++) {
        Animal* a = &animals[i];
        if (!a->active) continue;
        if ((int)a->z != z) continue;
        int ax = (int)(a->x / CELL_SIZE);
        int ay = (int)(a->y / CELL_SIZE);
        // Tolerance of 1 cell for animals between cells
        if (abs(ax - x) <= 1 && abs(ay - y) <= 1) return i;
    }
    return -1;
}

// Animals don't open doors: a closed door (CELL_DOOR) stops them like a wall. Open doors let
// them through; a locked door is a wall anyway (docs/todo/world/infrastructure.md step 1).
static bool AnimalCellBlocked(int x, int y, int z) {
    CellType cell = GRID(x, y, z);
    return CellBlocksMovement(cell) || cell == CELL_DOOR || cell == CELL_GATE   // a gate: people only
        || (CELL_FLAGS(x, y, z) & CELL_FLAG_WORKSHOP_BLOCK);
}

static bool AnimalLineClear(float fx, float fy, int tx, int ty, int z);
static bool AnimalCellOpen(int x, int y, int z);
static bool AnimalRouteStep(int cx, int cy, int z, int tx, int ty, int* outX, int* outY);

// Scan nearby cells for the best grass to walk to: taller grass, closer, ties broken at random
// (a plain "first tallest" walked every grazer into the top-left corner of a field and kept it
// there once that grass was eaten). Grass in plain sight from (fx, fy) (pixels) first; grass
// behind something (a wall, a doorway) only when none is in sight and a short route leads there
// (grass on the far side of a pen wall pulled penned cows into the corner, starving, before).
// Returns true if found, sets outX/outY
static bool ScanForGrassFrom(float fx, float fy, int cz, int radius, int* outX, int* outY) {
    int cx = (int)(fx / CELL_SIZE), cy = (int)(fy / CELL_SIZE);
    int bestX = -1, bestY = -1, bestScore = -1000000;
    int hidX = -1, hidY = -1, hidScore = -1000000;

    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            int nx = cx + dx;
            int ny = cy + dy;
            if (nx < 0 || nx >= gridWidth || ny < 0 || ny >= gridHeight) continue;
            if (!AnimalCellOpen(nx, ny, cz)) continue;   // walkable, no closed door or gate, no water
            if (GetWaterLevel(nx, ny, cz) > 0) continue;

            int veg = (int)GrassAt(nx, ny, cz);
            if (veg <= 0) continue;
            int dist = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
            int score = veg * 4 - dist * 3 + rand() % 3;
            if (score <= bestScore && score <= hidScore) continue;
            if (AnimalLineClear(fx, fy, nx, ny, cz)) {
                if (score > bestScore) { bestScore = score; bestX = nx; bestY = ny; }
            } else if (score > hidScore) {
                hidScore = score; hidX = nx; hidY = ny;
            }
        }
    }

    if (bestX >= 0) {
        *outX = bestX;
        *outY = bestY;
        return true;
    }
    int sx, sy;
    if (hidX >= 0 && AnimalRouteStep(cx, cy, cz, hidX, hidY, &sx, &sy)) {
        *outX = hidX;
        *outY = hidY;
        return true;
    }
    return false;
}

static bool ScanForGrass(int cx, int cy, int cz, int radius, int* outX, int* outY) {
    return ScanForGrassFrom((cx + 0.5f) * CELL_SIZE, (cy + 0.5f) * CELL_SIZE, cz, radius, outX, outY);
}

// A trough with hay a hungry tame animal can get to (within TROUGH_SEARCH_RADIUS, in sight or a
// short route away): its furniture index and the open cell beside it nearest the animal; -1 = none
#define TROUGH_SEARCH_RADIUS 24
#define TROUGH_EAT_REACH 1.4f   // cells from the trough's centre: close enough to eat from it
int troughBites = 0;            // bites tame animals took from troughs (not saved; scenarios read it)
static int LivestockTroughFor(const Animal* a, int cz, int* outX, int* outY) {
    int cx = (int)(a->x / CELL_SIZE), cy = (int)(a->y / CELL_SIZE);
    int best = -1;
    float bestD = 1e30f;
    static const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    for (int fi = 0; fi < furnitureHighWater; fi++) {
        const Furniture* f = &furniture[fi];
        if (!f->active || f->z != cz || GetFurnitureDef(f->type)->feedBites == 0 || furnitureFeed[fi] < 1.0f) continue;
        if (abs(f->x - cx) > TROUGH_SEARCH_RADIUS || abs(f->y - cy) > TROUGH_SEARCH_RADIUS) continue;
        for (int d = 0; d < 4; d++) {
            int sx = f->x + dirs[d][0], sy = f->y + dirs[d][1];
            if (sx < 0 || sy < 0 || sx >= gridWidth || sy >= gridHeight || !AnimalCellOpen(sx, sy, cz)) continue;
            float dx = (sx + 0.5f) * CELL_SIZE - a->x, dy = (sy + 0.5f) * CELL_SIZE - a->y;
            float dd = dx * dx + dy * dy;
            if (dd >= bestD) continue;
            int rx, ry;
            if (!AnimalLineClear(a->x, a->y, sx, sy, cz) && !AnimalRouteStep(cx, cy, cz, sx, sy, &rx, &ry)) continue;
            bestD = dd; best = fi; *outX = sx; *outY = sy;
        }
    }
    return best;
}

// Close enough to trough fi to eat from it
static bool AnimalAtTrough(const Animal* a, int fi) {
    if (fi < 0) return false;
    float dx = (furniture[fi].x + 0.5f) * CELL_SIZE - a->x, dy = (furniture[fi].y + 0.5f) * CELL_SIZE - a->y;
    return dx * dx + dy * dy <= (TROUGH_EAT_REACH * CELL_SIZE) * (TROUGH_EAT_REACH * CELL_SIZE);
}

// Check if the target cell is still valid for walking to
static bool IsTargetValid(int tx, int ty, int tz) {
    if (tx < 0 || tx >= gridWidth || ty < 0 || ty >= gridHeight) return false;
    return AnimalCellOpen(tx, ty, tz);   // walkable, no closed door or gate, no water
}

// ============================================================================
// Simple Grazer Behavior (original state machine)
// ============================================================================

// Check if a specific mover is actively on a hunt job
static bool IsMoverHunting(int moverIdx) {
    if (moverIdx < 0 || moverIdx >= moverCount) return false;
    Mover* m = &movers[moverIdx];
    if (!m->active || m->currentJobId < 0) return false;
    Job* job = GetJob(m->currentJobId);
    return job && job->active && job->type == JOBTYPE_HUNT;
}

static void BehaviorSimpleGrazer(Animal* a, float dt) {
    // Frozen while being attacked by hunter
    if (a->state == ANIMAL_BEING_HUNTED) return;

    int cz = (int)a->z;
    int cx = (int)(a->x / CELL_SIZE);
    int cy = (int)(a->y / CELL_SIZE);

    // Trample ground, while on the move (as movers do): standing or grazing on a cell every tick
    // wore it to bare dirt for days (a resting herd ruined its own pasture)
    if (cx >= 0 && cx < gridWidth && cy >= 0 && cy < gridHeight && AnimalMoving(a)) {
        AnimalTrample(cx, cy, cz);
    }

    // Flee from whatever scared it (a stone), else from a hunter actively hunting it
    float threatX = 0.0f, threatY = 0.0f;
    bool scared = AnimalScareFrom(a, &threatX, &threatY);
    bool threat = scared;
    if (!threat && a->reservedByHunter >= 0 && IsMoverHunting(a->reservedByHunter)
        && (int)movers[a->reservedByHunter].z == cz) {
        threat = true;
        threatX = movers[a->reservedByHunter].x;
        threatY = movers[a->reservedByHunter].y;
    }
    if (threat) {
        {
            float dx = threatX - a->x;
            float dy = threatY - a->y;
            float distSq = dx * dx + dy * dy;
            float detectRadius = CELL_SIZE * 10.0f;
            if ((scared || distSq < detectRadius * detectRadius) && distSq > 0.01f) {
                // Flee: move away from it
                float dist = sqrtf(distSq);
                float fleeSpeed = a->speed * animalFleeSpeed * (60.0f / dayLength) * dt;
                float ox = a->x, oy = a->y;
                a->x -= (dx / dist) * fleeSpeed;
                a->y -= (dy / dist) * fleeSpeed;
                if (!IsTargetValid((int)(a->x / CELL_SIZE), (int)(a->y / CELL_SIZE), cz)) {
                    a->x = ox; a->y = oy;   // cornered: a wall or water that way
                }
                // Clamp to grid bounds
                float margin = CELL_SIZE * 0.5f;
                if (a->x < margin) a->x = margin;
                if (a->y < margin) a->y = margin;
                if (a->x > (gridWidth - 0.5f) * CELL_SIZE) a->x = (gridWidth - 0.5f) * CELL_SIZE;
                if (a->y > (gridHeight - 0.5f) * CELL_SIZE) a->y = (gridHeight - 0.5f) * CELL_SIZE;
                a->state = ANIMAL_WALKING;
                return;
            }
        }
    }

    switch (a->state) {
    case ANIMAL_IDLE: {
        a->stateTimer += dt;
        if (a->stateTimer >= GameHoursToGameSeconds(ANIMAL_IDLE_TIME_GH)) {
            // Scan for grass
            int tx, ty;
            if (ScanForGrass(cx, cy, cz, ANIMAL_SCAN_RADIUS, &tx, &ty)) {
                // If grass is at current cell, start grazing
                if (tx == cx && ty == cy) {
                    a->state = ANIMAL_GRAZING;
                    a->stateTimer = 0.0f;
                    a->grazeTimer = 0.0f;
                } else {
                    a->state = ANIMAL_WALKING;
                    a->stateTimer = 0.0f;
                    a->targetCellX = tx;
                    a->targetCellY = ty;
                }
            } else {
                // No grass nearby — wander to random walkable neighbor
                int dirs[4][2] = {{0,-1},{1,0},{0,1},{-1,0}};
                int start = rand() % 4;
                for (int i = 0; i < 4; i++) {
                    int d = (start + i) % 4;
                    int nx = cx + dirs[d][0];
                    int ny = cy + dirs[d][1];
                    if (IsTargetValid(nx, ny, cz)) {
                        a->state = ANIMAL_WALKING;
                        a->stateTimer = 0.0f;
                        a->targetCellX = nx;
                        a->targetCellY = ny;
                        break;
                    }
                }
                // If all blocked, just reset idle timer
                a->stateTimer = 0.0f;
            }
        }
        break;
    }

    case ANIMAL_WALKING: {
        if (!IsTargetValid(a->targetCellX, a->targetCellY, cz)) {
            a->state = ANIMAL_IDLE;
            a->stateTimer = 0.0f;
            break;
        }

        float targetX = (a->targetCellX + 0.5f) * CELL_SIZE;
        float targetY = (a->targetCellY + 0.5f) * CELL_SIZE;
        float dx = targetX - a->x;
        float dy = targetY - a->y;
        float dist = sqrtf(dx * dx + dy * dy);

        if (dist < 2.0f) {
            // Arrived
            a->x = targetX;
            a->y = targetY;
            VegetationType veg = GrassAt(a->targetCellX, a->targetCellY, cz);
            if (veg > VEG_NONE) {
                a->state = ANIMAL_GRAZING;
                a->stateTimer = 0.0f;
                a->grazeTimer = 0.0f;
            } else {
                a->state = ANIMAL_IDLE;
                a->stateTimer = 0.0f;
            }
        } else {
            // Move toward target
            float moveAmount = a->speed * (60.0f / dayLength) * dt;
            if (moveAmount > dist) moveAmount = dist;
            a->x += (dx / dist) * moveAmount;
            a->y += (dy / dist) * moveAmount;
        }
        break;
    }

    case ANIMAL_GRAZING: {
        a->grazeTimer += dt;
        if (a->grazeTimer >= GameHoursToGameSeconds(ANIMAL_GRAZE_TIME_GH)) {
            a->grazeTimer = 0.0f;
            AnimalBite(a, cx, cy, cz);
            // Check if more to eat here
            VegetationType veg = GrassAt(cx, cy, cz);
            if (veg > VEG_NONE) {
                // Keep grazing
            } else {
                // Look for more grass
                int tx, ty;
                if (ScanForGrass(cx, cy, cz, ANIMAL_SCAN_RADIUS, &tx, &ty)) {
                    a->state = ANIMAL_WALKING;
                    a->stateTimer = 0.0f;
                    a->targetCellX = tx;
                    a->targetCellY = ty;
                } else {
                    a->state = ANIMAL_IDLE;
                    a->stateTimer = 0.0f;
                }
            }
        }
        break;
    }
    default: break;
    }
}

// ============================================================================
// Steering Grazer Behavior (context steering)
// ============================================================================

#define STEERING_MAX_WALLS 200
#define STEERING_WALL_SCAN 5        // 5x5 grid scan radius
#define STEERING_MAX_SPEED 60.0f
#define STEERING_MAX_FORCE 200.0f
#define STEERING_PERSONAL_SPACE (CELL_SIZE * 1.0f)
#define STEERING_MOVER_FLEE_RADIUS (CELL_SIZE * 3.0f)
#define STEERING_WALL_LOOKAHEAD (CELL_SIZE * 1.5f)
#define STEERING_GRAZE_SPEED_THRESHOLD 10.0f

// Sample nearby blocked cells and convert to wall edge segments
static int SampleNearbyWalls(Animal* a, Wall* outWalls, int maxWalls) {
    int count = 0;
    int cz = (int)a->z;
    int cx = (int)(a->x / CELL_SIZE);
    int cy = (int)(a->y / CELL_SIZE);
    int halfScan = STEERING_WALL_SCAN / 2;

    for (int dy = -halfScan; dy <= halfScan; dy++) {
        for (int dx = -halfScan; dx <= halfScan; dx++) {
            int nx = cx + dx;
            int ny = cy + dy;
            if (nx < 0 || nx >= gridWidth || ny < 0 || ny >= gridHeight) continue;

            bool blocked = AnimalCellBlocked(nx, ny, cz);
            bool hasWater = GetWaterLevel(nx, ny, cz) > 0;
            if (!blocked && !hasWater) continue;
            {
                // Convert cell to 4 edge wall segments (pixel coords)
                float x0 = nx * CELL_SIZE;
                float y0 = ny * CELL_SIZE;
                float x1 = x0 + CELL_SIZE;
                float y1 = y0 + CELL_SIZE;

                if (count + 4 > maxWalls) return count;

                // Top edge
                outWalls[count++] = (Wall){{ x0, y0 }, { x1, y0 }};
                // Bottom edge
                outWalls[count++] = (Wall){{ x0, y1 }, { x1, y1 }};
                // Left edge
                outWalls[count++] = (Wall){{ x0, y0 }, { x0, y1 }};
                // Right edge
                outWalls[count++] = (Wall){{ x1, y0 }, { x1, y1 }};
            }
        }
    }
    return count;
}

// Can an animal walk on (x, y, z): walkable, no closed door, no water
static bool AnimalCellOpen(int x, int y, int z) {
    if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) return false;
    return IsCellNudgeableAt(z, y, x) && !AnimalCellBlocked(x, y, z) && GetWaterLevel(x, y, z) == 0;
}

// Straight line from (fx, fy) (pixels) to the centre of cell (tx, ty) over open cells only
static bool AnimalLineClear(float fx, float fy, int tx, int ty, int z) {
    float gx = (tx + 0.5f) * CELL_SIZE, gy = (ty + 0.5f) * CELL_SIZE;
    float dx = gx - fx, dy = gy - fy;
    int steps = (int)(sqrtf(dx * dx + dy * dy) / (CELL_SIZE * 0.25f)) + 1;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i / steps;
        if (!AnimalCellOpen((int)((fx + dx * t) / CELL_SIZE), (int)((fy + dy * t) / CELL_SIZE), z)) return false;
    }
    return true;
}

// First cell of a 4-connected route from (cx, cy) to (tx, ty) over open cells, searched in a
// small box round the animal. Context steering alone can't get through a one-cell gap (its
// wall danger rays need the animal almost exactly lined up), so an animal whose goal is out of
// sight walks the route cell by cell, as a mover walks its path. False if there is none.
#define ANIMAL_ROUTE_R (ANIMAL_SCAN_RADIUS + 2)
#define ANIMAL_ROUTE_W (2 * ANIMAL_ROUTE_R + 1)
static bool AnimalRouteStep(int cx, int cy, int z, int tx, int ty, int* outX, int* outY) {
    if (abs(tx - cx) > ANIMAL_ROUTE_R || abs(ty - cy) > ANIMAL_ROUTE_R) return false;
    signed char from[ANIMAL_ROUTE_W * ANIMAL_ROUTE_W];   // direction taken into each cell, -1 unseen
    short queue[ANIMAL_ROUTE_W * ANIMAL_ROUTE_W];
    memset(from, -1, sizeof(from));
    static const int ddx[4] = {0, 1, 0, -1}, ddy[4] = {-1, 0, 1, 0};
    int ox = cx - ANIMAL_ROUTE_R, oy = cy - ANIMAL_ROUTE_R;
    int start = (cy - oy) * ANIMAL_ROUTE_W + (cx - ox), goal = (ty - oy) * ANIMAL_ROUTE_W + (tx - ox);
    int head = 0, tail = 0;
    from[start] = 4;
    queue[tail++] = (short)start;
    while (head < tail) {
        int c = queue[head++];
        if (c == goal) break;
        int lx = c % ANIMAL_ROUTE_W, ly = c / ANIMAL_ROUTE_W;
        for (int d = 0; d < 4; d++) {
            int nx = lx + ddx[d], ny = ly + ddy[d];
            if (nx < 0 || ny < 0 || nx >= ANIMAL_ROUTE_W || ny >= ANIMAL_ROUTE_W) continue;
            int n = ny * ANIMAL_ROUTE_W + nx;
            if (from[n] >= 0 || !AnimalCellOpen(ox + nx, oy + ny, z)) continue;
            from[n] = (signed char)d;
            queue[tail++] = (short)n;
        }
    }
    if (from[goal] < 0 || goal == start) return false;
    int c = goal;   // walk back to the cell right after the start
    for (;;) {
        int d = from[c];
        int px = c % ANIMAL_ROUTE_W - ddx[d], py = c / ANIMAL_ROUTE_W - ddy[d];
        int p = py * ANIMAL_ROUTE_W + px;
        if (p == start) break;
        c = p;
    }
    *outX = ox + c % ANIMAL_ROUTE_W;
    *outY = oy + c / ANIMAL_ROUTE_W;
    return true;
}

static void BehaviorSteeringGrazer(Animal* a, float dt) {
    // Frozen while being attacked by hunter
    if (a->state == ANIMAL_BEING_HUNTED) return;

    if (!steeringCtxInitialized) {
        ctx_init(&steeringCtx, 8);
        steeringCtxInitialized = true;
    }

    int cz = (int)a->z;
    int cx = (int)(a->x / CELL_SIZE);
    int cy = (int)(a->y / CELL_SIZE);

    // Trample ground, while on the move (as movers do): standing or grazing on a cell every tick
    // wore it to bare dirt for days (a resting herd ruined its own pasture)
    if (cx >= 0 && cx < gridWidth && cy >= 0 && cy < gridHeight && AnimalMoving(a)) {
        AnimalTrample(cx, cy, cz);
    }

    // Pre-scan for nearby predators AND hunters (need count before building boid for speed boost)
    Vector2 predatorPositions[MAX_ANIMALS];
    int predatorCount = 0;
    float nearestPredatorDistSq = 1e18f;
    for (int i = 0; i < animalCount; i++) {
        Animal* other = &animals[i];
        if (!other->active || other->type != ANIMAL_PREDATOR) continue;
        if ((int)other->z != cz) continue;
        float dx = other->x - a->x;
        float dy = other->y - a->y;
        float distSq = dx * dx + dy * dy;
        float awareRadiusSq = (CELL_SIZE * 10.0f) * (CELL_SIZE * 10.0f);
        if (distSq < awareRadiusSq) {
            predatorPositions[predatorCount++] = (Vector2){ other->x, other->y };
            if (distSq < nearestPredatorDistSq) nearestPredatorDistSq = distSq;
        }
    }
    // Detect hunter mover as predator-level threat
    bool tame = animalLife[a - animals].tame;   // the colony's: lets people come close
    if (!tame && a->reservedByHunter >= 0 && IsMoverHunting(a->reservedByHunter)) {
        Mover* hunter = &movers[a->reservedByHunter];
        if ((int)hunter->z == cz) {
            float dx = hunter->x - a->x;
            float dy = hunter->y - a->y;
            float distSq = dx * dx + dy * dy;
            float awareRadiusSq = (CELL_SIZE * 10.0f) * (CELL_SIZE * 10.0f);
            if (distSq < awareRadiusSq && predatorCount < MAX_ANIMALS) {
                predatorPositions[predatorCount++] = (Vector2){ hunter->x, hunter->y };
                if (distSq < nearestPredatorDistSq) nearestPredatorDistSq = distSq;
            }
        }
    }
    // Scared (a stone hit it): runs like from a predator (steered below)
    float scareX = 0.0f, scareY = 0.0f;
    bool scared = AnimalScareFrom(a, &scareX, &scareY);
    bool panicked = predatorCount > 0 || scared;

    // Build boid from animal state — speed boost when fleeing
    Boid boid;
    boid.pos = (Vector2){ a->x, a->y };
    boid.vel = (Vector2){ a->velX, a->velY };
    float animalSpeedScale = 60.0f / dayLength;
    if (panicked) {
        boid.maxSpeed = STEERING_MAX_SPEED * animalFleeSpeed * animalSpeedScale;
        boid.maxForce = STEERING_MAX_FORCE * 1.5f * animalSpeedScale;
    } else {
        boid.maxSpeed = STEERING_MAX_SPEED * animalSpeedScale;
        boid.maxForce = STEERING_MAX_FORCE * animalSpeedScale;
    }

    ctx_clear(&steeringCtx);

    // --- Interest: seek grass (suppressed when panicked) ---
    bool followingRoute = false;   // walking a grid route (through a doorway): no wall danger rays
    // Hungry and standing on grass: stop and eat it before looking further (picking a new best
    // cell every tick kept grazers walking past the grass, too fast to ever graze)
    bool settle = !panicked && AnimalWantsGrass(a) && cx >= 0 && cx < gridWidth && cy >= 0 && cy < gridHeight &&
                  GrassAt(cx, cy, cz) > VEG_NONE;
    // A hungry tame animal at a trough with hay eats there (the grass check below would walk it off)
    int trough = -1;
    bool atTrough = false;
    const AnimalLife* life = &animalLife[a - animals];
    if (!panicked && life->tame && AnimalWantsGrass(a)) {
        int tsx, tsy;
        trough = LivestockTroughFor(a, cz, &tsx, &tsy);
        atTrough = AnimalAtTrough(a, trough) && life->fullness < 0.9f;
        if (atTrough) settle = true;
    }
    if (!panicked && !settle) {
        int grassX, grassY;
        bool foundGrass = AnimalWantsGrass(a) && ScanForGrassFrom(a->x, a->y, cz, ANIMAL_SCAN_RADIUS, &grassX, &grassY);
        // A hungry tame animal grazed its patch bare: look further across its pen
        if (!foundGrass && life->tame && AnimalWantsGrass(a))
            foundGrass = ScanForGrassFrom(a->x, a->y, cz, ANIMAL_SCAN_RADIUS * 3, &grassX, &grassY);
        // No grass left, or getting hungry: the trough (hay), if there is one with some in it
        int tsx = -1, tsy = -1;
        if (trough >= 0 && (!foundGrass || life->fullness < 0.3f)) trough = LivestockTroughFor(a, cz, &tsx, &tsy);
        else trough = -1;
        if (trough >= 0) {
            Vector2 standPos = { (tsx + 0.5f) * CELL_SIZE, (tsy + 0.5f) * CELL_SIZE };
            int stepX, stepY;
            if (!AnimalLineClear(a->x, a->y, tsx, tsy, cz) && AnimalRouteStep(cx, cy, cz, tsx, tsy, &stepX, &stepY)) {
                standPos = (Vector2){ (stepX + 0.5f) * CELL_SIZE, (stepY + 0.5f) * CELL_SIZE };
                followingRoute = true;
            }
            ctx_interest_seek(&steeringCtx, boid.pos, standPos, 1.0f);
        } else if (foundGrass) {
            Vector2 grassPos = { (grassX + 0.5f) * CELL_SIZE, (grassY + 0.5f) * CELL_SIZE };
            int stepX, stepY;
            if (!AnimalLineClear(a->x, a->y, grassX, grassY, cz) &&
                AnimalRouteStep(cx, cy, cz, grassX, grassY, &stepX, &stepY)) {
                grassPos = (Vector2){ (stepX + 0.5f) * CELL_SIZE, (stepY + 0.5f) * CELL_SIZE };
                followingRoute = true;
            }
            ctx_interest_seek(&steeringCtx, boid.pos, grassPos, 1.0f);
        } else {
            SteeringOutput wanderOut = steering_wander(&boid, 15.0f, 30.0f, 3.0f, &a->wanderAngle);
            if (wanderOut.linear.x != 0 || wanderOut.linear.y != 0) {
                Vector2 wanderDir = steering_vec_normalize(wanderOut.linear);
                ctx_interest_seek(&steeringCtx, boid.pos,
                    (Vector2){ boid.pos.x + wanderDir.x * CELL_SIZE * 2, boid.pos.y + wanderDir.y * CELL_SIZE * 2 },
                    0.5f);
            }
        }
    }

    // --- Interest: velocity momentum (stronger when fleeing to maintain escape direction) ---
    if (!settle) ctx_interest_velocity(&steeringCtx, boid.vel, panicked ? 0.5f : 0.3f);

    // --- Danger: walls ---
    Wall walls[STEERING_MAX_WALLS];
    int wallCount = SampleNearbyWalls(a, walls, STEERING_MAX_WALLS);
    if (wallCount > 0 && !followingRoute) {   // on a route the hard collision below keeps it off walls
        ctx_danger_walls(&steeringCtx, boid.pos, CELL_SIZE * 0.4f, walls, wallCount, STEERING_WALL_LOOKAHEAD);
    }

    // --- Danger: other animals (separation) + collect flocking neighbors ---
    Vector2 otherAnimalPositions[MAX_ANIMALS];
    Vector2 flockPositions[MAX_ANIMALS];
    Vector2 flockVelocities[MAX_ANIMALS];
    int otherAnimalCount = 0;
    int flockCount = 0;
    for (int i = 0; i < animalCount && otherAnimalCount < MAX_ANIMALS; i++) {
        Animal* other = &animals[i];
        if (!other->active || other == a) continue;
        if ((int)other->z != cz) continue;
        if (other->type == ANIMAL_PREDATOR) continue; // Already collected above
        float dx = other->x - a->x;
        float dy = other->y - a->y;
        float distSq = dx * dx + dy * dy;

        // Separation (close range)
        if (distSq < STEERING_PERSONAL_SPACE * STEERING_PERSONAL_SPACE * 4) {
            otherAnimalPositions[otherAnimalCount++] = (Vector2){ other->x, other->y };
        }

        // Flocking neighbors (wider range)
        float flockRadiusSq = (CELL_SIZE * 4.0f) * (CELL_SIZE * 4.0f);
        if (distSq < flockRadiusSq && other->type == ANIMAL_GRAZER) {
            flockPositions[flockCount] = (Vector2){ other->x, other->y };
            flockVelocities[flockCount] = (Vector2){ other->velX, other->velY };
            flockCount++;
        }
    }
    if (otherAnimalCount > 0) {
        ctx_danger_agents(&steeringCtx, boid.pos, otherAnimalPositions, otherAnimalCount,
            STEERING_PERSONAL_SPACE, STEERING_PERSONAL_SPACE * 1.5f);
    }

    // --- Interest: flocking (cohesion + alignment) ---
    if (flockCount > 0) {
        SteeringOutput flockOut = steering_flocking(&boid,
            flockPositions, flockVelocities, flockCount,
            STEERING_PERSONAL_SPACE,
            1.0f, 0.6f, 0.4f);
        if (flockOut.linear.x != 0 || flockOut.linear.y != 0) {
            Vector2 flockTarget = { boid.pos.x + flockOut.linear.x, boid.pos.y + flockOut.linear.y };
            ctx_interest_seek(&steeringCtx, boid.pos, flockTarget, 0.4f);
        }
    }

    if (scared) AnimalSteerScared(&steeringCtx, boid.pos, scareX, scareY);

    // --- Danger: predators (large radii for intense flee) ---
    if (predatorCount > 0) {
        ctx_danger_threats(&steeringCtx, boid.pos, predatorPositions, predatorCount,
            CELL_SIZE * 6.0f, CELL_SIZE * 10.0f);
    }

    // --- Danger: movers (flee) ---
    Vector2 moverPositions[64];
    int nearMoverCount = 0;
    for (int i = 0; i < moverCount && nearMoverCount < 64 && !tame; i++) {
        Mover* m = &movers[i];
        if (!m->active) continue;
        if ((int)m->z != cz) continue;
        float dx = m->x - a->x;
        float dy = m->y - a->y;
        if (dx * dx + dy * dy < STEERING_MOVER_FLEE_RADIUS * STEERING_MOVER_FLEE_RADIUS) {
            moverPositions[nearMoverCount++] = (Vector2){ m->x, m->y };
        }
    }
    if (nearMoverCount > 0) {
        ctx_danger_threats(&steeringCtx, boid.pos, moverPositions, nearMoverCount,
            STEERING_MOVER_FLEE_RADIUS * 0.5f, STEERING_MOVER_FLEE_RADIUS);
    }

    // --- Resolve direction and apply ---
    float speed = 0.0f;
    Vector2 dir = ctx_get_direction_smooth(&steeringCtx, &speed);

    // Apply direction as steering force
    if (speed > 0.01f) {
        Vector2 desired = { dir.x * boid.maxSpeed * speed, dir.y * boid.maxSpeed * speed };
        SteeringOutput steer;
        steer.linear = (Vector2){ desired.x - boid.vel.x, desired.y - boid.vel.y };
        steer.angular = 0;
        steering_apply(&boid, steer, dt);
    } else {
        // Decelerate
        boid.vel.x *= 0.9f;
        boid.vel.y *= 0.9f;
    }
    if (settle) { boid.vel.x *= 0.8f; boid.vel.y *= 0.8f; }   // pushed by the herd: still slows to graze

    // Hard wall collision resolution (prevents walking through walls)
    if (wallCount > 0) {
        steering_resolve_wall_collision(&boid, walls, wallCount, CELL_SIZE * 0.3f);
    }

    // Copy back to animal
    a->x = boid.pos.x;
    a->y = boid.pos.y;
    a->velX = boid.vel.x;
    a->velY = boid.vel.y;

    // Fallback: if still inside a blocked cell, push out
    {
        int newCx = (int)(a->x / CELL_SIZE);
        int newCy = (int)(a->y / CELL_SIZE);
        if (newCx >= 0 && newCx < gridWidth && newCy >= 0 && newCy < gridHeight) {
            if (AnimalCellBlocked(newCx, newCy, cz) || GetWaterLevel(newCx, newCy, cz) > 0) {
                // Revert to previous cell center
                a->x = (cx + 0.5f) * CELL_SIZE;
                a->y = (cy + 0.5f) * CELL_SIZE;
                a->velX = 0.0f;
                a->velY = 0.0f;
            }
        }
    }

    // Clamp to grid bounds
    float margin = CELL_SIZE * 0.5f;
    if (a->x < margin) { a->x = margin; a->velX = fabsf(a->velX); }
    if (a->y < margin) { a->y = margin; a->velY = fabsf(a->velY); }
    if (a->x > (gridWidth - 0.5f) * CELL_SIZE) { a->x = (gridWidth - 0.5f) * CELL_SIZE; a->velX = -fabsf(a->velX); }
    if (a->y > (gridHeight - 0.5f) * CELL_SIZE) { a->y = (gridHeight - 0.5f) * CELL_SIZE; a->velY = -fabsf(a->velY); }

    // --- Grazing: when moving slowly on a grass cell ---
    float currentSpeed = sqrtf(a->velX * a->velX + a->velY * a->velY);
    cx = (int)(a->x / CELL_SIZE);
    cy = (int)(a->y / CELL_SIZE);
    if (cx >= 0 && cx < gridWidth && cy >= 0 && cy < gridHeight) {
        if (atTrough && currentSpeed < STEERING_GRAZE_SPEED_THRESHOLD) {   // hay from the trough
            a->grazeTimer += dt;
            a->state = ANIMAL_GRAZING;
            if (a->grazeTimer >= GameHoursToGameSeconds(ANIMAL_GRAZE_TIME_GH)) {
                a->grazeTimer = 0.0f;
                AnimalLife* l = &animalLife[a - animals];
                if (FurnitureTakeBite(trough) && l->species < SPECIES_COUNT) {
                    l->fullness += speciesDefs[l->species].fullnessPerBite;
                    if (l->fullness > 1.0f) l->fullness = 1.0f;
                    troughBites++;
                    LivestockMaybeDung(a, cx, cy, cz);
                }
            }
            return;
        }
        if (currentSpeed < STEERING_GRAZE_SPEED_THRESHOLD) {
            VegetationType veg = GrassAt(cx, cy, cz);
            if (veg > VEG_NONE && AnimalWantsGrass(a)) {
                a->grazeTimer += dt;
                a->state = ANIMAL_GRAZING;
                if (a->grazeTimer >= GameHoursToGameSeconds(ANIMAL_GRAZE_TIME_GH)) {
                    a->grazeTimer = 0.0f;
                    AnimalBite(a, cx, cy, cz);
                }
                return; // Don't update state below
            }
        }
    }

    // Update visual state based on speed
    if (currentSpeed > STEERING_GRAZE_SPEED_THRESHOLD) {
        a->state = ANIMAL_WALKING;
        a->grazeTimer = 0.0f;
    } else {
        a->state = ANIMAL_IDLE;
        a->grazeTimer = 0.0f;
    }
}

// ============================================================================
// Predator Behavior (context steering)
// ============================================================================

#define PREDATOR_MAX_SPEED 80.0f
#define PREDATOR_MAX_FORCE 250.0f
#define PREDATOR_CATCH_DIST (CELL_SIZE * 0.5f)
#define PREDATOR_DETECT_RADIUS (CELL_SIZE * 10)
#define PREDATOR_REST_TIME_GH 1.0f   // game hours a predator rests after a kill

static void BehaviorPredator(Animal* a, float dt) {
    if (!steeringCtxInitialized) {
        ctx_init(&steeringCtx, 8);
        steeringCtxInitialized = true;
    }

    int cz = (int)a->z;
    int cx = (int)(a->x / CELL_SIZE);
    int cy = (int)(a->y / CELL_SIZE);

    // Trample ground, while on the move (as movers do): standing or grazing on a cell every tick
    // wore it to bare dirt for days (a resting herd ruined its own pasture)
    if (cx >= 0 && cx < gridWidth && cy >= 0 && cy < gridHeight && AnimalMoving(a)) {
        AnimalTrample(cx, cy, cz);
    }

    // Resting after kill
    if (a->state == ANIMAL_IDLE) {
        a->stateTimer += dt;
        // Decelerate while resting
        a->velX *= 0.9f;
        a->velY *= 0.9f;
        if (a->stateTimer >= GameHoursToGameSeconds(PREDATOR_REST_TIME_GH)) {
            a->state = ANIMAL_HUNTING;
            a->stateTimer = 0.0f;
        }
        return;
    }

    a->state = ANIMAL_HUNTING;

    // Build boid from animal state
    Boid boid;
    boid.pos = (Vector2){ a->x, a->y };
    boid.vel = (Vector2){ a->velX, a->velY };
    float predatorSpeedScale = 60.0f / dayLength;
    boid.maxSpeed = PREDATOR_MAX_SPEED * predatorSpeedScale;
    boid.maxForce = PREDATOR_MAX_FORCE * predatorSpeedScale;

    ctx_clear(&steeringCtx);

    // --- Find nearest prey ---
    int bestPrey = -1;
    float bestDistSq = PREDATOR_DETECT_RADIUS * PREDATOR_DETECT_RADIUS;
    for (int i = 0; i < animalCount; i++) {
        Animal* other = &animals[i];
        if (!other->active || other->type != ANIMAL_GRAZER) continue;
        if ((int)other->z != cz) continue;
        float dx = other->x - a->x;
        float dy = other->y - a->y;
        float distSq = dx * dx + dy * dy;
        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            bestPrey = i;
        }
    }
    // Scared (a stone hit it): no hunting, run from where it came from
    float scareX, scareY;
    bool scared = AnimalScareFrom(a, &scareX, &scareY);
    if (scared) bestPrey = -1;
    a->targetAnimalIdx = bestPrey;

    // --- Interest: pursue prey or wander ---
    if (bestPrey >= 0) {
        Animal* prey = &animals[bestPrey];
        Vector2 preyPos = { prey->x, prey->y };
        Vector2 preyVel = { prey->velX, prey->velY };
        ctx_interest_pursuit(&steeringCtx, boid.pos, boid.vel, preyPos, preyVel, 1.0f, 1.0f);
    } else {
        // Wander when no prey found
        SteeringOutput wanderOut = steering_wander(&boid, 15.0f, 30.0f, 3.0f, &a->wanderAngle);
        if (wanderOut.linear.x != 0 || wanderOut.linear.y != 0) {
            Vector2 wanderDir = steering_vec_normalize(wanderOut.linear);
            ctx_interest_seek(&steeringCtx, boid.pos,
                (Vector2){ boid.pos.x + wanderDir.x * CELL_SIZE * 2, boid.pos.y + wanderDir.y * CELL_SIZE * 2 },
                0.5f);
        }
    }

    if (scared) AnimalSteerScared(&steeringCtx, boid.pos, scareX, scareY);

    // --- Interest: velocity momentum (less than grazers for responsiveness) ---
    ctx_interest_velocity(&steeringCtx, boid.vel, 0.2f);

    // --- Danger: walls ---
    Wall walls[STEERING_MAX_WALLS];
    int wallCount = SampleNearbyWalls(a, walls, STEERING_MAX_WALLS);
    if (wallCount > 0) {
        ctx_danger_walls(&steeringCtx, boid.pos, CELL_SIZE * 0.4f, walls, wallCount, STEERING_WALL_LOOKAHEAD);
    }

    // --- Resolve direction and apply ---
    float speed = 0.0f;
    Vector2 dir = ctx_get_direction_smooth(&steeringCtx, &speed);

    if (speed > 0.01f) {
        Vector2 desired = { dir.x * boid.maxSpeed * speed, dir.y * boid.maxSpeed * speed };
        SteeringOutput steer;
        steer.linear = (Vector2){ desired.x - boid.vel.x, desired.y - boid.vel.y };
        steer.angular = 0;
        steering_apply(&boid, steer, dt);
    } else {
        boid.vel.x *= 0.9f;
        boid.vel.y *= 0.9f;
    }

    // Hard wall collision resolution
    if (wallCount > 0) {
        steering_resolve_wall_collision(&boid, walls, wallCount, CELL_SIZE * 0.3f);
    }

    // Copy back to animal
    a->x = boid.pos.x;
    a->y = boid.pos.y;
    a->velX = boid.vel.x;
    a->velY = boid.vel.y;

    // Fallback: if still inside a blocked cell, push out
    {
        int newCx = (int)(a->x / CELL_SIZE);
        int newCy = (int)(a->y / CELL_SIZE);
        if (newCx >= 0 && newCx < gridWidth && newCy >= 0 && newCy < gridHeight) {
            if (AnimalCellBlocked(newCx, newCy, cz) || GetWaterLevel(newCx, newCy, cz) > 0) {
                a->x = (cx + 0.5f) * CELL_SIZE;
                a->y = (cy + 0.5f) * CELL_SIZE;
                a->velX = 0.0f;
                a->velY = 0.0f;
            }
        }
    }

    // Clamp to grid bounds
    float margin = CELL_SIZE * 0.5f;
    if (a->x < margin) { a->x = margin; a->velX = fabsf(a->velX); }
    if (a->y < margin) { a->y = margin; a->velY = fabsf(a->velY); }
    if (a->x > (gridWidth - 0.5f) * CELL_SIZE) { a->x = (gridWidth - 0.5f) * CELL_SIZE; a->velX = -fabsf(a->velX); }
    if (a->y > (gridHeight - 0.5f) * CELL_SIZE) { a->y = (gridHeight - 0.5f) * CELL_SIZE; a->velY = -fabsf(a->velY); }

    // --- Catch prey ---
    if (bestPrey >= 0 && animals[bestPrey].active) {
        float dx = animals[bestPrey].x - a->x;
        float dy = animals[bestPrey].y - a->y;
        if (dx * dx + dy * dy < PREDATOR_CATCH_DIST * PREDATOR_CATCH_DIST) {
            KillAnimal(bestPrey);
            a->state = ANIMAL_IDLE;
            a->stateTimer = 0.0f;
            a->targetAnimalIdx = -1;
        }
    }
}

// ============================================================================
// Edge spawning + respawn tick
// ============================================================================

void SpawnAnimalAtEdge(AnimalType type, int spawnZ, AnimalBehavior behavior) {
    int slot = -1;
    for (int i = 0; i < animalCount; i++) {
        if (!animals[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        if (animalCount >= MAX_ANIMALS) return;
        slot = animalCount++;
    }

    int attempts = 200;
    while (attempts-- > 0) {
        int cx, cy;
        // Pick random edge cell
        int edge = rand() % 4;
        switch (edge) {
            case 0: cx = 0;               cy = rand() % gridHeight; break;
            case 1: cx = gridWidth - 1;    cy = rand() % gridHeight; break;
            case 2: cx = rand() % gridWidth; cy = 0;               break;
            default: cx = rand() % gridWidth; cy = gridHeight - 1;  break;
        }
        if (IsCellWalkableAt(spawnZ, cy, cx) && GetWaterLevel(cx, cy, spawnZ) == 0) {
            Animal* a = &animals[slot];
            a->x = (cx + 0.5f) * CELL_SIZE;
            a->y = (cy + 0.5f) * CELL_SIZE;
            a->z = (float)spawnZ;
            a->type = type;
            a->state = ANIMAL_IDLE;
            a->behavior = behavior;
            a->active = true;
            a->speed = ANIMAL_SPEED;
            a->stateTimer = 0.0f;
            a->grazeTimer = 0.0f;
            a->animPhase = (float)(rand() % 1000) / 1000.0f * 6.28f;
            a->targetCellX = cx;
            a->targetCellY = cy;
            a->velX = 0.0f;
            a->velY = 0.0f;
            a->wanderAngle = (float)(rand() % 1000) / 1000.0f * 6.28f;
            a->targetAnimalIdx = -1;
            a->markedForHunt = false;
            a->reservedByHunter = -1;
            if (type == ANIMAL_PREDATOR) a->speed = 80.0f;
            return;
        }
    }
}

static void AnimalRespawnTick(float dt) {
    static float respawnTimer = 0.0f;

    if (!animalRespawnEnabled) return;

    respawnTimer += dt;
    if (respawnTimer < GameHoursToGameSeconds(animalSpawnIntervalGH)) return;
    respawnTimer = 0.0f;

    int active = CountWildAnimals();   // the colony's own animals don't hold the wild ones back
    if (active >= animalTargetPopulation) return;

    // Count predators
    int predatorCount = 0;
    for (int i = 0; i < animalCount; i++) {
        if (animals[i].active && animals[i].type == ANIMAL_PREDATOR) predatorCount++;
    }

    // Doubled spawn rate when below 50% of target
    int spawnCount = (active < animalTargetPopulation / 2) ? 2 : 1;

    for (int s = 0; s < spawnCount && active + s < animalTargetPopulation; s++) {
        // 80% grazer, 20% predator (capped at 2 predators)
        bool spawnPredator = (rand() % 5 == 0) && predatorCount < 2;
        if (spawnPredator) {
            SpawnAnimalAtEdge(ANIMAL_PREDATOR, 1, BEHAVIOR_PREDATOR);
            predatorCount++;
        } else {
            SpawnAnimalAtEdge(ANIMAL_GRAZER, 1, BEHAVIOR_STEERING_GRAZER);
        }
    }
}

// ============================================================================
// Main tick dispatch
// ============================================================================

// Grass around a tame animal against its herd: the grass levels (short 1 .. taller 4) on open
// cells in sight within LIVESTOCK_GRASS_RADIUS, and the animals of its kind in that square
// (itself included), plus a town pasture's hay (TownHayGrass). Enough for young when
// grass >= livestockBreedGrass * (herd + 1).
#define LIVESTOCK_GRASS_RADIUS 8
bool LivestockGrassForYoung(int idx, int* outGrass, int* outHerd) {
    if (idx < 0 || idx >= animalCount || !animals[idx].active) return false;
    const Animal* a = &animals[idx];
    int cx = (int)(a->x / CELL_SIZE), cy = (int)(a->y / CELL_SIZE), cz = (int)a->z;
    int grass = 0, herd = 0;
    for (int dy = -LIVESTOCK_GRASS_RADIUS; dy <= LIVESTOCK_GRASS_RADIUS; dy++)
        for (int dx = -LIVESTOCK_GRASS_RADIUS; dx <= LIVESTOCK_GRASS_RADIUS; dx++) {
            int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) continue;
            int veg = (int)GrassAt(x, y, cz);
            if (veg <= 0 || !AnimalCellOpen(x, y, cz) || !AnimalLineClear(a->x, a->y, x, y, cz)) continue;
            grass += veg;
        }
    grass += TownHayGrass(cx, cy, cz);   // a town pasture's hay store counts too
    float reach = CELL_SIZE * (LIVESTOCK_GRASS_RADIUS + 0.5f);
    for (int j = 0; j < animalCount; j++) {
        if (!animals[j].active || !animalLife[j].tame || animalLife[j].species != animalLife[idx].species) continue;
        if ((int)animals[j].z != cz) continue;
        if (fabsf(animals[j].x - a->x) <= reach && fabsf(animals[j].y - a->y) <= reach) herd++;
    }
    if (outGrass) *outGrass = grass;
    if (outHerd) *outHerd = herd;
    return (float)grass >= livestockBreedGrass * (float)(herd + 1);
}

// Hunger, growing up, young, starving: tame animals only (wild ones keep their old rules)
static void LivestockLifeTick(int i, float dt) {
    AnimalLife* l = &animalLife[i];
    if (!l->tame || l->species <= SPECIES_WILD || l->species >= SPECIES_COUNT) return;
    float hours = dt / GameHoursToGameSeconds(1.0f);
    Animal* a = &animals[i];
    l->ageHours += hours;
    if (l->breedHours > 0.0f) l->breedHours -= hours;
    if (livestockHungerHours > 0.0f) {
        l->fullness -= hours / livestockHungerHours;
        if (l->fullness < 0.0f) l->fullness = 0.0f;
    }
    if (l->fullness <= 0.0f) {
        l->starveHours += hours;
        if (livestockStarveHours > 0.0f && l->starveHours >= livestockStarveHours) {
            EventLog("Animal %d (%s) starved at (%d,%d,%d)", i, AnimalName(i),
                     (int)(a->x / CELL_SIZE), (int)(a->y / CELL_SIZE), (int)a->z);
            KillAnimal(i);
            return;
        }
    } else if (l->fullness > 0.25f) {
        l->starveHours = 0.0f;
    }
    // Milk: while it gives milk (after a calf) and isn't hungry, the udder fills
    if (l->milkHours > 0.0f) {
        l->milkHours -= hours;
        if (l->milkHours <= 0.0f) { l->milkHours = 0.0f; l->udder = 0.0f; }
        else if (l->fullness > 0.3f && livestockUdderHours > 0.0f) {
            l->udder += hours / livestockUdderHours;
            if (l->udder > 1.0f) l->udder = 1.0f;
        }
    }
    // Young: a fed grown cow with a grown bull of her kind close by, every livestockBreedDays, when
    // the grass around can feed one more (else a pen booms and its whole herd starves at once)
    if (l->male || l->breedHours > 0.0f || l->fullness < 0.6f || AnimalIsYoung(i) || livestockBreedDays <= 0.0f) return;
    if (!LivestockGrassForYoung(i, NULL, NULL)) {
        l->breedHours = 12.0f;   // look again in half a day
        return;
    }
    int mate = -1;
    float reach = CELL_SIZE * 6.0f;
    for (int j = 0; j < animalCount && mate < 0; j++) {
        if (j == i || !animals[j].active || animalLife[j].species != l->species || !animalLife[j].tame) continue;
        if (!animalLife[j].male) continue;   // a bull
        if (AnimalIsYoung(j) || (int)animals[j].z != (int)a->z) continue;
        float dx = animals[j].x - a->x, dy = animals[j].y - a->y;
        if (dx * dx + dy * dy <= reach * reach) mate = j;
    }
    if (mate < 0) return;
    int cx = (int)(a->x / CELL_SIZE), cy = (int)(a->y / CELL_SIZE), cz = (int)a->z;
    int young = SpawnLivestockAt((AnimalSpecies)l->species, cx, cy, cz, false);
    if (young >= 0) LivestockSetMale(young, rand() % 2 == 0);
    l->breedHours = livestockBreedDays * 24.0f;
    l->fullness -= 0.2f;   // carrying and feeding the young costs her
    LivestockStartMilk(i);
    if (young >= 0) {
        animals[young].x = a->x + CELL_SIZE * 0.2f;
        animals[young].y = a->y;
        EventLog("Animal %d (%s) had young: %d at (%d,%d,%d)", i, AnimalName(i), young, cx, cy, cz);
    }
}

void AnimalsTick(float dt) {
    AnimalRespawnTick(dt);

    for (int i = 0; i < animalCount; i++) {
        Animal* a = &animals[i];
        if (!a->active) continue;
        LivestockLifeTick(i, dt);
        if (!a->active) continue;   // starved

        if (animalScareTimer[i] > 0.0f) {
            animalScareTimer[i] -= dt;
            if (animalScareTimer[i] < 0.0f) animalScareTimer[i] = 0.0f;
        }
        float px = a->x, py = a->y;
        if (animalDazeTimer[i] > 0.0f) {   // dazed: stands still, then comes to and runs
            animalDazeTimer[i] -= dt;
            a->velX = a->velY = 0.0f;
            if (animalDazeTimer[i] <= 0.0f) {
                animalDazeTimer[i] = 0.0f;
                animalScareTimer[i] = GameHoursToGameSeconds(animalScareHours);
            }
            animalVelX[i] = animalVelY[i] = 0.0f;
            continue;
        }

        switch (a->behavior) {
        case BEHAVIOR_SIMPLE_GRAZER:
            BehaviorSimpleGrazer(a, dt);
            break;
        case BEHAVIOR_STEERING_GRAZER:
            BehaviorSteeringGrazer(a, dt);
            break;
        case BEHAVIOR_PREDATOR:
            BehaviorPredator(a, dt);
            break;
        }
        if (dt > 0.0f) { animalVelX[i] = (a->x - px) / dt; animalVelY[i] = (a->y - py) / dt; }
    }
}
