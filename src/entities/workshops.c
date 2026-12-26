#include "workshops.h"
#include "stockpiles.h"
#include "mover.h"
#include "jobs.h"
#include "item_defs.h"
#include "containers.h"
#include "furniture.h"
#include "town.h"
#include "bottles.h"
#include "../simulation/balance.h"
#include "../world/grid.h"
#include "../world/cell_defs.h"
#include "../simulation/smoke.h"
#include "../simulation/lighting.h"
#include "../simulation/rooms.h"
#include <string.h>
#include <stdio.h>

Workshop workshops[MAX_WORKSHOPS];
int workshopCount = 0;

// Stonecutter recipes: 1 raw stone -> 2 blocks (material-preserving)
// Recipe format: { name, input1, count1, input2, count2, input3, count3, output, outCount, output2, outCount2, workRequired, passiveWorkRequired, matMatch, mat, fuel, itemMatch }
Recipe stonecutterRecipes[] = {
    { "Cut Stone Blocks", ITEM_ROCK, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BLOCKS, 2, ITEM_NONE, 0, 1.2f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Crush Gravel",     ITEM_ROCK, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_GRAVEL, 3, ITEM_NONE, 0, 0.8f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Bind Gravel",      ITEM_GRAVEL, 2, ITEM_CLAY, 1, ITEM_NONE, 0, ITEM_BLOCKS, 1, ITEM_NONE, 0, 1.6f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Mix Mortar",       ITEM_LYE, 1, ITEM_SAND, 1, ITEM_NONE, 0, ITEM_MORTAR, 2, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int stonecutterRecipeCount = sizeof(stonecutterRecipes) / sizeof(stonecutterRecipes[0]);

// Sawmill recipes: logs -> planks or sticks (material-preserving)
Recipe sawmillRecipes[] = {
    { "Saw Planks",    ITEM_LOG, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_PLANKS, 4, ITEM_NONE, 0, 1.6f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Cut Sticks",    ITEM_LOG, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_STICKS, 8, ITEM_NONE, 0, 0.8f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Strip Bark",    ITEM_LOG, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_STRIPPED_LOG, 1, ITEM_BARK, 2, 1.6f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Saw Stripped",  ITEM_STRIPPED_LOG, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_PLANKS, 5, ITEM_NONE, 0, 1.6f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Build Chest",   ITEM_PLANKS, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHEST, 1, ITEM_NONE, 0, 2.4f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int sawmillRecipeCount = sizeof(sawmillRecipes) / sizeof(sawmillRecipes[0]);

// Kiln recipes: fire processing with fuel
Recipe kilnRecipes[] = {
    { "Fire Bricks",   ITEM_CLAY, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BRICKS,   2, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 1, ITEM_MATCH_EXACT, 0, 0 },
    { "Make Charcoal", ITEM_LOG,  1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHARCOAL, 3, ITEM_NONE, 0, 2.4f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Burn Peat",     ITEM_PEAT, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHARCOAL, 3, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Fire Pot",      ITEM_CLAY, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CLAY_POT, 1, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 1, ITEM_MATCH_EXACT, 0, 0 },
    { "Make Glass",    ITEM_SAND, 3, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_GLASS,   1, ITEM_NONE, 0, 8.0f, 0, MAT_MATCH_ANY, MAT_NONE, 1, ITEM_MATCH_EXACT, 0, 0 },
    // Appended (bills store the index): the glass bottles a brewery fills (bottles.h), a pane's
    // worth of glass reheated and blown, four at a time
    { "Blow Bottles",  ITEM_GLASS, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_EMPTY_BOTTLE, 4, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 1, ITEM_MATCH_EXACT, 0, 0 },
};
int kilnRecipeCount = sizeof(kilnRecipes) / sizeof(kilnRecipes[0]);

// Charcoal Pit recipes: semi-passive (short ignition + long passive burn)
Recipe charcoalPitRecipes[] = {
    { "Char Logs",   ITEM_LOG,    1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHARCOAL, 2, ITEM_NONE, 0, 0.8f, 24.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Char Peat",   ITEM_PEAT,   1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHARCOAL, 2, ITEM_NONE, 0, 0.8f, 20.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Char Sticks", ITEM_STICKS, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHARCOAL, 1, ITEM_NONE, 0, 0.8f, 16.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int charcoalPitRecipeCount = sizeof(charcoalPitRecipes) / sizeof(charcoalPitRecipes[0]);

// Campfire recipes: semi-passive (short ignition + passive burn)
Recipe campfireRecipes[] = {
    { "Burn Sticks", ITEM_STICKS, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_ASH, 1, ITEM_NONE, 0, 3.0f, 30.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Burn Log",    ITEM_LOG,    1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_ASH, 1, ITEM_NONE, 0, 3.0f, 60.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Cook Meat",   ITEM_RAW_MEAT, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_MEAT, 1, ITEM_NONE, 0, 1.0f, 15.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Roast Roots", ITEM_ROOT, 1, ITEM_STICKS, 1, ITEM_NONE, 0, ITEM_ROASTED_ROOT, 1, ITEM_NONE, 0, 1.0f, 10.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Bake Bread",  ITEM_FLOUR, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BREAD, 1, ITEM_NONE, 0, 1.0f, 15.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Cook Lentils", ITEM_LENTILS, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_LENTILS, 1, ITEM_NONE, 0, 0.5f, 10.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Brew Tea",     ITEM_WATER, 1, ITEM_DRIED_GRASS, 2, ITEM_NONE, 0, ITEM_HERBAL_TEA, 1, ITEM_NONE, 0, 1.0f, 10.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Press Juice",  ITEM_WATER, 1, ITEM_BERRIES, 3, ITEM_NONE, 0, ITEM_BERRY_JUICE, 2, ITEM_NONE, 0, 1.0f, 10.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int campfireRecipeCount = sizeof(campfireRecipes) / sizeof(campfireRecipes[0]);

// Hearth recipes: burn any fuel to produce ash (fuel sink)
Recipe hearthRecipes[] = {
    { "Burn Fuel", ITEM_NONE, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_ASH, 1, ITEM_NONE, 0, 1.6f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_ANY_FUEL, 0, 0 },
    { "Cook Meat", ITEM_RAW_MEAT, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_MEAT, 2, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Bake Bread", ITEM_FLOUR, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BREAD, 2, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Cook Lentils", ITEM_LENTILS, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_LENTILS, 2, ITEM_NONE, 0, 1.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Brew Tea",     ITEM_WATER, 2, ITEM_DRIED_GRASS, 4, ITEM_NONE, 0, ITEM_HERBAL_TEA, 2, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Press Juice",  ITEM_WATER, 2, ITEM_BERRIES, 6, ITEM_NONE, 0, ITEM_BERRY_JUICE, 4, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Make Lye",     ITEM_ASH, 2, ITEM_WATER, 1, ITEM_NONE, 0, ITEM_LYE, 1, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    // Old nitre beds: water through compost and wood ash, boiled down to saltpeter (for gunpowder)
    { "Leach Saltpeter", ITEM_COMPOST, 2, ITEM_ASH, 1, ITEM_WATER, 1, ITEM_SALTPETER, 1, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int hearthRecipeCount = sizeof(hearthRecipes) / sizeof(hearthRecipes[0]);

// Drying Rack recipes: pure passive (no crafter, only timer)
Recipe dryingRackRecipes[] = {
    { "Dry Grass", ITEM_GRASS, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_DRIED_GRASS, 1, ITEM_NONE, 0, 0, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Dry Berries", ITEM_BERRIES, 3, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_DRIED_BERRIES, 2, ITEM_NONE, 0, 0, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Dry Roots",   ITEM_ROOT,    2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_DRIED_ROOT,    1, ITEM_NONE, 0, 0, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int dryingRackRecipeCount = sizeof(dryingRackRecipes) / sizeof(dryingRackRecipes[0]);

// Rope Maker recipes: twist fibers into string, braid string into cordage
Recipe ropeMakerRecipes[] = {
    { "Twist Bark",    ITEM_BARK, 2,         ITEM_NONE, 0, ITEM_NONE, 0, ITEM_SHORT_STRING, 3, ITEM_NONE, 0, 1.2f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Twist Grass",   ITEM_DRIED_GRASS, 4,  ITEM_NONE, 0, ITEM_NONE, 0, ITEM_SHORT_STRING, 2, ITEM_NONE, 0, 1.2f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Braid Cordage", ITEM_SHORT_STRING, 3, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CORDAGE, 1,     ITEM_NONE, 0, 1.6f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Weave Basket",  ITEM_CORDAGE, 2,      ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BASKET, 1,      ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Weave Reed Mat",    ITEM_REEDS, 4,    ITEM_NONE, 0, ITEM_NONE, 0, ITEM_REED_MAT, 1,  ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Weave Reed Basket", ITEM_REEDS, 6,    ITEM_CORDAGE, 1, ITEM_NONE, 0, ITEM_BASKET, 1,  ITEM_NONE, 0, 2.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int ropeMakerRecipeCount = sizeof(ropeMakerRecipes) / sizeof(ropeMakerRecipes[0]);

// Butcher recipes: carcass processing (output handled by yield table, not recipe)
Recipe butcherRecipes[] = {
    { "Butcher Carcass", ITEM_CARCASS, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_NONE, 0, 3.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Butcher Cow",     ITEM_COW_CARCASS, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_NONE, 0, 2.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int butcherRecipeCount = sizeof(butcherRecipes) / sizeof(butcherRecipes[0]);

// Compost pile recipes: convert compostable materials into compost (semi-passive)
Recipe compostPileRecipes[] = {
    { "Compost", ITEM_NONE, 3, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COMPOST, 1, ITEM_NONE, 0, 0.5f, 2.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_ANY_COMPOSTABLE, 0, 0 },
    // A heap turned once and left to rot: a town farm's pile (one turning per three compost)
    { "Compost Heap", ITEM_NONE, 9, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COMPOST, 3, ITEM_NONE, 0, 0.5f, 8.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_ANY_COMPOSTABLE, 0, 0 },
    // Appended (bills store the index): a heap of manure only, a town pasture's (its dung heap beside it)
    { "Manure Heap", ITEM_MANURE, 9, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COMPOST, 3, ITEM_NONE, 0, 0.5f, 8.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int compostPileRecipeCount = sizeof(compostPileRecipes) / sizeof(compostPileRecipes[0]);

// Quern recipes: grind grain into flour
Recipe quernRecipes[] = {
    { "Grind Wheat", ITEM_WHEAT, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_FLOUR, 1, ITEM_NONE, 0, 1.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    // Black powder without sulfur: weaker, fine for blasting rock (one gunpowder = one charge).
    // One of each: a recipe takes an input's count from one stack, and saltpeter often lies in two
    { "Grind Gunpowder", ITEM_SALTPETER, 1, ITEM_CHARCOAL, 1, ITEM_NONE, 0, ITEM_GUNPOWDER, 1, ITEM_NONE, 0, 1.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    // A batch: a town mill's querns (town.c). A miller works ~2.5 grinds a day between meals and
    // sleep: one flour a grind could not feed a town. Appended: bills store the index.
    { "Mill Flour", ITEM_WHEAT, 8, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_FLOUR, 4, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int quernRecipeCount = sizeof(quernRecipes) / sizeof(quernRecipes[0]);

// Loom recipes: weave fibers into cloth/linen
Recipe loomRecipes[] = {
    { "Weave Cloth",        ITEM_DRIED_GRASS, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CLOTH, 1, ITEM_NONE, 0, 1.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Weave from Cordage", ITEM_CORDAGE, 2,     ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CLOTH, 1, ITEM_NONE, 0, 0.8f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Weave Linen",        ITEM_FLAX_FIBER, 3,  ITEM_NONE, 0, ITEM_NONE, 0, ITEM_LINEN, 1, ITEM_NONE, 0, 1.2f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int loomRecipeCount = sizeof(loomRecipes) / sizeof(loomRecipes[0]);

// Tanning rack recipes: passive hide → leather conversion
Recipe tanningRackRecipes[] = {
    { "Tan Hide", ITEM_HIDE, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_LEATHER, 1, ITEM_NONE, 0, 0.3f, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    // Appended (bills store the index): a town tannery's. Scraped and laid in the liquor half an
    // hour, then two days in it (real bark tanning takes weeks; a town's cow comes every few days)
    { "Tan Hide Slowly", ITEM_HIDE, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_LEATHER, 1, ITEM_NONE, 0, 0.5f, 48.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int tanningRackRecipeCount = sizeof(tanningRackRecipes) / sizeof(tanningRackRecipes[0]);

// Tailor bench recipes: sew clothing from textiles
Recipe tailorRecipes[] = {
    { "Sew Grass Tunic",  ITEM_CLOTH, 3,   ITEM_NONE, 0,  ITEM_NONE, 0, ITEM_GRASS_TUNIC, 1,  ITEM_NONE, 0, 1.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Sew Flax Tunic",   ITEM_LINEN, 2,   ITEM_NONE, 0,  ITEM_NONE, 0, ITEM_FLAX_TUNIC, 1,   ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Sew Leather Vest", ITEM_LEATHER, 2,  ITEM_NONE, 0,  ITEM_NONE, 0, ITEM_LEATHER_VEST, 1, ITEM_NONE, 0, 2.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Sew Leather Coat", ITEM_LEATHER, 2,  ITEM_CLOTH, 1, ITEM_NONE, 0, ITEM_LEATHER_COAT, 1, ITEM_NONE, 0, 3.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    // Appended: a town tannery's cobbler. A tanned hide is a lot of leather (a cowhide makes 8-10
    // pairs); here one leather makes two pairs, the rest of the hide for later uses
    { "Make Shoes", ITEM_LEATHER, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_SHOES, 2, ITEM_NONE, 0, 3.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    // Clothing with pockets (a small container, inventory.c): worn like a tunic. Append only: bills store the index
    { "Sew Pocket Jacket", ITEM_CLOTH, 3,  ITEM_CORDAGE, 1, ITEM_NONE, 0, ITEM_POCKET_JACKET, 1, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int tailorRecipeCount = sizeof(tailorRecipes) / sizeof(tailorRecipes[0]);

// Mud Mixer recipes: mix dirt+clay into mud, combine mud+dried grass into cob
Recipe mudMixerRecipes[] = {
    { "Mix Mud",   ITEM_DIRT, 2, ITEM_CLAY, 1, ITEM_NONE, 0, ITEM_MUD, 3, ITEM_NONE, 0, 3.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Make Cob",  ITEM_MUD, 2, ITEM_DRIED_GRASS, 1, ITEM_NONE, 0, ITEM_COB, 2, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int mudMixerRecipeCount = sizeof(mudMixerRecipes) / sizeof(mudMixerRecipes[0]);

Recipe carpenterRecipes[] = {
    { "Craft Plank Bed",   ITEM_PLANKS, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_PLANK_BED, 1, ITEM_NONE, 0, 8.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Craft Chair",       ITEM_PLANKS, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHAIR, 1,     ITEM_NONE, 0, 5.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Craft Digging Stick", ITEM_STICKS, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_DIGGING_STICK, 1, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, QUALITY_CUTTING, 1 },
    { "Craft Stone Hammer", ITEM_ROCK, 1, ITEM_STICKS, 1, ITEM_CORDAGE, 1, ITEM_STONE_HAMMER, 1, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, QUALITY_CUTTING, 1 },
    { "Craft Stone Axe",   ITEM_ROCK, 1, ITEM_STICKS, 1, ITEM_CORDAGE, 1, ITEM_STONE_AXE, 1, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, QUALITY_CUTTING, 1 },
    { "Craft Stone Pick",  ITEM_ROCK, 1, ITEM_STICKS, 1, ITEM_CORDAGE, 1, ITEM_STONE_PICK, 1, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, QUALITY_CUTTING, 1 },
    // Appended (bills store the index): a brewery's kegs and a diner's cups (bottles.h)
    { "Make Keg",          ITEM_PLANKS, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_EMPTY_KEG, 1, ITEM_NONE, 0, 4.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
    { "Carve Cups",        ITEM_PLANKS, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_WOODEN_CUP, 4, ITEM_NONE, 0, 1.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0 },
};
int carpenterRecipeCount = sizeof(carpenterRecipes) / sizeof(carpenterRecipes[0]);

// Stove recipes: 1x1 cooking station
Recipe stoveRecipes[] = {
    { "Cook Meat",   ITEM_RAW_MEAT, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_MEAT, 1, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    { "Bake Bread",  ITEM_FLOUR, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BREAD, 1, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, CAP_PREP_SURFACE, 0 },
    { "Boil Water",  ITEM_WATER, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BOILED_WATER, 1, ITEM_NONE, 0, 1.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    { "Brew Tea",    ITEM_WATER, 1, ITEM_DRIED_GRASS, 2, ITEM_NONE, 0, ITEM_HERBAL_TEA, 1, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    { "Cook Lentils",ITEM_LENTILS, 2, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_LENTILS, 1, ITEM_NONE, 0, 1.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    // A batch: a town bakery's stoves (town.c) feed ~20 people per baker. Appended: bills store the index.
    { "Bake Loaves", ITEM_FLOUR, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_BREAD, 4, ITEM_NONE, 0, 2.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, CAP_PREP_SURFACE, 0 },
    // A batch: a town butcher's stove (a cow is 40 meat: one at a time it rotted in the queue)
    { "Cook Meat Batch", ITEM_RAW_MEAT, 4, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_COOKED_MEAT, 4, ITEM_NONE, 0, 1.0f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
};
int stoveRecipeCount = sizeof(stoveRecipes) / sizeof(stoveRecipes[0]);

// Counter recipes: 1x1 prep station (no heat, just assembly): a quarter of a game hour (2026-12-18:
// at an hour a town diner's cook made ~5 burgers a day with the kitchen full; a loaf bakes in half)
Recipe counterRecipes[] = {
    { "Make Sandwich", ITEM_BREAD, 1, ITEM_COOKED_MEAT, 1, ITEM_NONE, 0, ITEM_SANDWICH, 1, ITEM_NONE, 0, 0.25f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    { "Make Burger",   ITEM_BREAD, 1, ITEM_COOKED_MEAT, 1, ITEM_NONE, 0, ITEM_BURGER, 1, ITEM_NONE, 0, 0.25f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    // Appended (bills store the index): a town diner's second bill, when there is no fresh meat
    { "Make Smoked Burger", ITEM_BREAD, 1, ITEM_SMOKED_MEAT, 1, ITEM_NONE, 0, ITEM_BURGER, 1, ITEM_NONE, 0, 0.25f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    // Appended: a town dairy's. A pot's milk (the craft takes it out of the pot, FindItemInContainers)
    { "Make Cheese", ITEM_MILK, 1, ITEM_NONE, 0, ITEM_NONE, 0, ITEM_CHEESE, 1, ITEM_NONE, 0, 0.5f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    // Appended: a town diner's third bill (the dairy's cheese, which kept two months on its shelf)
    { "Make Cheese Sandwich", ITEM_BREAD, 1, ITEM_CHEESE, 1, ITEM_NONE, 0, ITEM_SANDWICH, 1, ITEM_NONE, 0, 0.25f, 0, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
};
int counterRecipeCount = sizeof(counterRecipes) / sizeof(counterRecipes[0]);

// Smokehouse recipes: 1x1, the town butcher's (town.c). Straw for the smoke (the harvests leave
// plenty); under a shift's length: a town craft is dropped at the end of the shift.
Recipe smokehouseRecipes[] = {
    // Passive (2026-12-18): light the straw (a quarter hour), then the smoke does the work. Two
    // hours at the smokehouse per 4 kept a town's one butcher from cooking: raw meat rotted
    { "Smoke Meat", ITEM_RAW_MEAT, 4, ITEM_STRAW, 2, ITEM_NONE, 0, ITEM_SMOKED_MEAT, 4, ITEM_NONE, 0, 0.25f, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    // Appended (bills store the index): a town butcher's batch, a cow's surplus at a time
    { "Smoke Meat Batch", ITEM_RAW_MEAT, 12, ITEM_STRAW, 2, ITEM_NONE, 0, ITEM_SMOKED_MEAT, 12, ITEM_NONE, 0, 0.25f, 6.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
};

// Brewing vat recipes: 1x1, a town brewery's (town.c). Semi-passive like the smokehouse: the brewer
// washes the returned bottles and starts the batch (half an hour), then it brews by itself. Every
// input is used (passiveAllInputs): the bottles first (a batch waits for them), the grain or beets
// second; the water from a tap beside the vat.
Recipe brewingVatRecipes[] = {
    { "Brew Beer", ITEM_EMPTY_BOTTLE, 6, ITEM_WHEAT, 3, ITEM_NONE, 0, ITEM_BEER, 6, ITEM_NONE, 0, 0.5f, 12.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, CAP_WATER_SOURCE, 3 },
    { "Brew Cola", ITEM_EMPTY_BOTTLE, 6, ITEM_SUGAR_BEET, 2, ITEM_NONE, 0, ITEM_COLA, 6, ITEM_NONE, 0, 0.5f, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, CAP_WATER_SOURCE, 3 },
    // Appended: a wooden keg holds 8 servings (the bottles' half a wheat and a third of a beet each)
    { "Fill Beer Keg", ITEM_EMPTY_KEG, 1, ITEM_WHEAT, 4, ITEM_NONE, 0, ITEM_BEER_KEG, 1, ITEM_NONE, 0, 0.5f, 12.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, CAP_WATER_SOURCE, 3 },
    { "Fill Cola Keg", ITEM_EMPTY_KEG, 1, ITEM_SUGAR_BEET, 3, ITEM_NONE, 0, ITEM_COLA_KEG, 1, ITEM_NONE, 0, 0.5f, 4.0f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, CAP_WATER_SOURCE, 3 },
};
int brewingVatRecipeCount = sizeof(brewingVatRecipes) / sizeof(brewingVatRecipes[0]);

// Keg tap recipes: 1x1, a town diner's (town.c). Passive, no crafter: haulers bring a full keg and
// eight cups from the diner's rack, the tap pours the keg into them (KEG_SERVINGS cups of draft) and
// the empty keg goes back to a brewery. Every input is used (passiveAllInputs).
Recipe kegTapRecipes[] = {
    { "Tap Beer Keg", ITEM_BEER_KEG, 1, ITEM_WOODEN_CUP, KEG_SERVINGS, ITEM_NONE, 0, ITEM_DRAFT_BEER, KEG_SERVINGS, ITEM_EMPTY_KEG, 1, 0.0f, 0.1f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
    { "Tap Cola Keg", ITEM_COLA_KEG, 1, ITEM_WOODEN_CUP, KEG_SERVINGS, ITEM_NONE, 0, ITEM_DRAFT_COLA, KEG_SERVINGS, ITEM_EMPTY_KEG, 1, 0.0f, 0.1f, MAT_MATCH_ANY, MAT_NONE, 0, ITEM_MATCH_EXACT, 0, 0, 0, 0 },
};

// Workshop definitions table (consolidates templates, recipes, and metadata)
const WorkshopDef workshopDefs[WORKSHOP_TYPE_COUNT] = {
    [WORKSHOP_STONECUTTER] = {
        .type = WORKSHOP_STONECUTTER,
        .name = "STONECUTTER",
        .displayName = "Stonecutter",
        .width = 3,
        .height = 3,
        .template = "###"    // dense/solid layout
                    "#XO"
                    "..#",
        .recipes = stonecutterRecipes,
        .recipeCount = sizeof(stonecutterRecipes) / sizeof(stonecutterRecipes[0])
    },
    [WORKSHOP_SAWMILL] = {
        .type = WORKSHOP_SAWMILL,
        .name = "SAWMILL",
        .displayName = "Sawmill",
        .width = 3,
        .height = 3,
        .template = "#O#"    // open lane layout
                    ".X."
                    "#..",
        .recipes = sawmillRecipes,
        .recipeCount = sizeof(sawmillRecipes) / sizeof(sawmillRecipes[0])
    },
    [WORKSHOP_KILN] = {
        .type = WORKSHOP_KILN,
        .name = "KILN",
        .displayName = "Kiln",
        .width = 3,
        .height = 3,
        .template = "#F#"    // hot core layout (enclosed)
                    "#XO"
                    "###",
        .recipes = kilnRecipes,
        .recipeCount = sizeof(kilnRecipes) / sizeof(kilnRecipes[0])
    },
    [WORKSHOP_CHARCOAL_PIT] = {
        .type = WORKSHOP_CHARCOAL_PIT,
        .name = "CHARCOAL_PIT",
        .displayName = "Charcoal Pit",
        .width = 2,
        .height = 2,
        .template = "FX"
                    "O.",
        .recipes = charcoalPitRecipes,
        .recipeCount = sizeof(charcoalPitRecipes) / sizeof(charcoalPitRecipes[0]),
        .passive = true
    },
    [WORKSHOP_HEARTH] = {
        .type = WORKSHOP_HEARTH,
        .name = "HEARTH",
        .displayName = "Hearth",
        .width = 2,
        .height = 2,
        .template = "FX"
                    "O.",
        .recipes = hearthRecipes,
        .recipeCount = sizeof(hearthRecipes) / sizeof(hearthRecipes[0]),
        .passive = false
    },
    [WORKSHOP_DRYING_RACK] = {
        .type = WORKSHOP_DRYING_RACK,
        .name = "DRYING_RACK",
        .displayName = "Drying Rack",
        .width = 2,
        .height = 2,
        .template = "#X"
                    "O.",
        .recipes = dryingRackRecipes,
        .recipeCount = sizeof(dryingRackRecipes) / sizeof(dryingRackRecipes[0]),
        .passive = true
    },
    [WORKSHOP_ROPE_MAKER] = {
        .type = WORKSHOP_ROPE_MAKER,
        .name = "ROPE_MAKER",
        .displayName = "Rope Maker",
        .width = 2,
        .height = 2,
        .template = "#X"
                    "O.",
        .recipes = ropeMakerRecipes,
        .recipeCount = sizeof(ropeMakerRecipes) / sizeof(ropeMakerRecipes[0]),
        .passive = false
    },
    [WORKSHOP_CARPENTER] = {
        .type = WORKSHOP_CARPENTER,
        .name = "CARPENTER",
        .displayName = "Carpenter",
        .width = 3,
        .height = 3,
        .template = ".O."
                    "#X#"
                    "...",
        .recipes = carpenterRecipes,
        .recipeCount = sizeof(carpenterRecipes) / sizeof(carpenterRecipes[0]),
        .passive = false
    },
    [WORKSHOP_CAMPFIRE] = {
        .type = WORKSHOP_CAMPFIRE,
        .name = "FIRE_PIT",
        .displayName = "Fire Pit",
        .width = 2,
        .height = 1,
        .template = "FX",
        .recipes = campfireRecipes,
        .recipeCount = sizeof(campfireRecipes) / sizeof(campfireRecipes[0]),
        .passive = true
    },
    [WORKSHOP_GROUND_FIRE] = {
        .type = WORKSHOP_GROUND_FIRE,
        .name = "GROUND_FIRE",
        .displayName = "Ground Fire",
        .width = 1,
        .height = 1,
        .template = "F",
        .recipes = campfireRecipes,
        .recipeCount = sizeof(campfireRecipes) / sizeof(campfireRecipes[0]),
        .passive = true
    },
    [WORKSHOP_BUTCHER] = {
        .type = WORKSHOP_BUTCHER,
        .name = "BUTCHER",
        .displayName = "Butcher",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = butcherRecipes,
        .recipeCount = sizeof(butcherRecipes) / sizeof(butcherRecipes[0]),
        .passive = false
    },
    [WORKSHOP_COMPOST_PILE] = {
        .type = WORKSHOP_COMPOST_PILE,
        .name = "COMPOST_PILE",
        .displayName = "Compost Pile",
        .width = 2,
        .height = 1,
        .template = "XO",
        .recipes = compostPileRecipes,
        .recipeCount = sizeof(compostPileRecipes) / sizeof(compostPileRecipes[0]),
        .passive = true
    },
    [WORKSHOP_QUERN] = {
        .type = WORKSHOP_QUERN,
        .name = "QUERN",
        .displayName = "Quern",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = quernRecipes,
        .recipeCount = sizeof(quernRecipes) / sizeof(quernRecipes[0]),
        .passive = false
    },
    [WORKSHOP_LOOM] = {
        .type = WORKSHOP_LOOM,
        .name = "LOOM",
        .displayName = "Loom",
        .width = 2,
        .height = 1,
        .template = "XO",
        .recipes = loomRecipes,
        .recipeCount = sizeof(loomRecipes) / sizeof(loomRecipes[0]),
        .passive = false
    },
    [WORKSHOP_TANNING_RACK] = {
        .type = WORKSHOP_TANNING_RACK,
        .name = "TANNING_RACK",
        .displayName = "Tanning Rack",
        .width = 2,
        .height = 1,
        .template = "XO",
        .recipes = tanningRackRecipes,
        .recipeCount = sizeof(tanningRackRecipes) / sizeof(tanningRackRecipes[0]),
        .passive = true
    },
    [WORKSHOP_TAILOR] = {
        .type = WORKSHOP_TAILOR,
        .name = "TAILOR",
        .displayName = "Tailor",
        .width = 2,
        .height = 1,
        .template = "XO",
        .recipes = tailorRecipes,
        .recipeCount = sizeof(tailorRecipes) / sizeof(tailorRecipes[0]),
        .passive = false
    },
    [WORKSHOP_MUD_MIXER] = {
        .type = WORKSHOP_MUD_MIXER,
        .name = "MUD_MIXER",
        .displayName = "Mud Mixer",
        .width = 2,
        .height = 1,
        .template = "XO",
        .recipes = mudMixerRecipes,
        .recipeCount = sizeof(mudMixerRecipes) / sizeof(mudMixerRecipes[0]),
        .passive = false
    },
    [WORKSHOP_STOVE] = {
        .type = WORKSHOP_STOVE,
        .name = "STOVE",
        .displayName = "Stove",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = stoveRecipes,
        .recipeCount = sizeof(stoveRecipes) / sizeof(stoveRecipes[0]),
        .passive = false
    },
    [WORKSHOP_SMOKEHOUSE] = {
        .type = WORKSHOP_SMOKEHOUSE,
        .name = "SMOKEHOUSE",
        .displayName = "Smokehouse",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = smokehouseRecipes,
        .recipeCount = sizeof(smokehouseRecipes) / sizeof(smokehouseRecipes[0]),
        .passive = true   // semi-passive: lit, then it smokes by itself
    },
    [WORKSHOP_BREWING_VAT] = {
        .type = WORKSHOP_BREWING_VAT,
        .name = "BREWING_VAT",
        .displayName = "Brewing Vat",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = brewingVatRecipes,
        .recipeCount = sizeof(brewingVatRecipes) / sizeof(brewingVatRecipes[0]),
        .passive = true,   // semi-passive: started, then it brews by itself
        .passiveAllInputs = true
    },
    [WORKSHOP_KEG_TAP] = {
        .type = WORKSHOP_KEG_TAP,
        .name = "KEG_TAP",
        .displayName = "Keg Tap",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = kegTapRecipes,
        .recipeCount = sizeof(kegTapRecipes) / sizeof(kegTapRecipes[0]),
        .passive = true,   // pours by itself once the keg and the cups are on it
        .passiveAllInputs = true
    },
    [WORKSHOP_COUNTER] = {
        .type = WORKSHOP_COUNTER,
        .name = "COUNTER",
        .displayName = "Counter",
        .width = 1,
        .height = 1,
        .template = "X",
        .recipes = counterRecipes,
        .recipeCount = sizeof(counterRecipes) / sizeof(counterRecipes[0]),
        .passive = false,
        .capabilities = CAP_PREP_SURFACE
    },
};

// Compile-time check: ensure workshopDefs[] has an entry for every WorkshopType
_Static_assert(sizeof(workshopDefs) / sizeof(workshopDefs[0]) == WORKSHOP_TYPE_COUNT,
               "workshopDefs[] must have an entry for every WorkshopType");

static bool WorkshopHasInputForRecipe(Workshop* ws, const Recipe* recipe, int searchRadius) {
    if (searchRadius == 0) searchRadius = 100;  // Large default
    int bestDistSq = searchRadius * searchRadius;

    for (int i = 0; i < itemHighWaterMark; i++) {
        Item* item = &items[i];
        if (!item->active) continue;
        if (item->state == ITEM_IN_CONTAINER) continue;
        if (!RecipeInputMatches(recipe, item)) continue;
        if (item->reservedBy != -1) continue;
        if (item->unreachableCooldown > 0.0f) continue;
        if (!WorkshopTakesInputFrom(ws, i)) continue;
        int iz = (int)item->z;
        if (iz < ws->z - 1 || iz > ws->z + 1) continue;

        int itemTileX = (int)(item->x / CELL_SIZE);
        int itemTileY = (int)(item->y / CELL_SIZE);
        int dx = itemTileX - ws->x;
        int dy = itemTileY - ws->y;
        int distSq = dx * dx + dy * dy;
        if (distSq > bestDistSq) continue;

        return true;
    }

    // Check containers
    if (recipe->inputItemMatch != ITEM_MATCH_ANY_FUEL) {
        int containerIdx = -1;
        int found = FindItemInContainers(recipe->inputType, ws->z, ws->x, ws->y,
                                         searchRadius, -1, NULL, NULL, &containerIdx);
        if (found >= 0 && WorkshopTakesInputFrom(ws, found)) return true;
    }

    return false;
}

// Check if any unreserved fuel item (IF_FUEL flag) exists within search radius
// Helper: item is usable as fuel (has IF_FUEL flag OR is rotten)
static inline bool ItemIsFuelOrRotten(const Item* item) {
    return (ItemFlags(item->type) & IF_FUEL) || item->condition == CONDITION_ROTTEN;
}

static inline bool ItemIsCompostable(const Item* item) {
    // Rotten food items, leaves, grass, straw or manure
    if (item->condition == CONDITION_ROTTEN) return true;
    if (item->type == ITEM_LEAVES || item->type == ITEM_GRASS || item->type == ITEM_STRAW || item->type == ITEM_MANURE) return true;
    return false;
}

bool WorkshopHasFuelForRecipe(Workshop* ws, int searchRadius) {
    if (searchRadius == 0) searchRadius = 100;
    int bestDistSq = searchRadius * searchRadius;

    for (int i = 0; i < itemHighWaterMark; i++) {
        Item* item = &items[i];
        if (!item->active) continue;
        if (item->state == ITEM_IN_CONTAINER) continue;
        if (!ItemIsFuelOrRotten(item)) continue;
        if (item->reservedBy != -1) continue;
        if (item->unreachableCooldown > 0.0f) continue;
        int iz = (int)item->z;
        if (iz < ws->z - 1 || iz > ws->z + 1) continue;
        if (!TownWorkshopMayTake(ws->x, ws->y, ws->z, i)) continue;   // town: a woodshop's planks are its kegs and cups

        int itemTileX = (int)(item->x / CELL_SIZE);
        int itemTileY = (int)(item->y / CELL_SIZE);
        int dx = itemTileX - ws->x;
        int dy = itemTileY - ws->y;
        int distSq = dx * dx + dy * dy;
        if (distSq > bestDistSq) continue;

        return true;
    }

    // Check containers for fuel items
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) {
        if (!(ItemFlags(t) & IF_FUEL)) continue;
        int containerIdx = -1;
        if (FindItemInContainers(t, ws->z, ws->x, ws->y, searchRadius,
                                  -1, NULL, NULL, &containerIdx) >= 0) {
            return true;
        }
    }

    return false;
}

// Find nearest unreserved fuel item within search radius
int FindNearestFuelItem(Workshop* ws, int searchRadius) {
    if (searchRadius == 0) searchRadius = 100;
    int bestDistSq = searchRadius * searchRadius, bestPreferredDistSq = bestDistSq;
    int bestIdx = -1, bestPreferred = -1;
    int preferred = TownPreferredFuel(ws->x, ws->y, ws->z);

    for (int i = 0; i < itemHighWaterMark; i++) {
        Item* item = &items[i];
        if (!item->active) continue;
        if (item->state == ITEM_IN_CONTAINER) continue;
        if (!ItemIsFuelOrRotten(item)) continue;
        if (item->reservedBy != -1) continue;
        if (item->unreachableCooldown > 0.0f) continue;
        int iz = (int)item->z;
        if (iz < ws->z - 1 || iz > ws->z + 1) continue;
        if (!TownWorkshopMayTake(ws->x, ws->y, ws->z, i)) continue;   // town: a woodshop's planks are its kegs and cups

        int itemTileX = (int)(item->x / CELL_SIZE);
        int itemTileY = (int)(item->y / CELL_SIZE);
        int dx = itemTileX - ws->x;
        int dy = itemTileY - ws->y;
        int distSq = dx * dx + dy * dy;
        if (preferred != ITEM_NONE && item->type == preferred && distSq <= bestPreferredDistSq) {
            bestPreferredDistSq = distSq;
            bestPreferred = i;
        }
        if (distSq > bestDistSq) continue;

        bestDistSq = distSq;
        bestIdx = i;
    }
    if (bestPreferred >= 0) return bestPreferred;

    // Check containers for fuel items
    if (bestIdx < 0) {
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) {
            if (!(ItemFlags(t) & IF_FUEL)) continue;
            int containerIdx = -1;
            int found = FindItemInContainers(t, ws->z, ws->x, ws->y, searchRadius,
                                              -1, NULL, NULL, &containerIdx);
            if (found >= 0) {
                bestIdx = found;
                break;
            }
        }
    }

    return bestIdx;
}

bool WorkshopTakesInputFrom(const Workshop* ws, int itemIdx) {
    if (!TownWorkshopMayTake(ws->x, ws->y, ws->z, itemIdx)) return false;   // town: a pasture's hay is the herd's
    if (ws->linkedInputCount <= 0) return true;
    if (itemIdx < 0 || itemIdx >= MAX_ITEMS || !items[itemIdx].active) return false;
    int root = itemIdx;
    for (int depth = 0; depth < 16 && items[root].containedIn >= 0; depth++) root = items[root].containedIn;
    const Item* it = &items[root];
    if (it->state != ITEM_IN_STOCKPILE) return false;
    int sp = -1;
    if (!IsPositionInStockpile(it->x, it->y, (int)it->z, &sp) || sp < 0) return false;
    for (int i = 0; i < ws->linkedInputCount; i++)
        if (ws->linkedInputStockpiles[i] == sp) return true;
    return false;
}

bool RecipeInputMatches(const Recipe* recipe, const Item* item) {
    if (!recipe || !item) return false;

    // Check item type matching
    if (recipe->inputItemMatch == ITEM_MATCH_ANY_FUEL) {
        // Match any item with IF_FUEL flag or rotten condition
        if (!ItemIsFuelOrRotten(item)) return false;
    } else if (recipe->inputItemMatch == ITEM_MATCH_ANY_COMPOSTABLE) {
        // Match rotten food, leaves, or grass
        if (!ItemIsCompostable(item)) return false;
    } else {
        // Exact item type match (default)
        if (item->type != recipe->inputType) return false;
    }

    if (recipe->inputMaterialMatch == MAT_MATCH_ANY) return true;

    MaterialType mat = (MaterialType)item->material;
    if (mat == MAT_NONE) {
        mat = (MaterialType)DefaultMaterialForItemType(item->type);
    }

    switch (recipe->inputMaterialMatch) {
        case MAT_MATCH_EXACT:
            return mat == recipe->inputMaterial;
        case MAT_MATCH_WOOD:
            return IsWoodMaterial(mat);
        case MAT_MATCH_STONE:
            return IsStoneMaterial(mat);
        case MAT_MATCH_METAL:
            return IsMetalMaterial(mat);
        case MAT_MATCH_ANY:
        default:
            return true;
    }
}

int PassiveInputSlots(const Workshop* ws) {
    return workshopDefs[ws->type].passiveAllInputs ? 3 : 1;
}

int RecipeSlotCount(const Recipe* recipe, int slot) {
    if (slot == 0) return recipe->inputCount;
    if (slot == 1) return recipe->inputType2 != ITEM_NONE ? recipe->inputCount2 : 0;
    return recipe->inputType3 != ITEM_NONE ? recipe->inputCount3 : 0;
}

bool RecipeSlotMatches(const Recipe* recipe, int slot, const Item* item) {
    if (slot == 0) return RecipeInputMatches(recipe, item);
    ItemType t = slot == 1 ? recipe->inputType2 : recipe->inputType3;
    return t != ITEM_NONE && item->type == t;
}

int WorkshopSlotUnitsOnTile(const Workshop* ws, const Recipe* recipe, int slot) {
    int n = 0;
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* item = &items[i];
        if (!item->active || item->state != ITEM_ON_GROUND || (int)item->z != ws->z) continue;
        if ((int)(item->x / CELL_SIZE) != ws->workTileX || (int)(item->y / CELL_SIZE) != ws->workTileY) continue;
        if (RecipeSlotMatches(recipe, slot, item)) n += item->stackCount;
    }
    return n;
}

bool WorkshopHasPassiveInputs(const Workshop* ws, const Recipe* recipe) {
    for (int slot = 0; slot < PassiveInputSlots(ws); slot++) {
        int want = RecipeSlotCount(recipe, slot);
        if (want > 0 && WorkshopSlotUnitsOnTile(ws, recipe, slot) < want) return false;
    }
    return true;
}

// A craft left part done when its crafter was called away (not saved: a load starts it again)
static float workshopPartialProgress[MAX_WORKSHOPS];
static short workshopPartialBill[MAX_WORKSHOPS];     // -1 none
static short workshopPartialRecipe[MAX_WORKSHOPS];

static void WorkshopForgetPartialCraft(int ws) {
    workshopPartialBill[ws] = -1;
    workshopPartialRecipe[ws] = -1;
    workshopPartialProgress[ws] = 0.0f;
}

void WorkshopForgetPartialCrafts(void) {
    for (int i = 0; i < MAX_WORKSHOPS; i++) WorkshopForgetPartialCraft(i);
}

void WorkshopKeepPartialCraft(int ws, int billIdx, int recipeIdx, float progress) {
    if (ws < 0 || ws >= MAX_WORKSHOPS || progress <= 0.0f) return;
    workshopPartialBill[ws] = (short)billIdx;
    workshopPartialRecipe[ws] = (short)recipeIdx;
    workshopPartialProgress[ws] = progress < 1.0f ? progress : 0.99f;
}

float WorkshopTakePartialCraft(int ws, int billIdx, int recipeIdx) {
    if (ws < 0 || ws >= MAX_WORKSHOPS || workshopPartialBill[ws] != billIdx || workshopPartialRecipe[ws] != recipeIdx) return 0.0f;
    float p = workshopPartialProgress[ws];
    WorkshopForgetPartialCraft(ws);
    return p;
}

void ClearWorkshops(void) {
    for (int i = 0; i < MAX_WORKSHOPS; i++) {
        WorkshopForgetPartialCraft(i);
        workshops[i].active = false;
        workshops[i].assignedCrafter = -1;
        workshops[i].billCount = 0;
        workshops[i].linkedInputCount = 0;
        workshops[i].visualState = WORKSHOP_VISUAL_NO_WORKER;
        workshops[i].inputStarvationTime = 0.0f;
        workshops[i].outputBlockedTime = 0.0f;
        workshops[i].lastWorkTime = 0.0f;
        workshops[i].passiveProgress = 0.0f;
        workshops[i].passiveBillIdx = -1;
        workshops[i].passiveReady = false;
        workshops[i].markedForDeconstruct = false;
        workshops[i].assignedDeconstructor = -1;
    }
    workshopCount = 0;
}

int CreateWorkshop(int x, int y, int z, WorkshopType type) {
    for (int i = 0; i < MAX_WORKSHOPS; i++) {
        if (!workshops[i].active) {
            Workshop* ws = &workshops[i];
            ws->x = x;
            ws->y = y;
            ws->z = z;
            ws->type = type;
            ws->active = true;
            WorkshopForgetPartialCraft(i);
            ws->assignedCrafter = -1;
            ws->billCount = 0;
            ws->linkedInputCount = 0;
            ws->visualState = WORKSHOP_VISUAL_NO_WORKER;
            ws->inputStarvationTime = 0.0f;
            ws->outputBlockedTime = 0.0f;
            ws->lastWorkTime = 0.0f;
            ws->passiveProgress = 0.0f;
            ws->passiveBillIdx = -1;
            ws->passiveReady = false;
            ws->markedForDeconstruct = false;
            ws->assignedDeconstructor = -1;
            
            // Get footprint from workshop definition
            ws->width = workshopDefs[type].width;
            ws->height = workshopDefs[type].height;
            
            // Copy template and find special tiles
            const char* tmpl = workshopDefs[type].template;
            ws->workTileX = x;
            ws->workTileY = y;
            ws->outputTileX = x;
            ws->outputTileY = y;
            ws->fuelTileX = -1;
            ws->fuelTileY = -1;
            
            // First pass: copy template and set blocking flags
            for (int ty = 0; ty < ws->height; ty++) {
                for (int tx = 0; tx < ws->width; tx++) {
                    int idx = ty * ws->width + tx;
                    char c = tmpl[idx];
                    ws->template[idx] = c;
                    
                    if (c == WT_WORK) {
                        ws->workTileX = x + tx;
                        ws->workTileY = y + ty;
                    } else if (c == WT_OUTPUT) {
                        ws->outputTileX = x + tx;
                        ws->outputTileY = y + ty;
                    } else if (c == WT_FUEL) {
                        ws->fuelTileX = x + tx;
                        ws->fuelTileY = y + ty;
                    }
                    
                    // Set blocking flag for machinery tiles
                    // (a footprint may stick out past the map edge; those tiles don't exist)
                    if (c == WT_BLOCK && x + tx < gridWidth && y + ty < gridHeight) {
                        SET_CELL_FLAG(x + tx, y + ty, z, CELL_FLAG_WORKSHOP_BLOCK);
                    }
                }
            }
            
            // Second pass: push movers out, invalidate paths, mark HPA* chunks dirty
            // Done separately so movers aren't pushed into tiles that will be blocked
            for (int ty = 0; ty < ws->height; ty++) {
                for (int tx = 0; tx < ws->width; tx++) {
                    if (ws->template[ty * ws->width + tx] == WT_BLOCK) {
                        PushMoversOutOfCell(x + tx, y + ty, z);
                        InvalidatePathsThroughCell(x + tx, y + ty, z);
                        MarkChunkDirty(x + tx, y + ty, z);  // Update HPA* graph
                    }
                }
            }
            
            // Write workshop capabilities to capabilityGrid
            if (workshopDefs[type].capabilities) {
                SetCapability(ws->workTileX, ws->workTileY, z, workshopDefs[type].capabilities);
            }
            // A fire workshop is a heat provider at its fuel tile (while it burns: HeatLevelAt)
            if (WorkshopHeatLevel(type) > 0 && ws->fuelTileX >= 0) SetCapability(ws->fuelTileX, ws->fuelTileY, z, CAP_HEAT);

            workshopCount++;
            return i;
        }
    }
    return -1;
}

void DeleteWorkshop(int index) {
    if (index >= 0 && index < MAX_WORKSHOPS && workshops[index].active) {
        Workshop* ws = &workshops[index];
        
        // Cancel all jobs targeting this workshop (craft, deliver, ignite, deconstruct)
        for (int ji = activeJobCount - 1; ji >= 0; ji--) {
            Job* j = &jobs[activeJobList[ji]];
            if (j->targetWorkshop == index && j->assignedMover >= 0) {
                CancelJob(&movers[j->assignedMover], j->assignedMover);
            }
        }
        
        // Clear blocking flags for machinery tiles and mark HPA* chunks dirty
        for (int ty = 0; ty < ws->height; ty++) {
            for (int tx = 0; tx < ws->width; tx++) {
                if (ws->template[ty * ws->width + tx] == WT_BLOCK) {
                    CLEAR_CELL_FLAG(ws->x + tx, ws->y + ty, ws->z, CELL_FLAG_WORKSHOP_BLOCK);
                    MarkChunkDirty(ws->x + tx, ws->y + ty, ws->z);  // Update HPA* graph
                }
            }
        }
        
        // Remove fire light if workshop was burning
        if (ws->fuelTileX >= 0) {
            RemoveLightSource(ws->fuelTileX, ws->fuelTileY, ws->z);
        }

        // Clear workshop capabilities from capabilityGrid
        if (workshopDefs[ws->type].capabilities) {
            ClearCapability(ws->workTileX, ws->workTileY, ws->z);
        }
        if (WorkshopHeatLevel(ws->type) > 0 && ws->fuelTileX >= 0) CAPABILITY(ws->fuelTileX, ws->fuelTileY, ws->z) &= ~CAP_HEAT;

        ws->active = false;
        WorkshopForgetPartialCraft(index);
        workshopCount--;
        InvalidateRooms();
    }
}

const Recipe* GetRecipesForWorkshop(WorkshopType type, int* outCount) {
    if (type < 0 || type >= WORKSHOP_TYPE_COUNT) {
        *outCount = 0;
        return NULL;
    }

    *outCount = workshopDefs[type].recipeCount;
    return workshopDefs[type].recipes;
}

int AddBill(int workshopIdx, int recipeIdx, BillMode mode, int targetCount) {
    if (workshopIdx < 0 || workshopIdx >= MAX_WORKSHOPS) return -1;
    Workshop* ws = &workshops[workshopIdx];
    if (!ws->active) return -1;
    if (ws->billCount >= MAX_BILLS_PER_WORKSHOP) return -1;
    
    int idx = ws->billCount;
    Bill* bill = &ws->bills[idx];
    bill->recipeIdx = recipeIdx;
    bill->mode = mode;
    bill->targetCount = targetCount;
    bill->completedCount = 0;
    bill->ingredientSearchRadius = 0;  // unlimited by default
    bill->suspended = false;
    
    ws->billCount++;
    return idx;
}

void RemoveBill(int workshopIdx, int billIdx) {
    if (workshopIdx < 0 || workshopIdx >= MAX_WORKSHOPS) return;
    Workshop* ws = &workshops[workshopIdx];
    if (!ws->active) return;
    if (billIdx < 0 || billIdx >= ws->billCount) return;
    if (workshopPartialBill[workshopIdx] >= billIdx) WorkshopForgetPartialCraft(workshopIdx);   // its bill goes or moves

    // Cancel any craft jobs targeting this bill or bills after it
    // (bills after it will shift down, invalidating their indices)
    for (int i = 0; i < activeJobCount; i++) {
        int jobId = activeJobList[i];
        Job* job = &jobs[jobId];
        if (!job->active) continue;
        if (job->type != JOBTYPE_CRAFT) continue;
        if (job->targetWorkshop != workshopIdx) continue;
        if (job->targetBillIdx >= billIdx) {
            // This job targets the removed bill or a bill that will shift
            // Cancel it to avoid recipe mismatch
            int moverIdx = job->assignedMover;
            if (moverIdx >= 0 && moverIdx < moverCount && movers[moverIdx].active) {
                CancelJob(&movers[moverIdx], moverIdx);
            }
        }
    }
    
    // Shift remaining bills down
    for (int i = billIdx; i < ws->billCount - 1; i++) {
        ws->bills[i] = ws->bills[i + 1];
    }
    ws->billCount--;
}

void SuspendBill(int workshopIdx, int billIdx, bool suspended) {
    if (workshopIdx < 0 || workshopIdx >= MAX_WORKSHOPS) return;
    Workshop* ws = &workshops[workshopIdx];
    if (!ws->active) return;
    if (billIdx < 0 || billIdx >= ws->billCount) return;
    
    ws->bills[billIdx].suspended = suspended;
}

// Count items of a type in all stockpiles
int CountItemsInStockpiles(ItemType type) {
    int count = 0;
    for (int s = 0; s < stockpileHighWater; s++) {
        Stockpile* sp = &stockpiles[s];
        if (!sp->active) continue;
        
        for (int sy = 0; sy < sp->height; sy++) {
            for (int sx = 0; sx < sp->width; sx++) {
                int slotIdx = sy * sp->width + sx;
                if (sp->slotTypes[slotIdx] == type) {
                    count += sp->slotCounts[slotIdx];
                }
            }
        }
    }
    return count;
}

// Units of a type lying on a workshop's output tile (made, not yet carried away). Through the item
// grid when it is built (every tick in the game), else a scan (tests).
static int WorkshopOutputLying(const Workshop* ws, ItemType type) {
    int n = 0, x = ws->outputTileX, y = ws->outputTileY, z = ws->z;
    if (itemGrid.cellFirst && x >= 0 && x < itemGrid.gridW && y >= 0 && y < itemGrid.gridH && z >= 0 && z < itemGrid.gridD) {
        int start, end;
        ItemGridCellRange(z * (itemGrid.gridW * itemGrid.gridH) + y * itemGrid.gridW + x, &start, &end);
        for (int t = start; t < end; t++) {
            const Item* it = &items[itemGrid.itemIndices[t]];
            if (it->active && it->state == ITEM_ON_GROUND && it->type == type) n += it->stackCount;
        }
        return n;
    }
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* it = &items[i];
        if (!it->active || it->state != ITEM_ON_GROUND || it->type != type || (int)it->z != z) continue;
        if ((int)(it->x / CELL_SIZE) == x && (int)(it->y / CELL_SIZE) == y) n += it->stackCount;
    }
    return n;
}

bool ShouldBillRun(Workshop* ws, Bill* bill) {
    int recipeCount;
    const Recipe* recipes = GetRecipesForWorkshop(ws->type, &recipeCount);
    if (bill->recipeIdx < 0 || bill->recipeIdx >= recipeCount) return false;
    const Recipe* recipe = &recipes[bill->recipeIdx];

    // Check proximity requirement — recipe needs nearby furniture capability
    if (recipe->requiredNearbyCapability) {
        int radius = recipe->proximityRadius > 0 ? recipe->proximityRadius : 8;
        if (!HasNearbyCapability(ws->workTileX, ws->workTileY, ws->z,
                                 recipe->requiredNearbyCapability, radius)) {
            return false;
        }
    }

    switch (bill->mode) {
        case BILL_DO_X_TIMES:
            return bill->completedCount < bill->targetCount;

        case BILL_DO_UNTIL_X: {
            // Stored, plus what was made here and still lies on the output tile: with nobody free
            // to carry it away the crafter kept making (a dairy: 36 wedges on its floor, the bill
            // counting the empty shelf). Stopped, the crafter is free to put them away.
            int currentCount = CountItemsInStockpiles(recipe->outputType) + WorkshopOutputLying(ws, recipe->outputType);
            return currentCount < bill->targetCount;
        }

        case BILL_DO_FOREVER:
            return true;
    }
    return false;
}

int FindWorkshopAt(int tileX, int tileY, int z) {
    for (int i = 0; i < MAX_WORKSHOPS; i++) {
        Workshop* ws = &workshops[i];
        if (!ws->active) continue;
        if (ws->z != z) continue;
        
        if (tileX >= ws->x && tileX < ws->x + ws->width &&
            tileY >= ws->y && tileY < ws->y + ws->height) {
            return i;
        }
    }
    return -1;
}

bool IsWorkshopTile(int tileX, int tileY, int z) {
    return FindWorkshopAt(tileX, tileY, z) >= 0;
}

char GetWorkshopTileAt(int wsIdx, int tileX, int tileY) {
    if (wsIdx < 0 || wsIdx >= MAX_WORKSHOPS) return '.';
    Workshop* ws = &workshops[wsIdx];
    if (!ws->active) return '.';
    
    int localX = tileX - ws->x;
    int localY = tileY - ws->y;
    
    if (localX < 0 || localX >= ws->width || localY < 0 || localY >= ws->height) {
        return '.';
    }
    
    return ws->template[localY * ws->width + localX];
}

bool IsWorkshopBlocking(int tileX, int tileY, int z) {
    if (tileX < 0 || tileX >= gridWidth || tileY < 0 || tileY >= gridHeight || z < 0 || z >= gridDepth) 
        return false;
    return HAS_CELL_FLAG(tileX, tileY, z, CELL_FLAG_WORKSHOP_BLOCK);
}

bool IsPassiveWorkshopWorkTile(int tileX, int tileY, int z) {
    for (int w = 0; w < MAX_WORKSHOPS; w++) {
        Workshop* ws = &workshops[w];
        if (!ws->active) continue;
        if (!workshopDefs[ws->type].passive) continue;
        if (ws->z != z) continue;
        if (ws->workTileX != tileX || ws->workTileY != tileY) continue;
        
        // Protect if workshop is currently burning (passiveReady)
        if (ws->passiveReady) return true;
        
        // Protect if workshop has a runnable bill (waiting for delivery/ignition)
        for (int b = 0; b < ws->billCount; b++) {
            if (ShouldBillRun(ws, &ws->bills[b])) return true;
        }
    }
    return false;
}

// An input of this bill's recipe (the slots the workshop takes: PassiveInputSlots)
static bool PassiveBillTakes(const Workshop* ws, const Bill* bill, const Item* item) {
    int rc;
    const Recipe* recipes = GetRecipesForWorkshop(ws->type, &rc);
    if (bill->recipeIdx < 0 || bill->recipeIdx >= rc) return false;
    for (int slot = 0; slot < PassiveInputSlots(ws); slot++)
        if (RecipeSlotMatches(&recipes[bill->recipeIdx], slot, item)) return true;
    return false;
}

bool PassiveWorkshopHoldsItem(int itemIdx) {
    if (itemIdx < 0 || itemIdx >= MAX_ITEMS || !items[itemIdx].active) return false;
    const Item* item = &items[itemIdx];
    int tx = (int)(item->x / CELL_SIZE), ty = (int)(item->y / CELL_SIZE), tz = (int)item->z;
    for (int w = 0; w < MAX_WORKSHOPS; w++) {
        const Workshop* ws = &workshops[w];
        if (!ws->active || !workshopDefs[ws->type].passive) continue;
        if (ws->z != tz || ws->workTileX != tx || ws->workTileY != ty) continue;
        if (ws->passiveReady) {   // on the go: what its batch is made of
            if (ws->passiveBillIdx < 0 || ws->passiveBillIdx >= ws->billCount) return true;
            if (PassiveBillTakes(ws, &ws->bills[ws->passiveBillIdx], item)) return true;
            continue;
        }
        for (int b = 0; b < ws->billCount; b++) {
            const Bill* bill = &ws->bills[b];
            if (!bill->suspended && ShouldBillRun((Workshop*)ws, (Bill*)bill) && PassiveBillTakes(ws, bill, item)) return true;
        }
    }
    return false;
}

void PassiveWorkshopsTick(float dt) {
    for (int w = 0; w < MAX_WORKSHOPS; w++) {
        Workshop* ws = &workshops[w];
        if (!ws->active) continue;
        if (!workshopDefs[ws->type].passive) continue;

        // Auto-resume bills suspended due to no storage
        {
            int rc;
            const Recipe* recipes = GetRecipesForWorkshop(ws->type, &rc);
            for (int b = 0; b < ws->billCount; b++) {
                Bill* bill = &ws->bills[b];
                if (!bill->suspended || !bill->suspendedNoStorage) continue;
                if (bill->recipeIdx < 0 || bill->recipeIdx >= rc) continue;
                const Recipe* recipe = &recipes[bill->recipeIdx];
                uint8_t mat = DefaultMaterialForItemType(recipe->inputType);
                int outSlotX, outSlotY;
                if (FindStockpileForItem(recipe->outputType, mat, &outSlotX, &outSlotY) >= 0) {
                    if (recipe->outputType2 == ITEM_NONE ||
                        FindStockpileForItem(recipe->outputType2, mat, &outSlotX, &outSlotY) >= 0) {
                        bill->suspended = false;
                        bill->suspendedNoStorage = false;
                    }
                }
            }
        }

        // Find first runnable bill
        int activeBillIdx = -1;
        for (int b = 0; b < ws->billCount; b++) {
            Bill* bill = &ws->bills[b];
            if (bill->suspended) continue;
            if (!ShouldBillRun(ws, bill)) continue;
            activeBillIdx = b;
            break;
        }

        if (activeBillIdx < 0) {
            ws->passiveProgress = 0.0f;
            ws->passiveBillIdx = -1;
            // If no runnable bill but workshop is marked ready, clear it
            if (ws->passiveReady) {
                ws->passiveReady = false;
                ws->assignedCrafter = -1;
            }
            continue;
        }

        // If bill changed, reset progress
        if (ws->passiveBillIdx != activeBillIdx) {
            ws->passiveProgress = 0.0f;
            ws->passiveBillIdx = activeBillIdx;
        }

        Bill* bill = &ws->bills[activeBillIdx];
        int recipeCount;
        const Recipe* recipes = GetRecipesForWorkshop(ws->type, &recipeCount);
        if (bill->recipeIdx < 0 || bill->recipeIdx >= recipeCount) continue;
        const Recipe* recipe = &recipes[bill->recipeIdx];

        // Check: are required input units present on the work tile?
        int inputCount = 0;
        for (int i = 0; i < itemHighWaterMark; i++) {
            Item* item = &items[i];
            if (!item->active) continue;
            if (item->state != ITEM_ON_GROUND) continue;
            int tileX = (int)(item->x / CELL_SIZE);
            int tileY = (int)(item->y / CELL_SIZE);
            if (tileX != ws->workTileX || tileY != ws->workTileY) continue;
            if ((int)item->z != ws->z) continue;
            if (!RecipeInputMatches(recipe, item)) continue;
            inputCount += item->stackCount;
            if (inputCount >= recipe->inputCount) break;
        }
        if (inputCount >= recipe->inputCount && PassiveInputSlots(ws) > 1 && !WorkshopHasPassiveInputs(ws, recipe))
            inputCount = 0;   // the second or third input isn't all there yet

        if (inputCount < recipe->inputCount) {
            // Not enough input — stall (don't reset progress)
            // But if we're at 0% and passiveReady, the inputs vanished after ignition
            // Reset so the workshop can be re-ignited and re-delivered
            if (ws->passiveProgress == 0.0f && ws->passiveReady) {
                ws->passiveReady = false;
                ws->assignedCrafter = -1;
                if (ws->fuelTileX >= 0) {
                    RemoveLightSource(ws->fuelTileX, ws->fuelTileY, ws->z);
                }
            }
            continue;
        }

        // Semi-passive gate: if recipe needs active crafter work, wait until passiveReady
        if (recipe->workRequired > 0 && !ws->passiveReady) {
            continue;  // Waiting for crafter to ignite/activate
        }

        // Advance timer using passive work duration
        ws->passiveProgress += dt / GameHoursToGameSeconds(recipe->passiveWorkRequired);

        // Emit smoke and light while passively burning
        if (ws->fuelTileX >= 0) {
            if (GetRandomValue(0, 3) == 0) {
                AddSmoke(ws->fuelTileX, ws->fuelTileY, ws->z, 3);
            }
            AddLightSource(ws->fuelTileX, ws->fuelTileY, ws->z, 255, 140, 50, 8);
            ApplyFireHeat(ws->fuelTileX, ws->fuelTileY, ws->z, 5);
        }

        if (ws->passiveProgress >= 1.0f) {
            // Consume input(s), accounting for stacked items
            int remaining = recipe->inputCount;
            MaterialType inputMat = MAT_NONE;
            for (int i = 0; i < itemHighWaterMark && remaining > 0; i++) {
                Item* item = &items[i];
                if (!item->active) continue;
                if (item->state != ITEM_ON_GROUND) continue;
                int tileX = (int)(item->x / CELL_SIZE);
                int tileY = (int)(item->y / CELL_SIZE);
                if (tileX != ws->workTileX || tileY != ws->workTileY) continue;
                if ((int)item->z != ws->z) continue;
                if (!RecipeInputMatches(recipe, item)) continue;
                if (inputMat == MAT_NONE) {
                    inputMat = (MaterialType)item->material;
                    if (inputMat == MAT_NONE) inputMat = (MaterialType)DefaultMaterialForItemType(item->type);
                }
                if (item->stackCount <= remaining) {
                    // Consume entire stack
                    remaining -= item->stackCount;
                    DeleteItem(i);
                } else {
                    // Consume partial stack — split off remainder
                    SplitStack(i, item->stackCount - remaining);
                    remaining = 0;
                    DeleteItem(i);
                }
            }
            for (int slot = 1; slot < PassiveInputSlots(ws); slot++) {
                int left = RecipeSlotCount(recipe, slot);
                for (int i = 0; i < itemHighWaterMark && left > 0; i++) {
                    Item* item = &items[i];
                    if (!item->active || item->state != ITEM_ON_GROUND || (int)item->z != ws->z) continue;
                    if ((int)(item->x / CELL_SIZE) != ws->workTileX || (int)(item->y / CELL_SIZE) != ws->workTileY) continue;
                    if (!RecipeSlotMatches(recipe, slot, item)) continue;
                    if (item->stackCount <= left) { left -= item->stackCount; DeleteItem(i); }
                    else { SplitStack(i, item->stackCount - left); left = 0; DeleteItem(i); }
                }
            }

            // Spawn output(s) at output tile
            float outX = ws->outputTileX * CELL_SIZE + CELL_SIZE * 0.5f;
            float outY = ws->outputTileY * CELL_SIZE + CELL_SIZE * 0.5f;
            {
                uint8_t outMat;
                if (ItemTypeUsesMaterialName(recipe->outputType) && inputMat != MAT_NONE) {
                    outMat = (uint8_t)inputMat;
                } else {
                    outMat = DefaultMaterialForItemType(recipe->outputType);
                }
                int outIdx = SpawnItemWithMaterial(outX, outY, (float)ws->z, recipe->outputType, outMat);
                if (outIdx >= 0) {
                    items[outIdx].stackCount = recipe->outputCount;
                    // Hot food from passive heat-source workshops (campfire, etc.)
                    if (ws->fuelTileX >= 0 || ws->type == WORKSHOP_STOVE || ws->type == WORKSHOP_HEARTH ||
                        ws->type == WORKSHOP_CAMPFIRE || ws->type == WORKSHOP_GROUND_FIRE) {
                        if (ItemIsEdible(recipe->outputType) || ItemIsDrinkable(recipe->outputType)) {
                            items[outIdx].temperature = 80.0f;
                        }
                    }
                }
            }
            if (recipe->outputType2 != ITEM_NONE && !(recipe->outputType2 == ITEM_EMPTY_KEG && KegWearsOut())) {
                uint8_t outMat2;
                if (ItemTypeUsesMaterialName(recipe->outputType2) && inputMat != MAT_NONE) {
                    outMat2 = (uint8_t)inputMat;
                } else {
                    outMat2 = DefaultMaterialForItemType(recipe->outputType2);
                }
                int outIdx2 = SpawnItemWithMaterial(outX, outY, (float)ws->z, recipe->outputType2, outMat2);
                if (outIdx2 >= 0) items[outIdx2].stackCount = recipe->outputCount2;
            }

            // Remove fire light
            if (ws->fuelTileX >= 0) {
                RemoveLightSource(ws->fuelTileX, ws->fuelTileY, ws->z);
            }

            // Auto-suspend bill if output storage is now full
            {
                int outSlotX, outSlotY;
                uint8_t outMat = (inputMat != MAT_NONE) ? (uint8_t)inputMat
                    : DefaultMaterialForItemType(recipe->outputType);
                if (FindStockpileForItem(recipe->outputType, outMat, &outSlotX, &outSlotY) < 0 ||
                    (recipe->outputType2 != ITEM_NONE &&
                     FindStockpileForItem(recipe->outputType2, outMat, &outSlotX, &outSlotY) < 0)) {
                    bill->suspended = true;
                    bill->suspendedNoStorage = true;
                }
            }

            // Update bill and reset state
            bill->completedCount++;
            ws->passiveProgress = 0.0f;
            ws->passiveBillIdx = -1;  // Re-evaluate next tick
            ws->passiveReady = false; // Needs re-ignition for semi-passive
            ws->assignedCrafter = -1; // Clear assigned crafter so workshop can be re-ignited
        }
    }
}

void UpdateWorkshopDiagnostics(float dt) {
    for (int w = 0; w < MAX_WORKSHOPS; w++) {
        Workshop* ws = &workshops[w];
        if (!ws->active) continue;

        bool isWorking = false;
        if (ws->assignedCrafter >= 0 && ws->assignedCrafter < moverCount) {
            Mover* m = &movers[ws->assignedCrafter];
            if (m->active && m->currentJobId >= 0) {
                Job* job = GetJob(m->currentJobId);
                if (job && job->type == JOBTYPE_CRAFT && job->targetWorkshop == w) {
                    isWorking = true;
                }
            }
        }

        bool anyRunnable = false;
        bool anyOutputSpace = false;
        bool anyInput = false;

        int recipeCount;
        const Recipe* recipes = GetRecipesForWorkshop(ws->type, &recipeCount);

        for (int b = 0; b < ws->billCount; b++) {
            Bill* bill = &ws->bills[b];
            if (bill->suspended) {
                if (bill->suspendedNoStorage) {
                    anyRunnable = true;
                }
                continue;
            }
            if (!ShouldBillRun(ws, bill)) continue;

            if (bill->recipeIdx < 0 || bill->recipeIdx >= recipeCount) continue;
            const Recipe* recipe = &recipes[bill->recipeIdx];

            anyRunnable = true;

            // Check if input exists first
            bool hasInput = WorkshopHasInputForRecipe(ws, recipe, bill->ingredientSearchRadius);
            
            // Check output storage - if input exists, use actual material; otherwise check generically
            bool hasStorage = false;
            if (hasInput) {
                // Check storage with actual input material
                for (int i = 0; i < itemHighWaterMark; i++) {
                    if (!items[i].active) continue;
                    if (!RecipeInputMatches(recipe, &items[i])) continue;
                    if (items[i].reservedBy != -1) continue;
                    if ((int)items[i].z != ws->z) continue;
                    uint8_t mat = items[i].material;
                    if (mat == MAT_NONE) mat = DefaultMaterialForItemType(items[i].type);
                    int outSlotX, outSlotY;
                    if (FindStockpileForItem(recipe->outputType, mat, &outSlotX, &outSlotY) >= 0) {
                        if (recipe->outputType2 == ITEM_NONE ||
                            FindStockpileForItem(recipe->outputType2, mat, &outSlotX, &outSlotY) >= 0) {
                            hasStorage = true;
                            break;
                        }
                    }
                }
            } else {
                // No input exists - check if ANY stockpile could accept output (assume default material)
                uint8_t defaultMat = DefaultMaterialForItemType(recipe->inputType);
                int outSlotX, outSlotY;
                if (FindStockpileForItem(recipe->outputType, defaultMat, &outSlotX, &outSlotY) >= 0) {
                    if (recipe->outputType2 == ITEM_NONE ||
                        FindStockpileForItem(recipe->outputType2, defaultMat, &outSlotX, &outSlotY) >= 0) {
                        hasStorage = true;
                    }
                }
            }
            
            if (hasStorage) {
                anyOutputSpace = true;
            }
            
            if (hasInput) {
                anyInput = true;
                if (hasStorage) break;  // Only break if both conditions met
            }
        }

        bool outputBlocked = anyRunnable && !anyOutputSpace;
        bool inputMissing = anyOutputSpace && !anyInput;

        if (outputBlocked) ws->outputBlockedTime += dt;
        else ws->outputBlockedTime = 0.0f;

        if (inputMissing) ws->inputStarvationTime += dt;
        else ws->inputStarvationTime = 0.0f;

        if (isWorking) ws->visualState = WORKSHOP_VISUAL_WORKING;
        else if (outputBlocked) ws->visualState = WORKSHOP_VISUAL_OUTPUT_FULL;
        else if (inputMissing) ws->visualState = WORKSHOP_VISUAL_INPUT_EMPTY;
        else ws->visualState = WORKSHOP_VISUAL_NO_WORKER;
    }
}

// =============================================================================
// STOCKPILE LINKING
// =============================================================================

// Link stockpile to workshop (adds to next available slot)
bool LinkStockpileToWorkshop(int workshopIdx, int stockpileIdx) {
    if (workshopIdx < 0 || workshopIdx >= workshopCount) return false;
    if (stockpileIdx < 0 || stockpileIdx >= MAX_STOCKPILES || !stockpiles[stockpileIdx].active) return false;
    
    Workshop* ws = &workshops[workshopIdx];
    
    // Check if slot available
    if (ws->linkedInputCount >= MAX_LINKED_STOCKPILES) {
        return false;  // All slots full
    }
    
    // Check if stockpile already linked
    for (int i = 0; i < ws->linkedInputCount; i++) {
        if (ws->linkedInputStockpiles[i] == stockpileIdx) {
            return false;  // Already linked
        }
    }
    
    // Add to next slot
    ws->linkedInputStockpiles[ws->linkedInputCount] = stockpileIdx;
    ws->linkedInputCount++;
    return true;
}

// Unlink specific stockpile from workshop (by stockpile index)
bool UnlinkStockpile(int workshopIdx, int stockpileIdx) {
    if (workshopIdx < 0 || workshopIdx >= workshopCount) return false;
    
    Workshop* ws = &workshops[workshopIdx];
    
    // Find stockpile in linked list
    for (int i = 0; i < ws->linkedInputCount; i++) {
        if (ws->linkedInputStockpiles[i] == stockpileIdx) {
            UnlinkStockpileSlot(workshopIdx, i);
            return true;
        }
    }
    
    return false;  // Not linked
}

// Unlink stockpile by slot index (shifts remaining down)
void UnlinkStockpileSlot(int workshopIdx, int slotIdx) {
    if (workshopIdx < 0 || workshopIdx >= workshopCount) return;
    
    Workshop* ws = &workshops[workshopIdx];
    
    if (slotIdx < 0 || slotIdx >= ws->linkedInputCount) return;
    
    // Shift remaining links down
    for (int i = slotIdx; i < ws->linkedInputCount - 1; i++) {
        ws->linkedInputStockpiles[i] = ws->linkedInputStockpiles[i + 1];
    }
    ws->linkedInputCount--;
}

// Clear all linked stockpiles
void ClearLinkedStockpiles(int workshopIdx) {
    if (workshopIdx < 0 || workshopIdx >= workshopCount) return;
    workshops[workshopIdx].linkedInputCount = 0;
}

// Check if stockpile is linked to workshop
bool IsStockpileLinked(int workshopIdx, int stockpileIdx) {
    if (workshopIdx < 0 || workshopIdx >= workshopCount) return false;
    
    Workshop* ws = &workshops[workshopIdx];
    for (int i = 0; i < ws->linkedInputCount; i++) {
        if (ws->linkedInputStockpiles[i] == stockpileIdx) {
            return true;
        }
    }
    return false;
}
