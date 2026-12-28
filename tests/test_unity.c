// test_unity.c - Unity build for tests
//
// Includes all game logic without main.c and rendering code.
// Tests include this file instead of listing individual source files.

#include "../vendor/raylib.h"

// Stub prototypes (satisfy -Wmissing-prototypes)
void ProfileBegin(const char* name);
void ProfileEnd(const char* name);
void ProfileAccumBegin(const char* name);
void ProfileAccumEnd(const char* name);
void ProfileFrameEnd(void);
void ProfileReset(void);
void ProfileCount(const char* name, int n);
void ProfileCountSet(const char* name, int n);
void AddMessage(const char* text, Color color);
void TriggerScreenShake(float intensity, float duration);

// Stub profiler functions - tests don't need real profiling
void ProfileBegin(const char* name) { (void)name; }
void ProfileEnd(const char* name) { (void)name; }
void ProfileAccumBegin(const char* name) { (void)name; }
void ProfileAccumEnd(const char* name) { (void)name; }
void ProfileFrameEnd(void) {}
void ProfileReset(void) {}
void ProfileCount(const char* name, int n) { (void)name; (void)n; }
void ProfileCountSet(const char* name, int n) { (void)name; (void)n; }

// Stub UI functions - tests don't need real UI
void AddMessage(const char* text, Color color) { (void)text; (void)color; }
void TriggerScreenShake(float intensity, float duration) { (void)intensity; (void)duration; }

// View state stubs (needed by saveload.c)
float zoom = 1.0f;
Vector2 offset = {0};
int currentViewZ = 0;
int followMoverIdx = -1;   // camera follow (selection.c's follow toggle)
void InputMode_StartLinking(int wsIdx) { (void)wsIdx; }   // selection.c's Link verb (input_mode.c)
void InputMode_StartMechanismLinking(int idx) { (void)idx; }   // selection.c's lever / plate Link verb (input_mode.c)

// Global variables needed by terrain generators
#include <stdint.h>
uint64_t worldSeed = 12345;
float rampNoiseScale = 0.04f;
float rampDensity = 0.6f;

// HillsSoilsWater terrain generator knobs
int hillsWaterRiverCount = 2;
int hillsWaterRiverWidth = 2;
int hillsWaterLakeCount = 1;
int hillsWaterLakeRadius = 6;
float hillsWaterWetnessBias = 0.15f;
bool hillsWaterConnectivityReport = false;
bool hillsWaterConnectivityFixSmall = true;
int hillsWaterConnectivitySmallThreshold = 50;
bool hillsSkipBuildings = false;

// Game mode (defaults to sandbox in tests — no starvation death)
// Typedef here because game_state.h is included later by saveload.c
#define GAME_MODE_DEFINED
typedef enum { GAME_MODE_SANDBOX, GAME_MODE_SURVIVAL } GameMode;
GameMode gameMode = GAME_MODE_SANDBOX;
bool gameOverTriggered = false;
double survivalStartTime = 0.0;
double survivalDuration = 0.0;
bool hungerEnabled = false;
bool energyEnabled = false;
bool bodyTempEnabled = false;
bool thirstEnabled = false;
bool bladderEnabled = false;

// World systems
#include "../src/world/cell_defs.c"
#include "../src/world/material.c"
#include "../src/world/grid.c"
#include "../src/world/biome.c"
#include "../src/world/terrain.c"
#include "../src/world/island_gen.c"
#include "../src/world/soil_mix.c"
#include "../src/world/field_gen.c"
#define NAV_HOST_HEADER "../src/world/nav_host.h"
#include "../nav/nav.c"
#include "../src/world/pathfinding.c"
#include "../src/world/designations.c"
#include "../src/world/construction.c"

// Simulation systems
#include "../src/core/sim_manager.c"
#include "../src/simulation/water.c"
#include "../src/simulation/tide.c"
#include "../src/simulation/fire.c"
#include "../src/simulation/smoke.c"
#include "../src/simulation/explosion.c"
#include "../src/simulation/vapour.c"
#include "../src/world/support.c"
#include "../src/core/effects.c"
#include "../src/simulation/steam.c"
#include "../src/simulation/groundwear.c"
#include "../src/simulation/moisture.c"
#include "../src/simulation/floordirt.c"
#include "../src/simulation/temperature.c"
#include "../src/simulation/weather.c"
#include "../src/core/event_log.c"
#include "../src/simulation/trees.c"
#include "../src/simulation/lighting.c"
#include "../src/simulation/plants.c"
#include "../src/simulation/farming.c"
#include "../src/simulation/balance.c"
#include "../src/simulation/mood.c"
#include "../src/simulation/needs.c"

// Core systems
#include "../src/core/time.c"

// Steering library (used by animals.c)
#include "../experiments/steering/steering.c"

// Entity systems
#include "../src/entities/items.c"
#include "../src/entities/item_defs.c"
#include "../src/entities/tool_quality.c"
#include "../src/entities/butchering.c"
#include "../src/entities/stacking.c"
#include "../src/entities/containers.c"
#include "../src/entities/inventory.c"
#include "../src/entities/action_queue.c"
#include "../src/entities/plan.c"
#include "../src/entities/money.c"
#include "../src/entities/places.c"
#include "../src/entities/visit.c"
#include "../src/entities/adverts.c"
#include "../src/entities/stockpiles.c"
#include "../src/entities/animals.c"
#include "../src/entities/trains.c"
#include "../src/entities/widetrack.c"
#include "../src/entities/belts.c"
#include "../src/entities/throwing.c"
#include "../src/entities/service.c"
#include "../src/entities/ladders.c"
#include "../src/entities/elevators.c"
#include "../src/entities/mover.c"
#include "../src/entities/notice.c"
#include "../src/entities/talk.c"
#include "../src/entities/relations.c"
#include "../src/entities/chase.c"
#include "../src/entities/activity.c"
#include "../src/entities/social.c"
#include "../src/entities/shoes.c"
#include "../src/entities/clothes.c"
#include "../src/entities/work_motion.c"
#include "../src/entities/bottles.c"
#include "../src/entities/town.c"
#include "../src/entities/namegen.c"
#include "../src/entities/workshops.c"
#include "../src/entities/furniture.c"
#include "../src/entities/jobs.c"
#include "../src/simulation/rooms.c"
#include "../src/core/state_audit.c"
#include "../src/core/saveload.c"
#include "../src/world/grid_layers.c"
#include "../src/world/pipes.c"
#include "../src/world/pumps.c"
#include "../src/world/mechanisms.c"
#include "../src/core/describe.c"
#include "../src/core/command_args.c"
#include "../src/core/find_index.c"
#include "../src/core/selection.c"
