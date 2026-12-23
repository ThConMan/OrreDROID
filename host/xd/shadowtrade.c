/* Shadowtrade and live Pokemon, XD's half (host/shadowtrade_io.c has the files, shadowtrade-work/SPEC.md the protocol;
 * host/shadowtrade.c is Colosseum's). With the launcher link (COLO_LINK):
 *
 * The live picture: from the field script's per-frame native (heroMoveMain, wrapped in host/xd/warp.c) the save buffer in use as
 * it is in memory (now_savedata_ptr, normally pokecolo_savedata, 0x287D0 bytes: the launcher reads its sections at their
 * memory offsets), and a table of each Shadow id's record (status, where, sub, heart gauge) read with the game's own
 * DarkPokemon functions. Outside the field the frame hook (GSgfxRender, host/xd/presence.c) refreshes its header alone.
 *
 * A command: read when the player is free to walk on a field floor and the story lets the game save (flag 0x3DE, what
 * the field menu's SAVE asks). A take finds the Pokemon by identity (species, trainer id, personality), checks it is a
 * Shadow Pokemon now (an id, its record snagged and not purified), never id 73 (XD-001), and from the party that another
 * Pokemon able to fight stays; removes it (the party closes up as the PC does, temochiPokemonDelShift; a box slot is
 * cleared with pokemonInit); marks its record traded away (where 5, as the game's own trade does); and saves as the field
 * menu's SAVE does (memcard task 4, which keeps the player's place). A give checks the bytes, says "ok already" for one
 * the save holds already, writes the record given for its id, places it raw in the party (heroAddPokemon) or a box
 * (pcboxAddPokemon, which heals it) and sets the record's where to that place, and saves. A save that fails puts
 * everything back. The save count is the memory card task's (f2c: the count it loaded, or wrote last).
 *
 * Test aids (COLO_SHADOWTRADE_TEST, words): "faint" makes the party's Pokemon but Shadow ones faint on the first field
 * frame (for the party rule; never with a command that saves); "failsave" makes a command's save fail; "log" logs every live picture sent.
 * COLO_SHADOWTRADE_SAVE_AT=retrace saves the game once, as a command does, at the first safe moment after that retrace. */
#include "../shadowtrade.h"
#include "../arrival.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOW_SAVEDATA 0x804EB6F8u     /* now_savedata_ptr */
#define MEMCARD_STATUS 0x804EB6ECu   /* _memcardStatusPtr (f2c at +0x2C: the save count) */
#define SAVE_BODY 0x287D0u           /* pokecolo_savedata */
#define POKEMON 0xC4u
#define BOXES 32                     /* the PC's boxes at most (host/xd/pcboxes.c: 8 with COLO_PC_BOXES=8) */
#define BOX_SIZE 0x170Cu
#define SPECIES_MAX 411
#define DARK_MAX 0x53
#define DARK_RECORDS 0x80
#define LUGIA 73                     /* XD-001: the chamber purifies it only as Lugia (host/randomizer.c) */
#define FLOORDATA_PTR 0x804E8A34u
#define FLOORDATA_NUM_PTR 0x804E8A30u
#define SAVE_ALLOWED_FLAG 0x3DE
#define PLAY_TIME 0xD0               /* gamedata (+0xA0), its GamedataSave (+8) +0x28: the play time, an f64 */

extern gptr savedataGetStatus(u32 index, u32 type);
extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern gptr heroBiosGetPokemonPtr(gptr hero, u32 index);
extern u8 heroAddPokemon(gptr hero, gptr pokemon);
extern u8 pokemonCheckValid(gptr pokemon);
extern u8 pokemonBiosGetTamagoFlag(gptr pokemon);
extern u16 pokemon_GetHp(gptr pokemon);
extern void pokemonInit(gptr pokemon);
extern s32 pcboxAddPokemon(gptr base, gptr pokemon, s8 box);
extern gptr darkPokemonGetDarkPokemon(u32 id);
extern s32 _ZNK11DarkPokemon9getStatusEv(gptr record);
extern void _ZNK11DarkPokemon8getPlaceER16darkPokemonWhereRh(gptr record, gptr where, gptr sub);
extern void _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(gptr record, s32 where, u8 sub);
extern s32 _ZNK11DarkPokemon18getDarkPointDirectEv(gptr record);
extern s32 GSflagTest(u32 id);
extern s32 GSfloorGetCurrent(void);
extern u32 floorGetNextFloorID(void);
extern void gamedatasaveSetStatus(gptr save, u32 kind, u32 value);
extern s32 memcardTaskCall(s32 kind, s32 type, s32 arg);
extern void heroMoveInitEvent(void);
extern void heroMoveTermEvent(void);
extern void heroMoveSetColision(s32 on);
extern void GSthreadSwitch(void);
extern int colo_xd_free_to_walk(void);

extern u32 VIGetRetraceCount(void);
static int in_memory, new_game;
static gptr scratch, place_buf;
static u8 *undo_body, *undo_extra;

static gptr save_now(void) { return rd32(NOW_SAVEDATA); }
static gptr hero(void) { return save_now() ? savedataGetStatus(0, 2) : 0; }
static u32 trainer_id(void) { gptr h = hero(); return h ? heroGetStatus(h, 2, 0) : 0; }
static u32 save_count(void)
{
    gptr m = rd32(MEMCARD_STATUS);
    return new_game || !m ? 0 : rd32(m + 0x2C);
}

/* ---- the save's Pokemon ---- */

static gptr party(int i) { gptr h = hero(); return h ? heroBiosGetPokemonPtr(h, (u32)i) : 0; }
extern gptr colo_xd_pc_box_pokemon(s32 box, s32 slot);
extern u8* colo_pc_boxes_extra(u32* size);
static gptr box_slot(int b, int i) { return savedataGetStatus(0, 3) ? colo_xd_pc_box_pokemon(b, i) : 0; }   /* (0 past the PC's boxes) */
static int valid(gptr p) { return p && pokemonCheckValid(p) == 1; }
static int is(gptr p, u32 species, u32 rnd, u32 trainer)
{
    return valid(p) && rd16(p) == species && rd32(p + 0x24) == trainer && rd32(p + 0x28) == rnd;
}

typedef struct { int area, box, slot; gptr p; } Place;

static int find(u32 species, u32 rnd, u32 trainer, Place* at)
{
    for (int i = 0; i < 6; i++)
        if (is(party(i), species, rnd, trainer)) { *at = (Place){0, 0, i, party(i)}; return 1; }
    for (int b = 0; b < BOXES; b++)
        for (int i = 0; i < 30; i++)
            if (is(box_slot(b, i), species, rnd, trainer)) { *at = (Place){1, b, i, box_slot(b, i)}; return 1; }
    return 0;
}

static int able(gptr p) { return valid(p) && !pokemonBiosGetTamagoFlag(p) && pokemon_GetHp(p) > 0; }

static gptr side_table(void) { return colo_st_side(0x48, ST_SIDE_MAX); }
/* port: the record of an entry past the save's (patches/series-xd/320: darkPokemonGetDarkPokemon) */
gptr colo_xd_shadow_side(u32 id)
{
    id &= 0xFFFF;
    return id >= ST_SIDE_FIRST && id < ST_SIDE_FIRST + ST_SIDE_MAX && side_table() ? side_table() + (id - ST_SIDE_FIRST) * 0x48 : 0;
}
static int id_valid(u32 id) { return (id && id < DARK_RECORDS) || (id >= ST_SIDE_FIRST && id < ST_SIDE_FIRST + ST_SIDE_MAX); }
static gptr record(u32 id) { return id_valid(id) ? darkPokemonGetDarkPokemon(id) : 0; }
static s32 status_of(u32 id) { gptr r = record(id); return r ? _ZNK11DarkPokemon9getStatusEv(r) : 0; }

static void place_text(char* out, size_t n, const char* what, const Place* at)
{
    snprintf(out, n, "%s %s %d %d", what, at->area ? "box" : "party", at->box, at->slot);
}

/* ---- the whole save, kept while a command runs ---- */

static int keep(void)
{
    u32 n;
    u8* extra = colo_pc_boxes_extra(&n);   /* boxes 9 to 32 (host/xd/pcboxes.c) */
    if (!undo_body) undo_body = malloc(SAVE_BODY);
    if (n && !undo_extra) undo_extra = malloc(n);
    if (!undo_body || !save_now() || (n && !undo_extra)) return 0;
    memcpy(undo_body, G(save_now()), SAVE_BODY);
    if (n) memcpy(undo_extra, extra, n);
    return 1;
}

static void put_back(void)
{
    u32 n;
    u8* extra = colo_pc_boxes_extra(&n);
    memcpy(G(save_now()), undo_body, SAVE_BODY);
    if (n) memcpy(extra, undo_extra, n);
}

/* as the field menu's SAVE (menuSaveload::Main): the floor, then memory card task 4, with the player held as an
 * event holds them (the pattern of reliveHall.cpp's events from a step) */
static int save(void)
{
    if (colo_st_test("failsave")) { colo_log("shadowtrade: test: the save fails\n"); return 0; }
    heroMoveInitEvent();
    heroMoveSetColision(1);
    GSthreadSwitch();
    gamedatasaveSetStatus(0, 5, floorGetNextFloorID());
    const s32 r = memcardTaskCall(4, 2, 0);
    heroMoveTermEvent();
    colo_log("shadowtrade: save for a trade: memory card task 4 gave %d\n", (int)r);
    return r == 4;
}

/* ---- entries: a traded-in Shadow Pokemon has an id of its own (SPEC.md v2) ----
 * E is one of the records 0x54..0x7F, past the disc's story ids (DDPK rows 1..0x53). Its record's byte REC_STORY, which
 * nothing else reads or writes, remembers the story id N it came as, and patches/series-xd/320 has every read of the disc's
 * Shadow table by id (shadow moves, gauge maximum, levels, bonus EXP, Hyper pattern...) read N's row for it
 * (colo_xd_shadow_story). An entry is ours when that byte is set and unused when its record is as a new save makes it
 * (status 0); free when no Pokemon still a Shadow has it (party, boxes, day care, Purify Chamber). */
#define ENTRY_FIRST 0x54
#define REC_STORY 0x43   /* the record's 0x43: never accessed by the game */

extern void _ZN11DarkPokemon4initEv(gptr record);
extern void _ZN11DarkPokemon12setDarkPointEf(gptr record, f32 point);
extern void _ZN11DarkPokemon12setPokemonIDEt(gptr record, u16 id);
extern void _ZN11DarkPokemon16setDarkPokemonIDEt(gptr record, u16 id);
extern u16 darkPokemonListBiosGetPokemonID(u32 id);
extern gptr deckGetDeckDarkPokemon(u32 id);
extern u16 _ZNK15DeckDarkPokemon16getInitDarkPointEv(gptr deck);

static u32 story_of(u32 id) { return ((id >= ENTRY_FIRST && id < DARK_RECORDS) || id >= ST_SIDE_FIRST) && record(id) ? rd8(record(id) + REC_STORY) : 0; }

/* 1 when Shadow id `id` is the entry of a Shadow Pokemon received by Shadowtrade: someone's snag already, its trainer
 * its own for good (host/shiny.c) */
int colo_shadowtrade_received(u32 id) { return save_now() && story_of(id & 0xFFFF) != 0; }

/* port: the story id whose disc row a Shadow id reads (patches/series-xd/320-xd-shadow-entries.patch) */
u32 colo_xd_shadow_story(u32 id)
{
    const u32 n = (id & 0xFFFF) >= ENTRY_FIRST && save_now() ? story_of(id & 0xFFFF) : 0;
    return n >= 1 && n <= DARK_MAX ? n : id;
}

/* darkPokemonGetReliveNum, wrapped: the game only counts scenario Shadows (DDPK story bit in 0..0x7F). If a
 * player's first purified Shadow Pokemon was received by Shadowtrade (0x54..0x7F or sidecar >= 0x100) or came
 * from Difficulty's Extra Shadows (later turned off), returning 0 permanently blocks Agate Village's Relic Stone
 * quest (M3_shrine_1F_1 check_shrine). Count any purified Shadow record when the scenario count is still 0. */
extern s32 __real_darkPokemonGetReliveNum(void);
s32 __wrap_darkPokemonGetReliveNum(void)
{
    const s32 base = __real_darkPokemonGetReliveNum();
    if (base > 0 || !save_now()) return base;
    for (u32 id = 1; id < DARK_RECORDS; id++)
        if (status_of(id) == 4) return 1;
    for (u32 id = ST_SIDE_FIRST; id < ST_SIDE_FIRST + ST_SIDE_MAX; id++)
        if (status_of(id) == 4) return 1;
    return 0;
}

static int each_pokemon(gptr* out, int max)
{
    int n = 0;
    for (int i = 0; i < 6 && n < max; i++) if (valid(party(i))) out[n++] = party(i);
    for (int b = 0; b < BOXES; b++)
        for (int i = 0; i < 30 && n < max; i++) if (valid(box_slot(b, i))) out[n++] = box_slot(b, i);
    const gptr care = savedataGetStatus(0, 0xB);   /* SaveSodateya: the Pokemon at +8 (sodateya.cpp) */
    if (care && valid(care + 8) && n < max) out[n++] = care + 8;
    const gptr hall = savedataGetStatus(0, 0x15);  /* Purify Chamber: 9 x 0x3D8, 5 Pokemon each */
    for (int k = 0; hall && k < 9; k++)
        for (int i = 0; i < 5 && n < max; i++) if (valid(hall + 0x3D8 * (u32)k + POKEMON * (u32)i)) out[n++] = hall + 0x3D8 * (u32)k + POKEMON * (u32)i;
    return n;
}

/* Difficulty's more Shadow Pokemon (host/randomizer.c) have records of these too: one an extra has now isn't given out
 * (one an extra was set up with but never met is status 0, as good as unused) */
extern int colo_extra_shadow_reserved(u32 id);
static int entry_usable(u32 e)
{
    if (e >= ENTRY_FIRST && e < DARK_RECORDS) return !colo_extra_shadow_reserved(e) && (story_of(e) || status_of(e) == 0);
    return e >= ST_SIDE_FIRST && record(e);
}

static int entry_busy(u32 e)
{
    if (status_of(e) == 4) return 0;   /* purified: every Pokemon with it is a normal one now */
    static gptr all[6 + BOXES * 30 + 1 + 45];
    const int n = each_pokemon(all, (int)(sizeof all / sizeof *all));
    for (int i = 0; i < n; i++) if (rd16(all[i] + 0xBA) == e) return 1;
    return 0;
}

/* E as a new save has it (deckInitDarkPokemon), its purified Pokemon no longer pointing at it */
static void entry_clear(u32 e)
{
    static gptr all[6 + BOXES * 30 + 1 + 45];
    const int n = each_pokemon(all, (int)(sizeof all / sizeof *all));
    for (int i = 0; i < n; i++) if (rd16(all[i] + 0xBA) == e) wr16(all[i] + 0xBA, 0);
    const gptr r = record(e);
    if (e >= ST_SIDE_FIRST) { memset(G(r), 0, 0x48); return; }   /* a sidecar entry: free when all zero */
    _ZN11DarkPokemon4initEv(r);
    wr8(r + REC_STORY, 0);
    _ZN11DarkPokemon12setDarkPointEf(r, _ZNK15DeckDarkPokemon16getInitDarkPointEv(deckGetDeckDarkPokemon(e)));
    _ZN11DarkPokemon12setPokemonIDEt(r, darkPokemonListBiosGetPokemonID(e));
    _ZN11DarkPokemon16setDarkPokemonIDEt(r, (u16)e);
}

static u32 entry_pick(void)
{
    for (u32 e = ENTRY_FIRST; e < DARK_RECORDS; e++) if (entry_usable(e) && !entry_busy(e)) return e;
    for (u32 e = ST_SIDE_FIRST; e < ST_SIDE_FIRST + ST_SIDE_MAX; e++) if (entry_usable(e) && !entry_busy(e)) return e;
    return 0;
}

static void hex_append(char* out, size_t n, const u8* b, u32 size)
{
    size_t len = strlen(out);
    for (u32 i = 0; i < size && len + 3 < n; i++) len += (size_t)snprintf(out + len, n - len, "%02x", b[i]);
}

/* test aid "entries": what the game's own functions read for each traded-in entry, beside its story id */
static void log_entries(const char* when)
{
    extern u16 darkPokemonBiosGetTemotiDarkWaza(u16 id, s32 index);
    extern u16 darkPokemonBiosGetInitDarkPoint(u16 id);
    extern u8 darkPokemonBiosGetLevel(u16 id);
    extern u32 darkpokemonBiosGetScenarioNum(void);
    extern u32 darkPokemonGetSnatchSuccessNum(void);
    extern u32 darkPokemonGetReliveNum(void);
    colo_log("shadowtrade: entries (%s): DDPK rows %u, story count %u, snagged %u, purified %u\n", when, rd32(0x804EBB70u),
             darkpokemonBiosGetScenarioNum(), darkPokemonGetSnatchSuccessNum(), darkPokemonGetReliveNum());
    u32 used = 0;
    for (u32 e = ENTRY_FIRST; e < ST_SIDE_FIRST + ST_SIDE_MAX; e++) used += story_of(e) != 0;
    colo_log("shadowtrade: entries in use: %u (%u past the save's records); in the party:\n", used, colo_st_side_used());
    for (int slot = 0; slot < 6; slot++) {
        const u32 e = valid(party(slot)) ? rd16(party(slot) + 0xBA) : 0, n = story_of(e);
        if (!n) continue;
        extern u16 _ZNK15DeckDarkPokemon11getBonusExpEv(gptr deck);
        extern gptr _ZN15DeckDarkPokemon21getDeckDarkPokemonObjEm(u32 id);
        const gptr de = _ZN15DeckDarkPokemon21getDeckDarkPokemonObjEm(e), dn = _ZN15DeckDarkPokemon21getDeckDarkPokemonObjEm(n);
        colo_log("shadowtrade: entry %u: bonus EXP %u (story %u), walk count %u, Hyper Mode %u, revers pattern %u, pool EXP %u\n", e,
                 de ? _ZNK15DeckDarkPokemon11getBonusExpEv(de) : 0, dn ? _ZNK15DeckDarkPokemon11getBonusExpEv(dn) : 0, rd32(record(e) + 0x44),
                 rd8(record(e) + 1) >> 6 & 1, rd8(record(e) + 0x40), rd32(record(e) + 4) >> 12);
        colo_log("shadowtrade: entry %u = story %u: status %d, gauge %d, max %u (story %u), level %u (%u), shadow moves %u %u %u %u (%u %u %u %u)\n", e, n,
                 (int)status_of(e), (int)_ZNK11DarkPokemon18getDarkPointDirectEv(record(e)), darkPokemonBiosGetInitDarkPoint((u16)e),
                 darkPokemonBiosGetInitDarkPoint((u16)n), darkPokemonBiosGetLevel((u16)e), darkPokemonBiosGetLevel((u16)n),
                 darkPokemonBiosGetTemotiDarkWaza((u16)e, 0), darkPokemonBiosGetTemotiDarkWaza((u16)e, 1), darkPokemonBiosGetTemotiDarkWaza((u16)e, 2),
                 darkPokemonBiosGetTemotiDarkWaza((u16)e, 3), darkPokemonBiosGetTemotiDarkWaza((u16)n, 0), darkPokemonBiosGetTemotiDarkWaza((u16)n, 1),
                 darkPokemonBiosGetTemotiDarkWaza((u16)n, 2), darkPokemonBiosGetTemotiDarkWaza((u16)n, 3));
    }
}

/* ---- the commands ---- */

static void take(const StCommand* c, char* out, size_t n)
{
    Place at = {0};
    gptr given = !c->box_area ? (c->box == 0 && c->slot < 6 ? party((int)c->slot) : 0)
                              : (c->box < BOXES && c->slot < 30 ? box_slot((int)c->box, (int)c->slot) : 0);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) { snprintf(out, n, "error missing"); return; }
    const u32 dark = rd16(at.p + 0xBA), from = story_of(dark);
    if (!id_valid(dark) || status_of(dark) != 3) { snprintf(out, n, "error not-shadow"); return; }
    if (dark == LUGIA || from == LUGIA) { snprintf(out, n, "error lugia"); return; }
    if (at.area == 0) {
        int others = 0;
        for (int i = 0; i < 6; i++) if (i != at.slot && able(party(i))) others++;
        if (!others) { snprintf(out, n, "error last-pokemon"); return; }
    }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    u8 bytes[POKEMON], rec[0x48];
    memcpy(bytes, G(at.p), POKEMON);
    if (at.area == 0) {
        for (int i = at.slot; i < 5; i++) memcpy(G(party(i)), G(party(i + 1)), POKEMON);   /* temochiPokemonDelShift */
        pokemonInit(party(5));
    } else {
        pokemonInit(at.p);
    }
    _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(record(dark), 5, 0);   /* traded away, still snagged */
    if (from) {   /* it goes as the story's id it came as, and its entry is free again */
        memcpy(rec, G(record(dark)), 0x48);
        bytes[0xBA] = (u8)(from >> 8); bytes[0xBB] = (u8)from;
        rec[0x3E] = (u8)(from >> 8); rec[0x3F] = (u8)from;
        rec[REC_STORY] = 0;
        entry_clear(dark);
    }
    colo_log("shadowtrade: took Shadow Pokemon %u (species %u%s%.0u) from %s %d %d\n", dark, c->species, from ? ", story id " : "", from,
             at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
    if (from) {
        snprintf(out + strlen(out), n - strlen(out), " entry %u\nbytes ", dark);
        hex_append(out, n, bytes, POKEMON);
        snprintf(out + strlen(out), n - strlen(out), " record ");
        hex_append(out, n, rec, 0x48);
    }
}

/* A species Shadowtrade puts in this save: the third generation's (and XD's own Bonsly and Munchlax); a later generation's
 * while the game has its rows (the launcher's Generation 4 Pokemon setting: host/xd/packs.c); and for a
 * cancelled trade's own Pokemon coming back, a pack's as well */
extern int colo_pokemon_packs_species(u32 id);
extern int colo_pokemon_packs_generation_species(u32 id);
static int species_ok(u32 species, int own)
{
    if ((species >= 1 && species <= 251) || (species >= 277 && species <= SPECIES_MAX) || species == 413 || species == 414) return 1;
    return colo_pokemon_packs_generation_species(species) || (own && colo_pokemon_packs_species(species));
}

extern void colo_form_rows_pokemon(gptr pokemon);
static int bulk;   /* test aid: gives that don't save each */
static void give(const StCommand* c, char* out, size_t n)
{
    if (!scratch) scratch = colo_low_alloc(POKEMON);
    if (!scratch) { snprintf(out, n, "error invalid no memory"); return; }
    memcpy(G(scratch), c->pokemon, POKEMON);
    colo_form_rows_pokemon(scratch);   /* (a form sent as its base species and form: its row, host/formids.c) */
    const u32 species = rd16(scratch), dark = rd16(scratch + 0xBA);
    if (pokemonCheckValid(scratch) != 1 || pokemonBiosGetTamagoFlag(scratch) || !species_ok(species, 0) ||
        dark < 1 || dark > DARK_MAX || dark == LUGIA || !c->has_record || (c->record[0] >> 5) != 3) {
        snprintf(out, n, "error invalid");
        return;
    }
    Place at;
    if (find(species, rd32(scratch + 0x28), rd32(scratch + 0x24), &at)) {
        place_text(out, n, "ok already", &at);
        const u32 e = rd16(at.p + 0xBA);
        if (story_of(e)) snprintf(out + strlen(out), n - strlen(out), " entry %u", e);
        return;
    }
    int room = 0;
    for (int i = 0; i < 6 && !room; i++) room = !valid(party(i));
    for (int b = 0; b < BOXES && !room; b++)
        for (int i = 0; i < 30 && !room; i++) room = !valid(box_slot(b, i));
    if (!room) { snprintf(out, n, "error full"); return; }
    const u32 e = entry_pick();
    if (!e) { snprintf(out, n, "error entries"); return; }
    if (!bulk && !keep()) { snprintf(out, n, "error save no memory"); return; }
    entry_clear(e);
    const gptr r = record(e);
    memcpy(G(r), c->record, 0x48);   /* the record the launcher merged for this save, as entry E */
    wr16(r + 0x3E, (u16)e);
    wr16(r + 0x1A, (u16)species);
    wr8(r + REC_STORY, (u8)dark);
    wr16(scratch + 0xBA, (u16)e);
    const u8 slot = heroAddPokemon(hero(), scratch);   /* a raw copy: the trainer stays the one who caught it */
    if (slot < 6) at = (Place){0, 0, slot, party(slot)};
    else if (pcboxAddPokemon(savedataGetStatus(0, 3), scratch, -1) != 1 ||
             !find(species, rd32(scratch + 0x28), rd32(scratch + 0x24), &at) || at.area != 1) {
        put_back();
        snprintf(out, n, "error full");
        return;
    }
    _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(r, at.area ? 2 : 1, at.area ? (u8)at.box : 0);
    colo_log("shadowtrade: gave Shadow Pokemon %u as entry %u (species %u, status %d, gauge %d) to %s %d %d\n", dark, e, species,
             (int)status_of(e), (int)_ZNK11DarkPokemon18getDarkPointDirectEv(r), at.area ? "box" : "party", at.box, at.slot);
    if (!bulk && !save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
    snprintf(out + strlen(out), n - strlen(out), " entry %u", e);
}

/* return: a Shadow Pokemon of this save's own story taken out by a trade that was cancelled, put back as it was (its
 * story id, no entry); its record keeps its status and gets the place it went to, undoing the take's "traded away" */
static void restore(const StCommand* c, char* out, size_t n)
{
    if (!scratch) scratch = colo_low_alloc(POKEMON);
    if (!scratch) { snprintf(out, n, "error invalid no memory"); return; }
    memcpy(G(scratch), c->pokemon, POKEMON);
    colo_form_rows_pokemon(scratch);   /* (a form sent as its base species and form: its row, host/formids.c) */
    const u32 species = rd16(scratch), dark = rd16(scratch + 0xBA);
    if (pokemonCheckValid(scratch) != 1 || pokemonBiosGetTamagoFlag(scratch) || !species_ok(species, 1) ||
        dark < 1 || dark > DARK_MAX || dark == LUGIA || status_of(dark) != 3) {
        snprintf(out, n, "error invalid");
        return;
    }
    Place at;
    if (find(species, rd32(scratch + 0x28), rd32(scratch + 0x24), &at)) { place_text(out, n, "ok already", &at); return; }
    int room = 0;
    for (int i = 0; i < 6 && !room; i++) room = !valid(party(i));
    for (int b = 0; b < BOXES && !room; b++)
        for (int i = 0; i < 30 && !room; i++) room = !valid(box_slot(b, i));
    if (!room) { snprintf(out, n, "error full"); return; }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    const u8 slot = heroAddPokemon(hero(), scratch);
    if (slot < 6) at = (Place){0, 0, slot, party(slot)};
    else if (pcboxAddPokemon(savedataGetStatus(0, 3), scratch, -1) != 1 ||
             !find(species, rd32(scratch + 0x28), rd32(scratch + 0x24), &at) || at.area != 1) {
        put_back();
        snprintf(out, n, "error full");
        return;
    }
    _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(record(dark), at.area ? 2 : 1, at.area ? (u8)at.box : 0);
    colo_log("shadowtrade: returned Shadow Pokemon %u (species %u) to %s %d %d\n", dark, species, at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
}

/* ---- Online Trades (SPEC-trades.md): any Pokemon not a Shadow, and a trade's evolution ---- */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number: the species table's rows (the packs' too) */
extern u32 pokemonEvolutionCheck(gptr pokemon, u32 mode, u32 trigger, gptr extra, gptr info);   /* (host/evolutions.c wraps it) */
extern u32 pokemonEvolutionAll(gptr pokemon, u32 species, u32 extra, gptr info, gptr hero, u32 memo, u32 can_skip, u32 fade);
#define EVOLVE_TRADE 2   /* pokemonEvolutionCheck's mode for a trade: kinds 5 and 6 (holding the row's item), and the port's 23 */
extern void colo_evolutions_trade_partner(u32 species);   /* (host/evolutions.c) */

static int shadow(gptr p) { const u32 dark = rd16(p + 0xBA); return id_valid(dark) && status_of(dark) == 3; }

static gptr at_given(const StCommand* c)
{
    return !c->box_area ? (c->box == 0 && c->slot < 6 ? party((int)c->slot) : 0)
                        : (c->box < BOXES && c->slot < 30 ? box_slot((int)c->box, (int)c->slot) : 0);
}

/* trade-take: as take, for a Pokemon that isn't a Shadow now (a purified one can go: its record says traded away) */
static void trade_take(const StCommand* c, char* out, size_t n)
{
    Place at = {0};
    gptr given = at_given(c);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) { snprintf(out, n, "error missing"); return; }
    if (shadow(at.p)) { snprintf(out, n, "error shadow"); return; }
    if (pokemonBiosGetTamagoFlag(at.p)) { snprintf(out, n, "error egg"); return; }
    if (at.area == 0) {
        int others = 0;
        for (int i = 0; i < 6; i++) if (i != at.slot && able(party(i))) others++;
        if (!others) { snprintf(out, n, "error last-pokemon"); return; }
    }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    const u32 dark = rd16(at.p + 0xBA);
    if (at.area == 0) {
        for (int i = at.slot; i < 5; i++) memcpy(G(party(i)), G(party(i + 1)), POKEMON);   /* temochiPokemonDelShift */
        pokemonInit(party(5));
    } else {
        pokemonInit(at.p);
    }
    if (id_valid(dark) && record(dark)) _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(record(dark), 5, 0);   /* purified, traded away */
    colo_log("shadowtrade: trade took Pokemon (species %u) from %s %d %d\n", c->species, at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
}

/* trade-give: a Pokemon not a Shadow (its Shadow id 0: the launcher made it this game's, src/trade-convert.js), placed
 * raw as the game's own trade places one, in the party when there's room, else the first box with room; then saved */
static void trade_give(const StCommand* c, char* out, size_t n)
{
    if (!scratch) scratch = colo_low_alloc(POKEMON);
    if (!scratch) { snprintf(out, n, "error invalid no memory"); return; }
    memcpy(G(scratch), c->pokemon, POKEMON);
    colo_form_rows_pokemon(scratch);   /* (a form sent as its base species and form: its row, host/formids.c) */
    const u32 species = rd16(scratch), count = rd32(SPECIES_COUNT);
    if (pokemonCheckValid(scratch) != 1 || pokemonBiosGetTamagoFlag(scratch) || species < 1 || (count && species >= count) || rd16(scratch + 0xBA)) {
        snprintf(out, n, "error invalid");
        return;
    }
    Place at;
    if (find(species, rd32(scratch + 0x28), rd32(scratch + 0x24), &at)) { place_text(out, n, "ok already", &at); return; }
    int room = 0;
    for (int i = 0; i < 6 && !room; i++) room = !valid(party(i));
    for (int b = 0; b < BOXES && !room; b++)
        for (int i = 0; i < 30 && !room; i++) room = !valid(box_slot(b, i));
    if (!room) { snprintf(out, n, "error full"); return; }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    const u8 slot = heroAddPokemon(hero(), scratch);
    if (slot < 6) at = (Place){0, 0, slot, party(slot)};
    else if (pcboxAddPokemon(savedataGetStatus(0, 3), scratch, -1) != 1 ||
             !find(species, rd32(scratch + 0x28), rd32(scratch + 0x24), &at) || at.area != 1) {
        put_back();
        snprintf(out, n, "error full");
        return;
    }
    colo_log("shadowtrade: trade gave Pokemon (species %u) to %s %d %d\n", species, at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
}

/* evolve: as host/shadowtrade.c's: the trade evolution (mode 2) with the game's own scene (menuPokemonChange's call, B
 * can't stop it), then saved; by who it is, so again finds it evolved ("ok already"). */
static void evolve(const StCommand* c, char* out, size_t n)
{
    static gptr buf;
    if (!buf) buf = colo_low_alloc(16);
    if (!buf) { snprintf(out, n, "error invalid no memory"); return; }
    Place at = {0};
    gptr given = at_given(c);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) {
        for (int i = 0; i < 6 && !at.p; i++)
            if (valid(party(i)) && rd32(party(i) + 0x28) == c->rnd && rd32(party(i) + 0x24) == c->trainer) at = (Place){0, 0, i, party(i)};
        for (int b = 0; b < BOXES && !at.p; b++)
            for (int i = 0; i < 30 && !at.p; i++)
                if (valid(box_slot(b, i)) && rd32(box_slot(b, i) + 0x28) == c->rnd && rd32(box_slot(b, i) + 0x24) == c->trainer) at = (Place){1, b, i, box_slot(b, i)};
        if (!at.p) { snprintf(out, n, "error missing"); return; }
        place_text(out, n, "ok already", &at);
        snprintf(out + strlen(out), n - strlen(out), " species %u", rd16(at.p));
        return;
    }
    if (pokemonBiosGetTamagoFlag(at.p)) { snprintf(out, n, "ok none egg"); return; }
    if (shadow(at.p)) { snprintf(out, n, "ok none shadow"); return; }
    memset(G(buf), 0, 16);
    colo_evolutions_trade_partner(c->partner);   /* (kind 23: the Pokemon it was traded for, host/evolutions.c) */
    const u32 into = pokemonEvolutionCheck(at.p, EVOLVE_TRADE, 0, buf, buf + 4) & 0xFFFF;
    colo_evolutions_trade_partner(0);
    if (!into || into == 0xFFFF) { snprintf(out, n, "ok none"); return; }
    colo_log("shadowtrade: Pokemon (species %u) in %s %d %d evolves by trade into %u\n", c->species, at.area ? "box" : "party", at.box, at.slot, into);
    heroMoveInitEvent();
    const u32 r = pokemonEvolutionAll(at.p, into, 0, buf + 4, 0, 1, 0, 1) & 0xFF;   /* (as menuPokemonChange calls it) */
    heroMoveTermEvent();
    if (r == 2 || rd16(at.p) != into) { snprintf(out, n, "error scene %u", r); return; }
    const int saved = save();
    place_text(out, n, saved ? "ok evolved" : "error save", &at);
    snprintf(out + strlen(out), n - strlen(out), " into %u", into);
}

/* ---- the live picture ---- */

/* ---- a trade's arrival (host/arrival.c): the notice, its trade evolution, the card, and the PC if the player wants it ---- */
static void yield_frame(void) { extern void GSthreadSwitch(void); GSthreadSwitch(); }
static void arrival_sound(int which);   /* below, with the PC */
static void open_pc(void);

static void arrive(const StCommand* c, char* out, size_t n)
{
    Place at = {0};
    gptr given = at_given(c);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) {
        /* by who it is, any species (it evolved already: the same command again after a crash) */
        for (int i = 0; i < 6 && !at.p; i++)
            if (valid(party(i)) && rd32(party(i) + 0x28) == c->rnd && rd32(party(i) + 0x24) == c->trainer) at = (Place){0, 0, i, party(i)};
        for (int b = 0; b < BOXES && !at.p; b++)
            for (int i = 0; i < 30 && !at.p; i++)
                if (valid(box_slot(b, i)) && rd32(box_slot(b, i) + 0x28) == c->rnd && rd32(box_slot(b, i) + 0x24) == c->trainer) at = (Place){1, b, i, box_slot(b, i)};
        if (!at.p) { snprintf(out, n, "error missing"); return; }
    }
    char where[64];
    if (at.area) snprintf(where, sizeof where, "Sent to the PC: BOX %d", at.box + 1);
    else snprintf(where, sizeof where, "In your party");
    colo_arrival_set_sound(arrival_sound);
    colo_arrival_parse(c->show);
    heroMoveInitEvent();
    colo_arrival_toast(where, yield_frame);
    heroMoveTermEvent();
    u32 evolved = 0;
    if (c->evolve && rd16(at.p) == c->species) {
        char evo[200];
        StCommand e = *c;
        e.kind = ST_EVOLVE;
        e.box_area = at.area; e.box = (u32)at.box; e.slot = (u32)at.slot;
        evolve(&e, evo, sizeof evo);
        if (!strncmp(evo, "error", 5)) { snprintf(out, n, "%s", evo); return; }
        const char* into = strstr(evo, " into ");
        if (!strncmp(evo, "ok evolved", 10) && into) evolved = (u32)atoi(into + 6);
    }
    heroMoveInitEvent();
    const int pc = colo_arrival_card(evolved != 0, where, yield_frame);
    heroMoveTermEvent();
    if (pc) open_pc();
    place_text(out, n, "ok", &at);
    snprintf(out + strlen(out), n - strlen(out), " shown");
    if (evolved) snprintf(out + strlen(out), n - strlen(out), " evolved %u", evolved);
    if (pc) snprintf(out + strlen(out), n - strlen(out), " pc");
    colo_arrival_done();
}

/* the game's sounds for the arrival (0 the notice: the P*DA's mail; then the menus' move, yes, no) */
static void arrival_sound(int which)
{
    extern void GSsndPlayNow(u16 sound);
    static const u16 ids[4] = {0x566, 0x10, 0x11, 0x12};
    if (which >= 0 && which < 4) GSsndPlayNow(ids[which]);
}

/* The PC's Pokemon storage, as a PC opens it: floor 0x391 (CmenuPcBox), its choice window (0x7A, or 0x7B with the Purify
 * Chamber) answered Pokemon at once and then cancelled when the box screen closes (__wrap_windowCheckCursor /
 * __wrap_windowGetValue), so it goes straight to the boxes and back. GSfloorPush and floorWaitForChange block this thread
 * until the floor has gone, as the evolution scene does (research-arrival.md 2.2). */
static int pc_direct, pc_visits;   /* the PC is opened straight into its boxes; how often its choice has come up */
static int pc_window(s32 id) { return id == 0x7A || id == 0x7B; }
s32 __real_windowCheckCursor(s32 id, u8 wait);
s32 __wrap_windowCheckCursor(s32 id, u8 wait)
{
    if (!pc_direct || !pc_window(id)) return __real_windowCheckCursor(id, wait);
    pc_visits++;   /* (the choice waits for the player here: it doesn't now) */
    colo_log("arrival: the PC's choice answered %s\n", pc_visits == 1 ? "Pokemon" : "cancel");
    return 0;
}
/* (the choice reads its value more than once, and its red bar too as it draws: the same answer for the whole visit) */
s32 __real_windowGetValue(s32 id);
s32 __wrap_windowGetValue(s32 id) { return pc_direct && pc_window(id) ? (pc_visits <= 1 ? 0 : -1) : __real_windowGetValue(id); }

static void open_pc(void)
{
    extern void GSfloorPush(u32 floor);
    extern void floorWaitForChange(void);
    colo_log("arrival: Open PC\n");
    heroMoveInitEvent();
    pc_direct = 1;
    pc_visits = 0;
    { extern u32 VIGetRetraceCount(void); colo_arrival_pc = (int)(VIGetRetraceCount() | 1); }
    GSfloorPush(0x391);
    floorWaitForChange();
    pc_direct = 0;
    colo_arrival_pc = 0;
    heroMoveTermEvent();
    colo_log("arrival: back from the PC\n");
}

static void table(u8* t)
{
    memset(t, 0, ST_TABLE_SIZE);
    if (!place_buf) place_buf = colo_low_alloc(8);
    for (u32 id = 1; id < DARK_RECORDS && place_buf; id++) {
        gptr r = record(id);
        if (!r) continue;
        u8* e = t + id * 8;
        wr32(place_buf, 0);
        wr8(place_buf + 4, 0);
        _ZNK11DarkPokemon8getPlaceER16darkPokemonWhereRh(r, place_buf, place_buf + 4);
        const s32 dp = _ZNK11DarkPokemon18getDarkPointDirectEv(r);
        e[0] = (u8)_ZNK11DarkPokemon9getStatusEv(r);
        e[1] = (u8)rd32(place_buf);
        e[2] = rd8(place_buf + 4);
        e[3] = (u8)story_of(id);   /* a traded-in Shadow's entry: the story id it came as */
        e[4] = (u8)((u32)dp >> 24); e[5] = (u8)((u32)dp >> 16); e[6] = (u8)((u32)dp >> 8); e[7] = (u8)dp;
    }
}

/* a field floor (the floor table's kind 1) */
int colo_xd_field_floor(void)   /* (host/xd/autosavegame.c asks too) */
{
    const gptr t = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
    const u32 id = (u32)GSfloorGetCurrent(), count = np ? rd32(np) : 0;
    for (u32 i = 0; t && i < count && i < 1024; i++)
        if (rd16(t + i * 64 + 2) == id) return rd8(t + i * 64 + 1) == 1;
    return 0;
}

static void fill(StLive* l, int safe, int may_save)
{
    memset(l, 0, sizeof *l);
    const int have = in_memory && save_now() && hero();
    l->state = (have ? ST_SAVE_IN_MEMORY : 0) | (have && safe ? ST_SAFE : 0) | (have && may_save ? ST_MAY_SAVE : 0);
    if (!have) return;
    l->trainer = trainer_id();
    l->save_count = save_count();
    l->body = save_now();
    l->body_size = SAVE_BODY;
    l->skip_at = PLAY_TIME;
    l->skip_size = 8;
    l->side = side_table();
    l->side_size = colo_st_side_used() * 0x48;
    l->side_entry = 0x48;
    l->extra = colo_pc_boxes_extra(&l->extra_size);   /* boxes 9 to 32, after the body (host/xd/pcboxes.c) */
}

/* test aids for proving entries in the game (COLO_SHADOWTRADE_TEST words "lead=K": party slot K swapped with the lead;
 * "ready=K": slot K's heart gauge 0; "chamber=K": slot K's Pokemon moved to the Purify Chamber's first stage as its
 * visitor, with a copy of the lead as its dancer; set on the first field frame), and COLO_SHADOWTRADE_EVENT=retrace:relic
 * (the purification, as the Relic Stone's script and the debug menu start it: preReliveSetParameter(0, 0, 1)) */
static int test_slot(const char* word)
{
    const char* t = getenv("COLO_SHADOWTRADE_TEST");
    const char* at = t ? strstr(t, word) : NULL;
    return at ? atoi(at + strlen(word)) : -1;
}

static void test_setup(void)
{
    extern void pokemonSetDp(gptr pokemon, f32 dp);
    for (const char* sw = getenv("COLO_SHADOWTRADE_TEST") ? strstr(getenv("COLO_SHADOWTRADE_TEST"), "swap=") : NULL; sw; sw = strstr(sw + 5, "swap=")) {
        int b = -1, s = -1, k = -1;
        sscanf(sw + 5, "%d:%d:%d", &b, &s, &k);
        if (b >= 0 && b < BOXES && s >= 0 && s < 30 && k >= 0 && k < 6 && valid(box_slot(b, s)) && valid(party(k))) {
            u8 tmp[POKEMON];
            memcpy(tmp, G(party(k)), POKEMON);
            memcpy(G(party(k)), G(box_slot(b, s)), POKEMON);
            memcpy(G(box_slot(b, s)), tmp, POKEMON);
            _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(record(rd16(party(k) + 0xBA)), 1, 0);
            colo_log("shadowtrade: test: box %d slot %d swapped with party %d (Shadow id %u)\n", b, s, k, rd16(party(k) + 0xBA));
        }
    }
    const int lead = test_slot("lead="), ready = test_slot("ready="), chamber = test_slot("chamber=");
    if (lead > 0 && lead < 6 && valid(party(lead))) {
        u8 tmp[POKEMON];
        memcpy(tmp, G(party(0)), POKEMON);
        memcpy(G(party(0)), G(party(lead)), POKEMON);
        memcpy(G(party(lead)), tmp, POKEMON);
        colo_log("shadowtrade: test: party %d leads\n", lead);
    }
    if (ready >= 0 && ready < 6 && valid(party(ready))) {
        pokemonSetDp(party(ready), 0.0f);
        colo_log("shadowtrade: test: party %d's heart gauge 0\n", ready);
    }
    const gptr hall = savedataGetStatus(0, 0x15);
    if (chamber > 0 && chamber < 6 && valid(party(chamber)) && hall) {
        memcpy(G(hall), G(party(0)), POKEMON);                    /* the dancer: a copy of the lead */
        memcpy(G(hall + 4 * POKEMON), G(party(chamber)), POKEMON); /* the visitor */
        _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(record(rd16(party(chamber) + 0xBA)), 3, 0);
        for (int i = chamber; i < 5; i++) memcpy(G(party(i)), G(party(i + 1)), POKEMON);
        pokemonInit(party(5));
        extern u32 GSflagGet(u32 id);
        extern void GSflagSet(u32 id, u32 value);
        const gptr etc = rd32(0x804E893Cu);   /* flag_etc: the story progress (flag 0x3C4) the chamber opens at, +0x428 */
        if (etc && GSflagGet(0x3C4) < rd32(etc + 0x428)) GSflagSet(0x3C4, rd32(etc + 0x428));
        colo_log("shadowtrade: test: party %d in the Purify Chamber (story progress %u)\n", chamber, GSflagGet(0x3C4));
    }
}

/* test aid COLO_SHADOWTRADE_BULK=N:SLOT: N gives of party SLOT's Shadow Pokemon (each another: its personality changed),
 * as commands do but saved once, at the first safe moment; "swap=B:S:K" in COLO_SHADOWTRADE_TEST swaps box B slot S with
 * party slot K on the first field frame */
static void test_bulk(void)
{
    static int done;
    const char* b = getenv("COLO_SHADOWTRADE_BULK");
    if (!b || done) return;
    done = 1;
    const int count = atoi(b), slot = strchr(b, ':') ? atoi(strchr(b, ':') + 1) : 1;
    const gptr p = party(slot);
    if (!valid(p) || !record(rd16(p + 0xBA))) return;
    StCommand c;
    memset(&c, 0, sizeof c);
    c.kind = ST_GIVE;
    c.has_record = 1;
    memcpy(c.pokemon, G(p), POKEMON);
    memcpy(c.record, G(record(rd16(p + 0xBA))), 0x48);
    const u32 n = story_of(rd16(p + 0xBA)) ? story_of(rd16(p + 0xBA)) : rd16(p + 0xBA);
    c.pokemon[0xBA] = (u8)(n >> 8); c.pokemon[0xBB] = (u8)n;
    int ok = 0;
    bulk = 1;
    for (int i = 1; i <= count; i++) {
        char out[200];
        const u32 rnd = rd32(p + 0x28) ^ (u32)i << 12;
        c.pokemon[0x28] = (u8)(rnd >> 24); c.pokemon[0x29] = (u8)(rnd >> 16); c.pokemon[0x2A] = (u8)(rnd >> 8); c.pokemon[0x2B] = (u8)rnd;
        give(&c, out, sizeof out);
        if (!strncmp(out, "ok", 2)) ok++;
        if (i == 1 || i == count || i % 20 == 0 || strncmp(out, "ok", 2)) colo_log("shadowtrade: test bulk %d: %s\n", i, out);
    }
    bulk = 0;
    colo_log("shadowtrade: test bulk: %d of %d given, %u sidecar entries in use; saved: %d\n", ok, count, colo_st_side_used(), save());
}

static void test_events(void)
{
    extern void preReliveSetParameter(s32 a, s32 b, u8 c);
    static int done;
    const char* e = getenv("COLO_SHADOWTRADE_EVENT");
    if (!e || done || VIGetRetraceCount() < (u32)atoi(e) || !strstr(e, ":relic")) return;
    done = 1;
    colo_log("shadowtrade: test event relic at %u\n", VIGetRetraceCount());
    heroMoveInitEvent();
    preReliveSetParameter(0, 0, 1);
    heroMoveTermEvent();
    colo_log("shadowtrade: test event relic done at %u\n", VIGetRetraceCount());
    if (colo_st_test("entries")) log_entries("after the purification");
}

/* test aid "entries": logged again whenever an entry's gauge, status or Hyper Mode changes (in battle too) */
static void watch_entries(void)
{
    if (!colo_st_test("entries") || !in_memory || !save_now()) return;
    static u32 last;
    u32 h = 0;
    for (int slot = 0; slot < 6; slot++) {
        const u32 e = valid(party(slot)) ? rd16(party(slot) + 0xBA) : 0;
        if (story_of(e)) h = (h ^ (u32)_ZNK11DarkPokemon18getDarkPointDirectEv(record(e)) ^ rd32(record(e)) ^ e << 24) * 0x01000193u;
    }
    if (h != last) {
        last = h;
        char when[32];
        snprintf(when, sizeof when, "changed at %u", VIGetRetraceCount());
        log_entries(when);
    }
}

/* the field script's frame (host/xd/warp.c) */
void colo_shadowtrade_field(void)
{
    if (!colo_st_enabled()) return;
    colo_st_field_ran();
    if (!hero()) return;
    if (!in_memory) {
        if (colo_st_test("entries")) log_entries("loaded");
        if (colo_st_test("bonus")) {   /* test aid: each story id's bonus EXP (the disc's table) */
            extern u16 _ZNK15DeckDarkPokemon11getBonusExpEv(gptr deck);
            extern gptr _ZN15DeckDarkPokemon21getDeckDarkPokemonObjEm(u32 id);
            char line[600]; int len = snprintf(line, sizeof line, "shadowtrade: bonus EXP by story id:");
            for (u32 id = 1; id <= DARK_MAX; id++) {
                const gptr d = _ZN15DeckDarkPokemon21getDeckDarkPokemonObjEm(id);
                len += snprintf(line + len, sizeof line - len, " %u:%u", id, d ? _ZNK15DeckDarkPokemon11getBonusExpEv(d) : 0);
            }
            colo_log("%s\n", line);
        }
        test_setup();
        for (int i = 0; colo_st_test("faint") && i < 6; i++)   /* test aid: every party Pokemon but Shadow ones fainted */
            if (valid(party(i)) && !rd16(party(i) + 0xBA)) wr16(party(i) + 4, 0);
    }
    in_memory = 1;
    const int safe = colo_xd_free_to_walk() && colo_xd_field_floor(), may_save = safe && GSflagTest(SAVE_ALLOWED_FLAG);
    StLive l;
    static int test_saved;   /* test aid: COLO_SHADOWTRADE_SAVE_AT=retrace saves once, at the first safe moment after it */
    const char* sa = getenv("COLO_SHADOWTRADE_SAVE_AT");
    if (sa && !test_saved && safe && may_save && VIGetRetraceCount() >= (u32)atoi(sa)) {
        test_saved = 1;
        colo_log("shadowtrade: test save at %u: %s\n", VIGetRetraceCount(), save() ? "saved" : "not saved");
    }
    if (safe && !colo_st_busy()) test_events();
    if (safe && may_save && !colo_st_busy()) test_bulk();
    watch_entries();
    if (safe && may_save && !colo_st_busy()) {
        StCommand c;
        if (colo_st_read_command(&c, POKEMON, 1)) {
            char result[2000];
            colo_st_set_busy(1);
            fill(&l, 0, 0);
            colo_st_publish(&l, 0);
            if (c.kind == ST_BAD) snprintf(result, sizeof result, "error invalid %s", c.why);
            else if (c.kind == ST_TAKE) take(&c, result, sizeof result);
            else if (c.kind == ST_RETURN) restore(&c, result, sizeof result);
            else if (c.kind == ST_TRADE_TAKE) trade_take(&c, result, sizeof result);
            else if (c.kind == ST_TRADE_GIVE) trade_give(&c, result, sizeof result);
            else if (c.kind == ST_EVOLVE) evolve(&c, result, sizeof result);
            else if (c.kind == ST_ARRIVE) arrive(&c, result, sizeof result);
            else give(&c, result, sizeof result);
            colo_st_set_busy(0);
            colo_st_finish(&c, result);
            if (colo_st_test("entries")) log_entries("after a command");
        }
    }
    fill(&l, safe, may_save);
    table(l.table);
    colo_st_publish(&l, 1);
}

/* every frame (host/xd/presence.c): the header alone, when the field isn't running */
void colo_shadowtrade_frame(void)
{
    if (!colo_st_enabled()) return;
    const u32 f = colo_st_frame();
    watch_entries();
    if (colo_st_field_recent()) return;
    static u32 last_state = ~0u;
    StLive l;
    fill(&l, 0, 0);
    const u32 state = l.state | (colo_st_busy() ? ST_BUSY : 0);
    if (state != last_state || f % 60 == 0) colo_st_publish(&l, 0);
    last_state = state;
}

/* the sidecar's stamp in the save: reserve 1 (savedataGetStatus 0x11) +0x40, magic CSSE and the entries' hash; the pack
 * on the card takes it with the randomizer's and the hero's (colo_xd_shadow_pack, colo_xd_shadow_unpack) */
#define SIDE_STAMP 0x40u
#define SIDE_MAGIC 0x43535345u
static gptr side_stamp(gptr save) { const gptr r = save ? save + 0x1F940u : 0; return r ? r + SIDE_STAMP : 0; }
static void stamp_write(u64 h)
{
    const gptr at = side_stamp(save_now());
    if (!at) return;
    memset(G(at), 0, 0x10);
    if (!h) return;
    wr32(at, SIDE_MAGIC); wr32(at + 4, (u32)(h >> 32)); wr32(at + 8, (u32)h); wr32(at + 12, SIDE_MAGIC ^ (u32)(h >> 32) ^ (u32)h);
}
static u64 stamp_read(gptr at)
{
    if (!at || rd32(at) != SIDE_MAGIC || rd32(at + 12) != (SIDE_MAGIC ^ rd32(at + 4) ^ rd32(at + 8))) return 0;
    return (u64)rd32(at + 4) << 32 | rd32(at + 8);
}
/* host/autosave.c: the save in use names the entries it has now, and those as a file. 0: no memory for it */
int colo_shadowtrade_entry(u8** out, u32* size)
{
    u64 h;
    if (!colo_st_side_entry(out, size, &h)) return 0;
    stamp_write(h);
    return 1;
}

void colo_xd_shadow_pack(gptr reserve)
{
    const gptr at = side_stamp(save_now());
    if (reserve && at) memcpy(G(reserve + SIDE_STAMP), G(at), 0x10);
}
void colo_xd_shadow_unpack(gptr reserve, gptr save)
{
    if (!save) return;
    if (reserve && stamp_read(reserve + SIDE_STAMP)) memcpy(G(save + SIDE_STAMP), G(reserve + SIDE_STAMP), 0x10);
    else memset(G(save + SIDE_STAMP), 0, 0x10);
}

/* savedataCreate (host/starters.c): a new game's save, never saved (0: the save in use) */
void colo_shadowtrade_created(gptr save)
{
    if (!colo_st_enabled() || (save && save != save_now())) return;
    in_memory = 0;
    new_game = 1;
    colo_st_forget();
    if (side_table()) colo_st_side_clear();
}

/* the memory card task (tools/link.py wraps it): a load (1, Continue; 2) starts afresh; after a load or a save (4, or
 * 0xE, a save without the floor's state) the count is the card's */
extern s32 __real_memcardTaskCall(s32 kind, s32 type, s32 arg);
s32 __wrap_memcardTaskCall(s32 kind, s32 type, s32 arg)
{
    extern void colo_autosave_card(unsigned task, int after, int result);   /* host/autosave.c */
    extern void colo_card_load_begin(void), colo_card_load_end(void);   /* host/card.c: the save to load may be an auto save */
    colo_autosave_card((unsigned)kind, 0, 0);
    if (kind == 1 || kind == 2) colo_card_load_begin();
    if (colo_st_enabled() && (kind == 1 || kind == 2)) { in_memory = 0; colo_st_forget(); }
    extern void colo_form_rows_card(u32 task, int after);
    { extern void colo_items_pocket_card(int after); colo_items_pocket_card(0); }   /* the Items pocket into the save (host/itemspocket.c) */
    colo_form_rows_card((u32)kind, 0);   /* forms as a save keeps them (host/formids.c) */
    extern void colo_pc_boxes_card(u32 task, int after);
    colo_pc_boxes_card((u32)kind, 0);    /* (after the forms: boxes 9 to 32 stamped and put by, host/xd/pcboxes.c) */
    if (kind != 1 && kind != 2 && kind != 3 && save_now()) stamp_write(colo_st_side_store("PokemonXD"));   /* the entries go with it */
    const s32 r = __real_memcardTaskCall(kind, type, arg);
    if (colo_st_enabled() && (kind == 1 || kind == 2 || ((kind == 4 || kind == 0xE) && r == 4))) new_game = 0;
    if ((kind == 1 || kind == 2) && save_now() && side_table()) colo_st_side_load("PokemonXD", stamp_read(side_stamp(save_now())));
    colo_pc_boxes_card((u32)kind, 1);    /* (boxes 9 to 32 loaded, before their forms are turned back) */
    colo_form_rows_card((u32)kind, 1);
    { extern void colo_items_pocket_card(int after); colo_items_pocket_card(1); }   /* (a loaded save's pocket) */
    if (kind == 1 || kind == 2) colo_card_load_end();
    colo_autosave_card((unsigned)kind, 1, (int)r);
    return r;
}
