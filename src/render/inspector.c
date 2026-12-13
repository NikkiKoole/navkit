// inspector.c - The selected thing: an outline in the world and a fixed panel.
//
// The panel sits bottom-right above the tool bar and shows what the describe
// layer says about the selection (src/core/describe.c), plus buttons for what
// you can do with it. Selection and the actions themselves: src/core/selection.c.
//
// PanelContent() runs twice per frame: once to measure (draw == false, no
// buttons) so the panel can be anchored to the bottom, once to draw.
#include "../entities/town.h"
#include "inspector.h"
#include "../game_state.h"
#include "../core/selection.h"
#include "../core/describe.h"
#include "../core/input_mode.h"
#include "../entities/mover.h"
#include "../entities/animals.h"
#include "../entities/workshops.h"
#include "../entities/stockpiles.h"
#include "../entities/money.h"
#include "../entities/plan.h"
#include "../world/designations.h"
#include "../world/mechanisms.h"

Color DescToneColor(DescTone tone);   // tooltips.c

#define INSPECTOR_W          340
#define INSPECTOR_W_WORKSHOP 400
#define INSPECTOR_PAD        8
#define INSPECTOR_LINE_H     16
#define INSPECTOR_TITLE_H    22
#define INSPECTOR_BUTTON_H   24
#define INSPECTOR_MARGIN     10
#define INSPECTOR_BAR_H      68   // keep clear of the bottom bar (main.c) and the view strip (play_hud.c)

static float PanelWidth(void) {
    return (selection.kind == SEL_WORKSHOP || selection.kind == SEL_STOCKPILE) ? INSPECTOR_W_WORKSHOP : INSPECTOR_W;
}

// ---------------------------------------------------------------------------
// Layout helpers: each draws only when `draw`, and always advances *y
// ---------------------------------------------------------------------------

static void Lines(const DescLines* d, int from, bool draw, float x, float* y) {
    for (int i = from; i < d->count; i++) {
        if (draw) DrawTextShadow(d->lines[i].text, (int)x, (int)*y, 14, DescToneColor(d->lines[i].tone));
        *y += INSPECTOR_LINE_H;
    }
}

static void Text(const char* text, Color color, bool draw, float x, float* y) {
    if (draw) DrawTextShadow(text, (int)x, (int)*y, 14, color);
    *y += INSPECTOR_LINE_H;
}

// One button at (*bx, y); returns true when clicked (never while measuring)
static bool Button(const char* label, bool draw, float* bx, float y) {
    if (!draw) return false;
    bool clicked = false;
    *bx += PushButtonInline(*bx, y, label, &clicked);
    return clicked;
}

// ---------------------------------------------------------------------------
// Content per selection kind
// ---------------------------------------------------------------------------

// The selection's verbs (selection.c) of one kind as rows of buttons (wrapping at the panel
// width; measured the same way when only laying out, draw = false)
static void VerbButtons(SelectionKind kind, int idx, bool draw, float x, float* y) {
    float bx = x, maxX = x + PanelWidth() - 2 * INSPECTOR_PAD;
    for (int i = 0; i < SelectionVerbCount(); i++) {
        const SelectionVerb* v = SelectionVerbAt(i);
        if (v->kind != kind || !v->button) continue;
        const char* label = v->label ? v->label(idx) : v->name;
        float w = (float)MeasureTextUI(TextFormat("[%s]", label), UI_FONT_MEDIUM) + 15;
        if (bx > x && bx + w > maxX) { *y += INSPECTOR_BUTTON_H; bx = x; }
        if (draw) { if (Button(label, draw, &bx, *y + 2)) v->run(idx); }
        else bx += w;
    }
    *y += INSPECTOR_BUTTON_H;
}

static void MoverButtons(bool draw, float x, float* y) {
    VerbButtons(SEL_MOVER, selection.idx, draw, x, y);
}

// A lever / plate: its buttons, then per link Invert / Unlink
static void MechanismContent(bool draw, float x, float* y) {
    int idx = selection.idx;
    VerbButtons(SEL_MECHANISM, idx, draw, x, y);
    for (int l = 0; l < MAX_MECH_LINKS; l++) {
        const MechLink* k = &mechLinks[l];
        if (k->src != idx) continue;
        const char* what = MechTargetName(k->x, k->y, k->z);
        float bx = x;
        if (draw) DrawTextShadow(TextFormat("%s %d,%d", what ? what : "(gone)", k->x, k->y), (int)bx, (int)*y + 5, 14, WHITE);
        bx += 110;
        if (Button(k->invert ? "Inverted" : "Normal", draw, &bx, *y)) FlipMechanismLinkInvert(l);
        if (Button("Unlink", draw, &bx, *y)) { UnlinkMechanism(idx, k->x, k->y, k->z); *y += INSPECTOR_BUTTON_H; return; }
        *y += INSPECTOR_BUTTON_H;
    }
}

// Stockpile (describe.c DescribeStockpileCard for the text):
//   Stockpile #0                                  [X]
//   12 / 480  [██░░░░░░░░]  48 cells                    how full
//   Holds: Log 6, Rock 4, Berries 2                     what's in it
//   Priority [-] 5 [+]   Stack [-] 10 [+]               settings, once
//   Containers [-] 0 [+]   [Sell]
//   Accepts  [Everything] [Food] [Building] [Nothing]   presets
//   [Stone] [Wood] [Plant] ...                          kinds: bright all, dim some, dark none
//   Wood: [Log] [Planks] ...  Log wood: [Oak] ...       the open kind's items (its arrow, or right-click)
static int openFilterCategory = -1;
static int openFilterStockpile = -1;
static void CardSeparator(bool draw, float x, float right, float* y);   // below

#define CHIP_H   24
#define CHIP_PAD 6
#define CHIP_GAP 4

typedef enum { CHIP_OFF, CHIP_SOME, CHIP_ON } ChipState;

#define CHIP_ARROW_W 16

// A chip at (*cx, *cy) that wraps to a new row past maxX. Returns 1 on a left click, 2 on a
// right click or a click on its arrow (only when drawing). `arrow`: 0 none, 1 an arrow that
// opens it, 2 open (arrow down, underlined).
static int Chip(const char* label, ChipState state, int arrow, bool draw, float x0, float maxX,
                float* cx, float* cy, const char* tip) {
    bool marked = arrow == 2;
    float w = (float)MeasureTextUI(label, 14) + CHIP_PAD * 2 + (arrow ? CHIP_ARROW_W : 0);
    if (*cx > x0 && *cx + w > maxX) { *cx = x0; *cy += CHIP_H + CHIP_GAP; }
    Rectangle r = {*cx, *cy, w, CHIP_H};
    *cx += w + CHIP_GAP;
    if (!draw) return 0;
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    Color bg = state == CHIP_ON ? (Color){52, 82, 60, 255} : state == CHIP_SOME ? (Color){62, 62, 40, 255} : (Color){30, 31, 40, 255};
    Color fg = state == CHIP_ON ? (Color){200, 240, 200, 255} : state == CHIP_SOME ? (Color){235, 225, 150, 255} : GRAY;
    if (hover) bg = (Color){(unsigned char)(bg.r + 25), (unsigned char)(bg.g + 25), (unsigned char)(bg.b + 25), 255};
    DrawRectangleRec(r, bg);
    DrawRectangleLinesEx(r, 1, hover ? WHITE : (Color){80, 82, 110, 255});
    DrawTextShadow(label, (int)(r.x + CHIP_PAD), (int)(r.y + 4), 14, fg);
    if (marked) DrawRectangle((int)r.x + 2, (int)(r.y + r.height - 3), (int)r.width - 4, 2, (Color){150, 150, 200, 255});
    Rectangle arrowHit = {r.x + r.width - CHIP_ARROW_W - 2, r.y, CHIP_ARROW_W + 2, r.height};
    bool onArrow = arrow && CheckCollisionPointRec(GetMousePosition(), arrowHit);
    if (arrow) {   // a small triangle: right = closed, down = open
        float ax = r.x + r.width - CHIP_ARROW_W + 3, ay = r.y + r.height / 2;
        Color ac = onArrow ? WHITE : fg;
        DrawLine((int)(ax - 3), (int)r.y + 4, (int)(ax - 3), (int)(r.y + r.height - 4), (Color){80, 82, 110, 255});
        if (arrow == 1) DrawTriangle((Vector2){ax + 1, ay - 5}, (Vector2){ax + 1, ay + 5}, (Vector2){ax + 8, ay}, ac);
        else DrawTriangle((Vector2){ax, ay - 3}, (Vector2){ax + 4.5f, ay + 4}, (Vector2){ax + 9, ay - 3}, ac);
    }
    if (!hover) return 0;
    ui_set_hovered();
    if (tip) ui_set_tooltip(tip);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); return onArrow ? 2 : 1; }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { ui_consume_click(); return 2; }
    return 0;
}

// "Priority [-] 5 [+]" at (*bx, y)
static void Stepper(const char* label, int value, bool draw, float* bx, float y,
                    int spIdx, void (*adjust)(int, int)) {
    if (draw) DrawTextShadow(label, (int)*bx, (int)y + 3, 14, LIGHTGRAY);
    *bx += MeasureTextUI(label, 14) + 6;
    if (Button("-", draw, bx, y)) adjust(spIdx, -1);
    else if (!draw) *bx += 24;
    const char* v = TextFormat("%d", value);
    if (draw) DrawTextShadow(v, (int)*bx + 4, (int)y + 3, 14, WHITE);
    *bx += MeasureTextUI(v, 14) + 10;
    if (Button("+", draw, bx, y)) adjust(spIdx, 1);
    else if (!draw) *bx += 24;
    *bx += 16;
}

// Text broken at spaces to fit maxW, one line per row
static void WrapText(const char* text, Color color, bool draw, float x, float maxW, float* y) {
    char line[DESC_LINE_LEN * 2] = "";
    const char* p = text;
    while (*p) {
        const char* sp = strchr(p, ' ');
        size_t wl = sp ? (size_t)(sp - p) : strlen(p);
        char tryLine[DESC_LINE_LEN * 2];
        snprintf(tryLine, sizeof(tryLine), "%s%s%.*s", line, line[0] ? " " : "", (int)wl, p);
        if (line[0] && MeasureTextUI(tryLine, 14) > maxW) {
            Text(line, color, draw, x, y);
            snprintf(line, sizeof(line), "%.*s", (int)wl, p);
        } else {
            snprintf(line, sizeof(line), "%s", tryLine);
        }
        p += wl;
        while (*p == ' ') p++;
    }
    if (line[0]) Text(line, color, draw, x, y);
}

static float StockpileCardContent(bool draw, float x, float top, float right) {
    int spIdx = selection.idx;
    const Stockpile* sp = &stockpiles[spIdx];
    DescStockpileCard c;
    DescribeStockpileCard(spIdx, &c);
    if (c.title.text[0] == 0) return 0;
    if (openFilterStockpile != spIdx) { openFilterStockpile = spIdx; openFilterCategory = -1; }
    float y = top;

    // Title
    if (draw) {
        DrawTextShadow(c.title.text, (int)x, (int)y, 16, DescToneColor(c.title.tone));
        bool clicked = false;
        PushButtonInline(right - 24, y, "X", &clicked);
        if (clicked) { ClearSelection(); return 0; }
    }
    y += INSPECTOR_TITLE_H;

    // How full: "12 / 480  [bar]  48 cells"
    if (draw) {
        const char* n = TextFormat("%d / %d", c.used, c.capacity);
        int nw = MeasureTextUI(n, 14);
        DrawTextShadow(n, (int)x, (int)y, 14, WHITE);
        const char* cells = TextFormat("%d cells", c.cells);
        int cw = MeasureTextUI(cells, 14);
        DrawTextShadow(cells, (int)(right - cw), (int)y, 14, GRAY);
        float bx = x + nw + 10, bw = right - cw - 10 - bx;
        float f = c.fill < 0 ? 0 : c.fill > 1 ? 1 : c.fill;
        Rectangle back = {bx, y + 4, bw, 9};
        DrawRectangleRec(back, (Color){40, 42, 56, 255});
        DrawRectangleRec((Rectangle){bx, y + 4, bw * f, 9}, DescToneColor(c.fillTone));
        DrawRectangleLinesEx(back, 1, (Color){80, 82, 110, 255});
    }
    y += INSPECTOR_LINE_H + 2;
    if (c.shop.text[0]) Text(c.shop.text, DescToneColor(c.shop.tone), draw, x, &y);
    WrapText(c.holds.text, DescToneColor(c.holds.tone), draw, x, right - x, &y);
    CardSeparator(draw, x, right, &y);

    // Settings
    float bx = x;
    Stepper("Priority", sp->priority, draw, &bx, y, spIdx, StockpileAdjustPriority);
    Stepper("Stack", sp->maxStackSize, draw, &bx, y, spIdx, StockpileAdjustStackSize);
    y += INSPECTOR_BUTTON_H + 2;
    bx = x;
    Stepper("Containers", sp->maxContainers, draw, &bx, y, spIdx, StockpileAdjustContainers);
    if (Button(stockpileForSale[spIdx] ? "Selling" : "Sell", draw, &bx, y)) StockpileToggleForSale(spIdx);   // money.h
    y += INSPECTOR_BUTTON_H;
    CardSeparator(draw, x, right, &y);

    // Accepts: presets
    float cx = x, cy = y;
    if (draw) DrawTextShadow("Accepts", (int)x, (int)y + 3, 14, LIGHTGRAY);
    cx += MeasureTextUI("Accepts", 14) + 10;
    for (int p = 0; p < SP_PRESET_COUNT; p++) {
        bool on = StockpileMatchesPreset(spIdx, p);
        if (Chip(STOCKPILE_PRESET_NAMES[p], on ? CHIP_ON : CHIP_OFF, 0, draw, x, right, &cx, &cy, NULL) == 1)
            StockpileApplyPreset(spIdx, p);
    }
    y = cy + CHIP_H + CHIP_GAP + 4;

    // Kinds: click = all on / off, right-click = pick its items
    cx = x; cy = y;
    for (int cat = 0; cat < FILTER_CAT_COUNT; cat++) {
        if (cat == FILTER_CAT_DEBUG && !devUI) continue;
        int enabled, total;
        StockpileCategoryCounts(spIdx, cat, &enabled, &total);
        if (total == 0) continue;
        ChipState st = enabled == total ? CHIP_ON : enabled > 0 ? CHIP_SOME : CHIP_OFF;
        const char* tip = TextFormat("%s: %d of %d. Click: all on/off. Arrow: pick items",
                                     FILTER_CATEGORY_NAMES[cat], enabled, total);
        int click = Chip(FILTER_CATEGORY_NAMES[cat], st, openFilterCategory == cat ? 2 : 1, draw, x, right, &cx, &cy, tip);
        if (click == 1) StockpileToggleCategory(spIdx, cat);
        else if (click == 2) openFilterCategory = openFilterCategory == cat ? -1 : cat;
    }
    y = cy + CHIP_H + CHIP_GAP;

    // The open kind: its items, and wood types under Wood
    if (openFilterCategory >= 0) {
        y += 4;
        Text(TextFormat("%s:", FILTER_CATEGORY_NAMES[openFilterCategory]), LIGHTGRAY, draw, x, &y);
        cx = x; cy = y;
        for (int i = 0; i < STOCKPILE_FILTER_COUNT; i++) {
            if ((int)STOCKPILE_FILTERS[i].category != openFilterCategory) continue;
            bool on = sp->allowedTypes[STOCKPILE_FILTERS[i].itemType];
            if (Chip(STOCKPILE_FILTERS[i].displayName, on ? CHIP_ON : CHIP_OFF, 0, draw, x, right, &cx, &cy, NULL) == 1)
                StockpileToggleItem(spIdx, i);
        }
        y = cy + CHIP_H + CHIP_GAP;
        if (openFilterCategory == FILTER_CAT_WOOD && STOCKPILE_MATERIAL_FILTER_COUNT > 0) {
            y += 2;
            Text("Log wood:", LIGHTGRAY, draw, x, &y);
            cx = x; cy = y;
            for (int i = 0; i < STOCKPILE_MATERIAL_FILTER_COUNT; i++) {
                const StockpileMaterialFilterDef* mf = &STOCKPILE_MATERIAL_FILTERS[i];
                bool on = sp->allowedMaterials[mf->material];
                if (Chip(mf->displayName, on ? CHIP_ON : CHIP_OFF, 0, draw, x, right, &cx, &cy, NULL) == 1)
                    StockpileToggleMaterial(spIdx, i);
            }
            y = cy + CHIP_H + CHIP_GAP;
        }
    }
    return y - top;
}

// Workshop (describe.c DescribeWorkshopCard for the text):
//   Stonecutter                                   [X]
//   Kira: Cut Stone Blocks   [██████░░░░]               who and what, or why nothing happens
//   Cut Stone Blocks                    [Pause] [x]     per bill: name, then how many
//     [Forever] [Make] [Until]  [-] 5 [+]  2/5
//     needs Clay                                        only when stuck
//   Add [Cut Stone Blocks] [Crush Gravel] ...           recipes (hover: inputs -> output)
//   Takes from any stockpile   [Link] [Deconstruct]
static float ChipWidth(const char* label) { return (float)MeasureTextUI(label, 14) + CHIP_PAD * 2; }

static float WorkshopCardContent(bool draw, float x, float top, float right) {
    int wsIdx = selection.idx;
    static DescWorkshopCard c;
    DescribeWorkshopCard(wsIdx, &c);
    if (c.title.text[0] == 0) return 0;
    float y = top;

    if (draw) {
        DrawTextShadow(c.title.text, (int)x, (int)y, 16, DescToneColor(c.title.tone));
        bool clicked = false;
        PushButtonInline(right - 24, y, "X", &clicked);
        if (clicked) { ClearSelection(); return 0; }
    }
    y += INSPECTOR_TITLE_H;

    // Status, and the progress of what's underway
    WrapText(c.status.text, DescToneColor(c.status.tone), draw, x, right - x, &y);
    if (c.progress >= 0.0f) {
        if (draw) {
            float f = c.progress > 1.0f ? 1.0f : c.progress;
            Rectangle back = {x, y + 2, right - x, 8};
            DrawRectangleRec(back, (Color){40, 42, 56, 255});
            DrawRectangleRec((Rectangle){x, y + 2, (right - x) * f, 8}, DescToneColor(c.status.tone));
            DrawRectangleLinesEx(back, 1, (Color){80, 82, 110, 255});
        }
        y += 14;
    }

    // Bills
    static const int segModes[3] = {BILL_DO_FOREVER, BILL_DO_X_TIMES, BILL_DO_UNTIL_X};
    static const char* const segNames[3] = {"Forever", "Make", "Until"};
    for (int b = 0; b < c.billCount; b++) {
        if (b == 0) CardSeparator(draw, x, right, &y);
        const DescBillCard* bc = &c.bills[b];
        const Bill* bill = &workshops[wsIdx].bills[b];
        // Row 1: name (+ paused), Pause / Resume and remove on the right
        if (draw) {
            DrawTextShadow(bc->name.text, (int)x, (int)y + 4, 14, DescToneColor(bc->name.tone));
            if (bc->paused.text[0])
                DrawTextShadow(bc->paused.text, (int)(x + MeasureTextUI(bc->name.text, 14) + 8), (int)y + 4, 14,
                               DescToneColor(bc->paused.tone));
        }
        const char* pauseLabel = bill->suspended ? "Resume" : "Pause";
        float cx = right - ChipWidth("x") - CHIP_GAP - ChipWidth(pauseLabel), cy = y;
        bool removed = false;
        if (Chip(pauseLabel, bill->suspended ? CHIP_SOME : CHIP_OFF, 0, draw, cx, 99999, &cx, &cy, NULL) == 1)
            WorkshopToggleBillPause(wsIdx, b);
        if (Chip("x", CHIP_OFF, 0, draw, cx, 99999, &cx, &cy, "Remove this bill") == 1) {
            WorkshopRemoveBill(wsIdx, b);
            removed = true;
        }
        y += CHIP_H + 2;
        if (removed) break;   // the list changed under us: draw the rest next frame
        // Row 2: how many
        cx = x + 12; cy = y;
        for (int sgm = 0; sgm < 3; sgm++)
            if (Chip(segNames[sgm], bill->mode == (BillMode)segModes[sgm] ? CHIP_ON : CHIP_OFF, 0, draw, cx, 99999, &cx, &cy, NULL) == 1)
                WorkshopSetBillMode(wsIdx, b, segModes[sgm]);
        if (bill->mode == BILL_DO_X_TIMES || bill->mode == BILL_DO_UNTIL_X) {
            float bx = cx + 6;
            if (Button("-", draw, &bx, y)) WorkshopAdjustBillTarget(wsIdx, b, -1);
            else if (!draw) bx += 24;
            const char* v = TextFormat("%d", bill->targetCount);
            if (draw) DrawTextShadow(v, (int)bx + 4, (int)y + 4, 14, WHITE);
            bx += MeasureTextUI(v, 14) + 10;
            if (Button("+", draw, &bx, y)) WorkshopAdjustBillTarget(wsIdx, b, 1);
            else if (!draw) bx += 24;
            if (draw && bc->count.text[0]) DrawTextShadow(bc->count.text, (int)bx + 8, (int)y + 4, 14, DescToneColor(bc->count.tone));
        }
        y += CHIP_H + 4;
        if (bc->needs.text[0]) Text(bc->needs.text, DescToneColor(bc->needs.tone), draw, x + 12, &y);
    }

    // Add a bill: one chip per recipe
    int recipeCount;
    const Recipe* recipes = GetRecipesForWorkshop(workshops[wsIdx].type, &recipeCount);
    if (recipeCount > 0 && workshops[wsIdx].billCount < MAX_BILLS_PER_WORKSHOP) {
        CardSeparator(draw, x, right, &y);
        float cx = x, cy = y;
        if (draw) DrawTextShadow("Add", (int)x, (int)y + 4, 14, LIGHTGRAY);
        float x0 = x + MeasureTextUI("Add", 14) + 10;
        cx = x0;
        for (int r = 0; r < recipeCount; r++) {
            char summary[DESC_LINE_LEN];
            WorkshopRecipeSummary(wsIdx, r, summary, sizeof(summary));
            if (Chip(recipes[r].name, CHIP_OFF, 0, draw, x0, right, &cx, &cy, summary) == 1) WorkshopAddBill(wsIdx, r);
        }
        y = cy + CHIP_H + CHIP_GAP;
    }

    // Inputs from, link, take down
    CardSeparator(draw, x, right, &y);
    Text(c.links.text, DescToneColor(c.links.tone), draw, x, &y);
    VerbButtons(SEL_WORKSHOP, wsIdx, draw, x, &y);
    return y - top;
}

// A person (player view): blocks instead of one long list (describe.c DescribeMoverCard).
//   [face] Name                 Mood        who
//          Drafted, Traits
//   ● Now: ...  ○ Then: ...                 the plan, coloured by why
//   Food ▮▮▮▮▯   Drink ▮▮▮▯▯   ...          needs as bars (hover: the numbers)
//   [Mood] People Gear                      tabs, a fixed height
void DrawMoverFaceIcon(int i, Rectangle dest);   // rendering.c

#define CARD_FACE      32
#define CARD_BAR_ROW   18
#define CARD_BLOCK_GAP 6
#define CARD_TAB_LINES 5   // the tab area is always this tall: the panel doesn't jump

static int cardTab = DESC_CARD_MOOD;   // stays when you select someone else
static const char* const cardTabNames[DESC_CARD_TAB_COUNT] = {"Mood", "People", "Gear"};

// The tab row: names, the open one bright and underlined; a click opens one
static void CardTabs(bool draw, float x, float* y) {
    float tx = x;
    for (int t = 0; t < DESC_CARD_TAB_COUNT; t++) {
        int w = MeasureTextUI(cardTabNames[t], 14);
        Rectangle hit = {tx - 4, *y, (float)w + 8, INSPECTOR_LINE_H + 4};
        if (draw) {
            bool open = cardTab == t;
            bool hover = CheckCollisionPointRec(GetMousePosition(), hit);
            DrawTextShadow(cardTabNames[t], (int)tx, (int)*y, 14, open ? WHITE : hover ? LIGHTGRAY : GRAY);
            if (open) DrawRectangle((int)tx, (int)*y + INSPECTOR_LINE_H + 1, w, 2, (Color){150, 150, 200, 255});
            if (hover) {
                ui_set_hovered();
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { ui_consume_click(); cardTab = t; }
            }
        }
        tx += w + 18;
    }
    *y += INSPECTOR_LINE_H + 6;
}

// A tab's lines in the fixed area; too many: the first few and "+N more"
static void CardTabLines(const DescLines* d, bool draw, float x, float* y) {
    float end = *y + CARD_TAB_LINES * INSPECTOR_LINE_H;
    int fit = d->count <= CARD_TAB_LINES ? d->count : CARD_TAB_LINES - 1;
    for (int i = 0; i < fit; i++) Text(d->lines[i].text, DescToneColor(d->lines[i].tone), draw, x, y);
    if (fit < d->count) Text(TextFormat("+%d more", d->count - fit), GRAY, draw, x, y);
    *y = end;
}

static void CardSeparator(bool draw, float x, float right, float* y) {
    *y += CARD_BLOCK_GAP / 2;
    if (draw) DrawLine((int)x, (int)*y, (int)right, (int)*y, (Color){60, 62, 90, 255});
    *y += CARD_BLOCK_GAP;
}

static void CardBar(const DescBar* b, bool draw, float x, float y, float w, float labelW) {
    if (!draw) return;
    Color tone = DescToneColor(b->tone);
    DrawTextShadow(b->label, (int)x, (int)y + 1, 14, b->tone == DESC_GOOD ? LIGHTGRAY : tone);
    float bx = x + labelW, bw = w - labelW - 10;
    if (b->fill < 0.0f) {   // a word, no bar (body temperature)
        DrawTextShadow(b->word, (int)bx, (int)y + 1, 14, tone);
    } else {
        float f = b->fill < 0.0f ? 0.0f : b->fill > 1.0f ? 1.0f : b->fill;
        Rectangle back = {bx, y + 4, bw, 9};
        DrawRectangleRec(back, (Color){40, 42, 56, 255});
        DrawRectangleRec((Rectangle){bx, y + 4, bw * f, 9}, tone);
        DrawRectangleLinesEx(back, 1, (Color){80, 82, 110, 255});
    }
    Rectangle hit = {x, y, w, CARD_BAR_ROW};
    if (CheckCollisionPointRec(GetMousePosition(), hit)) ui_set_tooltip(b->detail);
}

static float MoverCardContent(bool draw, float x, float top, float right) {
    static DescMoverCard c;   // big (two DescLines): not on the stack, twice a frame
    DescribeMoverCard(selection.idx, &c);
    if (c.title.text[0] == 0) return 0;
    float y = top, w = right - x;

    // Who
    float tx = x + CARD_FACE + 8;
    if (draw) {
        DrawRectangleRec((Rectangle){x, y, CARD_FACE, CARD_FACE}, (Color){40, 42, 56, 255});
        DrawMoverFaceIcon(selection.idx, (Rectangle){x + 2, y + 2, CARD_FACE - 4, CARD_FACE - 4});
        DrawTextShadow(c.title.text, (int)tx, (int)y, 16, DescToneColor(c.title.tone));
        if (c.mood.text[0]) {
            int mw = MeasureTextUI(c.mood.text, 14);
            DrawTextShadow(c.mood.text, (int)(right - 30 - mw), (int)y + 2, 14, DescToneColor(c.mood.tone));
        }
        if (c.subtitle.text[0]) DrawTextShadow(c.subtitle.text, (int)tx, (int)y + 18, 14, DescToneColor(c.subtitle.tone));
        bool clicked = false;
        PushButtonInline(right - 24, y, "X", &clicked);
        if (clicked) { ClearSelection(); return 0; }
    }
    y += CARD_FACE;
    CardSeparator(draw, x, right, &y);

    // The plan: a dot in the colour of why, then the line
    for (int i = 0; i < c.plan.count; i++) {
        if (draw) {
            Color col = DescToneColor(c.plan.lines[i].tone);
            Vector2 dot = {x + 4, y + INSPECTOR_LINE_H * 0.5f + 2};
            if (i == 0) DrawCircleV(dot, 4, col);
            else DrawCircleLinesV(dot, 3.5f, col);
            DrawTextShadow(c.plan.lines[i].text, (int)x + 14, (int)y, 14, col);
        }
        y += INSPECTOR_LINE_H;
    }
    for (int i = 0; i < c.now.count; i++) {   // with whom / where, right now
        if (draw) DrawTextShadow(c.now.lines[i].text, (int)x + 14, (int)y, 14, DescToneColor(c.now.lines[i].tone));
        y += INSPECTOR_LINE_H;
    }
    CardSeparator(draw, x, right, &y);

    // Needs: two bars per row
    float colW = w / 2, labelW = 0;   // labels share one width: the bars line up
    for (int i = 0; i < c.barCount; i++) {
        float lw = (float)MeasureTextUI(c.bars[i].label, 14) + 6;
        if (lw > labelW) labelW = lw;
    }
    for (int i = 0; i < c.barCount; i++) {
        CardBar(&c.bars[i], draw, x + (i % 2) * colW, y, colW, labelW);
        if (i % 2 == 1 || i == c.barCount - 1) y += CARD_BAR_ROW;
    }

    // Mood / People / Gear
    CardSeparator(draw, x, right, &y);
    CardTabs(draw, x, &y);
    CardTabLines(&c.tabs[cardTab], draw, x, &y);
    y += 2;
    MoverButtons(draw, x, &y);
    return y - top;
}

// Title + body for the selection; returns the content height (from `top`)
static float PanelContent(bool draw, float x, float top, float right) {
    if (!SelectionValid()) return 0;
    if (selection.kind == SEL_MOVER && selection.idx != debugMoverIdx) return MoverCardContent(draw, x, top, right);
    if (selection.kind == SEL_STOCKPILE) return StockpileCardContent(draw, x, top, right);
    if (selection.kind == SEL_WORKSHOP) return WorkshopCardContent(draw, x, top, right);
    DescLines d;
    switch (selection.kind) {
        case SEL_MOVER:     DescribeMover(selection.idx, selection.idx == debugMoverIdx ? DESC_DEBUG : DESC_PLAYER, &d); break;
        case SEL_ANIMAL:    DescribeAnimal(selection.idx, &d); break;
        case SEL_BLUEPRINT: DescribeBlueprint(selection.idx, &d); break;
        case SEL_WORKSHOP:  DescribeWorkshopStatus(selection.idx, &d); break;
        case SEL_STOCKPILE: DescribeStockpile(selection.idx, &d); break;
        case SEL_LOT:       DescribeLot(selection.idx, &d); break;
        case SEL_MECHANISM: DescribeMechanism(selection.idx, &d); break;
        case SEL_NONE:      return 0;
    }
    if (d.count == 0) return 0;

    float y = top;
    if (draw) {
        DrawTextShadow(d.lines[0].text, (int)x, (int)y, 16, DescToneColor(d.lines[0].tone));
        bool clicked = false;
        PushButtonInline(right - 24, y, "X", &clicked);
        if (clicked) { ClearSelection(); return 0; }
    }
    y += INSPECTOR_TITLE_H;
    Lines(&d, 1, draw, x, &y);

    if (selection.kind == SEL_MOVER) MoverButtons(draw, x, &y);
    else if (selection.kind == SEL_MECHANISM) MechanismContent(draw, x, &y);
    else if (selection.kind == SEL_LOT && townLots[selection.idx].kind == LOT_PASTURE) VerbButtons(SEL_LOT, selection.idx, draw, x, &y);
    return y - top;
}

// Panel rectangle for the current selection (zero size when nothing is selected).
// main.c registers it as a UI block area before input, so clicks on the panel
// never reach the world.
Rectangle InspectorPanelRect(void) {
    float w = PanelWidth();
    float h = PanelContent(false, 0, 0, w);
    if (h <= 0) return (Rectangle){0, 0, 0, 0};
    h += INSPECTOR_PAD * 2;
    float x = GetScreenWidth() - w - INSPECTOR_MARGIN;
    float y = GetScreenHeight() - INSPECTOR_BAR_H - h - INSPECTOR_MARGIN;
    if (y < INSPECTOR_MARGIN) y = INSPECTOR_MARGIN;
    return (Rectangle){x, y, w, h};
}

// The selected mover's plan in the world: a dotted line from it through each step's place, in
// the step's colour (need, you asked, work, own idea), a ring on each place. Same level only.
static void InspPlanDots(Vector2 a, Vector2 b, Color c) {
    float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
    float gap = 6.0f;
    for (float t = 0; t < len; t += gap) {
        float f = t / len;
        DrawCircleV((Vector2){a.x + dx * f, a.y + dy * f}, 1.5f, c);
    }
}

static void DrawMoverPlanLine(int idx) {
    MoverPlan plan;
    if (BuildMoverPlan(idx, &plan) == 0) return;
    const Mover* m = &movers[idx];
    float size = CELL_SIZE * zoom;
    Vector2 from = {offset.x + m->x * zoom, offset.y + m->y * zoom};
    bool fromVisible = (int)m->z == currentViewZ;
    for (int i = 0; i < plan.count; i++) {
        const PlanStep* s = &plan.steps[i];
        if (!s->hasTarget) continue;
        Color c = DescToneColor(PlanSourceTone(s->source));
        Vector2 to = {offset.x + (s->x + 0.5f) * size, offset.y + (s->y + 0.5f) * size};
        bool toVisible = s->z == currentViewZ;
        if (fromVisible && toVisible) InspPlanDots(from, to, c);
        if (toVisible) DrawCircleLinesV(to, size * 0.35f, c);
        from = to;
        fromVisible = toVisible;
    }
}

// Yellow outline around the selected thing (top view, same level only)
void DrawSelectionHighlight(void) {
    if (frontViewMode || !SelectionValid()) return;
    float size = CELL_SIZE * zoom;
    float wx, wy, wcells = 1, hcells = 1;
    int wz;
    switch (selection.kind) {
        case SEL_MOVER: {
            const Mover* m = &movers[selection.idx];
            wx = m->x - CELL_SIZE * 0.5f; wy = m->y - CELL_SIZE * 0.5f; wz = (int)m->z;
            DrawMoverPlanLine(selection.idx);
            break;
        }
        case SEL_ANIMAL: {
            const Animal* a = &animals[selection.idx];
            wx = a->x - CELL_SIZE * 0.5f; wy = a->y - CELL_SIZE * 0.5f; wz = (int)a->z;
            break;
        }
        case SEL_BLUEPRINT: {
            int x0, y0, w, h;
            if (!BlueprintFootprint(selection.idx, &x0, &y0, &w, &h)) return;
            wx = x0 * CELL_SIZE; wy = y0 * CELL_SIZE; wz = blueprints[selection.idx].z;
            wcells = (float)w; hcells = (float)h;
            break;
        }
        case SEL_WORKSHOP: {
            const Workshop* ws = &workshops[selection.idx];
            wx = ws->x * CELL_SIZE; wy = ws->y * CELL_SIZE; wz = ws->z;
            wcells = (float)ws->width; hcells = (float)ws->height;
            break;
        }
        case SEL_STOCKPILE: {
            const Stockpile* sp = &stockpiles[selection.idx];
            wx = sp->x * CELL_SIZE; wy = sp->y * CELL_SIZE; wz = sp->z;
            wcells = (float)sp->width; hcells = (float)sp->height;
            break;
        }
        case SEL_MECHANISM: {
            const Mechanism* m = &mechanisms[selection.idx];
            wx = m->x * CELL_SIZE; wy = m->y * CELL_SIZE; wz = m->z;
            break;
        }
        case SEL_LOT: {
            const TownLot* L = &townLots[selection.idx];
            wx = L->x1 * CELL_SIZE; wy = L->y1 * CELL_SIZE; wz = L->z;
            wcells = (float)(L->x2 - L->x1 + 1); hcells = (float)(L->y2 - L->y1 + 1);
            break;
        }
        default: return;
    }
    if (wz != currentViewZ) return;
    Rectangle r = {offset.x + wx * zoom - 2, offset.y + wy * zoom - 2, size * wcells + 4, size * hcells + 4};
    DrawRectangleLinesEx(r, 2, YELLOW);
}

// The fixed inspector panel for the selection
void DrawInspectorPanel(void) {
    Rectangle r = InspectorPanelRect();
    if (r.width <= 0) return;
    DrawRectangleRec(r, (Color){20, 22, 32, 235});
    DrawRectangleLinesEx(r, 1, (Color){110, 110, 160, 255});
    PanelContent(true, r.x + INSPECTOR_PAD, r.y + INSPECTOR_PAD, r.x + r.width - INSPECTOR_PAD);
}
