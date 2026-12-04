#ifndef GROUNDWEAR_H
#define GROUNDWEAR_H

#include <stdbool.h>
#include "../world/grid.h"

// Ground wear system - creates emergent paths
// Grass becomes dirt when trampled, dirt becomes grass when left alone

// Wear thresholds - scaled 10x to allow fractional trample amounts
#define WEAR_TALLER_TO_TALL_DEFAULT 50   // Above this, taller grass becomes tall grass
#define WEAR_TALL_TO_NORMAL_DEFAULT 200  // Above this, tall grass becomes normal grass
#define WEAR_NORMAL_TO_TRAMPLED_DEFAULT 600  // Above this, normal grass becomes trampled
#define WEAR_GRASS_TO_DIRT_DEFAULT 1000  // Above this, grass becomes bare dirt
#define WEAR_DIRT_TO_GRASS_DEFAULT 0     // Below this, dirt becomes grass
#define WEAR_MAX_DEFAULT 3000            // Maximum wear value (set when burned)

// Wear change rates - now variables for UI tweaking
#define WEAR_TRAMPLE_AMOUNT_DEFAULT 1    // Added when a mover walks on tile (1 = 0.1 effective)
#define WEAR_DECAY_RATE_DEFAULT 10       // Subtracted per decay interval (natural recovery)

// Runtime configurable values
extern int wearTallerToTall;     // Threshold for taller grass -> tall grass
extern int wearTallToNormal;     // Threshold for tall grass -> normal grass
extern int wearNormalToTrampled; // Threshold for normal grass -> trampled
extern int wearGrassToDirt;      // Threshold to turn grass into bare dirt
extern int wearDirtToGrass;      // Threshold to turn dirt back to grass  
extern int wearTrampleAmount;    // Wear added per mover step
extern int wearDecayRate;        // Wear removed per decay interval
extern float wearRecoveryInterval; // Game-seconds between decay updates
extern int wearSpreadMinCells;     // bigger maps spread each sweep over the interval
extern int wearMax;              // Maximum wear value

// Sapling regrowth on untrampled grass
extern bool saplingRegrowthEnabled;   // Enable/disable natural sapling spawning
extern int saplingRegrowthChance;     // Chance per 10000 per interval (default 5 = 0.05%)
extern int saplingMinTreeDistance;    // Min distance from existing trees/saplings

// Wear grid (parallel to main grid, all z-levels)
extern uint16_t* wearGrid;
#define WEAR(x, y, z) (wearGrid CELL_AT((x), (y), (z)))

// Largest value written to wearGrid: wearMax, clamped to what uint16_t holds.
static inline int WearCap(void) { return wearMax < 65535 ? wearMax : 65535; }

// Global state
extern bool groundWearEnabled;

// Initialize ground wear system
void InitGroundWear(void);

// Clear all wear values
void ClearGroundWear(void);

// Called when a mover steps on a tile - increases wear
void TrampleGround(int x, int y, int z);
// Parched ground thins its grass (moisture.c): wear added on natural dirt at (x, y, z)
void DroughtWear(int x, int y, int z, int amount);

// An animal eats one grass level off ground cell (x, y, z) (the soil, not the air above it):
// wear goes to the next level's threshold plus regrowWear, so the level grows back after
// regrowWear / wearDecayRate recovery intervals (slower in winter, not on dry soil, like trampled
// grass). Works on any natural soil. False when there's no grass to eat.
bool GrazeGround(int x, int y, int z, int regrowWear);

// Update wear decay and grass/dirt conversion (call from main tick)
void UpdateGroundWear(void);

// Get current wear value at position
int GetGroundWear(int x, int y, int z);

// Accumulator getters/setters (for save/load)
float GetWearRecoveryAccum(void);
void SetWearRecoveryAccum(float v);

#endif // GROUNDWEAR_H
