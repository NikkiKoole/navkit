// bottles.h - bottled drinks and the glass bottle loop, kegs and cups (2026-12-26, the Town's brewery:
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
//
// Draft (2026-12-26, docs/todo/gameplay/autarky-chains.md "Wooden kegs and cups"): a brewery also
// fills wooden kegs (KEG_SERVINGS cups each); a diner's keg tap pours a keg into wooden cups from
// its rack, the cups of draft wait on its draft shelf, the empty keg goes back to a brewery. Draft
// beer and cola follow the bottles' rules (treat drinks); at the table a diner's draft comes before
// its bottles. Drunk, the cup is set down and carried back to the cup rack. Wear is counted out
// like breakage: one cup in 1/cupWearRate drinks, one keg in 1/kegWearRate emptied.
#ifndef BOTTLES_H
#define BOTTLES_H
#include <stdbool.h>
#include "mover.h"

extern float bottleTreatGapGH;   // setting: game hours between one person's bottled drinks
extern int bottleWalkCells;      // setting: a thirsty person takes a bottle within this many cells
extern float colaEnergy;         // setting: energy a cola gives (0-1)
extern int townBottleCrate;      // setting: empty bottles a new brewery starts with
extern float bottleBreakRate;    // setting: share of bottles drunk that break (0-1)

extern float cupWearRate;        // setting: share of wooden cups that wear out when drunk from (0-1)
extern float kegWearRate;        // setting: share of kegs that wear out when emptied at a tap (0-1)

typedef enum { BOTTLE_AT_DINER, BOTTLE_AT_MARKET, BOTTLE_ELSEWHERE, BOTTLE_PLACES } BottlePlace;
extern long bottlesDrunk[2][BOTTLE_PLACES];   // [beer, cola][where] since the start (not saved)
extern long draftsDrunk[2][BOTTLE_PLACES];    // cups of draft, the same way (not saved)
extern long bottlesDropped;                   // empty bottles set down after drinking (not saved)
extern long bottlesBroken;                    // bottles broken when drunk: no empty left (not saved)
extern long cupsDropped, cupsWorn, kegsWorn;  // cups set down after a draft, worn cups and kegs (not saved)

void BottlesResetAll(void);                   // new world / load: counters and treat clocks
bool ItemIsBottledDrink(int type);            // beer, cola
bool ItemIsDraft(int type);                   // draft beer, draft cola (in a wooden cup)
bool ItemIsTreatDrink(int type);              // bottled or draft: the treat rules below
// Would this mover take this bottle or cup of draft now (the treat gap, beer by dark and cola by
// light, and for a thirst search: near enough)? Anything that isn't a treat drink: true. Cheap when
// no town.
bool BottleDrinkOk(int moverIdx, int itemIdx, bool thirstSearch);
// A cup of draft on the shelves of this lot (a diner) the mover would take to its table, else a
// bottle, the nearest; -1 none (or it has two hands full)
int  BottleForTable(int moverIdx, int lot);
void BottleDrunk(int moverIdx, int type);     // needs.c: moodlet, cola's lift, beer's company, counters
void BottleNoteDropped(void);                 // needs.c: an empty set down
bool BottleBreaks(int moverIdx);              // needs.c: does the bottle just drunk break (counted)?
void CupNoteDropped(void);                    // needs.c: a wooden cup set down
bool CupWearsOut(int moverIdx);               // needs.c: does the cup just drunk from wear out (counted)?
bool KegWearsOut(void);                       // workshops.c: does the keg a tap just emptied wear out (counted)?
long BottlesDrunkTotal(void);                 // bottles drunk, anywhere
long DraftsDrunkTotal(void);                  // cups of draft drunk, anywhere
// Empty bottles anywhere in town outside a brewery lot (in hands, on floors): not back yet
int  TownBottlesOut(void);
// Bottles returned so far: set down after drinking and not out any more (back on a brewery's
// rack or refilled)
long TownBottlesReturned(void);

#endif
