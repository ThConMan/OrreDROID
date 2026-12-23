/* XD's part of an auto save (host/autosave.c, host/autosavegame.h): its save as the card has it. That is a pack of the
 * save's sections, one after the other, with a table of where each is and how long, its keys first and four sums, all
 * ciphered (memcard.cpp _memcardDuplicateSaveData_multi, _memcardSaveSetup, _memcard_Encryption). The game draws the keys
 * and the sections' order; here the order is always the same and the keys come from the clock, so that the game's own
 * random numbers go on as they would have. */
#include "../autosavegame.h"
#include <stdio.h>
#include <time.h>

#define BANNER 0x802F4D08u          /* memcard.cpp _memcardBannerImage */
#define HEROMOVE 0x804479F0u        /* heroMove.cpp's HeroMove */
#define EVENT_LIST 0x804E8904u      /* floorEvent.cpp: floor_event_list, and where its length is */
#define EVENT_COUNT 0x804E8900u
#define SAVE_ALLOWED_FLAG 0x3DE     /* what the field menu's SAVE asks */
enum { PACK = 8, SECTIONS = 0xA0, SUMMED = 0x4FFA };

extern u32 gamedatasaveGetStatus(gptr data, s32 kind);
extern void gamedatasaveSetStatus(gptr data, s32 kind, u32 value);
extern gptr savedataGetStatus(gptr save, u32 kind);
extern gptr colo_low_alloc(u32 size);

static void put16(u8* p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static u32 get16(const u8* p) { return (u32)p[0] << 8 | p[1]; }

/* ---- a copy on the card ---- */

static void key_step(u16 k[4])
{
    static const u16 add[4] = {0x43, 0x29, 0x17, 0x13};
    u16 v[4];
    for (int i = 0; i < 4; i++) v[i] = (u16)(k[i] + add[i]);
    for (int i = 0; i < 4; i++) {
        const int at = 4 * i;   /* each key is the four's same four bits, one after the other */
        k[i] = (u16)((v[0] >> at & 15) | (v[1] >> at & 15) << 4 | (v[2] >> at & 15) << 8 | (v[3] >> at & 15) << 12);
    }
}

/* each halfword after the keys with a key added (or taken away) */
static void cipher(u8* pack, int sign)
{
    u16 k[4];
    for (int i = 0; i < 4; i++) k[i] = (u16)get16(pack + i * 2);
    for (u32 at = 8; at < BODY; at += 8) {
        for (u32 i = 0; i < 4; i++) put16(pack + at + i * 2, get16(pack + at + i * 2) + (u32)(sign * k[i]));
        key_step(k);
    }
}

/* the sums of a pack not ciphered: 4, each of a quarter of it, kept last first and each low half first */
static void sums(const u8* pack, u32 out[4])
{
    for (u32 part = 0; part < 4; part++) {
        out[part] = 0;
        for (u32 i = part * SUMMED; i < (part + 1) * SUMMED; i++) if (i < 4 || i >= 12) out[part] += get16(pack + i * 2);
    }
}
static u8* sum_at(u8* pack, u32 part) { return pack + (10 - part * 2) * 2; }

int colo_autosave_copy_head(const u8 h[0x20]) { return h[0] == 1 && h[1] == 1 && h[2] == 1; }
u32 colo_autosave_copy_count(const u8 h[0x20]) { return colo_autosave_copy_head(h) && (s32)get32(h + 4) > 0 ? get32(h + 4) : 0; }

/* (its 4 bytes; the rest of the first 0x2000 is zeros too, and the file was made of zeros: host/card.c) */
int colo_autosave_copy_blank(const u8* c)
{
    if (get32(c) != 0x01010100) return 0;
    for (u32 k = 4; k < COPY; k++) if (c[k]) return 0;
    return 1;
}

int colo_autosave_copy_whole(u8* copy)
{
    u8* const pack = copy + PACK;
    u32 sum[4];
    if (!colo_autosave_copy_count(copy)) return 0;
    cipher(pack, -1);
    sums(pack, sum);
    for (u32 i = 0; i < 4; i++) if ((get16(sum_at(pack, i)) | get16(sum_at(pack, i) + 2) << 16) != sum[i]) return 0;
    return 1;
}

void colo_autosave_make(const ColoAutoJob* j, u8* file)
{
    const time_t t = time(NULL);
    struct tm d;
    char date[32];
    localtime_r(&t, &d);
    snprintf(date, sizeof date, "SAVE FILE %02d/%02d/%04d", d.tm_mon + 1, d.tm_mday, d.tm_year + 1900);   /* (memcard.cpp, task state 17) */
    memcpy(file + 0x20, date, strlen(date));
    memcpy(file + 0x40, G(BANNER), 0x1800);
    memcpy(file + 0x1840, G(GAME_CARD_ICON), 0x2200);
    u8* const copy = file + HEAD, * const pack = copy + PACK;
    copy[0] = copy[1] = copy[2] = 1;
    put32(copy + 4, j->count);
    memcpy(pack, j->body, BODY);
    u32 sum[4];
    sums(pack, sum);
    for (u32 i = 0; i < 4; i++) { put16(sum_at(pack, i), sum[i]); put16(sum_at(pack, i) + 2, sum[i] >> 16); }
    cipher(pack, 1);
    for (int i = 1; i < COPIES; i++) memcpy(file + HEAD + i * COPY, file + HEAD, COPY);
}

/* ---- the save in use ---- */

/* a section: savedataGetStatus's kind, where the table has its place and its size, and the size and the room it takes */
typedef struct { u32 kind, place, size_at, size, room; } Section;
static const Section sections[] = {
    {1, 0x38, 0x18, 0x88, 0xA0}, {2, 0x3C, 0x1A, 0x978, 0x990}, {3, 0x40, 0x1C, 0xBC50, 0xBC60}, {10, 0x44, 0x1E, 0x4A, 0x60},
    {11, 0x48, 0x20, 0xCC, 0xE0}, {12, 0x4C, 0x22, 0x1774, 0x1790}, {14, 0x50, 0x24, 0x364, 0x380}, {15, 0x54, 0x26, 0x2400, 0x2410},
    {23, 0x58, 0x28, 0x6B4, 0x6D0}, {16, 0x5C, 0x2A, 0xB, 0x20}, {22, 0x74, 0x36, 0xC800, 0xC810},
    {17, 0x60, 0x2C, 0x400, 0x410},   /* the port's stamps are in it (series-xd/70): the room takes all of it */
    {18, 0x64, 0x2E, 0x1A0, 0x810},   /* the Items pocket's 100 slots (host/itemspocket.c, series-xd/939) */
    {19, 0x68, 0x30, 0, 0x1010}, {20, 0x6C, 0x32, 0, 0x2010}, {21, 0x70, 0x34, 0x2298, 0x22B0},
};
/* (these three are the game's spare ones: the table has their size, and nothing else is in them) */
static u32 told_size(const Section* s) { return s->kind == 18 ? 0x800 : s->kind == 19 ? 0x1000 : s->kind == 20 ? 0x2000 : s->size; }

static void make_pack(u8* pack)
{
    const u64 key = ((u64)time(NULL) * 0x9E3779B97F4A7C15ull) ^ (u64)clock();
    put32(pack, (u32)(key >> 32));
    put32(pack + 4, (u32)key);
    put16(pack + 0x78, savedataGetStatus(0, 7) * 4);   /* the flags' sizes, in words */
    put16(pack + 0x7A, savedataGetStatus(0, 8) * 4);
    put16(pack + 0x7C, savedataGetStatus(0, 9) * 4);
    put16(pack + 0x7E, savedataGetStatus(0, 0x19) * 4);
    put16(pack + 0x82, savedataGetStatus(0, 0x1C) * 4);
    u32 at = 0;
    for (u32 i = 0; i < sizeof sections / sizeof *sections; i++) {
        const Section* s = &sections[i];
        put16(pack + s->place, at);
        put16(pack + s->place + 2, at >> 16);
        put16(pack + s->size_at, told_size(s));
        if (s->size) memcpy(pack + SECTIONS + at, G(savedataGetStatus(0, s->kind)), s->size);
        at += s->room;
    }
}

/* the floor's own state (its scripts and people), as floorMakeSaveData has it for SAVE: a block of the game's heap */
static int floor_state(void)
{
    extern u8 floorMakeSaveData(gptr data, gptr size);
    extern void GSmemFree(gptr p);
    static gptr out;
    if (!out) out = colo_low_alloc(16);
    if (!out) return 0;
    wr32(out, 0);
    wr32(out + 4, 0);
    floorMakeSaveData(out, out + 4);
    const gptr data = rd32(out);
    const u32 size = rd32(out + 4), room = savedataGetStatus(0, 26);
    const int ok = data && size && size <= room;
    if (ok) memcpy(G(savedataGetStatus(0, 22)), G(data), size);
    else colo_log("auto save: the floor's state can't be had (%u bytes of %u)\n", size, room);
    if (data) GSmemFree(data);
    return ok;
}

/* as menuSaveLoad.cpp's save, host/xd/shadowtrade.c's __wrap_memcardTaskCall and the memory card task do, one after the
 * other. (The task also asks the room's script for "anywaysave_callback" first: no room on the disc has one.) */
int colo_autosave_take(ColoAutoJob* j)
{
    extern void colo_form_rows_card(u32 task, int after), colo_pc_boxes_card(u32 task, int after);
    extern int colo_pc_boxes_entry(int bank, const u8* body, u8** out, u32* size);
    extern int colo_shadowtrade_entry(u8** out, u32* size);
    extern u32 floorGetNextFloorID(void);
    extern void _ZN4Hero13setRestertPosEv(gptr hero);   /* Hero::setRestertPos */
    extern s32 CARDGetSerialNo(s32 chan, gptr serial);
    const gptr game = savedataGetStatus(0, 1);
    gamedatasaveSetStatus(0, 5, floorGetNextFloorID());
    _ZN4Hero13setRestertPosEv(savedataGetStatus(0, 2));
    if (!floor_state()) return 0;
    extern void colo_items_pocket_card(int after);
    colo_items_pocket_card(0);   /* the Items pocket's 100 slots into the save (host/itemspocket.c) */
    colo_form_rows_card(4, 0);
    colo_pc_boxes_card(4, 0);
    int ok = colo_shadowtrade_entry(&j->beside[1].bytes, &j->beside[1].size);
    u32 sum = 0;
    for (u32 i = 0; i < 0x600; i++) sum += rd32(0x80001800u + i * 4);
    CARDGetSerialNo(0, game + 8);   /* the card's serial number, which the save is checked against (gamedatasaveBiosSetMemcardID) */
    gamedatasaveSetStatus(0, 4, gamedatasaveGetStatus(0, 4) + 1);
    gamedatasaveSetStatus(0, 0xC, sum);
    gamedatasaveSetStatus(0, 0xD, 3 + (j->count >> 24) + (j->count >> 16 & 255) + (j->count >> 8 & 255) + (j->count & 255));   /* the copy's first 8 bytes */
    make_pack(j->body);
    ok = colo_pc_boxes_entry(0, G(rd32(AUTOSAVE_SAVE)), &j->beside[0].bytes, &j->beside[0].size) && ok;
    colo_pc_boxes_card(4, 1);
    colo_form_rows_card(4, 1);
    colo_items_pocket_card(1);
    return ok;
}

u32 colo_autosave_place(void)
{
    extern u32 floorGetPlaceName(u32 id);
    extern s32 GSfloorGetCurrent(void);
    return floorGetPlaceName((u32)GSfloorGetCurrent());
}

/* ---- when ---- */

/* something of the room's starts now, before the field menu would open (heroMove.cpp heroMoveMain): a script asked for, an
 * event the player stepped into that has a script (floorEvent.cpp floorEventExecScript), a thing that moves, a fade */
static int room_acts(void)
{
    extern s32 gimmickBoxIsGimmickMoving(void);
    extern s8 fadeCheck(u8 wait);
    extern s32 GSfloorGetCurrent(void);
    if (rd32(HEROMOVE + 0x3B4) || (s32)rd32(HEROMOVE + 0x3A8) > 0 || (u8)gimmickBoxIsGimmickMoving() || fadeCheck(0)) return 1;
    static const struct { u32 count, events; u8 type; } lists[3] = {{0x638, 0x3C8, 3}, {0x640, 0x568, 2}, {0x63C, 0x498, 1}};
    const gptr list = rd32(EVENT_LIST), counted = rd32(EVENT_COUNT);
    const u32 n = list && counted ? rd32(counted) : 0, floor = (u32)GSfloorGetCurrent();
    for (int k = 0; k < 3; k++)
        for (u32 i = 0; i < rd32(HEROMOVE + lists[k].count) && i < 4; i++) {
            const u32 id = rd16(HEROMOVE + lists[k].events + i * 0x34 + 0x30);
            for (u32 e = 0; e < n; e++) {
                const gptr at = list + e * 0x1C;
                if (rd16(at + 2) == floor && rd8(at) == lists[k].type && rd32(at + 4) == id && rd32(at + 8)) return 1;
            }
        }
    return 0;
}

int colo_autosave_can(void)
{
    extern s32 GSflagTest(u32 id);
    extern int colo_xd_field_floor(void);
    return colo_xd_field_floor() && GSflagTest(SAVE_ALLOWED_FLAG) && !room_acts();
}

/* each frame of the field's script, before the hero moves (host/xd/warp.c) */
void colo_xd_autosave_field(void)
{
    extern int colo_xd_free_to_walk(void);
    extern s32 GSfloorGetCurrent(void);
    static s32 floor = -1;
    const s32 here = GSfloorGetCurrent();
    if (here != floor) { floor = here; colo_autosave_changed(1); }
    colo_autosave_field(colo_xd_free_to_walk());
}
