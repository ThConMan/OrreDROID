/* More PC boxes in XD, a port feature: the PC holds 32 boxes of 30 Pokemon instead of 8, room for one of every Pokemon
 * (host/pcboxes.c is Colosseum's, which this follows).
 *
 * The decomp's PC functions (pcbox.cpp, patches/series-xd/760-xd-pc-boxes.patch) ask here how many boxes there are
 * (colo_xd_pc_box_count) and where a box is (colo_xd_pc_box). Boxes 1 to 8 stay where the game keeps them, in the save
 * (status 3, PCBOX: 8 boxes of 0x170C bytes, a 0x14-byte name then 30 Pokemon of 0xC4), so a save stays one the original
 * game reads; boxes 9 to 32 are here, in memory of their own laid out as the game's boxes, and in the file below. Only
 * the save in use has them: a PC passed in that is another save's (a copy the game makes) keeps the original 8.
 *
 * The save on the card is a pack of the save's sections with no room for 24 more boxes (141 KB), so they go in
 * PokemonXD.boxes beside it, and a stamp names them by a hash of what they hold. The stamp is in the save's reserve 1
 * (savedataGetStatus 0x11, body 0x1F940) at +0x60 (body 0x1F9A0), after the randomizer's (+0), the hero's (+0x20) and
 * Shadowtrade's (+0x40): XD clears reserve 1 for a new save and otherwise never touches it, and the card's pack carries
 * reserve 1's room only as host/randomizer.c's colo_randomizer_xd_pack and _unpack copy it (series-xd/70), so this
 * stamp goes along with them (colo_xd_pc_boxes_pack, _unpack). In a deciphered card copy: pack offset 0xA0 + (u16 at
 * 0x62) << 16 + (u16 at 0x60), + 0x60.
 *
 * The stamp (0x20 bytes, big-endian): "CPBX", version 2 << 16 | 24 (the boxes), a counter, the boxes' 64-bit FNV-1a
 * hash, the box the PC screen was last on (0 to 31: the save's own field keeps only 0 to 7, so the original game never
 * opens a box it hasn't), 4 zero bytes, and an FNV-1a check of the first 28 bytes. The file keeps the boxes of the last
 * few saves (ENTRIES): each a 0x20-byte header ("CPBE", version 2, a generation, the size, the hash, its own check of
 * the first 28 bytes) and the 24 boxes as game memory holds them. Whichever copy of the save the game loads, its boxes
 * are there.
 *
 * The memory card task (memcardTaskCall, wrapped in host/xd/shadowtrade.c) does the rest, as in Colosseum:
 * - Before every task the save in use is stamped with what boxes 9 to 32 hold now (no stamp when it holds no save's
 *   boxes, as on the title screen before Continue), and those boxes are put by.
 * - When the game writes a copy of the save to the card (a write at a copy's place in the file), the boxes put by are
 *   written to the file first, unless the task writes back the card's own pack with a part changed (5, 6, 7 and 13:
 *   options, Battle Mode's rules), which keeps that save's own stamp.
 * - After a task that loads the save (1, Continue; 2), boxes 9 to 32 are the stamped ones, or empty for a save with no
 *   stamp (the original game's, a save made before this).
 * A new game (pcboxInit of the save in use) empties them. The PC's tutorial (menuPcBoxNew.cpp) shows the original 8.
 *
 * COLO_PC_BOXES=8 plays with the original game's 8 boxes (boxes 9 to 32 are then neither shown nor changed). */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOW_SAVEDATA 0x804EB6F8u   /* now_savedata_ptr */
#define MEMCARD_STATUS 0x804EB6ECu /* _memcardStatusPtr: the task's kind at +0 */
#define RETAIL_BOXES 8
#define BOXES 32
#define EXTRA (BOXES - RETAIL_BOXES)
#define BOX_SIZE 0x170Cu
#define BOX_NAME 0x14u
#define BOX_POKEMON 30
#define POKEMON 0xC4u
#define BOX_NAME_MSG 0x3B39        /* "BOX %d" (msgctrl value 0x34), as pcboxInit names its boxes */
#define EXTRA_SIZE (EXTRA * BOX_SIZE)
#define RESERVE1 0x11u
#define STAMP_AT 0x60u             /* in reserve 1 */
#define STAMP_SIZE 0x20u
#define STAMP_MAGIC 0x43504258u    /* CPBX */
#define STAMP_VERSION 2u
#define SAVE_FILE "PokemonXD"
#define SLOT_FIRST 0x6000u         /* the file's copies of the save */
#define SLOT_SIZE 0x28000u
#define SLOTS 2
#define ENTRIES 6
#define ENTRY_HEAD 0x20u
#define ENTRY_SIZE (ENTRY_HEAD + EXTRA_SIZE)
#define ENTRY_MAGIC 0x43504245u    /* CPBE */

extern gptr colo_low_alloc(u32 size);
extern void colo_card_path(const char* name, const char* ext, char* out, size_t n);
extern int colo_file_sync(FILE* f);
extern gptr savedataGetStatus(gptr save, u32 kind);
extern void msgctrlSetValue(s32 id, u32 value);
extern gptr GSmsgMakeGScharStr(gptr out, s32 len, u32 msg);
extern void pokemonInitAry(gptr pokemon, u16 count);

static gptr boxes;           /* boxes 9 to 32 */
static int boxes_set;        /* they hold a save's boxes (or a new game's) */
static int tutorial;         /* the PC's tutorial: the original 8 */
static s32 view;             /* the box the PC screen was last on, 0 to 31 */
static u8* put_by;           /* what they held when this card task began */
static u64 put_by_hash;
static u8 stamp_before[STAMP_SIZE];
static u32 nonce;
static u8* kept;             /* with COLO_PC_BOXES=8: what the loaded save's stamp names, for the saves made from it */
static u64 kept_hash;
static int kept_lost;        /* there was no memory for it */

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

static gptr save_now(void) { return rd32(NOW_SAVEDATA); }

/* empty boxes named BOX 9 to BOX 32, as pcboxInit makes the first eight */
static void empty_boxes(void)
{
    memset(G(boxes), 0, EXTRA_SIZE);
    for (int k = 0; k < EXTRA; k++) {
        gptr box = boxes + (u32)k * BOX_SIZE;
        msgctrlSetValue(0x34, (u32)(RETAIL_BOXES + k + 1));
        GSmsgMakeGScharStr(box, 9, BOX_NAME_MSG);
        pokemonInitAry(box + BOX_NAME, BOX_POKEMON);
    }
    boxes_set = 1;
}

static void ensure(void)
{
    if (!boxes) boxes = colo_low_alloc(EXTRA_SIZE);
    if (!boxes_set) empty_boxes();
}

/* the PC of the save in use (0 means it, as in the game's functions) */
static int live_pc(gptr base) { return base == 0 || base == savedataGetStatus(0, 3); }

/* ---- what the decomp's PC functions ask (series-xd/760) ---- */

/* how many boxes the PC has */
s32 colo_xd_pc_box_count(void) { return enabled() && !tutorial ? BOXES : RETAIL_BOXES; }

/* a box (its name, then its 30 Pokemon) of the PC at base (0: the save in use's), or 0 for a box it hasn't */
gptr colo_xd_pc_box(gptr base, s32 box)
{
    if (box < 0 || box >= colo_xd_pc_box_count()) return 0;
    if (box < RETAIL_BOXES) {
        if (!base) base = savedataGetStatus(0, 3);
        return base ? base + (u32)box * BOX_SIZE : 0;
    }
    if (!live_pc(base)) return 0;
    ensure();
    return boxes + (u32)(box - RETAIL_BOXES) * BOX_SIZE;
}

/* a Pokemon's place in a box of the save in use, or 0 */
gptr colo_xd_pc_box_pokemon(s32 box, s32 slot)
{
    gptr b = slot >= 0 && slot < BOX_POKEMON ? colo_xd_pc_box(0, box) : 0;
    return b ? b + BOX_NAME + (u32)slot * POKEMON : 0;
}

/* pcboxInit: a new game's PC (or another save's, left alone) */
void colo_xd_pc_boxes_init(gptr base)
{
    if (!enabled() || !live_pc(base)) return;
    if (!boxes) boxes = colo_low_alloc(EXTRA_SIZE);
    empty_boxes();
    view = 0;
}

/* the PC's tutorial (CmenuPcBox::tutorialPokemonSetup / Recover): only the original 8 while it runs */
void colo_xd_pc_boxes_tutorial(int on) { tutorial = on; }

/* menuPcBoxGetLastViewBox and menuPcBoxSetLastViewBox: the box the PC screen opens on. The save's own field (PCBOX's
 * lastViewBox) keeps 0 to 7, so the original game never opens a box it hasn't; this keeps the box itself */
s32 colo_xd_pc_boxes_last_view(s32 saved)
{
    if (colo_xd_pc_box_count() == RETAIL_BOXES) return saved;   /* (the original game's, or the tutorial's) */
    return view >= 0 && view < BOXES ? view : 0;
}
/* what the save's field takes */
s32 colo_xd_pc_boxes_set_last_view(s32 box)
{
    if (colo_xd_pc_box_count() == RETAIL_BOXES) return box;
    view = box >= 0 && box < BOXES ? box : 0;
    return view < RETAIL_BOXES ? view : 0;
}

/* ---- the file beside the save ---- */

static void boxes_path(char* out, size_t n) { colo_card_path(SAVE_FILE, "boxes", out, n); }

static int entry_valid(const u8* head)
{
    return get32(head) == ENTRY_MAGIC && get32(head + 4) == STAMP_VERSION && get32(head + 12) == EXTRA_SIZE &&
           get32(head + 28) == hash32(head, 28);
}

static int read_entry(u64 h, u8* out)
{
    char p[600]; boxes_path(p, sizeof p);
    FILE* f = fopen(p, "rb");
    if (!f) return 0;
    int found = 0;
    for (int i = 0; i < ENTRIES && !found; i++) {
        u8 head[ENTRY_HEAD];
        if (fseek(f, (long)i * ENTRY_SIZE, SEEK_SET) || fread(head, 1, sizeof head, f) != sizeof head) break;
        if (!entry_valid(head) || get64(head + 16) != h) continue;
        found = fread(out, 1, EXTRA_SIZE, f) == EXTRA_SIZE && hash64(out, EXTRA_SIZE) == h;
    }
    fclose(f);
    return found;
}

/* The boxes put by, into the file: an entry that has them already is made the newest, else they replace the oldest
 * entry (or a free one). The boxes go first and their header after, so a write cut short leaves that entry unreadable
 * and the others as they were. */
static void write_entry(const u8* data, u64 h)
{
    char p[600]; boxes_path(p, sizeof p);
    FILE* f = fopen(p, "r+b");
    if (!f) f = fopen(p, "w+b");
    if (!f) { colo_log("pc boxes: can't write %s\n", p); return; }
    int same = -1, free_entry = -1, oldest = -1;
    u32 newest = 0, oldest_gen = 0;
    for (int i = 0; i < ENTRIES; i++) {
        u8 head[ENTRY_HEAD];
        if (fseek(f, (long)i * ENTRY_SIZE, SEEK_SET) || fread(head, 1, sizeof head, f) != sizeof head || !entry_valid(head)) {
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
    if (same < 0)
        ok = !fseek(f, (long)slot * ENTRY_SIZE + ENTRY_HEAD, SEEK_SET) && fwrite(data, 1, EXTRA_SIZE, f) == EXTRA_SIZE && !fflush(f);
    u8 head[ENTRY_HEAD] = {0};
    put32(head, ENTRY_MAGIC);
    put32(head + 4, STAMP_VERSION);
    put32(head + 8, newest + 1);
    put32(head + 12, EXTRA_SIZE);
    put64(head + 16, h);
    put32(head + 28, hash32(head, 28));
    if (ok) ok = !fseek(f, (long)slot * ENTRY_SIZE, SEEK_SET) && fwrite(head, 1, sizeof head, f) == sizeof head;
    if (colo_file_sync(f)) ok = 0;   /* on the disk before the save that names these boxes (host/card.c) */
    if (fclose(f)) ok = 0;
    if (!ok) colo_log("pc boxes: writing %s failed\n", p);
}

/* ---- the stamp in reserve 1 ---- */

static void make_stamp(u8* s, u64 h)
{
    memset(s, 0, STAMP_SIZE);
    put32(s, STAMP_MAGIC);
    put32(s + 4, STAMP_VERSION << 16 | EXTRA);
    put32(s + 8, ++nonce);
    put64(s + 12, h);
    put32(s + 20, (u32)view);
    put32(s + 28, hash32(s, 28));
}

static int read_stamp(const u8* s, u64* h, s32* v)
{
    if (get32(s) != STAMP_MAGIC || get32(s + 28) != hash32(s, 28) || get32(s + 4) != (STAMP_VERSION << 16 | EXTRA)) return 0;
    *h = get64(s + 12);
    *v = (s32)get32(s + 20);
    return 1;
}

static gptr stamp_of(gptr save) { gptr r = save ? savedataGetStatus(save, RESERVE1) : 0; return r ? r + STAMP_AT : 0; }

/* host/randomizer.c's pack (series-xd/70): the stamp into reserve 1's room of the pack being written, when the save
 * in use has one, and a loaded pack's into the save's reserve 1 (none: zeros) */
void colo_xd_pc_boxes_pack(gptr reserve)
{
    u64 h; s32 v;
    gptr at = stamp_of(save_now());
    if (reserve && at && read_stamp(G(at), &h, &v)) memcpy(G(reserve + STAMP_AT), G(at), STAMP_SIZE);
}
void colo_xd_pc_boxes_unpack(gptr reserve, gptr save)
{
    u64 h; s32 v;
    if (!save) return;
    if (reserve && read_stamp(G(reserve + STAMP_AT), &h, &v)) memcpy(G(save + STAMP_AT), G(reserve + STAMP_AT), STAMP_SIZE);
    else memset(G(save + STAMP_AT), 0, STAMP_SIZE);
}

/* the save in use came from the card: its boxes */
static void loaded(gptr at)
{
    u64 h; s32 v;
    if (!boxes) boxes = colo_low_alloc(EXTRA_SIZE);
    const s32 saved = (s32)rd32(savedataGetStatus(0, 3) + RETAIL_BOXES * BOX_SIZE + 235 * 4);   /* PCBOX's lastViewBox */
    view = saved >= 0 && saved < RETAIL_BOXES ? saved : 0;
    if (!read_stamp(G(at), &h, &v)) { empty_boxes(); return; }
    if (v >= 0 && v < BOXES) view = v;
    u8* data = malloc(EXTRA_SIZE);
    if (data && read_entry(h, data)) {
        memcpy(G(boxes), data, EXTRA_SIZE);
        boxes_set = 1;
        colo_log("pc boxes: boxes 9-32 loaded\n");
    } else {
        empty_boxes();
        colo_log("pc boxes: this save's boxes 9-32 are not in %s.boxes: they are empty\n", SAVE_FILE);
    }
    free(data);
}

static void keep(gptr at)
{
    u64 h; s32 v;
    free(kept);
    kept = NULL;
    kept_lost = 0;
    if (!at || !read_stamp(G(at), &h, &v)) return;
    kept = malloc(EXTRA_SIZE);
    kept_lost = !kept;
    kept_hash = h;
    if (kept && !read_entry(h, kept)) { free(kept); kept = NULL; }
}

/* the memory card task: before it (after = 0) and after it */
void colo_pc_boxes_card(u32 task, int after)
{
    if (!enabled()) {
        if (after && (task == 1 || task == 2)) keep(stamp_of(save_now()));
        return;
    }
    gptr save = save_now();
    gptr at = stamp_of(save);
    if (!after) {
        if (!at) return;
        if (!boxes_set) {   /* no save's boxes yet (the title screen): no stamp, and nothing to write */
            memset(G(at), 0, STAMP_SIZE);
            memcpy(stamp_before, G(at), STAMP_SIZE);
            return;
        }
        if (!put_by) put_by = malloc(EXTRA_SIZE);
        if (!put_by) return;
        memcpy(put_by, G(boxes), EXTRA_SIZE);
        put_by_hash = hash64(put_by, EXTRA_SIZE);
        make_stamp(stamp_before, put_by_hash);
        memcpy(G(at), stamp_before, STAMP_SIZE);
        return;
    }
    if (at && (task == 1 || task == 2) && (memcmp(G(at), stamp_before, STAMP_SIZE) || !boxes_set)) loaded(at);
    free(put_by);
    put_by = NULL;
}

/* host/card.c, before it writes a card file: a copy of the save takes the boxes put by */
void colo_pc_boxes_write(const char* name, s32 off, s32 len)
{
    if (strcmp(name, SAVE_FILE) || off < (s32)SLOT_FIRST || len <= 0) return;
    u32 where = (u32)off - SLOT_FIRST;
    if (where % SLOT_SIZE || where / SLOT_SIZE >= SLOTS) return;
    gptr task = rd32(MEMCARD_STATUS);
    u32 kind = task ? rd32(task) : 0;
    if (kind == 5 || kind == 6 || kind == 7 || kind == 13) return;   /* the card's own pack, written back */
    if (!enabled()) {   /* (the save loaded may have been an auto save, whose boxes are not in this file yet) */
        const gptr at = stamp_of(save_now());
        u64 h; s32 v;
        if (kept && at && read_stamp(G(at), &h, &v) && h == kept_hash) write_entry(kept, h);
        return;
    }
    if (put_by) write_entry(put_by, put_by_hash);
}

/* host/xd/autosavegame.c, between the two calls of colo_pc_boxes_card: in *out a file of its own with the boxes a save
 * body names, or NULL when it names none (or ones that were lost before). 0: they couldn't be had, and the save must not
 * be made */
int colo_pc_boxes_entry(int bank, const u8* body, u8** out, u32* size)
{
    const u8* data = enabled() ? put_by : kept;
    const u64 hash = enabled() ? put_by_hash : kept_hash;
    u64 h; s32 v;
    (void)bank;
    *out = NULL;
    *size = ENTRY_SIZE;
    if (!read_stamp(body + (stamp_of(save_now()) - save_now()), &h, &v)) return !enabled();
    if (!data) return !enabled() && !kept_lost;
    if (h != hash) return 0;
    u8* file = calloc(1, ENTRY_SIZE);
    if (!file) return 0;
    put32(file, ENTRY_MAGIC);
    put32(file + 4, STAMP_VERSION);
    put32(file + 8, 1);
    put32(file + 12, EXTRA_SIZE);
    put64(file + 16, h);
    put32(file + 28, hash32(file, 28));
    memcpy(file + ENTRY_HEAD, data, EXTRA_SIZE);
    *out = file;
    return 1;
}

/* host/xd/shadowtrade.c: boxes 9 to 32 as they are now (the live picture shows them, and a command that can't save puts
 * them back), or NULL with COLO_PC_BOXES=8 */
u8* colo_pc_boxes_extra(u32* size)
{
    *size = 0;
    if (!enabled()) return NULL;
    ensure();
    if (!boxes) return NULL;
    *size = EXTRA_SIZE;
    return G(boxes);
}
