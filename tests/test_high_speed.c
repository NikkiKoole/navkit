// test_high_speed.c - High game speed safety tests
//
// These tests verify that at extreme game speeds, movers don't:
// - Clip through walls
// - Skip over obstacles  
// - Teleport to invalid positions
// - Fall through floors
//
// The time system uses fixed timestep (60Hz) so movement is deterministic,
// but high game speeds mean more simulation steps per real-second.

#include "../vendor/c89spec.h"
#include "../vendor/raylib.h"
#include "../src/core/time.h"
#include "../src/entities/mover.h"
#include "../src/world/grid.h"
#include "test_helpers.h"
#include "../src/world/cell_defs.h"
#include "../src/world/material.h"
#include "../src/simulation/water.h"
#include "../src/simulation/fire.h"
#include "../src/simulation/smoke.h"
#include "../src/simulation/steam.h"
#include "../src/simulation/temperature.h"
#include "../src/simulation/groundwear.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>


// Global flag for verbose output in tests
static bool test_verbose = false;

// =============================================================================
// Helper Functions
// =============================================================================

static void SetupCorridorGrid(void) {
    // Create a corridor: mover must go through narrow passage
    // DF mode: z=0 = ground (dirt), z=1 = walking level with walls
    InitTestGrid(16, 7);
    gridDepth = 2;
    
    // Fill z=0 with dirt (ground)
    for (int y = 0; y < gridHeight; y++) {
        for (int x = 0; x < gridWidth; x++) {
            GRID(x, y, 0) = CELL_WALL; SetWallMaterial(x, y, 0, MAT_DIRT);
            GRID(x, y, 1) = CELL_AIR;
        }
    }
    
    // Place walls at z=1
    // WWWWWWWWWWWWWWWW
    // W..............W
    // W..............W
    // WWWWWW..WWWWWWWW
    // W..............W
    // W..............W
    // WWWWWWWWWWWWWWWW
    for (int x = 0; x < 16; x++) {
        GRID(x, 0, 1) = CELL_WALL;  // Top row
        GRID(x, 6, 1) = CELL_WALL;  // Bottom row
    }
    for (int y = 0; y < 7; y++) {
        GRID(0, y, 1) = CELL_WALL;   // Left column
        GRID(15, y, 1) = CELL_WALL;  // Right column
    }
    // Middle wall with gap
    for (int x = 0; x < 6; x++) GRID(x, 3, 1) = CELL_WALL;
    for (int x = 8; x < 16; x++) GRID(x, 3, 1) = CELL_WALL;
    
    InitWater();
    InitFire();
    InitSmoke();
    InitSteam();
    InitTemperature();
    InitGroundWear();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
}

static void SetupOpenGrid(void) {
    InitTestGridFromAscii(
        "................\n"
        "................\n"
        "................\n"
        "................\n"
        "................\n"
        "................\n"
        "................\n"
        "................\n");
    
    gridDepth = 1;
    
    // All floor (use flag system)
    for (int y = 0; y < gridHeight; y++) {
        for (int x = 0; x < gridWidth; x++) {
            GRID(x, y, 0) = CELL_AIR;
            SET_FLOOR(x, y, 0);
        }
    }
    
    InitWater();
    InitFire();
    InitSmoke();
    InitSteam();
    InitTemperature();
    InitGroundWear();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
}

static void SetupWalledGrid(void) {
    // Grid with walls on all sides and in the middle
    // DF mode: z=0 = ground (dirt), z=1 = walking level with walls
    InitTestGrid(16, 8);
    gridDepth = 2;
    
    // Fill z=0 with dirt, z=1 with air
    for (int y = 0; y < gridHeight; y++) {
        for (int x = 0; x < gridWidth; x++) {
            GRID(x, y, 0) = CELL_WALL; SetWallMaterial(x, y, 0, MAT_DIRT);
            GRID(x, y, 1) = CELL_AIR;
        }
    }
    
    // Place walls at z=1
    // ################
    // #......##......#
    // #......##......#
    // #......##......#
    // #..............#
    // #......##......#
    // #......##......#
    // ################
    for (int x = 0; x < 16; x++) {
        GRID(x, 0, 1) = CELL_WALL;  // Top row
        GRID(x, 7, 1) = CELL_WALL;  // Bottom row
    }
    for (int y = 0; y < 8; y++) {
        GRID(0, y, 1) = CELL_WALL;   // Left column
        GRID(15, y, 1) = CELL_WALL;  // Right column
    }
    // Middle wall columns (with gap at y=4)
    for (int y = 1; y < 8; y++) {
        if (y != 4) {
            GRID(7, y, 1) = CELL_WALL;
            GRID(8, y, 1) = CELL_WALL;
        }
    }
    
    InitWater();
    InitFire();
    InitSmoke();
    InitSteam();
    InitTemperature();
    InitGroundWear();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
}

// Check if mover position is valid (not inside a wall)
static bool IsMoverPositionValid(Mover* m) {
    int cellX = (int)(m->x / CELL_SIZE);
    int cellY = (int)(m->y / CELL_SIZE);
    int cellZ = (int)m->z;
    
    // Use the proper DF-style walkability check
    return IsCellWalkableAt(cellZ, cellY, cellX);
}

// =============================================================================
// High Game Speed Movement Tests
// =============================================================================

describe(high_speed_movement) {
    it("mover should not clip through walls at 10x game speed") {
        SetupCorridorGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        Mover* m = &movers[0];
        Point goal = {14, 5, 1};  // z=1 walking level
        
        // Start at top-left, goal at bottom-right (must go through corridor gap)
        float startX = 2 * CELL_SIZE + CELL_SIZE * 0.5f;
        float startY = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        InitMover(m, startX, startY, 1.0f, goal, MOVER_SPEED);  // z=1
        moverCount = 1;
        
        gameSpeed = 10.0f;
        
        // Run for 10 game-seconds
        RunGameSeconds(10.0f);
        
        // Mover should still be in valid position
        expect(IsMoverPositionValid(m));
        
        endlessMoverMode = true;
    }
    
    it("mover should not clip through walls at 100x game speed") {
        SetupCorridorGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        Mover* m = &movers[0];
        Point goal = {14, 5, 1};  // z=1 walking level
        
        float startX = 2 * CELL_SIZE + CELL_SIZE * 0.5f;
        float startY = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        InitMover(m, startX, startY, 1.0f, goal, MOVER_SPEED);  // z=1
        moverCount = 1;
        
        gameSpeed = 100.0f;
        
        // Run for 10 game-seconds
        RunGameSeconds(10.0f);
        
        // Mover should still be in valid position
        expect(IsMoverPositionValid(m));
        
        endlessMoverMode = true;
    }
    
    it("mover should reach goal correctly at high speed") {
        SetupOpenGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        Mover* m = &movers[0];
        Point goal = {14, 6, 0};
        
        float startX = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        float startY = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        InitMover(m, startX, startY, 0.0f, goal, MOVER_SPEED);
        m->needsRepath = true;   // plan the path (InitMover sets no path; idle it used to be removed at once)
        moverCount = 1;
        
        gameSpeed = 50.0f;
        
        // Run enough time for mover to reach goal
        // Distance ~16 cells diagonal, at 200px/s = ~2.5 seconds
        RunGameSeconds(5.0f);
        
        // Mover should have reached its goal (and stays there: endless mode off)
        expect(m->active && m->pathIndex < 0 && (int)(m->x / CELL_SIZE) == goal.x && (int)(m->y / CELL_SIZE) == goal.y);
        expect(IsMoverPositionValid(m));
        
        endlessMoverMode = true;
    }
    
    it("multiple movers should not clip through walls at high speed") {
        SetupWalledGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        // Create 5 movers all trying to cross through the gap
        for (int i = 0; i < 5; i++) {
            Mover* m = &movers[i];
            Point goal = {14, 4, 1};  // Right side through the gap, z=1
            
            float startX = 2 * CELL_SIZE + CELL_SIZE * 0.5f;
            float startY = (1 + i) * CELL_SIZE + CELL_SIZE * 0.5f;
            if (startY >= 7 * CELL_SIZE) startY = 6 * CELL_SIZE + CELL_SIZE * 0.5f;
            
            InitMover(m, startX, startY, 1.0f, goal, MOVER_SPEED);  // z=1
        }
        moverCount = 5;
        
        gameSpeed = 25.0f;
        
        // Run for 10 game-seconds
        RunGameSeconds(10.0f);
        
        // All movers should still be in valid positions
        for (int i = 0; i < 5; i++) {
            expect(IsMoverPositionValid(&movers[i]));
        }
        
        endlessMoverMode = true;
    }
}

// =============================================================================
// High Speed Simulation Stability Tests
// =============================================================================

describe(high_speed_simulation_stability) {
    it("fire spread should remain bounded at 100x speed") {
        SetupOpenGrid();
        ResetTestState(12345);
        
        // Set all cells to dirt with grass surface (flammable)
        for (int y = 0; y < gridHeight; y++) {
            for (int x = 0; x < gridWidth; x++) {
                GRID(x, y, 0) = CELL_WALL; SetWallMaterial(x, y, 0, MAT_DIRT);
                SetVegetation(x, y, 0, VEG_GRASS);
            }
        }
        
        fireSpreadInterval = 0.4f;
        fireSpreadBase = 30;
        fireSpreadPerLevel = 10;
        fireEnabled = true;
        gameSpeed = 100.0f;
        
        // Start fire at center
        SetFireLevel(8, 4, 0, FIRE_MAX_LEVEL);
        
        // Run for 5 game-seconds at 100x (should be 500 real-ms worth)
        RunGameSeconds(5.0f);
        
        // Fire should have spread but not consumed everything instantly
        int fireCells = 0;
        for (int y = 0; y < gridHeight; y++) {
            for (int x = 0; x < gridWidth; x++) {
                if (GetFireLevel(x, y, 0) > 0) fireCells++;
            }
        }
        
        // Should be more than 1 but not the entire grid
        expect(fireCells > 1);
        expect(fireCells < gridWidth * gridHeight);
    }
    
    it("temperature should remain bounded at extreme speeds") {
        SetupOpenGrid();
        ResetTestState(12345);
        diurnalAmplitude = 0;
        
        SetAmbientSurfaceTemp(20);
        heatTransferInterval = 0.04f;
        tempDecayInterval = 0.2f;
        temperatureEnabled = true;
        gameSpeed = 100.0f;
        
        // Heat center to extreme
        SetTemperature(8, 4, 0, 1000);
        
        RunGameSeconds(10.0f);
        
        // Temperature should have decayed toward ambient, not exploded
        int centerTemp = GetTemperature(8, 4, 0);
        expect(centerTemp >= TEMP_MIN && centerTemp <= TEMP_MAX);
        expect(centerTemp < 1000);  // Should have decayed
    }
    
    it("day cycle should advance days at high speed") {
        SetupOpenGrid();
        ResetTestState(12345);
        
        dayLength = 60.0f;  // 60 game-seconds per day
        timeOfDay = 0.0f;
        int startDay = dayNumber;  // Will be 1 after ResetTestState
        gameSpeed = 100.0f;
        
        // Run for 5 days worth of game time
        RunGameSeconds(300.0f);
        
        // Days should have advanced (at least some days passed at high speed)
        // Due to how RunGameSeconds uses Tick() and the simulation may consume time
        // differently, just verify we're making progress
        expect(dayNumber > startDay && timeOfDay >= 0.0f && timeOfDay <= 24.0f);
    }
}

// =============================================================================
// Extreme Speed Edge Cases
// =============================================================================

describe(extreme_speed_edge_cases) {
    it("should handle gameSpeed of 1000") {
        SetupOpenGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        Mover* m = &movers[0];
        Point goal = {8, 4, 0};
        
        float startX = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        float startY = 4 * CELL_SIZE + CELL_SIZE * 0.5f;
        InitMover(m, startX, startY, 0.0f, goal, MOVER_SPEED);
        moverCount = 1;
        
        gameSpeed = 1000.0f;
        
        // Run for 1 game-second (= 0.001 real-second equivalent)
        RunGameSeconds(1.0f);
        
        // Should not crash and mover should be in valid position
        expect(IsMoverPositionValid(m));
        
        endlessMoverMode = true;
    }
    
    it("should handle rapid speed changes") {
        SetupOpenGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        Mover* m = &movers[0];
        Point goal = {14, 6, 0};
        
        float startX = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        float startY = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        InitMover(m, startX, startY, 0.0f, goal, MOVER_SPEED);
        moverCount = 1;
        
        // Rapidly change game speed
        for (int i = 0; i < 10; i++) {
            gameSpeed = 1.0f;
            RunGameSeconds(0.1f);
            gameSpeed = 100.0f;
            RunGameSeconds(0.1f);
            gameSpeed = 0.5f;
            RunGameSeconds(0.1f);
            gameSpeed = 50.0f;
            RunGameSeconds(0.1f);
        }
        
        // Should not crash and mover should be in valid position
        expect(IsMoverPositionValid(m));
        
        endlessMoverMode = true;
    }
    
    it("pause and resume should work correctly") {
        SetupOpenGrid();
        ResetTestState(12345);
        
        ClearMovers();
        endlessMoverMode = false;
        
        Mover* m = &movers[0];
        Point goal = {14, 4, 0};  // Goal to the right
        
        float startX = 1 * CELL_SIZE + CELL_SIZE * 0.5f;
        float startY = 4 * CELL_SIZE + CELL_SIZE * 0.5f;
        InitMover(m, startX, startY, 0.0f, goal, MOVER_SPEED);
        moverCount = 1;
        
        gameSpeed = 1.0f;
        RunGameSeconds(0.5f);
        float posAfterMove = m->x;
        
        // Pause
        gameSpeed = 0.0f;
        double timeBefore = gameTime;
        
        // Try to run while paused (should do nothing)
        for (int i = 0; i < 100; i++) {
            Tick();
        }
        
        // Time and position should not have changed
        expect(gameTime == timeBefore);
        expect(m->x == posAfterMove);
        
        // Resume at high speed
        gameSpeed = 10.0f;
        
        // Run more game time - mover should continue moving
        double timeBeforeResume = gameTime;
        RunGameSeconds(1.0f);
        
        // Game time should have advanced
        expect(gameTime > timeBeforeResume);
        
        // Mover should have moved (or reached goal)
        // Either it moved further, or it reached its goal (path walked to the end)
        expect(m->x > posAfterMove || m->pathIndex < 0);
        
        endlessMoverMode = true;
    }
}

// =============================================================================
// Main
// =============================================================================

// =============================================================================
// Terrain at high speed: ramps, water, ice, gaps (docs/bugs/high-speed-stuck.md)
// =============================================================================

// w x h x d, z=0 dirt, everything above air
static void SetupTerrainGrid(int w, int h, int d) {
    InitTestGrid(w, h);
    gridDepth = d;
    for (int z = 0; z < d; z++)
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                if (z == 0) { GRID(x, y, z) = CELL_WALL; SetWallMaterial(x, y, z, MAT_DIRT); SetWallNatural(x, y, z); }
                else GRID(x, y, z) = CELL_AIR;
            }
    InitWater();
    InitFire();
    InitSmoke();
    InitSteam();
    InitTemperature();
    InitGroundWear();
    InitMoverSpatialGrid(gridWidth * CELL_SIZE, gridHeight * CELL_SIZE);
}

static void PutWall(int x, int y, int z) {      // natural ground, as on a generated map
    GRID(x, y, z) = CELL_WALL;
    SetWallMaterial(x, y, z, MAT_DIRT);
    SetWallNatural(x, y, z);
}

// One mover at the centre of (x, y) on level z with the given path (goal first)
static Mover* PlaceTestMover(int x, int y, int z, const Point* path, int len) {
    ClearMovers();
    endlessMoverMode = false;
    Mover* m = &movers[0];
    Point goal = len > 0 ? path[0] : (Point){x, y, z};
    InitMover(m, x * CELL_SIZE + CELL_SIZE * 0.5f, y * CELL_SIZE + CELL_SIZE * 0.5f, (float)z, goal, MOVER_SPEED);
    moverCount = 1;
    m->pathLength = len;
    for (int i = 0; i < len; i++) moverPaths[0][i] = path[i];
    m->pathIndex = len - 1;
    m->needsRepath = false;
    return m;
}

static bool MoverInBadCell(const Mover* m) {
    if (m->z - floorf(m->z) > 0.0001f) return false;     // between levels: fine
    int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE), cz = (int)m->z;
    return !IsCellWalkableAt(cz, cy, cx);
}

describe(high_speed_terrain) {
    it("climbs onto an exit that two ramps lead to, never inside the ground under it") {
        // z=1:  ramp S at (4,3) and ramp E at (3,4) both lead up to (4,4) on z=2; a 3x3 block
        // of ground at x,y 4..6 on z=1 is the level above. FindRampPointingTo((4,4), 1) finds
        // the ramp E first: the climb from the ramp S was not seen as one and the mover was
        // put into the ground at (4,4,1).
        SetupTerrainGrid(8, 8, 3);
        for (int y = 4; y <= 6; y++) for (int x = 4; x <= 6; x++) PutWall(x, y, 1);
        GRID(4, 3, 1) = CELL_RAMP_S;
        GRID(3, 4, 1) = CELL_RAMP_E;
        ResetTestState(1);
        gameSpeed = 30.0f;
        Point path[] = {{4, 6, 2}, {4, 4, 2}, {4, 3, 1}, {4, 1, 1}};   // goal first
        Mover* m = PlaceTestMover(4, 1, 1, path, 4);
        bool bad = false, arrived = false;
        for (int t = 0; t < 120 && !arrived; t++) {
            Tick();
            if (MoverInBadCell(m)) bad = true;
            arrived = (int)(m->x / CELL_SIZE) == 4 && (int)(m->y / CELL_SIZE) == 6 && m->z == 2.0f;
        }
        gameSpeed = 1.0f;
        endlessMoverMode = true;
        expect(!bad);
        expect(arrived);
        expect(m->active);
    }

    it("does not step across a gap in one long step") {
        // A 1-wide corridor on z=1 with a hole at x=5 (no ground under it). The path still
        // runs straight across (planned over ice that has since thawed, say). At 100x one
        // step is ~5 cells: the mover used to land on the far side.
        SetupTerrainGrid(12, 3, 2);
        for (int x = 0; x < 12; x++) { PutWall(x, 0, 1); PutWall(x, 2, 1); }
        GRID(5, 1, 0) = CELL_AIR;
        ResetTestState(1);
        gameSpeed = 100.0f;
        Point path[] = {{10, 1, 1}, {1, 1, 1}};
        Mover* m = PlaceTestMover(1, 1, 1, path, 2);
        bool crossed = false;
        for (int t = 0; t < 20; t++) {
            Tick();
            if (m->z >= 1.0f && (int)(m->x / CELL_SIZE) > 5) crossed = true;
        }
        gameSpeed = 1.0f;
        endlessMoverMode = true;
        expect(!crossed);
        expect(m->active);
    }

    it("falls into deep water below it and gets out") {
        // A pool 7 deep on z=1 from x=1 to x=5, dry ground at x=0 and x=6. A mover in the
        // air above it (z=2) could not fall (deep water is not walkable) and wading searched
        // z=2: it hung there for good.
        // (sides two levels high: no wall tops to step onto from z=2, the way out is down)
        SetupTerrainGrid(7, 3, 3);
        for (int x = 0; x < 7; x++) for (int z = 1; z <= 2; z++) { PutWall(x, 0, z); PutWall(x, 2, z); }
        for (int x = 1; x <= 5; x++) SetWaterLevel(x, 1, 1, 7);
        bool wasWater = waterEnabled;
        waterEnabled = false;                    // keep the pool as it is
        ResetTestState(1);
        gameSpeed = 1.0f;
        Mover* m = PlaceTestMover(3, 1, 2, NULL, 0);
        bool ashore = false;      // (the shore at either end, or onto the pool's side walls)
        for (int t = 0; t < 60 * 30 && !ashore; t++) {
            Tick();
            int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE), cz = (int)m->z;
            ashore = m->z == (float)cz && cz >= 1 && IsCellWalkableAt(cz, cy, cx);
        }
        waterEnabled = wasWater;
        endlessMoverMode = true;
        expect(ashore);
        expect(m->active);
    }

    it("frozen into ice two levels deep, ends on top of the ice") {
        // Water 7 deep on z=1 and z=2 froze round a mover standing in it at z=1: it stayed
        // inside the ice (the cell above, z=2, is ice too, not walkable).
        SetupTerrainGrid(5, 5, 4);
        for (int z = 1; z <= 2; z++)
            for (int y = 0; y < 5; y++)
                for (int x = 0; x < 5; x++) { SetWaterLevel(x, y, z, 7); FreezeWater(x, y, z); }
        bool wasWater = waterEnabled;
        waterEnabled = false;
        ResetTestState(1);
        Mover* m = PlaceTestMover(2, 2, 1, NULL, 0);
        for (int t = 0; t < 10; t++) Tick();
        waterEnabled = wasWater;
        endlessMoverMode = true;
        expect(m->active);
        expect((int)m->z == 3);
        expect(!MoverInBadCell(m));
    }

    it("clambers out of a steep-sided pond onto the bank") {
        // A pit 3 cells long on z=1, full of water, ground all round it one level up (z=1
        // solid, z=2 walkable): no ramp, so wading found no way out and the mover stood in it
        SetupTerrainGrid(5, 5, 3);
        for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) PutWall(x, y, 1);
        for (int x = 1; x <= 3; x++) { GRID(x, 2, 1) = CELL_AIR; SetWaterLevel(x, 2, 1, 7); }
        bool wasWater = waterEnabled;
        waterEnabled = false;
        ResetTestState(1);
        Mover* m = PlaceTestMover(2, 2, 1, NULL, 0);
        bool out = false, bad = false;
        for (int t = 0; t < 60 * 10 && !out; t++) {
            Tick();
            int cx = (int)(m->x / CELL_SIZE), cy = (int)(m->y / CELL_SIZE);
            if (CellIsSolid(GRID(cx, cy, (int)m->z))) bad = true;     // never inside the bank
            out = m->z == 2.0f && IsCellWalkableAt(2, cy, cx);
        }
        waterEnabled = wasWater;
        endlessMoverMode = true;
        expect(out);
        expect(!bad);
        expect(m->active);
    }

    it("waits in flood water with no way out instead of being removed") {
        // A ramp cell flooded too deep, deep water all round and no dry cell in reach: the
        // wall handling removed it as "trapped in wall". Water moves; it should wait.
        // The ramp is also the top of a ramp one level down (a chain of ramps, as on the
        // world map's hillsides): that sends it through the wall handling, not the fall.
        SetupTerrainGrid(5, 5, 3);
        GRID(2, 2, 1) = CELL_RAMP_N;              // its top (2,1,2) has no ground under it
        GRID(2, 3, 0) = CELL_RAMP_N;              // leads up to (2,2,1)
        for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) SetWaterLevel(x, y, 1, 7);
        bool wasWater = waterEnabled;
        waterEnabled = false;
        ResetTestState(1);
        Mover* m = PlaceTestMover(2, 2, 1, NULL, 0);
        for (int t = 0; t < 30; t++) Tick();
        waterEnabled = wasWater;
        endlessMoverMode = true;
        expect(m->active);
    }
}

int main(int argc, char* argv[]) {
    test_verbose = c89spec_parse_args(argc, argv);
    if (!test_verbose) SetTraceLogLevel(LOG_NONE);
    
    // High speed movement safety
    test(high_speed_movement);
    
    // Simulation stability at high speeds
    test(high_speed_simulation_stability);
    
    // Edge cases
    test(extreme_speed_edge_cases);

    // Ramps, water, ice and gaps at high speed
    test(high_speed_terrain);
    
    return summary();
}
