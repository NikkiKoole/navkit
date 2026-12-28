// settings.c - Tunable game settings table (see settings.h)
#include "settings.h"
#include "../game_state.h"
#include "../core/time.h"
#include "../simulation/water.h"
#include "../simulation/moisture.h"
#include "../world/field_gen.h"
#include "../world/soil_mix.h"
#include "../simulation/fire.h"
#include "../simulation/smoke.h"
#include "../simulation/steam.h"
#include "../simulation/temperature.h"
#include "../simulation/balance.h"
#include "../simulation/weather.h"
#include "../simulation/lighting.h"
#include "../simulation/mood.h"
#include "../entities/mover.h"
#include "../entities/animals.h"
#include "../entities/items.h"
#include "../entities/trains.h"
#include "../entities/widetrack.h"
#include "../entities/belts.h"
#include "../entities/furniture.h"   // fridgeSpoilageFactor
#include "../entities/inventory.h"   // carryLimitKg
#include "../world/support.h"         // supportEnabled, collapseWarning
#include "../simulation/vapour.h"     // vapourEnabled, vapourStepInterval, vapourThinChance
#include "effects.h"                  // effectsEnabled
#include "../entities/elevators.h"
#include "../entities/ladders.h"
#include "../entities/tool_quality.h"
#include "../entities/bottles.h"
#include "../entities/clothes.h"
#include "../world/pathfinding.h"
#include "../world/biome.h"
#include "../simulation/trees.h"
#include "../simulation/groundwear.h"
#include "../ui/console.h"
#include "../simulation/tide.h"
#include "../entities/notice.h"
#include "../entities/talk.h"
#include "../entities/social.h"
#include "../entities/activity.h"
#include "../entities/action_queue.h"
#include "../entities/relations.h"
#include "../entities/chase.h"
#include "../entities/throwing.h"
#include "../entities/adverts.h"
#include "../entities/visit.h"
#include "../world/mechanisms.h"
#include "../entities/town.h"
#include "../world/pumps.h"
#include "../entities/work_motion.h"
#include <strings.h>

// ---------------------------------------------------------------------------
// Live tooltips: settings whose tooltip shows derived values (game-hours, tiles/s)
// ---------------------------------------------------------------------------

// Most intervals are in game hours (GH); show what that is in real seconds at the current
// day length. Movement is scaled to game hours too (speed is px/s at dayLength 60).
static float RealSeconds(float gameHours) { return gameHours * dayLength / 24.0f; }
static float BaseTilesPerGameHour(void) { return balance.baseMoverSpeed / (float)CELL_SIZE * 2.5f; }
static float BaseTilesPerRealSecond(void) { return balance.baseMoverSpeed / (float)CELL_SIZE * (60.0f / dayLength); }

static const char* DescWaterEvap(void) {
    return TextFormat("An open water surface at 20 C loses one level every %.0f game hours (%.0f real s at this day length).",
                      waterEvapHours, RealSeconds(waterEvapHours));
}
static const char* DescSpeedShallow(void) {
    return TextFormat("Mover speed in shallow water: %.0f%% (%.0f tiles per game hour).",
                      waterSpeedShallow * 100.0f, BaseTilesPerGameHour() * waterSpeedShallow);
}
static const char* DescSpeedMedium(void) {
    return TextFormat("Mover speed in medium water: %.0f%% (%.0f tiles per game hour).",
                      waterSpeedMedium * 100.0f, BaseTilesPerGameHour() * waterSpeedMedium);
}
static const char* DescSpeedDeep(void) {
    return TextFormat("Mover speed in deep water: %.0f%% (%.0f tiles per game hour).",
                      waterSpeedDeep * 100.0f, BaseTilesPerGameHour() * waterSpeedDeep);
}
static const char* DescSpeedMud(void) {
    return TextFormat("Mover speed on mud: %.0f%% (%.0f tiles per game hour).",
                      mudSpeedMultiplier * 100.0f, BaseTilesPerGameHour() * mudSpeedMultiplier);
}
static const char* DescFireSpread(void) {
    return TextFormat("Fire tries to spread every %.2f game hours (%.0f attempts per game hour).",
                      fireSpreadInterval, 1.0f / fireSpreadInterval);
}
static const char* DescFireFuel(void) {
    float woodBurnGH = 10.0f * fireFuelInterval;   // wood fuel ~10
    return TextFormat("Fuel consumed every %.2f game hours.\nWood wall burns for ~%.1f game hours.",
                      fireFuelInterval, woodBurnGH);
}
static const char* DescFireWater(void) {
    return TextFormat("Fire spreads %.1fx slower near water (%d%% chance reduction).",
                      100.0f / (float)fireWaterReduction, fireWaterReduction);
}
static const char* DescSmokeDissipation(void) {
    return TextFormat("Smoke clears one level per %.1f game hours.", smokeDissipationTime);
}
static const char* DescSmokeGeneration(void) {
    return TextFormat("Smoke per tick = fire level / %d. A level-6 fire produces %d smoke.",
                      smokeGenerationRate, 6 / smokeGenerationRate);
}
static const char* DescDepthDecay(void) {
    return TextFormat("%dC per Z-level underground. z=-10 = %dC.",
                      ambientDepthDecay, ambientSurfaceTemp - ambientDepthDecay * 10);
}
static const char* DescWoodInsulation(void) {
    return TextFormat("Wood passes %d%% of heat (blocks %d%%).", insulationTier1Rate, 100 - insulationTier1Rate);
}
static const char* DescStoneInsulation(void) {
    return TextFormat("Stone passes %d%% of heat (blocks %d%%).", insulationTier2Rate, 100 - insulationTier2Rate);
}

static const char* DescWeatherMin(void) {
    return TextFormat("Shortest weather spell: %.0f game hours (%.1f days).",
                      weatherMinDuration, weatherMinDuration / 24.0f);
}
static const char* DescWeatherMax(void) {
    return TextFormat("Longest weather spell: %.0f game hours (%.1f days).",
                      weatherMaxDuration, weatherMaxDuration / 24.0f);
}
static const char* DescSnowAccumulation(void) {
    return TextFormat("Snow builds at %.2f levels/gh. Full cover (7) in ~%.0f game-hours.",
                      snowAccumulationRate, snowAccumulationRate > 0 ? 7.0f / snowAccumulationRate : 999.0f);
}
static const char* DescSnowMelting(void) {
    return TextFormat("Snow melts at %.2f levels/gh. Full melt in ~%.0f game-hours.",
                      snowMeltingRate, snowMeltingRate > 0 ? 7.0f / snowMeltingRate : 999.0f);
}
static const char* DescGameSpeed(void) {
    return TextFormat("Simulation speed multiplier. At %.1fx a game hour takes %.1f real seconds.%s",
                      gameSpeed, gameSpeed > 0 ? RealSeconds(1.0f) / gameSpeed : 0.0f, gameSpeed == 0.0f ? " (PAUSED)" : "");
}
static const char* DescDayLength(void) {
    float realDuration = gameSpeed > 0 ? dayLength / gameSpeed : 0;
    return TextFormat("Real seconds per game day at 1x (a game hour = %.0f s).\nAt 1x speed: %.1f real-%s per day.\nAt current %.1fx: %.1f real-%s per day.",
                      RealSeconds(1.0f),
                      dayLength < 60 ? dayLength : dayLength / 60.0f, dayLength < 60 ? "seconds" : "minutes",
                      gameSpeed, realDuration < 60 ? realDuration : realDuration / 60.0f,
                      realDuration < 60 ? "seconds" : "minutes");
}
static const char* DescDaysPerSeason(void) {
    return TextFormat("Days per season. Year = %d days (4 seasons). Current: %s (day %d of season).",
                      daysPerSeason * SEASON_COUNT, GetSeasonName(GetCurrentSeason()), (GetYearDay() % daysPerSeason) + 1);
}
static const char* DescBaseTemp(void) {
    return TextFormat("Base surface temperature before seasonal modulation. Current seasonal temp: %dC.",
                      GetSeasonalSurfaceTemp());
}
static const char* DescSeasonalAmplitude(void) {
    return TextFormat("Temperature swing above/below base. 0=flat. Range: %dC to %dC.",
                      baseSurfaceTemp - seasonalAmplitude, baseSurfaceTemp + seasonalAmplitude);
}
static const char* DescBaseSpeed(void) {
    return TextFormat("Base mover speed (px/s at day length 60). = %.0f tiles per game hour;\non screen now %.1f tiles/s.",
                      BaseTilesPerGameHour(), BaseTilesPerRealSecond());
}
static const char* DescSpeedVariance(void) {
    return TextFormat("Random speed spread per mover: +/-%.0f%%. Range: %.0f - %.0f tiles per game hour.",
                      balance.moverSpeedVariance * 100.0f,
                      BaseTilesPerGameHour() * (1.0f - balance.moverSpeedVariance),
                      BaseTilesPerGameHour() * (1.0f + balance.moverSpeedVariance));
}

// ---------------------------------------------------------------------------
// Change hooks
// ---------------------------------------------------------------------------

// Balance inputs feed derived per-game-hour rates
static void RecalcBalance(float oldValue) { (void)oldValue; RecalcBalanceTable(); }

// Lighting toggles: recompute the light grid
static void RelightAll(float oldValue) { (void)oldValue; InvalidateLighting(); }

// Path stats are per algorithm
static void PathAlgoChanged(float oldValue) { (void)oldValue; ResetPathStats(); }

// Direction choice drives the pathfinder's 8-direction flag
static void PathDirChanged(float oldValue) { (void)oldValue; use8Dir = (currentDirection == 1); }

static const char* DescAnimalPop(void) {
    return TextFormat("Target: %d  Current: %d", animalTargetPopulation, CountActiveAnimals());
}
static const char* DescAnimalSpawn(void) {
    return TextFormat("A spawn attempt every %.0f game hours (%.1f per day).", animalSpawnIntervalGH,
                      animalSpawnIntervalGH > 0 ? 24.0f / animalSpawnIntervalGH : 0.0f);
}
static const char* DescTorchIntensity(void) {
    return TextFormat("Propagation radius for new torches. At %d, light reaches %d tiles away.",
                      lightDefaultIntensity, lightDefaultIntensity);
}

// Picking a biome loads its river/lake counts (still editable after)
static void ApplyBiomePreset(float oldValue) {
    (void)oldValue;
    hillsWaterRiverCount = biomePresets[selectedBiome].riverCount;
    hillsWaterLakeCount = biomePresets[selectedBiome].lakeCount;
}

static const char* DescSaplingGrow(void) {
    return TextFormat("Sapling to young tree: %.0f game-hours (%.1f days)", saplingGrowGH, saplingGrowGH / 24.0f);
}
static const char* DescTrunkGrow(void) {
    return TextFormat("Per growth stage: %.0f game-hours (%.1f days)", trunkGrowGH, trunkGrowGH / 24.0f);
}
static const char* DescYoungToMature(void) {
    return TextFormat("Young tree maturation wait: %.0f game-hours (%.1f days)", youngToMatureGH, youngToMatureGH / 24.0f);
}
static const char* DescRegrowthChance(void) {
    return TextFormat("Chance per 10000 per interval for a sapling to spawn on tall grass. At %d, roughly %.2f%% chance.",
                      saplingRegrowthChance, saplingRegrowthChance / 100.0f);
}
static const char* DescMinTreeDistance(void) {
    return TextFormat("Minimum tiles from existing trees/saplings for a new sapling. At %d, trees spread more slowly.",
                      saplingMinTreeDistance);
}
static const char* DescTrample(void) {
    int stepsToPath = wearTrampleAmount > 0 ? wearGrassToDirt / wearTrampleAmount : 9999;
    return TextFormat("%d wear per step. %d steps to form a path.", wearTrampleAmount, stepsToPath);
}
static const char* DescGrassToDirt(void) {
    return TextFormat("Grass becomes dirt at %d wear.", wearGrassToDirt);
}
static const char* DescDirtToGrass(void) {
    return TextFormat("Dirt regrows grass below %d wear. Gap of %d creates path persistence.",
                      wearDirtToGrass, wearGrassToDirt - wearDirtToGrass);
}

// Rescale every mover's speed proportionally (each keeps its own variance)
static void RescaleMoverSpeeds(float oldBaseSpeed) {
    if (oldBaseSpeed <= 0) return;
    float scale = balance.baseMoverSpeed / oldBaseSpeed;
    for (int i = 0; i < moverCount; i++)
        if (movers[i].active) movers[i].speed *= scale;
}

// ---------------------------------------------------------------------------
// The table. Order within a group = order in the sidebar.
// Console names kept from before the table existed: water, fire, smoke, steam,
// temp, fireSpread, fireFuel, surfTemp, weather, speed, dayLen, fixedTime,
// daysPerSzn, baseTemp, sznAmp.
// ---------------------------------------------------------------------------

#define SET_BOOL(name, label, group, var, help) \
    {name, label, group, SETTING_BOOL, &(var), 0, 0, 0, help, NULL, NULL, NULL, 0}
#define SET_BOOL_HOOK(name, label, group, var, help, hook) \
    {name, label, group, SETTING_BOOL, &(var), 0, 0, 0, help, NULL, hook, NULL, 0}
#define SET_INT(name, label, group, var, speed, lo, hi, help, desc) \
    {name, label, group, SETTING_INT, &(var), speed, lo, hi, help, desc, NULL, NULL, 0}
#define SET_FLOAT(name, label, group, var, speed, lo, hi, help, desc) \
    {name, label, group, SETTING_FLOAT, &(var), speed, lo, hi, help, desc, NULL, NULL, 0}
#define SET_FLOAT_HOOK(name, label, group, var, speed, lo, hi, help, desc, hook) \
    {name, label, group, SETTING_FLOAT, &(var), speed, lo, hi, help, desc, hook, NULL, 0}
#define SET_CHOICE(name, label, group, var, names, count, help, hook) \
    {name, label, group, SETTING_CHOICE, &(var), 0, 0, (count) - 1, help, NULL, hook, names, count}
// Mover balance input: changing it recalculates the derived rates
#define SET_BALANCE(name, label, group, field, speed, lo, hi, help) \
    SET_FLOAT_HOOK(name, label, group, balance.field, speed, lo, hi, help, NULL, RecalcBalance)

// Stairs effort is cached in the pathfinder's graph: rebuild it
static void RebuildGraphForStairs(float oldValue) {
    (void)oldValue;
    BuildEntrances();
    BuildGraph();
}

static const Setting settings[] = {
    // --- Water ---
    SET_BOOL("water", "Enabled", "Simulation/Water", waterEnabled,
      "Master toggle for water simulation. Water flows down, spreads horizontally, and uses pressure to rise through U-bends."),
    SET_BOOL("waterEvaporation", "Evaporation", "Simulation/Water", waterEvaporationEnabled,
      "When enabled, shallow water (level 1) has a chance to evaporate each tick. Disable for testing water mechanics."),
    SET_BOOL("waterEdgeOutflow", "Edge Outflow", "Simulation/Water", waterEdgeOutflow,
      "Water at the map edge trades with what lies beyond it: above waterEdgeSeaZ it flows off the map, below it the edge fills up. Generated worlds turn it on."),
    SET_INT("waterEdgeSeaZ", "Sea Beyond Edge (z)", "Simulation/Water", waterEdgeSeaZ, 0.1f, -1, 63,
      "Height of the sea beyond the map edge (-1 = none: all edge water flows off). The island sets its sea level.", NULL),
    SET_FLOAT("waterFlowHalfLife", "Current half-life (ticks)", "Simulation/Water", waterFlowHalfLife, 10.0f, 10.0f, 3600.0f,
      "Water ticks for the remembered current (water flow overlay) to fade to half. Longer = steadier arrows, slower to show a change.", NULL),
    SET_BOOL("structuralSupport", "Structural support", "World/Explosions", supportEnabled,
      "Walls, rock and floors that lose their connection to the ground fall after a warning: each wall drops straight down and lands as a wall, floors break into rubble, whoever is under is pushed aside and dazed."),
    SET_FLOAT("collapseWarning", "Collapse warning (s)", "World/Explosions", collapseWarning, 0.1f, 0.0f, 30.0f,
      "Game seconds between an unsupported piece creaking (dust trickles from its underside) and its fall. Propped up in time it holds.", NULL),
    SET_BOOL("landslides", "Landslides", "World/Explosions", landslidesEnabled,
      "Loose soil (dirt, sand, gravel, peat, mud) with a drop of two levels or more beside it slides down when a blast or a collapse shakes it, and can set off more."),
    SET_BOOL("vapour", "Fuel vapour", "World/Explosions", vapourEnabled,
      "Fuel vapour (petrol fumes): leaks, sinks into low places, spreads and thins out; a fire or spark lights it and the flame runs through the whole cloud (a flash fire)."),
    SET_FLOAT("vapourStep", "Vapour: move every (s)", "World/Explosions", vapourStepInterval, 0.05f, 0.05f, 5.0f,
      "Game seconds between vapour moves (sinking one level, spreading one cell). Shorter = it runs and pools faster.", NULL),
    SET_FLOAT("vapourThin", "Vapour: thinning", "World/Explosions", vapourThinChance, 0.01f, 0.0f, 1.0f,
      "Per move, the chance a cell at the thin edge of a cloud (level 1) clears into the air. Higher = clouds shrink faster.", NULL),
    SET_INT("firedamp", "Firedamp: pocket chance (%)", "World/Explosions", firedampChance, 1.0f, 0, 100,
      "Chance that digging (or blasting) a cell of natural slate lets out a pocket of firedamp: a gas lighter than air that gathers under a mine's roof and goes up in a flash at the first fire or spark.", NULL),
    SET_FLOAT("vapourVentLeak", "Vapour: room pressure leak (/s)", "World/Explosions", vapourVentLeak, 0.1f, 0.0f, 20.0f,
      "Share of a closed room's pressure (burning vapour) that leaks away per game second. Lower = rooms hold it and blow out windows, doors and walls more easily.", NULL),
    SET_FLOAT("blastPower", "Blast charge power", "World/Explosions", blastPower, 0.1f, 1.0f, 12.0f,
      "Power of one gunpowder charge set by blast mining (cells of reach in open air). A wall soaks its strength: granite 4, soil 2. At 5 a charge in granite takes out its cell and the 6 around it.", NULL),
    SET_FLOAT("blastFuse", "Blast fuse (s)", "World/Explosions", blastFuse, 0.1f, 1.0f, 30.0f,
      "Game seconds from lighting a blast-mining charge to the bang: the blaster's time to get clear.", NULL),
    SET_FLOAT("gunpowderSpark", "Gunpowder spark chance", "World/Explosions", gunpowderSparkChance, 0.01f, 0.0f, 1.0f,
      "Gunpowder in a burning cell always goes off (after a short fizz); next to a fire, this is the chance per quarter game-second that a spark sets it off. A pile of n goes off as one charge of blastPower * cbrt(n).", NULL),
    SET_BOOL("itemsDrift", "Items drift", "Simulation/Water", itemsDrift,
      "Loose things that float go with the current until they wash up: light plant matter (sticks, leaves, grass, reeds) in any water, wood (logs, planks) in water 2 deep. Carried off the map edge they are lost. Not when carried, stored or reserved for a job."),
    SET_FLOAT("waterCurrentPush", "Current push", "Simulation/Water", waterCurrentPush, 0.05f, 0.0f, 0.9f,
      "How much a current changes the speed of someone wading: at full strength walking with it is this much faster, against it this much slower (0 = off).", NULL),
    SET_BOOL("springTrickle", "Springs trickle", "Simulation/Water", springTrickle,
      "Source cells inside the map are springs that add Spring Rate water per game-second instead of refilling to full every tick (an endless tap). Sources on the map edge stay taps. The island turns it on."),
    SET_FLOAT("springRate", "Spring rate (/s)", "Simulation/Water", springRate, 0.1f, 0.0f, 60.0f,
      "Water units each spring adds per game-second (a full cell is 7) while it has room. Per game-second like the flow it feeds, so a day length doesn't change the rivers.", NULL),
    SET_BOOL("tide", "Tide", "Simulation/Water", tideEnabled,
      "The sea's top level rises and falls (experiment, docs/todo/world/tide.md). Needs a marked sea: the tide scenario."),
    SET_FLOAT("tidePeriod", "Tide period (h)", "Simulation/Water", tidePeriodHours, 0.5f, 1.0f, 48.0f,
      "Game hours from high tide to high tide (North Sea: 12.42).", NULL),
    SET_INT("tideLowLevel", "Tide low level", "Simulation/Water", tideLowLevel, 1.0f, 0, 7,
      "Water level of the sea's top level at low tide (0 = the flats fall dry, 3 = wading).", NULL),
    SET_BOOL("islandTide", "Island tide", "Simulation/Water", islandTide,
      "The island game starts with the tide on its sea: mud flats fall dry twice a day, ramps from the beach down to them (experiment)."),
    SET_BOOL("tideSurf", "Surf", "Simulation/Water", tideSurf,
      "Real swash on the mud flats: waves run up from deep water and drain back, never past wading depth (the tide experiment). Not saved."),
    SET_INT("tideSurfReach", "Surf reach (cells)", "Simulation/Water", tideSurfReach, 1.0f, 1, 32,
      "How far up the flats a wave runs, in cells from deep water. Set before the sea is marked. Not saved.", NULL),
    SET_FLOAT("tideSurfPeriod", "Surf period (h)", "Simulation/Water", tideSurfPeriod, 0.25f, 0.25f, 6.0f,
      "Game hours from one wave to the next (game-like: closer to the tide than real waves). Not saved.", NULL),
    SET_INT("tideSurfHeight", "Surf height", "Simulation/Water", tideSurfHeight, 1.0f, 1, 3,
      "Water level a wave brings near the sea (1 at its tip); capped below wading depth. Not saved.", NULL),
    SET_INT("tideBeachReach", "Beach surf reach", "Simulation/Water", tideBeachReach, 1.0f, 1, 16,
      "At high tide the waves run this many cells up the beach (one level above the sea). Set before the sea is marked. Not saved.", NULL),
    SET_FLOAT("tideWaveHours", "Tide wave (h)", "Simulation/Water", tideWaveHours, 0.25f, 0.0f, 12.0f,
      "Game hours the tide takes to sweep across the map: the water crosses wading depth strip by strip (0 = all at once). Not saved.", NULL),
    SET_FLOAT("tideWaveAngle", "Tide wave angle", "Simulation/Water", tideWaveAngle, 15.0f, 0.0f, 359.0f,
      "Direction the tide wave travels (0 = from the west going east, 90 = from the north). Set before the sea is marked. Not saved.", NULL),
    SET_FLOAT("waterEvapHours", "Evaporation (GH/level)", "Simulation/Water", waterEvapHours, 4.0f, 1.0f, 2000.0f,
      "Game hours an open-sky water surface at 20 C takes to lose one level (1/7 cell), any depth. Scales with temperature (none at freezing, up to 2x hot), faster in wind, a tenth under a roof. Not saved.", DescWaterEvap),
    SET_FLOAT("waterEvapInterval", "Evap sweep (GH)", "Simulation/Water/Advanced", waterEvapInterval, 0.5f, 0.5f, 120.0f,
      "Game hours between evaporation sweeps (granularity only; the rate is waterEvapHours).", NULL),
    SET_BOOL("soilMoisture", "Soil moisture", "Simulation/Water", soilMoistureEnabled,
      "Soil holds water: water on soil soaks in, sun, wind and plants dry it again, rain wets it (moisture.c). Off: nothing soaks in or dries. Not saved."),
    SET_FLOAT("moistureDryHours", "Soil dries (GH)", "Simulation/Water", moistureDryHours, 4.0f, 2.0f, 500.0f,
      "Game hours for open bare dirt at 20 C to lose half of the water it holds above normal (grass a bit slower, sand 2x faster, clay and peat slower, a roof 10x slower). Not saved.", NULL),
    SET_FLOAT("moistureSoak", "Soaking speed", "Simulation/Water/Advanced", moistureSoakSpeed, 0.1f, 0.0f, 4.0f,
      "Multiplier on how fast water standing on soil soaks in (sand fast, clay slow). Not saved.", NULL),
    SET_FLOAT("waterSpeedShallow", "Speed: Shallow (1-2)", "Simulation/Water/Advanced", waterSpeedShallow, 0.05f, 0.1f, 1.0f,
      "Mover speed multiplier in level 1-2 water.", DescSpeedShallow),
    SET_FLOAT("waterSpeedMedium", "Speed: Medium (3-4)", "Simulation/Water/Advanced", waterSpeedMedium, 0.05f, 0.1f, 1.0f,
      "Mover speed multiplier in level 3-4 water.", DescSpeedMedium),
    SET_FLOAT("waterSpeedDeep", "Speed: Deep (5-7)", "Simulation/Water/Advanced", waterSpeedDeep, 0.05f, 0.1f, 1.0f,
      "Mover speed multiplier in level 5-7 water.", DescSpeedDeep),
    SET_FLOAT("mudSpeed", "Speed: Mud", "Simulation/Water/Advanced", mudSpeedMultiplier, 0.05f, 0.1f, 1.0f,
      "Mover speed multiplier on mud.", DescSpeedMud),
    SET_INT("fieldCost", "Walk cost: field", "Simulation/Water/Advanced", fieldMoveCost, 0.1f, 10, 29,
      "Path cost of a tilled field cell (10 = grass, 8 = road or floor). Higher: slower across fields, and routes go round them.", NULL),
    SET_FLOAT("wetnessSync", "Wetness Sync", "Simulation/Water/Advanced", wetnessSyncInterval, 0.5f, 0.5f, 30.0f,
      "Seconds between soil absorbing water. Lower = ground gets wet faster.", NULL),

    // --- Fire ---
    SET_BOOL("fire", "Enabled", "Simulation/Fire", fireEnabled,
      "Master toggle for fire simulation. Fire consumes fuel, spreads to neighbors, and generates smoke."),
    SET_FLOAT("fireSpread", "Spread Interval (GH)", "Simulation/Fire", fireSpreadInterval, 0.01f, 0.01f, 2.0f,
      "Game hours between fire spread attempts.", DescFireSpread),
    SET_FLOAT("fireFuel", "Fuel Interval (GH)", "Simulation/Fire", fireFuelInterval, 0.01f, 0.01f, 2.0f,
      "Game hours between fuel consumption.", DescFireFuel),
    SET_INT("fireWaterReduction", "Water Reduction %", "Simulation/Fire", fireWaterReduction, 1.0f, 1, 100,
      "Spread chance near water, in percent of normal.", DescFireWater),
    SET_INT("fireSpreadBase", "Base Chance %", "Simulation/Fire/Advanced", fireSpreadBase, 1.0f, 0, 50,
      "Base spread chance before fire level bonus. Formula: base + (level * perLevel).", NULL),
    SET_INT("fireSpreadPerLevel", "Per Level %", "Simulation/Fire/Advanced", fireSpreadPerLevel, 1.0f, 0, 30,
      "Additional spread chance per fire level.", NULL),

    // --- Smoke ---
    SET_BOOL("smoke", "Enabled", "Simulation/Smoke", smokeEnabled,
      "Master toggle for smoke simulation. Smoke rises, spreads horizontally, fills enclosed spaces, and gradually dissipates."),
    SET_FLOAT("smokeRise", "Rise Interval (GH)", "Simulation/Smoke", smokeRiseInterval, 0.01f, 0.01f, 2.0f,
      "Game hours for smoke to rise one Z-level.", NULL),
    SET_FLOAT("smokeDissipation", "Dissipation (GH)", "Simulation/Smoke", smokeDissipationTime, 0.1f, 0.5f, 30.0f,
      "Game hours for smoke to clear one level.", DescSmokeDissipation),
    SET_INT("smokeGeneration", "Generation Rate", "Simulation/Smoke", smokeGenerationRate, 1.0f, 1, 10,
      "Smoke per tick = fire level / this.", DescSmokeGeneration),

    // --- Steam ---
    SET_BOOL("steam", "Enabled", "Simulation/Steam", steamEnabled,
      "Master toggle for steam simulation. Steam rises from boiling water, spreads, and condenses back to water when cooled."),
    SET_FLOAT("steamRise", "Rise Interval (GH)", "Simulation/Steam", steamRiseInterval, 0.01f, 0.01f, 2.0f,
      "Game hours for steam to rise one Z-level.", NULL),
    SET_INT("steamCondensationTemp", "Condensation Temp", "Simulation/Steam/Advanced", steamCondensationTemp, 5.0f, 0, 100,
      "Steam condenses to water below this temperature (C).", NULL),
    SET_INT("steamGenerationTemp", "Generation Temp", "Simulation/Steam/Advanced", steamGenerationTemp, 5.0f, 80, 150,
      "Water boils to steam above this temperature (C).", NULL),
    SET_INT("steamCondensationChance", "Condensation Chance", "Simulation/Steam/Advanced", steamCondensationChance, 1.0f, 1, 600,
      "1-in-N chance per tick to condense. Higher = steam lingers longer.", NULL),
    SET_INT("steamRiseFlow", "Rise Flow", "Simulation/Steam/Advanced", steamRiseFlow, 1.0f, 1, STEAM_MAX_LEVEL,
      "Steam units that rise per tick. Higher = faster vertical movement.", NULL),

    // --- Temperature ---
    SET_BOOL("temp", "Enabled", "Simulation/Temperature", temperatureEnabled,
      "Master toggle for temperature simulation. Heat transfers between cells, affected by insulation."),
    SET_INT("surfTemp", "Surface Ambient", "Simulation/Temperature", ambientSurfaceTemp, 1.0f, -50, 200,
      "Surface temperature in C (0 = freeze, 20 = room temp, 100 = boiling).", NULL),
    SET_INT("depthDecay", "Depth Decay", "Simulation/Temperature", ambientDepthDecay, 1.0f, 0, 20,
      "Temperature drop per Z-level underground (C).", DescDepthDecay),
    SET_FLOAT("heatTransferInterval", "Transfer Interval (GH)", "Simulation/Temperature", heatTransferInterval, 0.01f, 0.01f, 2.0f,
      "Game hours between heat spreading steps. Lower = faster heat flow.", NULL),
    SET_FLOAT("tempDecayInterval", "Decay Interval (GH)", "Simulation/Temperature", tempDecayInterval, 0.01f, 0.01f, 2.0f,
      "Game hours between decay-toward-ambient steps. Lower = faster cooling.", NULL),
    SET_INT("woodInsulation", "Wood Insulation %", "Simulation/Temperature/Advanced", insulationTier1Rate, 1.0f, 1, 100,
      "Percent of heat that passes through wood.", DescWoodInsulation),
    SET_INT("stoneInsulation", "Stone Insulation %", "Simulation/Temperature/Advanced", insulationTier2Rate, 1.0f, 1, 100,
      "Percent of heat that passes through stone.", DescStoneInsulation),
    SET_INT("heatSourceTemp", "Heat Source Temp", "Simulation/Temperature/Advanced", heatSourceTemp, 5.0f, 100, 1000,
      "Fire/furnace temperature (C).", NULL),
    SET_INT("coldSourceTemp", "Cold Source Temp", "Simulation/Temperature/Advanced", coldSourceTemp, 5.0f, -100, 0,
      "Ice/freezer temperature (C).", NULL),
    SET_INT("heatRiseBoost", "Heat Rise Boost %", "Simulation/Temperature/Advanced", heatRiseBoost, 5.0f, 50, 300,
      "Upward transfer rate in percent (hot air rises).", NULL),
    SET_INT("heatSinkReduction", "Heat Sink Reduction %", "Simulation/Temperature/Advanced", heatSinkReduction, 5.0f, 10, 100,
      "Downward transfer rate in percent. Lower = heat stays up longer.", NULL),
    SET_INT("heatDecayPercent", "Decay Rate %", "Simulation/Temperature/Advanced", heatDecayPercent, 1.0f, 1, 50,
      "Percent of excess heat lost per interval. Higher = faster cooling.", NULL),
    SET_INT("diagonalTransfer", "Diagonal Transfer %", "Simulation/Temperature/Advanced", diagonalTransferPercent, 5.0f, 30, 100,
      "Diagonal transfer rate in percent of orthogonal (~1.4x distance).", NULL),

    // --- Weather ---
    SET_BOOL("weather", "Weather Enabled", "Weather & Time/Weather", weatherEnabled,
      "Weather changes over time (clear, cloudy, rain, storms, snow)."),
    SET_FLOAT("weatherMinDuration", "Min Duration", "Weather & Time/Weather", weatherMinDuration, 1.0f, 5.0f, 300.0f,
      "Shortest weather spell (game hours).", DescWeatherMin),
    SET_FLOAT("weatherMaxDuration", "Max Duration", "Weather & Time/Weather", weatherMaxDuration, 1.0f, 10.0f, 600.0f,
      "Longest weather spell (game hours).", DescWeatherMax),
    SET_FLOAT("rainWater", "Rain (units/day)", "Weather & Time/Weather", rainWater, 0.25f, 0.0f, 50.0f,
      "Water units (1/7 cell) rain puts on an open cell per game day of rain, under the core of a raining cloud (cloudRain; less at its edge, none outside). On soil with room it soaks in, else it runs off as water. Not saved.", NULL),
    SET_FLOAT("heavyRainWater", "Heavy rain (units/day)", "Weather & Time/Weather", heavyRainWater, 0.25f, 0.0f, 50.0f,
      "The same in heavy rain and thunderstorms. Not saved.", NULL),
    SET_BOOL("cloudRain", "Rain under clouds", "Weather & Time/Weather", cloudRain,
      "Rain falls only under the clouds (the cloud map that drifts with the wind; you see its shadows). Off: evenly everywhere. Not saved."),
    SET_FLOAT("cloudSize", "Cloud size (cells)", "Weather & Time/Weather", cloudSize, 4.0f, 4.0f, 400.0f,
      "Cells across a typical cloud. Not saved.", NULL),
    SET_FLOAT("cloudSpeed", "Cloud speed (cells/GH)", "Weather & Time/Weather", cloudSpeed, 1.0f, 0.0f, 200.0f,
      "Cells per game hour the clouds drift at wind strength 1 (a calm day still drifts at 0.3 of it). Not saved.", NULL),
    SET_FLOAT("rainWetnessInterval", "Rain sweep (GH)", "Weather & Time/Weather", rainWetnessInterval, 0.5f, 0.5f, 30.0f,
      "Game hours between rain sweeps (granularity only; the amount is rainWater).", NULL),
    SET_FLOAT("heavyRainWetnessInterval", "Heavy rain sweep (GH)", "Weather & Time/Weather", heavyRainWetnessInterval, 0.5f, 0.5f, 15.0f,
      "Game hours between rain sweeps in heavy rain (granularity only; the amount is heavyRainWater).", NULL),
    SET_FLOAT("lightningInterval", "Lightning Interval", "Weather & Time/Weather", lightningInterval, 1.0f, 0.5f, 30.0f,
      "Game hours between lightning strikes in thunderstorms.", NULL),
    SET_FLOAT("snowAccumulation", "Snow Accumulation", "Weather & Time/Weather", snowAccumulationRate, 0.01f, 0.01f, 1.0f,
      "Snow levels gained per game-hour while snowing.", DescSnowAccumulation),
    SET_FLOAT("snowMelting", "Snow Melting", "Weather & Time/Weather", snowMeltingRate, 0.01f, 0.01f, 0.5f,
      "Snow levels lost per game-hour above freezing.", DescSnowMelting),

    // --- Time ---
    SET_FLOAT("speed", "Game Speed", "Weather & Time/Time", gameSpeed, 0.1f, 0.0f, 100.0f,
      "Simulation speed multiplier (0 = paused).", DescGameSpeed),
    SET_FLOAT("dayLen", "Day Length", "Weather & Time/Time", dayLength, 10.0f, 10.0f, 3600.0f,
      "Real seconds per game day at 1x speed.", DescDayLength),
    SET_BOOL("fixedTime", "Fixed Timestep", "Weather & Time/Time", useFixedTimestep,
      "Fixed 60Hz ticks (deterministic). Off = variable timestep (smoother, less deterministic)."),

    // --- Seasons ---
    SET_INT("daysPerSzn", "Days per Season", "Weather & Time/Seasons", daysPerSeason, 1.0f, 1, 30,
      "Days per season (a year is 4 seasons).", DescDaysPerSeason),
    SET_INT("baseTemp", "Base Temp (C)", "Weather & Time/Seasons", baseSurfaceTemp, 1.0f, -20, 40,
      "Base surface temperature before seasonal modulation.", DescBaseTemp),
    SET_INT("sznAmp", "Seasonal Amplitude", "Weather & Time/Seasons", seasonalAmplitude, 1.0f, 0, 40,
      "Temperature swing above/below base over the year. 0 = flat.", DescSeasonalAmplitude),
    SET_INT("diurnalAmplitude", "Diurnal Amplitude", "Weather & Time/Seasons", diurnalAmplitude, 1.0f, 0, 15,
      "Day/night temperature swing. Peak at 14:00, trough at 02:00. 0 = flat.", NULL),

    // --- Mover balance: movement ---
    SET_FLOAT_HOOK("baseMoverSpeed", "Base Speed (px/s)", "Mover Balance", balance.baseMoverSpeed, 10.0f, 50.0f, 3000.0f,
      "Base mover speed in pixels/sec. Changing it rescales every mover's speed.", DescBaseSpeed, RescaleMoverSpeeds),
    SET_FLOAT("moverSpeedVariance", "Speed Variance", "Mover Balance", balance.moverSpeedVariance, 0.05f, 0.0f, 0.5f,
      "Random speed spread per new mover (+/- fraction).", DescSpeedVariance),
    SET_FLOAT("jobDistanceWeight", "Job Distance Weight", "Mover Balance", jobDistanceWeight, 0.01f, 0.0f, 2.0f,
      "How much distance counts against job priority, in priority levels per cell. Levels: stockpile "
      "maintenance 0, crafting 1, hunting 2, hauling 3, mining/building/gathering 4, farming 5 "
      "(clothing and water pots: no limit). One level is worth 1/weight cells: at 0.2 one level = 5 cells, "
      "maintenance vs farming = 25 cells, so a job one level lower wins if it is 5 cells closer. "
      "0 = strict priority order (nearest within one type). Dollhouse and survival start at 0.2.", NULL),

    // --- Mover balance: day budget (game-hours) ---
    SET_BALANCE("workHoursPerDay", "Work Hours/Day", "Mover Balance/Day Budget", workHoursPerDay, 0.5f, 1.0f, 24.0f,
      "Design target: how many hours per day a mover should work."),
    SET_BALANCE("sleepHoursInBed", "Sleep (Plank Bed)", "Mover Balance/Day Budget", sleepHoursInBed, 0.5f, 1.0f, 24.0f,
      "Game-hours to recover from exhausted to rested in a plank bed."),
    SET_BALANCE("sleepOnGround", "Sleep (Ground)", "Mover Balance/Day Budget", sleepOnGround, 0.5f, 1.0f, 48.0f,
      "Game-hours to recover from exhausted to rested on bare ground."),
    SET_BALANCE("hoursToStarve", "Hours to Starve", "Mover Balance/Day Budget", hoursToStarve, 0.5f, 1.0f, 48.0f,
      "Game-hours from full hunger to starvation."),
    SET_BALANCE("hoursToExhaustWorking", "Exhaust (Working)", "Mover Balance/Day Budget", hoursToExhaustWorking, 0.5f, 1.0f, 48.0f,
      "Game-hours of continuous work before exhaustion."),
    SET_BALANCE("hoursToExhaustIdle", "Exhaust (Idle)", "Mover Balance/Day Budget", hoursToExhaustIdle, 0.5f, 1.0f, 48.0f,
      "Game-hours of idling before exhaustion."),
    SET_BALANCE("eatingDuration", "Eating Duration", "Mover Balance/Day Budget", eatingDurationGH, 0.05f, 0.05f, 4.0f,
      "Game-hours spent eating a meal."),
    SET_BALANCE("hoursToDehydrate", "Hours to Dehydrate", "Mover Balance/Day Budget", hoursToDehydrate, 0.5f, 1.0f, 48.0f,
      "Game-hours from full thirst to dehydration."),
    SET_BALANCE("drinkingDuration", "Drinking Duration", "Mover Balance/Day Budget", drinkingDurationGH, 0.05f, 0.05f, 4.0f,
      "Game-hours spent drinking from a pot."),
    SET_BALANCE("naturalDrinkDuration", "Natural Drink Duration", "Mover Balance/Day Budget", naturalDrinkDurationGH, 0.05f, 0.05f, 4.0f,
      "Game-hours spent drinking from natural water."),
    SET_BALANCE("naturalDrinkHydration", "Natural Drink Hydration", "Mover Balance/Day Budget", naturalDrinkHydration, 0.05f, 0.05f, 1.0f,
      "Hydration restored by drinking natural water."),
    SET_BALANCE("dehydrationDeath", "Dehydration Death", "Mover Balance/Day Budget", dehydrationDeathGH, 0.5f, 1.0f, 24.0f,
      "Game-hours at zero thirst before death."),

    // --- Mover balance: thresholds (0-1) ---
    SET_BALANCE("hungerSeek", "Hunger Seek", "Mover Balance/Thresholds", hungerSeekThreshold, 0.05f, 0.05f, 0.9f,
      "Seek food when hunger drops below this (idle)."),
    SET_BALANCE("hungerCritical", "Hunger Critical", "Mover Balance/Thresholds", hungerCriticalThreshold, 0.01f, 0.01f, 0.5f,
      "Cancel current job to find food."),
    SET_BALANCE("energyTired", "Energy Tired", "Mover Balance/Thresholds", energyTiredThreshold, 0.05f, 0.05f, 0.9f,
      "Seek rest when energy drops below this (idle)."),
    SET_BALANCE("energyExhausted", "Energy Exhausted", "Mover Balance/Thresholds", energyExhaustedThreshold, 0.01f, 0.01f, 0.5f,
      "Cancel current job to find rest."),
    SET_BALANCE("thirstSeek", "Thirst Seek", "Mover Balance/Thresholds", thirstSeekThreshold, 0.05f, 0.05f, 0.9f,
      "Seek drink when thirst drops below this (idle)."),
    SET_BALANCE("thirstCritical", "Thirst Critical", "Mover Balance/Thresholds", thirstCriticalThreshold, 0.01f, 0.01f, 0.5f,
      "Cancel current job to find drink."),
    SET_BALANCE("energyWake", "Energy Wake", "Mover Balance/Thresholds", energyWakeThreshold, 0.05f, 0.3f, 1.0f,
      "Stop sleeping when energy reaches this."),

    // --- Mover balance: multipliers ---
    SET_BALANCE("carryingEnergy", "Carrying Energy", "Mover Balance/Multipliers", carryingEnergyMult, 0.05f, 0.5f, 3.0f,
      "Energy drain multiplier while carrying an item (hauling, delivering, crafting inputs)."),
    SET_BALANCE("hungerSpeedMin", "Hunger Speed Min", "Mover Balance/Multipliers", hungerSpeedPenaltyMin, 0.05f, 0.1f, 1.0f,
      "Minimum speed multiplier when starving."),
    SET_BALANCE("sleepMetabolism", "Sleep Metabolism", "Mover Balance/Multipliers", sleepMetabolismMult, 0.05f, 0.0f, 1.0f,
      "Hunger and thirst drain multiplier while resting (0.5: a meal and a drink last the night)."),

    // --- Mover balance: meals (sit-then-eat, the action queue) ---
    SET_BOOL("dinerStay", "Stay on after a diner meal", "Mover Balance", dinerStay,
      "After a meal at a meeting place (a town's diner) people stay a quarter hour alone, up to an hour in company. Off: they linger only while someone at their table still eats."),
    SET_BOOL("sitToEat", "Sit to eat", "Mover Balance", sitToEat,
      "At its food, a mover with a free hand and a free chair, sofa or desk within 10 cells takes one portion there and eats sitting (the action queue). Off: eats standing where the food lies."),
    SET_BOOL("queueYieldsToNeeds", "Needs interrupt orders", "Mover Balance", queueYieldsToNeeds,
      "A critical need (starving, dehydrating, desperate, exhausted, freezing) puts a mover's action queue aside (your E orders, sit-then-eat); it carries on after. Off: the queue comes first."),

    // --- Mover balance: sleep rhythm ---
    SET_BOOL("sleepRhythm", "Day Rhythm", "Mover Balance/Sleep Rhythm", sleepRhythmEnabled,
      "Movers stay in bed while it is dark (unless a need is critical) and go to bed when it is dark and there is nothing to do. Night never makes anyone more tired."),
    SET_BALANCE("idleBedEnergy", "Idle Bed Energy", "Mover Balance/Sleep Rhythm", idleBedEnergy, 0.05f, 0.0f, 1.0f,
      "In the dark with nothing to do, a mover below this energy goes to bed."),
    SET_BALANCE("idleBedDelay", "Idle Bed Delay (GH)", "Mover Balance/Sleep Rhythm", idleBedDelayGH, 0.05f, 0.0f, 4.0f,
      "Game hours a mover is idle in the dark before going to bed."),

    // --- Mover balance: body temperature ---
    SET_BALANCE("bodyCoolingRate", "Cooling Rate", "Mover Balance/Body Temperature", bodyTempCoolingRatePerGH, 0.5f, 0.5f, 20.0f,
      "Degrees C per game-hour when losing heat."),
    SET_BALANCE("bodyWarmingRate", "Warming Rate", "Mover Balance/Body Temperature", bodyTempWarmingRatePerGH, 0.5f, 0.5f, 20.0f,
      "Degrees C per game-hour when gaining heat."),
    SET_BALANCE("metabolicHeat", "Metabolic Heat", "Mover Balance/Body Temperature", metabolicHeatBonus, 1.0f, 0.0f, 40.0f,
      "Degrees C added to ambient from metabolism. Scaled by hunger."),
    SET_BALANCE("mildCold", "Mild Cold", "Mover Balance/Body Temperature", mildColdThreshold, 0.5f, 30.0f, 37.0f,
      "Body temp below this = speed penalty."),
    SET_BALANCE("moderateCold", "Moderate Cold", "Mover Balance/Body Temperature", moderateColdThreshold, 0.5f, 28.0f, 36.0f,
      "Body temp below this = 2x energy drain."),
    SET_BALANCE("severeCold", "Severe Cold", "Mover Balance/Body Temperature", severeColdThreshold, 0.5f, 25.0f, 34.0f,
      "Body temp below this = hypothermia death timer."),
    SET_BALANCE("coldSpeedMin", "Cold Speed Min", "Mover Balance/Body Temperature", coldSpeedPenaltyMin, 0.05f, 0.1f, 1.0f,
      "Minimum speed multiplier when cold."),
    SET_BALANCE("coldEnergyMult", "Cold Energy Mult", "Mover Balance/Body Temperature", coldEnergyDrainMult, 0.1f, 1.0f, 5.0f,
      "Energy drain multiplier when moderately cold."),
    SET_BALANCE("hypothermiaDeath", "Hypothermia Death", "Mover Balance/Body Temperature", hypothermiaDeathGH, 0.5f, 1.0f, 12.0f,
      "Game-hours at severe cold before death."),

    // --- World: terrain generator parameters (sidebar shows them per terrain) ---
    SET_FLOAT("rampDensity", "Ramp Density", "World/Terrain/Hills", rampDensity, 0.02f, 0.0f, 1.0f,
      "Hills ramp placement density (0=none, 1=all). Lower reduces HPA* graph size.", NULL),
    SET_FLOAT("rampNoiseScale", "Ramp Noise Scale", "World/Terrain/Hills", rampNoiseScale, 0.005f, 0.005f, 0.2f,
      "Controls ramp cluster size for hills generators (higher = larger clusters).", NULL),
    SET_INT("riverCount", "River Count", "World/Terrain/HillsWater", hillsWaterRiverCount, 1.0f, 0, 6,
      "HillsSoilsWater: number of rivers (0 disables rivers).", NULL),
    SET_INT("riverWidth", "River Width", "World/Terrain/HillsWater", hillsWaterRiverWidth, 1.0f, 1, 4,
      "HillsSoilsWater: river width radius (1-4).", NULL),
    SET_INT("lakeCount", "Lake Count", "World/Terrain/HillsWater", hillsWaterLakeCount, 1.0f, 0, 6,
      "HillsSoilsWater: number of lakes (0 disables lakes).", NULL),
    SET_INT("lakeRadius", "Lake Radius", "World/Terrain/HillsWater", hillsWaterLakeRadius, 1.0f, 3, 12,
      "HillsSoilsWater: lake radius (3-12).", NULL),
    SET_FLOAT("wetnessBias", "Wetness Bias", "World/Terrain/HillsWater", hillsWaterWetnessBias, 0.05f, 0.0f, 1.0f,
      "HillsSoilsWater: wetness boost near water (peat/clay bias).", NULL),
    SET_BOOL("connReport", "Conn Report", "World/Terrain/HillsWater", hillsWaterConnectivityReport,
      "Logs walkability connectivity stats after generation."),
    SET_BOOL("fixTinyPockets", "Fix Tiny Pockets", "World/Terrain/HillsWater", hillsWaterConnectivityFixSmall,
      "Fills tiny disconnected walkable pockets after generation."),
    SET_INT("tinyPocketSize", "Tiny Size", "World/Terrain/HillsWater", hillsWaterConnectivitySmallThreshold, 1.0f, 5, 200,
      "Size threshold for tiny pocket fill (cells).", NULL),
    SET_BOOL("skipBuildings", "Skip Buildings", "World/Terrain/HillsWater", hillsSkipBuildings,
      "Skip placing ruined buildings during terrain generation."),
    SET_CHOICE("fieldRelief", "Field relief", "World/Field", fieldRelief, fieldReliefNames, FIELD_RELIEF_COUNT,
      "The field game's ground: flat, or gentle (a few levels, ramps between). Used when the field starts. Not saved.", NULL),
    SET_CHOICE("fieldSize", "Field size", "World/Field", fieldSize, fieldSizeNames, FIELD_SIZE_COUNT,
      "The field game's map: 64, 128 (double) or 256 (4x) cells square; bigger fields get more of everything (ponds, patches, trees; two streams at 256). Used when the field starts. Not saved.", NULL),
    SET_CHOICE("fieldSoils", "Field soils", "World/Field", fieldSoils, fieldSoilsNames, FIELD_SOILS_COUNT,
      "How the field game decides its soils: patches (noise patches of sand, gravel and clay in loam, hard edges) or causes (from the rock under it, the height and the water: a mix per cell such as sandy loam or silty clay, in bands). Used when the field starts. Not saved.", NULL),
    SET_CHOICE("fieldWater", "Field water", "World/Field", fieldWater, fieldWaterNames, FIELD_WATER_COUNT,
      "The field game's water: none, ponds (a few puddles and small ponds) or a stream (a spring in the west, off the east edge). Used when the field starts. Not saved.", NULL),
    SET_CHOICE("biome", "Biome", "World/Terrain/Biome", selectedBiome, biomeNames, BIOME_COUNT,
      "Biome preset for HillsSoilsWater; picking one loads its river and lake counts.", ApplyBiomePreset),

    // --- World: trees ---
    SET_FLOAT("saplingGrow", "Sapling Grow", "World/Trees", saplingGrowGH, 5.0f, 0.01f, 1000.0f,
      "Game-hours before a sapling becomes a young tree.", DescSaplingGrow),
    SET_FLOAT("trunkGrow", "Trunk Grow", "World/Trees", trunkGrowGH, 5.0f, 0.01f, 1000.0f,
      "Game-hours between growth stages.", DescTrunkGrow),
    SET_FLOAT("youngToMature", "Young→Mature", "World/Trees", youngToMatureGH, 10.0f, 0.01f, 2000.0f,
      "Game-hours a young tree waits at full height before maturing.", DescYoungToMature),
    SET_BOOL("saplingRegrowth", "Sapling Regrowth", "World/Trees", saplingRegrowthEnabled,
      "Enable natural sapling spawning on untrampled grass. Saplings appear over time in wilderness areas."),
    SET_INT("regrowthChance", "Regrowth Chance", "World/Trees", saplingRegrowthChance, 1.0f, 0, 100,
      "Chance per 10000 per interval for a sapling to spawn on tall grass.", DescRegrowthChance),
    SET_INT("minTreeDistance", "Min Tree Distance", "World/Trees", saplingMinTreeDistance, 1.0f, 1, 10,
      "Minimum tiles from existing trees/saplings for a new sapling.", DescMinTreeDistance),

    // --- World: entropy (ground wear) ---
    SET_BOOL("wear", "Enabled", "World/Entropy", groundWearEnabled,
      "Creates emergent paths: grass becomes dirt when trampled, dirt recovers to grass when left alone."),
    SET_INT("wearTrample", "Trample Amount", "World/Entropy/Advanced", wearTrampleAmount, 1.0f, 1, 100,
      "Wear added per mover step.", DescTrample),
    SET_INT("wearGrassToDirt", "Grass->Dirt Threshold", "World/Entropy/Advanced", wearGrassToDirt, 50.0f, 100, 10000,
      "Wear at which grass becomes dirt.", DescGrassToDirt),
    SET_INT("wearDirtToGrass", "Dirt->Grass Threshold", "World/Entropy/Advanced", wearDirtToGrass, 50.0f, 0, 5000,
      "Wear below which dirt regrows grass.", DescDirtToGrass),
    SET_INT("wearDecayRate", "Decay Rate", "World/Entropy/Advanced", wearDecayRate, 1.0f, 1, 100,
      "Wear recovered per decay step.", NULL),
    SET_FLOAT("wearRecoveryInterval", "Recovery Interval (GH)", "World/Entropy/Advanced", wearRecoveryInterval, 0.5f, 0.1f, 60.0f,
      "Game hours between wear decay steps.", NULL),

    // --- Pathfinding ---
    SET_CHOICE("pathAlgo", "Algo", "Pathfinding", pathAlgorithm, algorithmNames, 2,
      "Path search for the Find Path button and agents: 0 = A*, 1 = HPA*.", PathAlgoChanged),
    SET_CHOICE("pathDir", "Dir", "Pathfinding", currentDirection, directionNames, 2,
      "Movement directions: 0 = 4-dir, 1 = 8-dir.", PathDirChanged),
    SET_INT("navThreads", "Graph Threads", "Pathfinding", navThreads, 1.0f, 0, 32,
      "Threads for HPA* graph builds: 0 = one per core, 1 = no threads. Same graph either way.", NULL),

    // --- Movers ---
    SET_BOOL("stringPull", "String Pulling", "Entities/Movers", useStringPulling,
      "Straighten paths by skipping waypoints with line of sight."),
    SET_BOOL("notice", "Noticing", "Entities/Movers/Noticing", noticeEnabled,
      "Movers notice others near them (same level, line of sight). For now only their face looks at the one they noticed most when standing still."),
    SET_FLOAT("noticeRadius", "Radius (cells)", "Entities/Movers/Noticing", noticeRadius, 0.1f, 1.0f, 20.0f,
      "How far a mover notices others, in cells.", NULL),
    SET_INT("noticeEveryTicks", "Look every N ticks", "Entities/Movers/Noticing", noticeEveryTicks, 1.0f, 1, 120,
      "Each mover looks around once per this many ticks (staggered over movers).", NULL),
    SET_BOOL("talk", "Stop to Talk", "Entities/Movers/Noticing", talkEnabled,
      "Two idle movers that noticed each other close by may stop, face each other and talk a while. A game rule: on in survival, island, dollhouse and town. Needs Noticing."),
    SET_BOOL("autoGames", "Games by themselves", "Entities/Movers/Noticing", autoGames,
      "Idle movers propose a game (tag, hide and seek, follow the leader) to ones they like near by; lonelier ones more often (Social need). A game rule: on where people talk (Stop to Talk); scenarios: off unless they ask."),
    SET_FLOAT("gameChance", "Games: chance", "Entities/Movers/Noticing", gameChance, 0.001f, 0.0f, 1.0f,
      "Chance per check (each idle mover ~4 times a second) that it proposes a game to a friend near by (scaled by how much it likes them).", NULL),
    SET_FLOAT("gameJoinChance", "Games: join chance", "Entities/Movers/Noticing", gameJoinChance, 0.005f, 0.0f, 1.0f,
      "Chance per check that an idle mover joins a game it sees near by (friends playing, room left), scaled by how much it likes them.", NULL),
    SET_FLOAT("gameMinSeconds", "Games: min (s)", "Entities/Movers/Noticing", gameMinSeconds, 1.0f, 5.0f, 600.0f,
      "Shortest a game the movers started lasts, seconds.", NULL),
    SET_FLOAT("gameMaxSeconds", "Games: max (s)", "Entities/Movers/Noticing", gameMaxSeconds, 1.0f, 5.0f, 1200.0f,
      "Longest a game the movers started lasts, seconds.", NULL),
    SET_FLOAT("gameCooldown", "Games: cooldown (s)", "Entities/Movers/Noticing", gameCooldown, 1.0f, 0.0f, 1200.0f,
      "Seconds after leaving a game before a mover plays again.", NULL),
    SET_BOOL("socialNeed", "Social need", "Entities/Movers/Noticing", socialNeedEnabled,
      "Company as a need: down while awake and alone, up in talks, gatherings, walks, table talk and games (faster with friends). Low: Lonely moodlets. Only where Stop to Talk is on and someone else lives. A game rule: on in the town (company at work, at home, out at the diner)."),
    SET_BOOL("socialLight", "Company at work and home", "Entities/Movers/Noticing", socialLightOn,
      "Working within a few cells of someone else working, or housemates both at home and awake, is company at half the pace (social need)."),
    SET_BOOL("goOut", "Go out for company", "Entities/Movers/Noticing", socialGoOut,
      "Lonely, free people walk to a table where people they like sit, or to a meeting place (a town's diner), sit down and stay while they have company. Only with the social need on."),
    SET_FLOAT("goOutBelow", "Go out below social", "Entities/Movers/Noticing", socialGoOutBelow, 0.05f, 0.0f, 1.0f,
      "Social need under this: a free person goes out for company (lonely is 30%).", NULL),
    SET_FLOAT("dropIn", "Drop in where people sit", "Entities/Movers/Noticing", socialDropInGH, 0.1f, 0.0f, 10.0f,
      "Chances per free game hour that someone not lonely, but short of plenty of company, walks over to a table where people already sit (a lonely one goes anyway). 0 = only the lonely go out.", NULL),
    SET_FLOAT("socialDrainGH", "Social: hours alone to empty", "Entities/Movers/Noticing", socialDrainGH, 1.0f, 1.0f, 240.0f,
      "Game hours awake and alone from plenty of company to empty (lonely at 30%): 72, a day working alone takes a fifth, days alone make lonely.", NULL),
    SET_FLOAT("socialGainGH", "Social: hours together to full", "Entities/Movers/Noticing", socialGainGH, 0.1f, 0.1f, 24.0f,
      "Game hours in a friend's company from empty to full (strangers: half as fast, disliked: nothing).", NULL),
    SET_FLOAT("watchRadius", "Watch: range (cells)", "Entities/Movers/Noticing", watchRadius, 0.1f, 1.0f, 20.0f,
      "How far an idle mover comes from to watch something (a performer), if it can see it.", NULL),
    SET_FLOAT("watchChance", "Watch: chance", "Entities/Movers/Noticing", watchChance, 0.01f, 0.0f, 1.0f,
      "Chance per check (about 4 a second) that an idle mover in range comes to watch.", NULL),
    SET_FLOAT("watchMin", "Watch: min (s)", "Entities/Movers/Noticing", watchMinSeconds, 0.5f, 1.0f, 300.0f,
      "Shortest time an onlooker stays, seconds.", NULL),
    SET_FLOAT("watchMax", "Watch: max (s)", "Entities/Movers/Noticing", watchMaxSeconds, 0.5f, 1.0f, 600.0f,
      "Longest time an onlooker stays, seconds.", NULL),
    SET_FLOAT("walkChance", "Walk: chance", "Entities/Movers/Noticing", walkChance, 0.005f, 0.0f, 1.0f,
      "Chance per check that an idle mover suggests a walk to an idle friend close by (needs Stop to Talk).", NULL),
    SET_FLOAT("walkMinLike", "Walk: min like", "Entities/Movers/Noticing", walkMinLike, 1.0f, -100.0f, 100.0f,
      "How much it must like the other (-100..100) to suggest a walk.", NULL),
    SET_FLOAT("walkMax", "Walk: max (s)", "Entities/Movers/Noticing", walkMaxSeconds, 1.0f, 5.0f, 600.0f,
      "Longest walk, seconds (it ends sooner when they arrive).", NULL),
    SET_FLOAT("walkPace", "Walk: pace", "Entities/Movers/Noticing", walkPace, 0.05f, 0.2f, 1.0f,
      "Strolling speed as a fraction of walking speed.", NULL),
    SET_BOOL("autoGatherings", "Gatherings by themselves", "Entities/Movers/Noticing", autoGatherings,
      "A game rule: people gather round a burning fire workshop, heat furniture (burning barrel) and someone cooking, by themselves."),
    SET_BOOL("mingle", "Mingle", "Entities/Movers/Noticing", mingleEnabled,
      "Someone in a talk or round a campfire now and then moves over to a group nearby it likes clearly better."),
    SET_FLOAT("mingleChance", "Mingle: chance", "Entities/Movers/Noticing", mingleChance, 0.005f, 0.0f, 1.0f,
      "Chance per check (about 4 a second) to move over once a clearly better group is in range.", NULL),
    SET_BOOL("spotByFriends", "Spots by friends", "Entities/Movers/Noticing", spotByFriends,
      "Choosing a seat or a place in a ring: next to friends, not right next to strangers, away from people it dislikes."),
    SET_BOOL("talkGiveRoom", "Talk: give room", "Entities/Movers/Noticing", talkGiveRoom,
      "Walkers steer round a conversation's circle instead of through it."),
    SET_FLOAT("talkRadius", "Talk: start (cells)", "Entities/Movers/Noticing", talkStartRadius, 0.1f, 1.0f, 8.0f,
      "How close two idle movers must be to start talking.", NULL),
    SET_BOOL("autoVisits", "Visits: on", "Entities/Movers/Noticing", autoVisits,
      "Residents visit friends at home by themselves: knock, get let in, stay a while (visit.c; galerij)."),
    SET_BOOL("homeLife", "Home life: on", "Entities/Movers/Noticing", homeLife,
      "Residents at home with nothing to do pick something their home offers: relax on the sofa, look out of a window, tidy a dirty floor, potter about (adverts.c; galerij)."),
    SET_FLOAT("visitsPerDay", "Visits: per day", "Entities/Movers/Noticing", visitsPerDay, 0.1f, 0.0f, 20.0f,
      "How often a free resident at home sets off to visit, per day (a chance spread over the day).", NULL),
    SET_FLOAT("visitMinLike", "Visits: min like", "Entities/Movers/Noticing", visitMinLike, 1.0f, 0.0f, 100.0f,
      "How much it must like someone in another household to visit them.", NULL),
    SET_FLOAT("visitWaitHours", "Visits: knock (h)", "Entities/Movers/Noticing", visitWaitHours, 0.1f, 0.1f, 6.0f,
      "Game hours a visitor knocks before giving up (nobody home, asleep or busy).", NULL),
    SET_FLOAT("visitStayMin", "Visits: stay min (h)", "Entities/Movers/Noticing", visitStayMinHours, 0.1f, 0.1f, 12.0f,
      "Shortest stay, game hours.", NULL),
    SET_FLOAT("visitStayMax", "Visits: stay max (h)", "Entities/Movers/Noticing", visitStayMaxHours, 0.1f, 0.1f, 12.0f,
      "Longest stay, game hours.", NULL),
    SET_FLOAT("visitCooldown", "Visits: cooldown (h)", "Entities/Movers/Noticing", visitCooldownHours, 0.5f, 0.0f, 72.0f,
      "Game hours before a resident visits again.", NULL),
    SET_FLOAT("visitCloseChance", "Visits: host closes door", "Entities/Movers/Noticing", visitCloseChance, 0.05f, 0.0f, 1.0f,
      "Chance a host who isn't Tidy closes the door behind a leaving guest (Tidy hosts always do).", NULL),
    SET_FLOAT("talkChance", "Talk: chance", "Entities/Movers/Noticing", talkChance, 0.01f, 0.0f, 1.0f,
      "Chance per check (each mover checks about 4 times a second) that a talk starts.", NULL),
    SET_FLOAT("talkMin", "Talk: min (s)", "Entities/Movers/Noticing", talkMinSeconds, 0.5f, 1.0f, 120.0f,
      "Shortest conversation, seconds.", NULL),
    SET_FLOAT("talkMax", "Talk: max (s)", "Entities/Movers/Noticing", talkMaxSeconds, 0.5f, 1.0f, 300.0f,
      "Longest conversation, seconds.", NULL),
    SET_FLOAT("talkCooldown", "Talk: cooldown (s)", "Entities/Movers/Noticing", talkCooldown, 1.0f, 0.0f, 600.0f,
      "Seconds after a talk before that mover may start another.", NULL),
    SET_FLOAT("relSeen", "Relations: seen /s", "Entities/Movers/Noticing", relSeenFamiliarityPerSec, 0.05f, 0.0f, 10.0f,
      "Familiarity (0-100) gained per second of seeing someone.", NULL),
    SET_FLOAT("relTalkFam", "Relations: talk fam /s", "Entities/Movers/Noticing", relTalkFamiliarityPerSec, 0.1f, 0.0f, 20.0f,
      "Familiarity gained per second of talking with someone.", NULL),
    SET_FLOAT("relTalkLike", "Relations: talk like /s", "Entities/Movers/Noticing", relTalkLikePerSec, 0.05f, 0.0f, 10.0f,
      "Like gained per second of talking, at mood +0.7 (scales with mood + 0.3: a grumpy talker likes the other less).", NULL),
    SET_BOOL("glances", "Glances", "Entities/Movers/Noticing", glancesEnabled,
      "Walking past someone it just noticed, a mover's face turns to them (always someone it knows, sometimes a stranger); someone it dislikes: it looks away."),
    SET_BOOL("greetings", "Greetings", "Entities/Movers/Noticing", greetingsEnabled,
      "Two who know each other meeting within 4 cells nod and smile (friends say hi first), once per encounter."),
    SET_BOOL("socialSeek", "Seek friends", "Entities/Movers/Noticing", socialSeek,
      "An idle wanderer that noticed someone it likes (like >= 20) sometimes walks over to them instead of a random spot."),
    SET_BOOL("socialAvoid", "Avoid the disliked", "Entities/Movers/Noticing", socialAvoid,
      "Walkers steer round someone they dislike (like <= -20) and wanderers don't pick a goal near them."),
    SET_BOOL("hideSmart", "Hide: smart", "Entities/Movers/Noticing", hideSmart,
      "Hide and seek: hiders pick a spot out of sight of the seeker's home, tucked in by walls, away from the others. Off: any spot in range."),
    SET_BOOL("personalSpace", "Personal space by relation", "Entities/Movers/Noticing", personalSpace,
      "How close two stand and pass depends on how they feel: friends talk and walk close and pass near each other, strangers keep a bit more room, someone disliked the most. Off: the same distance for everyone."),
    SET_BOOL("cover", "Cover: crouching hides", "Entities/Movers/Noticing", coverEnabled,
      "A crouching mover (a hider in its spot) behind low cover - a railing, bush, table, desk, sofa - can't be seen from the far side, unless you're within 2 cells. In a bush: from every side. The seeker goes to look behind cover. Off: crouching hides nothing."),
    SET_BOOL("followTrail", "Follow: the trail", "Entities/Movers/Noticing", followTrail,
      "Follow the leader: each follows the route the one ahead took. Off: straight at the one ahead (cuts corners)."),
    SET_BOOL("packTactics", "Pack: tactics", "Entities/Movers/Noticing", packTactics,
      "Pack hunt: one drives, one cuts the runner off where it's going, the others flank. Off: all straight at it."),
    SET_BOOL("packStealth", "Pack: only by sight", "Entities/Movers/Noticing", packStealth,
      "Pack hunt: the hunters only know where one of them last saw the runner; out of their sight it ducks behind cover (railing, bush, table) and they search. Lost 30 s: it got away. Off: they always know where it is."),
    SET_FLOAT("packSpeed", "Pack: speed", "Entities/Movers/Noticing", packSpeed, 0.05f, 0.5f, 3.0f,
      "Hunters' running pace, x walking speed.", NULL),
    SET_FLOAT("packRunnerSpeed", "Pack: runner speed", "Entities/Movers/Noticing", packRunnerSpeed, 0.05f, 0.5f, 3.0f,
      "The hunted runner's pace when fresh, x walking speed (worn out: slower).", NULL),
    SET_BOOL("fleeSmart", "Flee: smart", "Entities/Movers/Noticing", fleeSmart,
      "Fleeing (tag, later animals): run along a path to a good open spot away from the threat. Off: straight away from it."),
    SET_FLOAT("throwSpeed", "Throw: top speed", "Entities/Movers/Throwing", throwSpeed, 0.5f, 2.0f, 60.0f,
      "Launch speed (cells/s) of a full-strength throw of a 1 kg thing. Heavier things leave slower (1/sqrt kg), very light ones lose to the air.", NULL),
    SET_FLOAT("throwGravity", "Throw: gravity", "Entities/Movers/Throwing", throwGravity, 0.5f, 2.0f, 200.0f,
      "Cells/s^2 pulling thrown things down. Range on flat ground = speed^2 / gravity.", NULL),
    SET_FLOAT("throwBounce", "Throw: bounce", "Entities/Movers/Throwing", throwBounce, 0.01f, 0.0f, 0.95f,
      "Part of the speed straight off a wall or the ground a thrown thing keeps when it bounces.", NULL),
    SET_FLOAT("throwSpread", "Throw: spread", "Entities/Movers/Throwing", throwSpread, 0.05f, 0.0f, 5.0f,
      "How much a throw goes wrong (direction and strength, more far away). 0 = perfect.", NULL),
    SET_FLOAT("throwMaxWeight", "Throw: max weight (kg)", "Entities/Movers/Throwing", throwMaxWeight, 0.1f, 0.1f, 30.0f,
      "Heaviest unit a mover throws (two-handed things never).", NULL),
    SET_FLOAT("animalScareHours", "Throw: animal scared (h)", "Entities/Movers/Throwing", animalScareHours, 0.1f, 0.0f, 12.0f,
      "Game hours an animal hit by a thrown stone runs away from the thrower.", NULL),
    SET_FLOAT("animalDazeHours", "Throw: animal dazed (h)", "Entities/Movers/Throwing", animalDazeHours, 0.1f, 0.0f, 12.0f,
      "Game hours an animal hit by a thrown stone stands dazed (then it runs).", NULL),
    SET_FLOAT("animalFleeSpeed", "Animal flee speed", "Entities/Movers/Throwing", animalFleeSpeed, 0.05f, 0.5f, 6.0f,
      "Running pace of a fleeing grazer, x its walking speed. Above ~3.3 it outruns a person.", NULL),
    SET_BOOL("huntThrowStones", "Hunters throw stones", "Entities/Movers/Throwing", huntThrowStones,
      "Hunters fetch a stone close by and throw it at the animal from a distance; a hit dazes it."),
    SET_FLOAT("chaseSpeed", "Chase: speed", "Entities/Movers/Noticing", chaseSpeed, 0.05f, 0.5f, 3.0f,
      "Running pace of a chaser, x walking speed.", NULL),
    SET_FLOAT("fleeSpeed", "Flee: speed", "Entities/Movers/Noticing", fleeSpeed, 0.05f, 0.5f, 3.0f,
      "Running pace of someone fleeing, x walking speed.", NULL),
    SET_FLOAT("fleeRadius", "Flee: range (cells)", "Entities/Movers/Noticing", fleeRadius, 0.5f, 1.0f, 20.0f,
      "A chaser this close (and noticed) makes a player run.", NULL),
    SET_BOOL("politePassing", "Polite Passing", "Entities/Movers/Noticing", politePassing,
      "Someone noticed coming at you: drift aside early (away from their side, else to the right) and slow a little. Needs Noticing."),
    SET_FLOAT("passRadius", "Pass: start (cells)", "Entities/Movers/Noticing", passRadius, 0.1f, 1.0f, 8.0f,
      "How far ahead an oncoming mover makes you start giving way.", NULL),
    SET_FLOAT("passStrength", "Pass: sideways", "Entities/Movers/Noticing", passStrength, 0.05f, 0.0f, 2.0f,
      "Sideways drift at full weight, as a fraction of walking speed.", NULL),
    SET_FLOAT("passSlow", "Pass: slow down", "Entities/Movers/Noticing", passSlow, 0.05f, 0.0f, 0.9f,
      "Speed given up while passing at full weight (0 = none).", NULL),
    SET_BOOL("endlessMode", "Endless Mode", "Entities/Movers", endlessMoverMode,
      "Movers pick a new random goal when they arrive. Off: an idle mover stays where it is."),
    SET_BOOL("preferDiffZ", "Prefer Diff Z", "Entities/Movers", preferDifferentZ,
      "Endless movers prefer goals on a different z-level."),
    SET_FLOAT("wanderPause", "Wander Pause (s)", "Entities/Movers", moverWanderPause, 0.1f, 0.0f, 30.0f,
      "Seconds a wandering mover stands at its goal before picking the next (randomised +-50%). 0 = walks on at once.", NULL),
    SET_INT("wanderRadius", "Wander Radius", "Entities/Movers", moverWanderRadius, 4.0f, 0, 4096,
      "Spawned and endless movers pick goals within this many cells (0 = anywhere). Cross-map paths on big maps cost tens of ms each.", NULL),
    SET_BOOL("allowFall", "Allow Falling", "Entities/Movers", allowFallingFromAvoidance,
      "Avoidance may push movers into air (they fall)."),

    // --- Movers: needs (rule toggles; games set these on start) ---
    SET_BOOL("hunger", "Hunger", "Entities/Movers/Needs", hungerEnabled, "Movers get hungry and seek food."),
    SET_BOOL("energy", "Energy", "Entities/Movers/Needs", energyEnabled, "Movers get tired and seek rest."),
    SET_BOOL("bodyTemp", "Body Temp", "Entities/Movers/Needs", bodyTempEnabled, "Movers feel cold and heat."),
    SET_BOOL("thirst", "Thirst", "Entities/Movers/Needs", thirstEnabled, "Movers get thirsty and seek water."),
    SET_BOOL("bladder", "Bladder", "Entities/Movers/Needs", bladderEnabled, "Movers need a toilet."),
    SET_BOOL("mood", "Mood", "Entities/Movers/Needs", moodEnabled, "Movers have moods from needs and surroundings."),
    SET_BOOL("toolReqs", "Tool Reqs", "Entities/Movers/Needs", toolRequirementsEnabled,
      "Jobs need the right tool (e.g. an axe to chop)."),
    SET_FLOAT("foodCooling", "Food Cooling (GH)", "Entities/Movers/Needs", foodCoolingHalfLifeGH, 0.05f, 0.05f, 12.0f,
      "Game hours for hot food to lose half its heat over room temperature. Eaten at 40C or more = hot meal mood.", NULL),
    SET_BOOL("tempSpoil", "Rot Follows Temperature", "Entities/Movers/Needs", tempSpoilage,
      "Food rots twice as fast for every 10 C above 20 C, half as fast for every 10 C below; frozen it nearly stops. The town turns it on."),
    SET_FLOAT("fridgeSpoil", "Fridge Spoilage", "Entities/Movers/Needs", fridgeSpoilageFactor, 0.05f, 0.0f, 1.0f,
      "How fast food on a fridge spoils, as a share of the normal rate (0 = keeps forever, 1 = no fridge).", NULL),
    SET_INT("latrineDirt", "Latrine Dirt", "Entities/Movers/Needs", latrineDirtPerUse, 0.2f, 0, 255,
      "Floor dirt a pit latrine's cell gets each time it is used. Filthy from 80, cleaners come from 30.", NULL),
    SET_FLOAT("townArrivalGH", "Newcomer every (game hours)", "Town", townArrivalGH, 0.05f, 0.05f, 24.0f,
      "Town: while a home has a free bed, a newcomer arrives on the road at the map edge this often and walks to their new home.", NULL),
    SET_CHOICE("townTerrain", "Town terrain", "Town", townTerrain, townTerrainNames, 2,
      "Town: the ground it starts on. flat = flat grass with the main street (and starter homes); field = a flat field the town's size (soils from causes, mixed grass, trees, ponds) with nothing built: draw the street to the map edge, newcomers arrive there. Used when the town starts. Not saved.", NULL),
    SET_INT("townStarter", "Starter homes", "Town", townStarter, 0.2f, 0, 12,
      "Town: homes already standing on the main street when the game starts (0 = an empty street).", NULL),
    SET_INT("townGroceries", "Newcomer's groceries", "Town", townGroceries, 0.1f, 0, 10,
      "Town: loaves a newcomer brings for their pantry, so a new town doesn't starve before the first bake.", NULL),
    SET_INT("townBreadDays", "Days of bread", "Town", townBreadDays, 1.0f, 1, 10,
      "The bakeries bake up to this many days of what the town used lately (loaves eaten plus burgers), never more than Bread per home allows. Bread keeps 5 days.", NULL),
    SET_INT("townBreadPerHome", "Bread per home", "Town", townBreadPerHome, 0.1f, 1, 20,
      "Town: bakeries bake until the pantries hold this many loaves per home (a Do Until X bill).", NULL),
    SET_INT("townFlourTarget", "Flour in store", "Town", townFlourTarget, 0.5f, 4, 200,
      "Town: mills grind until this much flour is in stores (a Do Until X bill).", NULL),
    SET_FLOAT("townWeedRate", "Weed pace on farms", "Town", townWeedRate, 0.02f, 0.0f, 1.0f,
      "Town: weeds on town farms grow at this share of the normal pace (1 = like survival plots: heavy a day after weeding; 0.2 = about once a crop).", NULL),
    SET_INT("townStraw", "Straw per harvest", "Town", townStraw, 0.1f, 0, 10,
      "Town: straw a wheat harvest on a town farm leaves, for the farm's compost pile (9 straw -> 3 compost, +80 fertility a load; a harvest takes 20). It lies where the wheat dropped until the pile takes it; past two heaps' worth lying in the farm it is left on the stubble. 0 = none: fertility runs down.", NULL),
    SET_INT("townHayStraw", "Hay straw per harvest", "Town", townHayStraw, 0.1f, 0, 10,
      "Town: straw a wheat harvest on a town farm leaves for the pastures on top of the compost straw, while their hay stores have room. Haulers carry it to the hay stores, herders fill the trough from them: the herd's food in winter, when the grass hardly grows (a cow eats ~5 bites a day, a straw is 4). Spare compost straw goes there too (haulers take straw lying past what the pile keeps), so 0 still fills them, only slower.", NULL),
    SET_INT("townCheeseTarget", "Cheese on the shelf", "Town", townCheeseTarget, 1.0f, 0, 400,
      "Cheese a dairy makes up to: a wedge from each milk its worker brings from the pastures' cows (cows give milk for livestockMilkDays after a calf). Keeps two months.", NULL),
    SET_INT("townSmokedTarget", "Smoked meat", "Town", townSmokedTarget, 1.0f, 0, 400,
      "Smoked meat a butcher's smokehouse makes up to, from raw meat the stove won't get to (4 raw and 2 straw make 4). Keeps a month; the diner makes burgers from it when there is no fresh meat.", NULL),
    SET_FLOAT("townEatOut", "Eating out", "Town", townEatOut, 0.5f, 1.0f, 20.0f,
      "A diner's burger counts this many times nearer than it is in a hungry person's food search: people walk to the diner for a meal and eat at its tables, in company. 1 = the nearest food, as anywhere.", NULL),
    SET_INT("townBurgerTarget", "Burgers on the shelf", "Town", townBurgerTarget, 0.5f, 0, 200,
      "Town: diners make burgers (a loaf and a cooked meat each) until this many are in stores. Burgers keep two days on the diner's chilled shelf.", NULL),
    SET_FLOAT("sameMealFarther", "Fancy something else", "Entities/Movers/Needs", sameMealFarther, 0.1f, 1.0f, 5.0f,
      "Food a person ate the last two meals counts this many times farther in their food search: they take something else when there is something else. 1 = off. (The third meal of the same food running is a mood: 'Same food again'.)", NULL),
    SET_INT("townBeerTarget", "Beer in stores", "Town", townBeerTarget, 1.0f, 0, 200,
      "Town: a brewery's beer vat brews (6 empty bottles, 3 wheat and the tap's water: 12 h) until this many bottles of beer are in stores. People drink beer after dark.", NULL),
    SET_INT("townColaTarget", "Cola in stores", "Town", townColaTarget, 1.0f, 0, 200,
      "Town: a brewery's cola vat brews (6 empty bottles, 2 sugar beet and the tap's water: 4 h) until this many bottles of cola are in stores. People drink cola while it's light.", NULL),
    SET_INT("townBottleCrate", "Starter crate of bottles", "Town", townBottleCrate, 1.0f, 0, 60,
      "Town: empty glass bottles a new brewery starts with. They go round: drunk, set down, carried back to the rack, refilled.", NULL),
    SET_FLOAT("bottleBreak", "Bottles that break", "Town", bottleBreakRate, 0.01f, 0.0f, 1.0f,
      "Share of glass bottles (beer, cola) that break when drunk: no empty is left to bring back. 0.02 = one in fifty. A glass kiln blows new ones.", NULL),
    SET_INT("townBottleTarget", "Bottles in town", "Town", townBottleTarget, 1.0f, 0, 400,
      "Town: a glass kiln blows empty bottles (a glass and a fuel: 4 bottles) while the town has fewer than this many bottles, empty or full, per brewery. The rest of a brewery's starter crate first, then what breaks.", NULL),
    SET_INT("townGlassTarget", "Glass in stores", "Town", townGlassTarget, 1.0f, 0, 100,
      "Town: a glass kiln melts glass (3 sand and a fuel, 8 h) until this many are in stores, for its bottles.", NULL),
    SET_INT("townCharcoalTarget", "Charcoal in stores", "Town", townCharcoalTarget, 1.0f, 0, 200,
      "Town: a glass kiln burns peat to charcoal (a peat makes 3) until this many are in stores. It burns charcoal while there is any, peat after.", NULL),
    SET_INT("townPitStock", "Peat or sand in town", "Town", townPitStock, 1.0f, 0, 200,
      "Town: a peat or sand pit's digger mines its seam while the town holds fewer than this much peat (or sand), in the pits, at the kilns or lying about; haulers take it on to a glass kiln. With enough the digger works anywhere.", NULL),
    SET_INT("townLogStock", "Logs in town", "Town", townLogStock, 1.0f, 0, 200,
      "Town: a woodlot's forester fells its tallest grown pine (cut into logs where it stands, a sapling planted on the stump) while the town holds fewer logs than this, counting the logs in a tree already marked.", NULL),
    SET_FLOAT("townWoodlotGrowth", "Woodlot growth", "Town", townWoodlotGrowth, 1.0f, 1.0f, 100.0f,
      "Town: a woodlot's trees grow this many times the wild pace (a wild pine takes about two years; at 12 a woodlot's about a week, none in winter).", NULL),
    SET_INT("townPlankTarget", "Planks ahead", "Town", townPlankTarget, 1.0f, 0, 100,
      "Town: a woodshop saws logs into planks (a log makes 4) for the kegs and cups the town is short of, at most this many ahead.", NULL),
    SET_INT("townKegsPerBrewery", "Kegs in town", "Town", townKegsPerBrewery, 1.0f, 0, 60,
      "Town: a woodshop makes kegs (4 planks, 4 h) while the town has fewer than this many, empty or full, per brewery with keg vats (and a diner has a keg tap).", NULL),
    SET_INT("townCupsPerDiner", "Wooden cups in town", "Town", townCupsPerDiner, 1.0f, 0, 100,
      "Town: a woodshop carves wooden cups (a plank makes 4) while the town has fewer than this many, empty or full of draft, per diner with a keg tap. A keg pours into 8.", NULL),
    SET_INT("townFullKegTarget", "Full kegs at the brewery", "Town", townFullKegTarget, 1.0f, 0, 40,
      "Town: a brewery's keg vats fill kegs (beer: a keg and 4 wheat, 12 h; cola: a keg and 3 sugar beet, 4 h; 8 servings each) until this many of each drink are in stores.", NULL),
    SET_INT("townDraftRefill", "Draft on the shelf", "Town", townDraftRefill, 1.0f, 0, 10,
      "Town: a diner's keg tap pours a keg into 8 wooden cups when fewer than this many cups of that draft are on its shelf.", NULL),
    SET_FLOAT("cupWear", "Cups that wear out", "Town", cupWearRate, 0.01f, 0.0f, 1.0f,
      "Share of wooden cups that wear out when drunk from: no cup is left to bring back. 0.01 = one in a hundred. A woodshop carves new ones.", NULL),
    SET_FLOAT("kegWear", "Kegs that wear out", "Town", kegWearRate, 0.01f, 0.0f, 1.0f,
      "Share of kegs that wear out when a diner's tap empties them: no empty keg goes back to the brewery. 0.05 = one in twenty. A woodshop makes new ones.", NULL),
    SET_FLOAT("bottleTreatGap", "Hours between bottles", "Town", bottleTreatGapGH, 0.5f, 0.0f, 48.0f,
      "Town: a person takes a beer or cola at most once in this many game hours (a treat, not their water).", NULL),
    SET_INT("bottleWalk", "Walk to a bottle (cells)", "Town", bottleWalkCells, 1.0f, 0, 64,
      "Town: a thirsty person takes a beer or cola from a shelf within this many cells instead of the tap (at the diner they take one with a meal anyway).", NULL),
    SET_INT("townShoesTarget", "Shoes on the shelf", "Town", townShoesTarget, 1.0f, 0, 100,
      "Town: a tannery's cobbler makes shoes (a leather, two pairs) until this many pairs are in stores.", NULL),
    SET_FLOAT("shoeLife", "Shoe life (cells)", "Town", shoeLifeCells, 1000.0f, 1000.0f, 200000.0f,
      "Town: cells walked in a pair of shoes before they are worn through (see 'town list' for cells walked a day).", NULL),
    SET_FLOAT("shoesFetchBelow", "New shoes below", "Town", shoesFetchBelow, 0.05f, 0.0f, 1.0f,
      "Town: a free person whose shoes are below this fetches a new pair from a tannery's shelf. Under 15% they are worn (mood), at 0 barefoot.", NULL),
    SET_FLOAT("clothesLife", "Clothes life (days)", "Entities/Movers", clothesLifeDays, 1.0f, 0.0f, 400.0f,
      "Game days a flax tunic lasts worn every day; a grass tunic half that, a pocket jacket 1.5x, a leather vest 2x, a leather coat 2.5x. Worn through it is thrown out: nothing on (no warmth; in a town a moodlet). 0 = clothes never wear.", NULL),
    SET_FLOAT("clothesFetchBelow", "New clothes below", "Entities/Movers", clothesFetchBelow, 0.05f, 0.0f, 0.45f,
      "Clothes below this are replaced: in a town a free person fetches a piece from a tailor's rack, elsewhere a fresh piece lying about at least as warm. The worn one is thrown out. Under 15% they are threadbare (a town moodlet).", NULL),
    SET_INT("townClothesTarget", "Tunics on the rack", "Town", townClothesTarget, 1.0f, 0, 100,
      "Town: a tailor sews flax tunics (two linen each) until this many clothes are in stores.", NULL),
    SET_INT("townLinenTarget", "Linen woven ahead", "Town", townLinenTarget, 1.0f, 0, 100,
      "Town: a tailor's loom weaves linen (three flax fibre each) until this many are in stores.", NULL),
    SET_INT("townVestTarget", "Leather vests on the rack", "Town", townVestTarget, 1.0f, 0, 100,
      "Town: a tailor sews leather vests (two leather each, they last twice a tunic) until this many are in stores, only from leather the tannery's shoes don't need (its shelves at their target and a leather more). 0 = none.", NULL),
    SET_INT("townSandwichTarget", "Cheese sandwiches on the shelf", "Town", townSandwichTarget, 0.5f, 0, 200,
      "Town: diners make cheese sandwiches (a loaf and a dairy's cheese each) until this many are in stores, beside the burgers. 0 = none.", NULL),
    SET_INT("cowMeat", "Meat per cow", "Town", cowMeatYield, 1.0f, 1, 200,
      "Raw meat the butcher gets from a cow carcass (a grown cow or bull), and a hide. A burger takes one cooked meat; a town of 12 eats ~16 meals a day.", NULL),
    SET_INT("townMeatTarget", "Meat in store", "Town", townMeatTarget, 0.5f, 0, 200,
      "Town: while it has a butcher, the town culls a pasture past its keep (spare bulls first, then the oldest cow; never calves, cows with a calf, or under a bull and two cows) only while it holds less meat than this (raw and cooked; a cow carcass counts 8). The butcher's stove cooks until this much cooked meat. 0 = no culling.", NULL),
    SET_INT("townPastureCellsPerCow", "Pasture cells per cow", "Town", townPastureCellsPerCow, 0.1f, 10, 200,
      "Town: a new pasture starts with one head (a bull, then cows) per this many grass cells inside its railings, two at least. A cow needs about 40-50 cells to graze on by herself; fewer and the grass runs out.", NULL),
    SET_BOOL("townIrrigation", "Irrigated farms", "Town", townIrrigation,
      "Town: farm fields are kept wet (a stand-in for a well and watering). Off: rain only, and wheat grows at about a third of its pace."),
    SET_INT("townOpenHour", "Bakeries open (hour)", "Town", townOpenHour, 0.1f, 0, 23,
      "Town: bakeries, mills and farms open at this hour; their own workers work only while open. 0 to 24 (the default) = round the clock: people work whenever they are awake (with 7-17 the workers drifted into sleeping afternoons and stood at closed doors at night: bread 4 instead of 72 on day 5).", NULL),
    SET_INT("townCloseHour", "Bakeries close (hour)", "Town", townCloseHour, 0.1f, 0, 24,
      "Town: bakeries close at this hour (before the opening hour: open through midnight).", NULL),
    SET_INT("townFlourDelivery", "Flour delivery", "Town", townFlourDelivery, 0.2f, 0, 20,
      "Town: flour a bakery imports from outside town when it has run out (counted: a working grain chain keeps it near 0). 0 = never.", NULL),
    SET_INT("townWheatDelivery", "Wheat delivery", "Town", townWheatDelivery, 0.2f, 0, 20,
      "Town: wheat a mill imports from outside town when it has run out. 0 = never.", NULL),
    SET_BOOL("toiletsPlumbed", "Toilets Plumbed", "Entities/Movers/Needs", toiletsPlumbed,
      "The world has mains water: every toilet flushes. Off (survival, island): a toilet flushes only with a tap, sink or water pot within 3 cells."),
    SET_INT("toiletDryDirt", "Dry Toilet Dirt", "Entities/Movers/Needs", toiletDryDirtPerUse, 0.2f, 0, 255,
      "Floor dirt a toilet gets per use when it can't be flushed: no tap or sink, and no water item (a filled pot), within 3 cells.", NULL),
    SET_FLOAT("carryLimit", "Carry Limit (kg)", "Entities/Movers/Needs", carryLimitKg, 0.5f, 5.0f, 200.0f,
      "Most a mover carries in hands, pockets and on the back (the back counts half). Above it nothing more is picked up.", NULL),
    SET_INT("trashBinWalk", "Bin Walk (cells)", "Entities/Movers/Needs", trashBinWalkCells, 0.2f, 0, 64,
      "How far a mover walks to put a can or wrapper in a trash bin (Tidy: twice as far, Slob: 2). No bin with room that close: litter.", NULL),
    SET_INT("forageFar", "Forage Far (cells)", "Entities/Movers/Needs", forageFarCells, 1.0f, 0, 400,
      "A hungry mover with no food lying around looks for a ripe berry bush within ~48 cells of walking; none there: once more as far as this (only bushes it has seen). 48 or less: no second search.", NULL),
    SET_INT("bushBerries", "Bush Berries", "Entities/Movers/Needs", bushBerries, 0.1f, 1, 10,
      "Berries a ripe bush gives when picked (foraging or a harvest order). The rest lies by the bush for the next meal.", NULL),

    // --- Movers: avoidance ---
    SET_BOOL("avoidance", "Enabled", "Entities/Movers/Avoidance", useMoverAvoidance,
      "Movers steer around each other."),
    SET_BOOL("dirAvoid", "Directional", "Entities/Movers/Avoidance", useDirectionalAvoidance,
      "Filter avoidance by wall clearance."),
    SET_FLOAT("avoidOpen", "Open Strength", "Entities/Movers/Avoidance", avoidStrengthOpen, 0.01f, 0.0f, 2.0f,
      "Avoidance strength in open areas.", NULL),
    SET_FLOAT("avoidClosed", "Closed Strength", "Entities/Movers/Avoidance", avoidStrengthClosed, 0.01f, 0.0f, 2.0f,
      "Avoidance strength near walls.", NULL),

    // --- Movers: walls, passages, ladders ---
    SET_BOOL("wallRepulsion", "Repulsion", "Entities/Movers/Walls", useWallRepulsion,
      "Walls push movers away."),
    SET_FLOAT("wallRepStr", "Repel Strength", "Entities/Movers/Walls", wallRepulsionStrength, 0.01f, 0.0f, 2.0f,
      "Strength of the wall push.", NULL),
    SET_BOOL("wallSlide", "Sliding", "Entities/Movers/Walls", useWallSliding,
      "Movers slide along walls instead of stopping."),
    SET_BOOL("knotFix", "Knot Fix", "Entities/Movers/Walls", useKnotFix,
      "Movers count as arrived a bit farther from their goal, so crowds don't knot up there."),
    SET_BOOL("tunnelYield", "Tunnel Yielding", "Entities/Movers/Walls", useTunnelYielding,
      "Wait at 1-wide passages for oncoming movers."),
    SET_BOOL("yieldLetPass", "Yield: let them pass", "Entities/Movers/Walls", yieldLetPass,
      "Waiting at a narrow entrance: keep waiting until the one coming out has got past you, not just out of the passage (not in a crowd: 3+ others within 1.5 cells)."),
    SET_BOOL("singleFileLadders", "Single-file Ladders", "Entities/Movers/Walls", useSingleFileLadders,
      "One climber per ladder segment at a time."),
    SET_BOOL("ladderQueueCost", "Ladder Queue Cost", "Entities/Movers/Walls", useLadderQueueCost,
      "Routes see ladder queues as extra cost."),
    SET_FLOAT("ladderClimbSpeed", "Ladder Climb Speed", "Entities/Movers/Walls", ladderClimbSpeed, 0.01f, 0.1f, 1.0f,
      "Climbing speed vs walking (0.5 = twice as slow).", NULL),
    SET_FLOAT("doorOpenSeconds", "Door Open Time (s)", "Entities/Movers/Walls", doorOpenSeconds, 0.05f, 0.0f, 5.0f,
      "How long a mover stops at a closed door to open it. The door then stays open until someone closes it.", NULL),

    // --- Animals ---
    SET_BOOL("animalRespawn", "Respawn", "Entities/Animals", animalRespawnEnabled,
      "Animals respawn from map edges."),
    SET_INT("animalTargetPop", "Target Pop", "Entities/Animals", animalTargetPopulation, 1.0f, 1, 50,
      "Respawn keeps the animal count near this.", DescAnimalPop),
    SET_FLOAT("animalSpawnInterval", "Spawn Interval (GH)", "Entities/Animals", animalSpawnIntervalGH, 1.0f, 1.0f, 240.0f,
      "Game hours between spawn attempts.", DescAnimalSpawn),
    SET_FLOAT("livestockHungerHours", "Livestock: hunger (h)", "Entities/Animals", livestockHungerHours, 1.0f, 1.0f, 240.0f,
      "Game hours for a full tame animal (a cow) to become empty. It grazes to fill up again.", NULL),
    SET_FLOAT("livestockStarveHours", "Livestock: starves (h)", "Entities/Animals", livestockStarveHours, 1.0f, 1.0f, 480.0f,
      "Game hours a tame animal lives on an empty stomach before it dies (leaving a carcass).", NULL),
    SET_FLOAT("livestockBreedDays", "Livestock: young every (days)", "Entities/Animals", livestockBreedDays, 0.5f, 0.0f, 60.0f,
      "Game days between young for a fed grown-up with another of its kind close by. 0: no young.", NULL),
    SET_FLOAT("livestockBreedGrass", "Livestock: grass for young", "Entities/Animals", livestockBreedGrass, 5.0f, 0.0f, 500.0f,
      "Grass levels (short 1 .. taller 4) in sight within 8 cells a tame animal needs per head of its herd, one more included, before it has young. 0: grass doesn't matter.", NULL),
    SET_FLOAT("livestockMilkDays", "Livestock: gives milk (days)", "Entities/Animals", livestockMilkDays, 1.0f, 0.0f, 120.0f,
      "Game days a cow gives milk after it has a calf. 0: no milk.", NULL),
    SET_FLOAT("livestockUdderHours", "Livestock: udder fills (h)", "Entities/Animals", livestockUdderHours, 1.0f, 1.0f, 72.0f,
      "Game hours for a fed cow's udder to fill; then a worker with an empty clay pot milks it.", NULL),
    SET_FLOAT("livestockDungBites", "Livestock: bites per pat", "Entities/Animals", livestockDungBites, 1.0f, 0.0f, 100.0f,
      "Tame animals drop a pat of manure every this many bites (grass or hay) on average: a cow eats ~5 a day. Compostable: haulers gather it on a town pasture's dung heap, its muck heap beside it composts it for the farms. Not while plenty lies about (a town pasture: its dung heap's room and 4 more; elsewhere 4 within 6 cells). 0 = none.", NULL),
    SET_FLOAT("grazeRegrowHours", "Grazed grass regrows (h)", "Entities/Animals", grazeRegrowHours, 1.0f, 0.0f, 480.0f,
      "Game hours a grass level an animal ate takes to grow back (slower in winter, not on dry soil).", NULL),

    // --- Trains ---
    SET_BOOL("trainQueue", "Queue Line", "Entities/Trains", trainQueueEnabled,
      "Movers form a visible queue line at stations instead of spreading out."),
    SET_BOOL("trainFreight", "Freight", "Entities/Trains", trainFreight,
      "Trains carry loads between cargo stockpiles (a stockpile within 2 cells of a platform), to a stop whose cargo stockpile has a higher priority. Haulers that would ride with an item leave it at the boarding stop's cargo stockpile instead."),
    SET_BOOL("useTrainTransfers", "Transfers", "Entities/Trains", useTrainTransfers,
      "Trip choice may plan a change of line: ride one line, walk to another line's platform, ride on. Off = one line per trip (a mover may still change by chance after a ride)."),

    // --- 2-wide track (spike, widetrack.h; not saved) ---
    SET_FLOAT("wideCartSpeed", "Cart Speed", "Entities/Wide track", wideCartSpeed, 0.1f, 0.0f, 50.0f,
      "2-wide carts: cells per second along the track.", NULL),
    SET_INT("wideCurveRadius", "Curve Radius", "Entities/Wide track", wideCurveRadius, 1.0f, 1, 16,
      "Radius (cells, centre line) of the 90-degree curves laid from now on. 1 = a tight corner that fills one 2x2 block (one 16x16 tile).", NULL),
    SET_FLOAT("wideCarLength", "Car Length", "Entities/Wide track", wideCarLength, 0.1f, 1.0f, 8.0f,
      "2-wide car body length in cells.", NULL),
    SET_FLOAT("wideCarWidth", "Car Width", "Entities/Wide track", wideCarWidth, 0.1f, 1.0f, 3.0f,
      "2-wide car body width in cells (2 = exactly the track).", NULL),
    SET_FLOAT("wideCarBogies", "Bogie Spacing", "Entities/Wide track", wideCarBogies, 0.1f, 0.0f, 8.0f,
      "Cells between a car's two bogies on the track. The body is the chord between them: on a curve its middle cuts inside, its ends swing outside. 0 = the body follows the track's direction at its centre.", NULL),
    SET_FLOAT("wideCarGap", "Coupling Gap", "Entities/Wide track", wideCarGap, 0.1f, 0.0f, 3.0f,
      "Cells of track between two coupled cars. 3-long cars on radius 4-6 curves need about 1 (their inner corners meet on a curve); 0.5 is enough from radius 8.", NULL),
    SET_BOOL("wideTrackEnvelope", "Show Envelope", "Entities/Wide track", wideTrackEnvelope,
      "Mark the cells a car sweeps outside the 2-wide track: red = the body covers the cell's centre (real overhang on curves), orange = only a corner clips it."),
    SET_BOOL("wideRideChoice", "Movers Choose Carts", "Entities/Wide track", wideRideChoice,
      "A mover takes a 2-wide cart when walking to a stop, waiting, riding and walking on beats walking its path by 10%. Off = only ordered rides (widetrack ride)."),
    SET_BOOL("wideRideJobs", "Workers Ride Carts", "Entities/Wide track", wideRideJobs,
      "With Movers Choose Carts on: a mover on a job takes a 2-wide cart the same way on any walk of the job (a hauler rides with its load). Its job waits while it waits and rides."),
    SET_BOOL("wideRideNeeds", "Needs Ride Carts", "Entities/Wide track", wideRideNeeds,
      "With Movers Choose Carts on: a mover walking to food, drink, a bed, a toilet or warmth takes a 2-wide cart the same way. The need waits while it waits and rides."),

    // --- Elevators ---
    SET_FLOAT("elevatorSpeed", "Speed (levels/s)", "Entities/Elevators", elevatorSpeed, 0.1f, 0.2f, 10.0f,
      "Elevator car speed in levels per second (at dayLength 60, like trains).", NULL),
    SET_INT("elevatorCapacity", "Capacity", "Entities/Elevators", elevatorCapacity, 1.0f, 1, ELEVATOR_MAX_RIDERS,
      "Movers one car carries at a time; the others wait for its next trip.", NULL),
    SET_FLOAT("elevatorDoorTime", "Door Time (s)", "Entities/Elevators", elevatorDoorTime, 0.1f, 0.2f, 10.0f,
      "Seconds the doors stay open at a stop (at dayLength 60).", NULL),
    SET_BOOL("elevatorDirectionalPickup", "Sweep Pickup", "Entities/Elevators", elevatorDirectionalPickup,
      "An empty car on its way to calls further on picks up only people going its way; the others ride on its way back. Off: it stops for anyone and turns round, and the calls further on wait."),
    SET_FLOAT_HOOK("stairsClimbSpeed", "Stairs Speed", "Entities/Elevators", stairsClimbSpeed, 0.05f, 0.1f, 1.0f,
      "Climbing speed on built ramps (stairs; not natural slopes) vs walking; down is a bit quicker. Ladders stay slower (ladderClimbSpeed). Rebuilds the pathfinder graph.", NULL, RebuildGraphForStairs),
    SET_FLOAT_HOOK("stairsEffort", "Stairs Effort (cells)", "Entities/Elevators", stairsEffort, 0.5f, 0.0f, 40.0f,
      "Route cost of a level up a built ramp (stairs) on top of its time, in cells of walking (down: half): movers take the elevator for long trips. Natural slopes: none. Rebuilds the pathfinder graph.", NULL, RebuildGraphForStairs),
    SET_BOOL("elevatorWaitCost", "Wait Cost", "Entities/Elevators", useElevatorWaitCost,
      "Routes count the expected wait for the car (doors, the car coming, the line ahead): with stairs nearby, movers take them when the elevator is busy. Waiting movers re-plan after a while."),

    // --- Belts ---
    SET_FLOAT("beltSpeed", "Speed (cells/s)", "Entities/Belts", beltSpeed, 0.1f, 0.1f, 20.0f,
      "Conveyor belt speed in cells per second (at dayLength 60, like trains). One item per cell.", NULL),
    SET_FLOAT("beltLiftFactor", "Lift speed (x belt)", "Entities/Belts", beltLiftFactor, 0.05f, 0.05f, 2.0f,
      "A lift (belt going up a level) moves at this fraction of the belt speed: lifting is slow.", NULL),
    SET_FLOAT("beltChuteFactor", "Chute speed (x belt)", "Entities/Belts", beltChuteFactor, 0.1f, 0.5f, 10.0f,
      "A chute (belt going down a level) moves at this multiple of the belt speed: things fall quickly.", NULL),

    // --- Lighting ---
    SET_BOOL_HOOK("lighting", "Enabled", "Rendering & Debug/Lighting", lightingEnabled,
      "Master toggle for lighting. When off, all tiles render at full brightness (no light/dark cycle).", RelightAll),
    SET_FLOAT("pumpRate", "Pump Rate (units/s)", "Simulation/Water", pumpUnitsPerSecond, 0.1f, 0.1f, 30.0f,
      "Water units a worked pump lifts per game second (from the cell below it to the cell beside it, one level up).", NULL),
    SET_FLOAT("pumpWorkHours", "Pump Work (GH)", "Simulation/Water", pumpWorkHours, 0.05f, 0.1f, 8.0f,
      "How long one 'work the pump' order lasts, in game hours.", NULL),
    SET_FLOAT("grassContrast", "Grass contrast", "Rendering & Debug", grassContrast, 0.01f, 0.0f, 1.0f,
      "How much grass blades stand out: below 1 grass gets a muted green ground and the blades fade toward it, so the ground stays quiet and movers, items and buildings stand out. 1 = bright blades on bare dirt (the old look).", NULL),
    SET_BOOL("soilView", "Soil view", "Rendering & Debug", soilView,
      "Colour the ground by its soil mix (soil_mix.h): sand pale yellow, loam brown, silt grey-beige, clay red, peat dark, gravel grey. Only worlds that set mixes (field with fieldSoils causes) show the finer mixes."),
    SET_BOOL("pipeOverlay", "Pipe overlay", "Rendering & Debug", pipeOverlay,
      "Draw pipes under constructed floors too (pipes on bare ground always show)."),
    SET_BOOL("linksOverlay", "Links overlay", "Rendering & Debug", linksOverlay,
      "Draw every lever / plate link as a line to its door or valve (mechanisms.h). Off: only the links of the mechanism under the mouse."),
    SET_INT("plateWeight", "Pressure plate weight", "World/Mechanisms", plateWeight, 0.1f, 1, 50,
      "Weight that holds a pressure plate down: a mover or an animal counts 1, an item its stack.", NULL),
    SET_BOOL("effects", "Blast & dust effects", "Rendering & Debug", effectsEnabled,
      "Dithered fireballs, flashes, dust, flying chunks and fuse sparks (core/effects.c, drawn by render/effects_draw.c). Off: none are made."),
    SET_BOOL("shaderEffects", "Shader Effects", "Rendering & Debug/Lighting", shaderEffects,
      "Experiment: water ripples and fire flicker drawn by the world batch's shader (render/world_batch.c). Off = the reference look."),
    SET_BOOL("forceDaylight", "Force Daylight", "Rendering & Debug/Lighting", forceDaylight,
      "Override sky color to full white. Useful for building at night without waiting for day."),
    SET_BOOL_HOOK("skyLight", "Sky Light", "Rendering & Debug/Lighting", skyLightEnabled,
      "Compute sky light from open columns. Sky light follows time-of-day sky color.", RelightAll),
    SET_BOOL_HOOK("blockLight", "Block Light", "Rendering & Debug/Lighting", blockLightEnabled,
      "Compute light from placed sources (torches). Colored flood fill through open cells.", RelightAll),
    SET_INT("lightAmbientR", "Red", "Rendering & Debug/Lighting/Ambient", lightAmbientR, 1.0f, 0, 255,
      "Minimum red component. Prevents completely black tiles.", NULL),
    SET_INT("lightAmbientG", "Green", "Rendering & Debug/Lighting/Ambient", lightAmbientG, 1.0f, 0, 255,
      "Minimum green component. Prevents completely black tiles.", NULL),
    SET_INT("lightAmbientB", "Blue", "Rendering & Debug/Lighting/Ambient", lightAmbientB, 1.0f, 0, 255,
      "Minimum blue component. Slightly higher default gives a cool moonlight feel in darkness.", NULL),
    SET_INT("torchIntensity", "Intensity", "Rendering & Debug/Lighting/Torch", lightDefaultIntensity, 1.0f, 1, 15,
      "Propagation radius for new torches.", DescTorchIntensity),
    SET_INT("torchR", "R", "Rendering & Debug/Lighting/Torch", lightDefaultR, 1.0f, 0, 255, "Red component of new torches.", NULL),
    SET_INT("torchG", "G", "Rendering & Debug/Lighting/Torch", lightDefaultG, 1.0f, 0, 255, "Green component of new torches.", NULL),
    SET_INT("torchB", "B", "Rendering & Debug/Lighting/Torch", lightDefaultB, 1.0f, 0, 255, "Blue component of new torches.", NULL),

    // --- Debug view toggles ---
    SET_BOOL("movers", "Show Movers", "Rendering & Debug/Debug/Rendering", showMovers, "Draw movers."),
    SET_INT("smokeOverPeople", "Smoke Over People", "Rendering & Debug/Debug/Rendering", smokeOverPeople, 2.0f, 0, 255,
      "Smoke and steam on a mover's or animal's level are drawn over it, as thick as the gas there but at most this (alpha; 0 = people always clear, 255 = thick smoke hides them).", NULL),
    SET_BOOL("workMotions", "Work motions", "Rendering & Debug/Debug/Rendering", workMotions,
      "Working movers move with their work: a pick or axe swings, a saw strokes, a pot is stirred, a picker bends down. Off: they stand still."),
    SET_BOOL("workSquash", "Work squash", "Rendering & Debug/Debug/Rendering", workSquash,
      "Working movers squash and stretch with their work (on the hit, bending down). Off: little hops instead."),
    SET_BOOL("moverFaces", "Mover Faces", "Rendering & Debug/Debug/Rendering", moverFaces,
      "Movers look where they walk (front when standing) and their mouth shows mood; eyes shut asleep. Off: the old front-facing grin."),
    SET_BOOL("pixelPerfect", "Pixel Perfect", "Rendering & Debug/Debug/Rendering", usePixelPerfectMovers,
      "Snap mover sprites to whole pixels."),
    SET_BOOL("items", "Show Items", "Rendering & Debug/Debug/Rendering", showItems, "Draw items."),
    SET_BOOL("cullDrawing", "Cull Drawing", "Rendering & Debug/Debug/Rendering", cullDrawing,
      "Only draw what is on screen."),
    SET_BOOL("cursorDebug", "Cursor Debug", "Rendering & Debug/Debug/Rendering", showCursorDebug,
      "Highlight the cell under the cursor."),
    SET_BOOL("graph", "Show Graph", "Rendering & Debug/Debug/Pathfinding", showGraph, "Draw the HPA* graph."),
    SET_BOOL("entrances", "Show Entrances", "Rendering & Debug/Debug/Pathfinding", showEntrances,
      "Draw HPA* chunk entrances."),
    SET_BOOL("chunks", "Show Chunks", "Rendering & Debug/Debug/Pathfinding", showChunkBoundaries,
      "Draw chunk boundaries."),
    SET_BOOL("paths", "Show Paths", "Rendering & Debug/Debug/Pathfinding", showMoverPaths, "Draw mover paths."),
    SET_BOOL("jobs", "Show Job Lines", "Rendering & Debug/Debug/Pathfinding", showJobLines,
      "Draw lines from movers to their job targets."),
    SET_BOOL("neighbors", "Show Neighbors", "Rendering & Debug/Debug/Mover Diagnostics", showNeighborCounts,
      "Debug overlay: each mover's neighbor count."),
    SET_BOOL("openArea", "Show Open Area", "Rendering & Debug/Debug/Mover Diagnostics", showOpenArea,
      "Debug overlay for open-area detection."),
    SET_BOOL("knots", "Show Knots", "Rendering & Debug/Debug/Mover Diagnostics", showKnotDetection,
      "Debug overlay for knot detection."),
    SET_BOOL("stuck", "Show Stuck", "Rendering & Debug/Debug/Mover Diagnostics", showStuckDetection,
      "Debug overlay for stuck detection."),
    SET_BOOL("simSources", "Sim Sources", "Rendering & Debug/Debug/Overlays", showSimSources,
      "Mark simulation source cells on the current z-level."),
    SET_BOOL("tempOverlay", "Temperature", "Rendering & Debug/Debug/Overlays", showTemperatureOverlay,
      "Color cells by temperature."),
    SET_BOOL("waterFlecks", "Water Flecks", "Rendering & Debug/Debug/Rendering", waterFlecks,
      "Light flecks slide along flowing water, the way the current runs (still water gets none). Off by default for now."),
    SET_BOOL("flowOverlay", "Water Flow", "Rendering & Debug/Debug/Overlays", showWaterFlow,
      "Arrows showing which way water has been moving (the current) on the current z-level and the one below. Zoomed out, an arrow sums a block of cells."),
};
#undef SET_BOOL
#undef SET_BOOL_HOOK
#undef SET_CHOICE
#undef SET_INT
#undef SET_FLOAT
#undef SET_FLOAT_HOOK
#undef SET_BALANCE
#define SETTING_COUNT ((int)(sizeof(settings) / sizeof(settings[0])))

int SettingCount(void) { return SETTING_COUNT; }

const Setting* SettingAt(int index) {
    return (index >= 0 && index < SETTING_COUNT) ? &settings[index] : NULL;
}

const Setting* SettingFind(const char* name) {
    for (int i = 0; i < SETTING_COUNT; i++)
        if (strcasecmp(settings[i].name, name) == 0) return &settings[i];
    return NULL;
}

const char* SettingTooltip(const Setting* s) {
    return s->describe ? s->describe() : s->help;
}

float SettingValue(const Setting* s) {
    switch (s->type) {
        case SETTING_BOOL:  return *(bool*)s->ptr ? 1.0f : 0.0f;
        case SETTING_INT:
        case SETTING_CHOICE: return (float)*(int*)s->ptr;
        case SETTING_FLOAT: return *(float*)s->ptr;
    }
    return 0.0f;
}

void Settings_RegisterConsoleVars(void) {
    for (int i = 0; i < SETTING_COUNT; i++) {
        const Setting* s = &settings[i];
        // A choice is an int index for the console (range 0..optionCount-1)
        CVarType t = s->type == SETTING_BOOL ? CVAR_BOOL : s->type == SETTING_FLOAT ? CVAR_FLOAT : CVAR_INT;
        Console_RegisterVarEx(s->name, s->ptr, t, s->min, s->max, s->help, s->onChange);
    }
}

void Settings_WarnOutOfRange(void) {
    // A default outside its own range gets clamped the first time anyone touches the
    // slider or uses --set (fire and heat intervals were, by 1.25-2.5x)
    for (int i = 0; i < SETTING_COUNT; i++) {
        const Setting* s = &settings[i];
        if ((s->type == SETTING_FLOAT || s->type == SETTING_INT) &&
            (SettingValue(s) < s->min || SettingValue(s) > s->max))
            TraceLog(LOG_WARNING, "setting %s: default %g is outside its range %g..%g",
                     s->name, SettingValue(s), s->min, s->max);
    }
}
