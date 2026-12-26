// item_defs.c - Item definitions table
// To add a new item: 1) add enum in items.h, 2) add row here

#include "item_defs.h"
#include "items.h"
#include "../world/material.h"
#include "../simulation/balance.h"
#include "../../assets/atlas.h"

// Item definitions indexed by ItemType enum
// Order must match ItemType enum in items.h
// Fields: name, sprite, flags, maxStack, defaultMaterial, weight(kg), nutrition, spoilageLimitGH (game hours: 24 = one day)
// Use IF_MATERIAL_NAME for items that display their material (e.g. "Oak Log")
#define MN IF_MATERIAL_NAME
// GetItemHydration (item_defs.h) can't see the enum and uses these numbers
_Static_assert(ITEM_WATER == 61 && ITEM_HERBAL_TEA == 62 && ITEM_BERRY_JUICE == 63 && ITEM_SODA == 73 && ITEM_MILK == 87 &&
               ITEM_BEER == 95 && ITEM_COLA == 96 && ITEM_DRAFT_BEER == 102 && ITEM_DRAFT_COLA == 103,
               "update GetItemHydration in item_defs.h");
_Static_assert(ITEM_GRASS_TUNIC == 57 && ITEM_LEATHER_COAT == 60 && ITEM_POCKET_JACKET == 78,
               "update GetClothingCoolingReduction in item_defs.h");

// Litres per unit (0 = derive from weight: ItemVolume). Containers measure in litres
// (ContainerDef.capacityL), so this decides what fits in a pocket.
static const float itemVolumeL[ITEM_TYPE_COUNT] = {
    [ITEM_SODA] = 0.4f,  [ITEM_SNACK] = 0.3f,  [ITEM_BURGER] = 0.5f,  [ITEM_LEFTOVERS] = 0.3f,
    [ITEM_EMPTY_CAN] = 0.4f, [ITEM_WRAPPER] = 0.1f, [ITEM_COIN] = 0.0002f,
    [ITEM_PLASTIC_BAG] = 0.2f, [ITEM_BACKPACK] = 3.0f, [ITEM_POCKET_JACKET] = 3.0f,
    [ITEM_BERRIES] = 0.1f, [ITEM_DRIED_BERRIES] = 0.1f, [ITEM_WATER] = 0.5f, [ITEM_BOILED_WATER] = 0.5f,
    [ITEM_SANDWICH] = 0.4f, [ITEM_BREAD] = 1.0f, [ITEM_SHARP_STONE] = 0.3f,
    [ITEM_SHORT_STRING] = 0.2f, [ITEM_CORDAGE] = 0.5f, [ITEM_STICKS] = 1.5f,
    [ITEM_LEAVES] = 3.0f, [ITEM_GRASS] = 3.0f, [ITEM_DRIED_GRASS] = 3.0f, [ITEM_STRAW] = 3.0f,   // light but bulky
    [ITEM_MILK] = 0.5f, [ITEM_BEER] = 0.5f, [ITEM_COLA] = 0.5f, [ITEM_EMPTY_BOTTLE] = 0.5f,
    [ITEM_EMPTY_KEG] = 40.0f, [ITEM_BEER_KEG] = 40.0f, [ITEM_COLA_KEG] = 40.0f,
    [ITEM_WOODEN_CUP] = 0.4f, [ITEM_DRAFT_BEER] = 0.4f, [ITEM_DRAFT_COLA] = 0.4f,
};

// Price in whole coins at a shop (money.h; 0 = free). A first guess for the city goods; the
// empty can is its deposit (what a bottle machine pays, money step 3).
static const int itemPrice[ITEM_TYPE_COUNT] = {
    [ITEM_SODA] = 2, [ITEM_SNACK] = 3, [ITEM_BURGER] = 5, [ITEM_EMPTY_CAN] = 1,
};

int ItemPrice(int type) {
    if (type < 0 || type >= ITEM_TYPE_COUNT) return 0;
    return itemPrice[type];
}

float ItemVolume(int type) {
    if (type < 0 || type >= ITEM_TYPE_COUNT) return 0.0f;
    if (itemVolumeL[type] > 0.0f) return itemVolumeL[type];
    return 1.5f * itemDefs[type].weight;
}

const ItemDef itemDefs[ITEM_TYPE_COUNT] = {
    [ITEM_RED]          = { "Red Crate",    SPRITE_crate_red,    IF_STACKABLE, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_GREEN]        = { "Green Crate",  SPRITE_crate_green,  IF_STACKABLE, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_BLUE]         = { "Blue Crate",   SPRITE_crate_blue,   IF_STACKABLE, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_ROCK]         = { "Raw Stone",    SPRITE_loose_rock,   IF_TWO_HANDED | IF_STACKABLE | IF_TOOL | MN, 20, MAT_GRANITE, 25.0f, 0.0f, 0.0f },
    [ITEM_BLOCKS]       = { "Blocks",       SPRITE_block_stone,  IF_STACKABLE | IF_BUILDING_MAT | MN, 20, MAT_GRANITE, 20.0f, 0.0f, 0.0f },
    [ITEM_LOG]          = { "Log",          SPRITE_block_wood,   IF_TWO_HANDED | IF_STACKABLE | IF_BUILDING_MAT | IF_FUEL | MN, 20, MAT_OAK, 20.0f, 0.0f, 0.0f },
    [ITEM_SAPLING]      = { "Sapling",      SPRITE_tree_sapling_oak, IF_STACKABLE | MN, 20, MAT_OAK, 2.0f, 0.0f, 0.0f },
    [ITEM_LEAVES]       = { "Leaves",       SPRITE_tree_leaves_oak,  IF_STACKABLE | IF_FUEL | MN, 20, MAT_OAK, 0.5f, 0.0f, 0.0f },
    [ITEM_DIRT]         = { "Dirt",         SPRITE_dirt,         IF_STACKABLE, 20, MAT_DIRT, 12.0f, 0.0f, 0.0f },
    [ITEM_CLAY]         = { "Clay",         SPRITE_clay,         IF_STACKABLE, 20, MAT_CLAY, 15.0f, 0.0f, 0.0f },
    [ITEM_GRAVEL]       = { "Gravel",       SPRITE_gravel,       IF_STACKABLE, 20, MAT_GRAVEL, 14.0f, 0.0f, 0.0f },
    [ITEM_SAND]         = { "Sand",         SPRITE_sand,         IF_STACKABLE, 20, MAT_SAND, 13.0f, 0.0f, 0.0f },
    [ITEM_PEAT]         = { "Peat",         SPRITE_peat,         IF_STACKABLE | IF_FUEL, 20, MAT_PEAT, 8.0f, 0.0f, 0.0f },
    [ITEM_PLANKS]       = { "Planks",       SPRITE_tree_planks_oak, IF_STACKABLE | IF_BUILDING_MAT | IF_FUEL | MN, 20, MAT_OAK, 5.0f, 0.0f, 0.0f },
    [ITEM_STICKS]       = { "Sticks",       SPRITE_tree_stick,   IF_STACKABLE | IF_FUEL | MN, 20, MAT_OAK, 1.0f, 0.0f, 0.0f },
    [ITEM_POLES]        = { "Poles",        SPRITE_tree_branch_oak, IF_STACKABLE | IF_BUILDING_MAT | IF_FUEL | MN, 20, MAT_OAK, 3.0f, 0.0f, 0.0f },
    [ITEM_GRASS]        = { "Grass",        SPRITE_grass_tall,   IF_STACKABLE, 20, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_DRIED_GRASS]  = { "Dried Grass",  SPRITE_grass_trampled, IF_STACKABLE, 20, MAT_NONE, 0.3f, 0.0f, 0.0f },
    [ITEM_BRICKS]       = { "Bricks",       SPRITE_wall,         IF_STACKABLE | IF_BUILDING_MAT, 20, MAT_BRICK, 3.0f, 0.0f, 0.0f },
    [ITEM_CHARCOAL]     = { "Charcoal",     SPRITE_block_wood,   IF_STACKABLE | IF_FUEL, 20, MAT_NONE, 2.0f, 0.0f, 0.0f },
    [ITEM_ASH]          = { "Ash",          SPRITE_gravel,       IF_STACKABLE, 20, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_BARK]         = { "Bark",         SPRITE_tree_bark_oak, IF_STACKABLE | IF_FUEL | MN, 20, MAT_OAK, 1.5f, 0.0f, 0.0f },
    [ITEM_STRIPPED_LOG] = { "Stripped Log",  SPRITE_tree_stripped_log_oak, IF_TWO_HANDED | IF_STACKABLE | IF_BUILDING_MAT | IF_FUEL | MN, 20, MAT_OAK, 18.0f, 0.0f, 0.0f },
    [ITEM_SHORT_STRING] = { "Short String", SPRITE_short_string, IF_STACKABLE, 20, MAT_NONE, 0.2f, 0.0f, 0.0f },
    [ITEM_CORDAGE]      = { "Cordage",      SPRITE_cordage,      IF_STACKABLE, 20, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_BERRIES]      = { "Berries",      SPRITE_division,     IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 20, MAT_NONE, 0.3f, 0.3f, 192.0f },
    [ITEM_DRIED_BERRIES]= { "Dried Berries",SPRITE_grass_trampled,IF_STACKABLE | IF_EDIBLE, 20, MAT_NONE, 0.2f, 0.25f, 0.0f },
    [ITEM_BASKET]       = { "Basket",       SPRITE_crate_green,  IF_STACKABLE | IF_CONTAINER, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_CLAY_POT]     = { "Clay Pot",     SPRITE_crate_red,    IF_STACKABLE | IF_CONTAINER, 10, MAT_NONE, 3.0f, 0.0f, 0.0f },
    [ITEM_CHEST]        = { "Chest",        SPRITE_crate_blue,   IF_TWO_HANDED | IF_CONTAINER, 1, MAT_NONE, 8.0f, 0.0f, 0.0f },
    [ITEM_PLANK_BED]    = { "Plank Bed",   SPRITE_block_wood,   IF_TWO_HANDED | MN, 1, MAT_OAK, 15.0f, 0.0f, 0.0f },
    [ITEM_CHAIR]        = { "Chair",       SPRITE_block_wood,   IF_TWO_HANDED | MN, 1, MAT_OAK, 8.0f, 0.0f, 0.0f },
    [ITEM_SHARP_STONE]  = { "Sharp Stone", SPRITE_loose_rock,   IF_STACKABLE | IF_TOOL | MN, 20, MAT_GRANITE, 1.0f, 0.0f, 0.0f },
    [ITEM_DIGGING_STICK]= { "Digging Stick", SPRITE_tree_stick,  IF_TOOL, 1, MAT_NONE, 1.5f, 0.0f, 0.0f },
    [ITEM_STONE_AXE]    = { "Stone Axe",   SPRITE_loose_rock,   IF_TOOL | MN, 1, MAT_GRANITE, 3.0f, 0.0f, 0.0f },
    [ITEM_STONE_PICK]   = { "Stone Pick",  SPRITE_loose_rock,   IF_TOOL | MN, 1, MAT_GRANITE, 3.5f, 0.0f, 0.0f },
    [ITEM_STONE_HAMMER] = { "Stone Hammer", SPRITE_loose_rock,  IF_TOOL | MN, 1, MAT_GRANITE, 2.5f, 0.0f, 0.0f },
    [ITEM_CARCASS]      = { "Carcass",      SPRITE_loose_rock,   IF_TWO_HANDED | IF_SPOILS, 1, MAT_NONE, 25.0f, 0.0f, 24.0f },
    [ITEM_RAW_MEAT]     = { "Raw Meat",     SPRITE_division,     IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 5, MAT_NONE, 1.0f, 0.2f, 48.0f },
    [ITEM_COOKED_MEAT]  = { "Cooked Meat",  SPRITE_division,     IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 5, MAT_NONE, 0.8f, 0.5f, 120.0f },
    [ITEM_COW_CARCASS]  = { "Cow Carcass",  SPRITE_loose_rock,   IF_TWO_HANDED | IF_SPOILS, 1, MAT_NONE, 60.0f, 0.0f, 24.0f },
    [ITEM_CHEESE]       = { "Cheese",       SPRITE_block_wood,   IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 10, MAT_NONE, 0.3f, 0.4f, 1440.0f },
    [ITEM_SMOKED_MEAT]  = { "Smoked Meat",  SPRITE_division,     IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 5, MAT_NONE, 0.6f, 0.5f, 720.0f },
    [ITEM_HIDE]         = { "Hide",         SPRITE_grass_trampled, IF_STACKABLE, 5, MAT_NONE, 2.0f, 0.0f, 0.0f },
    [ITEM_ROOT]         = { "Root",         SPRITE_tree_stick,   IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 20, MAT_NONE, 0.4f, 0.1f, 192.0f },
    [ITEM_ROASTED_ROOT] = { "Roasted Root", SPRITE_tree_stick,   IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 20, MAT_NONE, 0.3f, 0.35f, 120.0f },
    [ITEM_DRIED_ROOT]   = { "Dried Root",   SPRITE_tree_stick,   IF_STACKABLE | IF_EDIBLE, 20, MAT_NONE, 0.2f, 0.2f, 0.0f },
    [ITEM_COMPOST]      = { "Compost",      SPRITE_finish_messy, IF_STACKABLE, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_MANURE]       = { "Manure",       SPRITE_dirt,         IF_STACKABLE, 10, MAT_NONE, 2.0f, 0.0f, 0.0f },
    [ITEM_SHOES]        = { "Shoes",        SPRITE_grass_trampled, IF_STACKABLE, 10, MAT_NONE, 0.8f, 0.0f, 0.0f },
    [ITEM_BEET_SEEDS]   = { "Beet Seeds",   SPRITE_division,     IF_STACKABLE, 20, MAT_NONE, 0.1f, 0.0f, 0.0f },
    [ITEM_SUGAR_BEET]   = { "Sugar Beet",   SPRITE_loose_rock,   IF_STACKABLE, 20, MAT_NONE, 1.0f, 0.0f, 0.0f },
    // Bottled: they keep
    [ITEM_BEER]         = { "Beer",         SPRITE_glass,        IF_STACKABLE | IF_DRINKABLE, 10, MAT_NONE, 0.8f, 0.0f, 0.0f },
    [ITEM_COLA]         = { "Cola",         SPRITE_glass,        IF_STACKABLE | IF_DRINKABLE, 10, MAT_NONE, 0.8f, 0.0f, 0.0f },
    [ITEM_EMPTY_BOTTLE] = { "Empty Bottle", SPRITE_glass,        IF_STACKABLE, 10, MAT_NONE, 0.4f, 0.0f, 0.0f },
    // Wooden kegs and cups (a town woodshop's): a keg is 8 servings at a diner's tap, a cup goes back to its rack
    [ITEM_EMPTY_KEG]    = { "Empty Keg",    SPRITE_block_wood,   IF_STACKABLE, 4, MAT_NONE, 8.0f, 0.0f, 0.0f },
    [ITEM_BEER_KEG]     = { "Keg of Beer",  SPRITE_block_wood,   IF_STACKABLE, 4, MAT_NONE, 16.0f, 0.0f, 0.0f },
    [ITEM_COLA_KEG]     = { "Keg of Cola",  SPRITE_block_wood,   IF_STACKABLE, 4, MAT_NONE, 16.0f, 0.0f, 0.0f },
    [ITEM_WOODEN_CUP]   = { "Wooden Cup",   SPRITE_tree_planks_oak, IF_STACKABLE, 20, MAT_NONE, 0.2f, 0.0f, 0.0f },
    [ITEM_DRAFT_BEER]   = { "Draft Beer",   SPRITE_tree_planks_oak, IF_STACKABLE | IF_DRINKABLE, 10, MAT_NONE, 0.6f, 0.0f, 0.0f },
    [ITEM_DRAFT_COLA]   = { "Draft Cola",   SPRITE_tree_planks_oak, IF_STACKABLE | IF_DRINKABLE, 10, MAT_NONE, 0.6f, 0.0f, 0.0f },
    [ITEM_WHEAT_SEEDS]  = { "Wheat Seeds",  SPRITE_division,     IF_STACKABLE, 20, MAT_NONE, 0.1f, 0.0f, 0.0f },
    [ITEM_LENTIL_SEEDS] = { "Lentil Seeds", SPRITE_division,     IF_STACKABLE, 20, MAT_NONE, 0.1f, 0.0f, 0.0f },
    [ITEM_FLAX_SEEDS]   = { "Flax Seeds",   SPRITE_division,     IF_STACKABLE, 20, MAT_NONE, 0.1f, 0.0f, 0.0f },
    [ITEM_WHEAT]        = { "Wheat",        SPRITE_grass_tall,   IF_STACKABLE, 20, MAT_NONE, 0.3f, 0.0f, 0.0f },
    [ITEM_LENTILS]      = { "Lentils",      SPRITE_division,     IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 20, MAT_NONE, 0.3f, 0.15f, 192.0f },
    [ITEM_FLAX_FIBER]   = { "Flax Fiber",   SPRITE_short_string, IF_STACKABLE, 20, MAT_NONE, 0.2f, 0.0f, 0.0f },
    [ITEM_FLOUR]        = { "Flour",        SPRITE_gravel,       IF_STACKABLE, 20, MAT_NONE, 0.4f, 0.0f, 0.0f },
    [ITEM_BREAD]        = { "Bread",        SPRITE_block_wood,   IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 10, MAT_NONE, 0.3f, 0.6f, 120.0f },
    [ITEM_COOKED_LENTILS] = { "Cooked Lentils", SPRITE_division, IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 10, MAT_NONE, 0.3f, 0.4f, 120.0f },
    // Textiles (materials)
    [ITEM_CLOTH]          = { "Cloth",         SPRITE_grass_trampled, IF_STACKABLE, 10, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_LINEN]          = { "Linen",         SPRITE_grass_trampled, IF_STACKABLE, 10, MAT_NONE, 0.4f, 0.0f, 0.0f },
    [ITEM_LEATHER]        = { "Leather",       SPRITE_grass_trampled, IF_STACKABLE, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    // Clothing
    [ITEM_GRASS_TUNIC]    = { "Grass Tunic",   SPRITE_grass_tall,     IF_CLOTHING, 1, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_FLAX_TUNIC]     = { "Flax Tunic",    SPRITE_grass_tall,     IF_CLOTHING, 1, MAT_NONE, 0.8f, 0.0f, 0.0f },
    [ITEM_LEATHER_VEST]   = { "Leather Vest",  SPRITE_grass_trampled, IF_CLOTHING, 1, MAT_NONE, 2.0f, 0.0f, 0.0f },
    [ITEM_LEATHER_COAT]   = { "Leather Coat",  SPRITE_grass_trampled, IF_CLOTHING, 1, MAT_NONE, 3.0f, 0.0f, 0.0f },
    // Liquids (drinkable)
    [ITEM_WATER]          = { "Water",         SPRITE_division,       IF_STACKABLE | IF_DRINKABLE, 5, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_HERBAL_TEA]     = { "Herbal Tea",    SPRITE_division,       IF_STACKABLE | IF_DRINKABLE, 5, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_BERRY_JUICE]    = { "Berry Juice",   SPRITE_division,       IF_STACKABLE | IF_DRINKABLE | IF_SPOILS, 5, MAT_NONE, 0.5f, 0.0f, 192.0f },
    // Mud/cob building materials
    [ITEM_MUD]            = { "Mud",           SPRITE_dirt,           IF_STACKABLE | IF_BUILDING_MAT, 20, MAT_MUD, 10.0f, 0.0f, 0.0f },
    [ITEM_COB]            = { "Cob",           SPRITE_clay,           IF_STACKABLE | IF_BUILDING_MAT, 20, MAT_COB, 8.0f, 0.0f, 0.0f },
    // Reed materials
    [ITEM_REEDS]          = { "Reeds",         SPRITE_grass_taller,   IF_STACKABLE, 20, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_REED_MAT]       = { "Reed Mat",      SPRITE_grass_taller,   IF_STACKABLE | IF_BUILDING_MAT, 10, MAT_NONE, 1.0f, 0.0f, 0.0f },
    // Glass, lye, mortar (loop closers)
    [ITEM_GLASS]          = { "Glass",        SPRITE_glass,          IF_STACKABLE | IF_BUILDING_MAT, 10, MAT_NONE, 5.0f, 0.0f, 0.0f },
    [ITEM_LYE]            = { "Lye",          SPRITE_clay,           IF_STACKABLE, 20, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_MORTAR]         = { "Mortar",       SPRITE_clay,           IF_STACKABLE | IF_BUILDING_MAT, 20, MAT_NONE, 2.0f, 0.0f, 0.0f },
    [ITEM_BOILED_WATER]   = { "Boiled Water", SPRITE_division,       IF_STACKABLE | IF_DRINKABLE, 5, MAT_NONE, 0.5f, 0.0f, 0.0f },
    [ITEM_SANDWICH]       = { "Sandwich",     SPRITE_division,       IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 5, MAT_NONE, 0.4f, 0.7f, 120.0f },
    // City (packaged: no spoiling; what they leave behind is in ItemLeavesBehind)
    [ITEM_SODA]           = { "Soda",         SPRITE_division,       IF_STACKABLE | IF_DRINKABLE, 10, MAT_NONE, 0.35f, 0.0f, 0.0f },
    [ITEM_SNACK]          = { "Snack",        SPRITE_division,       IF_STACKABLE | IF_EDIBLE, 10, MAT_NONE, 0.1f, 0.3f, 0.0f },
    // Trash: stacks of 5, so a bin (4 stacks) takes about 20 pieces
    [ITEM_EMPTY_CAN]      = { "Empty Can",    SPRITE_loose_rock,     IF_STACKABLE, 5, MAT_NONE, 0.02f, 0.0f, 0.0f },
    [ITEM_WRAPPER]        = { "Wrapper",      SPRITE_grass_trampled, IF_STACKABLE, 5, MAT_NONE, 0.01f, 0.0f, 0.0f },
    [ITEM_TRASH_BIN]      = { "Trash Bin",    SPRITE_crate_blue,     IF_CONTAINER | IF_FIXED | IF_TWO_HANDED, 1, MAT_NONE, 10.0f, 0.0f, 0.0f },
    // Inventory (docs/vision/city-1999.md "Inventory"): worn on the body / on the back / held
    [ITEM_POCKET_JACKET]  = { "Pocket Jacket", SPRITE_grass_trampled, IF_CLOTHING | IF_CONTAINER, 1, MAT_NONE, 1.5f, 0.0f, 0.0f },
    [ITEM_BACKPACK]       = { "Backpack",     SPRITE_crate_green,    IF_CONTAINER | IF_WORN_BACK, 1, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_PLASTIC_BAG]    = { "Plastic Bag",  SPRITE_crate_red,      IF_CONTAINER, 1, MAT_NONE, 0.05f, 0.0f, 0.0f },
    // Big portion (nutrition 1.0): leftovers unless very hungry; leftovers spoil within half a day
    [ITEM_BURGER]         = { "Burger",       SPRITE_division,       IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 10, MAT_NONE, 0.3f, 1.0f, 48.0f },
    [ITEM_SALTPETER]      = { "Saltpeter",    SPRITE_gravel,         IF_STACKABLE, 20, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_GUNPOWDER]      = { "Gunpowder",    SPRITE_dirt,           IF_STACKABLE, 20, MAT_NONE, 1.0f, 0.0f, 0.0f },
    [ITEM_COIN]           = { "Money",        SPRITE_middle_dot,     IF_STACKABLE | IF_MONEY, 255, MAT_NONE, 0.0f, 0.0f, 0.0f },
    [ITEM_LEFTOVERS]      = { "Leftovers",    SPRITE_division,       IF_STACKABLE | IF_EDIBLE | IF_SPOILS, 10, MAT_NONE, 0.05f, LEFTOVER_UNIT_NUTRITION, 12.0f },
    [ITEM_STRAW]          = { "Straw",        SPRITE_grass_trampled, IF_STACKABLE, 20, MAT_NONE, 0.3f, 0.0f, 0.0f },
    [ITEM_MILK]           = { "Milk",         SPRITE_division,       IF_STACKABLE | IF_DRINKABLE | IF_SPOILS, 5, MAT_NONE, 0.5f, 0.0f, 48.0f },
};
#undef MN

float ItemSpoilageLimit(int type) {
    return GameHoursToGameSeconds(itemDefs[type].spoilageLimitGH);
}
