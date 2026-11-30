// play_hud.c - The play HUD's tab bar and the face strip, bottom left (dev UI off).
//
//   [Huisje] [Boompje] [Beestje (2)]  [:)] [:|] [:)]    click a tab to open its row above it
//                                     ‾‾‾  ‾‾‾  ‾‾‾     a face per person: click = select + follow
//
// The face strip (up to HUD_MAX_FACES people): each face with a line in the colour of why it
// does what it does now (plan.h: own need / you asked / work / own idea), a dot when a need
// isn't fine, a yellow frame when selected, red when drafted; hover: name, now, needs. With
// the strip on, Beestje lists only the animals (and is hidden without any); a bigger group
// gets the old name list in Beestje instead of faces.
//
// Huisje (build) and Boompje (nature) show the active game's tools for that tab
// (GameDef.tools in src/core/games.c, each tool names its HudTab). Beestje shows
// the movers (click: select + follow) and animals (click: select + go there).
//
// Layout() runs twice per frame, like the inspector panel: from main.c before
// input (draw == false) to know which screen area to keep clicks out of, and
// from DrawPlayerHUD to draw and handle clicks.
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

Color DescToneColor(DescTone tone);   // tooltips.c
void DrawMoverFaceIcon(int i, Rectangle dest);   // rendering.c

#define HUD_MARGIN   10
#define HUD_BUTTON_H 28
#define HUD_GAP      4
#define HUD_FONT     16
#define HUD_PAD      12
#define HUD_RIGHT_KEEP 380   // keep the bottom right free for the inspector panel
#define HUD_MAX_ROSTER 40
#define HUD_MAX_ANIMALS 12   // wild herds can be big: show the first few
#define HUD_MAX_FACES   16   // more people than this: names in Beestje instead of faces
#define HUD_FACE        36   // a face tile
#define HUD_FACE_GAP    4

static int openTab = -1;   // HudTab, or -1 when all tabs are closed

static const char* const tabNames[HUD_TAB_COUNT] = {"Huisje", "Boompje", "Beestje"};
static const char* const tabTips[HUD_TAB_COUNT] = {
    "Build: stockpiles, zones, fires, beds",
    "Nature: gather, harvest, knap, explore",
    "People and animals: click one to select it and go there",
};

static float ButtonWidth(const char* label) {
    return (float)MeasureTextUI(label, HUD_FONT) + HUD_PAD * 2;
}

// One button; returns true when clicked (only when drawing)
static bool HudButton(Rectangle r, const char* label, bool selected, const char* tip, bool draw) {
    if (!draw) return false;
    bool hovered = CheckCollisionPointRec(GetMousePosition(), r);
    Color bg = selected ? (Color){60, 60, 80, 230} : hovered ? (Color){60, 60, 60, 230} : (Color){30, 30, 30, 220};
    DrawRectangleRec(r, bg);
    DrawRectangleLinesEx(r, 1, hovered ? WHITE : selected ? (Color){150, 150, 200, 255} : GRAY);
    DrawTextShadow(label, (int)(r.x + HUD_PAD), (int)(r.y + (HUD_BUTTON_H - HUD_FONT) / 2.0f), HUD_FONT,
                   selected ? YELLOW : WHITE);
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

static bool ToolActive(const GameTool* tool) {
    return inputAction == (InputAction)tool->action &&
           (tool->recipe < 0 || IsBuildRecipeSelected(tool->recipe));
}

// Returns the screen area the HUD covers
static Rectangle Layout(bool draw) {
    float screenW = (float)GetScreenWidth();
    float screenH = (float)GetScreenHeight();
    float tabsY = screenH - HUD_BUTTON_H - HUD_MARGIN;

    // Tab strip
    int moverTotal = CountActiveMovers();
    int animalTotal = CountActiveAnimals();
    bool faces = moverTotal > 0 && moverTotal <= HUD_MAX_FACES;
    if (faces && animalTotal == 0 && openTab == HUD_TAB_CREATURES) openTab = -1;
    float x = HUD_MARGIN;
    for (int t = 0; t < HUD_TAB_COUNT; t++) {
        if (t == HUD_TAB_CREATURES && faces && animalTotal == 0) continue;   // the faces show the people
        int count = (t != HUD_TAB_CREATURES) ? 0 : faces ? animalTotal : moverTotal + animalTotal;
        const char* label = count > 0 ? TextFormat("%s (%d)", tabNames[t], count) : tabNames[t];
        float w = ButtonWidth(label);
        if (HudButton((Rectangle){x, tabsY, w, HUD_BUTTON_H}, label, openTab == t, tabTips[t], draw))
            openTab = (openTab == t) ? -1 : t;
        x += w + HUD_GAP;
    }
    // Faces, right of the tabs, bottoms lined up
    float rowsBase = tabsY;   // the tab rows open above this
    if (faces) {
        float fy = screenH - HUD_MARGIN - HUD_FACE;
        x += 8;
        int shown = 0;
        for (int i = 0; i < moverCount && shown < HUD_MAX_FACES; i++) {
            if (!movers[i].active) continue;
            FaceTile(i, (Rectangle){x, fy, HUD_FACE, HUD_FACE}, draw);
            x += HUD_FACE + HUD_FACE_GAP;
            shown++;
        }
        if (fy < rowsBase) rowsBase = fy;
    }
    float stripRight = x;
    Rectangle area = {HUD_MARGIN, rowsBase, stripRight - HUD_MARGIN, screenH - HUD_MARGIN - rowsBase};
    if (openTab < 0) return area;

    // Row(s) above the tabs. Items are laid out bottom row first, wrapping upwards.
    float xMax = screenW - HUD_RIGHT_KEEP;
    if (xMax < stripRight) xMax = stripRight;
    RowLayout L = {HUD_MARGIN, xMax, HUD_MARGIN, rowsBase - HUD_BUTTON_H - HUD_GAP, rowsBase, 1};
    float rightmost = stripRight;

    if (openTab == HUD_TAB_CREATURES) {
        int shown = 0;
        for (int i = 0; !faces && i < moverCount && shown < HUD_MAX_ROSTER; i++) {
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
    } else {
        const GameDef* game = GameActive();
        GameToolContext ctx = GameToolContextNow();
        int shown = 0;
        for (int t = 0; game && t < game->toolCount; t++) {
            const GameTool* tool = &game->tools[t];
            if ((int)tool->tab != openTab) continue;
            if (tool->available && !tool->available(&ctx)) continue;
            bool active = ToolActive(tool);
            Rectangle r = Place(&L, ButtonWidth(tool->label));
            if (HudButton(r, tool->label, active, NULL, draw)) {
                if (active) {
                    InputMode_ExitToNormal();
                } else {
                    if (tool->recipe >= 0) SelectBuildRecipe(tool->recipe);
                    InputMode_SelectAction((InputAction)tool->action);
                }
            }
            if (r.x + r.width > rightmost) rightmost = r.x + r.width;
            shown++;
            // Belt tool: a direction button next to it (click cycles N/E/S/W/lift/chute;
            // arrows and PgUp/PgDn also work)
            if (active && tool->action == ACTION_WORK_BELT) {
                const char* dirLabel = TextFormat("Dir: %s", GetSelectedBeltDirectionName());
                Rectangle d = Place(&L, ButtonWidth(dirLabel));
                if (HudButton(d, dirLabel, false, NULL, draw))
                    selectedBeltDirection = (selectedBeltDirection + 1) % (BELT_DOWN + 1);
                if (d.x + d.width > rightmost) rightmost = d.x + d.width;
            }
        }
        if (shown == 0) {
            const char* none = "Nothing yet: gather some materials first";
            Rectangle r = Place(&L, ButtonWidth(none));
            if (draw) DrawTextShadow(none, (int)(r.x + HUD_PAD), (int)(r.y + 6), HUD_FONT, GRAY);
            if (r.x + r.width > rightmost) rightmost = r.x + r.width;
        }
    }

    area.y = L.top;
    area.width = rightmost - HUD_MARGIN;
    area.height = screenH - HUD_MARGIN - L.top;
    return area;
}

Rectangle PlayHudRect(void) {
    if (devUI) return (Rectangle){0, 0, 0, 0};
    return Layout(false);
}

// The town at a glance, top centre: people, homeless, jobless, food in store, imports
// (describe.c DescribeTownOverview). Click a building for its own panel.
void DrawTownOverview(void) {
    if (townLotHighWater == 0) return;
    char line[256];
    DescribeTownOverview(line, sizeof(line));
    int w = MeasureTextUI(line, HUD_FONT) + HUD_PAD * 2;
    Rectangle r = {(GetScreenWidth() - w) / 2.0f, 6, (float)w, HUD_FONT + 10.0f};
    DrawRectangleRec(r, (Color){20, 22, 32, 220});
    DrawRectangleLinesEx(r, 1, (Color){110, 110, 160, 255});
    DrawTextShadow(line, (int)(r.x + HUD_PAD), (int)(r.y + 5), HUD_FONT, RAYWHITE);
}

void DrawPlayHudTabs(void) {
    Layout(true);
}

// ---- The view strip, bottom right, one row (docs/todo/ui-redesign.md "Plan 2026-11-30") ----
//
//   Z 1/15 < >   Idle 0   [V] Front View   [?]
//
// The bottom bar (dev UI) and the play HUD tabs keep left of it; the inspector panel sits above.
#define STRIP_MARGIN 6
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
