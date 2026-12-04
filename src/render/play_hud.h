// play_hud.h - The tool column, the tool strip, the faces, the view strip (see play_hud.c)
#ifndef PLAY_HUD_H
#define PLAY_HUD_H

#include "../../vendor/raylib.h"

void PlayHudBlockRects(void);  // keep clicks off the column, the open flyout and the tool strip
void DrawPlayHudTabs(void);    // the column, flyout, tool strip, faces: draw + handle clicks (inside DrawUI)
bool PlayHudOpen(const char* tab, const char* group);   // open a tab / group by name (console "bar")
bool PlayHudKeys(void);        // the keys: a tool in the open group, a tab (again: next group); true = used
bool PlayHudCloseTab(void);    // Esc with no tool: close the open flyout; false if none was open
Rectangle FaceStripRect(void); // top centre: the faces (zero with none or too many)
float TopCentreY(void);        // where the town line / messages start (under the faces)
void DrawTownOverview(void);   // the town in one line, top centre (only when there is a town)
Rectangle ViewStripRect(void); // bottom right: Z level, idle count, front view, help (one row)
void DrawViewStrip(void);      // draw + handle clicks

#endif
