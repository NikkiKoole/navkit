// town.h - Town: roads and lots the player draws; buildings appear on the lots at once
// (docs/vision/town.md). Every citizen is a mover.
//
// Roads are axis-aligned rectangles of paved ground (the ground block below the walking
// level becomes concrete). Kept as a list, not a per-cell layer: a road query is a scan
// over the rectangles, and straight strips convert easily to the cars branch's road network.
//
// A lot is a rectangle next to a road, kind Home or Work (a bakery, for now: step 4). Placing one stamps a building
// from a template that fits: a front yard row on the road side, walls round the rest, the
// door facing the road, furniture inside, a roof. Removing it clears the cells again.
#ifndef TOWN_H
#define TOWN_H

#include <stdbool.h>

#define TOWN_MAX_ROADS 1024
#define TOWN_MAX_LOTS 1024
#define TOWN_LOT_MIN 5          // a lot is at least 5x5 cells (yard row + walls + a 3x2 inside)
#define TOWN_LOT_MAX 24
#define TOWN_MAX_LOT_FURN 64   // a big barracks fills up (saves store each lot's count: raising it is safe)
#define TOWN_MAX_LOT_WS 24
#define TOWN_MAX_LOT_STORES 10  // not saved: relinked from the stockpiles in the lot on load

typedef struct { int x1, y1, x2, y2, z; } TownRoad;   // z = the walking level on it

// Saved as a number: append only. LOT_WORK is the bakery.
typedef enum { LOT_HOME, LOT_WORK, LOT_MILL, LOT_FARM, LOT_GRANARY, LOT_BARRACKS, LOT_TOILETS, LOT_MARKET, LOT_PASTURE, LOT_BUTCHER, LOT_DINER, LOT_DAIRY, LOT_TANNERY, LOT_BREWERY, LOT_BEET_FARM, LOT_PEAT_PIT, LOT_SAND_PIT, LOT_GLASS_KILN, LOT_WOODLOT, LOT_WOODSHOP, LOT_FLAX_FARM, LOT_TAILOR, LOT_KIND_COUNT } LotKind;
// LOT_TOILETS: a public toilet building (workplaces have none: their staff walk there).
// LOT_MARKET: a supermarket: bread shelves; while a town has one, every loaf goes there (home
// fridges stop storing bread) and people pick theirs up there (free for now)
// Where people live: a home, or a barracks (a dormitory: many beds, a tap and a pantry, no toilet)
#define TownIsResidence(k) ((k) == LOT_HOME || (k) == LOT_BARRACKS)
// LOT_PASTURE: grass inside a railing ring with a gate on the road side, a trough, a hay store and
// a tap; starts with a herd (a bull, the rest cows); its workers are herders (fill the trough, milk).
// LOT_BUTCHER: a butcher's shop: butcher blocks and a stove along the back wall, a carcass store and
// a meat store in front. While a town has one it culls its pastures (TownCull): see townMeatTarget.
// LOT_DINER: counters along the back wall make burgers (bread + cooked meat) until townBurgerTarget
// and cheese sandwiches (bread + the dairy's cheese) until townSandwichTarget, a chilled shelf right
// of the door (people pick one up, like bread at the supermarket), the bread and meat store left of
// it, the cheese on the back wall beside the counters, tables and chairs between.
// LOT_TANNERY: tanning racks tan the butcher's hides into leather (a hide store left of the door),
// a cobbler's bench makes shoes from it until townShoesTarget, a shoe shelf right of the door:
// people whose shoes wear through come and take a pair (shoes.h).
// LOT_BREWERY: brewing vats on the back wall either side of a tap (beer: bottles + wheat, until
// townBeerTarget; cola: bottles + sugar beet, until townColaTarget), the empties rack left of the
// door (starts with townBottleCrate bottles; drunk ones come back here), the drinks right of it,
// on their way to the diners' and supermarkets' drink shelves (bottles.h).
// LOT_BEET_FARM: a farm as LOT_FARM, sugar beet instead of wheat (its barn and seed store too).
// LOT_PEAT_PIT, LOT_SAND_PIT: an open pit, no building: a seam of natural peat or sand along the back
// row (stamped on any ground, the pit's floor turned to the same soil), its digger mines it while the
// town holds fewer than townPitStock of it and the seam grows back where it was dug; a store along
// the front row, haulers take it on to a glass kiln.
// LOT_GLASS_KILN: a kiln (3x3) that burns peat to charcoal, melts sand into glass and blows empty
// bottles from it (until the town has townBottleTarget bottles a brewery), fuel and sand stores by
// the door, a glass cell; the bottles go to a brewery's rack.
// LOT_WOODLOT: an open lot, no building: a managed grove of pines on every other cell of every other
// row (half grown, half saplings when drawn), growing townWoodlotGrowth times the wild pace; its
// forester fells the tallest grown pine while the town holds fewer than townLogStock logs (cut into
// logs where it stands: no felled trunk, brash or seedlings) and plants a sapling on the stump; a
// log store along the front row.
// LOT_WOODSHOP: a sawmill and a carpenter's bench (both 3x3) inside: saws logs into planks for what
// the kegs and cups need, makes kegs until the town has townKegsPerBrewery a brewery (that fills
// kegs) and carves cups until it has townCupsPerDiner a diner (with a keg tap); a log store and a
// plank store by the door. Kegs go to a brewery's keg rack, cups to a diner's cup rack.
// LOT_FLAX_FARM: a farm as LOT_FARM, flax instead of wheat: flax fibre in its barn (and seed).
// LOT_TAILOR: a loom and a tailor's bench on the back wall: weaves flax fibre into linen until
// townLinenTarget, sews flax tunics until townClothesTarget and, from leather the tannery's shoes
// don't need, leather vests until townVestTarget; the fibre and linen left of the door, the clothes
// rack right of it: people whose clothes wear thin come and take a piece (clothes.h).
// LOT_DAIRY: clay pots on a chilled shelf left of the door; its worker takes one to a pasture's cow
// that gives milk (after a calf) and brings it back full; counters along the back wall make cheese
// from the milk until townCheeseTarget, a chilled cheese shelf right of the door (people pick it up).
#define TownIsFarm(k) ((k) == LOT_FARM || (k) == LOT_BEET_FARM || (k) == LOT_FLAX_FARM)   // a field: farm designations, a barn, seed, compost
#define TownIsPit(k) ((k) == LOT_PEAT_PIT || (k) == LOT_SAND_PIT)   // an open pit: a seam to dig, a store
#define TownIsWorkplace(k) ((k) == LOT_WORK || (k) == LOT_MILL || TownIsFarm(k) || (k) == LOT_PASTURE || (k) == LOT_BUTCHER || (k) == LOT_DINER || (k) == LOT_DAIRY || (k) == LOT_TANNERY || (k) == LOT_BREWERY || TownIsPit(k) || (k) == LOT_GLASS_KILN || (k) == LOT_WOODLOT || (k) == LOT_WOODSHOP || (k) == LOT_TAILOR)   // jobs, opening hours
#define TOWN_FARM_CELLS_PER_HAND 16   // a farmhand per 16 cells: at 24 (4 hands for a 93-cell field) the compost waited, spreading is the last farm job
// A beet farm: a farmhand per 24 cells. At 16 the smallest lot (5x5, 17 cells) took two, and a
// 32-cell field grew twice the beets the cola used (2026-12-26): a 6x5 lot (22 cells) is one hand
#define TOWN_BEET_CELLS_PER_HAND 24
#define TOWN_FLAX_CELLS_PER_HAND 24   // a flax farm as the beet farm: a 6x5 lot is one hand
typedef enum { SIDE_N, SIDE_E, SIDE_S, SIDE_W } TownSide;

typedef struct {
    bool active;
    LotKind kind;
    int x1, y1, x2, y2, z;   // the lot (inclusive), z = walking level
    TownSide front;          // the side facing the road
    int doorX, doorY;        // the front door cell
    int beds;                // homes: bed count; work: work spots (desks)
    int furn[TOWN_MAX_LOT_FURN], furnCount;   // furniture this lot's building placed
    int fridge;              // homes: the fridge's furniture index (-1 none)
    int stockpile;           // homes: the bread stockpile on the fridge (-1 none)
    int ws[TOWN_MAX_LOT_WS], wsCount;   // work: the bakery's stoves and counters (workshops)
    int stores[TOWN_MAX_LOT_STORES], storeCount;   // bakery: flour store, mill: granary, farm: seed store, barn, compost store
    int supplyX, supplyY;    // bakery / mill: where flour / wheat from outside town is delivered
    int supplyItem;          // the delivered stack (-1 none; checked before use)
    int keep;                // pastures: the herd the butcher culls down to (0 = from the grass, TownPastureKeep; saved v137)
    bool slack;              // pits, glass kilns, woodlots, woodshops, tailors, farms out of season: nothing to do on shift, its workers work anywhere and may be moved to a workplace with nobody (TownTick; not saved)
} TownLot;

extern TownRoad townRoads[TOWN_MAX_ROADS];
extern int townRoadCount;
extern TownLot townLots[TOWN_MAX_LOTS];
extern int townLotHighWater;   // lots [0, townLotHighWater) may be active

const char* TownLotKindName(LotKind k);
// A pasture's herd: grown cows, bulls and young of livestock standing inside the lot
typedef struct { int cows, bulls, young; } TownHerd;
TownHerd TownHerdOf(int lot);
int  TownPastureKeep(int lot);                      // the herd a pasture is culled down to: its keep, or one head per ~35 grass cells
void TownPastureAdjustKeep(int lot, int delta);     // inspector Keep + / -: from the grass number to a set one
extern int townBurgerTarget;                        // setting: diners make burgers until this many are on the shelves
extern int townSandwichTarget;                      // setting: diners make cheese sandwiches until this many
extern int townMeatTarget;                          // setting: the butcher culls while the town holds less meat than this
extern int townCulled;                              // animals the town marked for slaughter (not saved)
void TownSaveKeeps(FILE* f);                        // v137: each lot's keep, after the town section
bool TownLoadKeeps(FILE* f, bool apply);
extern int townPastureCellsPerCow;   // setting: grass cells a pasture gets per starting cow

void ClearTown(void);   // forgets roads and lots (the world itself is reset separately)

// Roads. Add paves the ground; returns the road index or -1 (*why says why).
int  TownAddRoad(int x1, int y1, int x2, int y2, int z, const char** why);
int  TownRemoveRoadsIn(int x1, int y1, int x2, int y2, int z);   // whole roads touching the rect; count
bool TownIsRoad(int x, int y, int z);

// Lots. Add builds the building at once; returns the lot index or -1 (*why says why).
int  TownAddLot(LotKind kind, int x1, int y1, int x2, int y2, int z, const char** why);
void TownRemoveLot(int lot);
int  TownRemoveLotsIn(int x1, int y1, int x2, int y2, int z);   // count removed
int  TownLotAt(int x, int y, int z);                             // -1 = none
int  TownLotCount(LotKind kind);                                  // active lots of a kind

// ---------------------------------------------------------------------------
// A Granary lot is storage for the winter: its whole floor stores wheat and flour (they keep;
// bread spoils in ~5 days), ranked between the farm's barn and the mill's granary, so a surplus
// harvest moves in and flows on to the mill as it frees space.
//
// The grain chain (step 6): farm -> mill -> bakery -> pantries, all carried by the haul jobs.
// A Farm lot is a wheat field (the farming designations) with a seed store; a Mill has querns
// (Grind Wheat) and a granary. A bakery or mill that has run out imports a batch from outside
// (counted in townImported[]): the town never locks up, and a weak chain shows in the count.
//
// Food (step 4): a Work lot is a bakery: stoves + counters bake bread ("Bake Bread", a bill
// that runs until there's no room), flour arrives from outside town at its delivery spot.
// Each home's fridge is a one-cell bread stockpile: the haul jobs carry bread home.
//
// Residents (step 3): a home with a free bed draws a newcomer, who arrives on a road at the
// map edge and walks home. Each bed in a home is private: its owner's, or (unassigned) nobody's.
// ---------------------------------------------------------------------------

#define TOWN_OWNER_PUBLIC   -1   // anyone may use it (every furniture outside town homes)
#define TOWN_OWNER_NOBODY   -2   // a home's bed with no owner yet: kept for the next newcomer

extern float townArrivalGH;      // game hours between newcomers (setting)
extern int townBreadPerHome;     // bakeries bake until the pantries hold this many loaves per home (setting)
extern int townFlourTarget;      // mills grind until the bakeries' stores hold this much flour (setting)
extern float townWeedRate;       // weeds on town farms grow at this share of the normal pace (setting)
float TownWeedFactor(int x, int y, int z);   // farming.c: townWeedRate on a town farm, else 1
extern bool townIrrigation;      // town farms are kept wet (stand-in for a well + watering; setting)
extern int townGroceries;        // loaves a newcomer brings for the pantry (setting)
extern int townOpenHour;         // workplaces open at this hour (setting; 0-24 = round the clock, the default) ...
extern int townCloseHour;        // ... and close at this one
extern int townFlourDelivery;    // flour a bakery imports when it has run out (setting; 0 = never)
extern int townWheatDelivery;    // wheat a mill imports when it has run out (setting; 0 = never)
extern int townStarter;          // homes already standing when the town game starts (setting)
extern int townTerrain;          // 0 flat grass, 1 the field (soils, grass, trees, ponds; empty: draw your street)
extern const char* const townTerrainNames[2];

extern void (*townSpawnMover)(int x, int y, int z);   // main.c: SpawnMoverAt

void TownTick(float dt);
void TownNoteHarvest(int x, int y, int z);        // jobs.c: a crop was harvested here (a town farm: straw)
// Compost: a town farm's wheat harvest leaves townStraw straw (while the farm has room for it); the
// compost pile in the field's back corner turns straw and rotten food into compost, and town farm
// cells take a load while it all soaks in (TownFertilizeBelow), so fertility no longer runs down.
extern int townStraw;                             // straw a wheat harvest on a town farm leaves (setting; 0 = none)
bool TownMayEat(int itemIdx, int type);          // needs.c: may a hungry townsperson take this food where it lies
// Eating out: how much nearer a food search counts this item (1 = as it lies; a diner's burger
// townEatOut times). Cheap when there is no town
extern float townEatOut;                         // setting townEatOut
float TownFoodAppeal(int itemIdx);
bool TownWorkshopMayTake(int wsX, int wsY, int wsZ, int itemIdx);   // workshops.c: a workshop here may fetch this item (not a pasture's hay)
extern int townHayStraw;                          // more straw a wheat harvest leaves while pasture hay stores have room (setting)
extern int townComposted;                         // loads of compost spread on town farms (not saved)
int  TownFertilizeBelow(int x, int y, int z);     // jobs.c farm cache: fertilize a cell below this
void TownNoteCompost(int x, int y, int z);        // jobs.c: a load of compost was spread here
bool TownMakesFlour(void);                        // a town mill has ground flour
bool TownMakesWheat(void);                        // a town farm has harvested
extern int townImported[];                        // emergency imports per item type (not saved)
extern int townShoesTarget;                       // setting: pairs of shoes a tannery makes up to
extern int townBeerTarget;                        // setting: bottles of beer a brewery brews up to
extern int townColaTarget;                        // setting: bottles of cola a brewery brews up to
extern int townBeetHarvests;                      // sugar beet harvests on town beet farms (not saved)
extern int townPitStock;                          // setting: a pit digs while the town holds fewer than this of its soil
extern int townCharcoalTarget;                    // setting: charcoal a glass kiln burns peat up to
extern int townGlassTarget;                       // setting: glass a glass kiln makes up to
extern int townBottleTarget;                      // setting: bottles (empty and full) a glass kiln keeps in town per brewery
extern int townPeatDug, townSandDug;              // peat and sand dug in town pits (not saved)
void TownNoteDug(int x, int y, int z);            // jobs.c: a wall was mined here (a town pit: counted)
int  TownBottlesInTown(void);                     // every bottle in town: empty, beer, cola
// workshops.c FindNearestFuelItem: the fuel a workshop here burns first while there is any (a town
// glass kiln: its charcoal, peat after); ITEM_NONE = the nearest. Cheap when no town.
int  TownPreferredFuel(int wsX, int wsY, int wsZ);
int  TownKilnMade(int itemType);                  // charcoal, glass or empty bottles the glass kilns made so far (their bills)
int TownFarmCrop(int lot);                        // the crop a town farm grows (CropType), CROP_NONE: not a farm
// Wooden kegs and cups (2026-12-26): the woodlot, the woodshop, a brewery's keg vats, a diner's tap
extern int townLogStock;                          // setting: a woodlot fells while the town holds fewer logs than this
extern float townWoodlotGrowth;                   // setting: a woodlot's trees grow this many times the wild pace
extern int townPlankTarget;                       // setting: planks a woodshop saws ahead at most
extern int townKegsPerBrewery;                    // setting: kegs (empty and full) a woodshop keeps in town per keg-filling brewery
extern int townCupsPerDiner;                      // setting: wooden cups (and cups of draft) per diner with a keg tap
extern int townFullKegTarget;                     // setting: full kegs of each drink a brewery fills up to
extern int townDraftRefill;                       // setting: a diner taps a keg when fewer cups of that draft are on its shelf
extern int townTreesFelled, townLogsFelled;       // woodlot trees felled and the logs they gave (not saved)
// trees.c: how many times the wild pace a tree here grows (a town woodlot's: townWoodlotGrowth); 1 elsewhere
float TownTreeGrowth(int x, int y, int z);
// designations.c FellTree: a grown tree felled here is a town woodlot's? Then its logs are left at
// the stump (true) instead of a felled trunk, brash and seedlings
bool TownWoodlotFell(int x, int y, int z, int logs, int treeMat);
int  TownKegsInTown(void);                        // every keg: empty, beer, cola
int  TownCupsInTown(void);                        // every wooden cup: empty, a cup of draft, in a hand
int  TownKegBreweries(void);                      // breweries with keg vats
int  TownTapDiners(void);                         // diners with a keg tap
int  TownWoodMade(int itemType);                  // planks, kegs or cups the woodshops made so far (their bills)
int  TownKegsFilled(int itemType);                // beer or cola kegs the breweries filled so far
// Clothes (2026-12-26): the flax farm and the tailor
extern int townClothesTarget;                     // setting: flax tunics a tailor sews up to (on the racks)
extern int townLinenTarget;                       // setting: linen a tailor's loom weaves ahead
extern int townVestTarget;                        // setting: leather vests a tailor sews from spare leather up to
extern int townFlaxHarvests;                      // flax harvests on town flax farms (not saved)
int  TownTailorMade(int itemType);                // linen, tunics or vests the tailors made so far (their bills)
bool TownSpareLeather(void);                      // leather the tanneries' shoes don't need (a vest's worth and one more)
extern int townCheeseTarget;                      // setting: cheese a dairy makes up to
extern int townSmokedTarget;                      // setting: smoked meat the smokehouse makes up to
extern int townBreadDays;                         // setting: days of bread the bakeries keep in stock
int TownBakeTargetNow(void);                      // what the bakeries bake up to now
extern int townLotWasted[];                       // rotten food thrown out per lot (not saved)
extern int townWasted[];                          // rotten food thrown out per item type (not saved)
// The last throw-outs of rotten food (`town rotlog`, not saved)
#define TOWN_ROT_LOG 64
typedef struct { int day; float hour; int type, count, x, y, z, lot, celsius; bool fridge, stored; } TownRotEntry;
extern TownRotEntry townRotLog[];
extern int townRotLogCount;
// One line for headless runs and the console: people, homes, jobs, stocks, imports
void TownSummary(char* buf, int len);
int  TownStoreCapacity(void);                     // wheat + flour the town's stores can hold
// For the lot inspector (describe.c DescribeLot)
int  TownHayGrass(int x, int y, int z);        // animals.c: a town pasture's hay, as grass levels for young (0: none)
int  TownDungRoom(int x, int y, int z);           // manure a cow may still drop there (-1: not a town pasture)
int  TownLotStock(int lot, int itemType);         // units of a type in the lot's stores (and pantry)
int  TownLotStoreRoom(int lot);                   // units the lot's stores hold when full
typedef struct { int fields, tilled, waiting, growing, ripe, fertilitySum, heavyWeeds; } TownFarmStats;
TownFarmStats TownFarmStatsOf(int lot);
// The day log (debug, console `town days`): per game day, averages over the day (not saved)
typedef struct {
    int day, samples;
    float cookedMeat, rawMeat;      // in town (all stores and the floor)
    float kitchenMeat, kitchenBread, shelf;   // the diners: cooked + smoked meat, loaves, burgers
    float herd;                     // tame animals
    int culled, burgersEaten, sandwichesEaten;   // that day
    int dinerMeals, dinerSeated, burgersAway;   // meals eaten in a diner (seated at a table), burgers eaten elsewhere
    float mood;                     // the town's average mood (-1..1)
} TownDayRow;
float TownMoodAverage(void);                     // mean of the day log's mood samples since the start (-1..1; not saved)
void TownNoteMeal(int moverIdx, int itemType);   // needs.c: a meal eaten (the day log)
#define TOWN_DAY_LOG 64
extern TownDayRow townDayLog[TOWN_DAY_LOG];
extern int townDayLogCount;
int  TownTotalStock(int itemType);                // units of a type anywhere in town                          // arrivals, leaving owners, flour deliveries
int  TownHomeOf(int moverIdx);                    // lot index, -1 = no home
// Where a lonely mover may go for company (social.c): > 0 a meeting place worth going to even
// with nobody there yet (a diner), 0 anywhere else, < 0 not a place to go (someone else's home)
float TownMeetingPlace(int moverIdx, int x, int y, int z);
int  TownResidents(int lot);                      // movers who live there
int  TownFreeBeds(void);                          // unowned beds in all homes
int  TownHomeless(void);                          // active movers without a home (town only)
// Save/load (v113, after relations). Lots are saved as geometry + the bed owners in cell order;
// their furniture, workshops, pantry and flour stack are found again from the cells after a load.
#include <stdio.h>
void TownSave(FILE* f);
bool TownLoad(FILE* f);                // false: corrupt counts
bool TownSkipSave(FILE* f);            // inspect.c: read past the town section

// Jobs (step 4b): each bakery has a job per stove; a resident without a job takes a free one.
// A bakery's stoves are worked only by its own workers, and only while it is open.
int  TownJobOf(int moverIdx);                     // lot index, -1 = no job
int  TownWorkers(int lot);                        // movers with a job there
int  TownFreeJobs(void);
int  TownUnemployed(void);                        // residents (with a home) without a job
bool TownLotOpen(int lot);                        // a workplace's opening hours, now
// May this mover take a craft job at this workshop? (jobs.c WorkGiver_Craft). Cheap when no town.
bool TownMayCraftAt(int workshopIdx, int moverIdx);
// May this mover take a job whose target is this cell? (jobs.c JobInRange, which every WorkGiver
// calls). A worker on shift (their workplace open) only works inside their workplace; off shift,
// and anyone without a job, anywhere. Cheap when no town.
bool TownJobAllowed(int moverIdx, int x, int y, int z);

// May this mover rest on / use this furniture? (needs.c bed search). Cheap when no town.
bool TownMayUseFurniture(int furnIdx, int moverIdx);
bool TownMayRestOn(int furnIdx);                 // needs.c rest search: not a workplace's chairs (homes, outside lots yes)

#endif
