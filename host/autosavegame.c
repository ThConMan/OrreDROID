/* Colosseum's part of an auto save (host/autosave.c, host/autosavegame.h): its save as the card has it (the game's own
 * format: memcard.c memcardSaveSetup, fn_801CBE44) */
#include "autosavegame.h"

#define BANNER 0x802758E8u          /* memcard.c sMemcardBanner, sMemcardIcon */
#define ICON 0x802770E8u
enum { HASHED = 0x1DFD8, HASH_AT = 0x1DFEC };

extern u32 gamedatasaveGetStatus(gptr data, s32 kind);
extern void gamedatasaveSetStatus(gptr data, s32 kind, u32 value);
extern gptr savedataGetStatus(gptr save, u32 kind);

static void sha1(const u8* data, u32 size, u8 out[20])
{
    u32 h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    const u32 whole = size / 64 * 64, rest = size - whole, tail = rest < 56 ? 64 : 128;
    u8 last[128] = {0};
    memcpy(last, data + whole, rest);
    last[rest] = 0x80;
    put32(last + tail - 8, size >> 29);
    put32(last + tail - 4, size << 3);
    for (u32 at = 0; at < whole + tail; at += 64) {
        const u8* p = at < whole ? data + at : last + (at - whole);
        u32 w[80];
        for (int i = 0; i < 16; i++) w[i] = get32(p + i * 4);
        for (int i = 16; i < 80; i++) { const u32 x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = x << 1 | x >> 31; }
        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            const u32 f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
            const u32 k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            const u32 t = (a << 5 | a >> 27) + f + e + k + w[i];
            e = d; d = c; c = b << 30 | b >> 2; b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 5; i++) put32(out + i * 4, h[i]);
}

/* one copy of the save as the card has it: its head, the save, 20 bytes of nothing, and the hash; from the 0x18th byte
 * each 20 bytes are covered with the hash of the 20 before, the first with the whole's */
static void seal(u8* copy, u32 count)
{
    u8 key[20];
    copy[0] = copy[1] = 1; copy[2] = copy[3] = 0;
    put32(copy + 4, count);
    memset(copy + 0x20, 0, 4);
    memset(copy + 0x0C, 0, 4);
    sha1(copy, HASHED, copy + HASH_AT);
    memcpy(key, copy + HASH_AT, 20);
    for (int i = 0; i < 20; i++) key[i] = (u8)~key[i];
    for (u32 at = 0x18; at < HASHED; at += 20) {
        for (int i = 0; i < 20; i++) copy[at + (u32)i] ^= key[i];
        sha1(copy + at, 20, key);
    }
    memset(copy + HASHED, 0, 20);
    u32 sum = 0;
    for (int i = 0; i < 8; i++) sum += get32(copy + i * 4);
    put32(copy + 0x0C, (u32)-(s32)sum);
}

/* a copy as the card has it is whole: its head's sum, and its hash once uncovered (what the game looks at to load one) */
int colo_autosave_copy_whole(u8* copy)
{
    u8 key[20], next[20], hash[20];
    u32 sum = 0;
    for (int i = 0; i < 8; i++) sum += get32(copy + i * 4);
    if (sum || copy[0] != 1 || copy[1] != 1 || (s32)get32(copy + 4) <= 0) return 0;
    for (int i = 0; i < 20; i++) key[i] = (u8)~copy[HASH_AT + i];
    for (u32 at = 0x18; at < HASHED; at += 20) {
        sha1(copy + at, 20, next);
        for (int i = 0; i < 20; i++) copy[at + (u32)i] ^= key[i];
        memcpy(key, next, 20);
    }
    memset(copy + 0x0C, 0, 4);
    sha1(copy, HASHED, hash);
    return !memcmp(hash, copy + HASH_AT, 20);
}

int colo_autosave_copy_head(const u8 h[0x20])
{
    u32 sum = 0;
    for (int k = 0; k < 8; k++) sum += get32(h + k * 4);
    return !sum && h[0] == 1 && h[1] == 1;
}

u32 colo_autosave_copy_count(const u8 h[0x20]) { return colo_autosave_copy_head(h) && (s32)get32(h + 4) > 0 ? get32(h + 4) : 0; }

/* (its 4 bytes, their sum, and then nothing at all) */
int colo_autosave_copy_blank(const u8* c)
{
    if (get32(c) != 0x01010000 || get32(c + 12) != 0xFEFF0000) return 0;
    for (u32 k = 4; k < COPY; k++) if (c[k] && k != 12 && k != 13) return 0;
    return 1;
}

void colo_autosave_make(const ColoAutoJob* j, u8* file)
{
    memcpy(file + 0x20, "SAVE FILE", 9);   /* what the memory card screen shows (memcard.c, task state 17) */
    memcpy(file + 0x40, G(BANNER), 0x1800);
    memcpy(file + 0x1840, G(ICON), 0x2200);
    memcpy(file + HEAD + 8, j->body, BODY);
    seal(file + HEAD, j->count);
    for (int i = 1; i < COPIES; i++) memcpy(file + HEAD + i * COPY, file + HEAD, COPY);
}

int colo_autosave_can(void) { extern int colo_save_anywhere_can_save(void); return colo_save_anywhere_can_save(); }

u32 colo_autosave_place(void)
{
    extern gptr floorDataBiosGetCurrentPtr(void);
    extern u32 floorDataBiosGetPlaceName(gptr floor);
    const gptr floor = floorDataBiosGetCurrentPtr();
    return floor ? floorDataBiosGetPlaceName(floor) : 0;
}

/* as std235_menuShowSaveMenu, host/test.c's __wrap_fn_801D0748 and memcardSaveSetup do, one after the other */
int colo_autosave_take(ColoAutoJob* j)
{
    extern int colo_save_anywhere_stamp(void);
    extern void colo_form_rows_card(u32 task, int after), colo_pc_boxes_card(u32 task, int after);
    extern int colo_pc_boxes_entry(int bank, const u8* body, u8** out, u32* size);
    extern int colo_shadowtrade_entry(u8** out, u32* size);
    extern u32 heroMoveIsMember(s32 member);
    extern void heroSetStatus(gptr hero, u32 kind, u32 value);
    extern u16 fn_8006A718(s32 save);
    extern void savedataBattleSetSavedHero(gptr battle, gptr hero);
    heroSetStatus(0, 0x18, heroMoveIsMember(1) != 0);
    if (!colo_shadowtrade_entry(&j->beside[2].bytes, &j->beside[2].size) || !colo_save_anywhere_stamp()) return 0;
    int ok = 1;
    extern void colo_items_pocket_card(int after);
    colo_items_pocket_card(0);   /* the Items pocket's 100 slots into the save (host/itemspocket.c) */
    colo_form_rows_card(4, 0);
    colo_pc_boxes_card(4, 0);
    const u32 saves = gamedatasaveGetStatus(0, 4);
    if (!saves && fn_8006A718(0) == 1) savedataBattleSetSavedHero(savedataGetStatus(0, 14), 0);
    gamedatasaveSetStatus(0, 4, saves + 1);
    memcpy(j->body, G(rd32(AUTOSAVE_SAVE)), BODY);
    for (int i = 0; i < 2; i++) ok = colo_pc_boxes_entry(i, j->body, &j->beside[i].bytes, &j->beside[i].size) && ok;
    colo_pc_boxes_card(4, 1);
    colo_form_rows_card(4, 1);
    colo_items_pocket_card(1);
    return ok;
}
