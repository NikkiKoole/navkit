#ifndef STOCKPILES_H
#define STOCKPILES_H

#include <stdbool.h>
#include "items.h"
#include "../world/material.h"
#include "vendor/raylib.h"

#define MAX_STOCKPILES 1024   // loops run to stockpileHighWater, not here
#define MAX_STOCKPILE_SIZE 32  // max width/height
#define MAX_STACK_SIZE 10      // max items per slot

// Filter categories for hierarchical UI
typedef enum {
    FILTER_CAT_STONE,
    FILTER_CAT_WOOD,
    FILTER_CAT_PLANT,
    FILTER_CAT_EARTH,
    FILTER_CAT_CRAFT,
    FILTER_CAT_CONTAINER,
    FILTER_CAT_TOOL,
    FILTER_CAT_FOOD,
    FILTER_CAT_FARM,
    FILTER_CAT_TEXTILE,
    FILTER_CAT_DEBUG,
    FILTER_CAT_COUNT
} StockpileFilterCategory;

extern const char* FILTER_CATEGORY_NAMES[FILTER_CAT_COUNT];
extern const char FILTER_CATEGORY_KEYS[FILTER_CAT_COUNT];
extern int activeFilterCategory;  // -1 = top level, 0..FILTER_CAT_COUNT-1 = inside category

// Stockpile filter definition (one per item type)
typedef struct {
    ItemType itemType;
    StockpileFilterCategory category;
    const char* displayName;
    Color color;
} StockpileFilterDef;

extern const StockpileFilterDef STOCKPILE_FILTERS[];
extern const int STOCKPILE_FILTER_COUNT;

// Material sub-filter definition (e.g. wood species within ITEM_LOG)
typedef struct {
    MaterialType material;
    ItemType parentItem;     // which item type this is a sub-filter for
    char key;                // Keyboard key ('1', '2', etc.)
    const char* displayName;
    const char* shortName;
    Color color;
} StockpileMaterialFilterDef;

extern const StockpileMaterialFilterDef STOCKPILE_MATERIAL_FILTERS[];
extern const int STOCKPILE_MATERIAL_FILTER_COUNT;

// A stockpile: a zone of up to MAX_STOCKPILE_SIZE x MAX_STOCKPILE_SIZE cells. The per-cell arrays
// hold width * height entries (index ly * width + lx), in one allocation per stockpile made by
// CreateStockpile and freed by DeleteStockpile / ClearStockpiles: memory follows what is built.
// Never copy a Stockpile by value (the arrays would be shared).
typedef struct {
    int x, y, z;           // top-left corner
    int width, height;
    bool active;
    bool allowedTypes[ITEM_TYPE_COUNT];  // indexed by ItemType
    bool allowedMaterials[MAT_COUNT];    // indexed by MaterialType
    // Per cell (width * height each)
    bool* cells;           // which cells are active (for non-rectangular shapes)
    int* slots;            // item index per tile, -1 = empty
    int* reservedBy;       // reservation count per tile, 0 = none
    int* slotCounts;       // number of items in stack
    ItemType* slotTypes;   // type of items in slot (-1 = empty)
    uint8_t* slotMaterials; // material of items in slot (MAT_NONE = empty)
    bool* slotIsContainer; // true if slot is an installed container
    int* groundItemIdx;    // ground item cache: item index on this slot, -1 if none
    int maxStackSize;      // per-stockpile stack limit (1-MAX_STACK_SIZE, default MAX_STACK_SIZE)
    // Priority support
    int priority;          // higher = better storage (1-9, default 5)
    // Container support
    int maxContainers;     // max container items allowed as slots (0 = no containers, default 0)
    // Free slot cache (avoids scanning all tiles when stockpile is full)
    int freeSlotCount;     // number of unreserved slots with room for items (rebuilt each frame)
    // Rotten item rejection (default true — most stockpiles reject rotten food)
    bool rejectsRotten;
} Stockpile;

// Gather zones
#define MAX_GATHER_ZONES 32

typedef struct {
    int x, y, z;
    int width, height;
    bool active;
} GatherZone;

extern GatherZone gatherZones[MAX_GATHER_ZONES];
extern int gatherZoneCount;

extern Stockpile stockpiles[MAX_STOCKPILES];
extern int stockpileCount;       // active stockpiles (not an index bound: use stockpileHighWater)
extern int stockpileHighWater;   // one past the highest slot in use: loop to this, not MAX_STOCKPILES

// Core functions
void ClearStockpiles(void);
// The per-cell arrays for width x height (any old ones freed; contents uninitialised); false if out of memory
bool StockpileAllocCells(Stockpile* sp, int width, int height);
void StockpileFreeCells(Stockpile* sp);
void StockpileUpdateHighWater(void);   // after writing stockpiles[] directly (a load)
int CreateStockpile(int x, int y, int z, int width, int height);
void DeleteStockpile(int index);
void AddStockpileCells(int stockpileIdx, int x1, int y1, int x2, int y2);
void RemoveStockpileCells(int stockpileIdx, int x1, int y1, int x2, int y2);
bool IsStockpileCellActive(int stockpileIdx, int worldX, int worldY);
int GetStockpileActiveCellCount(int stockpileIdx);

// Filters
void SetStockpileFilter(int stockpileIdx, ItemType type, bool allowed);
void SetStockpileMaterialFilter(int stockpileIdx, MaterialType material, bool allowed);
bool StockpileAcceptsType(int stockpileIdx, ItemType type);
bool StockpileAcceptsItem(int stockpileIdx, ItemType type, uint8_t material);

// Slot management
bool FindFreeStockpileSlot(int stockpileIdx, ItemType type, uint8_t material, int* outX, int* outY);
bool ReserveStockpileSlot(int stockpileIdx, int slotX, int slotY, int moverIdx, ItemType type, uint8_t material);
void ReleaseStockpileSlot(int stockpileIdx, int slotX, int slotY);
void ReleaseAllSlotsForMover(int moverIdx);

// Queries
int FindStockpileForItem(ItemType type, uint8_t material, int* outSlotX, int* outSlotY);  // returns stockpile index or -1
bool IsPositionInStockpile(float x, float y, int z, int* outStockpileIdx);

// Placement
void PlaceItemInStockpile(int stockpileIdx, int slotX, int slotY, int itemIdx);

// Slot state helpers - update slot fields atomically (reduces partial update bugs)
void IncrementStockpileSlot(Stockpile* sp, int slotIdx, int itemIdx, ItemType type, MaterialType mat);
void DecrementStockpileSlot(Stockpile* sp, int slotIdx);
void ClearStockpileSlot(Stockpile* sp, int slotIdx);

// Slot cleanup - clear slot state when item leaves stockpile (delete, push, drop)
void RemoveItemFromStockpileSlot(float x, float y, int z);

// Sync slotCounts to match item's stackCount (after SplitStack reduces it)
void TakeItemFromStockpileSlot(int itemIdx);   // picked up: the slot empties, or keeps the stack a unit was split from
void SyncStockpileSlotCount(float x, float y, int z);
void SyncStockpileSlotCountForItem(int itemIdx);

// Take 'count' units from a stockpile item. If item has more than needed,
// splits the stack (remainder stays in stockpile). Returns the item index
// the caller should use (may be a new split-off item, or the original if
// taking all). Returns -1 on failure.
int TakeFromStockpileSlot(int itemIdx, int count);

// Transfer points (belts, train cargo): a stockpile hands a load to a carrier and takes
// loads back. TakeStack: a whole stack from any slot (preferSlot first; installed
// containers stay), unreserved and accepted by want (NULL = any); returns the item
// index (no longer in the stockpile; the caller sets its new state) or -1.
// PutLoad: the load into any slot that accepts it, at that slot (containers move with
// their contents); false if none has room (the carrier waits). The item may merge into
// the slot's stack and be deleted: don't use it afterwards.
int  StockpileTakeStack(int sp, int preferSlot, bool (*want)(int itemIdx, void* user), void* user);
bool StockpilePutLoad(int sp, int itemIdx);

// Gather zones
void ClearGatherZones(void);
int CreateGatherZone(int x, int y, int z, int width, int height);
void DeleteGatherZone(int index);
bool IsItemInGatherZone(float x, float y, int z);

// Stacking
void SetStockpileSlotCount(int stockpileIdx, int localX, int localY, ItemType type, int count);
int GetStockpileSlotCount(int stockpileIdx, int slotX, int slotY);
void SetStockpileMaxStackSize(int stockpileIdx, int maxSize);  // allows overfull slots
int GetStockpileMaxStackSize(int stockpileIdx);
// How many units of `type` one bare slot holds: the stockpile's stack size, capped by the item's own
// max stack (a carcass stacks to 1). SlotCapacity: the same for what the slot holds now.
int StockpileTypeCapacity(const Stockpile* sp, ItemType type);
int StockpileSlotCapacity(const Stockpile* sp, int slotIdx);
bool IsSlotOverfull(int stockpileIdx, int slotX, int slotY);   // slot has more than maxStackSize
int FindStockpileForOverfullItem(int itemIdx, int currentStockpileIdx, int* outSlotX, int* outSlotY);

// Priority
void SetStockpilePriority(int stockpileIdx, int priority);
int GetStockpilePriority(int stockpileIdx);
int FindHigherPriorityStockpile(int itemIdx, int currentStockpileIdx, int* outSlotX, int* outSlotY);

// Stack consolidation
bool FindConsolidationTarget(int stockpileIdx, int srcSlotX, int srcSlotY, int* outDestSlotX, int* outDestSlotY);

// Ground item clearing from stockpile tiles
// Find a ground item on any stockpile tile that needs absorbing (matches filter) or clearing (doesn't match)
// Returns item index, or -1 if none found
// Sets outIsAbsorb to true if item matches stockpile filter (absorb job), false if foreign (clear job)
// Sets outStockpileIdx to the stockpile the item is on
int FindGroundItemOnStockpile(int* outStockpileIdx, bool* outIsAbsorb);

// Ground item cache - call when items land on or leave stockpile tiles
void MarkStockpileGroundItem(float x, float y, int z, int itemIdx);
void UnmarkStockpileGroundItem(float x, float y, int z, int itemIdx);
void RebuildStockpileGroundItemCache(void);  // full rebuild from item positions

// Free slot cache - call once per frame before job assignment
void RebuildStockpileFreeSlotCounts(void);

// =============================================================================
// Stockpile Slot Cache - for O(1) FindStockpileForItem lookups
// =============================================================================
// Call RebuildStockpileSlotCache() once per frame before job assignment.
// Then use FindStockpileForItemCached() instead of FindStockpileForItem().
// The cache stores one available slot per item type + material.

typedef struct {
    int stockpileIdx;   // -1 if no stockpile available for this type
    int slotX, slotY;   // slot coordinates (valid only if stockpileIdx >= 0)
} StockpileSlotCacheEntry;

extern StockpileSlotCacheEntry stockpileSlotCache[ITEM_TYPE_COUNT][MAT_COUNT];

void RebuildStockpileSlotCache(void);  // Build cache - O(types * stockpiles * slots)
int FindStockpileForItemCached(ItemType type, uint8_t material, int* outSlotX, int* outSlotY);  // O(1) lookup
void InvalidateStockpileSlotCache(ItemType type, uint8_t material);  // Call when a slot is reserved
void InvalidateStockpileSlotCacheAll(void);  // Mark entire cache dirty (call when stockpiles added/removed/modified)

// Fill/overfull metrics
float GetStockpileFillRatio(int stockpileIdx);
bool IsStockpileOverfull(int stockpileIdx);

// Container slot support
void SetStockpileMaxContainers(int stockpileIdx, int maxContainers);
int GetStockpileMaxContainers(int stockpileIdx);
int CountInstalledContainers(int stockpileIdx);
bool IsSlotContainer(int stockpileIdx, int slotIdx);
void SyncStockpileContainerSlotCount(int containerIdx);  // Update slotCounts after extraction

#endif
