/* Shadowtrade and live Pokemon, Colosseum's half (host/shadowtrade_io.c has the files, shadowtrade-work/SPEC.md the
 * protocol; host/xd/shadowtrade.c is XD's). With the launcher link (COLO_LINK):
 *
 * The live picture: from the field script's per-frame native (heroMoveMain, wrapped in host/cheathooks.c) the save in use as it
 * is (savedataGetWorkPtr's buffer, 0x1DFD0 bytes, laid out as a card slot from its offset 8: the game copies it to the
 * card as it is, memcard.c), boxes 4 to 32 (host/pcboxes.c), and a table of each Shadow id's flags, heart gauge maximum
 * and species read with the game's own functions (darkPokemonCheckFlag16/12/14, darkPokemonSaveGet4A6, the Shadow
 * block's species). Outside the field (a battle, a menu room, the title) the frame hook refreshes its header alone.
 *
 * A command: read when the player is free to walk on a field floor where SAVE would save. A take finds the Pokemon by
 * its identity (species, personality, trainer id), checks it is a Shadow Pokemon now and, from the party, that another
 * Pokemon able to fight stays; removes it (the party closes up as the PC menu does; a box slot is emptied with the
 * PC's own delPokemon, boxes 4 to 32 too); and saves as save anywhere's SAVE does (host/saveanywhere.c), so Continue
 * starts here. A give checks the bytes (pokemonCheckValid, not an egg, a species of the game's, a Shadow Pokemon), says
 * "ok already" for one the save holds already, keeps its gauge within this save's maximum for its id, marks the id
 * snagged (fn_801EEB34, as a snag does) and puts it in the Strategy Memo, places it raw in the party (heroAddPokemon)
 * or the first box with room (pcboxAddPokemon, which heals it), and saves. A save that fails puts everything back.
 *
 * The save count is the memory card task's (memcard.c field_2c: the slot header's count it loaded, or wrote last).
 *
 * Test aids (COLO_SHADOWTRADE_TEST, words): "flags" logs where each story Shadow id's flags are in the save; "pattern"
 * sets a pattern of those flags on the first field frame (for checking the live picture's raw bits against its table: never
 * with commands, as a command saves it); "faint" makes the party's Pokemon but Shadow ones faint then (for the party
 * rule: likewise never with a command that saves); "failsave" makes a command's save fail; "log" logs every live picture sent; "press" presses A while a command runs
 * (host/shadowtrade_io.c: its scenes and messages, in headless runs).
 * COLO_SHADOWTRADE_SAVE_AT=retrace saves the game once, as a command does, at the first safe moment after that retrace. */
#include "shadowtrade.h"
#include "arrival.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CURRENT_SAVE 0x8047ADB8u   /* savedataGetWorkPtr's: the save in use */
#define MEMCARD_TASK 0x8047B3D4u   /* the memory card task's state (field_2c at +0x2C: the save count) */
#define SAVE_BODY 0x1DFD0u
#define POKEMON 0x138u
#define SPECIES_MAX 411            /* the game's numbers, 1 to 411 */
#define DARK_MAX 0x60
#define DARK_TABLE 0x80478F6Cu     /* lbl_80478F6C: the Shadow table, 0x38-byte entries (battle_range_801ED640.c) */
#define STORY_IDS 0x80375240u      /* lbl_80375240: the 48 story Shadow ids */
#define FLAG_DEFS 0x80478F9Cu      /* lbl_80478F9C: the GS flags' definitions, 8 bytes each (+4 bit position) */
#define FLAG_LEVELS 0x80478EECu    /* lbl_80478EEC: the flag levels' {word count, buffer} */
#define MEMO_MAX 500
#define PLAY_TIME 0x20             /* gamedata (+8) +0x18: the play time, an f32 (gamedatasaveBiosSetPlaytime) */

extern gptr savedataGetStatus(u32 index, u32 type);
extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
extern u32 heroAddPokemon(gptr hero, gptr pokemon);
extern u8 pokemonCheckValid(gptr pokemon);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonInit(gptr pokemon);
extern s8 pcboxGetNbPokemonBox(void);
extern s8 pcboxGetPokemonBoxNbEmptySlot(gptr base, s8 box);
extern gptr getPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index);
extern s32 delPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index);
extern s32 pcboxAddPokemon(gptr base, gptr pokemon, s8 box);
extern u8 darkPokemonCheckFlag12(u16 id);
extern u8 darkPokemonCheckFlag14(u16 id);
extern u8 darkPokemonCheckFlag16(u16 id);
extern u16 darkPokemonSaveGet4A6(u16 id);
extern u32 __real_darkPokemonSaveGet4A0(u32 id);   /* (host/randomizer.c wraps it to show a run's species) */
extern gptr darkPokemonSaveGetPtr(u32 data);
extern void fn_801EEB34(u32 id, u8 value);
extern void fn_801EE958(u32 id, u8 value);
extern u16 darkPokemonGet2(u16 id);
extern u16 darkPokemonGet8(u16 id);
extern void darkPokemonSaveSet8(u16 id, u32 value);
extern void memoDataSet(gptr memo, gptr pokemon);
extern void _flagSet(u16 flag, s32 value);
extern u8* colo_pc_boxes_extra(u32* size);
extern int colo_save_anywhere_can_save(void);
extern int colo_save_anywhere_save_now(void);

extern u32 VIGetRetraceCount(void);
static int in_memory;    /* the field has run since a save was loaded or made: the live picture's state bit 0 */
static int new_game;     /* a save made afresh, not saved yet: save count 0 */
static gptr scratch;     /* a Pokemon being given */
static u8* undo_body;
static u8* undo_extra;

static gptr hero(void) { return savedataGetStatus(0, 2); }
static u32 trainer_id(void) { gptr h = hero(); return h ? heroGetStatus(h, 2, 0) : 0; }
static u32 save_count(void)
{
    gptr t = rd32(MEMCARD_TASK);
    return new_game || !t ? 0 : rd32(t + 0x2C);
}

/* ---- the save's Pokemon ---- */

static int nboxes(void) { return pcboxGetNbPokemonBox(); }
static gptr party(int i) { gptr h = hero(); return h ? heroBiosGetPokemonPtr(h, (u16)i) : 0; }
static gptr box_slot(int b, int i) { return getPokemon__5PCBOXFScSc(0, (s8)b, (s8)i); }
static int valid(gptr p) { return p && pokemonCheckValid(p) == 1; }
static int is(gptr p, u32 species, u32 rnd, u32 trainer)
{
    return valid(p) && rd16(p) == species && rd32(p + 4) == rnd && rd32(p + 0x14) == trainer;
}

typedef struct { int area, box, slot; gptr p; } Place;   /* area 0 party, 1 box */

static int find(u32 species, u32 rnd, u32 trainer, Place* at)
{
    for (int i = 0; i < 6; i++)
        if (is(party(i), species, rnd, trainer)) { *at = (Place){0, 0, i, party(i)}; return 1; }
    for (int b = 0; b < nboxes(); b++)
        for (int i = 0; i < 30; i++)
            if (is(box_slot(b, i), species, rnd, trainer)) { *at = (Place){1, b, i, box_slot(b, i)}; return 1; }
    return 0;
}

static int able(gptr p)
{
    return valid(p) && !rd8(p + 0xCB) && (pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF) > 0;
}

static int shadow_now(gptr p) { return rd16(p + 0xD8) != 0 && (s32)rd32(p + 0xDC) >= 0; }

static void place_text(char* out, size_t n, const char* what, const Place* at)
{
    snprintf(out, n, "%s %s %d %d", what, at->area ? "box" : "party", at->box, at->slot);
}

/* ---- the whole save, kept while a command runs, put back if it can't be saved ---- */

static int keep(void)
{
    u32 n;
    u8* extra = colo_pc_boxes_extra(&n);
    if (!undo_body) undo_body = malloc(SAVE_BODY);
    if (n && !undo_extra) undo_extra = malloc(n);
    gptr save = rd32(CURRENT_SAVE);
    if (!undo_body || !save || (n && !undo_extra)) return 0;
    memcpy(undo_body, G(save), SAVE_BODY);
    if (n) memcpy(undo_extra, extra, n);
    return 1;
}

static void put_back(void)
{
    u32 n;
    u8* extra = colo_pc_boxes_extra(&n);
    memcpy(G(rd32(CURRENT_SAVE)), undo_body, SAVE_BODY);
    if (n) memcpy(extra, undo_extra, n);
}

static int save(void)
{
    if (colo_st_test("failsave")) { colo_log("shadowtrade: test: the save fails\n"); return 0; }
    return colo_save_anywhere_save_now();
}

/* ---- entries: a traded-in Shadow Pokemon has an id of its own (SPEC.md v2) ----
 * E is one of the 48 ids in 1..0x60 that aren't the story's (the e-Reader cards' ids): the static table gives each its
 * own flags (flag16/12/14/0C), runtime slot (= E: the walking counter, the PDA's place) and record (species, heart
 * maximum). The record's byte REC_STORY, which nothing else reads or writes, remembers the story id N it came as. An
 * entry is ours when that byte is set, unused when its record and flags are as a new save has them; one an e-Reader
 * card used is never taken. It is free when no Pokemon that is still a Shadow has it (party, boxes, day care). */
#define REC_STORY 0x12   /* the record's pad12[0] (battle_main.c's BattlePartyMeta): never accessed by the game */

static int story(u32 id)
{
    for (int i = 0; i < 48; i++) if (rd16(STORY_IDS + 2 * i) == id) return 1;
    return 0;
}
static gptr record(u32 id) { gptr b = darkPokemonSaveGetPtr(0); return b ? b + 0x490 + 0x18 * id : 0; }
static gptr runtime_slot(u32 id) { gptr b = darkPokemonSaveGetPtr(0); return b ? b + 4 + 0xC * rd16(rd32(DARK_TABLE) + id * 0x38 + 0xA) : 0; }
/* ---- entries past the save's 96 ids: ST_SIDE_FIRST and up, in a sidecar (host/shadowtrade_io.c), 0x10 bytes each:
 * +0 flags (1 met = flag16, 2 snagged = flag12, 4 purified = flag14, 8 new = flag0C), +1 the story id N, +2 u16 the
 * walking counter, +4 u16 species, +6 u16 heart maximum, +8 u32 personality, +0xC u32 place; all zero = free. The game's
 * per-id functions are wrapped to read and write them (below), as the save's own are for ids 1..0x60. */
#define SIDE_ENTRY 0x10
static gptr side_entry(u32 id)
{
    id &= 0xFFFF;
    const gptr t = id >= ST_SIDE_FIRST && id < ST_SIDE_FIRST + ST_SIDE_MAX ? colo_st_side(SIDE_ENTRY, ST_SIDE_MAX) : 0;
    return t ? t + (id - ST_SIDE_FIRST) * SIDE_ENTRY : 0;
}
static u32 story_of(u32 id)
{
    if (side_entry(id)) return rd8(side_entry(id) + 1);
    return id >= 1 && id <= DARK_MAX && !story(id) && record(id) ? rd8(record(id) + REC_STORY) : 0;
}
/* 1 when Shadow id `id` is the entry of a Shadow Pokemon received by Shadowtrade: someone's snag already, its trainer
 * its own for good (host/shiny.c) */
int colo_shadowtrade_received(u32 id) { return story_of(id & 0xFFFF) != 0; }
static int side_flag(u32 id, u8 bit) { return (rd8(side_entry(id)) & bit) != 0; }
static void side_set(u32 id, u8 bit, int on) { const gptr e = side_entry(id); wr8(e, (u8)(on ? rd8(e) | bit : rd8(e) & ~bit)); }

#define WRAP_FLAG_CHECK(name, bit) \
    extern u8 __real_##name(u32 id); \
    u8 __wrap_##name(u32 id) { return side_entry(id) ? (u8)side_flag(id, bit) : __real_##name(id); }
WRAP_FLAG_CHECK(darkPokemonCheckFlag16, 1)
WRAP_FLAG_CHECK(darkPokemonCheckFlag12, 2)
WRAP_FLAG_CHECK(darkPokemonCheckFlag14, 4)
WRAP_FLAG_CHECK(darkPokemonCheckFlag0C, 8)
extern void __real_darkPokemonSetFlag14(u32 id, u32 on);
static void credit_story(u32 id);
void __wrap_darkPokemonSetFlag14(u32 id, u32 on)
{
    if (side_entry(id)) side_set(id, 4, (u8)on); else __real_darkPokemonSetFlag14(id, on);
    if (on) credit_story(id);
}
extern void __real_darkPokemonSetFlag0C(u32 id, u32 on);
void __wrap_darkPokemonSetFlag0C(u32 id, u32 on) { if (side_entry(id)) side_set(id, 8, (u8)on); else __real_darkPokemonSetFlag0C(id, on); }
/* met / snagged, as fn_801EE958 / fn_801EEB34 mark one (no first-met order: the P*DA lists ids 1..0x60 only) */
extern u32 fightFloorGetStatus(s32 a, s32 b, s32 c, s32 d);
extern void __real_fn_801EE958(u32 id, u32 on);
void __wrap_fn_801EE958(u32 id, u32 on)
{
    if (!side_entry(id)) { __real_fn_801EE958(id, on); return; }
    if (!side_flag(id, 1)) side_set(id, 8, 1);
    wr32(side_entry(id) + 0xC, fightFloorGetStatus(0, 0, 0x4A, 0));
    side_set(id, 1, (u8)on);
}
extern void __real_fn_801EEB34(u32 id, u32 on);
void __wrap_fn_801EEB34(u32 id, u32 on)
{
    if (!side_entry(id)) { __real_fn_801EEB34(id, on); return; }
    if (!side_flag(id, 1)) side_set(id, 8, 1);
    wr32(side_entry(id) + 0xC, fightFloorGetStatus(0, 0, 0x4A, 0));
    side_set(id, 2, (u8)on);
}
extern u16 __real_fn_801EE470(u32 id);   /* the walking counter */
u16 __wrap_fn_801EE470(u32 id) { return side_entry(id) ? rd16(side_entry(id) + 2) : __real_fn_801EE470(id); }
extern void __real_darkPokemonSaveSetDp(u32 id, u32 value);
void __wrap_darkPokemonSaveSetDp(u32 id, u32 value) { if (side_entry(id)) wr16(side_entry(id) + 2, (u16)value); else __real_darkPokemonSaveSetDp(id, value); }
extern u16 __real_darkPokemonSaveGet4A6(u32 id);   /* the heart maximum */
u16 __wrap_darkPokemonSaveGet4A6(u32 id) { return side_entry(id) ? rd16(side_entry(id) + 6) : __real_darkPokemonSaveGet4A6(id); }
extern void __real_darkPokemonSaveSet4A6(u32 id, u32 value);
void __wrap_darkPokemonSaveSet4A6(u32 id, u32 value) { if (side_entry(id)) wr16(side_entry(id) + 6, (u16)value); else __real_darkPokemonSaveSet4A6(id, value); }
extern u32 __real_darkPokemonSaveGet8(u32 id);   /* the personality */
u32 __wrap_darkPokemonSaveGet8(u32 id) { return side_entry(id) ? rd32(side_entry(id) + 8) : __real_darkPokemonSaveGet8(id); }
extern void __real_darkPokemonSaveSet8(u32 id, u32 value);
void __wrap_darkPokemonSaveSet8(u32 id, u32 value) { if (side_entry(id)) wr32(side_entry(id) + 8, value); else __real_darkPokemonSaveSet8(id, value); }
extern u32 __real_darkPokemonSaveGetC(u32 id);   /* the place */
u32 __wrap_darkPokemonSaveGetC(u32 id) { return side_entry(id) ? rd32(side_entry(id) + 0xC) : __real_darkPokemonSaveGetC(id); }
/* the species (host/randomizer.c's wrap of darkPokemonSaveGet4A0 asks): 1 with it for an entry of the sidecar */
int colo_shadowtrade_side_species(u32 id, u32* species)
{
    if (!side_entry(id)) return 0;
    *species = rd16(side_entry(id) + 4);
    return 1;
}

/* every Pokemon of the save (party, boxes, the day care's) */
static int each_pokemon(gptr* out, int max)
{
    int n = 0;
    for (int i = 0; i < 6 && n < max; i++) if (valid(party(i))) out[n++] = party(i);
    for (int b = 0; b < nboxes(); b++)
        for (int i = 0; i < 30 && n < max; i++) if (valid(box_slot(b, i))) out[n++] = box_slot(b, i);
    gptr care = savedataGetStatus(0, 11);
    if (care && rd8(care) && valid(care + 8) && n < max) out[n++] = care + 8;
    return n;
}

/* Difficulty's more Shadow Pokemon (host/randomizer.c) have ids of these too: one an extra has now isn't given out, and
 * one an extra was set up with (its record's 0x13) but never met is as good as unused */
extern int colo_extra_shadow_reserved(u32 id);
#define REC_EXTRA 0x13
#define EXTRA_MARK 0xD1
static int entry_usable(u32 e)
{
    if (side_entry(e)) return 1;
    if (e < 1 || e > DARK_MAX || story(e) || colo_extra_shadow_reserved(e)) return 0;
    if (story_of(e)) return 1;
    const int unmet = !darkPokemonCheckFlag16((u16)e) && !darkPokemonCheckFlag12((u16)e) && !darkPokemonCheckFlag14((u16)e);
    if (rd8(record(e) + REC_EXTRA) == EXTRA_MARK) return unmet;
    return rd16(record(e) + 0x10) == 0 && rd16(record(e) + 0x14) == 0xFFFF && unmet;
}

static int entry_busy(u32 e)
{
    static gptr all[6 + 32 * 30 + 1];   /* (host/pcboxes.c's 32 boxes) */
    const int n = each_pokemon(all, (int)(sizeof all / sizeof *all));
    for (int i = 0; i < n; i++) if (rd16(all[i] + 0xD8) == e && (s32)rd32(all[i] + 0xDC) >= 0) return 1;
    return 0;
}

/* Ho-Oh: the gift on load (menuSaveLoadReceiveGift) needs flag14, purified, on all 48 story ids (fn_801EE398). A save
 * that snagged story N and sent it to Shadowtrade can never purify its own N again; purifying a traded-in Shadow that
 * came as N stands in for it. So when entry E (story id N) is purified: flag14(N) is set too, if this save snagged N,
 * hasn't purified N, and holds no N of its own that is still a Shadow (that one is still to be purified as the story's). */
static void credit_story(u32 id)
{
    const u32 n = story_of(id);
    if (!n || !story(n) || !darkPokemonCheckFlag12((u16)n) || darkPokemonCheckFlag14((u16)n) || entry_busy(n)) return;
    __real_darkPokemonSetFlag14(n, 1);
    colo_log("shadowtrade: purifying entry %u counts for story Shadow Pokemon %u, which this save sent away\n", id, n);
}

static void set_flag(u32 e, u32 off, int on)
{
    const u16 f = rd16(rd32(DARK_TABLE) + e * 0x38 + off);
    if (f) _flagSet(f, on);
}

/* E as a new save has it, its purified Pokemon no longer pointing at it */
static void entry_clear(u32 e)
{
    static gptr all[6 + 32 * 30 + 1];   /* (host/pcboxes.c's 32 boxes) */
    const int n = each_pokemon(all, (int)(sizeof all / sizeof *all));
    for (int i = 0; i < n; i++) if (rd16(all[i] + 0xD8) == e) wr16(all[i] + 0xD8, 0);
    if (side_entry(e)) { memset(G(side_entry(e)), 0, SIDE_ENTRY); return; }
    static const u8 flags[] = {0x0C, 0x0E, 0x10, 0x12, 0x14, 0x16, 0x1A, 0x1C};   /* every flag of its table entry but the IVs' */
    for (u32 k = 0; k < sizeof flags; k++) set_flag(e, flags[k], 0);
    const gptr r = record(e), slot = runtime_slot(e);
    memset(G(r), 0, 0x18);
    wr8(r + 0xE, (u8)e);
    wr16(r + 0x10, darkPokemonGet2((u16)e));
    wr16(r + 0x14, 0xFFFF);
    wr16(r + 0x16, darkPokemonGet8((u16)e));
    if (slot) memset(G(slot), 0, 0xC);
}

static u32 entry_pick(void)
{
    for (u32 e = 1; e <= DARK_MAX; e++) if (entry_usable(e) && !entry_busy(e)) return e;
    for (u32 e = ST_SIDE_FIRST; e < ST_SIDE_FIRST + ST_SIDE_MAX; e++) if (entry_usable(e) && !entry_busy(e)) return e;
    return 0;
}

/* ---- the commands ---- */

static void take(const StCommand* c, char* out, size_t n)
{
    Place at = {0};
    gptr given = !c->box_area ? (c->box == 0 && c->slot < 6 ? party((int)c->slot) : 0)
                              : (c->box < (u32)nboxes() && c->slot < 30 ? box_slot((int)c->box, (int)c->slot) : 0);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) { snprintf(out, n, "error missing"); return; }
    if (!shadow_now(at.p)) { snprintf(out, n, "error not-shadow"); return; }
    if (at.area == 0) {
        int others = 0;
        for (int i = 0; i < 6; i++) if (i != at.slot && able(party(i))) others++;
        if (!others) { snprintf(out, n, "error last-pokemon"); return; }
    }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    const u32 dark = rd16(at.p + 0xD8), from = story_of(dark);
    u8 bytes[POKEMON];
    memcpy(bytes, G(at.p), POKEMON);
    if (from) { bytes[0xD8] = (u8)(from >> 8); bytes[0xD9] = (u8)from; }   /* it goes as the story's id it came as */
    if (at.area == 0) {
        for (int i = at.slot; i < 5; i++) memcpy(G(party(i)), G(party(i + 1)), POKEMON);   /* as the PC menu closes up the party */
        pokemonInit(party(5));
    } else {
        delPokemon__5PCBOXFScSc(0, (s8)at.box, (s8)at.slot);
    }
    if (from) entry_clear(dark);
    colo_log("shadowtrade: took Shadow Pokemon %u (species %u%s%.0u) from %s %d %d\n", dark, c->species, from ? ", story id " : "", from,
             at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
    if (from) {
        size_t len = strlen(out);
        len += (size_t)snprintf(out + len, n - len, " entry %u\nbytes ", dark);
        for (u32 i = 0; i < POKEMON && len + 3 < n; i++) len += (size_t)snprintf(out + len, n - len, "%02x", bytes[i]);
    }
}

/* A species Shadowtrade puts in this save: the third generation's; a later generation's
 * while the game has its rows (the launcher's Generation 4 Pokemon setting: host/pokemonpacks.c); and for a
 * cancelled trade's own Pokemon coming back, a pack's as well */
extern int colo_pokemon_packs_species(u32 id);
extern int colo_pokemon_packs_generation_species(u32 id);
static int species_ok(u32 species, int own)
{
    if ((species >= 1 && species <= 251) || (species >= 277 && species <= SPECIES_MAX)) return 1;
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
    const u32 species = rd16(scratch), dark = rd16(scratch + 0xD8);
    const s32 gauge = (s32)rd32(scratch + 0xDC);
    if (pokemonCheckValid(scratch) != 1 || rd8(scratch + 0xCB) || !species_ok(species, 0) ||
        dark < 1 || dark > DARK_MAX || !story(dark) || gauge < 0) {
        snprintf(out, n, "error invalid");
        return;
    }
    Place at;
    if (find(species, rd32(scratch + 4), rd32(scratch + 0x14), &at)) {
        place_text(out, n, "ok already", &at);
        const u32 e = rd16(at.p + 0xD8);
        if (story_of(e)) snprintf(out + strlen(out), n - strlen(out), " entry %u", e);
        return;
    }
    int room = 0;
    for (int i = 0; i < 6 && !room; i++) room = !valid(party(i));
    for (int b = 0; b < nboxes() && !room; b++) room = pcboxGetPokemonBoxNbEmptySlot(0, (s8)b) > 0;
    if (!room) { snprintf(out, n, "error full"); return; }
    const u32 e = entry_pick();
    if (!e) { snprintf(out, n, "error entries"); return; }
    if (!bulk && !keep()) { snprintf(out, n, "error save no memory"); return; }
    const u16 max = darkPokemonSaveGet4A6((u16)dark);   /* this save's heart maximum for the story id */
    const s32 most = (s32)max * 100;
    if (gauge > most) wr32(scratch + 0xDC, (u32)most);
    entry_clear(e);
    if (side_entry(e)) {
        wr8(side_entry(e) + 1, (u8)dark);
        wr16(side_entry(e) + 4, (u16)species);
        wr16(side_entry(e) + 6, max);
    } else {
        const gptr r = record(e);
        wr16(r + 0x10, (u16)species);
        wr16(r + 0x16, max);
        wr8(r + REC_STORY, (u8)dark);
    }
    fn_801EE958(e, 1);   /* met, as when a trainer sends it out: flag16, flag0C, the first-met order, the PDA's place */
    fn_801EEB34(e, 1);   /* snagged, as a snag marks it: flag12 */
    darkPokemonSaveSet8((u16)e, rd32(scratch + 4));   /* its personality, as a met trainer's (the PDA's picture) */
    wr16(scratch + 0xD8, (u16)e);
    gptr memo = savedataGetStatus(0, 0xC);
    if (memo && rd16(memo) < MEMO_MAX) memoDataSet(0, scratch);
    u32 slot = heroAddPokemon(hero(), scratch);   /* a raw copy: the trainer stays the one who caught it */
    if (slot < 6) at = (Place){0, 0, (int)slot, party((int)slot)};
    else if (pcboxAddPokemon(0, scratch, -1) != 1 || !find(species, rd32(scratch + 4), rd32(scratch + 0x14), &at) || at.area != 1) {
        put_back();
        snprintf(out, n, "error full");
        return;
    }
    colo_log("shadowtrade: gave Shadow Pokemon %u as entry %u (species %u, gauge %d of %d) to %s %d %d\n", dark, e, species,
             (int)(s32)rd32(at.p + 0xDC), (int)most, at.area ? "box" : "party", at.box, at.slot);
    if (!bulk && !save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
    snprintf(out + strlen(out), n - strlen(out), " entry %u", e);
}

/* return: a Shadow Pokemon of this save's own story taken out by a trade that was cancelled, put back as it was (its
 * story id, no entry, no flag changed), where a give would place it */
static void restore(const StCommand* c, char* out, size_t n)
{
    if (!scratch) scratch = colo_low_alloc(POKEMON);
    if (!scratch) { snprintf(out, n, "error invalid no memory"); return; }
    memcpy(G(scratch), c->pokemon, POKEMON);
    colo_form_rows_pokemon(scratch);   /* (a form sent as its base species and form: its row, host/formids.c) */
    const u32 species = rd16(scratch), dark = rd16(scratch + 0xD8);
    if (pokemonCheckValid(scratch) != 1 || rd8(scratch + 0xCB) || !species_ok(species, 1) || !story(dark) ||
        (s32)rd32(scratch + 0xDC) < 0) {
        snprintf(out, n, "error invalid");
        return;
    }
    Place at;
    if (find(species, rd32(scratch + 4), rd32(scratch + 0x14), &at)) { place_text(out, n, "ok already", &at); return; }
    int room = 0;
    for (int i = 0; i < 6 && !room; i++) room = !valid(party(i));
    for (int b = 0; b < nboxes() && !room; b++) room = pcboxGetPokemonBoxNbEmptySlot(0, (s8)b) > 0;
    if (!room) { snprintf(out, n, "error full"); return; }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    u32 slot = heroAddPokemon(hero(), scratch);
    if (slot < 6) at = (Place){0, 0, (int)slot, party((int)slot)};
    else if (pcboxAddPokemon(0, scratch, -1) != 1 || !find(species, rd32(scratch + 4), rd32(scratch + 0x14), &at) || at.area != 1) {
        put_back();
        snprintf(out, n, "error full");
        return;
    }
    colo_log("shadowtrade: returned Shadow Pokemon %u (species %u) to %s %d %d\n", dark, species, at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
}

/* ---- Online Trades (SPEC-trades.md): any Pokemon not a Shadow, and a trade's evolution ---- */
#define SPECIES_COUNT 0x80478F90u   /* the species table's rows (the packs' too: host/evolutions.c) */
extern u32 pokemonEvolutionCheck(gptr pokemon, u32 mode, u32 trigger, gptr extra, gptr info);   /* (host/evolutions.c wraps it) */
extern u32 pokemonEvolutionAll(gptr pokemon, u32 species, u32 extra, gptr info, gptr hero, u32 memo, u32 can_skip, u32 fade);
extern void heroMoveInitEvent(void);
extern void heroMoveTermEvent(void);
#define EVOLVE_TRADE 2   /* pokemonEvolutionCheck's mode for a trade: kinds 5 and 6 (holding the row's item), and the port's 23 */
extern void colo_evolutions_trade_partner(u32 species);   /* (host/evolutions.c) */

static int egg(gptr p) { return rd8(p + 0xCB) != 0; }

/* trade-take: as take, for a Pokemon that isn't a Shadow now (a purified one can go) */
static void trade_take(const StCommand* c, char* out, size_t n)
{
    Place at = {0};
    gptr given = !c->box_area ? (c->box == 0 && c->slot < 6 ? party((int)c->slot) : 0)
                              : (c->box < (u32)nboxes() && c->slot < 30 ? box_slot((int)c->box, (int)c->slot) : 0);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) { snprintf(out, n, "error missing"); return; }
    if (shadow_now(at.p)) { snprintf(out, n, "error shadow"); return; }
    if (egg(at.p)) { snprintf(out, n, "error egg"); return; }
    if (at.area == 0) {
        int others = 0;
        for (int i = 0; i < 6; i++) if (i != at.slot && able(party(i))) others++;
        if (!others) { snprintf(out, n, "error last-pokemon"); return; }
    }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    if (at.area == 0) {
        for (int i = at.slot; i < 5; i++) memcpy(G(party(i)), G(party(i + 1)), POKEMON);
        pokemonInit(party(5));
    } else {
        delPokemon__5PCBOXFScSc(0, (s8)at.box, (s8)at.slot);
    }
    colo_log("shadowtrade: trade took Pokemon (species %u) from %s %d %d\n", c->species, at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
}

/* trade-give: a Pokemon not a Shadow (its Shadow id 0: the launcher made it this game's, src/trade-convert.js), placed
 * raw as the game's own trade places one (its trainer stays the one who caught it), in the party when there's room,
 * else the first box with room, and in the Strategy Memo; then saved. Also a trade's own Pokemon coming back. */
static void trade_give(const StCommand* c, char* out, size_t n)
{
    if (!scratch) scratch = colo_low_alloc(POKEMON);
    if (!scratch) { snprintf(out, n, "error invalid no memory"); return; }
    memcpy(G(scratch), c->pokemon, POKEMON);
    colo_form_rows_pokemon(scratch);   /* (a form sent as its base species and form: its row, host/formids.c) */
    const u32 species = rd16(scratch), count = rd32(SPECIES_COUNT);
    if (pokemonCheckValid(scratch) != 1 || egg(scratch) || species < 1 || (count && species >= count) || rd16(scratch + 0xD8)) {
        snprintf(out, n, "error invalid");
        return;
    }
    Place at;
    if (find(species, rd32(scratch + 4), rd32(scratch + 0x14), &at)) { place_text(out, n, "ok already", &at); return; }
    int room = 0;
    for (int i = 0; i < 6 && !room; i++) room = !valid(party(i));
    for (int b = 0; b < nboxes() && !room; b++) room = pcboxGetPokemonBoxNbEmptySlot(0, (s8)b) > 0;
    if (!room) { snprintf(out, n, "error full"); return; }
    if (!keep()) { snprintf(out, n, "error save no memory"); return; }
    gptr memo = savedataGetStatus(0, 0xC);
    if (memo && rd16(memo) < MEMO_MAX) memoDataSet(0, scratch);
    u32 slot = heroAddPokemon(hero(), scratch);
    if (slot < 6) at = (Place){0, 0, (int)slot, party((int)slot)};
    else if (pcboxAddPokemon(0, scratch, -1) != 1 || !find(species, rd32(scratch + 4), rd32(scratch + 0x14), &at) || at.area != 1) {
        put_back();
        snprintf(out, n, "error full");
        return;
    }
    colo_log("shadowtrade: trade gave Pokemon (species %u) to %s %d %d\n", species, at.area ? "box" : "party", at.box, at.slot);
    if (!save()) { put_back(); snprintf(out, n, "error save"); return; }
    place_text(out, n, "ok", &at);
}

/* evolve: a Pokemon a trade brought evolves as the game's own trade evolves one (menuPokemonChange): its trade
 * evolution (pokemonEvolutionCheck's mode 2: kind 5, or 6 holding the row's item, which the evolution uses up, or the
 * port's 23 when the command's "partner" line names the row's species: host/evolutions.c; an Everstone stops it), with
 * the game's scene, which B can't stop, as in the handheld games; then saved. By who it is, so the same command again
 * finds it evolved ("ok already"). A save that fails keeps the evolution (the player saw it): the next save has it,
 * and the launcher asks again if the card never does. */
static void evolve(const StCommand* c, char* out, size_t n)
{
    static gptr buf;
    if (!buf) buf = colo_low_alloc(16);
    if (!buf) { snprintf(out, n, "error invalid no memory"); return; }
    Place at = {0};
    gptr given = !c->box_area ? (c->box == 0 && c->slot < 6 ? party((int)c->slot) : 0)
                              : (c->box < (u32)nboxes() && c->slot < 30 ? box_slot((int)c->box, (int)c->slot) : 0);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) {
        /* found as another species: it has evolved already (the same command, after a crash) */
        for (int i = 0; i < 6 && !at.p; i++)
            if (valid(party(i)) && rd32(party(i) + 4) == c->rnd && rd32(party(i) + 0x14) == c->trainer) at = (Place){0, 0, i, party(i)};
        for (int b = 0; b < nboxes() && !at.p; b++)
            for (int i = 0; i < 30 && !at.p; i++)
                if (valid(box_slot(b, i)) && rd32(box_slot(b, i) + 4) == c->rnd && rd32(box_slot(b, i) + 0x14) == c->trainer) at = (Place){1, b, i, box_slot(b, i)};
        if (!at.p) { snprintf(out, n, "error missing"); return; }
        place_text(out, n, "ok already", &at);
        snprintf(out + strlen(out), n - strlen(out), " species %u", rd16(at.p));
        return;
    }
    if (egg(at.p)) { snprintf(out, n, "ok none egg"); return; }
    if (shadow_now(at.p)) { snprintf(out, n, "ok none shadow"); return; }
    memset(G(buf), 0, 16);
    if (colo_st_test("log")) colo_log("shadowtrade: test: evolve finds species %u in %s %d %d, checks it\n", rd16(at.p), at.area ? "box" : "party", at.box, at.slot);
    colo_evolutions_trade_partner(c->partner);   /* (kind 23: the Pokemon it was traded for, host/evolutions.c) */
    const u32 into = pokemonEvolutionCheck(at.p, EVOLVE_TRADE, 0, buf, buf + 4) & 0xFFFF;
    colo_evolutions_trade_partner(0);
    if (colo_st_test("log")) colo_log("shadowtrade: test: evolve check says %u\n", into);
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
static void yield_frame(void) { extern void _threadSwitch(void); _threadSwitch(); }
static void arrival_sound(int which);   /* below, with the PC */
static void open_pc(void);

static void arrive(const StCommand* c, char* out, size_t n)
{
    Place at = {0};
    gptr given = !c->box_area ? (c->box == 0 && c->slot < 6 ? party((int)c->slot) : 0)
                              : (c->box < (u32)nboxes() && c->slot < 30 ? box_slot((int)c->box, (int)c->slot) : 0);
    if (is(given, c->species, c->rnd, c->trainer)) at = (Place){c->box_area, (int)c->box, (int)c->slot, given};
    else if (!find(c->species, c->rnd, c->trainer, &at)) {
        /* by who it is, any species (it evolved already: the same command again after a crash) */
        for (int i = 0; i < 6 && !at.p; i++)
            if (valid(party(i)) && rd32(party(i) + 4) == c->rnd && rd32(party(i) + 0x14) == c->trainer) at = (Place){0, 0, i, party(i)};
        for (int b = 0; b < nboxes() && !at.p; b++)
            for (int i = 0; i < 30 && !at.p; i++)
                if (valid(box_slot(b, i)) && rd32(box_slot(b, i) + 4) == c->rnd && rd32(box_slot(b, i) + 0x14) == c->trainer) at = (Place){1, b, i, box_slot(b, i)};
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

/* the game's sounds for the arrival (0 the notice: the P*DA's first ringtone; then the menus' move, yes, no) */
static void arrival_sound(int which)
{
    extern void soundStartSE(u32 id);
    static const u32 ids[4] = {0x0D, 0x23, 0x24, 0x25};
    if (which >= 0 && which < 4) soundStartSE(ids[which]);
}

/* The PC's Pokemon storage, as a PC opens it: the PC's menu room (0x391, its script std024_dialogDisplayPCBoxMenu), its
 * choice answered "Pokemon storage" and, once the box screen closes, "exit" (__wrap_menuOpen), so it goes straight to the
 * boxes and back, and the PC menu's SAVE (which would save the last real PC's place to return to) isn't offered. The room
 * push blocks this thread until the room has gone (research-arrival.md 2.1). */
static int pc_direct;   /* 1: the PC's choice answers Pokemon storage; 2: then exit */
/* Every other menu opens as the game's own menuOpen does. Not menuOpenCustom from here: the game defines it with `...`,
 * which game code calls with System V on Windows (COLO_GAME_VA), and a plain call put the parent window where it reads
 * the cursor (a field menu over the online waiting message crashed in windowOpen reading address 0x13). */
extern s32 __real_menuOpen(u32 menu, u8 check_cursor);
s32 __wrap_menuOpen(u32 menu, u8 check_cursor)
{
    if (pc_direct && menu == 0x1D) {
        const s32 v = pc_direct == 1 ? 0 : 3;
        pc_direct = pc_direct == 1 ? 2 : 0;
        colo_log("arrival: the PC's menu answered %s\n", v ? "exit" : "Pokemon storage");
        return v;
    }
    return __real_menuOpen(menu, check_cursor);
}

static void open_pc(void)
{
    extern void std098_mapWarpToMenuRoom(u32 floor);
    extern u32 fn_800FF540(void);   /* the floor stack's depth */
    colo_log("arrival: Open PC\n");
    heroMoveInitEvent();
    pc_direct = 1;
    { extern u32 VIGetRetraceCount(void); colo_arrival_pc = (int)(VIGetRetraceCount() | 1); }
    std098_mapWarpToMenuRoom(0x391);
    yield_frame();
    for (int i = 0; fn_800FF540() != 0 && i < 100000 && !colo_quit; i++) yield_frame();
    pc_direct = 0;
    colo_arrival_pc = 0;
    heroMoveTermEvent();
    colo_log("arrival: back from the PC\n");
}

static void table(u8* t)
{
    memset(t, 0, ST_TABLE_SIZE);
    for (u16 id = 1; id <= DARK_MAX; id++) {
        u8* e = t + id * 8;
        e[0] = darkPokemonCheckFlag16(id);
        e[1] = darkPokemonCheckFlag12(id);
        e[2] = darkPokemonCheckFlag14(id);
        e[3] = (u8)story_of(id);   /* a traded-in Shadow's entry: the story id it came as */
        const u16 max = darkPokemonSaveGet4A6(id), species = (u16)__real_darkPokemonSaveGet4A0(id);
        e[4] = (u8)(max >> 8); e[5] = (u8)max;
        e[6] = (u8)(species >> 8); e[7] = (u8)species;
    }
}

static void fill(StLive* l, int field_safe, int may_save)
{
    memset(l, 0, sizeof *l);
    gptr save = rd32(CURRENT_SAVE);
    const int have = in_memory && save && hero();
    l->state = (have ? ST_SAVE_IN_MEMORY : 0) | (have && field_safe ? ST_SAFE : 0) | (have && may_save ? ST_MAY_SAVE : 0);
    if (!have) return;
    l->trainer = trainer_id();
    l->save_count = save_count();
    l->body = save;
    l->body_size = SAVE_BODY;
    l->skip_at = PLAY_TIME;
    l->skip_size = 4;
    l->side = colo_st_side(SIDE_ENTRY, ST_SIDE_MAX);
    l->side_size = colo_st_side_used() * SIDE_ENTRY;
    l->side_entry = SIDE_ENTRY;
    l->extra = colo_pc_boxes_extra(&l->extra_size);
}

/* test aid "flags": where each story id's flags and records are, from the game's tables, in card slot offsets */
static void log_flags(void)
{
    const gptr work = rd32(CURRENT_SAVE), defs = rd32(DARK_TABLE), flags = rd32(FLAG_DEFS), levels = rd32(FLAG_LEVELS);
    if (!work || !defs || !flags || !levels) return;
    colo_log("shadowtrade: sections (slot offsets): party 0x%x, boxes 1-3 0x%x, day care 0x%x (Pokemon +8), Shadow block 0x%x, records 0x%x\n",
             heroBiosGetPokemonPtr(hero(), 0) - work + 8, savedataGetStatus(0, 3) - work + 8, savedataGetStatus(0, 11) - work + 8,
             savedataGetStatus(0, 15) - work + 8, darkPokemonSaveGetPtr(0) + 0x490 - work + 8);
    for (int k = 1; k <= 3; k++)
        colo_log("shadowtrade: flag level %d at slot 0x%x, %u words\n", k, rd32(levels + 8 * k + 4) - work + 8, rd32(levels + 8 * k));
    for (int i = 0; i < 48; i++) {
        const u16 id = rd16(STORY_IDS + 2 * i);
        char line[400];
        int len = snprintf(line, sizeof line, "shadowtrade: story id %u (species %u):", id, __real_darkPokemonSaveGet4A0(id) & 0xFFFF);
        static const struct { const char* name; u32 off; } which[] = {{"flag16", 0x16}, {"flag12", 0x12}, {"flag14", 0x14}};
        for (int w = 0; w < 3; w++) {
            const u16 f = rd16(defs + id * 0x38 + which[w].off);
            const u32 level = rd8(flags + f * 8) >> 6, bit = rd16(flags + f * 8 + 4);
            const u32 buffer = rd32(levels + 8 * level + 4);
            len += snprintf(line + len, sizeof line - len, " %s %u = level %u bit %u = slot 0x%x mask 0x%08x;", which[w].name, f, level, bit,
                            buffer + (bit >> 5) * 4 - work + 8, 1u << (bit & 31));
        }
        len += snprintf(line + len, sizeof line - len, " heart max at slot 0x%x\n", darkPokemonSaveGetPtr(0) + id * 0x18 + 0x4A6 - work + 8);
        colo_log("%s", line);
    }
}

/* test aid "pattern": story ids' flags set in a pattern of the id, through the game's flag code */
static void set_pattern(void)
{
    const gptr defs = rd32(DARK_TABLE);
    for (int i = 0; defs && i < 48; i++) {
        const u16 id = rd16(STORY_IDS + 2 * i);
        _flagSet(rd16(defs + id * 0x38 + 0x16), (id % 2) == 1);
        _flagSet(rd16(defs + id * 0x38 + 0x12), (id % 3) == 0);
        _flagSet(rd16(defs + id * 0x38 + 0x14), (id % 5) == 0 || id == 0x43);
    }
    colo_log("shadowtrade: test: flag pattern set (flag16 odd ids, flag12 ids divisible by 3, flag14 by 5 and 0x43)\n");
}

/* test aids for proving entries in the game (COLO_SHADOWTRADE_TEST words "lead=K": party slot K swapped with the lead;
 * "ready=K": slot K's heart gauge 0, ready to purify; set on the first field frame), and COLO_SHADOWTRADE_EVENT=
 * retrace:what,... runs the game's own script natives as an NPC's script would, at the first safe moment after that
 * retrace: relic (the Relic Stone: preReliveSetParameter(0, 0)), deleter (the Move Deleter, std086), rater (the Name
 * Rater, std084), pda (the P*DA, menuPdaOpen) */
static int test_slot(const char* word)
{
    const char* t = getenv("COLO_SHADOWTRADE_TEST");
    const char* at = t ? strstr(t, word) : NULL;
    return at ? atoi(at + strlen(word)) : -1;
}

static void test_setup(void)
{
    for (const char* sw = getenv("COLO_SHADOWTRADE_TEST") ? strstr(getenv("COLO_SHADOWTRADE_TEST"), "swap=") : NULL; sw; sw = strstr(sw + 5, "swap=")) {
        int b = -1, s = -1, k = -1;   /* "swap=B:S:K": box B slot S swapped with party slot K */
        sscanf(sw + 5, "%d:%d:%d", &b, &s, &k);
        if (b >= 0 && b < nboxes() && s >= 0 && s < 30 && k >= 0 && k < 6 && valid(box_slot(b, s)) && valid(party(k))) {
            u8 tmp[POKEMON];
            memcpy(tmp, G(party(k)), POKEMON);
            memcpy(G(party(k)), G(box_slot(b, s)), POKEMON);
            memcpy(G(box_slot(b, s)), tmp, POKEMON);
            colo_log("shadowtrade: test: box %d slot %d swapped with party %d (Shadow id %u)\n", b, s, k, rd16(party(k) + 0xD8));
        }
    }
    const int lead = test_slot("lead="), ready = test_slot("ready=");
    if (lead > 0 && lead < 6 && valid(party(lead))) {
        u8 tmp[POKEMON];
        memcpy(tmp, G(party(0)), POKEMON);
        memcpy(G(party(0)), G(party(lead)), POKEMON);
        memcpy(G(party(lead)), tmp, POKEMON);
        colo_log("shadowtrade: test: party %d leads\n", lead);
    }
    if (ready >= 0 && ready < 6 && valid(party(ready))) {
        wr32(party(ready) + 0xDC, 0);
        colo_log("shadowtrade: test: party %d's heart gauge 0\n", ready);
    }
}

/* test aid COLO_SHADOWTRADE_BULK=N:SLOT: N gives of party SLOT's Shadow Pokemon (each another: its personality changed),
 * as commands do but saved once, at the first safe moment */
static void test_bulk(void)
{
    static int done;
    const char* b = getenv("COLO_SHADOWTRADE_BULK");
    if (!b || done) return;
    done = 1;
    const int count = atoi(b), slot = strchr(b, ':') ? atoi(strchr(b, ':') + 1) : 2;
    const gptr p = party(slot);
    if (!valid(p) || !shadow_now(p)) return;
    StCommand c;
    memset(&c, 0, sizeof c);
    c.kind = ST_GIVE;
    memcpy(c.pokemon, G(p), POKEMON);
    const u32 n = story_of(rd16(p + 0xD8)) ? story_of(rd16(p + 0xD8)) : rd16(p + 0xD8);
    c.pokemon[0xD8] = (u8)(n >> 8); c.pokemon[0xD9] = (u8)n;
    int ok = 0;
    bulk = 1;
    for (int i = 1; i <= count; i++) {
        char out[200];
        const u32 rnd = rd32(p + 4) ^ (u32)i << 12;
        c.pokemon[4] = (u8)(rnd >> 24); c.pokemon[5] = (u8)(rnd >> 16); c.pokemon[6] = (u8)(rnd >> 8); c.pokemon[7] = (u8)rnd;
        give(&c, out, sizeof out);
        if (!strncmp(out, "ok", 2)) ok++;
        if (i == 1 || i == count || i % 20 == 0 || strncmp(out, "ok", 2)) colo_log("shadowtrade: test bulk %d: %s\n", i, out);
    }
    bulk = 0;
    colo_log("shadowtrade: test bulk: %d of %d given, %u sidecar entries in use; saved: %d\n", ok, count, colo_st_side_used(), save());
}

static void test_events(void)
{
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern void preReliveSetParameter(s32 mode, u32 value);
    extern void std086_sequenceJump86(s32 slot, s32 item);
    extern void std084_sequenceJump84(void);
    extern void menuPdaOpen(void);
    static int done[8];
    const char* e = getenv("COLO_SHADOWTRADE_EVENT");
    for (int k = 0; e && *e && k < 8; k++) {
        const u32 at = (u32)atoi(e);
        const char* what = strchr(e, ':');
        if (!what) break;
        what++;
        if (!done[k] && VIGetRetraceCount() >= at) {
            done[k] = 1;
            colo_log("shadowtrade: test event %.8s at %u\n", what, VIGetRetraceCount());
            heroMoveInitEvent();
            if (!strncmp(what, "relic", 5)) preReliveSetParameter(0, 0);
            else if (!strncmp(what, "deleter", 7)) std086_sequenceJump86(0, 0);
            else if (!strncmp(what, "rater", 5)) std084_sequenceJump84();
            else if (!strncmp(what, "pda", 3)) menuPdaOpen();
            heroMoveTermEvent();
            colo_log("shadowtrade: test event %.8s done at %u\n", what, VIGetRetraceCount());
            return;
        }
        const char* comma = strchr(what, ',');
        if (!comma) break;
        e = comma + 1;
    }
}

/* test aid ("log"): a field message an NPC's script opens (the Move Deleter's refusal is 0x3B2E, the Name Rater's 0x3B20) */
extern void __real_winMsgOpenFieldWithSE(u32 message, s32 window, s32 a, s32 b);
void __wrap_winMsgOpenFieldWithSE(u32 message, s32 window, s32 a, s32 b)
{
    if (colo_st_enabled() && colo_st_test("log")) colo_log("shadowtrade: test: field message %#x\n", message);
    extern int colo_celebi_gift_line(u32 message, s32 window, s32 a, s32 b);
    if (colo_celebi_gift_line(message, window, a, b)) return;   /* EAGUN gives CELEBI (host/celebigift.c) */
    extern int colo_ecard_door(u32 message);
    if (colo_ecard_door(message)) return;   /* Phenac Stadium's left door to the e-Reader reception (host/ecard.c) */
    __real_winMsgOpenFieldWithSE(message, window, a, b);
}

/* the field script's frame, the player free to walk or not (host/cheathooks.c) */
void colo_shadowtrade_field(int free)
{
    if (!colo_st_enabled()) return;
    colo_st_field_ran();
    if (!rd32(CURRENT_SAVE) || !hero()) return;
    if (!in_memory) {
        in_memory = 1;
        if (colo_st_test("flags")) log_flags();
        for (u32 id = 0; colo_st_test("table") && rd32(DARK_TABLE) && id <= DARK_MAX; id++) {   /* test aid: the static table */
            char line[200]; int len = snprintf(line, sizeof line, "shadowtrade: table %3u:", id);
            for (u32 k = 0; k < 0x38; k += 2) len += snprintf(line + len, sizeof line - len, " %04x", rd16(rd32(DARK_TABLE) + id * 0x38 + k));
            colo_log("%s\n", line);
        }
        if (colo_st_test("pattern")) set_pattern();
        test_setup();
        for (int i = 0; colo_st_test("faint") && i < 6; i++)   /* test aid: every party Pokemon but Shadow ones fainted */
            if (valid(party(i)) && !shadow_now(party(i))) wr16(party(i) + 0x8A, 0);
    }
    const int may_save = colo_save_anywhere_can_save(), safe = free && may_save;
    StLive l;
    static int test_saved;   /* test aid: COLO_SHADOWTRADE_SAVE_AT=retrace saves once, at the first safe moment after it */
    const char* sa = getenv("COLO_SHADOWTRADE_SAVE_AT");
    if (sa && !test_saved && safe && may_save && VIGetRetraceCount() >= (u32)atoi(sa)) {
        test_saved = 1;
        colo_log("shadowtrade: test save at %u: %s\n", VIGetRetraceCount(), save() ? "saved" : "not saved");
    }
    if (safe && !colo_st_busy()) test_events();
    if (safe && !colo_st_busy()) test_bulk();
    if (safe && !colo_st_busy()) {
        StCommand c;
        if (colo_st_read_command(&c, POKEMON, 0)) {
            char result[1600];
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
        }
    }
    fill(&l, safe, may_save);
    table(l.table);
    colo_st_publish(&l, 1);
}

/* every frame (host/vi.c): the header alone, when the field isn't running */
void colo_shadowtrade_frame(void)
{
    if (!colo_st_enabled()) return;
    const u32 f = colo_st_frame();
    if (colo_st_field_recent()) return;
    static u32 last_state = ~0u;
    StLive l;
    fill(&l, 0, 0);
    const u32 state = l.state | (colo_st_busy() ? ST_BUSY : 0);
    if (state != last_state || f % 60 == 0) colo_st_publish(&l, 0);
    last_state = state;
}

/* the sidecar's stamp in the save: record 0 of the Shadow block (id 0, never a Shadow id: no game code reads it; a new
 * game's init writes only its +0 and +0xC..) at +2: u16 0x4353 ("CS") and the entries' hash, u64 */
static gptr side_stamp(void) { const gptr b = darkPokemonSaveGetPtr(0); return b ? b + 0x490 + 2 : 0; }
static void stamp_write(u64 h)
{
    const gptr at = side_stamp();
    if (!at) return;
    memset(G(at), 0, 10);
    if (!h) return;
    wr16(at, 0x4353); wr32(at + 2, (u32)(h >> 32)); wr32(at + 6, (u32)h);
}
static u64 stamp_read(void)
{
    const gptr at = side_stamp();
    return at && rd16(at) == 0x4353 ? (u64)rd32(at + 2) << 32 | rd32(at + 6) : 0;
}

/* host/autosave.c: the save in use names the entries it has now, and those as a file. 0: no memory for it */
int colo_shadowtrade_entry(u8** out, u32* size)
{
    u64 h;
    if (!colo_st_side_entry(out, size, &h)) return 0;
    stamp_write(h);
    return 1;
}

/* the memory card task (host/test.c): a load starts afresh; after a load or a save the count is the card's */
void colo_shadowtrade_card(u32 task, int after, u32 result)
{
    if (!after && task != 1 && task != 2 && task != 3 && rd32(CURRENT_SAVE)) stamp_write(colo_st_side_store("pokemon_colosseum"));
    if (after && (task == 1 || task == 2) && rd32(CURRENT_SAVE) && colo_st_side(SIDE_ENTRY, ST_SIDE_MAX)) colo_st_side_load("pokemon_colosseum", stamp_read());
    if (!colo_st_enabled()) return;
    if (!after && (task == 1 || task == 2)) { in_memory = 0; colo_st_forget(); }
    if (after && (task == 1 || task == 2 || (task == 4 && result == 4))) new_game = 0;
}

/* savedataCreate (host/randomizer.c): a new game's save, never saved */
void colo_shadowtrade_created(gptr save)
{
    if (!colo_st_enabled() || save != rd32(CURRENT_SAVE)) return;
    in_memory = 0;
    new_game = 1;
    colo_st_forget();
    if (colo_st_side(SIDE_ENTRY, ST_SIDE_MAX)) colo_st_side_clear();
}
