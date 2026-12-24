/* The in-game Settings screen (host/settingsmenu.c) and the options it changes (host/settings.c), for Colosseum and XD
 * alike. The field menu's SETTINGS opens it (Colosseum: host/saveanywhere.c; XD: host/xd/fieldmenu.c). */
#ifndef COLO_SETTINGS_H
#define COLO_SETTINGS_H

#include "port_include/port_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the screen (settingsmenu.c), on the game's thread ---- */
void colo_settings_open(void);            /* shows it; returns at once */
void colo_settings_open_page(int page);   /* shows it directly on `page` (COLO_SETTINGS_*) */
int colo_settings_is_open(void);          /* 1 until the player closes it */
void colo_settings_pause_menu(int open);  /* 1 while the field START pause menu is open */
int colo_settings_pause_menu_open(void);
/* PADRead, controller 1, each read: while the screen is up (or its buttons are still held after it closed) it takes the
 * buttons and stick, and returns 1: the game then sees an idle controller */
int colo_settings_pad(u16 buttons, int stick_x, int stick_y);
int colo_settings_pad_ex(u16 buttons, int stick_x, int stick_y, int select_held);
/* a finger on the window (host/touch.h's TOUCH_*, and 0 to 1 across it from its top left): 1 when it is the screen's; -1: the fingers are gone */
int colo_settings_finger(int what, float x, float y);
/* how much of a box, in the window's pixels, the screen is behind while it is up: 0 to 1 */
float colo_settings_behind(float x0, float y0, float x1, float y1);

/* ---- the options (settings.c) ---- */
enum { COLO_SETTINGS_DISPLAY, COLO_SETTINGS_GRAPHICS, COLO_SETTINGS_SOUND, COLO_SETTINGS_COOP, COLO_SETTINGS_CHEATS, COLO_SETTINGS_PAGES };
enum { COLO_ROW_LIST, COLO_ROW_SWITCH, COLO_ROW_SLIDER, COLO_ROW_ACTION };

typedef struct {
    const char* label;
    const char* hint;     /* what it does, and when a change takes effect when that is later */
    int kind;             /* COLO_ROW_* */
    const PortSetting* s; /* its values: count, valueName, get, set (sms_gx's, or the volumes here) */
} ColoSettingRow;

const char* colo_settings_page_name(int page);
int colo_settings_rows(int page);                        /* the rows this machine can change now */
const ColoSettingRow* colo_settings_row(int page, int i);
/* Sets a row to a value; 1 done (and kept for the launcher), 0 refused */
int colo_settings_set(const ColoSettingRow* row, int value);
int colo_settings_kept(void);                            /* 1: started by the launcher, which keeps the changes */

/* the volumes, 0 to 256 (256 as the game plays): everything (host/audio.c), and MusyX's music or its sound effects
 * (port_src/musyx_dsp.c, for a voice of a song or of a sound effect) */
int colo_volume_master(void);
int colo_volume_group(int music);
int colo_volume_cry(void);

#ifdef __cplusplus
}
#endif

#endif
