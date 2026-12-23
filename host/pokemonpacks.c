/* Pokemon packs and generations, a port feature: Pokemon and moves the player opts into, and a later generation's battle
 * rules. The launcher writes them all to one file, COLO_POKEMON_PACKS names it, and this is what the game does with it:
 * Pokemon of the player's own packs (mods/pokemon/<pack>/<pokemon>/), Pokemon and moves of a later generation the player
 * imports (the launcher's generation data, made from Pokemon Showdown's), and that generation's rules (host/mechanics.c).
 *
 * The file is big-endian: "CPKM", version 2, its chunk count, 0; then the chunks, each a tag, its size and its bytes
 * (padded to 4). A chunk of a tag the port doesn't know is passed over, so a later launcher can add kinds.
 *   SPEC  Pokemon. u32 count, then each: u16 species, u16 base species, u16 name length, u16 flags (DOLL_FLAG: without a
 *         model of its own it is Substitute's doll, below), its 0x11C-byte row, its
 *         name (UTF-16) padded to 4, then six blobs (u32 size, bytes, padded to 4): model, shiny model, body sprite,
 *         shiny body sprite, faces, and one left empty, each a whole fsys entry as the disc holds one.
 *   MOVE  New moves. u32 count, then each: u16 move, u16 name length, u16 description length, u16 0, its 0x38-byte row of
 *         the move table, its name and its description (UTF-16), padded to 4.
 *   MECH  Battle rules (host/mechanics.c).
 *   ROWS  The game's own Pokemon as a later generation has them, and the Move Deleter's relearner (host/evolutions.c).
 *   CRYS  Pokemon's own cries (host/packcries.c).
 *   ICON  Pokemon's PC box icons, for XD's animated ones (host/xd/packs.c read_icons); Colosseum's box shows the body
 *         sprite.
 *   FORM  The models of a form a Pokemon changes into in battle (Cherrim's Sunshine Form: host/gen4.c). u32 count, then
 *         each: u16 species, u16 form (1), then two blobs as SPEC's: its model and its shiny model.
 *   FFAC  Forms' faces and names (host/packlooks.c).
 *   FBOX  Forms' PC box pictures (host/packlooks.c): their body sprites are added to poke_body as a pack Pokemon's are,
 *         and the box shows a Pokemon's form's (host/gen6_mega.inc colo_pokemon_form_box).
 *   LOOK  The game's own Pokemon with models of their own (the player's Battle Revolution models of them all:
 *         host/packlooks.c).
 *   TYPE  The Fairy type: the game's Pokemon and moves that are Fairy types now (host/types.c).
 *   SPCH  The game's own Pokemon's later base stats and hidden abilities (host/species.c).
 *   SPEX  The game's own Pokemon's later base experience (host/species.c).
 *   MORE  Evolutions and level-up moves past a row's 5 and 20 (host/evolutions.c).
 *   EGGS  Egg Moves by National number for the relearner (host/evolutions.c).
 *   FROW  The forms with rows of their own, which a save keeps as their base species and form (host/formids.c).
 *
 * Each Pokemon is a species of its own: one of the 25 rows of common_rel's species table that retail leaves empty
 * (252-276, the "?" rows the GBA games have between Celebi and Treecko), or a row past retail's 413 (the table moves
 * to a bigger copy, as common_rel publishes it through a pointer and a count). The launcher keeps which row each has,
 * beside the saves, so a saved Pokemon stays what it is. Its row is the launcher's whole row, with these filled in here:
 *   - its name: a message group of its own (MSG_GROUP), added to the game's list of groups, with the new moves' names
 *     and descriptions;
 *   - its model, if it has one: an archive of its own, added to the disc's file table and gsfsys.toc. The model loader
 *     asks colo_pack_model first (patches/series/61-pack-models.patch), so a species past the model table's 417 rows
 *     has one, and a shiny model of its own is shown untinted; without one the game tints the model, as it does most of
 *     its own. Its row's model id is its species (model_id), but for a species inside the model table, whose last
 *     rows (413-416) are the game's own models with no species (Substitute's doll, then Castform's rainy, sunny and
 *     snowy forms, asked for by number in fightOutPokemonCreateSequence): there the id is MODEL_ALIAS + its species, so
 *     a Substitute isn't Turtwig. A Pokemon without a model has its base's model id, so it looks (and is shiny) as that
 *     Pokemon does;
 *   - its body sprites and faces, if it has them: entries added to poke_body.fsys and poke_face.fsys, and rows of the
 *     face table (lbl_80478E74, also published with its count) added in a bigger copy.
 * New moves go after the game's 358 (355-357 are its own: an unnamed one, Shadow Rush and "????"), in a bigger copy of
 * the move table. Tables are put right again whenever common_rel is linked again, from colo_pokemon_packs_sync each
 * frame. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MAGIC = 0x43504B4D /* CPKM */, VERSION = 2, TAG_SPEC = 0x53504543, TAG_MOVE = 0x4D4F5645, TAG_MECH = 0x4D454348, TAG_ROWS = 0x524F5753, TAG_CRYS = 0x43525953,
    TAG_FORM = 0x464F524D, TAG_FFAC = 0x46464143, TAG_FBOX = 0x46424F58, TAG_LOOK = 0x4C4F4F4B, TAG_TYPE = 0x54595045, TAG_SPCH = 0x53504348, TAG_SPEX = 0x53504558, TAG_MORE = 0x4D4F5245, TAG_EGGS = 0x45474753, TAG_FROW = 0x46524F57,
    MAX_PACKED = 2048, FIRST_ID = 252, LAST_ID = 276, RETAIL_SPECIES = 413, EGG = 412,
    SPECIES_SIZE = 0x11C, SP_VOICE = 0x0E, SP_NAME = 0x18, SP_PKX = 0x2C, SP_FACE = 0x10C, FACE_STEP = 8,
    FACE_ROW = 8, FACE_NORMAL = 0x40000000, FACE_SHINY = 0xC0000000u, MOVE_ROW = 0x38, MV_NAME = 0x20, MV_DOC = 0x2C,
    MSG_GROUP = 0x7C5, DOC_GROUP = 0x7CF, MSG_MOVE_NAME = 0x10000, MSG_MOVE_DOC = 0x20000, FIRST_HANDLE = 0xF00,
    A_MODEL = 0, A_MODEL_SHINY, A_BODY, A_BODY_SHINY, A_FACE, A_FACE_SHINY, ASSETS,
    PKX_TYPE = 0xF, RECORD = 0x50, UNOWN = 0xC9,
    MODEL_ROWS = 417 /* the model table's (lbl_80478CD0) */, MODEL_ALIAS = 0x8000,
    /* A later generation's Pokemon without a model of its own (its source not chosen, or not made yet: the launcher's
     * Pokemon models) is Substitute's doll, the model table's row 413, which colo_pack_model leaves to the game's own
     * table as it's no species' (model_id), with the launcher's doll faces and a silent cry */
    DOLL_FLAG = 1, DOLL_MODEL = 413,
    FORM_ALIAS = 0x4000   /* a model id for a form's model: FORM_ALIAS + its look's index (colo_pack_form_model) */
};
#define SPECIES_TABLE 0x80478F94u
#define MODEL_TABLE 0x80370BD0u          /* the model table: {group, resource, -} by model id (lbl_80370BD0) */
#define MODEL_TABLE_COUNT 0x80478CD0u    /* its rows (lbl_80478CD0) */
#define UNOWN_TABLE 0x80374E40u          /* lbl_80374E40: Unown's letters' {group, resource}, lbl_80478CF0 of them */
#define UNOWN_COUNT 0x80478CF0u
#define RARE_TABLE 0x80374F20u           /* lbl_80374F20: the shiny models of their own, {model id, -, group, resource} */
#define RARE_COUNT 0x80478CF8u
#define SPECIES_COUNT 0x80478F90u
#define MOVE_TABLE 0x80478DFCu
#define MOVE_COUNT 0x80478DF8u
#define FACE_TABLE 0x80478E74u
#define FACE_COUNT 0x80478E70u
#define MESSAGES 0x80478B08u
/* resource ids for what is added: a file number of the disc's is at most 0x128B (the id's top half) */
#define MODEL_ID(k) ((0x9000u + (k)) << 16 | 0x1E00u)
#define BODY_ID(k) ((0xA000u + (k)) << 16 | 0x1200u)
#define FACE_ID(k) ((0xB000u + (k)) << 16 | 0x1200u)

typedef struct {
    u16 species, base, name_n, flags;
    const u8* name;               /* UTF-16, big-endian */
    u8 row[SPECIES_SIZE];         /* as the launcher wrote it */
    const u8* asset[ASSETS];
    u32 asset_n[ASSETS];
    u16 handle[4];                /* its model's archives (normal, shiny, then its second form's), or 0 */
    const u8* form[2];            /* its second form's models (normal, shiny), from FORM */
    u32 form_n[2];
    u32 body[2], face[2];         /* the ids of its entries in poke_body and poke_face, or 0 */
    int entry[2]; u8 made[2];     /* its archives' files, and whether each is made yet (open_model) */
} Packed;

/* ai: the game's own move (Colosseum's number, under 355) whose trainer AI the move has, 0 for its row's own */
typedef struct { u16 move, name_n, doc_n, ai; const u8* row; const u8* name; const u8* doc; } NewMove;

static Packed* packed;
static int npacked, loaded;
static u32 looks_added;           /* the game's own Pokemon's models (host/packlooks.c), whose archives gsfsys.toc names too */
static u32 form_faces_added;      /* form faces from FFAC added to poke_face.fsys and FACE_TABLE */
static u32 form_bodies_added;     /* forms' body sprites from FBOX added to poke_body.fsys */
static NewMove* moves;
static u32 nmoves;
static u8* file;
static gptr msg_group;            /* names, in the game's memory */
static gptr doc_group;            /* the new moves' descriptions, in the game's memory */
static int doc_open;              /* doc_group is in the game's list, in its descriptions' font */
static gptr faces, faces_count;   /* the face table's bigger copy, and its count */
static u32 faces_from;            /* the copy's first row of ours: retail's count */
static gptr species_copy, species_count; static u32 species_rows;   /* the species table's bigger copy, if any */
static gptr moves_copy, moves_count; static u32 moves_from;          /* the move table's, if any */

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u8* own_model(u32 species, u32* out_n);
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static void put16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static u32 align(u32 v, u32 a) { return (v + a - 1) & ~(a - 1); }

/* A pack Pokemon's model id (its row's 0x2C), which colo_pack_model knows again: its species, or past MODEL_ALIAS
 * where the species is one of the model table's own rows that has no species (413-416) */
static u32 model_id(u32 species) { return species >= RETAIL_SPECIES && species < MODEL_ROWS ? MODEL_ALIAS + species : species; }

static Packed* pack_of(u32 id)
{
    for (int i = 0; i < npacked; i++) if (packed[i].species == id) return &packed[i];
    return NULL;
}

/* A species of a pack, for the randomizer: its choices stay among the game's own */
int colo_pokemon_packs_species(u32 id) { return pack_of(id) != NULL; }
/* A later generation's Pokemon (not a player's pack): the launcher puts each at its National Pokedex number + 26, from
 * 413 (Turtwig) and below 1100, where packs' own rows past the 25 free ones start (its src/generations.js speciesId) */
int colo_pokemon_packs_generation_species(u32 id) { return id >= RETAIL_SPECIES && id < 1100 && pack_of(id) != NULL; }

static int read_species(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4;
    packed = calloc(count < MAX_PACKED ? count : MAX_PACKED, sizeof *packed);
    for (u32 i = 0; i < count && npacked < MAX_PACKED; i++) {
        Packed* p = &packed[npacked];
        memset(p, 0, sizeof *p);
        if (at + 8 + SPECIES_SIZE > n) return 0;
        p->species = be16(d + at); p->base = be16(d + at + 2); p->name_n = be16(d + at + 4); p->flags = be16(d + at + 6);
        at += 8;
        memcpy(p->row, d + at, SPECIES_SIZE);
        at += SPECIES_SIZE;
        if (p->name_n > 32 || at + p->name_n * 2u > n) return 0;
        p->name = d + at;
        at = align(at + p->name_n * 2u, 4);
        for (int a = 0; a < ASSETS; a++) {
            if (at + 4 > n) return 0;
            u32 size = be32(d + at);
            at += 4;
            if (size > n - at) return 0;
            p->asset[a] = size ? d + at : NULL; p->asset_n[a] = size;
            at = align(at + size, 4);
        }
        int in_gap = p->species >= FIRST_ID && p->species <= LAST_ID, past = p->species >= RETAIL_SPECIES;
        if ((!in_gap && !past) || pack_of(p->species)) {
            colo_log("pokemon packs: species %u can't be a pack's\n", p->species);
            continue;
        }
        npacked++;
    }
    return 1;
}

/* FORM, once the Pokemon are read: each Pokemon's second form's models */
static int read_forms(const u8* d, u32 n) { return colo_pack_forms_read(d, n); }   /* (host/packlooks.c: every form's model) */

static int read_moves(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4;
    moves = calloc(count ? count : 1, sizeof *moves);
    for (u32 i = 0; i < count; i++) {
        NewMove* m = &moves[nmoves];
        if (at + 8 + MOVE_ROW > n) return 0;
        m->move = be16(d + at); m->name_n = be16(d + at + 2); m->doc_n = be16(d + at + 4); m->ai = be16(d + at + 6);
        m->row = d + at + 8;
        at += 8 + MOVE_ROW;
        if (m->name_n > 32 || m->doc_n > 512 || at + (m->name_n + m->doc_n) * 2u > n) return 0;
        m->name = d + at; m->doc = d + at + m->name_n * 2u;
        at = align(at + (m->name_n + m->doc_n) * 2u, 4);
        nmoves++;
    }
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

static int read_file(const char* path)
{
    extern void colo_mechanics_load(const u8* d, u32 n);
    extern void colo_types_load(const u8* d, u32 n);
    extern void colo_species_load(const u8* d, u32 n);
    extern void colo_species_exp_load(const u8* d, u32 n);
    extern void colo_form_rows_load(const u8* d, u32 n);
    extern void colo_eggs_load(const u8* d, u32 n);
    extern void colo_more_load(const u8* d, u32 n);
    extern void colo_evolutions_load(const u8* d, u32 n);
    extern void colo_pack_cries_load(const u8* d, u32 n);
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
        if (at + 8 > (u32)n) goto bad;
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
        if (tag == TAG_CRYS) colo_pack_cries_load(d, size);
        if (tag == TAG_FORM) { forms = d; forms_n = size; }
        if (tag == TAG_FFAC) { ffac = d; ffac_n = size; }
        if (tag == TAG_FBOX) { fbox = d; fbox_n = size; }
        if (tag == TAG_LOOK) { looks = d; looks_n = size; }
        at = align(at + size, 4);
    }
    if (forms && !read_forms(forms, forms_n)) goto bad;
    if (ffac && !colo_pack_form_faces_read(ffac, ffac_n)) colo_log("pokemon packs: the forms' faces are cut short\n");
    if (fbox && !colo_pack_form_boxes_read(fbox, fbox_n)) colo_log("pokemon packs: the forms' box pictures are cut short\n");
    if (looks && !colo_pack_looks_read(looks, looks_n, colo_pokemon_packs_species)) colo_log("pokemon packs: the game's own Pokemon's models are cut short\n");
    return 1;
bad:
    packs_unusable(path, "is cut short");
    npacked = 0; nmoves = 0;
    return 0;
}
/* An archive of one model: the layout of retail's own (pkx_blacky.fsys and the rest) */
static u8* model_archive(u16 handle, u32 id, const u8* pkx, u32 pkx_n, u32 k, u32* out_n)
{
    u32 stored_n = 0;
    u8* stored = colo_lzss_write(pkx, pkx_n, &stored_n);
    if (!stored) return NULL;
    u32 toc = 0xE0, end = align(toc + stored_n, 0x20), n = end + 0x20;
    u8* f = calloc(1, n);
    if (!f) { free(stored); return NULL; }
    memcpy(f, "FSYS", 4); put32(f + 4, 0x102); put32(f + 8, handle); put32(f + 0xC, 1);
    put32(f + 0x10, 0x80000000u); put32(f + 0x14, 3); put32(f + 0x18, 0x40); put32(f + 0x1C, toc); put32(f + 0x20, n);
    put32(f + 0x40, 0x60); put32(f + 0x44, 0x70); put32(f + 0x48, toc);
    put32(f + 0x60, 0x80);
    snprintf((char*)f + 0x70, 0x10, "pack_%u", k);
    u8* r = f + 0x80;
    put32(r, id); put32(r + 4, toc); put32(r + 8, pkx_n); put32(r + 0xC, 0x80000000u); put32(r + 0x14, stored_n);
    put32(r + 0x20, PKX_TYPE); put32(r + 0x24, 0x70);
    put32(r + 0x34, 0x11111111); put32(r + 0x38, 0x11111111); put32(r + 0x3C, 0x11111111);
    memcpy(f + toc, stored, stored_n);
    memcpy(f + n - 4, "FSYS", 4);
    free(stored);
    *out_n = n;
    return f;
}

/* A model of one of the game's own Pokemon, as a pack Pokemon's (host/packlooks.c makes it when the game opens it) */
static u8* look_archive(u16 handle, u32 k, u32 species, const u8* pkx, u32 pkx_n, u32* out_n)
{
    (void)species;
    u32 held_n = 0;
    u8* held = colo_pack_model_hold_tracks(pkx, pkx_n, &held_n);   /* (host/packanims.c) */
    u8* archive = model_archive(handle, MODEL_ID(k), held ? held : pkx, held ? held_n : pkx_n, k, out_n);
    free(held);
    return archive;
}

/* The game is opening a file: a pack Pokemon's model gets its archive now, as the game's own Pokemon's do (host/packlooks.c).
 * Made for every model at the start, a few hundred took a long time and more memory than a phone gives. 1: it was one. */
static const u8 no_model[0x20];
static int open_model(int entry)
{
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 2; s++) {
        Packed* p = &packed[i];
        if (!p->handle[s] || p->entry[s] != entry) continue;
        if (p->made[s]) return 1;
        p->made[s] = 1;
        const u8* pkx = p->asset[A_MODEL + s];
        u32 pkx_n = p->asset_n[A_MODEL + s], n = 0, held_n = 0, k = (u32)(p->handle[s] - FIRST_HANDLE);
        u8* classed = colo_pack_with_size_class(pkx, pkx_n);   /* (its size class by its size: host/packlooks.c) */
        if (classed) pkx = classed;
        u8* held = colo_pack_model_hold_tracks(pkx, pkx_n, &held_n);   /* (host/packanims.c) */
        u8* archive = model_archive(p->handle[s], MODEL_ID(k), held ? held : pkx, held ? held_n : pkx_n, k, &n);
        free(held);
        free(classed);
        if (!archive || !colo_disc_rebuild(entry, archive, n, sizeof no_model, NULL, 0)) {
            free(archive);
            colo_log("pokemon packs: the model of species %u can't be used\n", p->species);
        }
        return 1;
    }
    return 0;
}

void colo_pokemon_packs_init(void)
{
    const char* path = getenv("COLO_POKEMON_PACKS");
    if (loaded || !path || !*path || !strcmp(path, "0")) return;
    loaded = 1;
    if (!read_file(path)) return;
    u32 models = 0, sprites = 0;
    for (int i = 0; i < npacked; i++) {
        Packed* p = &packed[i];
        for (int s = 0; s < 2; s++) {   /* its models (its forms' are host/packlooks.c's) */
            const u8* pkx = p->asset[A_MODEL + s];
            if (!pkx) continue;
            u16 handle = (u16)(FIRST_HANDLE + models);
            char name[32];
            snprintf(name, sizeof name, "pkx_pack_%u.fsys", models);
            p->entry[s] = colo_disc_add_file(name, no_model, sizeof no_model);
            if (p->entry[s] >= 0) p->handle[s] = handle;
            else colo_log("pokemon packs: no room for the model of species %u\n", p->species);
            models++;
        }
        for (int s = 0; s < 2; s++) {
            if (p->asset[A_BODY + s]) p->body[s] = BODY_ID(sprites + s);
            if (p->asset[A_FACE + s]) p->face[s] = FACE_ID(sprites + s);
        }
        sprites += 2;
    }
    int nff = colo_pack_form_faces_count();
    for (int i = 0; i < nff; i++) {
        if (colo_pack_form_face_data(i, NULL, NULL, NULL)) {
            colo_pack_form_face_set_id(i, FACE_ID(sprites++));
            form_faces_added++;
        }
    }
    int nfb = colo_pack_form_boxes_count();
    for (int i = 0; i < nfb; i++) {   /* (a shiny one without a sprite of its own shows the normal one) */
        const u8* normal = colo_pack_form_box_body(i, 0, NULL, NULL, NULL);
        if (!normal) continue;
        colo_pack_form_box_set_id(i, 0, BODY_ID(sprites++));
        form_bodies_added++;
        if (colo_pack_form_box_body(i, 1, NULL, NULL, NULL) == normal) colo_pack_form_box_set_id(i, 1, colo_pack_form_box_get_id(i, 0));
        else { colo_pack_form_box_set_id(i, 1, BODY_ID(sprites++)); form_bodies_added++; }
    }
    colo_log("pokemon packs: %d Pokemon, %u models\n", npacked, models);
    colo_pack_looks_own_reader(own_model);
    looks_added = colo_pack_looks_add(models, FIRST_HANDLE, look_archive);
}

/* ---- the disc's files: gsfsys.toc names the model archives, and the sprite archives get their entries ---- */

/* gsfsys.toc: +8 its count of archives, +0x10 where its table of {handle, name} is. A copy of the table, with ours at its
 * end (handles stay in order, as retail's are), goes past the end of the file. */
static void extend_toc(int entry)
{
    u32 off, n; int dir;
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x20) return;
    u8* f = malloc(n);
    if (!f || colo_disc_read(f, off, n) != (s64)n) { free(f); return; }
    u32 count = be32(f + 8), table = be32(f + 0x10), added = 0;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 4; s++) added += packed[i].handle[s] != 0;
    u32 looked = 0;
    while (colo_pack_looks_handle(looked)) looked++;
    added += looked;
    if (!added || table > n || count > (n - table) / 8) { free(f); return; }
    /* the game reads the file in whole 32-byte blocks: it ends on one */
    u32 at = align(n, 0x20), names = at + (count + added) * 8, tail_n = align(names + added * 32, 0x20) - n;
    u8* tail = calloc(1, tail_n);
    u8* head = malloc(0x20);
    memcpy(head, f, 0x20);
    memcpy(tail + (at - n), f + table, count * 8);
    u32 row = at + count * 8, name = names;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 4; s++) {
        u16 h = packed[i].handle[s];
        if (!h) continue;
        put32(tail + (row - n), h); put32(tail + (row - n) + 4, name);
        snprintf((char*)tail + (name - n), 32, "pkx_pack_%u", h - FIRST_HANDLE);
        row += 8; name += 32;
    }
    for (u32 k = 0; k < looked; k++) {   /* the game's own Pokemon's (handles after the packs', in order) */
        u16 h = colo_pack_looks_handle(k);
        put32(tail + (row - n), h); put32(tail + (row - n) + 4, name);
        snprintf((char*)tail + (name - n), 32, "pkx_pack_%u", h - FIRST_HANDLE);
        row += 8; name += 32;
    }
    put32(head + 8, count + added); put32(head + 0x10, at);
    if (colo_disc_overlay(entry, head, 0x20, tail, tail_n)) colo_log("pokemon packs: gsfsys.toc: %u archives added\n", added);
    else { free(head); free(tail); }
    free(f);
}

/* An archive with more entries: a bigger table of contents (retail's, then a longer list, the new records and their names),
 * the disc's entries after it, moved along by as much, then the new ones and the trailer again. */
static void extend_archive(int entry, int sprite)
{
    u32 off, n; int dir;
    u8 h[0x40];
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x40 || colo_disc_read(h, off, 0x40) != 0x40 || memcmp(h, "FSYS", 4)) return;
    u32 toc_n = be32(h + 0x1C), count = be32(h + 0xC), added = 0;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 2; s++) added += sprite == A_BODY ? packed[i].body[s] != 0 : packed[i].face[s] != 0;
    if (sprite == A_FACE) added += form_faces_added;
    if (sprite == A_BODY) added += form_bodies_added;
    if (!added || toc_n < 0x60 || toc_n > n || toc_n % 0x20) return;
    u8* toc = malloc(toc_n);
    if (!toc || colo_disc_read(toc, off, toc_n) != (s64)toc_n) { free(toc); return; }
    u32 table = be32(toc + 0x18), list = table + 4 <= toc_n ? be32(toc + table) : toc_n;
    if (list + count * 4 > toc_n || !count) { free(toc); return; }
    u32 first = be32(toc + list);
    if (first + RECORD > toc_n) { free(toc); return; }
    u32 new_list = align(toc_n, 0x10), records = align(new_list + (count + added) * 4, 0x10), names = records + added * RECORD;
    u32 toc2 = align(names + added * 16, 0x20), delta = toc2 - toc_n;
    u8* head = calloc(1, toc2);
    memcpy(head, toc, toc_n);
    memcpy(head + new_list, toc + list, count * 4);
    for (u32 k = 0; k < count; k++) {   /* every entry of the disc's is further along now */
        u32 r = be32(toc + list + k * 4);
        if (r + 8 <= toc_n) put32(head + r + 4, be32(toc + r + 4) + delta);
    }
    /* the new entries' data, compressed as the game's are, after the disc's trailer */
    u8* tail = NULL;
    u32 tail_n = 0, at = n + delta, k = 0;
    for (int i = 0; i < npacked; i++) for (int s = 0; s < 2; s++) {
        Packed* p = &packed[i];
        u32 id = sprite == A_BODY ? p->body[s] : p->face[s];
        if (!id) continue;
        const u8* data = p->asset[sprite + s];
        u32 raw_n = p->asset_n[sprite + s], stored_n = 0;
        u8* stored = colo_lzss_write(data, raw_n, &stored_n);
        if (!stored) continue;
        u32 place = align(tail_n, 0x20);
        tail = realloc(tail, place + stored_n);
        memset(tail + tail_n, 0, place - tail_n);
        memcpy(tail + place, stored, stored_n);
        tail_n = place + stored_n;
        free(stored);
        u8* r = head + records + k * RECORD;
        memcpy(r, toc + first, RECORD);
        put32(r, id); put32(r + 4, at + place); put32(r + 8, raw_n); put32(r + 0xC, be32(toc + first + 0xC) | 0x80000000u);
        put32(r + 0x14, stored_n); put32(r + 0x24, names + k * 16);
        snprintf((char*)head + names + k * 16, 16, "%s%u_%u", sprite == A_BODY ? "body" : "face", p->species, s);
        put32(head + new_list + (count + k) * 4, records + k * RECORD);
        k++;
    }
    if (sprite == A_FACE && form_faces_added) {
        int nff = colo_pack_form_faces_count();
        for (int i = 0; i < nff; i++) {
            u32 id = colo_pack_form_face_get_id(i), raw_n = 0, stored_n = 0;
            u16 sp = 0, fm = 0;
            const u8* data = id ? colo_pack_form_face_data(i, &raw_n, &sp, &fm) : NULL;
            if (!data || !raw_n) continue;
            u8* stored = colo_lzss_write(data, raw_n, &stored_n);
            if (!stored) continue;
            u32 place = align(tail_n, 0x20);
            tail = realloc(tail, place + stored_n);
            memset(tail + tail_n, 0, place - tail_n);
            memcpy(tail + place, stored, stored_n);
            tail_n = place + stored_n;
            free(stored);
            u8* r = head + records + k * RECORD;
            memcpy(r, toc + first, RECORD);
            put32(r, id); put32(r + 4, at + place); put32(r + 8, raw_n); put32(r + 0xC, be32(toc + first + 0xC) | 0x80000000u);
            put32(r + 0x14, stored_n); put32(r + 0x24, names + k * 16);
            snprintf((char*)head + names + k * 16, 16, "ff%u_%x", sp, fm);
            put32(head + new_list + (count + k) * 4, records + k * RECORD);
            k++;
        }
    }
    if (sprite == A_BODY && form_bodies_added) {   /* the forms' body sprites (FBOX) */
        int nfb = colo_pack_form_boxes_count();
        for (int i = 0; i < nfb; i++) for (int s = 0; s < 2; s++) {
            u32 id = colo_pack_form_box_get_id(i, s), raw_n = 0, stored_n = 0;
            u16 sp = 0, fm = 0;
            if (!id || (s && id == colo_pack_form_box_get_id(i, 0))) continue;
            const u8* data = colo_pack_form_box_body(i, s, &raw_n, &sp, &fm);
            if (!data || !raw_n) continue;
            u8* stored = colo_lzss_write(data, raw_n, &stored_n);
            if (!stored) continue;
            u32 place = align(tail_n, 0x20);
            tail = realloc(tail, place + stored_n);
            memset(tail + tail_n, 0, place - tail_n);
            memcpy(tail + place, stored, stored_n);
            tail_n = place + stored_n;
            free(stored);
            u8* r = head + records + k * RECORD;
            memcpy(r, toc + first, RECORD);
            put32(r, id); put32(r + 4, at + place); put32(r + 8, raw_n); put32(r + 0xC, be32(toc + first + 0xC) | 0x80000000u);
            put32(r + 0x14, stored_n); put32(r + 0x24, names + k * 16);
            snprintf((char*)head + names + k * 16, 16, "fb%u_%x_%d", sp, fm, s);
            put32(head + new_list + (count + k) * 4, records + k * RECORD);
            k++;
        }
    }
    if (!k) { free(head); free(tail); free(toc); return; }
    u32 pad = align(tail_n, 0x20);
    tail = realloc(tail, pad + 0x20);
    memset(tail + tail_n, 0, pad + 0x20 - tail_n);
    memcpy(tail + pad + 0x1C, "FSYS", 4);
    tail_n = pad + 0x20;
    put32(head + 0xC, count + k); put32(head + 0x1C, toc2); put32(head + 0x20, n + delta + tail_n);
    put32(head + table, new_list);
    if (table + 12 <= toc_n && be32(toc + table + 8) == toc_n) put32(head + table + 8, toc2);
    if (colo_disc_rebuild(entry, head, toc2, toc_n, tail, tail_n)) colo_log("pokemon packs: %s: %u entries added\n", colo_fst_name(entry), k);
    else { free(head); free(tail); }
    free(toc);
}

/* The game is opening a file: the ones that get our entries are made ready first */
void colo_pokemon_packs_open(int entry)
{
    static int toc = -2, body = -2, face = -2;
    if ((!npacked && !looks_added && !form_faces_added && !form_bodies_added) || entry < 0) return;
    if (toc == -2) {
        u32 off, n;
        toc = colo_fst_find("/gsfsys.toc", &off, &n); body = colo_fst_find("/poke_body.fsys", &off, &n); face = colo_fst_find("/poke_face.fsys", &off, &n);
    }
    if (entry == toc) { toc = -1; extend_toc(entry); }
    else if (entry == body) { body = -1; extend_archive(entry, A_BODY); }
    else if (entry == face) { face = -1; extend_archive(entry, A_FACE); }
    else if (!open_model(entry) && looks_added) colo_pack_looks_open(entry);
}

/* ---- the game's tables ---- */

/* Names and descriptions as two message groups (a group has one font, and the game draws its move descriptions in a
 * font of their own, whose lines are closer together than the names' font's): the 0x10-byte header, {key, offset} by
 * key, then the text. MSG_GROUP has the Pokemon, keys 1.., and new moves' names MSG_MOVE_NAME..; DOC_GROUP the new
 * moves' descriptions MSG_MOVE_DOC.. */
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
        for (u32 c_ = 0; c_ < (n); c_++) wr16(at + text + c_ * 2, be16((units) + c_ * 2)); text += (bytes); } while (0)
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

/* The new moves' descriptions broken into lines that fit the game's windows (host/movedocs.c), once the game's own
 * descriptions and their font are there to measure them by */
static void fit_docs(void)
{
    static int done;
    if (done || !nmoves || !doc_open || !moves_copy) return;
    const u8** docs = malloc(nmoves * sizeof *docs);
    u16* doc_n = malloc(nmoves * sizeof *doc_n);
    u16* ids = malloc(nmoves * sizeof *ids);
    for (u32 i = 0; i < nmoves; i++) { docs[i] = moves[i].doc; doc_n[i] = moves[i].doc_n; ids[i] = moves[i].move; }
    done = colo_move_docs_fit(moves_copy, moves_from, MOVE_ROW, MV_DOC, DOC_GROUP, MSG_MOVE_DOC, nmoves, docs, doc_n, ids);
    free(docs); free(doc_n); free(ids);
}

/* The groups go at the end of the game's list, once there is one (GSmsgOpen): the names in the font of the group the
 * species' names are in, the descriptions (once the game's own are there) in the font of the group Pound's is in */
static void sync_names(void)
{
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 8)) return;
    u32 font_key = rd32(rd32(SPECIES_TABLE) + 1 * SPECIES_SIZE + SP_NAME);   /* Bulbasaur's name */
    colo_msg_group_join(rd32(system + 8), msg_group, font_key, 0);
    u32 doc = doc_group && moves_copy ? rd32(moves_copy + 1 * MOVE_ROW + MV_DOC) : 0;
    if (doc && !doc_open) doc_open = colo_msg_group_join(rd32(system + 8), doc_group, doc, 1);
}

/* A table common_rel publishes through a pointer and a pointer to its count, copied to a bigger one when it isn't ours:
 * retail's rows, then room for `extra`. Returns retail's count, or 0 when there is nothing to do. */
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

/* The face table, copied with our rows after retail's: a face's normal row, then its shiny one. A face's texture holds two
 * 42x42 faces, normal above shiny, and the shiny row's flag has the game show the lower one, as retail's rows do. */
static void sync_faces(void)
{
    gptr table = rd32(FACE_TABLE), count_p = rd32(FACE_COUNT);
    if (!table || !count_p) return;
    u32 count = faces ? faces_from : rd32(count_p);
    if (!grow(FACE_TABLE, FACE_COUNT, FACE_ROW, count + (u32)npacked * 2u + form_faces_added * 2u, &faces, &faces_count, &faces_from)) return;
    for (int i = 0; i < npacked; i++) {
        gptr row = faces + (faces_from + i * 2) * FACE_ROW;
        wr32(row, FACE_NORMAL); wr32(row + 4, packed[i].face[0]);
        wr32(row + 8, FACE_SHINY); wr32(row + 12, packed[i].face[0]);
    }
    u32 at = faces_from + (u32)npacked * 2u;
    int nff = colo_pack_form_faces_count();
    for (int i = 0; i < nff; i++) {
        u32 fid = colo_pack_form_face_get_id(i);
        if (!fid) continue;
        gptr row = faces + at * FACE_ROW;
        wr32(row, FACE_NORMAL); wr32(row + 4, fid);
        wr32(row + 8, FACE_SHINY); wr32(row + 12, fid);
        colo_pack_form_face_set_row(i, (u16)at);
        at += 2;
    }
}

/* The species table, copied when a Pokemon's row is past retail's (the egg, 412, stays the last of those) */
static void sync_species_table(void)
{
    u32 highest = 0;
    for (int i = 0; i < npacked; i++) if (packed[i].species > highest) highest = packed[i].species;
    if (highest < RETAIL_SPECIES) return;
    species_rows = highest + 1;
    u32 from = 0;
    if (grow(SPECIES_TABLE, SPECIES_COUNT, SPECIES_SIZE, species_rows, &species_copy, &species_count, &from))
        colo_log("pokemon packs: the species table has %u rows\n", species_rows);
}

/* The move table, copied with the new moves after retail's 358 */
/* Whether the expansion file brings this move (the game's number): host/types.c leaves a saved Pokemon's move it brings
 * alone, even before the move table has room for it */
int colo_packs_brings_move(u32 move)
{
    for (u32 i = 0; i < nmoves; i++) if (moves[i].move == (move & 0xFFFF)) return 1;
    return 0;
}

/* A move's row of functions (lbl_8035C430's 0x14 bytes, by its row's +0x1C: its trainer AI's value, hit and damage, then
 * its animation's wzx type and variation), which the game's accessors ask for (series 86): retail's 358, or once the
 * expansion file's moves are in, a copy of them with a row for each new move that has an AI move */
enum { FUNC_ROW = 0x14, FUNC_WZX = 0x0C };
#define FUNC_TABLE 0x8035C430u   /* lbl_8035C430 */
#define FUNC_COUNT 0x80478B50u   /* lbl_80478B50: 358 */
static u8* func_rows;
static u32 func_count;
u8* colo_waza_func_row(u32 idx)
{
    if (func_rows) return idx < func_count ? func_rows + idx * FUNC_ROW : NULL;
    return idx < rd32(FUNC_COUNT) ? (u8*)G(FUNC_TABLE) + idx * FUNC_ROW : NULL;
}

static void sync_move_table(void)
{
    if (!nmoves) return;
    u32 highest = 0;
    for (u32 i = 0; i < nmoves; i++) if (moves[i].move > highest) highest = moves[i].move;
    gptr table = rd32(MOVE_TABLE), count_p = rd32(MOVE_COUNT);
    if (!table || !count_p) return;
    if (!grow(MOVE_TABLE, MOVE_COUNT, MOVE_ROW, highest + 1, &moves_copy, &moves_count, &moves_from)) return;
    u32 retail = rd32(FUNC_COUNT), funcs = retail;
    /* (in game memory, as the game's pointers are; one copy however often the table is synced) */
    static gptr room; static u32 room_rows;
    const u8* had = func_rows ? func_rows : (const u8*)G(FUNC_TABLE);
    if (room_rows < retail + nmoves) { room = colo_low_alloc((retail + nmoves) * FUNC_ROW); room_rows = room ? retail + nmoves : 0; }
    if (!room) return;
    u8* rows = G(room);
    if (rows != had) memcpy(rows, had, retail * FUNC_ROW);
    for (u32 i = 0; i < nmoves; i++) {
        if (moves[i].move < moves_from) continue;   /* the game's own */
        gptr row = moves_copy + moves[i].move * MOVE_ROW;
        memcpy(G(row), moves[i].row, MOVE_ROW);
        /* its functions' row: the AI's from its AI move and the animation's from the move it plays as (+0x1C as it comes) */
        u32 look = rd16(row + 0x1C), ai = moves[i].ai && moves[i].ai < 355 ? rd16(moves_copy + moves[i].ai * MOVE_ROW + 0x1C) : 0;
        if (ai && ai < retail && look < retail && funcs < retail + nmoves) {
            u8* r = rows + funcs * FUNC_ROW;
            memcpy(r, rows + ai * FUNC_ROW, FUNC_ROW);
            memcpy(r + FUNC_WZX, rows + look * FUNC_ROW + FUNC_WZX, FUNC_ROW - FUNC_WZX);
            wr16(row + 0x1C, (u16)funcs++);
        }
        wr32(row + MV_NAME, (u32)MSG_GROUP << 20 | (MSG_MOVE_NAME + i));
        wr32(row + MV_DOC, (u32)DOC_GROUP << 20 | (MSG_MOVE_DOC + i));
    }
    func_rows = rows; func_count = funcs;
    colo_log("pokemon packs: the move table has %u moves (%u with an AI of their own)\n", highest + 1, funcs - retail);
}

/* A species' row as the game should have it: the launcher's, with its name, model, sprites and cry */
static void make_row(Packed* p, int index, u8* row)
{
    extern u16 colo_pack_cry_voice_of(u32 species, u16 base_voice);
    memcpy(row, p->row, SPECIES_SIZE);
    put32(row + SP_NAME, (u32)MSG_GROUP << 20 | (u32)(index + 1));
    u16 voice = colo_pack_cry_voice_of(p->species, be16(p->row + SP_VOICE));
    if (voice) put16(row + SP_VOICE, voice);
    if (p->handle[0]) put32(row + SP_PKX, model_id(p->species));
    else if (p->flags & DOLL_FLAG) put32(row + SP_PKX, DOLL_MODEL);
    for (int s = 0; s < 2; s++) {
        u8* face = row + SP_FACE + s * FACE_STEP;
        if (p->face[0] && faces) put16(face + 2, (u16)(faces_from + index * 2 + s));
        if (p->body[s]) put32(face + 4, p->body[s]);
        else if (s && p->body[0]) put32(face + 4, p->body[0]);   /* a shiny body sprite of its own, or the normal one */
    }
}

/* The voice a species' row has from the launcher: its base's, for host/packcries.c */
static u16 launcher_voice(u32 species)
{
    Packed* p = pack_of(species);
    if (p) return be16(p->row + SP_VOICE);
    /* A Mega form of a disc species has no pack row. Its base voice is on the disc. */
    gptr table = rd32(SPECIES_TABLE), count = rd32(SPECIES_COUNT);
    return table && count && species < rd32(count) ? rd16(table + species * SPECIES_SIZE + SP_VOICE) : 0;
}

void colo_pokemon_packs_sync(void)
{
    extern void colo_pack_cries_sync(u16 (*voice_of)(u32 species));
    extern void colo_mechanics_sync(void);
    extern void colo_evolutions_sync(void);
    sync_move_table();
    colo_mechanics_sync();
    colo_evolutions_sync();
    if (!npacked && !nmoves && !form_faces_added && !looks_added) return;
    gptr species = rd32(SPECIES_TABLE);
    if (!species) return;
    if (npacked || nmoves) {
        if (!msg_group) make_names();
        sync_names();
        fit_docs();
    }
    colo_pack_cries_sync(launcher_voice);
    if (!npacked) {
        if (form_faces_added) sync_faces();
        return;
    }
    sync_species_table();
    species = rd32(SPECIES_TABLE);
    sync_faces();
    for (int i = 0; i < npacked; i++) {
        Packed* p = &packed[i];
        u8 row[SPECIES_SIZE];
        make_row(p, i, row);
        if (memcmp(G(species + p->species * SPECIES_SIZE), row, SPECIES_SIZE)) memcpy(G(species + p->species * SPECIES_SIZE), row, SPECIES_SIZE);
    }
}

/* The model id of a Pokemon's form (host/packlooks.c: its form number in the 3DS games, FORM_FEMALE for a female model),
 * for host/gen4.c and host/gen6_mega.inc, or 0 where the launcher made no model of it */
u32 colo_pack_form_model(u32 species, u32 form)
{
    u32 k = looks_added ? colo_pack_looks_form(species, form) : 0;
    return k && k - 1 < MODEL_ALIAS - FORM_ALIAS ? FORM_ALIAS + k - 1 : 0;
}
u16 colo_pack_form_face(u32 species, u32 form, int shiny)
{
    return form_faces_added ? colo_pack_form_face_find(species & 0xFFFF, form, shiny) : 0;
}
gptr colo_pack_form_name(u32 species, u32 form)
{
    return colo_pack_form_name_find(species & 0xFFFF, form);
}
/* A form's PC box picture: the id of its body sprite in poke_body (FBOX), or 0 */
u32 colo_pack_form_box(u32 species, u32 form, int shiny)
{
    return form_bodies_added ? colo_pack_form_box_find(species & 0xFFFF, form, shiny) : 0;
}

/* The model id a species' row has (the game's own Pokemon's, for host/packlooks.c) */
static u32 own_model_id(u32 species);
u32 colo_pack_species_model(u32 species) { return own_model_id(species); }   /* (the battle lab's model tour: host/online.c) */
static u32 own_model_id(u32 species)
{
    gptr table = rd32(SPECIES_TABLE), count = rd32(SPECIES_COUNT);
    if (!table || !count || species >= rd32(count)) return 0;
    return rd32(table + species * SPECIES_SIZE + SP_PKX);
}

/* An archive's entry, unpacked, by the archive's handle and the entry's resource id: the file gsfsys.toc names for the
 * handle (8-byte rows: {handle, name}; the file is the name + ".fsys"), which is LZSS or plain. A Battle Revolution
 * model's archive is made first (host/packlooks.c). The caller's to free, or NULL. */
static u8* archive_entry(u32 group, u32 resource, u32* out_n)
{
    u32 off, n;
    int toc = colo_fst_find("/gsfsys.toc", &off, &n);
    if (!group || !resource || toc < 0) return NULL;
    colo_pokemon_packs_open(toc);   /* (with the packs' archives in it) */
    toc = colo_fst_find("/gsfsys.toc", &off, &n);
    if (toc < 0 || n < 0x20) return NULL;
    u8* t = malloc(n);
    if (!t || colo_disc_read(t, off, n) != (s64)n) { free(t); return NULL; }
    u32 count = be32(t + 8), table = be32(t + 0x10);
    char path[64] = { 0 };
    for (u32 i = 0; table < n && i < (n - table) / 8 && i < count; i++) {
        u32 name = be32(t + table + i * 8 + 4);
        if (be32(t + table + i * 8) != group || name >= n) continue;
        snprintf(path, sizeof path, "/%.*s.fsys", (int)strnlen((const char*)t + name, n - name), (const char*)t + name);
        break;
    }
    free(t);
    int e = path[0] ? colo_fst_find(path, &off, &n) : -1, dir;
    if (e < 0) return NULL;
    colo_pokemon_packs_open(e);
    if (!colo_fst_entry(e, &off, &n, &dir) || dir || n < 0x60) return NULL;
    u8* f = malloc(n);
    u8* pkx = NULL;
    if (f && colo_disc_read(f, off, n) == (s64)n && !memcmp(f, "FSYS", 4)) {
        u32 entries = be32(f + 0xC), list = be32(f + 0x18) <= n - 4 ? be32(f + be32(f + 0x18)) : n;
        for (u32 k = 0; list <= n && k < entries && k < (n - list) / 4 && !pkx; k++) {
            u32 r = be32(f + list + k * 4);
            if (r > n - 0x28 || be32(f + r) != resource) continue;
            u32 at = be32(f + r + 4), size = be32(f + r + 8), stored = be32(f + r + 0x14);
            if (be32(f + r + 0xC) & 0x80000000u) pkx = at <= n && stored <= n - at ? colo_lzss_read(f + at, stored, out_n) : NULL;
            else if (at <= n && size <= n - at && (pkx = malloc(size))) { memcpy(pkx, f + at, size); *out_n = size; }
            break;
        }
    }
    free(f);
    return pkx;
}

/* The game's own model of a species, never a pack's or a Battle Revolution model, as the model loader (fn_801DE190)
 * finds it: its row's model id, the model table's {group, resource, -} (lbl_80370BD0, lbl_80478CD0 rows). host/packlooks.c
 * reads its size class and idle box. The caller's to free, or NULL. */
static u8* own_model(u32 species, u32* out_n)
{
    u32 id = own_model_id(species) & 0xFFFF;
    if (!id || id >= rd32(MODEL_TABLE_COUNT) || id == UNOWN /* by letter */) return NULL;
    return archive_entry(rd32(MODEL_TABLE + id * 12), rd32(MODEL_TABLE + id * 12 + 4), out_n);
}

/* The battle model (a pkx) the game would load for a model id (a species row's, or a form's: host/pokemonlook.c), as
 * the model loader picks it: a pack's or a Battle Revolution model first (colo_pack_model), Unown's by its letter (rnd:
 * the personality), a shiny one's own (*own_shiny: shown as it is). The caller's to free, or NULL. */
u8* colo_battle_pkx(u32 id, int rare, u32 rnd, int* own_shiny, u32* out_n)
{
    extern u8 pokemonGetAnnonKatati(u32 rnd);
    extern u32 colo_pack_model(u32 index, u32 variant, gptr group, gptr resource);
    static gptr scratch;
    u32 group = 0, resource = 0;
    *own_shiny = 0;
    if (!scratch) scratch = colo_low_alloc(16);
    u32 pack = colo_pack_model(id, (u32)rare, scratch, scratch + 4);
    if (pack) { group = rd32(scratch); resource = rd32(scratch + 4); *own_shiny = pack == 2; }
    else if (id && id < rd32(MODEL_TABLE_COUNT)) {
        if (id == UNOWN && rd32(UNOWN_COUNT)) {
            gptr at = UNOWN_TABLE + (pokemonGetAnnonKatati(rnd) % rd32(UNOWN_COUNT)) * 8;
            group = rd32(at); resource = rd32(at + 4);
        } else { group = rd32(MODEL_TABLE + id * 12); resource = rd32(MODEL_TABLE + id * 12 + 4); }
        for (u32 i = 0; rare && i < rd32(RARE_COUNT); i++) {
            gptr r = RARE_TABLE + i * 12;
            if (rd16(r) == id && rd32(r + 4) && rd32(r + 8)) { group = rd32(r + 4); resource = rd32(r + 8); *own_shiny = 1; break; }
        }
    }
    return archive_entry(group, resource, out_n);
}

/* The model loader (fn_801DE190) asks first (patches/series/61-pack-models.patch): a pack Pokemon's own model, its group
 * and resource written to the loader's own variables. 0: not one of ours; 1: its model (shiny or not, as the game tints
 * it); 2: its shiny model of its own, untinted. */
u32 colo_pack_model(u32 index, u32 variant, gptr group, gptr resource)
{
    static int test_shiny = -1;   /* test aid: COLO_POKEMON_PACKS_SHINY=1 shows every pack Pokemon's model as a shiny one's */
    if (test_shiny < 0) test_shiny = getenv("COLO_POKEMON_PACKS_SHINY") && !strcmp(getenv("COLO_POKEMON_PACKS_SHINY"), "1");
    u32 id = index & 0xFFFF, form = id >= FORM_ALIAS && id < MODEL_ALIAS;
    if (form) {   /* a form's model (host/packlooks.c) */
        int own_shiny = 0;
        u16 h = colo_pack_looks_form_handle(id - FORM_ALIAS, (variant & 0xFF) || test_shiny, &own_shiny);
        if (!h) return 0;
        wr32(group, h); wr32(resource, MODEL_ID(h - FIRST_HANDLE));
        return own_shiny ? 2 : 1;
    }
    u32 species = id >= MODEL_ALIAS ? id - MODEL_ALIAS : id;
    if (model_id(species) != id) return 0;   /* the game's own model of that number: Substitute's, Castform's forms */
    Packed* p = pack_of(species);
    if (!p && !form && looks_added) {   /* one of the game's own Pokemon, with a model of its own (host/packlooks.c) */
        int own_shiny = 0;
        u16 h = colo_pack_looks_model(id, (variant & 0xFF) || test_shiny, own_model_id, &own_shiny);
        if (!h) return 0;
        wr32(group, h); wr32(resource, MODEL_ID(h - FIRST_HANDLE));
        return own_shiny ? 2 : 1;
    }
    if (!p || !p->handle[form * 2]) return 0;
    int shiny = ((variant & 0xFF) || test_shiny) && p->handle[form * 2 + 1];
    u16 h = p->handle[form * 2 + shiny];
    wr32(group, h); wr32(resource, MODEL_ID(h - FIRST_HANDLE));
    return shiny ? 2 : 1;
}
