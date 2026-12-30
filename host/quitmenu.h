/* The in-game Quit pop-up (host/quitmenu.c), for Colosseum and XD alike: the field menu's QUIT
 * opens it (Colosseum: host/saveanywhere.c; XD: host/xd/settingsitem.c) with an "Are you sure?"
 * confirmation and options to Close Game, return to the Main Menu, or Reload Save. */
#ifndef COLO_QUITMENU_H
#define COLO_QUITMENU_H

#include "colo.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    COLO_QUIT_NONE = 0,
    COLO_QUIT_CANCEL,
    COLO_QUIT_CLOSE_GAME,
    COLO_QUIT_MAIN_MENU,
    COLO_QUIT_RELOAD_SAVE,
};

void colo_quitmenu_open(void);
int colo_quitmenu_is_open(void);
int colo_quitmenu_result(void);
/* a finger on it (panelkit.h, panel_finger); 1: it is the pop-up's */
int colo_quitmenu_finger(int what, float x, float y);
/* PADRead, controller 1, each read: while the pop-up is up (or its buttons are still held after it
 * closes) it takes the buttons and stick, and returns 1 so the game sees an idle controller. */
int colo_quitmenu_pad(u16 buttons, int stick_x, int stick_y);
/* Cleanly shut down the renderer and exit the process. */
void colo_quitmenu_close_game(void);

#ifdef __cplusplus
}
#endif

#endif
