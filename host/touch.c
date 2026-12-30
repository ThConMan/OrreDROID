/* Touch controls: the GameCube controller drawn over the game, and an editor for where its parts are.
 *
 * On by default on an iPhone. COLO_TOUCH=1 turns them on elsewhere, where the mouse is a finger (for testing);
 * COLO_TOUCH=0 turns them off. Using a real controller puts them away, and a touch brings them back.
 *
 * EDIT opens the editor, with the few things most players want; the rest is behind its More. Nothing picked: add up to sixteen buttons that do what the player picks (a hotkey by what it does,
 * one of the controller's buttons, or several at once), leave only the few buttons the games need, how strongly the controls show, whether a press is felt, whether the Control Stick
 * starts wherever the thumb lands, and the live stats: the frame rate alone, or with the frame times, the memory, and the
 * phone's heat and battery, in a box that moves and sizes as a control does (and presses nothing); COLO_STATS=1 starts with
 * them all. A control picked (tapped): drag it to move it, pinch (or Smaller and Bigger) to size it, make it wider or
 * narrower, copy or hide it, give it a colour and a strength of its own, have a button repeat while it is held or stay down
 * until the next tap. A tap beside the controls picks none. The game's own picture (More, Game screen): the same, and taller or shorter,
 * past the screen's edges too. Undo takes back one thing after another. The small save icon that shows for a moment when
 * the game has saved by itself moves, sizes and hides as a control does. The game keeps running and sees an idle controller
 * meanwhile. The layout is kept in touch.txt in the working directory (the app's folder in Files), or COLO_TOUCH_LAYOUT's
 * path, and can be edited by hand:
 *   OPACITY = 50          percent
 *   STICK_MODE = fixed    or floating
 *   VIBRATION = on
 *   SHOW_STATS = off      fps or all
 *   SCREEN = 0.50 0.50 1.20 1.00   the picture: its middle, across and down the screen (0 to 1), and how many times as wide
 *                           and as tall as it starts
 *   A = 0.80 0.60 0.20 on   the middle, across and down the screen (0 to 1), the height as a part of the screen's, on or off;
 *                           then any of: rapid (pressed over and over while held) or stays (down until the next tap),
 *                           wide=1.50 (times as wide), colour=red, strength=80 (percent; 0: it works but isn't seen)
 *   ADD L+R = 0.50 0.50 0.14 on   a button of the player's own; a hotkey by its name: ADD NEXT_TAB = ...
 *
 * A phone held upright has the game's picture at the top, as wide as the screen, and the controls under it in places of
 * their own, kept in touch-vertical.txt (COLO_TOUCH_LAYOUT's path with -vertical before its ending). They make room for a
 * picture that is made taller, until the player has moved one of them.
 *
 * COLO_TOUCH_TEST=read:what:finger:x:y,... plays touches (what: d, m or u), counted in controller reads. */
#include "touch.h"
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#if COLO_ANDROID
#include <sys/system_properties.h>
#endif
#ifdef __APPLE__
#include <pthread.h>
#endif

extern void GXPC_WindowSize(int* w, int* h);
extern void GXPC_SetPictureArea(const float fit[4], const float area[4], int win_w, int win_h);
extern void GXPC_TouchPanel(int slot, const u8* rgba, int w, int h, int x, int y);
typedef struct { float fps, frame_ms, worst_ms, gpu_ms; int width, height; } Live;   /* (gx_pc.h's GXPCLive) */
extern void GXPC_LiveStats(Live* out);
extern int GXPC_FrameTimes(float* ms, int most);
extern int colo_fps(void);   /* past 120: no limit */
extern int GXPC_GameInputBlocked(void);   /* the warp or cheat menu is up */
extern int GXPC_WarpMenuOpen(void);
extern void GXPC_WarpMenuTouch(int how);   /* 1: on a phone, 2: and worked by touch */
extern int GXPC_WarpMenuFinger(int what, float x, float y);
extern int port_warp_ready(void);          /* the player is free to walk, so a warp can start */
extern int colo_quitmenu_is_open(void), colo_quitmenu_finger(int what, float x, float y);
extern int colo_saves_is_open(void), colo_saves_finger(int what, float x, float y);
extern int GXPC_GamePanelAt(int* x, int* y, int* w, int* h);
extern int colo_online_enabled(void);
extern void colo_quick_moves_turn_on(void);
extern void colo_touch_key(int key, int down, int again);   /* pad.cpp */
extern int colo_hdfont_text(const char* utf8, float height, u8* out, int w, int h, int max_w);

enum { STICK, CSTICK, DPAD, BUTTON_A, BUTTON_B, BUTTON_X, BUTTON_Y, BUTTON_Z, BUTTON_L, BUTTON_R, BUTTON_START, FAST, EDIT, MENU, STATS, SAVED, ADDED, CONTROLS = ADDED + 16 };
enum { SLOT_KNOB = CONTROLS, SLOT_CKNOB, SLOT_NOTE, SLOT_EDGE, SLOT_BAR = SLOT_EDGE + 4, SLOTS };   /* the renderer's panels: the controls, then these */
enum { PAD_LEFT = 1, PAD_RIGHT = 2, PAD_DOWN = 4, PAD_UP = 8 };

/* Where each starts: from the left (right when negative) and up from the bottom (down from the top when negative), and
 * its height, all in screen heights. The sides are left clear of the phone's camera, the bottom of its home bar. */
static struct { const char *name, *title, *label; u32 bit; u8 rgb[3]; float side, up, size, wide; } kinds[CONTROLS] = {
    {"STICK", "Control Stick", "", 0, {150, 150, 160}, 0.40f, 0.36f, 0.36f, 1},
    {"CSTICK", "C Stick", "C", 0, {235, 190, 40}, -0.42f, 0.17f, 0.21f, 1},
    {"DPAD", "D-Pad", "", 0, {150, 150, 160}, 0.72f, 0.18f, 0.25f, 1},
    {"A", "A", "A", 0x0100, {40, 170, 110}, -0.42f, 0.42f, 0.20f, 1},
    {"B", "B", "B", 0x0200, {205, 55, 55}, -0.61f, 0.31f, 0.14f, 1},
    {"X", "X", "X", 0x0400, {150, 150, 160}, -0.235f, 0.46f, 0.14f, 1},
    {"Y", "Y", "Y", 0x0800, {150, 150, 160}, -0.42f, 0.62f, 0.14f, 1},
    {"Z", "Z", "Z", 0x0010, {105, 80, 190}, -0.28f, -0.25f, 0.10f, 1.8f},
    {"L", "L", "L", 0x0040, {150, 150, 160}, 0.30f, -0.11f, 0.12f, 1.9f},
    {"R", "R", "R", 0x0020, {150, 150, 160}, -0.30f, -0.11f, 0.12f, 1.9f},
    {"START", "Start", "START", 0x1000, {150, 150, 160}, -0.80f, 0.11f, 0.08f, 2.0f},
    {"FAST", "Fast-forward", ">>", 0x8000, {150, 150, 160}, -0.58f, -0.10f, 0.08f, 1.7f},
    {"EDIT", "Edit", "EDIT", 0, {150, 150, 160}, 0.48f, -0.10f, 0.07f, 1.6f},
    {"MENU", "Launcher", "MENU", 0, {150, 150, 160}, 0.61f, -0.10f, 0.07f, 1.4f},
    {"STATS", "Live stats", "", 0, {18, 20, 28}, 0, 0, 0, 1},   /* (stats_shape; in the middle of the top) */
    {"SAVED", "Save icon", "", 0, {255, 255, 255}, -0.085f, -0.085f, 0.075f, 1},
};

/* The same held upright, all in parts of the screen's width: from the left or the right, and up from the phone's home bar */
static const struct { float side, up, size; } upright_places[ADDED] = {
    [STICK] = {0.245f, 0.69f, 0.38f}, [CSTICK] = {-0.24f, 0.255f, 0.22f}, [DPAD] = {0.25f, 0.27f, 0.28f},
    [BUTTON_A] = {-0.25f, 0.65f, 0.21f}, [BUTTON_B] = {-0.44f, 0.55f, 0.145f}, [BUTTON_X] = {-0.08f, 0.71f, 0.135f}, [BUTTON_Y] = {-0.29f, 0.83f, 0.135f},
    [BUTTON_Z] = {-0.46f, 0.965f, 0.085f}, [BUTTON_L] = {0.14f, 0.965f, 0.11f}, [BUTTON_R] = {-0.14f, 0.965f, 0.11f},
    [BUTTON_START] = {0.50f, 0.055f, 0.075f}, [FAST] = {0.50f, 0.36f, 0.075f}, [EDIT] = {0.11f, 0.055f, 0.07f}, [MENU] = {-0.11f, 0.055f, 0.07f},
};
enum { UPRIGHT_TALL = 103 };   /* as much room as they need, in hundredths of the width */

/* The hotkeys: what the games and the port do with a button, by what it does. Above the controller's own bits; most are
 * one of its buttons by another name (pressed_as), checked in both games' menus: Left and Right turn the bag's pockets and a
 * Pokemon's pages, and X, Y and START all open the field menu. */
enum { PREV_TAB = 1 << 16, NEXT_TAB = 1 << 17, GAME_MENU = 1 << 18, QUICK_MOVES = 1 << 19, RESET_GAME = 1 << 20, WALK = 1 << 21,
       TO_SETTINGS = 1 << 22, TO_CHEATS = 1 << 23, TO_WARP = 1 << 24, C_UP = 1 << 25, C_DOWN = 1 << 26, C_LEFT = 1 << 27, C_RIGHT = 1 << 28, TO_STATS = 1 << 29 };
static u32 pressed_as(u32 b)
{
    if (b & PREV_TAB) b |= PAD_LEFT;
    if (b & NEXT_TAB) b |= PAD_RIGHT;
    if (b & GAME_MENU) b |= 0x1000;
    if (b & QUICK_MOVES) b |= 0x0010;
    if (b & RESET_GAME) b |= 0x1600;   /* (B, X and START) */
    return b;
}

/* What an added button can do, in the picker's order (a row of four at a time, three of the hotkeys): the controller's buttons on one page, the
 * hotkeys on the other, everything the keyboard has that makes sense on a phone, by the name that is then on the button */
enum { PLAIN = 16, HOT_CELLS = 3 };
static const struct { const char *name, *label; u32 bit; const char *title, *tip; } presses[] = {
    {"A", "A", 0x0100, NULL, NULL}, {"B", "B", 0x0200, NULL, NULL}, {"X", "X", 0x0400, NULL, NULL}, {"Y", "Y", 0x0800, NULL, NULL},
    {"UP", "Up", PAD_UP, NULL, NULL}, {"DOWN", "Down", PAD_DOWN, NULL, NULL}, {"LEFT", "Left", PAD_LEFT, NULL, NULL}, {"RIGHT", "Right", PAD_RIGHT, NULL, NULL},
    {"L", "L", 0x0040, NULL, NULL}, {"R", "R", 0x0020, NULL, NULL}, {"Z", "Z", 0x0010, NULL, NULL}, {"START", "START", 0x1000, NULL, NULL},
    {"C_UP", "C Up", C_UP, NULL, NULL}, {"C_DOWN", "C Down", C_DOWN, NULL, NULL}, {"C_LEFT", "C Left", C_LEFT, NULL, NULL}, {"C_RIGHT", "C Right", C_RIGHT, NULL, NULL},
    {"GAME_MENU", "PAUSE", GAME_MENU, "Pause menu", "Pokemon, bag, save"}, {"PREV_TAB", "< PAGE", PREV_TAB, "Page left", "Previous bag pocket"},
    {"NEXT_TAB", "PAGE >", NEXT_TAB, "Page right", "Next bag pocket"}, {"QUICK_MOVES", "MOVES", QUICK_MOVES, "Quick moves", "Attack with A, B, X, Y"},
    {"FAST", "FAST", 0x8000, "Speed up", "Fast-forward the game"}, {"WALK", "WALK", WALK, "Walk slowly", "Hold it while moving"},
    {"WARP", "WARP", TO_WARP, "Warp", "Jump to another place"}, {"CHEATS", "CHEATS", TO_CHEATS, "Cheats", "Open the cheat list"},
    {"SETTINGS", "SETTINGS", TO_SETTINGS, "Settings", "Open the game's settings"}, {"STATS", "FPS", TO_STATS, "Frame rate", "Show or hide it"},
    {"GBA", "GBA", 0x4000, "Game Boy", "Play your linked GBA"}, {"RESET", "QUIT", RESET_GAME, "Quit", "Hold it to close the game"},
    {"SELECT", "SELECT", 0x2000, "Select", NULL},
};
enum { PRESSES = sizeof presses / sizeof *presses, OFFERED = PRESSES - 1 };   /* (SELECT is a controller's way to Warp: layouts that have it keep it) */
static char added_label[CONTROLS - ADDED][64];

enum { ONCE, RAPID, STAYS };   /* how a button presses */
enum { RAPID_READS = 3 };      /* controller reads down, then as many up: ten presses a second */

/* what a control can be coloured, after its own */
static const struct { const char* name; u8 rgb[3]; } colours[] = {
    {"own", {0, 0, 0}}, {"red", {215, 50, 50}}, {"orange", {235, 125, 35}}, {"yellow", {230, 190, 40}}, {"green", {40, 170, 110}}, {"blue", {60, 120, 215}},
    {"purple", {125, 80, 205}}, {"pink", {230, 105, 170}}, {"white", {235, 235, 240}}, {"black", {22, 24, 30}},
};
enum { COLOURS = sizeof colours / sizeof *colours };

/* set: the player's, not a default; wide: times its own width (0: 1); strong: 0 as the rest, below 0 not seen, else its own */
typedef struct { float x, y, size; u8 shown, set, how, colour; float wide, strong; } Place;
static Place places[CONTROLS];
static int opacity = 50, floating, buzz = 1;
enum { STATS_OFF, STATS_FPS, STATS_ALL };
static int stats;
static int win_w, win_h;
static int upright;            /* taller than wide */
static int safe_top, safe_bottom;   /* the phone's camera and home bar then, in pixels */

/* The game's picture: its middle as parts of the window, and how many times as wide and as tall as it starts. It starts as
 * the whole window, or held upright as the window's width, 4:3, under the camera. */
typedef struct { float x, y, w, h; int set; } Screen;
static Screen screen;
typedef struct { float x, y, w, h; } Area;   /* pixels, from the window's top left */
static Area base_area(void)
{
    if (!upright) return (Area){0, 0, (float)win_w, (float)win_h};
    return (Area){0, (float)safe_top, (float)win_w, (float)win_w * 0.75f};
}
static Area screen_area(void)
{
    const Area b = base_area();
    if (!screen.set) return b;
    const float w = b.w * screen.w, h = b.h * screen.h;
    return (Area){screen.x * (float)win_w - w / 2, screen.y * (float)win_h - h / 2, w, h};
}
/* where the controls' room starts upright: they keep more than half their size */
static float picture_end(void)
{
    const Area b = base_area(), a = screen_area();
    return fmaxf(b.y + b.h, fminf(a.y + a.h, (float)(win_h - safe_bottom) - 0.60f * (float)win_w));
}

/* ---- fingers ---- */
enum { NOTHING = -1, SLIDING = -2, SCREEN = -3, TOOLBAR = -4, SETTINGS = -6, WARP_MENU = -7, QUIT_MENU = -8, SAVES = -9, TOOL = -100 };   /* TOOL - n: the toolbar's button n */
typedef struct { long long id; int used, on; float x, y, from_x, from_y; int reads; } Finger;   /* reads: since it pressed */
static Finger fingers[10];
static u32 tapped;             /* pressed since the last read, however briefly */
static u8 tapped_pad;
static u8 down[CONTROLS];     /* a button that stays, and is down */
static float stick_x, stick_y; /* the Control Stick's middle, while it is held */
static int away;               /* a controller is being used */

/* ---- the editor ---- */
enum { ADD = 1, THE_SCREEN, WHICH_STATS, UNDO, FADE, STICK_MODE, BUZZ, RESET, DONE,
       SMALLER, BIGGER, NARROWER, WIDER, DUPLICATE, HIDE, CHOOSE, HOW, COLOUR, STRONG, NORMAL, BACK,
       SHORTER, TALLER, MIDDLE_IT, FEWER, MORE, TOOLS };
/* What the toolbar has: one row for what is picked, and the rest behind its More, three to a row. A tool that can't be used
 * on what is picked isn't there (fits). */
enum { ROWS = 4, CELLS = 6, TOOL_LISTS = 3, MOST = ROWS * CELLS };
static const u8 first_tools[TOOL_LISTS][CELLS + 1] = {{ADD, UNDO, MORE, DONE}, {SMALLER, BIGGER, HIDE, UNDO, MORE, DONE}, {SMALLER, BIGGER, UNDO, MORE, BACK, DONE}};
static const u8 more_tools[TOOL_LISTS][MOST] = {{FEWER, THE_SCREEN, WHICH_STATS, FADE, STICK_MODE, BUZZ, RESET, BACK},
    {NARROWER, WIDER, DUPLICATE, HOW, COLOUR, STRONG, CHOOSE, NORMAL, BACK}, {NARROWER, WIDER, MIDDLE_IT, SHORTER, TALLER, NORMAL, BACK}};
static int more;                /* the second page of them */
enum { OTHER_PAGE = PRESSES, SEVERAL, CANCEL, PICKED, PICKS };   /* the picker's: what can be pressed, then these */
static int several;             /* the picker takes buttons to press together, until OK; else one tap is enough */
static int picking = NOTHING;   /* the added button whose presses are being picked */
static u32 picks;
static int hot_page;            /* the picker's page */
static int editing, chosen = NOTHING, changed, sure;
static float bar_x = 0.5f, bar_y = 0.5f;
static float pinch_from, pinch_size, pinch_x, pinch_y;
static Screen pinch_screen;

int colo_touch_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("COLO_TOUCH");
        on = e && *e ? strcmp(e, "0") != 0 : COLO_AOT;
    }
    return on;
}

static float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float half_h(int c) { return places[c].size * (float)win_h / 2; }
static float wide(int c) { return kinds[c].wide * (places[c].wide > 0 ? places[c].wide : 1); }
static float half_w(int c) { return half_h(c) * wide(c); }
static float mid_x(int c) { return places[c].x * (float)win_w; }
static float mid_y(int c) { return places[c].y * (float)win_h; }

static int there(int c) { return c == STATS ? stats : c < ADDED || kinds[c].bit; }
static int is_button(int c) { return c >= 0 && kinds[c].bit; }
static int widens(int c) { return is_button(c) || c == EDIT || c == MENU; }   /* (a stick and the D-pad stay round) */
static const u8* rgb_of(int c) { return places[c].colour ? colours[places[c].colour].rgb : kinds[c].rgb; }

/* a press is felt: the phone's lightest tap (host/ios_launcher.m) */
static void feel(void)
{
#if COLO_IOS
    extern void colo_ios_tap(void);
    if (buzz) colo_ios_tap();
#elif COLO_ANDROID
    extern void colo_android_tap(void);
    if (buzz) colo_android_tap();
#endif
}

/* ---------------------------------------------------------------- the layout */
/* an added button presses these; none: it is gone */
static void set_presses(int c, u32 bits)
{
    char* label = added_label[c - ADDED];
    int n = 0;
    u32 last = 0;
    label[0] = 0;
    for (int i = 0; i < PRESSES; i++) {
        if (!(bits & presses[i].bit)) continue;
        const size_t at = strlen(label);
        snprintf(label + at, sizeof added_label[0] - at, "%s%s", n++ ? "+" : "", presses[i].label);
        last = presses[i].bit;
    }
    static const u8 blue[3] = {70, 120, 190};
    memcpy(kinds[c].rgb, blue, 3);
    for (int k = BUTTON_A; n == 1 && k < EDIT; k++) if (kinds[k].bit == last) memcpy(kinds[c].rgb, kinds[k].rgb, 3);
    kinds[c].name = "ADD"; kinds[c].title = kinds[c].label = label;
    kinds[c].bit = bits;
    kinds[c].wide = strlen(label) > 5 ? 2.4f : strlen(label) > 1 ? 1.8f : 1;
    down[c] = 0;
    if (!bits) places[c] = (Place){0};
}

static void keep_inside(int c)
{
    Place* p = &places[c];
    p->size = clamp(p->size, upright ? 0.02f : 0.04f, 1);
    if (p->wide > 0) p->wide = clamp(p->wide, 0.5f / kinds[c].wide, 8 / kinds[c].wide);
    const float w = half_w(c) / (float)win_w, h = p->size / 2;
    p->x = w < 0.5f ? clamp(p->x, w, 1 - w) : 0.5f;
    p->y = clamp(p->y, h, 1 - h);
}

/* it can go past the window's edges, but not out of reach */
static void keep_screen(void)
{
    const Area b = base_area();
    screen.w = clamp(screen.w, 0.25f, 2 * (float)win_w / b.w);
    screen.h = clamp(screen.h, 0.25f, 2 * (float)win_h / b.h);
    const float w = b.w * screen.w / 2 / (float)win_w, h = b.h * screen.h / 2 / (float)win_h;   /* halves, as parts of the window */
    const float in_w = fminf(w, 0.2f), in_h = fminf(h, 0.2f);
    screen.x = clamp(screen.x, in_w - w, 1 - in_w + w);
    screen.y = clamp(screen.y, in_h - h, 1 - in_h + h);
}
static void normal_screen(void)
{
    const Area b = base_area();
    screen = (Screen){(b.x + b.w / 2) / (float)win_w, (b.y + b.h / 2) / (float)win_h, 1, 1, 0};
}
static void show_screen(void)
{
    const Area b = base_area(), a = screen_area();
    if (!upright && !screen.set) GXPC_SetPictureArea(NULL, NULL, 0, 0);
    else GXPC_SetPictureArea((float[4]){b.x, b.y, b.w, b.h}, (float[4]){a.x, a.y, a.w, a.h}, win_w, win_h);
}

/* the box is as big as what it says: the same letters either way */
static void stats_shape(void)
{
    kinds[STATS].size = stats == STATS_ALL ? 0.30f : 0.066f;
    kinds[STATS].wide = stats == STATS_ALL ? 1.95f : 2.7f;
    kinds[STATS].up = -(0.03f + kinds[STATS].size / 2);
}
static void set_stats(int to)
{
    const float was = kinds[STATS].size, top = places[STATS].y - places[STATS].size / 2;
    stats = to;
    stats_shape();
    if (!places[STATS].set || was <= 0) return;   /* (place_defaults) */
    places[STATS].size *= kinds[STATS].size / was;
    places[STATS].y = top + places[STATS].size / 2;
    keep_inside(STATS);
}

static void place_defaults(void)
{
    if (upright) {   /* in the room under the picture: smaller on a short screen, in its middle on a long one */
        const float w = (float)win_w, h = (float)win_h, room = h - (float)safe_bottom - picture_end();
        const float unit = fminf(w, room * 100 / UPRIGHT_TALL), spare_room = fmaxf(0, room - unit * UPRIGHT_TALL / 100);
        for (int c = 0; c < ADDED; c++) {
            Place* p = &places[c];
            if (p->set) continue;
            const float side = upright_places[c].side;
            *p = (Place){(side == 0.5f ? w / 2 : side < 0 ? w + side * unit : side * unit) / w, 1 - ((float)safe_bottom + upright_places[c].up * unit + spare_room * 0.45f) / h,
                         upright_places[c].size * unit / h, 1, 0, ONCE, 0, 0, 0};
            if (c == STATS) *p = (Place){0.5f, ((float)safe_top + kinds[c].size * w * 0.62f) / h, kinds[c].size * w / h, 1, 0, ONCE, 0, 0, 0};
            if (c == SAVED) *p = (Place){1 - 0.06f, ((float)safe_top + 0.06f * w) / h, 0.065f * w / h, 1, 0, ONCE, 0, 0, 0};
        }
        return;
    }
    const float aspect = (float)win_w / (float)win_h;
    const float fit = aspect < 1.95f ? aspect / 1.95f : 1;   /* a squarer screen (an iPad) gets smaller ones, not overlapping ones */
    for (int c = 0; c < CONTROLS; c++) {
        Place* p = &places[c];
        if (p->set || c >= ADDED) continue;
        const float side = kinds[c].side * fit / aspect, up = kinds[c].up * fit;
        *p = (Place){c == STATS ? 0.5f : side < 0 ? 1 + side : side, up < 0 ? -up : 1 - up, kinds[c].size * fit, 1, 0, ONCE, 0, 0, 0};
    }
}

static const char* layout_path(void)
{
    const char* e = getenv("COLO_TOUCH_LAYOUT");
    if (!e || !*e) e = "touch.txt";
    if (!upright) return e;
    static char p[600];
    const char *dot = strrchr(e, '.'), *end = dot && !strpbrk(dot, "/\\") ? dot : e + strlen(e);
    snprintf(p, sizeof p, "%.*s-vertical%s", (int)(end - e), e, end);
    return p;
}

/* what follows a control's "on" or "off" */
static void load_rest(Place* p, char* rest)
{
    for (char* each = strtok(rest, " \t"); each; each = strtok(NULL, " \t")) {
        float v;
        if (!strcasecmp(each, "rapid")) p->how = RAPID;
        else if (!strcasecmp(each, "stays")) p->how = STAYS;
        else if (sscanf(each, "wide=%f", &v) == 1 && isfinite(v) && v > 0) p->wide = v;
        else if (sscanf(each, "strength=%f", &v) == 1 && isfinite(v)) p->strong = v <= 0 ? -1 : clamp(v, 10, 100) / 100;
        else if (!strncasecmp(each, "colour=", 7)) for (int i = 1; i < COLOURS; i++) if (!strcasecmp(each + 7, colours[i].name)) p->colour = (u8)i;
    }
}

static void load_layout(void)
{
    FILE* f = fopen(layout_path(), "r");
    if (!f) return;
    char line[256], name[32], value[100], shown[8];
    int added = ADDED;
    while (fgets(line, sizeof line, f)) {
        float x, y, size, tall;
        int rest = 0;
        line[strcspn(line, "#\r\n")] = 0;
        if (sscanf(line, " OPACITY = %d", &opacity) == 1) { opacity = opacity < 10 ? 10 : opacity > 100 ? 100 : opacity; continue; }
        if (sscanf(line, " STICK_MODE = %31s", value) == 1) { floating = !strcasecmp(value, "floating"); continue; }
        if (sscanf(line, " VIBRATION = %31s", value) == 1) { buzz = strcasecmp(value, "off") != 0; continue; }
        if (sscanf(line, " SHOW_STATS = %31s", value) == 1) { stats = !strcasecmp(value, "all") ? STATS_ALL : !strcasecmp(value, "fps") ? STATS_FPS : STATS_OFF; stats_shape(); continue; }
        if (sscanf(line, " SCREEN = %f %f %f %f", &x, &y, &size, &tall) == 4) {
            if (!isfinite(x) || !isfinite(y) || !isfinite(size) || !isfinite(tall)) continue;
            screen = (Screen){x, y, size, tall, 1};
            keep_screen();
            continue;
        }
        u32 bits = 0;
        if (sscanf(line, " ADD %99s = %f %f %f %7s%n", value, &x, &y, &size, shown, &rest) >= 5) {
            for (char* each = strtok(value, "+"); each; each = strtok(NULL, "+"))
                for (int i = 0; i < PRESSES; i++) if (!strcasecmp(each, presses[i].name)) bits |= presses[i].bit;
            if (!bits || added == CONTROLS) continue;
        } else if (sscanf(line, " %31[A-Za-z] = %f %f %f %7s%n", name, &x, &y, &size, shown, &rest) < 5) continue;
        if (!isfinite(x) || !isfinite(y) || !isfinite(size)) continue;
        Place p = {x, y, size, 1, 1, ONCE, 0, 0, 0};
        load_rest(&p, line + rest);
        if (bits) {
            set_presses(added, bits);
            places[added] = p;
            keep_inside(added++);
            continue;
        }
        for (int c = 0; c < ADDED; c++) {
            if (strcasecmp(name, kinds[c].name)) continue;
            p.shown = c == EDIT || c == STATS || strcasecmp(shown, "off") != 0;   /* (EDIT is the way back here) */
            if (!kinds[c].bit) p.how = ONCE;
            if (!widens(c)) p.wide = 0;
            places[c] = p;
            keep_inside(c);
        }
    }
    fclose(f);
    colo_log("[touch] layout from %s\n", layout_path());
}

static void save_layout(void)
{
    if (!changed) return;
    changed = 0;
    FILE* f = fopen(layout_path(), "w");
    if (!f) { colo_log("[touch] cannot write %s\n", layout_path()); return; }
    fprintf(f, "# Touch controls: the middle (across, down) and height as parts of the screen, on or off. Delete this file for the defaults.\n"
               "OPACITY = %d\nSTICK_MODE = %s\nVIBRATION = %s\nSHOW_STATS = %s\n", opacity, floating ? "floating" : "fixed", buzz ? "on" : "off",
            stats == STATS_ALL ? "all" : stats ? "fps" : "off");
    if (screen.set) fprintf(f, "SCREEN = %.4f %.4f %.4f %.4f\n", (double)screen.x, (double)screen.y, (double)screen.w, (double)screen.h);
    for (int c = 0; c < CONTROLS; c++) {   /* (only the player's own, so the rest still fit another screen) */
        if (!places[c].set || !there(c)) continue;
        fprintf(f, "%s", kinds[c].name);
        for (int i = 0, n = 0; c >= ADDED && i < PRESSES; i++) if (kinds[c].bit & presses[i].bit) fprintf(f, "%s%s", n++ ? "+" : " ", presses[i].name);
        const Place* p = &places[c];
        fprintf(f, " = %.4f %.4f %.4f %s%s", (double)p->x, (double)p->y, (double)p->size, p->shown ? "on" : "off", p->how == RAPID ? " rapid" : p->how == STAYS ? " stays" : "");
        if (p->wide > 0) fprintf(f, " wide=%.3f", (double)p->wide);
        if (p->colour) fprintf(f, " colour=%s", colours[p->colour].name);
        if (p->strong) fprintf(f, " strength=%d", p->strong < 0 ? 0 : (int)(p->strong * 100 + 0.5f));
        fprintf(f, "\n");
    }
    if (fclose(f)) colo_log("[touch] cannot write %s\n", layout_path());
}

/* ---- undo: what the layout was before each change */
typedef struct { Place places[CONTROLS]; u32 bits[CONTROLS - ADDED]; int opacity, floating, buzz, stats; Screen screen; } Layout;
enum { UNDOS = 30 };
static Layout undo[UNDOS], settled;   /* settled: as it was when the last change was over */
static int undos;
static Layout now_so(void)
{
    Layout l;
    memset(&l, 0, sizeof l);
    memcpy(l.places, places, sizeof places);
    for (int c = ADDED; c < CONTROLS; c++) l.bits[c - ADDED] = kinds[c].bit;
    l.opacity = opacity; l.floating = floating; l.buzz = buzz; l.stats = stats; l.screen = screen;
    return l;
}
static void settle(void)   /* a change is over */
{
    const Layout l = now_so();
    if (!memcmp(&l, &settled, sizeof l)) return;
    if (undos == UNDOS) memmove(undo, undo + 1, sizeof *undo * (size_t)--undos);
    undo[undos++] = settled;
    settled = l;
}
static void take_back(void)
{
    if (!undos) return;
    settled = undo[--undos];
    for (int c = ADDED; c < CONTROLS; c++) set_presses(c, settled.bits[c - ADDED]);
    opacity = settled.opacity; floating = settled.floating; buzz = settled.buzz; stats = settled.stats; screen = settled.screen;
    stats_shape();
    memcpy(places, settled.places, sizeof places);
    show_screen();
    if (chosen >= 0 && !there(chosen)) chosen = NOTHING;
    changed = 1;
}

/* the phone's camera and home bar, in pixels, as it is held now */
static void safe_room(int* top, int* bottom)
{
    *top = *bottom = 0;
#if COLO_IOS
    extern void colo_ios_safe(int* top, int* bottom);
    colo_ios_safe(top, bottom);
#elif COLO_ANDROID
    extern void colo_android_safe(int* top, int* bottom);
    colo_android_safe(top, bottom);
#else
    const char* e = getenv("COLO_TOUCH_SAFE");   /* test aid: top:bottom */
    if (e) sscanf(e, "%d:%d", top, bottom);
#endif
}

static int ready(void)
{
    int w = 0, h = 0;
    GXPC_WindowSize(&w, &h);
    if (w <= 0 || h <= 0) return 0;
    const int up = h > w;
    int top = 0, bottom = 0;
    if (up) safe_room(&top, &bottom);
    if (w == win_w && h == win_h && top == safe_top && bottom == safe_bottom) return 1;
    const int first = !win_w, turned = !first && up != upright;
    if (turned) {   /* the phone was turned: the other way has a layout of its own */
        save_layout();
        colo_touch_release();
        picking = chosen = NOTHING;
        sure = undos = 0;
        for (int c = 0; c < CONTROLS; c++) { places[c].set = 0; if (c >= ADDED) set_presses(c, 0); }
    }
    win_w = w; win_h = h; upright = up; safe_top = top; safe_bottom = bottom;
    stats_shape();
    if (first || turned) normal_screen();
    if (first || turned) {
        bar_x = 0.5f;
        bar_y = up ? ((float)top + (float)w * 0.375f) / (float)h : 0.5f;
        load_layout();
        const char* e = getenv("COLO_STATS");
        if (first && e && *e && strcmp(e, "0") != 0) set_stats(STATS_ALL);
        stats_shape();
        colo_log("[touch] the screen is %dx%d%s\n", w, h, up ? ", upright" : "");
    }
    if (screen.set) keep_screen(); else normal_screen();
    show_screen();
    place_defaults();
    for (int c = 0; c < CONTROLS; c++) if (there(c)) keep_inside(c);
    if (first || turned) settled = now_so();
    return 1;
}

/* ---------------------------------------------------------------- the toolbar */
/* A line of text over rows of buttons: the tools for what is picked, or the picker */
static int fits(int n)
{
    if (chosen < 0) return 1;
    const int box_or_icon = chosen == STATS || chosen == SAVED;
    if (n == CHOOSE) return chosen >= ADDED;
    if (n == DUPLICATE || n == HOW) return is_button(chosen);
    if (n == NARROWER || n == WIDER) return widens(chosen);
    if (n == COLOUR) return !box_or_icon;
    if (n == STRONG) return chosen != STATS;
    if (n == HIDE) return chosen != EDIT;
    return 1;
}
static const u8 (*tools(void))[CELLS + 1]   /* by rows, each ending in 0 */
{
    static u8 grid[ROWS + 1][CELLS + 1];
    const int list = chosen == SCREEN ? 2 : chosen >= 0 ? 1 : 0, across = more ? 3 : CELLS;
    const u8* from = more ? more_tools[list] : first_tools[list];
    int at = 0;
    memset(grid, 0, sizeof grid);
    for (; *from; from++) if (fits(*from)) { grid[at / across][at % across] = *from; at++; }
    return grid;
}
static int buttons(void) { return picking >= 0 ? PICKS : TOOLS; }
static int bar_rows(void)
{
    if (picking >= 0) return hot_page ? (OFFERED - PLAIN + HOT_CELLS - 1) / HOT_CELLS + 1 : 5;
    int n = 0;
    while (n < ROWS && tools()[n][0]) n++;
    return n;
}
static float bar_w(void) { return clamp((float)win_h, 0, 0.96f * (float)win_w); }
static float bar_gap(void) { return bar_w() * 0.016f; }
static float bar_cell(void) { return bar_w() * 0.1f; }
static float bar_text(void) { return bar_w() * 0.085f; }
/* where each has a line under its name that says what it does, or how it is set */
static int tall_rows(void) { return picking >= 0 ? hot_page ? bar_rows() - 1 : 0 : more ? bar_rows() : 0; }
static float row_h(int row) { return bar_cell() * (row < tall_rows() ? 1.3f : 1); }
static float row_y(int row) { float y = bar_text(); for (int i = 0; i < row; i++) y += row_h(i) + bar_gap(); return y; }
static float bar_h(void) { return row_y(bar_rows()) + bar_gap() * 0.5f; }
static void bar_box(float* x, float* y)   /* its top left */
{
    *x = clamp(bar_x * (float)win_w - bar_w() / 2, 0, (float)win_w - bar_w());
    *y = clamp(bar_y * (float)win_h - bar_h() / 2, 0, (float)win_h - bar_h());
}
/* button n, from the toolbar's top left; a row's buttons share its width. 0: it isn't there now */
static int tool_box(int n, float* x, float* y, float* w, float* h)
{
    int row = 0, at = 0, cells = 0;
    if (picking >= 0) {
        if (n < PRESSES && ((n >= PLAIN) != hot_page || n >= OFFERED)) return 0;
        static const u8 under[3][4] = {{OTHER_PAGE, SEVERAL, CANCEL}, {OTHER_PAGE, CANCEL}, {CANCEL, PICKED}};
        const u8* last = under[several ? 2 : hot_page];
        row = n >= PRESSES ? bar_rows() - 1 : hot_page ? (n - PLAIN) / HOT_CELLS : n / 4;
        at = hot_page ? (n - PLAIN) % HOT_CELLS : n % 4;
        cells = hot_page ? HOT_CELLS : 4;
        if (n >= PRESSES) {
            for (at = 0; last[at] && last[at] != n;) at++;
            if (!last[at]) return 0;
            for (cells = 0; last[cells];) cells++;
        }
    } else {
        const u8 (*grid)[CELLS + 1] = tools();
        for (int i = 0; i < ROWS * CELLS && !cells; i++)
            if (n && grid[i / CELLS][i % CELLS] == n) { row = i / CELLS; at = i % CELLS; while (grid[row][cells]) cells++; }
        if (!cells) return 0;
        if (!more && chosen != NOTHING) {   /* - and + share the room of one */
            const float one = (bar_w() - bar_gap() * (float)(cells + 1)) / (float)(cells - 1);
            *w = at < 2 ? one / 2 : one;
            *h = bar_cell();
            *x = bar_gap() + (at < 2 ? (float)at * (one / 2 + bar_gap()) : one + bar_gap() * 2 + (float)(at - 2) * (one + bar_gap()));
            *y = bar_text();
            return 1;
        }
    }
    *w = (bar_w() - bar_gap() * (float)(cells + 1)) / (float)cells;
    *h = row_h(row);
    *x = bar_gap() + (float)at * (*w + bar_gap());
    *y = row_y(row);
    return 1;
}
static int dragging(void)
{
    for (int i = 0; i < 10; i++) if (fingers[i].used && (fingers[i].on >= 0 || fingers[i].on == SCREEN)) return 1;
    return pinch_from > 0;
}
static int tool_at(float x, float y)
{
    float bx, by;
    bar_box(&bx, &by);
    if (dragging() || x < bx || y < by || x > bx + bar_w() || y > by + bar_h()) return NOTHING;
    for (int n = 0; n < buttons(); n++) {
        float tx, ty, tw, th;
        if (!tool_box(n, &tx, &ty, &tw, &th)) continue;
        if (x >= bx + tx && x <= bx + tx + tw && y >= by + ty && y <= by + ty + th) return TOOL - n;
    }
    return TOOLBAR;
}

/* a control let go under the toolbar could not be picked up again: the toolbar goes to the corner that covers least of it */
static float bar_covers(int c)
{
    float x, y;
    bar_box(&x, &y);
    if (c < 0) return 0;
    const float w = fminf(mid_x(c) + half_w(c), x + bar_w()) - fmaxf(mid_x(c) - half_w(c), x);
    const float h = fminf(mid_y(c) + half_h(c), y + bar_h()) - fmaxf(mid_y(c) - half_h(c), y);
    return w > 0 && h > 0 ? w * h : 0;
}
static void bar_out_of_the_way(int c)
{
    static const float spots[][2] = {{0.5f, 0}, {0.5f, 1}, {0, 0}, {1, 0}, {0, 1}, {1, 1}};
    float least = bar_covers(c), at[2] = {bar_x, bar_y};
    for (int i = 0; i < 6 && least > 0; i++) {
        bar_x = spots[i][0]; bar_y = spots[i][1];
        if (bar_covers(c) < least) { least = bar_covers(c); at[0] = bar_x; at[1] = bar_y; }
    }
    bar_x = at[0]; bar_y = at[1];
}

/* Controls that made room for a picture sized upright stay where they are once the player has moved one, and the player's
 * own stay together when the picture is sized after them */
static void all_stay(void) { for (int c = 0; c < ADDED; c++) if (c != STATS && c != SAVED) places[c].set = 1; }
static void mark_changed(int c)
{
    if (c >= 0) {
        if (upright && screen.set && c != STATS && c != SAVED) all_stay();
        places[c].set = 1;
    }
    changed = 1;
}
static void screen_changed(void)
{
    for (int c = 0; c < ADDED && upright; c++) if (places[c].set && c != STATS && c != SAVED) { all_stay(); break; }
    screen.set = 1;
    keep_screen();
    show_screen();
    place_defaults();
    changed = 1;
}
/* an edge or the middle that is nearly at the window's goes there */
static void snap_screen(void)
{
    const float near = 0.02f * fminf((float)win_w, (float)win_h);
    const Area a = screen_area();
    const float dx[] = {-a.x, (float)win_w - a.x - a.w, (float)win_w / 2 - a.x - a.w / 2};
    const float dy[] = {(float)safe_top - a.y, -a.y, (float)win_h - a.y - a.h, (float)win_h / 2 - a.y - a.h / 2};
    for (int i = 0; i < 3; i++) if (fabsf(dx[i]) < near) { screen.x += dx[i] / (float)win_w; break; }
    for (int i = 0; i < 4; i++) if (fabsf(dy[i]) < near) { screen.y += dy[i] / (float)win_h; break; }
}
/* times as wide and as tall; one factor for both keeps the shape */
static void size_screen(float w, float h)
{
    const Area b = base_area();
    const float most = fminf(2 * (float)win_w / b.w / screen.w, 2 * (float)win_h / b.h / screen.h), least = fmaxf(0.25f / screen.w, 0.25f / screen.h);
    if (w == h) w = h = clamp(w, fminf(1, least), fmaxf(1, most));
    screen.w *= w; screen.h *= h;
}

/* somewhere clear for a new button: the nearest to the screen's middle that nothing is at */
static void place_new(int c, float size, u8 how)
{
    float best = 1e9f;
    Place* p = &places[c];
    *p = (Place){0.5f, 0.5f, size, 1, 1, how, 0, p->wide, 0};
    keep_inside(c);
    Place found = *p;
    for (int i = 0; i < 1600; i++) {
        if (i && i % 400 == 0) {   /* no room for one as big: smaller */
            if (best < 1e9f) break;
            p->size *= 0.8f;
        }
        p->x = 0.05f + 0.9f * (float)(i % 20) / 19; p->y = 0.08f + 0.84f * (float)(i % 400 / 20) / 19;
        keep_inside(c);
        int clear = 1;
        for (int o = 0; o < CONTROLS && clear; o++)
            clear = o == c || !there(o) || !places[o].shown || fabsf(mid_x(o) - mid_x(c)) > half_w(o) + half_w(c) || fabsf(mid_y(o) - mid_y(c)) > half_h(o) + half_h(c);
        const float far = hypotf(mid_x(c) - (float)win_w / 2, mid_y(c) - (float)win_h / 2);
        if (clear && far < best) { best = far; found = *p; }
    }
    *p = found;
}

static int spare(void)   /* an added button not in use */
{
    for (int c = ADDED; c < CONTROLS; c++) if (!there(c)) return c;
    return NOTHING;
}

static void use_pick(int n)
{
    if (n < PRESSES && several) { picks ^= presses[n].bit; return; }
    if (n < PRESSES) { picks = presses[n].bit; n = PICKED; }   /* one tap is enough */
    if (n == SEVERAL) { several = 1; return; }
    if (n == OTHER_PAGE) { hot_page ^= 1; return; }
    const int c = picking, is_new = !there(c);
    if (n == PICKED && !picks) return;
    picking = NOTHING;
    if (n == CANCEL) { if (is_new) chosen = NOTHING; return; }
    const Place was = places[c];
    set_presses(c, picks);
    if (is_new) { place_new(c, upright ? 0.14f * (float)win_w / (float)win_h : 0.14f, ONCE); bar_out_of_the_way(c); } else { places[c] = was; keep_inside(c); }
    chosen = c;
    mark_changed(c);
    settle();
    save_layout();
}

/* Only what the games need: the stick, A, B, START and one for the bag's pockets, in Y's place; or everything again */
static int is_extra(int c) { return c == CSTICK || c == DPAD || (c >= BUTTON_X && c <= BUTTON_R) || c == FAST; }
static int few(void)
{
    for (int c = 0; c < ADDED; c++) if (is_extra(c) && places[c].shown) return 0;
    return 1;
}
static void show_few(int on)
{
    int tab = NOTHING;
    for (int c = ADDED; c < CONTROLS; c++) if (kinds[c].bit == NEXT_TAB) tab = c;
    for (int c = 0; c < ADDED; c++) {
        if (!is_extra(c) && !(on && (c == STICK || c == BUTTON_A || c == BUTTON_B || c == BUTTON_START || c == MENU))) continue;
        places[c].shown = !is_extra(c) || !on;
        mark_changed(c);
    }
    if (on && tab < 0 && (tab = spare()) >= 0) {
        const Place y = places[BUTTON_Y];
        set_presses(tab, NEXT_TAB);
        places[tab] = (Place){y.x, y.y, y.size * 0.8f, 1, 1, ONCE, 0, 0, 0};
        keep_inside(tab);
    } else if (!on && tab >= 0 && fabsf(mid_x(tab) - mid_x(BUTTON_Y)) < half_w(BUTTON_Y) && fabsf(mid_y(tab) - mid_y(BUTTON_Y)) < half_h(BUTTON_Y)) {
        set_presses(tab, 0);   /* (Y is back there) */
    }
}

static void use_screen_tool(int n)
{
    const float step = 1.06f;
    switch (n) {
    case SMALLER: size_screen(1 / step, 1 / step); break;
    case BIGGER: size_screen(step, step); break;
    case NARROWER: size_screen(1 / step, 1); break;
    case WIDER: size_screen(step, 1); break;
    case SHORTER: size_screen(1, 1 / step); break;
    case TALLER: size_screen(1, step); break;
    case MIDDLE_IT: screen.x = screen.y = 0.5f; break;
    case NORMAL: normal_screen(); show_screen(); place_defaults(); changed = 1; return;
    default: return;
    }
    screen_changed();
}

static void use_tool(int n)
{
    const int was_sure = sure;
    feel();
    if (picking >= 0) { use_pick(n); return; }
    sure = 0;
    if (chosen == SCREEN) use_screen_tool(n);
    switch (n) {
    case MORE: more = 1; return;
    case THE_SCREEN: chosen = SCREEN; more = 0; return;
    case BACK: if (more) more = 0; else chosen = NOTHING; return;
    case UNDO: take_back(); save_layout(); return;
    case ADD:
        picking = spare();
        picks = 0; hot_page = 1; several = 0;   /* (the controller's buttons are on the screen already) */
        return;
    case FEWER:
        show_few(!few());
        break;
    case DUPLICATE: {   /* the chosen button again, as big and pressing the same way */
        const int c = spare();
        if (c < 0 || !is_button(chosen)) return;
        set_presses(c, kinds[chosen].bit);
        const Place like = places[chosen];
        places[c].wide = like.wide > 0 ? like.wide * kinds[chosen].wide / kinds[c].wide : 0;
        place_new(c, like.size, like.how);
        places[c].colour = like.colour; places[c].strong = like.strong;
        bar_out_of_the_way(chosen = c);
        mark_changed(c);
        break;
    }
    case CHOOSE:
        if (chosen < ADDED) return;
        picking = chosen; picks = kinds[chosen].bit;
        hot_page = 1; several = 0;
        for (int i = 0; i < PLAIN; i++) if (picks & presses[i].bit) { several = !hot_page; hot_page = 0; }
        return;
    case HOW:
        if (chosen < 0 || !kinds[chosen].bit) return;
        places[chosen].how = (places[chosen].how + 1) % (STAYS + 1);
        down[chosen] = 0;
        mark_changed(chosen);
        break;
    case BUZZ:
        buzz ^= 1;
        feel();
        mark_changed(NOTHING);
        break;
    case WHICH_STATS:
        set_stats((stats + 1) % (STATS_ALL + 1));
        place_defaults();
        mark_changed(NOTHING);
        break;
    case SMALLER: case BIGGER:
        if (chosen < 0) return;
        places[chosen].size *= n == BIGGER ? 1.1f : 1 / 1.1f;
        keep_inside(chosen);
        mark_changed(chosen);
        break;
    case NARROWER: case WIDER:
        if (chosen < 0 || !widens(chosen)) return;
        places[chosen].wide = wide(chosen) / kinds[chosen].wide * (n == WIDER ? 1.1f : 1 / 1.1f);
        keep_inside(chosen);
        mark_changed(chosen);
        break;
    case COLOUR:
        if (chosen < 0 || chosen == STATS || chosen == SAVED) return;
        places[chosen].colour = (u8)((places[chosen].colour + 1) % COLOURS);
        mark_changed(chosen);
        break;
    case STRONG: {   /* as the rest, 20 to 100 percent, not seen */
        if (chosen < 0 || chosen == STATS) return;
        float* own = &places[chosen].strong;
        *own = *own < 0 ? 0 : *own == 0 ? 0.2f : *own > 0.95f ? (chosen == EDIT || chosen == SAVED ? 0 : -1) : *own + 0.2f;
        mark_changed(chosen);
        break;
    }
    case NORMAL:   /* this control as it was at first; the player's own button stays where it is */
        if (chosen < 0) break;
        mark_changed(chosen);
        if (chosen >= ADDED) {
            places[chosen] = (Place){places[chosen].x, places[chosen].y, upright ? 0.14f * (float)win_w / (float)win_h : 0.14f, 1, 1, ONCE, 0, 0, 0};
            keep_inside(chosen);
            break;
        }
        places[chosen].set = 0;
        place_defaults();
        break;
    case HIDE:
        if (chosen < 0 || chosen == EDIT) return;
        if (chosen == STATS) { set_stats(STATS_OFF); chosen = NOTHING; mark_changed(NOTHING); break; }
        if (chosen >= ADDED) { set_presses(chosen, 0); chosen = NOTHING; mark_changed(NOTHING); break; }   /* (Remove) */
        places[chosen].shown ^= 1;
        mark_changed(chosen);
        break;
    case FADE:
        opacity = opacity >= 100 ? 20 : opacity / 20 * 20 + 20;
        mark_changed(NOTHING);
        break;
    case STICK_MODE:
        floating ^= 1;
        mark_changed(NOTHING);
        break;
    case RESET:
        if (!was_sure) { sure = 1; return; }
        normal_screen(); show_screen();
        for (int c = 0; c < CONTROLS; c++) { places[c].set = 0; if (c >= ADDED) set_presses(c, 0); }
        set_stats(STATS_OFF);
        place_defaults();
        opacity = 50; floating = 0; buzz = 1; chosen = NOTHING;
        mark_changed(NOTHING);
        break;
    case DONE:
        editing = more = 0; chosen = NOTHING;
        break;
    }
    settle();
    save_layout();
}

/* ---------------------------------------------------------------- fingers */

/* A menu of the port's is up and is tapped itself. All the controls are put away under the warp menu, which is as large as
 * the screen lets it be, and so is the editor; under the others, those that cover more than a little of it, as they would
 * take the taps meant for it. */
static int put_away(int c)
{
    if (GXPC_WarpMenuOpen()) return 1;
    if (editing) return 0;
    const float x0 = mid_x(c) - half_w(c), y0 = mid_y(c) - half_h(c), x1 = mid_x(c) + half_w(c), y1 = mid_y(c) + half_h(c);
    int px, py, pw, ph;
    if ((colo_quitmenu_is_open() || colo_saves_is_open()) && GXPC_GamePanelAt(&px, &py, &pw, &ph)) {
        const float w = fminf(x1, (float)(px + pw)) - fmaxf(x0, (float)px), h = fminf(y1, (float)(py + ph)) - fmaxf(y0, (float)py);
        return w > 0 && h > 0 && w * h > 0.25f * (x1 - x0) * (y1 - y0);
    }
    return colo_settings_behind(x0, y0, x1, y1) > 0.25f;
}

/* the menu a new finger is on, or NOTHING */
static int menu_finger(int menu, int what, float x, float y)
{
    if (menu == WARP_MENU) return GXPC_WarpMenuFinger(what, x, y);
    if (menu == QUIT_MENU) return colo_quitmenu_finger(what, x, y);
    if (menu == SAVES) return colo_saves_finger(what, x, y);
    return colo_settings_finger(what, x, y);
}

/* the control at a point, the nearest where they overlap; reach: how far past its edge still counts, in halves of it */
static int control_at(float x, float y, int buttons_only, float reach)
{
    int best = NOTHING;
    float nearest = 1 + reach;
    for (int c = 0; c < CONTROLS; c++) {
        if (!there(c) || (!editing && (!places[c].shown || c == STATS || c == SAVED)) || (buttons_only && !is_button(c)) || put_away(c)) continue;
        const float dx = fabsf(x - mid_x(c)) / half_w(c), dy = fabsf(y - mid_y(c)) / half_h(c);
        const float d = wide(c) != 1 ? fmaxf(dx, dy) : hypotf(dx, dy);
        if (d < nearest) { nearest = d; best = c; }
    }
    return best;
}

static int held_by_finger(int c)
{
    for (int i = 0; i < 10; i++) if (fingers[i].used && fingers[i].on == c) return 1;
    return 0;
}

static u8 pad_directions(const Finger* f)
{
    const float dx = (f->x - mid_x(DPAD)) / half_w(DPAD), dy = (f->y - mid_y(DPAD)) / half_h(DPAD);
    if (hypotf(dx, dy) < 0.2f) return 0;
    /* eight ways: one that is under 0.41 (the tangent of 22.5 degrees) of the other doesn't count */
    u8 d = 0;
    if (fabsf(dx) > 0.41f * fabsf(dy)) d |= dx < 0 ? PAD_LEFT : PAD_RIGHT;
    if (fabsf(dy) > 0.41f * fabsf(dx)) d |= dy < 0 ? PAD_UP : PAD_DOWN;
    return d;
}

/* the hotkeys that are no button of the controller's: once a press */
static void do_action(u32 bits)
{
    if (bits & QUICK_MOVES) colo_quick_moves_turn_on();
    if ((bits & RESET_GAME) == RESET_GAME) colo_touch_note("Keep holding to quit");
    if (bits & TO_STATS) { set_stats((stats + 1) % (STATS_ALL + 1)); place_defaults(); save_layout(); }
    if (!(bits & (TO_SETTINGS | TO_CHEATS | TO_WARP))) return;
    if (colo_online_enabled()) { colo_touch_note("Not while you play online"); return; }
    if (bits & TO_WARP) {
        if (colo_settings_is_open()) return;
        if (!port_warp_ready()) { colo_touch_note("Warp works while you can walk around"); return; }
        colo_touch_key(TOUCH_KEY_WARP, 1, 0); colo_touch_key(TOUCH_KEY_WARP, 0, 0);
    } else if (!GXPC_GameInputBlocked()) {
        colo_settings_open_page(bits & TO_CHEATS ? COLO_SETTINGS_CHEATS : COLO_SETTINGS_DISPLAY);
    }
}

static void press(Finger* f, int c)
{
    f->on = c;
    f->reads = 0;
    feel();
    if (is_button(c) && places[c].how == STAYS) down[c] ^= 1;
    else if (is_button(c)) tapped |= kinds[c].bit;
    if (is_button(c)) do_action(kinds[c].bit);
    if (c == DPAD) tapped_pad |= pad_directions(f);
}

static float finger_gap(float* x, float* y)   /* between the two fingers of a pinch, and their middle */
{
    const Finger* a = NULL;
    for (int i = 0; i < 10; i++) {
        if (!fingers[i].used || fingers[i].on <= TOOLBAR) continue;
        if (a) { *x = (a->x + fingers[i].x) / 2; *y = (a->y + fingers[i].y) / 2; return hypotf(a->x - fingers[i].x, a->y - fingers[i].y); }
        a = &fingers[i];
    }
    return 0;
}

static void edit_down(Finger* f)
{
    f->on = tool_at(f->x, f->y);
    float bx, by;
    if (f->on == TOOLBAR) { bar_box(&bx, &by); f->from_x = bx - f->x; f->from_y = by - f->y; }
    if (f->on != NOTHING || picking >= 0) return;
    if (pinch_from > 0) return;   /* a third finger */
    const float gap = finger_gap(&pinch_x, &pinch_y);
    if (gap > 0 && chosen != NOTHING) {   /* a second finger: they size the chosen one, and move nothing but the picture */
        for (int i = 0; i < 10; i++) if (fingers[i].used && fingers[i].on > TOOLBAR) fingers[i].on = NOTHING;
        pinch_from = fmaxf(gap, 1);
        pinch_screen = screen;
        if (chosen >= 0) pinch_size = places[chosen].size;
        return;
    }
    const int was = chosen;
    f->on = chosen = control_at(f->x, f->y, 0, 0.1f);
    sure = 0;
    if (chosen != NOTHING && chosen != was) more = 0;
    if (chosen == NOTHING) {   /* the game's picture: only once it is picked (More, Game screen), so a missed button moves nothing */
        const Area a = screen_area();
        if (was != SCREEN || f->x < a.x || f->y < a.y || f->x > a.x + a.w || f->y > a.y + a.h) { more = 0; return; }
        chosen = SCREEN;
        f->on = SCREEN;
        f->from_x = screen.x * (float)win_w - f->x; f->from_y = screen.y * (float)win_h - f->y;
        return;
    }
    if (chosen >= 0) { f->from_x = mid_x(chosen) - f->x; f->from_y = mid_y(chosen) - f->y; }
}

static void edit_move(Finger* f)
{
    float x, y;
    if (pinch_from > 0 && chosen == SCREEN && f->on > TOOLBAR) {   /* about the fingers' middle, and along with it */
        const float gap = finger_gap(&x, &y);
        if (gap <= 0) return;
        screen = pinch_screen;
        const float w = screen.w;
        size_screen(gap / pinch_from, gap / pinch_from);
        const float k = screen.w / w;
        screen.x = (x + (pinch_screen.x * (float)win_w - pinch_x) * k) / (float)win_w;
        screen.y = (y + (pinch_screen.y * (float)win_h - pinch_y) * k) / (float)win_h;
        screen_changed();
    } else if (f->on == SCREEN) {
        screen.x = (f->x + f->from_x) / (float)win_w;
        screen.y = (f->y + f->from_y) / (float)win_h;
        snap_screen();
        screen_changed();
    } else if (pinch_from > 0 && chosen >= 0 && f->on > TOOLBAR) {
        places[chosen].size = pinch_size * finger_gap(&x, &y) / pinch_from;
        keep_inside(chosen);
        mark_changed(chosen);
    } else if (f->on >= 0) {
        places[f->on].x = (f->x + f->from_x) / (float)win_w;
        places[f->on].y = (f->y + f->from_y) / (float)win_h;
        keep_inside(f->on);
        mark_changed(f->on);
    } else if (f->on == TOOLBAR) {
        bar_x = (f->x + f->from_x + bar_w() / 2) / (float)win_w;
        bar_y = (f->y + f->from_y + bar_h() / 2) / (float)win_h;
    }
}

void colo_touch_finger(int what, long long id, float x, float y)
{
    if (!colo_touch_on() || !win_w) return;
    Finger *f = NULL, *spare = NULL;
    for (int i = 0; i < 10; i++) {
        if (fingers[i].used && fingers[i].id == id) f = &fingers[i];
        else if (!fingers[i].used && !spare) spare = &fingers[i];
    }
    if (what == TOUCH_DOWN) {
        if (!f) f = spare;
        if (!f) return;
        *f = (Finger){id, 1, NOTHING, x * (float)win_w, y * (float)win_h, 0, 0, 0};
        /* a menu that is up has the finger first; the warp menu every one, and works the first of them */
        for (int menu = SETTINGS; menu >= SAVES; menu--) {
            if (editing && menu != WARP_MENU) continue;
            if (menu == WARP_MENU && GXPC_WarpMenuOpen() && held_by_finger(WARP_MENU)) return;
            if (!menu_finger(menu, what, x, y)) continue;
            f->on = menu;
            if (menu == WARP_MENU) away = 0;
            return;
        }
        if (away) { away = 0; return; }   /* this touch only brings them back */
        if (editing) { edit_down(f); return; }
        const int c = control_at(f->x, f->y, 0, 0.15f);
        if (c >= 0 && (is_button(c) || !held_by_finger(c))) {
            if (c == STICK) { stick_x = floating ? f->x : mid_x(STICK); stick_y = floating ? f->y : mid_y(STICK); }
            press(f, c);
        } else if (c == NOTHING && floating && places[STICK].shown && f->x < (float)win_w / 2 && !held_by_finger(STICK)) {
            stick_x = f->x; stick_y = f->y;
            press(f, STICK);
        }
        return;
    }
    if (!f) return;
    f->x = x * (float)win_w; f->y = y * (float)win_h;
    if (f->on <= SETTINGS && f->on >= SAVES) {
        menu_finger(f->on, what, x, y);
        if (what == TOUCH_UP) f->used = 0;
        return;
    }
    if (what == TOUCH_MOVE) {
        if (editing) edit_move(f);
        else if (is_button(f->on) || f->on == SLIDING) {   /* a thumb rolled from one button onto another presses that one */
            const int c = control_at(f->x, f->y, 1, 0.35f);
            if (c == NOTHING) f->on = SLIDING;
            else if (c != f->on) press(f, c);
        } else if (f->on == DPAD) tapped_pad |= pad_directions(f);
        return;
    }
    const int on = f->on;
    f->used = 0;
    if (editing) {
        if (on <= TOOL && tool_at(f->x, f->y) == on) use_tool(TOOL - on);
        if (pinch_from > 0 && on > TOOLBAR) pinch_from = 0;   /* (the finger left does nothing until it is lifted) */
        if (on > TOOLBAR && chosen >= 0 && !dragging()) bar_out_of_the_way(chosen);
        if (!dragging()) { settle(); save_layout(); }
    } else if (on == MENU && control_at(f->x, f->y, 0, 0.15f) == MENU) {
        colo_leave(0);
    } else if (on == EDIT && control_at(f->x, f->y, 0, 0.15f) == EDIT) {
        for (int i = 0; i < 10; i++) if (fingers[i].used) fingers[i].on = TOOLBAR - 1;   /* held before: not the editor's */
        editing = 1; chosen = picking = NOTHING; sure = undos = more = 0;
        settled = now_so();
        memset(down, 0, sizeof down);
        tapped = 0; tapped_pad = 0;
    }
}

void colo_touch_release(void)
{
    if (editing) save_layout();
    for (int menu = SETTINGS; menu >= SAVES; menu--) menu_finger(menu, -1, 0, 0);
    memset(fingers, 0, sizeof fingers);
    memset(down, 0, sizeof down);
    tapped = 0; tapped_pad = 0; pinch_from = 0;
}

/* ---------------------------------------------------------------- the launcher, over the game */
/* MENU has the game stand still while the app shows its launcher, which then lets it go on or ends it. It stops where
 * Windows holds a game whose window is dragged (host/audio.c colo_audio_window_held), in PADRead: no game code runs, and
 * the clocks take no account of the time. */
volatile int colo_away;          /* it stands still now (os.c's stuck check) */
static volatile int leaving;     /* 1: to the launcher; 2: and the game is over */
void colo_leave(int over) { if (leaving < 1 + over) leaving = 1 + over; }

void colo_touch_visit(void)
{
    extern void colo_audio_pause(int on);
#ifdef __APPLE__
    if (!pthread_main_np()) return;   /* the screen is the main thread's */
#endif
#if COLO_IOS
    extern int colo_ios_asleep(void);
    extern void colo_ios_sleep(void);
    if (!leaving && !colo_ios_asleep()) return;
#else
    if (!leaving) return;
#endif
    const int visit = leaving, over = leaving == 2;
    leaving = 0;
    colo_touch_release();
    if (!over) { extern void colo_autosave_leave(void); colo_autosave_leave(); }   /* (the phone may close an app it doesn't show) */
    colo_away = 1;
    colo_audio_pause(1);
    colo_log("the game %s\n", over ? "is over" : visit ? "stands still: the launcher" : "stands still: the app isn't in front");
#if COLO_IOS
    extern void colo_ios_launcher(int over);
    if (visit) colo_ios_launcher(over);
    colo_ios_sleep();
#elif COLO_ANDROID
    extern void colo_android_menu(int over);
    colo_android_menu(over);
#else
    /* a PC has its launcher beside the game; COLO_TEST_VISIT=seconds stands still as a phone's game does */
    const char* e = getenv("COLO_TEST_VISIT");
    struct timespec w = {e ? atoi(e) : 0, 0};
    nanosleep(&w, NULL);
#endif
    colo_log("the game goes on\n");
    colo_audio_pause(0);
    colo_away = 0;
}

/* ---------------------------------------------------------------- drawing */
static const u8 WHITE[3] = {255, 255, 255}, YELLOW[3] = {255, 220, 64}, DARK[3] = {18, 20, 28};

typedef struct { u8* px; int w, h; } Picture;

/* its size only, for a panel whose picture is kept */
static Picture same(float w, float h) { return (Picture){NULL, (int)ceilf(w) + 2, (int)ceilf(h) + 2}; }
static Picture blank(float w, float h)
{
    Picture p = same(w, h);
    p.px = calloc((size_t)p.w * (size_t)p.h, 4);
    return p;
}

static void over(u8* p, const u8 c[3], float a)
{
    if (a <= 0) return;
    if (a > 1) a = 1;
    const float under = (float)p[3] / 255 * (1 - a), all = a + under;
    for (int i = 0; i < 3; i++) p[i] = (u8)(((float)c[i] * a + (float)p[i] * under) / all + 0.5f);
    p[3] = (u8)(all * 255 + 0.5f);
}

/* a box with round corners (a circle when they are all of it), filled, with an edge */
static void box(Picture* p, float cx, float cy, float hw, float hh, float round, const u8 fill[3], float fill_a, const u8 edge[3], float edge_a, float edge_w)
{
    const int x0 = (int)fmaxf(0, floorf(cx - hw - 1)), x1 = (int)fminf((float)p->w, ceilf(cx + hw + 1));
    const int y0 = (int)fmaxf(0, floorf(cy - hh - 1)), y1 = (int)fminf((float)p->h, ceilf(cy + hh + 1));
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            const float qx = fabsf((float)x + 0.5f - cx) - hw + round, qy = fabsf((float)y + 0.5f - cy) - hh + round;
            const float d = hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - round;   /* from the edge, inside negative */
            const float in = clamp(0.5f - d, 0, 1), on_edge = edge_w > 0 ? in * clamp(0.5f + d + edge_w, 0, 1) : 0;
            u8* at = p->px + (y * p->w + x) * 4;
            over(at, fill, fill_a * (in - on_edge));
            over(at, edge, edge_a * on_edge);
        }
}

/* at: what x is of the text, its left end, middle or right end */
enum { LEFT_END, MIDDLE, RIGHT_END };
static void text_from(Picture* p, const char* s, int at, float x_at, float cy, float height, float max_w, const u8 c[3], float a)
{
    const int w = (int)max_w + 2, h = (int)(height * 1.8f) + 2, top = (int)(cy - (float)h / 2);
    u8* cover = calloc((size_t)w * (size_t)h, 1);
    if (!cover) return;
    const int took = colo_hdfont_text(s, height, cover, w, h, (int)max_w);
    const int left = (int)(x_at - (float)w / 2 + (float)(MIDDLE - at) * (float)took / 2);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (cover[y * w + x] && left + x >= 0 && left + x < p->w && top + y >= 0 && top + y < p->h)
                over(p->px + ((top + y) * p->w + left + x) * 4, c, a * (float)cover[y * w + x] / 255);
    free(cover);
}

static void text(Picture* p, const char* s, float cx, float cy, float height, float max_w, const u8 c[3], float a)
{
    text_from(p, s, MIDDLE, cx, cy, height, max_w, c, a);
}

/* what a panel was last drawn from: drawn again only when it differs */
typedef struct { int w, h, a, b, c; u32 bits; } Look;
static Look looks[SLOTS];
static int stale(int slot, Look l)
{
    if (!memcmp(&looks[slot], &l, sizeof l)) return 0;
    looks[slot] = l;
    return 1;
}
static void hide(int slot)
{
    if (stale(slot, (Look){0})) GXPC_TouchPanel(slot, NULL, 0, 0, 0, 0);
}
static void show(int slot, Picture* p, float cx, float cy)
{
    GXPC_TouchPanel(slot, p->px, p->w, p->h, (int)(cx - (float)p->w / 2), (int)(cy - (float)p->h / 2));
    free(p->px);
}

static float strength(int c)
{
    const float own = places[c].strong, a = own < 0 ? 0 : own > 0 ? own : (float)opacity / 100;
    if (!editing) return c == EDIT ? fmaxf(a, 0.1f) : a;
    return !places[c].shown || own < 0 ? 0.2f : fmaxf(a, 0.5f);
}

static int stick_floats(int c) { return c == STICK && !editing && floating && held_by_finger(STICK); }

static void draw_control(int c, int lit)
{
    const float w = half_w(c), h = half_h(c), a = strength(c), line = fmaxf(2, h * 0.06f);
    const float cx = stick_floats(c) ? stick_x : mid_x(c), cy = stick_floats(c) ? stick_y : mid_y(c);
    const int picked = editing && chosen == c;
    if (!stale(c, (Look){(int)ceilf(w * 2), (int)ceilf(h * 2), lit + 1, ((int)(a * 100) * 4 + places[c].how) * COLOURS + places[c].colour, picked, kinds[c].bit})) {
        Picture p = same(w * 2, h * 2);
        show(c, &p, cx, cy);
        return;
    }
    Picture p = blank(w * 2, h * 2);
    if (!p.px) return;
    const float mx = (float)p.w / 2, my = (float)p.h / 2;
    const u8 *rgb = rgb_of(c), *edge = picked ? YELLOW : WHITE;
    const float edge_a = picked ? 1 : a * 0.8f;
    if (c == DPAD) {
        const float arm = w * 0.32f;
        if (picked) box(&p, mx, my, w, h, arm, DARK, 0.3f, YELLOW, 1, line);
        box(&p, mx, my, w, arm, arm * 0.4f, rgb, a * 0.6f, edge, a * 0.5f, line);
        box(&p, mx, my - (h + arm) / 2, arm, (h - arm) / 2, arm * 0.4f, rgb, a * 0.6f, edge, a * 0.5f, line);
        box(&p, mx, my + (h + arm) / 2, arm, (h - arm) / 2, arm * 0.4f, rgb, a * 0.6f, edge, a * 0.5f, line);
        static const struct { u8 bit; float x, y; } ways[] = {{PAD_LEFT, -1, 0}, {PAD_RIGHT, 1, 0}, {PAD_UP, 0, -1}, {PAD_DOWN, 0, 1}};
        for (int i = 0; i < 4; i++)
            box(&p, mx + ways[i].x * w * 0.68f, my + ways[i].y * h * 0.68f, arm * 0.45f, arm * 0.45f, arm * 0.45f, WHITE,
                lit & ways[i].bit ? 1 : a * 0.5f, WHITE, 0, 0);
    } else {
        const int stick = c == STICK || c == CSTICK;
        box(&p, mx, my, w, h, fminf(w, h), stick ? DARK : rgb, stick ? a * 0.5f : lit ? fminf(1, a + 0.4f) : a * 0.65f, edge, edge_a, line);
        if (!stick) text(&p, kinds[c].label, mx, my, fminf(h, w) * (kinds[c].wide > 1 ? 0.8f : 0.75f), w * 1.5f, WHITE, fminf(1, a * 1.5f));
        for (int i = 0; places[c].how == RAPID && i < 3; i++)   /* three dots: over and over; a line: stays */
            box(&p, mx + (float)(i - 1) * h * 0.22f, my + h * 0.7f, h * 0.06f, h * 0.06f, h * 0.06f, WHITE, fminf(1, a * 1.5f), WHITE, 0, 0);
        if (places[c].how == STAYS) box(&p, mx, my + h * 0.7f, h * 0.28f, h * 0.05f, h * 0.05f, WHITE, fminf(1, a * 1.5f), WHITE, 0, 0);
    }
    show(c, &p, cx, cy);
}

/* a stick's top, where the thumb has it */
static void draw_knob(int c, int slot, int x, int y)
{
    const float r = half_h(c) * 0.52f, travel = half_h(c) * 0.6f, a = strength(c);
    const float cx = (stick_floats(c) ? stick_x : mid_x(c)) + (float)x * travel / 100;
    const float cy = (stick_floats(c) ? stick_y : mid_y(c)) - (float)y * travel / 100;
    Picture p = same(r * 2, r * 2);
    if (stale(slot, (Look){(int)ceilf(r * 2), (int)(a * 100), 1, places[c].colour, 0, 0})) {
        p = blank(r * 2, r * 2);
        if (!p.px) return;
        const float m = (float)p.w / 2;
        box(&p, m, m, r, r, r, rgb_of(c), a * 0.9f, WHITE, a * 0.8f, fmaxf(2, r * 0.08f));
        if (*kinds[c].label) text(&p, kinds[c].label, m, m, r * 0.8f, r * 1.5f, WHITE, fminf(1, a * 1.5f));
    }
    show(slot, &p, cx, cy);
}

/* The game has saved by itself: a floppy disk in the corner for a moment, coming and going softly. In the editor it stays. */
static int saved_left;
enum { SAVED_FOR = 110, SAVED_IN = 10, SAVED_OUT = 30, SAVED_STEPS = 8 };   /* controller reads */
void colo_touch_saved(void) { saved_left = SAVED_FOR; }
static int in_floppy(float x, float y)   /* 0 to 1 across and down: 0 outside it, 1 its body, 2 its holes */
{
    const float qx = fabsf(x - 0.5f) - 0.40f, qy = fabsf(y - 0.5f) - 0.40f;
    if (hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) > 0.10f || x - y > 0.74f) return 0;
    if (y < 0.36f && y > 0.06f && x > 0.27f && x < 0.71f) return x > 0.55f && x < 0.64f && y > 0.11f && y < 0.30f ? 1 : 2;
    return y > 0.54f && y < 0.90f && x > 0.22f && x < 0.78f ? 2 : 1;
}
static void draw_saved(void)
{
    const int shown = places[SAVED].shown, left = saved_left, since = SAVED_FOR - left;
    if (saved_left) saved_left--;
    if (!editing && (!left || !shown)) { hide(SAVED); return; }
    const float own = places[SAVED].strong > 0 ? places[SAVED].strong : 0.85f;
    const int step = editing ? SAVED_STEPS : (int)ceilf(SAVED_STEPS * fminf(1, fminf((float)(since + 1) / SAVED_IN, (float)left / SAVED_OUT)));
    const float size = half_h(SAVED) * 2, a = editing && !shown ? 0.2f : own * (float)step / SAVED_STEPS;
    const int picked = editing && chosen == SAVED;
    Picture p = same(size, size);
    if (stale(SAVED, (Look){p.w, p.h, (int)(a * 1000), 1, picked, 0})) {
        p = blank(size, size);
        if (!p.px) return;
        const float pad = size * 0.12f, side = size - pad * 2;
        /* (a soft dark plate, for it to show on snow and at night) */
        box(&p, (float)p.w / 2, (float)p.h / 2, size / 2, size / 2, size * 0.2f, DARK, a * 0.5f, YELLOW, picked ? 1 : 0, picked ? fmaxf(2, size * 0.05f) : 0);
        for (int y = 0; y < p.h; y++)
            for (int x = 0; x < p.w; x++) {
                int n = 0;
                for (int i = 0; i < 16; i++) n += in_floppy(((float)x + ((float)(i % 4) + 0.5f) / 4 - 1 - pad) / side, ((float)y + ((float)(i / 4) + 0.5f) / 4 - 1 - pad) / side) == 1;
                over(p.px + (y * p.w + x) * 4, WHITE, a * (float)n / 16);
            }
    }
    show(SAVED, &p, mid_x(SAVED), mid_y(SAVED));
}

/* a line round the game's picture while it is picked, along the window's edge where it goes past it */
static void draw_edges(void)
{
    if (!editing || chosen != SCREEN) { for (int i = 0; i < 4; i++) hide(SLOT_EDGE + i); return; }
    const Area a = screen_area();
    const int t = (int)fmaxf(3, fminf((float)win_w, (float)win_h) * 0.005f);
    const int x0 = (int)clamp(a.x, 0, (float)win_w), x1 = (int)clamp(a.x + a.w, 0, (float)win_w), y0 = (int)clamp(a.y, 0, (float)win_h), y1 = (int)clamp(a.y + a.h, 0, (float)win_h);
    const int lines[4][4] = {{x0, y0, x1 - x0, t}, {x0, y1 - t, x1 - x0, t}, {x0, y0, t, y1 - y0}, {x1 - t, y0, t, y1 - y0}};
    for (int i = 0; i < 4; i++) {
        const int* l = lines[i];
        Picture p = {NULL, l[2], l[3]};
        if (p.w <= 0 || p.h <= 0) { hide(SLOT_EDGE + i); continue; }
        if (stale(SLOT_EDGE + i, (Look){p.w, p.h, 1, 0, 0, 0})) {
            p.px = malloc((size_t)p.w * (size_t)p.h * 4);
            for (int k = 0; p.px && k < p.w * p.h; k++) { memcpy(p.px + k * 4, YELLOW, 3); p.px[k * 4 + 3] = 255; }
        }
        GXPC_TouchPanel(SLOT_EDGE + i, p.px, p.w, p.h, l[0], l[1]);
        free(p.px);
    }
}

/* the live stats, drawn again twice a second */
enum { CPU, MEMORY, BATTERY, HEAT, PHONE };
static void draw_stats(void)
{
    enum { TIMES = 90 };
    static int reads, beat, times_n;
    static Live live;
    static float times[TIMES];
    static int phone[PHONE];   /* percent of a core, MB, percent, 0 to 3; below 0 where it is not known */
    if (!stats) { reads = 0; hide(STATS); return; }
    if (reads++ % 30 == 0) {
        beat++;
        GXPC_LiveStats(&live);
        times_n = GXPC_FrameTimes(times, TIMES);
        for (int i = 0; i < PHONE; i++) phone[i] = -1;
#if COLO_IOS || defined COLO_PHONE_TEST
        extern void colo_ios_phone(int out[4]);
        colo_ios_phone(phone);
#endif
    }
    static const u8 GREEN[3] = {110, 230, 150}, RED[3] = {255, 110, 100}, DIM[3] = {176, 184, 200};
    const float w = half_w(STATS) * 2, h = half_h(STATS) * 2, target = (float)(colo_fps() > 120 ? 120 : colo_fps());
    /* with no limit the game draws more than the screen shows: the count and the GPU's time are of those drawn */
    const int unlimited = colo_fps() > 120;
    const float fps = unlimited && live.frame_ms > 0 ? 1000 / live.frame_ms : live.fps;
    const int picked = editing && chosen == STATS;
    Picture p = same(w, h);
    if (!stale(STATS, (Look){(int)ceilf(w), (int)ceilf(h), stats == STATS_ALL ? beat : (int)(fps + 0.5f), stats * 2 + picked, (int)target * 2 + unlimited, 0})) {
        show(STATS, &p, mid_x(STATS), mid_y(STATS));
        return;
    }
    p = blank(w, h);
    if (!p.px) return;
    const float line = stats == STATS_ALL ? h / 6.6f : h, pad = line * 0.4f;
    box(&p, (float)p.w / 2, (float)p.h / 2, w / 2, h / 2, line * 0.4f, DARK, 0.62f, picked ? YELLOW : WHITE, picked ? 1 : 0.25f, fmaxf(2, line * 0.04f));
    const u8* rgb = live.fps <= 0 ? DIM : fps >= (unlimited ? 59 : target * 0.95f) ? GREEN : fps >= (unlimited ? 50 : target * 0.8f) ? YELLOW : RED;
    char s[32];
    snprintf(s, sizeof s, live.fps > 0 ? "%.0f fps" : "- fps", (double)fps);
    if (stats == STATS_FPS) {
        text(&p, s, (float)p.w / 2, (float)p.h / 2, line * 0.44f, w * 0.9f, rgb, 1);
    } else {
        text_from(&p, s, LEFT_END, pad, pad + line * 0.85f, line * 0.72f, w * 0.42f, rgb, 1);
        /* each frame a bar, the newest on the right; the line is as long as a frame should take */
        const float gx = w * 0.46f, gw = w - pad - gx, base = pad + line * 1.6f, high = line * 1.5f, full = 2000 / target, each = gw / TIMES;
        for (int i = 0; i < times_n; i++) {
            const float ms = clamp(times[i], 0, full), tall = high * ms / full;
            const u8* bar = ms <= (unlimited ? 18 : 1300 / target) ? GREEN : ms <= (unlimited ? 26 : 1900 / target) ? YELLOW : RED;
            box(&p, gx + gw - each * ((float)(times_n - i) - 0.5f), base - tall / 2, each * 0.5f, tall / 2, 0, bar, 0.75f, bar, 0, 0);
        }
        box(&p, gx + gw / 2, base - high / 2, gw / 2, fmaxf(1, line * 0.015f), 0, WHITE, 0.6f, WHITE, 0, 0);
        static const char* const heats[] = {"Normal", "Warm", "Hot", "Too hot"};
        char values[8][24];
        for (int i = 0; i < 8; i++) strcpy(values[i], "-");
        if (live.fps > 0) {
            snprintf(values[0], sizeof values[0], "%.1f ms", (double)live.frame_ms);
            snprintf(values[2], sizeof values[0], "%.1f ms", (double)live.worst_ms);
            snprintf(values[1], sizeof values[0], "%d\xC3\x97%d", live.width, live.height);
            if (live.gpu_ms >= 0) snprintf(values[6], sizeof values[0], "%.1f ms", (double)(unlimited ? live.gpu_ms * live.fps / fps : live.gpu_ms));
        }
        if (phone[CPU] >= 0) snprintf(values[4], sizeof values[0], "%d%%", phone[CPU]);
        if (phone[MEMORY] >= 0) snprintf(values[3], sizeof values[0], "%d MB", phone[MEMORY]);
        if (phone[BATTERY] >= 0) snprintf(values[5], sizeof values[0], "%d%%", phone[BATTERY]);
        if (phone[HEAT] >= 0 && phone[HEAT] < 4) strcpy(values[7], heats[phone[HEAT]]);
        static const char* const names[8] = {"Frame", "Drawn at", "Slowest", "Memory", "CPU", "Battery", "GPU", "Heat"};
        const float col = (w - pad * 4) / 2;
        for (int i = 0; i < 8; i++) {
            const float x = pad + (float)(i % 2) * (col + pad * 2), y = pad + line * (2.3f + (float)(i / 2) * 0.98f);
            const u8* c = (i == 7 && phone[HEAT] >= 2) || (i == 5 && phone[BATTERY] >= 0 && phone[BATTERY] <= 20) ? RED : i == 7 && phone[HEAT] == 1 ? YELLOW : WHITE;
            text_from(&p, names[i], LEFT_END, x, y, line * 0.4f, col * 0.45f, DIM, 1);
            text_from(&p, values[i], RIGHT_END, x + col, y, line * 0.4f, col * 0.53f, c, 1);
        }
    }
    show(STATS, &p, mid_x(STATS), mid_y(STATS));
}

static void draw_bar(void)
{
    const float w = bar_w(), h = bar_h();
    float x, y;
    bar_box(&x, &y);
    int pressed = 0;
    for (int i = 0; i < 10; i++) if (fingers[i].used && fingers[i].on <= TOOL) pressed = TOOL - fingers[i].on + 1;
    Picture p = same(w, h);
    const Place* own_place = chosen >= 0 ? &places[chosen] : NULL;
    const int strong = !own_place ? 0 : own_place->strong < 0 ? -1 : (int)(own_place->strong * 100 + 0.5f);
    const Look look = {(int)ceilf(w), (((chosen + 4) * 64 + picking + 2) * 2 + (undos > 0)) * 2 + more, pressed * 2 + sure, ((opacity * 4 + buzz * 2 + floating) * 3 + stats) * 2 + screen.set,
                       picking >= 0 ? hot_page + several * 2 + 1 : own_place ? (own_place->how * 2 + own_place->shown) * 4096 + own_place->colour * 102 + strong + 1 : few(),
                       picking >= 0 ? picks : own_place ? kinds[chosen].bit : 0};
    if (stale(SLOT_BAR, look)) {
        p = blank(w, h);
        if (!p.px) return;
        box(&p, (float)p.w / 2, (float)p.h / 2, w / 2, h / 2, bar_cell() * 0.35f, DARK, 0.92f, WHITE, 0, 0);
        const int room = spare() >= 0;
        char line[96], fade[32], own_strength[32];
        if (picking >= 0) snprintf(line, sizeof line, several ? "Pick the ones to press together" : hot_page ? "What should it do?" : "Which button should it press?");
        else if (chosen == SCREEN) snprintf(line, sizeof line, "Drag or pinch the game screen");
        else if (more) snprintf(line, sizeof line, "%s", chosen >= 0 ? kinds[chosen].title : "All controls");
        else if (chosen >= 0) snprintf(line, sizeof line, "%s", kinds[chosen].title);
        else snprintf(line, sizeof line, "Drag a button to move it");
        text(&p, line, (float)p.w / 2, bar_text() * 0.52f, w * 0.036f, w * 0.94f, WHITE, 1);
        snprintf(fade, sizeof fade, "%d%% visible", opacity);
        const int own = chosen >= ADDED, how = chosen >= 0 ? places[chosen].how : ONCE;
        if (strong > 0) snprintf(own_strength, sizeof own_strength, "%d%% visible", strong);
        else snprintf(own_strength, sizeof own_strength, strong < 0 ? "Invisible" : "Same as the rest");
        const char* const labels[TOOLS] = {
            [ADD] = "Add", [UNDO] = "Undo", [MORE] = "More", [DONE] = "Done", [BACK] = "Back", [SMALLER] = "\xE2\x88\x92", [BIGGER] = "+",
            [HIDE] = own ? "Remove" : chosen >= 0 && !places[chosen].shown ? "Show" : "Hide", [FEWER] = few() ? "All buttons" : "Fewer buttons",
            [THE_SCREEN] = "Game picture", [WHICH_STATS] = "Frame rate", [FADE] = "See-through", [STICK_MODE] = "Stick", [BUZZ] = "Vibration", [RESET] = "Start over",
            [NARROWER] = "Narrower", [WIDER] = "Wider", [DUPLICATE] = "Copy", [HOW] = "How it presses", [COLOUR] = "Color", [STRONG] = "See-through",
            [CHOOSE] = "Change", [NORMAL] = "Reset", [SHORTER] = "Shorter", [TALLER] = "Taller", [MIDDLE_IT] = "Center"};
        const char* const tips[TOOLS] = {
            [FEWER] = few() ? "Bring the rest back" : "Hide the extra ones", [THE_SCREEN] = "Move or resize it",
            [WHICH_STATS] = stats == STATS_ALL ? "On, with details" : stats ? "On" : "Off", [FADE] = fade, [STICK_MODE] = floating ? "Starts at your thumb" : "Stays in place",
            [BUZZ] = buzz ? "On" : "Off", [RESET] = sure ? "Tap again to do it" : "Undo all changes", [DUPLICATE] = "Make another one",
            [HOW] = how == RAPID ? "Taps fast while held" : how == STAYS ? "Tap on, tap off" : "Normal", [COLOUR] = own_place && own_place->colour ? colours[own_place->colour].name : "Normal",
            [STRONG] = own_strength, [CHOOSE] = "Pick what it does", [NORMAL] = "Back to normal"};
        for (int n = 0; n < buttons(); n++) {
            static const u8 GREEN[3] = {40, 150, 100}, RED[3] = {190, 60, 60}, GREY[3] = {52, 57, 72}, SOFT[3] = {176, 184, 204}, GOLD[3] = {200, 140, 30};
            float tx, ty, tw, th;
            if (!tool_box(n, &tx, &ty, &tw, &th)) continue;
            const char* label = picking < 0 ? labels[n] : n < PRESSES ? (presses[n].title ? presses[n].title : presses[n].label) : n == OTHER_PAGE ? (hot_page ? "Controller buttons" : "Shortcuts") : n == SEVERAL ? "Press several" : n == CANCEL ? "Cancel" : "OK";
            const u8* rgb = GREY;
            int works = 1;
            if (picking >= 0) {
                works = n != PICKED || picks;
                rgb = n == PICKED ? GREEN : n < PRESSES && (picks & presses[n].bit) ? GOLD : GREY;
            } else {
                if (n == ADD) works = room;
                else if (n == DUPLICATE) works = room;
                else if (n == UNDO) works = undos > 0;
                else if (n == NORMAL) works = chosen != SCREEN || screen.set;
                rgb = n == DONE ? GREEN : n == RESET && sure ? RED : GREY;
            }
            const char* tip = picking < 0 ? more ? tips[n] : NULL : n < PRESSES && n >= PLAIN ? presses[n].tip : NULL;
            box(&p, tx + tw / 2 + 1, ty + th / 2 + 1, tw / 2, th / 2, th * 0.28f, rgb, !works ? 0.35f : 1, WHITE, works && pressed == n + 1 ? 0.9f : 0, 3);
            const float big = picking < 0 && (n == SMALLER || n == BIGGER) ? 0.055f : 0.036f, mid = ty + th / 2 + 1;
            text(&p, label, tx + tw / 2 + 1, tip ? mid - th * 0.17f : mid, w * big, tw * 0.92f, WHITE, works ? 1 : 0.35f);
            if (tip) text(&p, tip, tx + tw / 2 + 1, mid + th * 0.21f, w * 0.026f, tw * 0.94f, SOFT, works ? 1 : 0.35f);
        }
    }
    GXPC_TouchPanel(SLOT_BAR, p.px, p.w, p.h, (int)x, (int)y);
    free(p.px);
}

static char note[64];
static int note_left, notes;
void colo_touch_note(const char* s) { snprintf(note, sizeof note, "%s", s); note_left = strlen(s) > 20 ? 300 : 100; notes++; }
static void draw_note(void)
{
    if (!note_left || editing) { hide(SLOT_NOTE); return; }
    note_left--;
    const float h = fminf((float)win_w, (float)win_h) * 0.062f, w = h * (1.2f + (float)strlen(note) * 0.42f);
    Picture p = same(w, h);
    if (!stale(SLOT_NOTE, (Look){p.w, p.h, notes, 0, 0, 0})) return;
    p = blank(w, h);
    if (!p.px) return;
    box(&p, (float)p.w / 2, (float)p.h / 2, w / 2, h / 2, h / 2, DARK, 0.72f, WHITE, 0.25f, fmaxf(1, h * 0.04f));
    text(&p, note, (float)p.w / 2, (float)p.h / 2, h * 0.52f, w - h * 0.6f, WHITE, 0.95f);
    show(SLOT_NOTE, &p, (float)win_w / 2, (float)safe_top + h * 0.95f);
}

/* ---------------------------------------------------------------- reading */
static void play_test(void)
{
    static const char* at;
    static int reads, started;
    if (!started) { started = 1; at = getenv("COLO_TOUCH_TEST"); }
    for (reads++; at && *at;) {
        int when, id, used = 0;
        char what;
        float x, y;
        if (sscanf(at, "%d:%c:%d:%f:%f%n", &when, &what, &id, &x, &y, &used) != 5 || !used) { at = NULL; return; }
        if (when > reads) return;
        colo_touch_finger(what == 'd' ? TOUCH_DOWN : what == 'm' ? TOUCH_MOVE : TOUCH_UP, id, x, y);
        at += used;
        if (*at == ',') at++;
    }
}

static void read_stick(const Finger* f, int c, int* x, int* y)
{
    const float r = half_h(c) * 0.6f;
    float dx = (f->x - (c == STICK ? stick_x : mid_x(c))) / r, dy = ((c == STICK ? stick_y : mid_y(c)) - f->y) / r;
    const float far = hypotf(dx, dy);
    if (far > 1) { dx /= far; dy /= far; }
    *x = (int)lrintf(dx * 100); *y = (int)lrintf(dy * 100);
}

/* a handheld whose own sticks and buttons are its controller: an AYN Thor or Odin, a Retroid, an AYANEO, an Anbernic */
static int handheld(void)
{
#if COLO_ANDROID
    static const char* const makers[] = {"ayn", "retroid", "ayaneo", "anbernic"};
    char maker[PROP_VALUE_MAX] = "", brand[PROP_VALUE_MAX] = "", model[PROP_VALUE_MAX] = "", test[PROP_VALUE_MAX] = "";
    if (__system_property_get("debug.orredroid.handheld", test) > 0) return atoi(test) != 0;   /* test aid: adb shell setprop */
    __system_property_get("ro.product.manufacturer", maker);
    __system_property_get("ro.product.brand", brand);
    __system_property_get("ro.product.model", model);
    for (size_t i = 0; i < sizeof makers / sizeof makers[0]; i++)
        if (!strncasecmp(maker, makers[i], strlen(makers[i])) || !strncasecmp(brand, makers[i], strlen(makers[i]))) return 1;
    for (char* c = model; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 'a' - 'A';
    return strstr(model, "thor") || strstr(model, "odin");
#else
    return 0;
#endif
}

void colo_touch_controllers(int count)
{
    static int had = -1, own = -1;
    if (!colo_touch_on()) return;
    if (own < 0) {
        own = handheld();
        if (own) colo_log("[touch] a handheld with its own controls: the touch controls start put away\n");
    }
    const int first = had < 0, before = had;
    had = count;
    if (editing) return;
    if ((count > 0 && (first || before == 0)) || (first && own)) {
        if (!away) { colo_touch_release(); away = 1; }
        if (count > 0) colo_log("[touch] put away: a controller is connected (a touch brings them back)\n");
    } else if (count == 0 && before > 0 && !own && away) {
        away = 0;
        colo_log("[touch] back: the controller is gone\n");
    }
}

/* The warp menu is the renderer's and takes keys, not the controller: the touch controls work it as they do the game */
static int work_menu(u32 held, int sy)   /* 1: they are the menu's, and what closed it is until it is let go */
{
    enum { AFTER = 24, EVERY = 5 };   /* controller reads until a direction repeats, and between repeats */
    static u32 was;
    static int reads, letting_go;
    const int up = GXPC_GameInputBlocked(), any = held || sy;
    static const struct { u32 bit; int key; } keys[] = {{PAD_UP, TOUCH_KEY_UP}, {PAD_DOWN, TOUCH_KEY_DOWN}, {0x0100, TOUCH_KEY_OK}, {0x0200, TOUCH_KEY_BACK}};
    if (sy > 50) held |= PAD_UP;
    if (sy < -50) held |= PAD_DOWN;
    if (!up) held = 0;
    reads = held == was ? reads + 1 : 0;
    for (int i = 0; i < 4; i++) {
        const u32 b = keys[i].bit;
        if (held & ~was & b) colo_touch_key(keys[i].key, 1, 0);
        else if (was & ~held & b) colo_touch_key(keys[i].key, 0, 0);
        else if (held & b & (PAD_UP | PAD_DOWN) && reads >= AFTER && reads % EVERY == 0) colo_touch_key(keys[i].key, 1, 1);
    }
    was = held;
    letting_go = up || (letting_go && any);
    return letting_go;
}

void colo_touch_read(TouchPad* out, int controller_used)
{
    memset(out, 0, sizeof *out);
    if (!colo_touch_on() || !ready()) return;
    play_test();
    GXPC_WarpMenuTouch(1 + !away);
    const int warp = GXPC_WarpMenuOpen();
    static int warp_was;
    if (warp && !warp_was)   /* what was held when it came up isn't any more */
        for (int i = 0; i < 10; i++) if (fingers[i].used && fingers[i].on != WARP_MENU) fingers[i].on = NOTHING;
    if (warp) { memset(down, 0, sizeof down); pinch_from = 0; }
    warp_was = warp;
    if (controller_used && !editing && !away) { colo_touch_release(); away = 1; colo_log("[touch] put away: a controller is being used\n"); }
    u8 pad = 0;
    u32 held = 0;   /* the hotkeys too */
    if (!editing && !away) {
        pad = tapped_pad;
        held = tapped;
        for (int i = 0; i < 10; i++) {
            Finger* f = &fingers[i];
            if (!f->used || f->on < 0) continue;
            out->active = 1;
            if (f->on == STICK) read_stick(f, STICK, &out->sx, &out->sy);
            else if (f->on == CSTICK) read_stick(f, CSTICK, &out->cx, &out->cy);
            else if (f->on == DPAD) pad |= pad_directions(f);
            else if (places[f->on].how == ONCE || (places[f->on].how == RAPID && f->reads / RAPID_READS % 2 == 0)) held |= kinds[f->on].bit;
            f->reads++;
        }
        for (int c = 0; c < CONTROLS; c++) if (down[c]) held |= kinds[c].bit;
        out->buttons = (u16)(pressed_as(held) | pad);
        if (held & (C_LEFT | C_RIGHT)) out->cx = (held & C_RIGHT ? 100 : 0) - (held & C_LEFT ? 100 : 0);
        if (held & (C_UP | C_DOWN)) out->cy = (held & C_UP ? 100 : 0) - (held & C_DOWN ? 100 : 0);
        if (out->buttons & kinds[BUTTON_L].bit) out->l = 255;
        if (out->buttons & kinds[BUTTON_R].bit) out->r = 255;
    }
    tapped = 0; tapped_pad = 0;
    const int knob_x = out->sx, knob_y = out->sy;
    if (held & WALK) { out->sx /= 2; out->sy /= 2; }
    held |= out->buttons;
    if (work_menu(out->buttons, out->sy)) { out->buttons = 0; out->sx = out->sy = out->cx = out->cy = out->l = out->r = 0; }

    draw_stats();
    draw_saved();
    draw_edges();
    for (int c = 0; c < CONTROLS; c++) {
        if (c == STATS || c == SAVED) continue;
        if (away || !there(c) || (!places[c].shown && !editing) || put_away(c)) { hide(c); if (c <= CSTICK) hide(SLOT_KNOB + c); continue; }
        draw_control(c, c == DPAD ? pad : c == EDIT || c == MENU ? held_by_finger(c) && !editing : down[c] || (held & kinds[c].bit) == kinds[c].bit);
        if (c <= CSTICK) draw_knob(c, SLOT_KNOB + c, c == STICK ? knob_x : out->cx, c == STICK ? knob_y : out->cy);
    }
    if (editing && !dragging() && !warp) draw_bar(); else hide(SLOT_BAR);
    draw_note();
}
