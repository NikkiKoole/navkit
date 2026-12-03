// play_hud.c - The bottom bar (dev UI on or off), the face strip and the view strip.
//
// docs/todo/ui-redesign.md "Plan 2026-11-30". Bottom row, left: the tabs. Top centre: the faces.
//
//    structure   zones   transport   [now|order]  <- the open tab's groups (the switch: dev UI)
//   [Wall] [Floor] [Door] [Ladder] ...            <- the open group's tools (greyed: locked)
//   [Build] [Objects] [Orders] [Dev]  (:)(:|)(:)
//
// With a tool picked the groups row stays; the row below shows the tool's name and its choices
// (its option), or the group's tools with it marked when it has none. Its mouse hints are
// right-aligned above the view strip, and the bar stops short of them:
//
//   Wall:  [1 Stone] [2 Wood] [3 Dirt] ...  >        L-drag place - R-drag erase - Esc back
//
// The tree is the action registry's (ActionPlace: tab, group, dev flag). A game offers the
// tools its GameDef says (GameToolStateOf); with the dev UI on every tool shows (cheat overlay)
// plus the Dev tab. A group holding one tool with a recipe option (Furniture) lists the
// recipes as its tools. People is the roster: movers (click: select + follow) and animals.
//
// The face strip, top centre (up to HUD_MAX_FACES people, HUD_FACES_ROW per row, each row
// centred): each face with a line in the colour of why it
// does what it does now (plan.h: own need / you asked / work / own idea), a dot when a need
// isn't fine, a yellow frame when selected, red when drafted; hover: name, now, needs. With
// The People tab is always there and lists the people by name, then the animals; a group of
// more than HUD_MAX_FACES has no faces, only the names there.
//
// Layout() runs twice per frame, like the inspector panel: from main.c before
// input (draw == false) to know which screen area to keep clicks out of, and
// from DrawUI to draw and handle clicks.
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
#define HUD_RIGHT_KEEP 380   // keep the bottom right free for the inspector panel
#define HUD_MAX_ROSTER 40
#define HUD_MAX_ANIMALS 12   // wild herds can be big: show the first few
#define HUD_FACES_ROW   16   // faces per row of the face strip
#define HUD_MAX_FACES   32   // more people than this (two full rows): names in People instead of faces
#define HUD_FACE        36   // a face tile
#define HUD_FACE_GAP    4

static int openTab = -1;              // ToolTab, or -1 when all tabs are closed
static const char* openGroup = NULL;  // the open tab's group (a registry group string, NULL = "Other")
static bool openGroupSet = false;     // false: the tab's first group

static const char* const tabTips[TOOLTAB_COUNT] = {
    "",
    "Build: walls, floors, doors, ladders, zones",
    "Objects: furniture and workshops",
    "Orders: dig, chop, gather, harvest, clean, explore, hunt",
    "People and animals: click one to select it and go there",
    "Dev tools: water, fire, sculpt, soil, ...",
};

// Colours: one panel behind the open tab's rows; selected = filled (tab, group, tool, choice)
#define BAR_PANEL       (Color){40, 44, 60, 235}
#define BAR_BTN         (Color){28, 28, 34, 225}
#define BAR_BTN_HOVER   (Color){58, 60, 74, 235}
#define BAR_BTN_LINE    (Color){80, 80, 96, 255}
#define BAR_SEL         (Color){80, 100, 165, 255}
#define BAR_SEL_LINE    (Color){135, 155, 220, 255}
#define BAR_TEXT_DIM    (Color){165, 165, 175, 255}
#define BAR_PANEL_PAD   6

static float ButtonWidth(const char* label) {
    return (float)MeasureTextUI(label, HUD_FONT) + HUD_PAD * 2;
}

// One button; returns true when clicked (only when drawing)
static bool HudButton(Rectangle r, const char* label, bool selected, const char* tip, bool draw) {
    if (!draw) return false;
    bool hovered = CheckCollisionPointRec(GetMousePosition(), r);
    Color bg = selected ? BAR_SEL : hovered ? BAR_BTN_HOVER : BAR_BTN;
    DrawRectangleRec(r, bg);
    DrawRectangleLinesEx(r, 1, selected ? BAR_SEL_LINE : hovered ? WHITE : BAR_BTN_LINE);
    DrawTextShadow(label, (int)(r.x + HUD_PAD), (int)(r.y + (HUD_BUTTON_H - HUD_FONT) / 2.0f + HUD_TEXT_DY), HUD_FONT, WHITE);
    if (!hovered) return false;
    ui_set_hovered();
    if (tip) ui_set_tooltip(tip);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        ui_consume_click();
        return true;
    }
    return false;
}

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

// Buttons go left to right; a full row wraps to a new row above it.
// Place() returns the rect for the next button of width w.
typedef struct {
    float x0, xMax;       // row start and wrap limit
    float x, y;           // next button position (y = top of the current row)
    float top;            // highest y used
    int rows;
} RowLayout;

static void NewRow(RowLayout* L) {
    if (L->x == L->x0) return;
    L->x = L->x0;
    L->y -= HUD_BUTTON_H + HUD_GAP;
    L->rows++;
    if (L->y < L->top) L->top = L->y;
}

static Rectangle Place(RowLayout* L, float w) {
    if (L->x + w > L->xMax && L->x > L->x0) {   // wrap: new row above
        L->x = L->x0;
        L->y -= HUD_BUTTON_H + HUD_GAP;
        L->rows++;
    }
    Rectangle r = {L->x, L->y, w, HUD_BUTTON_H};
    L->x += w + HUD_GAP;
    if (L->y < L->top) L->top = L->y;
    return r;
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

// Keep the open tab / group where the keys (W, B, ...) or the palette went
static void SyncOpenTab(void) {
    static InputAction lastAction = ACTION_NONE;
    static InputMode lastMode = MODE_NORMAL;
    static WorkSubMode lastSub = SUBMODE_NONE;
    InputAction picked = PickedTool();
    if (picked != lastAction && picked != ACTION_NONE) {
        ToolPlace p = ActionPlace(picked);
        if (p.tab != TOOLTAB_NONE) { openTab = p.tab; openGroup = p.group; openGroupSet = true; }
    } else if (picked == ACTION_NONE && (inputMode != lastMode || workSubMode != lastSub) && inputMode != MODE_NORMAL) {
        // the old key menus: Work > Build / Dig / Harvest, Sandbox
        int tab = -1; const char* group = NULL; bool set = true;
        if (inputMode == MODE_SANDBOX) tab = TOOLTAB_DEV;
        else if (inputMode == MODE_DRAW) { tab = TOOLTAB_BUILD; group = "Structure"; }
        else if (workSubMode == SUBMODE_BUILD) { tab = TOOLTAB_BUILD; group = "Structure"; }
        else if (workSubMode == SUBMODE_DIG) { tab = TOOLTAB_ORDERS; group = "Dig"; }
        else if (workSubMode == SUBMODE_HARVEST) { tab = TOOLTAB_ORDERS; group = "Nature"; }
        else { tab = TOOLTAB_ORDERS; set = false; }
        openTab = tab; openGroup = group; openGroupSet = set;
    }
    lastAction = picked; lastMode = inputMode; lastSub = workSubMode;
}

// Flat text button (path crumbs, group names); true when clicked
static bool TextButton(float x, float y, const char* label, bool current, bool draw, float* w) {
    *w = (float)MeasureTextUI(label, HUD_FONT) + 8;
    if (!draw) return false;
    Rectangle r = {x, y, *w, HUD_BUTTON_H};
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    if (current) DrawRectangleRec((Rectangle){x, y + 3, *w, HUD_BUTTON_H - 6}, BAR_SEL);
    else if (hover) DrawRectangleRec((Rectangle){x, y + 3, *w, HUD_BUTTON_H - 6}, BAR_BTN_HOVER);
    Color c = current || hover ? WHITE : BAR_TEXT_DIM;
    DrawTextShadow(label, (int)x + 4, (int)(y + (HUD_BUTTON_H - HUD_FONT) / 2.0f + HUD_TEXT_DY), HUD_FONT, c);
    if (!hover) return false;
    ui_set_hovered();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); return true; }
    return false;
}

// A tool / choice button; locked ones greyed with what they need
static bool ToolButton(Rectangle r, const char* label, bool selected, bool locked, const char* tip, bool draw,
                       int sprite, Color tint) {
    float textX = r.x + HUD_PAD;
    if (sprite >= 0 && draw) {   // the picture, then the label after it
        textX += HUD_ICON + 4;
        bool clicked = false;
        if (!locked) clicked = HudButton(r, "", selected, tip, draw);
        else {
            DrawRectangleRec(r, (Color){25, 25, 25, 200});
            DrawRectangleLinesEx(r, 1, (Color){70, 70, 70, 255});
            tint = (Color){90, 90, 90, 255};
            if (CheckCollisionPointRec(GetMousePosition(), r)) { ui_set_hovered(); if (tip) ui_set_tooltip(tip); }
        }
        Rectangle dest = {r.x + HUD_PAD - 3, r.y + (HUD_BUTTON_H - HUD_ICON) / 2.0f, HUD_ICON, HUD_ICON};
        DrawTexturePro(atlas, SpriteGetRect(sprite), dest, (Vector2){0, 0}, 0, tint);
        DrawTextShadow(label, (int)textX, (int)(r.y + (HUD_BUTTON_H - HUD_FONT) / 2.0f + HUD_TEXT_DY), HUD_FONT,
                       locked ? (Color){110, 110, 110, 255} : WHITE);
        return clicked;
    }
    if (!locked) return HudButton(r, label, selected, tip, draw);
    if (!draw) return false;
    DrawRectangleRec(r, (Color){25, 25, 25, 200});
    DrawRectangleLinesEx(r, 1, (Color){70, 70, 70, 255});
    DrawTextShadow(label, (int)(r.x + HUD_PAD), (int)(r.y + (HUD_BUTTON_H - HUD_FONT) / 2.0f + HUD_TEXT_DY), HUD_FONT, (Color){110, 110, 110, 255});
    if (CheckCollisionPointRec(GetMousePosition(), r)) { ui_set_hovered(); if (tip) ui_set_tooltip(tip); }
    return false;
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

// Buttons from x0 to xMax, wrapping onto more rows when they don't fit (the last row at y, the
// rows above it); keys (may be NULL) are underlined. Returns the index clicked, or -1; *top is
// the first row's y.
static int ChoiceRow(float x0, float xMax, float y, int count, const char* const* labels, const bool* selected,
                     const bool* locked, const char* const* tips, const char* keys, const int* sprites,
                     const Color* tints, bool draw, float* right, float* top) {
    float rowH = HUD_BUTTON_H + HUD_GAP;
    int rows = 1;
    float x = x0;
    for (int i = 0; i < count; i++) {
        float w = ButtonWidth(labels[i]) + (sprites && sprites[i] >= 0 ? HUD_ICON + 4 : 0);
        if (x > x0 && x + w > xMax) { rows++; x = x0; }
        x += w + HUD_GAP;
    }
    float rowY = y - (rows - 1) * rowH;
    *top = rowY;
    *right = x0;
    x = x0;
    int clicked = -1;
    for (int i = 0; i < count; i++) {
        int sprite = sprites ? sprites[i] : -1;
        float shift = sprite >= 0 ? HUD_ICON + 4 : 0;
        float w = ButtonWidth(labels[i]) + shift;
        if (x > x0 && x + w > xMax) { x = x0; rowY += rowH; }
        Rectangle r = {x, rowY, w, HUD_BUTTON_H};
        if (ToolButton(r, labels[i], selected[i], locked[i], tips[i], draw, sprite, tints ? tints[i] : WHITE)) clicked = i;
        if (draw && keys && keys[i]) KeyUnderline(r, labels[i], keys[i], locked[i] ? (Color){110, 110, 110, 255} : WHITE, shift);
        x += w + HUD_GAP;
        if (x > *right) *right = x;
    }
    return clicked;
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
        DrawRectangleRec(r, on ? BAR_SEL : hover ? BAR_BTN_HOVER : BAR_BTN);
        DrawTextShadow(halves[k], (int)(hx + 8), (int)(y + (h - (HUD_FONT - 2)) / 2), HUD_FONT - 2, on ? WHITE : BAR_TEXT_DIM);
        if (hover) {
            ui_set_hovered();
            ui_set_tooltip(k == 0 ? "Build tools work at once (dev)" : "Build tools make orders the workers carry out");
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); if (!on) InputMode_FlipHow(); }
        }
        hx += w;
    }
    DrawRectangleLinesEx((Rectangle){x, y, total, h}, 1, BAR_BTN_LINE);
    return total;
}

// The open tab's panel above the tabs row; returns its top y, widens *rightmost
static float ToolPanel(float x0, float xMax, float rowsBase, const GameToolContext* ctx, bool draw, float* rightmost) {
    float rowH = HUD_BUTTON_H + HUD_GAP;
    float y = rowsBase - rowH;   // the bottom row of the panel
    InputAction picked = PickedTool();
    const char* labels[BAR_MAX_TOOLS];
    bool selected[BAR_MAX_TOOLS], locked[BAR_MAX_TOOLS];
    const char* tips[BAR_MAX_TOOLS];
    static char tipText[BAR_MAX_TOOLS][64];
    char keys[BAR_MAX_TOOLS];
    BarTool tools[BAR_MAX_TOOLS];
    float right = x0, rowsTop = y;

    const char* groups[BAR_MAX_GROUPS];
    int groupCount = TabGroups(openTab, ctx, groups);
    if (groupCount == 0) return rowsBase;
    bool groupOk = false;
    for (int g = 0; g < groupCount; g++) if (openGroupSet && SameGroup(groups[g], openGroup)) groupOk = true;
    if (!groupOk) { openGroup = groups[0]; openGroupSet = true; }

    ToolPlace pickedPlace = ActionPlace(picked);
    bool showPicked = picked != ACTION_NONE && (int)pickedPlace.tab == openTab && SameGroup(pickedPlace.group, openGroup);
    const ActionOption* o = showPicked ? GetActionOption(inputAction) : NULL;
    // A group that lists a tool's recipes as its tools (Furniture) already shows the choices
    int groupToolCount = GroupTools(openTab, openGroup, ctx, tools);
    if (groupToolCount > 0 && tools[0].recipe >= 0) o = NULL;

    if (o) {
        // A picked tool with an option: its name, then its choices
        float x = x0, w;
        char toolName[40];
        ToolBarLabel(GetActionDef(picked)->barDisplayText, toolName, sizeof(toolName));
        char nameLabel[48];
        snprintf(nameLabel, sizeof(nameLabel), "%s:", toolName);
        TextButton(x, y, nameLabel, true, false, &w);   // its width; drawn on the first row below
        x += w + HUD_GAP;
        int count = o->count(o->ctx), cur = o->get(o->ctx), n = 0;
        int index[BAR_MAX_TOOLS], sprites[BAR_MAX_TOOLS];
        Color tints[BAR_MAX_TOOLS];
        static char optLabel[BAR_MAX_TOOLS][48];
        for (int i = 0; i < count && n < BAR_MAX_TOOLS; i++) {
            const char* needs = NULL;
            GameToolState st = o->recipeAt ? ToolStateNow(picked, o->recipeAt(o->ctx, i), ctx, &needs) : TOOL_OFFERED;
            if (st == TOOL_HIDDEN) continue;
            if (o->style == OPT_NUMBERED && i < 9) snprintf(optLabel[n], sizeof(optLabel[n]), "%d %s", i + 1, BarLower(o->nameAt(o->ctx, i)));
            else snprintf(optLabel[n], sizeof(optLabel[n]), "%s", BarLower(o->nameAt(o->ctx, i)));
            labels[n] = optLabel[n];
            selected[n] = i == cur;
            locked[n] = st == TOOL_LOCKED;
            snprintf(tipText[n], sizeof(tipText[n]), "Needs %s", needs ? needs : "more");
            tips[n] = locked[n] ? tipText[n] : NULL;
            if (!BarChoiceSprite(o, i, &sprites[n], &tints[n])) sprites[n] = -1;
            index[n++] = i;
        }
        int c = ChoiceRow(x, xMax, y, n, labels, selected, locked, tips, NULL, sprites, tints, draw, &right, &rowsTop);
        if (c >= 0) o->set(o->ctx, index[c]);
        if (TextButton(x0, rowsTop, nameLabel, true, draw, &w)) InputMode_ExitToNormal();   // back to the tools
    } else {
        // The group's tools (the picked one marked)
        int n = GroupTools(openTab, openGroup, ctx, tools);
        int sprites[BAR_MAX_TOOLS];
        Color tints[BAR_MAX_TOOLS];
        for (int i = 0; i < n; i++) {
            labels[i] = tools[i].label;
            selected[i] = showPicked && tools[i].action == picked &&
                          (tools[i].recipe < 0 || IsBuildRecipeSelected(tools[i].recipe));
            locked[i] = tools[i].state == TOOL_LOCKED;
            snprintf(tipText[i], sizeof(tipText[i]), "Needs %s", tools[i].needs ? tools[i].needs : "more");
            tips[i] = locked[i] ? tipText[i] : NULL;
            keys[i] = tools[i].key;
            if (!BarToolSprite(tools[i].action, tools[i].recipe, &sprites[i], &tints[i])) sprites[i] = -1;
        }
        int c = ChoiceRow(x0, xMax, y, n, labels, selected, locked, tips, keys, sprites, tints, draw, &right, &rowsTop);
        if (c >= 0) {
            if (selected[c]) InputMode_ExitToNormal();   // click the picked tool again: put it down
            else PickTool(&tools[c]);
        }
    }
    if (right > *rightmost) *rightmost = right;
    y = rowsTop - rowH;

    // The groups (the same row whether a tool is picked or not), the now / order switch
    float x = x0;
    for (int g = 0; g < groupCount; g++) {
        float w;
        if (TextButton(x, y, BarLower(groups[g] ? groups[g] : "Other"), SameGroup(groups[g], openGroup), draw, &w)) {
            if (inputAction != ACTION_NONE) InputMode_ExitToNormal();
            openGroup = groups[g]; openGroupSet = true;        }
        x += w + HUD_PAD;
    }
    if (devUI) {   // how build tools work: now (instant) or by order
        float w;
        w = NowOrderSwitch(x + 20, y, draw);
        x += 20 + w;
    }
    if (x > *rightmost) *rightmost = x;
    return y;
}

// The picked tool's mouse hints, right-aligned just above the view strip (not in the bar,
// so the bar doesn't move when a tool is picked)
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

// Where the hints start (left edge), or the screen width without hints
static float ToolHintsLeft(void) {
    char hints[200];
    int w = ToolHintsText(hints, sizeof(hints));
    return w > 0 ? GetScreenWidth() - STRIP_MARGIN - 4 - w : (float)GetScreenWidth();
}

static void DrawToolHints(void) {
    char hints[200];
    if (ToolHintsText(hints, sizeof(hints)) == 0) return;
    Rectangle strip = ViewStripRect();
    int font = HINTS_FONT;
    float y = strip.y - font - 8;
    float x = GetScreenWidth() - STRIP_MARGIN - 4 - MeasureTextUI(hints, font);
    DrawTextShadow(hints, (int)x, (int)y, font, (Color){150, 150, 150, 255});
    if (inputAction >= ACTION_DRAW_SOIL_DIRT && inputAction <= ACTION_DRAW_SOIL_PEAT)
        DrawSoilPileRadius(GetScreenWidth() - 260.0f, y - 24);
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
        if (openTab != t) { SetOpenTab(t); return true; }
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

// The panel behind the open tab's rows (set by DrawPlayHudTabs before drawing the bar)
static bool panelOpen = false;
static float panelBottom = 0;
static float lastRowsBase = 0;

// Returns the screen area the HUD covers
static Rectangle Layout(bool draw) {
    float screenW = (float)GetScreenWidth();
    float screenH = (float)GetScreenHeight();
    float tabsY = screenH - HUD_BUTTON_H - HUD_MARGIN;
    GameToolContext ctx = GameToolContextNow();
    if (draw) SyncOpenTab();

    // Tab strip
    int moverTotal = CountActiveMovers();
    int animalTotal = CountActiveAnimals();
    bool faces = moverTotal > 0 && moverTotal <= HUD_MAX_FACES;
    if (openTab >= 0 && !TabVisible(openTab, &ctx)) openTab = -1;
    float x = HUD_MARGIN;
    for (int t = TOOLTAB_BUILD; t < TOOLTAB_COUNT; t++) {
        if (!TabVisible(t, &ctx)) continue;
        int count = (t != TOOLTAB_PEOPLE) ? 0 : moverTotal + animalTotal;
        const char* name = BarLower(ToolTabName((ToolTab)t));
        const char* label = count > 0 ? TextFormat("%s (%d)", name, count) : name;
        float w = ButtonWidth(label);
        Rectangle tr = {x, tabsY, w, HUD_BUTTON_H};
        if (openTab == t && panelOpen) {
            // The open tab: in the panel's colour, reaching up into it (a folder tab)
            if (draw) {
                DrawRectangleRec((Rectangle){tr.x, panelBottom, tr.width, tr.y + tr.height - panelBottom}, BAR_PANEL);
                DrawTextShadow(label, (int)(tr.x + HUD_PAD), (int)(tr.y + (HUD_BUTTON_H - HUD_FONT) / 2.0f + HUD_TEXT_DY), HUD_FONT, WHITE);
                if (CheckCollisionPointRec(GetMousePosition(), tr)) {
                    ui_set_hovered();
                    ui_set_tooltip(tabTips[t]);
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); SetOpenTab(-1); }
                }
            }
        } else if (HudButton(tr, label, openTab == t, tabTips[t], draw)) SetOpenTab(openTab == t ? -1 : t);
        if (draw) KeyUnderline(tr, label, ToolTabKey((ToolTab)t), WHITE, 0);
        x += w + HUD_GAP;
    }
    float rowsBase = tabsY;   // the tab rows open above this
    lastRowsBase = rowsBase;
    float stripRight = x;
    Rectangle area = {HUD_MARGIN, rowsBase, stripRight - HUD_MARGIN, screenH - HUD_MARGIN - rowsBase};
    if (openTab < 0) return area;

    float xMax = screenW - HUD_RIGHT_KEEP;
    float hintsLeft = ToolHintsLeft() - 16;   // the bar stops short of the mouse hints
    if (xMax > hintsLeft) xMax = hintsLeft;
    if (xMax < stripRight) xMax = stripRight;
    float rightmost = stripRight;

    if (openTab != TOOLTAB_PEOPLE) {
        float top = ToolPanel(HUD_MARGIN, xMax, rowsBase, &ctx, draw, &rightmost);
        area.y = top;
        area.width = rightmost - HUD_MARGIN;
        area.height = screenH - HUD_MARGIN - top;
        return area;
    }

    // People: row(s) above the tabs, laid out bottom row first, wrapping upwards
    RowLayout L = {HUD_MARGIN, xMax, HUD_MARGIN, rowsBase - HUD_BUTTON_H - HUD_GAP, rowsBase, 1};

    if (openTab == TOOLTAB_PEOPLE) {
        int shown = 0;
        for (int i = 0; i < moverCount && shown < HUD_MAX_ROSTER; i++) {
            if (!movers[i].active) continue;
            const char* name = MoverDisplayName(i);
            const char* label = movers[i].isDrafted ? TextFormat("[D] %s", name) : name;
            Rectangle r = Place(&L, ButtonWidth(label));
            bool selected = selection.kind == SEL_MOVER && selection.idx == i;
            if (HudButton(r, label, selected, NULL, draw)) FocusMover(i);
            if (r.x + r.width > rightmost) rightmost = r.x + r.width;
            shown++;
        }
        if (shown == 0 && !faces) {
            const char* none = "Nobody here yet";
            Rectangle r = Place(&L, ButtonWidth(none));
            if (draw) DrawTextShadow(none, (int)(r.x + HUD_PAD), (int)(r.y + 6), HUD_FONT, GRAY);
            if (r.x + r.width > rightmost) rightmost = r.x + r.width;
        }

        // Animals on their own row(s) above the people
        if (animalTotal > 0) {
            if (shown > 0) NewRow(&L);
            int shownAnimals = 0;
            for (int i = 0; i < animalCount && shownAnimals < HUD_MAX_ANIMALS; i++) {
                if (!animals[i].active) continue;
                const char* label = TextFormat("%s %d", animals[i].type == ANIMAL_PREDATOR ? "Predator" : "Grazer", i);
                Rectangle r = Place(&L, ButtonWidth(label));
                bool selected = selection.kind == SEL_ANIMAL && selection.idx == i;
                if (HudButton(r, label, selected, NULL, draw)) FocusAnimal(i);
                if (r.x + r.width > rightmost) rightmost = r.x + r.width;
                shownAnimals++;
            }
            if (animalTotal > shownAnimals) {
                const char* more = TextFormat("+%d more", animalTotal - shownAnimals);
                Rectangle r = Place(&L, ButtonWidth(more));
                if (draw) DrawTextShadow(more, (int)(r.x + HUD_PAD), (int)(r.y + 6), HUD_FONT, GRAY);
                if (r.x + r.width > rightmost) rightmost = r.x + r.width;
            }
        }
    }

    area.y = L.top;
    area.width = rightmost - HUD_MARGIN;
    area.height = screenH - HUD_MARGIN - L.top;
    return area;
}

// Width of a row of n faces
static float FaceRowWidth(int n) { return n * HUD_FACE + (n - 1) * HUD_FACE_GAP; }

// The face strip, top centre: one face per person, HUD_FACES_ROW per row (none past HUD_MAX_FACES)
Rectangle FaceStripRect(void) {
    int n = CountActiveMovers();
    if (n <= 0 || n > HUD_MAX_FACES) return (Rectangle){0};
    int rows = (n + HUD_FACES_ROW - 1) / HUD_FACES_ROW;
    float w = FaceRowWidth(n < HUD_FACES_ROW ? n : HUD_FACES_ROW);
    return (Rectangle){(GetScreenWidth() - w) / 2.0f, HUD_MARGIN, w, rows * HUD_FACE + (rows - 1) * HUD_FACE_GAP};
}

static void DrawFaceStrip(void) {
    Rectangle s = FaceStripRect();
    if (s.width <= 0) return;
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

// Where the top-centre lines (town, messages) start: under the faces when there are any
float TopCentreY(void) {
    Rectangle s = FaceStripRect();
    return s.width > 0 ? s.y + s.height + 6 : 6;
}

Rectangle PlayHudRect(void) {
    Rectangle a = Layout(false);
    if (openTab >= 0 && a.y < lastRowsBase) {   // the panel's padding blocks clicks too
        a.x -= BAR_PANEL_PAD; a.y -= BAR_PANEL_PAD; a.width += BAR_PANEL_PAD * 2; a.height += BAR_PANEL_PAD;
    }
    return a;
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

void DrawPlayHudTabs(void) {
    SyncOpenTab();
    // Lay the bar out once without drawing for the panel's size, draw the panel, then the bar on it
    Rectangle a = Layout(false);
    panelOpen = openTab >= 0 && a.y < lastRowsBase;
    if (panelOpen) {
        panelBottom = lastRowsBase;
        Rectangle p = {a.x - BAR_PANEL_PAD, a.y - BAR_PANEL_PAD, a.width + BAR_PANEL_PAD * 2,
                       panelBottom - (a.y - BAR_PANEL_PAD)};
        DrawRectangleRec(p, BAR_PANEL);
    }
    Layout(true);
    DrawFaceStrip();
    DrawToolHints();
}

// ---- The view strip, bottom right, one row (docs/todo/ui-redesign.md "Plan 2026-11-30") ----
//
//   Z 1/15 < >   Idle 0   [V] Front View   [?]
//
// The bottom bar (dev UI) and the play HUD tabs keep left of it; the inspector panel sits above.
#define STRIP_FONT   16
#define STRIP_GAP    14
#define STRIP_ARROW  20

typedef struct {
    Rectangle all, zDown, zUp, front, help;
    float zX, idleX, textY;
    char zText[24], idleText[24], frontText[24];
} ViewStrip;

static ViewStrip StripLayout(void) {
    ViewStrip s;
    float screenW = (float)GetScreenWidth(), screenH = (float)GetScreenHeight();
    snprintf(s.zText, sizeof(s.zText), "Z %d/%d", currentViewZ, gridDepth - 1);
    snprintf(s.idleText, sizeof(s.idleText), "Idle %d", idleMoverCount);
    snprintf(s.frontText, sizeof(s.frontText), "%s", frontViewMode ? "[V] Top Down" : "[V] Front View");
    float y = screenH - STRIP_MARGIN - HUD_BUTTON_H;
    s.textY = y + (HUD_BUTTON_H - STRIP_FONT) / 2.0f;
    // right to left
    float x = screenW - STRIP_MARGIN - HUD_BUTTON_H;
    s.help = (Rectangle){x, y, HUD_BUTTON_H, HUD_BUTTON_H};
    float fw = (float)MeasureTextUI(s.frontText, STRIP_FONT) + 16;
    x -= HUD_GAP + fw;
    s.front = (Rectangle){x, y, fw, HUD_BUTTON_H};
    x -= STRIP_GAP + MeasureTextUI(s.idleText, STRIP_FONT);
    s.idleX = x;
    x -= STRIP_GAP + STRIP_ARROW;
    s.zUp = (Rectangle){x, y, STRIP_ARROW, HUD_BUTTON_H};
    x -= STRIP_ARROW;
    s.zDown = (Rectangle){x, y, STRIP_ARROW, HUD_BUTTON_H};
    x -= 4 + MeasureTextUI(s.zText, STRIP_FONT);
    s.zX = x;
    x -= 8;
    s.all = (Rectangle){x, y, screenW - STRIP_MARGIN - x, HUD_BUTTON_H};
    return s;
}

Rectangle ViewStripRect(void) { return StripLayout().all; }

// A clickable bit of the strip: draws its hover look, true when clicked
static bool StripHit(Rectangle r, bool enabled) {
    if (!enabled || !CheckCollisionPointRec(GetMousePosition(), r)) return false;
    ui_set_hovered();
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    ui_consume_click();
    return true;
}

void DrawViewStrip(void) {
    ViewStrip s = StripLayout();
    Vector2 m = GetMousePosition();
    DrawRectangleRec(s.all, (Color){20, 20, 20, 170});

    DrawTextShadow(s.zText, (int)s.zX, (int)s.textY, STRIP_FONT, SKYBLUE);
    bool canDown = currentViewZ > 0, canUp = currentViewZ < gridDepth - 1;
    DrawTextShadow("<", (int)(s.zDown.x + 5), (int)s.textY, STRIP_FONT,
                   !canDown ? DARKGRAY : CheckCollisionPointRec(m, s.zDown) ? WHITE : SKYBLUE);
    DrawTextShadow(">", (int)(s.zUp.x + 5), (int)s.textY, STRIP_FONT,
                   !canUp ? DARKGRAY : CheckCollisionPointRec(m, s.zUp) ? WHITE : SKYBLUE);
    if (StripHit(s.zDown, canDown)) currentViewZ--;
    if (StripHit(s.zUp, canUp)) currentViewZ++;

    DrawTextShadow(s.idleText, (int)s.idleX, (int)s.textY, STRIP_FONT, LIGHTGRAY);

    bool frontHover = CheckCollisionPointRec(m, s.front);
    DrawRectangleRec(s.front, frontHover ? (Color){80, 80, 80, 200} : (Color){40, 40, 40, 180});
    DrawRectangleLinesEx(s.front, 1, frontHover ? WHITE : GRAY);
    DrawTextShadow(s.frontText, (int)(s.front.x + 8), (int)s.textY, STRIP_FONT, frontHover ? WHITE : LIGHTGRAY);
    if (StripHit(s.front, true)) {
        frontViewMode = !frontViewMode;
        if (frontViewMode) frontViewY = gridHeight / 2;
    }

    bool helpHover = CheckCollisionPointRec(m, s.help);
    DrawRectangleRec(s.help, helpHover ? DARKGRAY : (Color){40, 40, 40, 255});
    DrawRectangleLinesEx(s.help, 1, GRAY);
    DrawTextShadow("?", (int)(s.help.x + 9), (int)s.textY, STRIP_FONT, helpHover ? WHITE : LIGHTGRAY);
    if (StripHit(s.help, true)) showHelpPanel = !showHelpPanel;
}
