// dock.c - The layout layer for the game's screen panels: see dock.h
#include "dock.h"
#include "../game_state.h"

#define DOCK_MAX_RECTS 32
#define DOCK_ICON_IN   4    // an icon button's picture inset
#define DOCK_ROW_ICON  24   // a list row's sprite (8x8 at 3x)
#define DOCK_TEXT_DY   (-2) // the UI font draws low in its box: lift the text a little

static struct {
    Rectangle rects[DOCK_MAX_RECTS];   // this frame's panels and popovers (they block world clicks)
    int count;
    Rectangle last[DOCK_SIDE_COUNT];
    bool used[DOCK_SIDE_COUNT];
    float leftFloor;   // DOCK_LEFT_BOTTOM panels stand this far up (DockLeftBottomUnder)
} dock;

void DockBeginFrame(void) {
    dock.count = 0;
    dock.leftFloor = 0;
    for (int s = 0; s < DOCK_SIDE_COUNT; s++) { dock.used[s] = false; dock.last[s] = (Rectangle){0}; }
}

void DockBlock(Rectangle r) {
    if (r.width <= 0 || r.height <= 0 || dock.count >= DOCK_MAX_RECTS) return;
    dock.rects[dock.count++] = r;
}

void DockBlockRects(void) {
    for (int i = 0; i < dock.count; i++) ui_add_block_rect(dock.rects[i]);
}

Rectangle DockLast(DockSide side) { return dock.used[side] ? dock.last[side] : (Rectangle){0}; }

static Rectangle Padded(Rectangle r) {
    return (Rectangle){r.x - DOCK_PAD, r.y - DOCK_PAD, r.width + DOCK_PAD * 2, r.height + DOCK_PAD * 2};
}

Rectangle Dock(DockSide side, float w, float h) {
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    Rectangle r = {0, 0, w, h};
    Rectangle prev = dock.last[side];
    switch (side) {
        case DOCK_LEFT_BOTTOM:
            r.x = dock.used[side] ? prev.x + prev.width + DOCK_PAD * 2 + DOCK_GAP : DOCK_MARGIN;
            r.y = sh - DOCK_MARGIN - dock.leftFloor - h;
            break;
        case DOCK_TOP_CENTRE:
            r.x = (sw - w) / 2;
            r.y = dock.used[side] ? prev.y + prev.height + DOCK_PAD * 2 + DOCK_GAP : DOCK_MARGIN;
            break;
        default: break;
    }
    dock.last[side] = r;
    dock.used[side] = true;
    DockBlock(Padded(r));
    return r;
}

Rectangle DockLeftBottomUnder(float w, float h) {
    Rectangle r = {DOCK_MARGIN, GetScreenHeight() - DOCK_MARGIN - h, w, h};
    dock.leftFloor = h + DOCK_PAD * 2 + DOCK_GAP;
    DockBlock(Padded(r));
    return r;
}

Rectangle DockPopover(Rectangle anchor, float w, float h) {
    float sh = (float)GetScreenHeight();
    Rectangle r = {anchor.x + anchor.width + DOCK_PAD * 2 + DOCK_GAP, anchor.y, w, h};
    if (r.y + h > sh - DOCK_MARGIN) r.y = sh - DOCK_MARGIN - h;
    if (r.y < DOCK_MARGIN) r.y = DOCK_MARGIN;
    DockBlock(Padded(r));
    return r;
}

void DockPanelBg(Rectangle content) {
    DrawRectangleRec(Padded(content), DOCK_PANEL);
}

// Hover look + tooltip + click, shared by the widgets
static bool Hit(Rectangle r, const char* tip, bool clickable) {
    if (!CheckCollisionPointRec(GetMousePosition(), r)) return false;
    ui_set_hovered();
    if (tip) ui_set_tooltip(tip);
    if (!clickable || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    ui_consume_click();
    return true;
}

static void ButtonFace(Rectangle r, bool selected, bool locked) {
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    if (locked) {
        DrawRectangleRec(r, DOCK_LOCKED_BG);
        DrawRectangleLinesEx(r, 1, (Color){70, 70, 70, 255});
        return;
    }
    DrawRectangleRec(r, selected ? DOCK_SEL : hover ? DOCK_BTN_HOVER : DOCK_BTN);
    DrawRectangleLinesEx(r, selected ? 2 : 1, selected ? DOCK_SEL_LINE : hover ? WHITE : DOCK_BTN_LINE);
}

bool DockIconButton(Rectangle r, int sprite, Color tint, bool selected, bool locked, const char* tip) {
    ButtonFace(r, selected, locked);
    if (sprite >= 0) {
        Rectangle in = {r.x + DOCK_ICON_IN, r.y + DOCK_ICON_IN, r.width - DOCK_ICON_IN * 2, r.height - DOCK_ICON_IN * 2};
        DrawTexturePro(atlas, SpriteGetRect(sprite), in, (Vector2){0, 0}, 0, locked ? DOCK_LOCKED : tint);
    }
    return Hit(r, tip, !locked);
}

float DockListRowWidth(const char* label, bool sprite) {
    return (float)MeasureTextUI(label, DOCK_FONT) + 18 + (sprite ? DOCK_ROW_ICON + 4 : 0);
}

bool DockListRow(Rectangle r, int sprite, Color tint, const char* label, bool selected, bool locked, const char* tip) {
    ButtonFace(r, selected, locked);
    float tx = r.x + 9;
    if (sprite >= 0) {
        Rectangle d = {r.x + 6, r.y + (r.height - DOCK_ROW_ICON) / 2, DOCK_ROW_ICON, DOCK_ROW_ICON};
        DrawTexturePro(atlas, SpriteGetRect(sprite), d, (Vector2){0, 0}, 0, locked ? (Color){90, 90, 90, 255} : tint);
        tx += DOCK_ROW_ICON + 4;
    }
    DrawTextShadow(label, (int)tx, (int)(r.y + (r.height - DOCK_FONT) / 2 + DOCK_TEXT_DY), DOCK_FONT, locked ? DOCK_LOCKED : DOCK_TEXT);
    return Hit(r, tip, !locked);
}

bool DockTextButton(Rectangle r, const char* label, bool selected, const char* tip) {
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    if (selected || hover) DrawRectangleRec((Rectangle){r.x, r.y + 3, r.width, r.height - 6}, selected ? DOCK_SEL : DOCK_BTN_HOVER);
    DrawTextShadow(label, (int)r.x + 4, (int)(r.y + (r.height - DOCK_FONT) / 2 + DOCK_TEXT_DY), DOCK_FONT,
                   selected || hover ? DOCK_TEXT : DOCK_TEXT_DIM);
    return Hit(r, tip, true);
}

void DockHeader(float x, float y, const char* text) {
    DrawTextShadow(text, (int)x, (int)y, DOCK_FONT - 2, DOCK_TEXT_FAINT);
}
