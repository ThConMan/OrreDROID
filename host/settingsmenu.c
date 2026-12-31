/* The in-game Settings screen, for Colosseum and XD alike: the field menu's SETTINGS opens it (Colosseum:
 * host/saveanywhere.c; XD: host/xd/fieldmenu.c), and it shows the options of host/settings.c on five pages, Display,
 * Graphics, Sound, Co-op and Cheats, changing each at once.
 *
 * It is the port's own screen, not the game's: drawn here into a picture with the Inter typeface the HD text uses (ext/inter,
 * built in: host/hdfont.c), and shown over the game's picture, dimmed, by the renderer (GXPC_GamePanel, ext/sms_gx's
 * gx_game_panel.cpp), at the window's own resolution so that it is sharp at any size. It is drawn again only when something
 * on it changes (a press, a value the renderer changed by itself, the window's size).
 *
 * It is worked with controller 1 as the game sees it (PADRead gives it the buttons after the player's bindings, so the
 * keyboard, any controller and the GameCube adapter all work): up and down pick a row, left and right change it, A
 * changes it too (the next value, or a switch over), L and R turn the page, and B or START closes it. While it is open,
 * and until its buttons are let go after it closes, the game sees an idle controller (and L + R is not fast-forward).
 * A finger works it too (host/touch.c): a tap turns the page, changes a row or goes back, and a drag scrolls the rows.
 * The game waits meanwhile, in the field menu's event: the world stands still, the music plays on (so the volumes can be
 * heard as they change).
 *
 * COLO_SETTINGS_OPEN_AT=N (a test aid) opens it at retrace N, wherever the game is. Without a window (SMS_HEADLESS) it
 * works and logs its changes but shows nothing: SDL_VIDEODRIVER=offscreen with SMS_HEADLESS=0 and SMS_WINDOW_SHOTS shows it
 * in the window's captures. */
#include "colo.h"
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "panelkit.h"
#include "touch.h"
extern u32 VIGetRetraceCount(void);
void GXPC_GamePanel(const u8* rgba, int width, int height, u32 dim);   /* sms_gx: gx_game_panel.cpp */
void GXPC_GamePanelSize(int* w, int* h);
int GXPC_GamePanelAt(int* x, int* y, int* w, int* h);
void GXPC_WindowSize(int* w, int* h);
void GXPC_GamePanelTop(int y);
void GXPC_GamePanelLeft(int x);
void GXPC_SettingsMenuOpen(int open);
extern int colo_online_enabled(void);
extern int colo_netcoop_live_state(void);
extern const char* colo_netcoop_code(void);
extern const char* colo_netcoop_error(void);
extern void colo_netcoop_peer(char* out, size_t n);
extern int colo_netcoop_can_host(const char** why);
extern int colo_netcoop_public(void);
extern void colo_pad_coop_shortcut_prompt(char* out, size_t n, int* is_gc);

/* the game's buttons (PADStatus) */
enum { B_LEFT = 0x0001, B_RIGHT = 0x0002, B_DOWN = 0x0004, B_UP = 0x0008, B_Z = 0x0010, B_R = 0x0020, B_L = 0x0040,
       B_A = 0x0100, B_B = 0x0200, B_X = 0x0400, B_Y = 0x0800, B_START = 0x1000 };
enum { STICK = 55 };                       /* how far the stick goes to count as a direction (of about 100) */
enum { REPEAT_DELAY = 21, REPEAT_EVERY = 5, SLIDER_EVERY = 3 };   /* held directions, in retraces */
enum { VISIBLE_ROWS = 8, ROW_H = 42 };
enum { NOTE_RETRACES = 240 };

static int open_;          /* the screen is up */
static int pause_menu;     /* the field START pause menu is open */
static int shortcut_shown; /* the bottom-left Host Online Game shortcut pill is drawn */
static int shortcut_was;   /* previous frame's SELECT/Z state on the pause screen */
static u32 shortcut_sig;
static int draining;       /* closed, but its buttons are still held: the game doesn't get them yet */
static int fresh_open;     /* the press that opened it is still held */
static int page, sel[COLO_SETTINGS_PAGES], first[COLO_SETTINGS_PAGES];
static u16 last_held;
static u32 repeat_at;      /* when a held direction next repeats */
static int dirty = 1;
static const char* note;   /* a line in place of the hint for a while */
static char note_buf[160];
static u32 note_until;
static u32 signature, signature_at;

/* ---- a finger ---- */
/* where things are in the picture as last drawn, in its pixels */
static struct { float u; int w, h; float tab[COLO_SETTINGS_PAGES][2], back[2]; } drawn;
static struct { int down; float x, y, row_y; int moved; } finger;   /* the one on the screen */
/* what it did, for the game's thread (colo_settings_pad_ex) to carry out */
static volatile int tapped, scrolled;
static float tap_x, tap_y, tap_from_y;
enum { ROWS_TOP = 152 };

/* ---- drawing ---- */

static const Rgba C_PANEL_TOP = {24, 33, 48, 246}, C_PANEL_BOTTOM = {12, 17, 26, 246}, C_BORDER = {62, 80, 108, 255};
static const Rgba C_TITLE = {242, 246, 252, 255}, C_TEXT = {226, 233, 243, 255}, C_DIM = {138, 152, 174, 255};
static const Rgba C_HINT = {166, 180, 202, 255}, C_NOTE = {255, 198, 92, 255}, C_LINE = {48, 61, 82, 255};
static const Rgba C_ACCENT = {66, 142, 255, 255}, C_ROW = {66, 142, 255, 52}, C_ARROW = {170, 190, 220, 255};
static const Rgba C_ARROW_END = {70, 82, 100, 255}, C_TRACK = {54, 65, 82, 255}, C_KNOB = {246, 248, 252, 255};
static const Rgba C_KNOB_OFF = {188, 197, 210, 255}, C_BADGE = {54, 66, 88, 255}, C_BADGE_A = {40, 168, 96, 255};
static const Rgba C_BADGE_B = {214, 66, 66, 255}, C_WHITE = {255, 255, 255, 255};
static const Rgba C_GLOBE = {86, 168, 255, 255}, C_GLOBE_LIVE = {68, 214, 148, 255};
static const Rgba C_BORDER_LIVE = {48, 174, 122, 235}, C_KEYCAP = {38, 50, 70, 255}, C_KEYCAP_EDGE = {98, 122, 158, 255};
static const Rgba C_KEYCAP_GC = {107, 79, 184, 255}, C_KEYCAP_GC_EDGE = {152, 126, 224, 255};
#define DIM_COLOUR 0x050A12A8u

/* antialiased vector globe icon (outer circle, central meridian ellipse, equator and two latitude lines) */
static void draw_globe(Canvas* c, float cx, float cy, float r, Rgba col)
{
    const float hw = fmaxf(0.85f, r * 0.088f);
    const float mer_rx = r * 0.48f;
    const Rgba tint = {col.r, col.g, col.b, 30};
    for (int py = (int)floorf(cy - r - 2); py <= (int)ceilf(cy + r + 2); py++) {
        const float dy = (py + 0.5f) - cy;
        for (int px = (int)floorf(cx - r - 2); px <= (int)ceilf(cx + r + 2); px++) {
            const float dx = (px + 0.5f) - cx;
            const float d = sqrtf(dx * dx + dy * dy);
            const float inside = clamp01(r - d + 0.5f);
            if (inside > 0.0f) blend(c, px, py, tint, inside);
            const float c_ring = clamp01(hw - fabsf(d - r) + 0.5f);
            const float c_eq = inside * clamp01(hw * 0.85f - fabsf(dy) + 0.5f);
            const float c_lat1 = inside * clamp01(hw * 0.78f - fabsf(dy - 0.48f * r) + 0.5f);
            const float c_lat2 = inside * clamp01(hw * 0.78f - fabsf(dy + 0.48f * r) + 0.5f);
            float c_mer = 0.0f;
            const float nx = dx / mer_rx, ny = dy / r;
            const float e = sqrtf(nx * nx + ny * ny);
            if (e > 0.001f) {
                const float gx = nx / (mer_rx * e), gy = ny / (r * e);
                const float grad = sqrtf(gx * gx + gy * gy);
                if (grad > 0.0001f) c_mer = inside * clamp01(hw * 0.85f - fabsf(e - 1.0f) / grad + 0.5f);
            }
            const float cov = fmaxf(c_ring, fmaxf(c_eq, fmaxf(fmaxf(c_lat1, c_lat2), c_mer)));
            if (cov > 0.0f) blend(c, px, py, col, cov);
        }
    }
}

static void pause_shortcut_label(char* out, size_t n, int* live)
{
    const int st = colo_netcoop_live_state();
    *live = st == 2 || st == 3;
    if (st == 1) snprintf(out, n, "Opening Co-op Room...");
    else if (st == 2) {
        const char* code = colo_netcoop_code();
        if (colo_netcoop_public()) snprintf(out, n, "Public Co-op · %s", code[0] ? code : "Open");
        else snprintf(out, n, "Hosting · %s", code[0] ? code : "Open");
    } else if (st == 3) {
        char peer[32]; colo_netcoop_peer(peer, sizeof peer);
        snprintf(out, n, "Co-op Live · %s", peer[0] ? peer : "Player 2");
    } else if (st == 4) snprintf(out, n, "Online Co-op");
    else snprintf(out, n, "Host Online Game?");
}

static u32 pause_shortcut_sig(int pic_w, int pic_h)
{
    u32 h = 2166136261u;
    h = (h ^ (u32)pic_w) * 16777619u;
    h = (h ^ (u32)pic_h) * 16777619u;
    h = (h ^ (u32)colo_netcoop_live_state()) * 16777619u;
    h = (h ^ (u32)colo_netcoop_public()) * 16777619u;
    for (const char* s = colo_netcoop_code(); *s; s++) h = (h ^ (u8)*s) * 16777619u;
    char peer[32]; colo_netcoop_peer(peer, sizeof peer);
    for (const char* s = peer; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    char key_label[24]; int is_gc = 0;
    colo_pad_coop_shortcut_prompt(key_label, sizeof key_label, &is_gc);
    h = (h ^ (u32)is_gc) * 16777619u;
    for (const char* s = key_label; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    return h ? h : 1u;
}

static void hide_pause_shortcut(void)
{
    if (!shortcut_shown) return;
    shortcut_shown = 0;
    shortcut_sig = 0;
    if (!open_) {
        GXPC_GamePanel(NULL, 0, 0, 0);
        GXPC_GamePanelLeft(-1);
        GXPC_GamePanelTop(-1);
    }
}

static void draw_pause_shortcut(int pic_w, int pic_h)
{
    static Canvas sc;
    const float u = pic_h / 720.0f;
    char label[64];
    int live = 0;
    pause_shortcut_label(label, sizeof label, &live);
    char key_label[24];
    int is_gc = 0;
    colo_pad_coop_shortcut_prompt(key_label, sizeof key_label, &is_gc);
    const float pad_x = 18 * u, h_f = 54 * u, rad = 14 * u;
    const float globe_r = 11.5f * u, gap1 = 12 * u, gap2 = 14 * u;
    const float label_sz = 17.5f * u;
    const int short_key = key_label[0] && (!key_label[1] || ((u8)key_label[0] >= 0xC0 && !key_label[3]));
    const float key_sz = short_key ? 14.5f * u : 12.0f * u;
    const float label_w = text_width(label, label_sz);
    const float key_h = 26 * u;
    float key_w = text_width(key_label, key_sz) + (short_key ? 16 * u : 18 * u);
    if (key_w < key_h + 4 * u) key_w = key_h + 4 * u;
    const float w_f = pad_x + globe_r * 2 + gap1 + label_w + gap2 + key_w + pad_x;
    const int w = (int)ceilf(w_f), h = (int)ceilf(h_f);
    if (w <= 0 || h <= 0) return;
    if (sc.w != w || sc.h != h) {
        free(sc.px);
        sc.px = malloc((size_t)w * h * 4);
        sc.w = w; sc.h = h;
        if (!sc.px) { sc.w = sc.h = 0; return; }
    }
    memset(sc.px, 0, (size_t)w * h * 4);
    const Rgba bg_top = {20, 29, 44, 240}, bg_bot = {11, 16, 25, 244};
    round_rect(&sc, 0, 0, w, h, rad, live ? C_BORDER_LIVE : C_BORDER, NULL);
    round_rect(&sc, 1.5f * u, 1.5f * u, w - 1.5f * u, h - 1.5f * u, rad - 1.2f * u, bg_top, &bg_bot);
    const float mid = h_f * 0.5f;
    draw_globe(&sc, pad_x + globe_r, mid, globe_r, live ? C_GLOBE_LIVE : C_GLOBE);
    const float text_x = pad_x + globe_r * 2 + gap1;
    text(&sc, text_x, mid + 6.2f * u, label_sz, C_TITLE, 0, label);
    const float kx = text_x + label_w + gap2;
    const float ky0 = mid - key_h * 0.5f;
    round_rect(&sc, kx, ky0, kx + key_w, ky0 + key_h, 7 * u, is_gc ? C_KEYCAP_GC_EDGE : C_KEYCAP_EDGE, NULL);
    round_rect(&sc, kx + 1 * u, ky0 + 1 * u, kx + key_w - 1 * u, ky0 + key_h - 1 * u, 6 * u, is_gc ? C_KEYCAP_GC : C_KEYCAP, NULL);
    text(&sc, kx + key_w * 0.5f, mid + (short_key ? 5.2f : 4.3f) * u, key_sz, C_TITLE, 1, key_label);

    const int margin_x = (int)roundf(32 * u);
    const int margin_y = (int)roundf(28 * u);
    GXPC_GamePanelLeft(margin_x);
    GXPC_GamePanelTop(pic_h - h - margin_y);
    GXPC_GamePanel(sc.px, sc.w, sc.h, 0);
    shortcut_shown = 1;
}

/* the value's name as shown: 4x as 4×, 1920 x 1080 as 1920 × 1080 */
static void shown_name(const char* name, char* out, size_t n)
{
    size_t o = 0;
    for (size_t i = 0; name[i] && o + 3 < n; i++) {
        const int digit_before = i > 0 && name[i - 1] >= '0' && name[i - 1] <= '9';
        const int times = name[i] == 'x' && (digit_before ? !name[i + 1] || name[i + 1] == ' ' : i > 0 && name[i - 1] == ' ' && name[i + 1] == ' ');
        if (times) { out[o++] = (char)0xC3; out[o++] = (char)0x97; }
        else out[o++] = name[i];
    }
    out[o] = 0;
}

/* a button as a round badge with its letter; returns its width */
static float badge(Canvas* c, float x, float baseline, float u, const char* label, Rgba col)
{
    const float h = 24 * u, w = label[1] ? text_width(label, 13 * u) + 16 * u : h;
    round_rect(c, x, baseline - h * 0.78f, x + w, baseline + h * 0.22f, h / 2, col, NULL);
    text(c, x + w / 2, baseline - h * 0.28f + 5 * u, 13 * u, C_WHITE, 1, label);
    return w;
}

/* ---- the screen ---- */

static int row_count(void) { return colo_settings_rows(page); }

static void draw_row(Canvas* c, float u, float pw, float pad, float y, const ColoSettingRow* r, int selected)
{
    const float rh = ROW_H * u, base = y + rh / 2 + 7 * u, right = pw - pad;
    if (selected) {
        round_rect(c, pad - 12 * u, y + 2 * u, right + 12 * u, y + rh - 2 * u, 9 * u, C_ROW, NULL);
        round_rect(c, pad - 12 * u, y + 9 * u, pad - 8 * u, y + rh - 9 * u, 2 * u, C_ACCENT, NULL);
    }
    text(c, pad + 6 * u, base, 19 * u, selected ? C_TITLE : C_TEXT, 0, r->label);
    const PortSetting* s = r->s;
    const int n = s->count(), v = s->get();
    char name[64];
    shown_name(s->valueName(v), name, sizeof name);
    const float mid = y + rh / 2;
    if (r->kind == COLO_ROW_SWITCH && n == 2) {
        const float tw = 50 * u, th = 28 * u, x0 = right - tw;
        round_rect(c, x0, mid - th / 2, right, mid + th / 2, th / 2, v ? C_ACCENT : C_TRACK, NULL);
        const float k = th - 6 * u, kx = v ? right - 3 * u - k : x0 + 3 * u;
        round_rect(c, kx, mid - k / 2, kx + k, mid + k / 2, k / 2, v ? C_KNOB : C_KNOB_OFF, NULL);
        text(c, x0 - 14 * u, base, 17 * u, v ? C_TEXT : C_DIM, 2, name);
    } else if (r->kind == COLO_ROW_SLIDER) {
        const float x0 = right - 250 * u, x1 = right - 60 * u, t = n > 1 ? (float)v / (n - 1) : 0;
        round_rect(c, x0, mid - 3 * u, x1, mid + 3 * u, 3 * u, C_TRACK, NULL);
        round_rect(c, x0, mid - 3 * u, x0 + (x1 - x0) * t, mid + 3 * u, 3 * u, C_ACCENT, NULL);
        const float kx = x0 + (x1 - x0) * t;
        round_rect(c, kx - 9 * u, mid - 9 * u, kx + 9 * u, mid + 9 * u, 9 * u, selected ? C_KNOB : C_KNOB_OFF, NULL);
        text(c, right, base, 18 * u, C_TITLE, 2, name);
    } else if (r->kind == COLO_ROW_ACTION) {
        const float tw = text_width(name, 17 * u) + 34 * u;
        const float bw = tw > 150 * u ? tw : 150 * u;
        const float x0 = right - bw;
        const Rgba bg = selected ? C_ACCENT : C_TRACK;
        round_rect(c, x0, y + 6 * u, right, y + rh - 6 * u, (rh - 12 * u) / 2, bg, NULL);
        text(c, x0 + bw / 2, base, 17 * u, selected ? C_WHITE : C_TEXT, 1, name);
    } else {
        const float bw = 250 * u, x0 = right - bw;
        if (selected) round_rect(c, x0, y + 7 * u, right, y + rh - 7 * u, 7 * u, (Rgba){10, 15, 24, 150}, NULL);
        arrow(c, x0 + 14 * u, mid, 11 * u, -1, v > 0 ? C_ARROW : C_ARROW_END);
        arrow(c, right - 14 * u, mid, 11 * u, 1, v < n - 1 ? C_ARROW : C_ARROW_END);
        text(c, x0 + bw / 2, base, 18 * u, C_TITLE, 1, name);
    }
}

static void draw(int pic_w, int pic_h)
{
    static Canvas c;
    const float u = pic_h / 720.0f;
    float pw = 820 * u;
    if (pw > pic_w * 0.96f) pw = pic_w * 0.96f;
    const float ph = 640 * u, pad = 36 * u;
    const int w = (int)ceilf(pw), h = (int)ceilf(ph);
    if (w <= 0 || h <= 0) return;
    if (c.w != w || c.h != h) {
        free(c.px);
        c.px = malloc((size_t)w * h * 4);
        c.w = w; c.h = h;
        if (!c.px) { c.w = c.h = 0; return; }
    }
    /* the bare panel is kept: on a phone's screen it takes most of the drawing, long enough at each press for the sound
     * and the picture to stop a moment */
    static Canvas bare;
    const size_t size = (size_t)w * h * 4;
    const int same = bare.px && bare.w == w && bare.h == h;
    if (same) memcpy(c.px, bare.px, size);
    else {
        memset(c.px, 0, size);
        round_rect(&c, 0, 0, w, h, 16 * u, C_BORDER, NULL);
        round_rect(&c, 1.5f * u, 1.5f * u, w - 1.5f * u, h - 1.5f * u, 15 * u, C_PANEL_TOP, &C_PANEL_BOTTOM);
        free(bare.px);
        bare = (Canvas){malloc(size), w, h};
        if (bare.px) memcpy(bare.px, c.px, size);
    }

    text(&c, pad, 60 * u, 32 * u, C_TITLE, 0, "Settings");

    /* the pages, between L and R */
    float x = pad;
    const float tab_y0 = 86 * u, tab_y1 = 124 * u, tab_base = 111 * u;
    x += badge(&c, x, tab_base, u, "L", C_BADGE) + 10 * u;
    for (int p = 0; p < COLO_SETTINGS_PAGES; p++) {
        const char* name = colo_settings_page_name(p);
        const float tw = text_width(name, 18 * u) + 36 * u;
        drawn.tab[p][0] = x; drawn.tab[p][1] = x + tw;
        if (p == page) round_rect(&c, x, tab_y0, x + tw, tab_y1, (tab_y1 - tab_y0) / 2, C_ACCENT, NULL);
        text(&c, x + tw / 2, tab_base, 18 * u, p == page ? C_WHITE : C_DIM, 1, name);
        x += tw + 6 * u;
    }
    badge(&c, x + 4 * u, tab_base, u, "R", C_BADGE);
    rect(&c, pad - 12 * u, 140 * u, w - pad + 12 * u, 140 * u + fmaxf(1, u), C_LINE);

    /* the rows */
    const int n = row_count();
    const float rows_top = ROWS_TOP * u, rh = ROW_H * u;
    drawn.u = u; drawn.w = w; drawn.h = h;
    if (n == 0) text(&c, pad + 6 * u, rows_top + 30 * u, 18 * u, C_DIM, 0,
                     page == COLO_SETTINGS_CHEATS ? "Cheats are off while you play in someone else's game." : "Nothing here can be changed now.");
    for (int i = first[page]; i < n && i < first[page] + VISIBLE_ROWS; i++)
        draw_row(&c, u, w, pad, rows_top + (i - first[page]) * rh, colo_settings_row(page, i), i == sel[page]);
    if (first[page] > 0) arrow(&c, w / 2.0f, rows_top - 3 * u, 12 * u, -2, C_ARROW);
    if (first[page] + VISIBLE_ROWS < n) arrow(&c, w / 2.0f, rows_top + VISIBLE_ROWS * rh + 5 * u, 12 * u, 2, C_ARROW);

    /* what the row does, or a note */
    const float hint_top = rows_top + VISIBLE_ROWS * rh + 24 * u;
    const ColoSettingRow* r = n ? colo_settings_row(page, sel[page]) : NULL;
    char lines[2][160];
    const char* coop_err = page == COLO_SETTINGS_COOP ? colo_netcoop_error() : "";
    const char* coop_why = NULL;
    if (page == COLO_SETTINGS_COOP && r && !strcmp(r->s->id, "coopRoom") && colo_netcoop_live_state() == 0)
        colo_netcoop_can_host(&coop_why);
    const char* say = note ? note : (coop_err && coop_err[0]) ? coop_err : coop_why ? coop_why : r ? r->hint : "";
    const int warn = note != NULL || (coop_err && coop_err[0] != 0);
    const int nl = wrap(say, 16.5f * u, w - 2 * pad, lines, 2);
    for (int i = 0; i < nl; i++) text(&c, pad + 6 * u, hint_top + 6 * u + i * 23 * u, 16.5f * u, warn ? C_NOTE : C_HINT, 0, lines[i]);

    /* the buttons */
    const float foot = h - 26 * u;
    rect(&c, pad - 12 * u, foot - 34 * u, w - pad + 12 * u, foot - 34 * u + fmaxf(1, u), C_LINE);
    x = pad;
    const char* a_verb = (r && r->kind == COLO_ROW_ACTION) ? "Select" : "Change";
    x += badge(&c, x, foot, u, "A", C_BADGE_A) + 8 * u;
    text(&c, x, foot, 16 * u, C_HINT, 0, a_verb);
    x += text_width(a_verb, 16 * u) + 24 * u;
    drawn.back[0] = x - 12 * u;
    x += badge(&c, x, foot, u, "B", C_BADGE_B) + 8 * u;
    text(&c, x, foot, 16 * u, C_HINT, 0, "Back");
    drawn.back[1] = x + text_width("Back", 16 * u) + 12 * u;
    const char* foot_right = page == COLO_SETTINGS_COOP ? "Your save stays live while you host."
        : colo_settings_kept() ? "Changes are kept for next time." : "Changes last until the game closes.";
    text(&c, w - pad, foot, 15 * u, C_DIM, 2, foot_right);

    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_GamePanel(c.px, c.w, c.h, DIM_COLOUR);
}

/* the rows' values and the window's size, as one word: something changed it when it changes */
static u32 state_signature(int pic_w, int pic_h)
{
    u32 h = 2166136261u;
    h = (h ^ (u32)pic_w) * 16777619u;
    h = (h ^ (u32)pic_h) * 16777619u;
    const int n = row_count();
    h = (h ^ (u32)n) * 16777619u;
    for (int i = 0; i < n; i++) {
        const ColoSettingRow* r = colo_settings_row(page, i);
        h = (h ^ (u32)r->s->get()) * 16777619u;
        h = (h ^ (u32)r->s->count()) * 16777619u;
    }
    if (page == COLO_SETTINGS_COOP) {
        h = (h ^ (u32)colo_netcoop_live_state()) * 16777619u;
        h = (h ^ (u32)colo_netcoop_public()) * 16777619u;
        for (const char* s = colo_netcoop_code(); *s; s++) h = (h ^ (u8)*s) * 16777619u;
        for (const char* s = colo_netcoop_error(); *s; s++) h = (h ^ (u8)*s) * 16777619u;
        char peer[32]; colo_netcoop_peer(peer, sizeof peer);
        for (const char* s = peer; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    }
    return h;
}

static void keep_visible(void)
{
    const int n = row_count();
    if (sel[page] >= n) sel[page] = n ? n - 1 : 0;
    if (sel[page] < 0) sel[page] = 0;
    if (sel[page] < first[page]) first[page] = sel[page];
    if (sel[page] >= first[page] + VISIBLE_ROWS) first[page] = sel[page] - VISIBLE_ROWS + 1;
    if (first[page] > (n > VISIBLE_ROWS ? n - VISIBLE_ROWS : 0)) first[page] = n > VISIBLE_ROWS ? n - VISIBLE_ROWS : 0;
    if (first[page] < 0) first[page] = 0;
}

static void trigger_action(void)
{
    const ColoSettingRow* r = colo_settings_row(page, sel[page]);
    if (!r || r->kind != COLO_ROW_ACTION) return;
    const int ok = colo_settings_set(r, 1);
    if (ok && !strcmp(r->s->id, "coopCode")) {
        snprintf(note_buf, sizeof note_buf, "Copied %s to your clipboard.", colo_netcoop_code());
        note = note_buf;
        note_until = VIGetRetraceCount() + NOTE_RETRACES;
    } else if (ok && !strncmp(r->s->id, "cheat", 5)) {
        note = !strcmp(r->s->id, "cheatHeal") ? "Your party will be healed when you close the menus." : "Every cheat is off.";
        note_until = VIGetRetraceCount() + NOTE_RETRACES;
    } else if (!ok) {
        const char* err = colo_netcoop_error();
        if (err && err[0]) {
            snprintf(note_buf, sizeof note_buf, "%s", err);
            note = note_buf;
            note_until = VIGetRetraceCount() + NOTE_RETRACES;
        }
    } else {
        note = NULL;
    }
    dirty = 1;
}

static void change(int delta, int wrap_around)
{
    const ColoSettingRow* r = colo_settings_row(page, sel[page]);
    if (!r || r->kind == COLO_ROW_ACTION) return;
    const int n = r->s->count(), v = r->s->get();
    int to = v + delta;
    if (wrap_around) to = (to % n + n) % n;
    if (to < 0 || to >= n || to == v) return;
    if (!colo_settings_set(r, to)) {
        const char* err = page == COLO_SETTINGS_COOP ? colo_netcoop_error() : "";
        if (err && err[0]) {
            snprintf(note_buf, sizeof note_buf, "%s", err);
            note = note_buf;
        } else {
            note = "That couldn't be changed: the graphics card or the display refused it.";
        }
        note_until = VIGetRetraceCount() + NOTE_RETRACES;
    } else {
        note = NULL;
    }
    dirty = 1;
}

static void close_screen(void)
{
    open_ = 0;
    finger.down = tapped = scrolled = 0;
    draining = 1;
    note = NULL;
    shortcut_shown = 0;
    shortcut_sig = 0;
    GXPC_GamePanel(NULL, 0, 0, 0);
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_SettingsMenuOpen(0);
    extern void colo_vi_try_again(void);
    colo_vi_try_again();   /* (120 fps may fit now: vi.c) */
    colo_log("settings: closed\n");
}

void colo_settings_open(void)
{
    if (open_) return;
    open_ = 1;
    finger.down = tapped = scrolled = 0;
    draining = 0;
    fresh_open = 1;
    shortcut_shown = 0;
    shortcut_sig = 0;
    note = NULL;
    dirty = 1;
    keep_visible();
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_SettingsMenuOpen(1);
    colo_log("settings: open\n");
}

void colo_settings_open_page(int target)
{
    if (target >= 0 && target < COLO_SETTINGS_PAGES) page = target;
    if (open_) {
        note = NULL;
        keep_visible();
        dirty = 1;
        return;
    }
    colo_settings_open();
}

void colo_settings_pause_menu(int open)
{
    pause_menu = open ? 1 : 0;
    if (!pause_menu) {
        shortcut_was = 0;
        hide_pause_shortcut();
    }
}

int colo_settings_pause_menu_open(void) { return pause_menu && !open_; }

int colo_settings_is_open(void) { return open_; }

int colo_settings_finger(int what, float x, float y)
{
    int px, py, pw, ph, ww = 0, wh = 0;
    if (what < 0 || !open_ || !drawn.w || !GXPC_GamePanelAt(&px, &py, &pw, &ph)) { finger.down = 0; return 0; }
    GXPC_WindowSize(&ww, &wh);
    x = x * (float)ww - (float)px; y = y * (float)wh - (float)py;
    if (what == TOUCH_DOWN) {
        if (finger.down || x < 0 || y < 0 || x >= (float)pw || y >= (float)ph) return 0;
        finger.down = 1; finger.moved = 0;
        finger.x = x; finger.y = finger.row_y = y;
        return 1;
    }
    if (!finger.down) return 0;
    const float rh = ROW_H * drawn.u;
    if (what == TOUCH_MOVE) {
        if (fabsf(y - finger.y) > rh * 0.5f) finger.moved = 1;
        while (finger.moved && y - finger.row_y >= rh) { finger.row_y += rh; scrolled--; }
        while (finger.moved && y - finger.row_y <= -rh) { finger.row_y -= rh; scrolled++; }
        return 1;
    }
    finger.down = 0;
    if (!finger.moved) { tap_x = x; tap_y = y; tap_from_y = finger.y; tapped = 1; }
    return 1;
}

float colo_settings_behind(float x0, float y0, float x1, float y1)
{
    int px, py, pw, ph;
    if (!open_ || x1 <= x0 || y1 <= y0 || !GXPC_GamePanelAt(&px, &py, &pw, &ph)) return 0;
    const float w = fminf(x1, (float)(px + pw)) - fmaxf(x0, (float)px), h = fminf(y1, (float)(py + ph)) - fmaxf(y0, (float)py);
    return w > 0 && h > 0 ? w * h / ((x1 - x0) * (y1 - y0)) : 0;
}

static void turn_to(int p)
{
    if (p == page) return;
    page = p;
    note = NULL;
    keep_visible();
    dirty = 1;
}

static void scroll_rows(int by)
{
    const int most = row_count() - VISIBLE_ROWS, was = first[page];
    int to = was + by;
    if (to > most) to = most;
    if (to < 0) to = 0;
    if (to == was) return;
    first[page] = to;
    if (sel[page] < to) sel[page] = to;   /* the picked row stays in view */
    if (sel[page] >= to + VISIBLE_ROWS) sel[page] = to + VISIBLE_ROWS - 1;
    note = NULL;
    dirty = 1;
}

/* a tap on the picture; 1: it was Back */
static int tap(float x, float y, float from_y)
{
    const float u = drawn.u, top = ROWS_TOP * u, rh = ROW_H * u, right = (float)drawn.w - 36 * u;
    if (from_y < 140 * u) {
        for (int p = 0; p < COLO_SETTINGS_PAGES; p++)
            if (y >= 72 * u && x >= drawn.tab[p][0] - 3 * u && x < drawn.tab[p][1] + 3 * u) turn_to(p);
        return 0;
    }
    if (from_y >= (float)drawn.h - 60 * u) return x >= drawn.back[0] && x < drawn.back[1];
    if (from_y < top) { scroll_rows(-1); return 0; }
    const int at = (int)((from_y - top) / rh);
    if (at >= VISIBLE_ROWS) { if (at == VISIBLE_ROWS) scroll_rows(1); return 0; }
    const int i = first[page] + at;
    const ColoSettingRow* r = i < row_count() ? colo_settings_row(page, i) : NULL;
    if (!r) return 0;
    if (sel[page] != i) { sel[page] = i; note = NULL; dirty = 1; }
    /* its right side changes it; a switch, all of it; the name of another only picks it, for its hint */
    if (r->kind == COLO_ROW_SWITCH && r->s->count() == 2) change(1, 1);
    else if (r->kind == COLO_ROW_ACTION) { if (x >= right - 180 * u) trigger_action(); }
    else if (r->kind == COLO_ROW_SLIDER) {
        const float x0 = right - 250 * u, x1 = right - 60 * u, t = clamp01((x - x0) / (x1 - x0));
        if (x >= x0 - 16 * u) change((int)lroundf(t * (float)(r->s->count() - 1)) - r->s->get(), 0);
    } else if (x >= right - 262 * u) change(x < right - 125 * u ? -1 : 1, 0);
    return 0;
}

int colo_settings_pad(u16 buttons, int sx, int sy)
{
    return colo_settings_pad_ex(buttons, sx, sy, 0);
}

int colo_settings_pad_ex(u16 buttons, int sx, int sy, int select_held)
{
    static long open_at = -2;
    if (open_at == -2) open_at = getenv("COLO_SETTINGS_OPEN_AT") ? atol(getenv("COLO_SETTINGS_OPEN_AT")) : -1;
    const u32 now = VIGetRetraceCount();
    if (open_at >= 0 && now >= (u32)open_at) { open_at = -1; colo_settings_open(); }
    u16 held = buttons;
    if (sx <= -STICK) held |= B_LEFT;
    if (sx >= STICK) held |= B_RIGHT;
    if (sy >= STICK) held |= B_UP;
    if (sy <= -STICK) held |= B_DOWN;
    held &= B_LEFT | B_RIGHT | B_UP | B_DOWN | B_L | B_R | B_A | B_B | B_START | B_X | B_Y | B_Z;
    if (!open_) {
        if (draining) {
            if (!held && !select_held) draining = 0;
            return 1;
        }
        if (pause_menu && !colo_online_enabled()) {
            const int trig = select_held || (held & B_Z) != 0;
            if (trig && !shortcut_was) {
                shortcut_was = 1;
                colo_settings_open_page(COLO_SETTINGS_COOP);
                return 1;
            }
            shortcut_was = trig;
            int pw = 0, ph = 0;
            GXPC_GamePanelSize(&pw, &ph);
            if (pw > 0 && ph > 0) {
                const u32 sig = pause_shortcut_sig(pw, ph);
                if (!shortcut_shown || sig != shortcut_sig) {
                    shortcut_sig = sig;
                    draw_pause_shortcut(pw, ph);
                }
            }
        } else {
            shortcut_was = 0;
            hide_pause_shortcut();
        }
        return 0;
    }
    if (fresh_open) {   /* the A, START or SELECT that opened it, until let go */
        if (held || select_held) held = 0, last_held = 0;
        else fresh_open = 0;
    }
    const u16 pressed = held & ~last_held;
    const u16 dirs = held & (B_LEFT | B_RIGHT | B_UP | B_DOWN);
    u16 act = pressed;
    if (dirs && (dirs & ~last_held) == 0 && (s32)(now - repeat_at) >= 0) {
        const ColoSettingRow* r = colo_settings_row(page, sel[page]);
        act |= dirs;
        repeat_at = now + ((dirs & (B_LEFT | B_RIGHT)) && r && r->kind == COLO_ROW_SLIDER ? SLIDER_EVERY : REPEAT_EVERY);
    } else if (pressed & dirs) {
        repeat_at = now + REPEAT_DELAY;
    }
    last_held = held;
    if (fresh_open) act = 0;

    const int n = row_count();
    if (act & (B_B | B_START)) { close_screen(); return 1; }
    if (act & (B_L | B_R)) {
        page = (page + ((act & B_R) ? 1 : COLO_SETTINGS_PAGES - 1)) % COLO_SETTINGS_PAGES;
        note = NULL;
        keep_visible();
        dirty = 1;
    } else if (n) {
        if (act & B_UP) { sel[page] = (sel[page] + n - 1) % n; note = NULL; dirty = 1; }
        else if (act & B_DOWN) { sel[page] = (sel[page] + 1) % n; note = NULL; dirty = 1; }
        else if (act & B_LEFT) change(-1, 0);
        else if (act & B_RIGHT) change(1, 0);
        else if (act & B_A) {
            const ColoSettingRow* r = colo_settings_row(page, sel[page]);
            if (r && r->kind == COLO_ROW_ACTION) trigger_action();
            else if (r && r->kind != COLO_ROW_SLIDER) change(1, 1);
        }
        keep_visible();
    }
    if (scrolled) { const int by = scrolled; scrolled = 0; scroll_rows(by); }
    if (tapped) {
        tapped = 0;
        if (!fresh_open && tap(tap_x, tap_y, tap_from_y)) { close_screen(); return 1; }
    }
    if (note && (s32)(now - note_until) >= 0) { note = NULL; dirty = 1; }

    int pw = 0, ph = 0;
    GXPC_GamePanelSize(&pw, &ph);
    if (pw <= 0 || ph <= 0) return 1;   /* no window: nothing to show */
    if (dirty || now - signature_at >= 15) {
        const u32 sig = state_signature(pw, ph);
        signature_at = now;
        if (sig != signature) { signature = sig; dirty = 1; keep_visible(); }
    }
    if (dirty) { dirty = 0; draw(pw, ph); }
    return 1;
}
