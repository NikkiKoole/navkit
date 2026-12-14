// object_menu.c - The menu on the thing clicked: see object_menu.h
#include "object_menu.h"
#include "dock.h"
#include "../game_state.h"
#include "../core/games.h"
#include "../core/selection.h"
#include "../entities/action_queue.h"

static struct {
    bool open;
    int mover;
    int x, y, z;
    int openedFrame;   // the click that opened it is still "pressed" this frame: rows ignore it
} om = { .mover = -1 };

static int omFrame;    // frames drawn (ObjectMenuDraw)

bool ObjectMenuWanted(void) {
    const GameDef* g = GameActive();
    return g && g->objectMenu && selection.kind == SEL_MOVER && SelectionValid();
}

bool ObjectMenuTryOpen(int moverIdx, int x, int y, int z) {
    CellCommand cmds[MAX_CELL_COMMANDS];
    int n = QueueCommandsAt(moverIdx, x, y, z, false, cmds, MAX_CELL_COMMANDS);
    bool something = false;   // more than "go here": walking somewhere stays E (or a click on ground)
    for (int i = 0; i < n; i++) if (cmds[i].verb != CMD_GO) something = true;
    if (!something) return false;
    om.open = true;
    om.mover = moverIdx;
    om.x = x; om.y = y; om.z = z;
    om.openedFrame = omFrame;
    return true;
}

void ObjectMenuClose(void) { om.open = false; om.mover = -1; }
bool ObjectMenuIsOpen(void) { return om.open; }

void ObjectMenuDraw(void) {
    omFrame++;
    if (!om.open) return;
    if (selection.kind != SEL_MOVER || selection.idx != om.mover || !SelectionValid()) { ObjectMenuClose(); return; }
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    CellCommand cmds[MAX_CELL_COMMANDS];
    int n = QueueCommandsAt(om.mover, om.x, om.y, om.z, shift, cmds, MAX_CELL_COMMANDS);
    if (n == 0) { ObjectMenuClose(); return; }

    char labels[MAX_CELL_COMMANDS][64];
    const char* title = TextFormat("%s: %s%s", MoverDisplayName(om.mover), QueueCellName(om.x, om.y, om.z), shift ? " (then)" : "");
    char titleBuf[80];
    snprintf(titleBuf, sizeof titleBuf, "%s", title);
    float w = (float)MeasureTextUI(titleBuf, DOCK_FONT - 2) + 8;
    for (int i = 0; i < n; i++) {
        if (cmds[i].why) snprintf(labels[i], sizeof labels[i], "%s - %s", cmds[i].label, cmds[i].why);
        else snprintf(labels[i], sizeof labels[i], "%s", cmds[i].label);
        float lw = DockListRowWidth(labels[i], false);
        if (lw > w) w = lw;
    }
    const float headH = 20;
    float size = CELL_SIZE * zoom;
    Rectangle cell = { offset.x + om.x * size, offset.y + om.y * size, size, size };
    Rectangle r = DockPopover(cell, w, headH + n * DOCK_ROW_H);
    Rectangle ip = InspectorPanelRect();   // the person's panel: open left of the thing instead of over it
    if (ip.width > 0 && CheckCollisionRecs(r, ip) && cell.x - DOCK_GAP - w - DOCK_PAD >= 0) {
        r.x = cell.x - DOCK_GAP - DOCK_PAD - w;
        if (r.y + r.height > ip.y && r.x + r.width + DOCK_PAD > ip.x) r.y = ip.y - r.height - DOCK_PAD;   // still in the way: above it
        DockBlock((Rectangle){ r.x - DOCK_PAD, r.y - DOCK_PAD, r.width + 2 * DOCK_PAD, r.height + 2 * DOCK_PAD });
    }
    DockPanelBg(r);
    DockHeader(r.x, r.y + 2, titleBuf);
    for (int i = 0; i < n; i++) {
        Rectangle row = { r.x, r.y + headH + i * DOCK_ROW_H, w, DOCK_ROW_H };
        bool hit = DockListRow(row, -1, WHITE, labels[i], false, cmds[i].why != NULL,
                               cmds[i].why ? NULL : "Shift: after what the person is doing");
        if (!hit || om.openedFrame == omFrame - 1) continue;
        char said[128];
        bool ok = QueueCommandRun(om.mover, om.x, om.y, om.z, &cmds[i], shift, said, sizeof said);
        AddMessage(said[0] ? said : "Nothing to do there", ok ? SKYBLUE : GRAY);
        ObjectMenuClose();
        break;
    }
}
