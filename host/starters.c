/* Choose starters, a port feature: a new game can begin with two other Pokemon than Espeon and Umbreon.
 *
 * After the name screen, before the save is made (the title's savedataCreate(0, name), wrapped in
 * host/randomizer.c), the game asks whether to begin with Espeon and Umbreon. YES (where the cursor
 * starts) is the original game. NO opens a picker: every Pokemon in the species table in alphabetical
 * order of the names the game shows, as the game's own face pictures in a grid, with a row of letters
 * A to Z above it (L and R go to the previous and next letter); the first choice, then the second, then
 * a yes/no to begin with them (NO picks the second again). B goes back a step. The choices go to the two
 * starters the save is made with (heroPokemonGetBlacky and heroPokemonGetEifie, wrapped in
 * host/randomizer.c, which already swap a starter's species and give it the moves it knows at its
 * level). Levels stay the starters' own: the first is Umbreon's 26, the second Espeon's 25.
 *
 * Every Pokemon of the game's 386 can be chosen, and those the launcher has added (host/pokemonpacks.c): a later
 * generation's, and a Pokemon pack's own, which nothing else in the game hands out. A randomizer run that chooses
 * the starters asks nothing: the run's are used. A run that leaves them keeps the choice in its stamp (host/randomizer.c,
 * write_chosen), so with No repeats no Shadow Pokemon or gift is of a chosen starter's family.
 *
 * The picker is drawn by the port, of the game's parts: its framed panels (fn_8001E644, the PC's), its
 * face pictures, its text (GSmsgPrintColor, from a message group of the port's own) and its type icons.
 * It is drawn in the menu daemon's pass before the windows (menuOffScreenDraw, wrapped), so the game's
 * message windows and yes/no come over it and the screen fade over all. Its input is the menu system's
 * (windowGetKeyInfo), read on the title's thread, which waits a frame at a time as the game's own menus do.
 *
 * Faces: the game's face loader keeps 24 at a time (menuFaceInit(0x18)), loading each from the disc in a
 * frame or two. From the question on, the picker asks it for faces a few at a time and copies each one
 * loaded into a texture of its own (low memory, GStextureLoad again), which it draws from: what is shown
 * first, then the rows around it, then each letter's first rows, then the rest. So a page or letter is
 * usually ready before the cursor gets there, and nothing waits for the 24 slots. It asks for no more once
 * the save is made, and lets the reads it asked for finish first (wait_for_faces), leaving the loader to the game.
 *
 * XD (COLO_XD): one starter, Eevee, made in savedataCreate itself (Hero::pokemonGet, level 10, Tackle, Tail Whip, Bite
 * and Sand-Attack, 1250 experience points). savedataCreate is wrapped here: after the name, the game asks whether to
 * begin with Eevee, NO opens the same picker for one Pokemon, then a yes/no to begin with it. The choice is made by
 * savedataCreate as Eevee would be (patches/series-xd/51-xd-choose-starter.patch): the same level, its own moves at
 * that level (pokemonCreate's, as none are given), and Eevee's 1250 experience points where they are within level
 * 10 for the Pokemon's growth rate, else the nearest of that level's; its friendship (215) and shininess (rolled with
 * no lock, as Eevee's is in retail) are Eevee's. XD's pieces: its framed boxes are drawn as plain panels
 * (menuSubDrawTile), its text by GSmsgPrint2, its faces by the menu face loader (menuFaceLoadFromID, 25 slots, the
 * same copying as here), on the menu layer (7) in menuOffScreenDraw, before the windows. Every species row with a
 * National Dex number can be chosen (XD's 386 and the Poke Spot rows 413 and 414; a later generation's from the
 * launcher's file, host/xd/packs.c).
 *
 * COLO_CHOOSE_STARTERS=0 asks nothing (the original game). COLO_STARTERS_LOG=1 logs the picker's steps. */
#include "colo.h"
#include "partymoves.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if COLO_XD
#define N_PICKS 1   /* Eevee */
#else
#define N_PICKS 2   /* Umbreon, then Espeon */
#endif
enum {
    MSG_GROUP = 0x7C8,
    M_ASK = 1, M_FIRST, M_SECOND, M_HINT, M_CONFIRM, M_INFO, M_LEVEL, M_COUNT, DYNAMIC_FIRST = M_CONFIRM, TEXT_ROOM = 160,
    M_LETTER = 0x100,   /* A to Z, 26 of them */
    LETTERS = 26,
    /* a species' row of common_rel */
#if COLO_XD
    SPECIES_SIZE = 0x124,
#else
    SPECIES_SIZE = 0x11C,
#endif
    SP_NATIONAL = 0x12, SP_NAME = 0x18, SP_TYPES = 0x30, ST_FACE = 0x5B, MAX_SPECIES = 4096, NAME_LEN = 12,
    /* the menu system's key bits */
    K_UP = 0x1, K_DOWN = 0x2, K_LEFT = 0x4, K_RIGHT = 0x8, K_A = 0x10, K_B = 0x20, K_L = 0x200, K_R = 0x400,
    /* sound events of a menu (menuPlaySe), with the title menu's sounds (XD: the yes/no's, menu 0x35) */
#if COLO_XD
    SOUND_MENU = 0x35,
#else
    SOUND_MENU = 0xAA,
#endif
    SE_MOVE = 1, SE_DECIDE = 2, SE_BACK = 3,
    /* the grid, in the game's 640x480 */
    COLS = 7, ROWS = 3, CELL = 70, FACE = 52, FACE_TEXELS = 0x2A, BAR = 18,
    PANEL_W = COLS * CELL + BAR, PANEL_X = (640 - PANEL_W) / 2, GRID_X = PANEL_X, GRID_Y = 124, LETTERS_Y = 82,
    FADE_FRAMES = 8,
    /* a face's texture: the loader's buffer (0x6EC0, a GStextureHandle and its texels; XD's 0x1F60, a GStexture and
     * its texels, laid out alike); faces asked for at once */
#if COLO_XD
    FACE_BYTES = 0x1F60,
#else
    FACE_BYTES = 0x6EC0,
#endif
    TEX_LEVELS = 5, TEX_MIPS = 0x28, TEX_TLUT = 0x48, IN_FLIGHT = 12
};
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#if COLO_XD
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number */
#define MESSAGES 0x804E8348u        /* _pMw: the message system, its first group at +4 */
#define MESSAGE_GROUPS 4
#define UNOWN_FACE_A 0x305          /* unknown_face_id_tbl[0].a, menuFace.cpp */
#define LAYER 7                     /* the menu's layer, active in menuDaemon */
#else
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
#define MESSAGES 0x80478B08u
#define MESSAGE_GROUPS 8
#define UNOWN_FACES 0x8035B478u   /* lbl_8035B478: Unown's face per form, normal and shiny */
#define VTX_COLOR 0x80314E08u     /* lbl_80314E08: position and colour */
#define VTX_TEXTURE 0x80314F98u   /* lbl_80314F98: position, colour and texture (winSpriteDrawTexture's) */
#endif

#if COLO_XD
extern void GSthreadSwitch(void);
#define _threadSwitch GSthreadSwitch
extern s32 menuFaceLoadFromID(u16 key, gptr callback, gptr arg);
extern s8 menuFaceSearchEnable(u16 key);
extern u32 menuFaceGetTexID(u16 key);
extern gptr GSresGetResourceAllGroup(u32 id);
extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
extern void menuSubDrawTile(s32 layer, s32 x, s32 y, s32 w, s32 h, gptr color);
extern void spriteSetOffset(s32 layer, s16 x, s16 y);
extern void spriteGetOffset(s32 layer, gptr x, gptr y);
extern void spriteClearScissor(s32 layer);
extern void spriteClearEnv(s32 layer);
extern void spriteSetEnv(s32 layer);
extern void windowDrawSprite(s16 x, s16 y, gptr window, u16 sprite, u32 flags, s32 layer);
extern u32 zokuseiBiosGetSpriteID(u32 type);
extern void GSgfxSetupRenderAndSelect(gptr vf);
extern gptr GSgfxVFBuildTemp(s32 a, s32 b, s32 c, s32 d, s32 e, s32 f, s32 g, s32 h, s32 i);
extern void GSgfxSetTUnitUserColorArg(u8 unit, u32 a, u32 b, u32 c, u32 d);
extern void GSgfxSetTUnitUserColorOp(u8 unit, u32 op, u32 bias, u32 scale, u8 clamp, u32 reg);
extern void GSgfxSetTUnitUserAlphaArg(u8 unit, u32 a, u32 b, u32 c, u32 d);
extern void GSgfxSetTUnitUserAlphaOp(u8 unit, u32 op, u32 bias, u32 scale, u8 clamp, u32 reg);
extern void GSgfxSelectTexture(u8 map, gptr texture);
extern void GSgfxSetPrimitiveType(u32 type);
extern void GSgfxBeginSurface(u16 count);
extern void GSgfxVertex2f(f32 x, f32 y);
extern void GSgfxColor4u8(u8 r, u8 g, u8 b, u8 a);
extern void GSgfxTexCoord2f(f32 s, f32 t);
extern void GSgfxEndSurface(void);
extern void GSprimSetQuadVertexOrder(s32 order);
extern void GSprimSetBlendMode(s32 mode);
extern gptr menuDataBiosGetPtr(s32 id);
extern gptr menuSeBiosGetPtr(u32 table);
extern u16 menuSeBiosGetSndId(gptr table, s32 event);
extern void GSsndPlayNow(u16 sound);
#else
extern void _threadSwitch(void);
#endif
extern gptr windowGetKeyInfo(void);
#if !COLO_XD
extern void menuPlaySe(u32 id, s32 event);
#endif
extern void winMsgOpen(s32 kind, u32 message, s32 a, s32 b);
extern void winMsgClose(s32 a);
extern s8 menuSubOpenYesNo(s32 a, s32 x, s32 y, s32 b);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 rare);
extern gptr GStextureLoad(gptr data);
extern u16 GStextureGetXsize(gptr tex);
extern u16 GStextureGetYsize(gptr tex);
extern gptr GSmsgGetGSchar(u32 key);
extern s32 GSmsgGetRect(u32 key);
extern int colo_randomizer_makes_starters(void);   /* host/randomizer.c, both games */
#if !COLO_XD
extern u16 menuFaceRequestPokemon(u16 key, gptr callback, u32 arg);
extern s8 menuFaceIsReady(u16 key);
extern gptr _menuFaceBiosGetPtr__FUs(u16 key);
extern gptr GSresFindById(gptr key);
extern s32 GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key);
extern void fn_800FE6D0(s16 x, s16 y);
extern void fn_800FE6AC(gptr x, gptr y);
extern void fn_800FE35C(void);
extern void spriteSetEnv(void);
extern void fn_8001E644(s32 x, s32 y, s32 width, s32 height, u8 alpha);
extern void windowDrawSprite(s16 x, s16 y, gptr window, u16 sprite, u32 flip);
extern u16 fn_8010C46C(u16 type);
extern void gfxSetFlags(s32 flags);
extern void gfxClearFlags(s32 flags);
extern void gfxSetBlendMode(s32 a, s32 b, s32 c);
extern void gfxLoadTexture(s32 slot, gptr texture);
extern void gfxSetPrimitive(s32 primitive);
extern void gfxSetVtxDesc(gptr desc);
extern void gfxBegin(s32 count);
extern void gfxVtxPos2s16(s32 x, s32 y);
extern void gfxVtxColor4u8(s32 slot, u32 r, u32 g, u32 b, u32 a);
extern void gfxVtxTexCoord(s32 slot, f32 u, f32 v);
extern void gfxEnd(void);
#endif

static int logging(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_STARTERS_LOG") != NULL;
    return on;
}

int colo_choose_starters_enabled(void)
{
    const char* e = getenv("COLO_CHOOSE_STARTERS");
    return !(e && !strcmp(e, "0"));
}

static gptr species_row(u32 id) { return rd32(SPECIES_TABLE) + id * SPECIES_SIZE; }
static u32 species_count(void) { return rd32(SPECIES_TABLE) && rd32(SPECIES_COUNT) ? rd32(rd32(SPECIES_COUNT)) : 0; }
static u32 national(u32 id) { return rd16(species_row(id) + SP_NATIONAL); }

/* ---- the port's text, in a message group of its own (as host/gen4.c's): fixed texts, the letters, and
 * texts made as they are shown, each in room of its own ---- */

static const struct { u32 key; const char* text; } texts[] = {
#if COLO_XD
    { M_ASK, "Would you like to begin your journey{00}with EEVEE?" },
    { M_FIRST, "Choose your POKéMON." },
    { M_SECOND, "" },
#else
    { M_ASK, "Would you like to begin your journey{00}with ESPEON and UMBREON?" },
    { M_FIRST, "Choose your first POKéMON." },
    { M_SECOND, "Choose your second POKéMON." },
#endif
    { M_HINT, "A: Choose   B: Back   L/R: Letter" },
};
enum { FIXED = sizeof texts / sizeof texts[0], MADE = M_COUNT - DYNAMIC_FIRST, ENTRIES = FIXED + LETTERS + MADE };
static gptr msg_group, dynamic[M_COUNT];

static u32 put_char(gptr at, u32 u) { if (at) { wr8(at, (u8)(u >> 8)); wr8(at + 1, (u8)u); } return 2; }

/* text (UTF-8, {XX} a control) as the game's UTF-16 big-endian with no end, at `out` (0 measures) */
static u32 encode(const char* text, gptr out)
{
    u32 n = 0;
    for (const char* c = text; *c; c++) {
        if (c[0] == '{' && c[1] && c[2] && c[3] == '}') {
            char hex[3] = { c[1], c[2], 0 };
            if (out) { wr8(out + n, 0xFF); wr8(out + n + 1, 0xFF); wr8(out + n + 2, (u8)strtoul(hex, NULL, 16)); }
            n += 3; c += 3;
            continue;
        }
        u32 u = (u8)*c;
        if ((u & 0xE0) == 0xC0 && c[1]) { u = (u & 0x1F) << 6 | ((u8)c[1] & 0x3F); c++; }
        n += put_char(out ? out + n : 0, u);
    }
    return n;
}

static void make_messages(void)
{
    u32 keys[ENTRIES], size = 0x10 + ENTRIES * 8;
    const char* source[ENTRIES];
    char letters[LETTERS][2];
    for (u32 i = 0; i < FIXED; i++) { keys[i] = texts[i].key; source[i] = texts[i].text; }
    for (u32 i = 0; i < LETTERS; i++) {
        letters[i][0] = (char)('A' + i); letters[i][1] = 0;
        keys[FIXED + i] = M_LETTER + i; source[FIXED + i] = letters[i];
    }
    for (u32 k = 0; k < MADE; k++) { keys[FIXED + LETTERS + k] = DYNAMIC_FIRST + k; source[FIXED + LETTERS + k] = NULL; }
    for (u32 i = 0; i < ENTRIES; i++) size += source[i] ? encode(source[i], 0) + 2 : TEXT_ROOM;
    msg_group = colo_low_alloc(size);
    memset(G(msg_group), 0, size);
    wr16(msg_group, MSG_GROUP); wr16(msg_group + 4, (u16)ENTRIES);
    /* by key, as the game looks a key up (a binary search) */
    u32 order[ENTRIES];
    for (u32 i = 0; i < ENTRIES; i++) {
        u32 j = i;
        for (; j > 0 && keys[order[j - 1]] > keys[i]; j--) order[j] = order[j - 1];
        order[j] = i;
    }
    u32 at = 0x10 + ENTRIES * 8;
    for (u32 k = 0; k < ENTRIES; k++) {
        u32 i = order[k];
        wr32(msg_group + 0x10 + k * 8, keys[i]); wr32(msg_group + 0x14 + k * 8, at);
        if (source[i]) at += encode(source[i], msg_group + at) + 2;   /* and its end, 0 */
        else { dynamic[keys[i]] = msg_group + at; at += TEXT_ROOM; }
    }
}

/* the group joins the game's, with the font of its first */
static void attach_messages(void)
{
    extern gptr GSmsgOpen(gptr group);
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + MESSAGE_GROUPS)) return;
    if (!msg_group) make_messages();
    for (gptr g = rd32(system + MESSAGE_GROUPS); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) return;
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));
    }
    GSmsgOpen(msg_group);
}

/* A made text: pieces of UTF-8 and species names, written into the text's room. */
typedef struct { gptr at; u32 n; } Text;
static Text text_begin(u32 key) { Text t = { dynamic[key], 0 }; return t; }
static void text_add(Text* t, const char* s)
{
    u32 n = encode(s, 0);
    if (t->n + n + 2 > TEXT_ROOM) return;
    t->n += encode(s, t->at + t->n);
}
static void text_name(Text* t, u32 species)
{
    gptr name = GSmsgGetGSchar(rd32(species_row(species) + SP_NAME));
    for (u32 i = 0; name && i < 20; i++) {
        u16 c = rd16(name + i * 2);
        if (!c || c == 0xFFFF || t->n + 4 > TEXT_ROOM) break;
        t->n += put_char(t->at + t->n, c);
    }
}
static void text_end(Text* t) { wr16(t->at + t->n, 0); }

/* ---- what can be chosen: species ids by name ---- */

static u16 pool[MAX_SPECIES];
static u32 pool_n;
static u16 sort_key[MAX_SPECIES][NAME_LEN];   /* a name to sort by: capitals, É as E, no spaces or marks */
static s32 letter_first[LETTERS];             /* the first index of each letter, -1 for none */

static void make_sort_key(u32 id, u16* key)
{
    gptr name = GSmsgGetGSchar(rd32(species_row(id) + SP_NAME));
    u32 n = 0;
    memset(key, 0, NAME_LEN * 2);
    for (u32 i = 0; name && i < 20 && n < NAME_LEN - 1; i++) {
        u32 c = rd16(name + i * 2);
        if (!c || c == 0xFFFF) break;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c == 0xE9 || c == 0xC9) c = 'E';
        if (c == ' ' || c == '.' || c == '\'' || c == '-') continue;
        key[n++] = (u16)c;
    }
}

static int before(u16 a, u16 b)
{
    int c = 0;
    for (u32 i = 0; i < NAME_LEN && !c; i++) c = (int)sort_key[a][i] - (int)sort_key[b][i];
    return c ? c < 0 : national(a) < national(b);
}

static s32 letter_of(u32 index)
{
    u32 c = index < pool_n ? sort_key[pool[index]][0] : 0;
    return c >= 'A' && c <= 'Z' ? (s32)(c - 'A') : -1;
}

static void make_pool(void)
{
    u32 count = species_count();
    if (count > MAX_SPECIES) count = MAX_SPECIES;
    pool_n = 0;
    for (u32 id = 1; id < count; id++) {
        if (!national(id)) continue;
        make_sort_key(id, sort_key[id]);
        u32 at = pool_n++;
        while (at && before((u16)id, pool[at - 1])) { pool[at] = pool[at - 1]; at--; }
        pool[at] = (u16)id;
    }
    for (u32 l = 0; l < LETTERS; l++) letter_first[l] = -1;
    for (u32 i = pool_n; i-- > 0;) { s32 l = letter_of(i); if (l >= 0) letter_first[l] = (s32)i; }
}

static s32 pool_index(u32 species)
{
    for (u32 i = 0; i < pool_n; i++) if (pool[i] == species) return (s32)i;
    return 0;
}

/* ---- the picker ---- */

static struct {
    int shown;          /* drawn */
    int loading;        /* faces are being asked for */
    u32 step;           /* 0 the first, 1 the second */
    s32 at, top;        /* the cursor's index, the first row shown */
    float frames;       /* since it was shown, for its fade in (60 fps frames: colo_vi_frame_share) */
    u32 out;            /* frames into its fade out */
    u16 chosen[N_PICKS];
} pick;

static u32 rows_total(void) { return (pool_n + COLS - 1) / COLS; }

static void keep_cursor_shown(void)
{
    s32 row = pick.at / COLS;
    if (row < pick.top) pick.top = row;
    if (row >= pick.top + ROWS) pick.top = row - ROWS + 1;
    s32 last = (s32)rows_total() - ROWS;
    if (pick.top > last) pick.top = last > 0 ? last : 0;
    if (pick.top < 0) pick.top = 0;
}

/* the cursor on index `at`, with its row at the top as a letter's first is */
static void jump_to(s32 at)
{
    pick.at = at;
    pick.top = at / COLS;
    keep_cursor_shown();
}

/* ---- faces: the game loads them, the picker keeps a copy of each ---- */

static gptr faces[MAX_SPECIES];   /* a texture of the port's, by species */
static u16 in_flight[IN_FLIGHT];  /* species asked for and not yet copied */
static gptr face_block;           /* room for every face of the pool */
static u32 faces_made;

static u16 face_key(u32 species)
{
#if COLO_XD
    if (species == 0xC9) return UNOWN_FACE_A;
#else
    if (species == 0xC9) return rd16(UNOWN_FACES);   /* Unown A */
#endif
    return (u16)pokemonGetStatus(0, species, ST_FACE, 0);
}

#if COLO_XD
/* XD's loader: menuFaceSearchEnable is 1 for loaded, 0 for asked, -1 for not in its list */
static s8 menuFaceIsReady(u16 key) { return menuFaceSearchEnable(key); }
static void menuFaceRequestPokemon(u16 key, gptr callback, u32 arg) { menuFaceLoadFromID(key, callback, arg); }
static gptr face_texture(u16 key) { u32 id = menuFaceGetTexID(key); return id ? GSresGetResourceAllGroup(id) : 0; }
#endif

/* Once the picker is done, the face loader's reads asked for here are finished (a few frames) before the game goes
 * on. Each face read, as it ends, starts the next one asked for, and the next scene's load drops a read still going:
 * its face would stay "being read" for good, and the loader, which reads one at a time, would read no other. In
 * Colosseum that left the party's faces black at the Outskirt Stand and its summary waiting for one (until the
 * first battle starts the loader afresh); in XD the next scene waited for the disc (a NO after the question is
 * slow enough). */
static void wait_for_faces(void)
{
#if COLO_XD
    extern u8 menuFaceCheckLoading(void);
#else
    extern u8 fn_8010B560(void);   /* Colosseum's menuFaceCheckLoading: a face slot (lbl_8047AD4C) is being read */
#endif
    for (int frames = 0; frames < 600; frames += colo_vi_whole_frame()) {
#if COLO_XD
        int waiting = menuFaceCheckLoading();
#else
        int waiting = fn_8010B560();
#endif
        for (u32 k = 0; k < IN_FLIGHT && !waiting; k++) waiting = in_flight[k] && menuFaceIsReady(face_key(in_flight[k])) == 0;
        if (!waiting) { if (logging()) colo_log("starters: the face loader is idle after %d frames\n", frames); break; }
        _threadSwitch();
    }
}

#if COLO_XD
/* XD: a texture must be in MEM1 for the GPU to reach it (its address register holds 21 bits of a 32-byte unit), so the
 * copies are in a block of the game's heap, up to the whole pool when the heap has room (keeping FACE_HEAP_RESERVE
 * free for windows and the loader), else those of the faces the cursor is nearest stay (keep_stamp, load_faces) and
 * the others give their room up. The block is freed once the save is made. */
enum { FACE_SLOTS_MAX = MAX_SPECIES, FACE_HEAP_RESERVE = 0x200000 };
extern gptr GSmemAllocAlign(u32 size, u16 align);
extern void GSmemFree(gptr p);
extern u32 GSmemGetLargestFree(void);
static u32 face_slots;
static int face_alloc_tried;
static u16 slot_species[FACE_SLOTS_MAX];
static u32 keep_stamp[MAX_SPECIES], stamp;

static void alloc_faces_xd(void)
{
    if (face_block || face_alloc_tried) return;
    face_alloc_tried = 1;
    u32 avail = GSmemGetLargestFree();
    u32 want = pool_n < FACE_SLOTS_MAX ? pool_n : FACE_SLOTS_MAX;
    u32 floor = want < 24 ? want : 24;
    u32 max_fit = avail > FACE_HEAP_RESERVE ? (avail - FACE_HEAP_RESERVE) / FACE_BYTES : 0;
    if (max_fit < floor && avail > 64) {
        max_fit = (avail - 64) / FACE_BYTES;
        if (max_fit > 64) max_fit = 64;
    }
    if (want > max_fit) want = max_fit;
    while (want >= floor && !face_block) {
        if (GSmemGetLargestFree() >= want * FACE_BYTES + 64) face_block = GSmemAllocAlign(want * FACE_BYTES, 32);
        if (face_block) { face_slots = want; break; }
        if (want == floor) break;
        want = want > 64 ? (want > 128 ? want - 64 : 64) : (want > floor + 8 ? want - 8 : floor);
    }
    if (!face_block) face_slots = 0;
    if (logging()) colo_log("starters: room for %u faces in the game's heap (largest free %u)\n", face_slots, GSmemGetLargestFree());
}

static gptr copy_face_xd(u16 key, u16 species)
{
    gptr tex = face_texture(key);
    if (!tex) return 1;   /* none to draw */
    if (!face_block) alloc_faces_xd();
    if (!face_block) return 0;
    u32 slot = face_slots;
    for (u32 k = 0; k < face_slots && slot == face_slots; k++) if (!slot_species[k]) slot = k;
    for (u32 k = 0; k < face_slots && slot == face_slots; k++) if (keep_stamp[slot_species[k]] != stamp) slot = k;
    if (slot == face_slots) return 0;   /* every one is near the cursor: later */
    if (slot_species[slot]) faces[slot_species[slot]] = 0;
    slot_species[slot] = species;
    gptr t = face_block + slot * FACE_BYTES;
    memcpy(G(t), G(tex), FACE_BYTES);
    u32 levels = rd8(t + TEX_LEVELS);
    for (u32 i = 0; i < levels && i < 8; i++) wr32(t + TEX_MIPS + i * 4, rd32(t + TEX_MIPS + i * 4) - tex);
    if (rd32(t + TEX_TLUT)) wr32(t + TEX_TLUT, rd32(t + TEX_TLUT) - tex);
    return GStextureLoad(t);
}

static void free_faces(void)
{
    if (face_block) GSmemFree(face_block);
    face_block = 0;
    face_slots = 0;
    face_alloc_tried = 0;
    memset(faces, 0, sizeof faces);
    memset(slot_species, 0, sizeof slot_species);
    memset(in_flight, 0, sizeof in_flight);
}
#else
/* the loader's texture for a face, copied: its offsets back as the disc has them, then loaded again */
static gptr copy_face(u16 key)
{
    gptr res = _menuFaceBiosGetPtr__FUs(key), tex = res ? GSresFindById(res) : 0;
    if (!tex) return 0;
    if (!face_block) {
        face_block = colo_low_alloc(pool_n * FACE_BYTES + 32);
        if (!face_block) return 0;
        face_block = (face_block + 31) & ~31u;
    }
    if (faces_made >= pool_n) return 0;
    gptr t = face_block + faces_made++ * FACE_BYTES;
    memcpy(G(t), G(tex), FACE_BYTES);
    u32 levels = rd8(t + TEX_LEVELS);
    for (u32 i = 0; i < levels && i < 8; i++) wr32(t + TEX_MIPS + i * 4, rd32(t + TEX_MIPS + i * 4) - tex);
    if (rd32(t + TEX_TLUT)) wr32(t + TEX_TLUT, rd32(t + TEX_TLUT) - tex);
    return GStextureLoad(t);
}
#endif

/* Each frame while the picker may be needed: faces asked for are copied once loaded, and the next ones
 * the cursor may reach are asked for, a few at a time, so the loader's 24 slots hold them until copied. */
/* in turn: the rows shown, the rows a page around, each other letter's first rows (nearest first), then all by distance */
#define FACE_ORDER() \
    s32 rows = (s32)rows_total(), cur = letter_of((u32)pick.at), order[MAX_SPECIES / COLS * 2 + LETTERS * ROWS + 64]; \
    u32 n = 0; \
    for (s32 r = 0; r < ROWS; r++) order[n++] = pick.top + r; \
    for (s32 e = 1; e <= ROWS; e++) { order[n++] = pick.top - e; order[n++] = pick.top + ROWS - 1 + e; } \
    for (s32 d = 1; d <= LETTERS / 2; d++) { \
        for (s32 side = -1; side <= 1; side += 2) { \
            if (d == LETTERS / 2 && side > 0) continue; \
            s32 l = ((cur + side * d) % LETTERS + LETTERS) % LETTERS; \
            if (cur < 0 || letter_first[l] < 0) continue; \
            for (s32 r = 0; r < ROWS; r++) order[n++] = letter_first[l] / COLS + r; \
        } \
    } \
    for (s32 d = ROWS + 1; d < rows; d++) { order[n++] = pick.top - d; order[n++] = pick.top + ROWS - 1 + d; }

static void load_faces(void)
{
#if COLO_XD
    alloc_faces_xd();
    if (!face_block) return;
    FACE_ORDER()
    /* the faces kept: at most face_slots of that order, so every kept face always has a slot to copy into */
    stamp++;
    u32 kept = 0;
    for (u32 o = 0; o < n && kept < face_slots; o++) {
        s32 row = order[o];
        if (row < 0 || row >= rows) continue;
        for (s32 c = 0; c < COLS && kept < face_slots; c++) {
            u32 i = (u32)(row * COLS + c);
            if (i >= pool_n) break;
            u16 s = pool[i];
            if (keep_stamp[s] != stamp && faces[s] != 1 && face_key(s)) { keep_stamp[s] = stamp; kept++; }
        }
    }
#endif
    u32 wanted = 0;
    for (u32 k = 0; k < IN_FLIGHT; k++) {
        u16 s = in_flight[k];
        if (!s) continue;
        u16 key = face_key(s);
        s8 ready = menuFaceIsReady(key);
#if COLO_XD
        if (ready == 1) { if (keep_stamp[s] == stamp && !faces[s]) faces[s] = copy_face_xd(key, s); in_flight[k] = 0; }
#else
        if (ready == 1) { if (!faces[s]) { faces[s] = copy_face(key); if (!faces[s]) faces[s] = 1; } in_flight[k] = 0; }
#endif
        else if (ready < 0) in_flight[k] = 0;   /* its slot went to another: asked for again below */
        else wanted++;   /* asked once: asking again would send it behind the newer ones, which the loader takes first */
    }
    if (wanted >= IN_FLIGHT) return;
#if !COLO_XD
    FACE_ORDER()
#endif
    for (u32 o = 0; o < n && wanted < IN_FLIGHT; o++) {
        s32 row = order[o];
        if (row < 0 || row >= rows) continue;
        for (s32 c = 0; c < COLS && wanted < IN_FLIGHT; c++) {
            u32 i = (u32)(row * COLS + c);
            if (i >= pool_n) break;
            u16 s = pool[i], key = face_key(s);
            if (faces[s]) continue;
            if (!key) { faces[s] = 1; continue; }
#if COLO_XD
            if (!menuFaceGetTexID(key)) { faces[s] = 1; continue; }
            if (keep_stamp[s] != stamp) { wanted = IN_FLIGHT; break; }   /* past the faces kept */
#endif
            int asked = 0;
            for (u32 k = 0; k < IN_FLIGHT; k++) asked |= in_flight[k] == s;
            if (asked) continue;
            for (u32 k = 0; k < IN_FLIGHT; k++) if (!in_flight[k]) { in_flight[k] = s; break; }
            menuFaceRequestPokemon(key, 0, 0);
            wanted++;
        }
    }
}

/* ---- drawing ---- */

#if COLO_XD
static gptr tile_color;   /* menuSubDrawTile's colour, r g b a */

static void tile(s32 x, s32 y, s32 w, s32 h, u32 color)
{
    if (w <= 0 || h <= 0) return;
    if (!tile_color) tile_color = colo_low_alloc(4);
    wr32(tile_color, color);
    menuSubDrawTile(LAYER, x, y, w, h, tile_color);
}

/* XD: a gradient as strips of plain tiles (menuSubDrawTile has one colour) */
static void quad(s32 x, s32 y, s32 w, s32 h, u32 top, u32 bottom)
{
    s32 strips = top == bottom || h < 16 ? 1 : h / 8;
    for (s32 i = 0; i < strips; i++) {
        s32 y0 = y + h * i / strips, y1 = y + h * (i + 1) / strips;
        u32 c = 0;
        for (int k = 0; k < 32; k += 8) {
            s32 t = (s32)(top >> k & 0xFF), b = (s32)(bottom >> k & 0xFF);
            c |= (u32)(t + (b - t) * (2 * i + 1) / (2 * strips)) << k;
        }
        tile(x, y0, w, y1 - y0, c);
    }
}

static void outline(s32 x, s32 y, s32 w, s32 h, s32 t, u32 color)
{
    quad(x, y, w, t, color, color);
    quad(x, y + h - t, w, t, color, color);
    quad(x, y + t, t, h - 2 * t, color, color);
    quad(x + w - t, y + t, t, h - 2 * t, color, color);
}

/* a face, as _menuFaceDispFromID draws one: the picture's first 42x42 texels, texture times vertex colour */
static int draw_face_texture(gptr tex, s32 x, s32 y, s32 size, u32 alpha, int rare)
{
    if (tex <= 1) return 0;
    f32 top = rare && GStextureGetYsize(tex) > FACE_TEXELS ? (f32)FACE_TEXELS / GStextureGetYsize(tex) : 0;
    f32 u = (f32)FACE_TEXELS / (f32)GStextureGetXsize(tex), v = (f32)FACE_TEXELS / (f32)GStextureGetYsize(tex);
    GSprimSetBlendMode(1);
    GSgfxSetupRenderAndSelect(GSgfxVFBuildTemp(0, 4, 0, 0, 1, 5, 1, 1, 4));
    GSgfxSetTUnitUserColorArg(0, 0xF, 8, 0xA, 0xF);   /* zero, texture, rasterized, zero: texture x vertex */
    GSgfxSetTUnitUserColorOp(0, 0, 0, 0, 1, 0);
    GSgfxSetTUnitUserAlphaArg(0, 7, 4, 5, 7);
    GSgfxSetTUnitUserAlphaOp(0, 0, 0, 0, 1, 0);
    GSgfxSelectTexture(0, tex);
    GSgfxSetPrimitiveType(0x80);   /* quads */
    GSgfxBeginSurface(4);
    GSgfxVertex2f((f32)x, (f32)y);                 GSgfxColor4u8(255, 255, 255, (u8)alpha); GSgfxTexCoord2f(0, top);
    GSgfxVertex2f((f32)(x + size), (f32)y);        GSgfxColor4u8(255, 255, 255, (u8)alpha); GSgfxTexCoord2f(u, top);
    GSgfxVertex2f((f32)(x + size), (f32)(y + size)); GSgfxColor4u8(255, 255, 255, (u8)alpha); GSgfxTexCoord2f(u, top + v);
    GSgfxVertex2f((f32)x, (f32)(y + size));        GSgfxColor4u8(255, 255, 255, (u8)alpha); GSgfxTexCoord2f(0, top + v);
    GSgfxEndSurface();
    return 1;
}

/* XD has the PC's framed panel only as a menu's sprite: a dark panel with a light edge */
static void panel(s32 x, s32 y, s32 w, s32 h, u32 a)
{
    quad(x, y, w, h, 0x08161E00u | (a * 0xE0 / 255), 0x040C1200u | (a * 0xE0 / 255));
    outline(x, y, w, h, 2, 0xB8D8E800u | (a * 0xC0 / 255));
}
#define PRINT(x, y, color, key) GSmsgPrint2(LAYER, (x), (y), (u32)(color), (key))
/* (a menu sprite drawn so has no alpha of its own: shown once the picker has faded in) */
#define TYPE_ICON(x, y, type) do { if (pick.frames >= FADE_FRAMES && !pick.out) \
    windowDrawSprite((s16)(x), (s16)(y), 0, (u16)zokuseiBiosGetSpriteID(type), 0, LAYER); } while (0)

/* a menu's sound (menuPlaySe plays one only while its menu is shown): menu `id`'s sound table */
static void menuPlaySe(u32 id, s32 event)
{
    gptr data = menuDataBiosGetPtr((s32)id), table = data ? menuSeBiosGetPtr(rd8(data + 1) >> 4) : 0;
    u16 sound = table ? menuSeBiosGetSndId(table, event) : 0;
    if (sound) GSsndPlayNow(sound);
}
#else
#define panel(x, y, w, h, a) fn_8001E644((x), (y), (w), (h), (u8)(a))
#define PRINT(x, y, color, key) GSmsgPrintColor((x), (y), (s32)(color), (key))
#define TYPE_ICON(x, y, type) windowDrawSprite((s16)(x), (s16)(y), 0, fn_8010C46C((u16)(type)), 0)

static void quad(s32 x, s32 y, s32 w, s32 h, u32 top, u32 bottom)
{
    gfxSetFlags(1);
    gfxClearFlags(6);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_COLOR);
    gfxBegin(4);
    gfxVtxPos2s16(x, y);         gfxVtxColor4u8(0, top >> 24, top >> 16 & 0xFF, top >> 8 & 0xFF, top & 0xFF);
    gfxVtxPos2s16(x + w, y);     gfxVtxColor4u8(0, top >> 24, top >> 16 & 0xFF, top >> 8 & 0xFF, top & 0xFF);
    gfxVtxPos2s16(x + w, y + h); gfxVtxColor4u8(0, bottom >> 24, bottom >> 16 & 0xFF, bottom >> 8 & 0xFF, bottom & 0xFF);
    gfxVtxPos2s16(x, y + h);     gfxVtxColor4u8(0, bottom >> 24, bottom >> 16 & 0xFF, bottom >> 8 & 0xFF, bottom & 0xFF);
    gfxEnd();
}

static void outline(s32 x, s32 y, s32 w, s32 h, s32 t, u32 color)
{
    quad(x, y, w, t, color, color);
    quad(x, y + h - t, w, t, color, color);
    quad(x, y + t, t, h - 2 * t, color, color);
    quad(x + w - t, y + t, t, h - 2 * t, color, color);
}

/* a face, as faceDrawPokemon draws one: the picture's first 42x42 texels */
static int draw_face_texture(gptr tex, s32 x, s32 y, s32 size, u32 alpha, int rare)
{
    if (tex <= 1) return 0;
    f32 top = rare && GStextureGetYsize(tex) > FACE_TEXELS ? (f32)FACE_TEXELS / GStextureGetYsize(tex) : 0;
    f32 u = (f32)FACE_TEXELS / (f32)GStextureGetXsize(tex), v = (f32)FACE_TEXELS / (f32)GStextureGetYsize(tex);
    gfxSetFlags(3);
    gfxClearFlags(4);
    gfxLoadTexture(0, tex);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_TEXTURE);
    gfxBegin(4);
    gfxVtxPos2s16(x, y);               gfxVtxColor4u8(0, 255, 255, 255, alpha); gfxVtxTexCoord(0, 0, top);
    gfxVtxPos2s16(x + size, y);        gfxVtxColor4u8(0, 255, 255, 255, alpha); gfxVtxTexCoord(0, u, top);
    gfxVtxPos2s16(x + size, y + size); gfxVtxColor4u8(0, 255, 255, 255, alpha); gfxVtxTexCoord(0, u, top + v);
    gfxVtxPos2s16(x, y + size);        gfxVtxColor4u8(0, 255, 255, 255, alpha); gfxVtxTexCoord(0, 0, top + v);
    gfxEnd();
    return 1;
}
#endif

/* Party's faces are already loaded, including the second row of a shiny portrait. */
void colo_party_face(gptr pokemon, s32 x, s32 y, s32 size)
{
#if COLO_XD
    extern u16 menuFaceGetID(gptr);
    /* Use the C++ name directly so the compiler adds the platform's symbol prefix. */
    extern _Bool _Z23menuFaceBiosGetRareFlagt(u16);
    u16 key = menuFaceGetID(pokemon);
    if (key && menuFaceIsReady(key) == 1)
        draw_face_texture(face_texture(key), x, y, size, 255, _Z23menuFaceBiosGetRareFlagt(key));
#else
    extern u16 pokemonGetFaceSpriteId(gptr);
    extern u8 fn_8010C388(u16);
    u16 key = pokemonGetFaceSpriteId(pokemon);
    if (!key || menuFaceIsReady(key) != 1) return;
    gptr res = _menuFaceBiosGetPtr__FUs(key);
    if (res) draw_face_texture(GSresFindById(res), x, y, size, 255, fn_8010C388(key));
#endif
}

void colo_party_sound(int event)
{
    menuPlaySe(COLO_XD ? 0x4C : 0x63, event);
}

void colo_party_rect(s32 x, s32 y, s32 w, s32 h, u32 color)
{
    quad(x, y, w, h, color, color);
}

static void draw_picker(void)
{
    u32 a = pick.frames >= FADE_FRAMES ? 255 : (u32)(255 * pick.frames / FADE_FRAMES);
    if (pick.out) a = pick.out >= FADE_FRAMES ? 0 : a * (FADE_FRAMES - pick.out) / FADE_FRAMES;
    u32 white = 0xFFFFFF00u | a, gold = 0xFFE06000u | a;
#if !COLO_XD
    gfxSetBlendMode(1, 6, 7);
#endif
    /* the backdrop, past the 4:3 edges for a wide screen */
    quad(-400, 0, 1440, 240, 0x1E3C4A00u | a, 0x15303A00u | a);
    quad(-400, 240, 1440, 240, 0x15303A00u | a, 0x0B1A2000u | a);

    /* the heading */
    panel(PANEL_X, 34, PANEL_W, 24, a);
    PRINT(PANEL_X + 8, 38, white, MSG(pick.step ? M_SECOND : M_FIRST));

    /* the letters: the cursor's in gold on a mark, one with no Pokemon faint */
    s32 cur = letter_of((u32)pick.at), span = PANEL_W / LETTERS, lx = PANEL_X + (PANEL_W - span * LETTERS) / 2;
    for (s32 l = 0; l < LETTERS; l++) {
        s32 x = lx + l * span, w = GSmsgGetRect(MSG(M_LETTER + (u32)l)) >> 16;
        if (l == cur) quad(x, LETTERS_Y - 2, span, 22, 0xFFE06000u | (a * 0x50 / 255), 0xFFE06000u | (a * 0x28 / 255));
        u32 color = l == cur ? gold : letter_first[l] < 0 ? 0xFFFFFF00u | (a * 0x40 / 255) : 0xFFFFFF00u | (a * 0xB0 / 255);
        PRINT(x + (span - w) / 2, LETTERS_Y, color, MSG(M_LETTER + (u32)l));
    }

    /* the grid */
    panel(PANEL_X, GRID_Y, PANEL_W, ROWS * CELL, a);
    for (s32 r = 0; r < ROWS; r++)
        for (s32 c = 0; c < COLS; c++) {
            s32 i = (pick.top + r) * COLS + c;
            if (i >= (s32)pool_n) break;
            s32 x = GRID_X + c * CELL, y = GRID_Y + r * CELL;
            if (i == pick.at) {
                quad(x + 2, y + 2, CELL - 4, CELL - 4, 0x6AC8E600u | (a * 0x60 / 255), 0x3A90C000u | (a * 0x60 / 255));
                outline(x + 2, y + 2, CELL - 4, CELL - 4, 2, gold);
            }
            if (N_PICKS > 1 && pick.step == 1 && pool[i] == pick.chosen[0]) outline(x + 6, y + 6, CELL - 12, CELL - 12, 1, 0xFFFFFF00u | (a / 2));
            s32 fx = x + (CELL - FACE) / 2, fy = y + (CELL - FACE) / 2;
            if (!draw_face_texture(faces[pool[i]], fx, fy, FACE, a, 0)) quad(fx, fy, FACE, FACE, a * 0x70 / 255, a * 0x70 / 255);   /* not loaded yet */
        }

    /* where the rows shown are among all */
    u32 total = rows_total();
    if (total > ROWS) {
        s32 track = ROWS * CELL - 8, x = GRID_X + COLS * CELL + BAR / 2 - 2;
        s32 thumb = track * ROWS / (s32)total;
        if (thumb < 8) thumb = 8;
        s32 y = (track - thumb) * pick.top / (s32)(total - ROWS);
        quad(x, GRID_Y + 4, 4, track, 0xFFFFFF00u | (a / 5), 0xFFFFFF00u | (a / 5));
        quad(x, GRID_Y + 4 + y, 4, thumb, gold, gold);
    }

    /* what the cursor is on: number, name, types and the level it will have */
    u32 species = pick.at < (s32)pool_n ? pool[pick.at] : 0;
    s32 info_y = GRID_Y + ROWS * CELL + 30;
    panel(PANEL_X, info_y, PANEL_W, 24, a);
    if (species) {
        char number[16];
        snprintf(number, sizeof number, "No.%03u  ", national(species));
        Text t = text_begin(M_INFO);
        text_add(&t, number);
        text_name(&t, species);
        text_end(&t);
        PRINT(PANEL_X + 8, info_y + 4, white, MSG(M_INFO));
        u32 t1 = rd8(species_row(species) + SP_TYPES), t2 = rd8(species_row(species) + SP_TYPES + 1);
        s32 tx = PANEL_X + 240;   /* past the longest number and name */
        TYPE_ICON(tx, info_y + 2, t1);
        if (t2 != t1) TYPE_ICON(tx + 78, info_y + 2, t2);
        Text l = text_begin(M_LEVEL);
#if COLO_XD
        text_add(&l, "Lv10");
#else
        text_add(&l, pick.step ? "Lv25" : "Lv26");
#endif
        text_end(&l);
        PRINT(PANEL_X + PANEL_W - 8 - (GSmsgGetRect(MSG(M_LEVEL)) >> 16), info_y + 4, white, MSG(M_LEVEL));
    }
    PRINT(PANEL_X + 8, info_y + 46, 0xFFFFFF00u | (a * 0xB0 / 255), MSG(M_HINT));
}

/* The menu daemon's pass, before the windows: faces loaded, and the picker under the windows. */
extern void __real_menuOffScreenDraw(void);
void __wrap_menuOffScreenDraw(void)
{
    __real_menuOffScreenDraw();
    if (pick.loading) load_faces();
#if !COLO_XD
    { extern void colo_player_draw(void); colo_player_draw(); }   /* Play as's picker (host/player.c) */
#else
    { extern void colo_xd_player_draw(void); colo_xd_player_draw(); }   /* Play as's picker (host/xd/player.c) */
#endif
    if (!pick.shown && !colo_party_moves_active()) return;
#if COLO_XD
    /* in screen coordinates on the menu's layer, as menuDaemon sets it for each window */
    spriteSetOffset(LAYER, 0, 0);
    spriteClearScissor(LAYER);
    spriteSetEnv(LAYER);
    if (pick.shown) { draw_picker(); pick.frames += colo_vi_frame_share(); }
    else colo_party_moves_draw();
    spriteClearEnv(LAYER);
#else
    static gptr offset;
    if (!offset) offset = colo_low_alloc(4);
    fn_800FE6AC(offset, offset + 2);
    fn_800FE6D0(0, 0);
    fn_800FE35C();
    spriteSetEnv();
    if (pick.shown) { draw_picker(); pick.frames += colo_vi_frame_share(); }
    else colo_party_moves_draw();
    fn_800FE6D0((s16)rd16(offset), (s16)rd16(offset + 2));
    gfxSetBlendMode(1, 6, 7);
#endif
}

/* The next (dir 1) or previous (-1) letter that has Pokemon, from the cursor's, around the ends. */
static s32 next_letter(s32 dir)
{
    s32 cur = letter_of((u32)pick.at);
    if (cur < 0) cur = dir > 0 ? -1 : LETTERS;
    for (s32 k = 1; k <= LETTERS; k++) {
        s32 l = ((cur + dir * k) % LETTERS + LETTERS) % LETTERS;
        if (letter_first[l] >= 0) return letter_first[l];
    }
    return pick.at;
}

/* The grid until A or B: the species chosen, or 0 for B. */
static u16 choose(u32 step, u32 start)
{
    s32 n = (s32)pool_n;
    pick.step = step;
    pick.at = pool_index(start);
    pick.top = pick.at / COLS - 1;
    keep_cursor_shown();
    if (logging()) {
        u32 copied = 0;
        for (u32 i = 0; i < pool_n; i++) copied += faces[pool[i]] > 1;
        colo_log("starters: choosing the %s, from %u Pokemon (%u faces ready)\n", N_PICKS == 1 ? "one" : step ? "second" : "first", pool_n, copied);
    }
    for (;;) {
        _threadSwitch();
        gptr keys = windowGetKeyInfo();
        u16 press = keys ? rd16(keys + 4) : 0, repeat = keys ? rd16(keys + 6) : 0;
        if (press & K_A) { menuPlaySe(SOUND_MENU, SE_DECIDE); return pool[pick.at]; }
        if (press & K_B) { menuPlaySe(SOUND_MENU, SE_BACK); return 0; }
        s32 was = pick.at, at = pick.at;
        if (repeat & (K_L | K_R)) {
            at = next_letter(repeat & K_R ? 1 : -1);
            if (at != was) { jump_to(at); menuPlaySe(SOUND_MENU, SE_MOVE); }
            continue;
        }
        if (repeat & K_LEFT) at = at > 0 ? at - 1 : n - 1;
        else if (repeat & K_RIGHT) at = at < n - 1 ? at + 1 : 0;
        else if (repeat & K_UP) at = at >= COLS ? at - COLS : ((s32)rows_total() - 1) * COLS + at % COLS;
        else if (repeat & K_DOWN) at = at + COLS < n ? at + COLS : (at / COLS == (s32)rows_total() - 1 ? at % COLS : n - 1);
        if (at >= n) at = n - 1;
        if (at < 0) at = 0;
        if (at != was) {
            pick.at = at;
            keep_cursor_shown();
            menuPlaySe(SOUND_MENU, SE_MOVE);
        }
    }
}

/* the picker fades out, then is gone */
static void hide(void)
{
    if (!pick.shown) return;
    for (pick.out = 1; pick.out <= FADE_FRAMES; pick.out += colo_vi_whole_frame()) _threadSwitch();
    pick.shown = 0;
    pick.out = 0;
}

/* the game's message window with a yes/no, where the title asks to start a new game: 1 for YES */
static int ask(u32 message)
{
    winMsgOpen(2, message, 1, 1);
    s8 answer = menuSubOpenYesNo(0, 0x3C, 0xA6, 0);   /* the cursor on YES */
    winMsgClose(1);
    return answer == 0;
}

static u16 starters[N_PICKS];   /* the save being made's, 0 for the game's own */

static void begin_or_choose(void)
{
    for (;;) {
        if (ask(MSG(M_ASK))) { if (logging()) colo_log(COLO_XD ? "starters: Eevee\n" : "starters: Espeon and Umbreon\n"); return; }
        pick.shown = 1; pick.frames = 0;
        /* the first, the second, then begin with them: B goes back a step, NO to the second */
        for (s32 step = 0; step >= 0;) {
            if (step < N_PICKS) {
                u16 species = choose((u32)step, pick.chosen[step]);
                if (species) pick.chosen[step++] = species;
                else step--;
                continue;
            }
            Text t = text_begin(M_CONFIRM);
            text_add(&t, "Begin your journey with{00}");
            text_name(&t, pick.chosen[0]);
#if N_PICKS > 1
            text_add(&t, " and ");
            text_name(&t, pick.chosen[1]);
#endif
            text_add(&t, "?");
            text_end(&t);
            if (!ask(MSG(M_CONFIRM))) { step = N_PICKS - 1; continue; }
#if N_PICKS > 1
            starters[0] = pick.chosen[0]; starters[1] = pick.chosen[1];
            hide();
            if (logging()) colo_log("starters: %u and %u (National Dex %u and %u)\n", starters[0], starters[1], national(starters[0]), national(starters[1]));
#else
            starters[0] = pick.chosen[0];
            hide();
            if (logging()) colo_log("starters: %u (National Dex %u)\n", starters[0], national(starters[0]));
#endif
            return;
        }
        hide();
    }
}

/* From the title's savedataCreate, after the name: ask, and choose if the player says no. */
void colo_starters_ask(void)
{
    memset(starters, 0, sizeof starters);
    if (!colo_choose_starters_enabled() || colo_randomizer_makes_starters() || !species_count()) return;
    attach_messages();
    if (!msg_group) return;
    make_pool();
    if (pool_n < 2) return;
#if COLO_XD
    pick.chosen[0] = 133;   /* the cursor starts on Eevee */
#else
    pick.chosen[0] = 197; pick.chosen[1] = 196;   /* the cursor starts on Umbreon, then Espeon */
#endif
    pick.at = pool_index(pick.chosen[0]);
    pick.top = pick.at / COLS - 1;
    keep_cursor_shown();
    pick.loading = 1;   /* from the question on, so the first page is there when the picker opens */
    begin_or_choose();
    pick.loading = 0;
    wait_for_faces();
    memset(in_flight, 0, sizeof in_flight);
#if COLO_XD
    free_faces();
#endif
}

/* The species a starter is made as (slot 0 Umbreon's, 1 Espeon's; XD: 0 Eevee's), or 0 for its own. */
u16 colo_starters_species(u32 slot) { return slot < N_PICKS ? starters[slot] : 0; }

/* The save is made: later gifts of the two are the game's own again. */
void colo_starters_done(void) { memset(starters, 0, sizeof starters); }

#if COLO_XD
extern u32 pokemonDB_GetGrowDataId(u16 species);
extern gptr pokemonGrowDataBiosGetPtr(u8 grow);
extern u32 pokemonGrowDataBiosGetExp(gptr grow, u8 level);

/* The experience points the chosen starter begins with (series-xd/51): Eevee's (`exp`) where they are in `level` for
 * its growth rate, else the nearest of that level's */
u32 colo_xd_starter_exp(u32 species, u32 level, u32 exp)
{
    gptr grow = pokemonGrowDataBiosGetPtr((u8)pokemonDB_GetGrowDataId((u16)species));
    if (!grow || (level & 0xFF) >= 100) return exp;
    u32 low = pokemonGrowDataBiosGetExp(grow, (u8)level), high = pokemonGrowDataBiosGetExp(grow, (u8)(level + 1)) - 1;
    u32 to = exp < low ? low : exp > high ? high : exp;
    if (logging()) colo_log("starters: %u at level %u with %u experience points (%u to %u)\n", species, level & 0xFF, to, low, high);
    return to;
}

/* A new game from the title (menuTop's _menuTopNewGame, after the name): ask, then make the save, its starter shiny
 * as retail rolls it (host/shiny.c) */
extern void colo_shiny_starter(int making);
extern void __real_savedataCreate(gptr save, gptr name);
void __wrap_savedataCreate(gptr save, gptr name)
{
    if (!save && name) colo_starters_ask();
    { extern void colo_shadowtrade_created(gptr save); colo_shadowtrade_created(save); }   /* host/xd/shadowtrade.c */
    colo_shiny_starter(1);
    __real_savedataCreate(save, name);
    colo_shiny_starter(0);
    { extern void colo_xd_player_created(int new_game); colo_xd_player_created(!save && name); }   /* host/xd/player.c */
    if (!save && name && logging()) {
        extern gptr savedataGetStatus(u32 index, u32 type);
        extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
        gptr hero = savedataGetStatus(0, 2), p = hero ? heroGetStatus(hero, 3, 0) : 0;
        if (p) colo_log("starters: made %u, level %u, %u experience points, moves %u %u %u %u, friendship %u\n",
                        pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x7A, 0) & 0xFF, pokemonGetStatus(p, 0, 0x79, 0),
                        pokemonGetStatus(p, 0, 0x7F, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x7F, 1) & 0xFFFF,
                        pokemonGetStatus(p, 0, 0x7F, 2) & 0xFFFF, pokemonGetStatus(p, 0, 0x7F, 3) & 0xFFFF, pokemonGetStatus(p, 0, 0x99, 0) & 0xFF);
    }
    colo_starters_done();
}
#endif
