// core/input_mode.c - Hierarchical input mode system
#include "input_mode.h"
#include "action_registry.h"
#include "../game_state.h"  // Includes raylib.h
#include "../simulation/lighting.h"
#include "../entities/workshops.h"
#include "../world/mechanisms.h"
#include <stdio.h>

// State
InputMode inputMode = MODE_NORMAL;
WorkSubMode workSubMode = SUBMODE_NONE;
InputAction inputAction = ACTION_NONE;
int selectedMaterial = 1;
bool buildNow = true;

// Terrain brush state
int terrainBrushRadius = 1;  // Default 3x3
int lastBrushX = -1;
int lastBrushY = -1;
bool brushStrokeActive = false;

bool isDragging = false;
int dragStartX = 0;
int dragStartY = 0;
Vector2 dragStartGridF = { 0 };
int dragStartZ = 0;

bool quickEditEnabled = true;  // Left/right click draws/erases walls in normal mode

bool showQuitConfirm = false;
bool shouldQuit = false;

void InputMode_Reset(void) {
    inputMode = MODE_NORMAL;
    workSubMode = SUBMODE_NONE;
    inputAction = ACTION_NONE;
    selectedMaterial = 1;
    isDragging = false;
}

InputAction InputMode_HowOf(InputAction action) {
    const ActionDef* def = GetActionDef(action);
    if (def->twin == ACTION_NONE) return action;
    bool isNow = def->requiredMode == MODE_DRAW;
    return isNow == buildNow ? action : def->twin;
}

void InputMode_FlipHow(void) {
    buildNow = !buildNow;
    if (inputAction != ACTION_NONE && GetActionDef(inputAction)->twin != ACTION_NONE) {
        InputAction a = InputMode_HowOf(inputAction);
        InputMode_SelectAction(a);
        if (buildNow) selectedMaterial = 1;
    }
    if (buildNow) AddMessage("Builds now: instant (dev)", YELLOW);
    else AddMessage("Builds by order: the workers build it", BLUE);
}

void InputMode_ExitToNormal(void) {
    if (isDragging) return;
    inputMode = MODE_NORMAL;
    workSubMode = SUBMODE_NONE;
    inputAction = ACTION_NONE;
    selectedMaterial = 1;
    linkingWorkshopIdx = -1;  // Reset linking state
    linkingMechanismIdx = -1;
}

void InputMode_StartLinking(int wsIdx) {
    if (wsIdx < 0 || wsIdx >= MAX_WORKSHOPS || !workshops[wsIdx].active) return;
    workSubMode = SUBMODE_LINKING_STOCKPILES;
    linkingWorkshopIdx = wsIdx;
    AddMessage("LINKING MODE: Click stockpile to link (ESC to cancel)", YELLOW);
}

void InputMode_StartMechanismLinking(int idx) {
    if (idx < 0 || idx >= MAX_MECHANISMS || mechanisms[idx].kind == MECH_NONE) return;
    inputMode = MODE_WORK;
    workSubMode = SUBMODE_LINKING_MECHANISM;
    linkingMechanismIdx = idx;
    AddMessage("LINKING: click a door or valve to link it, again to unlink (ESC or L: done)", YELLOW);
}

void InputMode_SelectAction(InputAction action) {
    const ActionDef* def = GetActionDef(action);
    inputMode = def->requiredMode;
    workSubMode = def->requiredSubMode;
    inputAction = action;
}

const char* InputMode_GetModeName(void) {
    switch (inputMode) {
        case MODE_NORMAL:  return "NORMAL";
        case MODE_DRAW:    return "DRAW";
        case MODE_WORK:    return "WORK";
        case MODE_SANDBOX: return "SANDBOX";
        default:           return "???";
    }
}
