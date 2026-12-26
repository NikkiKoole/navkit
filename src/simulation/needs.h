// needs.h - Mover needs system (eating, future: sleep, hygiene)
// Manages the freetime state machine for autonomous mover behaviors.

#ifndef NEEDS_H
#define NEEDS_H

// Process all movers' freetime needs (food search, eating)
// Call after NeedsTick(), before AssignJobs().
void ProcessFreetimeNeeds(void);

// Energy lost per game hour by a mover that is awake: work vs idle, x cold, x carrying.
// Used by NeedsTick and by the mover description, so the tooltip matches the sim.
float MoverEnergyDrainPerGH(int moverIdx);

// Hunger / thirst lost per game hour: slower while resting (balance.sleepMetabolismMult).
float MoverHungerDrainPerGH(int moverIdx);
float MoverThirstDrainPerGH(int moverIdx);

// Soft day rhythm (setting sleepRhythm). Nothing makes movers tired at night; instead:
//  - lying in: a mover in bed doesn't get up while it is dark, unless a need is critical
//  - early night: a mover with nothing to do, in the dark, below balance.idleBedEnergy goes to bed
// With sleepMetabolismMult a meal and a drink last the night, so movers sleep until dawn and settle into a
// day/night rhythm even with endless work. Measured: docs/todo/schedule-system.md.
extern bool sleepRhythmEnabled;
bool IsSkyDark(void);
bool MoverLyingIn(int moverIdx);   // resting, rested, staying in bed until it gets light
// Eat one unit of item ti where it is (hunger, mood, leftovers, trash): the EATING state's end
// and the action queue's eat step (action_queue.c). The caller let go of it if it was held.
struct Mover;
void MoverEatItem(struct Mover* m, int moverIdx, int ti);
void MoverDrinkItem(struct Mover* m, int moverIdx, int ti);   // one unit, where it is (the queue's ACT_DRINK too)
// After eating or drinking: what was left (a wrapper, a can) to a bin, or dropped. Sets the
// freetime state (NONE, or SEEKING_BIN): the action queue calls it when the queue is done.
void MoverGetRidOfTrash(struct Mover* m, int moverIdx);
bool MoverHasTrash(int moverIdx);                       // a wrapper / can / leftovers in hand
ItemType MoverTrashType(int moverIdx);                  // what the bin must take (FindTrashBinFor)
void MoverThrowTrash(int moverIdx, int bin);            // into the bin (room left), else dropped here
// A critical need right now (starving, dehydrating, desperate, exhausted, freezing), for the
// action queue's interrupt; skipHunger: the queue is about to eat anyway
bool MoverHasCriticalNeed(int moverIdx, bool skipHunger);

// Walking cost (10 per cell, same rules as the pathfinder) from a cell to the nearest
// water a mover can drink from (in or next to a cell it can stand on, that level or one
// below); -1 if none within maxCost. A thirsty mover searches up to NEEDS_WATER_SEARCH_COST.
// *outWaterZ (may be NULL) = the level the water found is at.
#define NEEDS_WATER_SEARCH_COST (64 * 10)
int WalkCostToWater(int x, int y, int z, int maxCost, int* outWaterZ);

// Trash (docs/vision/city-1999.md "Trash, bins and deposit bottles"): what a meal or drink
// leaves behind (ItemLeavesBehind) goes in the mover's hand (Mover.heldTrash), then into the
// nearest trash bin with room within trashBinWalkCells (Tidy: twice as far, Slob: only a bin
// right there), else onto the ground as litter. It becomes a real item only then.
extern int mealsEaten[];         // units eaten per food type since the start (not saved)
extern float sameMealFarther;    // setting: food eaten the last two meals counts this many times farther
void MealMemoryReset(int moverIdx);   // what a mover ate last (not saved): forgotten
void MealMemoryResetAll(void);
int MealSameRun(int moverIdx, int type);   // how many of its last meals in a row were this food
extern int trashBinWalkCells;
extern int forageFarCells;      // a second, wider bush search when none is near (setting forageFar)
extern int latrineDirtPerUse;   // floor dirt a pit latrine gets per use (setting latrineDirt)
extern int toiletDryDirtPerUse; // ... a toilet without water to flush it (setting toiletDryDirt)
extern bool toiletsPlumbed;     // mains water: every toilet flushes (off in survival: water nearby needed)
int FindTrashBinFor(int moverIdx, ItemType trash);   // bin item index with room, or -1

// Ordered uses (the object menu, action_queue.c): the player sends a mover to THIS bed, toilet
// or tap; the need's own states do the rest. NeedUseWhyNot: NULL = it can, else why not
// ("not tired", "in use", ...). NeedOrdered: the need it is on now was ordered (plan colour).
typedef enum { NEED_USE_SLEEP, NEED_USE_TOILET, NEED_USE_TAP, NEED_USE_COUNT } NeedUse;
bool FurnitureOffersUse(int furnitureIdx, NeedUse use);
const char* NeedUseWhyNot(int moverIdx, int furnitureIdx, NeedUse use);
bool NeedStartUseAt(int moverIdx, int furnitureIdx, NeedUse use);
bool NeedOrdered(int moverIdx);

#endif
