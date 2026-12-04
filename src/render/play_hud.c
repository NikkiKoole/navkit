// play_hud.c - The tool column (dev UI on or off), the tool strip, the face strip and the view strip.
//
// docs/todo/ui-redesign.md "Plan 2026-12-04". Left edge, bottom up: the tool column, one icon per
// group of the tool tree (build / objects / orders / dev), people last; click an icon: its tool
// last used is picked and the flyout of the group's tools opens right of it. Top centre while a
// tool is picked: the tool strip (its name, its choices, now/order with the dev UI, its mouse
// hints). Under it the faces.
//
//   [#]  [wall ] [floor] [door ] ...            wall:  [1 stone] [2 wood] ...  [now|order]
//   [.]                                                l-drag place - r-drag erase - esc back
//   ---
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
//
// Layout() runs twice per frame, like the inspector panel: from main.c before
// input (draw == false) to know which screen areas to keep clicks out of, and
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
#define HUD_MAX_ROSTER 40
#define HUD_MAX_ANIMALS 12   // wild herds can be big: show the first few
#define HUD_FACES_ROW   16   // faces per row of the face strip
#define HUD_MAX_FACES   32   // more people than this (two full rows): names in People instead of faces
#define HUD_FACE        36   // a face tile
#define HUD_FACE_GAP    4

static int openTab = -1;              // ToolTab, or -1 when all tabs are closed
static const char* openGroup = NULL;  // the open tab's group (a registry group string, NULL = "Other")
static bool openGroupSet = false;     // false: the tab's first group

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

// The picked tool's mouse hints (the second line of the tool strip)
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

// ---- The tool strip, top centre (docs/todo/ui-redesign.md "Plan 2026-12-04") ----
//
//   wall:  [1 stone] [2 wood] [3 dirt] ...   [now|order]
//          l-drag place  -  r-drag erase  -  esc back
//
// Only while a tool is picked. Its choices wrap downwards; the faces and messages move under it.
#define TOOLSTRIP_TOP        HUD_MARGIN
#define TOOLSTRIP_KEEP_LEFT  250   // FPS, the speed buttons
#define TOOLSTRIP_KEEP_RIGHT 170   // the clock

static Rectangle ToolStrip(const GameToolContext* ctx, bool draw) {
    InputAction picked = PickedTool();
    if (picked == ACTION_NONE) return (Rectangle){0};
    float availL = TOOLSTRIP_KEEP_LEFT, availR = GetScreenWidth() - (float)TOOLSTRIP_KEEP_RIGHT;
    if (availR - availL < 300) { availL = HUD_MARGIN; availR = GetScreenWidth() - (float)HUD_MARGIN; }
    float avail = availR - availL;

    char toolName[40], nameLabel[48];
    ToolBarLabel(GetActionDef(picked)->barDisplayText, toolName, sizeof(toolName));
    snprintf(nameLabel, sizeof(nameLabel), "%s:", toolName);

    // Its choices (its option); a group that lists the recipes as its tools (Furniture) has them in the flyout
    const ActionOption* o = GetActionOption(inputAction);
    ToolPlace place = ActionPlace(picked);
    BarTool tools[BAR_MAX_TOOLS];
    int groupCount = GroupTools(place.tab, place.group, ctx, tools);
    if (groupCount > 0 && tools[0].recipe >= 0) {
        o = NULL;
        for (int i = 0; i < groupCount; i++)   // the piece's own name
            if (IsBuildRecipeSelected(tools[i].recipe)) snprintf(nameLabel, sizeof(nameLabel), "%s:", tools[i].label);
    }
    const char* labels[BAR_MAX_TOOLS];
    bool selected[BAR_MAX_TOOLS], locked[BAR_MAX_TOOLS];
    const char* tips[BAR_MAX_TOOLS];
    static char tipText[BAR_MAX_TOOLS][64];
    static char optLabel[BAR_MAX_TOOLS][48];
    int index[BAR_MAX_TOOLS], sprites[BAR_MAX_TOOLS];
    Color tints[BAR_MAX_TOOLS];
    int n = 0;
    if (o) {
        int count = o->count(o->ctx), cur = o->get(o->ctx);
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
    }

    // Measure: the name, the choices (wrapping), the now / order switch at the end
    float nameW = (float)MeasureTextUI(nameLabel, HUD_FONT) + 8;
    bool how = devUI && GetActionDef(picked)->twin != ACTION_NONE;
    float howW = how ? NowOrderSwitch(0, 0, false) : 0;
    float lead = nameW + HUD_GAP, tail = how ? howW + 12 : 0;
    float right = lead, top = 0;
    if (n > 0) ChoiceRow(lead, avail - tail, 0, n, labels, selected, locked, tips, NULL, sprites, tints, false, &right, &top);
    float width = (n > 0 ? right - HUD_GAP : nameW) + tail;
    float rowsH = -top + HUD_BUTTON_H;
    char hints[200];
    float hintsW = (float)ToolHintsText(hints, sizeof(hints));
    if (hintsW > width) width = hintsW < avail ? hintsW : avail;
    float x0 = availL + (avail > width ? (avail - width) / 2 : 0);
    float y0 = TOOLSTRIP_TOP;
    bool soil = inputAction >= ACTION_DRAW_SOIL_DIRT && inputAction <= ACTION_DRAW_SOIL_PEAT;
    float height = rowsH + (hintsW > 0 ? HINTS_FONT + 8 : 0) + (soil ? 24 : 0);
    Rectangle area = {x0 - BAR_PANEL_PAD, y0 - BAR_PANEL_PAD, width + BAR_PANEL_PAD * 2, height + BAR_PANEL_PAD * 2};
    if (!draw) return area;

    DrawRectangleRec(area, BAR_PANEL);
    float w;
    if (TextButton(x0, y0, nameLabel, true, true, &w)) InputMode_ExitToNormal();   // click the name: put the tool down
    if (n > 0) {
        float r2, t2;
        int c = ChoiceRow(x0 + lead, x0 + avail - tail, y0 - top, n, labels, selected, locked, tips, NULL, sprites, tints, true, &r2, &t2);
        if (c >= 0) o->set(o->ctx, index[c]);
    }
    if (how) NowOrderSwitch(x0 + width - howW, y0, true);
    float hy = y0 + rowsH + 6;
    if (hintsW > 0) DrawTextShadow(hints, (int)(x0 + (width - hintsW) / 2), (int)hy, HINTS_FONT, (Color){150, 150, 150, 255});
    if (soil) DrawSoilPileRadius(x0 + (width - 240) / 2, hy + HINTS_FONT + 6);
    return area;
}

// ---- The tool column, left edge (docs/todo/ui-redesign.md "Plan 2026-12-04") ----
//
//   [#]  structure    one icon per group of the tool tree, a gap between tabs
//   [.]  zones        (build / objects / orders / dev); the icon shows the tool last used
//   ---               in its group; click: pick that tool and open the flyout of its
//   [*]  workshops    variants to the right; the picked tool's group is lit.
//   ...
//   [:)] people       last: the roster (people, then animals)
//
// The flyout is the open tab + group (openTab / openGroup), so the keys (b o r p d, then a
// tool's letter) work as they did with the bottom bar. Anchored to the bottom left.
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

// The tool last used in each group: the icon shows it, a click picks it
typedef struct { int tab; const char* group; InputAction action; int recipe; } LastTool;
static LastTool lastTools[COL_MAX];
static int lastToolCount = 0;

static void RememberPicked(void) {
    InputAction picked = PickedTool();
    if (picked == ACTION_NONE) return;
    ToolPlace p = ActionPlace(picked);
    if (p.tab == TOOLTAB_NONE) return;
    int recipe = -1;
    GameToolContext ctx = GameToolContextNow();
    BarTool tools[BAR_MAX_TOOLS];
    int n = GroupTools(p.tab, p.group, &ctx, tools);
    for (int i = 0; i < n; i++) if (tools[i].recipe >= 0 && IsBuildRecipeSelected(tools[i].recipe)) recipe = tools[i].recipe;
    int k = 0;
    while (k < lastToolCount && !(lastTools[k].tab == (int)p.tab && SameGroup(lastTools[k].group, p.group))) k++;
    if (k == lastToolCount) { if (lastToolCount >= COL_MAX) return; lastToolCount++; }
    lastTools[k] = (LastTool){p.tab, p.group, picked, recipe};
}

// Which of a group's tools its icon stands for: the last used, else the first one offered
static int GroupFace(int tab, const char* group, const BarTool* tools, int n) {
    for (int k = 0; k < lastToolCount; k++) {
        if (lastTools[k].tab != tab || !SameGroup(lastTools[k].group, group)) continue;
        for (int i = 0; i < n; i++)
            if (tools[i].action == lastTools[k].action && tools[i].recipe == lastTools[k].recipe) return i;
    }
    for (int i = 0; i < n; i++) if (tools[i].state != TOOL_LOCKED) return i;
    return 0;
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
    // Bottom-anchored: lay out from the top of the column down
    float h = 0;
    for (int i = 0; i < n; i++) h += (out[i].breakBefore ? COL_BREAK : 0) + COL_ICON + (i > 0 ? COL_GAP : 0);
    float y = GetScreenHeight() - HUD_MARGIN - h;
    for (int i = 0; i < n; i++) {
        if (i > 0) y += COL_GAP;
        if (out[i].breakBefore) y += COL_BREAK;
        out[i].r = (Rectangle){HUD_MARGIN, y, COL_ICON, COL_ICON};
        y += COL_ICON;
    }
    return n;
}

static bool FlyoutOpenFor(const ColEntry* e) {
    return openTab == e->tab && (e->tab == TOOLTAB_PEOPLE || (openGroupSet && SameGroup(openGroup, e->group)));
}

// Open a group's flyout, or close it when it is open
static void ToggleFlyout(const ColEntry* e, const GameToolContext* ctx) {
    if (FlyoutOpenFor(e)) { openTab = -1; return; }
    openTab = e->tab;
    openGroup = e->group;
    openGroupSet = true;
    if (e->tab == TOOLTAB_PEOPLE) return;
    // Pick the group's tool, the one last used (Photoshop), unless one of the group is in hand
    InputAction picked = PickedTool();
    ToolPlace p = ActionPlace(picked);
    if (picked != ACTION_NONE && (int)p.tab == e->tab && SameGroup(p.group, e->group)) return;
    BarTool tools[BAR_MAX_TOOLS];
    int n = GroupTools(e->tab, e->group, ctx, tools);
    if (n == 0) return;
    int f = GroupFace(e->tab, e->group, tools, n);
    if (tools[f].state != TOOL_LOCKED) PickTool(&tools[f]);
}

// A short stand-in for a tool without a sprite: its label's first letters
static void IconText(Rectangle r, const char* label, Color c) {
    char s[4] = {0};
    int k = 0;
    for (int i = 0; label[i] && k < 3; i++) if (label[i] != ' ') s[k++] = label[i];
    int font = 14;
    int w = MeasureTextUI(s, font);
    DrawTextShadow(s, (int)(r.x + (r.width - w) / 2), (int)(r.y + (r.height - font) / 2 + HUD_TEXT_DY), font, c);
}

static void ColumnIcon(const ColEntry* e, const GameToolContext* ctx, bool draw) {
    if (!draw) return;
    Rectangle r = e->r;
    InputAction picked = PickedTool();
    ToolPlace p = ActionPlace(picked);
    bool active = e->tab != TOOLTAB_PEOPLE && picked != ACTION_NONE && (int)p.tab == e->tab && SameGroup(p.group, e->group);
    bool open = FlyoutOpenFor(e);
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, active ? BAR_SEL : hover || open ? BAR_BTN_HOVER : BAR_BTN);
    DrawRectangleLinesEx(r, active || open ? 2 : 1, active ? BAR_SEL_LINE : open || hover ? WHITE : BAR_BTN_LINE);
    Rectangle inner = {r.x + 4, r.y + 4, r.width - 8, r.height - 8};
    char tip[96];
    if (e->tab == TOOLTAB_PEOPLE) {
        int first = -1;
        for (int i = 0; i < moverCount && first < 0; i++) if (movers[i].active) first = i;
        if (first >= 0) DrawMoverFaceIcon(first, inner);
        else DrawTexturePro(atlas, SpriteGetRect(SPRITE_head), inner, (Vector2){0, 0}, 0, BAR_TEXT_DIM);
        int count = CountActiveMovers() + CountActiveAnimals();
        if (count > 0) {
            const char* c = TextFormat("%d", count);
            DrawTextShadow(c, (int)(r.x + r.width - MeasureTextUI(c, 10) - 2), (int)(r.y + r.height - 12), 10, WHITE);
        }
        snprintf(tip, sizeof(tip), "people and animals (%c)", ToolTabKey(TOOLTAB_PEOPLE));
    } else {
        BarTool tools[BAR_MAX_TOOLS];
        int n = GroupTools(e->tab, e->group, ctx, tools);
        int f = n > 0 ? GroupFace(e->tab, e->group, tools, n) : 0;
        int sprite; Color tint;
        // Its face's picture, else the first one in the group that has one, else letters
        bool drawn = false;
        for (int k = -1; k < n && !drawn; k++) {
            int i = k < 0 ? f : k;
            if (n > 0 && BarToolSprite(tools[i].action, tools[i].recipe, &sprite, &tint)) {
                DrawTexturePro(atlas, SpriteGetRect(sprite), inner, (Vector2){0, 0}, 0, tint);
                drawn = true;
            }
        }
        if (!drawn) IconText(r, n > 0 ? tools[f].label : "?", WHITE);
        if (n > 1) DrawTriangle((Vector2){r.x + r.width - 2, r.y + r.height - 8}, (Vector2){r.x + r.width - 8, r.y + r.height - 2},
                                (Vector2){r.x + r.width - 2, r.y + r.height - 2}, open ? WHITE : BAR_TEXT_DIM);   // has variants
        snprintf(tip, sizeof(tip), "%s: %s (%c)", BarLower(e->group ? e->group : "other"), n > 0 ? tools[f].label : "",
                 ToolTabKey((ToolTab)e->tab));
    }
    if (!hover) return;
    ui_set_hovered();
    if (!open) ui_set_tooltip(tip);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); ToggleFlyout(e, ctx); }
}

// The open group's flyout right of its icon: its tools (or the roster), in as many columns as
// the screen's height needs. Returns its area (zero when none is open).
#define FLY_ROW (HUD_BUTTON_H + HUD_GAP)
static Rectangle Flyout(const ColEntry* e, const GameToolContext* ctx, bool draw) {
    const char* labels[BAR_MAX_TOOLS + HUD_MAX_ROSTER + HUD_MAX_ANIMALS];
    static char nameBuf[HUD_MAX_ROSTER + HUD_MAX_ANIMALS][48];
    int who[HUD_MAX_ROSTER + HUD_MAX_ANIMALS];   // people: mover index, animals: -1 - index
    BarTool tools[BAR_MAX_TOOLS];
    int n = 0;
    InputAction picked = PickedTool();
    if (e->tab == TOOLTAB_PEOPLE) {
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
        if (n == 0) { snprintf(nameBuf[0], sizeof(nameBuf[0]), "nobody here yet"); labels[0] = nameBuf[0]; who[0] = 0; n = 1; }
    } else {
        n = GroupTools(e->tab, e->group, ctx, tools);
        for (int i = 0; i < n; i++) labels[i] = tools[i].label;
    }
    if (n == 0) return (Rectangle){0};

    // Size: the widest item; columns as the height needs
    float itemW = 0;
    for (int i = 0; i < n; i++) {
        float w = ButtonWidth(labels[i]) + (e->tab == TOOLTAB_PEOPLE ? 0 : HUD_ICON + 4);
        if (w > itemW) itemW = w;
    }
    int maxRows = (int)((GetScreenHeight() - 2 * HUD_MARGIN) / FLY_ROW);
    if (maxRows < 1) maxRows = 1;
    int cols = (n + maxRows - 1) / maxRows;
    int rows = (n + cols - 1) / cols;
    float h = rows * FLY_ROW - HUD_GAP;
    float x0 = e->r.x + e->r.width + 8;
    float y0 = e->r.y;
    if (y0 + h > GetScreenHeight() - HUD_MARGIN) y0 = GetScreenHeight() - HUD_MARGIN - h;
    if (y0 < HUD_MARGIN) y0 = HUD_MARGIN;
    Rectangle area = {x0 - BAR_PANEL_PAD, y0 - BAR_PANEL_PAD, cols * (itemW + HUD_GAP) - HUD_GAP + BAR_PANEL_PAD * 2, h + BAR_PANEL_PAD * 2};
    if (!draw) return area;

    DrawRectangleRec(area, BAR_PANEL);
    for (int i = 0; i < n; i++) {
        Rectangle r = {x0 + (i / rows) * (itemW + HUD_GAP), y0 + (i % rows) * FLY_ROW, itemW, HUD_BUTTON_H};
        if (e->tab == TOOLTAB_PEOPLE) {
            int w = who[i];
            bool sel = w >= 0 ? selection.kind == SEL_MOVER && selection.idx == w : selection.kind == SEL_ANIMAL && selection.idx == -1 - w;
            if (CountActiveMovers() + CountActiveAnimals() == 0) {
                DrawTextShadow(labels[i], (int)(r.x + HUD_PAD), (int)(r.y + 6), HUD_FONT, GRAY);
            } else if (HudButton(r, labels[i], sel, NULL, true)) {
                if (w >= 0) FocusMover(w); else FocusAnimal(-1 - w);
                openTab = -1;
            }
            continue;
        }
        bool sel = tools[i].action == picked && (tools[i].recipe < 0 || IsBuildRecipeSelected(tools[i].recipe));
        bool locked = tools[i].state == TOOL_LOCKED;
        static char tipText[BAR_MAX_TOOLS][64];
        snprintf(tipText[i], sizeof(tipText[i]), "Needs %s", tools[i].needs ? tools[i].needs : "more");
        int sprite; Color tint;
        if (!BarToolSprite(tools[i].action, tools[i].recipe, &sprite, &tint)) sprite = -1;
        if (ToolButton(r, labels[i], sel, locked, locked ? tipText[i] : NULL, true, sprite, tint)) {
            if (sel) InputMode_ExitToNormal();   // the picked one again: put it down
            else PickTool(&tools[i]);
            openTab = -1;
        }
        KeyUnderline(r, labels[i], tools[i].key, locked ? (Color){110, 110, 110, 255} : WHITE, sprite >= 0 ? HUD_ICON + 4 : 0);
    }
    return area;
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

// The column, the open flyout and the tool strip; out[0] = column, out[1] = flyout, out[2] = strip
static void Layout(bool draw, Rectangle* out) {
    GameToolContext ctx = GameToolContextNow();
    if (draw) RememberPicked();
    if (openTab >= 0 && !TabVisible(openTab, &ctx)) openTab = -1;
    ColEntry entries[COL_MAX];
    int n = ColumnEntries(&ctx, entries);
    out[0] = (Rectangle){0};
    out[1] = (Rectangle){0};
    out[2] = ToolStrip(&ctx, draw);
    if (n == 0) return;
    float top = entries[0].r.y;
    out[0] = (Rectangle){HUD_MARGIN - 3, top - 3, COL_ICON + 6, GetScreenHeight() - HUD_MARGIN - top + 6};
    if (draw) DrawRectangleRec(out[0], (Color){20, 22, 30, 200});
    int open = -1;
    for (int i = 0; i < n; i++) {
        if (draw && entries[i].breakBefore) {   // a thin line between tabs
            float ly = entries[i].r.y - COL_BREAK / 2.0f - COL_GAP / 2.0f;
            DrawRectangle((int)entries[i].r.x + 6, (int)ly, COL_ICON - 12, 1, BAR_BTN_LINE);
        }
        if (FlyoutOpenFor(&entries[i])) open = i;
    }
    // The open tab without a group in the column (a key opened a tab): its first group
    if (open < 0 && openTab >= 0)
        for (int i = 0; i < n && open < 0; i++) if (entries[i].tab == openTab) { open = i; openGroup = entries[i].group; openGroupSet = true; }
    // The flyout first (its clicks win over the world), then the icons
    if (open >= 0) out[1] = Flyout(&entries[open], &ctx, draw);
    for (int i = 0; i < n; i++) ColumnIcon(&entries[i], &ctx, draw);
}

// Width of a row of n faces
static float FaceRowWidth(int n) { return n * HUD_FACE + (n - 1) * HUD_FACE_GAP; }

// The face strip, top centre: one face per person, HUD_FACES_ROW per row (none past HUD_MAX_FACES);
// under the tool strip while a tool is picked
Rectangle FaceStripRect(void) {
    int n = CountActiveMovers();
    if (n <= 0 || n > HUD_MAX_FACES) return (Rectangle){0};
    int rows = (n + HUD_FACES_ROW - 1) / HUD_FACES_ROW;
    float w = FaceRowWidth(n < HUD_FACES_ROW ? n : HUD_FACES_ROW);
    GameToolContext ctx = GameToolContextNow();
    Rectangle strip = ToolStrip(&ctx, false);
    float y = strip.height > 0 ? strip.y + strip.height + 6 : HUD_MARGIN;
    return (Rectangle){(GetScreenWidth() - w) / 2.0f, y, w, rows * HUD_FACE + (rows - 1) * HUD_FACE_GAP};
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

// Where the top-centre lines (town, messages) start: under the faces (or the tool strip)
float TopCentreY(void) {
    Rectangle s = FaceStripRect();
    if (s.width > 0) return s.y + s.height + 6;
    GameToolContext ctx = GameToolContextNow();
    Rectangle strip = ToolStrip(&ctx, false);
    return strip.height > 0 ? strip.y + strip.height + 6 : 6;
}

void PlayHudBlockRects(void) {
    Rectangle r[3];
    Layout(false, r);
    for (int i = 0; i < 3; i++) if (r[i].width > 0) ui_add_block_rect(r[i]);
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
    Rectangle r[3];
    Layout(true, r);
    DrawFaceStrip();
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
