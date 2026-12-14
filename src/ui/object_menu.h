// object_menu.h - The menu on the thing clicked (docs/todo/ui/game-structure.md step 7.4)
//
// With a person selected, in a game that has it (GameDef.objectMenu: dollhouse), a left click on
// a thing opens what that person can do with it: sleep in this bed, use this toilet, eat that
// bread, sit, go here. A click on a row does it (Shift adds it to the person's plan); a row it
// can't do now is greyed with the reason. The commands are the action queue's
// (QueueCommandsAt, src/entities/action_queue.h): E does the first of them without the menu.
#ifndef OBJECT_MENU_H
#define OBJECT_MENU_H

#include <stdbool.h>

bool ObjectMenuWanted(void);                      // the active game has it, a mover is selected
// Opens the menu for the selected mover on cell (x, y, z) if there is something to do there
// besides walking to it. False: nothing there (the click goes on as usual).
bool ObjectMenuTryOpen(int moverIdx, int x, int y, int z);
void ObjectMenuClose(void);
bool ObjectMenuIsOpen(void);
void ObjectMenuDraw(void);                        // after the inspector (the dock frame has begun)

#endif
