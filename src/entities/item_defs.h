// item_defs.h - Data-driven item definitions
// Add new items by: 1) adding enum in items.h, 2) adding row to itemDefs[] in item_defs.c

#ifndef ITEM_DEFS_H
#define ITEM_DEFS_H

#include <stdint.h>
// Item flags
#define IF_STACKABLE      (1 << 0)  // Can be stacked in stockpiles
#define IF_BUILDING_MAT   (1 << 1)  // Can be used for construction (walls, floors, etc.)
#define IF_EDIBLE         (1 << 2)  // Can be eaten (future)
#define IF_SPOILS         (1 << 3)  // Decays over time (future)
#define IF_FUEL           (1 << 4)  // Can be burned for heat (future)
#define IF_MATERIAL_NAME  (1 << 5)  // Display material name (e.g. "Oak Log" not just "Log")
#define IF_CONTAINER      (1 << 6)  // Item can hold other items
#define IF_TOOL           (1 << 7)  // Item is a tool (has quality levels)
#define IF_CLOTHING       (1 << 8)  // Item is wearable clothing
#define IF_DRINKABLE      (1 << 9)  // Item is a drinkable liquid
#define IF_FIXED          (1 << 10) // Stays where it is placed: no job hauls it (trash bin)
#define IF_TWO_HANDED     (1 << 11) // Held, it takes both hands (log, crate, carcass)
#define IF_WORN_BACK      (1 << 12) // Worn on the back (backpack)
#define IF_MONEY          (1 << 13) // Coins (money.h): stackCount = coins; no job hauls them, picked up they go in the purse

typedef struct {
    const char* name;     // Display name for tooltips
    int sprite;           // Sprite index from atlas
    uint16_t flags;       // IF_* flags (widened from uint8_t for IF_CLOTHING)
    uint8_t maxStack;     // Max items per stockpile slot
    uint8_t defaultMaterial; // Default MaterialType when spawned without explicit material
    float weight;         // Weight in kg (affects carry speed)
    float nutrition;      // Hunger restored when eaten (0=not food)
    float spoilageLimitGH; // Game hours until spoiled (0 = doesn't spoil, only if IF_SPOILS); same in days for any dayLength
} ItemDef;

// Item definitions table (indexed by ItemType)
extern const ItemDef itemDefs[];

// Accessors - use these instead of direct table access
#define ItemName(t)           (itemDefs[t].name)
#define ItemSprite(t)         (itemDefs[t].sprite)
#define ItemMaxStack(t)       (itemDefs[t].maxStack)
#define ItemFlags(t)          (itemDefs[t].flags)

// Flag checks
#define ItemIsStackable(t)    (itemDefs[t].flags & IF_STACKABLE)
#define ItemIsBuildingMat(t)  (itemDefs[t].flags & IF_BUILDING_MAT)
#define ItemIsEdible(t)       (itemDefs[t].flags & IF_EDIBLE)
#define ItemSpoils(t)         (itemDefs[t].flags & IF_SPOILS)
#define ItemIsFuel(t)         (itemDefs[t].flags & IF_FUEL)
#define ItemUsesMaterialName(t) (itemDefs[t].flags & IF_MATERIAL_NAME)
#define ItemIsContainer(t)    (itemDefs[t].flags & IF_CONTAINER)
#define ItemIsTool(t)         (itemDefs[t].flags & IF_TOOL)
#define ItemIsClothing(t)     (itemDefs[t].flags & IF_CLOTHING)
#define ItemIsDrinkable(t)    (itemDefs[t].flags & IF_DRINKABLE)
#define ItemIsFixed(t)        (itemDefs[t].flags & IF_FIXED)
#define ItemIsTwoHanded(t)    (itemDefs[t].flags & IF_TWO_HANDED)
#define ItemIsWornOnBack(t)   (itemDefs[t].flags & IF_WORN_BACK)
#define ItemIsMoney(t)        (itemDefs[t].flags & IF_MONEY)
#define ItemDefaultMaterial(t)  (itemDefs[t].defaultMaterial)
#define ItemWeight(t)           (itemDefs[t].weight)
#define ItemNutrition(t)        (itemDefs[t].nutrition)
#define ItemSpoilageLimitGH(t)  (itemDefs[t].spoilageLimitGH)
float ItemSpoilageLimit(int type);
// Litres one unit takes up. Set per type where it matters (item_defs.c itemVolumeL); others
// default to 1.5 x their weight in kg (dense things small, light things bulky enough).
int ItemPrice(int type);     // whole coins at a shop (money.h), 0 = free
float ItemVolume(int type);  // game seconds at the current dayLength (spoilageTimer counts game seconds)

// Hydration values for drinkable items (0.0 = not drinkable, 1.0 = full hydration)
// Note: uses hardcoded enum values because item_defs.h cannot include items.h
// ITEM_WATER=61, ITEM_HERBAL_TEA=62, ITEM_BERRY_JUICE=63, ITEM_SODA=73, ITEM_MILK=87, ITEM_BEER=95,
// ITEM_COLA=96, ITEM_DRAFT_BEER=102, ITEM_DRAFT_COLA=103 (item_defs.c asserts these)
static inline float GetItemHydration(int itemType) {
    switch (itemType) {
        case 61: return 0.3f;   // ITEM_WATER
        case 62: return 0.6f;   // ITEM_HERBAL_TEA
        case 63: return 0.5f;   // ITEM_BERRY_JUICE
        case 73: return 0.4f;   // ITEM_SODA
        case 87: return 0.5f;   // ITEM_MILK
        case 95: return 0.4f;   // ITEM_BEER
        case 96: return 0.4f;   // ITEM_COLA
        case 102: return 0.4f;  // ITEM_DRAFT_BEER
        case 103: return 0.4f;  // ITEM_DRAFT_COLA
        default: return 0.0f;
    }
}

// Clothing cooling reduction values (0.0 = no reduction, 1.0 = full insulation)
// Note: uses hardcoded enum values because item_defs.h cannot include items.h
// ITEM_GRASS_TUNIC=57, ITEM_FLAX_TUNIC=58, ITEM_LEATHER_VEST=59, ITEM_LEATHER_COAT=60,
// ITEM_POCKET_JACKET=78 (item_defs.c asserts these)
static inline float GetClothingCoolingReduction(int itemType) {
    switch (itemType) {
        case 57: return 0.25f;  // ITEM_GRASS_TUNIC
        case 58: return 0.40f;  // ITEM_FLAX_TUNIC
        case 59: return 0.50f;  // ITEM_LEATHER_VEST
        case 60: return 0.65f;  // ITEM_LEATHER_COAT
        case 78: return 0.45f;  // ITEM_POCKET_JACKET
        default: return 0.0f;
    }
}

#endif
