// core/input_mode.h - Hierarchical input mode system
#ifndef INPUT_MODE_H
#define INPUT_MODE_H

#include <stdbool.h>
#include "../../vendor/raylib.h"    // Vector2 (dragStartGridF)
#include "../world/material.h"   // MaterialType (DrawMaterialFor)
#include "../entities/items.h"   // ItemType (DrawMaterialFor)

// Top-level input modes
typedef enum {
    MODE_NORMAL,
    MODE_DRAW,      // Direct level editing (walls, floors, ladders, stockpiles)
    MODE_WORK,      // Jobs for movers (mine, construct, gather)
    MODE_SANDBOX,   // Sim systems (water, fire, heat, etc.)
} InputMode;

// Sub-modes within WORK mode
typedef enum {
    SUBMODE_NONE,
    SUBMODE_DIG,      // Mine, Channel, Dig ramp, Remove floor/ramp
    SUBMODE_BUILD,    // Construct wall, Floor, Ladder, Ramp
    SUBMODE_HARVEST,  // Chop tree, Gather/Plant sapling
    SUBMODE_LINKING_STOCKPILES,  // Link stockpiles to workshops
    SUBMODE_LINKING_MECHANISM,   // Link a lever / plate to doors and valves (mechanisms.h)
} WorkSubMode;

// Actions within modes
typedef enum {
    ACTION_NONE,
    // Draw actions (direct level editing)
    ACTION_DRAW_WALL,
    ACTION_DRAW_FLOOR,
    ACTION_DRAW_LADDER,
    ACTION_DRAW_RAMP,
    ACTION_DRAW_STOCKPILE,
    ACTION_DRAW_REFUSE_PILE,  // Stockpile with rejectsRotten=false for rotten items
    ACTION_DRAW_WORKSHOP,  // Workshop category - sub-actions for each type
    ACTION_DRAW_WORKSHOP_STONECUTTER,
    ACTION_DRAW_WORKSHOP_SAWMILL,
    ACTION_DRAW_WORKSHOP_KILN,
    ACTION_DRAW_WORKSHOP_CHARCOAL_PIT,
    ACTION_DRAW_WORKSHOP_HEARTH,
    ACTION_DRAW_WORKSHOP_DRYING_RACK,
    ACTION_DRAW_WORKSHOP_ROPE_MAKER,
    ACTION_DRAW_WORKSHOP_CARPENTER,
    ACTION_DRAW_WORKSHOP_CAMPFIRE,
    ACTION_DRAW_WORKSHOP_GROUND_FIRE,
    ACTION_DRAW_WORKSHOP_BUTCHER,
    ACTION_DRAW_WORKSHOP_COMPOST_PILE,
    ACTION_DRAW_WORKSHOP_QUERN,
    ACTION_DRAW_WORKSHOP_LOOM,
    ACTION_DRAW_WORKSHOP_TANNING_RACK,
    ACTION_DRAW_WORKSHOP_TAILOR,
    ACTION_DRAW_WORKSHOP_MUD_MIXER,
    ACTION_DRAW_WORKSHOP_STOVE,
    ACTION_DRAW_WORKSHOP_COUNTER,
    ACTION_DRAW_SOIL,      // Soil category - sub-actions for each type
    ACTION_DRAW_SOIL_DIRT,
    ACTION_DRAW_SOIL_CLAY,
    ACTION_DRAW_SOIL_GRAVEL,
    ACTION_DRAW_SOIL_SAND,
    ACTION_DRAW_SOIL_PEAT,
    ACTION_DRAW_SOIL_ROCK,
    ACTION_DRAW_TRANSPORT,  // Transport category - sub-actions for track/train
    ACTION_DRAW_TRACK,      // Place/remove train tracks
    ACTION_DRAW_TRAIN,      // Place/remove trains on tracks
    ACTION_DRAW_PLATFORM,   // Place/remove platforms next to tracks
    ACTION_DRAW_WIDETRACK,  // Draw / erase 2-wide track (widetrack.h): drag a route
    // Work > Dig actions
    ACTION_WORK_MINE,
    ACTION_WORK_CHANNEL,
    ACTION_WORK_DIG_RAMP,
    ACTION_WORK_REMOVE_FLOOR,
    ACTION_WORK_REMOVE_RAMP,
    ACTION_WORK_BLAST,      // Blast mining: a gunpowder charge per designated wall (explosion.c)
    // Work > Build actions
    ACTION_WORK_CONSTRUCT,
    ACTION_WORK_FLOOR,
    ACTION_WORK_LADDER,
    ACTION_WORK_RAMP,
    ACTION_WORK_FURNITURE,
    ACTION_WORK_DOOR,
    ACTION_WORK_WORKSHOP,  // Workshop category - sub-actions for each type
    ACTION_WORK_WORKSHOP_CAMPFIRE,
    ACTION_WORK_WORKSHOP_DRYING_RACK,
    ACTION_WORK_WORKSHOP_ROPE_MAKER,
    ACTION_WORK_WORKSHOP_CHARCOAL_PIT,
    ACTION_WORK_WORKSHOP_HEARTH,
    ACTION_WORK_WORKSHOP_STONECUTTER,
    ACTION_WORK_WORKSHOP_SAWMILL,
    ACTION_WORK_WORKSHOP_KILN,
    ACTION_WORK_WORKSHOP_CARPENTER,
    ACTION_WORK_WORKSHOP_GROUND_FIRE,
    ACTION_WORK_WORKSHOP_BUTCHER,
    ACTION_WORK_WORKSHOP_COMPOST_PILE,
    ACTION_WORK_WORKSHOP_QUERN,
    ACTION_WORK_WORKSHOP_LOOM,
    ACTION_WORK_WORKSHOP_TANNING_RACK,
    ACTION_WORK_WORKSHOP_TAILOR,
    ACTION_WORK_WORKSHOP_MUD_MIXER,
    ACTION_WORK_WORKSHOP_STOVE,
    ACTION_WORK_WORKSHOP_COUNTER,
    // Work > Harvest actions
    ACTION_WORK_CHOP,
    ACTION_WORK_CHOP_FELLED,
    ACTION_WORK_GATHER_SAPLING,
    ACTION_WORK_PLANT_SAPLING,
    ACTION_WORK_GATHER_GRASS,
    ACTION_WORK_GATHER_REEDS,
    ACTION_WORK_GATHER_TREE,
    ACTION_WORK_HARVEST_BERRY,
    ACTION_WORK_KNAP,
    ACTION_WORK_DIG_ROOTS,
    // Work > Clean (top-level, no submode)
    ACTION_WORK_CLEAN,
    // Work > Doors (top-level): mark doors to be opened or shut (the other way from how they are)
    ACTION_WORK_OPERATE_DOOR,
    // Work > Gather (top-level, no submode)
    ACTION_WORK_GATHER,
    // Work > Explore (top-level, no submode)
    ACTION_WORK_EXPLORE,
    // Work > Hunt (top-level, entity-based designation)
    ACTION_WORK_HUNT,
    // Work > Farm (top-level, drag-designate)
    ACTION_WORK_FARM,
    // Sandbox actions (sim systems)
    ACTION_SANDBOX_WATER,
    ACTION_SANDBOX_FIRE,
    ACTION_SANDBOX_HEAT,
    ACTION_SANDBOX_COLD,
    ACTION_SANDBOX_SMOKE,
    ACTION_SANDBOX_STEAM,
    ACTION_SANDBOX_GRASS,
    ACTION_SANDBOX_TREE,
    ACTION_SANDBOX_SCULPT,      // Category action
    ACTION_SANDBOX_LOWER,       // Lower terrain (carve down)
    ACTION_SANDBOX_RAISE,       // Raise terrain (build up)
    ACTION_SANDBOX_LIGHT,       // Place/remove light sources
    ACTION_SANDBOX_BUSH,        // Place/remove bushes
    ACTION_SANDBOX_MOVER,       // Place mover at clicked cell
    ACTION_WORK_BELT,           // Work > Build: conveyor belt blueprints (appended: keeps other values)
    ACTION_WORK_SHAFT,          // Work > Build: elevator shaft blueprints (appended)
    ACTION_DRAW_TOWN,           // Draw > Town (category): roads and lots (town.c, appended)
    ACTION_DRAW_ROAD,           // Draw > Town: pave a road
    ACTION_DRAW_LOT_HOME,       // Draw > Town: a home lot, the house appears at once
    ACTION_DRAW_LOT_WORK,       // Draw > Town: a work lot, the workplace appears at once
    ACTION_DRAW_LOT_MILL,       // Draw > Town: a mill (querns + granary)
    ACTION_DRAW_LOT_FARM,       // Draw > Town: a wheat farm (field + seed store)
    ACTION_DRAW_LOT_GRANARY,    // Draw > Town: a granary (wheat + flour for the winter)
    ACTION_WORK_DRAIN,          // Work > Build: a line of floor drain blueprints (pipes.h, appended)
    ACTION_WORK_DRAIN_OUTLET,   // Work > Build: a drain outlet blueprint (appended)
    ACTION_DRAW_LOT_BARRACKS,   // Draw > Town: a barracks (many beds, no toilet; appended)
    ACTION_DRAW_LOT_TOILETS,    // Draw > Town: public toilets (appended)
    ACTION_DRAW_LOT_MARKET,     // Draw > Town: a supermarket (all the bread, picked up free; appended)
    ACTION_WORK_FENCE,          // Work > Build: railings and gates (a pen), its own tool (appended)
    ACTION_DRAW_LOT_PASTURE,    // Draw > Town: a pasture (railing ring, gate, trough, a herd; appended)
    ACTION_DRAW_LOT_BUTCHER,    // Draw > Town: a butcher (culls the pastures past their keep; appended)
    ACTION_DRAW_LOT_DINER,      // Draw > Town: a diner (burgers; appended)
    ACTION_DRAW_LOT_DAIRY,      // Draw > Town: a dairy (milks the pastures, cheese; appended)
    ACTION_DRAW_LOT_TANNERY,    // Draw > Town: a tannery (hides to leather, shoes; appended)
    ACTION_DRAW_LOT_BREWERY,    // Draw > Town: a brewery (beer and cola in reusable bottles; appended)
    ACTION_DRAW_LOT_BEET_FARM,  // Draw > Town: a sugar beet farm (appended)
    ACTION_DRAW_LOT_PEAT_PIT,   // Draw > Town: a peat pit (appended)
    ACTION_DRAW_LOT_SAND_PIT,   // Draw > Town: a sand pit (appended)
    ACTION_DRAW_LOT_GLASS_KILN, // Draw > Town: a glass kiln (charcoal, glass, bottles; appended)
    ACTION_DRAW_LOT_WOODLOT,    // Draw > Town: a woodlot (a managed grove: logs; appended)
    ACTION_DRAW_LOT_WOODSHOP,   // Draw > Town: a woodshop (planks, kegs, wooden cups; appended)
    ACTION_DRAW_LOT_FLAX_FARM,  // Draw > Town: a flax farm (flax fibre for the tailor; appended)
    ACTION_DRAW_LOT_TAILOR,     // Draw > Town: a tailor (loom and bench: linen, tunics, vests; appended)
} InputAction;

// Current input state
extern InputMode inputMode;
extern WorkSubMode workSubMode;  // Sub-mode within WORK
extern InputAction inputAction;
extern int selectedMaterial;  // 1-based material index
// Draw material for a selectedMaterial value (input.c drawMaterials: also the ghost preview)
void DrawMaterialFor(int selected, MaterialType* outMat, ItemType* outSource);
// The help panel's lines (input.c): global keys + what keys do on a hovered thing
int InputHelpLines(char lines[][64], int max);

// Soil pile mode settings
extern float soilPileRadius;  // How far soil spreads in pile mode (shift+draw)

// Terrain brush state
extern int terrainBrushRadius;     // 0-3 for 1x1, 3x3, 5x5, 7x7
extern int lastBrushX;             // Previous mouse grid position
extern int lastBrushY;
extern bool brushStrokeActive;     // True during continuous drag

// Drag state
extern bool isDragging;
extern int dragStartX;
extern int dragStartY;
extern Vector2 dragStartGridF;   // the drag's start in cells, unrounded (tools that snap to grid corners)
extern int dragStartZ;

// Quick edit mode - left/right click draws/erases walls in normal mode
extern bool quickEditEnabled;

// Ramp direction selection (defined in input.c)
#include "../world/grid.h"  // For CellType
extern CellType selectedRampDirection;
extern int selectedBeltDirection;            // BeltDir for new belt blueprints
const char* GetSelectedBeltDirectionName(void);

// Quit confirmation
extern bool shouldQuit;

// Mode management
void InputMode_Reset(void);
void InputMode_ExitToNormal(void);   // Go directly to normal (re-tap mode key)
// Select an action the way its menu would: mode and submode come from the action registry.
void InputMode_SelectAction(InputAction action);

// How a build tool with a Draw/Work twin is done (docs/todo/ui/find-palette.md step 3):
// true = now (the Draw tool: instant, the developer's cheat), false = order (the Work tool: a
// designation or blueprint the workers carry out). The Draw bar no longer lists the twinned
// tools; picking one in the Work bar gives the tool in this how, and I flips it. Each game sets
// it (GameDef.buildNow: sandbox / dollhouse now, survival / island order); scenarios: now.
extern bool buildNow;
InputAction InputMode_HowOf(InputAction action);   // the action or its twin, per buildNow
void InputMode_FlipHow(void);                      // I: flip buildNow and the current tool

// Link stockpiles to workshop `wsIdx`: the next stockpile click links it (ESC/L ends).
void InputMode_StartLinking(int wsIdx);
void InputMode_StartMechanismLinking(int idx);   // a lever / plate: click doors and valves (mechanisms.h)

void SetSelectedFurnitureRecipe(int recipeIndex);
void SelectBuildRecipe(int recipeIndex);       // selects it in its category (wall, ladder, furniture, ...)
bool IsBuildRecipeSelected(int recipeIndex);    // the selected one in its category
int GetSelectedFurnitureRecipe(void);

// Get display strings for input bar
const char* InputMode_GetModeName(void);

// Recipe selection (defined in input.c)
const char* GetSelectedWallRecipeName(void);
const char* GetSelectedFloorRecipeName(void);
const char* GetSelectedLadderRecipeName(void);
const char* GetSelectedFurnitureRecipeName(void);
const char* GetSelectedDoorRecipeName(void);

#endif
