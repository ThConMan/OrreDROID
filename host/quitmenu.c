/* The in-game Quit pop-up, for Colosseum and XD alike: the field START menu's QUIT opens it
 * (Colosseum: host/saveanywhere.c; XD: host/xd/settingsitem.c).
 *
 * It lets the player choose between Close Game, Main Menu, Reload Save, or Cancel, and asks
 * "Are you sure?" (defaulting to Cancel so an accidental double press cannot lose unsaved progress)
 * before carrying out any destructive action.
 *
 * Drawn with host/panelkit.h over the dimmed game frame (GXPC_GamePanel), matching the in-game
 * Settings screen (host/settingsmenu.c), and driven by controller 1 from PADRead so keyboard,
 * SDL game controllers, GameCube adapters and scripted tests all work alike. */
#include "quitmenu.h"
#include "panelkit.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern u32 VIGetRetraceCount(void);
extern void GXPC_GamePanel(const u8* rgba, int width, int height, u32 dim);
extern void GXPC_GamePanelSize(int* w, int* h);
extern void GXPC_GamePanelTop(int y);
extern void GXPC_GamePanelLeft(int x);
extern void GXPC_SettingsMenuOpen(int open);
extern int colo_card_has_save(void);
extern int colo_netcoop_guest(void);

enum {
    B_LEFT = 0x0001, B_RIGHT = 0x0002, B_DOWN = 0x0004, B_UP = 0x0008,
    B_Z = 0x0010, B_R = 0x0020, B_L = 0x0040,
    B_A = 0x0100, B_B = 0x0200, B_X = 0x0400, B_Y = 0x0800, B_START = 0x1000,
};
enum { STICK = 55 };
enum { REPEAT_DELAY = 21, REPEAT_EVERY = 6 };
enum { NOTE_RETRACES = 180 };

enum { STAGE_MENU = 0, STAGE_CONFIRM = 1 };
enum { OPT_CLOSE = 0, OPT_MAIN_MENU = 1, OPT_RELOAD = 2, OPT_CANCEL = 3, OPT_COUNT = 4 };

static int open_;
static int draining;
static int fresh_open;
static int stage;
static int sel;
static int pending_opt;
static int confirm_yes;
static int result_;
static u16 last_held;
static u32 repeat_at;
static int dirty = 1;
static int last_pw, last_ph;
static const char* note;
static u32 note_until;
static PanelFinger finger;
static float drawn_u = 1, drawn_w, drawn_h, back_x;   /* its scale and size and where "Back" starts, as last drawn */
extern int colo_touch_on(void);

/* palette matching host/settingsmenu.c */
static const Rgba C_PANEL_TOP = {24, 33, 48, 246}, C_PANEL_BOTTOM = {12, 17, 26, 246}, C_BORDER = {62, 80, 108, 255};
static const Rgba C_TITLE = {242, 246, 252, 255}, C_TEXT = {226, 233, 243, 255}, C_DIM = {138, 152, 174, 255};
static const Rgba C_DISABLED = {96, 108, 128, 255}, C_HINT = {166, 180, 202, 255}, C_NOTE = {255, 198, 92, 255};
static const Rgba C_LINE = {48, 61, 82, 255}, C_ACCENT = {66, 142, 255, 255}, C_ROW = {66, 142, 255, 52};
static const Rgba C_DANGER = {214, 66, 66, 255}, C_DANGER_ROW = {214, 66, 66, 56};
static const Rgba C_BTN = {38, 50, 70, 255}, C_BTN_EDGE = {82, 102, 134, 255};
static const Rgba C_BADGE_A = {40, 168, 96, 255}, C_BADGE_B = {214, 66, 66, 255}, C_WHITE = {255, 255, 255, 255};
#define DIM_COLOUR 0x050A12B4u

static const char* const OPT_LABELS[OPT_COUNT] = {
    "Close Game",
    "Main Menu",
    "Reload Save",
    "Cancel",
};

static int option_enabled(int opt, const char** reason)
{
    if (reason) *reason = NULL;
    if (opt == OPT_MAIN_MENU) {
        if (colo_netcoop_guest()) {
            if (reason) *reason = "Not available while joined in online co-op.";
            return 0;
        }
        return 1;
    }
    if (opt == OPT_RELOAD) {
        if (colo_netcoop_guest()) {
            if (reason) *reason = "Not available while joined in online co-op.";
            return 0;
        }
        if (!colo_card_has_save()) {
            if (reason) *reason = "No saved game was found on the memory card.";
            return 0;
        }
        return 1;
    }
    return 1;
}

static const char* option_hint(int opt)
{
    const char* why = NULL;
    if (!option_enabled(opt, &why) && why) return why;
    switch (opt) {
    case OPT_CLOSE:     return COLO_IOS ? "End the game and go to the launcher." : "Exit the game and close the window.";
    case OPT_MAIN_MENU: return "Return to the title screen and main menu.";
    case OPT_RELOAD:    return "Reload your last saved game from the memory card.";
    case OPT_CANCEL:    return "Return to the pause menu.";
    default:            return "";
    }
}

static const char* confirm_body(int opt)
{
    switch (opt) {
    case OPT_CLOSE:     return "Close the game? Any unsaved progress will be lost.";
    case OPT_MAIN_MENU: return "Return to the main menu? Any unsaved progress will be lost.";
    case OPT_RELOAD:    return "Reload your last save? Any unsaved progress will be lost.";
    default:            return "Any unsaved progress will be lost.";
    }
}

static int option_result(int opt)
{
    switch (opt) {
    case OPT_CLOSE:     return COLO_QUIT_CLOSE_GAME;
    case OPT_MAIN_MENU: return COLO_QUIT_MAIN_MENU;
    case OPT_RELOAD:    return COLO_QUIT_RELOAD_SAVE;
    default:            return COLO_QUIT_CANCEL;
    }
}

static float badge(Canvas* c, float x, float baseline, float u, const char* label, Rgba col)
{
    const float h = 24 * u, w = label[1] ? text_width(label, 13 * u) + 16 * u : h;
    round_rect(c, x, baseline - h * 0.78f, x + w, baseline + h * 0.22f, h / 2, col, NULL);
    text(c, x + w / 2, baseline - h * 0.28f + 5 * u, 13 * u, C_WHITE, 1, label);
    return w;
}

static void draw(int pic_w, int pic_h)
{
    static Canvas c;
    /* on a phone as large as fits: its rows are tapped */
    const float u = colo_touch_on() ? fminf(pic_h / 450.0f, pic_w / 550.0f) : pic_h / 720.0f;
    float pw = 520 * u;
    if (pw > pic_w * 0.92f) pw = pic_w * 0.92f;
    const float ph = (stage == STAGE_MENU ? 416.0f : 274.0f) * u;
    const float pad = 32 * u;
    const int w = (int)ceilf(pw), h = (int)ceilf(ph);
    if (w <= 0 || h <= 0) return;
    drawn_u = u; drawn_w = pw; drawn_h = ph;
    if (c.w != w || c.h != h) {
        free(c.px);
        c.px = malloc((size_t)w * h * 4);
        c.w = w; c.h = h;
        if (!c.px) { c.w = c.h = 0; return; }
    }
    memset(c.px, 0, (size_t)w * h * 4);
    round_rect(&c, 0, 0, w, h, 16 * u, C_BORDER, NULL);
    round_rect(&c, 1.5f * u, 1.5f * u, w - 1.5f * u, h - 1.5f * u, 15 * u, C_PANEL_TOP, &C_PANEL_BOTTOM);

    if (stage == STAGE_MENU) {
        text(&c, pad, 54 * u, 30 * u, C_TITLE, 0, "Quit");
        text(&c, pad, 82 * u, 16 * u, C_DIM, 0, "Choose how you want to leave this session.");
        rect(&c, pad - 10 * u, 102 * u, w - pad + 10 * u, 102 * u + fmaxf(1, u), C_LINE);

        const float rows_top = 118 * u, rh = 46 * u, right = w - pad;
        for (int i = 0; i < OPT_COUNT; i++) {
            const float y = rows_top + i * rh;
            const float base = y + rh * 0.5f + 6.5f * u;
            const int selected = i == sel;
            const int enabled = option_enabled(i, NULL);
            const int danger = i == OPT_CLOSE;
            if (selected) {
                round_rect(&c, pad - 10 * u, y + 3 * u, right + 10 * u, y + rh - 3 * u, 9 * u,
                           danger ? C_DANGER_ROW : C_ROW, NULL);
                round_rect(&c, pad - 10 * u, y + 10 * u, pad - 6 * u, y + rh - 10 * u, 2 * u,
                           danger ? C_DANGER : C_ACCENT, NULL);
            }
            const Rgba col = !enabled ? C_DISABLED : selected ? C_TITLE : C_TEXT;
            text(&c, pad + 6 * u, base, 19.5f * u, col, 0, OPT_LABELS[i]);
            if (!enabled) {
                const char* tag = (i == OPT_RELOAD && !colo_netcoop_guest()) ? "No Save" : "Unavailable";
                text(&c, right - 4 * u, base, 14.5f * u, C_DISABLED, 2, tag);
            }
        }

        const float hint_top = rows_top + OPT_COUNT * rh + 14 * u;
        const char* say = note ? note : option_hint(sel);
        char lines[2][160];
        const int nl = wrap(say, 15.5f * u, w - 2 * pad, lines, 2);
        for (int i = 0; i < nl; i++)
            text(&c, pad + 4 * u, hint_top + 14 * u + i * 21 * u, 15.5f * u, note ? C_NOTE : C_HINT, 0, lines[i]);

        const float foot = h - 24 * u;
        rect(&c, pad - 10 * u, foot - 32 * u, w - pad + 10 * u, foot - 32 * u + fmaxf(1, u), C_LINE);
        float x = pad;
        x += badge(&c, x, foot, u, "A", C_BADGE_A) + 8 * u;
        text(&c, x, foot, 15.5f * u, C_HINT, 0, "Select");
        x += text_width("Select", 15.5f * u) + 22 * u;
        back_x = x - 11 * u;
        x += badge(&c, x, foot, u, "B", C_BADGE_B) + 8 * u;
        text(&c, x, foot, 15.5f * u, C_HINT, 0, "Back");
    } else {
        text(&c, pad, 54 * u, 30 * u, C_TITLE, 0, "Are you sure?");
        rect(&c, pad - 10 * u, 72 * u, w - pad + 10 * u, 72 * u + fmaxf(1, u), C_LINE);

        char lines[2][160];
        const int nl = wrap(confirm_body(pending_opt), 17.5f * u, w - 2 * pad, lines, 2);
        for (int i = 0; i < nl; i++)
            text(&c, pad + 2 * u, 108 * u + i * 25 * u, 17.5f * u, C_TEXT, 0, lines[i]);

        const float btn_y0 = 154 * u, btn_h = 44 * u, gap = 16 * u;
        const float btn_w = (w - 2 * pad - gap) * 0.5f;
        const char* const btns[2] = { "Cancel", OPT_LABELS[pending_opt] };
        for (int i = 0; i < 2; i++) {
            const float x0 = pad + i * (btn_w + gap), x1 = x0 + btn_w;
            const int selected = (i == 1) == (confirm_yes != 0);
            const Rgba edge = selected ? (i == 1 ? C_DANGER : C_ACCENT) : C_BTN_EDGE;
            const Rgba bg = selected ? (i == 1 ? C_DANGER : C_ACCENT) : C_BTN;
            round_rect(&c, x0, btn_y0, x1, btn_y0 + btn_h, 10 * u, edge, NULL);
            round_rect(&c, x0 + 1.5f * u, btn_y0 + 1.5f * u, x1 - 1.5f * u, btn_y0 + btn_h - 1.5f * u, 8.5f * u, bg, NULL);
            text(&c, x0 + btn_w * 0.5f, btn_y0 + btn_h * 0.5f + 6.5f * u, 18.0f * u,
                 selected ? C_WHITE : C_TEXT, 1, btns[i]);
        }

        const float foot = h - 24 * u;
        rect(&c, pad - 10 * u, foot - 32 * u, w - pad + 10 * u, foot - 32 * u + fmaxf(1, u), C_LINE);
        float x = pad;
        x += badge(&c, x, foot, u, "A", C_BADGE_A) + 8 * u;
        text(&c, x, foot, 15.5f * u, C_HINT, 0, "Confirm");
        x += text_width("Confirm", 15.5f * u) + 22 * u;
        back_x = x - 11 * u;
        x += badge(&c, x, foot, u, "B", C_BADGE_B) + 8 * u;
        text(&c, x, foot, 15.5f * u, C_HINT, 0, "Back");
    }

    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_GamePanel(c.px, c.w, c.h, DIM_COLOUR);
}

static void close_popup(int res)
{
    open_ = 0;
    draining = 1;
    result_ = res;
    note = NULL;
    GXPC_GamePanel(NULL, 0, 0, 0);
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_SettingsMenuOpen(0);
    colo_log("quit menu: closed (result %d)\n", res);
}

void colo_quitmenu_open(void)
{
    if (open_) return;
    open_ = 1;
    draining = 0;
    fresh_open = 1;
    stage = STAGE_MENU;
    sel = OPT_CLOSE;
    pending_opt = OPT_CLOSE;
    confirm_yes = 0;
    result_ = COLO_QUIT_NONE;
    note = NULL;
    finger = (PanelFinger){0};
    dirty = 1;
    last_pw = last_ph = 0;
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_SettingsMenuOpen(1);
    colo_log("quit menu: open\n");
}

int colo_quitmenu_is_open(void) { return open_; }
int colo_quitmenu_result(void) { return result_; }

int colo_quitmenu_finger(int what, float x, float y) { return panel_finger(&finger, open_, what, x, y, 46 * drawn_u); }

/* a tap is A on what it is on: a row of the menu, or Cancel or the other button of "Are you sure?" (draw) */
static u16 tap(void)
{
    if (!finger.tapped) return 0;
    finger.tapped = 0;
    const float u = drawn_u, x = finger.tap_x, y = finger.tap_y;
    if (y > drawn_h - 56 * u) return x > back_x ? B_B : 0;
    if (stage == STAGE_MENU) {
        const int row = (int)floorf((y - 118 * u) / (46 * u));
        if (row < 0 || row >= OPT_COUNT) return 0;
        sel = row;
    } else {
        if (y < 146 * u || y > 206 * u) return 0;
        confirm_yes = x > drawn_w / 2;
    }
    dirty = 1;
    return B_A;
}

int colo_quitmenu_pad(u16 buttons, int sx, int sy)
{
    const u32 now = VIGetRetraceCount();
    u16 held = buttons;
    if (sx <= -STICK) held |= B_LEFT;
    if (sx >= STICK) held |= B_RIGHT;
    if (sy >= STICK) held |= B_UP;
    if (sy <= -STICK) held |= B_DOWN;
    held &= B_LEFT | B_RIGHT | B_UP | B_DOWN | B_L | B_R | B_A | B_B | B_START | B_X | B_Y | B_Z;

    if (!open_) {
        if (draining) {
            if (!held) draining = 0;
            return 1;
        }
        return 0;
    }

    if (fresh_open) {
        if (held) held = 0, last_held = 0;
        else fresh_open = 0;
    }

    const u16 pressed = held & ~last_held;
    const u16 dirs = held & (B_LEFT | B_RIGHT | B_UP | B_DOWN);
    u16 act = pressed;
    if (dirs && (dirs & ~last_held) == 0 && (s32)(now - repeat_at) >= 0) {
        act |= dirs;
        repeat_at = now + REPEAT_EVERY;
    } else if (pressed & dirs) {
        repeat_at = now + REPEAT_DELAY;
    }
    last_held = held;
    if (fresh_open) act = 0;
    act |= tap();

    if (stage == STAGE_MENU) {
        if (act & (B_B | B_START)) {
            close_popup(COLO_QUIT_CANCEL);
            return 1;
        }
        if (act & B_UP) {
            sel = (sel + OPT_COUNT - 1) % OPT_COUNT;
            note = NULL;
            dirty = 1;
        } else if (act & B_DOWN) {
            sel = (sel + 1) % OPT_COUNT;
            note = NULL;
            dirty = 1;
        } else if (act & B_A) {
            if (sel == OPT_CANCEL) {
                close_popup(COLO_QUIT_CANCEL);
                return 1;
            }
            const char* why = NULL;
            if (!option_enabled(sel, &why)) {
                note = why ? why : "That option is not available right now.";
                note_until = now + NOTE_RETRACES;
                dirty = 1;
            } else {
                pending_opt = sel;
                confirm_yes = 0;   /* Cancel by default so an accidental double-A never loses progress */
                stage = STAGE_CONFIRM;
                note = NULL;
                dirty = 1;
                colo_log("quit menu: confirming %s\n", OPT_LABELS[pending_opt]);
            }
        }
    } else {
        if (act & (B_B | B_START)) {
            stage = STAGE_MENU;
            dirty = 1;
        } else if (act & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) {
            confirm_yes ^= 1;
            dirty = 1;
        } else if (act & B_A) {
            if (!confirm_yes) {
                stage = STAGE_MENU;
                dirty = 1;
            } else {
                close_popup(option_result(pending_opt));
                return 1;
            }
        }
    }

    if (note && (s32)(now - note_until) >= 0) {
        note = NULL;
        dirty = 1;
    }

    int pw = 0, ph = 0;
    GXPC_GamePanelSize(&pw, &ph);
    if (pw <= 0 || ph <= 0) return 1;
    if (pw != last_pw || ph != last_ph) {
        last_pw = pw;
        last_ph = ph;
        dirty = 1;
    }
    if (dirty) {
        dirty = 0;
        draw(pw, ph);
    }
    return 1;
}

void colo_quitmenu_close_game(void)
{
    extern void GXPC_Shutdown(void);
    colo_log("quit menu: closing game\n");
#if COLO_IOS
    {   /* the app stays, with its launcher, which the main thread brings up at its next turn */
        extern void colo_leave(int over);
        extern void OSYieldThread(void);
        for (colo_leave(1);;) OSYieldThread();
    }
#endif
    colo_quit = 1;
    fflush(NULL);
    GXPC_Shutdown();
#ifdef __ANDROID__
    extern void colo_audio_end(void);
    colo_audio_end();
#endif
    exit(0);
}
