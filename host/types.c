/* The Fairy type, a port feature the player opts into (the launcher's Fairy type setting, under either battle rules).
 * The games have 18 types, Normal (0) to Dark (17), ??? (9) among them; the Fairy type is a 19th, FAIRY (18), as
 * generation 6 brought it: the launcher's expansion file (host/pokemonpacks.c, host/xd/packs.c) has a TYPE chunk then,
 * with the Pokemon and moves generation 6 made Fairy types (Clefairy, Gardevoir, Charm...), and its MOVE chunk has the
 * Fairy-type moves. Without the chunk, nothing here changes anything.
 *
 * TYPE: u8 version (1), u8 the types the game has (19), u16 0, u16 species count, u16 move count, then each species:
 * u16 species, u8 u8 its two types; then each move: u16 move, u8 its type, u8 0. In the launcher's numbers
 * (Colosseum's: XD's are colo_xd_species and colo_xd_move of them). They're written into the species and move tables
 * whenever the game reads its pads (colo_types_sync, from colo_mechanics_sync, after the rules' own rows), as the
 * game's tables are made again whenever common_rel is linked again.
 *
 * The type table: each game keeps one, an entry a type, with its category (physical or special, by type, as the
 * game's own rules have it), its pictures, its name and its row of the chart (the effectiveness of a move of the type
 * against each of the 18). The game's functions that read it (patches/series/75-fairy-type.patch, and XD's
 * patches/series-xd/400-xd-fairy-type.patch) ask here first for the Fairy type, and for every matchup:
 *   - the chart: the game's, with generation 6's changes (colo_types_matchup): a Fairy-type move is super effective
 *     against Fighting, Dragon and Dark types and not very effective against Fire, Poison and Steel; against a Fairy
 *     type, Poison and Steel moves are super effective, Fighting, Bug and Dark ones not very, and Dragon ones have no
 *     effect; and Steel no longer resists Ghost and Dark moves. ??? stays neutral both ways. Under Pokemon Platinum's
 *     rules, the port's own chart (host/gen4.c) has the same changes (colo_types_on);
 *   - its category: special, as the games' own rules decide by type (the Psychic type's, which Pokemon Platinum's
 *     split leaves to each move);
 *   - its name: FAIRY, in a message group of the port's (MSG_GROUP), in the language pack's language;
 *   - its pictures: a pill of the Fairy type's pink with its name, as the games draw a type (a texture of the port's,
 *     the name drawn into it from Inter, the HD text's typeface, host/hdfont.c), registered as a game resource and
 *     named by a menu sprite of the port's (colo_types_sprite: the sprite table's accessor asks for one past its
 *     own), copied from the ??? type's, so each screen draws it where and as it draws a type's picture. A two-letter badge
 *     fits Colosseum's Battle Mode moves and XD's Strategy Memo and PC box.
 *
 * Generation 6's Hidden Power can't be a Fairy type, and neither can the games' (pokemonGetMezamerupower), so that
 * stays as it is. The game's AI weighs Fairy-type moves and Pokemon by the same chart (it reads the table's accessors).
 *
 * Test aid: COLO_TYPES_LOG=1 logs the chunk and each species and move whose type is written. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    T_NORMAL = 0, T_FIGHTING, T_FLYING, T_POISON, T_GROUND, T_ROCK, T_BUG, T_GHOST, T_STEEL, T_MYSTERY,
    T_FIRE, T_WATER, T_GRASS, T_ELECTRIC, T_PSYCHIC, T_ICE, T_DRAGON, T_DARK, T_FAIRY, GAME_TYPES = 18, FAIRY_TYPES = 19
};
enum { NEUTRAL = 0x3F, SUPER = 0x41, NOT_VERY = 0x42, NO_EFFECT = 0x43, CATEGORY_SPECIAL = 2 };
enum { MSG_GROUP = 0x7CE, M_FAIRY = 1 };   /* (the port's other groups: 0x7C5 to 0x7CD) */
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
/* the menu sprites of the port's: past the games' tables (Colosseum's 986, XD's 1019) */
enum { SPRITE_FAIRY = 0x3F00, SPRITE_FAIRY_SMALL = 0x3F01 };
/* the pictures' resource ids (GSres): a disc file is at most 0x9CE (the id's top half) */
#define TEX_FAIRY 0x7C0F1200u
#define TEX_FAIRY_SMALL 0x7C0F2200u

#if COLO_XD
#define TYPE_TABLE 0x804E87CCu      /* zokusei_data, published by common_rel */
#define MOVE_TABLE 0x804E87F4u      /* waza_data */
#define MOVE_COUNT 0x804E87F0u
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u
#define SPRITES 0x804E8BB4u         /* (unused here: XD's menu sprites are reached through menuSpriteBiosGetPtr) */
enum { ENTRY = 0x30, E_SPRITE = 2, E_SMALL = 4, E_CHART = 0xC, SPECIES_ROW = 0x124,
       XD_SPRITE_MYSTERY = 0x7B, XD_SMALL_MYSTERY = 0x1A4, XD_SPRITE_ENTRY = 0x48, XD_VALS = 5 };
extern u32 colo_xd_move(u32 move);
extern u32 colo_xd_species(u32 species);
#else
#define TYPE_TABLE_DATA 0x8035B500u /* lbl_8035B500: in main.dol's data */
#define MOVE_TABLE 0x80478DFCu
#define MOVE_COUNT 0x80478DF8u
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
#define SPRITES 0x802E7CE8u         /* lbl_802E7CE8: the menu sprites, 0x18 bytes each */
enum { ENTRY = 0x2C, E_SPRITE = 2, E_CHART = 8, SPECIES_ROW = 0x11C, SPRITE_MYSTERY = 0x5D, SPRITE_ENTRY = 0x18 };
#endif
enum { MOVE_ROW = 0x38, SP_TYPES = 0x30, MV_TYPE = 2 };

static int on;                      /* the TYPE chunk is there: the game has the Fairy type */
static u8 type_count = GAME_TYPES;
static const u8* species_types;
static u32 nspecies;
static const u8* move_types;
static u32 nmoves;
static int log_on = -1;

static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static int logging(void)
{
    if (log_on < 0) log_on = getenv("COLO_TYPES_LOG") && !strcmp(getenv("COLO_TYPES_LOG"), "1");
    return log_on;
}

/* The TYPE chunk (its bytes stay the caller's) */
void colo_types_load(const u8* d, u32 n)
{
    if (n < 8 || d[0] != 1) { colo_log("types: a TYPE chunk this game can't read (version %u), left out\n", n ? d[0] : 0); return; }
    u32 ns = be16(d + 4), nm = be16(d + 6);
    if (8 + (ns + nm) * 4 > n) { colo_log("types: the TYPE chunk is cut short\n"); return; }
    if (d[1] != FAIRY_TYPES) { colo_log("types: the TYPE chunk has %u types; this game knows %u\n", d[1], FAIRY_TYPES); return; }
    type_count = d[1];
    species_types = d + 8; nspecies = ns;
    move_types = d + 8 + ns * 4; nmoves = nm;
    on = 1;
    /* (the launcher looks for this line in the game to tell it has the type: keep its words) */
    colo_log("online: Fairy type; %u Pokemon and %u moves of the game's are Fairy types now\n", ns, nm);
}

int colo_types_on(void) { return on; }
u32 colo_type_count(void) { return type_count; }

/* the game's own matchup of an attacking type against a defending one, from its table */
static u32 game_matchup(u32 a, u32 d)
{
#if COLO_XD
    gptr table = rd32(TYPE_TABLE);
    if (!table) return NEUTRAL;
#else
    gptr table = TYPE_TABLE_DATA;
#endif
    return rd16(table + a * ENTRY + E_CHART + d * 2);
}

/* The effectiveness of a move of type a against a Pokemon of type d (one of its types): the game's codes, 0x41 super
 * effective, 0x42 not very, 0x43 no effect, 0x3F neutral; 0 for a type the game hasn't (as its accessor gives), with
 * generation 6's chart when the Fairy type is on */
u32 colo_types_matchup(u32 a, u32 d)
{
    a &= 0xFFFF; d &= 0xFFFF;
    if (a >= type_count || d >= type_count) return 0;
    if (!on) return game_matchup(a, d);
    if (a == T_FAIRY) {
        if (d == T_FIGHTING || d == T_DRAGON || d == T_DARK) return SUPER;
        if (d == T_FIRE || d == T_POISON || d == T_STEEL) return NOT_VERY;
        return NEUTRAL;
    }
    if (d == T_FAIRY) {
        if (a == T_POISON || a == T_STEEL) return SUPER;
        if (a == T_FIGHTING || a == T_BUG || a == T_DARK) return NOT_VERY;
        if (a == T_DRAGON) return NO_EFFECT;
        return NEUTRAL;
    }
    if (d == T_STEEL && (a == T_GHOST || a == T_DARK)) return NEUTRAL;
    return game_matchup(a, d);
}

/* the Fairy type's category: special, as the Psychic type's (the game's own rules decide by type) */
u32 colo_types_category(u32 type) { (void)type; return CATEGORY_SPECIAL; }

/* ---- its name ---- */
/* in each language pack's language: the name as the game's text writes it, and as the pictures do (big and small).
 * Inter, which draws the pictures, has no kana, so Japanese's pictures have the English name */
static const struct { const char* code; const char* name; const char* label; const char* small; } NAMES[] = {
    { "", "FAIRY", "FAIRY", "Fy" }, { "fr", "FÉE", "FÉE", "Fé" }, { "de", "FEE", "FEE", "Fe" }, { "es", "HADA", "HADA", "Ha" },
    { "it", "FOLLETTO", "FOLLETTO", "Fo" }, { "ja", "フェアリー", "FAIRY", "Fy" },
};
static int name_index(void)
{
    extern const char* colo_language_code(void);
    const char* code = colo_language_code();
    for (u32 i = 1; i < sizeof NAMES / sizeof NAMES[0]; i++) if (!strcmp(code, NAMES[i].code)) return (int)i;
    return 0;
}

static gptr msg_group;
/* the name as the game's text: UTF-16, big-endian */
static void make_messages(void)
{
    const char* text = NAMES[name_index()].name;
    u16 units[32];
    u32 n = 0;
    for (const u8* c = (const u8*)text; *c && n < 31; ) {
        u32 u = *c++;
        if ((u & 0xE0) == 0xC0 && *c) u = (u & 0x1F) << 6 | (*c++ & 0x3F);
        else if ((u & 0xF0) == 0xE0 && c[0] && c[1]) { u = (u & 0xF) << 12 | (c[0] & 0x3F) << 6 | (c[1] & 0x3F); c += 2; }
        units[n++] = (u16)u;
    }
    msg_group = colo_low_alloc(0x10 + 8 + n * 2 + 2);
    if (!msg_group) return;
    wr16(msg_group, MSG_GROUP); wr16(msg_group + 4, 1);
    wr32(msg_group + 0x10, M_FAIRY); wr32(msg_group + 0x14, 0x18);
    for (u32 i = 0; i < n; i++) wr16(msg_group + 0x18 + i * 2, units[i]);
    wr16(msg_group + 0x18 + n * 2, 0);
}

/* the port's group joins the game's message groups once there are some (as host/gen4.c's) */
#if COLO_XD
#define A_MESSAGE_SYSTEM 0x804E8348u   /* _pMw */
enum { MESSAGE_GROUPS = 4 };   /* (its groups listed from +4: host/gen4_game.h) */
#else
#define A_MESSAGE_SYSTEM 0x80478B08u   /* lbl_80478B08 */
enum { MESSAGE_GROUPS = 8 };
#endif
static void attach_messages(void)
{
    extern gptr GSmsgOpen(gptr group);
    gptr system = rd32(A_MESSAGE_SYSTEM);
    if (!system || !rd32(system + MESSAGE_GROUPS)) return;
    if (!msg_group) make_messages();
    if (!msg_group) return;
    for (gptr g = rd32(system + MESSAGE_GROUPS); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) return;
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));
    }
    GSmsgOpen(msg_group);
}

/* the Fairy type's name, as the type table's names are: a message key */
u32 colo_types_name(u32 type) { (void)type; return MSG(M_FAIRY); }

/* ---- its pictures ----
 * A pill (or XD's small square) of the Fairy type's pink, as each game draws its types: transparent round the rounded
 * corners, a light line along the top and a dark one along the bottom; Colosseum's with a dark rim and the name in
 * white outlined in black, XD's flat with the name in black. The name is drawn from Inter (host/hdfont.c
 * colo_hdfont_text), made bolder, and narrowed to fit. The games size a menu picture by its
 * part of the texture, so the texture is the picture's own size (as the type pictures on the disc are), drawn at four
 * times that and scaled down; in GX's tiled RGBA8, its width and height rounded up to fours. */
enum { TEX_HEAD = 0x80, SCALE = 4 };
static const u8 PINK[3] = { 238, 153, 172 };

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the picture: w x h pixels (in a texture of tw x th), its corners' radius r and its text `height` tall, in pixels */
static gptr make_picture(u32 w, u32 h, float r, const char* text, float height)
{
    extern gptr GStextureLoad(gptr data);
    extern int colo_hdfont_text(const char* utf8, float height, u8* out, int w, int h, int max_w);
    const u32 tw = (w + 3) & ~3u, th = (h + 3) & ~3u, bw = w * SCALE, bh = h * SCALE;
#if COLO_XD
    extern gptr colo_xd_texture_alloc(u32 size);
    gptr t = colo_xd_texture_alloc(TEX_HEAD + tw * th * 4);
#else
    gptr t = colo_low_alloc(TEX_HEAD + tw * th * 4);
#endif
    u8* cover = calloc(bw * bh, 1);
    u8* bold = calloc(bw * bh, 1);
    float* acc = calloc(tw * th * 4, sizeof(float));
    if (!t || !cover || !bold || !acc) { free(cover); free(bold); free(acc); return 0; }
    memset(G(t), 0, TEX_HEAD + tw * th * 4);
    wr16(t, (u16)tw); wr16(t + 2, (u16)th); wr8(t + 4, 32); wr8(t + 5, 1); wr8(t + 6, 1);
    wr32(t + 8, 0x45); wr32(t + 0x18, 2); wr32(t + 0x1C, 2);
    wr32(t + 0x28, TEX_HEAD); wr32(t + 0x4C, tw * th * 4);
    const float R = r * SCALE, in = 0.5f * SCALE;   /* (the pill half a pixel in from the picture's edge) */
    colo_hdfont_text(text, height * SCALE, cover, (int)bw, (int)bh, (int)(bw - 2 * R));
    /* bolder: each texel the most of its neighbours' within half a pixel; Colosseum's outline, a pixel past that */
    const int k = SCALE / 2;
    u8* outline = calloc(bw * bh, 1);
    if (!outline) { free(cover); free(bold); free(acc); return 0; }
    for (int y = 0; y < (int)bh; y++)
        for (int x = 0; x < (int)bw; x++) {
            u8 m = 0, o = 0;
            for (int dy = -k - SCALE; dy <= k + SCALE; dy++)
                for (int dx = -k - SCALE; dx <= k + SCALE; dx++) {
                    int xx = x + dx, yy = y + dy, d2 = dx * dx + dy * dy;
                    if (xx < 0 || yy < 0 || xx >= (int)bw || yy >= (int)bh) continue;
                    u8 c = cover[yy * bw + xx];
                    if (d2 <= k * k && c > m) m = c;
                    if (d2 <= (k + SCALE) * (k + SCALE) && c > o) o = c;
                }
            bold[y * bw + x] = m;
            outline[y * bw + x] = o;
        }
    for (u32 y = 0; y < bh; y++)
        for (u32 x = 0; x < bw; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float cx = clampf(px, in + R, bw - in - R), cy = clampf(py, in + R, bh - in - R);
            float dx = px - cx, dy = py - cy, d = R - __builtin_sqrtf(dx * dx + dy * dy);
            float alpha = clampf(d + 0.5f, 0, 1);
            float row = (py - in) / SCALE, shade = 1.0f;   /* in pixels from the pill's top */
            float rows = (float)h - 1.0f;
            if (row < 1) shade = 1.25f;                  /* the light line along the top */
            else if (row < 2) shade = 1.12f;
            else if (row > rows - 1) shade = 0.48f;      /* the dark lines along the bottom */
            else if (row > rows - 2) shade = 0.79f;
#if !COLO_XD
            if (d < 1.5f * SCALE) shade = 0.5f;          /* Colosseum's dark rim */
#endif
            float ink = bold[y * bw + x] / 255.0f, line = outline[y * bw + x] / 255.0f;
            float* a = acc + ((y / SCALE) * tw + x / SCALE) * 4;
            for (int c = 0; c < 3; c++) {
                float body = clampf(PINK[c] * shade + (shade > 1 ? (shade - 1) * 255 : 0), 0, 255);
#if COLO_XD
                float v = body * (1 - ink);                               /* black text */
#else
                float v = body * (1 - line) * (1 - ink) + 255 * ink;      /* white text outlined in black */
#endif
                a[c] += v * alpha;
            }
            a[3] += alpha;
        }
    u8* out = (u8*)G(t + TEX_HEAD);
    for (u32 y = 0; y < th; y++)
        for (u32 x = 0; x < tw; x++) {
            float* a = acc + (y * tw + x) * 4;
            u8 rgba[4] = { 0, 0, 0, 0 };
            if (a[3] > 0) for (int c = 0; c < 3; c++) rgba[c] = (u8)clampf(a[c] / a[3] + 0.5f, 0, 255);   /* (colour without alpha's weight) */
            rgba[3] = (u8)clampf(a[3] * 255 / (SCALE * SCALE) + 0.5f, 0, 255);
            u32 block = ((y / 4) * (tw / 4) + (x / 4)) * 64, i = (y % 4) * 4 + (x % 4);
            out[block + i * 2] = rgba[3]; out[block + i * 2 + 1] = rgba[0];
            out[block + 32 + i * 2] = rgba[1]; out[block + 32 + i * 2 + 1] = rgba[2];
        }
    free(cover); free(bold); free(acc); free(outline);
    gptr loaded = GStextureLoad(t);
    return loaded;
}

/* the picture's size in pixels, as colo_types_sprite cuts it */
static void picture_size(int small, u16* w, u16* h)
{
#if COLO_XD
    *w = small ? 21 : 72; *h = 18;
#else
    *w = small ? 23 : 79; *h = small ? 17 : 27;
#endif
}

/* the picture, made once and registered (again, if the game has dropped it) under its id */
static gptr picture(int small)
{
    extern void GSresRegisterResource(gptr data, u32 group, u32 id, u32 release);
#if COLO_XD
    extern gptr GSresGetResourceAllGroup(u32 id);
#define FIND GSresGetResourceAllGroup
#else
    extern gptr GSresFindById(u32 id);
#define FIND GSresFindById
#endif
    static gptr made[2];
    const u32 id = small ? TEX_FAIRY_SMALL : TEX_FAIRY;
    if (!made[small]) {
        int k = name_index();
        u16 w, h;
        picture_size(small, &w, &h);
#if COLO_XD
        made[small] = small ? make_picture(w, h, 4.0f, NAMES[k].small, 11.0f) : make_picture(w, h, 7.0f, NAMES[k].label, 11.0f);
#else
        made[small] = small ? make_picture(w, h, 4.0f, NAMES[k].small, 10.0f) : make_picture(w, h, 12.0f, NAMES[k].label, 15.0f);
#endif
        if (logging()) colo_log("types: the Fairy type's %s picture made (%s)\n", small ? "small" : "big", small ? NAMES[k].small : NAMES[k].label);
    }
    if (made[small] && FIND(id) != made[small]) GSresRegisterResource(made[small], 0, id, 0);
    return made[small];
#undef FIND
}

/* A menu sprite past the game's table: the Fairy type's pictures, else 0 (none, as the accessor gives). Each is the
 * ??? type's sprite with the port's texture, whole. */
gptr colo_types_sprite(u32 id)
{
    static gptr entry[2];
    if (!on || (id != SPRITE_FAIRY && id != SPRITE_FAIRY_SMALL)) return 0;
    int small = id == SPRITE_FAIRY_SMALL;
    gptr tex = picture(small);
    if (!tex) return 0;
    if (!entry[small]) {
        u16 tw, th;
        picture_size(small, &tw, &th);
#if COLO_XD
        extern gptr menuSpriteBiosGetPtr(u32 id);
        gptr from = menuSpriteBiosGetPtr(small ? XD_SMALL_MYSTERY : XD_SPRITE_MYSTERY);
        if (!from || !(entry[small] = colo_low_alloc(XD_SPRITE_ENTRY))) return 0;
        memcpy(G(entry[small]), G(from), XD_SPRITE_ENTRY);
        for (u32 v = 0; v < XD_VALS; v++) {   /* each language's: x, y, w, h, texture */
            gptr val = entry[small] + 8 + v * 12;
            wr16(val, 0); wr16(val + 2, 0); wr16(val + 4, tw); wr16(val + 6, th);
            wr32(val + 8, small ? TEX_FAIRY_SMALL : TEX_FAIRY);
        }
#else
        if (!(entry[small] = colo_low_alloc(SPRITE_ENTRY))) return 0;
        memcpy(G(entry[small]), G(SPRITES + SPRITE_MYSTERY * SPRITE_ENTRY), SPRITE_ENTRY);
        wr16(entry[small] + 8, 0); wr16(entry[small] + 0xA, 0); wr16(entry[small] + 0xC, tw); wr16(entry[small] + 0xE, th);
        wr32(entry[small] + 0x10, small ? TEX_FAIRY_SMALL : TEX_FAIRY);
#endif
    }
    return entry[small];
}

/* the Fairy type's sprites, as the type table's are */
u32 colo_types_sprite_id(u32 type, int small) { (void)type; return small ? SPRITE_FAIRY_SMALL : SPRITE_FAIRY; }

#if COLO_XD
/* ---- XD's summary chart ----
 * The summary's moves page has a chart beside the move's description: each type's name, in two columns (Normal to
 * Steel, Fire to Dark), and a mark for how well the move under the cursor does against it. The names are one picture
 * (menu sprite 0x359, item 0x1E7 of the window: part 116,45 222x126 of the summary's texture, drawn at 393,314 on the disc)
 * and each mark is an item of its own (0x1E8, Dark's, at 595,410, to 0x1F8, Normal's), drawn by menuPokemonStatusDrawWaza.
 * The Fairy type's row goes in the free place under Dark: patches/series-xd/630-xd-summary-fairy-row.patch has Dark's
 * mark draw its own and then, a row (13) down, the Fairy type's, worked out as the others are; its name is drawn here,
 * a row under DARK, from the picture's own letters (FAIRY, as F and IR of FIRE, A of DARK and Y of FLYING), so it is in
 * the chart's own lettering. Parts of the texture are drawn as the window draws the picture itself: a copy of the
 * picture's item with its part of the texture and its place changed (winSpriteDrawTexture, host/xd/menutex.c).
 * The picture is English, as every language pack leaves it; one that isn't the disc's (other than its part of its
 * texture) gets no name drawn. */
enum { CHART_ITEM = 0x1E7, CHART_U = 116, CHART_V = 45, CHART_W = 222, CHART_H = 126, LETTERS_H = 12,
       FAIRY_V = 153 };   /* (the row's letters' top less one, in the texture: Dark's are at 141) */
enum { SP_POS = 0x50, SP_PART = 0x5C, SP_SCALE = 0x68, SP_ROTATION = 0x70, SP_PLACE = 0x76,
       SP_SIZE = 0x78 };
/* the letters: their place in the texture (each with the blank column after it), left to right */
static const struct { u16 u, v, w; } FAIRY_LETTERS[] = {
    { 238, 49, 8 },     /* F, of FIRE */
    { 247, 140, 11 },   /* A, of DARK */
    { 246, 49, 13 },    /* IR, of FIRE */
    { 140, 101, 9 },    /* Y, of FLYING */
};
extern void winSpriteDrawTexture(gptr window, gptr sprite);

static gptr window_item(gptr window, u32 id)
{
    for (gptr p = rd32(window + 0x24); p; p = rd32(p)) if (rd16(p + 6) == id) return p;
    return 0;
}

/* The Fairy type's row of the chart, drawn while the Dark type's mark is (`sprite`, whose place is the origin): its
 * name now, and 1 when the caller is to draw its mark too (the Fairy type is on) */
int colo_types_xd_chart_row(gptr window, gptr sprite)
{
    static gptr copy;
    if (!on) return 0;
    gptr chart = window_item(window, CHART_ITEM);
    if (!chart || rd16(chart + SP_PART) != CHART_U || rd16(chart + SP_PART + 2) != CHART_V ||
        rd16(chart + SP_PART + 4) != CHART_W || rd16(chart + SP_PART + 6) != CHART_H) {
        static int told;
        if (!told) { told = 1; colo_log("types: the summary's chart isn't the disc's picture; its Fairy row has no name\n"); }
        return 1;
    }
    if (!copy && !(copy = colo_low_alloc(SP_SIZE))) return 1;
    /* from the chart's and Dark's mark's places as the window has them now, so the name stays with its mark */
    s32 x = (s16)rd16(chart + SP_POS) + (238 - CHART_U) - (s16)rd16(sprite + SP_POS);   /* (the right column's names start at 238) */
    const s32 y = (s16)rd16(chart + SP_POS + 2) + (FAIRY_V - CHART_V) - (s16)rd16(sprite + SP_POS + 2);
    for (u32 i = 0; i < sizeof FAIRY_LETTERS / sizeof FAIRY_LETTERS[0]; i++) {
        memcpy(G(copy), G(chart), SP_SIZE);
        wr32(copy, 0);
        wr16(copy + SP_POS, (u16)x); wr16(copy + SP_POS + 2, (u16)y);
        wr16(copy + 0x54, FAIRY_LETTERS[i].w); wr16(copy + 0x56, LETTERS_H);
        wr16(copy + SP_PART, FAIRY_LETTERS[i].u); wr16(copy + SP_PART + 2, FAIRY_LETTERS[i].v);
        wr16(copy + SP_PART + 4, FAIRY_LETTERS[i].w); wr16(copy + SP_PART + 6, LETTERS_H);
        wrf32(copy + SP_SCALE, 1.0f); wrf32(copy + SP_SCALE + 4, 1.0f); wrf32(copy + SP_ROTATION, 0.0f);
        wr8(copy + SP_PLACE, 0);
        winSpriteDrawTexture(window, copy);
        x += FAIRY_LETTERS[i].w;
    }
    return 1;
}

/* ---- XD's Strategy Memo matchup ----
 * The P*DA's Strategy Memo has a Matchup page: how well each type's moves do against the Pokemon, in two columns
 * (Normal to Steel, Fire to Dark), a row of 20 each. A row is three items of the window: a backdrop (0x120 to 0x130,
 * Dark's last), the type's picture (0x133 to 0x143, Dark's last) and the mark (0x144 to 0x154, Dark's last), drawn by
 * menuPdaMemoXD::PokemonAisyou. The Fairy type's row goes in the free place under Dark:
 * patches/series-xd/632-xd-memo-fairy-row.patch has Dark's mark draw its own and then, a row down, the Fairy type's,
 * worked out as the others are; its backdrop and picture are drawn here, as copies of Dark's a row down, the picture
 * the Fairy type's own (the one the page's header shows for a Fairy-type Pokemon). */
enum { MEMO_BACKDROP_DARK = 0x130, MEMO_PICTURE_DARK = 0x143, MEMO_ROW = 20, SP_TEX = 0x58 };

static void draw_row_below(gptr window, gptr sprite, gptr copy, gptr item, u32 tex)
{
    memcpy(G(copy), G(item), SP_SIZE);
    wr32(copy, 0);
    wr16(copy + SP_POS, (u16)((s16)rd16(item + SP_POS) - (s16)rd16(sprite + SP_POS)));
    wr16(copy + SP_POS + 2, (u16)((s16)rd16(item + SP_POS + 2) + MEMO_ROW - (s16)rd16(sprite + SP_POS + 2)));
    if (tex) {
        u16 w, h;
        picture_size(0, &w, &h);
        wr32(copy + SP_TEX, tex);
        wr16(copy + SP_PART, 0); wr16(copy + SP_PART + 2, 0); wr16(copy + SP_PART + 4, w); wr16(copy + SP_PART + 6, h);
    }
    winSpriteDrawTexture(window, copy);
}

/* The Fairy type's row of the matchup, drawn while the Dark type's mark is (`sprite`, whose place is the origin): its
 * backdrop and picture now, and how far down the caller is to draw its mark (0: the game has no Fairy type) */
int colo_types_xd_memo_row(gptr window, gptr sprite)
{
    static gptr copy;
    if (!on) return 0;
    if (!copy && !(copy = colo_low_alloc(SP_SIZE))) return MEMO_ROW;
    gptr backdrop = window_item(window, MEMO_BACKDROP_DARK), dark = window_item(window, MEMO_PICTURE_DARK);
    if (backdrop) draw_row_below(window, sprite, copy, backdrop, 0);
    if (dark && picture(0)) draw_row_below(window, sprite, copy, dark, TEX_FAIRY);
    return MEMO_ROW;
}
#endif

/* ---- the tables ---- */
void colo_types_sync(void)
{
    if (!on) return;
    attach_messages();
    gptr species = rd32(SPECIES_TABLE), species_count = rd32(SPECIES_COUNT);
    for (u32 i = 0; i < nspecies && species && species_count; i++) {
        const u8* e = species_types + i * 4;
        u32 id = be16(e);
#if COLO_XD
        id = colo_xd_species(id);
#endif
        gptr row = species + id * SPECIES_ROW;
        if (!id || id >= rd32(species_count) || (rd8(row + SP_TYPES) == e[2] && rd8(row + SP_TYPES + 1) == e[3])) continue;
        wr8(row + SP_TYPES, e[2]);
        wr8(row + SP_TYPES + 1, e[3]);
        if (logging()) colo_log("types: Pokemon %u is type %u/%u\n", id, e[2], e[3]);
    }
    gptr moves = rd32(MOVE_TABLE), move_count = rd32(MOVE_COUNT);
    for (u32 i = 0; i < nmoves && moves && move_count; i++) {
        const u8* e = move_types + i * 4;
        u32 id = be16(e);
#if COLO_XD
        id = colo_xd_move(id);
#endif
        if (!id || id >= rd32(move_count) || rd8(moves + id * MOVE_ROW + MV_TYPE) == e[2]) continue;
        wr8(moves + id * MOVE_ROW + MV_TYPE, e[2]);
        if (logging()) colo_log("types: move %u is type %u\n", id, e[2]);
    }
}

/* ---- moves the game hasn't ----
 * A saved Pokemon can know a move the game has only with a setting: a Fairy move learned with Gen 6 types on, a later
 * generation's move learned with its Pokemon or rules on. With the setting off the move table ends before it, and the
 * game would read a row past its table. So each time the tables are put right (colo_types_sync's caller, each pad read,
 * whether or not there's an expansion file), every Pokemon of the save in use (its party, its PC boxes, the Day-Care's,
 * XD's Purify Chamber's) that knows a move past the table forgets it: its other moves keep their order, PP and PP Ups,
 * and the slot is empty, as a slot the Pokemon never filled. A move the expansion file brings is never forgotten
 * (colo_packs_brings_move), even in a frame the table hasn't room for it yet. One that would know none at all knows the first move of
 * its species' level-up moves. With the setting on again, the move is gone; a relearner teaches it
 * again (a level-up move: host/partymoves.c; an Egg Move: host/evolutions.c). */
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 slot);
extern u32 pokemonCheckValid(gptr pokemon);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonWazaCreate(gptr pokemon, u32 slot, u32 waza);
#if COLO_XD
enum { POKEMON_MOVES = 0x80, POKEMON = 0xC4, SP_LEVEL_MOVES = 0xC4 };
#else
extern s8 pcboxGetNbPokemonBox(void);
extern gptr getPokemon__5PCBOXFScSc(gptr base, s8 box, s8 slot);
enum { POKEMON_MOVES = 0x78, SP_LEVEL_MOVES = 0xBA };
#endif
enum { ST_SPECIES = 0x6E, ST_MOVE = 0x7F };

static void forget_unknown(gptr p, u32 count, const char* where)
{
    static int checked;
    if (!p || pokemonCheckValid(p) != 1) return;
    u32 ids[4], bad = 0;
    extern int colo_packs_brings_move(u32 move);
    for (u32 k = 0; k < 4; k++) {
        ids[k] = pokemonGetStatus(p, 0, ST_MOVE, k) & 0xFFFF;
        if (ids[k] >= count && colo_packs_brings_move(ids[k])) return;   /* (the table hasn't room for it yet) */
        if (ids[k] >= count) bad = 1;
    }
    if (!bad) return;
    /* (the game's own reader and the slots at POKEMON_MOVES are the same, or nothing is changed) */
    for (u32 k = 0; k < 4; k++)
        if (rd16(p + POKEMON_MOVES + k * 4) != ids[k]) {
            if (!checked++) colo_log("types: a Pokemon's moves aren't where they were looked for; left as they are\n");
            return;
        }
    u8 kept[16];
    u32 n = 0;
    for (u32 k = 0; k < 4; k++) {
        if (ids[k] && ids[k] < count) { memcpy(kept + n * 4, G(p + POKEMON_MOVES + k * 4), 4); n++; }
        else if (ids[k]) colo_log("types: %s Pokemon %u forgot move %u, which the game hasn't now\n", where,
                                  pokemonGetStatus(p, 0, ST_SPECIES, 0) & 0xFFFF, ids[k]);
    }
    memset(G(p + POKEMON_MOVES), 0, 16);
    memcpy(G(p + POKEMON_MOVES), kept, n * 4);
    if (!n) {   /* none left: its species' first level-up move */
        gptr table = rd32(SPECIES_TABLE);
        u32 species = pokemonGetStatus(p, 0, ST_SPECIES, 0) & 0xFFFF, first = table ? rd16(table + species * SPECIES_ROW + SP_LEVEL_MOVES + 2) : 0;
        pokemonWazaCreate(p, 0, first && first < count ? first : 33 /* Tackle */);
    }
}

void colo_types_forget_unknown_moves(void)
{
    gptr moves = rd32(MOVE_TABLE), count_at = rd32(MOVE_COUNT);
    u32 count = moves && count_at ? rd32(count_at) : 0;
    gptr hero = savedataGetStatus(0, 2);
    if (!count || !hero) return;
    for (u32 i = 0; i < 6; i++) forget_unknown(heroBiosGetPokemonPtr(hero, (u16)i), count, "party");
#if COLO_XD
    extern s32 colo_xd_pc_box_count(void);
    extern gptr colo_xd_pc_box_pokemon(s32 box, s32 slot);
    for (s32 b = 0; savedataGetStatus(0, 3) && b < colo_xd_pc_box_count(); b++)   /* (every box: host/xd/pcboxes.c) */
        for (s32 i = 0; i < 30; i++) forget_unknown(colo_xd_pc_box_pokemon(b, i), count, "PC");
    gptr care = savedataGetStatus(0, 0xB);   /* SaveSodateya: its Pokemon at +8 */
    if (care) forget_unknown(care + 8, count, "Day-Care");
    gptr hall = savedataGetStatus(0, 0x15);  /* the Purify Chamber: 9 x 0x3D8, 5 Pokemon each */
    for (u32 k = 0; hall && k < 9; k++)
        for (u32 i = 0; i < 5; i++) forget_unknown(hall + 0x3D8 * k + POKEMON * i, count, "Purify Chamber");
#else
    for (s8 b = 0; b < pcboxGetNbPokemonBox(); b++)
        for (s8 i = 0; i < 30; i++) forget_unknown(getPokemon__5PCBOXFScSc(0, b, i), count, "PC");
    gptr care = savedataGetStatus(0, 11);
    if (care && rd8(care)) forget_unknown(care + 8, count, "Day-Care");
#endif
}
