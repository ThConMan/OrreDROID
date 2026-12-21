/* Exp All's EXP panel (host/gameplay.c's Exp All, both games): after a knockout, every Pokemon given EXP shows in one
 * panel at the left of the screen, as Pokemon Scarlet and Violet show it: a row each with its name and gender, its level,
 * an EXP bar that fills (and starts again at each level gained, the level going up with a flash) and the EXP it gained,
 * its face picture faded behind. When a Pokemon levels up, a modern level-up stat box (as in Sword/Shield and Let's Go)
 * opens on the right beside the highlighted row, showing its level jump and all six stats (old -> new and +gain) in one
 * view, advancing on A or B. Multi-level jumps fold into one card unless an intermediate level has a move to learn, in
 * which case the panel clears cleanly for the game's move-learning prompt first.
 *
 * The award notes each Pokemon's EXP and before-stats first (colo_exp_panel_note, from host/gameplay.c's
 * colo_exp_all_note), then shows the party EXP bar animation (colo_exp_panel_show) while the battle waits, frame by frame
 * (fightMainWaitFrame). As the game then applies EVs and levels up each Pokemon one at a time, colo_exp_panel_levelup
 * reads the game's own updated stats (including EVs gained from the knockout, Gen 4-6/pack base stats and Shedinja's HP
 * rule) and displays the stat-difference card before the move check runs.
 *
 * The faces are the game's menu faces (as host/starters.c draws them): asked of the game's face loader when the panel
 * opens (most are loaded already, the battle's own menus use them) and read out of the loaded texture into the panel's
 * picture, so a face arriving late fades in. The loader's reads asked for here finish before the battle goes on.
 *
 * It is the port's own drawing (host/panelkit.h, GXPC_GamePanel): without a window (SMS_HEADLESS) nothing shows, and the
 * battle waits the same frames. A held A shortens the wait once the bars are full; A or B dismisses each stat card
 * (swallowed by colo_exp_panel_pad so the press never leaks into battle menus). COLO_EXP_LOG=1 logs each row and stat
 * difference. */
#include "panelkit.h"
#include <stdlib.h>
#include <time.h>

void GXPC_GamePanel(const u8* rgba, int width, int height, u32 dim);
void GXPC_GamePanelSize(int* w, int* h);
void GXPC_GamePanelTop(int y);
void GXPC_GamePanelLeft(int x);
extern volatile u16 colo_pad_now;   /* pad.cpp: controller 1 as the game sees it */

extern void fightMainWaitFrame(u32 frames);
extern gptr fightPokemonGetPokemonPtr(gptr fp);
extern gptr fightPokemonGetNicknamePtr(gptr fp);
extern u32 figthPokemonGetLevel(gptr fp);
extern u32 figthPokemonGetExp(gptr fp);
extern u32 fightPokemonGetLevelToExp(gptr fp, u32 level);
extern u32 pokemonGetStatus(gptr pokemon, u32 id, u32 field, u32 sub);
#if COLO_XD
extern u8 pokemonGetOboeWazaDataBanme(gptr pokemon, u8 level);
extern s32 menuFaceLoadFromID(u16 key, gptr callback, gptr arg);
extern s8 menuFaceSearchEnable(u16 key);
extern u32 menuFaceGetTexID(u16 key);
extern gptr GSresGetResourceAllGroup(u32 id);
extern void soundOpenPlayME(u32 id, u32 a, u32 volume);
#define UNOWN_FACE_A 0x305          /* unknown_face_id_tbl[0].a, menuFace.cpp */
#else
extern u32 pokemonGetOboeWazaDataBanme(gptr pokemon, u32 level);
extern u16 menuFaceRequestPokemon(u16 key, gptr callback, u32 arg);
extern s8 menuFaceIsReady(u16 key);
extern gptr _menuFaceBiosGetPtr__FUs(u16 key);
extern gptr GSresFindById(gptr res);
extern void soundPlayFanfare(u32 id, u32 a, u32 volume);
#define UNOWN_FACES 0x8035B478u     /* lbl_8035B478: Unown's face per form, normal and shiny */
#endif

enum {
    ST_SPECIES = 0x6E, ST_SEX = 0xBA, ST_FACE = 0x5B,
    ST_HP = 0x87, ST_ATK = 0x88, ST_DEF = 0x89, ST_SPA = 0x8A, ST_SPD = 0x8B, ST_SPE = 0x8C,
    MAX_ROWS = 6, FACE_PX = 64, FACE_TEXELS = 0x2A, MAX_LEVEL = 100, LEARNSET_MAX = 20,
    B_A = 0x0100, B_B = 0x0200,
};
enum {
    T_IN = 10, T_FILL_MIN = 50, T_FILL_LEVEL = 18, T_FILL_MAX = 140,
    T_HOLD = 60, T_HOLD_A = 12, T_HOLD_LVL = 18, T_OUT = 10, T_FLASH = 24,
    T_STAT_IN = 10, T_STAT_LOCK = 10, T_STAT_OUT = 8,
};

typedef struct {
    gptr fp;
    u32 gain, level0, exp0, level1, exp1, sex, species;
    u32 level_prev;
    u16 stats_prev[6];
    int lvup_ord;            /* 1-based index among rows that level up; 0 if none */
    u32 at[MAX_LEVEL + 2];   /* the EXP each level starts at, level0 to level1 + 1 (at[l - level0]) */
    char name[40];
    u16 face_key;
    int face_state;          /* 0 none, 1 asked for, 2 read */
    u8 face[FACE_PX * FACE_PX * 4];
} Row;

typedef struct {
    int row_idx;
    u32 lv_from, lv_to;
    u16 old_s[6], new_s[6];
    int ord, total;
    int is_last;
    float alpha, slide;
} StatCard;

static Row rows[MAX_ROWS];
static int n_rows;
static int n_lvup_rows;
static int last_lvup_row = -1;
static int panel_up;
static int stats_enabled;

static volatile int pad_capture;
static volatile int pad_draining;
static volatile u16 pad_buttons;

/* PADRead, controller 1 (host/pad.cpp): 1 while a stat card has the controller or drains its closing press */
int colo_exp_panel_pad(u16 buttons)
{
    if (pad_capture) {
        pad_buttons = buttons;
        return 1;
    }
    if (pad_draining) {
        if (!(buttons & (B_A | B_B))) pad_draining = 0;
        return 1;
    }
    return 0;
}

static int logging(void)
{
    static int log = -1;
    if (log < 0) { const char* e = getenv("COLO_EXP_LOG"); log = e && *e && strcmp(e, "0"); }
    return log;
}

/* ---- the game's text, stats and faces ---- */

/* a name as the game stores it (UTF-16, big-endian; FFFF and a byte: a control, left out) as UTF-8 */
static void name_of(gptr s, char* out, size_t size)
{
    size_t n = 0;
    for (u32 i = 0; s && i < 24 && n + 4 < size; i++) {
        u32 c = rd16(s + i * 2);
        if (!c) break;
        if (c == 0xFFFF) { i++; continue; }   /* (its control byte follows in the next half) */
        if (c < 0x80) out[n++] = (char)c;
        else if (c < 0x800) { out[n++] = (char)(0xC0 | c >> 6); out[n++] = (char)(0x80 | (c & 0x3F)); }
        else { out[n++] = (char)(0xE0 | c >> 12); out[n++] = (char)(0x80 | (c >> 6 & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[n] = 0;
}

static void read_stats(gptr fp, u16 out[6])
{
    static const u32 fields[6] = { ST_HP, ST_ATK, ST_DEF, ST_SPA, ST_SPD, ST_SPE };
    gptr pokemon = fp ? fightPokemonGetPokemonPtr(fp) : 0;
    for (int i = 0; i < 6; i++) out[i] = pokemon ? (u16)(pokemonGetStatus(pokemon, 0, fields[i], 0) & 0xFFFF) : 0;
}

static int has_learnset_move(gptr fp, u32 level)
{
    gptr pokemon = fp ? fightPokemonGetPokemonPtr(fp) : 0;
    if (!pokemon) return 0;
#if COLO_XD
    return pokemonGetOboeWazaDataBanme(pokemon, (u8)level) < LEARNSET_MAX;
#else
    return pokemonGetOboeWazaDataBanme(pokemon, level) < LEARNSET_MAX;
#endif
}

extern gptr colo_pokemon_display_name(gptr pokemon, gptr fallback);
#if COLO_XD
extern u16 menuFaceGetID(gptr pokemon);
#else
extern u16 pokemonGetFaceSpriteId(gptr pokemon);
#endif
static u16 face_key(gptr pokemon, u32 species)
{
    if (pokemon) {
#if COLO_XD
        u16 k = menuFaceGetID(pokemon);
#else
        u16 k = pokemonGetFaceSpriteId(pokemon);
#endif
        if (k) return k;
    }
#if COLO_XD
    if (species == 0xC9) return UNOWN_FACE_A;
#else
    if (species == 0xC9) return rd16(UNOWN_FACES);   /* Unown A */
#endif
    return (u16)pokemonGetStatus(0, species, ST_FACE, 0);
}

static int face_ready(u16 key)
{
#if COLO_XD
    return menuFaceSearchEnable(key) == 1;
#else
    return menuFaceIsReady(key) == 1;
#endif
}

static void ask_face(u16 key)
{
#if COLO_XD
    menuFaceLoadFromID(key, 0, 0);
#else
    menuFaceRequestPokemon(key, 0, 0);
#endif
}

/* the loader's texture for a loaded face: a GStexture (width, height, format, TLUT format; its texels and TLUT at
 * +0x28 and +0x48), as both games keep it */
static gptr face_texture(u16 key)
{
#if COLO_XD
    u32 id = menuFaceGetTexID(key);
    return id ? GSresGetResourceAllGroup(id) : 0;
#else
    gptr res = _menuFaceBiosGetPtr__FUs(key);
    return res ? GSresFindById(res) : 0;
#endif
}

/* one colour of a 16-bit GX value: IA8 (0), RGB565 (1) or RGB5A3 (2) */
static void colour16(u32 v, int kind, u8* o)
{
    if (kind == 0) { o[0] = o[1] = o[2] = (u8)(v & 0xFF); o[3] = (u8)(v >> 8); return; }
    if (kind == 1) { o[0] = (u8)((v >> 11 & 31) * 255 / 31); o[1] = (u8)((v >> 5 & 63) * 255 / 63); o[2] = (u8)((v & 31) * 255 / 31); o[3] = 255; return; }
    if (v & 0x8000) { o[0] = (u8)((v >> 10 & 31) * 255 / 31); o[1] = (u8)((v >> 5 & 31) * 255 / 31); o[2] = (u8)((v & 31) * 255 / 31); o[3] = 255; }
    else { o[0] = (u8)((v >> 8 & 15) * 17); o[1] = (u8)((v >> 4 & 15) * 17); o[2] = (u8)((v & 15) * 17); o[3] = (u8)((v >> 12 & 7) * 255 / 7); }
}

/* a GX texture's first level (its face: the first 42x42 texels) into RGBA, scaled to FACE_PX square (nearest): the formats a face can be in (C4, C8 with
 * their TLUT; I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8). 0: a format not read here. */
static int read_texture(gptr tex, u8* out)
{
    static const s8 gx_of[256] = { [0x00] = 8, [0x01] = 9, [0x40] = 0, [0x41] = 2, [0x42] = 1, [0x43] = 3, [0x44] = 4,
                                   [0x45] = 6, [0x90] = 5, [0x30] = 10, [0xB0] = 14 };
    const u32 w = rd16(tex), h = rd16(tex + 2), gsfmt = rd32(tex + 8) & 0xFF, tlutfmt = rd32(tex + 0xC);
    const gptr data = rd32(tex + 0x28), tlut = rd32(tex + 0x48);
    const int fmt = (gsfmt == 0x40) ? 0 : gx_of[gsfmt] ? gx_of[gsfmt] : -1;
    if (fmt < 0 || fmt == 10 || fmt == 14 || !data || !w || !h || w > 512 || h > 512) return 0;
    static const u8 tw[] = { 8, 8, 8, 4, 4, 4, 4, 0, 8, 8 }, th[] = { 8, 4, 4, 4, 4, 4, 4, 0, 8, 4 }, bpp[] = { 4, 8, 8, 16, 16, 16, 32, 0, 4, 8 };
    const int tile_w = tw[fmt], tile_h = th[fmt], cols = (int)(w + tile_w - 1) / tile_w;
    const int tl = tlutfmt == 1 ? 0 : tlutfmt == 2 ? 1 : 2;
    const u32 tile_bytes = fmt == 6 ? 64 : 32;
    /* the face is the texture's first 42x42 texels, as the game draws one (_menuFaceDispFromID, XD's faceDrawPokemon):
     * most faces are 42x84 with the shiny one below, but some (Bulbasaur, Teddiursa, Sneasel) are 84x84, four
     * pictures with the shiny ones in the bottom half */
    const u32 side = w < FACE_TEXELS || h < FACE_TEXELS ? (w < h ? w : h) : FACE_TEXELS;
    for (int oy = 0; oy < FACE_PX; oy++)
        for (int ox = 0; ox < FACE_PX; ox++) {
            const u32 x = (u32)ox * side / FACE_PX, y = (u32)oy * side / FACE_PX;
            const u32 tile = (y / tile_h) * cols + x / tile_w, lx = x % tile_w, ly = y % tile_h, i = ly * tile_w + lx;
            const gptr t = data + tile * tile_bytes;
            u8* o = out + (oy * FACE_PX + ox) * 4;
            u32 v;
            switch (fmt) {
            case 0: v = rd8(t + i / 2); v = (i & 1) ? v & 15 : v >> 4; o[0] = o[1] = o[2] = o[3] = (u8)(v * 17); break;
            case 1: o[0] = o[1] = o[2] = o[3] = rd8(t + i); break;
            case 2: v = rd8(t + i); o[0] = o[1] = o[2] = (u8)((v & 15) * 17); o[3] = (u8)((v >> 4) * 17); break;
            case 3: colour16(rd16(t + i * 2), 0, o); break;
            case 4: colour16(rd16(t + i * 2), 1, o); break;
            case 5: colour16(rd16(t + i * 2), 2, o); break;
            case 6: o[3] = rd8(t + i * 2); o[0] = rd8(t + i * 2 + 1); o[1] = rd8(t + 32 + i * 2); o[2] = rd8(t + 32 + i * 2 + 1); break;
            case 8: if (!tlut) return 0; v = rd8(t + i / 2); v = (i & 1) ? v & 15 : v >> 4; colour16(rd16(tlut + v * 2), tl, o); break;
            case 9: if (!tlut) return 0; colour16(rd16(tlut + rd8(t + i) * 2), tl, o); break;
            default: return 0;
            }
        }
    (void)bpp;
    return 1;
}

static int update_faces(void)
{
    int changed = 0;
    for (int i = 0; i < n_rows; i++) {
        Row* r = &rows[i];
        if (r->face_state != 1 || !r->face_key || !face_ready(r->face_key)) continue;
        gptr tex = face_texture(r->face_key);
        r->face_state = tex && read_texture(tex, r->face) ? 2 : 3;
        if (r->face_state == 2) changed = 1;
        if (logging()) colo_log("exp panel: %s's face %s (key %u, format %x, %ux%u)\n", r->name, r->face_state == 2 ? "read" : "not readable",
                                r->face_key, tex ? rd32(tex + 8) : 0, tex ? rd16(tex) : 0, tex ? rd16(tex + 2) : 0);
    }
    return changed;
}

static void wait_pending_faces(void)
{
    /* the face reads asked for here end before the battle goes on (a read the next scene drops would hold the loader) */
    for (int k = 0; k < 120; k++) {
        int waiting = 0;
        for (int i = 0; i < n_rows; i++) if (rows[i].face_state == 1 && rows[i].face_key && !face_ready(rows[i].face_key)) waiting = 1;
        if (!waiting) break;
        fightMainWaitFrame(1);
    }
}

/* COLO_EXP_LOG's timings: the drawing, and each frame the panel was up (the game's frame and the drawing together) */
static double draw_ms, draw_ms_max, frame_ms, frame_ms_max, last_frame_at;
static int draws, frames_timed;
static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

/* a frame of the battle's, the panel up */
static void panel_frame(void)
{
    fightMainWaitFrame(1);
    if (!logging()) return;
    const double t = now_ms();
    if (last_frame_at > 0) { const double d = t - last_frame_at; frame_ms += d; frames_timed++; if (d > frame_ms_max) frame_ms_max = d; }
    last_frame_at = t;
}

static void forget_drawing(void);
static void hide_panel(void)
{
    if (logging() && draws)
        colo_log("exp panel timing: %d draws avg %.2f ms max %.2f ms; %d frames avg %.2f ms max %.2f ms\n", draws, draw_ms / draws, draw_ms_max,
                 frames_timed, frames_timed ? frame_ms / frames_timed : 0, frame_ms_max);
    draws = frames_timed = 0;
    draw_ms = draw_ms_max = frame_ms = frame_ms_max = last_frame_at = 0;
    GXPC_GamePanel(NULL, 0, 0, 0);
    GXPC_GamePanelTop(-1);   /* (back to the middle, for the other panels) */
    GXPC_GamePanelLeft(-1);
    panel_up = 0;
    forget_drawing();
}

/* ---- noting the award ---- */

void colo_exp_panel_begin(void)
{
    if (panel_up) hide_panel();
    pad_capture = 0;
    n_rows = 0;
    n_lvup_rows = 0;
    last_lvup_row = -1;
    stats_enabled = 0;
    forget_drawing();
}

void colo_exp_panel_note(gptr fp, u32 gain)
{
    if (n_rows >= MAX_ROWS || !fp) return;
    Row* r = &rows[n_rows++];
    memset(r, 0, sizeof *r - sizeof r->face);
    r->fp = fp;
    r->gain = gain;
    r->level0 = figthPokemonGetLevel(fp) & 0xFF;
    r->level_prev = r->level0;
    r->exp0 = figthPokemonGetExp(fp);
    read_stats(fp, r->stats_prev);
    gptr pokemon = fightPokemonGetPokemonPtr(fp);
    r->species = pokemon ? pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF : 0;
    r->sex = pokemon ? pokemonGetStatus(pokemon, 0, ST_SEX, 0) & 0xFF : 2;
    name_of(colo_pokemon_display_name(pokemon, fightPokemonGetNicknamePtr(fp)), r->name, sizeof r->name);
    /* where the game's award ends: its levels one at a time, none past 100, what is left over then lost */
    u32 level = r->level0, exp = r->exp0 + gain;
    r->at[0] = fightPokemonGetLevelToExp(fp, level);
    for (; level < MAX_LEVEL; level++) {
        const u32 next = fightPokemonGetLevelToExp(fp, level + 1);
        r->at[level + 1 - r->level0] = next;
        if (exp < next) break;
    }
    if (level >= MAX_LEVEL) { level = MAX_LEVEL; exp = r->at[MAX_LEVEL - r->level0]; r->at[MAX_LEVEL + 1 - r->level0] = exp; }
    r->level1 = level;
    r->exp1 = exp;
    if (r->level1 > r->level0) {
        r->lvup_ord = ++n_lvup_rows;
        last_lvup_row = n_rows - 1;
    }
    r->face_key = r->species ? face_key(pokemon, r->species) : 0;
    if (logging()) colo_log("exp panel: %s (species %u, sex %u) Lv. %u, EXP %u + %u -> Lv. %u, EXP %u\n", r->name, r->species, r->sex,
                            r->level0, r->exp0, gain, r->level1, r->exp1);
}

/* ---- drawing ---- */

static u8* pixels;
static size_t pixels_cap;
static Canvas canvas(int w, int h, int clear)
{
    const size_t need = (size_t)w * h * 4;
    if (need > pixels_cap) { free(pixels); pixels = (u8*)malloc(need); pixels_cap = pixels ? need : 0; }
    if (pixels && clear) memset(pixels, 0, need);
    return (Canvas){pixels, w, h};
}

static Rgba fade(Rgba c, float a) { c.a = (u8)(c.a * clamp01(a)); return c; }
static const Rgba C_BOX = {26, 34, 44, 214}, C_BOX_HI = {36, 48, 64, 234}, C_EDGE = {255, 255, 255, 46};
static const Rgba C_HI_EDGE = {255, 218, 86, 235}, C_WHITE = {255, 255, 255, 255}, C_TRACK = {12, 16, 22, 230};
static const Rgba C_BAR = {86, 210, 245, 255}, C_BAR_HI = {170, 236, 255, 255}, C_GAIN = {255, 214, 64, 255};
static const Rgba C_MALE = {66, 140, 255, 255}, C_FEMALE = {255, 92, 120, 255}, C_LEVEL_UP = {255, 226, 92, 255};
static const Rgba C_STAT_BOX = {20, 28, 38, 236}, C_STAT_HDR = {30, 42, 58, 236}, C_STAT_EDGE = {255, 255, 255, 58};
static const Rgba C_LINE = {255, 255, 255, 34}, C_ZEBRA = {255, 255, 255, 11}, C_LABEL = {216, 226, 240, 255};
static const Rgba C_MUTED = {148, 162, 182, 255}, C_ZERO = {112, 124, 142, 210}, C_HINT = {176, 190, 210, 255};
static const Rgba C_DELTA = {104, 242, 168, 255}, C_DELTA_BG = {40, 178, 114, 58}, C_BADGE_A = {40, 168, 96, 255};

static void dot(Canvas* c, float x, float y, float r, Rgba col) { round_rect(c, x - r, y - r, x + r, y + r, r, col, NULL); }

/* the gender in a round badge, as the screenshot's: an arrow up and right (male) or a ring with a cross (female) */
static void gender_badge(Canvas* c, float cx, float cy, float r, int female, float a)
{
    dot(c, cx, cy, r, fade(female ? C_FEMALE : C_MALE, a));
    const Rgba w = fade(C_WHITE, a);
    const float s = r * 0.42f, t = r * 0.16f;
    if (female) {
        const float ry = cy - r * 0.18f;
        dot(c, cx, ry, s, w); dot(c, cx, ry, s - t, fade(C_FEMALE, a));
        rect(c, cx - t / 2, ry + s - t / 2, cx + t / 2, ry + s + r * 0.42f, w);
        rect(c, cx - r * 0.22f, ry + s + r * 0.16f, cx + r * 0.22f, ry + s + r * 0.16f + t, w);
    } else {
        const float ox = cx - r * 0.12f, oy = cy + r * 0.12f;
        dot(c, ox, oy, s, w); dot(c, ox, oy, s - t, fade(C_MALE, a));
        const float tx = cx + r * 0.46f, ty = cy - r * 0.46f;
        for (float k = 0; k <= r * 0.44f; k += r * 0.04f) dot(c, tx - k, ty + k, t / 2, w);
        rect(c, tx - r * 0.32f, ty - t / 2, tx + t / 2, ty + t / 2, w);
        rect(c, tx - t / 2, ty - t / 2, tx + t / 2, ty + r * 0.32f, w);
    }
}

/* the face, faded, behind a party row: its square soft at every edge (a face's picture has its own background), so it
 * melts into the row as a cut-out picture would */
static void face(Canvas* c, const Row* r, float x, float y, float size, float a)
{
    const int n = (int)size;
    for (int py = 0; py < n; py++)
        for (int px = 0; px < n; px++) {
            const int sx = px * FACE_PX / n, sy = py * FACE_PX / n;
            const u8* p = r->face + (sy * FACE_PX + sx) * 4;
            if (!p[3]) continue;
            const float ex = clamp01(fminf(px, n - 1 - px) / (size * 0.32f)), ey = clamp01(fminf(py, n - 1 - py) / (size * 0.22f));
            const float edge = ex * ex * (3 - 2 * ex) * ey * ey * (3 - 2 * ey);
            blend(c, (int)x + px, (int)y + py, (Rgba){p[0], p[1], p[2], 255}, p[3] / 255.0f * 0.5f * edge * a);
        }
}

/* a crisp rounded face portrait for the stat box header */
static void face_badge(Canvas* c, const Row* r, float x, float y, float size, float radius, float a)
{
    const int n = (int)size;
    if (n <= 0) return;
    round_rect(c, x - 1, y - 1, x + size + 1, y + size + 1, radius + 1, fade(C_STAT_EDGE, a), NULL);
    for (int py = 0; py < n; py++)
        for (int px = 0; px < n; px++) {
            const float lx = px + 0.5f, ly = py + 0.5f;
            float cover = 1.0f;
            const float cx = lx < radius ? radius : lx > size - radius ? size - radius : lx;
            const float cy = ly < radius ? radius : ly > size - radius ? size - radius : ly;
            if (cx != lx && cy != ly) cover = clamp01(radius - sqrtf((lx - cx) * (lx - cx) + (ly - cy) * (ly - cy)) + 0.5f);
            if (cover <= 0.0f) continue;
            const int sx = px * FACE_PX / n, sy = py * FACE_PX / n;
            const u8* p = r->face + (sy * FACE_PX + sx) * 4;
            if (!p[3]) continue;
            blend(c, (int)x + px, (int)y + py, (Rgba){p[0], p[1], p[2], 255}, p[3] / 255.0f * cover * a);
        }
}

static void commas(u32 v, char* out)
{
    char d[16];
    int n = snprintf(d, sizeof d, "%u", v), k = 0;
    for (int i = 0; i < n; i++) { out[k++] = d[i]; if ((n - i - 1) % 3 == 0 && i < n - 1) out[k++] = ','; }
    out[k] = 0;
}

enum { CARD_W = 356, CARD_H = 334 };
/* what every stat card has, at alpha a with its top left at sx0, sy0: its box, the header band with its gold accent,
 * the dividers and the rows' stripes (none of which the writing on a card overlaps) */
static void stat_card_frame(Canvas* c, float u, float sx0, float sy0, float a)
{
    const float sx1 = sx0 + CARD_W * u, sy1 = sy0 + CARD_H * u;
    /* outer border & card body */
    round_rect(c, sx0 - 1.5f * u, sy0 - 1.5f * u, sx1 + 1.5f * u, sy1 + 1.5f * u, 15 * u, fade(C_STAT_EDGE, a), NULL);
    round_rect(c, sx0, sy0, sx1, sy1, 14 * u, fade(C_STAT_BOX, a), NULL);
    /* header band & subtle gold top accent */
    const float hdr_h = 78 * u;
    round_rect(c, sx0, sy0, sx1, sy0 + hdr_h, 14 * u, fade(C_STAT_HDR, a), NULL);
    rect(c, sx0, sy0 + hdr_h - 14 * u, sx1, sy0 + hdr_h, fade(C_STAT_HDR, a));
    round_rect(c, sx0 + 18 * u, sy0, sx1 - 18 * u, sy0 + 3 * u, 1.5f * u, fade(C_LEVEL_UP, a * 0.9f), NULL);
    /* divider */
    rect(c, sx0 + 14 * u, sy0 + hdr_h, sx1 - 14 * u, sy0 + hdr_h + 1 * u, fade(C_LINE, a));
    const float ry0 = sy0 + hdr_h + 7 * u, srow_h = 34 * u;
    for (int k = 0; k < 6; k += 2) {
        const float y = ry0 + k * srow_h;
        round_rect(c, sx0 + 10 * u, y + 2 * u, sx1 - 10 * u, y + srow_h - 2 * u, 6 * u, fade(C_ZEBRA, a), NULL);
    }
    /* footer divider */
    const float fy = sy1 - 39 * u;
    rect(c, sx0 + 14 * u, fy, sx1 - 14 * u, fy + 1 * u, fade(C_LINE, a));
}

/* the stat card's writing, over its frame (stat_card_frame) */
static void draw_stat_card(Canvas* c, float u, float sx0, float sy0, const StatCard* sc, float a)
{
    static const char* const STAT_NAMES[6] = { "Max HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    const Row* r = &rows[sc->row_idx];
    const float card_w = CARD_W * u, card_h = CARD_H * u;
    const float sx1 = sx0 + card_w, sy1 = sy0 + card_h;
    const float hdr_h = 78 * u;
    /* face portrait, name, gender badge and Lv. A -> Lv. B */
    const int has_face = r->face_state == 2;
    if (has_face) face_badge(c, r, sx0 + 16 * u, sy0 + 14 * u, 50 * u, 10 * u, a);
    const float tx = sx0 + (has_face ? 78 : 18) * u;
    text(c, tx, sy0 + 37 * u, 22 * u, fade(C_WHITE, a), 0, r->name);
    if (r->sex < 2) gender_badge(c, sx1 - 24 * u, sy0 + 29 * u, 10 * u, r->sex == 1, a);
    char lv0_s[24], lv1_s[24];
    snprintf(lv0_s, sizeof lv0_s, "Lv. %u", sc->lv_from);
    snprintf(lv1_s, sizeof lv1_s, "Lv. %u", sc->lv_to);
    text(c, tx, sy0 + 62 * u, 16 * u, fade(C_MUTED, a), 0, lv0_s);
    const float ax = tx + text_width(lv0_s, 16 * u) + 12 * u;
    arrow(c, ax, sy0 + 56 * u, 8 * u, 1, fade(C_LEVEL_UP, a));
    text(c, ax + 11 * u, sy0 + 62 * u, 18 * u, fade(C_LEVEL_UP, a), 0, lv1_s);
    /* six stat rows: Name, old -> new, +delta */
    const float ry0 = sy0 + hdr_h + 7 * u, srow_h = 34 * u;
    for (int k = 0; k < 6; k++) {
        const float y = ry0 + k * srow_h;
        const int old_v = sc->old_s[k], new_v = sc->new_s[k], d = new_v - old_v;
        const float base_y = y + 23 * u;
        text(c, sx0 + 18 * u, base_y, 17 * u, fade(C_LABEL, a), 0, STAT_NAMES[k]);
        char old_buf[16], new_buf[16], d_buf[16];
        snprintf(old_buf, sizeof old_buf, "%d", old_v);
        snprintf(new_buf, sizeof new_buf, "%d", new_v);
        text(c, sx1 - 154 * u, base_y, 16 * u, fade(C_MUTED, a), 2, old_buf);
        arrow(c, sx1 - 137 * u, y + srow_h * 0.5f, 7 * u, 1, fade(d > 0 ? C_DELTA : C_MUTED, a * (d > 0 ? 0.9f : 0.6f)));
        text(c, sx1 - 88 * u, base_y, 18 * u, fade(C_WHITE, a), 2, new_buf);
        if (d > 0) {
            snprintf(d_buf, sizeof d_buf, "+%d", d);
            const float pw_pill = 54 * u, ph_pill = 22 * u;
            const float px1 = sx1 - 18 * u, px0 = px1 - pw_pill, py0 = y + (srow_h - ph_pill) * 0.5f;
            round_rect(c, px0, py0, px1, py0 + ph_pill, ph_pill * 0.5f, fade(C_DELTA_BG, a), NULL);
            text(c, px0 + pw_pill * 0.5f, base_y - 1 * u, 15 * u, fade(C_DELTA, a), 1, d_buf);
        } else {
            snprintf(d_buf, sizeof d_buf, "%+d", d);
            text(c, sx1 - 45 * u, base_y - 1 * u, 15 * u, fade(C_ZERO, a), 1, d_buf);
        }
    }
    /* counter (when multiple Pokemon leveled up) and A prompt */
    if (sc->total > 1) {
        char page[24];
        snprintf(page, sizeof page, "%d / %d", sc->ord, sc->total);
        text(c, sx0 + 18 * u, sy1 - 13 * u, 14 * u, fade(C_MUTED, a), 0, page);
    }
    const char* action = sc->is_last ? "Continue" : "Next";
    const float aw = text_width(action, 15 * u);
    const float cx = sx1 - 18 * u - aw - 16 * u, cy = sy1 - 19 * u;
    dot(c, cx, cy, 9 * u, fade(C_BADGE_A, a));
    text(c, cx, cy + 5 * u, 13 * u, fade(C_WHITE, a), 1, "A");
    text(c, sx1 - 18 * u, sy1 - 13 * u, 15 * u, fade(C_HINT, a), 2, action);
}

/* The panel is drawn on the CPU at the window's own size (so it stays sharp on any screen) and handed to the renderer
 * whole. Drawn again whole every frame, it took a 4K window about 50 ms a frame, and the battle slowed to a crawl
 * each time the bars filled (issue 517). So a row's box, face, name and gender, and the stat card, are drawn once into
 * a picture of their own (a layer) and copied in each frame, faded and slid as the panel comes and goes: only each
 * row's level, bar and EXP gained are drawn every frame. The picture is only as wide as the rows unless a stat card
 * shows, and a frame that would look as the last one did is neither drawn nor handed over again. */
enum { KEY_MAX = 48 };
typedef struct { u8* px; size_t cap; int x, y, w, h, valid; float key[KEY_MAX]; } Layer;
static Layer row_layers[MAX_ROWS], card_layer;
static Layer box_layers[2], card_frame_layer;   /* a row's box (plain, highlighted) and the stat card's frame: the same for each */
static float still_key[KEY_MAX], moving_key[KEY_MAX];   /* the last frame's */
static u8* still_px;        /* the last frame without its bars: what stays put */
static size_t still_cap;
static int still_valid;

static void forget_drawing(void)
{
    for (int i = 0; i < MAX_ROWS; i++) row_layers[i].valid = 0;
    box_layers[0].valid = box_layers[1].valid = 0;
    card_layer.valid = card_frame_layer.valid = 0;
    still_valid = 0;
}

/* the layer for `key` at x, y (in the panel), w x h: 1 if it already holds that picture, 0 if it was cleared to be drawn
 * into, -1 without memory */
static int layer_ready(Layer* l, const float* key, int x, int y, int w, int h)
{
    if (l->valid && l->x == x && l->y == y && l->w == w && l->h == h && !memcmp(l->key, key, sizeof l->key)) return 1;
    const size_t need = (size_t)w * h * 4;
    if (need > l->cap) { free(l->px); l->px = (u8*)malloc(need); l->cap = l->px ? need : 0; }
    l->valid = 0;
    if (!l->px) return -1;
    memset(l->px, 0, need);
    l->x = x; l->y = y; l->w = w; l->h = h;
    memcpy(l->key, key, sizeof l->key);
    l->valid = 1;
    return 0;
}

/* a layer onto the canvas, moved dx across, its alpha times m: a copy where the canvas is still empty (the rows and the
 * card never overlap), blended elsewhere */
static void blit(Canvas* c, const Layer* l, int dx, float m)
{
    const int mm = (int)(clamp01(m) * 256.0f + 0.5f);
    if (!mm) return;
    for (int j = 0; j < l->h; j++) {
        const int y = l->y + j;
        if (y < 0 || y >= c->h) continue;
        const u8* s = l->px + (size_t)j * l->w * 4;
        for (int i = 0; i < l->w; i++, s += 4) {
            const int x = l->x + dx + i;
            if (!s[3] || x < 0 || x >= c->w) continue;
            u8* d = c->px + ((size_t)y * c->w + x) * 4;
            if (!d[3]) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = (u8)((s[3] * mm + 128) >> 8); }
            else blend(c, x, y, (Rgba){s[0], s[1], s[2], s[3]}, m);
        }
    }
}

/* a row's box, gold-edged when `hi` */
static void row_box(Canvas* c, float x0, float y, float u, int hi, float ra, float edge_a)
{
    const float row_h = 64 * u, row_w = 330 * u, x1 = x0 + row_w;
    const float edge_w = hi ? 2.0f * u : 1.5f * u;
    round_rect(c, x0 - edge_w, y - edge_w, x1 + edge_w, y + row_h + edge_w, 12 * u, fade(hi ? C_HI_EDGE : C_EDGE, edge_a), NULL);
    round_rect(c, x0, y, x1, y + row_h, 11 * u, fade(hi ? C_BOX_HI : C_BOX, ra), NULL);
}

/* what else of a row stays put, over its box: its face faded behind, its name and gender */
static void row_still(Canvas* c, const Row* r, float x0, float y, float u, float ra)
{
    const float row_h = 64 * u, row_w = 330 * u, x1 = x0 + row_w;
    if (r->face_state == 2) face(c, r, x0 + row_w * 0.48f, y, row_h, ra);
    text(c, x0 + 14 * u, y + 27 * u, 22 * u, fade(C_WHITE, ra), 0, r->name);
    if (r->sex < 2) gender_badge(c, x1 - 22 * u, y + 19 * u, 10 * u, r->sex == 1, ra);
}

/* what of a row moves: its level at p (flashing f, 0..1), the bar, and the EXP gained over the bar's right end */
static void row_moving(Canvas* c, const Row* r, float x0, float y, float u, float p, float f, float ra)
{
    const float row_h = 64 * u, row_w = 330 * u, x1 = x0 + row_w;
    const u32 exp = r->exp0 + (u32)((float)(r->exp1 - r->exp0) * p);
    u32 level = r->level0;
    while (level < r->level1 && exp >= r->at[level + 1 - r->level0]) level++;
    const u32 lo = r->at[level - r->level0], hi_exp = r->at[level + 1 - r->level0];
    const float frac = level >= MAX_LEVEL ? 0 : hi_exp > lo ? clamp01((float)(exp - lo) / (float)(hi_exp - lo)) : 0;
    char line[32];
    snprintf(line, sizeof line, "Lv. %u", level);
    const Rgba lc = { (u8)(255), (u8)(255 - (255 - C_LEVEL_UP.g) * f), (u8)(255 - (255 - C_LEVEL_UP.b) * f), 255 };
    text(c, x0 + 14 * u, y + 53 * u, 17 * u, fade(lc, ra), 0, line);
    const float bx0 = x0 + 14 * u, bx1 = x1 - 14 * u, by = y + row_h - 7 * u;
    round_rect(c, bx0, by - 4 * u, bx1, by, 2 * u, fade(C_TRACK, ra), NULL);
    if (frac > 0) round_rect(c, bx0, by - 4 * u, bx0 + (bx1 - bx0) * frac, by, 2 * u, fade(f > 0 ? C_BAR_HI : C_BAR, ra), NULL);
    if (r->gain) {
        char n[24], g[28];
        commas(r->gain, n);
        snprintf(g, sizeof g, "+%s", n);
        text(c, x1 - 14 * u, y + 50 * u, 19 * u, fade(C_GAIN, ra), 2, g);
    }
}

/* each row at progress p (0..1 of its EXP given), the panel's alpha a and slide s (0..1 in from the left),
 * plus an optional level-up stat card on the right */
static void draw(float p, float a, float slide, const int* flash, const StatCard* sc)
{
    int pw = 0, ph = 0;
    GXPC_GamePanelSize(&pw, &ph);
    if (pw <= 0 || ph <= 0) return;
    if (sc && (sc->alpha <= 0.001f || sc->row_idx < 0 || sc->row_idx >= n_rows)) sc = NULL;
    /* what the frame shows: what stays put (still), then the bars (moving) */
    float still[KEY_MAX] = {0}, moving[KEY_MAX] = {0};
    int k = 0;
    still[k++] = (float)pw; still[k++] = (float)ph; still[k++] = (float)n_rows; still[k++] = (float)stats_enabled; still[k++] = (float)n_lvup_rows;
    still[k++] = a; still[k++] = slide; still[k++] = flash ? 1.0f : 0.0f;
    for (int i = 0; i < n_rows; i++) still[k++] = (float)rows[i].face_state;
    if (sc) {
        still[k++] = 1.0f + sc->row_idx; still[k++] = sc->alpha; still[k++] = sc->slide; still[k++] = (float)sc->lv_from; still[k++] = (float)sc->lv_to;
        still[k++] = (float)sc->ord; still[k++] = (float)sc->total; still[k++] = (float)sc->is_last;
        for (int i = 0; i < 6; i++) { still[k++] = sc->old_s[i]; still[k++] = sc->new_s[i]; }
    }
    k = 0;
    moving[k++] = p;
    for (int i = 0; flash && i < n_rows; i++) moving[k++] = (float)flash[i];
    const int same_still = still_valid && !memcmp(still, still_key, sizeof still);
    if (same_still && !memcmp(moving, moving_key, sizeof moving)) return;   /* the same frame as the last */
    const double t0 = logging() ? now_ms() : 0;

    const float u = ph / 720.0f, row_h = 64 * u, row_w = 330 * u, gap = 10 * u;
    const float left_h = n_rows * row_h + (n_rows - 1) * gap;
    const float card_w = CARD_W * u, card_h = CARD_H * u;
    const float body_h = (n_lvup_rows > 0 && stats_enabled && card_h > left_h) ? card_h : left_h;
    /* as wide as the rows (and the arrow at the highlighted one), or the window with a stat card at its right */
    const float x0_in = 28 * u;
    int cw = (int)ceilf(x0_in + row_w + 24 * u) + 4;
    if (sc || cw > pw) cw = pw;
    const int chh = (int)ceilf(body_h + 16 * u);
    const size_t bytes = (size_t)cw * chh * 4;
    Canvas c = canvas(cw, chh, !same_still);
    if (!c.px) return;
    const int shift = (int)lroundf((1 - slide) * 60 * u);
    const float x0 = x0_in - shift;
    /* (the rows on whole pixels, so that one picture of a box serves them all) */
    const float left_y0 = floorf(8 * u + (body_h - left_h) * 0.5f);
    const float row_step = floorf(row_h + gap + 0.5f);
    if (same_still) memcpy(c.px, still_px, bytes);
    else {
        /* what stays put, kept for the frames that follow (the bars filling) */
        const int pad = (int)ceilf(2 * u) + 2;
        for (int i = 0; i < n_rows; i++) {
            const Row* r = &rows[i];
            const float y = left_y0 + i * row_step, x1 = x0 + row_w;
            const int hi = sc && sc->row_idx == i;
            const float ra = sc ? (hi ? a : a * (1.0f - 0.30f * sc->alpha)) : a;
            Layer* l = &row_layers[i];
            const float lk[KEY_MAX] = { (float)ph, y, x0_in, (float)hi, (float)r->face_state };
            const int lx = (int)floorf(x0_in) - pad, ly = (int)floorf(y) - pad;
            const int st = layer_ready(l, lk, lx, ly, (int)ceilf(row_w) + 2 * pad + 2, (int)ceilf(row_h) + 2 * pad + 2);
            if (st == 0) {
                Canvas lc = {l->px, l->w, l->h};
                Layer* b = &box_layers[hi];
                const float bk[KEY_MAX] = { (float)ph, x0_in - lx, y - ly, (float)hi };
                const int bst = layer_ready(b, bk, 0, 0, l->w, l->h);
                if (bst == 0) { Canvas bc = {b->px, b->w, b->h}; row_box(&bc, x0_in - lx, y - ly, u, hi, 1.0f, 1.0f); }
                if (bst >= 0) memcpy(l->px, b->px, (size_t)l->w * l->h * 4);
                else row_box(&lc, x0_in - lx, y - ly, u, hi, 1.0f, 1.0f);
                row_still(&lc, r, x0_in - lx, y - ly, u, 1.0f);
            }
            if (st >= 0) blit(&c, l, -shift, ra);
            else { row_box(&c, x0, y, u, hi, ra, hi ? a : ra); row_still(&c, r, x0, y, u, ra); }
            if (hi) arrow(&c, x1 + 14 * u, y + row_h * 0.5f, 11 * u, 1, fade(C_LEVEL_UP, sc->alpha * a));
        }
        if (sc) {
            const float sx0 = pw - 28 * u - card_w, sy0 = 8 * u + (body_h - card_h) * 0.5f;
            const int cpad = (int)ceilf(1.5f * u) + 2;
            const Row* r = &rows[sc->row_idx];
            float ck[KEY_MAX] = { (float)pw, (float)ph, sy0, (float)sc->row_idx, (float)sc->lv_from, (float)sc->lv_to, (float)sc->ord,
                                  (float)sc->total, (float)sc->is_last, (float)r->face_state };
            for (int i = 0; i < 6; i++) { ck[10 + i] = sc->old_s[i]; ck[16 + i] = sc->new_s[i]; }
            const int lx = (int)floorf(sx0) - cpad, ly = (int)floorf(sy0) - cpad;
            const int st = layer_ready(&card_layer, ck, lx, ly, (int)ceilf(card_w) + 2 * cpad + 2, (int)ceilf(card_h) + 2 * cpad + 2);
            if (st == 0) {
                Canvas lc = {card_layer.px, card_layer.w, card_layer.h};
                Layer* f = &card_frame_layer;
                const float fk[KEY_MAX] = { (float)ph, sx0 - lx, sy0 - ly };
                const int fst = layer_ready(f, fk, 0, 0, card_layer.w, card_layer.h);
                if (fst == 0) { Canvas fc = {f->px, f->w, f->h}; stat_card_frame(&fc, u, sx0 - lx, sy0 - ly, 1.0f); }
                if (fst >= 0) memcpy(card_layer.px, f->px, (size_t)card_layer.w * card_layer.h * 4);
                else stat_card_frame(&lc, u, sx0 - lx, sy0 - ly, 1.0f);
                draw_stat_card(&lc, u, sx0 - lx, sy0 - ly, sc, 1.0f);
            }
            const int cshift = (int)lroundf((1 - sc->slide) * 48 * u);
            if (st >= 0) blit(&c, &card_layer, cshift, sc->alpha);
            else { stat_card_frame(&c, u, sx0 + cshift, sy0, sc->alpha); draw_stat_card(&c, u, sx0 + cshift, sy0, sc, sc->alpha); }
        }
        still_valid = 0;
        if (a >= 1.0f && slide >= 1.0f && (!sc || (sc->alpha >= 1.0f && sc->slide >= 1.0f))) {   /* (not while it comes or goes) */
            if (bytes > still_cap) { free(still_px); still_px = (u8*)malloc(bytes); still_cap = still_px ? bytes : 0; }
            if (still_px) { memcpy(still_px, c.px, bytes); memcpy(still_key, still, sizeof still_key); still_valid = 1; }
        }
    }
    /* the level, the bar and the EXP gained */
    for (int i = 0; i < n_rows; i++) {
        const int hi = sc && sc->row_idx == i;
        const float ra = sc ? (hi ? a : a * (1.0f - 0.30f * sc->alpha)) : a;
        /* the level flashing as it goes up (or highlighted in gold on the active stat card) */
        const float f = flash ? (flash[i] > 0 ? flash[i] / (float)T_FLASH : 0) : (hi ? sc->alpha : 0);
        row_moving(&c, &rows[i], x0, left_y0 + i * row_step, u, p, f, ra);
    }
    GXPC_GamePanelLeft(0);
    GXPC_GamePanel(c.px, c.w, c.h, 0);
    GXPC_GamePanelTop((int)(ph * 0.5f - body_h * 0.5f - 8 * u - 32 * u));
    memcpy(moving_key, moving, sizeof moving_key);
    if (logging()) {
        const double d = now_ms() - t0;
        draw_ms += d; draws++;
        if (d > draw_ms_max) draw_ms_max = d;
    }
}

static float ease_out(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }

/* the panel, shown while the battle waits; `fanfare` the level-up's music, played as the first level goes up.
 * When `show_stats` is non-zero and at least one Pokemon leveled up, the left party panel stays up so each
 * leveled-up Pokemon's stat box can slide in beside it as the game applies its level-up. */
void colo_exp_panel_show(u32 fanfare, int show_stats)
{
    if (!n_rows) return;
    stats_enabled = show_stats != 0;
    for (int i = 0; i < n_rows; i++)
        if (rows[i].face_key) { if (face_ready(rows[i].face_key)) rows[i].face_state = 1; else { ask_face(rows[i].face_key); rows[i].face_state = 1; } }
    int levels = 0;
    for (int i = 0; i < n_rows; i++) if ((int)(rows[i].level1 - rows[i].level0) > levels) levels = (int)(rows[i].level1 - rows[i].level0);
    const int fill = T_FILL_MIN + levels * T_FILL_LEVEL > T_FILL_MAX ? T_FILL_MAX : T_FILL_MIN + levels * T_FILL_LEVEL;
    const int keep_open = stats_enabled && n_lvup_rows > 0;
    const int hold_target = keep_open ? T_HOLD_LVL : T_HOLD;
    int flash[MAX_ROWS] = {0};
    u32 shown_level[MAX_ROWS];
    for (int i = 0; i < n_rows; i++) shown_level[i] = rows[i].level0;
    int played = 0, hold = 0, frame = 0;
    panel_up = 1;
    if (logging()) colo_log("exp panel: %d rows, %d frames to fill (%d leveled up)\n", n_rows, fill, n_lvup_rows);
    for (;; frame++) {
        update_faces();
        float a = 1, slide = 1, p;
        if (frame < T_IN) { a = slide = ease_out((frame + 1) / (float)T_IN); p = 0; }
        else p = ease_out((frame - T_IN) / (float)fill);
        const int filled = frame >= T_IN + fill;
        if (filled) { hold++; if (!keep_open && (colo_pad_now & B_A) && hold > T_HOLD_A) hold = hold_target; }
        if (filled && hold >= hold_target) break;
        /* a level reached: its flash, and the fanfare once */
        for (int i = 0; i < n_rows; i++) {
            const Row* r = &rows[i];
            const u32 exp = r->exp0 + (u32)((float)(r->exp1 - r->exp0) * p);
            u32 level = r->level0;
            while (level < r->level1 && exp >= r->at[level + 1 - r->level0]) level++;
            if (level > shown_level[i]) { shown_level[i] = level; flash[i] = T_FLASH; if (!played && fanfare) { played = 1;
#if COLO_XD
                soundOpenPlayME(fanfare, 0, 0xFF);
#else
                soundPlayFanfare(fanfare, 0, 0xFF);
#endif
            } }
            if (flash[i] > 0) flash[i]--;
        }
        draw(p, a, slide, flash, NULL);
        panel_frame();
    }
    if (keep_open) {
        if (logging()) colo_log("exp panel: bars filled in %d frames, waiting for level-up stats\n", frame);
        last_frame_at = 0;   /* (the game's own frames until the first stat card are not timed) */
        return;
    }
    for (int k = 0; k < T_OUT; k++) {
        draw(1, 1 - (k + 1) / (float)T_OUT, 1, flash, NULL);
        panel_frame();
    }
    hide_panel();
    wait_pending_faces();
    if (logging()) colo_log("exp panel: shown %d frames\n", frame + T_OUT);
}

/* called right after fightPokemonGrowBasisStatus updates `fp`'s level and stats, and before check_learn_move runs */
void colo_exp_panel_levelup(gptr fp)
{
    if (!fp || !stats_enabled) return;
    int idx = -1;
    for (int i = 0; i < n_rows; i++) if (rows[i].fp == fp) { idx = i; break; }
    if (idx < 0) return;
    Row* r = &rows[idx];
    const u32 lv_now = figthPokemonGetLevel(fp) & 0xFF;
    const int move_now = has_learnset_move(fp, lv_now);
    /* combine consecutive levels of a multi-level jump into one stat card unless an intermediate level has a move */
    if (lv_now < r->level1 && !move_now) return;

    u16 stats_now[6];
    read_stats(fp, stats_now);
    const int is_final_card = (idx == last_lvup_row && lv_now >= r->level1);
    if (logging()) {
        colo_log("exp panel: %s Lv. %u -> %u stats: HP %u->%u (%+d) Atk %u->%u (%+d) Def %u->%u (%+d) SpA %u->%u (%+d) SpD %u->%u (%+d) Spe %u->%u (%+d)%s\n",
                 r->name, r->level_prev, lv_now,
                 r->stats_prev[0], stats_now[0], (int)stats_now[0] - (int)r->stats_prev[0],
                 r->stats_prev[1], stats_now[1], (int)stats_now[1] - (int)r->stats_prev[1],
                 r->stats_prev[2], stats_now[2], (int)stats_now[2] - (int)r->stats_prev[2],
                 r->stats_prev[3], stats_now[3], (int)stats_now[3] - (int)r->stats_prev[3],
                 r->stats_prev[4], stats_now[4], (int)stats_now[4] - (int)r->stats_prev[4],
                 r->stats_prev[5], stats_now[5], (int)stats_now[5] - (int)r->stats_prev[5],
                 move_now ? " (move check follows)" : "");
    }

    StatCard sc;
    sc.row_idx = idx;
    sc.lv_from = r->level_prev;
    sc.lv_to = lv_now;
    memcpy(sc.old_s, r->stats_prev, sizeof sc.old_s);
    memcpy(sc.new_s, stats_now, sizeof sc.new_s);
    sc.ord = r->lvup_ord > 0 ? r->lvup_ord : 1;
    sc.total = n_lvup_rows > 0 ? n_lvup_rows : 1;
    sc.is_last = is_final_card;

    const int reopen_left = !panel_up;
    panel_up = 1;
    pad_buttons = colo_pad_now;
    pad_capture = 1;
    u16 prev_btn = pad_buttons;

    /* slide the stat card in (and the left panel too if a move-learning dialog had cleared it) */
    for (int f = 0; f < T_STAT_IN; f++) {
        update_faces();
        const float t = ease_out((f + 1) / (float)T_STAT_IN);
        sc.alpha = t;
        sc.slide = t;
        draw(1.0f, reopen_left ? t : 1.0f, reopen_left ? t : 1.0f, NULL, &sc);
        prev_btn = pad_buttons;
        panel_frame();
    }

    /* hold until the player presses A or B (fresh press after a brief debounce so holding A on the bar doesn't skip) */
    sc.alpha = 1.0f;
    sc.slide = 1.0f;
    int last_pw = -1, last_ph = -1;
    for (int f = 0;; f++) {
        int pw = 0, ph = 0;
        GXPC_GamePanelSize(&pw, &ph);
        if (update_faces() || f == 0 || pw != last_pw || ph != last_ph) {
            draw(1.0f, 1.0f, 1.0f, NULL, &sc);
            last_pw = pw; last_ph = ph;
        }
        const u16 now_btn = pad_buttons;
        const u16 pressed = (u16)((now_btn & (B_A | B_B)) & ~prev_btn);
        prev_btn = now_btn;
        if (f >= T_STAT_LOCK && pressed) break;
        panel_frame();
    }

    pad_capture = 0;
    pad_draining = 1;

    /* update baseline so a later level after an intermediate move prompt diffs from here */
    r->level_prev = lv_now;
    memcpy(r->stats_prev, stats_now, sizeof r->stats_prev);

    if (is_final_card || move_now) {
        /* fade out both panels cleanly before returning to the battle or the game's move-learning prompt */
        for (int k = 0; k < T_OUT; k++) {
            const float a = 1.0f - (k + 1) / (float)T_OUT;
            sc.alpha = a;
            draw(1.0f, a, 1.0f, NULL, &sc);
            panel_frame();
        }
        hide_panel();
        if (is_final_card) wait_pending_faces();
    } else {
        /* keep the left party panel steady while this stat card fades out before the next Pokemon's card */
        for (int k = 0; k < T_STAT_OUT; k++) {
            sc.alpha = 1.0f - (k + 1) / (float)T_STAT_OUT;
            draw(1.0f, 1.0f, 1.0f, NULL, &sc);
            panel_frame();
        }
    }
}
