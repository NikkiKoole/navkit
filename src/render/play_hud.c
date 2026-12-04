// play_hud.c - The tool column (dev UI on or off), its flyouts, the choices column, the faces
// and the view strip. Placed with the dock layer (src/ui/dock.h).
//
// docs/todo/ui-redesign.md "Plan 2026-12-04". Bottom left: the tool column, one icon per group of
// the tool tree (build / objects / orders / dev), people last. Click an icon: the group's tools
// open in a flyout right of it. While a tool is in hand, its choices (materials, recipes, ...)
// stand in a column right of the tool column, its mouse hints after that along the bottom.
//
//   [#]  [wall ]          wall
//   [.]  [floor]   or     [#][=]
//   ---  [door ]          [.][|]    l-drag place - r-drag erase - esc back
//   [:)]
//
// The tree is the action registry's (ActionPlace: tab, group, dev flag). A game offers the
// tools its GameDef says (GameToolStateOf); with the dev UI on every tool shows (cheat overlay)
// plus the Dev groups. A group holding one tool with a recipe option (Furniture) lists the
// recipes as its tools. People is the roster: movers (click: select + follow) and animals.
//
// The face strip, top centre (up to HUD_MAX_FACES people, HUD_FACES_ROW per row, each row
// centred): each face with a line in the colour of why it
// does what it does now (plan.h: own need / you asked / work / own idea), a dot when a need
// isn't fine, a yellow frame when selected, red when drafted; hover: name, now, needs. A group
// of more than HUD_MAX_FACES has no faces, only the names in the People flyout.
#include "../core/describe.h"
#include "../entities/town.h"
#include "play_hud.h"
#include "../game_state.h"
#include "../core/games.h"
#include "../core/selection.h"
#include "../core/input_mode.h"
#include "../entities/mover.h"
#include "../entities/namegen.h"
#include "../entities/animals.h"
#include "../entities/belts.h"
#include "../entities/plan.h"
#include "../core/action_registry.h"
#include "../ui/dock.h"
#include "../ui/commands.h"   // the speed bar runs "speed ..." lines
#include <ctype.h>
#include <string.h>
#include <strings.h>

Color DescToneColor(DescTone tone);   // tooltips.c
void DrawMoverFaceIcon(int i, Rectangle dest);   // rendering.c
bool BarToolSprite(InputAction a, int recipe, int* sprite, Color* tint);   // rendering.c
bool BarChoiceSprite(const ActionOption* o, int i, int* sprite, Color* tint);   // rendering.c
#define HUD_ICON     24   // a tool's sprite before its label (8x8 at 3x)

#define HUD_MARGIN   10
#define HUD_BUTTON_H 28
#define HUD_GAP      4
#define HUD_FONT     16
#define HUD_PAD      9
#define HUD_TEXT_DY  (-2)   // the UI font draws low in its box: lift the text a little
#define HUD_MAX_ROSTER 40
#define HUD_MAX_ANIMALS 12   // wild herds can be big: show the first few
#define HUD_FACES_ROW   16   // faces per row of the face strip
#define HUD_MAX_FACES   32   // more people than this (two full rows): names in People instead of faces
#define HUD_FACE        36   // a face tile
#define HUD_FACE_GAP    4

static int openTab = -1;              // ToolTab, or -1 when all tabs are closed
static const char* openGroup = NULL;  // the open tab's group (a registry group string, NULL = "Other")
static bool openGroupSet = false;     // false: the tab's first group

static void FocusAnimal(int idx) {
    Select(SEL_ANIMAL, idx);
    followMoverIdx = -1;
    currentViewZ = (int)animals[idx].z;
    offset.x = GetScreenWidth() / 2.0f - animals[idx].x * zoom;
    offset.y = GetScreenHeight() / 2.0f - animals[idx].y * zoom;
}

// How bad a need tone is (0 = fine): the face's dot shows the worst
static int NeedSeverity(DescTone t) {
    switch (t) {
        case DESC_BAD: case DESC_COLD: return 3;
        case DESC_WARN: case DESC_SOFT_BAD: return 2;
        case DESC_MILD: return 1;
        default: return 0;
    }
}

static void FocusMover(int idx);

// One face tile at r: face, plan colour line, need dot, frame; hover tooltip, click focuses
static void FaceTile(int i, Rectangle r, bool draw) {
    if (!draw) return;
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    bool selected = selection.kind == SEL_MOVER && selection.idx == i;
    DrawRectangleRec(r, hover ? (Color){60, 62, 80, 235} : (Color){30, 31, 42, 225});
    DrawMoverFaceIcon(i, (Rectangle){r.x + 5, r.y + 3, r.width - 10, r.height - 10});

    static DescMoverCard c;
    DescribeMoverCard(i, &c);
    MoverPlan plan;
    Color line = GRAY;
    if (BuildMoverPlan(i, &plan) > 0) line = DescToneColor(PlanSourceTone(plan.steps[0].source));
    DrawRectangle((int)r.x + 4, (int)(r.y + r.height - 5), (int)r.width - 8, 3, line);

    int worst = 0;
    DescTone worstTone = DESC_GOOD;
    for (int b = 0; b < c.barCount; b++)
        if (NeedSeverity(c.bars[b].tone) > worst) { worst = NeedSeverity(c.bars[b].tone); worstTone = c.bars[b].tone; }
    if (worst > 0) {
        DrawCircle((int)(r.x + r.width - 6), (int)r.y + 6, 4, DescToneColor(worstTone));
        DrawCircleLines((int)(r.x + r.width - 6), (int)r.y + 6, 4, BLACK);
    }

    Color frame = movers[i].isDrafted ? (Color){255, 70, 70, 255} : selected ? YELLOW : hover ? WHITE : (Color){80, 82, 110, 255};
    DrawRectangleLinesEx(r, selected || movers[i].isDrafted ? 2 : 1, frame);
    if (!hover) return;
    ui_set_hovered();
    char tip[400];
    size_t len = (size_t)snprintf(tip, sizeof(tip), "%s", c.title.text);
    if (c.plan.count > 0) len += (size_t)snprintf(tip + len, sizeof(tip) - len, "\n%s", c.plan.lines[0].text);
    for (int b = 0; b < c.barCount && len < sizeof(tip); b++)
        if (NeedSeverity(c.bars[b].tone) > 0)
            len += (size_t)snprintf(tip + len, sizeof(tip) - len, "\n%s: %s", c.bars[b].label, c.bars[b].word);
    ui_set_tooltip(tip);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); FocusMover(i); }
}

static void FocusMover(int idx) {
    Select(SEL_MOVER, idx);
    followMoverIdx = idx;
    currentViewZ = (int)movers[idx].z;
    offset.x = GetScreenWidth() / 2.0f - movers[idx].x * zoom;
    offset.y = GetScreenHeight() / 2.0f - movers[idx].y * zoom;
}

// ---- The tool tree (ActionPlace) as the bar shows it ----

typedef struct {
    InputAction action;   // the tool (the order side of a now/order pair)
    int recipe;           // a recipe piece (Furniture's beds, chairs ...), else -1
    char label[40];
    char key;             // its key letter in the group (AssignToolKeys), 0 = none
    GameToolState state;
    const char* needs;    // LOCKED: what it waits for
} BarTool;

#define BAR_MAX_TOOLS 48
#define BAR_MAX_GROUPS 12

// All text in the bar is lower case (user, 2026-11-30): "Leaf Pile" -> "leaf pile".
// Returns one of a few rotating buffers, like TextFormat.
static const char* BarLower(const char* text) {
    static char bufs[4][64];
    static int next = 0;
    char* b = bufs[next];
    next = (next + 1) % 4;
    int n = 0;
    for (; text && text[n] && n < 63; n++) b[n] = (char)tolower((unsigned char)text[n]);
    b[n] = 0;
    return b;
}

static GameToolState ToolStateNow(InputAction a, int recipe, const GameToolContext* ctx, const char** needs) {
    if (needs) *needs = NULL;
    if (devUI) return TOOL_OFFERED;
    return GameToolStateOf(GameActive(), (int)a, recipe, ctx, needs);
}

static bool SameGroup(const char* a, const char* b) {
    return (a == NULL) == (b == NULL) && (!a || strcmp(a, b) == 0);
}

// The tools of a tab's group, hidden ones left out. Keys are given over the whole group
// first, so a tool keeps its key whatever the game shows.
static int GroupTools(int tab, const char* group, const GameToolContext* ctx, BarTool* out) {
    BarTool all[BAR_MAX_TOOLS];
    int count = 0;
    InputAction acts[BAR_MAX_TOOLS];
    int toolCount = ToolsInGroup((ToolTab)tab, group, acts, BAR_MAX_TOOLS);
    const ActionOption* o = toolCount == 1 ? GetActionOption(acts[0]) : NULL;
    if (o && o->recipeAt) {
        // One tool with recipes in its group (Furniture): the recipes are the group's tools
        int n = o->count(o->ctx);
        for (int i = 0; i < n && count < BAR_MAX_TOOLS; i++, count++) {
            all[count].action = acts[0];
            all[count].recipe = o->recipeAt(o->ctx, i);
            snprintf(all[count].label, sizeof(all[count].label), "%s", BarLower(o->nameAt(o->ctx, i)));
        }
    } else {
        for (int i = 0; i < toolCount; i++, count++) {
            all[count].action = acts[i];
            all[count].recipe = -1;
            ToolBarLabel(GetActionDef(acts[i])->barDisplayText, all[count].label, sizeof(all[count].label));
        }
    }
    const char* labels[BAR_MAX_TOOLS];
    char keys[BAR_MAX_TOOLS];
    for (int i = 0; i < count; i++) labels[i] = all[i].label;
    AssignToolKeys(labels, count, keys);
    int n = 0;
    for (int i = 0; i < count; i++) {
        all[i].key = keys[i];
        all[i].state = ToolStateNow(all[i].action, all[i].recipe, ctx, &all[i].needs);
        if (all[i].state != TOOL_HIDDEN) out[n++] = all[i];
    }
    return n;
}

// The groups of a tab that have tools to show, in the registry's order (ToolTabGroups)
static int TabGroups(int tab, const GameToolContext* ctx, const char** out) {
    const char* all[BAR_MAX_GROUPS];
    int count = ToolTabGroups((ToolTab)tab, all, BAR_MAX_GROUPS), n = 0;
    BarTool tools[BAR_MAX_TOOLS];
    for (int g = 0; g < count; g++)
        if (GroupTools(tab, all[g], ctx, tools) > 0) out[n++] = all[g];
    return n;
}

static bool TabVisible(int tab, const GameToolContext* ctx) {
    if (tab == TOOLTAB_PEOPLE) return true;   // always there: the people (also as faces) and animals
    if (tab == TOOLTAB_DEV && !devUI) return false;
    const char* groups[BAR_MAX_GROUPS];
    return TabGroups(tab, ctx, groups) > 0;
}

// The tool the bar shows as picked: the order side of a now tool
static InputAction PickedTool(void) {
    if (inputAction == ACTION_NONE) return ACTION_NONE;
    const ActionDef* d = GetActionDef(inputAction);
    if (d->requiredMode == MODE_DRAW && d->twin != ACTION_NONE) return d->twin;
    return inputAction;
}

static void PickTool(const BarTool* t) {
    if (t->recipe >= 0) SelectBuildRecipe(t->recipe);
    // Player bars order; the dev UI does it now or by order (buildNow, the switch)
    InputAction a = devUI ? InputMode_HowOf(t->action) : t->action;
    InputMode_SelectAction(a);
    if (a == ACTION_DRAW_WALL || a == ACTION_DRAW_FLOOR || a == ACTION_DRAW_LADDER) selectedMaterial = 1;
}

// The key letter of a button, underlined under its first place in the label
static void KeyUnderline(Rectangle r, const char* label, char key, Color c, float shift) {
    if (!key) return;
    const char* at = strchr(label, key);
    if (!at) {   // a key that isn't in the label: a small letter in the corner
        char ch[2] = {key, 0};
        DrawTextShadow(ch, (int)(r.x + r.width - 10), (int)r.y + 1, 10, c);
        return;
    }
    char before[64];
    int len = (int)(at - label);
    if (len >= (int)sizeof(before)) return;
    memcpy(before, label, (size_t)len);
    before[len] = 0;
    char ch[2] = {key, 0};
    float x = r.x + HUD_PAD + shift + MeasureTextUI(before, HUD_FONT);
    DrawRectangle((int)x, (int)(r.y + HUD_BUTTON_H - 5), MeasureTextUI(ch, HUD_FONT), 2, c);
}

void DrawSoilPileRadius(float x, float y);   // ui_panels.c: the soil tools' pile radius slider
#define STRIP_MARGIN 6   // the view strip (below)

// The dev UI's now / order switch: two joined halves, the active one lit. Returns its width.
static float NowOrderSwitch(float x, float y, bool draw) {
    const char* halves[2] = {"now", "order"};
    float h = HUD_BUTTON_H - 6, total = 0;
    for (int k = 0; k < 2; k++) total += MeasureTextUI(halves[k], HUD_FONT - 2) + 16;
    if (!draw) return total;
    float hx = x;
    y += 3;
    for (int k = 0; k < 2; k++) {
        float w = MeasureTextUI(halves[k], HUD_FONT - 2) + 16;
        Rectangle r = {hx, y, w, h};
        bool on = (k == 0) == buildNow;
        bool hover = CheckCollisionPointRec(GetMousePosition(), r);
        DrawRectangleRec(r, on ? DOCK_SEL : hover ? DOCK_BTN_HOVER : DOCK_BTN);
        DrawTextShadow(halves[k], (int)(hx + 8), (int)(y + (h - (HUD_FONT - 2)) / 2), HUD_FONT - 2, on ? WHITE : DOCK_TEXT_DIM);
        if (hover) {
            ui_set_hovered();
            ui_set_tooltip(k == 0 ? "Build tools work at once (dev)" : "Build tools make orders the workers carry out");
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); if (!on) InputMode_FlipHow(); }
        }
        hx += w;
    }
    DrawRectangleLinesEx((Rectangle){x, y, total, h}, 1, DOCK_BTN_LINE);
    return total;
}

// The picked tool's mouse hints (centred along the bottom edge)
#define HINTS_FONT (HUD_FONT - 2)
static int ToolHintsText(char* hints, int size) {
    hints[0] = 0;
    if (inputAction == ACTION_NONE) return 0;
    const ActionDef* cur = GetActionDef(inputAction);
    int len = 0;
    for (int i = 0; i < 4 && cur->hints[i]; i++)
        len += snprintf(hints + len, size - len, "%s%s", len ? "  -  " : "", cur->hints[i]);
    if (!cur->hints[0]) {
        if (cur->canDrag) len += snprintf(hints + len, size - len, "%sL-drag designate", len ? "  -  " : "");
        if (cur->canErase) len += snprintf(hints + len, size - len, "%sR-drag cancel", len ? "  -  " : "");
    }
    const ActionOption* o = GetActionOption(inputAction);
    if (o && o->style == OPT_CYCLE && len < (int)size - 20)
        len += snprintf(hints + len, size - len, "%s%s: next", len ? "  -  " : "", o->label);
    if (o && o->keysHint && len < (int)size - 60)
        len += snprintf(hints + len, size - len, "%s%s", len ? "  -  " : "", o->keysHint);
    snprintf(hints + len, size - len, "%sEsc back", len ? "  -  " : "");
    for (int i = 0; hints[i]; i++) hints[i] = (char)tolower((unsigned char)hints[i]);   // the bar's text is lower case
    return MeasureTextUI(hints, HINTS_FONT);
}

// ---- The tool column, bottom left (docs/todo/ui-redesign.md "Plan 2026-12-04") ----
//
//   [#]  structure    one icon per group of the tool tree, a fixed picture per group (GroupLook),
//   [.]  zones        a gap between build / objects / orders / dev, people last.
//   ---               Click: the group's list of tools opens right of it (its name on top) and
//   [*]  workshops    stays open while a tool from it is in hand; that tool's choices open right
//   ...               of its row: group > tool > choice. Click the lit tool, or its open group's
//                     icon: put it down.
//   [:)] people       The roster (people, then animals).
//
// The flyout is the open tab + group (openTab / openGroup), so the keys (b o r p d, then a
// tool's letter) work as they did with the bottom bar.
#define COL_ICON   40
#define COL_GAP    4
#define COL_BREAK  10   // between tabs
#define COL_MAX    24

typedef struct {
    int tab;              // ToolTab
    const char* group;
    bool breakBefore;
    Rectangle r;
} ColEntry;

// A group's fixed picture and name in the column
static void GroupLook(int tab, const char* group, int* sprite, Color* tint, const char** name) {
    static const struct { const char* group; int sprite; Color tint; const char* name; } looks[] = {
        {"Structure", SPRITE_wall,            {255, 255, 255, 255}, "structure"},
        {"Zones",     SPRITE_stockpile,       {255, 255, 255, 255}, "zones"},
        {"Transport", SPRITE_track_ew,        {255, 255, 255, 255}, "transport"},
        {"Town",      SPRITE_full_block,      {95, 95, 100, 255},   "town"},
        {"Furniture", SPRITE_chair,           {230, 140, 60, 255},  "furniture"},
        {"Workshops", SPRITE_stove,           {255, 255, 255, 255}, "workshops"},
        {"Nature",    SPRITE_tree_leaves_oak, {255, 255, 255, 255}, "nature"},
        {"Dig",       SPRITE_loose_rock,      {200, 200, 210, 255}, "dig"},
        {"Soil",      SPRITE_full_block,      {125, 90, 60, 255},   "soil"},
    };
    *sprite = -1;
    *tint = WHITE;
    *name = BarLower(group ? group : "other");
    for (int i = 0; i < (int)(sizeof(looks) / sizeof(looks[0])); i++) {
        if (!group || strcmp(group, looks[i].group) != 0) continue;
        *sprite = looks[i].sprite; *tint = looks[i].tint; *name = looks[i].name;
        return;
    }
    if (group) return;
    if (tab == TOOLTAB_ORDERS) { *sprite = SPRITE_at_sign; *name = "tasks"; }
    else if (tab == TOOLTAB_DEV) { *sprite = SPRITE_medium_shade; *tint = (Color){70, 130, 230, 255}; *name = "world"; }
    else if (tab == TOOLTAB_PEOPLE) { *sprite = SPRITE_head; *name = "people"; }
}

static int ColumnEntries(const GameToolContext* ctx, ColEntry* out) {
    static const int tabs[] = {TOOLTAB_BUILD, TOOLTAB_OBJECTS, TOOLTAB_ORDERS, TOOLTAB_DEV};
    int n = 0;
    for (int t = 0; t < (int)(sizeof(tabs) / sizeof(tabs[0])); t++) {
        if (!TabVisible(tabs[t], ctx)) continue;
        const char* groups[BAR_MAX_GROUPS];
        int gc = TabGroups(tabs[t], ctx, groups);
        for (int g = 0; g < gc && n < COL_MAX - 1; g++) {
            out[n] = (ColEntry){tabs[t], groups[g], g == 0 && n > 0, {0}};
            n++;
        }
    }
    out[n] = (ColEntry){TOOLTAB_PEOPLE, NULL, n > 0, {0}};
    n++;
    return n;
}

static bool FlyoutOpenFor(const ColEntry* e) {
    return openTab == e->tab && (e->tab == TOOLTAB_PEOPLE || (openGroupSet && SameGroup(openGroup, e->group)));
}

// A tool picked some other way (keys, palette): its group's list opens, so the chain shows
static void FollowPicked(void) {
    static InputAction last = ACTION_NONE;
    InputAction picked = PickedTool();
    if (picked != last && picked != ACTION_NONE) {
        ToolPlace p = ActionPlace(picked);
        if (p.tab != TOOLTAB_NONE) { openTab = p.tab; openGroup = p.group; openGroupSet = true; }
    }
    last = picked;
}

// A click on a group's icon: open its list, or close it (and put down a tool in hand from it)
static void ColumnClick(const ColEntry* e, bool active) {
    if (FlyoutOpenFor(e)) {
        openTab = -1;
        if (active) InputMode_ExitToNormal();
        return;
    }
    if (active) { InputMode_ExitToNormal(); return; }
    openTab = e->tab;
    openGroup = e->group;
    openGroupSet = true;
}

static void ColumnIcon(const ColEntry* e) {
    Rectangle r = e->r;
    InputAction picked = PickedTool();
    ToolPlace p = ActionPlace(picked);
    bool active = e->tab != TOOLTAB_PEOPLE && picked != ACTION_NONE && (int)p.tab == e->tab && SameGroup(p.group, e->group);
    bool open = FlyoutOpenFor(e);
    int sprite; Color tint; const char* name;
    GroupLook(e->tab, e->group, &sprite, &tint, &name);
    char tip[64];
    snprintf(tip, sizeof(tip), active ? "%s (%c) - click: put the tool down" : "%s (%c)", name, ToolTabKey((ToolTab)e->tab));
    int first = -1;
    if (e->tab == TOOLTAB_PEOPLE)
        for (int i = 0; i < moverCount && first < 0; i++) if (movers[i].active) first = i;
    bool clicked = DockIconButton(r, first >= 0 ? -1 : sprite, first >= 0 ? WHITE : tint, active, false, open ? NULL : tip);
    Rectangle in = {r.x + 4, r.y + 4, r.width - 8, r.height - 8};
    if (first >= 0) DrawMoverFaceIcon(first, in);
    if (open && !active) DrawRectangleLinesEx(r, 2, WHITE);
    if (e->tab == TOOLTAB_PEOPLE) {
        int count = CountActiveMovers() + CountActiveAnimals();
        if (count > 0) {
            const char* c = TextFormat("%d", count);
            DrawTextShadow(c, (int)(r.x + r.width - MeasureTextUI(c, 10) - 2), (int)(r.y + r.height - 12), 10, WHITE);
        }
    } else {
        DrawTriangle((Vector2){r.x + r.width - 2, r.y + r.height - 8}, (Vector2){r.x + r.width - 8, r.y + r.height - 2},
                     (Vector2){r.x + r.width - 2, r.y + r.height - 2}, open ? WHITE : DOCK_TEXT_DIM);   // has a flyout
    }
    if (clicked) ColumnClick(e, active);
}

// The open group's flyout right of its icon: its name, then its tools (or the roster), in as
// many columns as the screen's height needs
#define FLY_ROW (HUD_BUTTON_H + HUD_GAP)
#define FLY_HEADER 22
static Rectangle Flyout(const ColEntry* e, Rectangle column, const GameToolContext* ctx) {
    const char* labels[BAR_MAX_TOOLS + HUD_MAX_ROSTER + HUD_MAX_ANIMALS];
    static char nameBuf[HUD_MAX_ROSTER + HUD_MAX_ANIMALS][48];
    int who[HUD_MAX_ROSTER + HUD_MAX_ANIMALS];   // people: mover index, animals: -1 - index
    BarTool tools[BAR_MAX_TOOLS];
    int n = 0;
    bool people = e->tab == TOOLTAB_PEOPLE;
    if (people) {
        for (int i = 0; i < moverCount && n < HUD_MAX_ROSTER; i++) {
            if (!movers[i].active) continue;
            snprintf(nameBuf[n], sizeof(nameBuf[n]), "%s%s", movers[i].isDrafted ? "[D] " : "", MoverDisplayName(i));
            labels[n] = nameBuf[n]; who[n++] = i;
        }
        for (int i = 0, a = 0; i < animalCount && a < HUD_MAX_ANIMALS; i++) {
            if (!animals[i].active) continue;
            snprintf(nameBuf[n], sizeof(nameBuf[n]), "%s %d", animals[i].type == ANIMAL_PREDATOR ? "predator" : "grazer", i);
            labels[n] = nameBuf[n]; who[n++] = -1 - i; a++;
        }
    } else {
        n = GroupTools(e->tab, e->group, ctx, tools);
        for (int i = 0; i < n; i++) labels[i] = tools[i].label;
    }

    int sprite; Color tint; const char* name;
    GroupLook(e->tab, e->group, &sprite, &tint, &name);
    float itemW = (float)MeasureTextUI(name, DOCK_FONT - 2);
    for (int i = 0; i < n; i++) {
        float w = DockListRowWidth(labels[i], !people);
        if (w > itemW) itemW = w;
    }
    if (n == 0 && itemW < 140) itemW = 140;
    int maxRows = (int)((GetScreenHeight() - 2 * DOCK_MARGIN - FLY_HEADER) / FLY_ROW);
    if (maxRows < 1) maxRows = 1;
    int cols = n > 0 ? (n + maxRows - 1) / maxRows : 1;
    int rows = n > 0 ? (n + cols - 1) / cols : 1;
    float w = cols * (itemW + HUD_GAP) - HUD_GAP;
    float h = FLY_HEADER + rows * FLY_ROW - HUD_GAP;
    Rectangle anchor = {column.x, e->r.y, column.width, e->r.height};
    Rectangle area = DockPopover(anchor, w, h);
    DockPanelBg(area);
    DockHeader(area.x + 2, area.y + 2, name);
    float y0 = area.y + FLY_HEADER;
    if (n == 0) DrawTextShadow("nobody here yet", (int)area.x + 4, (int)y0 + 6, HUD_FONT, GRAY);
    Rectangle pickedRow = {0};
    InputAction picked = PickedTool();
    for (int i = 0; i < n; i++) {
        Rectangle r = {area.x + (i / rows) * (itemW + HUD_GAP), y0 + (i % rows) * FLY_ROW, itemW, HUD_BUTTON_H};
        if (people) {
            int m = who[i];
            bool sel = m >= 0 ? selection.kind == SEL_MOVER && selection.idx == m : selection.kind == SEL_ANIMAL && selection.idx == -1 - m;
            if (DockListRow(r, -1, WHITE, labels[i], sel, false, NULL)) {
                if (m >= 0) FocusMover(m); else FocusAnimal(-1 - m);
                openTab = -1;
            }
            continue;
        }
        bool sel = tools[i].action == picked && (tools[i].recipe < 0 || IsBuildRecipeSelected(tools[i].recipe));
        bool locked = tools[i].state == TOOL_LOCKED;
        static char tipText[BAR_MAX_TOOLS][64];
        snprintf(tipText[i], sizeof(tipText[i]), "Needs %s", tools[i].needs ? tools[i].needs : "more");
        int ts; Color tt;
        if (!BarToolSprite(tools[i].action, tools[i].recipe, &ts, &tt)) ts = -1;
        if (DockListRow(r, ts, tt, labels[i], sel, locked, locked ? tipText[i] : NULL)) {
            if (sel) InputMode_ExitToNormal();   // the picked one again: put it down
            else PickTool(&tools[i]);            // the list stays: group > tool > its choices
        }
        if (sel) pickedRow = (Rectangle){area.x, r.y, area.width, r.height};
        KeyUnderline(r, labels[i], tools[i].key, locked ? DOCK_LOCKED : WHITE, ts >= 0 ? HUD_ICON + 4 : 0);
    }
    return pickedRow;
}

// ---- The choices panel: right of the tool in hand (its row in the open list, else its icon) ----
//
//   material      what is chosen (the option's label)
//   [#] [=]       its choices (its option): swatches when every choice has a picture
//   [.] [|]       (name on hover, 1-9 in the corner), else rows with their names
//   [now|order]   with the dev UI, for a tool that can be done either way
//
// Its mouse hints go along the bottom edge (DrawToolHints).
#define SWATCH     34
#define SWATCH_GAP 4
static void ChoicesColumn(Rectangle anchor, const GameToolContext* ctx) {
    InputAction picked = PickedTool();
    if (picked == ACTION_NONE) return;
    char name[48];
    ToolBarLabel(GetActionDef(picked)->barDisplayText, name, sizeof(name));

    // Its choices; a group that lists the recipes as its tools (Furniture) has them in the flyout
    const ActionOption* o = GetActionOption(inputAction);
    ToolPlace place = ActionPlace(picked);
    BarTool tools[BAR_MAX_TOOLS];
    int groupCount = GroupTools(place.tab, place.group, ctx, tools);
    if (groupCount > 0 && tools[0].recipe >= 0) {
        o = NULL;
        for (int i = 0; i < groupCount; i++)
            if (IsBuildRecipeSelected(tools[i].recipe)) snprintf(name, sizeof(name), "%s", tools[i].label);
    }
    static char labels[BAR_MAX_TOOLS][48], tips[BAR_MAX_TOOLS][64];
    bool selected[BAR_MAX_TOOLS], locked[BAR_MAX_TOOLS];
    int index[BAR_MAX_TOOLS], sprites[BAR_MAX_TOOLS];
    Color tints[BAR_MAX_TOOLS];
    int n = 0;
    bool allSprites = true;
    if (o) {
        int count = o->count(o->ctx), cur = o->get(o->ctx);
        for (int i = 0; i < count && n < BAR_MAX_TOOLS; i++) {
            const char* needs = NULL;
            GameToolState st = o->recipeAt ? ToolStateNow(picked, o->recipeAt(o->ctx, i), ctx, &needs) : TOOL_OFFERED;
            if (st == TOOL_HIDDEN) continue;
            snprintf(labels[n], sizeof(labels[n]), "%s", BarLower(o->nameAt(o->ctx, i)));
            selected[n] = i == cur;
            locked[n] = st == TOOL_LOCKED;
            if (locked[n]) snprintf(tips[n], sizeof(tips[n]), "%s: needs %s", labels[n], needs ? needs : "more");
            else if (o->style == OPT_NUMBERED && i < 9) snprintf(tips[n], sizeof(tips[n]), "%s (%d)", labels[n], i + 1);
            else snprintf(tips[n], sizeof(tips[n]), "%s", labels[n]);
            if (!BarChoiceSprite(o, i, &sprites[n], &tints[n])) { sprites[n] = -1; allSprites = false; }
            index[n++] = i;
        }
    }
    bool how = devUI && ActionHasHow(picked);   // now or by order
    if (o) snprintf(name, sizeof(name), "%s", BarLower(o->label));   // the tool is lit in its list: head with what is chosen
    if (n == 0 && !how) return;   // nothing to choose

    // Size: name on top, the choices as a grid of swatches (or rows), the switch at the bottom
    float nameH = FLY_HEADER;
    float w = (float)MeasureTextUI(name, DOCK_FONT - 2) + 4;
    float howW = how ? NowOrderSwitch(0, 0, false) : 0;
    if (howW > w) w = howW;
    float cellW = SWATCH, cellH = SWATCH;
    if (!allSprites) {
        cellH = HUD_BUTTON_H;
        cellW = 0;
        for (int i = 0; i < n; i++) { float lw = DockListRowWidth(labels[i], sprites[i] >= 0); if (lw > cellW) cellW = lw; }
    }
    float avail = GetScreenHeight() - 2.0f * DOCK_MARGIN - nameH - (how ? HUD_BUTTON_H + 6 : 0);
    int maxRows = (int)((avail + SWATCH_GAP) / (cellH + SWATCH_GAP));
    if (maxRows < 1) maxRows = 1;
    // Swatches: two across before going tall
    int cols = n > 0 ? (n + maxRows - 1) / maxRows : 0;
    if (allSprites && n > 4 && cols < 2) cols = 2;
    int rows = cols > 0 ? (n + cols - 1) / cols : 0;
    float gridW = cols * (cellW + SWATCH_GAP) - (cols > 0 ? SWATCH_GAP : 0);
    if (gridW > w) w = gridW;
    float h = nameH + rows * (cellH + SWATCH_GAP) + (how ? HUD_BUTTON_H + 2 : 0) - (rows > 0 && !how ? SWATCH_GAP : 0);

    Rectangle area = DockPopover(anchor, w, h);
    DockPanelBg(area);
    DockHeader(area.x + 2, area.y + 2, name);
    float y0 = area.y + nameH;
    for (int i = 0; i < n; i++) {
        int col = allSprites ? i % cols : i / rows, row = allSprites ? i / cols : i % rows;   // swatches read across
        Rectangle r = {area.x + col * (cellW + SWATCH_GAP), y0 + row * (cellH + SWATCH_GAP), cellW, cellH};
        bool clicked = allSprites ? DockIconButton(r, sprites[i], tints[i], selected[i], locked[i], tips[i])
                                  : DockListRow(r, sprites[i], sprites[i] >= 0 ? tints[i] : WHITE, labels[i], selected[i], locked[i],
                                                locked[i] ? tips[i] : NULL);
        if (allSprites && o->style == OPT_NUMBERED && index[i] < 9)   // its key
            DrawTextShadow(TextFormat("%d", index[i] + 1), (int)(r.x + r.width - 8), (int)(r.y + 1), 10, selected[i] ? WHITE : DOCK_TEXT_DIM);
        if (clicked) o->set(o->ctx, index[i]);
    }
    if (how) NowOrderSwitch(area.x, area.y + h - HUD_BUTTON_H, true);
}

// The tool in hand's mouse hints, centred along the bottom edge (the soil tools' pile radius above)
static void DrawToolHints(void) {
    char hints[200];
    float hw = (float)ToolHintsText(hints, sizeof(hints));
    if (hw <= 0) return;
    Rectangle strip = ViewStripRect();
    float hx = (GetScreenWidth() - hw) / 2, hy = strip.y + (strip.height - HINTS_FONT) / 2;
    if (hx + hw > strip.x - 16) hx = strip.x - 16 - hw;   // a long line: kept left of the view strip
    if (hx < COL_ICON + 2 * DOCK_MARGIN) hx = COL_ICON + 2 * DOCK_MARGIN;
    DrawTextShadow(hints, (int)hx, (int)hy, HINTS_FONT, (Color){150, 150, 150, 255});
    if (inputAction >= ACTION_DRAW_SOIL_DIRT && inputAction <= ACTION_DRAW_SOIL_PEAT) {
        DrawSoilPileRadius((GetScreenWidth() - 240) / 2.0f, hy - 26);
        DockBlock((Rectangle){(GetScreenWidth() - 240) / 2.0f, hy - 26, 240, 20});
    }
}

// Open a tab (-1: close); a tool from another tab stops
static void SetOpenTab(int t) {
    if (t != openTab) { openTab = t; openGroupSet = false; }
    ToolPlace p = ActionPlace(PickedTool());
    if (inputAction != ACTION_NONE && (int)p.tab != openTab) InputMode_ExitToNormal();
}

bool PlayHudKeys(void) {
    if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER) ||
        IsKeyDown(KEY_RIGHT_SUPER) || IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) return false;
    GameToolContext ctx = GameToolContextNow();
    // A tool in the open group
    if (openTab >= 0 && openTab != TOOLTAB_PEOPLE) {
        const char* groups[BAR_MAX_GROUPS];
        int groupCount = TabGroups(openTab, &ctx, groups);
        bool groupOk = false;
        for (int g = 0; g < groupCount; g++) if (openGroupSet && SameGroup(groups[g], openGroup)) groupOk = true;
        if (groupOk) {
            BarTool tools[BAR_MAX_TOOLS];
            int n = GroupTools(openTab, openGroup, &ctx, tools);
            InputAction picked = PickedTool();
            for (int i = 0; i < n; i++) {
                if (!tools[i].key || !IsKeyPressed(KEY_A + (tools[i].key - 'a'))) continue;
                if (tools[i].state == TOOL_LOCKED) {
                    AddMessage(TextFormat("%s: needs %s", tools[i].label, tools[i].needs ? tools[i].needs : "more"), GRAY);
                } else if (tools[i].action == picked && (tools[i].recipe < 0 || IsBuildRecipeSelected(tools[i].recipe))) {
                    InputMode_ExitToNormal();   // its key again: put it down
                } else {
                    PickTool(&tools[i]);
                }
                return true;
            }
        }
    }
    // A tab; its key again steps to its next group
    for (int t = TOOLTAB_BUILD; t < TOOLTAB_COUNT; t++) {
        if (!TabVisible(t, &ctx) || !IsKeyPressed(KEY_A + (ToolTabKey((ToolTab)t) - 'a'))) continue;
        if (openTab != t) {
            SetOpenTab(t);
            const char* groups[BAR_MAX_GROUPS];   // its first group's flyout
            if (t != TOOLTAB_PEOPLE && TabGroups(t, &ctx, groups) > 0) { openGroup = groups[0]; openGroupSet = true; }
            return true;
        }
        const char* groups[BAR_MAX_GROUPS];
        int groupCount = TabGroups(t, &ctx, groups);
        int cur = 0;
        for (int g = 0; g < groupCount; g++) if (openGroupSet && SameGroup(groups[g], openGroup)) cur = g;
        if (groupCount > 0) {
            if (inputAction != ACTION_NONE) InputMode_ExitToNormal();
            openGroup = groups[(cur + 1) % groupCount];
            openGroupSet = true;
        }
        return true;
    }
    return false;
}

bool PlayHudCloseTab(void) {
    if (openTab < 0) return false;
    openTab = -1;
    return true;
}

// The column, the open list and the choices of the tool in hand
static void DrawToolColumn(void) {
    GameToolContext ctx = GameToolContextNow();
    FollowPicked();
    if (openTab >= 0 && !TabVisible(openTab, &ctx)) openTab = -1;
    ColEntry entries[COL_MAX];
    int n = ColumnEntries(&ctx, entries);
    float h = 0;
    for (int i = 0; i < n; i++) h += (entries[i].breakBefore ? COL_BREAK : 0) + COL_ICON + (i > 0 ? COL_GAP : 0);
    Rectangle column = Dock(DOCK_LEFT_BOTTOM, COL_ICON, h);
    DrawRectangleRec((Rectangle){column.x - 3, column.y - 3, column.width + 6, column.height + 6}, DOCK_PANEL_DARK);
    float y = column.y;
    int open = -1;
    for (int i = 0; i < n; i++) {
        if (i > 0) y += COL_GAP;
        if (entries[i].breakBefore) {   // a thin line between tabs
            DrawRectangle((int)column.x + 6, (int)(y + COL_BREAK / 2.0f - COL_GAP / 2.0f), COL_ICON - 12, 1, DOCK_BTN_LINE);
            y += COL_BREAK;
        }
        entries[i].r = (Rectangle){column.x, y, COL_ICON, COL_ICON};
        y += COL_ICON;
        if (FlyoutOpenFor(&entries[i])) open = i;
    }
    // The open tab without a group in the column (a key opened a tab): its first group
    if (open < 0 && openTab >= 0)
        for (int i = 0; i < n && open < 0; i++) if (entries[i].tab == openTab) { open = i; openGroup = entries[i].group; openGroupSet = true; }
    for (int i = 0; i < n; i++) ColumnIcon(&entries[i]);
    // group > tool > choices: the open list, then the choices of the tool in hand right of its row
    Rectangle anchor = {0};
    if (open >= 0 && openTab >= 0) anchor = Flyout(&entries[open], column, &ctx);
    InputAction picked = PickedTool();
    if (picked == ACTION_NONE) return;
    DrawToolHints();
    if (anchor.width <= 0) {   // its list isn't open: right of its group's icon
        ToolPlace p = ActionPlace(picked);
        anchor = (Rectangle){column.x, column.y, column.width, COL_ICON};
        for (int i = 0; i < n; i++)
            if (entries[i].tab == (int)p.tab && SameGroup(entries[i].group, p.group)) anchor.y = entries[i].r.y;
    }
    ChoicesColumn(anchor, &ctx);
}

// Width of a row of n faces
static float FaceRowWidth(int n) { return n * HUD_FACE + (n - 1) * HUD_FACE_GAP; }

// The face strip, top centre: one face per person, HUD_FACES_ROW per row (none past HUD_MAX_FACES)
Rectangle FaceStripRect(void) {
    int n = CountActiveMovers();
    if (n <= 0 || n > HUD_MAX_FACES) return (Rectangle){0};
    int rows = (n + HUD_FACES_ROW - 1) / HUD_FACES_ROW;
    float w = FaceRowWidth(n < HUD_FACES_ROW ? n : HUD_FACES_ROW);
    return (Rectangle){(GetScreenWidth() - w) / 2.0f, DOCK_MARGIN, w, rows * HUD_FACE + (rows - 1) * HUD_FACE_GAP};
}

static void DrawFaceStrip(void) {
    Rectangle s = FaceStripRect();
    if (s.width <= 0) return;
    Dock(DOCK_TOP_CENTRE, s.width, s.height);   // the same place; keeps world clicks off it
    int n = CountActiveMovers();
    float screenMid = GetScreenWidth() / 2.0f;
    int shown = 0;
    float x = 0, y = s.y;
    for (int i = 0; i < moverCount && shown < HUD_MAX_FACES; i++) {
        if (!movers[i].active) continue;
        if (shown % HUD_FACES_ROW == 0) {   // a new row, centred
            int left = n - shown;
            x = screenMid - FaceRowWidth(left < HUD_FACES_ROW ? left : HUD_FACES_ROW) / 2.0f;
            if (shown > 0) y += HUD_FACE + HUD_FACE_GAP;
        }
        FaceTile(i, (Rectangle){x, y, HUD_FACE, HUD_FACE}, true);
        x += HUD_FACE + HUD_FACE_GAP;
        shown++;
    }
}

// Where the top-centre lines (town, messages) start: under the faces
float TopCentreY(void) {
    Rectangle s = FaceStripRect();
    return s.width > 0 ? s.y + s.height + 6 : 6;
}

void PlayHudBlockRects(void) { DockBlockRects(); }

// ---- The speed bar, top right, above the clock: pause and the speeds, every game ----
//
//   [||][1x][2x][3x][5x][10x]
//         [Spring Day 1 ...]    (main.c draws the clock at y 50, under it)
//
// The lit one is how the game runs now (|| while paused). Space still pauses, the console's
// "speed" sets any speed (one not in the bar lights none).
#define SPEED_BTN_H 24
static void DrawSpeedBar(void) {
    static const int speeds[] = {1, 2, 3, 5, 10};
    const int count = (int)(sizeof(speeds) / sizeof(speeds[0]));
    const float right = GetScreenWidth() - 10.0f;   // main.c: the clock's right edge
    float widths[6], total = 0;
    char labels[6][8];
    snprintf(labels[0], sizeof(labels[0]), "||");
    for (int i = 0; i < count; i++) snprintf(labels[i + 1], sizeof(labels[i + 1]), "%dx", speeds[i]);
    for (int i = 0; i <= count; i++) { widths[i] = (float)MeasureTextUI(labels[i], DOCK_FONT) + 12; total += widths[i]; }
    total += count * 2;
    Rectangle bar = {right - DOCK_PAD - total, DOCK_MARGIN, total, SPEED_BTN_H};
    DockPanelBg(bar);
    DockBlock((Rectangle){bar.x - DOCK_PAD, bar.y - DOCK_PAD, bar.width + DOCK_PAD * 2, bar.height + DOCK_PAD * 2});
    float x = bar.x;
    for (int i = 0; i <= count; i++) {
        bool lit = i == 0 ? paused : !paused && gameSpeed == (float)speeds[i - 1];
        const char* tip = i == 0 ? (paused ? "Paused - click or Space: go on" : "Pause (Space)") : NULL;
        if (DockTextButton((Rectangle){x, bar.y, widths[i], SPEED_BTN_H}, labels[i], lit, tip))
            CommandRunLine(i == 0 ? "speed toggle" : TextFormat("speed %d", speeds[i - 1]));
        x += widths[i] + 2;
    }
}

// The town at a glance, top centre: people, homeless, jobless, food in store, imports
// (describe.c DescribeTownOverview). Click a building for its own panel.
void DrawTownOverview(void) {
    if (townLotHighWater == 0) return;
    char line[256];
    DescribeTownOverview(line, sizeof(line));
    int w = MeasureTextUI(line, HUD_FONT) + HUD_PAD * 2;
    Rectangle r = {(GetScreenWidth() - w) / 2.0f, TopCentreY(), (float)w, HUD_FONT + 10.0f};
    DrawRectangleRec(r, (Color){20, 22, 32, 220});
    DrawRectangleLinesEx(r, 1, (Color){110, 110, 160, 255});
    DrawTextShadow(line, (int)(r.x + HUD_PAD), (int)(r.y + 5), HUD_FONT, RAYWHITE);
}

// Open a tab (and a group in it) by name, as a click does: console "bar orders dig"
bool PlayHudOpen(const char* tab, const char* group) {
    for (int t = TOOLTAB_BUILD; t < TOOLTAB_COUNT; t++) {
        if (strcasecmp(tab, ToolTabName((ToolTab)t)) != 0) continue;
        if (inputAction != ACTION_NONE) InputMode_ExitToNormal();
        openTab = t;
        openGroupSet = false;
        if (group && group[0]) {
            GameToolContext ctx = GameToolContextNow();
            const char* groups[BAR_MAX_GROUPS];
            int n = TabGroups(t, &ctx, groups);
            for (int g = 0; g < n; g++)
                if (strcasecmp(group, groups[g] ? groups[g] : "Other") == 0) { openGroup = groups[g]; openGroupSet = true; }
            if (!openGroupSet) return false;
        }
        return true;
    }
    return false;
}

// ---- The level panel, the very bottom left: the tool column stands on it ----
//
//   Z 1/15  < >
//   idle 0
//
// Front view is the console / palette command "frontview" (was a button here).
#define STRIP_FONT   16
#define STRIP_ARROW  20
#define LEVEL_ROW    20

static void DrawLevelPanel(void) {
    char zText[24], idleText[24];
    snprintf(zText, sizeof(zText), "Z %d/%d", currentViewZ, gridDepth - 1);
    snprintf(idleText, sizeof(idleText), "idle %d", idleMoverCount);
    float zw = (float)MeasureTextUI(zText, STRIP_FONT);
    float w = zw + 6 + STRIP_ARROW * 2, iw = (float)MeasureTextUI(idleText, STRIP_FONT);
    if (iw > w) w = iw;
    Rectangle r = DockLeftBottomUnder(w, LEVEL_ROW * 2);
    DockPanelBg(r);
    Vector2 m = GetMousePosition();
    DrawTextShadow(zText, (int)r.x, (int)r.y, STRIP_FONT, SKYBLUE);
    bool canDown = currentViewZ > 0, canUp = currentViewZ < gridDepth - 1;
    Rectangle down = {r.x + zw + 6, r.y - 2, STRIP_ARROW, LEVEL_ROW}, up = {down.x + STRIP_ARROW, r.y - 2, STRIP_ARROW, LEVEL_ROW};
    DrawTextShadow("<", (int)down.x + 5, (int)r.y, STRIP_FONT, !canDown ? DARKGRAY : CheckCollisionPointRec(m, down) ? WHITE : SKYBLUE);
    DrawTextShadow(">", (int)up.x + 5, (int)r.y, STRIP_FONT, !canUp ? DARKGRAY : CheckCollisionPointRec(m, up) ? WHITE : SKYBLUE);
    if (canDown && CheckCollisionPointRec(m, down)) {
        ui_set_hovered(); ui_set_tooltip("Level down (,)");
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); currentViewZ--; }
    }
    if (canUp && CheckCollisionPointRec(m, up)) {
        ui_set_hovered(); ui_set_tooltip("Level up (.)");
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); currentViewZ++; }
    }
    DrawTextShadow(idleText, (int)r.x, (int)(r.y + LEVEL_ROW), STRIP_FONT, idleMoverCount > 0 ? LIGHTGRAY : DOCK_TEXT_FAINT);
}

// ---- The game menu: Esc (with nothing else to back out of) or the button top left ----
//
//   [=]          dollhouse
//                [ resume                              ]
//                new game
//                [ survival    one settler, ...        ]
//                ...
//                [ save (F5) ] [ load (F6) ] [ keys (?) ]
//                [ dev tools (Tab) ]           [ quit ]
//
// Centred, the game paused while it is open (as it was before when it closes).
static bool gameMenuOpen = false;
static bool gameMenuWasPaused = false;

bool GameMenuIsOpen(void) { return gameMenuOpen; }

void GameMenuSetOpen(bool open) {
    if (open == gameMenuOpen) return;
    gameMenuOpen = open;
    if (open) { gameMenuWasPaused = paused; paused = true; }
    else paused = gameMenuWasPaused;
}

#define MENU_BTN 28
static void DrawMenuButton(void) {
    Rectangle r = {DOCK_MARGIN, DOCK_MARGIN, MENU_BTN, MENU_BTN};
    DockBlock(r);
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, gameMenuOpen ? DOCK_SEL : hover ? DOCK_BTN_HOVER : DOCK_PANEL);
    DrawRectangleLinesEx(r, 1, hover ? WHITE : DOCK_BTN_LINE);
    for (int i = 0; i < 3; i++) DrawRectangle((int)r.x + 7, (int)r.y + 8 + i * 5, MENU_BTN - 14, 2, hover || gameMenuOpen ? WHITE : DOCK_TEXT_DIM);
    if (!hover) return;
    ui_set_hovered();
    ui_set_tooltip("Menu (Esc)");
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); GameMenuSetOpen(!gameMenuOpen); }
}

static void DrawGameMenu(void) {
    if (!gameMenuOpen) return;
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    DrawRectangle(0, 0, (int)sw, (int)sh, (Color){0, 0, 0, 110});
    DockBlock((Rectangle){0, 0, sw, sh});   // the world under it takes no clicks

    int n = GameCount();
    float nameW = 0, descW = 0;
    for (int i = 0; i < n; i++) {
        float a = (float)MeasureTextUI(GameAt(i)->name, DOCK_FONT), b = (float)MeasureTextUI(GameAt(i)->description, DOCK_FONT - 2);
        if (a > nameW) nameW = a;
        if (b > descW) descW = b;
    }
    float w = nameW + descW + 40;
    if (w > 640) w = 640;   // long descriptions are cut short (whole on hover)
    if (w > sw - 80) w = sw - 80;
    if (w < 360) w = 360;
    float descRoom = w - nameW - 34;
    float row = HUD_BUTTON_H + HUD_GAP;
    float h = FLY_HEADER + row + FLY_HEADER + n * row + 8 + row * 2 - HUD_GAP;
    Rectangle area = {(sw - w) / 2, (sh - h) / 2, w, h};
    DockPanelBg(area);
    const GameDef* active = GameActive();
    float y = area.y;
    DockHeader(area.x + 2, y + 2, active ? active->name : "navkit");
    y += FLY_HEADER;
    if (DockTextButton((Rectangle){area.x, y, w, HUD_BUTTON_H}, "resume", false, "Back to the game (Space)")) GameMenuSetOpen(false);
    y += row;
    DockHeader(area.x + 2, y + 2, "new game");
    y += FLY_HEADER;
    for (int i = 0; i < n; i++) {
        const GameDef* g = GameAt(i);
        Rectangle r = {area.x, y, w, HUD_BUTTON_H};
        bool hover = CheckCollisionPointRec(GetMousePosition(), r);
        char desc[160];
        snprintf(desc, sizeof(desc), "%s", g->description);
        bool cut = false;
        while (desc[0] && MeasureTextUI(desc, DOCK_FONT - 2) > descRoom) {
            int len = (int)strlen(desc);
            while (len > 0 && desc[len - 1] != ' ') len--;   // back to the last word that fits
            if (len > 0) len--;
            if (len <= 0) break;
            desc[len] = 0;
            cut = true;
            if (MeasureTextUI(TextFormat("%s...", desc), DOCK_FONT - 2) <= descRoom) break;
        }
        if (cut) snprintf(desc + strlen(desc), sizeof(desc) - strlen(desc), "...");
        if (DockTextButton(r, g->name, false, cut ? g->description : NULL)) {
            GameMenuSetOpen(false);
            CommandRunLine(TextFormat("game %s", g->name));
            return;
        }
        DrawTextShadow(desc, (int)(area.x + nameW + 30), (int)(y + (HUD_BUTTON_H - (DOCK_FONT - 2)) / 2 - 1), DOCK_FONT - 2,
                       hover ? DOCK_TEXT : DOCK_TEXT_FAINT);
        y += row;
    }
    y += 8;
    static const struct { const char* label; const char* tip; } actions[] = {
        {"save (F5)", "Quick save"}, {"load (F6)", "Quick load"}, {"keys (?)", "The keys"},
        {"dev tools (Tab)", "The dev overlay: every tool, the profiler"}, {"quit", "Quit the game (Esc)"},
    };
    float bx = area.x;
    for (int i = 0; i < 5; i++) {
        if (i == 3) { bx = area.x; y += row; }
        float bw = (float)MeasureTextUI(actions[i].label, DOCK_FONT) + 16;
        if (i == 4) bx = area.x + w - bw;   // quit at the far right
        if (DockTextButton((Rectangle){bx, y, bw, HUD_BUTTON_H}, actions[i].label, false, actions[i].tip)) {
            GameMenuSetOpen(false);
            switch (i) {
                case 0: CommandRunLine("save"); break;
                case 1: CommandRunLine("load"); break;
                case 2: showHelpPanel = true; break;
                case 3: CommandRunLine("overlay"); break;
                case 4: shouldQuit = true; break;
            }
            return;
        }
        bx += bw + 12;
    }
}

void DrawPlayHudTabs(void) {
    DrawLevelPanel();   // first: the column stands on it
    DrawToolColumn();
    DrawFaceStrip();
    DrawSpeedBar();
    DrawMenuButton();
    DrawGameMenu();     // last: over everything
}

// ---- The help button, bottom right (the keys panel opens above it) ----
Rectangle ViewStripRect(void) {
    float s = (float)HUD_BUTTON_H;
    return (Rectangle){GetScreenWidth() - STRIP_MARGIN - s, GetScreenHeight() - STRIP_MARGIN - s, s, s};
}

void DrawViewStrip(void) {
    Rectangle help = ViewStripRect();
    bool hover = CheckCollisionPointRec(GetMousePosition(), help);
    DrawRectangleRec(help, hover ? DOCK_BTN_HOVER : DOCK_PANEL);
    DrawRectangleLinesEx(help, 1, hover ? WHITE : DOCK_BTN_LINE);
    DrawTextShadow("?", (int)(help.x + 9), (int)(help.y + (help.height - STRIP_FONT) / 2), STRIP_FONT, hover ? WHITE : DOCK_TEXT_DIM);
    if (!hover) return;
    ui_set_hovered();
    ui_set_tooltip("Keys");
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); showHelpPanel = !showHelpPanel; }
}
