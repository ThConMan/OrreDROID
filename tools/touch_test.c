/* Plays touches on the touch controls without the game, checks what the pad gets, and draws pictures of them.
 *   gcc -std=gnu11 -I host -DCOLO_IOS=0 tools/touch_test.c -x none ... (tools/touch_test.sh) */
#define COLO_PHONE_TEST
#include "../host/touch.c"
#include <stdarg.h>

static int tw = 2556, th = 1179;   /* an iPhone 15's */
static struct { u8* px; int w, h, x, y; } panels[SLOTS];
static int uploads, failed;

void colo_log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
void GXPC_WindowSize(int* w, int* h) { *w = tw; *h = th; }
static Area shown_at;   /* where the game's picture is now */
static int shown_set;
void GXPC_SetPictureArea(const float fit[4], const float area[4], int w, int h)
{
    (void)fit;
    shown_set = area != NULL;
    shown_at = area ? (Area){area[0], area[1], area[2], area[3]} : (Area){0, 0, (float)tw, (float)th};
    if (area && (w != tw || h != th)) { failed++; printf("FAILED: an area for another window\n"); }
}
void GXPC_TouchPanel(int slot, const u8* rgba, int w, int h, int x, int y)
{
    panels[slot].x = x; panels[slot].y = y;
    if (w <= 0) { panels[slot].w = 0; return; }
    if (!rgba) return;
    uploads++;
    panels[slot].px = realloc(panels[slot].px, (size_t)w * (size_t)h * 4);
    memcpy(panels[slot].px, rgba, (size_t)w * (size_t)h * 4);
    panels[slot].w = w; panels[slot].h = h;
}

/* a game at 60 frames a second with a slow one now and then, on a warm phone */
static float test_fps = 59.8f;
int colo_fps(void) { return 60; }
static int menu_up, online_now, settings_at = -1;   /* the warp menu, an online battle, and the settings page asked for */
static char keys_sent[64];
void colo_settings_open_page(int page) { settings_at = page; }
int colo_settings_is_open(void) { return 0; }
int colo_settings_finger(int what, float x, float y) { (void)what; (void)x; (void)y; return 0; }
float colo_settings_behind(float x0, float y0, float x1, float y1) { (void)x0; (void)y0; (void)x1; (void)y1; return 0; }
int GXPC_GameInputBlocked(void) { return menu_up; }
/* the warp menu, and the panels of the port's own that take taps */
static int warp_up, warp_how, warp_got[3], can_warp = 1, quit_up, saves_up, panel_got[2][3];
static int panel_x, panel_y, panel_w, panel_h;
int GXPC_WarpMenuOpen(void) { return warp_up; }
void GXPC_WarpMenuTouch(int how) { warp_how = how; }
int GXPC_WarpMenuFinger(int what, float x, float y) { (void)x; (void)y; if (what < 0 || !warp_up) return 0; warp_got[what]++; return 1; }
int port_warp_ready(void) { return can_warp; }
int GXPC_GamePanelAt(int* x, int* y, int* w, int* h) { *x = panel_x; *y = panel_y; *w = panel_w; *h = panel_h; return quit_up || saves_up; }
static int on_panel(int which, int up, int what, float x, float y)
{
    if (what < 0 || !up || x * (float)tw < (float)panel_x || y * (float)th < (float)panel_y || x * (float)tw >= (float)(panel_x + panel_w) || y * (float)th >= (float)(panel_y + panel_h)) return 0;
    panel_got[which][what]++;
    return 1;
}
int colo_quitmenu_is_open(void) { return quit_up; }
int colo_quitmenu_finger(int what, float x, float y) { return on_panel(0, quit_up, what, x, y); }
int colo_saves_is_open(void) { return saves_up; }
int colo_saves_finger(int what, float x, float y) { return on_panel(1, saves_up, what, x, y); }
int colo_online_enabled(void) { return online_now; }
static int quick_on;
void colo_quick_moves_turn_on(void) { quick_on = 1; }
void colo_touch_key(int key, int down, int again)
{
    const size_t n = strlen(keys_sent);
    if (n + 2 < sizeof keys_sent) snprintf(keys_sent + n, sizeof keys_sent - n, "%c%c", down ? again ? '*' : '+' : '-', "WUDAB"[key]);
}
static int pauses;
static int left;
void colo_autosave_leave(void) { left++; }
void colo_audio_pause(int on) { pauses += on ? 1 : 100; }
void GXPC_LiveStats(Live* out) { *out = (Live){test_fps, 16.7f, 34.2f, 6.3f, 2084, 960}; }
int GXPC_FrameTimes(float* ms, int most)
{
    for (int i = 0; i < most; i++) ms[i] = i == 50 ? 34.2f : i == 70 ? 25 : 16 + (float)(i * 7 % 5) * 0.4f;
    return most;
}
void colo_ios_phone(int out[4]) { out[0] = 87; out[1] = 1012; out[2] = 84; out[3] = 1; }

static void picture(const char* name)
{
    u8* out = malloc((size_t)tw * (size_t)th * 3);
    for (int y = 0; y < th; y++)
        for (int x = 0; x < tw; x++) { u8* p = out + (y * tw + x) * 3; p[0] = p[1] = p[2] = 0; if ((float)x < shown_at.x || (float)y < shown_at.y || (float)x >= shown_at.x + shown_at.w || (float)y >= shown_at.y + shown_at.h) continue; p[0] = (u8)(60 + 60 * y / th); p[1] = (u8)(90 + 50 * x / tw); p[2] = 110; }
    for (int s = 0; s < SLOTS; s++)
        for (int y = 0; y < panels[s].h && panels[s].w; y++)
            for (int x = 0; x < panels[s].w; x++) {
                const int ox = panels[s].x + x, oy = panels[s].y + y;
                if (ox < 0 || oy < 0 || ox >= tw || oy >= th) continue;
                const u8* q = panels[s].px + (y * panels[s].w + x) * 4;
                for (int i = 0; i < 3; i++) { u8* p = out + (oy * tw + ox) * 3 + i; *p = (u8)((q[i] * q[3] + *p * (255 - q[3])) / 255); }
            }
    FILE* f = fopen(name, "wb");
    if (!f) { printf("cannot write %s\n", name); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", tw, th);
    fwrite(out, 3, (size_t)tw * (size_t)th, f);
    fclose(f);
    free(out);
}

static TouchPad pad(void) { TouchPad t; colo_touch_read(&t, 0); return t; }
static void at(int what, int id, float px, float py) { colo_touch_finger(what, id, px / (float)tw, py / (float)th); }
static void on(int what, int id, int c, float dx, float dy) { at(what, id, mid_x(c) + dx * half_w(c), mid_y(c) + dy * half_h(c)); }
static void tap(int id, int c) { on(TOUCH_DOWN, id, c, 0, 0); on(TOUCH_UP, id, c, 0, 0); }
static void tool(int n)
{
    float bx, by, x, y, w, h;
    if (picking >= 0 && n < PRESSES && (n >= PLAIN) != hot_page) tool(OTHER_PAGE);
    if (picking < 0 && !tool_box(n, &x, &y, &w, &h)) {   /* a tool on another page, as the player gets to it */
        if (n == BACK) return;
        if (!more) tool(MORE);
        if (!tool_box(n, &x, &y, &w, &h)) tool(BACK);
        if (!tool_box(n, &x, &y, &w, &h)) chosen = NOTHING;   /* (a tap beside the controls) */
        if (!tool_box(n, &x, &y, &w, &h)) tool(MORE);
        if (!tool_box(n, &x, &y, &w, &h)) { failed++; printf("FAILED: tool %d isn't there\n", n); return; }
    }
    bar_box(&bx, &by); tool_box(n, &x, &y, &w, &h);
    at(TOUCH_DOWN, 50, bx + x + w / 2, by + y + h / 2);
    at(TOUCH_UP, 50, bx + x + w / 2, by + y + h / 2);
}
/* whether a tool is there for what is picked, on either page */
static int has(int n)
{
    float x, y, w, h;
    const int was = more;
    more = 0; int found = tool_box(n, &x, &y, &w, &h);
    more = 1; found |= tool_box(n, &x, &y, &w, &h);
    more = was;
    return found;
}
#define CHECK(x) do { if (!(x)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static void overlaps(const char* what)
{
    for (int a = 0; a < CONTROLS; a++) {
        if (!there(a)) continue;
        CHECK(mid_x(a) - half_w(a) >= -1 && mid_x(a) + half_w(a) <= (float)tw + 1);
        CHECK(mid_y(a) - half_h(a) >= -1 && mid_y(a) + half_h(a) <= (float)th + 1);
        for (int b = a + 1; b < CONTROLS; b++) {
            if (!there(b)) continue;
            const float dx = fabsf(mid_x(a) - mid_x(b)), dy = fabsf(mid_y(a) - mid_y(b));
            const int round = kinds[a].wide == 1 && kinds[b].wide == 1;
            const int hit = round ? hypotf(dx, dy) < half_w(a) + half_w(b) - 1 : dx < half_w(a) + half_w(b) - 1 && dy < half_h(a) + half_h(b) - 1;
            if (hit) { failed++; printf("FAILED: %s: %s and %s overlap\n", what, kinds[a].name, kinds[b].name); }
        }
    }
}

int main(int argc, char** argv)
{
    char name[512];
    const char* dir = argc > 1 ? argv[1] : ".";
    TouchPad t;

    /* each button alone, and let go */
    remove(layout_path());
    pad();
    overlaps("iPhone");
    static const struct { int c; u16 bit; } buttons[] = {{BUTTON_A, 0x100}, {BUTTON_B, 0x200}, {BUTTON_X, 0x400}, {BUTTON_Y, 0x800},
        {BUTTON_Z, 0x10}, {BUTTON_L, 0x40}, {BUTTON_R, 0x20}, {BUTTON_START, 0x1000}, {FAST, 0x8000}};
    for (int i = 0; i < 9; i++) {
        on(TOUCH_DOWN, 1, buttons[i].c, 0.3f, -0.3f);
        t = pad(); CHECK(t.buttons == buttons[i].bit); CHECK(t.active);
        CHECK(t.l == (buttons[i].c == BUTTON_L ? 255 : 0)); CHECK(t.r == (buttons[i].c == BUTTON_R ? 255 : 0));
        t = pad(); CHECK(t.buttons == buttons[i].bit);
        on(TOUCH_UP, 1, buttons[i].c, 0.3f, -0.3f);
        t = pad(); CHECK(t.buttons == 0 && !t.active && !t.l && !t.r);
    }
    /* a tap that starts and ends between two reads still counts, once */
    tap(1, BUTTON_A);
    t = pad(); CHECK(t.buttons == 0x100);
    t = pad(); CHECK(t.buttons == 0);
    /* the sticks: up is positive, the rim is 100, past it stays 100 */
    on(TOUCH_DOWN, 1, STICK, 0, 0);
    t = pad(); CHECK(t.sx == 0 && t.sy == 0);
    on(TOUCH_MOVE, 1, STICK, 0, -0.3f);
    t = pad(); CHECK(t.sx == 0 && t.sy == 50);
    on(TOUCH_MOVE, 1, STICK, 5, 0);
    t = pad(); CHECK(t.sx == 100 && t.sy == 0);
    /* several fingers at once */
    on(TOUCH_DOWN, 2, BUTTON_B, 0, 0);
    on(TOUCH_DOWN, 3, CSTICK, 0, 0);
    on(TOUCH_MOVE, 3, CSTICK, -2, 0);
    t = pad(); CHECK(t.sx == 100 && t.buttons == 0x200 && t.cx == -100 && t.cy == 0);
    snprintf(name, sizeof name, "%s/playing.ppm", dir); picture(name);
    on(TOUCH_UP, 1, STICK, 5, 0); on(TOUCH_UP, 2, BUTTON_B, 0, 0); on(TOUCH_UP, 3, CSTICK, 0, 0);
    t = pad(); CHECK(!t.sx && !t.cx && !t.buttons);
    /* the D-pad, eight ways */
    static const struct { float x, y; u16 want; } ways[] = {{-.7f, 0, 1}, {.7f, 0, 2}, {0, .7f, 4}, {0, -.7f, 8}, {.6f, -.6f, 10}, {-.6f, .6f, 5}, {0, 0, 0}};
    for (int i = 0; i < 7; i++) {
        on(TOUCH_DOWN, 1, DPAD, ways[i].x, ways[i].y);
        t = pad(); CHECK(t.buttons == ways[i].want);
        on(TOUCH_UP, 1, DPAD, 0, 0);
        pad();
    }
    /* a thumb rolled from B to A, off, and back */
    on(TOUCH_DOWN, 1, BUTTON_B, 0, 0); pad();
    on(TOUCH_MOVE, 1, BUTTON_A, 0, 0); pad();
    t = pad(); CHECK(t.buttons == 0x100);
    at(TOUCH_MOVE, 1, (float)tw / 2, (float)th / 2); pad();
    t = pad(); CHECK(t.buttons == 0);
    on(TOUCH_MOVE, 1, BUTTON_B, 0, 0);
    t = pad(); CHECK(t.buttons == 0x200);
    /* losing the window lets everything go */
    colo_touch_release();
    t = pad(); CHECK(t.buttons == 0);
    /* nothing is drawn again while nothing changes; a moving stick only moves its top */
    uploads = 0;
    for (int i = 0; i < 60; i++) pad();
    CHECK(uploads == 0);
    on(TOUCH_DOWN, 1, STICK, 0, 0);
    for (int i = 0; i < 60; i++) { on(TOUCH_MOVE, 1, STICK, (float)i / 100, 0); pad(); }
    CHECK(uploads == 0);
    on(TOUCH_UP, 1, STICK, 0, 0);
    /* a real controller puts them away; the touch that brings them back presses nothing */
    colo_touch_read(&t, 1);
    CHECK(!panels[STICK].w && !panels[SLOT_KNOB].w);
    on(TOUCH_DOWN, 1, BUTTON_A, 0, 0);
    t = pad(); CHECK(t.buttons == 0 && panels[STICK].w);
    on(TOUCH_UP, 1, BUTTON_A, 0, 0);

    /* MENU: the launcher, once, and only when the finger is lifted on it; in the editor it only moves */
    on(TOUCH_DOWN, 1, MENU, 0, 0); colo_touch_visit(); CHECK(!pauses);
    on(TOUCH_UP, 1, MENU, 5, 0); colo_touch_visit(); CHECK(!pauses);
    on(TOUCH_DOWN, 2, BUTTON_A, 0, 0); tap(1, MENU); colo_touch_visit(); CHECK(pauses == 101 && !colo_away && left == 1);
    t = pad(); CHECK(!t.buttons || t.buttons == 0x0100);   /* (a tap's one press may be left) */
    t = pad(); CHECK(!t.buttons); colo_touch_visit(); CHECK(pauses == 101);   /* A was let go */
    on(TOUCH_UP, 2, BUTTON_A, 0, 0);
    tap(1, EDIT); bar_x = bar_y = 0.5f; tap(1, MENU); colo_touch_visit(); CHECK(pauses == 101 && chosen == MENU); tool(DONE); pad();

    /* the editor: the game gets nothing, a drag moves, a pinch sizes */
    tap(1, EDIT); pad(); CHECK(editing);
    float x0 = places[BUTTON_A].x, y0 = places[BUTTON_A].y, s0 = places[BUTTON_A].size;
    on(TOUCH_DOWN, 1, BUTTON_A, 0.5f, 0);
    t = pad(); CHECK(t.buttons == 0 && !t.active);
    at(TOUCH_MOVE, 1, mid_x(BUTTON_A) + 0.5f * half_w(BUTTON_A) - 200, mid_y(BUTTON_A) - 100);
    CHECK(fabsf(places[BUTTON_A].x - (x0 - 200 / (float)tw)) < 0.001f && fabsf(places[BUTTON_A].y - (y0 - 100 / (float)th)) < 0.001f);
    t = pad(); CHECK(!panels[SLOT_BAR].w);   /* out of the way of a drag */
    on(TOUCH_UP, 1, BUTTON_A, 0.5f, 0);
    pad(); CHECK(panels[SLOT_BAR].w);
    snprintf(name, sizeof name, "%s/editing.ppm", dir); picture(name);
    at(TOUCH_DOWN, 1, mid_x(BUTTON_A), mid_y(BUTTON_A));
    at(TOUCH_DOWN, 2, mid_x(BUTTON_A) + 100, mid_y(BUTTON_A));
    at(TOUCH_MOVE, 2, mid_x(BUTTON_A) + 150, mid_y(BUTTON_A));
    CHECK(fabsf(places[BUTTON_A].size - s0 * 1.5f) < 0.002f);
    at(TOUCH_UP, 2, 0, 0); at(TOUCH_UP, 1, 0, 0);
    CHECK(pinch_from == 0 && !dragging());
    /* off the screen's edge is not possible */
    on(TOUCH_DOWN, 1, BUTTON_X, 0, 0); at(TOUCH_MOVE, 1, (float)tw * 3, -500); at(TOUCH_UP, 1, (float)tw * 3, -500);
    CHECK(mid_x(BUTTON_X) + half_w(BUTTON_X) <= (float)tw + 1 && mid_y(BUTTON_X) - half_h(BUTTON_X) >= -1);
    /* the toolbar */
    tap(1, BUTTON_Z); s0 = places[BUTTON_Z].size;
    pad(); tool(BIGGER); CHECK(places[BUTTON_Z].size > s0);
    tool(SMALLER); CHECK(fabsf(places[BUTTON_Z].size - s0) < 0.001f);
    tool(HIDE); CHECK(!places[BUTTON_Z].shown);
    pad(); snprintf(name, sizeof name, "%s/hidden.ppm", dir); picture(name);
    tool(FADE); CHECK(opacity == 60);
    tool(STICK_MODE); CHECK(floating);
    bar_x = bar_y = 0.5f;   /* (off EDIT) */
    tap(1, EDIT); CHECK(!has(HIDE) && has(STRONG));   /* EDIT stays */
    tool(DONE); CHECK(!editing);
    pad(); CHECK(!panels[BUTTON_Z].w && !panels[SLOT_BAR].w);
    on(TOUCH_DOWN, 1, BUTTON_Z, 0, 0); t = pad(); CHECK(t.buttons == 0); on(TOUCH_UP, 1, BUTTON_Z, 0, 0);
    /* a floating stick starts where the thumb lands */
    at(TOUCH_DOWN, 1, (float)tw * 0.3f, (float)th * 0.4f);
    t = pad(); CHECK(t.sx == 0 && t.sy == 0 && t.active);
    at(TOUCH_MOVE, 1, (float)tw * 0.3f + 500, (float)th * 0.4f);
    t = pad(); CHECK(t.sx == 100 && t.sy == 0);
    at(TOUCH_UP, 1, 0, 0);

    /* the file brings it all back */
    Place kept[CONTROLS];
    memcpy(kept, places, sizeof kept);
    memset(places, 0, sizeof places); opacity = 50; floating = 0; win_w = win_h = 0;
    pad();
    for (int c = 0; c < CONTROLS; c++)
        CHECK(fabsf(places[c].x - kept[c].x) < 0.001f && fabsf(places[c].y - kept[c].y) < 0.001f && fabsf(places[c].size - kept[c].size) < 0.001f && places[c].shown == kept[c].shown);
    CHECK(opacity == 60 && floating);
    /* Reset asks first */
    tap(1, EDIT); tool(RESET); CHECK(floating); tool(RESET); CHECK(!floating && opacity == 50 && places[BUTTON_Z].shown);
    tool(DONE);
    /* a broken file does no harm */
    FILE* f = fopen(layout_path(), "w");
    fprintf(f, "A = nan 0.5 0.2 on\nB = 9 -4 88 on\nC = = =\nOPACITY = -5\nEDIT = 0.5 0.5 0.1 off\n\n%0300d\n", 7);
    fclose(f);
    memset(places, 0, sizeof places); win_w = win_h = 0;
    pad(); CHECK(places[BUTTON_A].size > 0.1f && places[BUTTON_B].size <= 1 && places[BUTTON_B].x < 1 && opacity == 10 && places[EDIT].shown);
    remove(layout_path());

    /* buttons of the player's own: one that presses A, one that presses L and R, up to sixteen, kept in the file */
    opacity = 50; memset(places, 0, sizeof places); win_w = win_h = 0; pad();
    tap(1, EDIT); pad(); tap(1, BUTTON_A); { float bx, by, bw, bh; CHECK(!tool_box(CHOOSE, &bx, &by, &bw, &bh)); }   /* (only an added one's) */
    tool(ADD); CHECK(picking == ADDED);
    pad(); snprintf(name, sizeof name, "%s/picking.ppm", dir); picture(name);
    tool(0); CHECK(picking == NOTHING && chosen == ADDED && kinds[ADDED].bit == 0x100);
    pad(); snprintf(name, sizeof name, "%s/added.ppm", dir); picture(name);
    tool(ADD); tool(OTHER_PAGE); tool(SEVERAL); tool(PICKED); CHECK(picking == ADDED + 1);   /* nothing picked yet */
    tool(8); tool(9); CHECK(picks == 0x60);
    pad(); snprintf(name, sizeof name, "%s/several.ppm", dir); picture(name);
    tool(PICKED); CHECK(kinds[ADDED + 1].bit == 0x60 && !strcmp(kinds[ADDED + 1].label, "L+R"));
    tool(ADD); tool(CANCEL); tool(ADD); tool(OTHER_PAGE); tool(SEVERAL); tool(1); tool(CANCEL); CHECK(!there(ADDED + 2) && chosen == NOTHING);
    overlaps("with added buttons");
    tap(1, ADDED); tool(HOW); CHECK(places[ADDED].how == RAPID);
    bar_out_of_the_way(ADDED + 1);   /* (the player drags it) */
    tap(1, ADDED + 1); tool(HOW); tool(HOW); CHECK(places[ADDED + 1].how == STAYS);
    tool(CHOOSE); CHECK(picks == 0x60 && several); tool(10); tool(PICKED); CHECK(kinds[ADDED + 1].bit == 0x70 && places[ADDED + 1].how == STAYS);
    tool(BUZZ); CHECK(!buzz);
    tool(DONE); pad();
    memset(places, 0, sizeof places); for (int c = ADDED; c < CONTROLS; c++) set_presses(c, 0);
    buzz = 1; win_w = win_h = 0; pad();
    CHECK(kinds[ADDED].bit == 0x100 && places[ADDED].how == RAPID && kinds[ADDED + 1].bit == 0x70 && places[ADDED + 1].how == STAYS && !there(ADDED + 2) && !buzz);
    /* rapid: pressed at once, then over and over until it is let go */
    on(TOUCH_DOWN, 1, ADDED, 0, 0);
    int presses_made = 0, was = 0;
    for (int i = 0; i < 60; i++) { t = pad(); if (i == 0) CHECK(t.buttons == 0x100); if (t.buttons && !was) presses_made++; was = t.buttons; }
    CHECK(presses_made == 10);
    on(TOUCH_UP, 1, ADDED, 0, 0); t = pad(); CHECK(t.buttons == 0);
    /* stays: a tap puts it down, the next lets it go */
    tap(1, ADDED + 1);
    for (int i = 0; i < 5; i++) { t = pad(); CHECK(t.buttons == 0x70 && t.l == 255 && t.r == 255); }
    snprintf(name, sizeof name, "%s/stays.ppm", dir); picture(name);
    tap(1, ADDED + 1); t = pad(); CHECK(t.buttons == 0);
    tap(1, ADDED + 1); colo_touch_release(); t = pad(); CHECK(t.buttons == 0);
    /* a copy: A as big again, rapid when it is; of a stick there is none */
    tap(1, EDIT); bar_x = bar_y = 0.5f; chosen = STICK; CHECK(!has(DUPLICATE) && !has(WIDER) && !has(HOW) && !has(CHOOSE) && has(COLOUR));
    tap(1, BUTTON_A); places[BUTTON_A].how = RAPID; tool(DUPLICATE);
    CHECK(chosen == ADDED + 2 && kinds[chosen].bit == 0x100 && places[chosen].how == RAPID && fabsf(places[chosen].size - places[BUTTON_A].size) < 0.001f);
    tool(DUPLICATE); CHECK(chosen == ADDED + 3 && kinds[chosen].bit == 0x100);   /* and of the copy */
    overlaps("with copies");
    pad(); snprintf(name, sizeof name, "%s/copies.ppm", dir); picture(name);
    places[BUTTON_A].how = ONCE;
    tool(DONE);
    /* full, then removed */
    tap(1, EDIT);
    for (int i = 0; i < CONTROLS; i++) { tool(ADD); if (picking < 0) break; tool(i); if (picking >= 0) tool(PICKED); }
    for (int c = ADDED; c < CONTROLS; c++) CHECK(there(c));
    pad(); snprintf(name, sizeof name, "%s/full.ppm", dir); picture(name);
    overlaps("with sixteen added buttons");
    for (int c = ADDED; c < CONTROLS; c++) { chosen = c; tool(HIDE); CHECK(!there(c)); }
    pad(); CHECK(!panels[ADDED].w);
    tool(DONE);
    remove(layout_path());

    /* the live stats: off at first; the frame rate alone, then everything; they press nothing, move, and are kept */
    pad(); CHECK(!panels[STATS].w && !stats);
    tap(1, EDIT); tool(WHICH_STATS); CHECK(stats == STATS_FPS);
    overlaps("with the frame rate"); tool(DONE); pad(); CHECK(panels[STATS].w);
    snprintf(name, sizeof name, "%s/fps.ppm", dir); picture(name);
    uploads = 0; for (int i = 0; i < 120; i++) pad();
    CHECK(uploads == 0);   /* the same number is not drawn again */
    test_fps = 40; for (int i = 0; i < 31; i++) pad();
    CHECK(uploads == 1); test_fps = 59.8f;
    on(TOUCH_DOWN, 1, STATS, 0, 0); t = pad(); CHECK(!t.active && !t.buttons); on(TOUCH_UP, 1, STATS, 0, 0);
    tap(1, EDIT); tool(WHICH_STATS); CHECK(stats == STATS_ALL);
    overlaps("with the stats"); tool(DONE); pad(); snprintf(name, sizeof name, "%s/stats.ppm", dir); picture(name);
    uploads = 0; for (int i = 0; i < 120; i++) pad();
    CHECK(uploads == 4);
    colo_touch_read(&t, 1); CHECK(panels[STATS].w && !panels[STICK].w);   /* a controller leaves them */
    tap(1, BUTTON_A); pad();
    tap(1, EDIT); bar_x = 0.5f; bar_y = 1;
    on(TOUCH_DOWN, 1, STATS, 0, 0); at(TOUCH_MOVE, 1, 0, 0); at(TOUCH_UP, 1, 0, 0);
    CHECK(fabsf(mid_x(STATS) - half_w(STATS)) < 2 && fabsf(mid_y(STATS) - half_h(STATS)) < 2);
    pad(); snprintf(name, sizeof name, "%s/stats-editing.ppm", dir); picture(name);
    const Place box_was = places[STATS];
    tool(DONE);
    memset(places, 0, sizeof places); stats = 0; win_w = win_h = 0; pad();
    CHECK(stats == STATS_ALL && fabsf(places[STATS].size - box_was.size) < 0.001f && fabsf(places[STATS].x - box_was.x) < 0.001f);
    tap(1, EDIT); tool(WHICH_STATS); CHECK(!stats); pad(); CHECK(!panels[STATS].w);
    tool(WHICH_STATS); CHECK(fabsf(places[STATS].y - places[STATS].size / 2) < 0.01f && places[STATS].size < box_was.size);   /* still at the top */
    tap(1, STATS); CHECK(chosen == STATS); tool(HIDE); CHECK(!stats && chosen == NOTHING);
    tool(RESET); tool(RESET); tool(DONE);
    remove(layout_path());
    memset(places, 0, sizeof places); win_w = win_h = 0; putenv("COLO_STATS=1"); pad(); CHECK(stats == STATS_ALL);   /* the launcher's switch */

    /* other screens (with the stats) */
    static const struct { const char* name; int w, h; } screens[] = {{"iPhone SE", 1334, 750}, {"iPad", 2360, 1640}, {"PC", 1280, 720}};
    for (int i = 0; i < 3; i++) {
        tw = screens[i].w; th = screens[i].h;
        opacity = 50; memset(places, 0, sizeof places);
        pad();
        overlaps(screens[i].name);
    }
    snprintf(name, sizeof name, "%s/small.ppm", dir); picture(name);

    /* held upright: a layout of its own under the picture, kept beside the other one */
    static const struct { const char* name; int w, h; const char* safe; } uprights[] = {
        {"iPhone 15 upright", 1179, 2556, "COLO_TOUCH_SAFE=177:102"}, {"iPhone SE upright", 750, 1334, "COLO_TOUCH_SAFE=0:0"},
        {"iPhone 16 Pro Max upright", 1320, 2868, "COLO_TOUCH_SAFE=186:102"}, {"iPad upright", 1640, 2360, "COLO_TOUCH_SAFE=48:40"}};
    putenv("COLO_STATS=0");
    for (int i = 0; i < 4; i++) {
        putenv((char*)uprights[i].safe); tw = uprights[i].w; th = uprights[i].h;
        remove(layout_path()); set_stats(STATS_OFF); pad();
        CHECK(upright && shown_set && shown_at.y == (float)safe_top && fabsf(shown_at.h - (float)tw * 0.75f) < 1);
        overlaps(uprights[i].name);
        for (int c = 0; c < ADDED; c++) if (c != STATS && c != SAVED) { CHECK(mid_y(c) - half_h(c) >= picture_end() - 1); CHECK(mid_y(c) + half_h(c) <= (float)(th - safe_bottom) + 1); }
        snprintf(name, sizeof name, "%s/upright-%d.ppm", dir, i); picture(name);
        tap(1, BUTTON_A); t = pad(); CHECK(t.buttons == 0x100); pad();
    }
    tw = 1179; th = 2556; putenv((char*)uprights[0].safe); pad();
    tap(1, EDIT); pad(); CHECK(editing);
    snprintf(name, sizeof name, "%s/upright-editing.ppm", dir); picture(name);
    on(TOUCH_DOWN, 1, BUTTON_B, 0, 0); at(TOUCH_MOVE, 1, 600, 2130); at(TOUCH_UP, 1, 600, 2130);
    tool(ADD); tool(0); CHECK(there(ADDED)); overlaps("upright, with a button"); tool(DONE);
    const Place b_up = places[BUTTON_B];
    on(TOUCH_DOWN, 1, BUTTON_A, 0, 0);
    tw = 2556; th = 1179; t = pad();   /* turned, with a finger down */
    CHECK(!upright && !shown_set && !there(ADDED) && !t.buttons && fabsf(places[BUTTON_B].x - b_up.x) > 0.1f);
    overlaps("turned back");
    tap(1, EDIT); on(TOUCH_DOWN, 1, BUTTON_B, 0, 0); at(TOUCH_MOVE, 1, 1300, 300); at(TOUCH_UP, 1, 1300, 300); tool(DONE);
    const Place b_side = places[BUTTON_B];
    tw = 1179; th = 2556; pad();
    CHECK(upright && there(ADDED) && fabsf(places[BUTTON_B].x - b_up.x) < 0.001f && fabsf(places[BUTTON_B].y - b_up.y) < 0.001f);
    tw = 2556; th = 1179; pad();
    CHECK(!there(ADDED) && fabsf(places[BUTTON_B].x - b_side.x) < 0.001f);
    colo_touch_note("Auto save didn't work. Is your phone full?");
    tw = 1179; th = 2556; pad(); snprintf(name, sizeof name, "%s/upright-note.ppm", dir); picture(name);
    note_left = 0;

    /* the save icon: there for a moment, softly, then gone, and it never presses anything */
    pad(); CHECK(!panels[SAVED].w);
    colo_touch_saved(); uploads = 0;
    int seen = 0;
    for (int i = 0; i < 200; i++) {
        pad(); seen += panels[SAVED].w != 0;
        if (i == 40) { snprintf(name, sizeof name, "%s/saved-upright.ppm", dir); picture(name); }
    }
    CHECK(seen == SAVED_FOR && !panels[SAVED].w && uploads <= 2 * SAVED_STEPS);
    remove(layout_path()); tw = 2556; th = 1179; pad(); remove(layout_path());
    win_w = win_h = 0; memset(places, 0, sizeof places); pad();
    colo_touch_saved(); for (int i = 0; i < 40; i++) pad();
    CHECK(panels[SAVED].w && mid_x(SAVED) > (float)tw * 0.9f && mid_y(SAVED) < (float)th * 0.15f);
    on(TOUCH_DOWN, 1, SAVED, 0, 0); t = pad(); CHECK(!t.active && !t.buttons); on(TOUCH_UP, 1, SAVED, 0, 0);
    snprintf(name, sizeof name, "%s/saved.ppm", dir); picture(name);
    for (int i = 0; i < 100; i++) pad();
    /* hidden in the editor, it stays away; the editor still shows where it is */
    tap(1, EDIT); pad(); CHECK(panels[SAVED].w); tap(1, SAVED); CHECK(chosen == SAVED); tool(HIDE); tool(DONE);
    colo_touch_saved(); for (int i = 0; i < 40; i++) { pad(); CHECK(!panels[SAVED].w); }
    saved_left = 0;

    /* ---- the game's picture */
    tap(1, EDIT); bar_x = 0.5f; bar_y = 0; pad();
    CHECK(!shown_set);
    /* a touch beside the controls picks nothing and moves nothing, and lets go of what was picked */
    tap(1, BUTTON_A); CHECK(chosen == BUTTON_A);
    at(TOUCH_DOWN, 1, 1250, 1000); at(TOUCH_MOVE, 1, 1350, 1100); at(TOUCH_UP, 1, 1350, 1100);
    CHECK(chosen == NOTHING && !screen.set && !shown_set);
    pad(); tool(MORE); pad(); snprintf(name, sizeof name, "%s/more.ppm", dir); picture(name);
    tool(THE_SCREEN); CHECK(chosen == SCREEN && !more);
    pad(); CHECK(panels[SLOT_EDGE].w); snprintf(name, sizeof name, "%s/screen-picked.ppm", dir); picture(name);
    for (int i = 0; i < 6; i++) tool(SMALLER);
    CHECK(shown_set && fabsf(shown_at.w / shown_at.h - (float)tw / (float)th) < 0.01f && shown_at.w < (float)tw * 0.75f);
    /* a drag moves it, by as much as the finger */
    Area a0 = shown_at;
    at(TOUCH_DOWN, 1, 1200, 1000); at(TOUCH_MOVE, 1, 1100, 900); CHECK(dragging()); pad(); CHECK(!panels[SLOT_BAR].w); at(TOUCH_UP, 1, 1100, 900);
    CHECK(fabsf(shown_at.x - a0.x + 100) < 1 && fabsf(shown_at.y - a0.y + 100) < 1);
    /* near an edge it goes to it */
    a0 = shown_at;
    at(TOUCH_DOWN, 1, 1200, 600); at(TOUCH_MOVE, 1, 1200 - a0.x + 9, 600 - a0.y - 9); at(TOUCH_UP, 1, 1200 - a0.x + 9, 600 - a0.y - 9);
    CHECK(fabsf(shown_at.x) < 0.5f && fabsf(shown_at.y) < 0.5f);
    pad(); snprintf(name, sizeof name, "%s/screen-corner.ppm", dir); picture(name);
    /* a pinch sizes it about the fingers' middle, and moves it along */
    tool(NORMAL); CHECK(!screen.set && !shown_set);
    at(TOUCH_DOWN, 1, 1100, 900); at(TOUCH_DOWN, 2, 1300, 900); at(TOUCH_MOVE, 1, 1050, 900); at(TOUCH_MOVE, 2, 1350, 900);
    CHECK(fabsf(shown_at.w - (float)tw * 1.5f) < 2 && fabsf(shown_at.h - (float)th * 1.5f) < 2 && fabsf(shown_at.x + 600) < 2 && fabsf(shown_at.y + 450) < 2);
    at(TOUCH_UP, 1, 1050, 900); at(TOUCH_UP, 2, 1350, 900);
    CHECK(!dragging());
    /* never out of reach, however far it goes, and no bigger than twice the window */
    at(TOUCH_DOWN, 1, 1200, 1000); at(TOUCH_MOVE, 1, 90000, 90000); at(TOUCH_UP, 1, 90000, 90000);
    CHECK(shown_at.x < (float)tw * 0.81f && shown_at.y < (float)th * 0.81f);
    for (int i = 0; i < 60; i++) tool(BIGGER);
    CHECK(shown_at.w <= 2 * (float)tw + 1 && shown_at.h <= 2 * (float)th + 1);
    for (int i = 0; i < 99; i++) tool(SMALLER);
    CHECK(shown_at.w >= (float)tw * 0.249f && fabsf(shown_at.w / shown_at.h - (float)tw / (float)th) < 0.01f);
    tool(NORMAL); tool(WIDER); tool(TALLER); tool(TALLER); CHECK(shown_at.h / (float)th > shown_at.w / (float)tw);
    tool(MIDDLE_IT); CHECK(fabsf(shown_at.x + shown_at.w / 2 - (float)tw / 2) < 1);
    /* kept in the file, and undone one by one */
    const Screen scr = screen;
    tool(DONE); screen = (Screen){0}; win_w = win_h = 0; pad();
    CHECK(shown_set && fabsf(screen.w - scr.w) < 0.001f && fabsf(screen.h - scr.h) < 0.001f);
    tap(1, EDIT); CHECK(!undos);
    const Layout first_so = now_so();
    tool(THE_SCREEN); tool(SMALLER); tool(BACK); tap(1, BUTTON_A); tool(WIDER); tool(COLOUR); tool(STRONG);
    tool(DUPLICATE); tool(BACK); tool(FADE); tool(WHICH_STATS); CHECK(undos == 7 && there(ADDED) && stats);
    for (int i = 0; i < 7; i++) tool(UNDO);
    const Layout last_so = now_so();
    CHECK(!undos && !memcmp(&first_so, &last_so, sizeof first_so) && !there(ADDED) && !stats);
    tool(UNDO); CHECK(!undos);
    /* a drag is one step */
    on(TOUCH_DOWN, 1, BUTTON_B, 0, 0); for (int i = 0; i < 20; i++) at(TOUCH_MOVE, 1, 1500 + (float)i * 5, 700); at(TOUCH_UP, 1, 1600, 700);
    CHECK(undos == 1); tool(UNDO);
    CHECK(fabsf(places[BUTTON_B].x - first_so.places[BUTTON_B].x) < 0.0001f);

    /* a control's own width, colour and strength, kept in the file */
    tap(1, BUTTON_A); for (int i = 0; i < 5; i++) tool(WIDER);
    CHECK(fabsf(half_w(BUTTON_A) / half_h(BUTTON_A) - 1.61f) < 0.01f);
    tool(COLOUR); tool(COLOUR); for (int i = 0; i < 6; i++) tool(STRONG);
    CHECK(places[BUTTON_A].colour == 2 && places[BUTTON_A].strong < 0);
    tool(BACK); tap(1, STICK); tool(COLOUR);
    tool(BACK); tap(1, BUTTON_L); for (int i = 0; i < 9; i++) tool(NARROWER);
    pad(); snprintf(name, sizeof name, "%s/own-looks.ppm", dir); picture(name);
    tool(DONE);
    Place own_a = places[BUTTON_A], own_l = places[BUTTON_L];
    memset(places, 0, sizeof places); win_w = win_h = 0; pad();
    CHECK(fabsf(places[BUTTON_A].wide - own_a.wide) < 0.001f && places[BUTTON_A].colour == 2 && places[BUTTON_A].strong < 0 && fabsf(places[BUTTON_L].wide - own_l.wide) < 0.001f && places[STICK].colour == 1);
    tap(1, BUTTON_A); t = pad(); CHECK(t.buttons == 0x100); pad();   /* not seen, it still works */
    tap(1, EDIT); tap(1, EDIT); for (int i = 0; i < 12; i++) { tool(STRONG); CHECK(places[EDIT].strong >= 0); }   /* EDIT is always seen */
    tap(1, BUTTON_A); tool(NORMAL); CHECK(wide(BUTTON_A) == 1 && !places[BUTTON_A].colour && !places[BUTTON_A].strong && !places[BUTTON_A].set);
    tool(RESET); tool(RESET); CHECK(!screen.set && !shown_set && !places[BUTTON_L].set && !places[STICK].colour);
    tool(UNDO); CHECK(shown_set && places[STICK].colour == 1);   /* even that */
    tool(RESET); tool(RESET); tool(DONE); remove(layout_path());

    /* hot keys: each by its name, with what the game gets for it, kept in the file */
    tap(1, EDIT); tool(ADD); CHECK(hot_page); pad(); snprintf(name, sizeof name, "%s/hot-keys.ppm", dir); picture(name);
    tool(OTHER_PAGE); pad(); snprintf(name, sizeof name, "%s/hot-keys-other.ppm", dir); picture(name); tool(CANCEL);
    static const struct { u32 bit; u16 want; int cx, cy; } hot[] = {{PREV_TAB, 1, 0, 0}, {NEXT_TAB, 2, 0, 0}, {GAME_MENU, 0x1000, 0, 0}, {QUICK_MOVES, 0x10, 0, 0},
        {0x8000, 0x8000, 0, 0}, {TO_SETTINGS, 0, 0, 0}, {TO_CHEATS, 0, 0, 0}, {TO_WARP, 0, 0, 0}, {WALK, 0, 0, 0}, {RESET_GAME, 0x1600, 0, 0}, {0x4000, 0x4000, 0, 0}, {0x2000, 0x2000, 0, 0},
        {C_UP, 0, 0, 100}, {C_DOWN, 0, 0, -100}, {C_LEFT, 0, -100, 0}, {TO_STATS, 0, 0, 0}};   /* sixteen at most, so no C_RIGHT */
    for (int k = PLAIN; k < PRESSES; k++) { int in = 0; for (int i = 0; i < (int)(sizeof hot / sizeof *hot); i++) in |= hot[i].bit == presses[k].bit; CHECK(in); }
    const int hots = sizeof hot / sizeof *hot;
    for (int i = 0; i < hots; i++) {
        if (hot[i].bit == presses[OFFERED].bit) { set_presses(ADDED + i, hot[i].bit); place_new(chosen = ADDED + i, 0.14f, ONCE); settle(); continue; }   /* (from an older layout) */
        tool(ADD);
        for (int k = 0; k < OFFERED; k++) if (presses[k].bit == hot[i].bit) tool(k);
        if (picking >= 0) tool(PICKED);
        CHECK(picking < 0 && chosen == ADDED + i && kinds[ADDED + i].bit == hot[i].bit);
    }
    tool(BACK); overlaps("with every hot key"); tool(DONE); pad();
    snprintf(name, sizeof name, "%s/hot-keys-all.ppm", dir); picture(name);
    for (int c = ADDED; c < CONTROLS; c++) set_presses(c, 0);
    memset(places, 0, sizeof places); win_w = win_h = 0; pad();
    for (int i = 0; i < hots; i++) {
        settings_at = -1; keys_sent[0] = 0;
        const int stats_were = stats;
        CHECK(kinds[ADDED + i].bit == hot[i].bit);
        on(TOUCH_DOWN, 1, ADDED + i, 0, 0);
        for (int k = 0; k < 3; k++) { t = pad(); CHECK(t.buttons == hot[i].want && t.cx == hot[i].cx && t.cy == hot[i].cy && t.active); }
        CHECK(settings_at == (hot[i].bit == TO_SETTINGS ? COLO_SETTINGS_DISPLAY : hot[i].bit == TO_CHEATS ? COLO_SETTINGS_CHEATS : -1));
        CHECK(quick_on == (i >= 3));
        CHECK((stats != stats_were) == (hot[i].bit == TO_STATS));
        CHECK(!strcmp(keys_sent, hot[i].bit == TO_WARP ? "+W-W" : ""));
        on(TOUCH_UP, 1, ADDED + i, 0, 0); t = pad(); CHECK(!t.buttons && !t.cx && !t.cy);
    }
    /* not in an online battle; walking slowly is half the stick */
    online_now = 1; settings_at = -1; keys_sent[0] = 0;
    tap(1, ADDED + 5); tap(1, ADDED + 6); tap(1, ADDED + 7); pad(); CHECK(settings_at == -1 && !*keys_sent); online_now = 0;
    on(TOUCH_DOWN, 1, STICK, 0, 0); on(TOUCH_MOVE, 1, STICK, 3, 0); t = pad(); CHECK(t.sx == 100);
    on(TOUCH_DOWN, 2, ADDED + 8, 0, 0); t = pad(); CHECK(t.sx == 50);
    on(TOUCH_UP, 2, ADDED + 8, 0, 0); on(TOUCH_UP, 1, STICK, 0, 0); pad(); pad();
    /* the warp menu gets keys, the game nothing, not even the press that closes it */
    menu_up = 1; keys_sent[0] = 0;
    on(TOUCH_DOWN, 1, STICK, 0, 0); on(TOUCH_MOVE, 1, STICK, 0, 3);
    for (int i = 0; i < 31; i++) { t = pad(); CHECK(!t.sy); }
    on(TOUCH_UP, 1, STICK, 0, 0); pad(); CHECK(!strcmp(keys_sent, "+D*D*D-D"));
    keys_sent[0] = 0; on(TOUCH_DOWN, 1, BUTTON_B, 0, 0); t = pad(); CHECK(!t.buttons); menu_up = 0;
    t = pad(); CHECK(!t.buttons); t = pad(); CHECK(!t.buttons && !strcmp(keys_sent, "+B-B"));
    on(TOUCH_UP, 1, BUTTON_B, 0, 0); pad(); tap(1, BUTTON_B); t = pad(); CHECK(t.buttons == 0x200); pad();
    tap(1, EDIT); tool(RESET); tool(RESET); tool(DONE); remove(layout_path());

    /* WARP while no warp can start says so instead of opening a window with nothing in it */
    tap(1, EDIT); tool(ADD); for (int k = 0; k < PRESSES; k++) if (presses[k].bit == TO_WARP) tool(k); tool(DONE); pad();
    can_warp = 0; keys_sent[0] = 0; note_left = 0; tap(1, ADDED); pad(); CHECK(!*keys_sent && note_left > 0); can_warp = 1; note_left = 0;
    tap(1, ADDED); pad(); CHECK(!strcmp(keys_sent, "+W-W")); pad();
    /* the warp menu has every finger and the whole screen: no control, no EDIT; what was held is let go */
    on(TOUCH_DOWN, 1, STICK, 0, 0); on(TOUCH_MOVE, 1, STICK, 3, 0); t = pad(); CHECK(t.sx == 100 && warp_how == 2);
    warp_up = menu_up = 1; t = pad(); CHECK(!t.sx);
    for (int c = 0; c < CONTROLS; c++) if (c != STATS && c != SAVED) CHECK(!panels[c].w);
    CHECK(!panels[SLOT_KNOB].w);
    on(TOUCH_UP, 1, STICK, 3, 0);
    tap(2, EDIT); CHECK(!editing && warp_got[0] == 1 && warp_got[2] == 1);
    on(TOUCH_DOWN, 1, BUTTON_A, 0, 0); on(TOUCH_DOWN, 2, BUTTON_B, 0, 0); on(TOUCH_MOVE, 2, BUTTON_X, 0, 0); on(TOUCH_UP, 2, BUTTON_X, 0, 0); on(TOUCH_UP, 1, BUTTON_A, 0, 0);
    CHECK(warp_got[0] == 2 && warp_got[1] == 0 && warp_got[2] == 2);   /* (one finger works it) */
    t = pad(); CHECK(!t.buttons);
    warp_up = menu_up = 0; pad(); t = pad(); CHECK(!t.buttons && panels[BUTTON_A].w && panels[EDIT].w);
    tap(1, BUTTON_A); t = pad(); CHECK(t.buttons == 0x100); pad();
    /* opened by a controller with the editor up, it is over the editor, which is there again after it */
    tap(1, EDIT); tool(ADD); pad(); CHECK(panels[SLOT_BAR].w); warp_up = menu_up = 1; pad(); CHECK(!panels[SLOT_BAR].w);
    tap(1, BUTTON_A); CHECK(warp_got[2] == 3 && picking >= 0); warp_up = menu_up = 0; pad(); CHECK(panels[SLOT_BAR].w); tool(CANCEL);
    chosen = ADDED; tool(HIDE); tool(DONE); pad();
    /* the Quit pop-up and the saves: taps on them are theirs, the controls beside them work, those under them are away */
    for (int i = 0; i < 2; i++) {
        *(i ? &saves_up : &quit_up) = 1;
        panel_x = (int)mid_x(BUTTON_B) - 600; panel_y = 40; panel_w = 700; panel_h = th - 80;
        pad(); CHECK(!panels[BUTTON_B].w && panels[STICK].w);
        tap(1, BUTTON_B); t = pad(); CHECK(!t.buttons && panel_got[i][0] == 1 && panel_got[i][2] == 1);
        on(TOUCH_DOWN, 1, STICK, 0, 0); on(TOUCH_MOVE, 1, STICK, 0, 3); t = pad(); CHECK(t.sy == -100); on(TOUCH_UP, 1, STICK, 0, 3);
        quit_up = saves_up = 0; pad(); CHECK(panels[BUTTON_B].w);
    }

    /* fewer buttons, and all again, each way the phone is held */
    for (int i = 0; i < 2; i++) {
        if (i) { putenv((char*)uprights[0].safe); tw = uprights[0].w; th = uprights[0].h; } else { tw = 2556; th = 1179; }
        for (int c = ADDED; c < CONTROLS; c++) set_presses(c, 0);
        memset(places, 0, sizeof places); win_w = win_h = 0; remove(layout_path()); pad();
        tap(1, EDIT); tool(FEWER); tool(DONE); pad();
        CHECK(few() && kinds[ADDED].bit == NEXT_TAB && places[STICK].shown && places[BUTTON_A].shown && places[BUTTON_B].shown && places[BUTTON_START].shown && places[EDIT].shown && places[MENU].shown);
        for (int c = 0; c < CONTROLS; c++) if (is_extra(c)) CHECK(!places[c].shown && !panels[c].w);
        for (int a = 0; a < CONTROLS; a++) for (int b = a + 1; b < CONTROLS; b++)
            if (there(a) && there(b) && places[a].shown && places[b].shown) CHECK(fabsf(mid_x(a) - mid_x(b)) > half_w(a) + half_w(b) - 1 || fabsf(mid_y(a) - mid_y(b)) > half_h(a) + half_h(b) - 1 || (kinds[a].wide == 1 && kinds[b].wide == 1));
        snprintf(name, sizeof name, "%s/few-%d.ppm", dir, i); picture(name);
        tap(1, ADDED); t = pad(); CHECK(t.buttons == PAD_RIGHT); pad();
        for (int c = ADDED; c < CONTROLS; c++) set_presses(c, 0);
        memset(places, 0, sizeof places); win_w = win_h = 0; pad(); CHECK(few() && there(ADDED));
        tap(1, EDIT); tool(FEWER); CHECK(!few() && !there(ADDED) && places[BUTTON_Y].shown); overlaps("all buttons again");
        tool(UNDO); CHECK(few() && there(ADDED)); tool(DONE); remove(layout_path());
    }
    tw = 2556; th = 1179; memset(places, 0, sizeof places); win_w = win_h = 0; for (int c = ADDED; c < CONTROLS; c++) set_presses(c, 0); pad(); remove(layout_path());

    /* a broken line does no harm */
    f = fopen(layout_path(), "w");
    fprintf(f, "SCREEN = nan 0.5 1 1\nA = 0.5 0.5 0.2 on wide=nan colour=mud strength=x rapid\nB = 0.4 0.4 0.2 on wide=999\nSTICK = 0.2 0.6 0.3 on wide=3\n");
    fclose(f);
    memset(places, 0, sizeof places); win_w = win_h = 0; pad();
    CHECK(!shown_set && places[BUTTON_A].how == RAPID && wide(BUTTON_A) == 1 && !places[BUTTON_A].colour && wide(BUTTON_B) <= 8 && wide(STICK) == 1);
    f = fopen(layout_path(), "w"); fprintf(f, "SCREEN = 99 -99 1000 0.0001\n"); fclose(f);
    memset(places, 0, sizeof places); win_w = win_h = 0; pad();
    CHECK(shown_set && shown_at.x < (float)tw && shown_at.y + shown_at.h > 0 && shown_at.w <= 2 * (float)tw + 1);
    remove(layout_path());

    /* upright: a taller picture, and the controls make room under it by themselves */
    for (int i = 0; i < 4; i++) {
        putenv((char*)uprights[i].safe); tw = uprights[i].w; th = uprights[i].h;
        memset(places, 0, sizeof places); win_w = win_h = 0; remove(layout_path()); pad(); remove(layout_path());
        memset(places, 0, sizeof places); win_w = win_h = 0; pad();
        const float a_was = mid_y(BUTTON_A);
        tap(1, EDIT); tool(THE_SCREEN);
        for (int k = 0; k < 6; k++) tool(TALLER);
        /* (from the camera down) */
        at(TOUCH_DOWN, 1, (float)tw / 2, shown_at.y + 60); at(TOUCH_MOVE, 1, (float)tw / 2, 60 + (float)safe_top); at(TOUCH_UP, 1, (float)tw / 2, 60 + (float)safe_top);
        CHECK(fabsf(shown_at.y - (float)safe_top) < 1 && shown_at.h > (float)tw * 0.75f * 1.4f);
        overlaps("upright, under a taller picture");
        if (i != 1 && i != 3) { CHECK(mid_y(BUTTON_A) > a_was); for (int c = 0; c < ADDED; c++) if (c != STATS && c != SAVED) CHECK(mid_y(c) - half_h(c) >= shown_at.y + shown_at.h - 1); }
        pad(); snprintf(name, sizeof name, "%s/upright-taller-%d.ppm", dir, i); picture(name);
        tool(DONE); pad(); snprintf(name, sizeof name, "%s/upright-taller-%d-playing.ppm", dir, i); picture(name);
        /* once one is moved they all stay */
        tap(1, EDIT); on(TOUCH_DOWN, 1, BUTTON_A, 0, 0); at(TOUCH_MOVE, 1, mid_x(BUTTON_A) + 10, mid_y(BUTTON_A) + 10); at(TOUCH_UP, 1, 0, 0);
        const float b_at = mid_y(BUTTON_B);
        tool(BACK); tool(THE_SCREEN); tool(SHORTER); tool(SHORTER); CHECK(mid_y(BUTTON_B) == b_at);
        tool(DONE); remove(layout_path());
    }
    tw = 2556; th = 1179; pad(); remove(layout_path());
    printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
    return failed != 0;
}
