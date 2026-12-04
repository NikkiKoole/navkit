// dock.h - A small layout layer for the game's screen panels (docs/todo/ui-redesign.md "Plan 2026-12-04")
//
// Immediate mode, like the rest of the UI. A panel asks for room instead of computing where it
// goes: Dock(DOCK_LEFT_BOTTOM, w, h) puts it at the bottom left, the next one asking for that
// edge right of it; DockPopover(anchor, w, h) puts one right of a rect (a flyout), on screen.
// Every rect handed out keeps the world's clicks off it (DockBlockRects, from main.c after the
// UI is drawn), so a panel never registers its own area. Panels draw with one look (DOCK_*
// colours) and a few widgets: icon button, list row, text, header.
//
//   DockBeginFrame();                       // DrawUI, first
//   Rectangle r = Dock(DOCK_LEFT_BOTTOM, 48, 300);
//   if (DockIconButton(cell, sprite, tint, selected, "Structure")) ...
#ifndef DOCK_H
#define DOCK_H

#include "../../vendor/raylib.h"
#include <stdbool.h>

typedef enum {
    DOCK_LEFT_BOTTOM,   // bottom left corner; the next panel goes right of the last, bottoms aligned
    DOCK_TOP_CENTRE,    // top centre; the next panel goes under the last
    DOCK_SIDE_COUNT
} DockSide;

// The look: one panel, button, hover, selected, dim and locked colour for every game panel
#define DOCK_PANEL      (Color){40, 44, 60, 235}
#define DOCK_PANEL_DARK (Color){20, 22, 30, 210}
#define DOCK_BTN        (Color){28, 28, 34, 225}
#define DOCK_BTN_HOVER  (Color){58, 60, 74, 235}
#define DOCK_BTN_LINE   (Color){80, 80, 96, 255}
#define DOCK_SEL        (Color){80, 100, 165, 255}
#define DOCK_SEL_LINE   (Color){135, 155, 220, 255}
#define DOCK_TEXT       WHITE
#define DOCK_TEXT_DIM   (Color){165, 165, 175, 255}
#define DOCK_TEXT_FAINT (Color){120, 120, 132, 255}
#define DOCK_LOCKED_BG  (Color){25, 25, 25, 200}
#define DOCK_LOCKED     (Color){110, 110, 110, 255}

#define DOCK_MARGIN 10   // from the screen's edge
#define DOCK_GAP    6    // between panels on one side
#define DOCK_PAD    6    // a panel's background reaches this far round what it holds
#define DOCK_FONT   16
#define DOCK_ROW_H  28   // a list row / text button

void DockBeginFrame(void);
Rectangle Dock(DockSide side, float w, float h);                 // room for a panel (content size; drawn with DockPanelBg)
Rectangle DockPopover(Rectangle anchor, float w, float h);        // right of anchor, kept on screen
Rectangle DockLeftBottomUnder(float w, float h);                 // the very bottom left; DOCK_LEFT_BOTTOM panels stand on it (call first)
void DockBlock(Rectangle r);                                     // keep clicks off a rect the panel drew itself
void DockBlockRects(void);                                       // all of this frame's rects to ui_add_block_rect
Rectangle DockLast(DockSide side);                               // the last panel docked there this frame (zero: none)

// Widgets. Each returns true when clicked (it consumes the click); tip may be NULL.
void DockPanelBg(Rectangle content);                              // the panel look behind content (+ DOCK_PAD)
bool DockIconButton(Rectangle r, int sprite, Color tint, bool selected, bool locked, const char* tip);
bool DockListRow(Rectangle r, int sprite, Color tint, const char* label, bool selected, bool locked, const char* tip);
bool DockTextButton(Rectangle r, const char* label, bool selected, const char* tip);
void DockHeader(float x, float y, const char* text);             // a panel's small dim title
float DockListRowWidth(const char* label, bool sprite);

#endif
