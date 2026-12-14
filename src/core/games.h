// games.h - The games this engine hosts: one table, one row per game.
//
// A game is what the player picks: it builds its own world and sets its own rules
// (which needs are on, death rules via gameMode, speed, day length, intro).
// Scenarios (scenarios.h) are dev/test setups; games are player-facing.
//
// Started from the play HUD, the dev UI, the console ("game <name>"), or the CLI
// (--game <name>, also headless).
//
// The dev UI (TAB) is an overlay on top of any game: opening it does not change
// the game or its rules.
//
// Adding one: write a start function in games.c and add a row to the table there.
// The start function must set every rule toggle it relies on; it may not assume
// what the previous game left behind.
#ifndef GAMES_H
#define GAMES_H

#include <stdbool.h>

// What the play HUD knows about the world when deciding which tools to show.
// Filled once per frame by GameToolContextNow().
typedef struct {
    bool hasItems, hasGrass, hasLeaves, hasRocks, hasPlanks, hasSticks, hasClay, hasGunpowder, hasLogs;
} GameToolContext;

// The play HUD's tabs (bottom left): what things are, not which mode makes them.
typedef enum {
    HUD_TAB_BUILD,      // (the bottom bar now places tools by ActionPlace, action_registry.h)
    HUD_TAB_NATURE,     // terrain, plants, gathering
    HUD_TAB_CREATURES,  // movers and animals (the roster)
    HUD_TAB_COUNT
} HudTab;

// A tool button in a game's play HUD (shown when the dev UI is off).
typedef struct {
    HudTab tab;                                // which tab it sits in
    const char* label;                         // button text, e.g. "Knap Stone"
    int action;                                // InputAction it selects
    int recipe;                                // construction recipe the tool selects (CONSTRUCTION_*), else -1
    bool (*available)(const GameToolContext*); // NULL = always shown; else progressive unlock
} GameTool;

typedef struct {
    const char* name;          // CLI/console name, e.g. "survival"
    const char* label;         // button text, e.g. "Survival"
    const char* description;   // one line, shown in lists and tooltips
    void (*start)(void);       // builds the world and sets the rules
    bool devUI;                // dev overlay open when the game starts
    bool buildNow;             // dev build tools default to now (instant) or order (input_mode.h)
    const GameTool* tools;     // play HUD tool buttons, in order
    int toolCount;
    // With the dev UI off: true = every tool that isn't a dev tool (ToolPlace.devOnly,
    // action_registry.h) plus the listed ones; false = only the listed tools
    bool allTools;
    // With a person selected, a left click on a thing opens what that person can do with it
    // (src/ui/object_menu.h): sleep in this bed, eat that bread. Off: the click selects as usual
    bool objectMenu;
} GameDef;

int GameCount(void);
const GameDef* GameAt(int index);
const GameDef* GameFind(const char* name);   // case-insensitive, NULL if unknown
const char** GameNames(void);                // GameCount() names, for autocomplete
const GameDef* GameCurrent(void);            // last game started, or NULL
// The game whose tools/HUD apply now: the last one started, or (after loading a
// save or at startup) the one matching gameMode.
const GameDef* GameActive(void);
// After a load: the saved game's screen too (dev overlay on or off, build "how"), as starting it
// does. A save without a game name (before v115, scenarios) keeps the screen as it is.
void GameAfterLoad(void);
GameToolContext GameToolContextNow(void);   // scans items once
// What the game does with a tool when the dev UI is off (with it on every tool is offered:
// it is the cheat overlay). recipe: a CONSTRUCTION_* the tool would build, -1 = the tool at
// all. LOCKED = listed, not yet available: shown greyed, *needs says what's missing.
typedef enum { TOOL_HIDDEN, TOOL_LOCKED, TOOL_OFFERED } GameToolState;
GameToolState GameToolStateOf(const GameDef* game, int action, int recipe, const GameToolContext* ctx, const char** needs);
bool GameOffersAction(const GameDef* game, int action, const GameToolContext* ctx);   // OFFERED

// Start a game by name. Returns false (and prints the known names) if unknown.
bool StartGame(const char* name);
void GamePrintList(void);                    // names + descriptions to stdout

#endif
