/* A bigger Items pocket, a port feature: the bag's Items pocket holds 100 kinds of item instead of Colosseum's 20 or
 * XD's 30 (the port's later-generation items fill it fast). Stacks keep the game's own cap (99 in Colosseum, 999 in XD).
 *
 * The game asks heroItemGetItemKindToItemAryPtr for a pocket's slots and how many there are, wherever it walks one
 * (patches/series/939-items-pocket.patch, series-xd/939-xd-items-pocket.patch): for the Items pocket of the save in
 * use it gets the 100 slots here (colo_items_pocket), which every bag, shop, PC and battle function then uses.
 *
 * The 100 slots live in the save, so they go wherever the save goes (every copy on the card, a backup the game falls
 * back to, online co-op's copy of the body), in a block of HEAD + 100 slots (0x1A0 bytes):
 * - Colosseum: the save body at 0x1DA00, in the part no section owns (the last section ends at 0x1C467), before the
 *   expanded TM case (0x1DC00, host/gamecorner_case.h) and the stamps after it. The game copies that part whole, but
 *   doesn't clear it for a new save, so savedataCreate does (colo_items_pocket_created).
 * - XD: the save's reserve 2 (savedataGetStatus 0x12, 0x800 bytes), which nothing else uses (reserve 1 has the
 *   stamps and the TM case). XD clears it for a new save, and the card's pack has room for it but copies nothing in
 *   or out, so series-xd/939 calls colo_xd_items_pocket_pack and _unpack to put the block there and back.
 * The block's head (big-endian): "CITM", version 1 << 16 | 100 (the slots), an FNV-1a hash of the save's own slots
 * as this last wrote them, and an FNV-1a check of the first 12 bytes.
 *
 * The save's own slots (the original 20 or 30) are always the first slots of the 100, so a save stays one the
 * original game (and a build without this) reads, with what is past them kept aside. A sync makes them match: each
 * frame, before and after every memory card task, and each time the game asks for the pocket. When the save's own
 * slots are not what this last wrote (the save was played in the original game or another build, or a load put
 * them back mid-frame), they are taken as they are, and the slots past them keep what they held: an item that is in
 * both is put together, up to the game's cap. No block (a save from before this) is the save's own slots alone.
 * In XD the slots past the save's own don't outlive a save written by the original game or a build without this: those
 * leave reserve 2's room in the pack as noise, so the block is gone. Colosseum's body is copied whole and keeps it.
 *
 * A battle plays with a copy of the save's hero (heroBiosCopy), and its result is copied back after: the copy has the
 * 100 slots too, kept here (a copy's own slots are not touched, so they say whether it is still that copy), and they
 * go back into the save with it (colo_items_pocket_copied). Any other hero keeps the original size.
 * COLO_ITEMS_POCKET=0 plays with the original pocket: the slots past it are then neither shown nor changed, and still
 * saved, so turning it on again brings them back. */
#include "colo.h"
#include "tmbag.h"
#include <stdlib.h>
#include <string.h>

#define SLOTS 100
#define SLOT 4u                    /* an item's id (u16) and how many (u16) */
#define HEAD 0x10u
#define BLOCK (HEAD + SLOTS * SLOT)
#define MAGIC 0x4349544Du          /* CITM */
#define VERSION 1u
#if COLO_XD
#define RETAIL 30
#define STACK 999
#define RESERVE2 0x12u             /* savedataGetStatus's reserve 2 (the TM case is in reserve 1) */
#define RESERVE2_SIZE 0x800u
#define BLOCK_AT 0x0u              /* in reserve 2 */
_Static_assert(BLOCK_AT + BLOCK <= RESERVE2_SIZE, "XD reserve 2");
#else
#define RETAIL 20
#define STACK 99
#define CURRENT_SAVE 0x8047ADB8u   /* lbl_8047ADB8: the save in use */
#define BLOCK_AT 0x1DA00u          /* in the save body */
_Static_assert(BLOCK_AT > 0x1C467 && BLOCK_AT + BLOCK <= TM_CASE_AT, "Colosseum: after the last section, before the TM case");
#endif

extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern gptr colo_low_alloc(u32 size);
extern gptr savedataGetStatus(gptr save, u32 kind);

static int in_card;                /* a memory card task is running: the save may be half loaded */

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_ITEMS_POCKET"); on = !(e && atoi(e) == 0); }
    return on;
}

static u32 hash32(const u8* p, size_t n)
{
    u32 h = 0x811C9DC5u;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

/* the save's block: in Colosseum's body, in XD's reserve 2 (savedataGetStatus 0x12's own, given as save) */
static gptr block_of(gptr save) { return save ? save + BLOCK_AT : 0; }
#if COLO_XD
static gptr current_block(void) { return block_of(savedataGetStatus(0, RESERVE2)); }
#else
static gptr current_block(void) { return block_of(rd32(CURRENT_SAVE)); }
#endif

static int valid(gptr block)
{
    return rd32(block) == MAGIC && rd32(block + 4) == (VERSION << 16 | SLOTS) && rd32(block + 12) == hash32(G(block), 12);
}

static void write_head(gptr block, u32 retail_hash)
{
    wr32(block, MAGIC);
    wr32(block + 4, VERSION << 16 | SLOTS);
    wr32(block + 8, retail_hash);
    wr32(block + 12, hash32(G(block), 12));
}

/* The save's own slots changed outside: an item past them that is also in them is put together with it, up to the
 * cap, and the slots are closed up, in order. */
static void merge(gptr slots)
{
    for (u32 k = RETAIL; k < SLOTS; k++) {
        const gptr more = slots + k * SLOT;
        const u16 id = rd16(more);
        u32 left = rd16(more + 2);
        for (u32 j = 0; j < RETAIL && id && left; j++) {
            const gptr own = slots + j * SLOT;
            const u32 have = rd16(own + 2);
            if (rd16(own) != id || have >= STACK) continue;
            const u32 moved = left < STACK - have ? left : STACK - have;
            wr16(own + 2, (u16)(have + moved));
            left -= moved;
        }
        wr16(more + 2, (u16)left);
    }
    u32 to = 0;
    for (u32 k = 0; k < SLOTS; k++) {
        const u32 slot = rd32(slots + k * SLOT);
        if (slot >> 16 && slot & 0xFFFF) wr32(slots + to++ * SLOT, slot);
    }
    memset(G(slots + to * SLOT), 0, (SLOTS - to) * SLOT);
}

/* the save in use's 100 slots, with its own slots (retail: heroGetStatus 4 of the save in use) made the first of them
 * (0 for none: no save, or turned off) */
static gptr sync_with(gptr retail)
{
    const gptr block = current_block();
    if (!enabled() || !retail || !block) return 0;
    const gptr slots = block + HEAD;
    if (in_card) return valid(block) ? slots : 0;
    if (!valid(block)) {
        memset(G(slots), 0, SLOTS * SLOT);
        memcpy(G(slots), G(retail), RETAIL * SLOT);
    } else if (rd32(block + 8) != hash32(G(retail), RETAIL * SLOT)) {
        memcpy(G(slots), G(retail), RETAIL * SLOT);
        merge(slots);
    } else if (!memcmp(G(retail), G(slots), RETAIL * SLOT)) {
        return slots;   /* as this last wrote them */
    }
    memcpy(G(retail), G(slots), RETAIL * SLOT);
    write_head(block, hash32(G(retail), RETAIL * SLOT));
    return slots;
}
static gptr sync_save(void) { return sync_with(heroGetStatus(0, 4, 0)); }

/* Copies of the save's hero (a battle's), each with its 100 slots and a hash of its own slots as they were copied */
#define COPIES 8
typedef struct { gptr hero; u32 retail_hash; } Copy;
static Copy copies[COPIES];
static gptr copy_room;             /* every copy's slots, in one piece: colo_low_alloc hands out 64 KiB and a guard at the least */
static u32 next_copy;

static gptr slots_of(const Copy* c) { return copy_room + (u32)(c - copies) * SLOTS * SLOT; }

static u32 retail_hash(gptr hero) { return hash32(G(heroGetStatus(hero, 4, 0)), RETAIL * SLOT); }

/* the copy a hero is, if it still is one (its own slots as they were copied) */
static Copy* copy_of(gptr hero)
{
    for (u32 i = 0; i < COPIES; i++)
        if (hero && copies[i].hero == hero) return copies[i].retail_hash == retail_hash(hero) ? &copies[i] : NULL;
    return NULL;
}

static void forget(gptr hero)
{
    for (u32 i = 0; i < COPIES; i++)
        if (copies[i].hero == hero) copies[i].hero = 0;
}

/* heroBiosCopy, after it copies src into dst: a copy of the save's hero (or of a copy) gets its 100 slots, and a
 * copy copied back into the save's hero gives the save its 100 slots */
void colo_items_pocket_copied(gptr dst, gptr src)
{
    if (!enabled()) return;
    const gptr live = savedataGetStatus(0, 2);
    if (!live) return;
    const Copy* from = src == live ? NULL : copy_of(src);
    const gptr slots = src == live ? sync_save() : from ? slots_of(from) : 0;
    if (dst == live) {
        const gptr block = current_block(), retail = heroGetStatus(0, 4, 0);
        if (slots && block && !in_card) {
            memcpy(G(block + HEAD), G(slots), SLOTS * SLOT);
            memcpy(G(retail), G(slots), RETAIL * SLOT);
            write_head(block, hash32(G(retail), RETAIL * SLOT));
        }
        return;
    }
    forget(dst);
    if (!slots) return;
    Copy* c = NULL;   /* a free one, else the oldest but the one copied from */
    for (u32 i = 0; i < COPIES && !c; i++)
        if (!copies[i].hero) c = &copies[i];
    while (!c || c == from) c = &copies[next_copy++ % COPIES];
    if (!copy_room) copy_room = colo_low_alloc(COPIES * SLOTS * SLOT);
    memcpy(G(slots_of(c)), G(slots), SLOTS * SLOT);
    memcpy(G(heroGetStatus(dst, 4, 0)), G(slots), RETAIL * SLOT);
    c->hero = dst;
    c->retail_hash = retail_hash(dst);
}

/* heroItemGetItemKindToItemAryPtr's Items pocket: the 100 slots when it is the save in use's (its own slots, as the
 * game found them) or a copy's, else 0 and the game keeps its own */
gptr colo_items_pocket(gptr items)
{
    if (!items) return 0;
    if (items == heroGetStatus(0, 4, 0)) return sync_with(items);
    for (u32 i = 0; i < COPIES; i++) {
        const Copy* c = &copies[i];
        if (c->hero && heroGetStatus(c->hero, 4, 0) == items) return c->retail_hash == retail_hash(c->hero) ? slots_of(c) : 0;
    }
    return 0;
}

/* every frame */
void colo_items_pocket_sync(void) { sync_save(); }

/* Around each memory card task (after = 0 before it, 1 after it): no sync while it runs. Only tasks 1 to 3 load the
 * card into the save in use, and what calls 3 (the overwrite question) puts the whole save body back after it. */
void colo_items_pocket_card(int after)
{
    if (!after) {
        sync_save();
        in_card = 1;
        return;
    }
    in_card = 0;
    const gptr slots = sync_save();
    if (slots) {
        u32 kinds = 0;
        while (kinds < SLOTS && rd16(slots + kinds * SLOT)) kinds++;
        colo_log("items pocket: %u kinds after the memory card task\n", kinds);
    }
}

#if COLO_XD
static void copy_block(gptr to, gptr from)
{
    if (from && valid(from)) memcpy(G(to), G(from), BLOCK);
    else memset(G(to), 0, BLOCK);
}

/* series-xd/939: the block into reserve 2's room of the pack being written (none: zeros), and a loaded pack's into the
 * save's reserve 2 (none: zeros, so the save's own slots are the pocket). It goes as it is, with no sync: the pack has
 * the save's own slots as they are now too, so the two match, with the pocket turned off as well. */
void colo_xd_items_pocket_pack(gptr reserve)
{
    if (reserve) copy_block(block_of(reserve), current_block());
}
void colo_xd_items_pocket_unpack(gptr reserve, gptr save)
{
    if (save) copy_block(block_of(save), block_of(reserve));
}
#else
/* savedataCreate: a save made afresh has none of a save before it */
void colo_items_pocket_created(gptr save)
{
    if (save) memset(G(block_of(save)), 0, BLOCK);
}
#endif
