// butchering.c - Butcher yield table
// To add per-species yields, add entries to butcherYields[] keyed by material.

#include "butchering.h"

// Default yield for any carcass without a species-specific entry
static const ButcherYieldDef defaultYield = {
    .productCount = 2,
    .products = {
        { ITEM_RAW_MEAT, 3 },
        { ITEM_HIDE, 1 },
    }
};

// Per-species yield table (keyed by MaterialType of carcass)
// Add entries here when animal species are introduced (04b+)
typedef struct {
    MaterialType material;
    ButcherYieldDef yield;
} ButcherYieldEntry;

static const ButcherYieldEntry butcherYields[] = {
    // Placeholder entry to avoid zero-length array. Remove when real species are added.
    { MAT_NONE, { .productCount = 0, .products = {{0}} } },
    // Add per-species entries here when animal species are introduced (04b+)
};
static const int butcherYieldCount = sizeof(butcherYields) / sizeof(butcherYields[0]);

// A grown cow or bull: a lot more than a wild grazer (setting cowMeat). At 8 a town of 12 (~16
// meals a day) with a pasture culling a cow every two weeks got under a burger a day.
int cowMeatYield = 40;
static ButcherYieldDef cowYield = {
    .productCount = 2,
    .products = {
        { ITEM_RAW_MEAT, 40 },
        { ITEM_HIDE, 1 },
    }
};

const ButcherYieldDef* GetButcherYieldFor(ItemType carcassType, MaterialType carcassMaterial) {
    if (carcassType == ITEM_COW_CARCASS) { cowYield.products[0].count = cowMeatYield; return &cowYield; }
    return GetButcherYield(carcassMaterial);
}

const ButcherYieldDef* GetButcherYield(MaterialType carcassMaterial) {
    for (int i = 0; i < butcherYieldCount; i++) {
        if (butcherYields[i].yield.productCount > 0 &&
            butcherYields[i].material == carcassMaterial) {
            return &butcherYields[i].yield;
        }
    }
    return &defaultYield;
}
