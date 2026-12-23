/* The game's own Pokemon as a later generation's mechanics have them (the launcher's src/mechanics.js): their base
 * stats (gen6Stats: Pikachu, Butterfree, Clefable...) and hidden abilities (hiddenAbilities: Ninetales' Drought), from
 * the expansion file's SPCH chunk (host/pokemonpacks.c, host/xd/packs.c). Without it nothing changes.
 *
 * SPCH: u32 count, then each: u16 species (the launcher's numbers: Colosseum's), u8 flags (1: its stats), u8 its hidden
 * ability (0 none), u16 x 6 its base stats in a row's order (HP, Attack, Defense, Sp. Atk, Sp. Def, Speed). The stats
 * are written into the species table each sync, as the rules' rows are (colo_species_sync, from colo_mechanics_sync).
 *
 * A hidden ability: a Pokemon's ability is its species' first or second (the Pokemon's ability flag), and with the
 * mechanic on, a Pokemon marked for it has its species' hidden ability instead (colo_hidden_ability, asked first by the
 * game's pokemonGetTokuseiDataId: patches/series/76-gen6-rules.patch, patches/series-xd/410-xd-gen6-rules.patch). The
 * mark goes where the Pokemon's own data keeps it, so a battle's copy of the Pokemon has it too: Colosseum's ability
 * flag byte (0xCC) is 2; XD's is a bit of its own (the flags byte, 0x1D: 0x10, which XD leaves unused). A Pokemon gets
 * it from an online battle's member line (its ability slot 2: the team builder's sets, host/online.c), from the
 * story's Pokemon the player can get, one in ten by personality (colo_found_pokemon: patches/series/701-ability-
 * items.patch, series-xd/701-xd-ability-items.patch), from the Ability Patch (host/abilityitems.c), and from a trainer's
 * row the Story editor gave its hidden ability (colo_trainer_hidden: patches/series/820-story-hidden-abilities.patch,
 * series-xd/820-xd-story-hidden-abilities.patch; host/storyedits.c says how a row asks for it).
 *
 * SPEX: u32 count, then each: u16 species (the launcher's numbers), u16 its base experience (gen6Stats: generation 5
 * on gives each Pokemon its own, Blissey's 608, where Pokemon Ruby has 255), written into the species table each sync
 * as the stats are.
 *
 * Test aid: COLO_SPECIES_LOG=1 logs the chunk and each row written. */
#include "colo.h"
#include "mechanics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if COLO_XD
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data */
#define SPECIES_COUNT 0x804EA634u
enum { SPECIES_ROW = 0x124, SP_STATS = 0x8E, SP_EXP = 0x04, HIDDEN_AT = 0x1D, HIDDEN_BIT = 0x10 };
extern u32 colo_xd_species(u32 species);
#else
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
enum { SPECIES_ROW = 0x11C, SP_STATS = 0x84, SP_EXP = 0x06, HIDDEN_AT = 0xCC, HIDDEN_FLAG = 2 };
#endif
enum { ENTRY = 16, MAX_SPECIES = 1200 };

static const u8* entries;
static u32 count;
static const u8* exps;
static u32 nexps;
static u8 hidden_of[MAX_SPECIES];   /* by the game's species number */
static int log_on = -1;

static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static int logging(void)
{
    if (log_on < 0) log_on = getenv("COLO_SPECIES_LOG") && !strcmp(getenv("COLO_SPECIES_LOG"), "1");
    return log_on;
}
static u32 game_species(u32 id)
{
#if COLO_XD
    return colo_xd_species(id);
#else
    return id;
#endif
}

/* The SPCH chunk (its bytes stay the caller's) */
void colo_species_load(const u8* d, u32 n)
{
    if (n < 4 || 4 + be32(d) * ENTRY > n) { colo_log("species: the SPCH chunk is cut short\n"); return; }
    count = be32(d);
    entries = d + 4;
    u32 stats = 0, hidden = 0;
    for (u32 i = 0; i < count; i++) {
        const u8* e = entries + i * ENTRY;
        u32 id = game_species(be16(e));
        if (e[2] & 1) stats++;
        if (e[3] && id < MAX_SPECIES) { hidden_of[id] = e[3]; hidden++; }
    }
    colo_log("species: %u Pokemon have later base stats, %u a hidden ability\n", stats, hidden);
}

/* The SPEX chunk (its bytes stay the caller's) */
void colo_species_exp_load(const u8* d, u32 n)
{
    if (n < 4 || 4 + be32(d) * 4 > n) { colo_log("species: the SPEX chunk is cut short\n"); return; }
    nexps = be32(d);
    exps = d + 4;
    colo_log("species: %u Pokemon have later base experience\n", nexps);
}

/* each sync: the stats into the species table, as the game has it now */
void colo_species_sync(void)
{
    gptr table = rd32(SPECIES_TABLE), count_at = rd32(SPECIES_COUNT);
    if ((!entries && !exps) || !table || !count_at) return;
    u32 rows = rd32(count_at);
    for (u32 i = 0; i < nexps; i++) {
        u32 id = game_species(be16(exps + i * 4)), exp = be16(exps + i * 4 + 2);
        if (!id || id >= rows || !exp) continue;
        gptr at = table + id * SPECIES_ROW + SP_EXP;
        if (rd16(at) != exp) { wr16(at, (u16)exp); if (logging()) colo_log("species: Pokemon %u's base experience written\n", id); }
    }
    for (u32 i = 0; i < count; i++) {
        const u8* e = entries + i * ENTRY;
        u32 id = game_species(be16(e));
        if (!(e[2] & 1) || !id || id >= rows) continue;
        gptr row = table + id * SPECIES_ROW + SP_STATS;
        int changed = 0;
        for (u32 k = 0; k < 6; k++) if (rd16(row + k * 2) != be16(e + 4 + k * 2)) { wr16(row + k * 2, be16(e + 4 + k * 2)); changed = 1; }
        if (changed && logging()) colo_log("species: Pokemon %u's base stats written\n", id);
    }
}

/* The hidden ability a species has, under the mechanic, else 0 */
u32 colo_species_hidden(u32 species)
{
    species &= 0xFFFF;
    return species < MAX_SPECIES && colo_mechanic(M_HIDDEN_ABILITIES) ? hidden_of[species] : 0;
}

/* The same by the launcher's (Colosseum's) number, as an online battle's member line has it */
u32 colo_species_hidden_of(u32 species) { return colo_species_hidden(game_species(species & 0xFFFF)); }

enum { ST_SPECIES = 0x6E, ST_PERSONALITY = 0x6F };   /* pokemonGetStatus's */
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);

/* Whether the Pokemon is marked for its hidden ability, and marking it */
int colo_pokemon_hidden(gptr pokemon)
{
#if COLO_XD
    return pokemon && (rd8(pokemon + HIDDEN_AT) & HIDDEN_BIT) != 0;
#else
    return pokemon && rd8(pokemon + HIDDEN_AT) == HIDDEN_FLAG;
#endif
}
void colo_pokemon_set_hidden(gptr pokemon, int on)
{
    if (!pokemon) return;
#if COLO_XD
    u8 b = rd8(pokemon + HIDDEN_AT);
    wr8(pokemon + HIDDEN_AT, (u8)(on ? b | HIDDEN_BIT : b & ~HIDDEN_BIT));
#else
    if (on) wr8(pokemon + HIDDEN_AT, HIDDEN_FLAG);
    else if (rd8(pokemon + HIDDEN_AT) == HIDDEN_FLAG) wr8(pokemon + HIDDEN_AT, 0);
#endif
}

/* pokemonCreate, once pokemonInit has run: a new Pokemon has no mark, and no mint's nature (host/mints.c). Neither game's
 * pokemonInit clears the byte the mark is in (XD's flags byte keeps its spare bits, Colosseum's ability flag is set only
 * half the time) or the mint's field, so a Pokemon made where another was, or in a stack buffer, would otherwise keep
 * whatever was there. */
extern void colo_mint_forget(gptr pokemon);
void colo_new_pokemon(void* pokemon_p) { colo_pokemon_set_hidden(GA(pokemon_p), 0); colo_mint_forget(GA(pokemon_p)); }

/* A Pokemon the player can catch or is given (a Shadow Pokemon, one of XD's Poke Spot Pokemon, a gift), once its
 * personality is set: one in ten has its species' hidden ability, as its personality decides (the upper half, mod 10,
 * is 0), so the same Pokemon always has it and no random number is drawn. The mark is only ever set here, not cleared. */
void colo_found_pokemon(void* pokemon_p)
{
    const gptr pokemon = GA(pokemon_p);
    const u32 species = pokemon ? pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF : 0;
    if (!colo_species_hidden(species)) return;
    const u32 personality = pokemonGetStatus(pokemon, 0, ST_PERSONALITY, 0);
    if ((personality >> 16) % 10 == 0) colo_pokemon_set_hidden(pokemon, 1);
    if (logging())
        colo_log("species: found Pokemon %u (personality %08x)%s\n", species, personality,
                 colo_pokemon_hidden(pokemon) ? " has its hidden ability" : "");
}

/* A trainer's Pokemon, made from its row (fightTrainerCreateFightTrainerPokemonDataIdToPokemon), whose row asks for its
 * hidden ability: Colosseum's ability byte 2 (the disc's rows have 0, 1 or 0xFF: random), which pokemonSetTokuseiFlag
 * has just written as the Pokemon's ability flag; XD's row's last byte with 0x40 (unused on the disc). It has the mark
 * where its species has a hidden ability under the mechanic, and else its first ability: Colosseum's flag of 2, which
 * the game would read as a third slot, is put back to 0. */
void colo_trainer_hidden(void* pokemon_p)
{
    const gptr pokemon = GA(pokemon_p);
    if (!pokemon) return;
    const u32 species = pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF, hidden = colo_species_hidden(species);
    colo_pokemon_set_hidden(pokemon, hidden != 0);   /* (off: Colosseum's flag of 2 goes back to 0) */
    if (logging()) colo_log("species: trainer's Pokemon %u asks for its hidden ability: %s\n", species, hidden ? "it has it" : "none in this play, its first");
}
#if COLO_XD
/* XD: the same, from its DeckPokemon row (the game's pointer), where the row asks for it */
void colo_trainer_hidden_row(void* pokemon_p, const void* row_p)
{
    const gptr row = GA(row_p);
    if (row && (rd8(row + 0x1F) & 0x40)) colo_trainer_hidden(pokemon_p);
}
#endif

extern int colo_online_enabled(void);
static int ability_free(void)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("COLO_NO_ABILITIES");
        on = e && !strcmp(e, "1");
        if (on) colo_log("species: ability-free mode on (all abilities treated as Illuminate)\n");
    }
    return on && !colo_online_enabled();
}

/* pokemonGetTokuseiDataId asks first: the Pokemon's hidden ability, or 0 for the game's answer */
u32 colo_hidden_ability(gptr pokemon)
{
    if (!pokemon) return 0;
    if (ability_free()) return 35;   /* Illuminate: no effect in battle or the overworld */
    if (!colo_pokemon_hidden(pokemon)) return 0;
    return colo_species_hidden(pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF);
}
