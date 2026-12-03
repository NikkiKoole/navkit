#ifndef GAME_STATE_H
#define GAME_STATE_H

#include "../vendor/raylib.h"
#include "world/grid.h"
#include "world/terrain.h"
#include "world/pathfinding.h"
#include "world/designations.h"
#include "entities/mover.h"
#include "entities/animals.h"
#include "entities/trains.h"
#include "entities/items.h"
#include "entities/jobs.h"
#include "entities/stockpiles.h"
#include "simulation/water.h"
#include "simulation/fire.h"
#include "simulation/smoke.h"
#include "simulation/steam.h"
#include "simulation/groundwear.h"
#include "simulation/temperature.h"
#include "core/inspect.h"
#include "core/time.h"
#include "../shared/profiler.h"
#include "../shared/ui.h"
#include "../assets/atlas.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

// ============================================================================
// Constants
// ============================================================================

#define MAX_AGENTS  50

// Item rendering sizes (fraction of CELL_SIZE)
#define ITEM_SIZE_GROUND    0.6f
#define ITEM_SIZE_CARRIED   0.5f
#define ITEM_SIZE_STOCKPILE 0.6f

// Mover rendering
#define MOVER_SIZE          0.75f
#define WORK_SWAY_FREQ      3.0f    // Hz — back/forth cycles per second (adjacent work)
#define WORK_SWAY_AMPLITUDE 0.08f   // fraction of CELL_SIZE
#define WORK_BOB_FREQ       4.0f    // Hz — bounce cycles per second (on-tile work)
#define WORK_BOB_AMPLITUDE  0.10f   // fraction of CELL_SIZE

// ============================================================================
// Types
// ============================================================================

// Multi-agent pathfinding
typedef struct {
    Point start;
    Point goal;
    Point path[MAX_PATH];
    int pathLength;
    Color color;
    bool active;
} Agent;

// Extended mover struct for rendering (adds Color)
typedef struct {
    Color color;
} MoverRenderData;

// ============================================================================
// Global State (externed here, defined in game_state.c)
// ============================================================================

// World seed for reproducible terrain generation
// Set via --seed <number> or auto-generated from time
extern uint64_t worldSeed;
// True when the seed must not change: --seed was given, or a headless run (seed 0
// unless --seed). Games then build their world from worldSeed instead of a new
// random seed, so runs are repeatable.
extern bool worldSeedFixed;

// View/Camera
extern float zoom;
extern Vector2 offset;
extern Texture2D atlas;
extern int currentViewZ;
extern bool frontViewMode;
extern int frontViewY;      // Which world-Y slice is the "front" row
extern int frontViewDepth;  // Number of depth layers visible (1-20)

// Screen shake
extern float screenShakeIntensity;
extern float screenShakeDuration;
extern float screenShakeTime;

// Display toggles
extern bool showGraph;
extern bool showEntrances;
extern bool showChunkBoundaries;
extern bool showMovers;
extern int smokeOverPeople;   // most a mover or animal standing in smoke / steam is hidden (alpha 0-255)
extern bool moverFaces;   // faces turn with the walking direction, mouth shows mood
extern bool usePixelPerfectMovers;
extern bool showMoverPaths;
extern bool showJobLines;
extern bool showNeighborCounts;
extern bool showOpenArea;
extern bool showKnotDetection;
extern bool showStuckDetection;
extern bool cullDrawing;
extern bool showItems;
extern bool showSimSources;
extern bool showCursorDebug;
extern bool showHelpPanel;
extern bool paused;
extern int followMoverIdx;

// Pathfinding settings
extern int pathAlgorithm;
extern const char* algorithmNames[];
extern int currentDirection;
extern const char* directionNames[];

// Tool selection
extern int currentTool;
extern const char* toolNames[];

// Terrain selection
extern int currentTerrain;
extern const char* terrainNames[];
extern const int terrainCount;     // entries in terrainNames
extern float rampNoiseScale;
extern float rampDensity;
extern int hillsWaterRiverCount;
extern int hillsWaterRiverWidth;
extern int hillsWaterLakeCount;
extern int hillsWaterLakeRadius;
extern float hillsWaterWetnessBias;
extern bool hillsWaterConnectivityReport;
extern bool hillsWaterConnectivityFixSmall;
extern int hillsWaterConnectivitySmallThreshold;
extern MaterialType currentTreeType;
extern const char* treeTypeNames[];

// Game mode
#ifndef GAME_MODE_DEFINED
#define GAME_MODE_DEFINED
typedef enum { GAME_MODE_SANDBOX, GAME_MODE_SURVIVAL } GameMode;
#endif
extern GameMode gameMode;
extern bool gameOverTriggered;
extern double survivalStartTime;
extern double survivalDuration;

// Mover needs toggles (default: off in sandbox, on in survival)
extern bool hungerEnabled;
extern bool energyEnabled;
extern bool bodyTempEnabled;
extern bool thirstEnabled;
extern bool bladderEnabled;

// UI mode: dev (full panels) vs play (minimal HUD)
extern bool devUI;

// Terrain gen: skip building placement in HillsSoilsWater
extern bool hillsSkipBuildings;

// UI section collapse state — super-groups
extern bool sectionWorld;
extern bool sectionEntities;
extern bool sectionSimulation;
extern bool sectionWeatherTime;
extern bool sectionRenderDebug;

// Advanced sub-toggles
extern bool sectionWaterAdvanced;
extern bool sectionFireAdvanced;
extern bool sectionTemperatureAdvanced;
extern bool sectionEntropyAdvanced;
extern bool sectionSteamAdvanced;

// Existing sub-sections
extern bool sectionPathfinding;
extern bool sectionMapEditing;
extern bool sectionMovers;
extern bool sectionMoverNeeds;
extern bool sectionMoverAvoidance;
extern bool sectionWater;
extern bool sectionFire;
extern bool sectionSmoke;
extern bool sectionSteam;
extern bool sectionTemperature;
extern bool showTemperatureOverlay;
extern bool showWaterFlow;
extern bool waterFlecks;
extern bool sectionEntropy;
extern bool sectionTrees;
extern bool sectionMoverWalls;
extern bool sectionMoverDebug;
extern bool sectionDebug;
extern bool sectionDebugRendering;
extern bool sectionDebugPathfinding;
extern bool sectionDebugMovers;
extern bool sectionDebugOverlays;
extern bool sectionProfiler;
extern bool sectionCounters;
extern bool sectionMemory;
extern bool sectionMemGrid;
extern bool sectionMemPath;
extern bool sectionMemEntities;
extern bool sectionMemSpatial;
extern bool sectionJobs;
extern bool sectionTime;
extern bool sectionBalance;
extern bool sectionWeather;
extern bool sectionLighting;

// Hover state
extern int hoveredStockpile;
extern int hoveredWorkshop;
extern int workshopSelectedBillIdx;
extern int linkingWorkshopIdx;
extern int hoveredMover;
extern int hoveredAnimal;
extern int hoveredItemCell[16];
extern int hoveredItemCount;
extern int hoveredDesignationX;
extern int hoveredDesignationY;
extern int hoveredDesignationZ;

// Test map


// Agents
extern int agentCountSetting;
extern Agent agents[MAX_AGENTS];
extern int agentCount;

// Mover settings
extern int moverCountSetting;
extern int itemCountSetting;
extern MoverRenderData moverRenderData[MAX_MOVERS];

// ============================================================================
// Helper Functions
// ============================================================================

// Screen/Grid coordinate conversion
Vector2 ScreenToGrid(Vector2 screen);
Vector2 ScreenToWorld(Vector2 screen);
Vector2 ScreenToGridFrontView(Vector2 screen);   // returns (gridX, gridZ) for front layer
Vector2 ScreenToGridFrontViewLayer(Vector2 screen, int layer, int depthLayers);
bool FrontViewPickCell(Vector2 screen, int *outX, int *outY, int *outZ);  // front-to-back pick
int GetMoverAtFrontView(float screenX, float screenY, int yStart, int yEnd);
int GetAnimalAtFrontView(float screenX, float screenY, int yStart, int yEnd);

// Get random color for agents/movers
Color GetRandomColor(void);

// Get stockpile at grid position
int GetStockpileAtGrid(int gx, int gy, int gz);

// Get mover at world position
int GetMoverAtWorldPos(float wx, float wy, int wz);

// Get animal at world position
int GetAnimalAtWorldPos(float wx, float wy, int wz);

// Get items at cell
int GetItemsAtCell(int cellX, int cellY, int cellZ, int* outItems, int maxItems);

// Generate terrain based on currentTerrain setting
void GenerateCurrentTerrain(void);

// Spawn an idle mover on a walkable cell, with name, appearance and traits like
// every in-game spawn (no-op if the cell isn't walkable or MAX_MOVERS is reached)
void SpawnMoverAt(int cx, int cy, int cz);

// Screen shake
void TriggerScreenShake(float intensity, float duration);
void UpdateScreenShake(float dt);
Vector2 GetScreenShakeOffset(void);

#endif // GAME_STATE_H
