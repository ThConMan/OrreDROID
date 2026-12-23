/* The game's own Pokemon with models of the player's own (the launcher's Battle Revolution models, when the player has
 * them replace every model: Bulbasaur to Deoxys as well as the later generations' Pokemon), for both games. Colosseum's
 * host/pokemonpacks.c and XD's host/xd/packs.c read the launcher's file; its LOOK chunk is this file's:
 *   LOOK  u32 count, then each: u16 species (Colosseum's number: 1-251, 277-411), u16 0, then two blobs as SPEC's (u32
 *         size, bytes, padded to 4): its model and its shiny model (Colosseum .pkx, as a pack's).
 * Each model is an archive of its own, as a pack Pokemon's is (pkx_pack_N.fsys, handles from 0xF00 after the packs'),
 * named in the gsfsys.toc the two files extend. There can be hundreds, so an archive is made only when the game first
 * opens it (colo_pack_looks_open, from DVDFastOpen before it reads the file's size): until then the disc has an empty
 * file of that name. The model loader asks colo_pack_model first (patches/series/61-pack-models.patch, series-xd/60),
 * which asks colo_pack_looks_model for a model id that isn't a pack's: a species of the game's own whose row has that
 * model id. Its shiny model is shown untinted, as retail's separate shiny models are; without one the game tints the
 * Battle Revolution model, as it does its own. The model table's rows with no species (Substitute's doll, Castform's
 * forms, XD's Shadow Lugia) stay the game's.
 *
 * The forms' models (FORM: host/pokemonpacks.c's layout, u16 species, u16 form, two blobs) are looks too, of any species
 * (the game's own or a pack's: Colosseum's numbers), each keyed by its form: the 3DS games' form number (Mega Evolutions,
 * Primal Reversion, battle forms, cosmetic forms), with FORM_FEMALE for a female model. The game asks for one by its
 * species and form (colo_pack_looks_form, for host/gen4.c and host/gen6_mega.inc), whose model id is the packs files'
 * FORM_ALIAS + its index. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif

enum { FIRST_SPECIES = 1, LAST_SPECIES = 411, FIRST_GAP = 252, LAST_GAP = 276, PLACEHOLDER = 0x20, MAX_LOOKS = 4096 };

typedef struct {
    u16 species;
    u16 form;          /* 0: the species' own model (LOOK); else a form's (FORM): its form number, FORM_FEMALE for a female model */
    const u8* model[2];
    u32 model_n[2];
    u16 handle[2];     /* its archives' (normal, shiny), or 0 */
    int entry[2];      /* their files' entries in the file table, or -1 */
    u8 made[2];        /* its archive is made: the file is the archive now */
    u8 fitted;         /* the game's own model of the species was read (own_fit): size and fit below */
    s32 size;          /* its size class, the one the archives' pkx take (or LOOK_SIZE_KEEP) */
    f32 own_m, own_floor, look_m, look_floor;   /* idle boxes (own_fit): biggest of width and height, and lowest point */
} Look;

static Look* looks;
static int nlooks;
static PackLookArchive make_archive;
static PackLookOwnModel own_model;
static u16 first_handle;
static u8 placeholder[PLACEHOLDER];

/* The launcher's file of Pokemon (COLO_POKEMON_PACKS), up to a gigabyte with every model there is. The system reads the
 * pages the game looks at and can let them go again, so it takes next to no memory of ours; Windows gets it read whole. */
u8* colo_packs_file(void* f, size_t n)
{
#ifdef _WIN32
    u8* p = malloc(n);
    if (p && fread(p, 1, n, f) == n) return p;
    free(p);
    return NULL;
#else
    void* p = mmap(NULL, n, PROT_READ, MAP_PRIVATE, fileno(f), 0);
    return p == MAP_FAILED ? NULL : p;
#endif
}

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }

/* A Colosseum .pkx whose parts are where its header says (as host/xd/packs.c's xd_pkx reads it), so its archive can be
 * made when it's opened: a model the game would only find broken then is left out now */
static int pkx_ok(const u8* c, u32 n)
{
    if (n < 0x40 + 20) return 0;
    u32 dat = be32(c), gpt = be32(c + 4), count = be32(c + 8);
    if (!dat || count > 64 || dat > n || gpt > n) return 0;
    u64 meta = 0x40 + (((u64)dat + 31) & ~31ull) + (((u64)gpt + 31) & ~31ull);
    return meta + (u64)count * 0xD0 <= n;
}


static int room(void)
{
    if (!looks) looks = calloc(MAX_LOOKS, sizeof *looks);
    return looks != NULL;
}
static Look* form_of(u32 species, u32 form)
{
    for (int i = 0; i < nlooks; i++) if (looks[i].species == species && looks[i].form == form) return &looks[i];
    return NULL;
}

/* FORM: each form's models (u32 count, then each: u16 species, u16 form, its model and its shiny model as SPEC's blobs) */
int colo_pack_forms_read(const u8* d, u32 n)
{
    if (n < 4 || !room()) return 0;
    u32 count = be32(d), at = 4, added = 0;
    for (u32 i = 0; i < count; i++) {
        if (at + 4 > n) return 0;
        Look l;
        memset(&l, 0, sizeof l);
        l.species = be16(d + at); l.form = be16(d + at + 2);
        at += 4;
        for (int s = 0; s < 2; s++) {
            if (at + 4 > n) return 0;
            u32 size = be32(d + at);
            at += 4;
            if (size > n - at) return 0;
            l.model[s] = size ? d + at : NULL; l.model_n[s] = size;
            at = (at + size + 3) & ~3u;
        }
        l.entry[0] = l.entry[1] = -1;
        if (!l.form || !l.model[0] || !pkx_ok(l.model[0], l.model_n[0]) || form_of(l.species, l.form) || nlooks == MAX_LOOKS) {
            colo_log("pokemon packs: species %u's form %x can't have a model\n", l.species, l.form);
            continue;
        }
        if (l.model[1] && !pkx_ok(l.model[1], l.model_n[1])) { l.model[1] = NULL; l.model_n[1] = 0; }
        looks[nlooks++] = l;
        added++;
    }
    if (added) colo_log("pokemon packs: %u forms' models\n", added);
    return 1;
}

int colo_pack_looks_read(const u8* d, u32 n, int (*taken)(u32 species))
{
    if (n < 4 || !room()) return 0;
    u32 count = be32(d), at = 4;
    for (u32 i = 0; i < count; i++) {
        if (at + 4 > n) return 0;
        Look l;
        memset(&l, 0, sizeof l);
        l.species = be16(d + at);
        at += 4;
        for (int s = 0; s < 2; s++) {
            if (at + 4 > n) return 0;
            u32 size = be32(d + at);
            at += 4;
            if (size > n - at) return 0;
            l.model[s] = size ? d + at : NULL; l.model_n[s] = size;
            at = (at + size + 3) & ~3u;
        }
        l.entry[0] = l.entry[1] = -1;
        int own = l.species >= FIRST_SPECIES && l.species <= LAST_SPECIES && (l.species < FIRST_GAP || l.species > LAST_GAP);
        if (!own || !l.model[0] || !pkx_ok(l.model[0], l.model_n[0]) || form_of(l.species, 0) || (taken && taken(l.species)) || nlooks == MAX_LOOKS) {
            colo_log("pokemon packs: species %u can't have a model of its own\n", l.species);
            continue;
        }
        if (l.model[1] && !pkx_ok(l.model[1], l.model_n[1])) { l.model[1] = NULL; l.model_n[1] = 0; }
        looks[nlooks++] = l;
    }
    return 1;
}

int colo_pack_looks_count(void) { return nlooks; }

/* Each model's file added to the disc, empty until it's opened: `first` models are the packs' (their handles and names
 * come first), so these are numbered from there. Returns how many it added. */
u32 colo_pack_looks_add(u32 first, u16 handles_from, PackLookArchive make)
{
    make_archive = make; first_handle = handles_from;
    u32 k = first, added = 0;
    for (int i = 0; i < nlooks; i++) for (int s = 0; s < 2; s++) {
        Look* l = &looks[i];
        if (!l->model[s]) continue;
        char name[32];
        snprintf(name, sizeof name, "pkx_pack_%u.fsys", k);
        int e = colo_disc_add_file(name, placeholder, PLACEHOLDER);
        if (e >= 0) { l->entry[s] = e; l->handle[s] = (u16)(handles_from + k); added++; }
        else colo_log("pokemon packs: no room for the model of species %u\n", l->species);
        k++;
    }
    if (nlooks) colo_log("pokemon packs: %d of the game's own Pokemon with models of their own (%u models)\n", nlooks, added);
    return added;
}

/* The handles of the archives, for gsfsys.toc: the i-th one's, or 0 past the last */
u16 colo_pack_looks_handle(u32 i)
{
    for (int k = 0; k < nlooks; k++) for (int s = 0; s < 2; s++) {
        if (!looks[k].handle[s]) continue;
        if (i-- == 0) return looks[k].handle[s];
    }
    return 0;
}

/* ---- a model beside the game's own model of its species ----
 * A pkx's header has the model's size class (-2 to 3, at 0xC in Colosseum's layout, 0x14 in XD's; the add-on calls it
 * the particle orientation): ModelSequence scales the cameras of moves and scenes by it (0.5x to 3.25x: Gyarados,
 * 2.0 in XD, has its Relic Stone purification filmed from twice as far as a Pokemon of class 0), and XD's Purify
 * Chamber sizes its Pokemon by it. A Battle Revolution model is made once for both games, which give a species other
 * classes (68 differ), so pbr2pkx writes -1 for every one; Gyarados's purification was filmed from inside its mouth.
 * So each model takes the class of the game's own model of its species, read from the disc when its archive is made
 * (as the game reads it: the species' model id, the model table's archive and entry). The two idle boxes are kept for
 * the Purify Chamber too (colo_pack_looks_fit): most Battle Revolution models of Bulbasaur to Deoxys are the GameCube
 * games' own models, a few (Spearow, Fearow, ...) are new ones of another shape. */
enum { LOOK_SIZE_KEEP = 0x7FFFFFFF };
void colo_pack_looks_own_reader(PackLookOwnModel read) { own_model = read; }

static f32 bef32(const u8* p) { u32 u = be32(p); f32 f; memcpy(&f, &u, 4); return f; }

/* A pkx's size class, and its idle motion's box on its first frame (the .dat's bound_box root, which XD's own models and
 * the converted ones have and Colosseum's own don't: u16 sets, then each set's u32 frame count and frames of six floats,
 * min then max; the idle: the first motion of the first slot that plays: 0 in Colosseum's layout, nonzero in XD's).
 * 0 where it isn't a pkx as expected, 1 with its size class, 2 with its box too. */
static int pkx_measure(const u8* p, u32 n, int xd, s32* size, f32 box[6])
{
    if (n < (xd ? 0x84u : 0x40u) + 0x20) return 0;
    u32 dat_n = be32(p), gpt = be32(p + (xd ? 8 : 4)), count = be32(p + (xd ? 0x10 : 8)), dat, slots;
    if (!count || count > 64 || dat_n > n || gpt > n) return 0;
    if (xd) { slots = 0x84; dat = ((0x84 + count * 0xD0 + 31) & ~31u) + ((gpt + 31) & ~31u); }
    else { dat = 0x40; slots = 0x40 + ((dat_n + 31) & ~31u) + ((gpt + 31) & ~31u); }
    if ((u64)slots + 0xD0 > n || (u64)dat + dat_n > n || dat_n < 0x20) return 0;
    *size = (s32)be32(p + (xd ? 0x14 : 0xC));
    u32 idle = 0xFFFFFFFFu;
    for (u32 k = 0, c = be32(p + slots + 4); k < c && k < 8; k++) {
        const u8* m = p + slots + 0x8C + k * 8;
        if ((be32(m) != 0) == (xd != 0)) { idle = be32(m + 4); break; }
    }
    const u8* d = p + dat;
    u32 data = be32(d + 4), rel = be32(d + 8), nroot = be32(d + 0xC), nref = be32(d + 0x10);
    u64 roots = 0x20 + (u64)data + (u64)rel * 4, names = roots + ((u64)nroot + nref) * 8;
    if (data > dat_n || names > dat_n) return 1;
    for (u32 r = 0; r < nroot; r++) {
        u32 at = be32(d + roots + r * 8), name = be32(d + roots + r * 8 + 4);
        if (names + name + 10 > dat_n || memcmp(d + names + name, "bound_box", 10) || (u64)at + 0x24 > data) continue;
        const u8* b = d + 0x20 + at;
        u32 sets = be16(b), q = 4;
        for (u32 set = 0; set < sets && q + 4 <= data - at; set++) {
            u32 frames = be32(b + q);
            if (set == idle && frames && q + 4 + 24 <= data - at) {
                for (int i = 0; i < 6; i++) box[i] = bef32(b + q + 4 + i * 4);
                return 2;
            }
            q += 4 + frames * 24;
        }
    }
    return 1;
}

static f32 biggest(const f32 b[6]) { return b[3] - b[0] > b[4] - b[1] ? b[3] - b[0] : b[4] - b[1]; }

/* A converted model's size class where it has none of its own (pbr2pkx and 3ds2pkx write -1 for every one, and the
 * Pokemon of later generations and the forms have no model of the game's own to take one from): the class the games
 * give a model of its size, by its idle box's longest side, as their own models' (XD's boxes beside Colosseum's
 * classes, in decimetres: under 6 -2, under 13 -1, under 22 0, under 40 1, under 100 2, then 3; and 3 for one 70 or
 * more high, as Wailord, 74 high, is the games' one class 3 and their class 2s are at most 41 high). So School Form
 * Wishiwashi and Lunala are filmed from as far as Gyarados is, not from inside them. A copy of the pkx (Colosseum's
 * layout) with that class, or NULL where it has a class of its own or can't be measured. */
u8* colo_pack_with_size_class(const u8* pkx, u32 n)
{
    s32 size = 0; f32 box[6];
    if (!pkx || pkx_measure(pkx, n, 0, &size, box) != 2 || size != -1) return NULL;
    f32 side = box[3] - box[0];
    if (box[4] - box[1] > side) side = box[4] - box[1];
    if (box[5] - box[2] > side) side = box[5] - box[2];
    s32 cls = side < 6 ? -2 : side < 13 ? -1 : side < 22 ? 0 : side < 40 ? 1 : side < 100 ? 2 : 3;
    if (box[4] - box[1] >= 70) cls = 3;   /* (as tall as Wailord: Stakataka's block, 85 high, was filmed from inside) */
    if (cls == -1) return NULL;
    u8* out = malloc(n);
    if (!out) return NULL;
    memcpy(out, pkx, n);
    out[0xC] = (u8)((u32)cls >> 24); out[0xD] = (u8)((u32)cls >> 16); out[0xE] = (u8)((u32)cls >> 8); out[0xF] = (u8)cls;
    return out;
}

/* The look's size class and fit, from the game's own model of its species (once) */
static void own_fit(Look* l)
{
    if (l->fitted) return;
    l->fitted = 1;
    l->size = LOOK_SIZE_KEEP;
    u32 own_n = 0;
    u8* own = own_model ? own_model(l->species, &own_n) : NULL;
    s32 own_size = 0, look_size = 0;
    f32 own_box[6], look_box[6];
    int measured = own ? pkx_measure(own, own_n, COLO_XD, &own_size, own_box) : 0;
    free(own);
    if (!measured || own_size < -2 || own_size > 3) return;
    l->size = own_size;
    look_size = (s32)be32(l->model[0] + 0xC);
    if (measured == 2 && pkx_measure(l->model[0], l->model_n[0], 0, &look_size, look_box) == 2 && biggest(own_box) > 0 && biggest(look_box) > 0) {
        l->own_m = biggest(own_box); l->own_floor = own_box[1];
        l->look_m = biggest(look_box); l->look_floor = look_box[1];
        colo_log("pokemon packs: species %u's model takes its own model's size class %d (was %d); idle size %.2f (own %.2f), lowest %.2f (own %.2f)\n",
                 l->species, (int)own_size, (int)look_size, l->look_m, l->own_m, l->look_floor, l->own_floor);
    } else colo_log("pokemon packs: species %u's model takes its own model's size class %d (was %d)\n", l->species, (int)own_size, (int)look_size);
}

/* The Purify Chamber's question (host/xd/hologram.c): species' model is one of ours, made, and its idle box beside its
 * own model's: the biggest of width and height, and the lowest point. 1, or 0 for a species without one. */
int colo_pack_looks_fit(u32 species, f32* own_m, f32* own_floor, f32* look_m, f32* look_floor)
{
    Look* l = form_of(species, 0);
    if (!l || !l->handle[0] || !(l->made[0] || l->made[1]) || !l->fitted || l->own_m <= 0) return 0;
    *own_m = l->own_m; *own_floor = l->own_floor; *look_m = l->look_m; *look_floor = l->look_floor;
    return 1;
}

/* The game is opening a file (host/dvd.c, by way of the packs' open hook): one of ours is made now. 1: it was ours. */
int colo_pack_looks_open(int entry)
{
    for (int i = 0; i < nlooks; i++) for (int s = 0; s < 2; s++) {
        Look* l = &looks[i];
        if (l->entry[s] != entry) continue;
        if (l->made[s]) return 1;
        l->made[s] = 1;
        u16 h = l->handle[s];
        u32 n = 0;
        /* (a form's model keeps its class: the game has no model of its own of a form to read one from. A female one's
         * model is her species', so it takes the class its male model does) */
        int own_class = !l->form || l->form == FORM_FEMALE;
        if (own_class) own_fit(l);
        u8* sized = own_class && l->size != LOOK_SIZE_KEEP ? malloc(l->model_n[s]) : NULL;
        if (sized) {
            memcpy(sized, l->model[s], l->model_n[s]);
            sized[0xC] = (u8)((u32)l->size >> 24); sized[0xD] = (u8)((u32)l->size >> 16);
            sized[0xE] = (u8)((u32)l->size >> 8); sized[0xF] = (u8)l->size;
        } else if (!(own_class && l->size != LOOK_SIZE_KEEP)) sized = colo_pack_with_size_class(l->model[s], l->model_n[s]);   /* (a form's, by its size) */
        u8* archive = make_archive ? make_archive(h, (u32)(h - first_handle), l->species, sized ? sized : l->model[s], l->model_n[s], &n) : NULL;
        free(sized);
        if (!archive || !colo_disc_rebuild(entry, archive, n, PLACEHOLDER, NULL, 0)) {
            free(archive);
            colo_log("pokemon packs: the model of species %u can't be used\n", l->species);
            l->handle[s] = 0;   /* the game's own model, or the normal one for its shiny */
        }
        return 1;
    }
    return 0;
}

/* The model loader's question, for a model id no pack Pokemon has (host/pokemonpacks.c, host/xd/packs.c colo_pack_model):
 * the handle of the archive to load instead, or 0. `model_of` gives a species' row's model id, in the running game's
 * numbers. *own_shiny: the handle is a shiny model of its own (shown untinted). */
u16 colo_pack_looks_model(u32 id, int shiny, u32 (*model_of)(u32 species), int* own_shiny)
{
    for (int i = 0; i < nlooks; i++) {
        Look* l = &looks[i];
        if (l->form || !l->handle[0] || model_of(l->species) != id) continue;
        *own_shiny = shiny && l->handle[1];
        return l->handle[*own_shiny];
    }
    return 0;
}

/* A form's model: 1 + its look's index (the packs file's model id is FORM_ALIAS + the index), 0 where there is none.
 * species in Colosseum's numbers; form as FORM's (FORM_FEMALE for a female model) */
u32 colo_pack_looks_form(u32 species, u32 form)
{
    Look* l = form ? form_of(species, form) : NULL;
    return l && l->handle[0] ? (u32)(l - looks) + 1 : 0;
}
/* the handle of the archive of form look k (colo_pack_looks_form's, less 1), its own shiny one when asked and it has one */
u16 colo_pack_looks_form_handle(u32 k, int shiny, int* own_shiny)
{
    if (k >= (u32)nlooks || !looks[k].form || !looks[k].handle[0]) return 0;
    *own_shiny = shiny && looks[k].handle[1];
    return looks[k].handle[*own_shiny];
}

/* ---- FFAC: each form's battle face sprite and display name (Colosseum species numbering) ----
 * Layout: u32 count, then each: u16 species, u16 form (0 for a separate-species form row's display name, else the 3DS
 * form number | FORM_FEMALE), u16 name_n, u16 0, name (UTF-16BE, padded to 4), u32 face_n, face (42x84 GX RGBA8 sprite
 * as SPEC's, padded to 4). */
typedef struct {
    u16 species;
    u16 form;
    const u8* name;
    u16 name_n;
    const u8* face;
    u32 face_n;
    u32 face_id;     /* poke_face.fsys entry id (FACE_ID(k)), or 0 */
    u16 face_row;    /* FACE_TABLE index (normal; shiny is face_row + 1), or 0 */
    gptr game_name;  /* NUL-terminated UTF-16BE string in game low memory (allocated on first use) */
} FormFace;

static FormFace* ffaces;
static int nffaces;

static FormFace* fface_of(u32 species, u32 form)
{
    for (int i = 0; i < nffaces; i++) if (ffaces[i].species == species && ffaces[i].form == form) return &ffaces[i];
    return NULL;
}

int colo_pack_form_faces_read(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4, added = 0;
    if (!ffaces) ffaces = calloc(MAX_LOOKS, sizeof *ffaces);
    if (!ffaces) return 0;
    for (u32 i = 0; i < count; i++) {
        if (at + 8 > n) return 0;
        FormFace f;
        memset(&f, 0, sizeof f);
        f.species = be16(d + at);
        f.form = be16(d + at + 2);
        f.name_n = be16(d + at + 4);
        at += 8;
        if (f.name_n > 32 || (u32)f.name_n * 2u > n - at) return 0;
        f.name = f.name_n ? d + at : NULL;
        at = (at + (u32)f.name_n * 2u + 3u) & ~3u;
        if (at + 4 > n) return 0;
        f.face_n = be32(d + at);
        at += 4;
        if (f.face_n > n - at) return 0;
        f.face = f.face_n ? d + at : NULL;
        at = (at + f.face_n + 3u) & ~3u;
        if ((!f.face && !f.name) || fface_of(f.species, f.form) || nffaces == MAX_LOOKS) continue;
        ffaces[nffaces++] = f;
        added++;
    }
    if (added) colo_log("pokemon packs: %u forms' faces/names\n", added);
    return 1;
}

int colo_pack_form_faces_count(void) { return nffaces; }

const u8* colo_pack_form_face_data(int i, u32* size, u16* species, u16* form)
{
    if (i < 0 || i >= nffaces || !ffaces[i].face) return NULL;
    if (size) *size = ffaces[i].face_n;
    if (species) *species = ffaces[i].species;
    if (form) *form = ffaces[i].form;
    return ffaces[i].face;
}

void colo_pack_form_face_set_id(int i, u32 face_id)
{
    if (i >= 0 && i < nffaces) ffaces[i].face_id = face_id;
}

u32 colo_pack_form_face_get_id(int i)
{
    return i >= 0 && i < nffaces ? ffaces[i].face_id : 0;
}

/* The menus' face loader read a face that poke_face.fsys doesn't have (patches/series/935-missing-face.patch,
 * series-xd/935-xd-missing-face.patch): its slot is left without a picture. Retail's loader takes every face of the
 * game's face table to be in the archive, and wrote through the missing one (Dec 12 reports 128cdd25 and c5f26bbd:
 * Duskull's, in the starter picker, on a modified disc). Logged once a face. */
void colo_face_missing(u32 id, u32 key)
{
    static u32 logged[16];
    static u32 nlogged;
    for (u32 i = 0; i < nlogged; i++) if (logged[i] == id) return;
    if (nlogged < 16) logged[nlogged++] = id;
    colo_log("faces: poke_face.fsys has no face %08x (face %u): it shows none\n", id, key);
}

void colo_pack_form_face_set_row(int i, u16 row)
{
    if (i >= 0 && i < nffaces) ffaces[i].face_row = row;
}

u16 colo_pack_form_face_find(u32 species, u32 form, int shiny)
{
    FormFace* f = form ? fface_of(species, form) : NULL;
    return f && f->face_row ? (u16)(f->face_row + (shiny ? 1 : 0)) : 0;
}

static gptr fface_game_name(FormFace* f)
{
    extern gptr colo_low_alloc(u32 size);
    if (!f || !f->name || !f->name_n) return 0;
    if (!f->game_name) {
        gptr mem = colo_low_alloc(((u32)f->name_n + 1u) * 2u);
        if (!mem) return 0;
        for (u32 c = 0; c < f->name_n; c++) wr16(mem + c * 2u, be16(f->name + c * 2u));
        wr16(mem + (u32)f->name_n * 2u, 0);
        f->game_name = mem;
    }
    return f->game_name;
}

gptr colo_pack_form_name_find(u32 species, u32 form)
{
    return fface_game_name(fface_of(species, form));
}

gptr colo_pack_form_name_for_face(u16 face_row)
{
    if (!face_row) return 0;
    for (int i = 0; i < nffaces; i++)
        if (ffaces[i].face_row && (ffaces[i].face_row == face_row || (u16)(ffaces[i].face_row + 1) == face_row))
            return fface_game_name(&ffaces[i]);
    return 0;
}

/* ---- FBOX: each form's PC box pictures (Colosseum species numbering) ----
 * The box shows a Pokemon by its species' row: Colosseum its body sprite (poke_body, box grid and party column), XD its
 * animated icon (poke_dance), and retail gives only Unown's letters pictures of their own. A form's (a female model's,
 * a Mega Evolution's or other look the editor's Variant forced) come from here, so the box shows the form the party
 * screen's face does (host/gen6_mega.inc colo_pokemon_form_box). Layout: u32 count, then each: u16 species, u16 form
 * (as FORM's: the 3DS form number | FORM_FEMALE), its body sprite and its shiny body sprite as SPEC's blobs (u32 size,
 * the bytes: Colosseum's body sprite, padded to 4), then u8 width, u8 height (0: no icon), u16 0, and its icon's two
 * images as the ICON chunk's (host/xd/packs.c read_icons). Each game takes its own half: Colosseum the body sprites
 * (host/pokemonpacks.c), XD the icons (host/xd/packs.c). */
typedef struct {
    u16 species, form;
    const u8* body[2];
    u32 body_n[2];
    const u8* icon[2];   /* (the ICON chunk's: palette and pixels; the shiny one is the normal one without its own) */
    u8 icon_w, icon_h;
    u32 id[2];           /* its entries' ids: Colosseum's in poke_body, XD's in poke_dance, or 0 */
} FormBox;

static FormBox* fboxes;
static int nfboxes;

static FormBox* fbox_of(u32 species, u32 form)
{
    for (int i = 0; i < nfboxes; i++) if (fboxes[i].species == species && fboxes[i].form == form) return &fboxes[i];
    return NULL;
}

int colo_pack_form_boxes_read(const u8* d, u32 n)
{
    if (n < 4) return 0;
    u32 count = be32(d), at = 4, added = 0;
    if (!fboxes) fboxes = calloc(MAX_LOOKS, sizeof *fboxes);
    if (!fboxes) return 0;
    for (u32 i = 0; i < count; i++) {
        if (at + 4 > n) return 0;
        FormBox b;
        memset(&b, 0, sizeof b);
        b.species = be16(d + at); b.form = be16(d + at + 2);
        at += 4;
        for (int s = 0; s < 2; s++) {
            if (at + 4 > n) return 0;
            u32 size = be32(d + at);
            at += 4;
            if (size > n - at) return 0;
            b.body[s] = size ? d + at : NULL; b.body_n[s] = size;
            at = (at + size + 3) & ~3u;
        }
        if (at + 4 > n) return 0;
        u32 w = d[at], h = d[at + 1];
        at += 4;
        if (w > 64 || h > 64) return 0;
        for (int s = 0; w && h && s < 2; s++) {
            if (at + 4 > n) return 0;
            u32 colours = be16(d + at);
            if (colours > 256) return 0;
            if (!colours) { at += 4; continue; }
            b.icon[s] = d + at;
            at = (at + 4 + colours * 2 + 3) & ~3u;
            if (w * h > n - at) return 0;
            at = (at + w * h + 3) & ~3u;
        }
        if (b.icon[0]) { b.icon_w = (u8)w; b.icon_h = (u8)h; if (!b.icon[1]) b.icon[1] = b.icon[0]; }
        else b.icon[1] = NULL;
        if (!b.body[1]) { b.body[1] = b.body[0]; b.body_n[1] = b.body_n[0]; }
        if (!b.form || (!b.body[0] && !b.icon[0]) || fbox_of(b.species, b.form) || nfboxes == MAX_LOOKS) continue;
        fboxes[nfboxes++] = b;
        added++;
    }
    if (added) colo_log("pokemon packs: %u forms' box pictures\n", added);
    return 1;
}

int colo_pack_form_boxes_count(void) { return nfboxes; }

/* the i-th form's body sprite (s: 0 normal, 1 shiny), its species and form */
const u8* colo_pack_form_box_body(int i, int s, u32* size, u16* species, u16* form)
{
    if (i < 0 || i >= nfboxes || !fboxes[i].body[s & 1]) return NULL;
    if (size) *size = fboxes[i].body_n[s & 1];
    if (species) *species = fboxes[i].species;
    if (form) *form = fboxes[i].form;
    return fboxes[i].body[s & 1];
}
/* the i-th form's icon (s: 0 normal, 1 shiny) as the ICON chunk's image, and its size */
const u8* colo_pack_form_box_icon(int i, int s, u8* w, u8* h, u16* species, u16* form)
{
    if (i < 0 || i >= nfboxes || !fboxes[i].icon[s & 1]) return NULL;
    if (w) *w = fboxes[i].icon_w;
    if (h) *h = fboxes[i].icon_h;
    if (species) *species = fboxes[i].species;
    if (form) *form = fboxes[i].form;
    return fboxes[i].icon[s & 1];
}
void colo_pack_form_box_set_id(int i, int s, u32 id) { if (i >= 0 && i < nfboxes) fboxes[i].id[s & 1] = id; }
u32 colo_pack_form_box_get_id(int i, int s) { return i >= 0 && i < nfboxes ? fboxes[i].id[s & 1] : 0; }

/* the id of a form's box picture's entry (Colosseum: poke_body; XD: poke_dance), or 0 */
u32 colo_pack_form_box_find(u32 species, u32 form, int shiny)
{
    FormBox* b = form ? fbox_of(species, form) : NULL;
    return b ? b->id[shiny ? 1 : 0] : 0;
}
