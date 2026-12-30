/* Save slots, for Colosseum and XD alike: a game keeps more than one save, each on a memory card of its own (host/card.c:
 * slot 1 is card-a, as always, slot N card-a-N), and the title chooses which.
 *
 * - New Game asks where the new game goes: on a new save of its own (the slot in use if it has no save yet, otherwise a
 *   new slot), or over one of the saves there are. The game then asks, as always, whether to start a new game (and that
 *   the save there will be overwritten, when there is one).
 * - Continue lists the saves, the one in use first chosen, and the game goes on with the one picked: its own Continue
 *   screen (play time, Shadow Pokemon) shows it and asks to go on.
 * With only one save there is nothing to choose: Continue goes on as the game always did. New Game still asks, as a new
 * save can be made beside it.
 *
 * An auto save (host/autosave.c) newer than its slot's own save is in Continue's list too, as a row of its own.
 *
 * A save picked that isn't the one the game loaded at the title is loaded as the title loads one, with the memory card
 * task that reads the card when START is pressed (1), after the card in use has changed: the game then has that save,
 * and the card it is on, as if it had started with it. The slot in use is remembered for the next time (card-slot), and
 * the launcher's Saves tab shows and changes it too.
 *
 * The list shows what the launcher wrote of each save (save-info.txt: the trainer and the party) and when it was saved.
 *
 * It is the port's own screen (host/panelkit.h, GXPC_GamePanel), as the Settings screen's, worked with controller 1 as the
 * game sees it: up and down pick, A chooses, B goes back. The title's thread waits for it meanwhile.
 *
 * Not asked: in online co-op's joining game (its own card), with COLO_NOCARD, or with COLO_SAVE_SLOTS=0 (the game's own
 * title, one save). Without a window (SMS_HEADLESS) it works and logs, and shows nothing.
 *
 * COLO_SAVES_PICK=ROW,ROW,... (a test aid): each list, in turn, takes that row by itself after a moment (b: goes back). */
#include "panelkit.h"
#include "saveslots.h"
#include <stdlib.h>
#include <time.h>

extern u32 VIGetRetraceCount(void);
void GXPC_GamePanel(const u8* rgba, int width, int height, u32 dim);
void GXPC_GamePanelSize(int* w, int* h);
void GXPC_GamePanelTop(int y);
void GXPC_GamePanelLeft(int x);

enum { B_LEFT = 0x0001, B_RIGHT = 0x0002, B_DOWN = 0x0004, B_UP = 0x0008, B_A = 0x0100, B_B = 0x0200, B_START = 0x1000 };
enum { STICK = 55, REPEAT_DELAY = 21, REPEAT_EVERY = 5, LOCK = 12 };
/* with the touch controls it is on a phone: fewer rows, larger, and narrow enough to be between the controls */
extern int colo_touch_on(void);
#define VISIBLE (colo_touch_on() ? 4 : 5)
enum { MODE_NEW, MODE_CONTINUE };

static int open_, draining, fresh, dirty, mode, sel, first, chosen;
static u16 last_held;
static u32 repeat_at, opened_at;
static u32 drawn_w, drawn_h;
static PanelFinger finger;
static float drawn_u = 1, back_x;   /* its scale and where "Back" starts, as last drawn */
static int armed;                   /* the save a tap picked, that the next would write over */
enum { LIST_Y = 112, ROW_H = 74 };

/* the rows: in New Game, row 0 is a new save (slot `fresh_slot`) */
static ColoCardSlot rows[COLO_CARD_SLOTS_MAX + 1];
static int nrows, current, fresh_slot, new_row;
static int is_new(int i) { return new_row && i == 0; }

static int enabled(void)
{
    extern int colo_netcoop_guest(void);
    const char* e = getenv("COLO_SAVE_SLOTS");
    return !(e && e[0] == '0') && !getenv("COLO_NOCARD") && !colo_netcoop_guest();
}

/* ---- the game's part ---- */

static void yield_frame(void)
{
#if COLO_XD
    extern void GSthreadSwitch(void);
    GSthreadSwitch();
#else
    extern void _threadSwitch(void);
    _threadSwitch();
#endif
}

/* 0 the cursor moves, 1 chosen, 2 back */
static void sound(int which)
{
#if COLO_XD
    extern void GSsndPlayNow(u16 sound);
    static const u16 ids[3] = {0x10, 0x11, 0x12};
    GSsndPlayNow(ids[which]);
#else
    extern void soundStartSE(u32 id);
    static const u32 ids[3] = {0x23, 0x24, 0x25};
    soundStartSE(ids[which]);
#endif
}

/* The card in use is now slot n, and the save on it is loaded as the title loads one when START is pressed (memory card
 * task 1). A slot without a save isn't read: the game would offer to make its save file there and then (a file with no
 * game in it, which a player going back would leave behind). The game has an empty save instead, as the title gives it
 * when the card has none, and makes the file with the new game's first save (task 9, as for a card it found empty). The
 * card's serial number, which a save is checked against, is the same on every slot (host/card.c). */
static void load_slot(int n, int has_save, const char* autosave)
{
    if (colo_card_use_slot(n)) return;
    if (autosave) colo_card_want_auto(autosave);
#if COLO_XD
    extern s32 memcardTaskCall(s32 kind, s32 type, s32 arg);
    extern void savedataCreate(u32 save, u32 name);
    const s32 status = has_save ? memcardTaskCall(1, 2, 0) : 0;
#else
    extern s32 fn_801D0748(s32 kind, s32 work, s32 chan);
    extern void savedataCreate(u32 save, const void* name);
    const s32 status = has_save ? fn_801D0748(1, 2, 0) : 0;
#endif
    if (status != 3) savedataCreate(0, 0);
    colo_log("saves: slot %d %s (memory card task 1: %d)\n", n, has_save ? "loaded" : "in use, no save on it", (int)status);
}

/* ---- drawing ---- */

static const Rgba C_PANEL_TOP = {24, 33, 48, 246}, C_PANEL_BOTTOM = {12, 17, 26, 246}, C_BORDER = {62, 80, 108, 255};
static const Rgba C_TITLE = {242, 246, 252, 255}, C_TEXT = {226, 233, 243, 255}, C_DIM = {138, 152, 174, 255};
static const Rgba C_HINT = {166, 180, 202, 255}, C_LINE = {48, 61, 82, 255}, C_ACCENT = {66, 142, 255, 255};
static const Rgba C_ROW = {66, 142, 255, 52}, C_ROW_EDGE = {66, 142, 255, 150}, C_NEW = {68, 214, 148, 255};
static const Rgba C_WARN = {255, 198, 92, 255}, C_BADGE = {54, 66, 88, 255}, C_BADGE_A = {40, 168, 96, 255};
static const Rgba C_BADGE_B = {214, 66, 66, 255}, C_WHITE = {255, 255, 255, 255}, C_ARROW = {170, 190, 220, 255};
#define DIM_COLOUR 0x050A12B8u

static u8* pixels;
static size_t pixels_cap;
static Canvas canvas(int w, int h)
{
    const size_t need = (size_t)w * h * 4;
    if (need > pixels_cap) { free(pixels); pixels = (u8*)malloc(need); pixels_cap = pixels ? need : 0; }
    if (pixels) memset(pixels, 0, need);
    return (Canvas){pixels, w, h};
}

static void when(char* out, size_t n, long long t)
{
    time_t tt = (time_t)t;
    struct tm* tm = t > 0 ? localtime(&tt) : NULL;
    if (!tm) { out[0] = 0; return; }
    char day[32];
    const time_t today = time(NULL);
    const int year = tm->tm_year, yday = tm->tm_yday, hour = tm->tm_hour, minute = tm->tm_min;
    strftime(day, sizeof day, "%b %d, %Y", tm);
    if (day[4] == '0') memmove(day + 4, day + 5, strlen(day + 4));   /* Dec 1, not Dec 01 */
    struct tm* t0 = localtime(&today);
    if (t0 && t0->tm_year == year && t0->tm_yday == yday) snprintf(day, sizeof day, "Today");
    else if (t0 && t0->tm_year == year && t0->tm_yday == yday + 1) snprintf(day, sizeof day, "Yesterday");
    snprintf(out, n, "%s, %d:%02d %s", day, hour % 12 ? hour % 12 : 12, minute, hour < 12 ? "am" : "pm");
}

/* text cut to fit width, with an ellipsis */
static void fit(char* s, size_t n, float size, float width)
{
    if (text_width(s, size) <= width) return;
    size_t len = strlen(s);
    while (len > 0) {
        do len--; while (len > 0 && ((u8)s[len] & 0xC0) == 0x80);   /* (whole UTF-8 characters) */
        char t[256];
        snprintf(t, sizeof t, "%.*s\xE2\x80\xA6", (int)len, s);
        if (text_width(t, size) <= width || !len) { snprintf(s, n, "%s", t); return; }
    }
}

static void badge(Canvas* c, float x, float y, float u, const char* label, Rgba bg, Rgba fg)
{
    const float w = text_width(label, 11 * u) + 14 * u;
    round_rect(c, x, y, x + w, y + 20 * u, 10 * u, bg, NULL);
    text(c, x + w / 2, y + 14.5f * u, 11 * u, fg, 1, label);
}

/* the A / B keys at the foot, as round badges */
static float key_hint(Canvas* c, float x, float base, float u, const char* key, Rgba bg, const char* label)
{
    const float r = 11 * u;
    round_rect(c, x, base - 15 * u, x + 2 * r, base - 15 * u + 2 * r, r, bg, NULL);
    text(c, x + r, base + 0.5f * u, 12 * u, C_WHITE, 1, key);
    text(c, x + 2 * r + 7 * u, base, 14 * u, C_HINT, 0, label);
    return x + 2 * r + 7 * u + text_width(label, 14 * u) + 22 * u;
}

static void row_text(const ColoCardSlot* s, int i, char* title, size_t tn, char* sub, size_t sn)
{
    if (is_new(i)) {
        snprintf(title, tn, "New save");
        snprintf(sub, sn, "%s", "Start a new game on a save of its own. Your other saves stay as they are.");
        return;
    }
    if (s->is_auto) {
        char place[64];
        int start = 1;   /* "PYRITE TOWN" as a name is written */
        for (size_t k = 0; ; k++) {
            const char c = s->autosave.place[k];
            place[k] = !start && c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
            start = c == ' ' || c == '-' || c == '.';
            if (!c) break;
        }
        snprintf(title, tn, "Auto save");
        const unsigned h = s->autosave.played / 3600, m = s->autosave.played / 60 % 60;
        char played[32];
        if (h) snprintf(played, sizeof played, "%u h %u min", h, m); else snprintf(played, sizeof played, "%u min", m);
        snprintf(sub, sn, "%s%s%s%s%s", s->autosave.trainer, s->autosave.trainer[0] ? " \xC2\xB7 " : "", place, place[0] ? " \xC2\xB7 " : "", played);
        return;
    }
    if (s->trainer[0]) snprintf(title, tn, "%s", s->trainer);
    else snprintf(title, tn, "Save %d", s->n);
    if (s->detail[0]) snprintf(sub, sn, "%s", s->detail);
    else snprintf(sub, sn, "%s", s->has_save ? "A saved game" : "No save yet");
}

static void draw(int pw, int ph)
{
    const int phone = colo_touch_on();
    const float u = phone ? fminf(ph / 510.0f, pw < ph * 1.5f ? pw / 630.0f : pw / 1060.0f) : fminf(ph / 720.0f, pw / 1100.0f);
    const float W = (phone ? 600 : 760) * u, row_h = ROW_H * u, pad = 30 * u;
    const int shown = nrows < VISIBLE ? nrows : VISIBLE;
    drawn_u = u;
    const float list_y = LIST_Y * u, H = list_y + shown * row_h + (nrows > VISIBLE ? 10 * u : 0) + 70 * u;
    Canvas c = canvas((int)ceilf(W), (int)ceilf(H));
    if (!c.px) return;
    round_rect(&c, 0, 0, W, H, 20 * u, C_BORDER, NULL);
    round_rect(&c, 1.5f * u, 1.5f * u, W - 1.5f * u, H - 1.5f * u, 19 * u, C_PANEL_TOP, &C_PANEL_BOTTOM);
    text(&c, pad, 44 * u, 13 * u, C_ACCENT, 0, mode == MODE_NEW ? "NEW GAME" : "CONTINUE");
    text(&c, pad, 78 * u, 26 * u, C_TITLE, 0, mode == MODE_NEW ? "Where should the new game be saved?" : "Which save do you want to play?");
    rect(&c, pad, list_y - 12 * u, W - pad, list_y - 11 * u, C_LINE);
    for (int k = 0; k < shown; k++) {
        const int i = first + k;
        const ColoCardSlot* s = &rows[i];
        const float y = list_y + k * row_h, x0 = pad - 10 * u, x1 = W - pad + 10 * u;
        const int new_save = is_new(i);
        if (i == sel) {
            round_rect(&c, x0, y + 3 * u, x1, y + row_h - 3 * u, 12 * u, C_ROW_EDGE, NULL);
            round_rect(&c, x0 + 1.5f * u, y + 4.5f * u, x1 - 1.5f * u, y + row_h - 4.5f * u, 11 * u, C_PANEL_BOTTOM, NULL);
            round_rect(&c, x0 + 1.5f * u, y + 4.5f * u, x1 - 1.5f * u, y + row_h - 4.5f * u, 11 * u, C_ROW, NULL);
        }
        char title[96], sub[200], right[64], stamp[48];
        row_text(s, i, title, sizeof title, sub, sizeof sub);
        /* the right-hand side: when it was saved, and which slot */
        if (new_save) snprintf(right, sizeof right, "Save %d", s->n);
        else { when(stamp, sizeof stamp, s->saved); snprintf(right, sizeof right, "%s", s->has_save ? stamp : ""); }
        const float rw = text_width(right, 14 * u);
        text(&c, W - pad, y + 31 * u, 14 * u, C_DIM, 2, right);
        char slot_label[24];
        snprintf(slot_label, sizeof slot_label, "Save %d", s->n);
        if (!new_save) text(&c, W - pad, y + 54 * u, 12 * u, C_DIM, 2, slot_label);
        /* the left: a mark, the name and what's in it */
        const float tx = pad + 36 * u;
        if (new_save) {
            round_rect(&c, pad, y + 21 * u, pad + 24 * u, y + 45 * u, 12 * u, C_NEW, NULL);
            rect(&c, pad + 11 * u, y + 26 * u, pad + 13 * u, y + 40 * u, C_PANEL_BOTTOM);
            rect(&c, pad + 5 * u, y + 32 * u, pad + 19 * u, y + 34 * u, C_PANEL_BOTTOM);
        } else {
            round_rect(&c, pad, y + 21 * u, pad + 24 * u, y + 45 * u, 6 * u, s->n == current ? C_ACCENT : C_BADGE, NULL);
            char num[8]; snprintf(num, sizeof num, "%d", s->n);
            text(&c, pad + 12 * u, y + 38 * u, 13 * u, C_WHITE, 1, num);
        }
        float title_w = W - pad - rw - 24 * u - tx;
        float badge_w = 0;
        const char* tag = NULL; Rgba tag_bg = C_BADGE, tag_fg = C_TEXT;
        if (!new_save && s->n == current && !s->is_auto) tag = mode == MODE_NEW ? "IN USE" : s->has_auto ? "YOUR SAVE" : "LAST PLAYED";
        if (mode == MODE_NEW && !new_save && i == sel) { tag = "OVERWRITE"; tag_bg = (Rgba){92, 64, 22, 255}; tag_fg = C_WARN; }
        if (tag) { badge_w = text_width(tag, 11 * u) + 24 * u; title_w -= badge_w; }
        fit(title, sizeof title, 21 * u, title_w);
        text(&c, tx, y + 34 * u, 21 * u, new_save ? C_NEW : C_TITLE, 0, title);
        if (tag) badge(&c, tx + text_width(title, 21 * u) + 10 * u, y + 17 * u, u, tag, tag_bg, tag_fg);
        fit(sub, sizeof sub, 14 * u, W - pad - 90 * u - tx);
        text(&c, tx, y + 56 * u, 14 * u, C_DIM, 0, sub);
        if (k < shown - 1 && i != sel && i + 1 != sel) rect(&c, tx, y + row_h - 0.5f * u, W - pad, y + row_h + 0.5f * u, C_LINE);
    }
    if (nrows > VISIBLE) {
        if (first > 0) arrow(&c, W / 2, list_y - 4 * u, 7 * u, 0, C_ARROW);
        if (first + VISIBLE < nrows) arrow(&c, W / 2, list_y + shown * row_h + 4 * u, 7 * u, 1, C_ARROW);
    }
    const float fy = H - 26 * u;
    rect(&c, pad, fy - 30 * u, W - pad, fy - 29 * u, C_LINE);
    float x = pad;
    const char* a_label = mode == MODE_CONTINUE ? "Play this save" : is_new(sel) ? "Start a new save" : "Start over on this save";
    x = key_hint(&c, x, fy, u, "A", C_BADGE_A, a_label);
    back_x = x - 11 * u;
    key_hint(&c, x, fy, u, "B", C_BADGE_B, "Back");
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_GamePanel(c.px, c.w, c.h, DIM_COLOUR);
}

static void hide(void)
{
    GXPC_GamePanel(NULL, 0, 0, 0);
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
}

static void keep_visible(void)
{
    if (sel < first) first = sel;
    if (sel >= first + VISIBLE) first = sel - VISIBLE + 1;
    if (first < 0) first = 0;
}

/* COLO_SAVES_PICK's row for the list open now: -2 none, -1 back */
static int asked;
static int test_pick(void)
{
    const char* e = getenv("COLO_SAVES_PICK");
    if (!e) return -2;
    for (int i = 1; i < asked && e; i++) { e = strchr(e, ','); if (e) e++; }
    if (!e || !*e) return -2;
    return *e == 'b' ? -1 : atoi(e);
}

int colo_saves_is_open(void) { return open_; }
int colo_saves_finger(int what, float x, float y) { return panel_finger(&finger, open_, what, x, y, ROW_H * drawn_u); }

/* a tap takes the row it is on, but a save that a new game would be written over is only picked by the first one */
static u16 tap(void)
{
    const int by = finger.by, most = nrows > VISIBLE ? nrows - VISIBLE : 0;
    if (by) {
        finger.by = 0;
        first += by;
        if (first > most) first = most;
        if (first < 0) first = 0;
        if (sel < first) sel = first;
        if (sel >= first + VISIBLE) sel = first + VISIBLE - 1;
        dirty = 1;
    }
    if (!finger.tapped) return 0;
    finger.tapped = 0;
    const float y = finger.tap_y / drawn_u - LIST_Y;
    const int shown = nrows < VISIBLE ? nrows : VISIBLE, k = (int)floorf(y / ROW_H);
    if (y >= shown * ROW_H + 24) return finger.tap_x > back_x ? B_B : B_A;   /* what is said under the list */
    if (k < 0 || k >= shown) return 0;
    sel = first + k;
    dirty = 1;
    if (mode == MODE_NEW && !is_new(sel) && armed != sel) { armed = sel; sound(0); return 0; }
    return B_A;
}

/* PADRead, controller 1 (host/pad.cpp): 1 while the list has the controller (the game sees it idle) */
int colo_saves_pad(u16 buttons, int sx, int sy)
{
    if (!open_) {
        if (!draining) return 0;
        if (!(buttons & (B_A | B_B | B_START | B_UP | B_DOWN))) draining = 0;
        return 1;
    }
    const u32 now = VIGetRetraceCount();
    u16 held = buttons;
    if (sy >= STICK) held |= B_UP;
    if (sy <= -STICK) held |= B_DOWN;
    held &= B_UP | B_DOWN | B_A | B_B | B_START;
    if (fresh) { if (held) held = 0, last_held = 0; else fresh = 0; }   /* the A that chose New Game or Continue */
    const u16 pressed = (now - opened_at < LOCK || fresh) ? 0 : held & ~last_held;
    const u16 dirs = held & (B_UP | B_DOWN);
    u16 act = pressed;
    if (dirs && (dirs & ~last_held) == 0 && (s32)(now - repeat_at) >= 0) { act |= dirs; repeat_at = now + REPEAT_EVERY; }
    else if (pressed & dirs) repeat_at = now + REPEAT_DELAY;
    last_held = held;
    if (fresh) act = 0;
    if (now - opened_at >= LOCK) act |= tap();
    const int test = test_pick();
    if (test != -2 && now - opened_at >= LOCK + 60) { if (test >= 0 && test < nrows) { sel = test; act = B_A; } else act = B_B; }
    if (act & B_UP && nrows > 1) { sel = (sel + nrows - 1) % nrows; keep_visible(); dirty = 1; sound(0); }
    else if (act & B_DOWN && nrows > 1) { sel = (sel + 1) % nrows; keep_visible(); dirty = 1; sound(0); }
    else if (act & (B_A | B_B)) {
        chosen = act & B_A ? sel : -1;
        sound(act & B_A ? 1 : 2);
        open_ = 0;
        draining = 1;
        hide();
        return 1;
    }
    int pw = 0, ph = 0;
    GXPC_GamePanelSize(&pw, &ph);
    if (pw <= 0 || ph <= 0) return 1;   /* no window: nothing to show */
    if ((u32)pw != drawn_w || (u32)ph != drawn_h) { drawn_w = (u32)pw; drawn_h = (u32)ph; dirty = 1; }
    if (dirty) { dirty = 0; draw(pw, ph); }
    return 1;
}

/* the list, until the player picks a row (its index) or goes back (-1) */
static int ask(int m, int start)
{
    mode = m;
    sel = start;
    first = 0;
    keep_visible();
    chosen = -1;
    fresh = 1;
    finger = (PanelFinger){0};
    armed = -1;
    dirty = 1;
    drawn_w = drawn_h = 0;
    last_held = 0;
    opened_at = VIGetRetraceCount();
    asked++;
    for (int i = 0; i < nrows; i++)
        colo_log("saves: %s row %d: slot %d%s%s%s, %s%s%s\n", m == MODE_NEW ? "new game" : "continue", i, rows[i].n,
                 rows[i].n == current ? " (in use)" : "", is_new(i) ? " new save" : "", rows[i].is_auto ? " auto save" : "",
                 rows[i].has_save ? "saved" : "empty", rows[i].trainer[0] ? ": " : "", rows[i].trainer);
    open_ = 1;
    while (open_ && !colo_quit) yield_frame();
    if (open_) { open_ = 0; hide(); }
    colo_log("saves: %s: %s %d\n", m == MODE_NEW ? "new game" : "continue", chosen < 0 ? "back" : "row", chosen);
    return chosen;
}

/* The save in use is a game, not only a save file: the title's card read offers to make the file on a card without one,
 * and a file made so holds no game until the first save (the save's count, status 4, is 0: the game's Continue says
 * there is no save, and its New Game doesn't warn of one). The card in use's is the one the game has loaded. */
static int game_loaded(void)
{
    extern u32 gamedatasaveGetStatus(void* save, s32 kind);
    return gamedatasaveGetStatus(0, 4) != 0;
}

/* the saves there are, newest first (the card in use's only if it holds a game) */
static int by_newest(const void* a, const void* b)
{
    const ColoCardSlot *x = (const ColoCardSlot*)a, *y = (const ColoCardSlot*)b;
    if (x->saved != y->saved) return x->saved < y->saved ? 1 : -1;
    return x->n - y->n;
}
static ColoCardSlot all_slots[COLO_CARD_SLOTS_MAX], saves_found[COLO_CARD_SLOTS_MAX];   /* (not on the game thread's stack) */
static int slots_found;
static int list_saves(ColoCardSlot* out)
{
    ColoCardSlot* all = all_slots;
    const int n = slots_found = colo_card_slots(all, COLO_CARD_SLOTS_MAX);
    int count = 0;
    const int loaded = game_loaded();
    for (int i = 0; i < n; i++)
        if (all[i].has_save && (all[i].n != current ? !all[i].never_saved : loaded)) out[count++] = all[i];
    qsort(out, (size_t)count, sizeof *out, by_newest);
    return count;
}

/* The title's New Game (patches/series/680-save-slots.patch, patches/series-xd/680-xd-save-slots.patch), before the game
 * asks whether to start a new game: 0 to go on (the card in use is where it will be saved), -1 when the player went back. */
int colo_saves_new_game(void)
{
    if (!enabled()) return 0;
    current = colo_card_slot();
    ColoCardSlot* saves = saves_found;
    const int count = list_saves(saves);
    const int damaged = colo_card_damaged();   /* (perhaps not for good: it isn't written over without being asked) */
    int autos = 0;   /* the card in use has auto saves and no save: they couldn't be made one (a full disk), and are kept apart from a new game's */
    for (int i = 0; i < slots_found; i++) autos |= all_slots[i].n == current && all_slots[i].has_auto && !all_slots[i].has_save;
    if (!count) {   /* no save anywhere: the new game goes on the card in use */
        const int to = damaged || autos ? colo_card_free_slot() : 0;
        if (to) { load_slot(to, 0, NULL); colo_log("saves: slot %d has a save that isn't loaded: the new game goes on slot %d\n", current, to); }
        return 0;
    }
    int current_saved = 0;
    for (int i = 0; i < count; i++) current_saved |= saves[i].n == current;
    fresh_slot = current_saved || damaged || autos ? colo_card_free_slot() : current;
    nrows = 0;
    new_row = fresh_slot != 0;   /* (99 saves: only overwriting is left) */
    if (new_row) { memset(&rows[0], 0, sizeof rows[0]); rows[0].n = fresh_slot; nrows = 1; }
    for (int i = 0; i < count; i++) rows[nrows++] = saves[i];
    const int pick = ask(MODE_NEW, 0);
    if (pick < 0) return -1;
    const int to = rows[pick].n;
    if (to != current) load_slot(to, rows[pick].has_save, NULL);
    colo_log("saves: the new game goes on slot %d%s\n", to, rows[pick].has_save ? ", over its save" : "");
    return 0;
}

/* The title's Continue, before the game looks for its save: 0 to go on with the card in use's save, -1 when the player
 * went back. */
int colo_saves_continue(void)
{
    if (!enabled()) return 0;
    current = colo_card_slot();
    int count = list_saves(rows);
    const int own = count;
    for (int i = 0; i < slots_found && count < COLO_CARD_SLOTS_MAX; i++) {
        if (!all_slots[i].has_auto) continue;
        int newer = 1;   /* (and one beside a save the game can't read is there too) */
        for (int k = 0; k < own; k++) if (rows[k].n == all_slots[i].n && rows[k].saved >= all_slots[i].autosave.saved) newer = 0;
        if (!newer) continue;
        rows[count] = all_slots[i];
        rows[count].is_auto = 1;
        rows[count++].saved = all_slots[i].autosave.saved;
    }
    qsort(rows, (size_t)count, sizeof *rows, by_newest);
    const int other = colo_card_playing_auto();             /* (one was chosen before, and the player came back here) */
    if (!count) return 0;                                   /* the game says there is no save */
    if (count == 1 && rows[0].n == current && !rows[0].is_auto && !other) return 0;   /* one save, the one loaded: as the game always did */
    nrows = count;
    new_row = 0;
    int start = 0;
    for (int i = count - 1; i >= 0; i--) if (rows[i].n == current) start = i;   /* the newest of the slot in use */
    const int pick = ask(MODE_CONTINUE, start);
    if (pick < 0) return -1;
    if (rows[pick].n != current || rows[pick].is_auto || other) load_slot(rows[pick].n, 1, rows[pick].is_auto ? rows[pick].autosave.id : NULL);
    return 0;
}
