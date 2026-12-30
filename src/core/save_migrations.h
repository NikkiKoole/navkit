#ifndef SAVE_MIGRATIONS_H
#define SAVE_MIGRATIONS_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "../world/material.h"
#include "../entities/mover.h"

// Current save version (bump when save format changes)
#define CURRENT_SAVE_VERSION 147

// Minimum supported save version (older saves are rejected)
#define MIN_SAVE_VERSION 82

// ============================================================================
// SAVE MIGRATION PATTERN
// ============================================================================
//
// When the save format changes (add/remove fields, change enum sizes, etc.):
// 1. Bump CURRENT_SAVE_VERSION
// 2. Add version constants here (e.g., #define V90_ITEM_TYPE_COUNT 72)
// 3. Define legacy struct typedefs here (e.g., typedef struct { ... } StockpileV90;)
// 4. In LoadWorld(), add migration path: if (version >= 91) { /* new format */ } else { /* V90 migration */ }
// 5. Update inspect.c with same migration logic using same structs from this header
//
// This ensures saveload.c and inspect.c can't drift - they share the same legacy definitions.
// ============================================================================

// v94: grid (CellType) stored as uint8_t, targetHeight as uint8_t, wearGrid as uint16_t.
// Before v94 each was saved as 4-byte int per cell. These read n legacy ints into the
// narrow array (values are in range: CellType < 256, tree heights < depth, wear <= wearMax).
#define V94_NARROW_GRID_LAYERS 94
// v95: each per-cell layer in the grid section is run-length coded (save_rle.h).
#define V95_RLE_GRID_LAYERS 95
// v96: TempCell.offset (was .current) is the temperature minus the level's ambient, not the
// absolute temperature: cells at ambient follow the day/season cycle without per-cell work.
// Older saves: stable non-source cells were at ambient (offset 0); others keep their
// temperature at the ambient of the moment they load.
#define V96_TEMP_OFFSETS 96
// v97: Train gets freight (cargo item indices, their source priority, cargoCount) at
// the end of the struct; older saves read TrainV96 (no freight)
#define V97_TRAIN_CARGO 97
// v98: conveyor belts (belts.c) after furniture at the end of the entities section:
// beltCount + Belt[beltCount] (raw structs; next/fed are rebuilt by BeltsAfterLoad).
// Older saves: no belts.
#define V98_BELTS 98
// v99: train settings + endlessMoverMode in the settings section, after diurnalAmplitude
// (trainSpeed float; useTrainTimeChoice, useTrainTransfers, trainFreight, endlessMoverMode
// bool). Older saves: the defaults.
#define V99_TRAIN_SETTINGS 99
// v100: elevator settings after the v99 train settings (elevatorSpeed, elevatorDoorTime
// float; elevatorCapacity int; useElevatorWaitCost bool). Older saves: the defaults.
#define V100_ELEVATOR_SETTINGS 100
// v101: map-edge water after the v100 elevator settings (waterEdgeOutflow bool,
// waterEdgeSeaZ int). Older saves: outflow on, sea height from the edge sources the island
// used to place (none: -1).
#define V101_WATER_EDGE 101
// v102: tide settings after the v101 water-edge fields (tideEnabled bool, tidePeriodHours
// float, tideLowLevel int). The sea itself rides in the water cells (WaterCell.isSea, a bit
// that was spare: 0 in older saves). Older saves: no tide.
#define V102_TIDE 102
// v103: springs (springTrickle bool, springRate float, after the tide settings). Older saves:
// sources are taps (as they were saved).
#define V103_SPRINGS 103
// v104: trash. Five item types (soda, snack, empty can, wrapper, trash bin: stockpile
// allowedTypes grows from V103_ITEM_TYPE_COUNT) and Mover.heldTrash at the end of the Mover.
// Older saves: new types not allowed in old stockpiles, hands free.
#define V104_TRASH 104
#define V103_ITEM_TYPE_COUNT 73
#define MOVER_V103_SIZE 344   // sizeof(Mover) in v93-v103 (ends with bladder)
#if UINTPTR_MAX > 0xFFFFFFFFu   // byte sizes measured on 64-bit (the web build is 32-bit)
_Static_assert(offsetof(Mover, heldTrash) == MOVER_V103_SIZE, "Mover v103 layout must be a prefix of Mover");
#endif
// v105: MAT_CONCRETE (stockpile allowedMaterials grows from V104_MAT_COUNT). CELL_RAILING is
// appended to CellType too, but nothing saved is sized by the cell count. Older saves: old
// stockpiles allow the new material.
#define V105_CONCRETE 105
#define V104_MAT_COUNT 19
#define V104_ITEM_TYPE_COUNT 78
_Static_assert(MAT_CONCRETE == V104_MAT_COUNT, "v104 materials end where MAT_CONCRETE starts");
// v106: inventory. Three item types (pocket jacket, backpack, plastic bag: stockpile
// allowedTypes grows from V105_ITEM_TYPE_COUNT) and Mover.hands[2] + Mover.wornBack at the end
// of the Mover. Older saves: hands free, nothing on the back.
#define V106_INVENTORY 106
#define V105_ITEM_TYPE_COUNT 78
#define V105_MAT_COUNT 20
#define MOVER_V105_RECORD 352   // sizeof(Mover) in v104-v105 (heldTrash + 4 bytes padding)
#define MOVER_V105_DATA   348   // the part of it that holds fields (up to and with heldTrash)
#if UINTPTR_MAX > 0xFFFFFFFFu   // byte sizes measured on 64-bit (the web build is 32-bit)
_Static_assert(offsetof(Mover, hands) == MOVER_V105_DATA, "Mover v105 layout must be a prefix of Mover");
#endif
_Static_assert(MAT_COUNT == V105_MAT_COUNT, "v106 changes no materials: add a migration if MAT_COUNT grew");
// v107: scrounging. Two item types (burger, leftovers: stockpile allowedTypes grows from
// V106_ITEM_TYPE_COUNT). New FreetimeState values and a trait are appended (no size change).
#define V107_SCROUNGE 107
#define V106_ITEM_TYPE_COUNT 81
// v108: container contents lists (Item.firstChild / nextSibling at the end of the Item).
// Older saves: items read as ITEM_V107_SIZE records; the lists are rebuilt after every load.
#define V108_CONTENTS_LISTS 108
#define ITEM_V107_SIZE 60
_Static_assert(offsetof(Item, firstChild) == ITEM_V107_SIZE, "Item v107 layout must be a prefix of Item");
// v109: Mover.setAside[2] at the end of the Mover (things put down for a job, see inventory.c).
// Older saves: none set aside.
#define V109_SET_ASIDE 109
// v110: one-way layer (grid.h oneWayLayer, one byte per cell: one-way ladders) after the
// track connections grid. Older saves: every cell both ways.
#define V110_ONE_WAY 110
// v111: relations (relations.h MoverRelations, one per saved mover) after the conveyor belts.
// Older saves: nobody knows anybody.
#define V111_RELATIONS 111
// v112: each mover's action queue (action_queue.h MoverQueue), right after the mover paths.
// Older saves: every queue empty (nobody was in FREETIME_QUEUE).
#define V112_ACTION_QUEUE 112
#define V113_TOWN 113            // town roads + lots (town.c), after the relations
// v114: saltpeter and gunpowder (blast mining): stockpile allowedTypes grows from
// V113_ITEM_TYPE_COUNT. DESIGNATION_BLAST and JOBTYPE_BLAST are appended (no size change).
#define V114_GUNPOWDER 114
// v115: game rules after the springs settings: talkEnabled, autoGatherings, moodEnabled,
// jobDistanceWeight, toiletsPlumbed, and the running game's name (char[16], "" = none).
// Older saves: survival-mode saves get survival's rules; others keep the session's values.
#define V115_GAME_RULES 115
#define SAVED_GAME_NAME_LEN 16
// v116: tide wave + surf settings (tideWaveHours, tideWaveAngle, tideSurf, tideSurfReach,
// tideSurfPeriod, tideSurfHeight, tideBeachReach) and beltSpeed, after the v115 game rules.
// Older saves: the startup defaults.
#define V116_TIDE_WAVE_BELT 116
// v117: furniture fuel (furniture.c furnitureFuel: game hours a burning barrel has left), one
// float per saved furniture in save order, after the town. Older saves: full.
#define V117_FURNITURE_FUEL 117
// v118: dayLength (game seconds per day) after beltSpeed. Older saves: 360 (the games' pace) if
// they ran a game or survival rules, else the session's value.
#define V118_DAY_LENGTH 118
// v119: money (money.h): ITEM_COIN appended (stockpile allowedTypes grows from
// V118_ITEM_TYPE_COUNT) and one int per saved mover (moverCoins, the purse) right after the
// action queues. Older saves: empty purses.
#define V119_MONEY 119
// v120: the social need (social.h moverSocial: one float per saved mover) right after the
// purses. Older saves: everyone 1 (plenty of company). Moodlets Lonely / Very lonely / Good
// company appended (fixed-size moodlet slots: no size change).
#define V120_SOCIAL 120
// v121: shops (money.h): stockpileForSale (MAX_STOCKPILES bools) and stockpileTill (MAX_STOCKPILES
// ints) right after the stockpiles. Older saves: nothing for sale, empty tills.
#define V121_SHOPS 121
// v122: places (places.h, ownership and access): the place layer (uint16 per cell) right after
// the one-way layer; the group table, the place table and each saved mover's groups right after
// the social need. Older saves: no places, no groups (everything public).
#define V122_PLACES 122
// v123: stockpiles sized to their area (stockpiles.h). After the items: stockpileHighWater, then per
// slot below it the Stockpile struct (array pointers written as NULL) and, if active, its per-cell
// arrays (width * height each: cells, slots, reservedBy, slotCounts, slotTypes, slotMaterials,
// slotIsContainer, groundItemIdx); then stockpileForSale and stockpileTill, stockpileHighWater each.
// Older saves: V122_MAX_STOCKPILES fixed-size StockpileV122 (or older) structs, shops 64 each.
#define V123_STOCKPILE_CELLS 123
// v124: soil moisture (moisture.h): a byte per cell right after the place layer. Older saves:
// worked out on the first tick from the wetness bits (soil under water full, else "normal").
#define V124_SOIL_MOISTURE 124
// v125: mechanisms (mechanisms.h): the mechanism table, the link table and the doors waiting to
// lock, right after the weather state (before the end marker). Older saves: none.
#define V125_MECHANISMS 125
// v126: pipes (pipes.h): the pipe byte per cell (pipeGrid) right after the soil moisture layer.
// Older saves: no pipes.
#define V126_PIPES 126
// v127: soil mixes (soil_mix.h): the mix byte per cell (soilMixGrid) right after the pipe layer.
// Older saves: no mixes (every soil its plain row).
#define V127_SOIL_MIX 127
// v128: ITEM_STRAW appended (town farms' harvests leave straw for the compost pile): the stockpile
// header's allowedTypes grows from V127_ITEM_TYPE_COUNT. v123-v127 headers are read as
// StockpileV127. Older saves: old stockpiles don't take straw.
#define V128_STRAW 128
// v129: 2-wide track (widetrack.h): settings, lines as their pieces, carts, stops and riders, right
// after the mechanisms (before the end marker). Older saves: none.
#define V129_WIDE_TRACK 129
// v130: livestock (animals.h AnimalLife): one AnimalLife per animal right after the animals, then
// the livestock settings (4 floats). Older saves: every animal wild.
#define V130_LIVESTOCK 130
// v131: CELL_GATE (a cell type at the end of CellType: people pass, animals don't) and the Gate
// recipe (CONSTRUCTION_GATE, appended). No layout change: the version keeps older builds off saves
// that hold gates.
#define V131_GATE 131
// v132: livestockBreedGrass (a float after the other livestock settings): young only when the grass
// in sight can feed the herd plus one. Older saves: 0 (grass doesn't matter, as before).
#define V132_BREED_GRASS 132
// v133: milk. ITEM_MILK (appended: the stockpile header's allowedTypes grows from
// V132_ITEM_TYPE_COUNT, v128-v132 headers are read as StockpileV132), AnimalLife gains milkHours
// and udder (v130-v132 read as AnimalLifeV132), livestockMilkDays and livestockUdderHours after
// livestockBreedGrass. Older saves: no cow gives milk.
#define V133_MILK 133
// v134: hay troughs. FURNITURE_TROUGH and CONSTRUCTION_TROUGH (appended); furnitureFeed, one float
// per saved furniture after the furniture fuel. Older saves: every trough empty (there were none).
#define V134_TROUGH 134
// v135: livestock sexes. AnimalLife.male takes one of its two pad bytes (no layout change). Older
// saves: every other grown tame animal not giving milk becomes a bull, so their herds still calve.
#define V135_LIVESTOCK_SEX 135
// v136: LOT_PASTURE (a town lot kind, appended). No layout change: the version keeps older builds
// off saves that hold pastures.
#define V136_PASTURE 136
// v137: the town butcher. ITEM_COW_CARCASS appended (stockpile headers v133-v136 are read as
// StockpileV136, V136_ITEM_TYPE_COUNT types); LOT_BUTCHER appended; after the town section each
// lot's keep number (pastures: the herd the butcher culls down to, 0 = from the grass).
#define V137_BUTCHER 137
// v138: LOT_DINER (a town lot kind, appended). No layout change: keeps older builds off saves with diners.
#define V138_DINER 138
// v139: the smokehouse. ITEM_SMOKED_MEAT appended (stockpile headers v137-v138 are read as
// StockpileV138, V138_ITEM_TYPE_COUNT types); WORKSHOP_SMOKEHOUSE appended (no layout change).
#define V139_SMOKEHOUSE 139
// v140: the dairy. ITEM_CHEESE appended (stockpile headers v139 are read as StockpileV139,
// V139_ITEM_TYPE_COUNT types); LOT_DAIRY appended.
#define V140_DAIRY 140
// v141: manure. ITEM_MANURE appended (stockpile headers v140 are read as StockpileV140,
// V140_ITEM_TYPE_COUNT types).
#define V141_MANURE 141
// v142: shoes. ITEM_SHOES appended (stockpile headers v141 are read as StockpileV141,
// V141_ITEM_TYPE_COUNT types); LOT_TANNERY appended; moverShoes after the social need (shoes.h).
#define V142_SHOES 142
// v143: the brewery. ITEM_BEET_SEEDS, ITEM_SUGAR_BEET, ITEM_BEER, ITEM_COLA, ITEM_EMPTY_BOTTLE appended
// (stockpile headers v142 are read as StockpileV142, V142_ITEM_TYPE_COUNT types); LOT_BREWERY and
// LOT_BEET_FARM, CROP_SUGAR_BEET, WORKSHOP_BREWING_VAT, ACT_DRINK appended (no layout change).
#define V143_BREWERY 143
// v144: the glass kiln. LOT_PEAT_PIT, LOT_SAND_PIT, LOT_GLASS_KILN and the kiln's "Blow Bottles"
// recipe appended (no layout change: older builds must not read lot kinds and a bill they don't know).
#define V144_GLASS_KILN 144
// v145: wooden kegs and cups. ITEM_EMPTY_KEG, ITEM_BEER_KEG, ITEM_COLA_KEG, ITEM_WOODEN_CUP, ITEM_DRAFT_BEER,
// ITEM_DRAFT_COLA appended (stockpile headers v143-v144 are read as StockpileV144, V144_ITEM_TYPE_COUNT
// types); LOT_WOODLOT, LOT_WOODSHOP, WORKSHOP_KEG_TAP, the carpenter's Make Keg and Carve Cups and the
// brewing vat's Fill Beer Keg and Fill Cola Keg appended (no other layout change).
#define V145_KEGS 145
// v146: clothes wear (clothes.h): a clothing item's wear lives in its Item.spoilageTimer (unused
// for clothing before: older saves' clothes load as new); LOT_FLAX_FARM, LOT_TAILOR, ACT_PUT_ON_CLOTHES
// and three moodlets appended (no layout change: an older build must not read lot kinds, a queue
// step or moodlets it doesn't know). A town save from before it gets its residents dressed on load.
#define V146_CLOTHES 146
// v147: the action queue holds interactions (action_queue.h Interaction, docs/todo/architecture/
// action-queue-and-need-index.md "The Sims model"): MoverQueue grew. v112-v146 queues are read
// as MoverQueueV146; their steps become the head (INT_STEPS).
#define V147_INTERACTIONS 147
#define V127_ITEM_TYPE_COUNT 86
#define V132_ITEM_TYPE_COUNT 87
#define V136_ITEM_TYPE_COUNT 88
#define V138_ITEM_TYPE_COUNT 89
#define V139_ITEM_TYPE_COUNT 90
#define V140_ITEM_TYPE_COUNT 91
#define V141_ITEM_TYPE_COUNT 92
#define V142_ITEM_TYPE_COUNT 93
#define V144_ITEM_TYPE_COUNT 98
#define V122_MAX_STOCKPILES 64
#define V122_ITEM_TYPE_COUNT 86
#define V122_MAT_COUNT 20
#define V118_ITEM_TYPE_COUNT 85
#define V113_ITEM_TYPE_COUNT 83
_Static_assert(ITEM_SALTPETER == V113_ITEM_TYPE_COUNT, "v114 item types start where v113's ended");
_Static_assert(ITEM_COIN == V118_ITEM_TYPE_COUNT, "v119 item types start where v118's ended");
_Static_assert(ITEM_STRAW == V127_ITEM_TYPE_COUNT, "v128 item types start where v127's ended");
_Static_assert(ITEM_MILK == V132_ITEM_TYPE_COUNT, "v133 item types start where v132's ended");
_Static_assert(ITEM_COW_CARCASS == V136_ITEM_TYPE_COUNT, "v137 item types start where v136's ended");
_Static_assert(ITEM_SMOKED_MEAT == V138_ITEM_TYPE_COUNT, "v139 item types start where v138's ended");
_Static_assert(ITEM_CHEESE == V139_ITEM_TYPE_COUNT, "v140 item types start where v139's ended");
_Static_assert(ITEM_MANURE == V140_ITEM_TYPE_COUNT, "v141 item types start where v140's ended");
_Static_assert(ITEM_SHOES == V141_ITEM_TYPE_COUNT, "v142 item types start where v141's ended");
_Static_assert(ITEM_BEET_SEEDS == V142_ITEM_TYPE_COUNT, "v143 item types start where v142's ended");
_Static_assert(ITEM_EMPTY_KEG == V144_ITEM_TYPE_COUNT, "v145 item types start where v144's ended");
#define MOVER_V108_SIZE 360   // sizeof(Mover) in v106-v108 (ends with wornBack)
#if UINTPTR_MAX > 0xFFFFFFFFu   // byte sizes measured on 64-bit (the web build is 32-bit)
_Static_assert(offsetof(Mover, setAside) == MOVER_V108_SIZE, "Mover v108 layout must be a prefix of Mover");
#endif
static inline void FreadLegacyIntsAsU8(uint8_t* dst, size_t n, FILE* f) {
    int32_t buf[256];
    while (n > 0) {
        size_t k = n < 256 ? n : 256;
        size_t got = fread(buf, sizeof(int32_t), k, f);
        for (size_t i = 0; i < got; i++) dst[i] = (uint8_t)buf[i];
        if (got < k) return;
        dst += k; n -= k;
    }
}
static inline void FreadLegacyIntsAsU16(uint16_t* dst, size_t n, FILE* f) {
    int32_t buf[256];
    while (n > 0) {
        size_t k = n < 256 ? n : 256;
        size_t got = fread(buf, sizeof(int32_t), k, f);
        for (size_t i = 0; i < got; i++) {
            int32_t v = buf[i];
            dst[i] = (uint16_t)(v < 0 ? 0 : (v > 65535 ? 65535 : v));
        }
        if (got < k) return;
        dst += k; n -= k;
    }
}

// V82 Mover struct (before name/gender/age/appearanceSeed/isDrafted fields added in v83)
typedef struct {
    float x, y, z;
    Point goal;
    int pathLength;
    int pathIndex;
    bool active;
    bool needsRepath;
    int repathCooldown;
    float speed;
    float timeNearWaypoint;
    float lastX, lastY, lastZ;
    float timeWithoutProgress;
    float fallTimer;
    float workAnimPhase;
    float hunger;
    float energy;
    int freetimeState;
    int needTarget;
    float needProgress;
    float needSearchCooldown;
    float starvationTimer;
    float thirst;
    float dehydrationTimer;
    float bodyTemp;
    float hypothermiaTimer;
    float avoidX, avoidY;
    int currentJobId;
    int lastJobType;
    int lastJobResult;
    int lastJobTargetX, lastJobTargetY, lastJobTargetZ;
    unsigned long lastJobEndTick;
    MoverCapabilities capabilities;
    int equippedTool;
    int equippedClothing;
    // No name/gender/age/appearanceSeed/isDrafted in V82
} MoverV82;

// V85 Mover struct (before transport fields added in v86)
typedef struct {
    float x, y, z;
    Point goal;
    int pathLength;
    int pathIndex;
    bool active;
    bool needsRepath;
    int repathCooldown;
    float speed;
    float timeNearWaypoint;
    float lastX, lastY, lastZ;
    float timeWithoutProgress;
    float fallTimer;
    float workAnimPhase;
    float hunger;
    float energy;
    int freetimeState;
    int needTarget;
    float needProgress;
    float needSearchCooldown;
    float starvationTimer;
    float thirst;
    float dehydrationTimer;
    float bodyTemp;
    float hypothermiaTimer;
    float avoidX, avoidY;
    int currentJobId;
    int lastJobType;
    int lastJobResult;
    int lastJobTargetX, lastJobTargetY, lastJobTargetZ;
    unsigned long lastJobEndTick;
    MoverCapabilities capabilities;
    int equippedTool;
    int equippedClothing;
    char name[16];
    uint8_t gender;
    uint8_t age;
    uint32_t appearanceSeed;
    bool isDrafted;
    // No transport fields in V85
} MoverV85;

// V89 Mover struct (before mood fields added in v90)
typedef struct {
    float x, y, z;
    Point goal;
    int pathLength;
    int pathIndex;
    bool active;
    bool needsRepath;
    int repathCooldown;
    float speed;
    float timeNearWaypoint;
    float lastX, lastY, lastZ;
    float timeWithoutProgress;
    float fallTimer;
    float workAnimPhase;
    float hunger;
    float energy;
    int freetimeState;
    int needTarget;
    float needProgress;
    float needSearchCooldown;
    float starvationTimer;
    float thirst;
    float dehydrationTimer;
    float bodyTemp;
    float hypothermiaTimer;
    float avoidX, avoidY;
    int currentJobId;
    int lastJobType;
    int lastJobResult;
    int lastJobTargetX, lastJobTargetY, lastJobTargetZ;
    unsigned long lastJobEndTick;
    MoverCapabilities capabilities;
    int equippedTool;
    int equippedClothing;
    char name[16];
    uint8_t gender;
    uint8_t age;
    uint32_t appearanceSeed;
    bool isDrafted;
    // No mood fields in V89
    int transportState;
    int transportStation;
    int transportExitStation;
    int transportTrainIdx;
    Point transportFinalGoal;
} MoverV89;

// V85 Train struct (before station/transport fields added in v86)
typedef struct {
    float x, y;
    int z;
    int cellX, cellY;
    int prevCellX, prevCellY;
    float speed;
    float progress;
    int lightCellX, lightCellY;
    bool active;
    // No cartState, stateTimer, atStation, ridingMovers, ridingCount in V85
} TrainV85;

// V86 TrainStation struct (before multi-cell platform fields added in v87)
typedef struct {
    int trackX, trackY, z;
    int platX, platY;
    bool active;
    // No platformCells, platformCellCount, queueDirX/Y in V86
    int waitingMovers[MAX_STATION_WAITING];
    float waitingSince[MAX_STATION_WAITING];
    int waitingCount;
} TrainStationV86;

// V91 Item struct (before temperature field added in v92)
typedef struct {
    float x, y, z;
    ItemType type;
    ItemState state;
    uint8_t material;
    bool natural;
    bool active;
    int reservedBy;
    float unreachableCooldown;
    int stackCount;
    int containedIn;
    int contentCount;
    uint32_t contentTypeMask;
    float spoilageTimer;
    uint8_t condition;
    // No temperature field in V91
} ItemV91;

// V90 item type count (before ITEM_BOILED_WATER, ITEM_SANDWICH added in v91)
#define V90_ITEM_TYPE_COUNT 68

// V90 Stockpile struct (allowedTypes was V90_ITEM_TYPE_COUNT)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V90_ITEM_TYPE_COUNT];
    bool allowedMaterials[V104_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV90;

// V103 Stockpile struct (v91-v103: allowedTypes was V103_ITEM_TYPE_COUNT). Same fields as
// StockpileV90, only the type count differs: one migration macro serves both.
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V103_ITEM_TYPE_COUNT];
    bool allowedMaterials[V104_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV103;

// V104 Stockpile struct (v104 only: allowedTypes already V104_ITEM_TYPE_COUNT, allowedMaterials
// still V104_MAT_COUNT, before MAT_CONCRETE)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V104_ITEM_TYPE_COUNT];
    bool allowedMaterials[V104_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV104;

// V105 Stockpile struct (v105 only: allowedTypes V105_ITEM_TYPE_COUNT, materials with concrete)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V105_ITEM_TYPE_COUNT];
    bool allowedMaterials[V105_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV105;

// V106 Stockpile struct (v106 only: allowedTypes V106_ITEM_TYPE_COUNT)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V106_ITEM_TYPE_COUNT];
    bool allowedMaterials[V105_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV106;

// V113 Stockpile struct (v107-v113: allowedTypes V113_ITEM_TYPE_COUNT)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V113_ITEM_TYPE_COUNT];
    bool allowedMaterials[V105_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV113;

// V118 Stockpile struct (v114-v118: allowedTypes V118_ITEM_TYPE_COUNT)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V118_ITEM_TYPE_COUNT];
    bool allowedMaterials[V105_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV118;

// V122 Stockpile struct (v119-v122): every per-cell array MAX_STOCKPILE_SIZE^2, saved whole.
// The older structs migrate into this one (MIGRATE_OLD_STOCKPILE*), then StockpileFromV122
// (saveload.c) makes a sized Stockpile of it.
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V122_ITEM_TYPE_COUNT];
    bool allowedMaterials[V122_MAT_COUNT];
    bool cells[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slots[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int reservedBy[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int slotCounts[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    ItemType slotTypes[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    uint8_t slotMaterials[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int maxStackSize;
    int priority;
    int maxContainers;
    bool slotIsContainer[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int groundItemIdx[MAX_STOCKPILE_SIZE * MAX_STOCKPILE_SIZE];
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV122;

// V127 Stockpile header (v123-v127): the Stockpile struct as it was saved, allowedTypes one
// shorter (the per-cell arrays follow it in the save, sized width * height, unchanged)
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V127_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV127;

// V132 Stockpile header (v128-v132): as StockpileV127 with V132_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V132_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV132;

// V136 Stockpile header (v133-v136): as StockpileV136 with V136_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V136_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV136;

// V138 Stockpile header (v137-v138): as Stockpile with V138_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V138_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV138;

// V139 Stockpile header (v139): as Stockpile with V139_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V139_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV139;

// V146 action queue (v112-v146): steps only
typedef struct {
    MoverAction steps[MAX_MOVER_ACTIONS];
    uint8_t count, current, source, suspended;
    int heldItem;
    int seat;
} MoverQueueV146;

// V140 Stockpile header (v140): as Stockpile with V140_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V140_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV140;

// V141 Stockpile header (v141): as Stockpile with V141_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V141_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV141;

// V142 Stockpile header (v142): as Stockpile with V142_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V142_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV142;

// V144 Stockpile header (v143-v144): as Stockpile with V144_ITEM_TYPE_COUNT types
typedef struct {
    int x, y, z;
    int width, height;
    bool active;
    bool allowedTypes[V144_ITEM_TYPE_COUNT];
    bool allowedMaterials[MAT_COUNT];
    bool* cells;
    int* slots;
    int* reservedBy;
    int* slotCounts;
    ItemType* slotTypes;
    uint8_t* slotMaterials;
    bool* slotIsContainer;
    int* groundItemIdx;
    int maxStackSize;
    int priority;
    int maxContainers;
    int freeSlotCount;
    bool rejectsRotten;
} StockpileV144;

// V132 AnimalLife (v130-v132): before milkHours and udder
typedef struct {
    uint8_t species, tame, pad[2];
    float fullness, starveHours, ageHours, breedHours;
} AnimalLifeV132;

// Stockpiles in a save (saveload.c): write the current format; read any version into
// dst[MAX_STOCKPILES] (inactive, no arrays on entry) and the shops (MAX_STOCKPILES each)
#include <stdio.h>
void StockpilesSave(FILE* f);
void StockpilesLoad(FILE* f, int version, Stockpile* dst, bool* forSale, int* till);

// Copy an old stockpile (StockpileV90 ... V118) into a StockpileV122; item types the old
// save didn't know are not allowed, materials it didn't know are
#define MIGRATE_OLD_STOCKPILE(sp, old, oldTypeCount) MIGRATE_OLD_STOCKPILE_M(sp, old, oldTypeCount, V104_MAT_COUNT)
#define MIGRATE_OLD_STOCKPILE_M(sp, old, oldTypeCount, oldMatCount) do { \
    (sp)->x = (old)->x; (sp)->y = (old)->y; (sp)->z = (old)->z; \
    (sp)->width = (old)->width; (sp)->height = (old)->height; \
    (sp)->active = (old)->active; \
    memset((sp)->allowedTypes, 0, sizeof((sp)->allowedTypes)); \
    memcpy((sp)->allowedTypes, (old)->allowedTypes, (oldTypeCount) * sizeof(bool)); \
    for (int m_ = 0; m_ < (int)sizeof((sp)->allowedMaterials); m_++) (sp)->allowedMaterials[m_] = true; \
    memcpy((sp)->allowedMaterials, (old)->allowedMaterials, (oldMatCount) * sizeof(bool)); \
    memcpy((sp)->cells, (old)->cells, sizeof((sp)->cells)); \
    memcpy((sp)->slots, (old)->slots, sizeof((sp)->slots)); \
    memcpy((sp)->reservedBy, (old)->reservedBy, sizeof((sp)->reservedBy)); \
    memcpy((sp)->slotCounts, (old)->slotCounts, sizeof((sp)->slotCounts)); \
    memcpy((sp)->slotTypes, (old)->slotTypes, sizeof((sp)->slotTypes)); \
    memcpy((sp)->slotMaterials, (old)->slotMaterials, sizeof((sp)->slotMaterials)); \
    (sp)->maxStackSize = (old)->maxStackSize; \
    (sp)->priority = (old)->priority; \
    (sp)->maxContainers = (old)->maxContainers; \
    memcpy((sp)->slotIsContainer, (old)->slotIsContainer, sizeof((sp)->slotIsContainer)); \
    memcpy((sp)->groundItemIdx, (old)->groundItemIdx, sizeof((sp)->groundItemIdx)); \
    (sp)->freeSlotCount = (old)->freeSlotCount; \
    (sp)->rejectsRotten = (old)->rejectsRotten; \
} while (0)

// V87 Train struct (before multi-car trail fields added in v88)
typedef struct {
    float x, y;
    int z;
    int cellX, cellY;
    int prevCellX, prevCellY;
    float speed;
    float progress;
    int lightCellX, lightCellY;
    bool active;
    int cartState;
    float stateTimer;
    int atStation;
    int ridingMovers[MAX_CART_CAPACITY];
    int ridingCount;
    // No carCount, trail fields in V87
} TrainV87;

// V96 Train struct (v88-v96: multi-car, before freight added in v97). Same layout as the
// start of Train.
typedef struct {
    float x, y;
    int z;
    int cellX, cellY;
    int prevCellX, prevCellY;
    float speed;
    float progress;
    int lightCellX, lightCellY;
    bool active;
    int cartState;
    float stateTimer;
    int atStation;
    int ridingMovers[MAX_CART_CAPACITY];
    int ridingCount;
    int carCount;
    int trailCellX[MAX_TRAIL_LENGTH];
    int trailCellY[MAX_TRAIL_LENGTH];
    int trailCount;
} TrainV96;

_Static_assert(offsetof(Train, cargo) == sizeof(TrainV96), "TrainV96 must be the start of Train");

static inline void MigrateTrainV96(Train* t, const TrainV96* old) {
    memset(t, 0, sizeof(*t));
    memcpy(t, old, sizeof(*old));   // TrainV96 is a prefix of Train
    t->cargoCount = 0;
}

#endif
