/* Expanded Bag pocket. Leave the original hero structure and all the pockets
 * following it at their retail offsets. Store the full sorted ITEM array in
 * unused save space, including the original items, so the game's own item
 * routines can operate on it directly. Mirror retail items for older builds. */
#include "tmbag.h"
#define CASE_MAGIC 0x544D4201u
enum { CASE_SIZE = TM_CASE_SIZE, RETAIL_BYTES = 64 * 4 };
#define CASE_AT TM_CASE_AT
#if COLO_XD
_Static_assert(CASE_AT >= 0x60 + 0x20 && CASE_AT + CASE_SIZE <= COINS_AT && COINS_AT + COINS_SIZE <= 0x400, "XD reserve 1");
#else
_Static_assert(CASE_AT + CASE_SIZE <= COINS_AT, "Colosseum coin stamp");
#endif

static gptr case_at(void)
{
    const gptr coins = coins_at();
    return coins ? coins - COINS_AT + CASE_AT : 0;
}

static int case_valid(gptr at) { return at && rd32(at) == CASE_MAGIC; }

static u32 retail_stamp(gptr original)
{
    u32 h = CASE_MAGIC;
    for (int i = 0; i < RETAIL_BYTES; i += 4) h = (h ^ rd32(original + i)) * 0x01000193u;
    return h;
}

static gptr retail_pocket(void)
{
    const gptr hero = savedataGetStatus(0, 2);
    return hero ? heroGetStatus(hero, 7, 0) : 0;
}

/* Called by both heroItemGetItemKindToItemAryPtr implementations. Import old
 * saves on first access. If an older build edited retail items, keep extras. */
gptr colo_tm_pocket(gptr original, gptr count)
{
    if (!original || original != retail_pocket()) return original;
    const gptr at = case_at(), items = at + 8;
    if (!at) return original;
    const u32 stamp = retail_stamp(original);
    if (!case_valid(at) || rd32(at + 4) != stamp) {
        u32 extra[TM_EXTRA];
        int n = 0;
        if (case_valid(at)) {
            for (int i = 0; i < TM_SLOTS && n < TM_EXTRA; ++i)
                if (colo_tm_item(rd16(items + i * 4))) extra[n++] = rd32(items + i * 4);
        }
        memset(G(items), 0, TM_SLOTS * 4);
        memcpy(G(items), G(original), RETAIL_BYTES);
        int used = 0;
        while (used < 64 && rd16(items + used * 4)) ++used;
        for (int i = 0; i < n && used < TM_SLOTS; i++) wr32(items + used++ * 4, extra[i]);
        wr32(at, CASE_MAGIC);
        wr32(at + 4, stamp);
    }
    wr16(count, TM_SLOTS);
    return items;
}

static void mirror_tms(void)
{
    const gptr at = case_at();
    if (!case_valid(at)) return;
    const gptr original = retail_pocket();
    if (!original || rd32(at + 4) != retail_stamp(original)) return;
    u32 rows[64] = {0};
    int n = 0;
    for (int i = 0; i < TM_SLOTS && n < 64; ++i) {
        const gptr entry = at + 8 + i * 4;
        const u16 item = rd16(entry);
        if (item && !colo_tm_item(item)) memcpy(&rows[n++], G(entry), 4);
    }
    if (memcmp(G(original), rows, RETAIL_BYTES)) {
        memcpy(G(original), rows, RETAIL_BYTES);
        wr32(at + 4, retail_stamp(original));
    }
}
