/* More PC boxes, a port feature: the PC holds 32 boxes of 30 Pokemon instead of 3, room for one of every Pokemon the
 * game has (the species rows reach 887; Pokemon packs take the original game's empty rows, so they add none).
 *
 * The game asks pcboxGetNbPokemonBox how many boxes there are wherever it walks them: the box a
 * party Pokemon is deposited in, the Pokemon Battle Mode can use, sending a caught Pokemon to the
 * PC. So that answers 32 (wrapped), and the functions that reach a box by number (wrapped) take boxes
 * 4 to 32 here, in memory of their own laid out as the game's: a box is its name (0x14 bytes) and
 * 30 Pokemon of 0x138 bytes, 0x24A4 bytes in all. Each is handed to the game's own function as box
 * 1 of a PC that starts there, so the game's code does the work. Boxes 1 to 3 stay where they are,
 * in the save (status 3, save + 0xB88), right before the PC's items, so a save stays one the
 * original game reads: boxes 4 to 32 are only ever here and in the files below. The box screen
 * has a window for each of the original 3 boxes and is shown the others in them (below, with
 * patches/series/53-pc-boxes.patch).
 *
 * Only the save in use has them: a PC passed in that is another save's (a copy the game makes)
 * keeps the original game's 3 boxes, as nothing of it is here.
 *
 * The save file (pokemon_colosseum, 0x60000 bytes: a 0x6000 header and three copies of the save,
 * each written in turn) has about 7 KB no part of the save uses, and 29 boxes are 266 KB. So they go
 * in files beside it, in two banks:
 * - boxes 4 to 10 in pokemon_colosseum.boxes, named by a stamp in the save body at 0x1DF60 (before the randomizer's,
 *   in the part no section owns, so it goes wherever the save goes), as builds with 10 boxes made them: those builds
 *   (Stable, and the launchers that go with them) keep reading and writing boxes 4 to 10 of a save made here;
 * - boxes 11 to 32 in pokemon_colosseum.boxes2, named by a stamp at 0x1DF40, which builds with 10 boxes leave as it is
 *   (they copy the save body whole), so a save they make still names these boxes, and the file is theirs to keep.
 * A stamp names its boxes by a hash of what they hold. Each file keeps the boxes of the last few saves (ENTRIES), each
 * with that hash, so whichever copy of the save the game loads, its boxes are there: the game falls back to an older
 * copy when the newest is damaged, and Battle Mode writes a copy of the newest save it read. Boxes that are the same
 * in two saves are kept once.
 *
 * The memory card task (fn_801D0748, wrapped in host/test.c) does the rest:
 * - Before every task the save in use is stamped with what each bank holds now, so any save
 *   made from it carries the stamps, and those boxes are put by.
 * - When the game writes a copy of the save (a write at a copy's place in the file), the boxes
 *   put by are written to the files first, unless the task writes back a save it read from the card
 *   (tasks 5, 6, 7 and 13, Battle Mode's), which keeps that save's own stamps.
 * - After a task that loads the save from the card into the save in use (1, Continue on the
 *   title; 2), each bank's boxes are the stamped ones, or empty for a save with no stamp (the
 *   original game's, or one made before them). Task 3 reads the card's save into the save in use
 *   too, but only to compare it before saving: the game puts its own copy back, so the boxes
 *   stay. A load is told by the stamps: the ones written before the task are gone.
 * A new game (pcboxInit of the save in use) empties them.
 *
 * Without a file, or with a damaged one, a stamped save loads with that bank's boxes empty and
 * says so in the log. COLO_PC_BOXES=3 plays with the original game's 3 boxes (boxes 4 to 32 are
 * then neither shown nor changed: a save made so keeps its stamps, so they come back; they are kept from a load on, as
 * an auto save, host/autosave.c, is in a folder of its own and needs them beside it). */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CURRENT_SAVE 0x8047ADB8u   /* lbl_8047ADB8: the save in use */
#define MEMCARD_TASK 0x8047B3D4u   /* lbl_8047B3D4: the memory card task's state, its kind at +0 */
#define RETAIL_BOXES 3
#define BOXES 32
#define EXTRA (BOXES - RETAIL_BOXES)
#define BOX_SIZE 0x24A4u
#define BOX_POKEMON 30
#define BOX_NAME_MSG 0x32C9        /* "BOX %d" (msgctrl value 0x34), as pcboxInit names its boxes */
#define EXTRA_SIZE (EXTRA * BOX_SIZE)
#define STAMP_SIZE 0x20u
#define STAMP_MAGIC 0x43504258u    /* CPBX */
#define STAMP_VERSION 1u
#define SAVE_FILE "pokemon_colosseum"
#define SLOT_FIRST 0x6000u         /* the file's copies of the save (memcardSaveOffset) */
#define SLOT_SIZE 0x1E000u
#define SLOTS 3
#define ENTRIES 6                  /* boxes of this many saves in a file */
#define ENTRY_HEAD 0x20u
#define ENTRY_MAGIC 0x43504245u    /* CPBE */

/* A bank of boxes: its first box (from 0), how many, its stamp in the save body and its file's extension. */
typedef struct {
    s32 first, count;
    u32 stamp;
    const char* ext;
    u8* put_by;                    /* what they held when this card task began */
    u64 put_by_hash;
    u8 stamp_before[STAMP_SIZE];
    u8* kept;                      /* with COLO_PC_BOXES=3: what the loaded save's stamp names, for the saves made from it */
    u64 kept_hash;
    int kept_lost;                 /* there was no memory for it */
} Bank;
static Bank banks[] = {
    { 3, 7, 0x1DF60u, "boxes" },   /* boxes 4 to 10: as builds with 10 boxes keep them */
    { 10, 22, 0x1DF40u, "boxes2" },/* boxes 11 to 32 */
};
#define BANKS ((int)(sizeof banks / sizeof banks[0]))

extern gptr colo_low_alloc(u32 size);
extern void colo_card_path(const char* name, const char* ext, char* out, size_t n);
extern int colo_file_sync(FILE* f);
extern u32 savedataGetStatus(gptr save, u32 kind);
extern void msgctrlSetValue(u32 id, u32 value);
extern void GSmsgGetText(gptr out, u32 len, u32 msg);
extern void pokemonInitAry(gptr pokemon, u32 count);

static gptr boxes;           /* boxes 4 to 32, one after another */
static int boxes_set;        /* they hold a save's boxes (or a new game's) */
static u32 nonce;

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_PC_BOXES"); on = !(e && atoi(e) == RETAIL_BOXES); }
    return on;
}

static u64 hash64(const u8* p, size_t n)
{
    u64 h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

static u32 hash32(const u8* p, size_t n)
{
    u32 h = 0x811C9DC5u;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 get32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put64(u8* p, u64 v) { put32(p, (u32)(v >> 32)); put32(p + 4, (u32)v); }
static u64 get64(const u8* p) { return (u64)get32(p) << 32 | get32(p + 4); }

static u32 bank_size(const Bank* b) { return (u32)b->count * BOX_SIZE; }
static gptr bank_boxes(const Bank* b) { return boxes + (u32)(b->first - RETAIL_BOXES) * BOX_SIZE; }

/* a bank's boxes empty and named BOX n, as pcboxInit makes the first three */
static void empty_bank(const Bank* b)
{
    memset(G(bank_boxes(b)), 0, bank_size(b));
    for (int k = 0; k < b->count; k++) {
        gptr box = bank_boxes(b) + (u32)k * BOX_SIZE;
        msgctrlSetValue(0x34, (u32)(b->first + k + 1));
        GSmsgGetText(box, 9, BOX_NAME_MSG);
        pokemonInitAry(box + 0x14, BOX_POKEMON);
    }
}

static void empty_boxes(void)
{
    for (int i = 0; i < BANKS; i++) empty_bank(&banks[i]);
    boxes_set = 1;
}

static gptr extra_box(s32 box)
{
    if (!boxes) boxes = colo_low_alloc(EXTRA_SIZE);
    if (!boxes_set) empty_boxes();
    return boxes + (u32)(box - RETAIL_BOXES) * BOX_SIZE;
}

/* the PC of the save in use (NULL means it, as in the game's functions) */
static int live_pc(gptr base) { return base == 0 || base == savedataGetStatus(0, 3); }
static int is_extra(gptr base, s32 box) { return enabled() && box >= RETAIL_BOXES && box < BOXES && live_pc(base); }

/* ---- the game's PC functions ---- */

extern s8 __real_pcboxGetNbPokemonBox(void);
s8 __wrap_pcboxGetNbPokemonBox(void) { return enabled() ? BOXES : __real_pcboxGetNbPokemonBox(); }

extern s8 __real_pcboxGetPokemonBoxNbEmptySlot(gptr base, s8 box);
s8 __wrap_pcboxGetPokemonBoxNbEmptySlot(gptr base, s8 box)
{
    return is_extra(base, box) ? __real_pcboxGetPokemonBoxNbEmptySlot(extra_box(box), 0) : __real_pcboxGetPokemonBoxNbEmptySlot(base, box);
}

extern s32 __real_getPokemonBoxNbUsedSlot__5PCBOXFSc(gptr base, s8 box);
s32 __wrap_getPokemonBoxNbUsedSlot__5PCBOXFSc(gptr base, s8 box)
{
    return is_extra(base, box) ? __real_getPokemonBoxNbUsedSlot__5PCBOXFSc(extra_box(box), 0) : __real_getPokemonBoxNbUsedSlot__5PCBOXFSc(base, box);
}

extern s32 __real_pcboxSetPokemonBoxName(gptr base, s8 box, gptr name);
s32 __wrap_pcboxSetPokemonBoxName(gptr base, s8 box, gptr name)
{
    return is_extra(base, box) ? __real_pcboxSetPokemonBoxName(extra_box(box), 0, name) : __real_pcboxSetPokemonBoxName(base, box, name);
}

extern gptr __real_pcboxGetPokemonBoxName(gptr base, s8 box);
gptr __wrap_pcboxGetPokemonBoxName(gptr base, s8 box)
{
    return is_extra(base, box) ? __real_pcboxGetPokemonBoxName(extra_box(box), 0) : __real_pcboxGetPokemonBoxName(base, box);
}

extern s32 __real_delPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index);
s32 __wrap_delPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index)
{
    return is_extra(base, box) ? __real_delPokemon__5PCBOXFScSc(extra_box(box), 0, index) : __real_delPokemon__5PCBOXFScSc(base, box, index);
}

extern s32 __real_setPokemon__5PCBOXFP7PokemonScSc(gptr base, gptr pokemon, s8 box, s8 index);
s32 __wrap_setPokemon__5PCBOXFP7PokemonScSc(gptr base, gptr pokemon, s8 box, s8 index)
{
    return is_extra(base, box) ? __real_setPokemon__5PCBOXFP7PokemonScSc(extra_box(box), pokemon, 0, index)
                               : __real_setPokemon__5PCBOXFP7PokemonScSc(base, pokemon, box, index);
}

extern gptr __real_getPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index);
gptr __wrap_getPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index)
{
    return is_extra(base, box) ? __real_getPokemon__5PCBOXFScSc(extra_box(box), 0, index) : __real_getPokemon__5PCBOXFScSc(base, box, index);
}

/* box -1 is the first box with room: boxes 4 to 32 after the first three, in order */
extern s32 __real_pcboxAddPokemon(gptr base, gptr pokemon, s8 box);
s32 __wrap_pcboxAddPokemon(gptr base, gptr pokemon, s8 box)
{
    if (is_extra(base, box)) return __real_pcboxAddPokemon(extra_box(box), pokemon, 0);
    s32 r = __real_pcboxAddPokemon(base, pokemon, box);
    if (r || box != -1 || !pokemon || !enabled() || !live_pc(base)) return r;
    for (s32 k = RETAIL_BOXES; k < BOXES; k++)
        if (__real_pcboxAddPokemon(extra_box(k), pokemon, 0)) return 1;
    return 0;
}

extern void __real_pcboxInit(gptr base);
void __wrap_pcboxInit(gptr base)
{
    __real_pcboxInit(base);
    if (enabled() && live_pc(base)) {
        extra_box(RETAIL_BOXES);
        empty_boxes();
    }
}

/* ---- the box screen (patches/series/53-pc-boxes.patch) ----
 * The screen (menu 0x93) has a window for each of the original game's boxes (lbl_8026768C), each with
 * its own wallpaper, name and 30 places (lbl_80267680, lbl_80267518), and L and R slide one out and
 * the next in. Those three windows show all 32 boxes here: a box always has the same window, so the
 * same wallpaper, and two boxes side by side never share one (boxes 1, 4, 7 ... 31 have the first
 * window, 2, 5, 8 ... 32 the second, 3, 6, 9 ... 30 the third; with a count one past a multiple of
 * three the last box would have the first box's, so it takes the second). The screen keeps the window it shows
 * (lbl_8047A584) and asks here which box that is. */
#define WINDOWS 3
static s32 window_box[WINDOWS] = {0, 1, 2};
static s32 current_box;

static s32 window_of(s32 box) { return box == BOXES - 1 && BOXES % WINDOWS == 1 ? 1 : box % WINDOWS; }

/* a box the screen is to show (fn_80056B74, fn_80055E38): its window */
s32 colo_pc_boxes_window(s32 box)
{
    if (!enabled() || box < 0 || box >= BOXES) return box;
    s32 w = window_of(box);
    window_box[w] = box;
    current_box = box;
    return w;
}

/* the box a window shows, as its places and name are drawn */
s32 colo_pc_boxes_shown(s32 window)
{
    return enabled() && window >= 0 && window < WINDOWS ? window_box[window] : window;
}

/* L or R (fn_80056704, fn_800567AC): the window that slides in */
s32 colo_pc_boxes_turn(s32 window, s32 step)
{
    if (!enabled()) return (window + step + WINDOWS) % WINDOWS;
    s32 box = window >= 0 && window < WINDOWS ? window_box[window] : current_box;
    return colo_pc_boxes_window((box + step + BOXES) % BOXES);
}

/* the box the screen is on (fn_80056A78): what it moves, takes and puts back */
s32 colo_pc_boxes_current(s32 window)
{
    return colo_pc_boxes_shown(window);
}

/* ---- the files beside the save ---- */

static void bank_path(const Bank* b, char* out, size_t n) { colo_card_path(SAVE_FILE, b->ext, out, n); }
static long entry_size(const Bank* b) { return (long)(ENTRY_HEAD + bank_size(b)); }

static int entry_valid(const Bank* b, const u8* head)
{
    return get32(head) == ENTRY_MAGIC && get32(head + 4) == STAMP_VERSION && get32(head + 12) == bank_size(b) &&
           get32(head + 28) == hash32(head, 28);
}

/* the bank's boxes that hash to h, from its file, into out */
static int read_entry(const Bank* b, u64 h, u8* out)
{
    char p[600]; bank_path(b, p, sizeof p);
    FILE* f = fopen(p, "rb");
    if (!f) return 0;
    const u32 size = bank_size(b);
    int found = 0;
    for (int i = 0; i < ENTRIES && !found; i++) {
        u8 head[ENTRY_HEAD];
        if (fseek(f, (long)i * entry_size(b), SEEK_SET) || fread(head, 1, sizeof head, f) != sizeof head) break;
        if (!entry_valid(b, head) || get64(head + 16) != h) continue;
        found = fread(out, 1, size, f) == size && hash64(out, size) == h;
    }
    fclose(f);
    return found;
}

/* The boxes put by, into the bank's file: an entry that has them already is made the newest, else they
 * replace the oldest entry (or a free one). The boxes go first and their header after, so a write
 * cut short leaves that entry unreadable and the others as they were. */
static void write_entry(const Bank* b, const u8* data, u64 h)
{
    char p[600]; bank_path(b, p, sizeof p);
    FILE* f = fopen(p, "r+b");
    if (!f) f = fopen(p, "w+b");
    if (!f) { colo_log("pc boxes: can't write %s\n", p); return; }
    const u32 size = bank_size(b);
    int same = -1, free_entry = -1, oldest = -1;
    u32 newest = 0, oldest_gen = 0;
    for (int i = 0; i < ENTRIES; i++) {
        u8 head[ENTRY_HEAD];
        if (fseek(f, (long)i * entry_size(b), SEEK_SET) || fread(head, 1, sizeof head, f) != sizeof head || !entry_valid(b, head)) {
            if (free_entry < 0) free_entry = i;
            continue;
        }
        u32 gen = get32(head + 8);
        if (gen > newest) newest = gen;
        if (same < 0 && get64(head + 16) == h) same = i;
        if (oldest < 0 || gen < oldest_gen) { oldest = i; oldest_gen = gen; }
    }
    const int slot = same >= 0 ? same : free_entry >= 0 ? free_entry : oldest;
    int ok = 1;
    if (same < 0) {
        ok = !fseek(f, (long)slot * entry_size(b) + ENTRY_HEAD, SEEK_SET) && fwrite(data, 1, size, f) == size && !fflush(f);
    }
    u8 head[ENTRY_HEAD] = {0};
    put32(head, ENTRY_MAGIC);
    put32(head + 4, STAMP_VERSION);
    put32(head + 8, newest + 1);
    put32(head + 12, size);
    put64(head + 16, h);
    put32(head + 28, hash32(head, 28));
    if (ok) ok = !fseek(f, (long)slot * entry_size(b), SEEK_SET) && fwrite(head, 1, sizeof head, f) == sizeof head;
    if (colo_file_sync(f)) ok = 0;   /* on the disk before the save that names these boxes (host/card.c) */
    if (fclose(f)) ok = 0;
    if (!ok) colo_log("pc boxes: writing %s failed\n", p);
}

/* ---- the stamps in the save body ---- */

static void make_stamp(const Bank* b, u8* s, u64 h)
{
    memset(s, 0, STAMP_SIZE);
    put32(s, STAMP_MAGIC);
    put32(s + 4, STAMP_VERSION << 16 | (u32)b->count);
    put32(s + 8, ++nonce);
    put64(s + 12, h);
    put32(s + 28, hash32(s, 28));
}

static int read_stamp(const Bank* b, const u8* s, u64* h)
{
    if (get32(s) != STAMP_MAGIC || get32(s + 28) != hash32(s, 28) || get32(s + 4) != (STAMP_VERSION << 16 | (u32)b->count)) return 0;
    *h = get64(s + 12);
    return 1;
}

/* the save in use came from the card: its boxes */
static void loaded(gptr save)
{
    extra_box(RETAIL_BOXES);
    for (int i = 0; i < BANKS; i++) {
        const Bank* b = &banks[i];
        const s32 last = b->first + b->count;
        u64 h;
        if (!read_stamp(b, G(save + b->stamp), &h)) { empty_bank(b); continue; }
        u8* data = malloc(bank_size(b));
        if (data && read_entry(b, h, data)) {
            memcpy(G(bank_boxes(b)), data, bank_size(b));
            colo_log("pc boxes: boxes %d-%d loaded\n", b->first + 1, last);
        } else {
            empty_bank(b);
            colo_log("pc boxes: this save's boxes %d-%d are not in %s.%s: they are empty\n", b->first + 1, last, SAVE_FILE, b->ext);
        }
        free(data);
    }
    boxes_set = 1;
}

static void keep(gptr save)
{
    for (int i = 0; i < BANKS; i++) {
        Bank* b = &banks[i];
        u64 h;
        free(b->kept);
        b->kept = NULL;
        b->kept_lost = 0;
        if (!read_stamp(b, G(save + b->stamp), &h)) continue;
        b->kept = malloc(bank_size(b));
        b->kept_lost = !b->kept;
        b->kept_hash = h;
        if (b->kept && !read_entry(b, h, b->kept)) { free(b->kept); b->kept = NULL; }
    }
}

/* the memory card task: before it (after = 0) and after it */
void colo_pc_boxes_card(u32 task, int after)
{
    if (!enabled()) {
        if (after && (task == 1 || task == 2) && rd32(CURRENT_SAVE)) keep(rd32(CURRENT_SAVE));
        return;
    }
    gptr save = rd32(CURRENT_SAVE);
    if (!after) {
        extra_box(RETAIL_BOXES);
        for (int i = 0; i < BANKS; i++) {
            Bank* b = &banks[i];
            if (!b->put_by) b->put_by = malloc(bank_size(b));
            if (!b->put_by) continue;
            memcpy(b->put_by, G(bank_boxes(b)), bank_size(b));
            b->put_by_hash = hash64(b->put_by, bank_size(b));
            if (save) {
                make_stamp(b, b->stamp_before, b->put_by_hash);
                memcpy(G(save + b->stamp), b->stamp_before, STAMP_SIZE);
            }
        }
        return;
    }
    int load = 0;
    for (int i = 0; save && (task == 1 || task == 2) && i < BANKS; i++)
        if (banks[i].put_by && memcmp(G(save + banks[i].stamp), banks[i].stamp_before, STAMP_SIZE)) load = 1;
    if (load) loaded(save);
    for (int i = 0; i < BANKS; i++) {
        free(banks[i].put_by);
        banks[i].put_by = NULL;
    }
}

/* host/autosavegame.c, between the two calls above: in *out a file of its own with the boxes of a bank a save body names, or
 * NULL when it names none (or ones that were lost before). 0: they couldn't be had, and the save must not be made */
int colo_pc_boxes_entry(int bank, const u8* body, u8** out, u32* size)
{
    const Bank* b = &banks[bank];
    const u8* data = enabled() ? b->put_by : b->kept;
    const u64 hash = enabled() ? b->put_by_hash : b->kept_hash;
    u64 h;
    *out = NULL;
    *size = (u32)entry_size(b);
    if (!read_stamp(b, body + b->stamp, &h)) return !enabled();
    if (!data) return !enabled() && !b->kept_lost;
    if (h != hash) return 0;
    u8* file = malloc(*size);
    if (!file) return 0;
    memset(file, 0, ENTRY_HEAD);
    put32(file, ENTRY_MAGIC);
    put32(file + 4, STAMP_VERSION);
    put32(file + 8, 1);
    put32(file + 12, bank_size(b));
    put64(file + 16, h);
    put32(file + 28, hash32(file, 28));
    memcpy(file + ENTRY_HEAD, data, bank_size(b));
    *out = file;
    return 1;
}

/* host/card.c, before it writes a card file: a copy of the save takes the boxes put by */
void colo_pc_boxes_write(const char* name, s32 off, s32 len)
{
    if (strcmp(name, SAVE_FILE) || off < (s32)SLOT_FIRST || len <= 0) return;
    u32 at = (u32)off - SLOT_FIRST;
    if (at % SLOT_SIZE || at / SLOT_SIZE >= SLOTS) return;
    gptr task = rd32(MEMCARD_TASK);
    u32 kind = task ? rd32(task) : 0;
    if (kind == 5 || kind == 6 || kind == 7 || kind == 13) return;   /* a save read from the card, written back */
    if (!enabled()) {   /* (the save loaded may have been an auto save, whose boxes are not in this file yet) */
        const gptr save = rd32(CURRENT_SAVE);
        u64 h;
        for (int i = 0; save && i < BANKS; i++)
            if (banks[i].kept && read_stamp(&banks[i], G(save + banks[i].stamp), &h) && h == banks[i].kept_hash) write_entry(&banks[i], banks[i].kept, h);
        return;
    }
    for (int i = 0; i < BANKS; i++)
        if (banks[i].put_by) write_entry(&banks[i], banks[i].put_by, banks[i].put_by_hash);
}

/* host/shadowtrade.c: boxes 4 to 32 (one after another) as they are now (the live picture shows them, and a trade that can't be saved puts them
 * back), or NULL with COLO_PC_BOXES=3 */
u8* colo_pc_boxes_extra(u32* size)
{
    *size = 0;
    if (!enabled()) return NULL;
    extra_box(RETAIL_BOXES);
    if (!boxes) return NULL;
    *size = EXTRA_SIZE;
    return G(boxes);
}
