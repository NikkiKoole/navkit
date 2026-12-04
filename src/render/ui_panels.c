// render/ui_panels.c - UI panel drawing functions
#include "../game_state.h"
#include "play_hud.h"
#include "../ui/commands.h"   // command buttons run the command table (src/ui/commands.c)
#include "../world/cell_defs.h"
#include "../world/material.h"
#include "../world/biome.h"
#include "../simulation/trees.h"
#include "../simulation/groundwear.h"
#include "../simulation/lighting.h"
#include "../simulation/weather.h"
#include "../simulation/water.h"
#include "../simulation/fire.h"
#include "../simulation/smoke.h"
#include "../simulation/steam.h"
#include "../simulation/temperature.h"
#include "../simulation/balance.h"
#include "../simulation/floordirt.h"
#include "../core/sim_manager.h"
#include "../core/input_mode.h"
#include "../world/designations.h"
#include "../ui/cutscene.h"
#include "../core/scenarios.h"
#include "../core/games.h"
#include "../core/settings.h"
#include <time.h>

// Forward declarations
void DrawTimeOfDayWidget(float x, float y);
void DrawUI(void);
void DrawProfilerPanel(float rightEdge, float y);

// ============================================================================
// TIME OF DAY WIDGET
// ============================================================================

// Get sky color based on time of day (0-24 hours)
Color GetSkyColorForTime(float hour) {
    // Time periods and their colors:
    // 0-4:   Night (dark blue)
    // 4-6:   Dawn (orange/pink gradient)
    // 6-8:   Morning (light blue warming up)
    // 8-12:  Late morning (bright sky blue)
    // 12-16: Afternoon (bright sky, slightly warmer)
    // 16-18: Golden hour (warm golden)
    // 18-20: Dusk (orange/red/purple)
    // 20-24: Night (dark blue)

    // Define key colors at specific hours
    typedef struct { float hour; Color color; } TimeColor;
    TimeColor keyframes[] = {
        { 0.0f,  (Color){ 15,  25,  50, 255} },  // Midnight - deep night blue
        { 4.0f,  (Color){ 25,  35,  65, 255} },  // Late night - slightly lighter
        { 5.0f,  (Color){ 70,  50,  80, 255} },  // Pre-dawn - purple hint
        { 6.0f,  (Color){180, 100,  80, 255} },  // Dawn - orange/pink
        { 7.0f,  (Color){220, 190, 160, 255} },  // Early morning - warm
        { 8.0f,  (Color){210, 220, 240, 255} },  // Morning - hint of blue
        { 9.0f,  (Color){245, 245, 240, 255} },  // Late morning - near white
        {12.0f,  (Color){255, 255, 250, 255} },  // Noon - neutral white
        {16.0f,  (Color){250, 245, 235, 255} },  // Afternoon - barely warm
        {17.0f,  (Color){220, 190, 150, 255} },  // Golden hour start
        {18.0f,  (Color){230, 140,  80, 255} },  // Golden hour - orange
        {19.0f,  (Color){180,  80,  70, 255} },  // Sunset - red/orange
        {20.0f,  (Color){ 80,  50,  90, 255} },  // Dusk - purple
        {21.0f,  (Color){ 35,  40,  70, 255} },  // Early night
        {24.0f,  (Color){ 15,  25,  50, 255} },  // Midnight again
    };
    int numKeyframes = sizeof(keyframes) / sizeof(keyframes[0]);

    // Find the two keyframes to interpolate between
    int i;
    for (i = 0; i < numKeyframes - 1; i++) {
        if (hour < keyframes[i + 1].hour) break;
    }

    // Interpolate
    float t = (hour - keyframes[i].hour) / (keyframes[i + 1].hour - keyframes[i].hour);
    Color c1 = keyframes[i].color;
    Color c2 = keyframes[i + 1].color;

    return (Color){
        (unsigned char)(c1.r + t * (c2.r - c1.r)),
        (unsigned char)(c1.g + t * (c2.g - c1.g)),
        (unsigned char)(c1.b + t * (c2.b - c1.b)),
        255
    };
}

// Draw the time-of-day widget at the specified position
void DrawTimeOfDayWidget(float x, float y) {
    // Widget dimensions - fixed size to prevent resizing
    int paddingY = 4;
    int fontSize = 16;
    int boxWidth = 140;

    // Get current time info
    int hours = (int)timeOfDay;
    int minutes = (int)((timeOfDay - hours) * 60);

    // Line 1: Season + Day, Line 2: Time + Weather, Line 3: Temp + Wind
    char line1[32];
    char line2[32];
    char line3[32];
    snprintf(line1, sizeof(line1), "%s Day %d", GetSeasonName(GetCurrentSeason()), dayNumber);
    snprintf(line2, sizeof(line2), "%02d:%02d %s", hours, minutes, GetWeatherName(weatherState.current));

    // Wind direction arrow from vector
    int temp = GetSeasonalSurfaceTemp();
    float ws = weatherState.windStrength;
    const char* windArrow = "";
    if (ws > 0.1f) {
        float wx = weatherState.windDirX;
        float wy = weatherState.windDirY;
        float angle = atan2f(wy, wx);  // radians
        // 8 compass directions
        if      (angle < -2.75f || angle > 2.75f)  windArrow = "W";
        else if (angle < -1.96f) windArrow = "NW";
        else if (angle < -1.18f) windArrow = "N";
        else if (angle < -0.39f) windArrow = "NE";
        else if (angle <  0.39f) windArrow = "E";
        else if (angle <  1.18f) windArrow = "SE";
        else if (angle <  1.96f) windArrow = "S";
        else                     windArrow = "SW";
    }
    if (ws > 0.1f) {
        snprintf(line3, sizeof(line3), "%dC  %s %.0f", temp, windArrow, ws);
    } else {
        snprintf(line3, sizeof(line3), "%dC  Calm", temp);
    }

    int line1Width = MeasureTextUI(line1, fontSize);
    int line2Width = MeasureTextUI(line2, fontSize);
    int line3Width = MeasureTextUI(line3, fontSize);
    int lineSpacing = 2;
    int boxHeight = fontSize * 3 + lineSpacing * 2 + paddingY * 2;

    // Widen box if needed
    int maxTextWidth = line1Width;
    if (line2Width > maxTextWidth) maxTextWidth = line2Width;
    if (line3Width > maxTextWidth) maxTextWidth = line3Width;
    if (maxTextWidth + 16 > boxWidth) boxWidth = maxTextWidth + 16;

    // Draw sky-colored background rectangle (white when force daylight is on)
    Color skyColor = forceDaylight ? WHITE : GetSkyColorForTime(timeOfDay);
    DrawRectangle((int)x, (int)y, boxWidth, boxHeight, skyColor);
    Color borderColor = forceDaylight ? (Color){255, 220, 50, 255} : (Color){100, 100, 100, 255};
    DrawRectangleLines((int)x, (int)y, boxWidth, boxHeight, borderColor);

    // Draw line 1 (season + day) centered
    int text1X = (int)x + (boxWidth - line1Width) / 2;
    int text1Y = (int)y + paddingY;
    DrawTextShadow(line1, text1X, text1Y, fontSize, WHITE);

    // Draw line 2 (time + weather) centered
    int text2X = (int)x + (boxWidth - line2Width) / 2;
    int text2Y = text1Y + fontSize + lineSpacing;
    DrawTextShadow(line2, text2X, text2Y, fontSize, (Color){200, 200, 220, 255});

    // Draw line 3 (temp + wind) centered
    int text3X = (int)x + (boxWidth - line3Width) / 2;
    int text3Y = text2Y + fontSize + lineSpacing;
    DrawTextShadow(line3, text3X, text3Y, fontSize, (Color){180, 200, 180, 255});

    // Click to toggle force daylight
    Vector2 mouse = GetMousePosition();
    Rectangle bounds = {x, y, (float)boxWidth, (float)boxHeight};
    if (CheckCollisionPointRec(mouse, bounds)) {
        ui_set_hovered();
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            forceDaylight = !forceDaylight;
        }
    }
}

// Forward declarations for demo functions
void SpawnAgents(int count);
void RepathAgents(void);
void AddMoversDemo(int count);
void SpawnMoversDemo(int count);
void SpawnStockpileWithFilters(bool allowRed, bool allowGreen, bool allowBlue);


// Minimal player HUD — speed controls, new game; tools + roster in the tab bar (play_hud.c)
static void DrawPlayerHUD(void) {
    ui_begin_frame();

    // Speed controls top-left, below FPS
    float y = 30;
    float bx = 10;
    bx += CommandButtonInline(bx, y, paused ? ">>" : "||", "speed toggle") + 4;
    bx += CommandButtonInline(bx, y, "1x", "speed 1") + 4;
    bx += CommandButtonInline(bx, y, "2x", "speed 2") + 4;
    bx += CommandButtonInline(bx, y, "3x", "speed 3") + 4;
    bx += CommandButtonInline(bx, y, "5x", "speed 5") + 4;
    CommandButtonInline(bx, y, "10x", "speed 10");
    y += 22;

    // The bottom bar: tools and the roster (src/render/play_hud.c)
    DrawPlayHudTabs();
    DrawTownOverview();   // town games: the town in one line, top centre
    y += 4;

    // New game: one button per game (src/core/games.c)
    for (int gi = 0; gi < GameCount(); gi++) {
        const GameDef* g = GameAt(gi);
        Rectangle r = {10, y, (float)MeasureTextUI(TextFormat("[%s]", g->label), UI_FONT_MEDIUM) + 10, (float)(UI_FONT_MEDIUM + 2)};
        if (CheckCollisionPointRec(GetMousePosition(), r)) ui_set_tooltip(g->description);
        CommandButton(10, y, g->label, TextFormat("game %s", g->name));
        y += 22;
    }

    // Game Over overlay
    if (gameOverTriggered && !IsCutsceneActive()) {
        int screenW = GetScreenWidth();
        int screenH = GetScreenHeight();
        DrawRectangle(0, 0, screenW, screenH, (Color){0, 0, 0, 120});
        Font font = (g_cutscene_font && g_cutscene_font->texture.id > 0)
            ? *g_cutscene_font : GetFontDefault();
        const char* text = "GAME OVER";
        float fontSize = 60.0f;
        float spacing = 3.0f;
        Vector2 textSize = MeasureTextEx(font, text, fontSize, spacing);
        Vector2 textPos = { (screenW - textSize.x) / 2, screenH / 3.0f };
        DrawTextEx(font, text, textPos, fontSize, spacing, (Color){160, 82, 45, 255});
        // Survival time score
        int gameDays = (int)(survivalDuration / dayLength);
        int gameHours = (int)(fmod(survivalDuration, dayLength) / dayLength * 24.0);
        char scoreText[64];
        if (gameDays > 0) {
            snprintf(scoreText, sizeof(scoreText), "You survived %d day%s, %d hour%s",
                     gameDays, gameDays == 1 ? "" : "s", gameHours, gameHours == 1 ? "" : "s");
        } else {
            snprintf(scoreText, sizeof(scoreText), "You survived %d hour%s", gameHours, gameHours == 1 ? "" : "s");
        }
        float scoreSize = 28.0f;
        Vector2 scoreMeasure = MeasureTextEx(font, scoreText, scoreSize, 2.0f);
        Vector2 scorePos = { (screenW - scoreMeasure.x) / 2, screenH / 3.0f + 70 };
        DrawTextEx(font, scoreText, scorePos, scoreSize, 2.0f, (Color){242, 229, 215, 255});

        const char* hint = "Press Survival to try again";
        float hintSize = 20.0f;
        Vector2 hintMeasure = MeasureTextEx(font, hint, hintSize, 2.0f);
        Vector2 hintPos = { (screenW - hintMeasure.x) / 2, screenH / 3.0f + 110 };
        DrawTextEx(font, hint, hintPos, hintSize, 2.0f, (Color){150, 150, 150, 255});
    }

    DrawTextShadow("TAB: dev UI", 10, (int)y, 12, (Color){100, 100, 100, 255});
}

// The soil tools' pile radius, drawn in the bottom bar's hints row (play_hud.c)
void DrawSoilPileRadius(float x, float y) {
    DraggableFloatT(x, y, "Pile Radius", &soilPileRadius, 0.5f, 1.0f, 10.0f,
        "Shift+draw: How far soil spreads when piling (1-10)");
}

void DrawUI(void) {
    DockBeginFrame();   // the docked panels (src/ui/dock.h) ask for their room again
    if (!devUI) {
        DrawPlayerHUD();
        return;
    }
    // The dev UI: the same tool column (with the dev groups), FPS and the profiler (main.c).
    // Settings, commands, scenarios and games are in the find palette (/); the old sidebar
    // tree is gone (2026-12-04).
    ui_begin_frame();
    DrawPlayHudTabs();
}

#if PROFILER_ENABLED
void DrawProfilerPanel(float rightEdge, float y) {
    float panelW = 220;
    float x = rightEdge - panelW;
    Vector2 mouse = GetMousePosition();

    // Block click-through for entire panel area
    float panelH = sectionProfiler ? (300 + (sectionCounters ? profilerCounterCount * 16 + 24 : 24)) : 20;
    if (mouse.x >= x && mouse.x < rightEdge && mouse.y >= y && mouse.y < y + panelH) {
        ui_set_hovered();
    }

    // Draw right-aligned header
    const char* headerText = sectionProfiler ? "[-] Profiler" : "[+] Profiler";
    int headerWidth = MeasureText(headerText, 14);
    float headerX = rightEdge - headerWidth;
    bool hovered = mouse.x >= headerX && mouse.x < headerX + headerWidth + 10 &&
                   mouse.y >= y && mouse.y < y + 18;

    DrawTextShadow(headerText, (int)headerX, (int)y, 14, hovered ? YELLOW : GRAY);

    if (hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        sectionProfiler = !sectionProfiler;
    }

    if (sectionProfiler) {
        y += 18;

        // Counters section
        if (profilerCounterCount > 0) {
            const char* ctrHeader = sectionCounters ? "[-] Counters" : "[+] Counters";
            int ctrHeaderWidth = MeasureText(ctrHeader, 14);
            float ctrHeaderX = rightEdge - ctrHeaderWidth;
            bool ctrHovered = mouse.x >= ctrHeaderX && mouse.x < ctrHeaderX + ctrHeaderWidth + 10 &&
                              mouse.y >= y && mouse.y < y + 18;
            DrawTextShadow(ctrHeader, (int)ctrHeaderX, (int)y, 14, ctrHovered ? YELLOW : GRAY);
            if (ctrHovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                sectionCounters = !sectionCounters;
            }
            y += 18;

            if (sectionCounters) {
                float nameW = 120;
                float valueW = 60;
                float sparkW = 60;
                float sparkH = 12;

                for (int i = 0; i < profilerCounterCount; i++) {
                    ProfileCounter* c = &profilerCounters[i];

                    // Name (left-aligned)
                    DrawTextShadow(c->name, (int)x, (int)y, 12, LIGHTGRAY);

                    // Last value (right-aligned)
                    const char* valStr = TextFormat("%llu", (unsigned long long)ProfileCountGetLast(i));
                    int valW = MeasureText(valStr, 12);
                    DrawTextShadow(valStr, (int)(x + nameW + valueW - valW), (int)y, 12, WHITE);

                    // Mini sparkline
                    float sparkX = x + nameW + valueW + 4;
                    float sparkY = y;

                    // Find local max for scaling
                    uint64_t localMax = 1;
                    for (int f = 0; f < c->historyCount; f++) {
                        if (c->countHistory[f] > localMax) localMax = c->countHistory[f];
                    }

                    // Draw sparkline bars
                    float barW = sparkW / (float)PROFILER_HISTORY_FRAMES;
                    if (barW < 1.0f) barW = 1.0f;

                    for (int f = 0; f < c->historyCount && f < PROFILER_HISTORY_FRAMES; f++) {
                        int idx = (c->historyIndex + f) % PROFILER_HISTORY_FRAMES;
                        float val = (float)c->countHistory[idx] / (float)localMax;
                        float barH = val * sparkH;
                        if (barH < 1.0f && c->countHistory[idx] > 0) barH = 1.0f;

                        float bx = sparkX + f * (sparkW / PROFILER_HISTORY_FRAMES);
                        DrawRectangle((int)bx, (int)(sparkY + sparkH - barH), (int)barW, (int)barH, SKYBLUE);
                    }

                    y += 16;
                }
            }
        }

        // Memory section
        const char* memHeader = sectionMemory ? "[-] Memory" : "[+] Memory";
        int memHeaderWidth = MeasureText(memHeader, 14);
        float memHeaderX = rightEdge - memHeaderWidth;
        bool memHovered = mouse.x >= memHeaderX && mouse.x < memHeaderX + memHeaderWidth + 10 &&
                          mouse.y >= y && mouse.y < y + 18;
        DrawTextShadow(memHeader, (int)memHeaderX, (int)y, 14, memHovered ? YELLOW : GRAY);
        if (memHovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            sectionMemory = !sectionMemory;
        }
        y += 18;

        if (sectionMemory) {
            // Calculate sizes of major static arrays
            // Grid & terrain
            size_t gridSize = sizeof(*grid) * gridLayerCells;
            size_t designationsSize = sizeof(Designation) * gridLayerCells;
            size_t waterSize = sizeof(WaterCell) * gridLayerCells;
            size_t fireSize = sizeof(FireCell) * gridLayerCells;
            size_t smokeSize = sizeof(SmokeCell) * gridLayerCells;
            size_t steamSize = sizeof(SteamCell) * gridLayerCells;
            size_t temperatureSize = sizeof(TempCell) * gridLayerCells;
            size_t cellFlagsSize = sizeof(uint8_t) * gridLayerCells;
            size_t groundWearSize = sizeof(*wearGrid) * gridLayerCells;

            // Pathfinding (NavWorld is heap-allocated, sized to the current map)
            size_t navWorldSize = NavMemoryUsage(NavGame());
            size_t pathSize = sizeof(Point) * MAX_PATH;  // Global debug path buffer

            // Entities: fixed arrays sized for the most there can be (MAX_*), but the OS only
            // gives memory to the pages that get written, so count the slots in use (up to the
            // high-water mark); the capacity is shown behind it
            size_t moverPathRow = sizeof(Point) * MAX_MOVER_PATH;   // one mover's path: 12 KB
            size_t moversSize = sizeof(Mover) * moverCount;
            size_t moverPathsSize = moverPathRow * moverCount;
            size_t moverRenderSize = sizeof(MoverRenderData) * moverCount;
            size_t itemsSize = sizeof(Item) * itemHighWaterMark;
            size_t jobsSize = sizeof(Job) * jobHighWaterMark;
            size_t stockpilesSize = sizeof(Stockpile) * stockpileHighWater;   // headers, plus each one's cells:
            for (int i = 0; i < stockpileHighWater; i++)
                if (stockpiles[i].active) stockpilesSize += (size_t)(stockpiles[i].width * stockpiles[i].height) *
                    (4 * sizeof(int) + sizeof(ItemType) + sizeof(uint8_t) + 2 * sizeof(bool));
            size_t blueprintsSize = sizeof(Blueprint) * blueprintCount;
            size_t gatherZonesSize = sizeof(GatherZone) * gatherZoneCount;
            size_t workshopsSize = sizeof(Workshop) * workshopCount;
            size_t entitiesCapacity = (sizeof(Mover) + moverPathRow + sizeof(MoverRenderData)) * MAX_MOVERS +
                sizeof(Item) * MAX_ITEMS + sizeof(Job) * MAX_JOBS + sizeof(Stockpile) * MAX_STOCKPILES +
                sizeof(Blueprint) * MAX_BLUEPRINTS + sizeof(GatherZone) * MAX_GATHER_ZONES + sizeof(Workshop) * MAX_WORKSHOPS;

            // Spatial grids (heap allocated)
            size_t moverSpatialGrid = (moverGrid.cellCount + 1) * sizeof(int) * 2 + MAX_MOVERS * sizeof(int);
            size_t itemSpatialGrid = (itemGrid.cellCount + 1) * sizeof(int) * 2 + MAX_ITEMS * sizeof(int);

            size_t totalGrid = gridSize + designationsSize + waterSize + fireSize + smokeSize + steamSize + temperatureSize + cellFlagsSize + groundWearSize;
            size_t totalPathfinding = navWorldSize + pathSize;
            size_t totalEntities = moversSize + moverPathsSize + moverRenderSize + itemsSize + jobsSize + stockpilesSize + blueprintsSize + gatherZonesSize + workshopsSize;
            size_t totalSpatial = moverSpatialGrid + itemSpatialGrid;
            size_t total = totalGrid + totalPathfinding + totalEntities + totalSpatial;

            // Helper macro for subsection headers
            #define MEM_SUBSECTION(label, sizeVar, boolVar) do { \
                const char* hdr = boolVar ? TextFormat("[-] %s (%.1f MB)", label, (sizeVar) / (1024.0f * 1024.0f)) \
                                          : TextFormat("[+] %s (%.1f MB)", label, (sizeVar) / (1024.0f * 1024.0f)); \
                int hdrW = MeasureText(hdr, 14); \
                float hdrX = rightEdge - hdrW; \
                bool hovered = mouse.x >= hdrX && mouse.x < hdrX + hdrW + 10 && mouse.y >= y && mouse.y < y + 16; \
                DrawTextShadow(hdr, (int)hdrX, (int)y, 14, hovered ? YELLOW : GRAY); \
                if (hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) boolVar = !boolVar; \
                y += 16; \
            } while(0)

            // Grid Data subsection
            MEM_SUBSECTION("Grid", totalGrid, sectionMemGrid);
            if (sectionMemGrid) {
                DrawTextShadow(TextFormat("  Cells:        %5.1f MB", gridSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Designations: %5.1f MB", designationsSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Water:        %5.1f MB", waterSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Fire:         %5.1f MB", fireSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Smoke:        %5.1f MB", smokeSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Steam:        %5.1f MB", steamSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Temperature:  %5.1f MB", temperatureSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  CellFlags:    %5.1f MB", cellFlagsSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  GroundWear:   %5.1f MB", groundWearSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
            }

            // Pathfinding subsection
            MEM_SUBSECTION("Pathfinding", totalPathfinding, sectionMemPath);
            if (sectionMemPath) {
                DrawTextShadow(TextFormat("  NavWorld:     %5.1f MB", navWorldSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Path:         %5.1f MB", pathSize / (1024.0f * 1024.0f)), x, y, 14, WHITE); y += 16;
            }

            // Entities subsection
            MEM_SUBSECTION("Entities", totalEntities, sectionMemEntities);
            if (sectionMemEntities) {
                DrawTextShadow(TextFormat("  (in use; room for all: %.0f MB)", entitiesCapacity / (1024.0f * 1024.0f)), x, y, 14, GRAY); y += 16;
                DrawTextShadow(TextFormat("  Movers:       %5.1f KB", moversSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  MoverPaths:   %5.1f KB", moverPathsSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  MoverRender:  %5.1f KB", moverRenderSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Items:        %5.1f KB", itemsSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Jobs:         %5.1f KB", jobsSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Workshops:    %5.1f KB", workshopsSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Stockpiles:   %5.1f KB", stockpilesSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  Blueprints:   %5.1f KB", blueprintsSize / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  GatherZones:  %5.1f KB", gatherZonesSize / 1024.0f), x, y, 14, WHITE); y += 16;
            }

            // Spatial subsection
            MEM_SUBSECTION("Spatial", totalSpatial, sectionMemSpatial);
            if (sectionMemSpatial) {
                DrawTextShadow(TextFormat("  MoverGrid:    %5.1f KB", moverSpatialGrid / 1024.0f), x, y, 14, WHITE); y += 16;
                DrawTextShadow(TextFormat("  ItemGrid:     %5.1f KB", itemSpatialGrid / 1024.0f), x, y, 14, WHITE); y += 16;
            }

            #undef MEM_SUBSECTION

            DrawTextShadow(TextFormat("TOTAL:          %5.1f MB", total / (1024.0f * 1024.0f)), x, y, 14, PINK); y += 20;
        }

        // Build hierarchical render order (parents before children, children grouped under parent)
        int renderOrder[PROFILER_MAX_SECTIONS];
        int renderCount = 0;

        // Add section and all its descendants recursively (depth-first)
        for (int i = 0; i < profilerSectionCount; i++) {
            if (profilerSections[i].parent == -1) {
                // Use a stack to avoid actual recursion
                int stack[PROFILER_MAX_SECTIONS];
                int stackSize = 1;
                stack[0] = i;

                while (stackSize > 0) {
                    int current = stack[--stackSize];
                    renderOrder[renderCount++] = current;

                    // Push children in reverse order so they come out in forward order
                    for (int j = profilerSectionCount - 1; j >= 0; j--) {
                        if (profilerSections[j].parent == current) {
                            stack[stackSize++] = j;
                        }
                    }
                }
            }
        }

        // Find max value for scaling bars
        float maxMs = 1.0f;  // Minimum scale of 1ms
        for (int i = 0; i < profilerSectionCount; i++) {
            float last = (float)ProfileGetLast(i);
            if (last > maxMs) maxMs = last;
        }

        // Bar graph settings
        int barMaxWidth = 100;
        int labelWidth = 110;
        int indentPerLevel = 12;

        // Colors for each section (shared with line graph)
        Color sectionColors[] = {GREEN, YELLOW, ORANGE, SKYBLUE, PINK, PURPLE, RED, LIME};
        int numColors = sizeof(sectionColors) / sizeof(sectionColors[0]);

        // Check for hover on section labels
        int labelHoveredSection = -1;
        int labelStartY = y;  // Remember starting Y for label hover detection

        int visibleRow = 0;
        for (int r = 0; r < renderCount; r++) {
            int i = renderOrder[r];
            ProfileSection* s = &profilerSections[i];

            // Skip hidden sections (collapsed ancestors)
            if (ProfileIsHidden(i)) continue;

            float last = (float)ProfileGetLast(i);
            float avg = (float)ProfileGetAvg(i);
            Color sectionColor = sectionColors[i % numColors];
            int indent = s->depth * indentPerLevel;
            bool hasChildren = ProfileHasChildren(i);

            // Check if mouse is hovering this label row
            int rowY = labelStartY + visibleRow * 18;
            bool hoveringLabel = (mouse.x >= x && mouse.x < x + labelWidth &&
                                  mouse.y >= rowY && mouse.y < rowY + 18);
            if (hoveringLabel) {
                labelHoveredSection = i;
                // Block click-through when hovering collapsible items
                if (hasChildren) {
                    ui_set_hovered();
                    // Click to toggle collapse
                    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                        s->collapsed = !s->collapsed;
                    }
                }
            }

            // Draw collapse indicator for sections with children
            if (hasChildren) {
                const char* arrow = s->collapsed ? "+" : "-";
                Color arrowColor = s->collapsed ? YELLOW : GRAY;
                DrawTextShadow(arrow, x + indent, y, 14, arrowColor);
            }

            // Draw color indicator square (indented based on depth, dimmed if collapsed)
            Color squareColor = sectionColor;
            if (s->collapsed) squareColor = (Color){sectionColor.r/2, sectionColor.g/2, sectionColor.b/2, 255};
            DrawRectangle(x + indent + (hasChildren ? 10 : 0), y + 3, 10, 10, squareColor);

            // Draw label (highlight if hovered, indented based on depth, show ... if collapsed)
            Color labelColor = hoveringLabel ? sectionColor : (s->collapsed ? GRAY : WHITE);
            const char* displayName = s->collapsed ? TextFormat("%s ...", s->name) : s->name;
            DrawTextShadow(displayName, x + 14 + indent + (hasChildren ? 10 : 0), y, 14, labelColor);

            // Draw bar background
            int barX = x + labelWidth;
            DrawRectangle(barX, y + 2, barMaxWidth, 12, (Color){40, 40, 40, 255});

            // Draw bar (colored by intensity)
            int barWidth = (int)(last / maxMs * barMaxWidth);
            if (barWidth < 1 && last > 0) barWidth = 1;

            // Color: green for low, yellow for medium, red for high (relative to max)
            float ratio = last / maxMs;
            Color barColor;
            if (ratio < 0.3f) {
                barColor = GREEN;
            } else if (ratio < 0.6f) {
                barColor = YELLOW;
            } else {
                barColor = (Color){255, 100, 100, 255};  // Light red
            }
            DrawRectangle(barX, y + 2, barWidth, 12, barColor);

            // Draw avg marker line
            int avgX = barX + (int)(avg / maxMs * barMaxWidth);
            DrawLine(avgX, y + 1, avgX, y + 14, WHITE);

            // Draw value
            DrawTextShadow(TextFormat("%.2f", last), barX + barMaxWidth + 5, y, 14, WHITE);

            y += 18;
            visibleRow++;
        }

        // Line graph showing history
        y += 10;
        int graphW = labelWidth + barMaxWidth;  // Match width of bars above
        int graphX = x + labelWidth + barMaxWidth - graphW;  // Right-align with bars
        int graphY = y;
        int graphH = 60;

        // Find max across all history for scaling
        float graphMax = 1.0f;
        for (int i = 0; i < profilerSectionCount; i++) {
            ProfileSection* s = &profilerSections[i];
            for (int f = 0; f < s->historyCount; f++) {
                if (s->history[f] > graphMax) graphMax = (float)s->history[f];
            }
        }

        // Draw background
        DrawRectangle(graphX, graphY, graphW, graphH, (Color){30, 30, 30, 255});
        DrawRectangleLines(graphX, graphY, graphW, graphH, GRAY);

        // Draw horizontal guide lines
        for (int i = 1; i < 4; i++) {
            int lineY = graphY + (graphH * i / 4);
            DrawLine(graphX, lineY, graphX + graphW, lineY, (Color){50, 50, 50, 255});
        }

        // Check if mouse is in graph area
        bool mouseInGraph = (mouse.x >= graphX && mouse.x < graphX + graphW &&
                             mouse.y >= graphY && mouse.y < graphY + graphH);

        // Find which section is closest to mouse (if hovering on graph)
        // Or use labelHoveredSection if hovering on a label
        int hoveredSection = labelHoveredSection;
        float hoveredValue = 0;
        if (mouseInGraph && labelHoveredSection < 0) {
            // Figure out which frame the mouse is over
            int mouseFrame = (int)((mouse.x - graphX) * PROFILER_HISTORY_FRAMES / graphW);
            if (mouseFrame < 0) mouseFrame = 0;
            if (mouseFrame >= PROFILER_HISTORY_FRAMES) mouseFrame = PROFILER_HISTORY_FRAMES - 1;

            float minDist = 999999.0f;
            for (int i = 0; i < profilerSectionCount; i++) {
                ProfileSection* s = &profilerSections[i];
                if (s->historyCount <= mouseFrame) continue;

                int idx = (s->historyIndex + mouseFrame) % PROFILER_HISTORY_FRAMES;
                float val = (float)s->history[idx];
                int valY = graphY + graphH - (int)(val / graphMax * graphH);
                float dist = fabsf(mouse.y - valY);

                if (dist < minDist && dist < 15) {  // Within 15 pixels
                    minDist = dist;
                    hoveredSection = i;
                    hoveredValue = val;
                }
            }
        }

        // Draw lines for each section
        for (int i = 0; i < profilerSectionCount; i++) {
            ProfileSection* s = &profilerSections[i];
            if (s->historyCount < 2) continue;

            Color col = sectionColors[i % numColors];

            // Dim non-hovered sections when hovering
            if (hoveredSection >= 0 && hoveredSection != i) {
                col.a = 60;
            }

            for (int f = 0; f < s->historyCount - 1; f++) {
                // Read from oldest to newest
                int idx0 = (s->historyIndex + f) % PROFILER_HISTORY_FRAMES;
                int idx1 = (s->historyIndex + f + 1) % PROFILER_HISTORY_FRAMES;

                float v0 = (float)s->history[idx0];
                float v1 = (float)s->history[idx1];

                int x0 = graphX + (f * graphW / PROFILER_HISTORY_FRAMES);
                int x1 = graphX + ((f + 1) * graphW / PROFILER_HISTORY_FRAMES);
                int y0 = graphY + graphH - (int)(v0 / graphMax * graphH);
                int y1 = graphY + graphH - (int)(v1 / graphMax * graphH);

                DrawLine(x0, y0, x1, y1, col);
            }
        }

        // Draw tooltip for hovered section (only when hovering graph, not label)
        if (hoveredSection >= 0 && labelHoveredSection < 0) {
            ProfileSection* s = &profilerSections[hoveredSection];
            const char* tooltip = TextFormat("%s: %.2fms", s->name, hoveredValue);
            int tooltipW = MeasureText(tooltip, 14) + 10;
            int tooltipX = (int)mouse.x + 10;
            int tooltipY = (int)mouse.y - 20;

            // Keep tooltip in screen
            if (tooltipX + tooltipW > graphX + graphW) tooltipX = (int)mouse.x - tooltipW - 5;

            DrawRectangle(tooltipX - 2, tooltipY - 2, tooltipW, 18, (Color){20, 20, 20, 230});
            DrawTextShadow(tooltip, tooltipX, tooltipY, 14, sectionColors[hoveredSection % numColors]);
        }

        // Draw scale label
        DrawTextShadow(TextFormat("%.1fms", graphMax), graphX + graphW + 5, graphY, 12, WHITE);
        DrawTextShadow("0", graphX + graphW + 5, graphY + graphH - 12, 12, WHITE);
    }
}
#endif
