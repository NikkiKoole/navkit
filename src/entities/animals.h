#ifndef ANIMALS_H
#define ANIMALS_H

#include <stdbool.h>
#include <stdint.h>

#define MAX_ANIMALS 256
#define ANIMAL_SPEED 60.0f
#define ANIMAL_GRAZE_TIME_GH 0.5f   // Game hours to eat one vegetation level
#define ANIMAL_IDLE_TIME_GH 0.25f   // Game hours to idle before scanning
#define ANIMAL_SCAN_RADIUS 4        // Cells to scan for grass

typedef enum {
    ANIMAL_GRAZER,
    ANIMAL_PREDATOR,
} AnimalType;

typedef enum {
    ANIMAL_IDLE,
    ANIMAL_WALKING,
    ANIMAL_GRAZING,
    ANIMAL_HUNTING,
    ANIMAL_BEING_HUNTED,
} AnimalState;

typedef enum {
    BEHAVIOR_SIMPLE_GRAZER,
    BEHAVIOR_STEERING_GRAZER,
    BEHAVIOR_PREDATOR,
} AnimalBehavior;

typedef struct {
    float x, y, z;          // Pixel coords (like movers)
    AnimalType type;
    AnimalState state;
    AnimalBehavior behavior;
    bool active;
    float speed;
    float stateTimer;        // Time in current state
    float grazeTimer;        // Time spent grazing current cell
    float animPhase;         // Animation phase accumulator (for head bob)
    int targetCellX, targetCellY;  // Local movement target
    float velX, velY;        // Velocity for steering behavior
    float wanderAngle;       // Persistent wander state for steering
    int targetAnimalIdx;     // Prey index for predators (-1 if none)
    bool markedForHunt;      // Player designation
    int reservedByHunter;    // Mover index, -1 = none
} Animal;

// Livestock (docs/todo/gameplay/autarky-chains.md "Livestock"). Kept beside Animal so the saved
// Animal struct doesn't change; saved as its own block (v130). Species 0 = wild: the old grazer /
// predator, no hunger, no breeding. Append only: saves store the number.
typedef enum {
    SPECIES_WILD = 0,
    SPECIES_COW,
    SPECIES_COUNT
} AnimalSpecies;

typedef struct {
    uint8_t species;      // AnimalSpecies
    uint8_t tame;         // the colony's: doesn't flee people, not part of the wild respawn
    uint8_t male;         // a bull: no calves, no milk; a cow needs one near for young (v135)
    uint8_t pad;
    float fullness;       // 0..1: grazing fills it, time empties it (tame animals)
    float starveHours;    // game hours spent empty; past livestockStarveHours it dies
    float ageHours;       // game hours since it was born (or spawned as an adult)
    float breedHours;     // game hours until it can have young again
    float milkHours;      // game hours left giving milk (set when it has young; v133)
    float udder;          // 0..1: milk ready to take; fills while it gives milk and is fed (v133)
} AnimalLife;

typedef struct {
    const char* name;      // "Cow"
    const char* youngName; // "Calf"
    float adultHours;      // game hours from birth to grown up (can breed, full size)
    float fullnessPerBite; // fullness one grass level gives
    const char* maleName;  // "Bull" (a grown male)
} SpeciesDef;

extern AnimalLife animalLife[MAX_ANIMALS];
extern const SpeciesDef speciesDefs[SPECIES_COUNT];

// Settings (settings.c, group Entities/Animals/Livestock; saved: saveload.c SETTINGS_TABLE)
extern float livestockHungerHours;   // game hours for a full animal to become empty
extern float livestockStarveHours;   // game hours empty before it dies
extern float livestockBreedDays;     // game days between young, for a fed adult with a mate
extern float grazeRegrowHours;       // game hours a grazed grass level takes to grow back
extern float livestockBreedGrass;    // grass levels in sight per animal (one more included) before young
extern float livestockMilkDays;      // game days a cow gives milk after a calf
extern float livestockUdderHours;    // game hours for a fed cow's udder to fill
extern int milkingsDone;             // milkings finished since the start (not saved; scenarios read it)
extern int milkUnitsMade;            // milk items those milkings made (not saved)
extern float livestockDungBites;     // bites a tame animal eats per pat of manure it drops (0 = none)
extern int dungDropped;              // pats dropped (not saved; scenarios read it)
extern int troughBites;              // bites tame animals took from troughs (not saved)

// A tame animal of a species at a cell, grown up (adult) or just born. Returns its index, -1
// when the pool is full.
int SpawnLivestockAt(AnimalSpecies species, int cx, int cy, int cz, bool adult);
// Turn animal idx (a grazer) into the colony's animal of a species
void MakeLivestock(int idx, AnimalSpecies species, bool adult);
static inline bool AnimalTame(int idx) { return idx >= 0 && idx < MAX_ANIMALS && animalLife[idx].tame; }
bool AnimalIsYoung(int idx);
// Sex (livestock): a female has young and gives milk, only with a grown male of her kind near.
// Spawned adults are female unless set; young are male or female at random.
static inline bool AnimalIsMale(int idx) { return idx >= 0 && idx < MAX_ANIMALS && animalLife[idx].male; }
void LivestockSetMale(int idx, bool male);
// Can the grass in sight around tame animal idx feed its herd plus one young? Fills in the grass
// levels counted and the herd (its kind, itself included) when the pointers aren't NULL.
bool LivestockGrassForYoung(int idx, int* outGrass, int* outHerd);
// Start giving milk (as after a calf): livestockMilkDays from now
void LivestockStartMilk(int idx);
// A grown tame animal giving milk with a full udder, nobody at it yet: someone may milk it
bool LivestockReadyToMilk(int idx);
const char* AnimalName(int idx);   // "Cow", "Calf", "Grazer", "Predator"
int CountWildAnimals(void);
// Fresh life for a slot (wild, nothing else): every spawn calls it
void AnimalLifeReset(int idx);

// Globals
extern Animal animals[MAX_ANIMALS];
extern int animalCount;
extern bool animalRespawnEnabled;
extern int animalTargetPopulation;
extern float animalSpawnIntervalGH;   // game hours between respawn attempts (not saved)

// Core functions
int SpawnAnimal(AnimalType type, int z, AnimalBehavior behavior);   // index, -1 when none placed
void SpawnAnimalAtEdge(AnimalType type, int z, AnimalBehavior behavior);
int SpawnAnimalAt(AnimalType type, AnimalBehavior behavior, int x, int y, int z);
void AnimalsTick(float dt);
void ClearAnimals(void);
int CountActiveAnimals(void);
void KillAnimal(int animalIdx);  // Deactivates animal + spawns carcass at position
int GetAnimalAtGrid(int x, int y, int z);  // Returns animal index at grid cell, or -1

// Scared (a thrown stone hit it): it runs away from (fromX, fromY) (pixels) for animalScareHours
// game hours (animal speeds scale with the day length, so it runs as far at any day length).
// Transient, not saved. Grazers and predators both run; a predator drops its prey.
extern float animalScareHours;
void ScareAnimal(int animalIdx, float fromX, float fromY);
bool AnimalScared(int animalIdx);

// Dazed (a thrown stone hit it): it stands still for animalDazeHours game hours, then comes to
// and runs from (fromX, fromY) like ScareAnimal. Transient, not saved.
extern float animalDazeHours;
void DazeAnimal(int animalIdx, float fromX, float fromY);
bool AnimalDazed(int animalIdx);

// How fast it moved over the last tick (pixels per game second), for aiming ahead of it
void AnimalVelocity(int animalIdx, float* vx, float* vy);

// Running pace of a fleeing grazer (from a hunter, a predator, a scare), x its walking speed
extern float animalFleeSpeed;

#endif // ANIMALS_H
