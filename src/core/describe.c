// describe.c - Entity descriptions as toned text lines (see describe.h)
#include "describe.h"
#include "../entities/town.h"
#include "../entities/action_queue.h"
#include "../entities/plan.h"
#include "../entities/containers.h"
#include "../entities/inventory.h"
#include "../game_state.h"
#include "../entities/mover.h"
#include "../entities/jobs.h"
#include "../entities/items.h"
#include "../entities/item_defs.h"
#include "../entities/furniture.h"
#include "../entities/namegen.h"
#include "../entities/animals.h"
#include "../entities/notice.h"
#include "../entities/talk.h"
#include "../entities/relations.h"
#include "../core/time.h"
#include "../world/grid.h"
#include "../world/cell_defs.h"
#include "../simulation/trees.h"
#include "../simulation/floordirt.h"
#include "../simulation/rooms.h"
#include "../simulation/farming.h"
#include "../simulation/moisture.h"
#include "../world/soil_mix.h"
#include "../simulation/temperature.h"
#include "../simulation/water.h"
#include "../simulation/fire.h"
#include "../simulation/steam.h"
#include "../simulation/smoke.h"
#include "../world/construction.h"
#include "../entities/tool_quality.h"
#include "../entities/trains.h"
#include "../entities/workshops.h"
#include "../entities/stockpiles.h"
#include "../world/designations.h"
#include "../world/material.h"
#include "../simulation/balance.h"
#include "../simulation/mood.h"
#include "../simulation/needs.h"
#include <math.h>
#include "../entities/social.h"
#include "../entities/shoes.h"
#include "../entities/clothes.h"
#include "../entities/bottles.h"
#include "../entities/places.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "../entities/adverts.h"
#include "../entities/visit.h"
#include "../world/mechanisms.h"

void DescAdd(DescLines* d, DescTone tone, const char* fmt, ...) {
    if (d->count >= DESC_MAX_LINES) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(d->lines[d->count].text, DESC_LINE_LEN, fmt, ap);
    va_end(ap);
    d->lines[d->count].tone = tone;
    d->count++;
}

// "Oak Planks", "Granite Rock", "Berries": material prefix where the item type uses one
void DescItemName(const Item* item, char* out, size_t outSize) {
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
        snprintf(out, outSize, "%s %s", matName, base);
        return;
    }
    snprintf(out, outSize, "%s", base);
}

// ---------------------------------------------------------------------------
// Need labels (thresholds shared by every screen)
// ---------------------------------------------------------------------------

static const char* LevelLabel(float v, const char* words[4], DescTone* tone) {
    if (v > 0.5f) { *tone = DESC_GOOD; return words[0]; }
    if (v > 0.3f) { *tone = DESC_MILD; return words[1]; }
    if (v > 0.1f) { *tone = DESC_WARN; return words[2]; }
    *tone = DESC_BAD; return words[3];
}

const char* HungerLabel(float hunger, DescTone* tone) {
    static const char* w[4] = {"Full", "Peckish", "Hungry", "Starving"};
    return LevelLabel(hunger, w, tone);
}
const char* ThirstLabel(float thirst, DescTone* tone) {
    static const char* w[4] = {"Hydrated", "Parched", "Thirsty", "Dehydrating"};
    return LevelLabel(thirst, w, tone);
}
const char* BladderLabel(float bladder, DescTone* tone) {
    static const char* w[4] = {"Fine", "Need to go", "Urgent", "Desperate"};
    return LevelLabel(bladder, w, tone);
}
const char* EnergyLabel(float energy, DescTone* tone) {
    static const char* w[4] = {"Rested", "Drowsy", "Tired", "Exhausted"};
    return LevelLabel(energy, w, tone);
}
const char* SocialLabel(float social, DescTone* tone) {
    static const char* w[4] = {"Content", "Wants company", "Lonely", "Very lonely"};
    return LevelLabel(social, w, tone);
}

const char* BodyTempLabel(float bodyTemp, DescTone* tone) {
    if (bodyTemp < balance.severeColdThreshold)   { *tone = DESC_COLD; return "Hypothermic"; }
    if (bodyTemp < balance.moderateColdThreshold) { *tone = DESC_COLD; return "Freezing"; }
    if (bodyTemp < balance.mildColdThreshold)     { *tone = DESC_INFO; return "Cold"; }
    if (bodyTemp > balance.heatThreshold)         { *tone = DESC_BAD;  return "Overheating"; }
    *tone = DESC_GOOD; return "Normal";
}

DescTone MoodTone(float mood) {
    if (mood < -0.5f) return DESC_BAD;
    if (mood < -0.2f) return DESC_WARN;
    if (mood < 0.2f)  return DESC_MILD;
    if (mood < 0.5f)  return DESC_GOOD;
    return DESC_GREAT;
}

// ---------------------------------------------------------------------------
// Mover
// ---------------------------------------------------------------------------

static bool ValidFurniture(int idx) {
    return idx >= 0 && idx < MAX_FURNITURE && furniture[idx].active;
}

// The needs as bars (DescBar): the card shows them as bars, the text view as their `detail` lines.
enum { NEEDBAR_HUNGER, NEEDBAR_THIRST, NEEDBAR_ENERGY, NEEDBAR_BLADDER, NEEDBAR_SOCIAL, NEEDBAR_TEMP };

static int MoverNeedBars(const Mover* m, DescBar* bars, int* kinds) {
    int n = 0, idx = (int)(m - movers);
    DescBar* b;

    b = &bars[n]; kinds[n++] = NEEDBAR_HUNGER;   // Hunger
    {
        float perGH = MoverHungerDrainPerGH(idx);
        float hours = (perGH > 0) ? m->hunger / perGH : 999.0f;
        b->label = "Food"; b->fill = m->hunger; b->word = HungerLabel(m->hunger, &b->tone);
        snprintf(b->detail, DESC_LINE_LEN, "Hunger: %.0f%% (%s) — starving in %.1fh", m->hunger * 100.0f, b->word, hours);
    }

    b = &bars[n]; kinds[n++] = NEEDBAR_THIRST;   // Thirst
    {
        float perGH = MoverThirstDrainPerGH(idx);
        float hours = (perGH > 0) ? m->thirst / perGH : 999.0f;
        b->label = "Drink"; b->fill = m->thirst; b->word = ThirstLabel(m->thirst, &b->tone);
        snprintf(b->detail, DESC_LINE_LEN, "Thirst: %.0f%% (%s) — dehydrating in %.1fh", m->thirst * 100.0f, b->word, hours);
    }

    b = &bars[n]; kinds[n++] = NEEDBAR_ENERGY;   // Energy, with a projection: until rested (resting) or tired (awake)
    {
        char proj[48] = "";
        if (m->freetimeState == FREETIME_RESTING) {
            float recoveryPerGH = balance.groundRecoveryPerGH;
            const char* restOn = "ground";
            if (ValidFurniture(m->needTarget)) {
                recoveryPerGH = FurnitureRecoveryPerGH(furniture[m->needTarget].type);
                restOn = GetFurnitureDef(furniture[m->needTarget].type)->name;
            }
            if (recoveryPerGH > 0) {
                float hoursToRested = (balance.energyWakeThreshold - m->energy) / recoveryPerGH;
                if (hoursToRested > 0) snprintf(proj, sizeof(proj), " — rested in %.1fh (%s)", hoursToRested, restOn);
            }
            if (MoverLyingIn(idx)) snprintf(proj, sizeof(proj), " — lying in until it gets light");
        } else {
            float drainPerGH = MoverEnergyDrainPerGH(idx);
            if (drainPerGH > 0) {
                float hoursToTired = (m->energy - balance.energyTiredThreshold) / drainPerGH;
                if (hoursToTired > 0) snprintf(proj, sizeof(proj), " — tired in %.1fh", hoursToTired);
            }
        }
        b->label = "Energy"; b->fill = m->energy; b->word = EnergyLabel(m->energy, &b->tone);
        snprintf(b->detail, DESC_LINE_LEN, "Energy: %.0f%% (%s)%s", m->energy * 100.0f, b->word, proj);
    }

    if (bladderEnabled) {   // Bladder
        float hours = (balance.bladderDrainPerGH > 0) ? m->bladder / balance.bladderDrainPerGH : 999.0f;
        b = &bars[n]; kinds[n++] = NEEDBAR_BLADDER;
        b->label = "Bladder"; b->fill = m->bladder; b->word = BladderLabel(m->bladder, &b->tone);
        snprintf(b->detail, DESC_LINE_LEN, "Bladder: %.0f%% (%s) — %.1fh", m->bladder * 100.0f, b->word, hours);
    }

    if (SocialActive()) {   // Company (social.h): only where people have a social life
        b = &bars[n]; kinds[n++] = NEEDBAR_SOCIAL;
        b->label = "Company"; b->fill = moverSocial[idx]; b->word = SocialLabel(moverSocial[idx], &b->tone);
        snprintf(b->detail, DESC_LINE_LEN, "Social: %.0f%% (%s)", moverSocial[idx] * 100.0f, b->word);
    }

    b = &bars[n]; kinds[n++] = NEEDBAR_TEMP;   // Body temperature: a word, no bar
    b->label = "Body"; b->fill = -1.0f; b->word = BodyTempLabel(m->bodyTemp, &b->tone);
    snprintf(b->detail, DESC_LINE_LEN, "Body Temp: %.1fC (%s)", m->bodyTemp, b->word);
    return n;
}

// Who it is with (the social need's company), or no line
static void DescribeMoverCompany(const Mover* m, DescLines* d) {
    if (!SocialActive()) return;
    int idx = (int)(m - movers), with[16];
    int n = SocialCompany(idx, with, 16);
    if (n <= 0) {   // light company: at work, at home
        n = SocialLightCompany(idx, with, 16);
        if (n <= 0) {
            if (SocialHerdCompany(idx) >= 0) DescAdd(d, DESC_INFO, "At work with the herd");
            return;
        }
        const char* name = movers[with[0]].name[0] ? movers[with[0]].name : "someone";
        int lot = TownLotAt((int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE), (int)m->z);
        if (lot >= 0 && TownJobOf(idx) == lot) DescAdd(d, DESC_INFO, "At work with %s%s", name, n > 1 ? " and others" : "");
        else if (lot >= 0 && TownJobOf(with[0]) == lot)
            DescAdd(d, DESC_INFO, "At the %s with %s, who works there", TownLotKindName(townLots[lot].kind), name);
        else if (m->currentJobId >= 0) DescAdd(d, DESC_INFO, "Working alongside %s%s", name, n > 1 ? " and others" : "");
        else DescAdd(d, DESC_INFO, "At home with %s%s", name, n > 1 ? " and others" : "");
        return;
    }
    bool wanted = SocialCompanyScale(idx, with, n) > 0.0f;
    char who[32];
    if (n == 1) snprintf(who, sizeof(who), "%s", movers[with[0]].name[0] ? movers[with[0]].name : "someone");
    else snprintf(who, sizeof(who), "%d others", n);
    DescAdd(d, wanted ? DESC_GOOD : DESC_MUTED, "In company (with %s)%s", who, wanted ? "" : ": not the company it wants");
}

// Trash in hand (what the last snack or drink left)
static void DescribeMoverTrash(const Mover* m, DescLines* d) {
    if (m->heldTrash > ITEM_NONE && m->heldTrash < ITEM_TYPE_COUNT) {
        DescAdd(d, DESC_MUTED, "Holding: %s%s", ItemName(m->heldTrash),
                m->freetimeState == FREETIME_SEEKING_BIN ? " (taking it to a bin)" : "");
    }
}

// What it is doing about one need, under that need's line (text view; the card's plan says it)
static void DescribeMoverNeedDoing(const Mover* m, int kind, DescLines* d) {
    switch (kind) {
    case NEEDBAR_HUNGER:
        if (m->freetimeState == FREETIME_SEEKING_FOOD) DescAdd(d, DESC_WARN, "  Seeking food...");
        else if (m->freetimeState == FREETIME_SEEKING_FORAGE) DescAdd(d, DESC_WARN, "  Going to pick berries...");
        else if (m->freetimeState == FREETIME_FORAGING) DescAdd(d, DESC_GOOD, "  Picking berries");
        else if (m->freetimeState == FREETIME_SEEKING_SCROUNGE) DescAdd(d, DESC_WARN, "  Going to search a bin...");
        else if (m->freetimeState == FREETIME_SCROUNGING) DescAdd(d, DESC_MILD, "  Searching a bin");
        if (m->freetimeState == FREETIME_FETCHING_OWN && m->needTarget >= 0 && m->needTarget < MAX_ITEMS)
            DescAdd(d, DESC_INFO, "  Going back for its %s", ItemName(items[m->needTarget].type));
        else if (m->freetimeState == FREETIME_EATING)
            DescAdd(d, DESC_GOOD, "  Eating (%.0f%%)", (m->needProgress / 2.0f) * 100.0f);
        break;
    case NEEDBAR_THIRST:
        if (m->freetimeState == FREETIME_SEEKING_DRINK) DescAdd(d, DESC_WARN, "  Seeking drink...");
        else if (m->freetimeState == FREETIME_DRINKING)
            DescAdd(d, DESC_WATER, "  Drinking (%.0f%%)",
                    (m->needProgress / GameHoursToGameSeconds(balance.drinkingDurationGH)) * 100.0f);
        else if (m->freetimeState == FREETIME_SEEKING_TAP) DescAdd(d, DESC_WARN, "  Going to the tap...");
        else if (m->freetimeState == FREETIME_DRINKING_TAP)
            DescAdd(d, DESC_WATER, "  Drinking at the tap (%.0f%%)",
                    (m->needProgress / GameHoursToGameSeconds(balance.drinkingDurationGH)) * 100.0f);
        else if (m->freetimeState == FREETIME_SEEKING_NATURAL_WATER) DescAdd(d, DESC_WARN, "  Seeking natural water...");
        else if (m->freetimeState == FREETIME_DRINKING_NATURAL)
            DescAdd(d, DESC_WATER, "  Drinking from water (%.0f%%)",
                    (m->needProgress / GameHoursToGameSeconds(balance.naturalDrinkDurationGH)) * 100.0f);
        break;
    case NEEDBAR_BLADDER:
        if (m->freetimeState == FREETIME_SEEKING_TOILET) DescAdd(d, DESC_WARN, "  Seeking toilet...");
        else if (m->freetimeState == FREETIME_USING_TOILET) DescAdd(d, DESC_GOOD, "  Using toilet");
        else if (m->freetimeState == FREETIME_SEEKING_BUSH) DescAdd(d, DESC_WARN, "  Seeking bush...");
        else if (m->freetimeState == FREETIME_USING_BUSH) DescAdd(d, DESC_MILD, "  Behind a bush...");
        break;
    case NEEDBAR_SOCIAL: {
        DescLines c = {0};
        DescribeMoverCompany(m, &c);
        if (c.count) DescAdd(d, c.lines[0].tone, "  %s", c.lines[0].text);
        break;
    }
    case NEEDBAR_ENERGY:
        if (m->freetimeState == FREETIME_SEEKING_REST) {
            if (ValidFurniture(m->needTarget))
                DescAdd(d, DESC_WARN, "  Seeking %s...", GetFurnitureDef(furniture[m->needTarget].type)->name);
            else
                DescAdd(d, DESC_WARN, "  Seeking rest...");
        } else if (m->freetimeState == FREETIME_RESTING) {
            if (ValidFurniture(m->needTarget))
                DescAdd(d, DESC_GOOD, "  Resting (%s)", GetFurnitureDef(furniture[m->needTarget].type)->name);
            else
                DescAdd(d, DESC_GOOD, "  Resting (ground)");
        } else if (m->freetimeState == FREETIME_SEEKING_WARMTH) {
            DescAdd(d, DESC_WARN, "  Seeking warmth...");
        } else if (m->freetimeState == FREETIME_WARMING) {
            DescAdd(d, DESC_MILD, "  Warming up");
        }
        break;
    default: break;
    }
}

static void DescribeMoverNeeds(const Mover* m, DescLines* d) {
    DescBar bars[DESC_MAX_BARS];
    int kinds[DESC_MAX_BARS];
    int n = MoverNeedBars(m, bars, kinds);
    for (int i = 0; i < n; i++) {
        DescAdd(d, bars[i].tone, "%s", bars[i].detail);
        DescribeMoverNeedDoing(m, kinds[i], d);
    }
    DescribeMoverTrash(m, d);
}

static void DescribeMoverMood(const Mover* m, DescLines* d) {
    if (!moodEnabled) return;
    DescAdd(d, MoodTone(m->mood), "Mood: %.0f%% (%s)", (m->mood + 1.0f) * 50.0f, MoodLevelName(m->mood));

    for (int mi = 0; mi < m->moodletCount; mi++) {
        if (m->moodlets[mi].remainingTime <= 0.0f) continue;
        float hoursLeft = m->moodlets[mi].remainingTime / GameHoursToGameSeconds(1.0f);
        DescAdd(d, m->moodlets[mi].value >= 0 ? DESC_GOOD : DESC_WARN, "  %s %+.0f (%.1fh)",
                moodletDefs[m->moodlets[mi].type].name, m->moodlets[mi].value, hoursLeft);
    }

    if (m->traits[0] != TRAIT_NONE || m->traits[1] != TRAIT_NONE) {
        char traitBuf[64] = "Traits: ";
        if (m->traits[0] != TRAIT_NONE)
            strncat(traitBuf, traitDefs[m->traits[0]].name, sizeof(traitBuf) - strlen(traitBuf) - 1);
        if (m->traits[1] != TRAIT_NONE) {
            // (only the second slot rolled: no ", Tidy")
            if (m->traits[0] != TRAIT_NONE) strncat(traitBuf, ", ", sizeof(traitBuf) - strlen(traitBuf) - 1);
            strncat(traitBuf, traitDefs[m->traits[1]].name, sizeof(traitBuf) - strlen(traitBuf) - 1);
        }
        DescAdd(d, DESC_INFO, "%s", traitBuf);
    }
}

// compact (the card): no "none" lines, and no Carrying line (the hands say "hauling")
static void DescribeMoverGear(const Mover* m, const Job* job, bool compact, DescLines* d) {
    char name[64];
    int carrying = job ? job->carryingItem : -1;
    if (compact) {
    } else if (carrying >= 0 && items[carrying].active) {
        DescItemName(&items[carrying], name, sizeof(name));
        DescAdd(d, DESC_WARN, "Carrying: #%d (%s)", carrying, name);
    } else {
        DescAdd(d, DESC_MUTED, "Carrying: none");
    }

    if (m->equippedTool >= 0 && m->equippedTool < MAX_ITEMS && items[m->equippedTool].active) {
        DescItemName(&items[m->equippedTool], name, sizeof(name));
        DescAdd(d, DESC_INFO, "Equipped: %s", name);
    } else if (!compact) {
        DescAdd(d, DESC_MUTED, "Equipped: none");
    }

    if (m->equippedClothing >= 0 && m->equippedClothing < MAX_ITEMS && items[m->equippedClothing].active) {
        DescItemName(&items[m->equippedClothing], name, sizeof(name));
        float reduction = GetClothingCoolingReduction(items[m->equippedClothing].type);
        float cond = ClothesCondition(m->equippedClothing);
        const ContainerDef* pockets = GetContainerDef(items[m->equippedClothing].type);
        DescTone tone = cond < CLOTHES_WORN ? DESC_WARN : cond < clothesFetchBelow ? DESC_SOFT_WARN : DESC_INFO;
        if (pockets)
            DescAdd(d, tone, "Clothing: %s, %s %.0f%% (%.0f%% insulation, pockets %.1f/%.0f L)", name, ClothesLabel(cond), cond * 100.0f,
                    reduction * 100.0f, ContainerContentsVolume(m->equippedClothing), pockets->capacityL);
        else
            DescAdd(d, tone, "Clothing: %s, %s %.0f%% (%.0f%% insulation)", name, ClothesLabel(cond), cond * 100.0f, reduction * 100.0f);
    } else if (TownHomeOf((int)(m - movers)) >= 0) {
        DescAdd(d, DESC_BAD, "Clothing: nothing on");   // a town person: a moodlet (clothes.h)
    } else if (!compact) {
        DescAdd(d, DESC_MUTED, "Clothing: none");
    }

    // Hands and back (inventory.c): a two-handed item fills both
    char hand[2][64];
    for (int h = 0; h < 2; h++) {
        int it = m->hands[h];
        if (it < 0 || it >= MAX_ITEMS || !items[it].active) { snprintf(hand[h], sizeof(hand[h]), "free"); continue; }
        DescItemName(&items[it], name, sizeof(name));
        const ContainerDef* cd = GetContainerDef(items[it].type);
        if (cd && cd->capacityL > 0.0f) snprintf(hand[h], sizeof(hand[h]), "%s (%.1f/%.0f L)", name, ContainerContentsVolume(it), cd->capacityL);
        else if (cd) snprintf(hand[h], sizeof(hand[h]), "%s (%d inside)", name, items[it].contentCount);
        else snprintf(hand[h], sizeof(hand[h]), "%s", name);
    }
    int jobCarry = MoverJobCarry((int)(m - movers));
    if (jobCarry >= 0) {   // a job's load sits in the hands too
        DescItemName(&items[jobCarry], name, sizeof(name));
        bool both = ItemIsTwoHanded(items[jobCarry].type);
        if (both) snprintf(hand[0], sizeof(hand[0]), "%s, hauling", name);
        else for (int h = 0; h < 2; h++) if (m->hands[h] < 0) { snprintf(hand[h], sizeof(hand[h]), "%s, hauling", name); break; }
        if (both) DescAdd(d, DESC_INFO, "Hands: %s (both)", hand[0]);
        else DescAdd(d, DESC_INFO, "Hands: %s / %s", hand[0], hand[1]);
    } else if (m->hands[0] >= 0 && m->hands[0] == m->hands[1]) DescAdd(d, DESC_INFO, "Hands: %s (both)", hand[0]);
    else if (m->hands[0] < 0 && m->hands[1] < 0) { if (!compact) DescAdd(d, DESC_MUTED, "Hands: free"); }
    else DescAdd(d, DESC_INFO, "Hands: %s / %s", hand[0], hand[1]);
    if (m->wornBack >= 0 && m->wornBack < MAX_ITEMS && items[m->wornBack].active) {
        DescItemName(&items[m->wornBack], name, sizeof(name));
        const ContainerDef* cd = GetContainerDef(items[m->wornBack].type);
        DescAdd(d, DESC_INFO, "Back: %s (%.1f/%.0f L)", name, ContainerContentsVolume(m->wornBack), cd ? cd->capacityL : 0.0f);
    }
    // Carried weight (the back counts half) and what it does to walking
    float kg = MoverCarriedWeight((int)(m - movers));
    if (kg > 0.05f) {
        float speed = CarriedSpeedFactor((int)(m - movers));
        DescAdd(d, kg > carryLimitKg * 0.75f ? DESC_WARN : DESC_INFO, "Load: %.1f kg of %.0f (walking %.0f%%)",
                kg, carryLimitKg, speed * 100.0f);
    }
}

// Who this mover knows: the 3 that matter most (player), all with numbers (debug)
// Its relations, most important first (familiarity + strength of feeling): indexes into r[]
static int MoverRelationOrder(int idx, int* order) {
    const MoverRelations* mr = &moverRelations[idx];
    int n = 0;
    for (int k = 0; k < mr->count; k++)
        if (RelationGet(idx, mr->r[k].other)) order[n++] = k;
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0; b--) {
            const Relation* x = &mr->r[order[b]]; const Relation* y = &mr->r[order[b - 1]];
            if (x->familiarity + fabsf(x->like) * 2.0f <= y->familiarity + fabsf(y->like) * 2.0f) break;
            int t = order[b]; order[b] = order[b - 1]; order[b - 1] = t;
        }
    return n;
}

// Who it knows, one per line ("Lobal: friend"), most important first, at most `max`
static void DescribeMoverKnownList(int idx, int max, DescLines* d) {
    const MoverRelations* mr = &moverRelations[idx];
    int order[MAX_RELATIONS];
    int n = MoverRelationOrder(idx, order);
    for (int s = 0; s < n && s < max; s++) {
        const Relation* r = &mr->r[order[s]];
        const char* name = movers[r->other].name[0] ? movers[r->other].name : "someone";
        DescTone tone = r->like > 20.0f ? DESC_GOOD : r->like < -20.0f ? DESC_WARN : DESC_INFO;
        DescAdd(d, tone, "%s: %s", name, RelationLabel(r->like, r->familiarity));
    }
    if (n > max) DescAdd(d, DESC_MUTED, "and %d more", n - max);
}

static void DescribeMoverRelations(int idx, DescDetail detail, DescLines* d) {
    const MoverRelations* mr = &moverRelations[idx];
    int order[MAX_RELATIONS];
    int n = MoverRelationOrder(idx, order);
    if (n == 0) return;
    int show = detail == DESC_DEBUG ? n : (n < 3 ? n : 3);
    char buf[256] = "";
    size_t len = 0;
    for (int s = 0; s < show && len < sizeof(buf); s++) {
        const Relation* r = &mr->r[order[s]];
        const char* name = movers[r->other].name[0] ? movers[r->other].name : "someone";
        if (detail == DESC_DEBUG)
            len += (size_t)snprintf(buf + len, sizeof(buf) - len, "%s%s (%+.0f, %.0f)", s ? ", " : "", name,
                                    r->like, r->familiarity);
        else
            len += (size_t)snprintf(buf + len, sizeof(buf) - len, "%s%s (%s)", s ? ", " : "", name,
                                    RelationLabel(r->like, r->familiarity));
    }
    DescAdd(d, DESC_INFO, "Knows: %s", buf);
}

// Who this mover noticed (debug): "Notices: Anna 3s, #4 0s" (docs/todo/social/noticing.md)
static void DescribeMoverNotices(int idx, DescLines* d) {
    if (!noticeEnabled) return;
    const MoverNotice* n = &moverNotice[idx];
    if (n->count == 0) { DescAdd(d, DESC_MUTED, "Notices: nobody"); return; }
    char buf[160] = "";
    size_t len = 0;
    for (int k = 0; k < n->count && len < sizeof(buf); k++) {
        int j = n->e[k].mover;
        if (j < 0 || j >= moverCount || !movers[j].active) continue;
        char who[24];
        if (movers[j].name[0]) snprintf(who, sizeof(who), "%s", movers[j].name);
        else snprintf(who, sizeof(who), "#%d", j);
        len += (size_t)snprintf(buf + len, sizeof(buf) - len, "%s%s %.0fs", len ? ", " : "", who,
                                gameTime - n->e[k].since);
    }
    DescAdd(d, DESC_INFO, "Notices: %s", buf);
}

static void DescribeMoverDebug(const Mover* m, const Job* job, DescLines* d) {
    DescAdd(d, m->pathLength > 0 ? DESC_NORMAL : DESC_BAD, "Path: %d/%d, Goal: (%d,%d,z%d)",
            m->pathIndex >= 0 ? m->pathIndex + 1 : 0, m->pathLength, m->goal.x, m->goal.y, m->goal.z);

    if (m->needsRepath) DescAdd(d, DESC_BAD, "NEEDS REPATH (cooldown: %d)", m->repathCooldown);
    else if (m->repathCooldown > 0) DescAdd(d, DESC_MUTED, "Repath cooldown: %d", m->repathCooldown);

    if (m->timeWithoutProgress > 0.5f) {
        DescAdd(d, m->timeWithoutProgress > 2.0f ? DESC_BAD : DESC_WARN, "No progress: %.1fs%s",
                m->timeWithoutProgress, m->timeWithoutProgress > 2.0f ? " STUCK!" : "");
    }

    if (job && job->targetStockpile >= 0) {
        DescAdd(d, DESC_NORMAL, "Target SP: %d, Slot: (%d,%d)", job->targetStockpile, job->targetSlotX, job->targetSlotY);
    }

    if (job && job->targetItem >= 0 && items[job->targetItem].active) {
        const Item* item = &items[job->targetItem];
        char name[64];
        DescItemName(item, name, sizeof(name));
        float dx = m->x - item->x, dy = m->y - item->y;
        float dist = sqrtf(dx * dx + dy * dy);
        float pickupRadius = CELL_SIZE * 0.75f;
        DescAdd(d, DESC_INFO, "Target: #%d %s at (%.0f,%.0f)", job->targetItem, name, item->x, item->y);
        DescAdd(d, dist < pickupRadius ? DESC_GOOD : DESC_BAD, "  dist=%.1f %s",
                dist, dist < pickupRadius ? "IN RANGE" : "OUT OF RANGE");
    }

    if (job && (job->type == JOBTYPE_MINE || job->type == JOBTYPE_CHANNEL || job->type == JOBTYPE_REMOVE_FLOOR)) {
        DescAdd(d, DESC_WARN, "Mining: (%d,%d,z%d) %.0f%%",
                job->targetMineX, job->targetMineY, job->targetMineZ, job->progress * 100);
    }

    if (job && job->targetBlueprint >= 0) {
        const Blueprint* bp = &blueprints[job->targetBlueprint];
        DescAdd(d, DESC_INFO, "Blueprint: #%d at (%d,%d,z%d)", job->targetBlueprint, bp->x, bp->y, bp->z);
    }

    if (m->transportState != TRANSPORT_NONE) {
        static const char* tsNames[] = {"NONE", "WALK_TO_STN", "WAITING", "RIDING"};
        int ts = m->transportState;
        DescAdd(d, DESC_MILD, "Transport: %s (stn=%d, exit=%d)", (ts >= 0 && ts < 4) ? tsNames[ts] : "?",
                m->transportStation, m->transportExitStation);
        DescAdd(d, DESC_MILD, "  FinalGoal: (%d,%d,z%d)",
                m->transportFinalGoal.x, m->transportFinalGoal.y, m->transportFinalGoal.z);
    }
}

// The plan (plan.h): what it does now and next, each step with why, in the source's tone
DescTone PlanSourceTone(int source) {
    switch (source) {
        case PLAN_NEED:  return DESC_SOFT_BAD;
        case PLAN_ORDER: return DESC_BLUE;
        case PLAN_WORK:  return DESC_MILD;
        case PLAN_OWN:   return DESC_NORMAL;
        default:         return DESC_MUTED;
    }
}

#define DESC_PLAN_MAX_LINES 5
void DescribeMoverPlan(int idx, DescLines* out) {
    MoverPlan plan;
    if (BuildMoverPlan(idx, &plan) == 0) return;
    const Mover* m = &movers[idx];
    for (int i = 0; i < plan.count && i < DESC_PLAN_MAX_LINES; i++) {
        const PlanStep* s = &plan.steps[i];
        const char* why = PlanSourceName((PlanSource)s->source);
        DescTone ignored;
        switch (s->need) {   // a need step says how bad the need is ("Parched")
            case PLAN_NEED_HUNGER:  why = HungerLabel(m->hunger, &ignored); break;
            case PLAN_NEED_THIRST:  why = ThirstLabel(m->thirst, &ignored); break;
            case PLAN_NEED_ENERGY:  why = EnergyLabel(m->energy, &ignored); break;
            case PLAN_NEED_BLADDER: why = BladderLabel(m->bladder, &ignored); break;
            case PLAN_NEED_WARMTH:  why = BodyTempLabel(m->bodyTemp, &ignored); break;
            default: break;
        }
        if (s->source == PLAN_IDLE) DescAdd(out, DESC_MUTED, "Now: %s", s->what);
        else DescAdd(out, PlanSourceTone(s->source), "%s: %s (%s%s)", i == 0 ? "Now" : "Then", s->what,
                     why, s->waiting ? ", after that" : "");
    }
    if (plan.count > DESC_PLAN_MAX_LINES)
        DescAdd(out, DESC_MUTED, "  ... %d more", plan.count - DESC_PLAN_MAX_LINES);
}

// Town: where they live and work
static void DescribeMoverTown(int idx, DescLines* out) {
    if (townLotHighWater <= 0) return;
    int home = TownHomeOf(idx);
    if (home >= 0) DescAdd(out, DESC_INFO, "Lives in home #%d (%d living there)", home, TownResidents(home));
    else DescAdd(out, DESC_WARN, "Homeless");
    int job = TownJobOf(idx);
    char place[32] = "";   // "dairy": the lot kind's name in lower case (every workplace was "bakery" but the mill and farm)
    if (job >= 0) {
        snprintf(place, sizeof place, "%s", TownLotKindName(townLots[job].kind));
        for (char* c = place; *c; c++) *c = (char)tolower((unsigned char)*c);
    }
    if (job >= 0 && townOpenHour == 0 && townCloseHour == 24)
        DescAdd(out, DESC_INFO, "Works at the %s #%d", place, job);
    else if (job >= 0) DescAdd(out, DESC_INFO, "Works at the %s #%d (%s, %d-%d h)",
                          place, job, TownLotOpen(job) ? "open" : "closed", townOpenHour, townCloseHour);
    else if (home >= 0) DescAdd(out, DESC_MUTED, "No job");
}

// Money, home and guest grant, who it knows, a talk / gathering / walk, free time, a train trip
// Shoes (shoes.h): only in a town, where they wear
static void DescribeMoverShoes(int idx, DescLines* out) {
    if (townLotHighWater == 0) return;
    float s = moverShoes[idx];
    DescTone tone = s <= 0.0f ? DESC_BAD : s < SHOES_WORN ? DESC_WARN : s < shoesFetchBelow ? DESC_SOFT_WARN : DESC_NORMAL;
    DescAdd(out, tone, "Shoes: %s (%.0f%%)", ShoesLabel(s), s * 100.0f);
}

static void DescribeMoverMoney(int idx, DescLines* out) {
    if (MoverCoins(idx) > 0) { char mb[24]; DescAdd(out, DESC_INFO, "Money: %s", MoneyFormat(MoverCoins(idx), mb, sizeof mb)); }
}

// Ownership (places.h): where it lives, whose guest it is
static void DescribeMoverHome(int idx, DescLines* out) {
    int hh = MoverHousehold(idx);
    if (hh > 0) { int home = HomeOfGroup(hh); DescAdd(out, DESC_INFO, "Lives in: %s", home > 0 ? PlaceName(home) : GroupName(hh)); }
    if (MoverGrant(idx) > 0) DescAdd(out, DESC_INFO, "Guest in: %s", PlaceName(MoverGrant(idx)));
}

// What it is in the middle of with others: a talk, gathering, walk, free time, a visit, a game, a train trip
static void DescribeMoverActivity(int idx, DescDetail detail, DescLines* out) {
    if (MoverIsMingling(idx)) DescAdd(out, DESC_INFO, "Going over to another group");
    int partner = TalkPartner(idx);
    if (MoverIsPerforming(idx)) {
        DescAdd(out, DESC_INFO, "Performing for %d", talks[MoverTalk(idx)].count);
    } else if (MoverIsWatching(idx) && partner < 0) {   // round a place
        const char* what = talks[MoverTalk(idx)].what;
        DescAdd(out, DESC_INFO, "Gathered round %s", what ? what : "something");
    } else if (MoverIsWatching(idx) && partner >= 0) {
        if (movers[partner].name[0]) DescAdd(out, DESC_INFO, "Watching %s", movers[partner].name);
        else DescAdd(out, DESC_INFO, "Watching #%d", partner);
    } else if (MoverIsWalkingWith(idx) && partner >= 0) {
        DescAdd(out, DESC_INFO, "Walking with %s%s", movers[partner].name[0] ? movers[partner].name : "someone",
                talks[MoverTalk(idx)].count > 2 ? " and others" : "");
    } else if (partner >= 0) {
        int t = MoverTalk(idx);
        if (movers[partner].name[0]) DescAdd(out, DESC_INFO, "Talking with %s%s", movers[partner].name,
                                             talks[t].count > 2 ? " and others" : "");
        else DescAdd(out, DESC_INFO, "Talking with #%d", partner);
        if (detail == DESC_DEBUG) DescAdd(out, DESC_MUTED, "Talk %d: %.0f s left, %s", t, talks[t].timeLeft,
                                          MoverIsSpeaking(idx) ? "speaking" : "listening");
    }
    {   // a visit (visit.c), its part in a game (chase.c), or free time at home (adverts.c)
        char g[80];
        if (AdvertDescribe(idx, g, sizeof(g))) {
            DescAdd(out, DESC_INFO, "%s", g);
        } else if (SocialGoOutDescribe(idx, g, sizeof(g))) {
            DescAdd(out, DESC_INFO, "%s", g);
        } else if (VisitDescribe(idx, g, sizeof(g))) {
            DescAdd(out, DESC_INFO, "%s", g);
        } else if (ChaseDescribe(idx, g, sizeof(g))) {
            DescAdd(out, DESC_INFO, "%s", g);
            int a = MoverActivity(idx);
            if (detail == DESC_DEBUG && a >= 0)
                DescAdd(out, DESC_MUTED, "Game %d: %d players, %.0f s%s", a, activities[a].count, activities[a].age,
                        activities[a].timeLeft > 0.0f ? TextFormat(" of %.0f", activities[a].timeLeft) : "");
        }
    }

    // Train trip: the lines still ahead (planned when it last chose, i.e. at its last stop)
    int routeLines[TRAIN_PLAN_CHANGES_MAX + 1];
    int routeCount = TrainPlannedRoute(idx, routeLines, TRAIN_PLAN_CHANGES_MAX + 1);
    if (routeCount > 0) {
        char route[160] = "";
        size_t len = 0;
        for (int i = 0; i < routeCount && len < sizeof(route); i++)
            len += (size_t)snprintf(route + len, sizeof(route) - len, "%s%s", i ? " > " : "", TrackLineName(routeLines[i]));
        if (routeCount > 1) DescAdd(out, DESC_INFO, "By train: %s (%d change%s)", route, routeCount - 1, routeCount > 2 ? "s" : "");
        else DescAdd(out, DESC_INFO, "By train: %s line", route);
    }
}

void DescribeMover(int idx, DescDetail detail, DescLines* out) {
    out->count = 0;
    if (idx < 0 || idx >= moverCount || !movers[idx].active) return;
    const Mover* m = &movers[idx];
    const Job* job = (m->currentJobId >= 0) ? GetJob(m->currentJobId) : NULL;

    // Title: index + name, or "Mover #N"
    DescTone header = (m->gender == GENDER_FEMALE) ? DESC_HEADER_FEMALE : DESC_HEADER_MALE;
    const char* drafted = m->isDrafted ? " [DRAFTED]" : "";
    if (m->name[0]) DescAdd(out, header, "#%d %s%s", idx, m->name, drafted);
    else DescAdd(out, header, "Mover #%d%s", idx, drafted);

    if (detail == DESC_DEBUG) {
        DescAdd(out, DESC_NORMAL, "Pos: (%.1f, %.1f, z%.0f) cell (%d,%d)",
                m->x, m->y, m->z, (int)(m->x / CELL_SIZE), (int)(m->y / CELL_SIZE));
    }

    DescribeMoverTown(idx, out);
    DescribeMoverNeeds(m, out);
    DescribeMoverMood(m, out);

    DescribeMoverPlan(idx, out);
    if (detail == DESC_DEBUG) {
        DescAdd(out, job ? DESC_GOOD : DESC_MUTED, "Job: %s (step %d)",
                job ? JobTypeName(job->type) : "IDLE", job ? job->step : 0);
        if (QueueBusy(idx)) {   // the action queue (action_queue.h): what it will do, in order
            char q[200];
            QueueDescribe(idx, q, sizeof(q));
            DescAdd(out, DESC_INFO, "Queue: %s", q);
        }
    }
    DescribeMoverGear(m, job, false, out);
    DescribeMoverMoney(idx, out);
    DescribeMoverShoes(idx, out);
    DescribeMoverHome(idx, out);
    DescribeMoverRelations(idx, detail, out);
    DescribeMoverActivity(idx, detail, out);

    if (detail == DESC_DEBUG) {
        DescribeMoverDebug(m, job, out);
        DescribeMoverNotices(idx, out);
    }
}

void DescribeMoverCard(int idx, DescMoverCard* out) {
    memset(out, 0, sizeof(*out));
    if (idx < 0 || idx >= moverCount || !movers[idx].active) return;
    const Mover* m = &movers[idx];
    const Job* job = (m->currentJobId >= 0) ? GetJob(m->currentJobId) : NULL;

    // Who: name, mood word, drafted + traits
    out->title.tone = (m->gender == GENDER_FEMALE) ? DESC_HEADER_FEMALE : DESC_HEADER_MALE;
    if (m->name[0]) snprintf(out->title.text, DESC_LINE_LEN, "%s", m->name);
    else snprintf(out->title.text, DESC_LINE_LEN, "Mover #%d", idx);
    if (moodEnabled) {
        out->mood.tone = MoodTone(m->mood);
        snprintf(out->mood.text, DESC_LINE_LEN, "%s", MoodLevelName(m->mood));
    }
    out->subtitle.tone = DESC_INFO;
    {
        char* s = out->subtitle.text;
        size_t len = 0;
        if (m->isDrafted) len += (size_t)snprintf(s + len, DESC_LINE_LEN - len, "Drafted");
        for (int t = 0; t < 2 && len < DESC_LINE_LEN; t++) {
            if (m->traits[t] == TRAIT_NONE) continue;
            len += (size_t)snprintf(s + len, DESC_LINE_LEN - len, "%s%s", len ? ", " : "", traitDefs[m->traits[t]].name);
        }
    }

    // Needs as bars, then the plan
    int kinds[DESC_MAX_BARS];
    out->barCount = MoverNeedBars(m, out->bars, kinds);
    DescribeMoverPlan(idx, &out->plan);

    // With whom / where, right now (under the plan)
    DescribeMoverActivity(idx, DESC_PLAYER, &out->now);

    // Mood: what makes it feel the way it does
    DescLines* t = &out->tabs[DESC_CARD_MOOD];
    if (!moodEnabled) {
        DescAdd(t, DESC_MUTED, "No moods in this game");
    } else {
        for (int mi = 0; mi < m->moodletCount; mi++) {
            if (m->moodlets[mi].remainingTime <= 0.0f) continue;
            float hoursLeft = m->moodlets[mi].remainingTime / GameHoursToGameSeconds(1.0f);
            DescAdd(t, m->moodlets[mi].value >= 0 ? DESC_GOOD : DESC_WARN, "%s %+.0f (%.1fh)",
                    moodletDefs[m->moodlets[mi].type].name, m->moodlets[mi].value, hoursLeft);
        }
        if (t->count == 0) DescAdd(t, DESC_MUTED, "Nothing on its mind");
    }

    // People: home and work, company, who it knows
    t = &out->tabs[DESC_CARD_PEOPLE];
    DescribeMoverTown(idx, t);
    DescribeMoverHome(idx, t);
    DescribeMoverCompany(m, t);
    DescribeMoverKnownList(idx, 6, t);
    if (t->count == 0) DescAdd(t, DESC_MUTED, "Knows nobody yet");

    // Gear: hands, tool, clothing, back, load, money
    t = &out->tabs[DESC_CARD_GEAR];
    DescribeMoverGear(m, job, true, t);
    DescribeMoverTrash(m, t);
    DescribeMoverMoney(idx, t);
    DescribeMoverShoes(idx, t);
    if (t->count == 0) DescAdd(t, DESC_MUTED, "Empty-handed");
}

// ---------------------------------------------------------------------------
// Animal
// ---------------------------------------------------------------------------

void DescribeAnimal(int idx, DescLines* out) {
    out->count = 0;
    if (idx < 0 || idx >= animalCount || !animals[idx].active) return;
    const Animal* a = &animals[idx];
    static const char* stateNames[] = {"Idle", "Walking", "Grazing", "Hunting", "Being Hunted"};
    static const char* typeNames[] = {"Grazer", "Predator"};
    static const char* behaviorNames[] = {"Simple", "Steering", "Predator"};

    const AnimalLife* life = &animalLife[idx];
    if (life->tame) DescAdd(out, DESC_TITLE, "%s #%d", AnimalName(idx), idx);
    else DescAdd(out, DESC_TITLE, "Animal #%d (%s, %s)", idx, typeNames[a->type], behaviorNames[a->behavior]);
    if (life->tame) {
        float days = life->ageHours / 24.0f;
        if (AnimalIsYoung(idx)) DescAdd(out, DESC_INFO, "Young: %.1f days old, grown at %.0f", days,
                                        speciesDefs[life->species].adultHours / 24.0f);
        else DescAdd(out, DESC_MUTED, "Grown up (%.1f days old)", days);
        int pct = (int)(life->fullness * 100.0f + 0.5f);
        if (life->fullness <= 0.0f)
            DescAdd(out, DESC_BAD, "Starving (%.0f of %.0f h)", life->starveHours, livestockStarveHours);
        else if (life->fullness < 0.3f) DescAdd(out, DESC_WARN, "Hungry (%d%% full)", pct);
        else if (life->fullness < 0.9f) DescAdd(out, DESC_NORMAL, "Fed (%d%% full)", pct);
        else DescAdd(out, DESC_GOOD, "Full (%d%%)", pct);
        if (!AnimalIsYoung(idx) && livestockBreedDays > 0.0f) {
            if (life->breedHours > 0.0f) DescAdd(out, DESC_MUTED, "Next young in %.1f days at the soonest", life->breedHours / 24.0f);
            else if (life->fullness < 0.6f) DescAdd(out, DESC_MUTED, "Too hungry for young");
            else {
                int grass = 0, herd = 0;
                if (LivestockGrassForYoung(idx, &grass, &herd))
                    DescAdd(out, DESC_MUTED, "Ready for young (needs another close by)");
                else
                    DescAdd(out, DESC_MUTED, "Too little grass and hay for young (%d, wants %.0f for %d)", grass,
                            livestockBreedGrass * (herd + 1), herd + 1);
            }
        }
        if (life->milkHours > 0.0f) {
            int udder = (int)(life->udder * 100.0f + 0.5f);
            if (a->reservedByHunter >= 0 && !a->markedForHunt)
                DescAdd(out, DESC_INFO, "Being milked (#%d)", a->reservedByHunter);
            else if (life->udder >= 1.0f) DescAdd(out, DESC_GOOD, "Milk ready (needs an empty clay pot)");
            else DescAdd(out, DESC_NORMAL, "Udder %d%%%s", udder, life->fullness > 0.3f ? "" : " (too hungry to fill)");
            DescAdd(out, DESC_MUTED, "Gives milk %.1f more days", life->milkHours / 24.0f);
        }
    }
    int cellX = (int)(a->x / CELL_SIZE), cellY = (int)(a->y / CELL_SIZE);
    DescAdd(out, DESC_NORMAL, "Pos: cell (%d,%d) z%.0f", cellX, cellY, a->z);
    DescAdd(out, a->state == ANIMAL_GRAZING ? DESC_GOOD : (a->state == ANIMAL_WALKING ? DESC_INFO : DESC_MUTED),
            "State: %s", stateNames[a->state]);

    if (a->state == ANIMAL_GRAZING) {
        DescAdd(out, DESC_GOOD, "Grazing: veg=%d, timer=%.1f/%.1f",
                (int)GetVegetation(cellX, cellY, (int)a->z), a->grazeTimer, GameHoursToGameSeconds(ANIMAL_GRAZE_TIME_GH));
    } else if (a->state == ANIMAL_WALKING) {
        DescAdd(out, DESC_INFO, "Target: (%d,%d)", a->targetCellX, a->targetCellY);
    } else if (a->state == ANIMAL_HUNTING) {
        if (a->targetAnimalIdx >= 0) DescAdd(out, DESC_BAD, "Prey: #%d", a->targetAnimalIdx);
        else DescAdd(out, DESC_BAD, "Prey: none");
    }

    if (AnimalDazed(idx)) DescAdd(out, DESC_WARN, "Dazed (hit by a stone)");
    else if (AnimalScared(idx)) DescAdd(out, DESC_WARN, "Scared: running");
    if (a->markedForHunt) DescAdd(out, DESC_BAD, life->tame ? "Marked for slaughter" : "Marked for Hunt");
    if (a->reservedByHunter >= 0) DescAdd(out, DESC_SOFT_BAD, "Hunter: Mover #%d", a->reservedByHunter);
}

// ---------------------------------------------------------------------------
// Cell
// ---------------------------------------------------------------------------

static void DescribeCellFarm(int x, int y, int z, DescLines* out) {
    const FarmCell* fc = &FARM(x, y, z);
    if (!fc->tilled) return;
    static const char* cropNames[] = {"None", "Wheat", "Lentils", "Flax"};
    static const char* stageNames[] = {"Bare", "Sprouted", "Growing", "Mature", "Ripe"};
    DescAdd(out, DESC_NORMAL, "Farm Plot (%s)", SoilNameAt(x, y, z - 1));
    DescAdd(out, DESC_NORMAL, "Fertility: %d/255", fc->fertility);
    if (fc->cropType != CROP_NONE) {
        const char* cname = (fc->cropType < CROP_TYPE_COUNT) ? cropNames[fc->cropType] : "?";
        const char* sname = (fc->growthStage <= CROP_STAGE_RIPE) ? stageNames[fc->growthStage] : "?";
        DescAdd(out, DESC_NORMAL, "Crop: %s (%s)", cname, sname);
        if (fc->frostDamaged) DescAdd(out, DESC_NORMAL, "Frost damaged!");
        if (z > 0) {
            int m = SoilMoistureAt(x, y, z - 1);
            const char* v = CropMoistureVerdict((CropType)fc->cropType, m);
            if (v) DescAdd(out, strcmp(v, "good") == 0 ? DESC_GOOD : DESC_WARN, "Soil for %s: %s", cname, v);
        }
        if (fc->stress >= CROP_STRESS_SHOWS) {
            const CropWater* cw = CropWaterFor((CropType)fc->cropType);
            int m = z > 0 ? SoilMoistureAt(x, y, z - 1) : MOISTURE_BASELINE;
            DescAdd(out, DESC_BAD, "%s (%d%%)", m >= cw->flood ? "Rotting" : "Wilting",
                    fc->stress * 100 / CROP_STRESS_DEATH);
        }
    } else if (fc->desiredCropType != CROP_NONE) {
        DescAdd(out, DESC_NORMAL, "Queued: %s",
                (fc->desiredCropType < CROP_TYPE_COUNT) ? cropNames[fc->desiredCropType] : "?");
    }
    if (fc->weedLevel > WEED_THRESHOLD) DescAdd(out, DESC_NORMAL, "Weeds: heavy (%d)", fc->weedLevel);
    else if (fc->weedLevel > 0) DescAdd(out, DESC_NORMAL, "Weeds: light (%d)", fc->weedLevel);
}

static void DescribeCellFluids(int x, int y, int z, DescLines* out) {
    const WaterCell* water = &WATER(x, y, z);
    if (water->level > 0 || water->isSource || water->isDrain) {
        DescAdd(out, water->isFrozen ? DESC_ICE : DESC_WATER, "Water: %d/7%s",
                water->level, water->isFrozen ? " [FROZEN]" : "");
        if (water->isSource) DescAdd(out, DESC_WATER, "  WATER SOURCE");
        if (water->isDrain) DescAdd(out, DESC_MUTED, "  WATER DRAIN");
        if (water->hasPressure) DescAdd(out, DESC_NORMAL, "  Pressure (z=%d)", water->pressureSourceZ);
    }

    const FireCell* fire = &FIRE(x, y, z);
    if (fire->level > 0 || fire->isSource) {
        DescAdd(out, DESC_WARN, "Fire: %d/7", fire->level);
        if (fire->isSource) DescAdd(out, DESC_WARN, "  FIRE SOURCE");
        if (fire->fuel > 0) DescAdd(out, DESC_NORMAL, "  Fuel: %d", fire->fuel);
    }

    const SteamCell* steam = &STEAM(x, y, z);
    if (steam->level > 0) DescAdd(out, DESC_STEAM, "Steam: %d/7", steam->level);

    const SmokeCell* smoke = &SMOKE(x, y, z);
    if (smoke->level > 0) DescAdd(out, DESC_MUTED, "Smoke: %d/7", smoke->level);
}

void DescribeCell(int x, int y, int z, DescLines* out) {
    out->count = 0;
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    if (!IsExplored(x, y, z)) {
        DescAdd(out, DESC_MUTED, "Unexplored");
        return;
    }

    DescAdd(out, DESC_TITLE, "Cell (%d, %d, z%d)", x, y, z);

    // Type; trees name their wood, burned cells say so
    CellType ct = GRID(x, y, z);
    bool burned = HAS_CELL_FLAG(x, y, z, CELL_FLAG_BURNED);
    MaterialType treeMat = MAT_NONE;
    if (ct == CELL_TREE_TRUNK || ct == CELL_TREE_BRANCH || ct == CELL_TREE_ROOT ||
        ct == CELL_TREE_FELLED || ct == CELL_TREE_LEAVES || ct == CELL_SAPLING) {
        treeMat = GetWallMaterial(x, y, z);
    }
    DescTone typeTone = burned ? DESC_BURNT : DESC_NORMAL;
    const char* burnedTag = burned ? " [BURNED]" : "";
    if (IsWoodMaterial(treeMat)) {
        DescAdd(out, typeTone, "Type: %s (%s)%s", CellName(ct), TreeTypeName(treeMat), burnedTag);
        if (ct == CELL_TREE_TRUNK) {
            int baseZ = z;
            while (baseZ > 0 && GRID(x, y, baseZ - 1) == CELL_TREE_TRUNK) baseZ--;
            uint8_t hs = TREE_HARVEST(x, y, baseZ);
            if (hs > 0) DescAdd(out, DESC_NORMAL, "Harvest: %d/%d", hs, TREE_HARVEST_MAX);
            else DescAdd(out, DESC_NORMAL, "Harvest: depleted");
        }
    } else {
        DescAdd(out, typeTone, "Type: %s%s", CellName(ct), burnedTag);
    }
    if (IsLadderCell(ct) && ONE_WAY(x, y, z) == ONEWAY_UP) DescAdd(out, DESC_INFO, "One-way: up only");
    if (IsLadderCell(ct) && ONE_WAY(x, y, z) == ONEWAY_DOWN) DescAdd(out, DESC_INFO, "One-way: down only");
    // A mover can't stand here (cell_defs.h IsCellWalkableAt): air with nothing under it, or
    // water too deep ("too deep": only the water is in the way). Said only when it can't.
    if (!CellBlocksMovement(ct) && !IsCellWalkableAt(z, y, x)) {
        if (IsCellWalkableAtEx(z, y, x, true)) DescAdd(out, DESC_WARN, "Not walkable: too deep");
        else DescAdd(out, DESC_MUTED, "Not walkable");
    }
    {   // Ownership (places.h): whose home or place this is
        int pl = PlaceAt(x, y, z);
        if (pl > 0) {
            int own = OwnerAt(x, y, z);
            if (own > 0 && strcmp(PlaceName(pl), GroupName(own)) != 0) DescAdd(out, DESC_INFO, "Place: %s (%s)", PlaceName(pl), GroupName(own));
            else DescAdd(out, DESC_INFO, "Place: %s%s", PlaceName(pl), own > 0 ? " (private)" : "");
        }
    }
    if (ct == CELL_DOOR) DescAdd(out, DESC_INFO, "Closed: keeps out smoke, water and cold");
    if (ct == CELL_DOOR_OPEN) DescAdd(out, DESC_WARN, "Open: smoke, water and cold get through");
    if (ct == CELL_DOOR_LOCKED) DescAdd(out, DESC_BAD, "Locked: nobody gets through");
    if (ct == CELL_GATE) DescAdd(out, DESC_INFO, "Gate: people pass, animals don't");
    int fi = GetFurnitureAt(x, y, z);
    if (fi >= 0) {   // furniture: what it holds (a trough's hay, a barrel's fuel)
        const FurnitureDef* fd = GetFurnitureDef(furniture[fi].type);
        if (fd->feedBites > 0) {
            int bites = (int)furnitureFeed[fi];
            DescAdd(out, bites == 0 ? DESC_WARN : DESC_NORMAL, "%s: hay for %d of %d bites%s", fd->name, bites, fd->feedBites,
                    FurnitureNeedsFeed(fi) ? " (to be topped up)" : "");
        } else if (fd->fuelHours > 0.0f) {
            DescAdd(out, furnitureFuel[fi] <= 0.0f ? DESC_WARN : DESC_NORMAL, "%s: fuel for %.1f of %.0f h", fd->name,
                    furnitureFuel[fi], fd->fuelHours);
        }
    }
    if (CellIsDoor(ct) && ONE_WAY(x, y, z) >= ONEWAY_N && ONE_WAY(x, y, z) <= ONEWAY_W) {
        static const char* const ways[] = { "north", "east", "south", "west" };
        DescAdd(out, DESC_INFO, "One-way: pass %s only", ways[ONE_WAY(x, y, z) - ONEWAY_N]);
    }

    // Wall and floor material
    MaterialType wallMat = GetWallMaterial(x, y, z);
    if (wallMat != MAT_NONE && CellBlocksMovement(ct)) {
        DescAdd(out, DESC_NORMAL, "Wall: %s%s", MaterialName(wallMat), IsWallNatural(x, y, z) ? " (natural)" : "");
    }
    MaterialType floorMat = GetFloorMaterial(x, y, z);
    if (floorMat != MAT_NONE) {
        DescAdd(out, DESC_NORMAL, "Floor: %s%s", MaterialName(floorMat), IsFloorNatural(x, y, z) ? " (natural)" : "");
    }

    // Dirt on the floor
    int dirt = GetFloorDirt(x, y, z);
    if (dirt > 0) {
        const char* desc = dirt >= DIRT_CLEAN_THRESHOLD ? "Dirty" :
                           dirt >= DIRT_VISIBLE_THRESHOLD ? "Slightly dirty" : "Trace dirt";
        DescAdd(out, DESC_NORMAL, "Cleanliness: %s (%d%s)", desc, dirt,
                IsStoneMaterial(floorMat) ? ", stone: 50% rate" : "");
    }

    // Room
    const DetectedRoom* room = GetRoom(GetRoomAt(x, y, z));
    if (room) DescAdd(out, DESC_NORMAL, "Room: %s (q: %+.2f)", RoomTypeName(room->type), room->quality);

    DescribeCellFarm(x, y, z, out);

    // Soil moisture (this cell, else the ground below): moisture.h
    {
        int soilZ = IsSoilSurface(x, y, z) ? z : (z > 0 && IsSoilSurface(x, y, z - 1)) ? z - 1 : -1;
        if (soilZ >= 0) {
            int m = MOISTURE(x, y, soilZ);
            SoilState st = SoilMoistureState(m);
            DescTone tone = st == SOIL_PARCHED ? DESC_BAD : st == SOIL_DRY ? DESC_WARN :
                            st >= SOIL_WET ? DESC_INFO : DESC_NORMAL;
            DescAdd(out, tone, "Soil: %s, %s%s (%d%%)", SoilNameAt(x, y, soilZ), SoilStateName(st),
                    IsMuddy(x, y, soilZ) ? ", muddy" : "", m * 100 / MOISTURE_FULL);
        }
    }

    // Temperature and sources
    int temp = GetTemperature(x, y, z);
    int ambient = GetAmbientTemperature(z);
    DescAdd(out, DESC_NORMAL, "Temp: %d C", temp);
    DescAdd(out, DESC_NORMAL, "Ambient: %d C [%+d]", ambient, temp - ambient);
    const TempCell* tc = &TEMPERATURE(x, y, z);
    if (tc->isHeatSource) DescAdd(out, DESC_BAD, "HEAT SOURCE (%d C)", heatSourceTemp);
    if (tc->isColdSource) DescAdd(out, DESC_INFO, "COLD SOURCE (%d C)", coldSourceTemp);

    int tier = GetInsulationTier(x, y, z);
    DescAdd(out, DESC_NORMAL, "Insulation: %s", tier == 2 ? "Stone (5%)" : tier == 1 ? "Wood (20%)" : "Air (100%)");

    DescribeCellFluids(x, y, z, out);
}

// ---------------------------------------------------------------------------
// Water
// ---------------------------------------------------------------------------

void DescribeWater(int x, int y, int z, DescLines* out) {
    out->count = 0;
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    if (!IsExplored(x, y, z)) return;
    const WaterCell* w = &WATER(x, y, z);
    if (w->level == 0 && !w->isSource && !w->isDrain) return;

    DescAdd(out, DESC_WATER, "Water (%d,%d,z%d)", x, y, z);
    DescAdd(out, DESC_NORMAL, "Level: %d/7", w->level);
    DescAdd(out, DESC_NORMAL, "Speed: %.0f%%", GetWaterSpeedMultiplier(x, y, z) * 100);
    if (w->isSource) DescAdd(out, DESC_ICE, "SOURCE");
    if (w->isDrain) DescAdd(out, DESC_MUTED, "DRAIN");
    if (w->hasPressure) {
        DescAdd(out, DESC_MILD, "Pressure (src z=%d)", w->pressureSourceZ);
        DescAdd(out, DESC_NORMAL, "Max rise: z=%d", w->pressureSourceZ - 1);
    }
    if (w->stable) DescAdd(out, DESC_MUTED, "[stable]");
}

// ---------------------------------------------------------------------------
// Blueprint
// ---------------------------------------------------------------------------

void DescribeBlueprint(int idx, DescLines* out) {
    out->count = 0;
    if (idx < 0 || idx >= MAX_BLUEPRINTS || !blueprints[idx].active) return;
    const Blueprint* bp = &blueprints[idx];
    static const char* stateNames[] = {"Awaiting materials", "Ready to build", "Building", "Clearing"};
    static const DescTone stateTones[] = {DESC_WARN, DESC_GOOD, DESC_INFO, DESC_WARN};

    const ConstructionRecipe* recipe = GetConstructionRecipe(bp->recipeIndex);
    DescAdd(out, DESC_TITLE, "%s (%d,%d,%d)", recipe ? recipe->name : "Construction", bp->x, bp->y, bp->z);
    if (bp->state < 4) DescAdd(out, stateTones[bp->state], "Status: %s", stateNames[bp->state]);
    else DescAdd(out, DESC_NORMAL, "Status: ?");

    // Delivered materials for the current stage
    if (recipe && bp->stage < recipe->stageCount) {
        const ConstructionStage* stage = &recipe->stages[bp->stage];
        for (int s = 0; s < stage->inputCount; s++) {
            const ConstructionInput* input = &stage->inputs[s];
            const char* name = input->anyBuildingMat ? "Building Mat" : ItemName(input->alternatives[0].itemType);
            DescAdd(out, DESC_STEAM, "  %s: %d/%d", name, bp->stageDeliveries[s].deliveredCount, input->count);
        }
    }
    if (recipe && recipe->stageCount > 1) {
        DescAdd(out, DESC_NORMAL, "Stage: %d/%d", bp->stage + 1, recipe->stageCount);
    }

    // What it waits for
    if (bp->state == BLUEPRINT_CLEARING) {
        DescAdd(out, DESC_WARN, "Clearing items from site");
    } else if (bp->state == BLUEPRINT_AWAITING_MATERIALS) {
        DescAdd(out, DESC_MUTED, "Waiting for hauler");
    } else if (bp->state == BLUEPRINT_READY_TO_BUILD) {
        DescAdd(out, DESC_MUTED, "Waiting for builder");
    } else if (bp->state == BLUEPRINT_BUILDING) {
        if (bp->assignedBuilder >= 0) DescAdd(out, DESC_GOOD, "Builder: Mover #%d", bp->assignedBuilder);
        DescAdd(out, DESC_NORMAL, "Progress: %d%%", (int)(bp->progress * 100));
    }
}

// ---------------------------------------------------------------------------
// Designation
// ---------------------------------------------------------------------------

static const struct { const char* name; const char* worker; } designationText[DESIGNATION_TYPE_COUNT] = {
    [DESIGNATION_NONE]           = {"None",           "Worker"},
    [DESIGNATION_MINE]           = {"Mining",         "Miner"},
    [DESIGNATION_CHANNEL]        = {"Channeling",     "Digger"},
    [DESIGNATION_DIG_RAMP]       = {"Dig Ramp",       "Digger"},
    [DESIGNATION_REMOVE_FLOOR]   = {"Remove Floor",   "Worker"},
    [DESIGNATION_REMOVE_RAMP]    = {"Remove Ramp",    "Worker"},
    [DESIGNATION_CHOP]           = {"Chop Tree",      "Woodcutter"},
    [DESIGNATION_CHOP_FELLED]    = {"Chop Felled",    "Woodcutter"},
    [DESIGNATION_GATHER_SAPLING] = {"Gather Sapling", "Gatherer"},
    [DESIGNATION_PLANT_SAPLING]  = {"Plant Sapling",  "Planter"},
    [DESIGNATION_GATHER_GRASS]   = {"Gather Grass",   "Gatherer"},
    [DESIGNATION_GATHER_REEDS]   = {"Gather Reeds",   "Gatherer"},
    [DESIGNATION_GATHER_TREE]    = {"Gather Tree",    "Gatherer"},
    [DESIGNATION_CLEAN]          = {"Clean",          "Cleaner"},
    [DESIGNATION_HARVEST_BERRY]  = {"Harvest Berries","Gatherer"},
    [DESIGNATION_KNAP]           = {"Knap Stone",     "Knapper"},
    [DESIGNATION_DIG_ROOTS]      = {"Dig Roots",      "Digger"},
    [DESIGNATION_EXPLORE]        = {"Explore",        "Explorer"},
    [DESIGNATION_FARM]           = {"Farm",           "Farmer"},
    [DESIGNATION_REMOVE_BELT]    = {"Remove Belt",    "Worker"},
    [DESIGNATION_BLAST]          = {"Blast",          "Blaster"},
    [DESIGNATION_CLOSE_DOOR]     = {"Close Door",     "Worker"},
    [DESIGNATION_OPEN_DOOR]      = {"Open Door",      "Worker"},
    [DESIGNATION_PULL_LEVER]     = {"Pull Lever",     "Worker"},
    [DESIGNATION_WORK_PUMP]      = {"Work Pump",      "Worker"},
};

const char* DesignationDisplayName(int type) {
    if (type < 0 || type >= DESIGNATION_TYPE_COUNT || !designationText[type].name) return "Unknown";
    return designationText[type].name;
}

// Hard tool requirement for the job a designation creates ("Needs cutting:2 tool")
static void DescribeDesignationTool(const Designation* des, int x, int y, int z, DescLines* out) {
    if (!toolRequirementsEnabled) return;
    static const char* qualityNames[] = {
        [QUALITY_CUTTING] = "cutting", [QUALITY_HAMMERING] = "hammering", [QUALITY_DIGGING] = "digging",
        [QUALITY_SAWING] = "sawing", [QUALITY_FINE] = "fine",
    };
    int jobType = -1;
    switch (des->type) {
        case DESIGNATION_MINE:        jobType = JOBTYPE_MINE; break;
        case DESIGNATION_CHANNEL:     jobType = JOBTYPE_CHANNEL; break;
        case DESIGNATION_DIG_RAMP:    jobType = JOBTYPE_DIG_RAMP; break;
        case DESIGNATION_CHOP:        jobType = JOBTYPE_CHOP; break;
        case DESIGNATION_CHOP_FELLED: jobType = JOBTYPE_CHOP_FELLED; break;
        default: return;
    }
    // Channel digs the level below
    MaterialType mat = GetWallMaterial(x, y, (des->type == DESIGNATION_CHANNEL && z > 0) ? z - 1 : z);
    JobToolReq req = GetJobToolRequirement(jobType, mat);
    if (req.hasRequirement && !req.isSoft && req.minLevel > 0) {
        DescAdd(out, DESC_NORMAL, "Needs %s:%d tool", qualityNames[req.qualityType], req.minLevel);
    }
}

void DescribeDesignation(int x, int y, int z, DescLines* out) {
    out->count = 0;
    if (x < 0 || x >= gridWidth || y < 0 || y >= gridHeight || z < 0 || z >= gridDepth) return;
    if (!IsExplored(x, y, z)) return;
    const Designation* des = GetDesignation(x, y, z);
    if (!des || des->type == DESIGNATION_NONE) return;
    const char* worker = (des->type < DESIGNATION_TYPE_COUNT && designationText[des->type].worker)
                         ? designationText[des->type].worker : "Worker";

    DescAdd(out, DESC_TITLE, "%s (%d,%d,%d)", DesignationDisplayName(des->type), x, y, z);
    DescAdd(out, DESC_NORMAL, "Target: %s", CellName(GRID(x, y, z)));
    if (des->assignedMover >= 0) {
        DescAdd(out, DESC_GOOD, "%s: Mover #%d", worker, des->assignedMover);
        DescAdd(out, DESC_NORMAL, "Progress: %d%%", (int)(des->progress * 100));
    } else if (des->unreachableCooldown > 0) {
        DescAdd(out, DESC_BAD, "Unreachable (%.1fs)", des->unreachableCooldown);
    } else {
        DescAdd(out, DESC_MUTED, "Waiting for %s", worker);
        DescribeDesignationTool(des, x, y, z, out);
    }
}

// ---------------------------------------------------------------------------
// Workshop
// ---------------------------------------------------------------------------

static const Workshop* ActiveWorkshop(int wsIdx) {
    if (wsIdx < 0 || wsIdx >= MAX_WORKSHOPS || !workshops[wsIdx].active) return NULL;
    return &workshops[wsIdx];
}

// Any unreserved item on the workshop's level that this input accepts
static bool InputAvailable(const Workshop* ws, const Recipe* recipe, int which, bool needUnreserved) {
    ItemType type = which == 1 ? recipe->inputType : which == 2 ? recipe->inputType2 : recipe->inputType3;
    if (which > 1 && type == ITEM_NONE) return true;   // not needed
    for (int i = 0; i < itemHighWaterMark; i++) {
        const Item* item = &items[i];
        if (!item->active || (int)item->z != ws->z) continue;
        if (needUnreserved && item->reservedBy != -1) continue;
        if (which == 1 ? RecipeInputMatches(recipe, item) : item->type == type) return true;
    }
    return false;
}

static const Recipe* BillRecipe(const Workshop* ws, const Bill* bill) {
    int recipeCount;
    const Recipe* recipes = GetRecipesForWorkshop(ws->type, &recipeCount);
    return (bill->recipeIdx >= 0 && bill->recipeIdx < recipeCount) ? &recipes[bill->recipeIdx] : NULL;
}

// Never NULL: a recipe matching a kind of item (compost: anything compostable) has no input type
static const char* RecipeInputName(const Recipe* r, int which) {
    if (which == 1 && r->inputItemMatch == ITEM_MATCH_ANY_FUEL) return "Any Fuel";
    if (which == 1 && r->inputItemMatch == ITEM_MATCH_ANY_COMPOSTABLE) return "Compostables";
    const char* n = ItemName(which == 1 ? r->inputType : which == 2 ? r->inputType2 : r->inputType3);
    return n ? n : "?";
}

void DescribeWorkshopStatus(int wsIdx, DescLines* out) {
    out->count = 0;
    const Workshop* ws = ActiveWorkshop(wsIdx);
    if (!ws) return;
    const char* typeName = (ws->type < WORKSHOP_TYPE_COUNT) ? workshopDefs[ws->type].displayName : "Unknown";
    DescAdd(out, DESC_TITLE, "%s Workshop #%d", typeName, wsIdx);
    DescAdd(out, DESC_NORMAL, "Position: (%d, %d, z%d)", ws->x, ws->y, ws->z);

    if (ws->markedForDeconstruct) {
        if (ws->assignedDeconstructor >= 0) DescAdd(out, DESC_BAD, "DECONSTRUCTING (Mover #%d)", ws->assignedDeconstructor);
        else DescAdd(out, DESC_BAD, "MARKED FOR DECONSTRUCTION");
    }
    if (ws->assignedCrafter >= 0) DescAdd(out, DESC_GOOD, "Crafter: Mover #%d", ws->assignedCrafter);
    else DescAdd(out, DESC_MUTED, "Crafter: None");

    // Problem states (working is silent); details are about the first bill
    const Recipe* first = ws->billCount > 0 ? BillRecipe(ws, &ws->bills[0]) : NULL;
    switch (ws->visualState) {
        case WORKSHOP_VISUAL_OUTPUT_FULL:
            DescAdd(out, DESC_SOFT_BAD, "Status: Output Blocked");
            if (first && first->outputType != ITEM_NONE) {
                DescAdd(out, DESC_SOFT_WARN, "  Output blocked: %s (x%d)", ItemName(first->outputType), first->outputCount);
                DescAdd(out, DESC_MILD, "  Hint: Build stockpile accepting %s", ItemName(first->outputType));
            }
            break;
        case WORKSHOP_VISUAL_INPUT_EMPTY:
            DescAdd(out, DESC_MILD, "Status: Waiting for Input");
            if (first) {
                if (!InputAvailable(ws, first, 1, true))
                    DescAdd(out, DESC_SOFT_WARN, "  Waiting for: %s (x%d)", RecipeInputName(first, 1), first->inputCount);
                if (!InputAvailable(ws, first, 2, true))
                    DescAdd(out, DESC_SOFT_WARN, "  Waiting for: %s (x%d)", RecipeInputName(first, 2), first->inputCount2);
                if (!InputAvailable(ws, first, 3, true))
                    DescAdd(out, DESC_SOFT_WARN, "  Waiting for: %s (x%d)", RecipeInputName(first, 3), first->inputCount3);
                if (first->fuelRequired > 0 && !WorkshopHasFuelForRecipe(&workshops[wsIdx], 100))
                    DescAdd(out, DESC_SOFT_WARN, "  Waiting for: Fuel (any burnable item)");
            }
            break;
        case WORKSHOP_VISUAL_NO_WORKER:
            DescAdd(out, DESC_MUTED, "Status: No Worker Assigned");
            break;
        case WORKSHOP_VISUAL_WORKING:
            break;
    }

    if (workshopDefs[ws->type].passive) {
        if (ws->passiveReady) DescAdd(out, DESC_WARN, "Status: Burning (%.0f%%)", ws->passiveProgress * 100.0f);
        else DescAdd(out, DESC_MUTED, "Status: Not ignited");
    }
}

void DescribeWorkshopBill(int wsIdx, int billIdx, bool marked, DescLines* out) {
    const Workshop* ws = ActiveWorkshop(wsIdx);
    if (!ws || billIdx < 0 || billIdx >= ws->billCount) return;
    static const char* modeNames[] = {"Do X times", "Do until X", "Do forever"};
    const Bill* bill = &ws->bills[billIdx];
    const Recipe* recipe = BillRecipe(ws, bill);

    char status[32] = "";
    if (bill->suspended && bill->suspendedNoStorage) snprintf(status, sizeof(status), " [NO STORAGE]");
    else if (bill->suspended) snprintf(status, sizeof(status), " [PAUSED]");
    else if (bill->mode == BILL_DO_X_TIMES) snprintf(status, sizeof(status), " (%d/%d)", bill->completedCount, bill->targetCount);
    else if (bill->mode == BILL_DO_UNTIL_X)
        snprintf(status, sizeof(status), " (%d/%d)", recipe ? CountItemsInStockpiles(recipe->outputType) : 0, bill->targetCount);

    DescTone tone = bill->suspended ? (bill->suspendedNoStorage ? DESC_WARN : DESC_BAD) : DESC_BILL;
    DescAdd(out, tone, "%c%d. %s (%s)%s", marked ? '>' : ' ', billIdx + 1, recipe ? recipe->name : "Unknown",
            bill->mode < 3 ? modeNames[bill->mode] : "?", status);

    // Why it can't run yet: missing inputs or fuel (only while nobody is crafting)
    if (recipe && !bill->suspended && ws->assignedCrafter < 0) {
        bool in1 = InputAvailable(ws, recipe, 1, false);
        bool in2 = InputAvailable(ws, recipe, 2, false);
        bool in3 = InputAvailable(ws, recipe, 3, false);
        bool fuel = recipe->fuelRequired <= 0 || WorkshopHasFuelForRecipe(&workshops[wsIdx], 100);
        if (!in1 || !in2 || !in3 || !fuel) {
            char needs[128] = "    Needs:";
            bool prev = false;
            if (!in1) { strncat(needs, " ", sizeof(needs) - strlen(needs) - 1);
                        strncat(needs, RecipeInputName(recipe, 1), sizeof(needs) - strlen(needs) - 1); prev = true; }
            if (!in2) { strncat(needs, prev ? " +" : " ", sizeof(needs) - strlen(needs) - 1);
                        strncat(needs, RecipeInputName(recipe, 2), sizeof(needs) - strlen(needs) - 1); prev = true; }
            if (!in3) { strncat(needs, prev ? " +" : " ", sizeof(needs) - strlen(needs) - 1);
                        strncat(needs, RecipeInputName(recipe, 3), sizeof(needs) - strlen(needs) - 1); prev = true; }
            if (!fuel) strncat(needs, prev ? " + fuel" : " fuel", sizeof(needs) - strlen(needs) - 1);
            DescAdd(out, DESC_SOFT_BAD, "%s", needs);
        }
    }
}

// What a bill's recipe is missing to start: "Clay + fuel" (empty: nothing)
static void BillMissing(int wsIdx, const Recipe* recipe, char* out, size_t size) {
    const Workshop* ws = &workshops[wsIdx];
    out[0] = 0;
    size_t len = 0;
    for (int which = 1; which <= 3; which++) {
        if (InputAvailable(ws, recipe, which, false)) continue;
        len += (size_t)snprintf(out + len, size - len, "%s%s", len ? " + " : "", RecipeInputName(recipe, which));
        if (len >= size) return;
    }
    if (recipe->fuelRequired > 0 && !WorkshopHasFuelForRecipe(&workshops[wsIdx], 100))
        snprintf(out + len, size - len, "%sfuel", len ? " + " : "");
}

void DescribeWorkshopCard(int wsIdx, DescWorkshopCard* out) {
    memset(out, 0, sizeof(*out));
    out->progress = -1.0f;
    const Workshop* ws = ActiveWorkshop(wsIdx);
    if (!ws) return;
    out->title.tone = DESC_TITLE;
    snprintf(out->title.text, DESC_LINE_LEN, "%s", ws->type < WORKSHOP_TYPE_COUNT ? workshopDefs[ws->type].displayName : "Workshop");

    // Status: who works it and on what, else why nothing happens
    DescLine* st = &out->status;
    const Recipe* first = ws->billCount > 0 ? BillRecipe(ws, &ws->bills[0]) : NULL;
    const Job* job = NULL;
    if (ws->assignedCrafter >= 0 && ws->assignedCrafter < moverCount && movers[ws->assignedCrafter].currentJobId >= 0)
        job = GetJob(movers[ws->assignedCrafter].currentJobId);
    if (job && job->targetWorkshop != wsIdx) job = NULL;
    if (ws->markedForDeconstruct) {
        st->tone = DESC_BAD;
        if (ws->assignedDeconstructor >= 0) snprintf(st->text, DESC_LINE_LEN, "%s is taking it down", MoverDisplayName(ws->assignedDeconstructor));
        else snprintf(st->text, DESC_LINE_LEN, "To be taken down");
    } else if (workshopDefs[ws->type].passive && ws->passiveReady) {
        st->tone = DESC_WARN;
        snprintf(st->text, DESC_LINE_LEN, "Burning");
        out->progress = ws->passiveProgress;
    } else if (ws->assignedCrafter >= 0) {
        const char* who = MoverDisplayName(ws->assignedCrafter);
        const Recipe* r = job ? BillRecipe(ws, &ws->bills[job->targetBillIdx < ws->billCount && job->targetBillIdx >= 0 ? job->targetBillIdx : 0]) : first;
        st->tone = DESC_GOOD;
        if (job && job->step == CRAFT_STEP_WORKING) {
            snprintf(st->text, DESC_LINE_LEN, "%s: %s", who, r ? r->name : "working");
            out->progress = job->progress;
        } else if (job && r) {
            int s = job->step;
            const char* what = (s >= CRAFT_STEP_MOVING_TO_FUEL) ? "fuel"
                             : (s >= CRAFT_STEP_MOVING_TO_INPUT3) ? RecipeInputName(r, 3)
                             : (s >= CRAFT_STEP_MOVING_TO_INPUT2) ? RecipeInputName(r, 2) : RecipeInputName(r, 1);
            snprintf(st->text, DESC_LINE_LEN, "%s is fetching %s", who, what);
        } else {
            snprintf(st->text, DESC_LINE_LEN, "%s is on the way", who);
        }
    } else if (ws->billCount == 0) {
        st->tone = DESC_MUTED;
        snprintf(st->text, DESC_LINE_LEN, workshopDefs[ws->type].passive ? "Not lit: add a bill below" : "Idle: add a bill below");
    } else if (ws->visualState == WORKSHOP_VISUAL_OUTPUT_FULL && first && first->outputType != ITEM_NONE) {
        st->tone = DESC_SOFT_BAD;
        snprintf(st->text, DESC_LINE_LEN, "Output blocked: no stockpile takes %s", ItemName(first->outputType));
    } else if (ws->visualState == WORKSHOP_VISUAL_INPUT_EMPTY && first) {
        char miss[96];
        BillMissing(wsIdx, first, miss, sizeof(miss));
        st->tone = DESC_MILD;
        snprintf(st->text, DESC_LINE_LEN, miss[0] ? "Waiting for %s" : "Waiting for materials", miss);
    } else if (ws->visualState == WORKSHOP_VISUAL_NO_WORKER) {
        st->tone = DESC_MUTED;
        snprintf(st->text, DESC_LINE_LEN, "Nobody to work it");
    } else {
        st->tone = DESC_MUTED;
        snprintf(st->text, DESC_LINE_LEN, "Ready, waiting for a worker");
    }

    // Bills
    for (int b = 0; b < ws->billCount && b < DESC_CARD_BILLS; b++) {
        const Bill* bill = &ws->bills[b];
        const Recipe* recipe = BillRecipe(ws, bill);
        DescBillCard* c = &out->bills[out->billCount++];
        c->name.tone = bill->suspended ? DESC_MUTED : DESC_NORMAL;
        snprintf(c->name.text, DESC_LINE_LEN, "%s", recipe ? recipe->name : "Unknown");
        if (bill->suspended) {
            c->paused.tone = bill->suspendedNoStorage ? DESC_WARN : DESC_MUTED;
            snprintf(c->paused.text, DESC_LINE_LEN, bill->suspendedNoStorage ? "No storage" : "Paused");
        }
        c->count.tone = DESC_INFO;
        if (bill->mode == BILL_DO_X_TIMES) {
            snprintf(c->count.text, DESC_LINE_LEN, "%d/%d", bill->completedCount, bill->targetCount);
            if (bill->completedCount >= bill->targetCount) c->count.tone = DESC_GOOD;
        } else if (bill->mode == BILL_DO_UNTIL_X) {
            int have = recipe ? CountItemsInStockpiles(recipe->outputType) : 0;
            snprintf(c->count.text, DESC_LINE_LEN, "have %d/%d", have, bill->targetCount);
            if (have >= bill->targetCount) c->count.tone = DESC_GOOD;
        }
        if (recipe && !bill->suspended && ws->assignedCrafter < 0) {
            char miss[96];
            BillMissing(wsIdx, recipe, miss, sizeof(miss));
            if (miss[0]) { c->needs.tone = DESC_SOFT_BAD; snprintf(c->needs.text, DESC_LINE_LEN, "needs %s", miss); }
        }
    }

    // Inputs from
    out->links.tone = DESC_INFO;
    if (ws->linkedInputCount == 0) {
        out->links.tone = DESC_MUTED;
        snprintf(out->links.text, DESC_LINE_LEN, "Takes from any stockpile");
    } else {
        size_t len = (size_t)snprintf(out->links.text, DESC_LINE_LEN, "Takes from stockpile");
        for (int i = 0; i < ws->linkedInputCount && len < DESC_LINE_LEN; i++)
            len += (size_t)snprintf(out->links.text + len, DESC_LINE_LEN - len, "%s #%d", i ? "," : "", ws->linkedInputStockpiles[i]);
    }
}

void DescribeWorkshopLinks(int wsIdx, DescLines* out) {
    const Workshop* ws = ActiveWorkshop(wsIdx);
    if (!ws) return;
    DescAdd(out, DESC_NORMAL, "Linked Input Stockpiles:");
    if (ws->linkedInputCount == 0) {
        DescAdd(out, DESC_MUTED, "  (none)");
        return;
    }
    for (int i = 0; i < ws->linkedInputCount; i++) {
        int sp = ws->linkedInputStockpiles[i];
        if (sp >= 0 && sp < MAX_STOCKPILES && stockpiles[sp].active)
            DescAdd(out, DESC_GOOD, "  [%d] Stockpile #%d (Pri:%d)", i + 1, sp, stockpiles[sp].priority);
        else
            DescAdd(out, DESC_BAD, "  [%d] <invalid #%d>", i + 1, sp);
    }
}

void WorkshopRecipeSummary(int wsIdx, int recipeIdx, char* buf, size_t size) {
    buf[0] = '\0';
    const Workshop* ws = ActiveWorkshop(wsIdx);
    if (!ws) return;
    int recipeCount;
    const Recipe* recipes = GetRecipesForWorkshop(ws->type, &recipeCount);
    if (recipeIdx < 0 || recipeIdx >= recipeCount) return;
    const Recipe* r = &recipes[recipeIdx];
    char output[64];
    if (r->outputType == ITEM_NONE) snprintf(output, sizeof(output), "Products");
    else if (r->outputType2 != ITEM_NONE) snprintf(output, sizeof(output), "%s+%s", ItemName(r->outputType), ItemName(r->outputType2));
    else snprintf(output, sizeof(output), "%s", ItemName(r->outputType));
    if (r->inputType3 != ITEM_NONE)
        snprintf(buf, size, "%s (%s+%s+%s -> %s)", r->name, RecipeInputName(r, 1), RecipeInputName(r, 2), RecipeInputName(r, 3), output);
    else if (r->inputType2 != ITEM_NONE)
        snprintf(buf, size, "%s (%s+%s -> %s)", r->name, RecipeInputName(r, 1), RecipeInputName(r, 2), output);
    else
        snprintf(buf, size, "%s (%s -> %s)", r->name, RecipeInputName(r, 1), output);
}

// ---------------------------------------------------------------------------
// Stockpile
// ---------------------------------------------------------------------------

void DescFillMeter(char* out, size_t outSize, float ratio, int width) {
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;
    if (width > 28) width = 28;
    int filled = (int)(ratio * width + 0.5f);
    if (filled > width) filled = width;
    char bar[32];
    int idx = 0;
    bar[idx++] = '[';
    for (int i = 0; i < width; i++) bar[idx++] = (i < filled) ? '|' : ' ';
    bar[idx++] = ']';
    bar[idx] = '\0';
    snprintf(out, outSize, "%s %d%%", bar, (int)(ratio * 100.0f + 0.5f));
}

void DescribeMechanism(int idx, DescLines* out) {
    out->count = 0;
    if (idx < 0 || idx >= MAX_MECHANISMS || mechanisms[idx].kind == MECH_NONE) return;
    const Mechanism* m = &mechanisms[idx];
    bool lever = m->kind == MECH_LEVER;
    DescAdd(out, DESC_TITLE, "%s", lever ? "Lever" : "Pressure plate");
    DescAdd(out, m->on ? DESC_GOOD : DESC_MUTED, "%s", lever ? (m->on ? "On (pulled)" : "Off")
                                                              : (m->on ? "Pressed: on" : "Up: off"));
    if (!lever) DescAdd(out, DESC_INFO, "Held down by a weight of %d (a person or animal 1, an item its stack)", plateWeight);
    if (lever && DESIGNATION(m->x, m->y, m->z).type == DESIGNATION_PULL_LEVER) DescAdd(out, DESC_WARN, "Marked: a worker will pull it");
    int n = 0;
    for (int l = 0; l < MAX_MECH_LINKS; l++) {
        const MechLink* k = &mechLinks[l];
        if (k->src != idx) continue;
        const char* what = MechTargetName(k->x, k->y, k->z);
        const char* state = MechTargetStateName(k->x, k->y, k->z);
        DescAdd(out, what ? DESC_NORMAL : DESC_MUTED, "-> %s at %d,%d: %s%s%s", what ? what : "(gone)", k->x, k->y,
                state ? state : "-", k->invert ? ", inverted" : "",
                MechLockWaiting(k->x, k->y, k->z) ? ", waiting to lock" : "");
        n++;
    }
    if (n == 0) DescAdd(out, DESC_MUTED, "Not linked: Link, then click doors or valves");
    else DescAdd(out, DESC_INFO, "On: %s. Off: %s.", "doors open, valves open", "doors lock, valves shut");
}

void DescribeStockpile(int spIdx, DescLines* out) {
    out->count = 0;
    if (spIdx < 0 || spIdx >= MAX_STOCKPILES || !stockpiles[spIdx].active) return;
    const Stockpile* sp = &stockpiles[spIdx];

    int totalItems = 0, activeCells = 0;
    for (int i = 0; i < sp->width * sp->height; i++) {
        if (!sp->cells[i]) continue;
        activeCells++;
        totalItems += sp->slotCounts[i];
    }

    DescAdd(out, DESC_TITLE, "Stockpile #%d", spIdx);
    if (stockpileForSale[spIdx]) {   // a shop (money.h)
        char mb[24];
        DescAdd(out, DESC_GOOD, "For sale, till: %s", MoneyFormat(stockpileTill[spIdx], mb, sizeof mb));
    }
    DescAdd(out, DESC_NORMAL, "Priority: %d", sp->priority);
    DescAdd(out, DESC_NORMAL, "Stack size: %d", sp->maxStackSize);
    if (sp->maxContainers > 0)
        DescAdd(out, DESC_NORMAL, "Containers: %d/%d", CountInstalledContainers(spIdx), sp->maxContainers);
    DescAdd(out, IsStockpileOverfull(spIdx) ? DESC_BAD : DESC_NORMAL, "Storage: %d/%d (%d cells)",
            totalItems, activeCells * sp->maxStackSize, activeCells);
    char meter[48];
    DescFillMeter(meter, sizeof(meter), GetStockpileFillRatio(spIdx), 10);
    DescAdd(out, DESC_NORMAL, "Fill: %s", meter);
}

void DescribeStockpileCard(int spIdx, DescStockpileCard* out) {
    memset(out, 0, sizeof(*out));
    if (spIdx < 0 || spIdx >= MAX_STOCKPILES || !stockpiles[spIdx].active) return;
    const Stockpile* sp = &stockpiles[spIdx];

    // Count per item type over the slots
    static int perType[ITEM_TYPE_COUNT];
    memset(perType, 0, sizeof(perType));
    for (int i = 0; i < sp->width * sp->height; i++) {
        if (!sp->cells[i]) continue;
        out->cells++;
        out->used += sp->slotCounts[i];
        int t = sp->slotTypes[i];
        if (t >= 0 && t < ITEM_TYPE_COUNT && sp->slotCounts[i] > 0) perType[t] += sp->slotCounts[i];
    }
    out->capacity = out->cells * sp->maxStackSize;
    out->fill = GetStockpileFillRatio(spIdx);
    out->fillTone = IsStockpileOverfull(spIdx) ? DESC_BAD : DESC_GOOD;

    out->title.tone = DESC_TITLE;
    snprintf(out->title.text, DESC_LINE_LEN, "Stockpile #%d", spIdx);
    if (stockpileForSale[spIdx]) {   // a shop (money.h)
        char mb[24];
        out->shop.tone = DESC_GOOD;
        snprintf(out->shop.text, DESC_LINE_LEN, "For sale, till: %s", MoneyFormat(stockpileTill[spIdx], mb, sizeof mb));
    }

    // Holds: the biggest few, then how many other kinds
    int kinds = 0;
    for (int t = 0; t < ITEM_TYPE_COUNT; t++) if (perType[t] > 0) kinds++;
    out->holds.tone = kinds ? DESC_INFO : DESC_MUTED;
    if (kinds == 0) { snprintf(out->holds.text, DESC_LINE_LEN, "Empty"); return; }
    char* h = out->holds.text;
    size_t len = (size_t)snprintf(h, DESC_LINE_LEN, "Holds: ");
    int shown = 0;
    while (shown < 3) {
        int best = -1;
        for (int t = 0; t < ITEM_TYPE_COUNT; t++) if (perType[t] > 0 && (best < 0 || perType[t] > perType[best])) best = t;
        if (best < 0) break;
        len += (size_t)snprintf(h + len, DESC_LINE_LEN - len, "%s%s %d", shown ? ", " : "", ItemName(best), perType[best]);
        perType[best] = 0;
        shown++;
        if (len >= DESC_LINE_LEN) break;
    }
    if (kinds > shown && len < DESC_LINE_LEN)
        snprintf(h + len, DESC_LINE_LEN - len, ", %d more kind%s", kinds - shown, kinds - shown > 1 ? "s" : "");
}

// ---------------------------------------------------------------------------
// Town lot
// ---------------------------------------------------------------------------

// One person in a lot's list: name, hunger, and for a worker whether they are at work now
static void DescribeLotPerson(int m, int lot, bool worker, DescLines* out) {
    DescTone tone;
    const char* hunger = HungerLabel(movers[m].hunger, &tone);
    const TownLot* L = &townLots[lot];
    int mx = (int)(movers[m].x / CELL_SIZE), my = (int)(movers[m].y / CELL_SIZE);
    bool here = (int)movers[m].z == L->z && mx >= L->x1 && mx <= L->x2 && my >= L->y1 && my <= L->y2;
    const char* where = here ? (worker ? "at work" : "at home") : "out";
    DescAdd(out, tone == DESC_GOOD || tone == DESC_GREAT ? DESC_NORMAL : tone, "  %s: %s, %s", MoverDisplayName(m), hunger, where);
}

void DescribeLot(int lot, DescLines* out) {
    out->count = 0;
    if (lot < 0 || lot >= townLotHighWater || !townLots[lot].active) return;
    const TownLot* L = &townLots[lot];
    DescAdd(out, DESC_TITLE, "%s #%d", TownLotKindName(L->kind), lot);
    DescAdd(out, DESC_MUTED, "%dx%d lot", L->x2 - L->x1 + 1, L->y2 - L->y1 + 1);
    switch (L->kind) {
        case LOT_HOME:
        case LOT_BARRACKS: {
            int people = TownResidents(lot);
            DescAdd(out, people < L->beds ? DESC_INFO : DESC_NORMAL, "Beds: %d (%d free)", L->beds, L->beds - people);
            for (int m = 0; m < moverCount; m++)
                if (movers[m].active && TownHomeOf(m) == lot) DescribeLotPerson(m, lot, false, out);
            int bread = TownLotStock(lot, ITEM_BREAD);
            if (TownLotCount(LOT_MARKET) > 0) DescAdd(out, DESC_MUTED, "Bread: from the supermarket (%d left here)", bread);
            else DescAdd(out, bread == 0 ? DESC_WARN : DESC_NORMAL, "Pantry: %d bread", bread);
            break;
        }
        case LOT_WORK:
        case LOT_MILL: {
            bool open = TownLotOpen(lot);
            if (townOpenHour == 0 && townCloseHour == 24) DescAdd(out, DESC_GOOD, "Open round the clock");
            else DescAdd(out, open ? DESC_GOOD : DESC_MUTED, "%s, %d-%d h", open ? "Open" : "Closed", townOpenHour, townCloseHour);
            int workers = TownWorkers(lot);
            DescAdd(out, workers < L->beds ? DESC_WARN : DESC_NORMAL, "Jobs: %d of %d filled", workers, L->beds);
            for (int m = 0; m < moverCount; m++)
                if (movers[m].active && TownJobOf(m) == lot) DescribeLotPerson(m, lot, true, out);
            int made = 0, units = 0;   // batches, and what they made (recipe output count)
            for (int i = 0; i < L->wsCount; i++) {
                const Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->billCount == 0) continue;
                int rc;
                const Recipe* rs = GetRecipesForWorkshop(w->type, &rc);
                int r = w->bills[0].recipeIdx;
                made += w->bills[0].completedCount;
                if (r >= 0 && r < rc) units += w->bills[0].completedCount * rs[r].outputCount;
            }
            if (L->kind == LOT_WORK) {
                DescAdd(out, DESC_NORMAL, "Flour in store: %d", TownLotStock(lot, ITEM_FLOUR));
                DescAdd(out, DESC_NORMAL, "Bread on the shelf: %d", TownLotStock(lot, ITEM_BREAD));
                DescAdd(out, DESC_INFO, "Baked so far: %d batches (%d loaves)", made, units);
                DescAdd(out, DESC_MUTED, "Bakes up to %d loaves in town (%d days of what was used lately)", TownBakeTargetNow(), townBreadDays);
            } else {
                DescAdd(out, DESC_NORMAL, "Wheat in the granary: %d", TownLotStock(lot, ITEM_WHEAT));
                DescAdd(out, DESC_INFO, "Ground so far: %d batches (%d flour)", made, units);
            }
            break;
        }
        case LOT_FARM:
        case LOT_BEET_FARM:
        case LOT_FLAX_FARM: {
            CropType crop = (CropType)TownFarmCrop(lot);
            bool open = TownLotOpen(lot);
            if (townOpenHour == 0 && townCloseHour == 24) DescAdd(out, DESC_GOOD, "Open round the clock");
            else DescAdd(out, open ? DESC_GOOD : DESC_MUTED, "%s, %d-%d h", open ? "Open" : "Closed", townOpenHour, townCloseHour);
            int hands = TownWorkers(lot);
            DescAdd(out, hands < L->beds ? DESC_WARN : DESC_NORMAL, "Farmhands: %d of %d", hands, L->beds);
            for (int m = 0; m < moverCount; m++)
                if (movers[m].active && TownJobOf(m) == lot) DescribeLotPerson(m, lot, true, out);
            TownFarmStats st = TownFarmStatsOf(lot);
            DescAdd(out, DESC_NORMAL, "Field: %d cells", st.fields);
            DescAdd(out, DESC_GOOD, "  growing %d, ripe %d", st.growing, st.ripe);
            DescAdd(out, st.waiting > st.fields / 2 ? DESC_WARN : DESC_MUTED, "  waiting to be planted %d", st.waiting);
            if (st.tilled < st.fields) DescAdd(out, DESC_MUTED, "  not tilled yet %d", st.fields - st.tilled);
            if (st.tilled > 0) {
                int fert = st.fertilitySum / st.tilled;
                DescAdd(out, fert < FERTILITY_LOW ? DESC_WARN : DESC_NORMAL, "Fertility: %d/255", fert);
            }
            if (st.heavyWeeds > 0) DescAdd(out, DESC_WARN, "Heavy weeds: %d cells", st.heavyWeeds);
            if (CropSeasonModifier(crop, (int)GetCurrentSeason()) <= 0.0f) DescAdd(out, DESC_COLD, "Winter: nothing grows");
            else if (!CropWorthPlantingNow(crop)) DescAdd(out, DESC_INFO, "Too late to sow before winter");
            if (crop == CROP_SUGAR_BEET)
                DescAdd(out, DESC_NORMAL, "Seed: %d, barn: %d sugar beet", TownLotStock(lot, ITEM_BEET_SEEDS), TownLotStock(lot, ITEM_SUGAR_BEET));
            else if (crop == CROP_FLAX)
                DescAdd(out, DESC_NORMAL, "Seed: %d, barn: %d flax fibre", TownLotStock(lot, ITEM_FLAX_SEEDS), TownLotStock(lot, ITEM_FLAX_FIBER));
            else
                DescAdd(out, DESC_NORMAL, "Seed: %d, barn: %d wheat", TownLotStock(lot, ITEM_WHEAT_SEEDS), TownLotStock(lot, ITEM_WHEAT));
            for (int i = 0; i < L->wsCount; i++) {
                const Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->type != WORKSHOP_COMPOST_PILE) continue;
                DescAdd(out, DESC_NORMAL, "Compost pile: %d straw, %d manure, %d compost%s", TownLotStock(lot, ITEM_STRAW),
                        TownLotStock(lot, ITEM_MANURE), TownLotStock(lot, ITEM_COMPOST), w->passiveReady ? " (a heap rotting)" : "");
                break;
            }
            DescAdd(out, DESC_INFO, "Irrigated: %s", townIrrigation ? "yes" : "no (rain only)");
            if (L->slack) DescAdd(out, DESC_MUTED, "Nothing to grow now: its farmhands work elsewhere");
            break;
        }
        case LOT_GRANARY: {
            int wheat = TownLotStock(lot, ITEM_WHEAT), flour = TownLotStock(lot, ITEM_FLOUR), room = TownLotStoreRoom(lot);
            DescAdd(out, DESC_NORMAL, "Holds %d wheat, %d flour", wheat, flour);
            char meter[48];
            DescFillMeter(meter, sizeof(meter), room > 0 ? (float)(wheat + flour) / room : 0.0f, 10);
            DescAdd(out, DESC_NORMAL, "Full: %s (%d of %d)", meter, wheat + flour, room);
            break;
        }
        case LOT_TOILETS: {
            int n = 0, busy = 0;
            for (int i = 0; i < L->furnCount; i++) {
                const Furniture* f = &furniture[L->furn[i]];
                if (!f->active || f->type != FURNITURE_TOILET) continue;
                n++;
                busy += f->occupant >= 0;
            }
            DescAdd(out, DESC_NORMAL, "Toilets: %d (%d in use)", n, busy);
            break;
        }
        case LOT_PASTURE: {
            TownHerd h = TownHerdOf(lot);
            DescAdd(out, h.cows + h.bulls + h.young == 0 ? DESC_WARN : DESC_NORMAL, "Herd: %d cow%s, %d bull%s, %d calf%s",
                    h.cows, h.cows == 1 ? "" : "s", h.bulls, h.bulls == 1 ? "" : "s", h.young, h.young == 1 ? "" : "s");
            if (h.cows > 0 && h.bulls == 0) DescAdd(out, DESC_WARN, "No bull: no calves");
            int grass = 0, cells = 0;
            for (int y = L->y1 + 1; y < L->y2; y++)
                for (int x = L->x1 + 1; x < L->x2; x++) {
                    cells++;
                    if (L->z > 0) { int v = (int)GetVegetation(x, y, L->z - 1); if (v >= VEG_GRASS_SHORT && v <= VEG_GRASS_TALLER) grass++; }
                }
            DescAdd(out, DESC_NORMAL, "Grass on %d of %d cells", grass, cells);
            for (int i = 0; i < L->furnCount; i++) {
                const Furniture* f = &furniture[L->furn[i]];
                if (f->active && f->type == FURNITURE_TROUGH)
                    DescAdd(out, furnitureFeed[L->furn[i]] <= 0.0f ? DESC_SOFT_WARN : DESC_NORMAL, "Trough: hay for %d bites", (int)furnitureFeed[L->furn[i]]);
            }
            DescAdd(out, DESC_NORMAL, "Hay store: %d", TownLotStock(lot, ITEM_DRIED_GRASS) + TownLotStock(lot, ITEM_STRAW));
            DescAdd(out, DESC_NORMAL, "Manure: %d (dung heap and grass, for the farms' compost)", TownLotStock(lot, ITEM_MANURE));
            int head = h.cows + h.bulls + h.young, keep = TownPastureKeep(lot);
            int marked = 0;
            for (int i = 0; i < animalCount; i++) {
                if (!animals[i].active || !animals[i].markedForHunt || (int)animals[i].z != L->z) continue;
                int ax = (int)(animals[i].x / CELL_SIZE), ay = (int)(animals[i].y / CELL_SIZE);
                if (ax >= L->x1 && ax <= L->x2 && ay >= L->y1 && ay <= L->y2) marked++;
            }
            DescAdd(out, DESC_NORMAL, "Keep %d head%s", keep, L->keep == 0 ? " (a bit under what the grass feeds)" : "");
            bool butcher = false;
            for (int l = 0; l < townLotHighWater; l++) butcher |= townLots[l].active && townLots[l].kind == LOT_BUTCHER;
            if (marked > 0) DescAdd(out, DESC_INFO, "%d marked for the butcher", marked);
            else if (head >= keep && butcher) DescAdd(out, DESC_MUTED, "At its keep: culled while the town wants meat");
            else if (head >= keep) DescAdd(out, DESC_MUTED, "At its keep: no butcher to cull");
            break;
        }
        case LOT_DINER: {
            int burgers = TownLotStock(lot, ITEM_BURGER);
            DescAdd(out, burgers == 0 ? DESC_WARN : DESC_NORMAL, "Burgers on the shelf: %d (makes until %d)", burgers, townBurgerTarget);
            if (townSandwichTarget > 0)
                DescAdd(out, DESC_NORMAL, "Cheese sandwiches: %d (makes until %d), %d cheese in the kitchen",
                        TownLotStock(lot, ITEM_SANDWICH), townSandwichTarget, TownLotStock(lot, ITEM_CHEESE));
            int bread = TownLotStock(lot, ITEM_BREAD), meat = TownLotStock(lot, ITEM_COOKED_MEAT), smoked = TownLotStock(lot, ITEM_SMOKED_MEAT);
            DescAdd(out, bread == 0 || meat + smoked == 0 ? DESC_SOFT_WARN : DESC_NORMAL, "In the kitchen: %d bread, %d cooked meat, %d smoked", bread, meat, smoked);
            if (meat + smoked == 0 && TownTotalStock(ITEM_COOKED_MEAT) + TownTotalStock(ITEM_SMOKED_MEAT) == 0)
                DescAdd(out, DESC_MUTED, "No meat in town: a butcher and a pasture make it");
            if (TownLotCount(LOT_BREWERY) > 0)
                DescAdd(out, DESC_NORMAL, "Drinks shelf: %d beer, %d cola", TownLotStock(lot, ITEM_BEER), TownLotStock(lot, ITEM_COLA));
            for (int i = 0; i < L->wsCount; i++) {
                const Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->type != WORKSHOP_KEG_TAP) continue;
                int beer = TownLotStock(lot, ITEM_DRAFT_BEER), cola = TownLotStock(lot, ITEM_DRAFT_COLA);
                DescAdd(out, beer + cola == 0 ? DESC_SOFT_WARN : DESC_GOOD, "On tap: %d draft beer, %d draft cola (taps a keg under %d)", beer, cola, townDraftRefill);
                DescAdd(out, DESC_NORMAL, "Cup rack: %d wooden cups (%d in town, %ld worn)", TownLotStock(lot, ITEM_WOODEN_CUP), TownCupsInTown(), cupsWorn);
                if (TownTotalStock(ITEM_BEER_KEG) + TownTotalStock(ITEM_COLA_KEG) == 0)
                    DescAdd(out, DESC_MUTED, TownKegBreweries() == 0 ? "No brewery with keg vats: bottles only" : "No full keg in town: bottles for now");
                if (TownLotCount(LOT_WOODSHOP) == 0) DescAdd(out, DESC_MUTED, "No woodshop: no kegs or cups made");
            }
            DescAdd(out, DESC_MUTED, "Free: people take a burger when hungry");
            break;
        }
        case LOT_BREWERY: {
            bool kegVats = false;
            for (int i = 0; i < townLots[lot].wsCount; i++) {
                const Workshop* w = &workshops[townLots[lot].ws[i]];
                if (!w->active || w->type != WORKSHOP_BREWING_VAT || w->billCount == 0) continue;
                const Recipe* r = &brewingVatRecipes[w->bills[0].recipeIdx];
                bool keg = r->inputType == ITEM_EMPTY_KEG;
                const char* state = w->passiveReady ? "brewing" : WorkshopHasPassiveInputs(w, r) ? "ready to start"
                                  : keg ? "waiting for a keg and ingredients" : "waiting for bottles and ingredients";
                const char* what = r->outputType == ITEM_COLA ? "Cola" : r->outputType == ITEM_BEER ? "Beer" : r->outputType == ITEM_COLA_KEG ? "Cola keg" : "Beer keg";
                kegVats |= keg;
                DescAdd(out, DESC_NORMAL, "%s vat: %s (%d batches, until %d)", what, state, w->bills[0].completedCount, w->bills[0].targetCount);
            }
            if (kegVats)
                DescAdd(out, DESC_NORMAL, "Kegs here: %d empty, %d beer, %d cola (%d in town, %ld worn)", TownLotStock(lot, ITEM_EMPTY_KEG),
                        TownLotStock(lot, ITEM_BEER_KEG), TownLotStock(lot, ITEM_COLA_KEG), TownKegsInTown(), kegsWorn);
            int empties = TownLotStock(lot, ITEM_EMPTY_BOTTLE), out2 = TownBottlesOut();
            DescAdd(out, empties == 0 ? DESC_WARN : DESC_NORMAL, "Empty bottles here: %d (%d out in town)", empties, out2);
            DescAdd(out, DESC_NORMAL, "Beer: %d, cola: %d here; in town %d beer, %d cola", TownLotStock(lot, ITEM_BEER),
                    TownLotStock(lot, ITEM_COLA), TownTotalStock(ITEM_BEER), TownTotalStock(ITEM_COLA));
            if (TownTotalStock(ITEM_SUGAR_BEET) == 0 && TownLotCount(LOT_BEET_FARM) == 0) DescAdd(out, DESC_MUTED, "No beet farm: cola needs sugar beet");
            DescAdd(out, DESC_MUTED, "Bottles returned so far: %ld, broken %ld", TownBottlesReturned(), bottlesBroken);
            if (TownLotCount(LOT_GLASS_KILN) == 0) DescAdd(out, DESC_MUTED, "No glass kiln: broken bottles aren't replaced");
            break;
        }
        case LOT_PEAT_PIT:
        case LOT_SAND_PIT: {
            bool peat = L->kind == LOT_PEAT_PIT;
            int hands = TownWorkers(lot);
            DescAdd(out, hands < L->beds ? DESC_WARN : DESC_NORMAL, "Diggers: %d of %d", hands, L->beds);
            int stock = TownLotStock(lot, peat ? ITEM_PEAT : ITEM_SAND), seam = 0, marked = 0;
            for (int y = L->y1; y <= L->y2; y++)
                for (int x = L->x1; x <= L->x2; x++) {
                    if (GRID(x, y, L->z) == CELL_WALL && GetWallMaterial(x, y, L->z) == (peat ? MAT_PEAT : MAT_SAND)) seam++;
                    marked += HasMineDesignation(x, y, L->z);
                }
            DescAdd(out, DESC_NORMAL, "%s here: %d, in town %d (digs while under %d)", peat ? "Peat" : "Sand", stock,
                    TownTotalStock(peat ? ITEM_PEAT : ITEM_SAND), townPitStock);
            DescAdd(out, DESC_NORMAL, "Seam: %d cells, %d marked to dig", seam, marked);
            if (L->slack) DescAdd(out, DESC_MUTED, "Enough dug: the digger works elsewhere");
            DescAdd(out, DESC_MUTED, "Dug so far: %d", peat ? townPeatDug : townSandDug);
            if (TownLotCount(LOT_GLASS_KILN) == 0) DescAdd(out, DESC_MUTED, "No glass kiln: nothing uses it yet");
            break;
        }
        case LOT_GLASS_KILN: {
            for (int i = 0; i < L->wsCount; i++) {
                const Workshop* w = &workshops[L->ws[i]];
                if (!w->active || w->type != WORKSHOP_KILN) continue;
                for (int b = 0; b < w->billCount; b++) {
                    int r = w->bills[b].recipeIdx;
                    if (r < 0 || r >= kilnRecipeCount) continue;
                    DescAdd(out, DESC_NORMAL, "%s: %d done (until %d)", kilnRecipes[r].name, w->bills[b].completedCount,
                            w->bills[b].targetCount);
                }
            }
            DescAdd(out, DESC_NORMAL, "Fuel: %d peat, %d charcoal; sand %d; glass %d", TownLotStock(lot, ITEM_PEAT),
                    TownLotStock(lot, ITEM_CHARCOAL), TownLotStock(lot, ITEM_SAND), TownLotStock(lot, ITEM_GLASS));
            int bottles = TownBottlesInTown(), want = townBottleTarget * TownLotCount(LOT_BREWERY);
            DescAdd(out, bottles < want ? DESC_INFO : DESC_NORMAL, "Bottles in town: %d of %d (%ld broken)", bottles, want, bottlesBroken);
            if (TownLotCount(LOT_BREWERY) == 0) DescAdd(out, DESC_MUTED, "No brewery: no bottles wanted");
            if (TownLotCount(LOT_SAND_PIT) == 0 && TownTotalStock(ITEM_SAND) == 0) DescAdd(out, DESC_MUTED, "No sand pit: glass needs sand");
            if (TownLotCount(LOT_PEAT_PIT) == 0 && TownTotalStock(ITEM_PEAT) + TownTotalStock(ITEM_CHARCOAL) == 0)
                DescAdd(out, DESC_MUTED, "No peat pit: the kiln needs fuel");
            if (L->slack) DescAdd(out, DESC_MUTED, "Nothing to make now: its worker works elsewhere");
            break;
        }
        case LOT_WOODLOT: {
            int grown = 0, young = 0, marked = 0;
            for (int y = L->y1; y <= L->y2; y++)
                for (int x = L->x1; x <= L->x2; x++) {
                    CellType c = GRID(x, y, L->z);
                    if (c == CELL_TREE_TRUNK) grown++;
                    else if (c == CELL_SAPLING || c == CELL_TREE_BRANCH) young++;
                    marked += HasChopDesignation(x, y, L->z);
                }
            DescAdd(out, DESC_NORMAL, "Pines: %d grown, %d growing (%.0fx the wild pace), %d marked to fell", grown, young, townWoodlotGrowth, marked);
            DescAdd(out, DESC_NORMAL, "Logs here: %d, in town %d (fells while under %d)", TownLotStock(lot, ITEM_LOG), TownTotalStock(ITEM_LOG), townLogStock);
            if (L->slack) DescAdd(out, DESC_MUTED, "Enough logs: the forester works elsewhere");
            DescAdd(out, DESC_MUTED, "Felled so far: %d trees, %d logs", townTreesFelled, townLogsFelled);
            if (TownLotCount(LOT_WOODSHOP) == 0) DescAdd(out, DESC_MUTED, "No woodshop: the logs are only fuel");
            break;
        }
        case LOT_WOODSHOP: {
            for (int i = 0; i < L->wsCount; i++) {
                const Workshop* w = &workshops[L->ws[i]];
                if (!w->active || (w->type != WORKSHOP_SAWMILL && w->type != WORKSHOP_CARPENTER)) continue;
                int nr = 0;
                const Recipe* rec = GetRecipesForWorkshop(w->type, &nr);
                for (int b = 0; b < w->billCount; b++) {
                    int r = w->bills[b].recipeIdx;
                    if (r < 0 || r >= nr) continue;
                    DescAdd(out, DESC_NORMAL, "%s: %d done (until %d)", rec[r].name, w->bills[b].completedCount, w->bills[b].targetCount);
                }
            }
            DescAdd(out, DESC_NORMAL, "Logs %d, planks %d here", TownLotStock(lot, ITEM_LOG), TownLotStock(lot, ITEM_PLANKS));
            int kegs = TownKegsInTown(), wantKegs = TownTapDiners() > 0 ? townKegsPerBrewery * TownKegBreweries() : 0;
            int cups = TownCupsInTown(), wantCups = TownKegBreweries() > 0 ? townCupsPerDiner * TownTapDiners() : 0;
            DescAdd(out, kegs < wantKegs ? DESC_INFO : DESC_NORMAL, "Kegs in town: %d of %d (%ld worn)", kegs, wantKegs, kegsWorn);
            DescAdd(out, cups < wantCups ? DESC_INFO : DESC_NORMAL, "Wooden cups in town: %d of %d (%ld worn)", cups, wantCups, cupsWorn);
            if (TownKegBreweries() == 0) DescAdd(out, DESC_MUTED, "No brewery with keg vats: no kegs wanted");
            if (TownTapDiners() == 0) DescAdd(out, DESC_MUTED, "No diner with a keg tap: no kegs or cups wanted");
            if (TownLotCount(LOT_WOODLOT) == 0 && TownTotalStock(ITEM_LOG) == 0) DescAdd(out, DESC_MUTED, "No woodlot: planks need logs");
            if (L->slack) DescAdd(out, DESC_MUTED, "Nothing to make now: its worker works elsewhere");
            break;
        }
        case LOT_TAILOR: {
            for (int i = 0; i < L->wsCount; i++) {
                const Workshop* w = &workshops[L->ws[i]];
                if (!w->active || (w->type != WORKSHOP_LOOM && w->type != WORKSHOP_TAILOR)) continue;
                int nr = 0;
                const Recipe* rec = GetRecipesForWorkshop(w->type, &nr);
                for (int b = 0; b < w->billCount; b++) {
                    int r = w->bills[b].recipeIdx;
                    if (r < 0 || r >= nr) continue;
                    const char* held = !w->bills[b].suspended ? "" : w->bills[b].suspendedNoStorage ? ", no room for it"
                                     : rec[r].outputType == ITEM_LEATHER_VEST ? ", waiting for spare leather" : ", suspended";
                    DescAdd(out, w->bills[b].suspended ? DESC_MUTED : DESC_NORMAL, "%s: %d done (until %d)%s", rec[r].name,
                            w->bills[b].completedCount, w->bills[b].targetCount, held);
                }
            }
            int fibre = TownLotStock(lot, ITEM_FLAX_FIBER), linen = TownLotStock(lot, ITEM_LINEN);
            DescAdd(out, fibre + linen == 0 ? DESC_SOFT_WARN : DESC_NORMAL, "Flax fibre %d, linen %d here", fibre, linen);
            int rack = TownLotStock(lot, ITEM_FLAX_TUNIC) + TownLotStock(lot, ITEM_LEATHER_VEST) + TownLotStock(lot, ITEM_LEATHER_COAT) + TownLotStock(lot, ITEM_GRASS_TUNIC);
            DescAdd(out, rack == 0 ? DESC_WARN : DESC_NORMAL, "Clothes on the rack: %d (tunics until %d)", rack, townClothesTarget);
            DescAdd(out, DESC_MUTED, "Put on so far: %ld; worn through %ld, thrown out worn %ld", clothesPutOn, clothesWornThrough, clothesThrownOut);
            if (TownLotCount(LOT_FLAX_FARM) == 0 && TownTotalStock(ITEM_FLAX_FIBER) == 0) DescAdd(out, DESC_MUTED, "No flax farm: linen needs flax fibre");
            if (TownLotCount(LOT_TANNERY) > 0) DescAdd(out, DESC_MUTED, "Leather to spare for vests: %s", TownSpareLeather() ? "yes" : "no (the shoes first)");
            if (L->slack) DescAdd(out, DESC_MUTED, "Nothing to make now: its worker works elsewhere");
            break;
        }
        case LOT_TANNERY: {
            int racks = 0, benches = 0;
            for (int i = 0; i < townLots[lot].wsCount; i++) {
                const Workshop* w = &workshops[townLots[lot].ws[i]];
                racks += w->active && w->type == WORKSHOP_TANNING_RACK;
                benches += w->active && w->type == WORKSHOP_TAILOR;
            }
            DescAdd(out, racks && benches ? DESC_NORMAL : DESC_WARN, "Tanning racks: %d, cobbler's benches: %d", racks, benches);
            int shoes = TownLotStock(lot, ITEM_SHOES);
            DescAdd(out, shoes == 0 ? DESC_WARN : DESC_NORMAL, "Shoes on the shelf: %d (makes until %d)", shoes, townShoesTarget);
            int hides = TownLotStock(lot, ITEM_HIDE), leather = TownLotStock(lot, ITEM_LEATHER);
            DescAdd(out, hides + leather == 0 ? DESC_SOFT_WARN : DESC_NORMAL, "Hides: %d, leather: %d", hides, leather);
            if (hides + leather == 0 && TownLotCount(LOT_BUTCHER) == 0) DescAdd(out, DESC_MUTED, "No butcher: hides come from the culled cows");
            DescAdd(out, DESC_MUTED, "Pairs put on so far: %ld", shoesBought);
            break;
        }
        case LOT_DAIRY: {
            int cheese = TownLotStock(lot, ITEM_CHEESE), pots = 0, full = 0, milk = 0, loose = 0;
            for (int i = 0; i < itemHighWaterMark; i++) {
                if (!items[i].active) continue;
                if (items[i].type == ITEM_CHEESE && items[i].state == ITEM_ON_GROUND &&
                    TownLotAt((int)(items[i].x / CELL_SIZE), (int)(items[i].y / CELL_SIZE), (int)items[i].z) == lot) loose += items[i].stackCount;
                if (items[i].type == ITEM_CLAY_POT && TownLotAt((int)(items[i].x / CELL_SIZE), (int)(items[i].y / CELL_SIZE), (int)items[i].z) == lot) {
                    pots++;
                    if (items[i].contentCount > 0) full++;
                }
                if (items[i].type == ITEM_MILK && items[i].state == ITEM_IN_CONTAINER) {
                    int root = GetOutermostContainer(i);
                    if (TownLotAt((int)(items[root].x / CELL_SIZE), (int)(items[root].y / CELL_SIZE), (int)items[root].z) == lot) milk++;
                }
            }
            DescAdd(out, cheese == 0 ? DESC_WARN : DESC_NORMAL, "Cheese on the shelf: %d (makes until %d)", cheese, townCheeseTarget);
            if (loose > 0) DescAdd(out, DESC_SOFT_WARN, "Cheese on the floor: %d (the shelf is full or nobody carried it)", loose);
            DescAdd(out, DESC_NORMAL, "Pots: %d here, %d with milk (%d milk)", pots, full, milk);
            int giving = 0;
            for (int i = 0; i < animalCount; i++)
                if (animals[i].active && animalLife[i].tame && animalLife[i].species == SPECIES_COW && animalLife[i].milkHours > 0.0f) giving++;
            DescAdd(out, giving == 0 ? DESC_MUTED : DESC_INFO, giving == 0 ? "No cow gives milk now (a cow gives milk after a calf)"
                                                                       : "%d cows give milk", giving);
            DescAdd(out, DESC_MUTED, "Free: people take a wedge when hungry");
            break;
        }
        case LOT_BUTCHER: {
            int cows = TownLotStock(lot, ITEM_COW_CARCASS) + TownLotStock(lot, ITEM_CARCASS);
            int raw = TownTotalStock(ITEM_RAW_MEAT), cooked = TownTotalStock(ITEM_COOKED_MEAT);
            DescAdd(out, DESC_NORMAL, "Carcasses waiting: %d", cows);
            DescAdd(out, DESC_NORMAL, "Meat in town: %d cooked, %d raw (target %d)", cooked, raw, townMeatTarget);
            DescAdd(out, DESC_NORMAL, "Smoked meat: %d (smokes up to %d, from raw the stove won't use)",
                    TownTotalStock(ITEM_SMOKED_MEAT), townSmokedTarget);
            int straw = TownLotStock(lot, ITEM_STRAW);
            DescAdd(out, straw < 2 ? DESC_SOFT_WARN : DESC_NORMAL, "Straw for the smokehouse: %d%s", straw, straw < 2 ? " (it smokes with 2 a batch)" : "");
            DescAdd(out, DESC_NORMAL, "Hides: %d", TownLotStock(lot, ITEM_HIDE));
            DescAdd(out, DESC_MUTED, "Culled so far: %d", townCulled);
            break;
        }
        case LOT_MARKET: {
            int bread = TownLotStock(lot, ITEM_BREAD), room = TownLotStoreRoom(lot);
            DescAdd(out, bread == 0 ? DESC_WARN : DESC_NORMAL, "Bread on the shelves: %d", bread);
            char meter[48];
            DescFillMeter(meter, sizeof(meter), room > 0 ? (float)bread / room : 0.0f, 10);
            DescAdd(out, DESC_NORMAL, "Full: %s (%d of %d)", meter, bread, room);
            if (TownLotCount(LOT_BREWERY) > 0)
                DescAdd(out, DESC_NORMAL, "Drinks shelf: %d beer, %d cola", TownLotStock(lot, ITEM_BEER), TownLotStock(lot, ITEM_COLA));
            DescAdd(out, DESC_MUTED, "Free: people take a loaf when hungry");
            break;
        }
        default: break;
    }
    if (townLotWasted[lot] > 0) DescAdd(out, DESC_WARN, "Rotted here: %d food thrown out", townLotWasted[lot]);
}

void DescribeTownOverview(char* buf, int len) {
    int people = 0;
    for (int i = 0; i < moverCount; i++) people += movers[i].active;
    snprintf(buf, len, "%d people   %d homeless   %d without a job   bread %d   flour %d   wheat %d (stores %d)   imported %d wheat, %d flour",
             people, TownHomeless(), TownUnemployed(), TownTotalStock(ITEM_BREAD), TownTotalStock(ITEM_FLOUR),
             TownTotalStock(ITEM_WHEAT), TownStoreCapacity(), townImported[ITEM_WHEAT], townImported[ITEM_FLOUR]);
}

// ---------------------------------------------------------------------------
// Train station
// ---------------------------------------------------------------------------

void DescribeStation(int idx, DescLines* out) {
    out->count = 0;
    if (idx < 0 || idx >= stationCount || !stations[idx].active) return;
    const TrainStation* st = &stations[idx];
    DescAdd(out, DESC_INFO, "Station #%d", idx);
    if (TrackLineCount() > 1) DescAdd(out, DESC_NORMAL, "%s line", TrackLineName(StationLine(idx)));
    DescAdd(out, DESC_NORMAL, "Track: (%d, %d, %d)", st->trackX, st->trackY, st->z);
    DescAdd(out, DESC_NORMAL, "Platform: %d cell%s", st->platformCellCount, st->platformCellCount != 1 ? "s" : "");
    DescAdd(out, st->waitingCount > 0 ? DESC_MILD : DESC_NORMAL, "Waiting: %d", st->waitingCount);
}

// ---------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------

void DescribeItemLine(int idx, DescLines* out) {
    if (idx < 0 || idx >= MAX_ITEMS) return;
    const Item* item = &items[idx];
    static const char* stateNames[] = {"Ground", "Carried", "Stockpile"};
    char name[64];
    DescItemName(item, name, sizeof(name));
    const char* state = (item->state >= 0 && item->state < 3) ? stateNames[item->state] : "?";

    // Freshness for spoilable items
    const char* freshness = "";
    bool spoils = ItemSpoils(item->type);
    if (spoils) {
        if (item->condition == CONDITION_ROTTEN) freshness = " Rotten";
        else if (item->condition == CONDITION_STALE) freshness = " Stale";
        else freshness = " Fresh";
    }
    // Hydration for drinkable items
    char hydration[32] = "";
    float h = GetItemHydration(item->type);
    if (h > 0.0f) snprintf(hydration, sizeof(hydration), " +%.0f%% hydration", h * 100.0f);
    // Temperature for hot food/drink
    const char* temp = item->temperature >= 60.0f ? " piping hot" : (item->temperature >= 40.0f ? " warm" : "");

    // Color: test crates by their color, spoiling food tinted
    DescTone tone = DESC_NORMAL;
    if (item->type == ITEM_RED) tone = DESC_BAD;
    else if (item->type == ITEM_GREEN) tone = DESC_GOOD;
    else if (item->type == ITEM_BLUE) tone = DESC_BLUE;
    if (spoils) {
        if (item->condition == CONDITION_ROTTEN) tone = DESC_SOFT_BAD;
        else if (item->condition == CONDITION_STALE) tone = DESC_SOFT_WARN;
    }

    if (ItemIsMoney(item->type)) {   // stackCount is coins (money.h)
        char mb[24];
        DescAdd(out, DESC_GOOD, "#%d: %s %s (%s)", idx, name, MoneyFormat(item->stackCount, mb, sizeof mb), state);
    } else if (item->stackCount > 1)
        DescAdd(out, tone, "#%d: %s x%d (%s%s%s%s)", idx, name, item->stackCount, state, freshness, hydration, temp);
    else
        DescAdd(out, tone, "#%d: %s (%s%s%s%s)", idx, name, state, freshness, hydration, temp);
}

void DescribeItemsAt(const int* itemIndices, int itemCount, int cellX, int cellY, DescLines* out) {
    out->count = 0;
    if (itemCount <= 0) return;
    int totalUnits = 0;
    for (int i = 0; i < itemCount; i++) totalUnits += ItemIsMoney(items[itemIndices[i]].type) ? 1 : items[itemIndices[i]].stackCount;   // coins: stackCount is coins
    DescAdd(out, DESC_MILD, "Cell (%d,%d): %d unit%s", cellX, cellY, totalUnits, totalUnits == 1 ? "" : "s");
    // At most 16 item lines, as before
    for (int i = 0; i < itemCount && i < 16; i++) DescribeItemLine(itemIndices[i], out);
}
