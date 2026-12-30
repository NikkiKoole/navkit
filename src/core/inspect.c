// Save file inspector - compiled with the game binary
// Usage: ./bin/path --inspect [filename] [options]

#include "../entities/action_queue.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../world/grid.h"
#include "../simulation/water.h"
#include "../simulation/fire.h"
#include "../simulation/smoke.h"
#include "../simulation/steam.h"
#include "../simulation/temperature.h"
#include "../simulation/farming.h"
#include "../entities/items.h"
#include "../entities/item_defs.h"
#include "../entities/stockpiles.h"
#include "../world/designations.h"
#include "../entities/mover.h"
#include "../entities/animals.h"
#include "../entities/trains.h"
#include "../entities/jobs.h"
#include "../entities/workshops.h"
#include "../world/pathfinding.h"
#include "save_migrations.h"
#include "save_rle.h"
#include "../world/cell_defs.h"
#include "../world/material.h"
#include "../world/biome.h"
#include "../simulation/trees.h"
#include "../simulation/lighting.h"
#include "../simulation/plants.h"
#include "../entities/furniture.h"
#include "../entities/belts.h"
#include "../entities/relations.h"
#include "../entities/town.h"
#include "../entities/places.h"
#include "../simulation/mood.h"
#include "save_migrations.h"

#define INSPECT_V21_MAT_COUNT 10
#define INSPECT_SAVE_MAGIC 0x4E41564B

// Section markers (must match saveload.c)
#define MARKER_GRIDS    0x47524944  // "GRID"
#define MARKER_ENTITIES 0x454E5449  // "ENTI"
#define MARKER_VIEW     0x56494557  // "VIEW"
#define MARKER_SETTINGS 0x53455454  // "SETT"
#define MARKER_END      0x454E4421  // "END!"

// Save version of the file being inspected (v96+: temperatures are offsets from ambient)
static uint32_t insp_saveVersion;

static const char* InspectItemName(const Item* item, char* buffer, size_t bufferSize) {
    const char* base = (item->type < ITEM_TYPE_COUNT) ? ItemName(item->type) : "?";
    MaterialType mat = (MaterialType)item->material;
    if (mat == MAT_NONE) {
        mat = (MaterialType)DefaultMaterialForItemType(item->type);
    }
    if (mat != MAT_NONE && ItemTypeUsesMaterialName(item->type)) {
        char matName[32];
        snprintf(matName, sizeof(matName), "%s", MaterialName(mat));
        if (matName[0] >= 'a' && matName[0] <= 'z') {
            matName[0] = (char)(matName[0] - 'a' + 'A');
        }
        snprintf(buffer, bufferSize, "%s %s", matName, base);
        return buffer;
    }
    return base;
}

// Names come from header functions: CellTypeName(), JobTypeName(), DesignationTypeName()
static const char* itemStateNames[] = {"ON_GROUND", "CARRIED", "IN_STOCKPILE"};
static const char* finishNames[] = {"ROUGH", "SMOOTH", "POLISHED", "ENGRAVED"};

// Loaded data (separate from game globals so we don't corrupt game state)
static uint64_t insp_worldSeed = 0;
static int insp_gridW, insp_gridH, insp_gridD, insp_chunkW, insp_chunkH;
static uint8_t* insp_gridCells = NULL;

// One per-cell layer of the save's grid section: plain [z][y][x] elements, or (v95+) a
// run-length coded stream of them (save_rle.h). Must stay in step with saveload.c.
static void InspReadLayer(FILE* f, void* dst, size_t es, size_t totalCells, bool rle) {
    if (!rle) { fread(dst, es, totalCells, f); return; }
    RleReader r;
    RleReaderBegin(&r, f, es);
    RleReaderPull(&r, dst, totalCells);
    if (!RleReaderEnd(&r)) printf("WARNING: malformed run-length layer (elem %zu bytes)\n", es);
}
static void InspSkipLayer(FILE* f, size_t es, size_t totalCells, bool rle) {
    if (!rle) { fseek(f, (long)(totalCells * es), SEEK_CUR); return; }
    RleReader r;
    RleReaderBegin(&r, f, es);
    RleReaderSkip(&r, totalCells);
    if (!RleReaderEnd(&r)) printf("WARNING: malformed run-length layer (elem %zu bytes)\n", es);
}
  // CellType values
static WaterCell* insp_waterCells = NULL;
static FireCell* insp_fireCells = NULL;
static SmokeCell* insp_smokeCells = NULL;
static SteamCell* insp_steamCells = NULL;
static uint8_t* insp_cellFlags = NULL;
static uint8_t* insp_wallMaterials = NULL;
static uint8_t* insp_floorMaterials = NULL;
static uint8_t* insp_wallNatural = NULL;
static uint8_t* insp_floorNatural = NULL;
static uint8_t* insp_wallFinish = NULL;
static uint8_t* insp_floorFinish = NULL;
static uint8_t* insp_vegetation = NULL;
static TempCell* insp_tempCells = NULL;
static Designation* insp_designations = NULL;
static int insp_itemHWM = 0;
static Item* insp_items = NULL;
static Stockpile* insp_stockpiles = NULL;
static int insp_gatherZoneCount = 0;
static GatherZone* insp_gatherZones = NULL;
static Blueprint* insp_blueprints = NULL;
static Workshop* insp_workshops = NULL;
static int insp_moverCount = 0;
static Mover* insp_movers = NULL;
static Point (*insp_moverPaths)[MAX_MOVER_PATH] = NULL;
static int insp_moverCoins[MAX_MOVERS];   // purses (v119+, money.h)
static bool insp_forSale[MAX_STOCKPILES];   // shops (v121+, money.h)
static int insp_till[MAX_STOCKPILES];
static float insp_moverSocial[MAX_MOVERS];   // the social need (v120+, social.h)
static OwnerGroup insp_groups[MAX_GROUPS];        // places.h (v122+)
static int16_t insp_moverGroups[MAX_MOVERS][MAX_MOVER_GROUPS];
static int insp_animalCount = 0;
static Animal* insp_animals = NULL;
static AnimalLife insp_animalLife[MAX_ANIMALS];   // livestock (v130+)
static int insp_trainCount = 0;
static Train* insp_trains = NULL;
static int insp_stationCount = 0;
static TrainStation* insp_stations = NULL;
static int insp_jobHWM = 0, insp_activeJobCnt = 0;
static Job* insp_jobs = NULL;
static int* insp_activeJobList = NULL;

static void print_mover(int idx) {
    if (idx < 0 || idx >= insp_moverCount) {
        printf("Mover %d out of range (0-%d)\n", idx, insp_moverCount-1);
        return;
    }
    Mover* m = &insp_movers[idx];
    printf("\n=== MOVER %d: %s ===\n", idx, m->name[0] ? m->name : "(unnamed)");
    printf("Gender: %s, Age: %d, AppearanceSeed: %u\n",
           m->gender == 1 ? "F" : "M", m->age, m->appearanceSeed);
    printf("Drafted: %s\n", m->isDrafted ? "YES" : "no");
    printf("Position: (%.2f, %.2f, z%.0f) -> cell (%d, %d)\n",
           m->x, m->y, m->z, (int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE));
    printf("Active: %s\n", m->active ? "YES" : "no");
    printf("Speed: %.1f\n", m->speed);
    printf("Goal: (%d, %d, z%d)\n", m->goal.x, m->goal.y, m->goal.z);
    printf("Path: length=%d, index=%d\n", m->pathLength, m->pathIndex);
    if (m->pathLength > 0 && m->pathIndex >= 0 && m->pathIndex < m->pathLength) {
        printf("  Next waypoint: (%d, %d, z%d)\n", 
               insp_moverPaths[idx][m->pathIndex].x, insp_moverPaths[idx][m->pathIndex].y, insp_moverPaths[idx][m->pathIndex].z);
        printf("  Final waypoint: (%d, %d, z%d)\n",
               insp_moverPaths[idx][0].x, insp_moverPaths[idx][0].y, insp_moverPaths[idx][0].z);
    }
    printf("Needs repath: %s\n", m->needsRepath ? "YES" : "no");
    printf("Repath cooldown: %d frames\n", m->repathCooldown);
    printf("Time without progress: %.2f sec%s\n", m->timeWithoutProgress,
           m->timeWithoutProgress > 2.0f ? " (STUCK!)" : "");
    printf("Time near waypoint: %.2f sec\n", m->timeNearWaypoint);
    printf("Last position: (%.2f, %.2f)\n", m->lastX, m->lastY);
    printf("Fall timer: %.2f\n", m->fallTimer);
    printf("Job ID: %d\n", m->currentJobId);

    // Transport state
    {
        const char* tsNames[] = {"NONE", "WALKING_TO_STATION", "WAITING", "RIDING"};
        int ts = m->transportState;
        printf("Transport: %s", (ts >= 0 && ts < 4) ? tsNames[ts] : "?");
        if (ts != TRANSPORT_NONE) {
            printf(" (station=%d, exitStation=%d, trainIdx=%d, finalGoal=(%d,%d,z%d))",
                   m->transportStation, m->transportExitStation, m->transportTrainIdx,
                   m->transportFinalGoal.x, m->transportFinalGoal.y, m->transportFinalGoal.z);
        }
        printf("\n");
    }

    // Mood
    printf("Mood: %.2f (%s), speed mult: %.2fx\n", m->mood, MoodLevelName(m->mood), GetMoodSpeedMult(m));
    if (m->traits[0] != TRAIT_NONE || m->traits[1] != TRAIT_NONE) {
        printf("Traits:");
        for (int t = 0; t < MAX_TRAITS; t++) {
            if (m->traits[t] != TRAIT_NONE)
                printf(" %s", traitDefs[m->traits[t]].name);
        }
        printf("\n");
    }
    if (m->moodletCount > 0) {
        printf("Moodlets (%d):\n", m->moodletCount);
        for (int ml = 0; ml < m->moodletCount; ml++) {
            Moodlet* mlt = &m->moodlets[ml];
            printf("  %s: %+.1f (%.0fs remaining)\n",
                   moodletDefs[mlt->type].name, mlt->value, mlt->remainingTime);
        }
    }

    if (m->currentJobId >= 0 && m->currentJobId < insp_jobHWM) {
        Job* job = &insp_jobs[m->currentJobId];
        printf("\n  --- Job %d ---\n", m->currentJobId);
        printf("  Type: %s\n", JobTypeName(job->type));
        printf("  Step: %d\n", job->step);
        printf("  Progress: %.2f\n", job->progress);
        if (job->targetItem >= 0) printf("  Target item: %d\n", job->targetItem);
        if (job->carryingItem >= 0) printf("  Carrying item: %d\n", job->carryingItem);
        if (job->targetStockpile >= 0) printf("  Target stockpile: %d slot (%d,%d)\n", 
            job->targetStockpile, job->targetSlotX, job->targetSlotY);
        if (job->targetMineX >= 0) printf("  Target mine: (%d,%d,z%d)\n", 
            job->targetMineX, job->targetMineY, job->targetMineZ);
        if (job->targetBlueprint >= 0) printf("  Target blueprint: %d\n", job->targetBlueprint);
    }
    
    printf("Capabilities: haul=%d mine=%d build=%d plant=%d\n",
           m->capabilities.canHaul, m->capabilities.canMine, m->capabilities.canBuild, m->capabilities.canPlant);

    // Needs / freetime
    printf("Hunger: %.1f%%\n", m->hunger * 100.0f);
    printf("Thirst: %.1f%%\n", m->thirst * 100.0f);
    printf("Energy: %.1f%%\n", m->energy * 100.0f);
    printf("Bladder: %.1f%%\n", m->bladder * 100.0f);
    { char mb[24]; printf("Purse: %s\n", MoneyFormat(insp_moverCoins[m - insp_movers], mb, sizeof mb)); }
    printf("Social: %.0f%%\n", insp_moverSocial[m - insp_movers] * 100.0f);
    for (int k = 0; k < MAX_MOVER_GROUPS; k++) {
        int g = insp_moverGroups[m - insp_movers][k];
        if (g > 0 && g < MAX_GROUPS && insp_groups[g].active) printf("Group: %s (#%d)\n", insp_groups[g].name, g);
    }
    printf("Body Temp: %.1f°C\n", m->bodyTemp);
    {
        const char* ftNames[] = {"NONE", "SEEKING_FOOD", "EATING", "SEEKING_REST", "RESTING",
                                 "SEEKING_WARMTH", "WARMING", "SEEKING_DRINK", "DRINKING",
                                 "SEEKING_NATURAL_WATER", "DRINKING_NATURAL",
                                 "SEEKING_TOILET", "USING_TOILET", "SEEKING_BUSH", "USING_BUSH",
                                 "SEEKING_TAP", "DRINKING_TAP"};
        int fs = m->freetimeState;
        int ftCount = (int)(sizeof(ftNames)/sizeof(ftNames[0]));
        printf("Freetime state: %s (%d)\n", (fs >= 0 && fs < ftCount) ? ftNames[fs] : "?", fs);
    }
    if (m->needTarget >= 0) printf("Need target: %d\n", m->needTarget);
    if (m->needProgress > 0.0f) printf("Need progress: %.2f sec\n", m->needProgress);
    if (m->needSearchCooldown > 0.0f) printf("Need search cooldown: %.2f sec\n", m->needSearchCooldown);
    if (m->starvationTimer > 0.0f) printf("Starvation timer: %.2f sec\n", m->starvationTimer);
    if (m->dehydrationTimer > 0.0f) printf("Dehydration timer: %.2f sec\n", m->dehydrationTimer);
    if (m->equippedTool >= 0) {
        printf("Equipped tool: item %d", m->equippedTool);
        if (m->equippedTool < insp_itemHWM && insp_items[m->equippedTool].active) {
            printf(" (%s)", ItemName(insp_items[m->equippedTool].type));
        }
        printf("\n");
    }
    if (m->equippedClothing >= 0) {
        printf("Equipped clothing: item %d", m->equippedClothing);
        if (m->equippedClothing < insp_itemHWM && insp_items[m->equippedClothing].active) {
            float reduction = GetClothingCoolingReduction(insp_items[m->equippedClothing].type);
            printf(" (%s, %.0f%% insulation)", ItemName(insp_items[m->equippedClothing].type), reduction * 100.0f);
        }
        printf("\n");
    }
}

static void print_item(int idx) {
    if (idx < 0 || idx >= insp_itemHWM) {
        printf("Item %d out of range (0-%d)\n", idx, insp_itemHWM-1);
        return;
    }
    Item* item = &insp_items[idx];
    printf("\n=== ITEM %d ===\n", idx);
    printf("Position: (%.2f, %.2f, z%.0f) -> cell (%d, %d)\n",
           item->x, item->y, item->z, (int)(item->x / CELL_SIZE), (int)(item->y / CELL_SIZE));
    printf("Active: %s\n", item->active ? "YES" : "no");
    {
        char nameBuf[64];
        const char* typeName = InspectItemName(item, nameBuf, sizeof(nameBuf));
        printf("Type: %s\n", typeName);
    }
    printf("State: %s\n", item->state < 3 ? itemStateNames[item->state] : "?");
    if (item->stackCount > 1) printf("Stack count: %d\n", item->stackCount);
    if (itemDefs[item->type].flags & IF_SPOILS) {
        static const char* cond[] = {"fresh", "stale", "rotten"};
        printf("Condition: %s (%.1f game hours old)\n", item->condition < 3 ? cond[item->condition] : "?",
               item->spoilageTimer / GameHoursToGameSeconds(1.0f));
    }
    printf("Reserved by mover: %d%s\n", item->reservedBy, 
           item->reservedBy >= 0 ? "" : " (none)");
    printf("Unreachable cooldown: %.2f\n", item->unreachableCooldown);
    
    // Find who's targeting this item
    for (int i = 0; i < insp_jobHWM; i++) {
        if (insp_jobs[i].targetItem == idx || insp_jobs[i].carryingItem == idx) {
            printf("  Referenced by job %d (mover %d): %s\n", 
                   i, insp_jobs[i].assignedMover,
                   insp_jobs[i].carryingItem == idx ? "CARRYING" : "TARGET");
        }
    }
}

static void print_job(int idx) {
    if (idx < 0 || idx >= insp_jobHWM) {
        printf("Job %d out of range (0-%d)\n", idx, insp_jobHWM-1);
        return;
    }
    Job* job = &insp_jobs[idx];
    printf("\n=== JOB %d ===\n", idx);
    printf("Type: %s (%d)\n", JobTypeName(job->type), job->type);
    printf("Assigned mover: %d\n", job->assignedMover);
    printf("Step: %d\n", job->step);
    printf("Progress: %.2f\n", job->progress);
    printf("Target item: %d\n", job->targetItem);
    printf("Carrying item: %d\n", job->carryingItem);
    printf("Target stockpile: %d\n", job->targetStockpile);
    printf("Target slot: (%d, %d)\n", job->targetSlotX, job->targetSlotY);
    printf("Target mine: (%d, %d, z%d)\n", job->targetMineX, job->targetMineY, job->targetMineZ);
    printf("Target blueprint: %d\n", job->targetBlueprint);
}

static void print_stockpile(int idx) {
    if (idx < 0 || idx >= MAX_STOCKPILES) {
        printf("Stockpile %d out of range\n", idx);
        return;
    }
    Stockpile* sp = &insp_stockpiles[idx];
    printf("\n=== STOCKPILE %d ===\n", idx);
    printf("Active: %s\n", sp->active ? "YES" : "no");
    if (!sp->active) return;
    
    printf("Position: (%d, %d, z%d)\n", sp->x, sp->y, sp->z);
    printf("Size: %d x %d\n", sp->width, sp->height);
    printf("Priority: %d\n", sp->priority);
    if (insp_forSale[idx]) printf("For sale: yes, till %d coins\n", insp_till[idx]);
    printf("Free slots: %d\n", sp->freeSlotCount);
    printf("Max stack: %d\n", sp->maxStackSize);
    printf("Allowed: ");
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) {
        if (sp->allowedTypes[t]) printf("%s ", ItemName(t));
    }
    printf("\n\nSlot grid (. = empty, X = inactive, # = count):\n");
    for (int y = 0; y < sp->height; y++) {
        printf("  ");
        for (int x = 0; x < sp->width; x++) {
            int i = y * sp->width + x;
            if (!sp->cells[i]) printf("X ");
            else if (sp->slots[i] < 0) printf(". ");
            else printf("%d ", sp->slotCounts[i]);
        }
        printf("\n");
    }
    
    // Show reservations
    printf("\nReservations:\n");
    int found = 0;
    for (int y = 0; y < sp->height; y++) {
        for (int x = 0; x < sp->width; x++) {
            int i = y * sp->width + x;
            if (sp->reservedBy[i] > 0) {
                printf("  Slot (%d,%d) reservations: %d\n", x, y, sp->reservedBy[i]);
                found++;
            }
        }
    }
    if (!found) printf("  (none)\n");
}

static const char* blueprintStateNames[] = {"AWAITING_MATERIALS", "READY_TO_BUILD", "BUILDING", "CLEARING"};

static void print_blueprint(int idx) {
    if (idx < 0 || idx >= MAX_BLUEPRINTS) {
        printf("Blueprint %d out of range\n", idx);
        return;
    }
    Blueprint* bp = &insp_blueprints[idx];
    printf("\n=== BLUEPRINT %d ===\n", idx);
    printf("Active: %s\n", bp->active ? "YES" : "no");
    if (!bp->active) return;
    
    printf("Position: (%d, %d, z%d)\n", bp->x, bp->y, bp->z);
    printf("State: %s\n", bp->state < 4 ? blueprintStateNames[bp->state] : "UNKNOWN");

    const ConstructionRecipe* recipe = GetConstructionRecipe(bp->recipeIndex);
    printf("Recipe: %s (index %d)\n", recipe ? recipe->name : "?", bp->recipeIndex);
    printf("Stage: %d/%d\n", bp->stage + 1, recipe ? recipe->stageCount : 0);
    if (recipe) {
        const ConstructionStage* stage = &recipe->stages[bp->stage];
        for (int s = 0; s < stage->inputCount; s++) {
            StageDelivery* sd = &bp->stageDeliveries[s];
            printf("  Slot %d: %d/%d delivered, %d reserved, alt=%d\n",
                   s, sd->deliveredCount, stage->inputs[s].count,
                   sd->reservedCount, sd->chosenAlternative);
        }
    }

    printf("Assigned builder: %d%s\n", bp->assignedBuilder,
           bp->assignedBuilder < 0 ? " (none)" : "");
    printf("Progress: %.1f%%\n", bp->progress * 100.0f);
}

static const char* billModeNames[] = {"DO_X_TIMES", "DO_UNTIL_X", "DO_FOREVER"};

static void print_workshop(int idx) {
    if (idx < 0 || idx >= MAX_WORKSHOPS) {
        printf("Workshop %d out of range\n", idx);
        return;
    }
    Workshop* ws = &insp_workshops[idx];
    printf("\n=== WORKSHOP %d ===\n", idx);
    printf("Active: %s\n", ws->active ? "YES" : "no");
    if (!ws->active) return;
    
    printf("Type: %s\n", ws->type < WORKSHOP_TYPE_COUNT ? workshopDefs[ws->type].name : "UNKNOWN");
    printf("Position: (%d, %d, z%d)\n", ws->x, ws->y, ws->z);
    printf("Size: %d x %d\n", ws->width, ws->height);
    printf("Work tile: (%d, %d)\n", ws->workTileX, ws->workTileY);
    printf("Output tile: (%d, %d)\n", ws->outputTileX, ws->outputTileY);
    printf("Assigned crafter: %d%s\n", ws->assignedCrafter,
           ws->assignedCrafter < 0 ? " (none)" : "");
    
    if (workshopDefs[ws->type].passive) {
        printf("Passive: YES\n");
        printf("Passive progress: %.1f%%\n", ws->passiveProgress * 100.0f);
        printf("Passive bill idx: %d\n", ws->passiveBillIdx);
        printf("Passive ready: %s\n", ws->passiveReady ? "YES" : "no");
    }
    
    printf("\nBills: %d\n", ws->billCount);
    for (int b = 0; b < ws->billCount; b++) {
        Bill* bill = &ws->bills[b];
        printf("  Bill %d: recipe=%d, mode=%s", b, bill->recipeIdx,
               bill->mode < 3 ? billModeNames[bill->mode] : "?");
        if (bill->suspended) printf(" [SUSPENDED]");
        if (bill->mode == BILL_DO_X_TIMES) {
            printf(" (%d/%d)", bill->completedCount, bill->targetCount);
        } else if (bill->mode == BILL_DO_UNTIL_X) {
            printf(" (until %d, completed: %d)", bill->targetCount, bill->completedCount);
        } else {
            printf(" (completed: %d)", bill->completedCount);
        }
        printf("\n");
    }
    
    printf("\nLinked input stockpiles: %d\n", ws->linkedInputCount);
    for (int i = 0; i < ws->linkedInputCount; i++) {
        printf("  Stockpile %d\n", ws->linkedInputStockpiles[i]);
    }
}

static void print_cell(int x, int y, int z) {
    if (x < 0 || x >= insp_gridW || y < 0 || y >= insp_gridH || z < 0 || z >= insp_gridD) {
        printf("Cell (%d,%d,%d) out of range\n", x, y, z);
        return;
    }
    int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
    CellType cell = insp_gridCells[idx];
    WaterCell water = insp_waterCells[idx];
    FireCell fire = insp_fireCells[idx];
    SmokeCell smoke = insp_smokeCells[idx];
    SteamCell steam = insp_steamCells[idx];
    TempCell temp = insp_tempCells[idx];
    Designation desig = insp_designations[idx];
    
    printf("\n=== CELL (%d, %d, z%d) ===\n", x, y, z);
    printf("Type: %s (raw=%d)\n", CellTypeName(cell), (int)cell);
    
    // Wall material
    uint8_t wallMat = insp_wallMaterials[idx];
    if (wallMat != MAT_NONE) {
        const char* naturalTag = (insp_wallNatural && insp_wallNatural[idx]) ? " (natural)" : "";
        printf("Wall material: %s%s (raw=%d)\n",
               wallMat < MAT_COUNT ? MaterialName(wallMat) : "UNKNOWN",
               naturalTag, (int)wallMat);
        if (insp_wallFinish) {
            uint8_t finish = insp_wallFinish[idx];
            printf("Wall finish: %s (raw=%d)\n",
                   finish < FINISH_COUNT ? finishNames[finish] : "UNKNOWN",
                   (int)finish);
        }
    }
    
    // Floor material
    uint8_t floorMat = insp_floorMaterials[idx];
    if (floorMat != MAT_NONE) {
        const char* naturalTag = (insp_floorNatural && insp_floorNatural[idx]) ? " (natural)" : "";
        printf("Floor material: %s%s (raw=%d)\n",
               floorMat < MAT_COUNT ? MaterialName(floorMat) : "UNKNOWN",
               naturalTag, (int)floorMat);
        if (insp_floorFinish) {
            uint8_t finish = insp_floorFinish[idx];
            printf("Floor finish: %s (raw=%d)\n",
                   finish < FINISH_COUNT ? finishNames[finish] : "UNKNOWN",
                   (int)finish);
        }
    }
    
    // Walkability (requires globals to be set up)
    // IsCellWalkableAt reads the global water layer, which --inspect doesn't load: apply its
    // water rules from the save's water here (deep water blocks, deep ice below holds you)
    bool walkable = IsCellWalkableAt(z, y, x);
    bool deepWater = water.level >= WATER_BLOCKS_MOVEMENT;
    bool iceBelow = false;
    if (!walkable && !deepWater && z > 0 && !CellBlocksMovement(cell) && !CellIsSolid(cell) &&
        !(insp_cellFlags[idx] & CELL_FLAG_WORKSHOP_BLOCK)) {
        WaterCell below = insp_waterCells[(z-1) * insp_gridH * insp_gridW + y * insp_gridW + x];
        iceBelow = below.isFrozen && below.level >= WATER_BLOCKS_MOVEMENT;
        if (iceBelow) walkable = true;
    }
    if (deepWater) walkable = false;
    printf("Walkable: %s", walkable ? "YES" : "NO");
    if (walkable) {
        if (iceBelow) printf(" (ice below)");
        else if (CellIsLadder(cell)) printf(" (ladder)");
        else if (CellIsRamp(cell)) printf(" (ramp)");
        else if (insp_cellFlags[idx] & CELL_FLAG_HAS_FLOOR) printf(" (constructed floor)");
        else if (z == 0) printf(" (bedrock below)");
        else {
            int idxBelow = (z-1) * insp_gridH * insp_gridW + y * insp_gridW + x;
            CellType cellBelow = insp_gridCells[idxBelow];
            printf(" (solid below: %s)", CellTypeName(cellBelow));
        }
    } else {
        if (deepWater && !CellBlocksMovement(cell)) printf(" (deep water %d/7)", water.level);
        else if (CellBlocksMovement(cell)) printf(" (blocks movement)");
        else if (insp_cellFlags[idx] & CELL_FLAG_WORKSHOP_BLOCK) printf(" (workshop blocks)");
        else if (z > 0) {
            int idxBelow = (z-1) * insp_gridH * insp_gridW + y * insp_gridW + x;
            CellType cellBelow = insp_gridCells[idxBelow];
            if (!CellIsSolid(cellBelow)) printf(" (no solid below: %s)", CellTypeName(cellBelow));
        }
    }
    // Show floor flag status
    if (insp_cellFlags[idx] & CELL_FLAG_HAS_FLOOR) {
        printf("  Floor flag: YES\n");
    }
    printf("\n");
    
    // Water
    printf("Water level: %d/7", water.level);
    if (water.stable) printf(" [STABLE]");
    if (water.isFrozen) printf(" [FROZEN]");
    printf("\n");
    if (water.isSource) printf("  IS SOURCE\n");
    if (water.isDrain) printf("  IS DRAIN\n");
    if (water.hasPressure) printf("  Has pressure from z%d\n", water.pressureSourceZ);
    
    // Fire
    if (fire.level > 0) {
        printf("Fire level: %d/7\n", fire.level);
        if (fire.isSource) printf("  IS SOURCE\n");
    }
    
    // Smoke
    if (smoke.level > 0 || smoke.stable) {
        printf("Smoke level: %d/7", smoke.level);
        if (smoke.stable) printf(" [STABLE]");
        if (smoke.hasPressure) printf(" [PRESSURE from z%d]", smoke.pressureSourceZ);
        printf("\n");
    }
    
    // Steam
    if (steam.level > 0) {
        printf("Steam level: %d/7\n", steam.level);
    }
    
    // Temperature (decode index to Celsius)
    printf(insp_saveVersion >= V96_TEMP_OFFSETS ? "Temperature: %+d C from ambient" : "Temperature: %d C", temp.offset);
    if (temp.isHeatSource) printf(" [HEAT SOURCE]");
    if (temp.isColdSource) printf(" [COLD SOURCE]");
    printf("\n");
    
    if (desig.type != DESIGNATION_NONE) {
        const char* desigName = DesignationTypeName(desig.type);
        printf("Designation: %s (type=%d), assigned to mover %d, progress %.0f%%\n",
               desigName, desig.type, desig.assignedMover, desig.progress * 100);
    }
    
    // Find items at this cell
    printf("\nItems at this cell:\n");
    int found = 0;
    for (int i = 0; i < insp_itemHWM; i++) {
        if (!insp_items[i].active) continue;
        int ix = (int)(insp_items[i].x / CELL_SIZE);
        int iy = (int)(insp_items[i].y / CELL_SIZE);
        int iz = (int)insp_items[i].z;
        if (ix == x && iy == y && iz == z) {
            {
                char nameBuf[64];
                const char* typeName = InspectItemName(&insp_items[i], nameBuf, sizeof(nameBuf));
                printf("  Item %d: %s (%s)\n", i, 
                       typeName, itemStateNames[insp_items[i].state]);
            }
            found++;
        }
    }
    if (!found) printf("  (none)\n");
    
    // Find movers at this cell
    printf("\nMovers at this cell:\n");
    found = 0;
    for (int i = 0; i < insp_moverCount; i++) {
        if (!insp_movers[i].active) continue;
        int mx = (int)(insp_movers[i].x / CELL_SIZE);
        int my = (int)(insp_movers[i].y / CELL_SIZE);
        int mz = (int)insp_movers[i].z;
        if (mx == x && my == y && mz == z) {
            printf("  Mover %d (job %d)\n", i, insp_movers[i].currentJobId);
            found++;
        }
    }
    if (!found) printf("  (none)\n");
}

// Copy inspector grid data to game globals so pathfinding works
static void setup_pathfinding_globals(void) {
    gridWidth = insp_gridW;
    gridHeight = insp_gridH;
    gridDepth = insp_gridD;
    chunkWidth = insp_chunkW;
    chunkHeight = insp_chunkH;
    chunksX = gridWidth / chunkWidth;
    chunksY = gridHeight / chunkHeight;
    AllocGridLayers();   // layers sized to the save's map
    
    for (int z = 0; z < insp_gridD; z++) {
        for (int y = 0; y < insp_gridH; y++) {
            for (int x = 0; x < insp_gridW; x++) {
                int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
                GRID(x, y, z) = insp_gridCells[idx];
                CELL_FLAGS(x, y, z) = insp_cellFlags[idx];
                // Path costs read these too (paved ground, mud): natural, finish, material
                WALL_NATURAL(x, y, z) = insp_wallNatural[idx];
                WALL_FINISH(x, y, z) = insp_wallFinish[idx];
                SetWallMaterial(x, y, z, insp_wallMaterials[idx]);
            }
        }
    }
}

static void print_path(int x1, int y1, int z1, int x2, int y2, int z2, int algo) {
    const char* algoNames[] = {"A*", "HPA*"};
    printf("\n=== PATH TEST (%s) ===\n", algo < 2 ? algoNames[algo] : "?");
    printf("From: (%d, %d, z%d)\n", x1, y1, z1);
    printf("To:   (%d, %d, z%d)\n", x2, y2, z2);
    
    // Check bounds
    if (x1 < 0 || x1 >= insp_gridW || y1 < 0 || y1 >= insp_gridH || z1 < 0 || z1 >= insp_gridD) {
        printf("Error: Start position out of bounds\n");
        return;
    }
    if (x2 < 0 || x2 >= insp_gridW || y2 < 0 || y2 >= insp_gridH || z2 < 0 || z2 >= insp_gridD) {
        printf("Error: Goal position out of bounds\n");
        return;
    }
    
    // Check walkability
    bool startWalkable = IsCellWalkableAt(z1, y1, x1);
    bool goalWalkable = IsCellWalkableAt(z2, y2, x2);
    printf("Start walkable: %s\n", startWalkable ? "YES" : "NO");
    printf("Goal walkable:  %s\n", goalWalkable ? "YES" : "NO");
    
    if (!startWalkable || !goalWalkable) {
        printf("Path: NOT POSSIBLE (endpoints not walkable)\n");
        return;
    }
    
    // Build HPA* graph if needed
    if (algo == PATH_ALGO_HPA) {
        BuildEntrances();
        BuildGraph();
    }
    
    // Run pathfinding
    Point start = { x1, y1, z1 };
    Point goal = { x2, y2, z2 };
    Point outPath[MAX_PATH];
    
    int len = FindPath(algo, start, goal, outPath, MAX_PATH);
    
    if (len > 0) {
        // Check if path crosses z-levels
        int minZ = outPath[0].z, maxZ = outPath[0].z;
        for (int i = 1; i < len; i++) {
            if (outPath[i].z < minZ) minZ = outPath[i].z;
            if (outPath[i].z > maxZ) maxZ = outPath[i].z;
        }
        if (minZ == maxZ) {
            printf("Path: FOUND (%d steps, all at z%d)\n", len, minZ);
        } else {
            printf("Path: FOUND (%d steps, z%d to z%d)\n", len, minZ, maxZ);
        }
        // Print waypoints with cell type and move cost
        int totalCost = 0;
        for (int i = 0; i < len; i++) {
            int px = outPath[i].x, py = outPath[i].y, pz = outPath[i].z;
            int mc = GetCellMoveCost(px, py, pz);
            totalCost += mc;
            const char* ct = "?";
            if (px >= 0 && px < gridWidth && py >= 0 && py < gridHeight && pz >= 0 && pz < gridDepth) {
                CellType t = GRID(px, py, pz);
                if (t == CELL_AIR) ct = "AIR";
                else if (t == CELL_WALL) ct = "WALL";
                else if (t == CELL_BUSH) ct = "BUSH";
                else if (t == CELL_TRACK) ct = "TRACK";
                else ct = "OTHER";
            }
            printf("  [%d] (%d,%d,z%d) %s cost=%d\n", i, px, py, pz, ct, mc);
        }
        printf("Total move cost: %d\n", totalCost);
        printf("Search: %.1f ms (abstract %.1f + refine %.1f), %d nodes explored\n",
               lastPathTime, hpaAbstractTime, hpaRefinementTime, nodesExplored);
    } else {
        printf("Path: NOT FOUND\n");
    }
}

static void print_map(int cx, int cy, int cz, int radius) {
    printf("\n=== MAP at z%d (center %d,%d, radius %d) ===\n", cz, cx, cy, radius);
    
    if (cz < 0 || cz >= insp_gridD) {
        printf("Error: z-level out of bounds\n");
        return;
    }
    
    int minX = cx - radius;
    int maxX = cx + radius;
    int minY = cy - radius;
    int maxY = cy + radius;
    
    // Clamp to grid bounds
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= insp_gridW) maxX = insp_gridW - 1;
    if (maxY >= insp_gridH) maxY = insp_gridH - 1;
    
    // Print column headers
    printf("     ");
    for (int x = minX; x <= maxX; x++) {
        printf("%d", x % 10);
    }
    printf("\n");
    
    // Print map
    for (int y = minY; y <= maxY; y++) {
        printf("%3d  ", y);
        for (int x = minX; x <= maxX; x++) {
            int idx = cz * insp_gridH * insp_gridW + y * insp_gridW + x;
            CellType cell = insp_gridCells[idx];
            WaterCell water = insp_waterCells[idx];
            Designation desig = insp_designations[idx];
            
            char c = '?';
            if (water.level > 0) c = '~';
            else if (desig.type == DESIGNATION_MINE) c = 'X';
            else {
                // Check for floor flag first (floors are AIR cells with HAS_FLOOR flag)
                if (insp_cellFlags && (insp_cellFlags[idx] & CELL_FLAG_HAS_FLOOR)) {
                    c = '.';
                } else switch (cell) {
                    case CELL_WALL:
                        c = '#'; break;
                    case CELL_AIR:
                        c = ' '; break;

                    case CELL_LADDER_UP:
                    case CELL_LADDER_DOWN:
                    case CELL_LADDER_BOTH:
                        c = 'H'; break;
                    case CELL_RAMP_N:
                        c = '^'; break;
                    case CELL_RAMP_E:
                        c = '>'; break;
                    case CELL_RAMP_S:
                        c = 'v'; break;
                    case CELL_RAMP_W:
                        c = '<'; break;
                    default:
                        c = '?'; break;
                }
            }
            
            // Mark center
            if (x == cx && y == cy) {
                printf("@");
            } else {
                printf("%c", c);
            }
        }
        printf("\n");
    }
    
    printf("\nLegend: # wall, . floor, , grass, : dirt, ~ water, X mine, H ladder, ^>v< ramp, @ center\n");
}

static void print_designations(void) {
    printf("\n=== DESIGNATIONS ===\n");
    int found = 0;
    
    for (int z = 0; z < insp_gridD; z++) {
        for (int y = 0; y < insp_gridH; y++) {
            for (int x = 0; x < insp_gridW; x++) {
                int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
                Designation* d = &insp_designations[idx];
                if (d->type == DESIGNATION_NONE) continue;
                
                CellType cell = insp_gridCells[idx];
                const char* cellName = CellTypeName(cell);
                const char* desigName = DesignationTypeName(d->type);
                
                printf("(%d,%d,z%d) %s %s", x, y, z, desigName, cellName);
                if (d->assignedMover >= 0) {
                    printf(" [mover %d, %.0f%%]", d->assignedMover, d->progress * 100);
                } else if (d->unreachableCooldown > 0) {
                    printf(" [UNREACHABLE %.1fs]", d->unreachableCooldown);
                } else {
                    printf(" [waiting]");
                }
                printf("\n");
                found++;
            }
        }
    }
    
    if (!found) printf("No designations found.\n");
    else printf("\nTotal: %d designations\n", found);
}

static void print_entrances(int filterZ) {
    setup_pathfinding_globals();
    BuildEntrances();
    BuildGraph();
    
    printf("\n=== HPA* ENTRANCES ===\n");
    printf("Chunk size: %dx%d, Chunks: %dx%d, Depth: %d\n",
           chunkWidth, chunkHeight, chunksX, chunksY, gridDepth);
    printf("Total entrances: %d, Ramp links: %d, Ladder links: %d\n\n", 
           entranceCount, rampLinkCount, ladderLinkCount);
    
    if (filterZ >= 0) {
        printf("Entrances at z=%d:\n", filterZ);
        int count = 0;
        for (int i = 0; i < entranceCount; i++) {
            if (entrances[i].z == filterZ) {
                printf("  [%d] (%d,%d,z%d) chunks %d<->%d\n",
                       i, entrances[i].x, entrances[i].y, entrances[i].z,
                       entrances[i].chunk1, entrances[i].chunk2);
                count++;
            }
        }
        printf("Total at z=%d: %d entrances\n", filterZ, count);
    } else {
        // Show summary by z-level
        for (int z = 0; z < gridDepth; z++) {
            int count = 0;
            for (int i = 0; i < entranceCount; i++) {
                if (entrances[i].z == z) count++;
            }
            if (count > 0) {
                printf("z=%d: %d entrances\n", z, count);
            }
        }
    }
    
    if (rampLinkCount > 0) {
        printf("\nRamp links:\n");
        for (int i = 0; i < rampLinkCount; i++) {
            printf("  Ramp at (%d,%d,z%d) -> exit (%d,%d,z%d)\n",
                   rampLinks[i].rampX, rampLinks[i].rampY, rampLinks[i].rampZ,
                   rampLinks[i].exitX, rampLinks[i].exitY, rampLinks[i].rampZ + 1);
        }
    }
}

static void print_stuck_movers(void) {
    printf("\n=== STUCK MOVERS (timeWithoutProgress > 2s) ===\n");
    int found = 0;
    for (int i = 0; i < insp_moverCount; i++) {
        if (!insp_movers[i].active) continue;
        if (insp_movers[i].timeWithoutProgress > 2.0f) {
            printf("\nMover %d: stuck for %.2f sec at (%.1f, %.1f, z%.0f)\n",
                   i, insp_movers[i].timeWithoutProgress, 
                   insp_movers[i].x, insp_movers[i].y, insp_movers[i].z);
            printf("  Goal: (%d,%d,z%d), path length=%d, needs repath=%s\n",
                   insp_movers[i].goal.x, insp_movers[i].goal.y, insp_movers[i].goal.z,
                   insp_movers[i].pathLength, insp_movers[i].needsRepath ? "yes" : "no");
            if (insp_movers[i].currentJobId >= 0) {
                Job* j = &insp_jobs[insp_movers[i].currentJobId];
                printf("  Job: %s step=%d\n", JobTypeName(j->type), j->step);
            }
            found++;
        }
    }
    if (!found) printf("No stuck movers found.\n");
}

static void print_transport(void) {
    static const char* tsNames[] = {"NONE", "WALKING_TO_STATION", "WAITING", "RIDING"};

    printf("\n=== TRANSPORT STATE ===\n");

    // Movers with non-NONE transport
    printf("\n-- Movers with active transport --\n");
    int moverFound = 0;
    for (int i = 0; i < insp_moverCount; i++) {
        Mover* m = &insp_movers[i];
        if (!m->active || m->transportState == TRANSPORT_NONE) continue;
        int ts = m->transportState;
        printf("Mover %d (%s): %s, station=%d, exitStation=%d, trainIdx=%d\n",
               i, m->name[0] ? m->name : "?",
               (ts >= 0 && ts < 4) ? tsNames[ts] : "?",
               m->transportStation, m->transportExitStation, m->transportTrainIdx);
        printf("  Goal: (%d,%d,z%d), FinalGoal: (%d,%d,z%d)\n",
               m->goal.x, m->goal.y, m->goal.z,
               m->transportFinalGoal.x, m->transportFinalGoal.y, m->transportFinalGoal.z);
        if (m->currentJobId >= 0 && m->currentJobId < insp_jobHWM) {
            Job* j = &insp_jobs[m->currentJobId];
            printf("  Job: %d (%s step=%d)\n", m->currentJobId, JobTypeName(j->type), j->step);
        } else {
            printf("  Job: NONE (jobless)\n");
        }
        moverFound++;
    }
    if (!moverFound) printf("  (none)\n");

    // Stations
    printf("\n-- Stations (%d) --\n", insp_stationCount);
    for (int i = 0; i < insp_stationCount; i++) {
        TrainStation* s = &insp_stations[i];
        if (!s->active) continue;
        printf("Station %d: track=(%d,%d,z%d), plat=(%d,%d), waiting=%d",
               i, s->trackX, s->trackY, s->z, s->platX, s->platY, s->waitingCount);
        if (s->platformCellCount > 0) {
            printf(", platformCells=%d", s->platformCellCount);
        }
        printf("\n");
        for (int w = 0; w < s->waitingCount; w++) {
            int mi = s->waitingMovers[w];
            printf("  Waiting: mover %d (%s) since %.1fs\n",
                   mi, (mi >= 0 && mi < insp_moverCount && insp_movers[mi].name[0]) ? insp_movers[mi].name : "?",
                   s->waitingSince[w]);
        }
    }

    // Trains
    printf("\n-- Trains (%d) --\n", insp_trainCount);
    for (int i = 0; i < insp_trainCount; i++) {
        Train* t = &insp_trains[i];
        if (!t->active) continue;
        printf("Train %d: cell=(%d,%d,z%d), pos=(%.1f,%.1f), speed=%.1f, state=%s",
               i, t->cellX, t->cellY, t->z, t->x, t->y, t->speed,
               t->cartState == CART_DOORS_OPEN ? "DOORS_OPEN" : "MOVING");
        if (t->atStation >= 0) printf(", atStation=%d", t->atStation);
        printf(", riders=%d, cargo=%d", t->ridingCount, t->cargoCount);
        if (t->ridingCount > 0) {
            printf(" [");
            for (int r = 0; r < t->ridingCount; r++) {
                int mi = t->ridingMovers[r];
                printf("%s%d", r > 0 ? "," : "", mi);
            }
            printf("]");
        }
        printf("\n");
    }
}

static void print_reserved_items(void) {
    printf("\n=== RESERVED ITEMS ===\n");
    int found = 0;
    for (int i = 0; i < insp_itemHWM; i++) {
        if (!insp_items[i].active) continue;
        if (insp_items[i].reservedBy >= 0) {
        {
            char nameBuf[64];
            const char* typeName = InspectItemName(&insp_items[i], nameBuf, sizeof(nameBuf));
            printf("Item %d (%s at %.0f,%.0f): reserved by mover %d\n",
                   i, typeName,
                   insp_items[i].x, insp_items[i].y, insp_items[i].reservedBy);
        }
            found++;
        }
    }
    if (!found) printf("No reserved items.\n");
}

static void print_active_jobs(void) {
    printf("\n=== ACTIVE JOBS ===\n");
    for (int i = 0; i < insp_activeJobCnt; i++) {
        int jid = insp_activeJobList[i];
        Job* j = &insp_jobs[jid];
        printf("Job %d: %s mover=%d step=%d", 
               jid, JobTypeName(j->type), j->assignedMover, j->step);
        if (j->targetItem >= 0) printf(" item=%d", j->targetItem);
        if (j->carryingItem >= 0) printf(" carrying=%d", j->carryingItem);
        printf("\n");
    }
    if (insp_activeJobCnt == 0) printf("No active jobs.\n");
}

static void print_orphaned(void) {
    printf("\n=== ORPHANED STATE CHECK ===\n");
    int found = 0;

    // 1. Designations with assignedMover that has no matching job
    for (int z = 0; z < insp_gridD; z++) {
        for (int y = 0; y < insp_gridH; y++) {
            for (int x = 0; x < insp_gridW; x++) {
                int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
                Designation* d = &insp_designations[idx];
                if (d->type == DESIGNATION_NONE) continue;
                if (d->assignedMover < 0) continue;
                bool valid = false;
                if (d->assignedMover < insp_moverCount && insp_movers[d->assignedMover].active) {
                    int jobId = insp_movers[d->assignedMover].currentJobId;
                    if (jobId >= 0 && jobId < insp_jobHWM && insp_jobs[jobId].active &&
                        insp_jobs[jobId].targetMineX == x && insp_jobs[jobId].targetMineY == y &&
                        insp_jobs[jobId].targetMineZ == z) {
                        valid = true;
                    }
                }
                if (!valid) {
                    const char* dname = DesignationTypeName(d->type);
                    int mi = d->assignedMover;
                    printf("STALE DESIGNATION: %s at (%d,%d,z%d) assignedMover=%d (mover has jobId=%d)\n",
                           dname, x, y, z, mi,
                           (mi < insp_moverCount && insp_movers[mi].active)
                               ? insp_movers[mi].currentJobId : -1);
                    if (mi >= 0 && mi < insp_moverCount && insp_movers[mi].active) {
                        Mover* m = &insp_movers[mi];
                        printf("  mover %d lastJob: type=%s result=%s target=(%d,%d,z%d) endTick=%lu\n",
                               mi, JobTypeName(m->lastJobType),
                               m->lastJobResult == 0 ? "DONE" : "FAIL",
                               m->lastJobTargetX, m->lastJobTargetY, m->lastJobTargetZ,
                               m->lastJobEndTick);
                    }
                    found++;
                }
            }
        }
    }

    // 2. Movers with currentJobId pointing to inactive job
    for (int i = 0; i < insp_moverCount; i++) {
        if (!insp_movers[i].active) continue;
        int jobId = insp_movers[i].currentJobId;
        if (jobId < 0) continue;
        if (jobId >= insp_jobHWM || !insp_jobs[jobId].active) {
            printf("STALE MOVER JOB: mover %d has currentJobId=%d (job inactive)\n", i, jobId);
            printf("  mover %d lastJob: type=%s result=%s target=(%d,%d,z%d) endTick=%lu\n",
                   i, JobTypeName(insp_movers[i].lastJobType),
                   insp_movers[i].lastJobResult == 0 ? "DONE" : "FAIL",
                   insp_movers[i].lastJobTargetX, insp_movers[i].lastJobTargetY, insp_movers[i].lastJobTargetZ,
                   insp_movers[i].lastJobEndTick);
            found++;
        }
    }

    // 3. Items with reservedBy pointing to mover with no matching job
    for (int i = 0; i < insp_itemHWM; i++) {
        if (!insp_items[i].active) continue;
        int moverIdx = insp_items[i].reservedBy;
        if (moverIdx < 0) continue;
        if (moverIdx >= insp_moverCount || !insp_movers[moverIdx].active ||
            insp_movers[moverIdx].currentJobId < 0) {
            printf("STALE ITEM RESERVATION: item %d reserved by mover %d (mover has jobId=%d)\n",
                   i, moverIdx,
                   (moverIdx < insp_moverCount && insp_movers[moverIdx].active)
                       ? insp_movers[moverIdx].currentJobId : -1);
            found++;
        }
    }

    if (found == 0) printf("No orphaned state found.\n");
    else printf("\nTotal: %d orphaned references\n", found);
}

static void print_items(const char* filterType) {
    printf("\n=== ITEMS ===\n");
    int found = 0;
    for (int i = 0; i < insp_itemHWM; i++) {
        if (!insp_items[i].active) continue;
        Item* item = &insp_items[i];
        char nameBuf[64];
        const char* typeName = InspectItemName(item, nameBuf, sizeof(nameBuf));
        
        // Filter by type if specified
        if (filterType && strcmp(filterType, typeName) != 0) continue;
        
        int cellX = (int)(item->x / CELL_SIZE);
        int cellY = (int)(item->y / CELL_SIZE);
        int cellZ = (int)item->z;
        
        printf("Item %d: %s at (%d,%d,z%d) %s", 
               i, typeName, cellX, cellY, cellZ,
               item->state < 3 ? itemStateNames[item->state] : "?");
        if (item->stackCount > 1) printf(" [x%d]", item->stackCount);
        if (item->reservedBy >= 0) printf(" [reserved by mover %d]", item->reservedBy);
        if (item->unreachableCooldown > 0) printf(" [UNREACHABLE %.1fs]", item->unreachableCooldown);
        printf("\n");
        found++;
    }
    if (!found) {
        if (filterType) printf("No %s items found.\n", filterType);
        else printf("No items found.\n");
    } else {
        printf("\nTotal: %d items\n", found);
    }
}

// --fires: what is burning, grouped by what feeds the fire there (as GetFuelAt sees it)
static void print_fires(void) {
    enum { MAXK = 64 };
    char keys[MAXK][64]; int cnt[MAXK], lvl[MAXK], fuel[MAXK], zlo[MAXK], zhi[MAXK], nk = 0;
    int total = 0, sources = 0, bx0 = insp_gridW, by0 = insp_gridH, bx1 = -1, by1 = -1;
    for (int z = 0; z < insp_gridD; z++)
    for (int y = 0; y < insp_gridH; y++)
    for (int x = 0; x < insp_gridW; x++) {
        int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
        FireCell fc = insp_fireCells[idx];
        if (fc.level == 0) continue;
        total++; if (fc.isSource) sources++;
        if (x < bx0) bx0 = x; if (x > bx1) bx1 = x; if (y < by0) by0 = y; if (y > by1) by1 = y;
        char key[64];
        uint8_t wm = insp_wallMaterials[idx], fm = insp_floorMaterials[idx];
        const char* type = CellTypeName(insp_gridCells[idx]);
        if (insp_vegetation[idx] >= VEG_GRASS_SHORT) snprintf(key, sizeof key, "grass (on %s)", type);
        else if (wm != MAT_NONE && wm < MAT_COUNT && !insp_wallNatural[idx]) snprintf(key, sizeof key, "%s wall (%s)", MaterialName(wm), type);
        else if ((insp_cellFlags[idx] & CELL_FLAG_HAS_FLOOR) && fm != MAT_NONE && fm < MAT_COUNT && !insp_floorNatural[idx])
            snprintf(key, sizeof key, "%s floor", MaterialName(fm));
        else snprintf(key, sizeof key, "%s%s", type, fc.fuel == 0 ? " (no fuel left)" : "");
        int k = 0;
        while (k < nk && strcmp(keys[k], key) != 0) k++;
        if (k == nk) {
            if (nk == MAXK) continue;
            snprintf(keys[nk], sizeof keys[nk], "%s", key); cnt[nk] = lvl[nk] = fuel[nk] = 0; zlo[nk] = z; zhi[nk] = z; nk++;
        }
        cnt[k]++; lvl[k] += fc.level; fuel[k] += fc.fuel;
        if (z < zlo[k]) zlo[k] = z; if (z > zhi[k]) zhi[k] = z;
    }
    printf("\n=== FIRES ===\n");
    if (total == 0) { printf("Nothing is burning.\n"); return; }
    printf("%d burning cells (%d sources) in x %d-%d, y %d-%d\n", total, sources, bx0, bx1, by0, by1);
    printf("  %-32s %6s %9s %9s %s\n", "burning", "cells", "avg level", "avg fuel", "z");
    for (int k = 0; k < nk; k++)
        printf("  %-32s %6d %9.1f %9.1f %d-%d\n", keys[k], cnt[k], (float)lvl[k] / cnt[k], (float)fuel[k] / cnt[k], zlo[k], zhi[k]);
}

static void print_temp(int filterZ) {
    printf("\n=== TEMPERATURE ===\n");
    if (insp_saveVersion >= V96_TEMP_OFFSETS)
        printf("(v96+ saves: values are offsets from each level's ambient, 0 = at ambient)\n");
    printf("Grid: %dx%dx%d\n", insp_gridW, insp_gridH, insp_gridD);
    
    // Chunk size for grouping (matching SIM_CHUNK_SIZE)
    const int CHUNK = 16;
    int chunksX = (insp_gridW + CHUNK - 1) / CHUNK;
    int chunksY = (insp_gridH + CHUNK - 1) / CHUNK;
    
    int startZ = (filterZ >= 0) ? filterZ : 0;
    int endZ = (filterZ >= 0) ? filterZ + 1 : insp_gridD;
    
    for (int z = startZ; z < endZ; z++) {
        printf("\nZ-level %d:\n", z);
        
        // Overall stats for this z-level
        int zAt0 = 0, zAt20 = 0, zOther = 0, zMin = 9999, zMax = -9999;
        
        // Show chunk grid with avg temps
        printf("Chunk temperatures (avg):\n");
        printf("     ");
        for (int cx = 0; cx < chunksX; cx++) printf(" %3d ", cx);
        printf("\n");
        
        for (int cy = 0; cy < chunksY; cy++) {
            printf(" %2d: ", cy);
            for (int cx = 0; cx < chunksX; cx++) {
                int sum = 0, count = 0;
                int cMin = 9999, cMax = -9999;
                
                int startX = cx * CHUNK;
                int startY = cy * CHUNK;
                int endX = startX + CHUNK; if (endX > insp_gridW) endX = insp_gridW;
                int endY = startY + CHUNK; if (endY > insp_gridH) endY = insp_gridH;
                
                for (int y = startY; y < endY; y++) {
                    for (int x = startX; x < endX; x++) {
                        int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
                        int temp = insp_tempCells[idx].offset;
                        sum += temp;
                        count++;
                        if (temp < cMin) cMin = temp;
                        if (temp > cMax) cMax = temp;
                        
                        // Z-level stats
                        if (temp == 0) zAt0++;
                        else if (temp == 20) zAt20++;
                        else zOther++;
                        if (temp < zMin) zMin = temp;
                        if (temp > zMax) zMax = temp;
                    }
                }
                
                int avg = count > 0 ? sum / count : 0;
                // Color-code: if all same temp, show it, otherwise show range
                if (cMin == cMax) {
                    printf(" %3d ", avg);
                } else {
                    printf("%2d-%2d", cMin, cMax);
                }
            }
            printf("\n");
        }
        
        int totalZ = insp_gridW * insp_gridH;
        printf("\nZ=%d stats: min=%d, max=%d\n", z, zMin, zMax);
        printf("  At 0C: %d (%.1f%%), At 20C: %d (%.1f%%), Other: %d (%.1f%%)\n",
               zAt0, 100.0f * zAt0 / totalZ,
               zAt20, 100.0f * zAt20 / totalZ,
               zOther, 100.0f * zOther / totalZ);
    }
}

static void cleanup(void) {
    free(insp_gridCells);
    free(insp_waterCells);
    free(insp_fireCells);
    free(insp_vegetation);
    free(insp_smokeCells);
    free(insp_steamCells);
    free(insp_cellFlags);
    free(insp_wallMaterials);
    free(insp_floorMaterials);
    free(insp_wallNatural);
    free(insp_floorNatural);
    free(insp_wallFinish);
    free(insp_floorFinish);
    free(insp_tempCells);
    free(insp_designations);
    free(insp_items);
    free(insp_stockpiles);
    free(insp_gatherZones);
    free(insp_blueprints);
    free(insp_workshops);
    free(insp_movers);
    free(insp_moverPaths);
    free(insp_animals);
    free(insp_trains);
    free(insp_stations);
    free(insp_jobs);
    free(insp_activeJobList);
}

// Extract basename from path (e.g., "saves/foo.bin.gz" -> "foo.bin")
static void get_basename_without_gz(const char* path, char* out, size_t outSize) {
    // Find last slash
    const char* base = strrchr(path, '/');
    base = base ? base + 1 : path;
    
    // Copy and remove .gz extension if present
    strncpy(out, base, outSize - 1);
    out[outSize - 1] = '\0';
    
    size_t len = strlen(out);
    if (len > 3 && strcmp(out + len - 3, ".gz") == 0) {
        out[len - 3] = '\0';
    }
}

// Main entry point - called from demo.c when --inspect is passed
// Returns 0 on success, 1 on error
int InspectSaveFile(int argc, char** argv) {
    // Parse arguments
    const char* filename = "saves/debug_save.bin";
    int opt_mover = -1, opt_item = -1, opt_job = -1, opt_stockpile = -1, opt_workshop = -1, opt_blueprint = -1;
    int opt_cell_x = -1, opt_cell_y = -1, opt_cell_z = -1;
    int opt_path_x1 = -1, opt_path_y1 = -1, opt_path_z1 = -1;
    int opt_path_x2 = -1, opt_path_y2 = -1, opt_path_z2 = -1;
    int opt_path_algo = PATH_ALGO_ASTAR;  // default to A* for backwards compat
    int opt_map_x = -1, opt_map_y = -1, opt_map_z = -1, opt_map_r = 10;
    bool opt_stuck = false, opt_reserved = false, opt_jobs_active = false, opt_designations = false;
    bool opt_entrances = false, opt_items = false, opt_temp = false, opt_fires = false, opt_orphaned = false, opt_audit = false, opt_transport = false;
    int opt_entrances_z = -1, opt_temp_z = -1;
    const char* opt_items_filter = NULL;
    
    for (int i = 2; i < argc; i++) {  // Start at 2, skip program name and --inspect
        if (strcmp(argv[i], "--mover") == 0 && i+1 < argc) opt_mover = atoi(argv[++i]);
        else if (strcmp(argv[i], "--item") == 0 && i+1 < argc) opt_item = atoi(argv[++i]);
        else if (strcmp(argv[i], "--job") == 0 && i+1 < argc) opt_job = atoi(argv[++i]);
        else if (strcmp(argv[i], "--stockpile") == 0 && i+1 < argc) opt_stockpile = atoi(argv[++i]);
        else if (strcmp(argv[i], "--workshop") == 0 && i+1 < argc) opt_workshop = atoi(argv[++i]);
        else if (strcmp(argv[i], "--blueprint") == 0 && i+1 < argc) opt_blueprint = atoi(argv[++i]);
        else if (strcmp(argv[i], "--cell") == 0 && i+1 < argc) {
            sscanf(argv[++i], "%d,%d,%d", &opt_cell_x, &opt_cell_y, &opt_cell_z);
        }
        else if (strcmp(argv[i], "--path") == 0 && i+2 < argc) {
            sscanf(argv[++i], "%d,%d,%d", &opt_path_x1, &opt_path_y1, &opt_path_z1);
            sscanf(argv[++i], "%d,%d,%d", &opt_path_x2, &opt_path_y2, &opt_path_z2);
        }
        else if (strcmp(argv[i], "--algo") == 0 && i+1 < argc) {
            i++;
            if (strcmp(argv[i], "astar") == 0 || strcmp(argv[i], "a*") == 0) opt_path_algo = PATH_ALGO_ASTAR;
            else if (strcmp(argv[i], "hpa") == 0 || strcmp(argv[i], "hpa*") == 0) opt_path_algo = PATH_ALGO_HPA;
            else printf("Warning: unknown algorithm '%s', using A*\n", argv[i]);
        }
        else if (strcmp(argv[i], "--map") == 0 && i+1 < argc) {
            sscanf(argv[++i], "%d,%d,%d", &opt_map_x, &opt_map_y, &opt_map_z);
            if (i+1 < argc && argv[i+1][0] != '-') opt_map_r = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--designations") == 0) opt_designations = true;
        else if (strcmp(argv[i], "--stuck") == 0) opt_stuck = true;
        else if (strcmp(argv[i], "--reserved") == 0) opt_reserved = true;
        else if (strcmp(argv[i], "--jobs-active") == 0) opt_jobs_active = true;
        else if (strcmp(argv[i], "--orphaned") == 0) opt_orphaned = true;
        else if (strcmp(argv[i], "--transport") == 0) opt_transport = true;
        else if (strcmp(argv[i], "--audit") == 0) opt_audit = true;
        else if (strcmp(argv[i], "--fires") == 0) opt_fires = true;
        else if (strcmp(argv[i], "--entrances") == 0) {
            opt_entrances = true;
            if (i+1 < argc && argv[i+1][0] != '-') opt_entrances_z = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--items") == 0) {
            opt_items = true;
            if (i+1 < argc && argv[i+1][0] != '-') opt_items_filter = argv[++i];
        }
        else if (strcmp(argv[i], "--temp") == 0) {
            opt_temp = true;
            if (i+1 < argc && argv[i+1][0] != '-') opt_temp_z = atoi(argv[++i]);
        }
        else if (argv[i][0] != '-') filename = argv[i];
    }
    
    // Handle .gz files by decompressing to /tmp
    char tempFile[512] = {0};
    const char* actualFile = filename;
    size_t len = strlen(filename);
    if (len > 3 && strcmp(filename + len - 3, ".gz") == 0) {
        char baseName[256];
        get_basename_without_gz(filename, baseName, sizeof(baseName));
        snprintf(tempFile, sizeof(tempFile), "/tmp/%s", baseName);
        
        char cmd[1024];
        snprintf(cmd, sizeof(cmd), "gunzip -c '%s' > '%s'", filename, tempFile);
        if (system(cmd) != 0) {
            printf("Error: Failed to decompress %s\n", filename);
            return 1;
        }
        actualFile = tempFile;
        printf("(decompressed to %s)\n", tempFile);
    }
    
    FILE* f = fopen(actualFile, "rb");
    if (!f) {
        printf("Error: Can't open %s\n", filename);
        return 1;
    }
    
    fseek(f, 0, SEEK_END);
    long fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    // Header
    uint32_t magic, version;
    fread(&magic, 4, 1, f);
    fread(&version, 4, 1, f);
    insp_saveVersion = version;
    if (magic != INSPECT_SAVE_MAGIC) {
        printf("Invalid save file (bad magic)\n");
        fclose(f);
        return 1;
    }
    if (version < 48 || version > CURRENT_SAVE_VERSION) {
        printf("ERROR: Save version mismatch (file: v%d, supported: v48-v%d)\n", version, CURRENT_SAVE_VERSION);
        fclose(f);
        return 1;
    }
    
    // World seed
    fread(&insp_worldSeed, sizeof(insp_worldSeed), 1, f);
    
    // Dimensions
    fread(&insp_gridW, 4, 1, f);
    fread(&insp_gridH, 4, 1, f);
    fread(&insp_gridD, 4, 1, f);
    fread(&insp_chunkW, 4, 1, f);
    fread(&insp_chunkH, 4, 1, f);
    
    // Game mode and needs toggles
    uint8_t insp_gameMode = 0;
    bool insp_hungerEnabled = false, insp_energyEnabled = false, insp_bodyTempEnabled = false;
    bool insp_toolRequirementsEnabled = false;
    bool insp_thirstEnabled = false;
    bool insp_bladderEnabled = false;
    fread(&insp_gameMode, sizeof(insp_gameMode), 1, f);
    fread(&insp_hungerEnabled, sizeof(bool), 1, f);
    fread(&insp_energyEnabled, sizeof(bool), 1, f);
    fread(&insp_bodyTempEnabled, sizeof(bool), 1, f);
    fread(&insp_toolRequirementsEnabled, sizeof(bool), 1, f);
    fread(&insp_thirstEnabled, sizeof(bool), 1, f);
    if (version >= 93) {
        fread(&insp_bladderEnabled, sizeof(bool), 1, f);
    }
    if (version >= 84) {
        int insp_selectedBiome = 0;
        fread(&insp_selectedBiome, sizeof(int), 1, f);
        if (insp_selectedBiome >= 0 && insp_selectedBiome < BIOME_COUNT)
            selectedBiome = insp_selectedBiome;
    }
    
    int totalCells = insp_gridW * insp_gridH * insp_gridD;
    
    // === GRIDS SECTION ===
    uint32_t marker;
    fread(&marker, 4, 1, f);
    if (marker != MARKER_GRIDS) {
        printf("Bad GRID marker: 0x%08X (expected 0x%08X)\n", marker, MARKER_GRIDS);
        fclose(f);
        return 1;
    }
    
    // Allocate and read grid data
    insp_gridCells = malloc(totalCells * sizeof(uint8_t));
    insp_waterCells = malloc(totalCells * sizeof(WaterCell));
    insp_fireCells = malloc(totalCells * sizeof(FireCell));
    insp_smokeCells = malloc(totalCells * sizeof(SmokeCell));
    insp_steamCells = malloc(totalCells * sizeof(SteamCell));
    insp_cellFlags = malloc(totalCells * sizeof(uint8_t));
    insp_wallMaterials = malloc(totalCells * sizeof(uint8_t));
    insp_floorMaterials = malloc(totalCells * sizeof(uint8_t));
    insp_wallNatural = malloc(totalCells * sizeof(uint8_t));
    insp_floorNatural = malloc(totalCells * sizeof(uint8_t));
    insp_wallFinish = malloc(totalCells * sizeof(uint8_t));
    insp_floorFinish = malloc(totalCells * sizeof(uint8_t));
    insp_vegetation = malloc(totalCells * sizeof(uint8_t));
    insp_tempCells = malloc(totalCells * sizeof(TempCell));
    insp_designations = malloc(totalCells * sizeof(Designation));
    
    bool rle = (version >= V95_RLE_GRID_LAYERS);   // v95+: each layer is run-length coded
    if (version >= V94_NARROW_GRID_LAYERS) InspReadLayer(f, insp_gridCells, sizeof(uint8_t), totalCells, rle);
    else FreadLegacyIntsAsU8(insp_gridCells, totalCells, f);
    InspReadLayer(f, insp_waterCells, sizeof(WaterCell), totalCells, rle);
    InspReadLayer(f, insp_fireCells, sizeof(FireCell), totalCells, rle);
    InspReadLayer(f, insp_smokeCells, sizeof(SmokeCell), totalCells, rle);
    InspReadLayer(f, insp_steamCells, sizeof(SteamCell), totalCells, rle);
    InspReadLayer(f, insp_cellFlags, sizeof(uint8_t), totalCells, rle);
    InspReadLayer(f, insp_wallMaterials, sizeof(uint8_t), totalCells, rle);
    InspReadLayer(f, insp_floorMaterials, sizeof(uint8_t), totalCells, rle);
    InspReadLayer(f, insp_wallNatural, sizeof(uint8_t), totalCells, rle);
    InspReadLayer(f, insp_floorNatural, sizeof(uint8_t), totalCells, rle);

    InspReadLayer(f, insp_wallFinish, sizeof(uint8_t), totalCells, rle);
    InspReadLayer(f, insp_floorFinish, sizeof(uint8_t), totalCells, rle);

    // Wall source item grid (skip - not inspected)
    InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);

    // Floor source item grid (skip - not inspected)
    InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);

    InspReadLayer(f, insp_vegetation, sizeof(uint8_t), totalCells, rle);

    // Snow grid (skip - not inspected)
    InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);

    InspReadLayer(f, insp_tempCells, sizeof(TempCell), totalCells, rle);
    InspReadLayer(f, insp_designations, sizeof(Designation), totalCells, rle);
    
    // Wear grid (skip - not inspected; uint16 since v94, int before)
    InspSkipLayer(f, (version >= V94_NARROW_GRID_LAYERS ? sizeof(uint16_t) : sizeof(int)), totalCells, rle);
    
    // Tree growth timer grid (skip - not inspected; float)
    InspSkipLayer(f, sizeof(float), totalCells, rle);
    
    // Tree target height grid (skip - not inspected; uint8 since v94, int before)
    InspSkipLayer(f, (version >= V94_NARROW_GRID_LAYERS ? sizeof(uint8_t) : sizeof(int)), totalCells, rle);
    
    // Tree harvest state grid (skip - not inspected)
    InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // treeHarvestState

    // Floor dirt grid (skip - not inspected)
    InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // floorDirtGrid

    // Explored grid (skip - not inspected)
    InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // exploredGrid

    // Farm grid (skip - not inspected)
    InspSkipLayer(f, sizeof(FarmCell), totalCells, rle);  // farmGrid (8 bytes per cell)
    fseek(f, sizeof(int), SEEK_CUR);  // farmActiveCells

    // Track connections grid (v89+, skip - not inspected)
    if (version >= 89) {
        InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // trackConnections
    }
    if (version >= V110_ONE_WAY) {
        InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // oneWay
    }
    if (version >= V122_PLACES) {
        InspSkipLayer(f, sizeof(uint16_t), totalCells, rle); // place layer (places.h)
    }
    if (version >= V124_SOIL_MOISTURE) {
        InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // soil moisture (moisture.h)
    }
    if (version >= V126_PIPES) {
        InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // pipes (pipes.h)
    }
    if (version >= V127_SOIL_MIX) {
        InspSkipLayer(f, sizeof(uint8_t), totalCells, rle);  // soil mixes (soil_mix.h)
    }

    // === ENTITIES SECTION ===
    fread(&marker, 4, 1, f);
    if (marker != MARKER_ENTITIES) {
        printf("Bad ENTI marker: 0x%08X (expected 0x%08X)\n", marker, MARKER_ENTITIES);
        fclose(f);
        return 1;
    }
    
    // Items
    fread(&insp_itemHWM, 4, 1, f);
    insp_items = malloc(insp_itemHWM > 0 ? insp_itemHWM * sizeof(Item) : sizeof(Item));
    if (insp_itemHWM > 0) {
        if (version >= 92) {
            if (version >= V108_CONTENTS_LISTS) fread(insp_items, sizeof(Item), insp_itemHWM, f);
        else for (int i = 0; i < insp_itemHWM; i++) fread(&insp_items[i], ITEM_V107_SIZE, 1, f);   // v92-v107: no contents lists
        } else {
            for (int i = 0; i < insp_itemHWM; i++) {
                ItemV91 old;
                fread(&old, sizeof(ItemV91), 1, f);
                insp_items[i].x = old.x; insp_items[i].y = old.y; insp_items[i].z = old.z;
                insp_items[i].type = old.type; insp_items[i].state = old.state;
                insp_items[i].material = old.material; insp_items[i].natural = old.natural;
                insp_items[i].active = old.active; insp_items[i].reservedBy = old.reservedBy;
                insp_items[i].unreachableCooldown = old.unreachableCooldown;
                insp_items[i].stackCount = old.stackCount; insp_items[i].containedIn = old.containedIn;
                insp_items[i].contentCount = old.contentCount; insp_items[i].contentTypeMask = old.contentTypeMask;
                insp_items[i].spoilageTimer = old.spoilageTimer; insp_items[i].condition = old.condition;
                insp_items[i].temperature = 0.0f;
            }
        }
    }
    
    // Stockpiles and shops (saveload.c StockpilesLoad: every save version)
    insp_stockpiles = calloc(MAX_STOCKPILES, sizeof(Stockpile));
    StockpilesLoad(f, version, insp_stockpiles, insp_forSale, insp_till);

    // Gather zones
    fread(&insp_gatherZoneCount, 4, 1, f);
    insp_gatherZones = malloc(MAX_GATHER_ZONES * sizeof(GatherZone));
    fread(insp_gatherZones, sizeof(GatherZone), MAX_GATHER_ZONES, f);
    
    // Blueprints
    insp_blueprints = malloc(MAX_BLUEPRINTS * sizeof(Blueprint));
    fread(insp_blueprints, sizeof(Blueprint), MAX_BLUEPRINTS, f);
    
    // Workshops
    insp_workshops = malloc(MAX_WORKSHOPS * sizeof(Workshop));
    fread(insp_workshops, sizeof(Workshop), MAX_WORKSHOPS, f);
    
    // Movers
    fread(&insp_moverCount, 4, 1, f);
    insp_movers = malloc(insp_moverCount > 0 ? insp_moverCount * sizeof(Mover) : sizeof(Mover));
    insp_moverPaths = malloc(insp_moverCount > 0 ? insp_moverCount * sizeof(Point) * MAX_MOVER_PATH : sizeof(Point) * MAX_MOVER_PATH);
    if (version >= V109_SET_ASIDE) {
        // v109+: Mover struct with setAside
        if (insp_moverCount > 0) fread(insp_movers, sizeof(Mover), insp_moverCount, f);
        for (int i = 0; i < insp_moverCount; i++) {
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
        }
    } else if (version >= V106_INVENTORY) {
        // v106-v108: Mover records without setAside (all movers, then all paths)
        for (int i = 0; i < insp_moverCount; i++) fread(&insp_movers[i], MOVER_V108_SIZE, 1, f);
        for (int i = 0; i < insp_moverCount; i++) {
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
        }
    } else if (version >= V104_TRASH) {
        // v104-v105: Mover records without hands/wornBack (all movers, then all paths)
        for (int i = 0; i < insp_moverCount; i++) {
            unsigned char rec[MOVER_V105_RECORD];
            fread(rec, MOVER_V105_RECORD, 1, f);
            memcpy(&insp_movers[i], rec, MOVER_V105_DATA);
        }
        for (int i = 0; i < insp_moverCount; i++) {
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
        }
    } else if (version >= 93) {
        // v93-v103: Mover with bladder, without heldTrash (all movers, then all paths)
        for (int i = 0; i < insp_moverCount; i++) fread(&insp_movers[i], MOVER_V103_SIZE, 1, f);
        for (int i = 0; i < insp_moverCount; i++) {
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
        }
    } else if (version >= 90) {
        // v90-v92: Mover without bladder
        for (int i = 0; i < insp_moverCount; i++) {
            fread(&insp_movers[i], MOVER_V103_SIZE - sizeof(float), 1, f);
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
            insp_movers[i].bladder = 1.0f;
        }
    } else if (version >= 86) {
        // v86-v89: Mover without mood fields
        for (int i = 0; i < insp_moverCount; i++) {
            MoverV89 old;
            fread(&old, sizeof(MoverV89), 1, f);
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
            Mover* m = &insp_movers[i];
            m->x = old.x; m->y = old.y; m->z = old.z;
            m->goal = old.goal;
            m->pathLength = old.pathLength;
            m->pathIndex = old.pathIndex;
            m->active = old.active;
            m->needsRepath = old.needsRepath;
            m->repathCooldown = old.repathCooldown;
            m->speed = old.speed;
            m->timeNearWaypoint = old.timeNearWaypoint;
            m->lastX = old.lastX; m->lastY = old.lastY; m->lastZ = old.lastZ;
            m->timeWithoutProgress = old.timeWithoutProgress;
            m->fallTimer = old.fallTimer;
            m->workAnimPhase = old.workAnimPhase;
            m->hunger = old.hunger;
            m->energy = old.energy;
            m->freetimeState = old.freetimeState;
            m->needTarget = old.needTarget;
            m->needProgress = old.needProgress;
            m->needSearchCooldown = old.needSearchCooldown;
            m->starvationTimer = old.starvationTimer;
            m->thirst = old.thirst;
            m->dehydrationTimer = old.dehydrationTimer;
            m->bodyTemp = old.bodyTemp;
            m->hypothermiaTimer = old.hypothermiaTimer;
            m->avoidX = old.avoidX; m->avoidY = old.avoidY;
            m->currentJobId = old.currentJobId;
            m->lastJobType = old.lastJobType;
            m->lastJobResult = old.lastJobResult;
            m->lastJobTargetX = old.lastJobTargetX;
            m->lastJobTargetY = old.lastJobTargetY;
            m->lastJobTargetZ = old.lastJobTargetZ;
            m->lastJobEndTick = old.lastJobEndTick;
            m->capabilities = old.capabilities;
            m->equippedTool = old.equippedTool;
            m->equippedClothing = old.equippedClothing;
            memcpy(m->name, old.name, sizeof(old.name));
            m->gender = old.gender;
            m->age = old.age;
            m->appearanceSeed = old.appearanceSeed;
            m->isDrafted = old.isDrafted;
            m->transportState = old.transportState;
            m->transportStation = old.transportStation;
            m->transportExitStation = old.transportExitStation;
            m->transportTrainIdx = old.transportTrainIdx;
            m->transportFinalGoal = old.transportFinalGoal;
        }
    } else if (version >= 83) {
        // v83-v85: Mover without transport fields
        for (int i = 0; i < insp_moverCount; i++) {
            MoverV85 old;
            fread(&old, sizeof(MoverV85), 1, f);
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
            Mover* m = &insp_movers[i];
            m->x = old.x; m->y = old.y; m->z = old.z;
            m->goal = old.goal;
            m->pathLength = old.pathLength;
            m->pathIndex = old.pathIndex;
            m->active = old.active;
            m->needsRepath = old.needsRepath;
            m->repathCooldown = old.repathCooldown;
            m->speed = old.speed;
            m->timeNearWaypoint = old.timeNearWaypoint;
            m->lastX = old.lastX; m->lastY = old.lastY; m->lastZ = old.lastZ;
            m->timeWithoutProgress = old.timeWithoutProgress;
            m->fallTimer = old.fallTimer;
            m->workAnimPhase = old.workAnimPhase;
            m->hunger = old.hunger;
            m->energy = old.energy;
            m->freetimeState = old.freetimeState;
            m->needTarget = old.needTarget;
            m->needProgress = old.needProgress;
            m->needSearchCooldown = old.needSearchCooldown;
            m->starvationTimer = old.starvationTimer;
            m->thirst = old.thirst;
            m->dehydrationTimer = old.dehydrationTimer;
            m->bodyTemp = old.bodyTemp;
            m->hypothermiaTimer = old.hypothermiaTimer;
            m->avoidX = old.avoidX; m->avoidY = old.avoidY;
            m->currentJobId = old.currentJobId;
            m->lastJobType = old.lastJobType;
            m->lastJobResult = old.lastJobResult;
            m->lastJobTargetX = old.lastJobTargetX;
            m->lastJobTargetY = old.lastJobTargetY;
            m->lastJobTargetZ = old.lastJobTargetZ;
            m->lastJobEndTick = old.lastJobEndTick;
            m->capabilities = old.capabilities;
            m->equippedTool = old.equippedTool;
            m->equippedClothing = old.equippedClothing;
            memcpy(m->name, old.name, sizeof(old.name));
            m->gender = old.gender;
            m->age = old.age;
            m->appearanceSeed = old.appearanceSeed;
            m->isDrafted = old.isDrafted;
            m->transportState = TRANSPORT_NONE;
            m->transportStation = -1;
            m->transportExitStation = -1;
            m->transportTrainIdx = -1;
            m->transportFinalGoal = (Point){0, 0, 0};
        }
    } else if (version >= 79) {
        // v79-v82: Mover without identity fields, paths separate
        for (int i = 0; i < insp_moverCount; i++) {
            MoverV82 old;
            fread(&old, sizeof(MoverV82), 1, f);
            fread(insp_moverPaths[i], sizeof(Point), MAX_MOVER_PATH, f);
            Mover* m = &insp_movers[i];
            m->x = old.x; m->y = old.y; m->z = old.z;
            m->goal = old.goal;
            m->pathLength = old.pathLength;
            m->pathIndex = old.pathIndex;
            m->active = old.active;
            m->needsRepath = old.needsRepath;
            m->repathCooldown = old.repathCooldown;
            m->speed = old.speed;
            m->timeNearWaypoint = old.timeNearWaypoint;
            m->lastX = old.lastX; m->lastY = old.lastY; m->lastZ = old.lastZ;
            m->timeWithoutProgress = old.timeWithoutProgress;
            m->fallTimer = old.fallTimer;
            m->workAnimPhase = old.workAnimPhase;
            m->hunger = old.hunger;
            m->energy = old.energy;
            m->freetimeState = old.freetimeState;
            m->needTarget = old.needTarget;
            m->needProgress = old.needProgress;
            m->needSearchCooldown = old.needSearchCooldown;
            m->starvationTimer = old.starvationTimer;
            m->thirst = old.thirst;
            m->dehydrationTimer = old.dehydrationTimer;
            m->bodyTemp = old.bodyTemp;
            m->hypothermiaTimer = old.hypothermiaTimer;
            m->avoidX = old.avoidX; m->avoidY = old.avoidY;
            m->currentJobId = old.currentJobId;
            m->lastJobType = old.lastJobType;
            m->lastJobResult = old.lastJobResult;
            m->lastJobTargetX = old.lastJobTargetX;
            m->lastJobTargetY = old.lastJobTargetY;
            m->lastJobTargetZ = old.lastJobTargetZ;
            m->lastJobEndTick = old.lastJobEndTick;
            m->capabilities = old.capabilities;
            m->equippedTool = old.equippedTool;
            m->equippedClothing = old.equippedClothing;
            // Generate identity for migrated movers
            uint32_t seed = (uint32_t)(worldSeed ^ (uint64_t)i ^ 0xDEADBEEF);
            m->appearanceSeed = seed;
            m->gender = (seed & 1) ? GENDER_FEMALE : GENDER_MALE;
            m->age = 50 + (seed >> 1) % 21;
            m->isDrafted = false;
            GenerateMoverName(m->name, m->gender, seed);
        }
    }

    // Initialize canPlant for old saves (field added later)
    for (int i = 0; i < insp_moverCount; i++) {
        insp_movers[i].capabilities.canPlant = true;
    }

    // Hands free in saves from before trash (v104)
    if (version < V104_TRASH) {
        for (int i = 0; i < insp_moverCount; i++) insp_movers[i].heldTrash = ITEM_NONE;
    }
    if (version < V106_INVENTORY) {
        for (int i = 0; i < insp_moverCount; i++) { insp_movers[i].hands[0] = insp_movers[i].hands[1] = -1; insp_movers[i].wornBack = -1; }
    }
    if (version < V109_SET_ASIDE) {
        for (int i = 0; i < insp_moverCount; i++) insp_movers[i].setAside[0] = insp_movers[i].setAside[1] = -1;
    }

    // Initialize mood fields for old saves (v90+)
    if (version < 90) {
        for (int i = 0; i < insp_moverCount; i++) {
            insp_movers[i].mood = 0.0f;
            insp_movers[i].moodletCount = 0;
            memset(insp_movers[i].moodlets, 0, sizeof(insp_movers[i].moodlets));
            insp_movers[i].traits[0] = TRAIT_NONE;
            insp_movers[i].traits[1] = TRAIT_NONE;
        }
    }

    // Action queues (v112+): not shown yet, skipped
    if (version >= V147_INTERACTIONS) fseek(f, (long)sizeof(MoverQueue) * insp_moverCount, SEEK_CUR);
    else if (version >= V112_ACTION_QUEUE) fseek(f, (long)sizeof(MoverQueueV146) * insp_moverCount, SEEK_CUR);
    // Purses (v119+)
    memset(insp_moverCoins, 0, sizeof(insp_moverCoins));
    if (version >= V119_MONEY) fread(insp_moverCoins, sizeof(int), insp_moverCount, f);
    // Social need (v120+)
    for (int i = 0; i < MAX_MOVERS; i++) insp_moverSocial[i] = 1.0f;
    if (version >= V120_SOCIAL) fread(insp_moverSocial, sizeof(float), insp_moverCount, f);
    if (version >= V142_SHOES) fseek(f, (long)(sizeof(float) * insp_moverCount), SEEK_CUR);   // shoe wear (shoes.h)
    memset(insp_groups, 0, sizeof(insp_groups));
    memset(insp_moverGroups, 0, sizeof(insp_moverGroups));
    if (version >= V122_PLACES) {
        fread(insp_groups, sizeof(OwnerGroup), MAX_GROUPS, f);
        fseek(f, (long)(sizeof(PlaceInfo) * MAX_PLACES), SEEK_CUR);   // place table (not shown)
        fread(insp_moverGroups, sizeof(insp_moverGroups[0]), insp_moverCount, f);
    }

    // Animals
    fread(&insp_animalCount, 4, 1, f);
    insp_animals = malloc(insp_animalCount > 0 ? insp_animalCount * sizeof(Animal) : sizeof(Animal));
    if (insp_animalCount > 0) fread(insp_animals, sizeof(Animal), insp_animalCount, f);
    memset(insp_animalLife, 0, sizeof(insp_animalLife));
    if (version >= V130_LIVESTOCK) {
        if (version >= V133_MILK) {
            if (insp_animalCount > 0) fread(insp_animalLife, sizeof(AnimalLife), insp_animalCount, f);
        } else {   // v130-v132: no milk yet
            for (int i = 0; i < insp_animalCount; i++) {
                AnimalLifeV132 old;
                fread(&old, sizeof(old), 1, f);
                insp_animalLife[i].species = old.species; insp_animalLife[i].tame = old.tame;
                insp_animalLife[i].fullness = old.fullness; insp_animalLife[i].starveHours = old.starveHours;
                insp_animalLife[i].ageHours = old.ageHours; insp_animalLife[i].breedHours = old.breedHours;
            }
        }
        fseek(f, (long)(4 * sizeof(float)), SEEK_CUR);   // livestock settings (not shown)
    }
    if (version >= V132_BREED_GRASS) fseek(f, (long)sizeof(float), SEEK_CUR);   // livestockBreedGrass
    if (version >= V133_MILK) fseek(f, (long)(2 * sizeof(float)), SEEK_CUR);     // milk days, udder hours

    // Trains (v88+: Train has multi-car trail fields)
    if (version >= 88) {
        fread(&insp_trainCount, 4, 1, f);
        insp_trains = malloc(insp_trainCount > 0 ? insp_trainCount * sizeof(Train) : sizeof(Train));
        if (insp_trainCount > 0) {
            if (version >= V97_TRAIN_CARGO) fread(insp_trains, sizeof(Train), insp_trainCount, f);
            else for (int ti = 0; ti < insp_trainCount; ti++) {
                TrainV96 old;
                fread(&old, sizeof(TrainV96), 1, f);
                MigrateTrainV96(&insp_trains[ti], &old);
            }
        }
        fread(&insp_stationCount, 4, 1, f);
        insp_stations = malloc(insp_stationCount > 0 ? insp_stationCount * sizeof(TrainStation) : sizeof(TrainStation));
        if (insp_stationCount > 0) fread(insp_stations, sizeof(TrainStation), insp_stationCount, f);
    } else if (version >= 86) {
        fread(&insp_trainCount, 4, 1, f);
        insp_trains = malloc(insp_trainCount > 0 ? insp_trainCount * sizeof(Train) : sizeof(Train));
        if (insp_trainCount > 0) {
            for (int ti = 0; ti < insp_trainCount; ti++) {
                TrainV87 old;
                fread(&old, sizeof(TrainV87), 1, f);
                Train* t = &insp_trains[ti];
                t->x = old.x; t->y = old.y;
                t->z = old.z;
                t->cellX = old.cellX; t->cellY = old.cellY;
                t->prevCellX = old.prevCellX; t->prevCellY = old.prevCellY;
                t->speed = old.speed;
                t->progress = old.progress;
                t->lightCellX = old.lightCellX; t->lightCellY = old.lightCellY;
                t->active = old.active;
                t->cartState = old.cartState;
                t->stateTimer = old.stateTimer;
                t->atStation = old.atStation;
                t->ridingCount = old.ridingCount;
                for (int r = 0; r < old.ridingCount; r++) {
                    t->ridingMovers[r] = old.ridingMovers[r];
                }
                t->carCount = 1;
                t->trailCount = 0;
            }
        }
        // v86/v87 stations
        fread(&insp_stationCount, 4, 1, f);
        insp_stations = malloc(insp_stationCount > 0 ? insp_stationCount * sizeof(TrainStation) : sizeof(TrainStation));
        if (insp_stationCount > 0) {
            if (version >= 87) {
                fread(insp_stations, sizeof(TrainStation), insp_stationCount, f);
            } else {
                // v86 stations need migration
                for (int si = 0; si < insp_stationCount; si++) {
                    TrainStationV86 old;
                    fread(&old, sizeof(TrainStationV86), 1, f);
                    insp_stations[si].trackX = old.trackX;
                    insp_stations[si].trackY = old.trackY;
                    insp_stations[si].z = old.z;
                    insp_stations[si].platX = old.platX;
                    insp_stations[si].platY = old.platY;
                    insp_stations[si].active = old.active;
                    insp_stations[si].platformCellCount = 0;
                    insp_stations[si].waitingCount = 0;
                }
            }
        }
    }

    // Jobs
    fread(&insp_jobHWM, 4, 1, f);
    fread(&insp_activeJobCnt, 4, 1, f);
    insp_jobs = malloc(insp_jobHWM > 0 ? insp_jobHWM * sizeof(Job) : sizeof(Job));
    insp_activeJobList = malloc(insp_activeJobCnt > 0 ? insp_activeJobCnt * sizeof(int) : sizeof(int));
    if (insp_jobHWM > 0) {
        fread(insp_jobs, sizeof(Job), insp_jobHWM, f);
        fseek(f, insp_jobHWM * sizeof(bool), SEEK_CUR);  // Skip jobIsActive array
    }
    if (insp_activeJobCnt > 0) fread(insp_activeJobList, sizeof(int), insp_activeJobCnt, f);
    
    // Light sources
    int insp_lightSourceCount = 0;
    fread(&insp_lightSourceCount, sizeof(insp_lightSourceCount), 1, f);
    if (insp_lightSourceCount > 0) {
        fseek(f, insp_lightSourceCount * (int)sizeof(LightSource), SEEK_CUR);
    }
    
    // Plants
    int insp_plantCount = 0;
    fread(&insp_plantCount, sizeof(insp_plantCount), 1, f);
    if (insp_plantCount > 0) {
        fseek(f, insp_plantCount * (int)sizeof(Plant), SEEK_CUR);
    }
    
    // Furniture
    int insp_furnitureCount = 0;
    fread(&insp_furnitureCount, sizeof(insp_furnitureCount), 1, f);
    if (insp_furnitureCount > 0) {
        fseek(f, insp_furnitureCount * (int)sizeof(Furniture), SEEK_CUR);
    }

    // Conveyor belts (v98+): count only (the cells themselves aren't inspected yet)
    int insp_beltCount = 0;
    if (version >= V98_BELTS) {
        fread(&insp_beltCount, sizeof(insp_beltCount), 1, f);
        if (insp_beltCount > 0) fseek(f, insp_beltCount * (int)sizeof(Belt), SEEK_CUR);
    }
    // Relations (v111+): skipped (not inspected yet)
    if (version >= V111_RELATIONS && insp_moverCount > 0)
        fseek(f, insp_moverCount * (long)sizeof(MoverRelations), SEEK_CUR);
    // Town (v113+): skipped (not inspected yet)
    if (version >= V113_TOWN) TownSkipSave(f);
    // Furniture fuel (v117+): one float per furniture, skipped
    if (version >= V117_FURNITURE_FUEL && insp_furnitureCount > 0) fseek(f, insp_furnitureCount * (long)sizeof(float), SEEK_CUR);
    if (version >= V134_TROUGH && insp_furnitureCount > 0) fseek(f, insp_furnitureCount * (long)sizeof(float), SEEK_CUR);   // feed
    if (version >= V137_BUTCHER) TownLoadKeeps(f, false);   // town lot keeps
    
    fclose(f);
    
    // Print summary if no specific queries
    bool anyQuery = (opt_mover >= 0 || opt_item >= 0 || opt_job >= 0 || 
                     opt_stockpile >= 0 || opt_workshop >= 0 || opt_blueprint >= 0 ||
                     opt_cell_x >= 0 || opt_path_x1 >= 0 || opt_map_x >= 0 || 
                     opt_designations || opt_stuck || opt_reserved || opt_jobs_active ||
                     opt_entrances || opt_items || opt_temp || opt_fires || opt_orphaned || opt_transport || opt_audit);
    
    if (!anyQuery) {
        printf("Save file: %s (%ld bytes)\n", filename, fileSize);
        printf("World seed: %llu\n", (unsigned long long)insp_worldSeed);
        printf("Grid: %dx%dx%d, Chunks: %dx%d\n", insp_gridW, insp_gridH, insp_gridD, insp_chunkW, insp_chunkH);
        printf("Game mode: %s\n", insp_gameMode == 1 ? "Survival" : "Sandbox");
        printf("Biome: %s\n", biomePresets[selectedBiome].name);
        printf("Needs: hunger=%s, thirst=%s, energy=%s, temperature=%s, bladder=%s, tools=%s\n",
               insp_hungerEnabled ? "on" : "off",
               insp_thirstEnabled ? "on" : "off",
               insp_energyEnabled ? "on" : "off",
               insp_bodyTempEnabled ? "on" : "off",
               insp_bladderEnabled ? "on" : "off",
               insp_toolRequirementsEnabled ? "on" : "off");
        
        // Count stats
        int activeItems = 0, activeMovers = 0, activeStockpiles = 0, activeBP = 0;
        for (int i = 0; i < insp_itemHWM; i++) if (insp_items[i].active) activeItems++;
        for (int i = 0; i < insp_moverCount; i++) if (insp_movers[i].active) activeMovers++;
        for (int i = 0; i < MAX_STOCKPILES; i++) if (insp_stockpiles[i].active) activeStockpiles++;
        for (int i = 0; i < MAX_BLUEPRINTS; i++) if (insp_blueprints[i].active) activeBP++;
        int activeWorkshops = 0;
        for (int i = 0; i < MAX_WORKSHOPS; i++) if (insp_workshops[i].active) activeWorkshops++;
        
        printf("Items: %d active (of %d)\n", activeItems, insp_itemHWM);
        printf("Movers: %d active (of %d)\n", activeMovers, insp_moverCount);
        int activeAnimals = 0;
        for (int i = 0; i < insp_animalCount; i++) if (insp_animals[i].active) activeAnimals++;
        int tameAnimals = 0;
        for (int i = 0; i < insp_animalCount; i++) if (insp_animals[i].active && insp_animalLife[i].tame) tameAnimals++;
        printf("Animals: %d active (of %d), %d tame\n", activeAnimals, insp_animalCount, tameAnimals);
        int activeTrains = 0;
        for (int i = 0; i < insp_trainCount; i++) if (insp_trains[i].active) activeTrains++;
        printf("Trains: %d active (of %d)\n", activeTrains, insp_trainCount);
        printf("Stockpiles: %d active\n", activeStockpiles);
        printf("Blueprints: %d active\n", activeBP);
        printf("Workshops: %d active\n", activeWorkshops);
        printf("Furniture: %d\n", insp_furnitureCount);
        printf("Belts: %d\n", insp_beltCount);
        printf("Gather zones: %d\n", insp_gatherZoneCount);
        printf("Jobs: %d active (hwm %d)\n", insp_activeJobCnt, insp_jobHWM);
        printf("Light sources: %d\n", insp_lightSourceCount);
        
        // Temperature stats
        int tempAt0 = 0, tempAt20 = 0, tempOther = 0, tempMin = 9999, tempMax = -9999;
        int totalCells = insp_gridW * insp_gridH * insp_gridD;
        for (int z = 0; z < insp_gridD; z++) {
            for (int y = 0; y < insp_gridH; y++) {
                for (int x = 0; x < insp_gridW; x++) {
                    int idx = z * insp_gridH * insp_gridW + y * insp_gridW + x;
                    int temp = insp_tempCells[idx].offset;
                    if (temp == 0) tempAt0++;
                    else if (temp == 20) tempAt20++;
                    else tempOther++;
                    if (temp < tempMin) tempMin = temp;
                    if (temp > tempMax) tempMax = temp;
                }
            }
        }
        // Water statistics (from insp_waterCells, not the global waterGrid)
        int waterWithLevel = 0, waterSources = 0, waterDrains = 0;
        int waterFrozen = 0, waterUnstable = 0, waterPressured = 0;
        for (int i = 0; i < totalCells; i++) {
            WaterCell* c = &insp_waterCells[i];
            if (c->level > 0) waterWithLevel++;
            if (c->isSource) waterSources++;
            if (c->isDrain) waterDrains++;
            if (c->isFrozen) waterFrozen++;
            if (!c->stable) waterUnstable++;
            if (c->hasPressure) waterPressured++;
        }
        printf("\nWater: %d cells with water, %d unstable, %d sources, %d drains\n",
               waterWithLevel, waterUnstable, waterSources, waterDrains);
        printf("  Frozen: %d, Pressured: %d\n", waterFrozen, waterPressured);

        if (insp_saveVersion >= V96_TEMP_OFFSETS) {   // stored as offsets from ambient
            printf("\nTemperature (offset from ambient): min=%+d, max=%+d\n", tempMin, tempMax);
            printf("  At ambient: %d cells (%.1f%%)\n", tempAt0, 100.0f * tempAt0 / totalCells);
            printf("  Away from ambient: %d cells (%.1f%%)\n", tempAt20 + tempOther, 100.0f * (tempAt20 + tempOther) / totalCells);
        } else {
            printf("\nTemperature: min=%d, max=%d\n", tempMin, tempMax);
            printf("  At 0C: %d cells (%.1f%%)\n", tempAt0, 100.0f * tempAt0 / totalCells);
            printf("  At 20C: %d cells (%.1f%%)\n", tempAt20, 100.0f * tempAt20 / totalCells);
            printf("  Other: %d cells (%.1f%%)\n", tempOther, 100.0f * tempOther / totalCells);
        }
        
        printf("\nOptions: --mover N, --item N, --job N, --stockpile N, --workshop N, --blueprint N\n");
        printf("         --cell X,Y,Z, --path X1,Y1,Z1 X2,Y2,Z2 [--algo astar|hpa]\n");
        printf("         --map X,Y,Z [R], --designations, --stuck, --reserved, --jobs-active\n");
        printf("         --entrances [Z], --items [TYPE], --temp [Z], --orphaned, --transport, --audit\n");
    }
    
    // Handle queries
    // Set up globals first if any query needs walkability/pathfinding
    if (opt_cell_x >= 0 || opt_path_x1 >= 0 || opt_map_x >= 0) {
        setup_pathfinding_globals();
    }
    
    if (opt_mover >= 0) print_mover(opt_mover);
    if (opt_item >= 0) print_item(opt_item);
    if (opt_job >= 0) print_job(opt_job);
    if (opt_stockpile >= 0) print_stockpile(opt_stockpile);
    if (opt_workshop >= 0) print_workshop(opt_workshop);
    if (opt_blueprint >= 0) print_blueprint(opt_blueprint);
    if (opt_cell_x >= 0) print_cell(opt_cell_x, opt_cell_y, opt_cell_z);
    if (opt_path_x1 >= 0) print_path(opt_path_x1, opt_path_y1, opt_path_z1, opt_path_x2, opt_path_y2, opt_path_z2, opt_path_algo);
    if (opt_map_x >= 0) print_map(opt_map_x, opt_map_y, opt_map_z, opt_map_r);
    if (opt_designations) print_designations();
    if (opt_stuck) print_stuck_movers();
    if (opt_reserved) print_reserved_items();
    if (opt_jobs_active) print_active_jobs();
    if (opt_entrances) print_entrances(opt_entrances_z);
    if (opt_items) print_items(opt_items_filter);
    if (opt_temp) print_temp(opt_temp_z);
    if (opt_fires) print_fires();
    if (opt_orphaned) print_orphaned();
    if (opt_transport) print_transport();

    if (opt_audit) {
        // Bridge inspect data to game globals so audit functions work
        setup_pathfinding_globals();
        memcpy(items, insp_items, sizeof(Item) * insp_itemHWM);
        itemHighWaterMark = insp_itemHWM;
        RebuildContainerLists();
        memcpy(stockpiles, insp_stockpiles, sizeof(Stockpile) * MAX_STOCKPILES);   // the globals own the arrays now
        StockpileUpdateHighWater();
        memcpy(stockpileForSale, insp_forSale, sizeof(insp_forSale));
        memcpy(stockpileTill, insp_till, sizeof(insp_till));
        ShopRecount();
        memcpy(movers, insp_movers, sizeof(Mover) * insp_moverCount);
        memcpy(moverPaths, insp_moverPaths, sizeof(Point) * MAX_MOVER_PATH * insp_moverCount);
        memcpy(moverCoins, insp_moverCoins, sizeof(int) * insp_moverCount);
        memcpy(moverSocial, insp_moverSocial, sizeof(float) * insp_moverCount);
        moverCount = insp_moverCount;
        // Init job pool (allocates activeJobList) then copy data
        InitJobPool();
        memcpy(jobs, insp_jobs, sizeof(Job) * insp_jobHWM);
        jobHighWaterMark = insp_jobHWM;
        // Rebuild active job list from inspect data
        activeJobCount = 0;
        for (int j = 0; j < insp_jobHWM; j++) {
            if (jobs[j].active) {
                activeJobList[activeJobCount++] = j;
            }
        }
        memcpy(blueprints, insp_blueprints, sizeof(Blueprint) * MAX_BLUEPRINTS);
        
        SetAuditOutputStdout(true);
        int violations = RunStateAudit(true);
        SetAuditOutputStdout(false);
        (void)violations;
        FreeJobPool();
    }
    
    cleanup();
    return 0;
}
