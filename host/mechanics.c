/* Battle rules of a later generation, a port feature the player opts into (the launcher's Battle rules setting).
 * Colosseum plays by Ruby and Sapphire's rules, and still does without one.
 *
 * The rules come from the expansion file (host/pokemonpacks.c), its MECH chunk: the generation, which of its rules
 * are on (each a bit of `features`, so a later generation adds its own without changing these), every move's
 * category, and the moves whose numbers changed in that generation, as whole rows of the move table.
 *
 *   FEATURE_SPLIT: a move is physical or special by itself (Diamond and Pearl's split), not by its type. The game
 *     asks colo_move_category wherever it asked its type's category (patches/series/60-generation-mechanics.patch):
 *     damage, the type-boosting items, Hustle, Counter and Mirror Coat, and the trainers' AI choosing them.
 *   FEATURE_SANDSTORM_ROCK: a Rock-type Pokemon's Special Defense is half again as high in a sandstorm.
 *
 * MECH: u8 generation, 3 bytes 0, u32 features, u16 move count, u16 override count, a byte for each move (0 a
 * status move, 1 physical, 2 special) padded to 4, then each override: u16 move, u16 0, its 0x38-byte row; then (from
 * the launcher that has it) u16 species count, u16 0, and for each of the game's Pokemon whose abilities the generation
 * changed: u16 species, u8 u8 its two abilities, written into the species table as the moves are.
 *
 * XD (COLO_XD) reads the same rules, which number moves and lay out rows as Colosseum does: a later generation's move
 * is at its number + 20 there (after XD's Shadow moves, 355-374), not + 3 (colo_rules_move turns XD's number into the
 * rules'), XD's move and species rows are laid out as its own (host/xd/packs.c makes them), and XD's Shadow moves keep
 * the category XD gives them.
 *
 * Test aid: COLO_MECHANICS_LOG=1 logs each category the game asks for. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FEATURE_SPLIT = 1, FEATURE_SANDSTORM_ROCK = 2, MOVE_ROW = 0x38, WEATHER_SANDSTORM = 3, TYPE_ROCK = 5 };
#if COLO_XD
#define MOVE_TABLE 0x804E87F4u      /* waza_data */
#define MOVE_COUNT 0x804E87F0u      /* waza_data_number */
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number */
enum { SPECIES_ROW = 0x124, SP_ABILITIES = 0x32 };
#else
#define MOVE_TABLE 0x80478DFCu
#define MOVE_COUNT 0x80478DF8u
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
enum { SPECIES_ROW = 0x11C, SP_ABILITIES = 0x32 };
#endif

static u8 generation = 3;
static u32 features;
static u8* categories;
static u32 ncategories;
static const u8* overrides;
static u32 noverrides;
static const u8* species_abilities;
static u32 nspecies;
static int log_on = -1;

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }

/* The MECH chunk (its bytes stay the caller's) */
void colo_mechanics_load(const u8* d, u32 n)
{
    if (n < 12) return;
    u32 moves = be16(d + 8), count = be16(d + 10), table = 12 + ((moves + 3) & ~3u);
    if (table + count * (4 + MOVE_ROW) > n) { colo_log("mechanics: the rules are cut short\n"); return; }
    generation = d[0];
    features = be32(d + 4);
    categories = malloc(moves);
    memcpy(categories, d + 12, moves);
    ncategories = moves;
    overrides = d + table;
    noverrides = count;
    u32 after = table + count * (4 + MOVE_ROW);
    if (after + 4 <= n && after + 4 + be16(d + after) * 4u <= n) { nspecies = be16(d + after); species_abilities = d + after + 4; }
    colo_log("mechanics: generation %u rules (features %x), %u moves' categories, %u moves changed, %u Pokemon's abilities\n", generation, features, moves, count, nspecies);
}

u32 colo_mechanics_generation(void) { return generation; }

/* Whether a mechanic of the rules is on: bit `bit` of the features (host/mechanics.h names them; the launcher's
 * src/mechanics.js gives each its bit). Generation 6's are played by the Platinum engine (host/gen4.c), so they count
 * only under rules of generation 4 or later. */
int colo_mechanic(u32 bit)
{
    if (bit >= 32 || !(features >> bit & 1)) return 0;
    return bit < 2 || generation >= 4;
}

#if COLO_XD
enum { XD_SHADOW_FIRST = 355, XD_SHADOW_LAST = 374, XD_NEW_MOVE_SHIFT = 17 };   /* (XD's new moves: + 20, the rules': + 3) */
/* The rules' number for one of XD's moves: its own up to 354, none for a Shadow move, 17 down for a later
 * generation's */
u32 colo_rules_move(u32 move)
{
    move &= 0xFFFF;
    if (move < XD_SHADOW_FIRST) return move;
    if (move <= XD_SHADOW_LAST) return 0;
    return move - XD_NEW_MOVE_SHIFT;
}
/* and XD's number for one of the rules' */
u32 colo_xd_move(u32 move)
{
    move &= 0xFFFF;
    return move < XD_SHADOW_FIRST ? move : move + XD_NEW_MOVE_SHIFT;
}
/* XD's species row for one of the rules' (and the launcher's): a later generation's Pokemon, from Colosseum's 413 on,
 * come 2 later, past XD's own two rows after the egg (413 and 414, which its Poke Spots use) */
enum { RULES_SPECIES = 413, XD_SPECIES_SHIFT = 2 };
u32 colo_xd_species(u32 species)
{
    species &= 0xFFFF;
    return species >= RULES_SPECIES ? species + XD_SPECIES_SHIFT : species;
}
/* and the rules' number for one of XD's species: none for XD's own Poke Spot rows */
u32 colo_rules_species(u32 species)
{
    species &= 0xFFFF;
    if (species < RULES_SPECIES) return species;
    return species < RULES_SPECIES + XD_SPECIES_SHIFT ? 0 : species - XD_SPECIES_SHIFT;
}
/* XD's number for an item of the rules' (and the launcher's, and Colosseum's): Diamond and Pearl's, from Colosseum's
 * 0x224 on, come past XD's key items (host/gen4_game.h GAME_NEW_ITEM); and the rules' for one of XD's, none for one of
 * XD's key items there */
enum { RULES_NEW_ITEM = 0x224, XD_NEW_ITEM = 0x252 };
u32 colo_xd_item(u32 item)
{
    item &= 0xFFFF;
    return item >= RULES_NEW_ITEM ? item + (XD_NEW_ITEM - RULES_NEW_ITEM) : item;
}
u32 colo_rules_item(u32 item)
{
    item &= 0xFFFF;
    if (item < RULES_NEW_ITEM) return item;
    return item < XD_NEW_ITEM ? 0xFFFF : item - (XD_NEW_ITEM - RULES_NEW_ITEM);
}
#endif

/* Physical (1) or special (2), as the game asks it for a move of a type */
u32 colo_move_category(u32 move, u32 type)
{
#if COLO_XD
    extern u8 zokuseiBiosGetWazaKind(u32 type);
    extern u8 waza_GetZokuseiKindData(u32 move);   /* (a Shadow move's own) */
    extern u32 wazaCheckDarkWaza(u32 move);
    if ((wazaCheckDarkWaza(move & 0xFFFF) & 0xFF) == 1) return waza_GetZokuseiKindData(move & 0xFFFF);
    u32 by_type = zokuseiBiosGetWazaKind(type & 0xFFFF) & 0xFF, result = by_type;
    move = colo_rules_move(move);
#else
    extern u32 zokuseiDataBiosGetCategory(u32 type);
    u32 by_type = zokuseiDataBiosGetCategory(type & 0xFFFF) & 0xFF, result = by_type;
    move &= 0xFFFF;
#endif
    if ((features & FEATURE_SPLIT) && move < ncategories && categories[move]) result = categories[move];
    if (log_on < 0) log_on = getenv("COLO_MECHANICS_LOG") && !strcmp(getenv("COLO_MECHANICS_LOG"), "1");
    if (log_on) colo_log("mechanics: move %u, type %u: %s (its type's: %s)\n", move, type & 0xFFFF,
                         result == 1 ? "physical" : result == 2 ? "special" : "none", by_type == 1 ? "physical" : by_type == 2 ? "special" : "none");
    return result;
}

/* The category the move window shows for a move (host/movecategory.c): 1 physical, 2 special, 3 a status move; 0 with
 * no split (the rules of Colosseum's own generation, where a move's type decides it). A move the rules make physical
 * or special is that; any other is a status move when it has no power (the rules list status moves as 0, as they do
 * Colosseum's own moves), else what colo_move_category says for its type, as damage asks it. */
u32 colo_move_category_shown(u32 move)
{
    extern gptr wazaDataBiosGetPtr(u32 id);
    extern s16 wazaDataBiosGetIryoku(gptr ptr);
    extern u8 wazaDataBiosGetZokuseiDataId(gptr ptr);
    move &= 0xFFFF;
    if (!(features & FEATURE_SPLIT) || !move) return 0;
#if COLO_XD
    if (colo_rules_move(move) < ncategories && categories[colo_rules_move(move)]) return categories[colo_rules_move(move)];
#else
    if (move < ncategories && categories[move]) return categories[move];
#endif
    gptr row = wazaDataBiosGetPtr(move);
    if (!row) return 0;
    if (wazaDataBiosGetIryoku(row) == 0) return 3;
    u32 c = colo_move_category(move, wazaDataBiosGetZokuseiDataId(row)) & 0xFF;
    return c == 1 || c == 2 ? c : 0;
}

/* A defender's Special Defense for damage, in the weather there is */
u32 colo_mechanics_special_defense(u32 defender, u32 weather, u32 value)
{
    extern u8 fightOutPokemonIsZokuseiDataId(u32 pokemon, u32 type);
    if ((features & FEATURE_SANDSTORM_ROCK) && (weather & 0xFF) == WEATHER_SANDSTORM && (fightOutPokemonIsZokuseiDataId(defender, TYPE_ROCK) & 0xFF) == 1) {
        u32 raised = (value & 0xFFFF) * 3 / 2;
        if (log_on > 0) colo_log("mechanics: sandstorm raises a Rock type's Special Defense %u to %u\n", value & 0xFFFF, raised);
        return raised > 0xFFFF ? 0xFFFF : raised;
    }
    return value;
}

/* The moves whose numbers this generation changed, written into the move table (whichever copy the game has now) */
void colo_mechanics_sync(void)
{
    if (log_on < 0) log_on = getenv("COLO_MECHANICS_LOG") && !strcmp(getenv("COLO_MECHANICS_LOG"), "1");
    { extern void colo_gen4_sync(void); colo_gen4_sync(); }
    gptr species = rd32(SPECIES_TABLE), species_count = rd32(SPECIES_COUNT);
    for (u32 i = 0; i < nspecies && species && species_count; i++) {
        const u8* e = species_abilities + i * 4;
        u32 id = be16(e);
#if COLO_XD
        id = colo_xd_species(id);
#endif
        if (id && id < rd32(species_count) && (rd8(species + id * SPECIES_ROW + SP_ABILITIES) != e[2] || rd8(species + id * SPECIES_ROW + SP_ABILITIES + 1) != e[3])) {
            wr8(species + id * SPECIES_ROW + SP_ABILITIES, e[2]);
            wr8(species + id * SPECIES_ROW + SP_ABILITIES + 1, e[3]);
            if (log_on > 0) colo_log("mechanics: Pokemon %u's abilities now %u and %u\n", id, e[2], e[3]);
        }
    }
    gptr table = rd32(MOVE_TABLE), count_at = rd32(MOVE_COUNT);
    u32 count = table && count_at ? rd32(count_at) : 0;
    extern u32 colo_gen6_z_row_lent(void);   /* (a Z-Move's move, whose row has the Z-Move's name for the move: host/gen6_zmove.inc) */
    u32 lent = colo_gen6_z_row_lent();
    for (u32 i = 0; i < noverrides && count; i++) {
        const u8* o = overrides + i * (4 + MOVE_ROW);
        u32 move = be16(o);
        if (lent && move == lent) continue;
#if COLO_XD   /* the rules' row in XD's layout and numbers, over XD's own */
        extern void colo_xd_move_row(const u8* colosseum, u8* row);
        move = colo_xd_move(move);
        if (!move || move >= count) continue;
        u8 row[MOVE_ROW];
        memcpy(row, G(table + move * MOVE_ROW), MOVE_ROW);
        colo_xd_move_row(o + 4, row);
        if (memcmp(G(table + move * MOVE_ROW), row, MOVE_ROW)) {
            memcpy(G(table + move * MOVE_ROW), row, MOVE_ROW);
            if (log_on > 0) colo_log("mechanics: move %u's row is now the rules'\n", move);
        }
#else
        if (move && move < count && memcmp(G(table + move * MOVE_ROW), o + 4, MOVE_ROW)) memcpy(G(table + move * MOVE_ROW), o + 4, MOVE_ROW);
#endif
    }
    /* and the Fairy type's (host/types.c), over the rules' rows: Charm is a Fairy-type move under either rules */
    { extern void colo_types_sync(void); colo_types_sync(); }
    /* the game's own Pokemon's later base stats (host/species.c) */
    { extern void colo_species_sync(void); colo_species_sync(); }
    /* and a saved Pokemon's move the game hasn't now (a Fairy move with Gen 6 types off) forgotten (host/types.c) */
    { extern void colo_types_forget_unknown_moves(void); colo_types_forget_unknown_moves(); }
}
