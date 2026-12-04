#ifndef ACTION_REGISTRY_H
#define ACTION_REGISTRY_H

#include "input_mode.h"
#include "../game_state.h"  // For raylib KEY_A

// Where a tool sits in the one bottom bar (docs/todo/ui-redesign.md "Plan 2026-11-30"):
// a tab says what a tool is (make a structure, place an object, give an order); the game
// decides how it happens (now, by order, bought). A tab, a group in it, and whether it is a dev tool (shown with the dev UI on, or when a
// game lists it). ActionPlace() works it out: most tools follow from their mode / submode,
// a Draw tool with a Work twin sits where its twin does, a kind (parentAction) where its
// category does; only the exceptions set .tab / .group / .devOnly in the registry.
typedef enum {
    TOOLTAB_NONE,
    TOOLTAB_BUILD,      // structure: walls, floors, doors, ladders, belts, pipes; zones; transport, town
    TOOLTAB_OBJECTS,  // objects: furniture and workshops (bought in dollhouse, built in survival)
    TOOLTAB_ORDERS,      // orders: dig, chop, gather, harvest, clean, doors, explore, hunt
    TOOLTAB_PEOPLE,     // who: people and animals (the faces, the roster)
    TOOLTAB_DEV,         // the sandbox tools and soil: water, fire, sculpt, ... (dev UI only)
    TOOLTAB_COUNT
} ToolTab;

typedef struct {
    ToolTab tab;
    const char* group;      // "Structure", "Workshops", ...; NULL = straight in the tab ("Other")
    InputAction category;   // the category tool it is a kind of (Workshops > Fire pit), else ACTION_NONE
    bool devOnly;
} ToolPlace;

// Metadata for each InputAction
typedef struct {
    InputAction action;
    const char* name;           // Uppercase name for display (e.g., "WALL")
    const char* barDisplayText; // Mixed case for bar button (e.g., "Wall", "cHannel", "dig Ramp")
    char barKey;                // Key to activate this action (0 if none)
    int barUnderlinePos;        // Position in barDisplayText to underline (-1 if none)
    InputMode requiredMode;     // Mode this action belongs to
    WorkSubMode requiredSubMode; // Submode required (SUBMODE_NONE if mode-level action)
    InputAction parentAction;   // ACTION_NONE for top-level, or parent category action
    bool canDrag;               // Can be executed with drag
    bool canErase;              // Right-click erases (for draw actions)
    // Mouse hints shown after the tool's option in the bar ("L-drag place", "R-drag erase",
    // "+Shift=source"). NULL: "L-drag designate" / "R-drag cancel" from canDrag / canErase.
    const char* hints[4];
    // The same tool done the other way (docs/todo/ui/find-palette.md step 3): a Draw tool
    // (now: the developer's instant cheat) and its Work tool (order: a designation or blueprint
    // the workers carry out) point at each other. I flips the current tool between them.
    InputAction twin;
    // Place in the bottom bar, only where ActionPlace() can't work it out (see ToolPlace)
    ToolTab tab;
    const char* group;
    bool devOnly;
} ActionDef;

// A tool's option (docs/todo/ui/find-palette.md "Data tidying" step 2): what the tool can be
// set to (draw material, recipe, ramp / belt direction, brush size, torch colour, crop, tree).
// The option bar and the keys that change it are both made from this (input_mode.c, input.c),
// and a palette can show it as a chooser or child rows. Options are indexed by action next to
// the tool handlers in input.c (their state lives there): GetActionOption.
typedef enum {
    OPT_NUMBERED,   // keys 1..count, bar "1:Stone 2:Wood ..." (count <= 9)
    OPT_CYCLE,      // one key steps through, bar "Recipe: Wood wall" (cycleKey)
    OPT_KEYED,      // a key per choice (keys / altKeys), bar shows each choice, or keysHint
} ActionOptionStyle;

#define ACTION_OPTION_MAX_KEYED 8
typedef struct ActionOption {
    const char* label;                 // "Recipe", "Dir", "Tree"
    ActionOptionStyle style;
    int ctx;                           // passed to the callbacks (e.g. the recipe category)
    int  (*count)(int ctx);
    const char* (*nameAt)(int ctx, int i);
    int  (*get)(int ctx);              // index of the current choice
    void (*set)(int ctx, int i);       // choose (and say so, if the tool did before)
    int cycleKey;                      // OPT_CYCLE
    int keys[ACTION_OPTION_MAX_KEYED];     // OPT_KEYED: key per choice
    int altKeys[ACTION_OPTION_MAX_KEYED];  // OPT_KEYED: second key per choice (HJKL), 0 = none
    const char* keysHint;              // OPT_KEYED: show "Label: name" + this instead of every choice
    int  (*recipeAt)(int ctx, int i);  // recipe options: the CONSTRUCTION_* of choice i (games list recipes)
    void (*materialAt)(int ctx, int i, int* mat, int* item);   // material options: what choice i is made of (bar swatch)
} ActionOption;

const ActionOption* GetActionOption(InputAction action);   // NULL = the tool has none (input.c)

extern const ActionDef ACTION_REGISTRY[];
extern const int ACTION_REGISTRY_COUNT;

// Lookup helper
const ActionDef* GetActionDef(InputAction action);

ToolPlace ActionPlace(InputAction action);
const char* ToolTabName(ToolTab tab);   // "Build", "Objects", "Orders", "People", "Dev"

// Keys in the bottom bar: a letter per tab (b o r p d; again = next group) and per tool in its
// group: the first letter of its label that no tab, no other tool before it in the group and no
// always-on key (e queue, f follow, i now/order) has, else any free letter; none once all 26 are
// used (only a group of more than 18 tools). Fixed per tool, the same in every game.
char ToolTabKey(ToolTab tab);
void ToolBarLabel(const char* text, char* out, int size);   // "cHannel" -> "channel", "remove ramp(Z)" -> "remove ramp"
// Whether a tool can be done now as well as by order (the dev UI's now/order switch): a Draw/Work
// twin, or an order tool whose orders FinishDesignationNow / FinishBlueprintNow can finish at once
bool ActionHasHow(InputAction action);
bool IsBarTool(const ActionDef* d);   // listed in the bar: not the now side of a pair, not a category
int ToolsInGroup(ToolTab tab, const char* group, InputAction* out, int maxOut);   // registry order
void AssignToolKeys(const char* const* labels, int n, char* keys);   // keys[i] = 'a'..'z' or 0
char ToolKey(InputAction action);   // its key in its group (0 = none)
int ToolTabGroups(ToolTab tab, const char** out, int maxOut);   // its groups in the bar's order (NULL = "Other")

// Convert barKey char to raylib KEY_* constant
static inline int KeyFromChar(char c) {
    if (c >= 'a' && c <= 'z') return KEY_A + (c - 'a');
    return 0;
}

// Get all actions matching a mode/submode/parent combination
// Returns count, fills output array with pointers to matching ActionDefs
int GetActionsForContext(InputMode mode, WorkSubMode subMode, InputAction parent,
                         const ActionDef** out, int maxOut);

#endif // ACTION_REGISTRY_H
