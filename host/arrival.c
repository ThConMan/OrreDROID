/* A trade's arrival, shown by the game (Colosseum and XD alike): when a Pokemon from a trade (Online Trades or
 * Shadowtrade) is in the save, the launcher sends "arrive" (host/shadowtrade.c, host/xd/shadowtrade.c) and, at a quiet
 * moment in the field, the game shows
 *   1. a notice at the top of the screen, as the P*DA's when mail comes: the Pokemon, who sent it, with a sound;
 *   2. its trade evolution with the game's own scene, when it has one (the caller's);
 *   3. a card with the Pokemon as it is now, its stats and moves, and two choices, Open PC and Close.
 * The launcher sends what to show as "show KEY VALUE" lines with the command (src/arrival-show.js) and its pictures as
 * "art slot=N w=W h=H bytes=N" (RGBA, slot 0 the Pokemon, 1 what it evolves into) just before.
 *
 * It is the port's own drawing, as the Settings screen's (host/panelkit.h, GXPC_GamePanel): drawn on the game's thread from
 * PADRead (colo_arrival_pad), where it also takes controller 1 while the card is up: left and right pick, A takes the
 * choice, B closes. The callers wait in the field's event, letting the game's threads run (the world stands still; the
 * music plays on).
 *
 * COLO_ARRIVAL_TEST=a: the card takes A by itself after a moment (test aid: Open PC with "pc"). COLO_ARRIVAL_RECORD=N
 * (with a window and SMS_SHOT_DIR): every Nth frame of the window is captured from the notice until a few seconds after
 * the arrival is done (a test aid, for a video of it). Without a window
 * (SMS_HEADLESS) it works and logs, and shows nothing. */
#include "panelkit.h"
#include "launcherlink.h"
#include <stdlib.h>

extern u32 VIGetRetraceCount(void);
void GXPC_GamePanel(const u8* rgba, int width, int height, u32 dim);
void GXPC_GamePanelSize(int* w, int* h);
void GXPC_GamePanelTop(int y);
u32 GXPC_FrameCount(void);
void GXPC_WindowRecord(int every);

enum { B_LEFT = 0x0001, B_RIGHT = 0x0002, B_DOWN = 0x0004, B_UP = 0x0008, B_A = 0x0100, B_B = 0x0200, B_START = 0x1000 };
enum { STICK = 55 };
enum { TOAST_IN = 14, TOAST_HOLD = 230, TOAST_OUT = 12, CARD_LOCK = 24 };
enum { MODE_NONE, MODE_TOAST, MODE_CARD };

/* ---- what the launcher sent ---- */
typedef struct { u8* px; int w, h; } Art;
static Art art[2];

typedef struct { char name[32], type[16]; int pp, max; } Move;
typedef struct {
    char kind[16], from[64], nickname[48], species[48], gender[4], nature[24], ability[48], item[48], types[48], ot[48];
    int level, shiny, shadow, up, down, hp, stats[6], ivs[6], evs[6], nmoves;
    Move moves[4];
    char evolved_species[48], evolved_types[48], evolved_ability[48];
    int evolved_stats[6], evolved_hp, has_evolved_stats;
} Show;
static Show show;

static void on_art(const char* line, const u8* data, u32 size)
{
    char v[16];
    const int slot = colo_launcher_word(line, "slot", v, sizeof v) ? atoi(v) : -1;
    const int w = colo_launcher_word(line, "w", v, sizeof v) ? atoi(v) : 0, h = colo_launcher_word(line, "h", v, sizeof v) ? atoi(v) : 0;
    if (slot < 0 || slot > 1 || w <= 0 || h <= 0 || w > 512 || h > 512 || size != (u32)(w * h * 4)) {
        colo_log("arrival: a picture that can't be used (%s)\n", line);
        return;
    }
    free(art[slot].px);
    art[slot].px = (u8*)malloc(size);
    if (!art[slot].px) { art[slot].w = art[slot].h = 0; return; }
    memcpy(art[slot].px, data, size);
    art[slot].w = w;
    art[slot].h = h;
}

void colo_arrival_init(void)
{
    static int done;
    if (done++) return;
    colo_launcher_handle("art", on_art);
}

static void copy_word(char* out, size_t n, const char* v) { snprintf(out, n, "%s", v); }
static int ints(const char* v, int* out, int max)
{
    int k = 0;
    for (char* end; k < max && *v; v = end) {
        const long x = strtol(v, &end, 10);
        if (end == v) break;
        out[k++] = (int)x;
    }
    return k;
}

/* the "show" lines, without "show " ("KEY VALUE\n" each), as the command carried them */
void colo_arrival_parse(const char* text)
{
    memset(&show, 0, sizeof show);
    snprintf(show.nickname, sizeof show.nickname, "Pokemon");
    for (const char* line = text; line && *line;) {
        const char* end = strchr(line, '\n');
        char buf[256];
        const size_t len = end ? (size_t)(end - line) : strlen(line);
        snprintf(buf, sizeof buf, "%.*s", (int)(len < sizeof buf - 1 ? len : sizeof buf - 1), line);
        line = end ? end + 1 : NULL;
        char* v = strchr(buf, ' ');
        if (!v) continue;
        *v++ = 0;
        if (!strcmp(buf, "kind")) copy_word(show.kind, sizeof show.kind, v);
        else if (!strcmp(buf, "from")) copy_word(show.from, sizeof show.from, v);
        else if (!strcmp(buf, "nickname")) copy_word(show.nickname, sizeof show.nickname, v);
        else if (!strcmp(buf, "species")) copy_word(show.species, sizeof show.species, v);
        else if (!strcmp(buf, "gender")) copy_word(show.gender, sizeof show.gender, v);
        else if (!strcmp(buf, "nature")) copy_word(show.nature, sizeof show.nature, v);
        else if (!strcmp(buf, "ability")) copy_word(show.ability, sizeof show.ability, v);
        else if (!strcmp(buf, "item")) copy_word(show.item, sizeof show.item, v);
        else if (!strcmp(buf, "types")) copy_word(show.types, sizeof show.types, v);
        else if (!strcmp(buf, "ot")) copy_word(show.ot, sizeof show.ot, v);
        else if (!strcmp(buf, "level")) show.level = atoi(v);
        else if (!strcmp(buf, "shiny")) show.shiny = atoi(v);
        else if (!strcmp(buf, "shadow")) show.shadow = atoi(v);
        else if (!strcmp(buf, "hp")) show.hp = atoi(v);
        else if (!strcmp(buf, "nature-effect")) { int e[2] = {0, 0}; ints(v, e, 2); show.up = e[0]; show.down = e[1]; }
        else if (!strcmp(buf, "stats")) ints(v, show.stats, 6);
        else if (!strcmp(buf, "ivs")) ints(v, show.ivs, 6);
        else if (!strcmp(buf, "evs")) ints(v, show.evs, 6);
        else if (!strcmp(buf, "move") && show.nmoves < 4) {
            Move* m = &show.moves[show.nmoves++];
            char* f[4] = {v, NULL, NULL, NULL};
            for (int i = 1; i < 4 && f[i - 1]; i++) { f[i] = strchr(f[i - 1], '|'); if (f[i]) *f[i]++ = 0; }
            copy_word(m->name, sizeof m->name, f[0]);
            copy_word(m->type, sizeof m->type, f[1] ? f[1] : "Normal");
            m->pp = f[2] ? atoi(f[2]) : 0;
            m->max = f[3] ? atoi(f[3]) : m->pp;
        }
        else if (!strcmp(buf, "evolved-species")) copy_word(show.evolved_species, sizeof show.evolved_species, v);
        else if (!strcmp(buf, "evolved-types")) copy_word(show.evolved_types, sizeof show.evolved_types, v);
        else if (!strcmp(buf, "evolved-ability")) copy_word(show.evolved_ability, sizeof show.evolved_ability, v);
        else if (!strcmp(buf, "evolved-stats")) show.has_evolved_stats = ints(v, show.evolved_stats, 6) == 6;
        else if (!strcmp(buf, "evolved-hp")) show.evolved_hp = atoi(v);
    }
}

/* ---- sounds: the game's own (set by each game's half) ---- */
static void (*sound_fn)(int which);
void colo_arrival_set_sound(void (*fn)(int which)) { sound_fn = fn; }
static void sound(int which) { if (sound_fn) sound_fn(which); }

/* ---- the screens ---- */
static int mode, choice, evolved_now, fresh, draining, dirty, test_a = -1;
static u16 last_held;
static u32 started, skip_at, sig_w, sig_h;
static char where[64];

/* the launcher's colours (its trade window) */
static const Rgba C_WINE_A = {86, 26, 57, 250}, C_WINE_B = {114, 22, 98, 250}, C_GOLD = {255, 199, 90, 255}, C_GOLD_EDGE = {184, 127, 37, 255};
static const Rgba C_INK = {59, 25, 48, 255}, C_MUTED = {127, 100, 118, 255}, C_CARD = {251, 248, 250, 252}, C_SOFT = {243, 236, 243, 255};
static const Rgba C_LINE = {232, 223, 232, 255}, C_WHITE = {255, 255, 255, 255}, C_PALE = {243, 220, 239, 255}, C_GOOD = {24, 118, 87, 255};
static const Rgba C_GOOD_BG = {227, 244, 236, 255}, C_UP = {196, 71, 27, 255}, C_DOWN = {61, 107, 199, 255}, C_MALE = {61, 107, 199, 255}, C_FEMALE = {209, 66, 122, 255};
/* the P*DA's: deep blue glass */
static const Rgba C_PDA_A = {14, 40, 68, 246}, C_PDA_B = {8, 24, 44, 246}, C_PDA_EDGE = {96, 200, 255, 255}, C_PDA_TEXT = {214, 236, 255, 255};

static Rgba type_colour(const char* t)
{
    static const struct { const char* name; u8 r, g, b; } types[] = {
        {"normal", 138, 138, 120}, {"fire", 212, 86, 30}, {"water", 58, 114, 208}, {"grass", 75, 154, 53}, {"electric", 196, 149, 8},
        {"psychic", 209, 66, 122}, {"ice", 63, 159, 168}, {"dragon", 90, 53, 214}, {"dark", 84, 67, 58}, {"fighting", 168, 44, 36},
        {"poison", 140, 58, 140}, {"ground", 168, 132, 58}, {"flying", 122, 104, 200}, {"bug", 132, 146, 28}, {"rock", 146, 124, 48},
        {"ghost", 92, 74, 132}, {"steel", 127, 127, 150}};
    for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
        size_t k = 0;
        while (types[i].name[k] && t[k] && (t[k] | 0x20) == types[i].name[k]) k++;
        if (!types[i].name[k] && (!t[k] || t[k] == ' ' || t[k] == '/')) return (Rgba){types[i].r, types[i].g, types[i].b, 255};
    }
    return (Rgba){138, 138, 120, 255};
}

static Rgba fade(Rgba c, float a) { c.a = (u8)(c.a * a); return c; }

/* a picture from the launcher fitted into the box at x, y (w x h), smoothly scaled */
static void picture(Canvas* c, const Art* a, float x, float y, float w, float h, float alpha)
{
    if (!a->px || a->w <= 0) return;
    const float s = fminf(w / a->w, h / a->h), dw = a->w * s, dh = a->h * s, ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;
    for (int py = (int)floorf(oy); py < (int)ceilf(oy + dh); py++)
        for (int px = (int)floorf(ox); px < (int)ceilf(ox + dw); px++) {
            const float u = (px + 0.5f - ox) / s - 0.5f, v = (py + 0.5f - oy) / s - 0.5f;
            const int x0 = (int)floorf(u), y0 = (int)floorf(v);
            const float fx = u - x0, fy = v - y0;
            float acc[4] = {0, 0, 0, 0}, wsum = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const int sx = x0 + i < 0 ? 0 : x0 + i >= a->w ? a->w - 1 : x0 + i, sy = y0 + j < 0 ? 0 : y0 + j >= a->h ? a->h - 1 : y0 + j;
                    const float wt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                    const u8* p = a->px + ((size_t)sy * a->w + sx) * 4;
                    const float pa = p[3] / 255.0f * wt;   /* weighted by alpha: no dark fringes */
                    acc[0] += p[0] * pa; acc[1] += p[1] * pa; acc[2] += p[2] * pa; acc[3] += pa; wsum += wt;
                }
            if (acc[3] <= 0.001f) continue;
            const Rgba col = {(u8)(acc[0] / acc[3]), (u8)(acc[1] / acc[3]), (u8)(acc[2] / acc[3]), 255};
            blend(c, px, py, col, acc[3] / (wsum > 0 ? wsum : 1) * alpha);
        }
}

static int strcasecmp_ascii(const char* a, const char* b)
{
    for (;; a++, b++) {
        const int x = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a, y = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
        if (x != y || !x) return x - y;
    }
}

static const char* place_line(void) { return where[0] ? where : "In your save"; }
static const char* sender(void) { return show.from[0] ? show.from : "a Trainer"; }
static int shadowtrade(void) { return !strcmp(show.kind, "shadowtrade"); }
static int between_games(void) { return !strcmp(show.kind, "local"); }   /* your Colosseum save and your XD save (local-trades.js) */

static u8* pixels;
static size_t pixels_cap;
static Canvas canvas(int w, int h)
{
    const size_t need = (size_t)w * h * 4;
    if (need > pixels_cap) { free(pixels); pixels = (u8*)malloc(need); pixels_cap = pixels ? need : 0; }
    if (pixels) memset(pixels, 0, need);
    return (Canvas){pixels, w, h};
}

/* the notice: a bar at the top, sliding down and fading in, then out */
static void draw_toast(int pw, int ph, float t /* 0..1 shown */)
{
    const float u = ph / 720.0f, W = fminf(600 * u, pw - 24 * u), H = 104 * u, m = 14 * u;
    Canvas c = canvas((int)ceilf(W + 2 * m), (int)ceilf(H + 2 * m));
    if (!c.px) return;
    const float a = t;
    /* shadow, then the glass */
    for (int i = 4; i >= 1; i--) round_rect(&c, m - i * 2 * u, m - i * u, m + W + i * 2 * u, m + H + i * 3 * u, 22 * u, fade((Rgba){0, 8, 20, 40}, a), NULL);
    round_rect(&c, m, m, m + W, m + H, 20 * u, fade(C_PDA_EDGE, a * 0.85f), NULL);
    const Rgba pa = fade(C_PDA_A, a), pb = fade(C_PDA_B, a);
    round_rect(&c, m + 1.5f * u, m + 1.5f * u, m + W - 1.5f * u, m + H - 1.5f * u, 19 * u, pa, &pb);
    /* the Pokemon in a round window */
    const float r = 40 * u, cx = m + 18 * u + r, cy = m + H / 2;
    round_rect(&c, cx - r, cy - r, cx + r, cy + r, r, fade((Rgba){226, 242, 255, 255}, a), &(Rgba){168, 206, 236, (u8)(255 * a)});
    picture(&c, &art[0], cx - r + 4 * u, cy - r + 4 * u, 2 * r - 8 * u, 2 * r - 8 * u, a);
    const float tx = cx + r + 18 * u;
    text(&c, tx, m + 30 * u, 13 * u, fade(C_GOLD, a), 0, shadowtrade() ? "P\xE2\x98\x85" "DA  \xC2\xB7  SHADOWTRADE" : between_games() ? "P\xE2\x98\x85" "DA  \xC2\xB7  TRADE BETWEEN YOUR GAMES" : "P\xE2\x98\x85" "DA  \xC2\xB7  ONLINE TRADE");
    char line[160];
    snprintf(line, sizeof line, "%s arrived!", show.nickname);
    text(&c, tx, m + 60 * u, 25 * u, fade(C_WHITE, a), 0, line);
    snprintf(line, sizeof line, "From %s  \xC2\xB7  %s", sender(), place_line());
    text(&c, tx, m + 86 * u, 15 * u, fade(C_PDA_TEXT, a), 0, line);
    GXPC_GamePanel(c.px, c.w, c.h, 0);
    GXPC_GamePanelTop((int)(4 * u + t * 10 * u));   /* (dropping in as it fades in) */
}

/* the gender symbols, drawn (the typeface has none): a ring with a cross below (female) or an arrow up and right (male) */
static void dot(Canvas* c, float x, float y, float r, Rgba col) { round_rect(c, x - r, y - r, x + r, y + r, r, col, NULL); }
static void gender_mark(Canvas* c, float x, float base, float u, int female, Rgba col, Rgba bg)
{
    const float r = 6.5f * u, t = 2.2f * u, cx = x + r + t, cy = female ? base - 13 * u : base - 8 * u;
    if (female) {
        rect(c, cx - t / 2, cy + r, cx + t / 2, cy + r + 8 * u, col);
        rect(c, cx - 4 * u, cy + r + 3.5f * u, cx + 4 * u, cy + r + 3.5f * u + t, col);
    } else {
        const float tx = cx + r * 0.62f + 7.5f * u, ty = cy - r * 0.62f - 7.5f * u;
        for (float k = 0; k <= 7.5f * u; k += 0.4f * u) dot(c, tx - k, ty + k, t / 2, col);   /* the shaft */
        rect(c, tx - 5.5f * u, ty - t / 2, tx + t / 2, ty + t / 2, col);                       /* the head: across */
        rect(c, tx - t / 2, ty - t / 2, tx + t / 2, ty + 5.5f * u, col);                       /* and down */
    }
    dot(c, cx, cy, r + t / 2, col);
    dot(c, cx, cy, r - t / 2, bg);
}

static void chip(Canvas* c, float x, float base, float u, const char* label, Rgba col)
{
    const float w = text_width(label, 12 * u) + 16 * u;
    round_rect(c, x, base - 16 * u, x + w, base + 5 * u, 6 * u, col, NULL);
    text(c, x + w / 2, base, 12 * u, C_WHITE, 1, label);
}

static void draw_card(int pw, int ph)
{
    const float u = fminf(ph / 760.0f, pw / 1100.0f), W = 780 * u, H = 560 * u;
    Canvas c = canvas((int)ceilf(W), (int)ceilf(H));
    if (!c.px) return;
    const int evolved = evolved_now && show.evolved_species[0];
    const char* species = evolved ? show.evolved_species : show.species;
    const char* types = evolved && show.evolved_types[0] ? show.evolved_types : show.types;
    const int* stats = evolved && show.has_evolved_stats ? show.evolved_stats : show.stats;
    const int hp = evolved && show.has_evolved_stats ? show.evolved_hp : show.hp;
    const char* ability = evolved && show.evolved_ability[0] ? show.evolved_ability : show.ability;
    /* a Pokemon still called by its species' name takes the new one when it evolves, as in the game */
    char name[48];
    snprintf(name, sizeof name, "%s", show.nickname);
    if (evolved && !strcasecmp_ascii(show.nickname, show.species))
        for (size_t i = 0; i < sizeof name - 1 && (name[i] = show.evolved_species[i]); i++) name[i] = (char)(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i]);
    char line[200];
    /* the card, its band */
    round_rect(&c, 0, 0, W, H, 22 * u, C_CARD, NULL);
    round_rect(&c, 0, 0, W, 96 * u, 22 * u, C_WINE_A, &C_WINE_B);
    rect(&c, 0, 70 * u, W, 96 * u, C_WINE_B);
    const float pad = 30 * u;
    text(&c, pad, 34 * u, 13 * u, C_GOLD, 0, evolved ? "TRADE COMPLETE  \xC2\xB7  EVOLVED" : "TRADE COMPLETE");
    snprintf(line, sizeof line, where[0] && strstr(where, "party") ? "%s joined your party!" : "%s is in your PC!", name);
    text(&c, pad, 70 * u, 28 * u, C_WHITE, 0, line);
    snprintf(line, sizeof line, "From %s", sender());
    text(&c, W - pad, 34 * u, 14 * u, C_PALE, 2, line);
    text(&c, W - pad, 60 * u, 13 * u, C_PALE, 2, shadowtrade() ? "via Shadowtrade" : between_games() ? "Between your games" : "Online Trade");
    /* left: the Pokemon */
    const float sx = pad, sy = 118 * u, ss = 176 * u;
    round_rect(&c, sx, sy, sx + ss, sy + ss, 24 * u, C_WHITE, &(Rgba){226, 214, 226, 255});
    picture(&c, &art[evolved && art[1].px ? 1 : 0], sx + 10 * u, sy + 10 * u, ss - 20 * u, ss - 20 * u, 1);
    if (show.shiny) text(&c, sx + ss - 14 * u, sy + 28 * u, 20 * u, (Rgba){211, 155, 26, 255}, 2, "\xE2\x98\x85");
    float ny = sy + ss + 34 * u;
    text(&c, sx, ny, 24 * u, C_INK, 0, name);
    const float nw = text_width(name, 24 * u);
    if (show.gender[0] == 'M' || show.gender[0] == 'F') gender_mark(&c, sx + nw + 6 * u, ny, u, show.gender[0] == 'F', show.gender[0] == 'F' ? C_FEMALE : C_MALE, C_CARD);
    snprintf(line, sizeof line, "%s  \xC2\xB7  Lv. %d", species, show.level);
    text(&c, sx, ny + 24 * u, 14 * u, C_MUTED, 0, line);
    float cx = sx;
    char tbuf[48];
    snprintf(tbuf, sizeof tbuf, "%s", types);
    for (char* t = strtok(tbuf, " "); t; t = strtok(NULL, " ")) { chip(&c, cx, ny + 54 * u, u, t, type_colour(t)); cx += text_width(t, 12 * u) + 22 * u; }
    if (show.shadow && !evolved) {
        const char* tag = "Shadow Pok\xC3\xA9mon: purify it";
        const float w = text_width(tag, 13 * u) + 20 * u;
        round_rect(&c, sx, ny + 68 * u, sx + w, ny + 92 * u, 12 * u, (Rgba){91, 44, 131, 255}, NULL);
        text(&c, sx + 10 * u, ny + 85 * u, 13 * u, C_WHITE, 0, tag);
    }
    if (evolved) {
        snprintf(line, sizeof line, "Evolved from %s!", show.species);
        const float w = text_width(line, 13 * u) + 20 * u;
        round_rect(&c, sx, ny + 68 * u, sx + w, ny + 92 * u, 12 * u, C_GOOD_BG, NULL);
        text(&c, sx + 10 * u, ny + 85 * u, 13 * u, C_GOOD, 0, line);
    }
    /* right: facts, stats, moves */
    const float rx = sx + ss + 30 * u, rw = W - pad - rx;
    const char* labels[3] = {"NATURE", "ABILITY", "HELD ITEM"};
    const char* values[3] = {show.nature, ability, show.item};
    const float fw = (rw - 12 * u) / 3;
    for (int i = 0; i < 3; i++) {
        const float fx = rx + i * (fw + 6 * u);
        round_rect(&c, fx, sy, fx + fw, sy + 48 * u, 10 * u, C_SOFT, NULL);
        text(&c, fx + 10 * u, sy + 18 * u, 10 * u, C_MUTED, 0, labels[i]);
        char v[64];
        snprintf(v, sizeof v, "%s", values[i][0] ? values[i] : "?");
        while (strlen(v) > 3 && text_width(v, 14 * u) > fw - 18 * u) { v[strlen(v) - 1] = 0; }
        text(&c, fx + 10 * u, sy + 38 * u, 14 * u, C_INK, 0, v);
    }
    static const char* names[6] = {"HP", "Atk", "Def", "SpA", "SpD", "Spe"};
    static const Rgba bars[6] = {{63, 185, 132, 255}, {226, 102, 58, 255}, {217, 165, 28, 255}, {75, 127, 224, 255}, {58, 166, 160, 255}, {216, 80, 138, 255}};
    int top = 150;
    for (int i = 0; i < 6; i++) if (stats[i] > top) top = stats[i];
    float y = sy + 74 * u;
    text(&c, rx + rw, y - 4 * u, 10 * u, C_MUTED, 2, "IV");
    for (int i = 0; i < 6; i++) {
        const float by = y + 6 * u + i * 21 * u;
        const Rgba nc = i && show.up == i ? C_UP : i && show.down == i ? C_DOWN : C_INK;
        text(&c, rx, by + 5 * u, 13 * u, nc, 0, names[i]);
        if (i == 0) snprintf(line, sizeof line, "%d/%d", hp, stats[0]); else snprintf(line, sizeof line, "%d", stats[i]);
        text(&c, rx + 100 * u, by + 5 * u, 13 * u, C_INK, 2, line);
        const float bx = rx + 112 * u, bw = rw - 112 * u - 34 * u;
        round_rect(&c, bx, by - 4 * u, bx + bw, by + 4 * u, 4 * u, C_SOFT, NULL);
        const float f = stats[i] > 0 ? fminf(1.0f, (float)stats[i] / top) : 0;
        if (f > 0) round_rect(&c, bx, by - 4 * u, bx + fmaxf(8 * u, bw * f), by + 4 * u, 4 * u, bars[i], NULL);
        snprintf(line, sizeof line, "%d", show.ivs[i]);
        text(&c, rx + rw, by + 5 * u, 12 * u, show.ivs[i] == 31 ? C_GOOD : C_MUTED, 2, line);
    }
    y += 6 * u + 6 * 21 * u + 6 * u;
    const float mw = (rw - 8 * u) / 2, mh = 44 * u;
    for (int i = 0; i < 4; i++) {
        const float mx = rx + (i % 2) * (mw + 8 * u), my = y + (i / 2) * (mh + 8 * u);
        if (i >= show.nmoves) { round_rect(&c, mx, my, mx + mw, my + mh, 10 * u, C_SOFT, NULL); text(&c, mx + mw / 2, my + 28 * u, 14 * u, C_MUTED, 1, "\xE2\x80\x94"); continue; }
        const Move* mv = &show.moves[i];
        round_rect(&c, mx, my, mx + mw, my + mh, 10 * u, type_colour(mv->type), NULL);
        text(&c, mx + 10 * u, my + 19 * u, 14 * u, C_WHITE, 0, mv->name);
        text(&c, mx + 10 * u, my + 37 * u, 11 * u, fade(C_WHITE, 0.9f), 0, mv->type);
        snprintf(line, sizeof line, "PP %d/%d", mv->pp, mv->max);
        text(&c, mx + mw - 10 * u, my + 37 * u, 11 * u, fade(C_WHITE, 0.9f), 2, line);
    }
    /* the foot: where it went, and the two choices */
    const float fy = H - 62 * u;
    rect(&c, pad, fy - 14 * u, W - pad, fy - 13 * u, C_LINE);
    text(&c, pad, fy + 22 * u, 14 * u, C_MUTED, 0, place_line());
    const char* opts[2] = {"Open PC", "Close"};
    float bx = W - pad;
    for (int i = 1; i >= 0; i--) {
        const float w = text_width(opts[i], 16 * u) + 44 * u, x0 = bx - w;
        if (choice == i) {
            round_rect(&c, x0, fy + 3 * u, bx, fy + 45 * u, 12 * u, C_GOLD_EDGE, NULL);
            round_rect(&c, x0, fy, bx, fy + 41 * u, 12 * u, C_GOLD, NULL);
            text(&c, x0 + w / 2, fy + 27 * u, 16 * u, (Rgba){74, 24, 55, 255}, 1, opts[i]);
        } else {
            round_rect(&c, x0, fy, bx, fy + 41 * u, 12 * u, C_LINE, NULL);
            round_rect(&c, x0 + 1.5f * u, fy + 1.5f * u, bx - 1.5f * u, fy + 39.5f * u, 11 * u, C_WHITE, NULL);
            text(&c, x0 + w / 2, fy + 27 * u, 16 * u, C_INK, 1, opts[i]);
        }
        bx = x0 - 10 * u;
    }
    GXPC_GamePanelTop(-1);
    GXPC_GamePanel(c.px, c.w, c.h, 0x1A0A1690u);
}

static void hide(void)
{
    GXPC_GamePanel(NULL, 0, 0, 0);
    GXPC_GamePanelTop(-1);
}

/* PADRead, controller 1 (host/pad.cpp): 1 while the card has the controller (the game sees it idle) */
static u32 record_until;   /* COLO_ARRIVAL_RECORD: when the recording stops (0: not recording) */
static void record_start(void)
{
    const char* e = getenv("COLO_ARRIVAL_RECORD");
    if (!e || atoi(e) <= 0) return;
    GXPC_WindowRecord(atoi(e));
    record_until = 0xFFFFFFFFu;
}
/* the arrival is done (each game's arrive, back in the field): the recording goes on a little, then stops */
void colo_arrival_done(void) { if (record_until) record_until = VIGetRetraceCount() + 200; }

int colo_arrival_pad(u16 buttons, int sx, int sy)
{
    if (record_until && record_until != 0xFFFFFFFFu && (s32)(VIGetRetraceCount() - record_until) >= 0) { record_until = 0; GXPC_WindowRecord(0); }
    if (mode == MODE_NONE) {
        if (!draining) return 0;
        if (!(buttons & (B_A | B_B | B_START | B_LEFT | B_RIGHT))) draining = 0;
        return 1;
    }
    const u32 now = VIGetRetraceCount();
    u16 held = buttons;
    if (sx <= -STICK) held |= B_LEFT;
    if (sx >= STICK) held |= B_RIGHT;
    held &= B_LEFT | B_RIGHT | B_A | B_B | B_START;
    static int test_wait = 90;
    if (test_a == -1) {
        const char* t = getenv("COLO_ARRIVAL_TEST");
        test_a = t ? (strstr(t, "pc") ? 2 : 1) : 0;
        if (t && strchr(t, ':')) test_wait = atoi(strchr(t, ':') + 1);   /* "pc:300": how long the card stays, in retraces */
    }
    int pw = 0, ph = 0;
    GXPC_GamePanelSize(&pw, &ph);
    const int sized = pw > 0 && ph > 0, resized = (u32)pw != sig_w || (u32)ph != sig_h;
    sig_w = (u32)pw; sig_h = (u32)ph;
    if (mode == MODE_TOAST) {
        /* the toast doesn't take the controller: A only hurries it along */
        const u32 age = now - started;
        if ((buttons & B_A) && !(last_held & B_A) && age > TOAST_IN && !skip_at) skip_at = now;
        last_held = buttons;
        const u32 out_at = skip_at ? skip_at : started + TOAST_IN + TOAST_HOLD;
        float t = age < TOAST_IN ? (float)age / TOAST_IN : 1.0f;
        if (now >= out_at) t = 1.0f - (float)(now - out_at) / TOAST_OUT;
        if (t <= 0) { mode = MODE_NONE; hide(); return 0; }
        if (sized) draw_toast(pw, ph, t * t * (3 - 2 * t));
        return 0;
    }
    /* the card */
    if (fresh) { if (held) held = 0, last_held = 0; else fresh = 0; }
    const u16 pressed = (now - started < CARD_LOCK || fresh) ? 0 : held & ~last_held;
    last_held = held;
    u16 act = pressed;
    if (test_a == 2 && choice && now - started == CARD_LOCK + (u32)test_wait / 2) act |= B_LEFT;   /* (to Open PC, as a player would) */
    if (test_a > 0 && now - started == CARD_LOCK + (u32)test_wait) { if (test_a == 2) choice = 0; act |= B_A; }
    if (act & (B_LEFT | B_RIGHT)) { choice ^= 1; dirty = 1; sound(1); }
    if (act & (B_B | B_START)) { choice = 1; sound(3); }
    if (act & (B_A | B_B | B_START)) {
        if (act & B_A) sound(2);
        mode = MODE_NONE;
        draining = 1;
        hide();
        colo_log("arrival: the card closed: %s (frame %u)\n", choice ? "close" : "open pc", GXPC_FrameCount());
        return 1;
    }
    if (sized && (dirty || resized)) { dirty = 0; draw_card(pw, ph); }
    return 1;
}

/* the notice, until it has gone (the field's event holds the player meanwhile); `yield` lets the game run a frame */
void colo_arrival_toast(const char* place, void (*yield)(void))
{
    snprintf(where, sizeof where, "%s", place ? place : "");
    mode = MODE_TOAST;
    record_start();
    started = VIGetRetraceCount();
    skip_at = 0;
    last_held = 0xFFFF;
    sound(0);
    colo_log("arrival: the notice for %s from %s (retrace %u, frame %u)\n", show.nickname, sender(), started, GXPC_FrameCount());
    const u32 limit = started + TOAST_IN + TOAST_HOLD + TOAST_OUT + 600;   /* (no PADRead for that long: let it go) */
    while (mode == MODE_TOAST && !colo_quit && (s32)(VIGetRetraceCount() - limit) < 0) yield();
    if (mode == MODE_TOAST) { mode = MODE_NONE; hide(); }
}

/* the card: 1 when the player picked Open PC */
int colo_arrival_card(int evolved, const char* place, void (*yield)(void))
{
    snprintf(where, sizeof where, "%s", place ? place : "");
    evolved_now = evolved;
    choice = 1;
    fresh = 1;
    dirty = 1;
    sig_w = sig_h = 0;
    last_held = 0;
    started = VIGetRetraceCount();
    mode = MODE_CARD;
    sound(0);
    colo_log("arrival: the card for %s%s (retrace %u, frame %u)\n", show.nickname, evolved ? " (evolved)" : "", started, GXPC_FrameCount());
    while (mode == MODE_CARD && !colo_quit) yield();
    if (mode == MODE_CARD) { mode = MODE_NONE; hide(); }
    return choice == 0;
}

int colo_arrival_showing(void) { return mode != MODE_NONE; }

/* the PC is open from the card (each game's open_pc): the test aid presses B there to leave it */
int colo_arrival_pc;
