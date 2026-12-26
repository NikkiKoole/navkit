// clothes.h - clothes wear out while worn (2026-12-26, the Town's flax and tailor:
// docs/todo/gameplay/autarky-chains.md "Clothes wear, a flax farm and a tailor")
//
// Clothing is an item on the body (Mover.equippedClothing, IF_CLOTHING). Its wear is kept on the
// item, in Item.spoilageTimer (clothing never spoils, so the field is free; no layout change):
// 0 new .. 1 worn through. Every game hour worn wears it; a flax tunic lasts clothesLifeDays game
// days, other clothes that times ClothesLifeFactor. Worn through, it is thrown out and the mover
// has nothing on (no warmth: GetClothingCoolingReduction). Every lens.
//
// In a town: everyone arrives dressed (a flax tunic, part worn, spread by the slot like shoes).
// Worn clothes and none are moodlets; a free person whose clothes are below clothesFetchBelow
// walks to a tailor's rack, takes a piece and puts it on (an action queue: walk, pick up,
// ACT_PUT_ON_CLOTHES); the old one is thrown out. Elsewhere the equip job (jobs.c) swaps worn
// clothes for a fresh piece lying about.
#ifndef CLOTHES_H
#define CLOTHES_H
#include <stdbool.h>

extern float clothesLifeDays;          // setting: game days a flax tunic lasts worn every day (0 = never wears)
extern float clothesFetchBelow;        // setting: below this a person replaces it (a town: from a tailor's rack)
extern long clothesPutOn;              // pieces put on from a tailor's rack (not saved; town list)
extern long clothesWornThrough;        // pieces worn through on the body (not saved)
extern long clothesThrownOut;          // worn pieces taken off for a fresh one and thrown out (not saved)

#define CLOTHES_WORN 0.15f   // below this: "Worn clothes"

float ClothesLifeFactor(int itemType);     // a piece's life against a flax tunic's
float ClothesCondition(int itemIdx);       // 1 new .. 0 worn through (1 for anything that isn't clothing)
void  ClothesSetCondition(int itemIdx, float condition);
const char* ClothesLabel(float condition); // "New", "Worn", "Threadbare" ... (describe)
void  ClothesTakeOff(int moverIdx);        // off the body: worn (below clothesFetchBelow) thrown out, else dropped
void  ClothesPutOn(int moverIdx, int item);   // the queue's step: the piece in hand goes on, the old one off
void  ClothesDress(int moverIdx);          // a town newcomer with nothing on gets a flax tunic, part worn
void  ClothesDressTown(void);              // a town save from before clothes wore (v145-): every resident dressed
void  ClothesResetAll(void);               // new world / load: counters and fetch state
void  ClothesTick(float dt);               // wear, moodlets, fetching a piece (sim_step.c)

#endif
