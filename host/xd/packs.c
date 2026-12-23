/* XD: the launcher's expansion file (COLO_POKEMON_PACKS, host/pokemonpacks.c has its format), as far as XD has it:
 * a later generation's battle rules (its MECH chunk, host/mechanics.c), and its Pokemon and moves as rows of XD's own
 * tables (SPEC and MOVE). The file is Colosseum's: its rows are laid out and its moves numbered as Colosseum's, so what
 * XD takes of it is turned into XD's here.
 *
 * Move rows (0x38 bytes in both): 0x00-0x12 (priority, PP, type, target, accuracy, effect chance and the flags) are
 * the same; XD inserts a byte at 0x13 and one at 0x15, so Colosseum's 0x13 (the AI's drawback flag) is XD's 0x14 and
 * its 0x14-0x1D (two bytes of the AI's, power, animation, effect, and the move whose AI and animation functions it
 * has) are XD's 0x16-0x1F. Names and descriptions (0x20, 0x2C) and the animation data (0x30) are numbered alike in the
 * two games; the attack messages (0x24, 0x28) and the AI's move tags (0x34-0x37) are not, so they are XD's own: a
 * changed old move's, or for a new move the XD row of the move it plays as (its functions' move). An effect past
 * Colosseum's 214 is one of the port's scripts (host/gen4.c, built for both games): XD's table has 218 (its Shadow
 * moves' 214 to 217), so the port's are numbered on from there, each 4 later than in Colosseum.
 *
 * Species rows (Colosseum 0x11C bytes, XD 0x124): XD has no 0x03-0x05 and keeps its sound (0x0C, 0x10); its height
 * is in tenths of a metre and its weight in tenths of a kilogram, where Colosseum has feet and inches, and tenths of a
 * pound; XD adds 12 tutor bytes at 0x6E, so Colosseum's 0x70-0x109 (held items, the egg moves, base stats, EV yield,
 * evolutions and level-up moves) are XD's 0x7A-0x113. The looks are the base's XD row's: its model (0x2C), faces and
 * body sprites (0x114-0x123), its cry and its Pokedex flags. A later generation's move in a learnset is renumbered
 * (+ 3 there, + 20 in XD: colo_xd_move), and a later generation's Pokemon, its own number and its evolutions' (+ 26
 * there, + 28 in XD, past XD's own rows 413 and 414: colo_xd_species).
 *
 * New species go in a bigger copy of the species table (pokemon_data, published with its count as common_rel links),
 * new moves in a bigger copy of the move table; their names and descriptions are a message group of our own
 * (MSG_GROUP), added to the game's list of groups (GSmsgOpen).
 *
 * A Pokemon's own looks and cry (the launcher's Battle Revolution models, a pack's), as host/pokemonpacks.c gives them
 * in Colosseum, from the same blobs:
 *   - its model: Colosseum's .pkx made XD's (xd_pkx: the header and animation table in front, timings in seconds), in
 *     an archive of its own (pkx_pack_N.fsys, handles 0xF00..) added to the disc's file table and GSfsys.toc; the
 *     species row's model id (0x2C) is its species, which ModelSequence asks colo_pack_model about first
 *     (patches/series-xd/60-xd-pack-models.patch); but where the species is inside the model table, whose last rows
 *     are the game's own models with no species (fightOutPokemonCreateSequence asks for Substitute's doll as 413,
 *     Castform's forms as 414-416 and Shadow Lugia as 417), the id is MODEL_ALIAS + its species (model_id), so a
 *     Castform or Shadow Lugia doesn't turn into Turtwig, Grotle or Torterra. Without one it has its base's model, as
 *     before;
 *   - its faces: entries added to poke_face.fsys, made XD's RGB5A3 from the launcher's RGBA8 (XD's face loader
 *     copies a face into a buffer of 0x1F60 bytes, which an RGBA8 face overflows) and cut round as XD's are
 *     (xd_sprite), and rows of the face table (poke_face, published with its count) in a bigger copy. Not its body
 *     sprite: XD doesn't read poke_body;
 *   - its PC box icon: the row's field Colosseum keeps the body sprite in is XD's animated box icon (poke_dance), so
 *     an icon of the ICON chunk (the launcher's, from its body sprite at its own size and colours) is made an entry
 *     of poke_dance (dance_entry) and the row names it. Without one it has its base's. A form's icon (FBOX's: a female
 *     model's, a Mega Evolution's or another look the editor's Variant forced, host/packlooks.c) is an entry too, which
 *     the box shows for a Pokemon in that form (host/gen6_mega.inc colo_pokemon_form_box, patches/series-xd/641);
 *   - its cry: the CRYS chunk, as XD streams its own cries (host/xd/cries.c).
 * The game's own Pokemon can have models of their own too (the LOOK chunk: the player's Battle Revolution models of
 * them all, host/packlooks.c), each an archive as a pack Pokemon's model is, made when the game first opens it.
 * Pokemon of a pack the launcher no longer has keep their rows (252-276, or past XD's own) empty: the launcher's
 * registry beside the saves keeps which row is whose, so a saved one comes back with its pack.
 *
 * Test aids: COLO_XD_TEST_SPECIES=FROM:TO[,FROM:TO...] makes each Pokemon the game creates (pokemonCreate, wrapped by
 * tools/link.py) of species FROM one of species TO instead, e.g. a VS battle's Mew a Lucario (151:476);
 * COLO_XD_TEST_MOVES=FROM:TO[,...] does the same for each move a Pokemon is given (pokemonWazaCreate), FROM@SLOT:TO only in
 * that move slot (0@1:86 fills an empty second slot with Thunder Wave). XD's numbers.
 *
 * Read once the game draws its first frame (host/xd/presence.c's GSgfxRender); the tables are put right each frame,
 * as common_rel's are made again whenever it is linked again. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MAGIC = 0x43504B4D /* CPKM */, VERSION = 2, TAG_SPEC = 0x53504543, TAG_MOVE = 0x4D4F5645, TAG_MECH = 0x4D454348,
    TAG_ROWS = 0x524F5753,
    TAG_CRYS = 0x43525953, TAG_ICON = 0x49434F4E, TAG_FORM = 0x464F524D, TAG_FFAC = 0x46464143, TAG_FBOX = 0x46424F58, TAG_LOOK = 0x4C4F4F4B, TAG_TYPE = 0x54595045, TAG_SPCH = 0x53504348, TAG_SPEX = 0x53504558, TAG_MORE = 0x4D4F5245, TAG_EGGS = 0x45474753, TAG_FROW = 0x46524F57,
    COLOSSEUM_EFFECTS = 214, XD_EFFECTS = 218 /* WazaEffectTbl's (host/gen4_game.h GAME_EFFECTS) */, MAX_PACKED = 2048, RETAIL_SPECIES_MIN = 413,
    C_SPECIES = 0x11C, X_SPECIES = 0x124, MOVE_ROW = 0x38, MSG_GROUP = 0x7C5, DOC_GROUP = 0x7CF, MSG_MOVE_NAME = 0x10000, MSG_MOVE_DOC = 0x20000,
    A_MODEL = 0, A_MODEL_SHINY, A_BODY, A_BODY_SHINY, A_FACE, A_FACE_SHINY, ASSETS,
    SP_VOICE = 0x0C, SP_PKX = 0x2C, SP_FACE = 0x114, FACE_STEP = 8, FACE_ROW = 8, FACE_SHINY = 0x80000000u,
    FIRST_HANDLE = 0xF00, PKX_TYPE = 0xF, RECORD = 0x70, FIRST_PACK_ROW = 252, LAST_PACK_ROW = 276,
    MODEL_ROWS = 419 /* the model table's (pokemon_pkx_data_number) */, MODEL_ALIAS = 0x8000,
    DOLL_FLAG = 1, DOLL_MODEL = 413 /* Substitute's doll, which fightOutPokemonCreateSequence asks for as 413 */,
    FORM_ALIAS = 0x4000   /* a model id for a form's model: FORM_ALIAS + its look's index (colo_pack_form_model) */
};
#define FACE_TABLE 0x804E889Cu      /* poke_face */
#define FACE_COUNT 0x804E8898u      /* poke_face_number */
/* resource ids for what is added: a file number of the disc's is at most 0x9CE (the id's top half) */
#define MODEL_ID(k) ((0x9000u + (k)) << 16 | 0x1E00u)
#define FACE_ID(k) ((0xB000u + (k)) << 16 | 0x1200u)
#define DANCE_ID(k) ((0xC000u + (k)) << 16 | 0x3200u)
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number */
#define MOVE_TABLE 0x804E87F4u      /* waza_data */
#define MOVE_COUNT 0x804E87F0u      /* waza_data_number */
#define MESSAGES 0x804E8348u        /* _pMw: the message system; its first group at +4 */

typedef struct {
    u16 species, base, name_n, flags; const u8* name; const u8* row;
    const u8* asset[ASSETS]; u32 asset_n[ASSETS];
    u16 handle[4];            /* its model's archives (normal, shiny, then its second form's), or 0 */
    const u8* form[2]; u32 form_n[2];   /* its second form's models (normal, shiny), from FORM (host/pokemonpacks.c) */
    u32 body[2], face[2];     /* the ids of its entries in poke_body and poke_face, or 0 */
    const u8* icon[2];        /* its box icon (the ICON chunk's: palette and pixels), normal and shiny, or NULL */
    u8 icon_w, icon_h;
    u32 dance[2];             /* the ids of its entries in poke_dance (its animated PC box icons), or 0 */
    int entry[2]; u8 made[2]; /* its archives' files, and whether each is made yet (open_model) */
} Packed;
/* ai: the game's own move (Colosseum's number, under 355) whose trainer AI the move has, 0 for its row's own */
typedef struct { u16 move, name_n, doc_n, ai; const u8* row; const u8* name; const u8* doc; } NewMove;

static u8* file;
static int loaded;
static Packed* packed;
static int npacked;
static u32 looks_added;   /* the game's own Pokemon's models (host/packlooks.c), whose archives GSfsys.toc names too */
static u32 form_faces_added;   /* form faces from FFAC added to poke_face.fsys and FACE_TABLE */
static u32 form_dances_added;  /* forms' box icons from FBOX added to poke_dance.fsys */
static NewMove* moves;
static u32 nmoves;
static gptr msg_group;            /* names, in the game's memory */
static gptr doc_group;            /* the new moves' descriptions, in the game's memory */
static int doc_open;              /* doc_group is in the game's list, in its descriptions' font */
static gptr species_copy, species_count; static u32 species_from;
static gptr moves_copy, moves_count; static u32 moves_from;
static gptr faces, faces_count; static u32 faces_from;   /* the face table's bigger copy, its count, retail's count */
static int log_on = -1;

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static void put16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 align4(u32 v) { return (v + 3) & ~3u; }
static u32 align32(u32 v) { return (v + 31) & ~31u; }
extern u32 colo_xd_move(u32 move);
extern u32 colo_xd_species(u32 species);
extern void colo_xd_evolution(u8* evolution);

/* A move's row from the rules or a new move's (Colosseum's layout) over an XD row (that move's own, or the one it
 * plays as); a port effect (past Colosseum's 214) renumbered past XD's own */
void colo_xd_move_row_ex(const u8* c, u8* x)
{
    memcpy(x, c, 0x13);
    x[0x14] = c[0x13];
    memcpy(x + 0x16, c + 0x14, 10);
    u32 effect = be16(c + 0x1A);
    if (effect >= COLOSSEUM_EFFECTS) put16(x + 0x1C, (u16)(effect - COLOSSEUM_EFFECTS + XD_EFFECTS));
}
void colo_xd_move_row(const u8* c, u8* x)
{
    u8 functions[2] = { x[0x1E], x[0x1F] };   /* (an old move keeps its own AI and animation functions) */
    colo_xd_move_row_ex(c, x);
    x[0x1E] = functions[0]; x[0x1F] = functions[1];
}

/* ---- the file ---- */

static Packed* pack_of(u32 id);
int colo_pokemon_packs_species(u32 id);

static int read_species(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4;
    packed = calloc(count < MAX_PACKED ? count : MAX_PACKED, sizeof *packed);
    for (u32 i = 0; i < count && npacked < MAX_PACKED; i++) {
        Packed* p = &packed[npacked];
        if (at + 8 + C_SPECIES > n) return 0;
        p->species = (u16)colo_xd_species(be16(d + at)); p->base = (u16)colo_xd_species(be16(d + at + 2)); p->name_n = be16(d + at + 4);
        p->flags = be16(d + at + 6);
        at += 8;
        p->row = d + at;
        at += C_SPECIES;
        if (p->name_n > 32 || at + p->name_n * 2u > n) return 0;
        p->name = d + at;
        at = align4(at + p->name_n * 2u);
        for (int a = 0; a < ASSETS; a++) {
            if (at + 4 > n) return 0;
            u32 size = be32(d + at);
            if (size > n - at - 4) return 0;
            p->asset[a] = size ? d + at + 4 : NULL; p->asset_n[a] = size;
            at = align4(at + 4 + size);
        }
        u32 colosseum_id = be16(p->row - 8);
        if (!(colosseum_id >= FIRST_PACK_ROW && colosseum_id <= LAST_PACK_ROW) && colosseum_id < RETAIL_SPECIES_MIN) {
            colo_log("pokemon packs: species %u can't be a pack's\n", colosseum_id);
            continue;
        }
        npacked++;
    }
    return 1;
}

/* FORM, once the Pokemon are read: each Pokemon's second form's models (the layout: host/pokemonpacks.c) */
static int read_forms(const u8* d, u32 n) { return colo_pack_forms_read(d, n); }   /* (host/packlooks.c: every form's model) */

static int read_moves(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4;
    moves = calloc(count ? count : 1, sizeof *moves);
    for (u32 i = 0; i < count; i++) {
        NewMove* m = &moves[nmoves];
        if (at + 8 + MOVE_ROW > n) return 0;
        m->move = (u16)colo_xd_move(be16(d + at)); m->name_n = be16(d + at + 2); m->doc_n = be16(d + at + 4); m->ai = be16(d + at + 6);
        m->row = d + at + 8;
        at += 8 + MOVE_ROW;
        if (m->name_n > 32 || m->doc_n > 512 || at + (m->name_n + m->doc_n) * 2u > n) return 0;
        m->name = d + at; m->doc = d + at + m->name_n * 2u;
        at = align4(at + (m->name_n + m->doc_n) * 2u);
        nmoves++;
    }
    return 1;
}

/* The ICON chunk: u32 count, then each: u16 species (Colosseum's numbering), u8 width, u8 height (1 to 64), then two
 * images, normal and shiny, each u16 colours (0: none, so the shiny one is the normal one), u16 0, that many RGB5A3
 * colours padded to 4, then (if it has colours) width * height colour indexes padded to 4. Colour 0 is see-through. */
enum { ICON_MAX = 64 };
static int read_icons(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4, found = 0;
    for (u32 i = 0; i < count; i++) {
        if (at + 4 > n) return 0;
        Packed* p = pack_of(colo_xd_species(be16(d + at)));
        u32 w = d[at + 2], h = d[at + 3];
        at += 4;
        if (!w || !h || w > ICON_MAX || h > ICON_MAX) return 0;
        const u8* images[2] = { NULL, NULL };
        for (int s = 0; s < 2; s++) {
            if (at + 4 > n) return 0;
            u32 colours = be16(d + at);
            if (colours > 256) return 0;
            if (!colours) { at += 4; continue; }
            images[s] = d + at;
            at = align4(at + 4 + colours * 2);
            if (at + w * h > n) return 0;
            at = align4(at + w * h);
        }
        if (!p || !images[0]) continue;
        p->icon[0] = images[0]; p->icon[1] = images[1] ? images[1] : images[0];
        p->icon_w = (u8)w; p->icon_h = (u8)h;
        found++;
    }
    if (found) colo_log("pokemon packs: %u box icons\n", found);
    return 1;
}

/* The launcher's file of Pokemon: its size (64-bit, as Windows' ftell is 32-bit), or -1 */
static long long packs_file_size(FILE* f)
{
    long long n = -1;
#ifdef _WIN32
    if (_fseeki64(f, 0, SEEK_END) == 0) n = _ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
#else
    if (fseeko(f, 0, SEEK_END) == 0) n = (long long)ftello(f);
    fseeko(f, 0, SEEK_SET);
#endif
    return n;
}
/* The launcher named a file of Pokemon and the game can't use it. Without it, the saved Pokemon's moves and species
 * from a later generation or a pack aren't in the game's tables, and the game would make every Pokemon that knows such
 * a move forget it (host/types.c), which a save then keeps. So the game stops here, before the save is read. This is
 * at the disc's opening, before game memory is mapped, so no crash report (it would read that memory): the FATAL
 * line is what the launcher shows as the reason the game stopped (src/process-output.js gameStopReason). */
static void packs_unusable(const char* path, const char* why)
{
    colo_log("pokemon packs: %s %s\n", path, why);
    colo_log("FATAL: The launcher's file of Pokemon for this game (%s) %s. The game stopped so your saved Pokemon keep "
             "their moves. Play again from the launcher; if this happens again, send the launcher's log.\n", path, why);
    fflush(stderr);
    exit(1);
}

static void load(void)
{
    extern void colo_mechanics_load(const u8* d, u32 n);
    extern void colo_types_load(const u8* d, u32 n);
    extern void colo_species_load(const u8* d, u32 n);
    extern void colo_species_exp_load(const u8* d, u32 n);
    extern void colo_form_rows_load(const u8* d, u32 n);
    extern void colo_eggs_load(const u8* d, u32 n);
    extern void colo_more_load(const u8* d, u32 n);
    extern void colo_evolutions_load(const u8* d, u32 n);
    extern void colo_xd_cries_load(const u8* d, u32 n);
    const char* path = getenv("COLO_POKEMON_PACKS");
    loaded = 1;
    if (!path || !*path || !strcmp(path, "0")) return;
    FILE* f = fopen(path, "rb");
    if (!f) packs_unusable(path, "can't be opened");
    long long n = packs_file_size(f);
    if (n < 16 || n > (long long)COLO_PACKS_FILE_MIB << 20) {
        fclose(f);
        packs_unusable(path, n < 16 ? "is empty or can't be read" : "is bigger than the game reads");
    }
    file = colo_packs_file(f, (size_t)n);
    int ok = file != NULL;
    fclose(f);
    if (!ok) packs_unusable(path, "can't be read, or doesn't fit in memory");
    if (be32(file) != MAGIC || be32(file + 4) != VERSION) packs_unusable(path, "isn't one this version of the game reads");
    u32 chunks = be32(file + 8), at = 16, forms_n = 0, ffac_n = 0, fbox_n = 0, looks_n = 0;
    const u8* forms = NULL;
    const u8* ffac = NULL;
    const u8* fbox = NULL;
    const u8* looks = NULL;
    for (u32 c = 0; c < chunks; c++) {
        if (at + 8 > (u32)n) break;
        u32 tag = be32(file + at), size = be32(file + at + 4);
        at += 8;
        if (size > (u32)n - at) goto bad;
        const u8* d = file + at;
        if (tag == TAG_SPEC && !read_species(d, size)) goto bad;
        if (tag == TAG_MOVE && !read_moves(d, size)) goto bad;
        if (tag == TAG_MECH) colo_mechanics_load(d, size);
        if (tag == TAG_TYPE) colo_types_load(d, size);
        if (tag == TAG_SPCH) colo_species_load(d, size);
        if (tag == TAG_SPEX) colo_species_exp_load(d, size);
        if (tag == TAG_FROW) colo_form_rows_load(d, size);
        if (tag == TAG_EGGS) colo_eggs_load(d, size);
        if (tag == TAG_MORE) colo_more_load(d, size);
        if (tag == TAG_ROWS) colo_evolutions_load(d, size);
        if (tag == TAG_CRYS) colo_xd_cries_load(d, size);
        if (tag == TAG_ICON && !read_icons(d, size)) colo_log("pokemon packs: the box icons are cut short\n");
        if (tag == TAG_FORM) { forms = d; forms_n = size; }
        if (tag == TAG_FFAC) { ffac = d; ffac_n = size; }
        if (tag == TAG_FBOX) { fbox = d; fbox_n = size; }
        if (tag == TAG_LOOK) { looks = d; looks_n = size; }
        at = align4(at + size);
    }
    if (forms && !read_forms(forms, forms_n)) colo_log("pokemon packs: the forms' models are cut short\n");
    if (ffac && !colo_pack_form_faces_read(ffac, ffac_n)) colo_log("pokemon packs: the forms' faces are cut short\n");
    if (fbox && !colo_pack_form_boxes_read(fbox, fbox_n)) colo_log("pokemon packs: the forms' box pictures are cut short\n");
    if (looks && !colo_pack_looks_read(looks, looks_n, colo_pokemon_packs_species)) colo_log("pokemon packs: the game's own Pokemon's models are cut short\n");
    colo_log("pokemon packs: %d Pokemon, %u moves\n", npacked, nmoves);
    return;
bad:
    packs_unusable(path, "is cut short");
    npacked = 0; nmoves = 0;
}

/* ---- a Pokemon's own looks: its model and sprites as XD has them ---- */

static Packed* pack_of(u32 id)
{
    for (int i = 0; i < npacked; i++) if (packed[i].species == id) return &packed[i];
    return NULL;
}

/* A pack Pokemon's model id (its row's 0x2C), which colo_pack_model knows again: its species, or past MODEL_ALIAS
 * where the species is one of the model table's own rows that has no species (415-418: Castform's forms, Shadow
 * Lugia's, ...) */
static u32 model_id(u32 species)
{
    return species >= colo_xd_species(RETAIL_SPECIES_MIN) && species < MODEL_ROWS ? MODEL_ALIAS + species : species;
}

/* For the randomizer (host/randomizer.c), as host/pokemonpacks.c has them for Colosseum: a Pokemon of the file, and a
 * later generation's (not a pack's own). The launcher puts a later generation's at its National Pokedex number + 26
 * from Colosseum's 413, below 1100 where packs' own rows past the 25 free ones (252-276) start: 2 later in XD
 * (colo_xd_species). */
int colo_pokemon_packs_species(u32 id) { return pack_of(id) != NULL; }
int colo_pokemon_packs_generation_species(u32 id)
{
    return id >= colo_xd_species(RETAIL_SPECIES_MIN) && id < colo_xd_species(1100) && pack_of(id) != NULL;
}

static void putf(u8* p, f32 v) { u32 u; memcpy(&u, &v, 4); put32(p, u); }

/* Colosseum's .pkx as XD's (the add-on's shared/helpers/pkx_header.py has both layouts). Colosseum: a 0x40-byte header
 * (DAT size, GPT1 size, animation count, particle orientation, two words, three part-animation references), the DAT,
 * the GPT1 (each padded to 32), the animation entries (0xD0 bytes each) and the shiny colours (four channel routes, an
 * ARGB word). XD: a 0x84-byte header (DAT size, GPT1 size, 17 animations, particle orientation, the species, 0x000C,
 * four 19-byte part animations, flags, the head bone, the shiny routes and RGBA), the 17 entries, then the GPT1 and the
 * DAT. An entry's timings are frames at 60 in Colosseum's, seconds in XD's; a sub-animation that plays is 0 in
 * Colosseum's and 1 (2 in a loop) in XD's, one that doesn't the other way round; the last word is 1 in Colosseum's and
 * 3 in XD's. Colosseum's three eye animations (0x18 falling asleep, 0x1C waking, 0x20 a blink when idle: animation sets,
 * -1 for none) are XD's first three part animations, each played over the whole model (1, the set at +0x12), as
 * ModelSequence plays them (Sleep, WakeUp, its blink in Update, through wazaSequenceSysPartAnimationStart) and goes back
 * to the body's own (_eyeAnimEnded); the fourth (talking) stays off. A model without the shiny colours at its end
 * (retail's separate shiny models, some of them) keeps its colours. */
enum { C_HEAD = 0x40, X_HEAD = 0x84, ENTRY = 0xD0, X_ENTRIES = 17, SHINY = 20 };
static u8* xd_pkx(const u8* c, u32 n, u32 species, u32* out_n)
{
    if (n < C_HEAD + SHINY) return NULL;
    u32 dat = be32(c), gpt = be32(c + 4), count = be32(c + 8);
    u32 gpt_at = C_HEAD + align32(dat), meta = gpt_at + align32(gpt);
    if (!dat || count > 64 || dat > n || gpt > n || (u64)meta + count * ENTRY > n) return NULL;
    /* The 3DS converter appends the one-shot Mega reveal after the standard sections. */
    u32 entries = count == MEGA_REVEAL_SLOT + 1 ? count : X_ENTRIES;
    u32 head = align32(X_HEAD + entries * ENTRY), size = head + align32(gpt) + align32(dat);
    u8* x = calloc(1, size);
    if (!x) return NULL;
    put32(x, dat); put32(x + 8, gpt); put32(x + 0x10, entries); memcpy(x + 0x14, c + 0xC, 4);
    put16(x + 0x18, (u16)species); put16(x + 0x1A, 0x000C);
    for (int k = 0; k < 4; k++) {   /* the part animations: the eyes' (above) */
        u8* part = x + 0x1C + k * 19;
        memset(part + 2, 0xFF, 16);
        s32 set = k < 3 ? (s32)be32(c + 0x18 + k * 4) : -1;
        if (set >= 0 && set < 0xFF) { part[0] = 1; part[0x12] = (u8)set; }
    }
    if (meta + count * ENTRY + SHINY <= n) {
        const u8* shiny = c + n - SHINY;
        memcpy(x + 0x70, shiny, 16);
        x[0x80] = shiny[17]; x[0x81] = shiny[18]; x[0x82] = shiny[19]; x[0x83] = shiny[16];   /* ARGB as RGBA */
    } else {   /* (none, as some of retail's separate shiny models have: the colours as they are) */
        for (int k = 0; k < 4; k++) { put32(x + 0x70 + k * 4, (u32)k); x[0x80 + k] = 0x7F; }
    }
    for (u32 i = 0; i < entries; i++) {
        u8* e = x + X_HEAD + i * ENTRY;
        if (i >= count) {   /* an unused slot, as the add-on writes one */
            put32(e, 4); put32(e + 4, 1);
            memset(e + 0x4C, 0xFF, 64);
            put32(e + 0xCC, 3);
            continue;
        }
        memcpy(e, c + meta + i * ENTRY, ENTRY);
        for (int t = 0; t < 4; t++) putf(e + 0x10 + t * 4, (f32)be32(e + 0x10 + t * 4) / 60.0f);
        u32 loop = be32(e) == 2, subs = be32(e + 4);
        for (u32 k = 0; k < subs && k < 8; k++) put32(e + 0x8C + k * 8, be32(e + 0x8C + k * 8) == 0 ? (loop ? 2 : 1) : 0);
        put32(e + 0xCC, 3);
        if (i == 0 && (s32)be32(e + 0x4C + 4) >= 0) put16(x + 0x6E, (u16)be32(e + 0x4C + 4));   /* the head: body map 1 */
    }
    memcpy(x + head, c + gpt_at, gpt);
    memcpy(x + head + align32(gpt), c + C_HEAD, dat);
    *out_n = size;
    return x;
}

/* A sprite of the launcher's (an fsys entry: a 0x80-byte texture header, then RGBA8 in 4x4 tiles of alpha-red, then
 * green-blue pairs) as XD's own are: RGB5A3 (GS format 0x90, 16 bits), so a face fits XD's face buffer.
 * `round`, for a face: XD's portraits are round. Its faces (42x42 squares, normal above shiny; all but 2 of 942) are
 * see-through outside the same circle, the pixels whose middles are within 22.5 of the square's middle, and its
 * frames are drawn round them; Colosseum's fill the square and its frames are square. A face made for Colosseum (the
 * launcher's, from a Battle Revolution icon or a pack's picture) showed its corners outside XD's round frame (an ear
 * past the frame in the battle panel), so outside that circle it is made see-through, as XD's own are. */
enum { GS_RGBA8 = 0x45, GS_RGB5A3 = 0x90, TEX_HEAD = 0x80, FACE_SIDE = 42, FACE_ROUND = 45 /* the radius, doubled */ };
static u8* xd_sprite(const u8* c, u32 n, u32* out_n, int round)
{
    if (n < TEX_HEAD || be32(c + 8) != GS_RGBA8 || be32(c + 0x28) != TEX_HEAD) return NULL;
    u32 w = be16(c), h = be16(c + 2), tw = (w + 3) / 4, th = (h + 3) / 4;
    if (!w || !h || TEX_HEAD + tw * th * 64 > n) return NULL;
    u32 size = TEX_HEAD + tw * th * 32;
    u8* x = calloc(1, size);
    if (!x) return NULL;
    memcpy(x, c, TEX_HEAD);
    x[4] = 16; put32(x + 8, GS_RGB5A3); put32(x + 0xC, 0); put32(x + 0x48, 0);
    round = round && w == FACE_SIDE && h % FACE_SIDE == 0;
    for (u32 t = 0; t < tw * th; t++) {
        const u8* in = c + TEX_HEAD + t * 64;
        u8* out = x + TEX_HEAD + t * 32;
        for (int i = 0; i < 16; i++) {
            u32 a = in[i * 2], r = in[i * 2 + 1], g = in[32 + i * 2], b = in[32 + i * 2 + 1];
            u16 v = a >= 0xE0 ? (u16)(0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3))
                              : (u16)((a >> 5) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4));
            if (round) {
                s32 dx = (s32)((t % tw) * 8 + (i & 3) * 2) - (FACE_SIDE - 1), dy = (s32)((t / tw) * 4 + (i >> 2)) % FACE_SIDE * 2 - (FACE_SIDE - 1);
                if (dx * dx + dy * dy > FACE_ROUND * FACE_ROUND) v = 0;
            }
            put16(out + i * 2, v);
        }
    }
    *out_n = size;
    return x;
}

/* A box icon (the ICON chunk's) as an entry of poke_dance, XD's animated PC box icons (one per Pokemon and colouring,
 * read by the box's icons one at a time: ant.cpp). Retail's are all laid out alike: an animation header (0xA0 bytes:
 * a script that shows frames 0, 1, 2, 1 in a loop, and three frames, each a 64x64 square of the texture drawn from
 * its middle bottom), then one texture of the three frames above each other, 64x192 in CI8 (8x4 tiles) with 256
 * RGB5A3 colours after it. The header is one 56 of retail's have exactly (its second entry, 0x17DE3200, among them):
 * whole 64x64 frames in the texture's order, 5 ticks each; the texture header theirs (they all have the same one).
 * Battle Revolution's icons don't move, so the frames are the icon standing at the bottom of the square, then raised
 * a pixel, then two: a small bob. */
enum { DANCE_HEAD = 0xA0, DANCE_W = 64, DANCE_H = 192, DANCE_FRAME = 64, DANCE_PIXELS = DANCE_W * DANCE_H,
       DANCE_SIZE = DANCE_HEAD + TEX_HEAD + DANCE_PIXELS + 256 * 2 };
static const u8 dance_head[DANCE_HEAD] = {
    0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x32, 0x80, 0x00, 0x00, 0x00, 0xA0,
    0x00, 0x14, 0x00, 0x19, 0x0B, 0x0A, 0x00, 0x03, 0x00, 0x03, 0x05, 0x00, 0x03, 0x05, 0x01, 0x03,
    0x05, 0x02, 0x0B, 0x05, 0x01, 0x0C, 0x00, 0x00, 0x00, 0x01, 0x00, 0x0C, 0x00, 0x01, 0x00, 0x28,
    0x00, 0x01, 0x00, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x40, 0xFF, 0xE0, 0xFF, 0xC0,
    [0x50] = 0x00, 0x00, 0x00, 0x40, 0x00, 0x40, 0x00, 0x40, 0xFF, 0xE0, 0xFF, 0xC0,
    [0x6C] = 0x00, 0x00, 0x00, 0x80, 0x00, 0x40, 0x00, 0x40, 0xFF, 0xE0, 0xFF, 0xC0,
};
static const u8 dance_texture_head[0x50] = {
    0x00, 0x40, 0x00, 0xC0, 0x08, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x03,
    [0x28] = 0x00, 0x00, 0x00, 0x80,
    [0x48] = 0x00, 0x00, 0x30, 0x80,
};
static u8* dance_entry_of(const u8* image, u32 w, u32 h, u32* out_n)
{
    if (!image || !w || !h) return NULL;
    u32 colours = be16(image);
    const u8* palette = image + 4;
    const u8* pixels = image + align4(4 + colours * 2);
    u8* x = calloc(1, DANCE_SIZE);
    if (!x) return NULL;
    memcpy(x, dance_head, DANCE_HEAD);
    memcpy(x + DANCE_HEAD, dance_texture_head, sizeof dance_texture_head);
    u8* tiles = x + DANCE_HEAD + TEX_HEAD;
    memcpy(tiles + DANCE_PIXELS, palette, colours * 2);   /* (colour 0 see-through, as the rest left 0) */
    u32 left = (DANCE_W - w) / 2;
    for (u32 frame = 0; frame < 3; frame++) {
        u32 top = frame * DANCE_FRAME + DANCE_FRAME - h - (h + frame <= DANCE_FRAME ? frame : 0);
        for (u32 y = 0; y < h; y++) for (u32 xx = 0; xx < w; xx++) {
            u32 c = pixels[y * w + xx], X = left + xx, Y = top + y;
            if (c >= colours) c = 0;
            tiles[((Y / 4) * (DANCE_W / 8) + X / 8) * 32 + (Y % 4) * 8 + X % 8] = (u8)c;
        }
    }
    *out_n = DANCE_SIZE;
    return x;
}
static u8* dance_entry(const Packed* p, int shiny, u32* out_n) { return dance_entry_of(p->icon[shiny], p->icon_w, p->icon_h, out_n); }

/* An archive of one model, laid out as XD's own (pkx_fushigidane.fsys and the rest), its entry stored uncompressed */
static u8* model_archive(u16 handle, u32 id, const u8* pkx, u32 pkx_n, u32 k, u32* out_n)
{
    u32 toc = 0x100, end = align32(toc + pkx_n), n = end + 0x20;
    u8* f = calloc(1, n);
    if (!f) return NULL;
    memcpy(f, "FSYS", 4); put32(f + 4, 0x201); put32(f + 8, handle); put32(f + 0xC, 1);
    put32(f + 0x10, 0x80000000u); put32(f + 0x14, 3); put32(f + 0x18, 0x40); put32(f + 0x1C, toc); put32(f + 0x20, n);
    put32(f + 0x40, 0x60); put32(f + 0x44, 0x70); put32(f + 0x48, toc);
    put32(f + 0x60, 0x80);
    snprintf((char*)f + 0x70, 0x10, "pack_%u", k);
    u8* r = f + 0x80;
    put32(r, id); put32(r + 4, toc); put32(r + 8, pkx_n); put32(r + 0x14, pkx_n);
    put32(r + 0x20, PKX_TYPE); put32(r + 0x24, 0x70);
    memcpy(f + toc, pkx, pkx_n);
    memcpy(f + n - 4, "FSYS", 4);
    *out_n = n;
    return f;
}

/* A model of one of the game's own Pokemon (Colosseum's numbers, which are XD's for its own), as a pack Pokemon's:
 * host/packlooks.c makes it when the game opens it */
static u8* look_archive(u16 handle, u32 k, u32 species, const u8* from, u32 from_n, u32* out_n)
{
    u32 xn = 0, held_n = 0;
    u8* held = colo_pack_model_hold_tracks(from, from_n, &held_n);   /* (host/packanims.c) */
    u8* pkx = held ? xd_pkx(held, held_n, colo_xd_species(species), &xn) : xd_pkx(from, from_n, colo_xd_species(species), &xn);
    free(held);
    u8* archive = pkx ? model_archive(handle, MODEL_ID(k), pkx, xn, k, out_n) : NULL;
    free(pkx);
    return archive;
}

/* The game is opening a file: a pack Pokemon's model gets its archive now, as the game's own Pokemon's do (host/packlooks.c).
 * 1: it was one. */
static const u8 no_model[0x20];
static int open_model(int entry)
{
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 2; s++) {
        Packed* p = &packed[i];
        if (!p->handle[s] || p->entry[s] != entry) continue;
        if (p->made[s]) return 1;
        p->made[s] = 1;
        const u8* from = p->asset[A_MODEL + s];
        u32 from_n = p->asset_n[A_MODEL + s], xn = 0, n = 0, held_n = 0, k = (u32)(p->handle[s] - FIRST_HANDLE);
        u8* classed = colo_pack_with_size_class(from, from_n);   /* (its size class by its size: host/packlooks.c) */
        if (classed) from = classed;
        u8* held = colo_pack_model_hold_tracks(from, from_n, &held_n);   /* (host/packanims.c) */
        u8* pkx = held ? xd_pkx(held, held_n, p->species, &xn) : xd_pkx(from, from_n, p->species, &xn);
        free(held);
        free(classed);
        u8* archive = pkx ? model_archive(p->handle[s], MODEL_ID(k), pkx, xn, k, &n) : NULL;
        free(pkx);
        if (!archive || !colo_disc_rebuild(entry, archive, n, sizeof no_model, NULL, 0)) {
            free(archive);
            colo_log("pokemon packs: the model of species %u can't be used\n", p->species);
        }
        return 1;
    }
    return 0;
}

/* At the disc's opening (host/dvd.c): the file read, and a file added to the disc for each model */
void colo_pokemon_packs_init(void)
{
    if (loaded) return;
    load();
    u32 models = 0, sprites = 0, failed = 0;
    for (int i = 0; i < npacked; i++) {
        Packed* p = &packed[i];
        for (int s = 0; s < 2; s++) {   /* its models (its forms' are host/packlooks.c's) */
            const u8* from = p->asset[A_MODEL + s];
            if (!from) continue;
            u16 handle = (u16)(FIRST_HANDLE + models);
            char name[32];
            snprintf(name, sizeof name, "pkx_pack_%u.fsys", models);
            p->entry[s] = colo_disc_add_file(name, no_model, sizeof no_model);
            if (p->entry[s] >= 0) p->handle[s] = handle;
            else { failed++; colo_log("pokemon packs: no room for the model of species %u\n", p->species); }
            models++;
        }
        /* (no body sprites: see make_species_row) */
        for (int s = 0; s < 2; s++) {
            if (p->asset[A_FACE + s]) p->face[s] = FACE_ID(sprites + s);
            if (p->icon[s]) p->dance[s] = DANCE_ID(sprites + s);
        }
        sprites += 2;
    }
    {
        int nff = colo_pack_form_faces_count();
        for (int i = 0; i < nff; i++) {
            if (colo_pack_form_face_data(i, NULL, NULL, NULL)) {
                colo_pack_form_face_set_id(i, FACE_ID(sprites++));
                form_faces_added++;
            }
        }
        int nfb = colo_pack_form_boxes_count();
        for (int i = 0; i < nfb; i++) {   /* the forms' box icons (a shiny one without its own shows the normal one) */
            const u8* normal = colo_pack_form_box_icon(i, 0, NULL, NULL, NULL, NULL);
            if (!normal) continue;
            colo_pack_form_box_set_id(i, 0, DANCE_ID(sprites++));
            form_dances_added++;
            if (colo_pack_form_box_icon(i, 1, NULL, NULL, NULL, NULL) == normal) colo_pack_form_box_set_id(i, 1, colo_pack_form_box_get_id(i, 0));
            else { colo_pack_form_box_set_id(i, 1, DANCE_ID(sprites++)); form_dances_added++; }
        }
    }
    if (npacked) colo_log("pokemon packs: %u models\n", models - failed);
    { extern u8* colo_xd_own_model(u32 species, u32* out_n); colo_pack_looks_own_reader(colo_xd_own_model); }   /* (host/xd/pokespot.c) */
    looks_added = colo_pack_looks_add(models, FIRST_HANDLE, look_archive);
    { extern void colo_xd_cries_init(void); colo_xd_cries_init(); }   /* (host/xd/cries.c) */
    { extern void colo_pokespot_init(void); colo_pokespot_init(); }   /* (host/xd/pokespot.c) */
}

enum { TOC_ROW = 16 };
/* GSfsys.toc: +8 its count of archives, +0x10 where its table is: 16-byte rows in XD ({handle, name, 0, 0}: Colosseum's
 * are 8 bytes). A copy of the table, with ours at its end, goes past the end of the file (as host/pokemonpacks.c's
 * extend_toc) */
static void extend_toc(int entry)
{
    u32 off, n; int dir;
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x20) return;
    u8* f = malloc(n);
    if (!f || colo_disc_read(f, off, n) != (s64)n) { free(f); return; }
    extern u32 colo_xd_cries_archive(void);
    extern u32 colo_pokespot_people_archive(void);
    u32 count = be32(f + 8), table = be32(f + 0x10), added = 0, cries = colo_xd_cries_archive(), spot = colo_pokespot_people_archive();
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 4; s++) added += packed[i].handle[s] != 0;
    u32 looked = 0;
    while (colo_pack_looks_handle(looked)) looked++;
    added += looked + (cries != 0) + (spot != 0);
    if (!added || table > n || count > (n - table) / TOC_ROW) { free(f); return; }
    u32 at = align32(n), names = at + (count + added) * TOC_ROW, tail_n = align32(names + added * 32) - n;
    u8* tail = calloc(1, tail_n);
    u8* head = malloc(0x20);
    memcpy(head, f, 0x20);
    memcpy(tail + (at - n), f + table, count * TOC_ROW);
    u32 row = at + count * TOC_ROW, name = names;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 4; s++) {
        u16 h = packed[i].handle[s];
        if (!h) continue;
        put32(tail + (row - n), h); put32(tail + (row - n) + 4, name);
        snprintf((char*)tail + (name - n), 32, "pkx_pack_%u", h - FIRST_HANDLE);
        row += TOC_ROW; name += 32;
    }
    for (u32 k = 0; k < looked; k++) {   /* the game's own Pokemon's (handles after the packs', in order) */
        u16 h = colo_pack_looks_handle(k);
        put32(tail + (row - n), h); put32(tail + (row - n) + 4, name);
        snprintf((char*)tail + (name - n), 32, "pkx_pack_%u", h - FIRST_HANDLE);
        row += TOC_ROW; name += 32;
    }
    if (cries) { put32(tail + (row - n), cries); put32(tail + (row - n) + 4, name); snprintf((char*)tail + (name - n), 32, "stm_pack_cries"); row += TOC_ROW; name += 32; }
    if (spot) { put32(tail + (row - n), spot); put32(tail + (row - n) + 4, name); snprintf((char*)tail + (name - n), 32, "pokespot_people"); }
    put32(head + 8, count + added); put32(head + 0x10, at);
    if (colo_disc_overlay(entry, head, 0x20, tail, tail_n)) colo_log("pokemon packs: GSfsys.toc: %u archives added\n", added);
    else { free(head); free(tail); }
    free(f);
}

/* poke_body, poke_face or poke_dance (A_DANCE) with our entries (as host/pokemonpacks.c's extend_archive): a bigger
 * table of contents, the disc's entries moved along by as much, then ours (sprites XD's RGB5A3, box icons dance_entry's,
 * stored uncompressed) and the trailer again. XD's records are 0x70 bytes (Colosseum's 0x50): the game keeps an entry's
 * state in them as it reads. A record is a copy of the archive's first, so an entry has the type the archive's have. */
enum { A_DANCE = ASSETS };
static u32 id_of(const Packed* p, int sprite, int s)
{
    return sprite == A_DANCE ? p->dance[s] : sprite == A_BODY ? p->body[s] : p->face[s];
}
/* How many entries of ours the archive gets */
static u32 entries_added(int sprite)
{
    u32 added = 0;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 2; s++) added += id_of(&packed[i], sprite, s) != 0;
    if (sprite == A_FACE) added += form_faces_added;
    if (sprite == A_DANCE) added += form_dances_added;
    return added;
}
/* Its table of contents with them: the disc's (toc_n bytes, count entries), its list of records again at *new_list with
 * room for theirs, their records at *records, their names at *names. Returns its size. */
static u32 grown_toc(u32 toc_n, u32 count, u32 added, u32* new_list, u32* records, u32* names)
{
    *new_list = (toc_n + 15) & ~15u; *records = (*new_list + (count + added) * 4 + 15) & ~15u; *names = *records + added * RECORD;
    return align32(*names + added * 16);
}
static int extend_archive(int entry, int sprite)
{
    u32 off, n; int dir;
    u8 h[0x40];
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x40 || colo_disc_read(h, off, 0x40) != 0x40 || memcmp(h, "FSYS", 4)) return 0;
    u32 toc_n = be32(h + 0x1C), count = be32(h + 0xC), added = entries_added(sprite);
    if (!added) return 1;
    if (toc_n < 0x60 || toc_n > n || toc_n % 0x20) return 0;
    u8* toc = malloc(toc_n);
    if (!toc || colo_disc_read(toc, off, toc_n) != (s64)toc_n) { free(toc); return 0; }
    u32 table = be32(toc + 0x18), list = table + 4 <= toc_n ? be32(toc + table) : toc_n;
    if (list + count * 4 > toc_n || !count) { free(toc); return 0; }
    u32 first = be32(toc + list);
    if (first + RECORD > toc_n) { free(toc); return 0; }
    u32 new_list, records, names, toc2 = grown_toc(toc_n, count, added, &new_list, &records, &names), delta = toc2 - toc_n;
    u8* head = calloc(1, toc2);
    memcpy(head, toc, toc_n);
    memcpy(head + new_list, toc + list, count * 4);
    for (u32 k = 0; k < count; k++) {
        u32 r = be32(toc + list + k * 4);
        if (r + 8 <= toc_n) put32(head + r + 4, be32(toc + r + 4) + delta);
    }
    u8* tail = NULL;
    u32 tail_n = 0, at = n + delta, k = 0;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 2; s++) {
        Packed* p = &packed[i];
        u32 id = id_of(p, sprite, s);
        if (!id) continue;
        u32 xn = 0;
        u8* x = sprite == A_DANCE ? dance_entry(p, s, &xn) : xd_sprite(p->asset[sprite + s], p->asset_n[sprite + s], &xn, sprite == A_FACE);
        if (!x) {
            colo_log("pokemon packs: a %s of species %u can't be used\n", sprite == A_DANCE ? "box icon" : "sprite", p->species);
            if (sprite == A_DANCE) p->dance[s] = 0; else if (sprite == A_BODY) p->body[s] = 0; else p->face[s] = 0;
            continue;
        }
        u32 place = align32(tail_n);
        tail = realloc(tail, place + xn);
        memset(tail + tail_n, 0, place - tail_n);
        memcpy(tail + place, x, xn);
        tail_n = place + xn;
        free(x);
        u8* r = head + records + k * RECORD;
        memcpy(r, toc + first, RECORD);
        put32(r, id); put32(r + 4, at + place); put32(r + 8, xn); put32(r + 0xC, be32(toc + first + 0xC) & ~0x80000000u);
        put32(r + 0x14, xn); put32(r + 0x24, names + k * 16);
        snprintf((char*)head + names + k * 16, 16, "%s%u_%u", sprite == A_DANCE ? "dance" : sprite == A_BODY ? "body" : "face", p->species, s);
        put32(head + new_list + (count + k) * 4, records + k * RECORD);
        k++;
    }
    if (sprite == A_FACE && form_faces_added) {
        int nff = colo_pack_form_faces_count();
        for (int i = 0; i < nff; i++) {
            u32 id = colo_pack_form_face_get_id(i), raw_n = 0, xn = 0;
            u16 sp = 0, fm = 0;
            const u8* data = id ? colo_pack_form_face_data(i, &raw_n, &sp, &fm) : NULL;
            if (!data || !raw_n) continue;
            u8* x = xd_sprite(data, raw_n, &xn, 1);
            if (!x) { colo_pack_form_face_set_id(i, 0); continue; }
            u32 place = align32(tail_n);
            tail = realloc(tail, place + xn);
            memset(tail + tail_n, 0, place - tail_n);
            memcpy(tail + place, x, xn);
            tail_n = place + xn;
            free(x);
            u8* r = head + records + k * RECORD;
            memcpy(r, toc + first, RECORD);
            put32(r, id); put32(r + 4, at + place); put32(r + 8, xn); put32(r + 0xC, be32(toc + first + 0xC) & ~0x80000000u);
            put32(r + 0x14, xn); put32(r + 0x24, names + k * 16);
            snprintf((char*)head + names + k * 16, 16, "ff%u_%x", sp, fm);
            put32(head + new_list + (count + k) * 4, records + k * RECORD);
            k++;
        }
    }
    if (sprite == A_DANCE && form_dances_added) {   /* the forms' box icons (FBOX) */
        int nfb = colo_pack_form_boxes_count();
        for (int i = 0; i < nfb; i++) for (int s = 0; s < 2; s++) {
            u32 id = colo_pack_form_box_get_id(i, s), xn = 0;
            u16 sp = 0, fm = 0;
            u8 w = 0, hh = 0;
            if (!id || (s && id == colo_pack_form_box_get_id(i, 0))) continue;
            const u8* icon = colo_pack_form_box_icon(i, s, &w, &hh, &sp, &fm);   /* (its size first) */
            u8* x = dance_entry_of(icon, w, hh, &xn);
            if (!x) { colo_pack_form_box_set_id(i, s, 0); continue; }
            u32 place = align32(tail_n);
            tail = realloc(tail, place + xn);
            memset(tail + tail_n, 0, place - tail_n);
            memcpy(tail + place, x, xn);
            tail_n = place + xn;
            free(x);
            u8* r = head + records + k * RECORD;
            memcpy(r, toc + first, RECORD);
            put32(r, id); put32(r + 4, at + place); put32(r + 8, xn); put32(r + 0xC, be32(toc + first + 0xC) & ~0x80000000u);
            put32(r + 0x14, xn); put32(r + 0x24, names + k * 16);
            snprintf((char*)head + names + k * 16, 16, "fd%u_%x_%d", sp, fm, s);
            put32(head + new_list + (count + k) * 4, records + k * RECORD);
            k++;
        }
    }
    if (!k) { free(head); free(tail); free(toc); return 0; }
    u32 pad = align32(tail_n);
    tail = realloc(tail, pad + 0x20);
    memset(tail + tail_n, 0, pad + 0x20 - tail_n);
    memcpy(tail + pad + 0x1C, "FSYS", 4);
    tail_n = pad + 0x20;
    put32(head + 0xC, count + k); put32(head + 0x1C, toc2); put32(head + 0x20, n + delta + tail_n);
    put32(head + table, new_list);
    if (table + 12 <= toc_n && be32(toc + table + 8) == toc_n) put32(head + table + 8, toc2);
    int ok = colo_disc_rebuild(entry, head, toc2, toc_n, tail, tail_n);
    if (ok) colo_log("pokemon packs: %s: %u entries added\n", colo_fst_name(entry), k);
    else { free(head); free(tail); }
    free(toc);
    return ok;
}

/* XD's file loader reads an archive's whole table of contents into a heap of its own, 0x50000 bytes on the disc
 * (fsysAlloc.cpp's GSfsysCreateLocalHeap), and waits until one fits. In a battle that heap holds poke_face's (51 KiB on
 * the disc) as a Pokemon is sent out, the cry archive's (93 KiB) as its cry streams, and our models' archives' little
 * ones, each read again when it's next needed, wherever there is room by then. Ours are bigger: Generations 4 to 6 and
 * their forms' faces make poke_face's 134 KiB, and once the cry's sat just after the space the last copy left, with a
 * model's in front of it, neither side was big enough: the battle froze as the trainer sent out a Pokemon, the log full
 * of "can't alloc 137216 bytes (heap 0: 226 KiB free of 320 KiB in 3 blocks, the largest 132 KiB)" (player reports,
 * Nov 29). So the heap gets twice what our entries add to poke_face's (read again past the cry's, it still has the room
 * the disc's had there), what they add to poke_dance's (the PC box's icons, not read in a battle), the whole of our
 * cries' archive's (host/xd/cries.c), and room for our models' archives' (patches/series-xd/560-xd-fsys-heap-room.patch
 * asks at the start, before the floors' heap takes the rest); without packs, nothing. */
u32 colo_xd_fsys_heap_extra(void)
{
    static const struct { const char* path; int sprite, times; } grown[] = { { "/poke_face.fsys", A_FACE, 2 }, { "/poke_dance.fsys", A_DANCE, 1 } };
    extern u32 colo_xd_cries_toc(void);
    u32 extra = 0;
    for (unsigned g = 0; g < sizeof grown / sizeof *grown; g++) {
        u32 off, n, added = entries_added(grown[g].sprite), new_list, records, names;
        u8 h[0x40];
        if (!added || colo_fst_find(grown[g].path, &off, &n) < 0 || n < 0x40 || colo_disc_read(h, off, 0x40) != 0x40 || memcmp(h, "FSYS", 4)) continue;
        extra += grown[g].times * (grown_toc(be32(h + 0x1C), be32(h + 0xC), added, &new_list, &records, &names) - be32(h + 0x1C));
    }
    extra += colo_xd_cries_toc();
    if (npacked || looks_added) extra += 0x2000;   /* (a model's archive's is 0x100 bytes: 32 of them) */
    extra = align32(extra);   /* (the arena after it stays aligned) */
    if (extra) colo_log("pokemon packs: %u KiB more for the file loader's archive headers\n", extra >> 10);
    return extra;
}

static void sync_species(void);
/* poke_face with our faces, once: as the game first opens it, or as the species rows that name them are first made
 * (sync_species), whichever is first. A face poke_face doesn't have had GSfsys read the whole archive for it, each
 * entry a resource, past GSres's 350: the starter picker's first faces crashed a New Game (GStextureLoad of a face
 * that couldn't be made) when the disc image left no room for poke_face's (player report, Nov 30). The picker asks
 * for its faces before the game opens the archive, so it has to be settled before the rows name them. Without them,
 * our Pokemon show their bases' faces. Returns 0 if poke_face can't have them. */
static int faces_ready(void)
{
    static int done;
    if (done || (!npacked && !form_faces_added)) return 1;
    done = 1;
    u32 off, n;
    int entry = colo_fst_find("/poke_face.fsys", &off, &n);
    if (entry >= 0 && extend_archive(entry, A_FACE)) return 1;
    for (int i = 0; i < npacked; i++) packed[i].face[0] = packed[i].face[1] = 0;
    for (int i = 0; i < colo_pack_form_faces_count(); i++) { colo_pack_form_face_set_id(i, 0); colo_pack_form_face_set_row(i, 0); }
    colo_log("pokemon packs: poke_face.fsys can't have the faces: our Pokemon show their bases'\n");
    return 0;
}

/* The game is opening a file (host/dvd.c): the ones that get our entries are made ready first */
void colo_pokemon_packs_open(int entry)
{
    static int toc = -2, body = -2, face = -2, dance = -2;
    extern u32 colo_pokespot_people_archive(void);
    int packs = npacked || looks_added || form_faces_added || form_dances_added;   /* (without, GSfsys.toc still names host/xd/pokespot.c's archive) */
    if ((!packs && !colo_pokespot_people_archive()) || entry < 0) return;
    if (toc == -2) {
        u32 off, n;
        toc = colo_fst_find("/GSfsys.toc", &off, &n); body = colo_fst_find("/poke_body.fsys", &off, &n); face = colo_fst_find("/poke_face.fsys", &off, &n);
        dance = colo_fst_find("/poke_dance.fsys", &off, &n);
    }
    if (entry == toc) { toc = -1; extend_toc(entry); }
    else if (!packs) return;
    else if (entry == body) { body = -1; extend_archive(entry, A_BODY); }
    else if (entry == face) { face = -1; if (!faces_ready()) sync_species(); }
    else if (entry == dance) {
        /* the rows name our box icons from the start; if poke_dance can't have them, they go back to their bases' at
         * once, before the game reads an icon the archive doesn't have (see make_species_row) */
        dance = -1;
        if (!extend_archive(entry, A_DANCE)) {
            for (int i = 0; i < npacked; i++) packed[i].dance[0] = packed[i].dance[1] = 0;
            for (int i = 0; i < colo_pack_form_boxes_count(); i++) { colo_pack_form_box_set_id(i, 0, 0); colo_pack_form_box_set_id(i, 1, 0); }
            colo_log("pokemon packs: poke_dance.fsys can't have the box icons\n");
        }
        sync_species();   /* (and any icon that couldn't be made, back to its base's) */
    }
    else if (!open_model(entry) && looks_added) colo_pack_looks_open(entry);
}

/* The model id of a Pokemon's form (host/packlooks.c: its form number in the 3DS games, FORM_FEMALE for a female model),
 * for host/gen4.c and host/gen6_mega.inc, or 0 where the launcher made no model of it */
u32 colo_pack_form_model(u32 species, u32 form)
{
    extern u32 colo_rules_species(u32 species);
    u32 k = looks_added ? colo_pack_looks_form(colo_rules_species(species), form) : 0;
    return k && k - 1 < MODEL_ALIAS - FORM_ALIAS ? FORM_ALIAS + k - 1 : 0;
}
u16 colo_pack_form_face(u32 species, u32 form, int shiny)
{
    extern u32 colo_rules_species(u32 species);
    return form_faces_added ? colo_pack_form_face_find(colo_rules_species(species & 0xFFFF), form, shiny) : 0;
}
gptr colo_pack_form_name(u32 species, u32 form)
{
    extern u32 colo_rules_species(u32 species);
    return colo_pack_form_name_find(colo_rules_species(species & 0xFFFF), form);
}
/* A form's PC box picture: the id of its animated icon in poke_dance (FBOX), or 0 (also when poke_dance couldn't have
 * them: colo_pokemon_packs_open) */
u32 colo_pack_form_box(u32 species, u32 form, int shiny)
{
    extern u32 colo_rules_species(u32 species);
    return form_dances_added ? colo_pack_form_box_find(colo_rules_species(species & 0xFFFF), form, shiny) : 0;
}

/* The model id XD's row of one of its own species has (Colosseum's number, for host/packlooks.c) */
static u32 own_model_id(u32 species)
{
    gptr table = rd32(SPECIES_TABLE), count = rd32(SPECIES_COUNT);
    u32 x = colo_xd_species(species);
    if (!table || !count || x >= rd32(count)) return 0;
    return rd32(table + x * X_SPECIES + SP_PKX);
}

/* ModelSequence asks first (patches/series-xd/60-xd-pack-models.patch): a pack Pokemon's own model, its group and
 * resource written to the loader's own variables. 0: not one of ours; 1: its model (shiny or not, as the game colours
 * it); 2: its shiny model of its own, as it is. */
u32 colo_pack_model(u32 index, u32 variant, gptr group, gptr resource)
{
    u32 id = index & 0xFFFF, form = id >= FORM_ALIAS && id < MODEL_ALIAS;
    if (form) {   /* a form's model (host/packlooks.c) */
        int own_shiny = 0;
        u16 h = colo_pack_looks_form_handle(id - FORM_ALIAS, variant & 0xFF, &own_shiny);
        if (!h) return 0;
        wr32(group, h); wr32(resource, MODEL_ID(h - FIRST_HANDLE));
        return own_shiny ? 2 : 1;
    }
    u32 species = id >= MODEL_ALIAS ? id - MODEL_ALIAS : id;
    if (model_id(species) != id) return 0;   /* the game's own model of that number: Castform's forms, Shadow Lugia's */
    Packed* p = pack_of(species);
    if (!p && !form && looks_added) {   /* one of the game's own Pokemon, with a model of its own (host/packlooks.c) */
        int own_shiny = 0;
        u16 h = colo_pack_looks_model(id, variant & 0xFF, own_model_id, &own_shiny);
        if (!h) return 0;
        wr32(group, h); wr32(resource, MODEL_ID(h - FIRST_HANDLE));
        return own_shiny ? 2 : 1;
    }
    if (!p || !p->handle[form * 2]) return 0;
    int shiny = (variant & 0xFF) && p->handle[form * 2 + 1];
    u16 h = p->handle[form * 2 + shiny];
    wr32(group, h); wr32(resource, MODEL_ID(h - FIRST_HANDLE));
    return shiny ? 2 : 1;
}

/* ---- the game's tables ---- */

/* the names and descriptions, as two message groups (a group has one font, and XD draws its move descriptions in a
 * font of their own, whose lines are closer together than the names' font's): a 0x10-byte header, {key, offset} by
 * key, then the text. MSG_GROUP has the Pokemon, keys 1.., and new moves' names MSG_MOVE_NAME..; DOC_GROUP the new
 * moves' descriptions MSG_MOVE_DOC.. (in key order: the game binary-searches a group) */
static void make_names(void)
{
    u32 entries = npacked + nmoves, text = 0x10 + entries * 8, size = text;
    for (int i = 0; i < npacked; i++) size += (packed[i].name_n + 1) * 2;
    for (u32 i = 0; i < nmoves; i++) size += (moves[i].name_n + 1) * 2;
    msg_group = colo_low_alloc(size);
    wr16(msg_group, MSG_GROUP); wr16(msg_group + 4, (u16)entries);
    u32 e = 0;
    gptr at = msg_group;
    #define ADD(key, units, n, bytes) do { wr32(at + 0x10 + e * 8, (key)); wr32(at + 0x14 + e * 8, text); e++; \
        for (u32 c_ = 0; c_ < (n); c_++) wr16(at + text + c_ * 2, be16((units) + c_ * 2)); \
        text += (bytes); } while (0)
    for (int i = 0; i < npacked; i++) ADD((u32)i + 1, packed[i].name, packed[i].name_n, (packed[i].name_n + 1) * 2u);
    for (u32 i = 0; i < nmoves; i++) ADD(MSG_MOVE_NAME + i, moves[i].name, moves[i].name_n, (moves[i].name_n + 1) * 2u);
    if (nmoves) {
        text = 0x10 + nmoves * 8; size = text; e = 0;
        for (u32 i = 0; i < nmoves; i++) size += colo_move_doc_bytes(moves[i].doc_n);
        at = doc_group = colo_low_alloc(size);
        wr16(doc_group, DOC_GROUP); wr16(doc_group + 4, (u16)nmoves);
        /* a description with room for its line breaks (host/movedocs.c) */
        for (u32 i = 0; i < nmoves; i++) ADD(MSG_MOVE_DOC + i, moves[i].doc, moves[i].doc_n, colo_move_doc_bytes(moves[i].doc_n));
    }
    #undef ADD
}

/* the new moves' descriptions broken into lines that fit XD's windows (host/movedocs.c), once XD's own descriptions
 * and their font are there to measure them by */
static void fit_docs(void)
{
    static int done;
    if (done || !nmoves || !doc_open || !moves_copy) return;
    const u8** docs = malloc(nmoves * sizeof *docs);
    u16* doc_n = malloc(nmoves * sizeof *doc_n);
    u16* ids = malloc(nmoves * sizeof *ids);
    for (u32 i = 0; i < nmoves; i++) { docs[i] = moves[i].doc; doc_n[i] = moves[i].doc_n; ids[i] = moves[i].move; }
    done = colo_move_docs_fit(moves_copy, moves_from, MOVE_ROW, 0x2C, DOC_GROUP, MSG_MOVE_DOC, nmoves, docs, doc_n, ids);
    free(docs); free(doc_n); free(ids);
}

/* the groups join the game's list once there is one: the names in the font of the group the species' names are in,
 * the descriptions (once XD's own are there) in the font of the group Pound's is in */
static void sync_names(void)
{
    gptr system = rd32(MESSAGES), table = rd32(SPECIES_TABLE);
    if (!system || !rd32(system + 4) || !table) return;
    u32 font_key = rd32(table + 1 * X_SPECIES + 0x18);   /* Bulbasaur's name */
    static int said;
    if (colo_msg_group_join(rd32(system + 4), msg_group, font_key, 0) && log_on > 0 && !said++)
        colo_log("pokemon packs: names in message group %x\n", MSG_GROUP);
    u32 doc = doc_group && moves_copy ? rd32(moves_copy + 1 * MOVE_ROW + 0x2C) : 0;
    if (doc && !doc_open) doc_open = colo_msg_group_join(rd32(system + 4), doc_group, doc, 1);
}

/* A table common_rel publishes through a pointer and a pointer to its count, copied to a bigger one when it isn't
 * ours: retail's rows, then room for the rest. Returns retail's count, or 0 when there is nothing to do. */
static u32 grow(gptr table_at, gptr count_at, u32 row, u32 rows_wanted, gptr* copy, gptr* copy_count, u32* from)
{
    gptr table = rd32(table_at), count_p = rd32(count_at);
    if (!table || !count_p || table == *copy) return 0;
    u32 count = rd32(count_p);
    if (!*copy) {
        *from = count;
        *copy = colo_low_alloc(rows_wanted * row + 4);
        *copy_count = *copy + rows_wanted * row;
    } else if (count != *from) return 0;   /* not the table it was */
    memset(G(*copy), 0, rows_wanted * row);
    memcpy(G(*copy), G(table), count * row);
    wr32(*copy_count, rows_wanted);
    wr32(table_at, *copy); wr32(count_at, *copy_count);
    return count;
}

/* Colosseum's height (feet * 100 + inches) and weight (tenths of a pound) as XD's (tenths of a metre, of a kg) */
static u16 height_of(u16 c) { u32 inches = c / 100 * 12 + c % 100; return (u16)((inches * 254 + 500) / 1000); }
static u16 weight_of(u16 c) { return (u16)((c * 10000u + 11023u) / 22046u); }

/* a species' XD row: the launcher's, in XD's layout, over its base's XD row for its looks */
static void make_species_row(const Packed* p, int index, gptr table, u8* x)
{
    const u8* c = p->row;
    u32 base = p->base && p->base < species_from ? p->base : 1;
    memcpy(x, G(table + base * X_SPECIES), X_SPECIES);
    memcpy(x, c, 3);                                  /* growth, catch rate, gender */
    memcpy(x + 0x04, c + 0x06, 4);                    /* exp yield, friendship */
    put16(x + 0x08, height_of(be16(c + 0x0A)));
    put16(x + 0x0A, weight_of(be16(c + 0x0C)));
    memcpy(x + 0x12, c + 0x12, 4);                    /* National and Hoenn Pokedex numbers */
    memcpy(x + 0x1C, c + 0x1C, 8);                    /* category name, description */
    memcpy(x + 0x30, c + 0x30, 0x3E);                 /* types, abilities, TMs and HMs */
    memset(x + 0x6E, 0, 12);                          /* (no tutor moves) */
    memcpy(x + 0x7A, c + 0x70, 0x9A);                 /* held items to level-up moves */
    for (int k = 0; k < 20; k++) put16(x + 0xC4 + k * 4 + 2, (u16)colo_xd_move(be16(x + 0xC4 + k * 4 + 2)));
    for (int k = 0; k < 5; k++) colo_xd_evolution(x + 0xA6 + k * 6);   /* evolutions (host/evolutions.c) */
    put32(x + 0x18, (u32)MSG_GROUP << 20 | (u32)(index + 1));
    /* its own looks and cry (host/xd/cries.c), where it has them */
    u16 voice = colo_pack_form_voice(p->species, 0);
    if (voice) put16(x + SP_VOICE, voice);
    if (p->handle[0]) put32(x + SP_PKX, model_id(p->species));
    else if (p->flags & DOLL_FLAG) put32(x + SP_PKX, DOLL_MODEL);   /* Substitute's doll (host/pokemonpacks.c DOLL_FLAG) */
    /* Each look's +4 is its own box icon's, or stays its base's. In Colosseum it names a poke_body sprite; in XD it is
     * the Pokemon's animated icon in poke_dance (0x825), which the PC box's icons read one at a time (ant.cpp:
     * GSfsysReadID(0x825, it)), and nothing in XD reads poke_body. So it is only ever an entry poke_dance has (ours,
     * from the ICON chunk: dance_entry): an id it doesn't have had GSfsys read the whole archive for it, 836 icons,
     * each a resource, past GSres's 350 and the heap, and opening Pokemon Storage with a pack's Pokemon in a box
     * crashed (antGetGStexture of a resource that couldn't be made). */
    for (int s = 0; s < 2; s++) {
        u8* face = x + SP_FACE + s * FACE_STEP;
        if (p->face[0] && faces) put16(face + 2, (u16)(faces_from + index * 2 + s));
        if (p->dance[s]) put32(face + 4, p->dance[s]);
    }
}

/* The face table, copied with our rows after retail's: a face's normal row, then its shiny one (the flag shows a face
 * texture's lower half, as retail's rows do) */
static void sync_faces(void)
{
    gptr table = rd32(FACE_TABLE), count_p = rd32(FACE_COUNT);
    if (!table || !count_p) return;
    u32 count = faces ? faces_from : rd32(count_p);
    if (!grow(FACE_TABLE, FACE_COUNT, FACE_ROW, count + (u32)npacked * 2u + form_faces_added * 2u, &faces, &faces_count, &faces_from)) return;
    for (int i = 0; i < npacked; i++) {
        gptr row = faces + (faces_from + i * 2) * FACE_ROW;
        wr32(row, 0); wr32(row + 4, packed[i].face[0]);
        wr32(row + 8, FACE_SHINY); wr32(row + 12, packed[i].face[0]);
    }
    u32 at = faces_from + (u32)npacked * 2u;
    int nff = colo_pack_form_faces_count();
    for (int i = 0; i < nff; i++) {
        u32 fid = colo_pack_form_face_get_id(i);
        if (!fid) continue;
        gptr row = faces + at * FACE_ROW;
        wr32(row, 0); wr32(row + 4, fid);
        wr32(row + 8, FACE_SHINY); wr32(row + 12, fid);
        colo_pack_form_face_set_row(i, (u16)at);
        at += 2;
    }
}

/* The voice a Pokemon's base has in XD, for host/xd/cries.c's row of the sound table */
static u16 base_voice(u32 species)
{
    Packed* p = pack_of(species);
    gptr table = rd32(SPECIES_TABLE);
    if (!table) return 0;
    if (!p) {   /* a Mega form of a disc species */
        gptr count = rd32(SPECIES_COUNT);
        return count && species < rd32(count) ? rd16(table + species * X_SPECIES + SP_VOICE) : 0;
    }
    u32 base = p->base && p->base < (species_from ? species_from : RETAIL_SPECIES_MIN) ? p->base : 1;
    return rd16(table + base * X_SPECIES + SP_VOICE);
}

static void sync_species(void)
{
    extern void colo_xd_cries_sync(u16 (*voice_of)(u32 species));
    faces_ready();
    colo_xd_cries_sync(base_voice);
    if (!npacked) return;
    u32 highest = 0;
    for (int i = 0; i < npacked; i++) if (packed[i].species > highest) highest = packed[i].species;
    gptr table = rd32(SPECIES_TABLE), count_p = rd32(SPECIES_COUNT);
    if (!table || !count_p) return;
    if (!species_copy && rd32(count_p) < RETAIL_SPECIES_MIN) return;   /* (not the table yet) */
    if (highest >= (species_copy ? species_from : rd32(count_p))) {
        u32 from = grow(SPECIES_TABLE, SPECIES_COUNT, X_SPECIES, highest + 1, &species_copy, &species_count, &species_from);
        if (from) colo_log("pokemon packs: the species table has %u rows (XD's own %u)\n", highest + 1, from);
    } else if (!species_from) species_from = rd32(count_p);
    table = rd32(SPECIES_TABLE);
    sync_faces();
    for (int i = 0; i < npacked; i++) {
        if (packed[i].species < 1 || packed[i].species >= rd32(rd32(SPECIES_COUNT))) continue;
        u8 row[X_SPECIES];
        make_species_row(&packed[i], i, table, row);
        gptr at = table + packed[i].species * X_SPECIES;
        if (memcmp(G(at), row, X_SPECIES)) memcpy(G(at), row, X_SPECIES);
    }
}

/* A move's row of functions (waza_func_data's 24 bytes, by its row's +0x1E: its trainer AI's value, hit, damage and
 * damage-to-a-Pokemon, then its animation's wzx type and variation), which XD's accessors ask for (series-xd 419):
 * XD's 375, or once the expansion file's moves are in, a copy with a row for each new move that has an AI move */
enum { FUNC_ROW = 24, FUNC_WZX = 16 };
#define FUNC_TABLE 0x803FCC88u   /* waza_func_data */
#define FUNC_COUNT 0x804E83A8u   /* waza_func_data_number: 375 */
static u8* func_rows;
static u32 func_count;
void* colo_xd_waza_func_row(u32 idx)
{
    if (func_rows) return idx < func_count ? func_rows + idx * FUNC_ROW : NULL;
    return idx < rd32(FUNC_COUNT) ? (u8*)G(FUNC_TABLE) + idx * FUNC_ROW : NULL;
}

static void sync_moves(void)
{
    if (!nmoves) return;
    u32 highest = 0;
    for (u32 i = 0; i < nmoves; i++) if (moves[i].move > highest) highest = moves[i].move;
    gptr table = rd32(MOVE_TABLE), count_p = rd32(MOVE_COUNT);
    if (!table || !count_p) return;
    u32 from = grow(MOVE_TABLE, MOVE_COUNT, MOVE_ROW, highest + 1, &moves_copy, &moves_count, &moves_from);
    if (!from) return;
    /* the function rows: a copy of XD's in game memory with room for the new moves' (XD's own table is in place, with
     * the growth tables right after it) */
    u32 retail = rd32(FUNC_COUNT), funcs = retail;
    static gptr room; static u32 room_rows;
    const u8* had = func_rows ? func_rows : (const u8*)G(FUNC_TABLE);
    if (room_rows < retail + nmoves) { room = colo_low_alloc((retail + nmoves) * FUNC_ROW); room_rows = room ? retail + nmoves : 0; }
    if (!room) return;
    u8* rows = G(room);
    if (rows != had) memcpy(rows, had, retail * FUNC_ROW);
    for (u32 i = 0; i < nmoves; i++) {
        if (moves[i].move < moves_from) continue;   /* the game's own */
        gptr row = moves_copy + moves[i].move * MOVE_ROW;
        u32 as = be16(moves[i].row + 0x1C);   /* the move it plays as: its AI and animation functions' */
        u8 x[MOVE_ROW];
        memcpy(x, G(moves_copy + (as && as < 355 ? as : 1) * MOVE_ROW), MOVE_ROW);
        u32 look = be16(x + 0x1E);   /* (its animation's functions: the row it plays as) */
        colo_xd_move_row_ex(moves[i].row, x);
        put16(x + 0x1E, (u16)look);
        /* its trainer AI's the AI move's: its functions, in a function row of its own with the animation's (series-xd 419),
         * and the kinds of move the AI takes it for (+0x34, three); its drawback mark (+0x14) comes in the row */
        if (moves[i].ai && moves[i].ai < 355) {
            const u8* own = G(moves_copy + colo_xd_move(moves[i].ai) * MOVE_ROW);
            u32 ai = be16(own + 0x1E);
            if (ai < retail && look < retail && funcs < retail + nmoves) {
                u8* r = rows + funcs * FUNC_ROW;
                memcpy(r, rows + ai * FUNC_ROW, FUNC_ROW);
                memcpy(r + FUNC_WZX, rows + look * FUNC_ROW + FUNC_WZX, FUNC_ROW - FUNC_WZX);
                put16(x + 0x1E, (u16)funcs++);
            }
            memcpy(x + 0x34, own + 0x34, 3);
        }
        put32(x + 0x20, (u32)MSG_GROUP << 20 | (MSG_MOVE_NAME + i));
        put32(x + 0x2C, (u32)DOC_GROUP << 20 | (MSG_MOVE_DOC + i));
        memcpy(G(row), x, MOVE_ROW);
    }
    func_rows = rows; func_count = funcs;
    colo_log("pokemon packs: the move table has %u moves (XD's own %u), %u with an AI of their own\n", highest + 1, from, funcs - retail);
}

/* Whether the expansion file brings this move (the game's number): host/types.c leaves a saved Pokemon's move it brings
 * alone, even before the move table has room for it */
int colo_packs_brings_move(u32 move)
{
    for (u32 i = 0; i < nmoves; i++) if (moves[i].move == (move & 0xFFFF)) return 1;
    return 0;
}

/* each frame (host/xd/presence.c) */
void colo_xd_packs_frame(void)
{
    extern void colo_mechanics_sync(void);
    extern void colo_evolutions_sync(void);
    if (log_on < 0) log_on = getenv("COLO_MECHANICS_LOG") && !strcmp(getenv("COLO_MECHANICS_LOG"), "1");
    if (!loaded) load();
    sync_moves();
    colo_mechanics_sync();
    if (!npacked && !nmoves && !form_faces_added && !looks_added) { colo_evolutions_sync(); return; }
    if (!rd32(SPECIES_TABLE)) return;
    if (npacked || nmoves) {
        if (!msg_group) make_names();
        sync_names();
        fit_docs();
    }
    if (npacked || looks_added) sync_species();
    if (!npacked && form_faces_added) sync_faces();
    colo_evolutions_sync();   /* (the game's own Pokemon: host/evolutions.c) */
}

/* ---- test aids: COLO_XD_TEST_SPECIES, COLO_XD_TEST_MOVES ---- */
static u32 substitute(const char* spec, u32 value, int slot)
{
    for (const char* s = spec; s && *s;) {
        char* end;
        u32 from = (u32)strtoul(s, &end, 0);
        int at = -1;   /* FROM@SLOT:TO, a move only in that slot */
        if (*end == '@') at = (int)strtol(end + 1, &end, 0);
        if (*end != ':') break;
        u32 to = (u32)strtoul(end + 1, &end, 0);
        if (from == value && (at < 0 || at == slot)) return to;
        if (*end != ',') break;
        s = end + 1;
    }
    return value;
}
extern void __real_pokemonCreate(void* pokemon, u32 species, u32 level, u32 trainer);
void __wrap_pokemonCreate(void* pokemon, u32 species, u32 level, u32 trainer)
{
    species &= 0xFFFF; level &= 0xFF;
    u32 to = substitute(getenv("COLO_XD_TEST_SPECIES"), species, -1);
    if (to != species) colo_log("test species: %u made as %u (level %u)\n", species, to, level);
    __real_pokemonCreate(pokemon, to, level, trainer);
    { extern void colo_form_move_give(gptr pokemon); colo_form_move_give((gptr)(uintptr_t)pokemon); }   /* (a Rotom form's own move: host/randomizer.c) */
    { extern void colo_pokemon_size_roll(gptr pokemon); colo_pokemon_size_roll((gptr)(uintptr_t)pokemon); }   /* (host/pokemonsize.c) */
}
extern void __real_pokemonWazaCreate(void* pokemon, u32 slot, u32 move);
void __wrap_pokemonWazaCreate(void* pokemon, u32 slot, u32 move)
{
    slot &= 0xFF; move &= 0xFFFF;
    u32 to = substitute(getenv("COLO_XD_TEST_MOVES"), move, (int)slot);
    if (to != move) colo_log("test moves: %u given as %u (slot %u)\n", move, to, slot);
    __real_pokemonWazaCreate(pokemon, slot, to);
}
