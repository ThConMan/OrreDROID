/* A later generation's Pokemon in the story, a port feature: with the launcher's Generation 4 Pokemon setting, the game's
 * own Pokemon learn their moves and evolve as that generation has them (Yanma into Yanmega by knowing Ancient Power),
 * and the Move Deleter in Mt. Battle's Pokemon Center also makes a Pokemon remember a move, as that generation's Move
 * Relearner does.
 *
 * The expansion file (host/pokemonpacks.c) holds it in its ROWS chunk: u32 count, u32 flags (1: the relearner), then for
 * each of the game's Pokemon whose row the generation changes: u16 species, u16 0, its 5 evolutions (6 bytes each, as
 * the species table has them), u16 0, its 20 level-up moves (u8 level, u8 0, u16 move). They are written into the
 * species table each frame, so a common_rel linked again has them too.
 *
 * Evolutions the game has no way for are the port's kinds, after the game's 1-15 (getEvoPokemonLevelUp):
 *   16 knowing a move (the condition is the move), on a level-up, as Pokemon Platinum's EVO_LEVEL_KNOW_MOVE;
 *   17 a Pokemon of a species in the party (the condition), on a level-up (EVO_LEVEL_SPECIES_IN_PARTY: Mantyke);
 *   18 and 19 a level for a male or a female (EVO_LEVEL_MALE and _FEMALE: Burmy, Combee, and the Dawn Stone's,
 *      which the launcher makes a level);
 *   20 holding an item (the condition), on a level-up (Glaceon: NeverMeltIce, for the Ice Rock the games have none of),
 *      from the level in the evolution's second byte when it isn't 0 (Cosmoem: level 53 holding a Sun Stone or a Moon
 *      Stone, for the versions the games have none of; Lycanroc's Midnight Form, level 25 holding a Moon Stone, for the
 *      clock); a game from before this ignores that byte and takes any level;
 *   21 high friendship (220) knowing a move of a type (the condition), on a level-up (Sylveon: a Fairy move, as
 *      generation 8 has it, for generation 6's affection);
 *   22 a level (the condition) with a Dark type in the party (Pancham);
 *   23 a trade for a Pokemon of a species (the condition): Karrablast for a Shelmet, Shelmet for a Karrablast. The
 *      trade's other Pokemon, the one that left this save, is what the launcher's evolve and arrive commands say in
 *      their "partner" line (host/shadowtrade.c, host/xd/shadowtrade.c), set for the check by
 *      colo_evolutions_trade_partner; without one it never matches, so no other trade evolves them.
 *
 * The MORE chunk has what a row has no room for: u32 count, then each: u16 species (the launcher's numbers), u8 its
 * evolutions past the row's five, u8 its level-up moves past the row's twenty, then those evolutions (6 bytes each, as
 * a row's) and those moves (u8 level, u8 0, u16 move). The extra evolutions are checked after the row's (a level-up,
 * an item used on it, a trade: Eevee's Leafeon by a Leaf Stone, and Glaceon and Sylveon), and the extra moves follow
 * the row's twenty wherever the game reads a level-up move (patches/series/85 and series-xd/418: the game's loops go
 * on past twenty, and its accessor asks colo_more_level_move) and in the relearner's list.
 * The game's pokemonEvolutionCheck is wrapped: after its own look at the row, a level-up looks for those. Where one of
 * them and one of the game's both match, the one of the higher level is taken, so a male Kirlia becomes Gardevoir from
 * 30 and Gallade from 35, and a female Snorunt Froslass from 35 and Glalie from 42, when the player stops the first.
 *
 * With or without that file, Feebas also evolves into Milotic on a level-up from level 20: neither game can raise the
 * Beauty it evolves by. The species table stays the disc's, so one with high Beauty still evolves at any level.
 *
 * The relearner (patches/series/65-move-relearner.patch has the Move Deleter ask colo_move_deleter_*): the Pokemon's
 * Egg Moves that it doesn't know (the EGGS chunk's, or the disc's own without one; level-up moves are the Party menu's,
 * host/partymoves.c), in a list of the game's script menu (0xE7), ten to a page; the move is taught by the game's own
 * evolutionWazaLearn, which asks which move to forget when it knows four. It costs MOVE_PRICE Poke Coupons, as XD's
 * Move Teacher's moves do (the disc's script's price): the offer says so, a player with fewer is told and sent off, and
 * they're taken once the Pokemon knows the move.
 *
 * Test aids: COLO_TEST_PARTY=read;slot:species:level[:move...][;...] makes party Pokemon (moves by number; one past the
 * game's move table goes in as a save made with more moves would hold it; slot 100 + n is the PC's first box's n-th place,
 * 130 + n the second box's...), and
 * COLO_TEST_CATCH=floor makes them the hero's, caught at that floor (pokemonSetCatchStatus, as a snag's heroCatchPokemon
 * does: the summary's memo tests), COLO_TEST_HOLD=slot:item[,...] gives them items to hold, COLO_TEST_LOOK=slot:look[,...] the look the launcher's Pokemon
 * editor forces (host/pokemonlook.c: the 3DS form number, 0x80 for the female model), COLO_TEST_SIZE=slot:hundredths[,...] the
 * size it gives (host/pokemonsize.c: 30 to 200);
 * COLO_TEST_SHADOW=slot:id[,...] makes them XD's Shadow Pokemon of that id, COLO_TEST_HIDDEN=slot[,...] gives them their hidden ability;
 * COLO_TEST_DELETER=read runs the Move Deleter's script native; COLO_TEST_EVOLVE=read[:slot] checks each party Pokemon
 * as a level-up does, and evolves slot's as a purification does; COLO_EVOLUTIONS_LOG=1 logs each check.
 *
 * XD (COLO_XD) has the same rows in its own layout and numbers: the chunk's species, moves and evolutions (Colosseum's)
 * are made XD's (host/mechanics.c's colo_xd_species and colo_xd_move), and the port's kinds come one later, from 17, as
 * XD has a kind 16 of its own (a friendship level-up with an item in the bag: Espeon and Umbreon's shards). XD's own
 * evolutions stay: the chunk's are added to the free places for Pokemon the species doesn't evolve into already, as the
 * launcher adds Platinum's to Colosseum's. XD has a relearner of its own, the Move Teacher in Mt. Battle's Pokemon Center
 * (menuScriptWazaMeijin uses the shared list via colo_xd_remembered). Its test aids run from the field
 * (host/xd/warp.c's heroMoveMain) with the retrace count as "read", and COLO_TEST_RELEARN=read:slot opens the Move
 * Teacher's list for slot's Pokemon and teaches the move chosen, as its script does. */
#include "colo.h"
#include "partymoves.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if COLO_XD
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number */
enum { SPECIES_ROW = 0x124, SP_EGG_MOVES = 0x7E, SP_EVOLUTIONS = 0xA6, SP_MOVES = 0xC4, KIND_SHIFT = 1 };
#else
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
#define MESSAGES 0x80478B08u
#define FORGET_SCREEN 0x80262270u   /* fightMenuWazaWasure: the forget-a-move screen, from the field */
enum { SPECIES_ROW = 0x11C, SP_EGG_MOVES = 0x74, SP_EVOLUTIONS = 0x9C, SP_MOVES = 0xBA, KIND_SHIFT = 0 };
#endif

enum {
    EVOLUTIONS = 5, LEVEL_MOVES = 20, ENTRY = 4 + EVOLUTIONS * 6 + 2 + LEVEL_MOVES * 4, FLAG_RELEARNER = 1,
    /* the port's kinds as the launcher numbers them (Colosseum's), and as the game has them */
    LAUNCHER_KNOWS_MOVE = 16, LAUNCHER_LEVEL_FEMALE = 19, LAUNCHER_LEVEL_HOLD = 20, LAUNCHER_TRADE_FOR = 23, LAUNCHER_LAST = 23,
    KIND_KNOWS_MOVE = 16 + KIND_SHIFT, KIND_WITH_POKEMON = 17 + KIND_SHIFT, KIND_LEVEL_MALE = 18 + KIND_SHIFT,
    KIND_LEVEL_FEMALE = 19 + KIND_SHIFT, KIND_LEVEL_HOLD = 20 + KIND_SHIFT, KIND_FRIEND_TYPE_MOVE = 21 + KIND_SHIFT,
    KIND_LEVEL_DARK = 22 + KIND_SHIFT, KIND_TRADE_FOR = 23 + KIND_SHIFT, SP_TYPES = 0x30, TYPE_DARK = 17,
    EVERSTONE = 0x26, ST_SPECIES = 0x6E, ST_SEX = 0xBA, PAGE = 10, MSG_GROUP = 0x7C7,
    /* what a move remembered costs in Colosseum, in Poke Coupons: XD's Move Teacher's price on the disc */
    MOVE_PRICE = 1000, ST_COUPONS = 0xD,
    FEEBAS = 328, MILOTIC = 329, FEEBAS_LEVEL = 20, KIND_LEVEL = 4
};
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))

static const u8* rows;
static u32 nrows, flags;
static int log_on = -1;

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

/* The MORE chunk (its bytes stay the caller's): a pointer to each entry, by its species */
enum { MORE_MAX = 2048, MORE_MOVES = PARTY_LEVEL_MAX - LEVEL_MOVES };
static const u8* more_at[MORE_MAX];
static u32 nmore;
void colo_more_load(const u8* d, u32 n)
{
    if (n < 4) return;
    u32 count = be32(d), at = 4, kept = 0;
    nmore = 0;
    for (u32 i = 0; i < count && i < MORE_MAX; i++) {
        if (at + 4 > n) break;
        u32 size = 4 + d[at + 2] * 6 + d[at + 3] * 4;
        if (at + size > n) break;
        more_at[nmore++] = d + at;
        at += size;
        kept++;
    }
    colo_log("evolutions: %u Pokemon have evolutions or level-up moves past their row's\n", kept);
}
static u32 game_number(u32 species)
{
#if COLO_XD
    extern u32 colo_xd_species(u32 species);
    return colo_xd_species(species);
#else
    return species;
#endif
}
/* the entry of a species (the game's number), or 0 */
static const u8* more_of(u32 species)
{
    species &= 0xFFFF;
    for (u32 i = 0; i < nmore; i++) if (game_number((u32)more_at[i][0] << 8 | more_at[i][1]) == species) return more_at[i];
    return 0;
}
/* the game's accessor for a level-up move past its row's twenty (idx 20 on): its level (level != 0) or its move, in the
 * game's numbers; 0 past them all */
u32 colo_more_level_move(u32 species, u32 idx, int level)
{
    const u8* e = more_of(species);
    if (!e || idx < LEVEL_MOVES || idx - LEVEL_MOVES >= e[3]) return 0;
    const u8* m = e + 4 + e[2] * 6 + (idx - LEVEL_MOVES) * 4;
    if (level) return m[0];
    u32 move = (u32)m[2] << 8 | m[3];
#if COLO_XD
    extern u32 colo_xd_move(u32 move);
    move = colo_xd_move(move);
#endif
    return move;
}
/* the same by the species' row (Colosseum's accessor takes the row) */
u32 colo_more_level_move_row(gptr row, u32 idx, int level)
{
    gptr table = rd32(SPECIES_TABLE);
    if (!table || row < table || (row - table) % SPECIES_ROW) return 0;
    return colo_more_level_move((row - table) / SPECIES_ROW, idx, level);
}

/* The ROWS chunk (its bytes stay the caller's) */
void colo_evolutions_load(const u8* d, u32 n)
{
    if (n < 8 || 8 + (u64)be32(d) * ENTRY > n) { colo_log("evolutions: the chunk is cut short\n"); return; }
    nrows = be32(d); flags = be32(d + 4); rows = d + 8;
#if COLO_XD
    colo_log("evolutions: %u of the game's Pokemon learn and evolve as a later generation has them (XD's Move Teacher on"
             " Mt. Battle reminds them of moves)\n", nrows);
#else
    colo_log("evolutions: %u of the game's Pokemon learn and evolve as a later generation has them%s\n", nrows,
             flags & FLAG_RELEARNER ? ", and the Move Deleter makes a Pokemon remember a move" : "");
#endif
}

#if COLO_XD
extern u32 colo_xd_move(u32 move);
extern u32 colo_xd_species(u32 species);
extern u32 colo_xd_item(u32 item);
/* An evolution (6 bytes: kind, 0, condition, into) of the launcher's, in XD's numbers: its Pokemon, and a port kind's
 * condition (a move, or a species) and number, and an item's (trade holding item, or stone) */
void colo_xd_evolution(u8* e)
{
    u32 kind = e[0], condition = (u32)e[2] << 8 | e[3], into = colo_xd_species((u32)e[4] << 8 | e[5]);
    if (kind == 6 || kind == 7) condition = colo_xd_item(condition);
    else if (kind >= LAUNCHER_KNOWS_MOVE && kind <= LAUNCHER_LAST) {
        if (kind == LAUNCHER_KNOWS_MOVE) condition = colo_xd_move(condition);
        if (kind == LAUNCHER_KNOWS_MOVE + 1 || kind == LAUNCHER_TRADE_FOR) condition = colo_xd_species(condition);
        if (kind == LAUNCHER_LEVEL_HOLD) condition = colo_xd_item(condition);
        kind += KIND_SHIFT;
    }
    e[0] = (u8)kind; e[2] = (u8)(condition >> 8); e[3] = (u8)condition; e[4] = (u8)(into >> 8); e[5] = (u8)into;
}

/* A row of the chunk over XD's: its level-up moves, and its evolutions into Pokemon XD's row doesn't evolve into
 * by that way, in the row's free places (XD's own, such as Eevee's shards and Feebas's Beauty, stay as they are) */
static void sync_row(const u8* e, gptr row)
{
    u8 evolutions[EVOLUTIONS * 6], moves[LEVEL_MOVES * 4];
    memcpy(evolutions, G(row + SP_EVOLUTIONS), sizeof evolutions);
    for (u32 i = 0; i < EVOLUTIONS; i++) {
        u8 add[6];
        memcpy(add, e + 4 + i * 6, 6);
        if (!add[0]) continue;
        colo_xd_evolution(add);
        u32 free = EVOLUTIONS, had = 0;
        for (u32 k = EVOLUTIONS; k-- > 0;) {
            if (!evolutions[k * 6]) free = k;
            else if (evolutions[k * 6] == add[0] && evolutions[k * 6 + 4] == add[4] && evolutions[k * 6 + 5] == add[5]) had = 1;
        }
        if (!had && free < EVOLUTIONS) memcpy(evolutions + free * 6, add, 6);
    }
    for (u32 k = 0; k < LEVEL_MOVES; k++) {
        const u8* m = e + 6 + EVOLUTIONS * 6 + k * 4;
        u32 move = colo_xd_move((u32)m[2] << 8 | m[3]);
        moves[k * 4] = m[0]; moves[k * 4 + 1] = m[1]; moves[k * 4 + 2] = (u8)(move >> 8); moves[k * 4 + 3] = (u8)move;
    }
    if (memcmp(G(row + SP_EVOLUTIONS), evolutions, sizeof evolutions)) memcpy(G(row + SP_EVOLUTIONS), evolutions, sizeof evolutions);
    if (memcmp(G(row + SP_MOVES), moves, sizeof moves)) memcpy(G(row + SP_MOVES), moves, sizeof moves);
}
#endif

/* each frame (colo_pokemon_packs_sync; XD: host/xd/packs.c's colo_xd_packs_frame), once the species table is there */
void colo_evolutions_sync(void)
{
    gptr species = rd32(SPECIES_TABLE), count_p = rd32(SPECIES_COUNT);
    if (!nrows || !species || !count_p) return;
    u32 count = rd32(count_p);
    for (u32 i = 0; i < nrows; i++) {
        const u8* e = rows + i * ENTRY;
        u32 id = (u32)e[0] << 8 | e[1];
#if COLO_XD
        id = colo_xd_species(id);
        if (!id || id >= count) continue;
        sync_row(e, species + id * SPECIES_ROW);
        continue;
#endif
        if (!id || id >= count) continue;
        gptr row = species + id * SPECIES_ROW;
        if (memcmp(G(row + SP_EVOLUTIONS), e + 4, EVOLUTIONS * 6)) memcpy(G(row + SP_EVOLUTIONS), e + 4, EVOLUTIONS * 6);
        if (memcmp(G(row + SP_MOVES), e + 6 + EVOLUTIONS * 6, LEVEL_MOVES * 4)) memcpy(G(row + SP_MOVES), e + 6 + EVOLUTIONS * 6, LEVEL_MOVES * 4);
    }
}

/* ---- evolutions ---- */

extern u32 pokemonGetStatus(gptr pokemon, u32 id, u32 selector, u32 index);
extern u8 pokemonCheckValid(gptr pokemon);
extern u8 pokemonBiosGetLevel(gptr pokemon);
extern s8 pokemonSearchWazaDataId(gptr pokemon, u16 move);
extern u16 pokemonGetSoubiItemDataId(gptr pokemon);
extern gptr itemDataBiosGetPtr(u16 item);
extern u16 itemDataBiosGetItemSoubiDataId(gptr item);
extern gptr heroGetStatus(gptr hero, u32 field, u32 index);

static int has_species(u32 wanted)
{
    for (u32 slot = 0; slot < 6; slot++) {
        gptr other = heroGetStatus(0, 3, slot);
        if (other && pokemonCheckValid(other) && pokemonGetStatus(other, 0, ST_SPECIES, 0) == wanted) return 1;
    }
    return 0;
}

extern u16 pokemonBiosGetFriend(gptr pokemon);
extern u32 wazaGetStatus(gptr waza, u32 move, u32 field, u32 index);
/* another Pokemon in the party of the type (its species' row's) */
static int has_type_in_party(gptr self, u32 type)
{
    gptr table = rd32(SPECIES_TABLE);
    for (u32 slot = 0; slot < 6 && table; slot++) {
        gptr other = heroGetStatus(0, 3, slot);
        if (!other || other == self || !pokemonCheckValid(other)) continue;
        u32 sp = pokemonGetStatus(other, 0, ST_SPECIES, 0) & 0xFFFF;
        if (rd8(table + sp * SPECIES_ROW + SP_TYPES) == type || rd8(table + sp * SPECIES_ROW + SP_TYPES + 1) == type) return 1;
    }
    return 0;
}
/* One of the port's kinds: whether it matches, and the level it counts as (against the game's own). from is the
 * evolution's second byte (kind 20's level, 0 for none). */
static int port_kind(gptr pokemon, u32 kind, u32 condition, u32 from, u32* level)
{
    u32 at = pokemonBiosGetLevel(pokemon), sex = pokemonGetStatus(pokemon, 0, ST_SEX, 0);
    *level = 0;
    switch (kind) {
    case KIND_KNOWS_MOVE: return pokemonSearchWazaDataId(pokemon, (u16)condition) >= 0;
    case KIND_WITH_POKEMON: return has_species(condition);
    case KIND_LEVEL_MALE: *level = condition; return at >= condition && sex == 0;
    case KIND_LEVEL_FEMALE: *level = condition; return at >= condition && sex == 1;
    case KIND_LEVEL_HOLD: *level = from; return condition && at >= from && pokemonGetSoubiItemDataId(pokemon) == condition;
    case KIND_FRIEND_TYPE_MOVE:
        if ((pokemonBiosGetFriend(pokemon) & 0xFFFF) < 220) return 0;
        for (u32 slot = 0; slot < 4; slot++) {
            u32 move = pokemonGetStatus(pokemon, 0, 0x7F, slot) & 0xFFFF;
            if (move && (wazaGetStatus(0, move, 3, 0) & 0xFF) == condition) return 1;
        }
        return 0;
    case KIND_LEVEL_DARK: *level = condition; return at >= condition && has_type_in_party(pokemon, TYPE_DARK);
    }
    return 0;
}

/* The species (the game's number) of the Pokemon a trade gave for the one being checked, for kind 23; 0 none. Set by
 * the trade's evolve and arrive commands around their check (host/shadowtrade.c, host/xd/shadowtrade.c). */
static u32 trade_partner;
void colo_evolutions_trade_partner(u32 species) { trade_partner = species & 0xFFFF; }

/* Optional no-trade evolutions (COLO_NO_TRADE_EVOLUTIONS=1): trade evolutions trigger on level-up
 * instead (level 36 for plain trades, level-up holding the item for trade-item evolutions, and
 * level-up with the partner species in the party or at level 36 for Karrablast/Shelmet). */
enum { TRADE_EVO_LEVEL = 36 };
static int no_trade_evos(void)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("COLO_NO_TRADE_EVOLUTIONS");
        on = e && !strcmp(e, "1");
        if (on) colo_log("evolutions: no-trade evolutions on\n");
    }
    return on;
}

static int trade_evo_on_level(gptr pokemon, u32 kind, u32 condition, u16 held, u32* level)
{
    *level = 0;
    if (kind == 5) {
        *level = TRADE_EVO_LEVEL;
        return pokemonBiosGetLevel(pokemon) >= TRADE_EVO_LEVEL;
    }
    if (kind == 6) {
        *level = pokemonBiosGetLevel(pokemon);
        return condition != 0 && held == condition;
    }
    if (kind == KIND_TRADE_FOR) {
        if (condition && has_species(condition)) { *level = pokemonBiosGetLevel(pokemon); return 1; }
        *level = TRADE_EVO_LEVEL;
        return pokemonBiosGetLevel(pokemon) >= TRADE_EVO_LEVEL;
    }
    return 0;
}

/* pokemonEvolutionCheck(pokemon, mode, trigger, &extra, evolution): mode 0 is a level-up (the game's
 * getEvoPokemonLevelUp), 1 an item used on it, 2 a trade. evolution gets the kind (u8) and condition (u16 at +2) of the
 * one taken. A trade also takes the port's kind 23 when the Pokemon it was traded for is of the row's species. */
extern u32 __real_pokemonEvolutionCheck(gptr pokemon, s32 mode, u32 trigger, gptr extra, gptr evolution);
u32 __wrap_pokemonEvolutionCheck(gptr pokemon, s32 mode, u32 trigger, gptr extra, gptr evolution)
{
    u32 into = __real_pokemonEvolutionCheck(pokemon, mode, trigger, extra, evolution) & 0xFFFF;
    if (log_on < 0) log_on = getenv("COLO_EVOLUTIONS_LOG") && !strcmp(getenv("COLO_EVOLUTIONS_LOG"), "1");
    if (into == 0xFFFF || !pokemon || !pokemonCheckValid(pokemon)) return into;
    u16 item = pokemonGetSoubiItemDataId(pokemon);
    int everstone = item && itemDataBiosGetItemSoubiDataId(itemDataBiosGetPtr(item)) == EVERSTONE;
    if (everstone && mode != 1) return into;
    u32 species = pokemonGetStatus(pokemon, 0, ST_SPECIES, 0);
    gptr table = rd32(SPECIES_TABLE), count_p = rd32(SPECIES_COUNT);
    if (!table || !count_p || species >= rd32(count_p)) return into;
    gptr row = table + species * SPECIES_ROW + SP_EVOLUTIONS;
    if (mode == 0 && !into && species == game_number(FEEBAS) && pokemonBiosGetLevel(pokemon) >= FEEBAS_LEVEL) {
        into = game_number(MILOTIC);
        if (evolution) { wr8(evolution, KIND_LEVEL); wr16(evolution + 2, FEEBAS_LEVEL); }
    }
    u32 best_level = into && evolution ? rd16(evolution + 2) : 0;
    for (u32 i = 0; i < EVOLUTIONS && mode == 2 && !into && trade_partner; i++) {
        u32 kind = rd8(row + i * 6), condition = rd16(row + i * 6 + 2), target = rd16(row + i * 6 + 4);
        if (kind != KIND_TRADE_FOR || !target || condition != trade_partner) continue;
        into = target;
        if (evolution) { wr8(evolution, (u8)kind); wr16(evolution + 2, (u16)condition); }
    }
    for (u32 i = 0; i < EVOLUTIONS && mode == 0; i++) {
        u32 kind = rd8(row + i * 6), from = rd8(row + i * 6 + 1), condition = rd16(row + i * 6 + 2), target = rd16(row + i * 6 + 4), level;
        if (!target) continue;
        if (no_trade_evos() && (kind == 5 || kind == 6 || kind == KIND_TRADE_FOR)) {
            if (!trade_evo_on_level(pokemon, kind, condition, item, &level)) continue;
            if (into && kind != 6 && level < best_level) continue;
            into = target; best_level = level;
            if (evolution) { wr8(evolution, KIND_LEVEL); wr16(evolution + 2, (u16)level); }
            continue;
        }
        if (kind < KIND_KNOWS_MOVE || !port_kind(pokemon, kind, condition, from, &level)) continue;
        if (into && level < best_level) continue;
        into = target; best_level = level;
        if (evolution) { wr8(evolution, (u8)kind); wr16(evolution + 2, (u16)condition); }
    }
    /* then those past the row's five (the MORE chunk), the game's kinds this one needs too */
    const u8* more = more_of(species);
    for (u32 i = 0; more && i < more[2] && !into; i++) {
        u8 e[6];
        memcpy(e, more + 4 + i * 6, 6);
#if COLO_XD
        colo_xd_evolution(e);
#endif
        u32 kind = e[0], condition = (u32)e[2] << 8 | e[3], target = (u32)e[4] << 8 | e[5], level = 0;
        int match = 0;
        if (!target) continue;
        if (mode == 0) {
            if (kind == 1) match = (pokemonBiosGetFriend(pokemon) & 0xFFFF) >= 220;
            else if (kind == KIND_LEVEL) match = pokemonBiosGetLevel(pokemon) >= condition;
            else if (no_trade_evos() && (kind == 5 || kind == 6 || kind == KIND_TRADE_FOR)) match = trade_evo_on_level(pokemon, kind, condition, item, &level);
            else if (kind >= KIND_KNOWS_MOVE) match = port_kind(pokemon, kind, condition, e[1], &level);
        } else if (mode == 1) match = kind == 7 && (trigger & 0xFFFF) == condition;
        else if (mode == 2) match = kind == 5 || (kind == 6 && item == condition) || (kind == KIND_TRADE_FOR && trade_partner && condition == trade_partner);
        if (!match) continue;
        into = target;
        if (evolution) { wr8(evolution, (u8)(no_trade_evos() && (kind == 5 || kind == 6 || kind == KIND_TRADE_FOR) ? KIND_LEVEL : kind)); wr16(evolution + 2, (u16)(level ? level : condition)); }
    }
    if (log_on > 0) colo_log("evolutions: Pokemon %u at level %u evolves into %u (mode %d, traded for %u)\n", species, pokemonBiosGetLevel(pokemon), into, mode, trade_partner);
    return into;
}

extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 slot);
extern void pokemonWazaCreate(gptr pokemon, u32 slot, u32 move);
static gptr party_pokemon(u32 slot)
{
    if (slot >= 100) {   /* (a test aid's: the PC's boxes, 30 places each) */
#if COLO_XD
        extern gptr colo_xd_pc_box_pokemon(s32 box, s32 slot);   /* (host/xd/pcboxes.c) */
        return savedataGetStatus(0, 3) ? colo_xd_pc_box_pokemon((s32)(slot - 100) / 30, (s32)(slot - 100) % 30) : 0;
#else
        extern gptr getPokemon__5PCBOXFScSc(gptr base, s8 box, s8 slot);
        return getPokemon__5PCBOXFScSc(0, (s8)((slot - 100) / 30), (s8)((slot - 100) % 30));
#endif
    }
    return heroBiosGetPokemonPtr(savedataGetStatus(0, 2), (u16)slot);
}

/* EGGS: u16 National number, u16 count, then that many u16 launcher move IDs.
 * Both games keep the National number at +0x12. The pack bytes stay resident. */
enum { EGG_MOVES = 32 };
static const u8* eggs[MORE_MAX];
static int have_eggs;
static u16 egg_word(const u8* p) { return (u16)((u32)p[0] << 8 | p[1]); }

void colo_eggs_load(const u8* d, u32 size)
{
    memset(eggs, 0, sizeof eggs);
    have_eggs = 0;
    while (size >= 4) {
        u32 national = egg_word(d), count = egg_word(d + 2), bytes = 4 + count * 2;
        if (bytes > size) break;
        if (national && national < MORE_MAX && count <= EGG_MOVES) { eggs[national] = d + 2; have_eggs = 1; }
        d += bytes;
        size -= bytes;
    }
}

static void offer_move(gptr pokemon, u16* out, u32* n, u16 move)
{
    if (!move || pokemonSearchWazaDataId(pokemon, move) >= 0) return;
    for (u32 i = 0; i < *n; i++) if (out[i] == move) return;
    out[(*n)++] = move;
}

/* The full list includes known moves so the Party menu can warn about forgetting a move it cannot restore. */
u32 colo_level_moves(gptr pokemon, u16* out, u8* levels)
{
    u32 species = pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF, level = pokemonBiosGetLevel(pokemon), n = 0;
    gptr table = rd32(SPECIES_TABLE), count = rd32(SPECIES_COUNT);
    if (!table || !count || !species || species >= rd32(count)) return 0;
    gptr row = table + species * SPECIES_ROW, list = row + SP_MOVES;
    for (u32 i = 0; i < LEVEL_MOVES + MORE_MOVES; i++) {
        u32 at = i < LEVEL_MOVES ? rd8(list + i * 4) : colo_more_level_move(species, i, 1);
        u32 move = i < LEVEL_MOVES ? rd16(list + i * 4 + 2) : colo_more_level_move(species, i, 0);
        if (!move || (COLO_XD && !at) || at > level) break;
        u32 k = 0;
        while (k < n && out[k] != move) k++;
        if (k < n) continue;
        levels[n] = (u8)at;
        out[n++] = (u16)move;
    }
    return n;
}

/* Without an EGGS chunk (XD without the launcher's file, or an older launcher's): the Egg Moves of the species' own row.
 * A row has eight, and only a first form's has any (Charmander's, not Charizard's), so each form before it is looked at
 * too, up to three forms in all. A Pokemon the disc hasn't is made from another's row, whose Egg Moves aren't its own. */
enum { EGG_ROW = 8, EGG_FORMS = 3, DISC_NATIONAL = 386 };
_Static_assert(EGG_ROW * EGG_FORMS <= EGG_MOVES, "a relearner's list");
static u32 evolves_from(u32 species)
{
    gptr table = rd32(SPECIES_TABLE);
    u32 count = rd32(rd32(SPECIES_COUNT));
    for (u32 from = 1; from < count; from++)
        for (u32 i = 0; i < EVOLUTIONS; i++) {
            gptr e = table + from * SPECIES_ROW + SP_EVOLUTIONS + i * 6;
            if (rd8(e) && rd16(e + 4) == species) return from;
        }
    return 0;
}
static u32 disc_eggs(gptr pokemon, u16* out, u32 species)
{
    u32 n = 0;
    for (u32 form = 0; form < EGG_FORMS; form++) {
        if (form && !(species = evolves_from(species))) break;
        gptr row = rd32(SPECIES_TABLE) + species * SPECIES_ROW;
        if (rd16(row + 0x12) > DISC_NATIONAL) continue;
        for (u32 i = 0; i < EGG_ROW; i++) offer_move(pokemon, out, &n, rd16(row + SP_EGG_MOVES + i * 2));
    }
    return n;
}

/* The teachers at Mt. Battle offer Egg Moves alone */
static u32 remembered(gptr pokemon, u16* out)
{
    u32 n = 0, species = pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF;
    gptr table = rd32(SPECIES_TABLE), count = rd32(SPECIES_COUNT);
    if (!table || !count || !species || species >= rd32(count)) return 0;
    if (!have_eggs) return disc_eggs(pokemon, out, species);
    u32 national = rd16(table + species * SPECIES_ROW + 0x12);
    const u8* entry = national < MORE_MAX ? eggs[national] : NULL;
#if COLO_XD
    gptr move_count = rd32(0x804E87F0u);
#else
    gptr move_count = rd32(0x80478DF8u);
#endif
    if (entry && move_count) {
        for (u32 i = 0; i < egg_word(entry); i++) {
            u32 move = egg_word(entry + 2 + i * 2);
#if COLO_XD
            move = colo_xd_move(move);
#endif
            if (move < rd32(move_count)) offer_move(pokemon, out, &n, (u16)move);
        }
    }
    return n;
}

#if COLO_XD
u32 colo_xd_remembered(gptr pokemon, gptr list, u32 capacity)
{
    u16 moves[EGG_MOVES];
    u32 n = remembered(pokemon, moves);
    if (n > capacity) n = capacity;
    for (u32 i = 0; i < n; i++) wr16(list + i * 2, moves[i]);
    return n;
}
#endif

/* COLO_EVOLUTIONS_LOG reports the Egg Moves the menu would offer. */
static void log_remembered(void)
{
    if (log_on < 0) log_on = getenv("COLO_EVOLUTIONS_LOG") && !strcmp(getenv("COLO_EVOLUTIONS_LOG"), "1");
    if (log_on <= 0) return;
    for (u32 slot = 0; slot < 6; slot++) {
        gptr pokemon = party_pokemon(slot);
        if (!pokemon || !pokemonCheckValid(pokemon)) continue;
        u16 moves[EGG_MOVES];
        u32 n = remembered(pokemon, moves), at = 0;
        char text[EGG_MOVES * 6 + 1] = {0};
        for (u32 i = 0; i < n; i++) at += snprintf(text + at, sizeof text - at, " %u", (u32)moves[i]);
        colo_log("evolutions: slot %u, Pokemon %u at level %u can remember:%s\n", slot,
                 pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF, pokemonBiosGetLevel(pokemon), text);
    }
}

#if !COLO_XD   /* (Colosseum's Move Deleter; XD has a relearner of its own) */
/* ---- the port's text, in a message group of its own (as host/gen4.c's) ---- */

enum { M_INTRO = 1, M_FORGET, M_REMEMBER, M_CANCEL, M_WHICH_POKEMON, M_WHICH_MOVE, M_NONE, M_CANT, M_ANOTHER, M_BYE, M_MORE, M_POOR };
/* {XX} is a control (FFFF XX), {XX:YY} one with a byte after; '‱' starts a speaker's line, as the game's own do */
#define ROW "{07:01}{07:01}"
static const struct { u32 key; const char* text; } texts[] = {
    { M_INTRO, "‱: Uh...{00}Oh, yes, I'm the MOVE DELETER.{03}‱: Don't be shocked, but...{00}I can make POKéMON forget their{00}moves.{03}"
               "‱: And for {50} POKé COUPONS, I can{00}help a POKéMON remember an{00}Egg Move.{03}"
               "‱: Which would you like me to do?" },
    { M_FORGET, ROW "FORGET A MOVE" },
    { M_REMEMBER, ROW "REMEMBER A MOVE" },
    { M_CANCEL, ROW "CANCEL" },
    { M_MORE, ROW "MORE MOVES" },
    { M_WHICH_POKEMON, "‱: Which POKéMON should remember{00}a move?" },
    { M_WHICH_MOVE, "‱: All right.{00}Which move should {32}{00}remember?" },
    { M_NONE, "‱: Hmmm...{00}There's no Egg Move that {32}{00}can remember.{03}‱: Would you like me to help{00}a different POKéMON remember{00}a move?" },
    { M_CANT, "‱: Hmmm...{00}I'm sorry to disappoint you, but{00}there's nothing that I can do for{00}this POKéMON.{03}"
              "‱: Would you like me to help{00}a different POKéMON remember{00}a move?" },
    { M_ANOTHER, "‱: Is there another move a POKéMON{00}should remember?" },
    { M_BYE, "‱: Come again if a POKéMON should{00}remember a move.{02}" },
    { M_POOR, "‱: Hmmm...{00}Remembering a move costs{00}{50} POKé COUPONS, and you don't{00}have enough.{03}"
              "‱: Come again if a POKéMON should{00}remember a move.{02}" },
};
static gptr msg_group;

static u32 hexbyte(const char* c) { char h[3] = { c[0], c[1], 0 }; return (u32)strtoul(h, NULL, 16); }

/* the text in the game's bytes: UTF-16 big-endian, a control as FFFF and its byte(s); `out` 0 measures */
static u32 encode(const char* text, gptr out)
{
    u32 at = 0;
    for (const char* c = text; *c; c++) {
        if (c[0] == '{') {
            if (out) { wr8(out + at, 0xFF); wr8(out + at + 1, 0xFF); wr8(out + at + 2, (u8)hexbyte(c + 1)); }
            at += 3;
            if (c[3] == ':') { if (out) wr8(out + at, (u8)hexbyte(c + 4)); at++; c += 6; }
            else c += 3;
            continue;
        }
        u32 u = (u8)*c;
        if ((u & 0xE0) == 0xC0 && c[1]) { u = (u & 0x1F) << 6 | ((u8)c[1] & 0x3F); c++; }
        else if ((u & 0xF0) == 0xE0 && c[1] && c[2]) { u = (u & 0x0F) << 12 | ((u8)c[1] & 0x3F) << 6 | ((u8)c[2] & 0x3F); c += 2; }
        if (out) { wr8(out + at, (u8)(u >> 8)); wr8(out + at + 1, (u8)u); }
        at += 2;
    }
    if (out) { wr8(out + at, 0); wr8(out + at + 1, 0); }
    return at + 2;
}

static void make_messages(void)
{
    u32 n = sizeof texts / sizeof texts[0], size = 0x10 + n * 8;
    for (u32 i = 0; i < n; i++) size += encode(texts[i].text, 0);
    msg_group = colo_low_alloc(size);
    memset(G(msg_group), 0, size);
    wr16(msg_group, MSG_GROUP); wr16(msg_group + 4, (u16)n);
    /* by key, as the game looks a key up (a binary search) */
    u32 order[sizeof texts / sizeof texts[0]];
    for (u32 i = 0; i < n; i++) {
        u32 j = i;
        for (; j > 0 && texts[order[j - 1]].key > texts[i].key; j--) order[j] = order[j - 1];
        order[j] = i;
    }
    u32 at = 0x10 + n * 8;
    for (u32 k = 0; k < n; k++) {
        wr32(msg_group + 0x10 + k * 8, texts[order[k]].key); wr32(msg_group + 0x14 + k * 8, at);
        at += encode(texts[order[k]].text, msg_group + at);
    }
}

/* the group joins the game's, with the font of its first */
static void attach_messages(void)
{
    extern gptr GSmsgOpen(gptr group);
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 8)) return;
    if (!msg_group) make_messages();
    for (gptr g = rd32(system + 8); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) return;
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));
    }
    GSmsgOpen(msg_group);
}

/* ---- the relearner ---- */

extern void winMsgOpenFieldWithSE(u32 message, s32 window, s32 a, s32 b);
extern s32 std011_dialogDisplayYesNoMenu(void);
extern u32 menuSubOpenSelect(u8 style, gptr texts, u32 count, s32 x, s32 y, u32 cursor);
extern u32 menuPokemonOpen(u32 mode, u32 a, u32 b);
extern u16 pokemonBiosGetDarkpokemonDataId(gptr pokemon);
extern u8 darkPokemonCheckFlag14(u16 id);
extern gptr pokemonBiosGetNicknamePtr(gptr pokemon);
extern void msgctrlSetValue(u32 slot, u32 value);
extern u32 wazaGetStatus(gptr waza, u32 move, u32 field, u32 index);
extern s32 evolutionWazaLearn(gptr pokemon, u32 move, gptr slot, s32 mode, u32 forget, u32 arg);
extern u32 scriptAddPokecoupon(s32 delta);

int colo_relearner_on(void) { return (flags & FLAG_RELEARNER) != 0; }

/* Where the menu goes: its rows end above the field's message window, at the left as the game's YES/NO is */
enum { MENU_X = 72, MENU_BOTTOM = 272, MENU_ROW = 21 };

/* A row of the script menu (0xE7): the message ids in game memory; the row chosen, or -1 for B */
static s32 choose(const u32* ids, u32 n)
{
    static gptr list;
    if (!list) list = colo_low_alloc(16 * 4);
    for (u32 i = 0; i < n; i++) wr32(list + i * 4, ids[i]);
    return (s32)menuSubOpenSelect(1, list, n, MENU_X, MENU_BOTTOM - (s32)n * MENU_ROW, 0);
}

/* The move chosen of the list, ten to a page and MORE MOVES for the next, or 0 */
static u32 choose_move(const u16* moves, u32 n)
{
    for (u32 first = 0;;) {
        u32 ids[PAGE + 1], k = 0;
        for (; k < PAGE && first + k < n; k++) ids[k] = wazaGetStatus(0, moves[first + k], 1, 0);
        int more = n > PAGE;
        if (more) ids[k] = MSG(M_MORE);
        s32 at = choose(ids, k + (more ? 1 : 0));
        if (at < 0) return 0;
        if ((u32)at < k) return moves[first + (u32)at];
        first = first + PAGE < n ? first + PAGE : 0;
    }
}

static int yes(void) { return (s8)std011_dialogDisplayYesNoMenu() == 0; }

/* the player's Poke Coupons (the hero's status 0xD, as the coupon shop reads them) */
static u32 coupons(void) { return (u32)heroGetStatus(0, ST_COUPONS, 0); }

static void relearn(void)
{
    static gptr slot_out;
    if (!slot_out) slot_out = colo_low_alloc(4);
    for (;;) {
        if (coupons() < MOVE_PRICE) {
            msgctrlSetValue(0x50, MOVE_PRICE);
            winMsgOpenFieldWithSE(MSG(M_POOR), 1, 0, 1);
            return;
        }
        winMsgOpenFieldWithSE(MSG(M_WHICH_POKEMON), 1, 0, 1);
        s32 slot = (s32)menuPokemonOpen(6, 0, 0);
        if (slot < 0) break;
        gptr pokemon = party_pokemon((u32)slot);
        u16 dark = pokemon ? pokemonBiosGetDarkpokemonDataId(pokemon) : 0;
        if (!pokemon || !pokemonCheckValid(pokemon) || (dark && !darkPokemonCheckFlag14(dark))) {
            winMsgOpenFieldWithSE(MSG(M_CANT), 1, 0, 1);
            if (yes()) continue;
            break;
        }
        u16 moves[EGG_MOVES];
        u32 n = remembered(pokemon, moves);
        msgctrlSetValue(0x32, pokemonBiosGetNicknamePtr(pokemon));
        if (!n) {
            winMsgOpenFieldWithSE(MSG(M_NONE), 1, 0, 1);
            if (yes()) continue;
            break;
        }
        winMsgOpenFieldWithSE(MSG(M_WHICH_MOVE), 1, 0, 1);
        u32 move = choose_move(moves, n);
        if (move) {
            wr8(slot_out, 0);
            /* "learned", or which to forget (the game's own screen and messages), or none */
            if (evolutionWazaLearn(pokemon, move, slot_out, 0, FORGET_SCREEN, 0)) pokemonWazaCreate(pokemon, rd8(slot_out), move);
            /* paid for once it's remembered (not when the player backs out of forgetting one) */
            if (pokemonSearchWazaDataId(pokemon, (u16)move) >= 0) {
                scriptAddPokecoupon(-MOVE_PRICE);
                colo_log("relearner: move %u remembered for %u coupons, %u left\n", move, MOVE_PRICE, coupons());
            }
        }
        winMsgOpenFieldWithSE(MSG(M_ANOTHER), 1, 0, 1);
        if (!yes()) break;
    }
    winMsgOpenFieldWithSE(MSG(M_BYE), 1, 0, 1);
}

/* The Move Deleter's first words: its own, or with the relearner, its own and the offer */
u32 colo_move_deleter_intro(u32 own)
{
    if (!colo_relearner_on()) return own;
    attach_messages();
    msgctrlSetValue(0x50, MOVE_PRICE);   /* (its {50}: the price) */
    return MSG(M_INTRO);
}

/* What the player says to them: 0 forget a move (as its yes), 1 not (its no), 2 done (the relearner said goodbye) */
s32 colo_move_deleter_choice(void)
{
    if (!colo_relearner_on()) return yes() ? 0 : 1;
    attach_messages();
    static const u32 ids[] = { MSG(M_FORGET), MSG(M_REMEMBER), MSG(M_CANCEL) };
    switch (choose(ids, 3)) {
    case 0: return 0;
    case 1: relearn(); return 2;
    default: return 1;
    }
}

/* ---- test aids, from the game thread reading the pad (host/test.c) ---- */
static int deleter_pending;

/* the field's event step (host/saveanywhere.c's heroMoveRunEvent): the Move Deleter, run as a talk script runs it */
void colo_evolutions_event(void)
{
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern void std086_sequenceJump86(s32 slot, s32 item);
    if (!deleter_pending) return;
    deleter_pending = 0;
    colo_log("test deleter: start\n");
    log_remembered();
    heroMoveInitEvent();
    std086_sequenceJump86(0, 0);
    heroMoveTermEvent();
    colo_log("test deleter: done\n");
}
#endif

#if COLO_XD
/* XD's Move Teacher (Mt. Battle's Pokemon Center), as its script runs it: the list of moves to remember
 * (menuScriptWazaMeijin), then the move taught in a free slot, or over the one the player picks (the status screen's
 * "learn a move" mode, the script's Pokemon method 0x25) */
static void test_relearn(u32 slot)
{
    extern s32 menuScriptWazaMeijin(s32 slot);
    extern s32 menuPokemonStatusOpenWazaLearn(gptr pokemon, u16 move);
    extern u8 pokemonGetWazaCount(gptr pokemon);
    gptr pokemon = party_pokemon(slot);
    log_remembered();
    s32 move = menuScriptWazaMeijin((s32)slot);
    colo_log("test relearn: slot %u (Pokemon %u at level %u) chose move %d\n", slot, pokemonGetStatus(pokemon, 0, ST_SPECIES, 0),
             pokemonBiosGetLevel(pokemon), move);
    if (move <= 0) return;
    s32 at = pokemonGetWazaCount(pokemon);
    if (at >= 4) at = menuPokemonStatusOpenWazaLearn(pokemon, (u16)move);
    if (at >= 0 && at < 4) pokemonWazaCreate(pokemon, (u32)at, (u32)move);
    colo_log("test relearn: move %d in slot %d\n", move, at);
}
#endif

void colo_evolutions_test(u32 reads)
{
    static int partied, deleted, evolved;
    const char* tp = getenv("COLO_TEST_PARTY");
    if (tp && !partied && reads > (u32)atoi(tp)) {
        extern void pokemonCreate(gptr pokemon, u32 species, u32 level, gptr trainer);
        extern gptr gamedataGetStatus(u32 index, u32 type);
        extern void pokemonWazaInit(gptr pokemon, u32 slot);
        partied = 1;
        /* read;slot:species:level[:move...];... */
        for (const char* e = strchr(tp, ';'); e; e = strchr(e + 1, ';')) {
            u32 v[8] = { 0 }, n = 0;
            for (const char* c = e + 1; n < 8; c++) {
                v[n++] = (u32)strtoul(c, NULL, 0);
                while (*c && *c != ':' && *c != ';') c++;
                if (*c != ':') break;
            }
            gptr pokemon = party_pokemon(v[0]);
            pokemonCreate(pokemon, v[1], v[2], gamedataGetStatus(0, 1));   /* the player's, as a gift's */
            for (u32 i = 0; i < 4 && n > 3; i++) {
                pokemonWazaInit(pokemon, i);
                if (3 + i >= n) continue;
                /* a move past the game's move table goes in as a save made with more moves holds it (host/types.c's test) */
#if COLO_XD
                gptr count_at = rd32(0x804E87F0u);
                enum { MOVES_AT = 0x80 };
#else
                gptr count_at = rd32(0x80478DF8u);
                enum { MOVES_AT = 0x78 };
#endif
                if (count_at && v[3 + i] >= rd32(count_at)) { wr16(pokemon + MOVES_AT + i * 4, (u16)v[3 + i]); wr8(pokemon + MOVES_AT + i * 4 + 2, 5); }
                else pokemonWazaCreate(pokemon, i, v[3 + i]);
            }
            colo_log("test party: slot %u is Pokemon %u at level %u, sex %u, moves %u %u %u %u @%u\n", v[0], v[1], v[2], pokemonGetStatus(pokemon, 0, ST_SEX, 0),
                     pokemonGetStatus(pokemon, 0, 0x7F, 0) & 0xFFFF, pokemonGetStatus(pokemon, 0, 0x7F, 1) & 0xFFFF, pokemonGetStatus(pokemon, 0, 0x7F, 2) & 0xFFFF,
                     pokemonGetStatus(pokemon, 0, 0x7F, 3) & 0xFFFF, reads);
        }
        /* COLO_TEST_CATCH=floor: the hero's, caught at floor, as a snag makes a Pokemon (heroCatchPokemon) */
        const char* tc = getenv("COLO_TEST_CATCH");
        for (const char* e = tc ? strchr(tp, ';') : NULL; e; e = strchr(e + 1, ';')) {
            extern void pokemonSetCatchStatus(gptr pokemon, u32 floor, u32 level, u32 ball, u32 sex, u32 rnd, gptr name);
            extern u8 heroBiosGetSexDataId(gptr hero);
            extern u32 heroBiosGetRnd(gptr hero);
            extern gptr heroBiosGetNamePtr(gptr hero);
            gptr hero = savedataGetStatus(0, 2), pokemon = party_pokemon((u32)strtoul(e + 1, NULL, 0));
            pokemonSetCatchStatus(pokemon, (u32)strtoul(tc, NULL, 0), pokemonGetStatus(pokemon, 0, 0x7A, 0) & 0xFF, 4, heroBiosGetSexDataId(hero),
                                  heroBiosGetRnd(hero), heroBiosGetNamePtr(hero));
            colo_log("test party: slot %u is the hero's, caught at floor %u\n", (u32)strtoul(e + 1, NULL, 0), pokemonGetStatus(pokemon, 0, 0x71, 0) & 0xFFFF);
        }
#if COLO_XD
        /* COLO_TEST_SHADOW=slot:id[,slot:id...]: that Shadow Pokemon of the disc's table (its Shadow moves and full gauge) */
        const char* td = getenv("COLO_TEST_SHADOW");
        for (const char* d = td; d && *d; d = strchr(d, ',') ? strchr(d, ',') + 1 : NULL) {
            extern void pokemonSetDarkPokemonStatus(gptr pokemon, u32 id);
            const u32 slot = (u32)strtoul(d, NULL, 0), id = strchr(d, ':') ? (u32)strtoul(strchr(d, ':') + 1, NULL, 0) : 0;
            gptr pokemon = party_pokemon(slot);
            pokemonSetDarkPokemonStatus(pokemon, id);
            colo_log("test party: slot %u is Shadow Pokemon %u, moves %u %u %u %u\n", slot, id, pokemonGetStatus(pokemon, 0, 0x7F, 0) & 0xFFFF,
                     pokemonGetStatus(pokemon, 0, 0x7F, 1) & 0xFFFF, pokemonGetStatus(pokemon, 0, 0x7F, 2) & 0xFFFF, pokemonGetStatus(pokemon, 0, 0x7F, 3) & 0xFFFF);
        }
#endif
        /* COLO_TEST_HIDDEN=slot[,slot...]: they have their species' hidden ability (host/species.c) */
        const char* ta = getenv("COLO_TEST_HIDDEN");
        for (const char* a = ta; a && *a; a = strchr(a, ',') ? strchr(a, ',') + 1 : NULL) {
            extern void colo_pokemon_set_hidden(gptr pokemon, int hidden);
            colo_pokemon_set_hidden(party_pokemon((u32)strtoul(a, NULL, 0)), 1);
        }
        /* COLO_TEST_HOLD=slot:item[,slot:item...]: what they hold (a trade evolution's item: Online Trades' tests) */
        const char* th = getenv("COLO_TEST_HOLD");
        for (const char* h = th; h && *h; h = strchr(h, ',') ? strchr(h, ',') + 1 : NULL) {
            extern void pokemonSetStatus(gptr pokemon, u32 species, u32 field, u32 index, u32 value);
            const u32 slot = (u32)strtoul(h, NULL, 0), item = strchr(h, ':') ? (u32)strtoul(strchr(h, ':') + 1, NULL, 0) : 0;
            pokemonSetStatus(party_pokemon(slot), 0, 0x82, 0, item);
            colo_log("test party: slot %u holds item %u\n", slot, pokemonGetStatus(party_pokemon(slot), 0, 0x82, 0) & 0xFFFF);
        }
        /* COLO_TEST_LOOK=slot:look[,slot:look...]: the look the Pokemon editor's Variant forces (host/pokemonlook.c) */
        const char* tl = getenv("COLO_TEST_LOOK");
        for (const char* l = tl; l && *l; l = strchr(l, ',') ? strchr(l, ',') + 1 : NULL) {
            extern void colo_pokemon_force_look(gptr pokemon, u32 look);
            const u32 slot = (u32)strtoul(l, NULL, 0), look = strchr(l, ':') ? (u32)strtoul(strchr(l, ':') + 1, NULL, 0) : 0;
            colo_pokemon_force_look(party_pokemon(slot), look);
            colo_log("test party: slot %u looks %x\n", slot, look);
        }
        /* COLO_TEST_SIZE=slot:hundredths[,...]: the size the Pokemon editor gives (host/pokemonsize.c; 0: its personality's) */
        const char* tz = getenv("COLO_TEST_SIZE");
        for (const char* z = tz; z && *z; z = strchr(z, ',') ? strchr(z, ',') + 1 : NULL) {
            extern void colo_pokemon_set_size(gptr pokemon, u32 hundredths);
            const u32 slot = (u32)strtoul(z, NULL, 0), size = strchr(z, ':') ? (u32)strtoul(strchr(z, ':') + 1, NULL, 0) : 0;
            colo_pokemon_set_size(party_pokemon(slot), size);
            colo_log("test party: slot %u is size %u\n", slot, size);
        }
    }
#if COLO_XD
    (void)deleted;
    const char* tr = getenv("COLO_TEST_RELEARN");
    static int relearned;
    if (tr && !relearned && reads > (u32)atoi(tr)) {
        extern void heroMoveInitEvent(void);
        extern void heroMoveTermEvent(void);
        relearned = 1;
        heroMoveInitEvent();
        test_relearn(strchr(tr, ':') ? (u32)atoi(strchr(tr, ':') + 1) : 0);
        heroMoveTermEvent();
    }
#else
    const char* td = getenv("COLO_TEST_DELETER");
    if (td && !deleted && reads > (u32)atoi(td)) { deleted = 1; deleter_pending = 1; colo_log("test deleter: at the next field event @%u\n", reads); }
#endif
    const char* te = getenv("COLO_TEST_EVOLVE");
    if (te && !evolved && reads > (u32)atoi(te)) {
        extern void pokemonEvolutionAll(gptr pokemon, u32 species, u32 extra, gptr evolution, u32 a, u32 b, u32 c, u32 d);
        static gptr out;
        if (!out) out = colo_low_alloc(16);
        evolved = 1;
        /* read[:slot]: each Pokemon in the party checked, and slot's evolved */
        const char* c = strchr(te, ':');
        for (u32 slot = 0; slot < 6; slot++) {
            gptr each = party_pokemon(slot);
            if (!each || !pokemonCheckValid(each)) continue;
            memset(G(out), 0, 16);
            u32 into = __wrap_pokemonEvolutionCheck(each, 0, 0, out, out + 4) & 0xFFFF;
            colo_log("test evolve: slot %u, Pokemon %u at level %u, sex %u, evolves into %u (kind %u, condition %u) @%u\n", slot,
                     pokemonGetStatus(each, 0, ST_SPECIES, 0), pokemonBiosGetLevel(each), pokemonGetStatus(each, 0, ST_SEX, 0), into, rd8(out + 4), rd16(out + 6), reads);
        }
        if (!c) return;
        gptr pokemon = party_pokemon((u32)atoi(c + 1));
        memset(G(out), 0, 16);
        u32 into = __wrap_pokemonEvolutionCheck(pokemon, 0, 0, out, out + 4) & 0xFFFF;
#if COLO_XD   /* (as a Rare Candy's level-up evolves it, menuUseItem, from the field: an event) */
        extern void heroMoveInitEvent(void);
        extern void heroMoveTermEvent(void);
        heroMoveInitEvent();
        if (into && into != 0xFFFF) pokemonEvolutionAll(pokemon, into, rd16(out), out + 4, 0, 1, 1, 0);
        heroMoveTermEvent();
#else
        if (into && into != 0xFFFF) pokemonEvolutionAll(pokemon, into, rd16(out), out + 4, 0, 1, 1, 0);
#endif
        colo_log("test evolve: now Pokemon %u\n", pokemonGetStatus(pokemon, 0, ST_SPECIES, 0));
    }
}
