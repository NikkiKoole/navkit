// shoes.h - shoes wear out by walking (2026-12-20, the Town's leather: docs/todo/gameplay/autarky-chains.md)
//
// A mover's shoes are a number, like its purse: moverShoes[i], 1 = a new pair, 0 = worn through
// (barefoot). Walking wears them (shoeLifeCells cells for a pair). Worn shoes and bare feet are
// moodlets; a free mover whose shoes are nearly through walks to a town tannery's shoe shelf,
// takes a pair and puts it on (an action queue: walk, pick up, ACT_PUT_ON_SHOES). Only in a town
// (lots): elsewhere nothing wears. Saved after the social need (v142).
#ifndef SHOES_H
#define SHOES_H
#include <stdbool.h>
#include "mover.h"

extern float moverShoes[MAX_MOVERS];   // 1 new .. 0 worn through
extern float shoeLifeCells;            // setting: cells walked in a pair
extern float shoesFetchBelow;          // setting: a free mover fetches a new pair below this
extern long shoesBought;               // pairs put on since the start (not saved; town list)
extern double shoesCellsWalked;        // cells walked by town people since the start (not saved)

#define SHOES_WORN 0.15f   // below this: "Worn shoes"

void ShoesResetMover(int moverIdx);    // a new mover: shoes part worn (spread by its slot)
void ShoesResetAll(void);              // new world / old save
void ShoesTick(float dt);              // wear, moodlets, fetching a pair (sim_step.c)
void ShoesPutOn(int moverIdx, int item);   // the queue's step: the pair in hand goes on its feet
const char* ShoesLabel(float shoes);   // "New", "Worn", "Barefoot" ... (describe)

#endif
