// bottles.h - bottled drinks and the glass bottle loop (2026-12-26, the Town's brewery:
// docs/todo/gameplay/autarky-chains.md "Brewery, sugar beet and the bottle loop")
//
// A town brewery fills reusable glass bottles: beer from wheat, cola from sugar beet syrup (both
// with the tap's water). The diner and the supermarket keep them on chilled drink shelves. They
// are a treat, not anyone's water: a cola while it's light (a lift: mood and a little energy), a
// beer once the sky is dark (off work; in company it counts for company too), at most one each
// bottleTreatGapGH. Eating at a diner, or dropping in there for company, people take one to the
// table; a thirsty person within bottleWalkCells of a shelf picks one up instead of the tap.
// Drunk, the bottle is set down where it was drunk (ItemLeavesBehind; never in a bin) and haulers
// take it back to the brewery's rack, where the vats refill it: without returns the vats stop.
// Outside a town (no lots) bottles are plain drinks: no rules. Anywhere, one empty in
// 1/bottleBreakRate breaks when drunk (none is left): a glass kiln blows new ones (town.c).
#ifndef BOTTLES_H
#define BOTTLES_H
#include <stdbool.h>
#include "mover.h"

extern float bottleTreatGapGH;   // setting: game hours between one person's bottled drinks
extern int bottleWalkCells;      // setting: a thirsty person takes a bottle within this many cells
extern float colaEnergy;         // setting: energy a cola gives (0-1)
extern int townBottleCrate;      // setting: empty bottles a new brewery starts with
extern float bottleBreakRate;    // setting: share of bottles drunk that break (0-1)

typedef enum { BOTTLE_AT_DINER, BOTTLE_AT_MARKET, BOTTLE_ELSEWHERE, BOTTLE_PLACES } BottlePlace;
extern long bottlesDrunk[2][BOTTLE_PLACES];   // [beer, cola][where] since the start (not saved)
extern long bottlesDropped;                   // empty bottles set down after drinking (not saved)
extern long bottlesBroken;                    // bottles broken when drunk: no empty left (not saved)

void BottlesResetAll(void);                   // new world / load: counters and treat clocks
bool ItemIsBottledDrink(int type);            // beer, cola
// Would this mover take this bottle now (the treat gap, beer by dark and cola by light, and for a
// thirst search: near enough)? Anything that isn't a bottled drink: true. Cheap when no town.
bool BottleDrinkOk(int moverIdx, int itemIdx, bool thirstSearch);
// A bottle on the shelves of this lot (a diner) the mover would take to its table, the nearest;
// -1 none (or it has two hands full)
int  BottleForTable(int moverIdx, int lot);
void BottleDrunk(int moverIdx, int type);     // needs.c: moodlet, cola's lift, beer's company, counters
void BottleNoteDropped(void);                 // needs.c: an empty set down
bool BottleBreaks(int moverIdx);              // needs.c: does the bottle just drunk break (counted)?
// Empty bottles anywhere in town outside a brewery lot (in hands, on floors): not back yet
int  TownBottlesOut(void);
// Bottles returned so far: set down after drinking and not out any more (back on a brewery's
// rack or refilled)
long TownBottlesReturned(void);

#endif
