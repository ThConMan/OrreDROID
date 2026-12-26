#ifndef TOUCH_H
#define TOUCH_H
#include "colo.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    u16 buttons;              /* the GameCube's, and as pad.cpp has them 0x8000 for FAST_FORWARD, 0x4000 for GBA, 0x2000 for a controller's Back */
    int sx, sy, cx, cy, l, r; /* sticks to +-100, triggers to 255 */
    int active;               /* a finger is on a control */
} TouchPad;

enum { TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP };
enum { TOUCH_KEY_WARP, TOUCH_KEY_UP, TOUCH_KEY_DOWN, TOUCH_KEY_OK, TOUCH_KEY_BACK };   /* colo_touch_key, for the renderer's menus */

int colo_touch_on(void);
/* a finger, across the window from its top left (0 to 1) */
void colo_touch_finger(int what, long long finger, float x, float y);
void colo_touch_release(void);   /* the window lost the fingers */
void colo_leave(int over);       /* to the launcher, at the main thread's next controller read; over: the game has ended */
void colo_touch_visit(void);     /* (which is here) */
void colo_touch_note(const char* text);   /* a line at the top of the screen for a moment */
void colo_touch_saved(void);              /* the save icon in the screen's corner, for a moment */
/* (a window taller than wide has the picture at its top and the controls under it; the player can move and size both) */
/* once each time the game reads its controller; controller_used: a real one was, which puts the touch controls away */
void colo_touch_read(TouchPad* out, int controller_used);
/* after each look for controllers: how many there are. One coming, or a handheld with controls of its own (an AYN Thor),
 * starts the touch controls put away; the last one going brings them back */
void colo_touch_controllers(int count);

#ifdef __cplusplus
}
#endif
#endif
