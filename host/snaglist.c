/* The P*DA's Snag List with More Shadow Pokemon (host/randomizer.c's extras), a port feature, both games.
 *
 * The list already shows every Shadow Pokemon met, an extra too, in the order they were met, so a player couldn't tell
 * the story's own from the extras. Here an extra keeps its place in that order, beside the story's Shadow Pokemon met
 * around it (the trainer that has it, or the ones battled before and after), with its name in a Shadow purple, and
 * each names the trainer it was met with. Nothing changes for a save without extras, and no count the story checks
 * changes (Ho-Oh, the save screen's counts, XD's Miror B. and "all snagged" read the flags, not the list).
 *
 * Colosseum (pda_exact_8003CF38.c and its neighbours): fn_8003CF38 builds the list, {u16 species, u16 id} rows at
 * lbl_8047A4D4, the count at lbl_8047A4DC, sorted by the first-met order (record +0x14, numbered as each id is first
 * met, an extra's too); it walks ids 1..0x60, so an extra (an e-Reader id) is in it once met. A row names its trainer through fn_801EEFAC (the Shadow table's trainer +4); for an
 * e-Reader one (trainer 9) the list takes the species' name, darkPokemonSaveGet49C's class and darkPokemonSaveGetName's
 * name instead. An extra is one of those to the list: its trainer is the one its record keeps (host/randomizer.c
 * stores it once met, +0 with a mark at +2), and its name is the species', which also keeps the list from looking
 * through the trainer's team for a Pokemon that is no longer a Shadow one once snagged.
 * An extra: an id not the story's, whose record has our mark (+0x13 0xD1) and no Shadowtrade story id (+0x12).
 *
 * XD (patches/series-xd/500-xd-snag-list.patch): menuPdaDPMList lists ids 1..0x7F met (status 1 and up), an extra
 * (0x54 and up) too, by the order met, or by heart gauge or where they are (L/R), an extra among the story's as the
 * game sorts it. A row has no trainer: an extra's name is drawn purple. LOCATION, empty in retail until a snag, names
 * where one met but not snagged was spotted (colo_xd_snaglist_spotted: the place the entry's box says), story or
 * extra, and once snagged where it is, as retail does. One the game only listed (after the story it lists every one not
 * met yet, "Downloaded from OUTPUT LIST!", with no place) names the town where its trainer battles. The entry's box
 * says "Spotted: <place> / Snag failed!" for one met but not snagged, with no trainer, as retail keeps the trainer's
 * name in the record (+0x28, ten characters) only at a snag: the name is kept when it is first sent out too
 * (colo_xd_shadow_met), and the box then says "Snag failed! Trainer: <name>".
 * An extra: an id from 0x54 whose record names no Shadowtrade story id (+0x43). */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

#if !COLO_XD

#define STORY_SHADOW_IDS 0x80375240u   /* lbl_80375240: the story's 48 Shadow ids */
#define DARK_TABLE 0x80478F6Cu         /* lbl_80478F6C: the Shadow table, 0x38 bytes an id (the trainer at +4) */
#define LIST 0x8047A4D4u               /* lbl_8047A4D4: the Snag List's rows */
#define LIST_COUNT 0x8047A4DCu         /* lbl_8047A4DC */
enum { DARK_MAX = 0x60, REC_STORY = 0x12, REC_EXTRA = 0x13, EXTRA_MARK = 0xD1, REC_TRAINER = 0x0, REC_TRAINER_MARK = 0x2,
       EREADER_TRAINER = 9 };

extern gptr darkPokemonSaveGetPtr(u32 data);
extern gptr fightTrainerDataBiosGetPtr(u32 trainer);
extern u16 fightTrainerDataBiosGetKindDataId(gptr trainer);
extern u32 fn_801FCC7C(gptr trainer);   /* a trainer's name message */
extern s32 GSmsgGetGSchar(s32 message);

static int story_shadow(u32 id)
{
    for (u32 i = 0; i < 48; i++) if (rd16(STORY_SHADOW_IDS + 2 * i) == id) return 1;
    return 0;
}
static gptr record(u32 id) { gptr b = darkPokemonSaveGetPtr(0); return b && id && id <= DARK_MAX ? b + 0x490 + 0x18 * id : 0; }

int colo_snaglist_extra(u32 id)
{
    gptr r = record(id);
    return r && !story_shadow(id) && !rd8(r + REC_STORY) && rd8(r + REC_EXTRA) == EXTRA_MARK;
}

/* an extra's trainer: the one its record keeps, else the one the run has it with now (0: none) */
static u32 extra_trainer(u32 id)
{
    gptr r = record(id);
    if (r && rd8(r + REC_TRAINER_MARK) == EXTRA_MARK && rd16(r + REC_TRAINER)) return rd16(r + REC_TRAINER);
    u32 t = rd32(DARK_TABLE) ? rd16(rd32(DARK_TABLE) + id * 0x38 + 4) : 0;
    return t == EREADER_TRAINER ? 0 : t;
}

/* the list's trainer for an id (side 0; side 1 a later one): an extra is named as an e-Reader one is */
extern u16 __real_fn_801EEFAC(u32 id, s32 side);
u16 __wrap_fn_801EEFAC(u32 id, s32 side)
{
    if (colo_snaglist_extra(id & 0xFFFF)) return side ? 0 : EREADER_TRAINER;
    return __real_fn_801EEFAC(id, side);
}

/* an e-Reader trainer's class, and name: an extra's are its trainer's */
extern u8 __real_darkPokemonSaveGet49C(u32 id);
u8 __wrap_darkPokemonSaveGet49C(u32 id)
{
    u32 t = colo_snaglist_extra(id & 0xFFFF) ? extra_trainer(id & 0xFFFF) : 0;
    gptr trainer = t ? fightTrainerDataBiosGetPtr(t) : 0;
    return trainer ? (u8)fightTrainerDataBiosGetKindDataId(trainer) : __real_darkPokemonSaveGet49C(id);
}

extern gptr __real_darkPokemonSaveGetName(u32 id);
gptr __wrap_darkPokemonSaveGetName(u32 id)
{
    u32 t = colo_snaglist_extra(id & 0xFFFF) ? extra_trainer(id & 0xFFFF) : 0;
    gptr trainer = t ? fightTrainerDataBiosGetPtr(t) : 0;
    return trainer ? (gptr)GSmsgGetGSchar((s32)fn_801FCC7C(trainer)) : __real_darkPokemonSaveGetName(id);
}

/* The list's rows (pdaSnagListDrawDetail): an extra's row is drawn in a Shadow purple (host/saveanywhere.c's
 * GSmsgPrintColor asks colo_snaglist_tint), its class column the trainer's class as a story one's is. Each row gets
 * its three texts (name, trainer, class) before it prints them, so the class asked for last is the row being printed. */
enum { EXTRA_TINT = 0xC898FF00u };
static int in_rows, row_extra;

extern s32 __real_pdaSnagListGetTrainerName(s32 index);
s32 __wrap_pdaSnagListGetTrainerName(s32 index)
{
    if (!in_rows) return __real_pdaSnagListGetTrainerName(index);
    gptr list = rd32(LIST);
    row_extra = list && index >= 0 && (u32)index < rd32(LIST_COUNT) && colo_snaglist_extra(rd16(list + 4 * index + 2));
    return __real_pdaSnagListGetTrainerName(index);
}

extern void __real_pdaSnagListDrawDetail(gptr sprite, gptr event);
void __wrap_pdaSnagListDrawDetail(gptr sprite, gptr event)
{
    in_rows = 1;
    row_extra = 0;
    __real_pdaSnagListDrawDetail(sprite, event);
    in_rows = row_extra = 0;
}

s32 colo_snaglist_tint(s32 color) { return in_rows && row_extra ? (s32)(EXTRA_TINT | ((u32)color & 0xFF)) : color; }

#endif

#if COLO_XD

enum { XD_EXTRA_FIRST = 0x54, XD_IDS = 0x80, XD_REC_STORY = 0x43, XD_REC_NAME = 0x28, XD_NAME_LEN = 10,
       SNAG_FAILED = 0x3B65, MSG_GROUP = 0x7D1, M_FAILED_TRAINER = 1, M_SPOTTED = 2,
       XD_REC_FLOOR = 0x16 /* getCatchFloorId */, XD_FLOOR_LISTED = 0xB5 /* AppScript::cmpDarkPokemon 0x15: listed, not met */,
       STORY_DECK = 1 /* getDeckResourceID's story deck */, DECK_FSYS = 0x842, TOGEPI_GIFT = 0x51, OUTSKIRT_AREA = 1,
       MIROR_NAME = 0x17D7 /* Miror B.'s name, as _darkPokemonSetUnderTaker compares it */,
       SPOTTED_DX = -3 /* of the column's 7-pixel margin, for the longest */ };
enum { EXTRA_TINT = 0xC898FF00u };
#define MESSAGES 0x804E8348u   /* _pMw: the message system, its first group at +4 */
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#define FLOORDATA_PTR 0x804E8A34u      /* floordata (common.rel's table, 64-byte FloorData entries; host/xd/cheathooks.c) */
#define FLOORDATA_NUM_PTR 0x804E8A30u  /* floordata_number */

extern gptr darkPokemonGetDarkPokemon(u32 id);
extern u16 fightTrainer_GetFightTrainerDataId(gptr trainer);
extern u16 fightTrainerDB_GetName(u16 trainer);
extern gptr GSmsgGetGSchar(u32 key);
extern gptr GSmsgOpen(gptr group);
extern void msgctrlSetValue(u32 tag, u32 value);
extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
extern gptr fightEncountDataBiosGetPtr(u32 id);
extern u16 fightEncountDataBiosGetFightDeckGrpId(gptr encounter, u32 slot);
extern u16 fightEncountDataBiosGetFightTrainerDataId(gptr encounter, u32 slot);
extern u32 fightEncountDataBiosGetFightFloorDataId(gptr encounter);
extern u16 fightFloorDB_GetFloorDataId(u32 id);
extern s32 colo_xd_shadow_trainer(u32 id);   /* host/randomizer.c */
extern gptr GSresGetResource(u32 group, u32 id);
extern u8 fightReadResourceID(s32 fsys, s32 id);
extern void fightFreeResourceID(s32 fsys, s32 id);
extern s32 pokecoloGetCountryCode(void);
extern u32 floorGetPlaceName(u32 floor);

static u32 status_of(gptr r) { return rd8(r) >> 5; }   /* DarkPokemon::getStatus */
int colo_snaglist_extra(u32 id)
{
    gptr r = id >= XD_EXTRA_FIRST && id < XD_IDS ? darkPokemonGetDarkPokemon(id) : 0;
    return r && !rd8(r + XD_REC_STORY);
}

/* the port's messages: the info box's line with the trainer, and a spotted place in the list's smaller font 4 (the
 * row's font 3 fits eleven letters of the column, the longest places are fifteen: KAMINKO'S HOUSE, CIPHER KEY LAIR)
 * (each \x01 is a control code's 0xFFFF) */
#define TEXT(s) s, sizeof s - 1   /* (the texts hold NULs) */
static const struct { u32 key; const char* text; u32 n; } messages[] = {
    { M_FAILED_TRAINER, TEXT("\x01\x07\x00Spotted: \x01\x4D\x01\x00Snag failed! Trainer: \x01\x57") },
    { M_SPOTTED, TEXT("\x01\x07\x04\x01\x37") },
};
static u32 encoded(const char* text, u32 n, gptr out)   /* its bytes (at out, if any): a character two, a code 0xFFFF and its bytes */
{
    u32 size = 0;
    for (u32 i = 0; i < n; i++) {
        if (text[i] == '\x01') {
            u32 code = (u8)text[i + 1], args = code == 0x07 ? 1 : 0;
            if (out) { wr16(out + size, 0xFFFF); wr8(out + size + 2, (u8)code); for (u32 a = 0; a < args; a++) wr8(out + size + 3 + a, (u8)text[i + 2 + a]); }
            size += 3 + args;
            i += 1 + args;
        } else {
            if (out) wr16(out + size, (u8)text[i]);
            size += 2;
        }
    }
    if (out) wr16(out + size, 0);
    return size + 2;
}
static int attach_messages(void)
{
    static gptr group;
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 4)) return 0;
    if (!group) {
        const u32 count = sizeof messages / sizeof messages[0];
        u32 size = 0x10 + 8 * count;
        for (u32 i = 0; i < count; i++) size += encoded(messages[i].text, messages[i].n, 0);
        if (!(group = colo_low_alloc(size + 2))) return 0;
        memset(G(group), 0, size + 2);
        wr16(group, MSG_GROUP);
        wr16(group + 4, (u16)count);
        u32 at = 0x10 + 8 * count;
        for (u32 i = 0; i < count; i++) {
            wr32(group + 0x10 + 8 * i, messages[i].key);
            wr32(group + 0x14 + 8 * i, at);
            at += encoded(messages[i].text, messages[i].n, group + at);
        }
    }
    for (gptr g = rd32(system + 4); g; g = rd32(g + 8)) {
        if (g == group) return 1;
        if (rd16(g) == MSG_GROUP) { static int said; if (!said++) colo_log("snag list: message group %x is the game's own\n", MSG_GROUP); return 0; }
        if (rd16(g) == 0) wr8(group + 3, rd8(g + 3));   /* the font of the game's first group */
    }
    GSmsgOpen(group);
    return 1;
}

s32 colo_xd_snaglist_tint(u32 id, s32 color) { return colo_snaglist_extra(id) ? (s32)EXTRA_TINT : color; }

/* Where the trainer with each Shadow id battles: the floor of the first story battle (fight deck 1, by encounter id)
 * with the trainer whose team has it (host/randomizer.c, extras as the run placed them), 0 for none. Made each time
 * the game reads the story deck (each battle: colo_xd_snaglist_deck_in), and, while there is none yet and the save has
 * a Shadow Pokemon only listed, in the field once (colo_xd_snaglist_field): the game frees that deck after each battle,
 * so it is read there for this and let go again, as a battle reads it (fightReadResourceID, which waits: the field's
 * frame is on a game thread, the list's rows are not). */
static u16 trainer_floor[XD_IDS];
static int trainer_floor_made, trainer_floor_tried;

static u32 cd_deck_res(void) { return pokecoloGetCountryCode() == 2 ? 0x22583400u : 0x18513400u; }

/* the floor of story trainer t's first battle (fight deck 1, by encounter id), 0 for none (host/randomizer.c too) */
u32 colo_xd_trainer_floor(u32 t)
{
    gptr e;
    for (u32 n = 1; (e = fightEncountDataBiosGetPtr(n)) != 0; n++)
        for (u32 i = 0; i < 4; i++)
            if (fightEncountDataBiosGetFightDeckGrpId(e, i) == STORY_DECK && fightEncountDataBiosGetFightTrainerDataId(e, i) == t)
                return fightFloorDB_GetFloorDataId(fightEncountDataBiosGetFightFloorDataId(e));
    return 0;
}

static void make_trainer_floors(const char* how)
{
    memset(trainer_floor, 0, sizeof trainer_floor);
    for (u32 id = 1; id < XD_IDS; id++) {
        s32 t = colo_xd_shadow_trainer(id);
        if (t >= 0) trainer_floor[id] = (u16)colo_xd_trainer_floor((u32)t);
    }
    /* the Togepi Hordel gives (scriptCatchPokemon 7) has no trainer: the first field floor of where he is, Outskirt
     * Stand (area 1) */
    const gptr table = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
    const u32 count = np ? rd32(np) : 0;
    for (u32 i = 0; !trainer_floor[TOGEPI_GIFT] && table && count <= 1024 && i < count; i++) {
        const gptr f = table + i * 64;
        if (rd8(f) == OUTSKIRT_AREA && rd8(f + 1) == 1 && floorGetPlaceName(rd16(f + 2))) trainer_floor[TOGEPI_GIFT] = rd16(f + 2);
    }
    trainer_floor_made = 1;
    u32 placed = 0;
    for (u32 id = 1; id < XD_IDS; id++) placed += trainer_floor[id] != 0;
    colo_log("snag list: where %u Shadow Pokemon's trainers battle, from the story deck (%s)\n", placed, how);
    if (getenv("COLO_SNAGLIST_TRACE"))
        for (u32 id = 1; id < XD_IDS; id++)
            if (trainer_floor[id]) {
                gptr r = darkPokemonGetDarkPokemon(id);
                u32 met = r ? rd16(r + XD_REC_FLOOR) : 0;
                colo_log("snag list: Shadow id %u: its trainer battles on floor %u (place %x), met on %u (place %x)\n", id,
                         trainer_floor[id], floorGetPlaceName(trainer_floor[id]), met, met && met != XD_FLOOR_LISTED ? floorGetPlaceName(met) : 0);
            }
}

/* host/randomizer.c: the game has read the story deck (a battle), the run applied to it */
void colo_xd_snaglist_deck_in(void) { make_trainer_floors("as read"); }

static int listed_only(void)
{
    for (u32 id = 1; id < XD_IDS; id++) {
        gptr r = darkPokemonGetDarkPokemon(id);
        u32 s = r ? status_of(r) : 0, floor = r ? rd16(r + XD_REC_FLOOR) : 0;
        if (s >= 1 && s <= 2 && (floor == XD_FLOOR_LISTED || floor == 0)) return 1;
    }
    return 0;
}

/* host/xd/warp.c, each field frame (heroMoveMain, on a game thread) */
void colo_xd_snaglist_field(void)
{
    if (trainer_floor_made || trainer_floor_tried || !listed_only()) return;
    trainer_floor_tried = 1;
    if (colo_xd_shadow_trainer(0) != -2) { make_trainer_floors("in already"); return; }
    if (GSresGetResource(DECK_FSYS, cd_deck_res())) { colo_log("snag list: Battle CD's deck is in; the story deck is read at the next battle\n"); return; }
    int read = fightReadResourceID(DECK_FSYS, 0x18503400) != 0;   /* (its deckRegister makes the table: colo_xd_snaglist_deck_in) */
    if (!trainer_floor_made) colo_log("snag list: the story deck wasn't read (%d)\n", read);
    if (read) fightFreeResourceID(DECK_FSYS, 0x18503400);
}

/* a row met but not snagged (status 1 or 2): LOCATION names where it was spotted, the place the entry's box gives
 * ("Spotted: <place>", the battle's floor kept when first met). One the game only listed (the end of the story lists
 * every Shadow Pokemon not met, with floor 0xB5 for "downloaded", no place) names the town of the battle with the
 * trainer that has it. One that got away (status 2: Miror B. took it, the Miror Radar finds him) says MIROR B.
 * Nothing for a floor with no place name. */
void colo_xd_snaglist_spotted(u32 id, s32 layer, s32 x, s32 y, u32 color)
{
    gptr r = id && id < XD_IDS ? darkPokemonGetDarkPokemon(id) : 0;
    u32 s = r ? status_of(r) : 0;
    if (s < 1 || s > 2) return;
    u32 floor = rd16(r + XD_REC_FLOOR);
    if (floor == XD_FLOOR_LISTED || floor == 0) floor = trainer_floor[id];
    u32 place = s == 2 ? MIROR_NAME : floor ? floorGetPlaceName(floor) : 0;
    gptr name = place ? GSmsgGetGSchar(place) : 0;
    if (!name || !rd16(name) || !attach_messages()) return;
    msgctrlSetValue(0x37, name);
    GSmsgPrint2(layer, x + SPOTTED_DX, y, color, MSG(M_SPOTTED));
}

/* the entry's box: "Snag failed!" names the trainer, once the record has its name */
u32 colo_xd_snaglist_info(gptr dark, u32 msg)
{
    if (msg != SNAG_FAILED || !dark || !rd16(dark + XD_REC_NAME) || !attach_messages()) return msg;
    return MSG(M_FAILED_TRAINER);
}

static void keep_trainer(gptr r, u16 trainer)
{
    gptr name = GSmsgGetGSchar(fightTrainerDB_GetName(trainer));
    u32 i = 0;
    for (; name && i < XD_NAME_LEN && rd16(name + 2 * i); i++) wr16(r + XD_REC_NAME + 2 * i, rd16(name + 2 * i));
    for (; i <= XD_NAME_LEN; i++) wr16(r + XD_REC_NAME + 2 * i, 0);   /* (and +0x3C, as setTrainerName ends it) */
}

/* a trainer sent out a Shadow Pokemon (after darkPokemonBiosSetFightFlag): a record met but not snagged, and with no
 * trainer's name yet, keeps this one's */
void colo_xd_shadow_met(u32 id, gptr trainer)
{
    gptr r = id && id < XD_IDS ? darkPokemonGetDarkPokemon(id) : 0;
    u32 s = r ? status_of(r) : 0;
    if (!r || !trainer || s < 1 || s > 2 || rd16(r + XD_REC_NAME)) return;
    keep_trainer(r, fightTrainer_GetFightTrainerDataId(trainer));
    char kept[XD_NAME_LEN + 1];
    u32 n = 0;
    for (; n < XD_NAME_LEN && rd16(r + XD_REC_NAME + 2 * n); n++) { u16 c = rd16(r + XD_REC_NAME + 2 * n); kept[n] = c < 0x80 ? (char)c : '?'; }
    kept[n] = 0;
    colo_log("snag list: Shadow id %u met, its trainer kept: %s\n", id, kept);
}

/* Test aid (host/xd/warp.c, once the player can move): COLO_XD_TEST_SHADOWS=ID.STATUS[.SPECIES[.NAME[@FLOOR[#GAUGE[/NEAR[!WHERE:SUB]]]]]],...
 * sets a Shadow id's status (1 met, 2 got away, 3 snagged, 4 purified) as the game does (met:
 * darkPokemonBiosSetFightFlag, the order met), gives an extra's record a species, keeps a trainer's NAME (letters)
 * and the FLOOR it was met on (a battle's floor; outside one the game's own call leaves 0), and gives its record a heart
 * GAUGE and an extra's the story id its row was made from, NEAR (as a save met under other settings has), and a snagged
 * one a place, WHERE:SUB (DarkPokemon::setPlace: 1 the party, 2 PC box SUB from 0, 3 a Purification Chamber) */
void colo_xd_snaglist_test(void)
{
    extern void darkPokemonBiosSetFightFlag(u32 id);
    extern void _ZN11DarkPokemon12setPokemonIDEt(gptr dark, u16 species);
    extern void _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(gptr dark, s32 where, u8 sub);
    static int done;
    const char* e = getenv("COLO_XD_TEST_SHADOWS");
    if (done || !e) return;
    done = 1;
    while (*e) {
        char* end;
        u32 id = (u32)strtoul(e, &end, 0), status = 0, species = 0, n = 0;
        char name[XD_NAME_LEN + 1] = "";
        e = end;
        if (*e == '.') { status = (u32)strtoul(e + 1, &end, 0); e = end; }
        if (*e == '.') { species = (u32)strtoul(e + 1, &end, 0); e = end; }
        if (*e == '.') for (e++; *e && *e != ',' && *e != '@' && *e != '#' && *e != '!' && n < XD_NAME_LEN; e++) name[n++] = *e;
        name[n] = 0;
        u32 floor = 0;
        if (*e == '@') { floor = (u32)strtoul(e + 1, &end, 0); e = end; }
        long gauge = -1;
        u32 near = 0;
        if (*e == '#') { gauge = strtol(e + 1, &end, 0); e = end; }
        if (*e == '/') { near = (u32)strtoul(e + 1, &end, 0); e = end; }
        long where = -1;
        u32 sub = 0;
        if (*e == '!') { where = strtol(e + 1, &end, 0); e = end; }
        if (*e == ':') { sub = (u32)strtoul(e + 1, &end, 0); e = end; }
        gptr r = id && id < XD_IDS ? darkPokemonGetDarkPokemon(id) : 0;
        if (r) {
            if (species) _ZN11DarkPokemon12setPokemonIDEt(r, (u16)species);
            darkPokemonBiosSetFightFlag(id);
            for (u32 i = 0; i <= XD_NAME_LEN; i++) wr16(r + XD_REC_NAME + 2 * i, i < n ? (u8)name[i] : 0);
            if (status > 1) wr8(r, (u8)((rd8(r) & 0x1F) | (status & 7) << 5));
            if (floor) wr16(r + XD_REC_FLOOR, (u16)floor);
            if (gauge >= 0) wr32(r + 0x24, (u32)gauge);   /* (DarkPokemon::getDarkPointDirect) */
            if (near) wr8(r + 0x41, (u8)near);   /* (host/randomizer.c XD_REC_NEAR) */
            if (where >= 0) _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(r, (s32)where, (u8)sub);
            colo_log("test shadow: id %u status %u, species %u, trainer %s, floor %u, gauge %d, near %u, place %u:%u\n", id, status_of(r), species,
                     name, floor, (int)(s32)rd32(r + 0x24), rd8(r + 0x41), (rd32(r) >> 15) & 7, rd8(r + 0x11));
        }
        while (*e && *e != ',') e++;
        if (*e == ',') e++;
    }
}

#endif
