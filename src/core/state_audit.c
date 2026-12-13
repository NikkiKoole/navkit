#include "state_audit.h"
#include "../entities/inventory.h"
#include "../entities/items.h"
#include "../entities/item_defs.h"
#include "../entities/stockpiles.h"
#include "../entities/jobs.h"
#include "../entities/mover.h"
#include "../world/designations.h"
#include "../world/construction.h"
#include "../world/grid.h"
#include "../simulation/farming.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static bool auditUseStdout = false;

void SetAuditOutputStdout(bool useStdout) {
    auditUseStdout = useStdout;
}

// Audit log macro — switches between printf (inspect) and TraceLog (runtime)
static void AuditLog(const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
    vsnprintf(buf, sizeof(buf), fmt, args);
#pragma clang diagnostic pop
    va_end(args);
    if (auditUseStdout) {
        printf("[AUDIT] %s\n", buf);
    } else {
        TraceLog(LOG_WARNING, "[AUDIT] %s", buf);
    }
}
#define AUDIT_LOG AuditLog

// ---------------------------------------------------------------------------
// 1. Item ↔ Stockpile consistency
// ---------------------------------------------------------------------------
int AuditItemStockpileConsistency(bool verbose) {
    int violations = 0;

    // Check: every ITEM_IN_STOCKPILE item should be in an active cell of an active stockpile
    for (int i = 0; i < itemHighWaterMark; i++) {
        if (!items[i].active) continue;
        if (items[i].state != ITEM_IN_STOCKPILE) continue;

        int ix = (int)(items[i].x / CELL_SIZE);
        int iy = (int)(items[i].y / CELL_SIZE);
        int iz = (int)items[i].z;

        bool found = false;
        for (int s = 0; s < stockpileHighWater; s++) {
            Stockpile* sp = &stockpiles[s];
            if (!sp->active) continue;
            if (sp->z != iz) continue;

            int lx = ix - sp->x;
            int ly = iy - sp->y;
            if (lx < 0 || lx >= sp->width || ly < 0 || ly >= sp->height) continue;

            int idx = ly * sp->width + lx;
            if (sp->cells[idx]) {
                found = true;
                break;
            } else {
                // Item is at a stockpile cell, but cell is inactive
                violations++;
                if (verbose) {
                    AUDIT_LOG("Item %d (%s) at (%d,%d,z%d) is IN_STOCKPILE but stockpile %d cell (%d,%d) is inactive",
                              i, ItemName(items[i].type), ix, iy, iz, s, lx, ly);
                }
                found = true;  // found the stockpile, but it's broken
                break;
            }
        }

        if (!found) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Item %d (%s) at (%d,%d,z%d) is IN_STOCKPILE but no active stockpile covers that cell",
                          i, ItemName(items[i].type), ix, iy, iz);
            }
        }
    }

    // Check: every stockpile slot with slotCounts > 0 should have slots[] → active item
    for (int s = 0; s < stockpileHighWater; s++) {
        Stockpile* sp = &stockpiles[s];
        if (!sp->active) continue;

        int totalSlots = sp->width * sp->height;
        for (int idx = 0; idx < totalSlots; idx++) {
            if (!sp->cells[idx]) continue;
            if (sp->slotCounts[idx] <= 0) continue;

            int itemIdx = sp->slots[idx];
            if (itemIdx < 0 || itemIdx >= MAX_ITEMS) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Stockpile %d slot %d has slotCounts=%d but slots[]=%d (invalid index)",
                              s, idx, sp->slotCounts[idx], itemIdx);
                }
            } else if (!items[itemIdx].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Stockpile %d slot %d has slotCounts=%d but item %d is inactive",
                              s, idx, sp->slotCounts[idx], itemIdx);
                }
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 2. Item reservation consistency
// ---------------------------------------------------------------------------
int AuditItemReservations(bool verbose) {
    int violations = 0;

    // Check: every item with reservedBy != -1 should have a matching active job
    for (int i = 0; i < itemHighWaterMark; i++) {
        if (!items[i].active) continue;
        if (items[i].reservedBy == -1) continue;

        int reservedBy = items[i].reservedBy;

        // reservedBy is a mover index — find if any active job references this item
        bool foundJob = false;
        for (int j = 0; j < activeJobCount; j++) {
            int jobId = activeJobList[j];
            Job* job = &jobs[jobId];
            if (!job->active) continue;
            if (job->targetItem == i || job->carryingItem == i ||
                job->targetItem2 == i || job->targetItem3 == i ||
                job->fuelItem == i || job->toolItem == i) {
                foundJob = true;
                break;
            }
        }

        // Also check if this item is a mover's equipped tool or clothing (no job needed)
        bool isEquippedTool = false;
        if (reservedBy >= 0 && reservedBy < MAX_MOVERS && movers[reservedBy].active &&
            movers[reservedBy].equippedTool == i) {
            isEquippedTool = true;
        }
        bool isEquippedClothing = false;
        if (reservedBy >= 0 && reservedBy < MAX_MOVERS && movers[reservedBy].active &&
            ItemIsMoverGear(reservedBy, i)) {
            isEquippedClothing = true;   // worn, held or put down for a job (inventory.c)
        }

        // Or the item a mover is walking to / eating / drinking (needs.c reserves it)
        bool isNeedTarget = false;
        if (reservedBy >= 0 && reservedBy < MAX_MOVERS && movers[reservedBy].active &&
            movers[reservedBy].needTarget == i) {
            FreetimeState fs = movers[reservedBy].freetimeState;
            isNeedTarget = (fs == FREETIME_SEEKING_FOOD || fs == FREETIME_EATING ||
                            fs == FREETIME_SEEKING_DRINK || fs == FREETIME_DRINKING ||
                            fs == FREETIME_SEEKING_SCROUNGE || fs == FREETIME_SCROUNGING);
        }

        if (!foundJob && !isEquippedTool && !isEquippedClothing && !isNeedTarget) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Item %d (%s) at (%.0f,%.0f,z%.0f) reservedBy=%d but no active job references it and not equipped",
                          i, ItemName(items[i].type), items[i].x, items[i].y, items[i].z, reservedBy);
            }
        }
    }

    // Check: every active job's item references should be valid
    for (int j = 0; j < activeJobCount; j++) {
        int jobId = activeJobList[j];
        Job* job = &jobs[jobId];
        if (!job->active) continue;

        // targetItem
        if (job->targetItem >= 0 && job->targetItem < MAX_ITEMS) {
            if (!items[job->targetItem].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Job %d (%s) targetItem=%d is inactive",
                              jobId, JobTypeName(job->type), job->targetItem);
                }
            }
        }

        // carryingItem
        if (job->carryingItem >= 0 && job->carryingItem < MAX_ITEMS) {
            if (!items[job->carryingItem].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Job %d (%s) carryingItem=%d is inactive",
                              jobId, JobTypeName(job->type), job->carryingItem);
                }
            }
        }

        // targetItem2
        if (job->targetItem2 >= 0 && job->targetItem2 < MAX_ITEMS) {
            if (!items[job->targetItem2].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Job %d (%s) targetItem2=%d is inactive",
                              jobId, JobTypeName(job->type), job->targetItem2);
                }
            }
        }

        // targetItem3
        if (job->targetItem3 >= 0 && job->targetItem3 < MAX_ITEMS) {
            if (!items[job->targetItem3].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Job %d (%s) targetItem3=%d is inactive",
                              jobId, JobTypeName(job->type), job->targetItem3);
                }
            }
        }

        // fuelItem
        if (job->fuelItem >= 0 && job->fuelItem < MAX_ITEMS) {
            if (!items[job->fuelItem].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Job %d (%s) fuelItem=%d is inactive",
                              jobId, JobTypeName(job->type), job->fuelItem);
                }
            }
        }

        // toolItem
        if (job->toolItem >= 0 && job->toolItem < MAX_ITEMS) {
            if (!items[job->toolItem].active) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Job %d (%s) toolItem=%d is inactive",
                              jobId, JobTypeName(job->type), job->toolItem);
                }
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 3. Mover ↔ Job consistency
// ---------------------------------------------------------------------------
int AuditMoverJobConsistency(bool verbose) {
    int violations = 0;

    for (int i = 0; i < moverCount; i++) {
        if (!movers[i].active) continue;

        int jobId = movers[i].currentJobId;
        if (jobId < 0) continue;

        if (jobId >= MAX_JOBS) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d has currentJobId=%d (out of range)", i, jobId);
            }
            continue;
        }

        if (!jobs[jobId].active) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d has currentJobId=%d but that job is inactive", i, jobId);
            }
            continue;
        }

        if (jobs[jobId].assignedMover != i) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d has currentJobId=%d but job.assignedMover=%d (mismatch)",
                          i, jobId, jobs[jobId].assignedMover);
            }
        }
    }

    // Reverse check: every assigned job should have its mover pointing back
    for (int j = 0; j < activeJobCount; j++) {
        int jobId = activeJobList[j];
        Job* job = &jobs[jobId];
        if (!job->active) continue;
        if (job->assignedMover < 0) continue;

        int mi = job->assignedMover;
        if (mi >= MAX_MOVERS || !movers[mi].active) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Job %d (%s) assignedMover=%d but mover is %s",
                          jobId, JobTypeName(job->type), mi,
                          (mi >= MAX_MOVERS) ? "out of range" : "inactive");
            }
        } else if (movers[mi].currentJobId != jobId) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Job %d (%s) assignedMover=%d but mover.currentJobId=%d (mismatch)",
                          jobId, JobTypeName(job->type), mi, movers[mi].currentJobId);
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 4. Blueprint reservation consistency
// ---------------------------------------------------------------------------
int AuditBlueprintReservations(bool verbose) {
    int violations = 0;

    for (int b = 0; b < MAX_BLUEPRINTS; b++) {
        if (!blueprints[b].active) continue;
        Blueprint* bp = &blueprints[b];

        for (int s = 0; s < MAX_INPUTS_PER_STAGE; s++) {
            StageDelivery* sd = &bp->stageDeliveries[s];
            if (sd->reservedCount <= 0) continue;

            // Count active haul-to-blueprint jobs targeting this blueprint+stage
            int jobCount = 0;
            for (int j = 0; j < activeJobCount; j++) {
                int jobId = activeJobList[j];
                Job* job = &jobs[jobId];
                if (!job->active) continue;
                if (job->type != JOBTYPE_HAUL_TO_BLUEPRINT) continue;
                if (job->targetBlueprint != b) continue;
                jobCount += JobBlueprintUnits(job) > 0 ? JobBlueprintUnits(job) : 0;   // units, like reservedCount
            }

            if (sd->reservedCount > jobCount) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Blueprint %d at (%d,%d,z%d) stage slot %d: reservedCount=%d but only %d active haul-to-bp jobs",
                              b, bp->x, bp->y, bp->z, s, sd->reservedCount, jobCount);
                }
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 5. Stockpile slot reservation consistency
// ---------------------------------------------------------------------------
int AuditStockpileSlotReservations(bool verbose) {
    int violations = 0;

    for (int s = 0; s < stockpileHighWater; s++) {
        Stockpile* sp = &stockpiles[s];
        if (!sp->active) continue;

        int totalSlots = sp->width * sp->height;
        for (int idx = 0; idx < totalSlots; idx++) {
            if (!sp->cells[idx]) continue;
            if (sp->reservedBy[idx] <= 0) continue;

            // Count active haul jobs targeting this stockpile+slot
            int lx = idx % sp->width;
            int ly = idx / sp->width;
            int worldX = sp->x + lx;
            int worldY = sp->y + ly;

            int jobCount = 0;
            for (int j = 0; j < activeJobCount; j++) {
                int jobId = activeJobList[j];
                Job* job = &jobs[jobId];
                if (!job->active) continue;
                // Haul jobs, and pot jobs holding the slot the pot comes back to (ReservePotReturnSlot)
                if (job->type != JOBTYPE_HAUL && job->type != JOBTYPE_MILK && job->type != JOBTYPE_FILL_WATER_POT) continue;
                if (job->targetStockpile != s) continue;
                if (job->targetSlotX != worldX || job->targetSlotY != worldY) continue;
                jobCount++;
            }

            if (sp->reservedBy[idx] != jobCount) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Stockpile %d slot (%d,%d): reservedBy=%d but %d active haul jobs target it",
                              s, worldX, worldY, sp->reservedBy[idx], jobCount);
                }
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 6. Stockpile freeSlotCount consistency
// ---------------------------------------------------------------------------
int AuditStockpileFreeSlotCounts(bool verbose) {
    int violations = 0;

    for (int s = 0; s < stockpileHighWater; s++) {
        Stockpile* sp = &stockpiles[s];
        if (!sp->active) continue;

        int computed = 0;
        int totalSlots = sp->width * sp->height;
        for (int idx = 0; idx < totalSlots; idx++) {
            if (!sp->cells[idx]) continue;
            if (sp->groundItemIdx[idx] >= 0) continue;

            int lx = idx % sp->width;
            int ly = idx / sp->width;
            int worldX = sp->x + lx;
            int worldY = sp->y + ly;
            if (!IsCellWalkableAt(sp->z, worldY, worldX)) continue;

            if (sp->slotIsContainer[idx]) {
                int containerIdx = sp->slots[idx];
                if (containerIdx >= 0 && containerIdx < MAX_ITEMS && items[containerIdx].active) {
                    const ContainerDef* def = GetContainerDef(items[containerIdx].type);
                    if (def && items[containerIdx].contentCount + sp->reservedBy[idx] < def->maxContents) {
                        computed++;
                    }
                }
            } else if (sp->slotCounts[idx] + sp->reservedBy[idx] < StockpileSlotCapacity(sp, idx)) {
                computed++;
            }
        }

        if (computed != sp->freeSlotCount) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Stockpile %d at (%d,%d,z%d): freeSlotCount=%d but computed=%d",
                          s, sp->x, sp->y, sp->z, sp->freeSlotCount, computed);
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 7. Equipped tool consistency
// ---------------------------------------------------------------------------
static int AuditEquippedTools(bool verbose) {
    int violations = 0;

    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];

        if (!m->active) {
            if (m->equippedTool >= 0) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Inactive mover %d has equippedTool=%d (should be -1)", i, m->equippedTool);
                }
            }
            continue;
        }

        int toolIdx = m->equippedTool;
        if (toolIdx < 0) continue;

        if (toolIdx >= MAX_ITEMS) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedTool=%d (out of range)", i, toolIdx);
            }
            continue;
        }

        Item* tool = &items[toolIdx];
        if (!tool->active) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedTool=%d but item is inactive", i, toolIdx);
            }
            continue;
        }

        if (tool->state != ITEM_CARRIED) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedTool=%d but item state is %d (expected ITEM_CARRIED=%d)",
                          i, toolIdx, tool->state, ITEM_CARRIED);
            }
        }

        if (tool->reservedBy != i) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedTool=%d but item.reservedBy=%d (expected %d)",
                          i, toolIdx, tool->reservedBy, i);
            }
        }

        if (!(itemDefs[tool->type].flags & IF_TOOL)) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedTool=%d (%s) but item lacks IF_TOOL flag",
                          i, toolIdx, ItemName(tool->type));
            }
        }
    }

    // Check equipped clothing consistency
    for (int i = 0; i < moverCount; i++) {
        Mover* m = &movers[i];
        if (!m->active) {
            if (m->equippedClothing >= 0) {
                violations++;
                if (verbose) {
                    AUDIT_LOG("Inactive mover %d has equippedClothing=%d (should be -1)", i, m->equippedClothing);
                }
            }
            continue;
        }

        int clothIdx = m->equippedClothing;
        if (clothIdx < 0) continue;

        if (clothIdx >= MAX_ITEMS) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedClothing=%d (out of range)", i, clothIdx);
            }
            continue;
        }

        Item* cloth = &items[clothIdx];
        if (!cloth->active) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedClothing=%d but item is inactive", i, clothIdx);
            }
            continue;
        }

        if (cloth->state != ITEM_CARRIED) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedClothing=%d but item state is %d (expected ITEM_CARRIED=%d)",
                          i, clothIdx, cloth->state, ITEM_CARRIED);
            }
        }

        if (cloth->reservedBy != i) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedClothing=%d but item.reservedBy=%d (expected %d)",
                          i, clothIdx, cloth->reservedBy, i);
            }
        }

        if (!(itemDefs[cloth->type].flags & IF_CLOTHING)) {
            violations++;
            if (verbose) {
                AUDIT_LOG("Mover %d equippedClothing=%d (%s) but item lacks IF_CLOTHING flag",
                          i, clothIdx, ItemName(cloth->type));
            }
        }
    }

    // Held and worn-on-back items (inventory.c): active, ITEM_CARRIED, reserved by the mover;
    // a two-handed item fills both hands, a one-handed one only one
    for (int i = 0; i < moverCount; i++) {
        const Mover* m = &movers[i];
        int slots[3] = { m->hands[0], m->hands[1], m->wornBack };
        for (int k = 0; k < 3; k++) {
            int it = slots[k];
            if (it < 0) continue;
            if (!m->active) {
                violations++;
                if (verbose) AUDIT_LOG("Inactive mover %d still holds/wears item %d", i, it);
                continue;
            }
            if (it >= MAX_ITEMS || !items[it].active || items[it].state != ITEM_CARRIED || items[it].reservedBy != i) {
                violations++;
                if (verbose) AUDIT_LOG("Mover %d %s=%d but item is not carried by it", i, k < 2 ? "hand" : "wornBack", it);
            }
        }
        if (m->active && m->hands[0] >= 0 && m->hands[0] == m->hands[1] && m->hands[0] < MAX_ITEMS &&
            !ItemIsTwoHanded(items[m->hands[0]].type)) {
            violations++;
            if (verbose) AUDIT_LOG("Mover %d holds one-handed item %d in both hands", i, m->hands[0]);
        }
        for (int h = 0; h < 2 && m->active; h++) {
            int it = m->hands[h];
            if (it >= 0 && it < MAX_ITEMS && ItemIsTwoHanded(items[it].type) && m->hands[1 - h] != it) {
                violations++;
                if (verbose) AUDIT_LOG("Mover %d holds two-handed item %d in one hand", i, it);
            }
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// Run all audits
// 8. Farm consistency: farmActiveCells matches actual tilled count
int AuditFarmConsistency(bool verbose) {
    int violations = 0;
    int actualTilled = 0;

    for (int z = 0; z < gridDepth; z++) {
        for (int y = 0; y < gridHeight; y++) {
            for (int x = 0; x < gridWidth; x++) {
                if (FARM(x, y, z).tilled) {
                    actualTilled++;
                }
            }
        }
    }

    if (actualTilled != farmActiveCells) {
        violations++;
        if (verbose) {
            AUDIT_LOG("Farm: farmActiveCells=%d but actual tilled=%d",
                     farmActiveCells, actualTilled);
        }
    }

    return violations;
}

// ---------------------------------------------------------------------------
// 9. Container contents lists (Item.firstChild / nextSibling) match containedIn and
//    contentCount: every contained item is in its container's list exactly once
static int AuditContainerLists(bool verbose) {
    int violations = 0;
    for (int c = 0; c < itemHighWaterMark; c++) {
        if (!items[c].active) continue;
        int n = 0, guard = 0;
        for (int i = items[c].firstChild; i >= 0 && guard < MAX_ITEMS; i = items[i].nextSibling, guard++) {
            if (i >= MAX_ITEMS || !items[i].active || items[i].containedIn != c) {
                violations++;
                if (verbose) AUDIT_LOG("Item %d in the contents list of %d but containedIn=%d", i, c, i < MAX_ITEMS ? items[i].containedIn : -2);
                break;
            }
            n++;
        }
        int expected = 0;
        for (int i = 0; i < itemHighWaterMark; i++) if (items[i].active && items[i].containedIn == c) expected++;
        if (n != expected || items[c].contentCount != expected) {
            violations++;
            if (verbose) AUDIT_LOG("Container %d (%s): list %d, contentCount %d, actually inside %d",
                                   c, ItemName(items[c].type), n, items[c].contentCount, expected);
        }
    }
    return violations;
}

// ---------------------------------------------------------------------------
int RunStateAudit(bool verbose) {
    int total = 0;

    total += AuditItemStockpileConsistency(verbose);
    total += AuditItemReservations(verbose);
    total += AuditMoverJobConsistency(verbose);
    total += AuditBlueprintReservations(verbose);
    total += AuditStockpileSlotReservations(verbose);
    total += AuditStockpileFreeSlotCounts(verbose);
    total += AuditEquippedTools(verbose);
    total += AuditFarmConsistency(verbose);
    total += AuditContainerLists(verbose);

    if (verbose) {
        if (auditUseStdout) {
            printf("[AUDIT] Total violations: %d\n", total);
        } else {
            TraceLog(total > 0 ? LOG_WARNING : LOG_INFO, "[AUDIT] Total violations: %d", total);
        }
    }

    return total;
}
