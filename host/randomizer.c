/* Randomizer, a port feature: a run whose starters, Shadow Pokemon, trainers' teams and gifts are
 * other Pokemon, chosen by a seed.
 *
 * The seed lives in the save. COLO_RANDOMIZER=SEED:OPTIONS:GENERATIONS (seed in hex, the rest as
 * below; GENERATIONS has a bit for each generation, 1 for the first to 8 for the fourth) is only read when a save is made: savedataCreate stamps it into the save, or clears the
 * stamp when it is unset, as the game doesn't clear this part of a save itself. A save with no stamp
 * plays as the original game, whatever the setting, and a stamped save keeps its seed.
 *
 * The stamp sits in the part of the save body no section owns: the last section (exribbon) ends at
 * 0x1C467, and the game copies the body whole, so the stamp goes wherever the save goes.
 *
 * Teams are chosen once, from the seed alone, by rewriting common_rel's table of trainers' Pokemon
 * from a clean copy. Nothing is chosen in battle, so a rematch is the same team, and a Shadow Pokemon
 * is the same species at every meeting (each Shadow id is chosen once). Natures and individual values
 * are left to the game, as they are in the original. colo_randomizer_sync compares the stamp with
 * what is applied each frame, so this follows a load without knowing how a save was loaded.
 *
 * The save keeps its own list of the Shadow Pokemon, with each one's species as the disc has it (copied
 * when the save is made), and the PDA's Snag List shows that: darkPokemonSaveGet4A0 is wrapped so the
 * list names the species the run made each one.
 *
 * A later generation's Pokemon, which the launcher adds as it does a pack's (host/pokemonpacks.c), is chosen when the
 * run has its generation, and a pack's own when the run has OPTIONS' 64, whatever its generations. Such a run needs
 * those Pokemon loaded, and the same ones each time: without them it chooses from the rest, and with others added or
 * taken away its choices change, as each is a place in the list of what there is to choose from.
 *
 * OPTIONS' 128 (no repeats) keeps an evolution family from coming twice among the starters and Shadow Pokemon (when the
 * run leaves the starters, the ones the player chose in the picker, which the stamp keeps (CHOSEN_AT), or else the
 * game's own), and with trainers' Pokemon from coming twice in one trainer's team. A family is the species linked by the
 * species table's evolutions, a later generation's and a pack's own included, with Leafeon and Glaceon in Eevee's
 * (UNHELD_EVOLUTIONS). OPTIONS' 256 (base forms) chooses the starters and Shadow Pokemon only from first forms (make_obtainable_pool); trainers' Pokemon and
 * gifts are chosen as they are without it. Neither changes anything else: with neither, a seed chooses what it did
 * before them. Options from 256 on are the stamp's byte 7, which an older stamp has as 0.
 *
 * OPTIONS' 512 (spread, which the launcher sends with similar strength, 16) keeps similar strength's check but spreads its
 * choices. Without it a choice is any of the 24 Pokemon around the first in the run's list as strong as the one it
 * replaces (base stat total), so where the list has few Pokemon at the strength of many trainers' Pokemon those few came
 * up again and again (with only the fourth generation, Wormadam, Mothim and Chatot in about twice their share of
 * trainers' Pokemon), and the Pokemon just weaker than a run of equally strong ones took every choice of that run's
 * (Barboach, below the many at 290 to 300). With it, a choice is from the Pokemon closest in strength (band): those within
 * 10% of the one it replaces, the band widened 5% at a time while fewer than BAND_MIN are in it, with all of them eligible
 * under OPTIONS' 1024 (full band). Older spread saves keep the closest 24 and their original selection order.
 * Each is weighted by how few of the other choices of its kind can fall on it (weigh: the trainers'
 * Pokemon of the table, or of an XD deck, or the Shadow Pokemon), from the disc's Pokemon and the run's list alone, so it
 * is the same whenever and in whatever order the choices are made. A starter or gift, a choice of its own, is even across
 * its band. A stamp without 512 chooses as it did before it.
 *
 * Starters and gifts have their species written in the game's code (heroPokemonGet...), so those
 * are wrapped: pokemonCreate and pokemonWazaCreate swap the species and moves while one runs. The
 * starters a player chose on a new game (host/starters.c) are made the same way, when the run doesn't
 * choose them.
 *
 * COLO_RANDOMIZER_LOG=file writes what the seed chose (the launcher's spoiler log; a row line ends with the item held
 * before and after), and
 * COLO_RANDOMIZER_TRACE=1 logs each Pokemon the game makes while a run is on.
 *
 * Test aid: COLO_RANDOMIZER_ONLY=A,B,C,D (species ids) makes the starters A and B and every trainer's
 * Pokemon C or D in turn, to put chosen species in a battle.
 *
 * XD (COLO_XD): the same settings, choices and spoiler log, with XD's own tables and hooks (the end of this file).
 * - The stamp is in the save's reserve 1 (savedataGetStatus 0x11, body 0x1F940), which XD clears for a new save and
 *   otherwise never touches. XD's card holds a pack of the save's sections, not the body, and puts nothing of the
 *   reserves in it, so series-xd/70 copies the stamp into reserve 1's room in the pack when a save is written and back
 *   when one is read (colo_randomizer_xd_pack and _unpack). On the card: the newest slot (0x6000 or 0x2E000, 8-byte
 *   header, then the pack), decrypted as the game does (memcard.cpp's _memcard_Decryption), then at pack offset
 *   0xA0 + (u16 at 0x62) << 16 + (u16 at 0x60), the same 16 bytes as Colosseum's stamp.
 * - Trainers' and Shadow Pokemon are rows (0x20 bytes) of the decks' DPKM tables: each deck is rewritten as it is
 *   registered (the game reads one from the disc for its floor or battle), from a copy of the disc's rows. The story's
 *   deck has the Shadow Pokemon's rows (DeckData_DarkPokemon's DDPK says which row each Shadow id battles with), and
 *   with Mt. Battle's and the Orre Colosseum's decks the trainers' Pokemon; Quick Battle, the battle CDs and the
 *   simulator (their teams are the puzzle), Battle Bingo and the sample deck stay as they are. Each Shadow id is
 *   chosen once, from darkPokemonList's species (the save's list of the 83, which the P*DA's Shadow Monitor reads
 *   through DarkPokemon::getPokemonID, wrapped as darkPokemonSaveGet4A0 is in Colosseum).
 * - Kept as the disc has them, as the game checks them by species: XD-001 (Shadow id 73, Lugia: the Purification
 *   Chamber purifies it only as a Lugia, and the chamber puts id 73's heart gauge back to full otherwise), and the
 *   Shadow Togepi a script gives (id 81, scriptCatchPokemon 7: the trade for Elekid asks for a Togepi or Togetic). No
 *   other Shadow Pokemon becomes a Lugia.
 * - The starter (Eevee) and the gifts (scriptCatchPokemon 8-14: Elekid, Meditite, Shuckle and Larvitar in trades, and
 *   Mt. Battle's Chikorita, Cyndaquil and Totodile) are Hero::pokemonGet's parameters, wrapped: species, its own moves
 *   at the level, its experience points kept in the level for its growth rate. Poke Spot Pokemon are wild, not in any
 *   option, and stay. A later generation's Pokemon and a pack's own are host/xd/packs.c's rows (the launcher's file,
 *   its Colosseum numbers made XD's: a later generation's from 415, a pack's own in 252-276 and from 1102), chosen as
 *   in Colosseum.
 * - No repeats: a team is a DTNR row's six Pokemon (DeckTrainer: a bit at 4 for each that is a Shadow id, their DPKM rows
 *   or Shadow ids at 0x1C), and the kept Lugia and Togepi count among the Shadow Pokemon.
 * - COLO_RANDOMIZER_TRACE=1 logs each deck as it is rewritten, a starter or gift left as it is, and each Shadow id the
 *   save lists as another species; a starter or gift the run changes is always logged. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "trainer_sets.h"   /* (Difficulty's Showdown sets) */
extern u32 colo_mechanics_generation(void);   /* host/mechanics.c: the battle rules' generation (3: the games' own) */
extern int colo_mechanic(u32 bit);             /* and whether one of their mechanics is on (0: the physical/special split) */
static const TrainerSetTable* set_table(void);

enum {
    OPT_STARTERS = 1, OPT_SHADOW = 2, OPT_TRAINERS = 4, OPT_GIFTS = 8, OPT_SIMILAR = 16, OPT_NO_LEGENDARIES = 32, OPT_PACKS = 64,
    OPT_NO_REPEATS = 128, OPT_BASE_FORMS = 256, OPT_SPREAD = 512, OPT_FULL_BAND = 1024,
    STAMP_SIZE = 0x20, STAMP_MAGIC = 0x43524E44 /* CRND */, STAMP_VERSION = 1, CHECK = 0x5EEDC01Du,
    /* a species' row (common_rel's; XD's pokemon_data) */
    SP_NATIONAL = 0x12, SP_NAME = 0x18, SP_ABILITY2 = 0x33, LEARNSET_ROWS = 20, SP_TYPES = 0x30, EVOLUTIONS = 5, EVOLUTION_SIZE = 6,
    MOVES = 4, MAX_SPECIES = 4096, MAX_DARK = 256, NEAR = 12, BAND_MIN = 16, LEGACY_BAND_MAX = 24,
    TAG_STARTER = 1, TAG_GIFT = 2, TAG_SHADOW = 3, TAG_TRAINER = 4
};
#if COLO_XD
enum { SPECIES_SIZE = 0x124, SP_STATS = 0x8E, SP_EVOLUTIONS = 0xA6, SP_LEARNSET = 0xC4 };
/* main.dol's pointers to its species and move tables (host/xd/packs.c may point them at bigger copies) */
#define SPECIES_TABLE 0x804EA638u
#define SPECIES_COUNT 0x804EA634u
#define MOVE_TABLE 0x804E87F4u
#else
enum {
    STAMP = 0x1DF80,
    /* a species' row of common_rel, and a trainer's Pokemon */
    SPECIES_SIZE = 0x11C, SP_STATS = 0x84, SP_EVOLUTIONS = 0x9C, SP_LEARNSET = 0xBA,
    ROW_SIZE = 0x50, ROW_ABILITY = 0, ROW_DARK = 3, ROW_LEVEL = 4, ROW_SPECIES = 0xA, ROW_ITEM = 0x12, ROW_NICKNAME = 0x14, ROW_MOVES = 0x36, ROW_MOVE_STEP = 8,
    GIFT_PLUSLE = 1, GIFT_HOOH = 2,
    /* a trainer (fightTrainerDataBiosGetPtr's rows): its team is the six rows of the table above from its first */
    TRAINER_SIZE = 0x34, TRAINER_FIRST = 4, TEAM = 6
};
/* main.dol's pointers to common_rel's tables and their counts (_prolog), and the save in use */
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
#define ROW_TABLE 0x80478F14u
#define ROW_COUNT 0x80478F10u
#define CURRENT_SAVE 0x8047ADB8u
#define TRAINER_TABLE 0x80478F24u
#define TRAINER_COUNT 0x80478F20u
#endif

typedef struct { u32 seed; u16 options; u8 generations; u16 chosen[2]; } Run;   /* (chosen: the stamp's CHOSEN_AT) */

static const u16 LEGENDARIES[] = {144, 145, 146, 150, 151, 243, 244, 245, 249, 250, 251, 377, 378, 379, 380, 381, 382, 383, 384, 385, 386,
    480, 481, 482, 483, 484, 485, 486, 487, 488, 489, 490, 491, 492, 493,   /* Uxie to Arceus */
    494, 638, 639, 640, 641, 642, 643, 644, 645, 646, 647, 648, 649,        /* Victini, Cobalion to Genesect */
    716, 717, 718, 719, 720, 721,                                           /* Xerneas to Volcanion */
    772, 773, 785, 786, 787, 788, 789, 790, 791, 792, 793, 794, 795, 796, 797, 798, 799, 800, 801, 802, 803, 804, 805, 806, 807};   /* Type: Null, Silvally, the Tapus, Cosmog to Lunala, the Ultra Beasts, Necrozma to Zeraora */

static Run applied;            /* what the table holds now; options 0 for none */
extern u16 colo_starters_species(u32 slot);   /* host/starters.c: the ones the player chose, or 0 */
#if !COLO_XD
static u8* clean;              /* the table as the disc has it */
static u32 clean_rows;
static gptr making;            /* the save savedataCreate is making */
static u16 override;           /* the species a gift running now becomes */
static u8 override_level;
#endif
static u16 shadow_was[MAX_DARK], shadow_now[MAX_DARK];   /* each Shadow id's species on the disc, and in the run (0: not changed) */

static gptr species_row(u32 id) { return rd32(SPECIES_TABLE) + id * SPECIES_SIZE; }
static u32 species_count(void) { return rd32(SPECIES_TABLE) && rd32(SPECIES_COUNT) ? rd32(rd32(SPECIES_COUNT)) : 0; }
static u32 national(u32 id) { return rd16(species_row(id) + SP_NATIONAL); }

/* ---- The Story editor's "Your run" (COLO_STORY_TEAMS=file): the trainers' Pokemon as this play battles them ----
 * The launcher shows a save's randomized run and Difficulty's teams from this file, as the game has them once it has
 * applied them to the save in use: the rows that differ from the disc's (the run's choices, Difficulty's levels,
 * evolutions and added Pokemon, More Shadow Pokemon's and the Story editor's), each whole, as hex. Colosseum writes
 * FILE (its table of trainers' Pokemon) each time it applies a run or Difficulty; XD writes FILE-deckKIND for each deck it
 * rewrites (the story's 1, Mt. Battle's 2, the Orre Colosseum's 6), as the game reads it, with every trainer's six slots
 * and, for the story's, the Shadow Pokemon's DDPK rows. Each starts
 *   storyteams 1 GAME [deck KIND]
 *   run SEED OPTIONS GENERATIONS   (the stamp's run, seed in hex; all 0 for a save that isn't a run)
 *   key KEY                        (COLO_STORY_TEAMS_KEY as given: the launcher's settings for this play)
 *   species N                      (the species table's rows: the numbers a row's species are)
 * and is written whole (a .tmp file renamed over it), so the launcher never reads half of one. */
static FILE* story_teams_begin(const char* suffix, char* name, u32 size)
{
    const char* path = getenv("COLO_STORY_TEAMS");
    if (!path || !*path) return NULL;
    snprintf(name, size, "%s%s.tmp", path, suffix);
    return fopen(name, "w");
}
static void story_teams_header(FILE* f, const Run* run, const char* deck)
{
    const char* key = getenv("COLO_STORY_TEAMS_KEY");
    fprintf(f, "storyteams 1 %s%s\nrun %08X %u %u\nkey %s\nspecies %u\n", COLO_XD ? "xd" : "colosseum", deck,
            run->options ? run->seed : 0, run->options, run->options ? run->generations : 0, key && *key ? key : "-", species_count());
}
static void story_teams_end(FILE* f, char* name)
{
    int ok = fclose(f) == 0;
    char final[1100];
    snprintf(final, sizeof final, "%s", name);
    final[strlen(final) - 4] = 0;   /* (less ".tmp") */
#ifdef _WIN32
    if (ok) remove(final);   /* rename doesn't replace a file on Windows */
#endif
    if (!ok || rename(name, final) != 0) remove(name);
}
static void story_teams_hex(FILE* f, gptr at, u32 size)
{
    for (u32 i = 0; i < size; i++) fprintf(f, "%02x", rd8(at + i));
}
/* No run nor Difficulty for the save in use: the disc's teams (and the Story editor's), which the launcher knows */
static void story_teams_none(const char* suffix)
{
    const char* path = getenv("COLO_STORY_TEAMS");
    if (!path || !*path) return;
    char name[1100];
    snprintf(name, sizeof name, "%s%s", path, suffix);
    remove(name);
}
/* host/pokemonpacks.c's, and host/xd/packs.c's in XD */
extern int colo_pokemon_packs_species(u32 id);
extern int colo_pokemon_packs_generation_species(u32 id);
/* A pack's own Pokemon, not a later generation's */
static int pack_species(u32 id) { return colo_pokemon_packs_species(id) && !colo_pokemon_packs_generation_species(id); }
#define generation_species colo_pokemon_packs_generation_species

/* host/storyedits.c: a species this play has (the game's numbers): the disc's own (no empty row, nor the egg), or a later
 * generation's or a pack's Pokemon that is loaded (host/pokemonpacks.c, host/xd/packs.c) */
enum { LATER_FROM = COLO_XD ? 415 : 413, EMPTY_FIRST = 252, EMPTY_LAST = 276 };
int colo_species_later(u32 id) { return id >= LATER_FROM || (id >= EMPTY_FIRST && id <= EMPTY_LAST); }
int colo_species_usable(u32 id)
{
    if (!id || id >= species_count()) return 0;
    if (colo_pokemon_packs_species(id)) return 1;
    return !colo_species_later(id) && national(id) != 0;
}
u32 colo_species_name(u32 id) { return rd32(species_row(id) + SP_NAME); }
int colo_species_ability2(u32 id) { return rd8(species_row(id) + SP_ABILITY2) != 0; }
/* host/storyedits.c's added Shadow Pokemon (addshadow lines) */
extern u32 colo_story_edits_shadow_count(void);
extern int colo_story_edits_shadow_get(u32 i, u32* deck, u32* trainer, u32* slot, u32* level, u16* moves);
extern const u8* colo_story_edits_row(u32 deck, u32 row);

static u32 strength(u32 id)
{
    u32 total = 0;
    for (u32 i = 0; i < 6; i++) total += rd16(species_row(id) + SP_STATS + i * 2);
    return total;
}

static int legendary(u32 number)
{
    for (u32 i = 0; i < sizeof LEGENDARIES / sizeof *LEGENDARIES; i++) if (LEGENDARIES[i] == number) return 1;
    return 0;
}

static u64 mix64(u32 seed, u32 tag, u32 index)   /* splitmix64: every choice stands alone, in any order */
{
    u64 z = ((u64)seed << 32 | (u64)tag << 24 | index) + 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

static u32 mix(u32 seed, u32 tag, u32 index)
{
    return (u32)(mix64(seed, tag, index) >> 16);
}

/* A generation's bit in a run: 1 for the first, to 64 for the seventh (to 807), 0 past that */
static u32 generation_bit(u32 number)
{
    return number <= 151 ? 1 : number <= 251 ? 2 : number <= 386 ? 4 : number <= 493 ? 8 : number <= 649 ? 16 : number <= 721 ? 32 : number <= 807 ? 64 : 0;
}

/* The Alola forms' own rows (the launcher's generation 6 file, rows 748-765 there: + 26 in Colosseum, + 28 in XD, as
 * host/gen4.c's SP_MAROWAK_ALOLA). Each has its base's National number, of the first generation, but the forms are the
 * seventh's: a run without it gave an Alolan Meowth. */
enum { ALOLA_FIRST = 748 + (COLO_XD ? 28 : 26), ALOLA_LAST = 765 + (COLO_XD ? 28 : 26) };
static u32 species_generation_bit(u32 id)
{
    if (id >= ALOLA_FIRST && id <= ALOLA_LAST && generation_species(id)) return 64;
    return generation_bit(national(id));
}

static u16 family[MAX_SPECIES];   /* each species' evolution family, as its lowest id (with OPT_NO_REPEATS) */
static u16 same_number[MAX_SPECIES];   /* each species' first row of its National number (a form's, its base's; with OPT_NO_REPEATS) */

/* Evolutions the species table can't hold, by National Pokedex number: Eevee's five places are full, and the port has no
 * place for Leafeon's, Glaceon's or Sylveon's, but they are Eevee's family all the same. */
static const u16 UNHELD_EVOLUTIONS[][2] = { { 133, 470 }, { 133, 471 }, { 133, 700 } };

/* What a species evolves into (up to EVOLUTIONS + 3): its row's, then any of UNHELD_EVOLUTIONS the table has */
static u32 evolutions_of(u32 id, u32 count, u32* into)
{
    u32 n = 0, number = pack_species(id) ? 0 : national(id);
    for (u32 e = 0; e < EVOLUTIONS; e++) {
        gptr at = species_row(id) + SP_EVOLUTIONS + e * EVOLUTION_SIZE;
        u32 to = rd16(at + 4);
        if (rd8(at) && to && to != id && to < count) into[n++] = to;
    }
    for (u32 i = 0; i < sizeof UNHELD_EVOLUTIONS / sizeof *UNHELD_EVOLUTIONS; i++) {
        if (!number || UNHELD_EVOLUTIONS[i][0] != number) continue;
        for (u32 to = 1; to < count; to++)
            if (national(to) == UNHELD_EVOLUTIONS[i][1] && !pack_species(to)) { into[n++] = to; break; }
    }
    return n;
}

static u32 family_of(u32 id) { while (family[id] != id) id = family[id] = family[family[id]]; return id; }

static void join_families(u32 x, u32 y)
{
    u32 a = family_of(x), b = family_of(y);
    if (a < b) family[b] = (u16)a; else family[a] = (u16)b;
}

/* Families from the species table's evolutions (5 of 6 bytes: kind, 0, condition, into), each the species it holds
 * that are linked by evolving, either way: a later generation's added evolutions (host/evolutions.c) and a pack's own
 * Pokemon's join theirs, and so do UNHELD_EVOLUTIONS. A form with a row of its own (src/form-rows.js: Wormadam's
 * Sandy and Trash Cloaks, Rotom's appliances, the Alola forms) has its base's National number and joins its base's
 * family: none evolves from its base, so each was a family of its own, and a run with no repeats could make Wormadam
 * and Wormadam's Sandy Cloak both Shadow Pokemon, both WORMADAM in the game. (A pack's own Pokemon may share its
 * base's number too, and stays apart.) */
static void make_families(void)
{
    static u16 first_of[2048];   /* the first species row of each National number */
    u32 count = species_count();
    if (count > MAX_SPECIES) count = MAX_SPECIES;
    for (u32 id = 0; id < MAX_SPECIES; id++) family[id] = same_number[id] = (u16)id;
    memset(first_of, 0, sizeof first_of);
    for (u32 id = 1; id < count; id++) {
        u32 into[EVOLUTIONS + 3], n = evolutions_of(id, count, into), number = pack_species(id) ? 0 : national(id);
        for (u32 e = 0; e < n; e++) join_families(id, into[e]);
        if (!number || number >= sizeof first_of / sizeof *first_of) continue;
        if (first_of[number]) { join_families(first_of[number], id); same_number[id] = first_of[number]; }
        else first_of[number] = (u16)id;
    }
    for (u32 id = 0; id < count; id++) family[id] = (u16)family_of(id);
}

/* What a choice that may not repeat looks at: the species, or with OPT_NO_REPEATS its family. A list of what is taken
 * keeps both: TAKEN_KIN at the family's place (the species' own without no repeats), TAKEN_SPECIES at the place of its
 * National number (with no repeats, so a form counts as its base; species_free, for when every family is taken) */
enum { TAKEN_KIN = 1, TAKEN_SPECIES = 2 };
static u32 kin(const Run* run, u32 id) { return (run->options & OPT_NO_REPEATS) && id < MAX_SPECIES ? family[id] : id; }
static u32 number_of(const Run* run, u32 id) { return (run->options & OPT_NO_REPEATS) && id < MAX_SPECIES ? same_number[id] : id; }
static int is_taken(const Run* run, const u8* taken, u32 id) { return taken && id < MAX_SPECIES && (taken[kin(run, id)] & TAKEN_KIN); }
static void take(const Run* run, u8* taken, u32 id) { if (id < MAX_SPECIES) { taken[kin(run, id)] |= TAKEN_KIN; taken[number_of(run, id)] |= TAKEN_SPECIES; } }

/* The species a run may use, weakest first (ties by id, so the order is the same everywhere). */
static u32 make_pool(const Run* run, u16* pool)
{
    u32 n = 0, count = species_count();
    if (count > MAX_SPECIES) count = MAX_SPECIES;
    for (u32 id = 1; id < count; id++) {
        u32 number = national(id);
        if (!number) continue;
        /* a pack's own Pokemon (pokemonpacks.c) is in no generation: the run has them or not */
        if (pack_species(id)) { if (!(run->options & OPT_PACKS)) continue; }
        else if (!(run->generations & species_generation_bit(id))) continue;
        if ((run->options & OPT_NO_LEGENDARIES) && legendary(number)) continue;
        u32 at = n++, power = strength(id);
        while (at && strength(pool[at - 1]) > power) { pool[at] = pool[at - 1]; at--; }
        pool[at] = (u16)id;
    }
    if (run->options & OPT_NO_REPEATS) make_families();
    return n;
}

/* The pool for the Pokemon a player gets, the starters and Shadow Pokemon: with OPT_BASE_FORMS, only first forms (and
 * Pokemon that don't evolve), in the pool's order. A Pokemon evolves from another when the other is in the run, or is of
 * its own generation or an earlier one: Gallade is never a first form, but Snorlax is in a run without the fourth
 * generation, whose Munchlax came later (so whether that generation is loaded doesn't change such a run). */
static u32 make_obtainable_pool(const Run* run, u16* pool)
{
    static u8 later[MAX_SPECIES], in_run[MAX_SPECIES];
    u32 n = make_pool(run, pool), kept = 0, count = species_count();
    if (!(run->options & OPT_BASE_FORMS)) return n;
    if (count > MAX_SPECIES) count = MAX_SPECIES;
    memset(later, 0, sizeof later);
    memset(in_run, 0, sizeof in_run);
    for (u32 i = 0; i < n; i++) in_run[pool[i]] = 1;
    for (u32 id = 1; id < count; id++) {
        u32 into[EVOLUTIONS + 3], m = evolutions_of(id, count, into), number = pack_species(id) ? 0 : national(id);
        u32 from = number ? species_generation_bit(id) : 0;
        for (u32 e = 0; e < m; e++)
            if (in_run[id] || (from && !pack_species(into[e]) && from <= species_generation_bit(into[e]))) later[into[e]] = 1;
    }
    for (u32 i = 0; i < n; i++) if (!later[pool[i]]) pool[kept++] = pool[i];
    return kept ? kept : make_pool(run, pool);
}

/* Test aid: the species COLO_RANDOMIZER_ONLY names for a choice, or 0. */
static u16 forced(u32 tag, u32 index)
{
    u32 ids[4];
    const char* e = getenv("COLO_RANDOMIZER_ONLY");
    if (!e || sscanf(e, "%u,%u,%u,%u", &ids[0], &ids[1], &ids[2], &ids[3]) != 4) return 0;
    if (tag == TAG_STARTER) return (u16)ids[index & 1];
    return tag == TAG_TRAINER ? (u16)ids[2 + (index & 1)] : 0;
}

/* With OPT_SPREAD, the Pokemon of the pool (weakest first) closest in strength to one of strength `power`, closest first
 * (of two as close, the weaker): those within 10% of it, widened 5% at a time while fewer than BAND_MIN are. */
static u32 band(const Run* run, const u16* pool, u32 n, u32 power, u16* out)
{
    u32 limit = run->options & OPT_FULL_BAND ? n : LEGACY_BAND_MAX;
    u32 at = 0, k = 0;
    while (at < n && strength(pool[at]) < power) at++;
    for (u32 percent = 10; ; percent += 5) {
        u32 below = at, above = at;
        k = 0;
        while (k < limit) {
            u32 down = below ? power - strength(pool[below - 1]) : ~0u, up = above < n ? strength(pool[above]) - power : ~0u;
            u32 gap = up < down ? up : down;
            if (gap == ~0u || (u64)gap * 100 > (u64)power * percent) break;
            out[k++] = up < down ? pool[above++] : pool[--below];
        }
        if (k >= BAND_MIN || k == n || percent >= 100) return k;
    }
}

/* Both messages are launcher capability markers. */
static void log_band(const Run* run)
{
    if (run->options & OPT_FULL_BAND) colo_log("randomizer: similar strength full band, within 10%% unless fewer than %u\n", BAND_MIN);
    else colo_log("randomizer: similar strength spread evenly: bands of %u to %u, within 10%%\n", BAND_MIN, LEGACY_BAND_MAX);
}

/* The weights of a kind of choice (OPT_SPREAD): for each Pokemon, its share of that kind's choices if each were even
 * among its band (in 4096ths), so a Pokemon few bands share is weighted up and one many share down; NULL: even */
static u32 loads[2][MAX_SPECIES];
static const u32* weights;
enum { LOAD_TRAINERS = 0, LOAD_SHADOWS = 1, LOAD_ONE = 4096 };

static void weigh(const Run* run, u32 kind, const u16* pool, u32 n, const u16* originals, u32 count)
{
    static u16 near[MAX_SPECIES];
    memset(loads[kind], 0, sizeof loads[kind]);
    for (u32 i = 0; i < count; i++) {
        u32 k = originals[i] ? band(run, pool, n, strength(originals[i]), near) : 0;
        for (u32 j = 0; j < k; j++) loads[kind][near[j]] += LOAD_ONE / k;
    }
}

static u32 weight_of(u16 id)
{
    u32 load = weights && id < MAX_SPECIES ? weights[id] : LOAD_ONE;
    return (1u << 26) / (load ? load : LOAD_ONE);
}

/* When every family in the pool is taken (no repeats with few Pokemon: one generation, and More Shadow Pokemon), the
 * next of the pool from `from` whose Pokemon (its National number: Rotom's forms are all ROTOM) isn't taken, so a family
 * comes again as another of its Pokemon (Budew, then Roserade) before the same Pokemon does; 0 when each has come once.
 * Without no repeats, nothing more: every species is taken. */
static u16 species_free(const Run* run, const u16* pool, u32 n, u32 from, u32 original, const u8* taken)
{
    for (u32 i = 0; taken && i < n; i++) {
        u16 id = pool[(from + i) % n];
        if (id != original && id < MAX_SPECIES && !(taken[number_of(run, id)] & TAKEN_SPECIES)) return id;
    }
    return 0;
}

/* Filter before rolling so a rejected species never gives the next one its share
 * (e.g. Entei to Suicune). The input can be filtered in place. */
static u32 eligible(const Run* run, const u16* ids, u32 n, u32 original, const u8* taken, u16* out)
{
    u32 kept = 0;
    for (u32 i = 0; i < n; i++)
        if (ids[i] != original && !is_taken(run, taken, ids[i])) out[kept++] = ids[i];
    return kept;
}

/* A species for `original`: anything in the pool, or with OPT_SIMILAR one close to it in strength. */
static u16 pick(const Run* run, const u16* pool, u32 n, u32 tag, u32 index, u32 original, const u8* taken)
{
    u16 chosen = forced(tag, index);
    if (chosen) return chosen;
    if (!n) return (u16)original;
    if ((run->options & OPT_SIMILAR) && (run->options & OPT_SPREAD) && original) {
        static u16 near[MAX_SPECIES];
        u32 k = band(run, pool, n, strength(original), near);
        int full = run->options & OPT_FULL_BAND;
        if (full) {
            k = eligible(run, near, k, original, taken, near);
            if (!k) {
                /* Out of matches: widen to the pool, then relax family and species
                 * restrictions in that order. Keep the original only if it is alone. */
                u32 roll = mix(run->seed, tag, index);
                u32 free_count = eligible(run, pool, n, original, taken, near);
                if (free_count) return near[roll % free_count];
                u16 other = species_free(run, pool, n, roll % n, original, taken);
                if (other) return other;
                k = band(run, pool, n, strength(original), near);
                k = eligible(run, near, k, original, NULL, near);
                if (!k) k = eligible(run, pool, n, original, NULL, near);
                return k ? near[roll % k] : (u16)original;
            }
        }
        if (k) {
            /* Large packs can take the sum past 32 bits. Keep old saves' 32-bit rolls. */
            u64 total = 0;
            for (u32 i = 0; i < k; i++) total += weight_of(near[i]);
            u64 r = (full ? mix64(run->seed, tag, index) : mix(run->seed, tag, index)) % total;
            u32 at = 0;
            while (at + 1 < k && r >= weight_of(near[at])) r -= weight_of(near[at++]);
            if (full) return near[at];
            /* Older saves walk forward to the next free one in the band, then in the pool. */
            for (u32 i = 0; i < k; i++) {
                u16 id = near[(at + i) % k];
                if (id != original && !is_taken(run, taken, id)) return id;
            }
            for (u32 i = 0, from = mix(run->seed, tag, index) % n; i < n; i++) {
                u16 id = pool[(from + i) % n];
                if (id != original && !is_taken(run, taken, id)) return id;
            }
            u16 other = species_free(run, pool, n, mix(run->seed, tag, index) % n, original, taken);
            return other ? other : near[at];
        }
    }
    u32 first = 0, span = n;
    if ((run->options & OPT_SIMILAR) && original) {
        u32 power = strength(original), at = 0;
        while (at < n && strength(pool[at]) < power) at++;
        first = at > NEAR ? at - NEAR : 0;
        u32 last = at + NEAR < n ? at + NEAR : n;
        span = last > first ? last - first : 1;
        if (first >= n) first = n - 1;
    }
    u32 start = mix(run->seed, tag, index) % span;
    /* the next free one, so no two Shadow Pokemon are alike while there are others to use */
    for (u32 pass = 0; pass < 2; pass++)
        for (u32 i = 0; i < (pass ? n : span); i++) {
            u16 id = pool[pass ? (first + start + i) % n : first + (start + i) % span];
            if (id != original && !is_taken(run, taken, id)) return id;
        }
    u16 other = species_free(run, pool, n, first + start % span, original, taken);
    return other ? other : pool[first + start % span];
}

/* Rotom's appliance forms know their appliance's move, as Platinum's Rotom room teaches it and the launcher's Change form
 * gives it (src/forms.js): Heat Overheat, Wash Hydro Pump, Frost Blizzard, Fan Air Slash, Mow Leaf Storm. Each is a row
 * of its own with the launcher's generation 6 Pokemon (the game's rows 753 to 757 in Colosseum, 2 later in XD, each
 * with Rotom's National number), whose learnset is plain Rotom's, so one made with its level's moves has no such move. This is that move
 * (the game's number), or 0 for any other species. */
u32 colo_form_move(u32 id)
{
    static const u16 own[5] = { 315, 56, 59, 403, 437 };   /* (National numbers) */
#if COLO_XD
    enum { HEAT_ROW = 755, LATER_MOVE = 20 };
#else
    enum { HEAT_ROW = 753, LATER_MOVE = 3 };
#endif
    id &= 0xFFFF;
    if (!rd32(SPECIES_TABLE) || id >= species_count()) return 0;
    if (national(id) != 479 || id < HEAT_ROW || id > HEAT_ROW + 4) return 0;
    u32 move = own[id - HEAT_ROW];
    return move >= 355 ? move + LATER_MOVE : move;
}
/* where a Rotom form's move goes among the moves it was made with: none if it knows it, else the first free slot, else
 * the last (Change form's way); -1 for none */
static int form_move_slot(u32 move, const u16* moves)
{
    if (!move) return -1;
    for (u32 i = 0; i < MOVES; i++) if (moves[i] == move) return -1;
    for (u32 i = 0; i < MOVES; i++) if (!moves[i]) return (int)i;
    return MOVES - 1;
}
/* after pokemonCreate (wrapped here and in host/xd/packs.c): a Rotom form made with the moves of its level gets its own */
extern void __real_pokemonWazaCreate(gptr pokemon, u32 slot, u32 move);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
void colo_form_move_give(gptr pokemon)
{
    u32 species = pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF, move = colo_form_move(species);
    if (!move) return;
    u16 moves[MOVES];
    for (u32 i = 0; i < MOVES; i++) moves[i] = (u16)pokemonGetStatus(pokemon, 0, 0x7F, i);
    int slot = form_move_slot(move, moves);
    if (slot < 0) return;
    __real_pokemonWazaCreate(pokemon, (u32)slot, move);
    colo_log("pokemon: species %u made knowing its form's move %u (slot %d, in place of %u)\n", species, move, slot + 1, moves[slot]);
}

/* The four moves a species knows at a level: its latest, as the game gives a wild Pokemon (with a Rotom form's own). */
static void moves_at(u32 id, u32 level, u16* moves)
{
    gptr set = species_row(id) + SP_LEARNSET;
    u32 n = 0;
    u16 known[LEARNSET_ROWS];
    for (u32 i = 0; i < LEARNSET_ROWS; i++) {
        u32 at = rd8(set + i * 4), move = rd16(set + i * 4 + 2), seen = 0;
        if (!move) break;
        if (at > level && n) break;
        for (u32 k = 0; k < n; k++) if (known[k] == move) seen = 1;
        if (!seen) known[n++] = (u16)move;
        if (at > level) break;
    }
    u32 skip = n > MOVES ? n - MOVES : 0;
    for (u32 i = 0; i < MOVES; i++) moves[i] = i + skip < n ? known[i + skip] : 0;
    u32 own = colo_form_move(id);
    int slot = form_move_slot(own, moves);
    if (slot >= 0) moves[slot] = (u16)own;
}

/* Held items that suit one type or one species. The disc gives many trainers' Pokemon, and most Shadow Pokemon, the
 * item that powers up their own type's moves (Shadow Quilava holds Charcoal): such an item goes with the species. */
static const u16 TYPE_ITEMS[18] = {
    217 /* Silk Scarf */, 207 /* Black Belt */, 210 /* Sharp Beak */, 211 /* Poison Barb */, 203 /* Soft Sand */,
    204 /* Hard Stone */, 188 /* SilverPowder */, 213 /* Spell Tag */, 199 /* Metal Coat */, 0 /* ??? */, 215 /* Charcoal */,
    209 /* Mystic Water */, 205 /* Miracle Seed */, 208 /* Magnet */, 214 /* TwistedSpoon */, 212 /* NeverMeltIce */,
    216 /* Dragon Fang */, 206 /* BlackGlasses */
};
static const struct { u16 item, species[2]; } SPECIES_ITEMS[] = {   /* by the game's species ids */
    { 202 /* Light Ball */, { 25, 25 } }, { 191 /* Soul Dew */, { 407, 408 } }, { 192 /* DeepSeaTooth */, { 373, 373 } },
    { 193 /* DeepSeaScale */, { 373, 373 } }, { 222 /* Lucky Punch */, { 113, 113 } }, { 223 /* Metal Powder */, { 132, 132 } },
    { 225 /* Thick Club */, { 104, 105 } }, { 226 /* Stick */, { 83, 83 } },
};
#if COLO_XD
/* a move's power and type (XD's waza_data rows: 0x38 bytes, type at 2, power at 0x18) */
static u32 move_power(u32 move) { gptr t = rd32(MOVE_TABLE); return t ? rd16(t + move * 0x38 + 0x18) : 0; }
static u32 move_type(u32 move) { gptr t = rd32(MOVE_TABLE); return t ? rd8(t + move * 0x38 + 2) : 0; }
#else
extern u32 wazaGetStatus(gptr waza, u32 move, u32 field, u32 index);
#define move_power(move) (wazaGetStatus(0, (move), 7, 0) & 0xFFFF)
#define move_type(move) (wazaGetStatus(0, (move), 3, 0) & 0xFF)
#endif

/* The item a trainer's Pokemon holds once it is another species: a type's item becomes the one for the new species'
 * type (of its two, the one more of its moves are), as does an item only another species can use; the rest stay. */
static u16 item_for(u32 item, u16 species, const u16* moves)
{
    int typed = item == 220 /* Sea Incense, Water's too */;
    for (u32 t = 0; t < 18; t++) typed |= TYPE_ITEMS[t] && TYPE_ITEMS[t] == item;
    for (u32 i = 0; i < sizeof SPECIES_ITEMS / sizeof *SPECIES_ITEMS; i++)
        if (SPECIES_ITEMS[i].item == item) {
            if (SPECIES_ITEMS[i].species[0] == species || SPECIES_ITEMS[i].species[1] == species) return (u16)item;
            typed = 1;
        }
    if (!typed) return (u16)item;
    u32 types[2] = { rd8(species_row(species) + SP_TYPES), rd8(species_row(species) + SP_TYPES + 1) }, count[2] = { 0, 0 };
    for (u32 i = 0; i < MOVES; i++) {
        if (!moves[i] || move_power(moves[i]) <= 1) continue;   /* status moves, and fixed damage */
        u32 type = move_type(moves[i]);
        for (u32 k = 0; k < 2; k++) if (type == types[k]) { count[k]++; break; }
    }
    u32 type = count[1] > count[0] ? types[1] : types[0];
    return type < 18 && TYPE_ITEMS[type] ? TYPE_ITEMS[type] : (u16)item;
}

/* ---- Difficulty: a port feature beside the randomizer, for runs and the original game alike ----
 * COLO_DIFFICULTY=LEVELS:EVOLVE:TEAM (each 0 for off, and the whole of it off when unset):
 * - LEVELS: the story's trainers' Pokemon (Shadow Pokemon included) are LEVELS percent higher in level, rounded, at
 *   most 100. With COLO_DIFFICULTY's fifth field 1 (PARTY), higher than your strongest Pokemon instead: each story trainer's
 *   team keeps its shape (each level times the same factor) with its highest at LEVELS percent over the highest level in
 *   your party, and none below the game's own; the tables follow your party, outside battles, as it levels up. Moves stay as the disc has them, as the game's own trainers know moves from below their level too.
 * - EVOLVE: a story trainer's Pokemon (not a Shadow Pokemon, which keeps the species the story gives it), and Mt.
 *   Battle's and the Colosseums' (Colosseum: the level-50 and level-100 teams of their battles and Battle Mode's,
 *   evolve_rows; XD: the Mt. Battle and Orre Colosseum decks, apply_deck_run), is evolved as
 *   far as its level allows: an evolution by level at its level, and any other (a stone, a trade, friendship, beauty)
 *   at level EVOLVE. Shedinja is never one, and of evolutions that branch (Eevee, Tyrogue, Wurmple) one is chosen by
 *   the row. An evolved Pokemon knows its new species' latest moves at its level, as a randomized one does.
 * - TEAM: a story trainer with fewer Pokemon than TEAM gets more, up to TEAM (at most 6): each at its team's average
 *   level, no two of a family in a team. In a run that randomizes trainers' Pokemon, each is chosen as the run chooses
 *   theirs: any of the run's Pokemon, or with Similar strength one close to the team's strongest member; else one of the
 *   first three generations' (no legendary) close to that strongest member. The strongest is of the team as the disc has
 *   it, so a run's roll (a legendary Shadow Pokemon) doesn't make every added one a Pokemon as strong (added_run).
 *   (XD: series-xd/460 gives the story deck's rows room for them; Naps's first battle, the snag-only one, keeps his
 *   Teddiursa alone.)
 * - SHADOWS: up to that many more Shadow Pokemon, on the story's trainers (by its encounters: the ones you battle), with
 *   Shadow ids of their own from the ids the story doesn't use (Colosseum's 48 e-Reader ids). One met counts as the
 *   story's own do, so no Shadow Pokemon is any different from another: Ho-Oh (and the GBA trades it unlocks,
 *   fn_801EE398) asks for every one met to be purified too, and XD counts one met among the story's (its story bit) and
 *   lets Miror B. take one that got away, as he does the story's. In XD, after Gorigan he also takes extras on
 *   skippable teams (xd_missable_team). A third go on the map bosses, the rest on the other trainers, each spread evenly
 *   (in a run, which trainer in each share is the seed's: extra_spread), each a trainer's highest-level Pokemon that isn't
 *   one already (Colosseum: none on a trainer met up to the story's first Shadow Pokemon, Willie, Folly and Trudly, when
 *   the player may have no Poke Balls yet). With a run that has Shadow Pokemon, each is one of the run's
 *   (a roll of its own); else the trainer's Pokemon itself. Its heart gauge and catch rate are those of the story's
 *   Shadow Pokemon nearest its level. Once snagged it battles as an ordinary Pokemon, as the story's swap theirs.
 *   Shadowtrade leaves their ids alone (colo_extra_shadow_reserved). The P*DA's Snag List (XD's Shadow Monitor) shows one
 *   once met, where it was met among the story's and in a Shadow purple, with its trainer (host/snaglist.c).
 * - SETS (the sixth field, 1): every trainer's Pokemon (the story's, Mt. Battle's, the Colosseum's and Battle Mode's;
 *   not a Shadow Pokemon, which keeps the moves it has, nor XD's Battle CD puzzles) knows the moves Pokemon Showdown's
 *   players give its species most (host/trainer_sets.h, tools/sets/make_trainer_sets.js: Smogon's usage statistics,
 *   Colosseum's with double battles' use first; under later battle rules with the physical/special split, the sets of
 *   the rules' generation, set_table), of those it could know at its level: a level-up move (its own or a
 *   Pokemon's it evolved from) from that level, a TM, HM, tutor or egg move at any. The four most used it can know,
 *   with at least one that does damage; fewer than four, the rest its latest level-up moves, as before. A later
 *   generation's move only with the launcher's Pokemon that bring it; a pack's own Pokemon keeps its moves. It is done
 *   last, on the species and level the rest made (set_rows, set_deck_rows), and its held item then follows its moves
 *   as a randomized one's does (item_for). In Colosseum, a team with a Shadow Pokemon (an extra too) goes without the
 *   moves that hit or doom its own partner, Explosion, Earthquake or Perish Song: the Shadow Pokemon would faint before
 *   the player snags it, and Colosseum never offers one that got away again (set_hits_partner). XD keeps them.
 * Like a run, it rewrites the tables from the disc's copy, so the same Pokemon come at every meeting; nothing of it is
 * in the save, and turning it off gives the game back as it was. */
typedef struct { u32 levels, evolve, team, shadows, party, sets; } Difficulty;
static Difficulty hard;
static int hard_read, hard_applied;   /* (hard_applied: the tables have had it since they were last the disc's) */
static int tracing_rows(void) { static int t = -1; if (t < 0) t = getenv("COLO_RANDOMIZER_TRACE") != NULL; return t; }
enum { DIFFICULTY_SEED = 0xD1FF1C17u, TAG_ADDED = 5, TAG_EVOLVE = 6, TAG_SPREAD = 7, KIND_SHIFT_RND = COLO_XD ? 1 : 0 };

/* TEAM: how the Pokemon added to a team are chosen. In a run that randomizes trainers' Pokemon, with the run's own rules:
 * its Pokemon, close in strength only with Similar strength (the team's strongest as the disc has it, as each of the
 * run's is close to its own disc Pokemon). Else the original game's: the first three generations', no legendary, close
 * to that strongest member. Before, the added ones were always close to the team's strongest as the run made it, so a
 * team with one legendary (a Shadow Pokemon the run rolled) got only legendaries added: Thug Zook's Shadow Palkia,
 * then a Giratina and a Regigigas. */
static void added_run(const Run* run, Run* from)
{
    *from = *run;
    if (!(from->options & OPT_TRAINERS) || !from->generations) {   /* the original game's: the first three generations' */
        from->seed = run->options ? run->seed : DIFFICULTY_SEED;
        from->options = OPT_NO_LEGENDARIES | OPT_SIMILAR;
        from->generations = 7;
    }
    from->options |= OPT_NO_REPEATS;
    if (!(from->options & OPT_FULL_BAND)) from->options &= ~OPT_SPREAD;
}

/* SHADOWS: the candidate (of m, in id order) the k-th of n extras goes to: the k-th even share of them (so they spread
 * over the story as before) and, in a randomizer run, the one in that share its seed picks, so each seed puts them on
 * other trainers. With no run (Difficulty alone), or more extras than candidates, the share's first, as it always was.
 * group: 0 the bosses' shares, 1 the others' */
static u32 extra_spread(const Run* run, u32 group, u32 k, u32 n, u32 m)
{
    u32 lo = k * m / n, hi = (k + 1) * m / n;
    if (!run->options || n >= m || hi <= lo + 1) return n < m ? lo : (lo + (group ? 0 : k / m)) % m;   /* (the old sums) */
    return lo + mix(run->seed, TAG_SPREAD, group << 16 | k) % (hi - lo);
}

static const Difficulty* difficulty(void)
{
    if (hard_read) return &hard;
    hard_read = 1;
    const char* e = getenv("COLO_DIFFICULTY");
    unsigned levels = 0, evolve = 0, team = 0, shadows = 0, party = 0, sets = 0;
    if (e && sscanf(e, "%u:%u:%u:%u:%u:%u", &levels, &evolve, &team, &shadows, &party, &sets) >= 1) {
        hard.party = party == 1;
        hard.sets = sets == 1;
        hard.levels = levels > 200 ? 200 : levels;
        hard.evolve = evolve > 100 ? 100 : evolve;
        hard.team = team > 6 ? 6 : team;
        hard.shadows = shadows > 255 ? 255 : shadows;
    }
    if (hard.levels || hard.evolve || hard.team || hard.shadows)
        /* the launcher looks for this line's start in the game, to know the game has these settings */
        colo_log("difficulty: trainers' levels +%u%% over %s, evolved %s, teams of at least %u, %u more Shadow Pokemon\n", hard.levels,
                 hard.party ? "your strongest Pokemon" : "the game's own",
                 hard.evolve ? "by level (others at the set level)" : "no", hard.team, hard.shadows);
    /* the launcher looks for this line's start in the game, to know the game has Showdown sets */
    if (hard.sets) colo_log("difficulty: Showdown sets: trainers' Pokemon know the moves Showdown's players use most (%u species, generation %u's sets)\n",
                            set_table()->count, set_table()->era);
    return &hard;
}
static int difficulty_on(void) { const Difficulty* d = difficulty(); return d->levels || d->evolve || d->team || d->shadows; }
/* SETS is apart from the rest: it changes no species, level or team, only moves (and so the story's rows aren't needed) */
static int sets_on(void) { return difficulty()->sets; }

/* SETS: a species' key in host/trainer_sets.h (its National number, or a form's row), 0 for none: a pack's own Pokemon,
 * the blank rows, and XD's own Poke Spot rows */
static u32 set_key(u32 id)
{
#if COLO_XD
    extern u32 colo_rules_species(u32 species);
    u32 row = colo_rules_species(id);   /* (Colosseum's numbers, as the launcher's are) */
#else
    u32 row = id;
#endif
    if (!row || row >= 1100 || pack_species(id)) return 0;
    if ((row >= 748 && row <= 791) || (row >= 878 && row <= 887)) return TS_FORM_KEY + row;   /* (src/form-rows.js) */
    return national(id);
}
/* a later generation's move by the game's number: past Colosseum's own 355-357, and in XD past its Shadow moves */
static u32 set_game_move(u32 move) { return move >= 355 ? move + (COLO_XD ? 20 : 3) : move; }
extern int colo_packs_brings_move(u32 move);
/* a move that does damage: one with power (more than 1: Counter, Mirror Coat and Bide have 1), or one of a set amount */
static int set_attack(u32 move)
{
    static const u16 SET_AMOUNT[] = { 49 /* SonicBoom */, 69 /* Seismic Toss */, 82 /* Dragon Rage */, 101 /* Night Shade */,
                                      149 /* Psywave */, 162 /* Super Fang */, 283 /* Endeavor */ };
    if (!move) return 0;
    if (move_power(move) > 1) return 1;
    for (u32 i = 0; i < sizeof SET_AMOUNT / sizeof *SET_AMOUNT; i++) if (SET_AMOUNT[i] == move) return 1;
    return 0;
}
/* SETS, Colosseum: a move that can make the user's own partner faint: one that hits everyone around (range 6: Explosion,
 * Self-Destruct, Earthquake, Magnitude, Teeter Dance; a later generation's too, Surf and Discharge under their rules), or
 * Perish Song. A team with a Shadow Pokemon goes without them (set_rows) */
static int set_hits_partner(u32 move)
{
#if COLO_XD
    (void)move;
    return 0;
#else
    return move == 120 /* Self-Destruct */ || move == 153 /* Explosion */ || move == 195 /* Perish Song */ ||
           (move && (wazaGetStatus(0, move, 5, 0) & 0xFF) == 6);
#endif
}
/* SETS: a trainer's Pokemon knows the sets of the moves its battle rules have it play by (host/mechanics.c): without the
 * physical/special split, the games' own (the first three generations' Pokemon as Ruby and Sapphire's players play them,
 * where Ice Punch is special and Shadow Ball physical); with it, the rules' generation's, where no Pokemon's sets are
 * older than Diamond and Pearl's (4), X and Y's (5 and 6) or Sun and Moon's (7) */
static const TrainerSetTable* set_table(void)
{
    u32 g = colo_mechanics_generation(), era = !colo_mechanic(0) ? 3 : g >= 7 ? 7 : g >= 5 ? 6 : 4;
    for (u32 i = 0; i < sizeof ts_tables / sizeof *ts_tables; i++) if (ts_tables[i].era == era) return &ts_tables[i];
    return &ts_tables[0];
}
/* SETS: the moves a trainer's Pokemon knows at a level; 0 when its species has none in the table. careful: none that
 * hits its partner (set_hits_partner) */
static int set_moves(u32 id, u32 level, u16* moves, int careful)
{
    const TrainerSetTable* t = set_table();
    const TrainerSetSpecies* ts_species = t->species;
    u32 key = set_key(id), lo = 0, hi = t->count;
    if (!key) return 0;
    while (lo < hi) { u32 mid = (lo + hi) / 2; if (ts_species[mid].key < key) lo = mid + 1; else hi = mid; }
    if (lo >= t->count || ts_species[lo].key != key) return 0;
    const TrainerSetMove* m = t->moves + ts_species[lo].first;
    u16 chosen[MOVES] = {0};
    u32 n = 0, attack = 0, damaging = 0;
    for (u32 i = 0; i < ts_species[lo].count; i++) {
        u32 move = set_game_move(m[i].move);
        if (m[i].level > level || (move >= 355 && !colo_packs_brings_move(move)) || (careful && set_hits_partner(move))) continue;
        if (n < MOVES) { chosen[n++] = (u16)move; damaging |= set_attack(move); }
        else if (!attack && set_attack(move)) attack = move;
    }
    if (!n) return 0;
    u16 own[MOVES];
    moves_at(id, level, own);
    for (int j = MOVES - 1; j >= 0 && !attack; j--) {   /* (else its latest level-up move that does damage) */
        int known = 0;
        for (u32 k = 0; k < n; k++) known |= chosen[k] == own[j];
        if (!known && set_attack(own[j]) && !(careful && set_hits_partner(own[j]))) attack = own[j];
    }
    if (n < MOVES) {   /* the rest: its latest level-up moves, as before */
        for (int j = MOVES - 1; j >= 0 && n < MOVES; j--) {
            int known = !own[j] || (careful && set_hits_partner(own[j]));
            for (u32 k = 0; k < n; k++) known |= chosen[k] == own[j];
            if (!known) { chosen[n++] = own[j]; damaging |= set_attack(own[j]); }
        }
    }
    if (!damaging && attack) chosen[n < MOVES ? n : MOVES - 1] = (u16)attack;   /* at least one that does damage */
    memcpy(moves, chosen, sizeof chosen);
    return 1;
}

/* the species the game has (the disc's, a later generation's and packs'), for online co-op's check that both games
 * have the same (host/netcoop.c) */
u32 colo_randomizer_species(void) { return species_count(); }

/* online co-op's joining game has the host's COLO_DIFFICULTY now (host/netcoop.c): it is read again, and the tables
 * made again from it at the next sync */
void colo_randomizer_rules_changed(void)
{
    hard_read = 0;
    memset(&hard, 0, sizeof hard);
    hard_applied = 0;
#if COLO_XD
    memset(&applied, 0xFF, sizeof applied);   /* (no run's: colo_randomizer_sync applies every deck again) */
#endif
}

static u32 scaled_level(u32 level)
{
    if (!hard.levels || !level) return level;
    u32 now = (level * (100 + hard.levels) + 50) / 100;
    return now > 100 ? 100 : now;
}

/* PARTY: your party's highest level (no egg), and the level a trainer's highest then has (0: no party yet) */
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
extern u16 pokemonBiosGetPokemonDataId(gptr pokemon);
extern u8 pokemonBiosGetTamagoFlag(gptr pokemon);
extern u8 pokemonBiosGetLevel(gptr pokemon);
#if COLO_XD
extern int colo_gsthread_entry_running(u32 entry);
static u8 fightIsBattleActive(void) { return colo_gsthread_entry_running(0x801EEFC4u) != 0; }   /* fightMain (host/xd/presence.c) */
#else
extern u8 fightIsBattleActive(void);
#endif
extern gptr savedataGetStatus(gptr save, u32 kind);
static u32 party_applied;   /* the party level the tables have now (PARTY) */
static u32 party_strongest(void)
{
    gptr hero = savedataGetStatus(0, 2);
    u32 best = 0;
    for (u16 i = 0; hero && i < 6; i++) {
        gptr p = heroBiosGetPokemonPtr(hero, i);
        if (!p || !pokemonBiosGetPokemonDataId(p) || pokemonBiosGetTamagoFlag(p)) continue;
        u32 l = pokemonBiosGetLevel(p);
        if (l > best && l <= 100) best = l;
    }
    return best;
}
static u32 party_target(void)
{
    party_applied = party_strongest();
    u32 t = (party_applied * (100 + hard.levels) + 50) / 100;
    return t > 100 ? 100 : t;
}
/* a level of a team whose highest is `top`, so that its highest is `target`, never below its own */
static u32 to_target(u32 level, u32 top, u32 target)
{
    if (!level || !top || !target) return level;
    u32 now = (level * target + top / 2) / top;
    return now < level ? level : now > 100 ? 100 : now;
}
/* PARTY: whether your strongest Pokemon's level moved since the tables were made (outside a battle) */
static int party_moved(void) { return hard.party && hard.levels && !fightIsBattleActive() && party_strongest() != party_applied; }

/* An evolution that comes at a level: the game's kinds 4 (level) and 8 to 13 (Tyrogue's, Wurmple's, Ninjask), and the
 * port's for a male or a female (host/evolutions.c; XD numbers the port's one later) */
static int by_level(u32 kind)
{
    return kind == 4 || (kind >= 8 && kind <= 13) || kind == 18 + KIND_SHIFT_RND || kind == 19 + KIND_SHIFT_RND;
}

/* A species evolved as far as a level allows (EVOLVE), choosing among branches by salt */
static u32 evolved(u32 id, u32 level, u32 salt)
{
    u32 count = species_count();
    for (u32 step = 0; hard.evolve && step < 3 && id && id < count; step++) {
        u32 options[EVOLUTIONS], n = 0;
        for (u32 e = 0; e < EVOLUTIONS; e++) {
            gptr at = species_row(id) + SP_EVOLUTIONS + e * EVOLUTION_SIZE;
            u32 kind = rd8(at), condition = rd16(at + 2), to = rd16(at + 4);
            if (!kind || kind == 14 /* Shedinja */ || !to || to == id || to >= count) continue;
            /* (the port's kind 20 holding an item, with a level in its second byte: no sooner than that, Cosmoem's 53) */
            u32 from = kind == 20 + KIND_SHIFT_RND ? rd8(at + 1) : 0;
            u32 need = by_level(kind) ? condition : hard.evolve > from ? hard.evolve : from;
            if (level >= need) options[n++] = to;
        }
        if (!n) break;
        id = options[n > 1 ? mix(DIFFICULTY_SEED, TAG_EVOLVE, salt + step) % n : 0];
    }
    return id;
}

#if !COLO_XD
static void rewrite_row(gptr row, u16 species)
{
    u16 moves[MOVES];
    moves_at(species, rd8(row + ROW_LEVEL), moves);
    wr16(row + ROW_SPECIES, species);
    wr16(row + ROW_ITEM, item_for(rd16(row + ROW_ITEM), species, moves));
    /* the name the game shows for a trainer's Pokemon (its species', as the disc has it): the PDA's
     * Snag List names a Shadow Pokemon by it, and without one takes the trainer's first Pokemon's */
    wr32(row + ROW_NICKNAME, rd32(species_row(species) + SP_NAME));
    for (u32 i = 0; i < MOVES; i++) wr16(row + ROW_MOVES + i * ROW_MOVE_STEP, moves[i]);
    if (rd8(row + ROW_ABILITY) == 1 && !rd8(species_row(species) + SP_ABILITY2)) wr8(row + ROW_ABILITY, 0);
}

extern void colo_story_edits_reapply(void);   /* (host/storyedits.c: an edit wins over a run's choice) */
static u32 nextras;
static void restore(void)
{
    memset(shadow_now, 0, sizeof shadow_now);
    nextras = 0;   /* (placed again after: place_extras) */
    if (clean) memcpy(G(rd32(ROW_TABLE)), clean, clean_rows * ROW_SIZE);
    colo_story_edits_reapply();
}
#define FIRST_STARTER 197
#else
#define FIRST_STARTER 133   /* XD's one starter, Eevee */
#endif

/* A starter's species: slot 0 Umbreon, 1 Espeon (XD: 0 Eevee). They differ, unless the run allows only one (and with
 * OPT_NO_REPEATS are of different families). */
static u16 starter_species(const Run* run, u32 slot, u32 original)
{
    static u16 pool[MAX_SPECIES];
    u32 n = make_obtainable_pool(run, pool);
    u16 first = pick(run, pool, n, TAG_STARTER, 0, FIRST_STARTER, NULL);
    if (!slot) return first;
    u8 taken[MAX_SPECIES] = {0};
    take(run, taken, first);
    return pick(run, pool, n, TAG_STARTER, 1, original, taken);
}

/* With OPT_NO_REPEATS, the starters' families are taken before the Shadow Pokemon are chosen: the run's starters, or
 * when the run leaves them, the ones the player chose in the picker (host/starters.c, kept in the stamp: CHOSEN_AT), or
 * else the game's own. */
static void take_starters(const Run* run, u8* taken)
{
    if (!(run->options & OPT_NO_REPEATS)) return;
#if COLO_XD
    take(run, taken, run->options & OPT_STARTERS ? starter_species(run, 0, FIRST_STARTER) : run->chosen[0] ? run->chosen[0] : FIRST_STARTER);
#else
    take(run, taken, run->options & OPT_STARTERS ? starter_species(run, 0, 197) : run->chosen[0] ? run->chosen[0] : 197);
    take(run, taken, run->options & OPT_STARTERS ? starter_species(run, 1, 196) : run->chosen[1] ? run->chosen[1] : 196);
#endif
}

#if COLO_XD
enum { XD_GIFT_FIRST = 8, XD_GIFT_LAST = 14, XD_LUGIA = 249, XD_TOGEPI = 81 };
static const u16 XD_GIFTS[XD_GIFT_LAST + 1] = { [8] = 239, [9] = 356, [10] = 213, [11] = 246, [12] = 152, [13] = 155, [14] = 158 };
extern u16 darkPokemonListBiosGetPokemonID(u16 index);
#endif

static u16 frozen_story_shadow(u32 id);
static u16 snagged_extra_shadow(u32 id);
static int story_snagged(u32 id);
static void take_save_taken(const Run* run, u8* taken);

/* A gift's species: the run's alone (its seed, options and starters), never what the save holds now. The story's lines
 * name it long before it is given (host/gifttext.c) and after: a choice that took the save's Pokemon changed as the
 * player snagged, and once the gift was in the party it took the gift's own family and named another, so DUKING, the
 * cave and MARCIA each named a different Pokemon. The Shadow Pokemon take the gifts (take_gifts), so they never meet. */
static u16 gift_species(const Run* run, u32 gift, u32 original)
{
    static u16 pool[MAX_SPECIES];
    u32 n = make_pool(run, pool);
    if (!(run->options & OPT_NO_REPEATS)) return pick(run, pool, n, TAG_GIFT, gift, original, NULL);
    u8 taken[MAX_SPECIES] = {0};
    take_starters(run, taken);
#if COLO_XD
    take(run, taken, XD_LUGIA);
    take(run, taken, darkPokemonListBiosGetPokemonID(XD_TOGEPI));
    for (u32 g = XD_GIFT_FIRST; g <= XD_GIFT_LAST; g++) {
        u16 s = pick(run, pool, n, TAG_GIFT, g, XD_GIFTS[g], taken);
        if (g == gift) return s;
        take(run, taken, s);
    }
#else
    static const struct { u32 id; u16 orig; } COLO_GIFTS[] = { { GIFT_PLUSLE, 353 }, { GIFT_HOOH, 250 } };
    for (u32 i = 0; i < 2; i++) {
        u16 s = pick(run, pool, n, TAG_GIFT, COLO_GIFTS[i].id, COLO_GIFTS[i].orig, taken);
        if (COLO_GIFTS[i].id == gift) return s;
        take(run, taken, s);
    }
#endif
    return pick(run, pool, n, TAG_GIFT, gift, original, taken);
}

/* With OPT_NO_REPEATS, gift Pokemon families are reserved before choosing Shadow Pokemon so gifts and Shadows
 * (and Extra Shadows) never overlap. */
static void take_gifts(const Run* run, u8* taken)
{
    if (!(run->options & OPT_NO_REPEATS)) return;
#if COLO_XD
    for (u32 g = XD_GIFT_FIRST; g <= XD_GIFT_LAST; g++)
        take(run, taken, run->options & OPT_GIFTS ? gift_species(run, g, XD_GIFTS[g]) : XD_GIFTS[g]);
#else
    take(run, taken, run->options & OPT_GIFTS ? gift_species(run, GIFT_PLUSLE, 353) : 353);
    take(run, taken, run->options & OPT_GIFTS ? gift_species(run, GIFT_HOOH, 250) : 250);
#endif
}

/* A species in the spoiler log: its National Pokedex number, or for a pack's own Pokemon, which may share its base's
 * number, 65536 + its species id (the launcher's src/randomizer.js names it by that) */
static u32 logged_as(u32 id) { return pack_species(id) ? 0x10000 + id : national(id); }

#if !COLO_XD
enum { EXTRA_MAX = 48 };
static struct { u16 id, row, was, species, gauge, trainer; u8 edit; } extras[EXTRA_MAX];   /* (edit: an addshadow line's) */
/* A trainer's team: its rows in the table (none past its end), or 0 */
static u32 team_rows(u32 trainer, u32 rows, u32* team)
{
    u32 first = rd16(rd32(TRAINER_TABLE) + trainer * TRAINER_SIZE + TRAINER_FIRST), n = 0;
    for (u32 i = 0; first && i < TEAM; i++) if (first + i < rows) team[n++] = first + i;
    return n;
}

static u32 trainer_count(void) { return rd32(TRAINER_TABLE) && rd32(TRAINER_COUNT) ? rd32(rd32(TRAINER_COUNT)) : 0; }

static void write_log(const Run* run, u32 rows)
{
    const char* path = getenv("COLO_RANDOMIZER_LOG");
    u8 logged[MAX_DARK] = {0};
    if (!path) return;
    FILE* f = fopen(path, "w");
    if (!f) return;
    gptr table = rd32(ROW_TABLE);
    fprintf(f, "seed %08X options %u generations %u\n", run->seed, run->options, run->generations);
    if (run->options & OPT_STARTERS) {
        fprintf(f, "starter %u %u\n", logged_as(197), logged_as(starter_species(run, 0, 197)));
        fprintf(f, "starter %u %u\n", logged_as(196), logged_as(starter_species(run, 1, 196)));
    }
    if (run->options & OPT_GIFTS) {
        fprintf(f, "gift %u %u\n", logged_as(353), logged_as(gift_species(run, GIFT_PLUSLE, 353)));
        fprintf(f, "gift %u %u\n", logged_as(250), logged_as(gift_species(run, GIFT_HOOH, 250)));
    }
    for (u32 row = 0; row < rows; row++) {
        const u8* was = clean + row * ROW_SIZE;
        u32 before = (u32)was[ROW_SPECIES] << 8 | was[ROW_SPECIES + 1], after = rd16(table + row * ROW_SIZE + ROW_SPECIES), id = was[ROW_DARK];
        if (!before) continue;
        if (id && (run->options & OPT_SHADOW) && !logged[id]) { logged[id] = 1; fprintf(f, "shadow %u %u %u%s\n", id, logged_as(before), logged_as(after), story_snagged(id) ? " snagged" : ""); }
        fprintf(f, "row %u %u %u %u %u %u %u %u %u %u\n", row, was[ROW_LEVEL], logged_as(before), logged_as(after),
                rd16(table + row * ROW_SIZE + ROW_MOVES), rd16(table + row * ROW_SIZE + ROW_MOVES + ROW_MOVE_STEP),
                rd16(table + row * ROW_SIZE + ROW_MOVES + ROW_MOVE_STEP * 2), rd16(table + row * ROW_SIZE + ROW_MOVES + ROW_MOVE_STEP * 3),
                (u32)was[ROW_ITEM] << 8 | was[ROW_ITEM + 1], rd16(table + row * ROW_SIZE + ROW_ITEM));
    }
    for (u32 i = 0; i < nextras; i++)
        if (!extras[i].edit) fprintf(f, "extra %u %u %u%s\n", extras[i].id, logged_as(extras[i].was), logged_as(extras[i].species), snagged_extra_shadow(extras[i].id) ? " snagged" : "");
    /* with no repeats, each trainer's team: its rows (the launcher's spoilers leave these lines out, as they do rows) */
    for (u32 t = 0, count = (run->options & OPT_NO_REPEATS) ? trainer_count() : 0; t < count; t++) {
        u32 team[TEAM], members = team_rows(t, rows, team);
        if (!members) continue;
        fprintf(f, "team %u", t);
        for (u32 i = 0; i < members; i++) fprintf(f, " %u", team[i]);
        fprintf(f, "\n");
    }
    fclose(f);
}

/* With OPT_NO_REPEATS and OPT_TRAINERS, each trainer's team has no two of a family: its rows are chosen trainer by
 * trainer, each avoiding the families of its teammates chosen before it (and of its Shadow Pokemon). A row in no team,
 * or in a team already chosen, is chosen once. Rows the game shares between teams can still meet a family twice. */
static void choose_teams(const Run* run, const u16* pool, u32 n, u32 rows, u8* chosen)
{
    gptr table = rd32(ROW_TABLE);
    for (u32 t = 0, count = trainer_count(); t < count; t++) {
        u32 team[TEAM], members = team_rows(t, rows, team);
        u8 taken[MAX_SPECIES] = {0};
        for (u32 i = 0; i < members; i++)
            if (chosen[team[i]] || rd8(table + team[i] * ROW_SIZE + ROW_DARK)) take(run, taken, rd16(table + team[i] * ROW_SIZE + ROW_SPECIES));
        for (u32 i = 0; i < members; i++) {
            gptr at = table + team[i] * ROW_SIZE;
            u32 species = rd16(at + ROW_SPECIES);
            if (!species || chosen[team[i]] || rd8(at + ROW_DARK)) continue;
            u16 now = pick(run, pool, n, TAG_TRAINER, team[i], species, taken);
            rewrite_row(at, now);
            take(run, taken, now);
            chosen[team[i]] = 1;
        }
    }
}

/* Difficulty's trainers: the story's, by id (Mt. Battle's story floors among them; the battle modes' 479-777, and the
 * e-Reader's and the heroes' below 9, are left), each with its block of seven rows (six Pokemon and a blank) its own:
 * Willie's first team (trainer 10, rows 238-239, the Outskirt Stand) is the one block others share: 34 trainers the game
 * left as placeholders point at it too, so it counts as his. story[row] is 1 for a row of theirs. */
enum { WILLIE = 10 };
static int story_trainer(u32 t) { return (t >= 9 && t <= 478) || (t >= 778 && t <= 818); }
static u32 trainer_first(u32 t) { return rd16(rd32(TRAINER_TABLE) + t * TRAINER_SIZE + TRAINER_FIRST); }
/* a story trainer whose block Difficulty changes: its own, or Willie's */
static int story_block(u32 t, u32 first, const u8* uses, u32 rows)
{
    return story_trainer(t) && first && first + TEAM < rows && (uses[first] == 1 || t == WILLIE);
}

static u8* story_rows(u32 rows, u8** own)
{
    u32 count = trainer_count();
    u8* uses = calloc(rows, 1), * story = calloc(rows, 1);
    if (!uses || !story) { free(uses); free(story); return NULL; }
    for (u32 t = 0; t < count; t++) { u32 first = trainer_first(t); if (first && first < rows && uses[first] < 255) uses[first]++; }
    for (u32 t = 0; t < count; t++) {
        u32 first = trainer_first(t);
        if (!story_block(t, first, uses, rows)) continue;
        for (u32 i = 0; i < TEAM; i++) story[first + i] = 1;
    }
    *own = uses;
    return story;
}

/* TEAM: more Pokemon for a story trainer's small team, in the empty rows of its block (a team ends at its first row
 * with no species: fightTrainerCreateFightTrainerDataIdToHero) */
static u32 fill_teams(const Run* run, const u8* uses, u32 rows, u32* teams)
{
    static u16 from_pool[MAX_SPECIES];
    if (!hard.team) return 0;
    gptr table = rd32(ROW_TABLE);
    Run from;
    added_run(run, &from);
    u32 n = make_pool(&from, from_pool), added = 0;
    for (u32 t = 0, count = trainer_count(); n && t < count; t++) {
        u32 first = trainer_first(t), members = 0, strongest = 0, levels = 0;
        if (!story_block(t, first, uses, rows)) continue;
        u8 taken[MAX_SPECIES] = {0};
        while (members < TEAM && rd16(table + (first + members) * ROW_SIZE + ROW_SPECIES)) {
            gptr at = table + (first + members) * ROW_SIZE;
            u32 species = rd16(at + ROW_SPECIES), row = first + members;
            u32 disc = clean && row < clean_rows ? (u32)clean[row * ROW_SIZE + ROW_SPECIES] << 8 | clean[row * ROW_SIZE + ROW_SPECIES + 1] : 0;
            take(&from, taken, species);
            if (!disc) disc = species;
            if (!strongest || strength(disc) > strength(strongest)) strongest = disc;   /* (the disc's: added_run) */
            levels += rd8(at + ROW_LEVEL);
            members++;
        }
        if (!members || members >= hard.team) continue;
        u32 level = (levels + members / 2) / members;
        for (u32 i = members; i < hard.team; i++) {
            gptr at = table + (first + i) * ROW_SIZE;
            memcpy(G(at), G(table + first * ROW_SIZE), ROW_SIZE);   /* the first member's row: its nature, AI, IVs and EVs */
            wr8(at + ROW_DARK, 0);
            wr8(at + ROW_LEVEL, (u8)level);
            wr16(at + ROW_ITEM, 0);
            u16 species = pick(&from, from_pool, n, TAG_ADDED, first + i, strongest, taken);
            rewrite_row(at, species);
            if (tracing_rows()) colo_log("difficulty: trainer %u: %u added at level %u (strongest %u)\n", t, species, level, strongest);
            take(&from, taken, species);
            added++;
        }
        (*teams)++;
    }
    return added;
}

/* Test aid: COLO_DIFFICULTY_LOG=file lists each story trainer's team (trainer: species@level, a Shadow Pokemon's with
 * its id after an S), as the tables hold them, to compare with the setting off */
static void write_teams(const u8* uses, u32 rows)
{
    const char* path = getenv("COLO_DIFFICULTY_LOG");
    FILE* f = path ? fopen(path, "w") : NULL;
    if (!f) return;
    gptr table = rd32(ROW_TABLE);
    for (u32 t = 0, count = trainer_count(); t < count; t++) {
        u32 first = trainer_first(t);
        if (!story_block(t, first, uses, rows)) continue;
        fprintf(f, "%u:", t);
        for (u32 i = 0; i < TEAM; i++) {
            gptr at = table + (first + i) * ROW_SIZE;
            if (!rd16(at + ROW_SPECIES)) break;
            fprintf(f, " %u@%u", rd16(at + ROW_SPECIES), rd8(at + ROW_LEVEL));
            if (rd8(at + ROW_DARK)) fprintf(f, "S%u", rd8(at + ROW_DARK));
        }
        fputc('\n', f);
    }
    fclose(f);
}

/* SHADOWS (Colosseum): the encounters (fightEncountDataBiosGetPtr's rows: the kind at 0, four trainer slots of a trainer
 * id and an input device at 0x18), the Shadow table (lbl_80478F6C: 0x38 bytes an id, catch rate at 0, species at 2, the
 * trainer first met with at 4, heart gauge / 100 at 8) and the save's records (darkPokemonSaveGetPtr: 0x18 bytes an id
 * from 0x490; species at 0x10, heart maximum at 0x16, Shadowtrade's story id at 0x12, and ours at 0x13). */
#define ENCOUNTER_COUNT 0x80478F50u
#define ENCOUNTERS 0x80478F54u
#define DARK_TABLE 0x80478F6Cu
#define STORY_SHADOW_IDS 0x80375240u
enum { ENC_SIZE = 0x38, ENC_SLOTS = 0x18, DT_SIZE = 0x38, DT_MAX = 0x60, REC_EXTRA = 0x13, EXTRA_MARK = 0xD1, FROZEN_MARK = 0xD2,
       REC_TRAINER = 0x0, REC_TRAINER_MARK = 0x2 };   /* (+0 to +0xB: an e-Reader trainer's name, which an extra hasn't) */
extern gptr darkPokemonSaveGetPtr(u32 data);
extern u8 darkPokemonCheckFlag12(u32 id);
extern u8 darkPokemonCheckFlag14(u32 id);
extern u8 darkPokemonCheckFlag16(u32 id);
extern u8 pokemonCheckValid(gptr pokemon);
extern s8 pcboxGetNbPokemonBox(void);
extern gptr getPokemon__5PCBOXFScSc(gptr base, s8 box, s8 index);
static u8 dark_clean[(DT_MAX + 1) * DT_SIZE];
static int dark_clean_ok;

static int story_shadow(u32 id)
{
    for (u32 i = 0; i < 48; i++) if (rd16(STORY_SHADOW_IDS + 2 * i) == id) return 1;
    return 0;
}
static gptr dark_record(u32 id) { gptr b = darkPokemonSaveGetPtr(0); return b ? b + 0x490 + 0x18 * id : 0; }

/* The species locked into a snagged story Shadow's save record (FROZEN_MARK), or 0 when not snagged/frozen yet. */
static u16 frozen_story_shadow(u32 id)
{
    if (making || !rd32(CURRENT_SAVE) || !story_shadow(id)) return 0;
    gptr r = dark_record(id);
    if (!r || rd8(r + REC_EXTRA) != FROZEN_MARK) return 0;
    if (!darkPokemonCheckFlag12(id) && !darkPokemonCheckFlag14(id)) return 0;
    u32 sp = rd16(r + 0x10), count = species_count();
    return sp && sp < count && sp < MAX_SPECIES ? (u16)sp : 0;
}

/* Whether the save in use has snagged story Shadow id `id` (the spoiler log says so: it keeps its species whatever the
 * seed, so a new seed's log lists the one the player has) */
static int story_snagged(u32 id)
{
    return !making && rd32(CURRENT_SAVE) && story_shadow(id) && (darkPokemonCheckFlag12(id) || darkPokemonCheckFlag14(id));
}

/* The species of an already-snagged extra Shadow Pokemon (EXTRA_MARK), or 0 when unmet/not snagged. */
static u16 snagged_extra_shadow(u32 id)
{
    if (making || !rd32(CURRENT_SAVE) || story_shadow(id) || !id || id > DT_MAX) return 0;
    gptr r = dark_record(id);
    if (!r || rd8(r + 0x12) || rd8(r + REC_EXTRA) != EXTRA_MARK) return 0;
    if (!darkPokemonCheckFlag12(id) && !darkPokemonCheckFlag14(id)) return 0;
    u32 sp = rd16(r + 0x10), count = species_count();
    return sp && sp < count && sp < MAX_SPECIES ? (u16)sp : 0;
}

static void take_pokemon_if_valid(const Run* run, u8* taken, gptr p, u32 count)
{
    if (!p || pokemonCheckValid(p) != 1 || pokemonBiosGetTamagoFlag(p)) return;
    u32 sp = pokemonBiosGetPokemonDataId(p);
    if (sp && sp < count && sp < MAX_SPECIES) take(run, taken, sp);
}

/* Reserve species/families the active save has already snagged (story and extra Shadows) and, with OPT_NO_REPEATS,
 * every Pokemon already in the save (party, PC boxes including boxes 4-32, and day care) so updating or rerolling a
 * save mid-run does not repeat what the player already has. */
static void take_save_taken(const Run* run, u8* taken)
{
    if (making || !rd32(CURRENT_SAVE)) return;
    u32 count = species_count();
    for (u32 i = 0; i < 48; i++) {
        u16 sp = frozen_story_shadow(rd16(STORY_SHADOW_IDS + 2 * i));
        if (sp) take(run, taken, sp);
    }
    for (u32 id = 1; id <= DT_MAX; id++) {
        u16 sp = snagged_extra_shadow(id);
        if (sp) take(run, taken, sp);
    }
    if (!(run->options & OPT_NO_REPEATS)) return;
    gptr hero = savedataGetStatus(0, 2);
    for (u16 i = 0; hero && i < 6; i++) take_pokemon_if_valid(run, taken, heroBiosGetPokemonPtr(hero, i), count);
    if (savedataGetStatus(0, 3)) {
        s32 nboxes = pcboxGetNbPokemonBox();
        for (s32 b = 0; b < nboxes; b++)
            for (s32 i = 0; i < 30; i++) take_pokemon_if_valid(run, taken, getPokemon__5PCBOXFScSc(0, (s8)b, (s8)i), count);
    }
    gptr care = savedataGetStatus(0, 11);
    if (care && rd8(care)) take_pokemon_if_valid(run, taken, care + 8, count);
}
/* an id an extra may have: not the story's, not Shadowtrade's (its record names a story id), and as a new save has it or
 * set up by us */
static int extra_free(u32 id)
{
    gptr r = dark_record(id);
    if (!r || story_shadow(id) || rd8(r + 0x12)) return 0;
    if (rd8(r + REC_EXTRA) == EXTRA_MARK) return 1;
    return rd16(r + 0x10) == 0 && rd16(r + 0x14) == 0xFFFF && !darkPokemonCheckFlag16(id) && !darkPokemonCheckFlag12(id) && !darkPokemonCheckFlag14(id);
}
/* host/shadowtrade.c: an id an extra Shadow Pokemon has now, which Shadowtrade mustn't give out */
int colo_extra_shadow_reserved(u32 id)
{
    for (u32 i = 0; i < nextras; i++) if (extras[i].id == id) return 1;
    return 0;
}
/* Each frame, for the save in use (a load changes it): an extra's record is set up as Shadowtrade's entry_clear sets
 * one, while it hasn't been met; one snagged battles as an ordinary Pokemon (the story's own trainers swap to a copy
 * without theirs), and so does one whose id this save gave Shadowtrade */
static int edits_stale;   /* (extras_follow_snags: the addshadow lines' ids are another save's) */
static void extras_follow_snags(void)
{
    gptr table = rd32(ROW_TABLE);
    for (u32 i = 0; table && i < nextras; i++) {
        u32 id = extras[i].id;
        gptr r = dark_record(id);
        if (!r) continue;
        int ours = rd8(r + REC_EXTRA) == EXTRA_MARK, theirs = rd8(r + 0x12) != 0;
        if (!theirs && !darkPokemonCheckFlag16(id) && (ours || extra_free(id)) &&
            (!ours || rd16(r + 0x10) != extras[i].species || rd16(r + 0x16) != extras[i].gauge)) {
            memset(G(r), 0, 0x18);
            wr8(r + 0xE, (u8)id);
            wr16(r + 0x10, extras[i].species);
            wr16(r + 0x14, 0xFFFF);
            wr16(r + 0x16, extras[i].gauge);
            wr8(r + REC_EXTRA, EXTRA_MARK);
            ours = 1;
        }
        /* met: the record keeps its trainer (host/snaglist.c names it in the P*DA's Snag List, whatever the setting is
         * later); one met before the record kept it gets it now, while the run still has it there */
        if (ours && !theirs && darkPokemonCheckFlag16(id) && rd8(r + REC_TRAINER_MARK) != EXTRA_MARK) {
            wr16(r + REC_TRAINER, extras[i].trainer);
            wr8(r + REC_TRAINER_MARK, EXTRA_MARK);
        }
        /* an addshadow line's id this save met as another trainer's Pokemon, or another species: the extras were placed
         * for another save (the blank one the game starts with, before Continue loads this one), so they are placed again
         * for this one (colo_randomizer_sync), where that id stays the Pokemon it met */
        if (extras[i].edit && ours && !theirs && darkPokemonCheckFlag16(id) && rd8(r + REC_TRAINER_MARK) == EXTRA_MARK &&
            (rd16(r + REC_TRAINER) != extras[i].trainer || rd16(r + 0x10) != extras[i].species) && !fightIsBattleActive())
            edits_stale = 1;
        u8 want = ours && !theirs && !darkPokemonCheckFlag12(id) ? (u8)id : 0;
        if (rd8(table + extras[i].row * ROW_SIZE + ROW_DARK) == want) continue;
        if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: %s\n", id, want ? "a Shadow Pokemon" : theirs ? "Shadowtrade's in this save: ordinary" : "snagged: ordinary now");
        wr8(table + extras[i].row * ROW_SIZE + ROW_DARK, want);
    }
}

/* Ho-Oh (and the GBA trades it unlocks) asks for every Shadow Pokemon purified: the story's 48 (the game's own check),
 * and every extra this save has met (our mark at +0x13, flag16), whatever the setting is now */
extern u8 __real_fn_801EE398(void);
u8 __wrap_fn_801EE398(void)
{
    u8 all = __real_fn_801EE398();
    for (u32 id = 1; all == 1 && id <= DT_MAX; id++) {
        gptr r = dark_record(id);
        if (r && !story_shadow(id) && !rd8(r + 0x12) && rd8(r + REC_EXTRA) == EXTRA_MARK && darkPokemonCheckFlag16(id) && !darkPokemonCheckFlag14(id)) {
            if (tracing_rows()) colo_log("difficulty: extra Shadow id %u was met but isn't purified: not all Shadow Pokemon are\n", id);
            all = 0;
        }
    }
    return all;
}

/* An id an addshadow line's Shadow Pokemon may have: free for an extra, not one placed already, and not one this save met
 * with another trainer or as another species (with_t 1: only one it met with trainer t as `species`, so a line keeps its
 * id when others change). One met otherwise stays the Pokemon this save met: given to another line, a snagged one made
 * that line's Pokemon an ordinary one. */
static int edit_id_ok(u32 id, u32 t, u32 species, int with_t)
{
    gptr r = dark_record(id);
    if (!r || !extra_free(id) || colo_extra_shadow_reserved(id)) return 0;
    int met = rd8(r + REC_EXTRA) == EXTRA_MARK && darkPokemonCheckFlag16(id);
    int with = met && rd8(r + REC_TRAINER_MARK) == EXTRA_MARK && rd16(r + REC_TRAINER) == t && rd16(r + 0x10) == species;
    return with_t ? with : !met;
}

/* The Story editor's added Shadow Pokemon (host/storyedits.c's addshadow lines), extras with the lowest ids, before More
 * Shadow Pokemon's: trainer t's row trainer_first(t) + SLOT, as the edits have it (its row line's bytes, which win over
 * a run's or Difficulty's choice; with none, the disc's or the run's). Placed even where an extra wouldn't be (a trainer
 * met before the player may have Poke Balls, one the story never battles, a block other trainers share), with a warning.
 * battled: place_extras'. */
static u32 place_edit_shadows(u32 rows, const u8* battled)
{
    gptr table = rd32(ROW_TABLE), dark = rd32(DARK_TABLE);
    u32 n = colo_story_edits_shadow_count(), count = trainer_count(), placed = 0;
    for (u32 e = 0; e < n; e++) {
        u32 deck, t, slot, level, first, row;
        u16 moves[MOVES];
        if (!colo_story_edits_shadow_get(e, &deck, &t, &slot, &level, moves)) continue;
        if (deck != 0 || t >= count || !(first = trainer_first(t)) || (row = first + slot) >= rows) {
            colo_log("story edits: added Shadow Pokemon: deck %u trainer %u slot %u isn't a trainer's Pokemon: left out\n", deck, t, slot);
            continue;
        }
        gptr at = table + row * ROW_SIZE;
        u32 sid = rd8(at + ROW_DARK), ends = 0;
        /* (an extra's id on it is one placed before: with no run or Difficulty the table isn't made again from the disc's) */
        if (sid && story_shadow(sid)) { colo_log("story edits: added Shadow Pokemon: trainer %u slot %u is a Shadow Pokemon already (id %u): left as it is\n", t, slot, sid); continue; }
        int twice = 0;
        for (u32 i = 0; i < nextras; i++) twice |= extras[i].row == row;
        if (twice) { colo_log("story edits: added Shadow Pokemon: trainer %u slot %u: its row %u is another trainer's added Shadow Pokemon already\n", t, slot, row); continue; }
        wr8(at + ROW_DARK, 0);
        const u8* edit = colo_story_edits_row(0, row);
        if (edit) { memcpy(G(at), edit, ROW_SIZE); wr8(at + ROW_DARK, 0); }
        else if (clean && row < clean_rows && (clean[row * ROW_SIZE + ROW_SPECIES] | clean[row * ROW_SIZE + ROW_SPECIES + 1])) {
            u8 l = rd8(at + ROW_LEVEL);   /* (the disc's Pokemon, which the editor showed, not a run's: at Difficulty's level) */
            memcpy(G(at), clean + row * ROW_SIZE, ROW_SIZE);
            wr8(at + ROW_DARK, 0);
            wr8(at + ROW_LEVEL, l);
        }
        for (u32 i = 0; i <= slot; i++) ends |= !rd16(table + (first + i) * ROW_SIZE + ROW_SPECIES);
        if (ends) { colo_log("story edits: added Shadow Pokemon: trainer %u slot %u has no Pokemon (its team ends before it): left out\n", t, slot); continue; }
        u16 species = rd16(at + ROW_SPECIES);
        u32 id = 0;
        for (u32 c = 1; c <= DT_MAX && !id; c++) if (edit_id_ok(c, t, species, 1)) id = c;
        for (u32 c = 1; c <= DT_MAX && !id; c++) if (edit_id_ok(c, t, species, 0)) id = c;
        if (!id || nextras >= EXTRA_MAX) {
            colo_log("story edits: added Shadow Pokemon: trainer %u slot %u: no extra Shadow id is free (all taken, or this save gave them to Shadowtrade): an ordinary Pokemon\n", t, slot);
            continue;
        }
        u32 l = rd8(at + ROW_LEVEL), near = 0, gap = 1000;
        for (u32 r = 0; r < rows; r++) {
            u32 s = rd8(table + r * ROW_SIZE + ROW_DARK), sl = rd8(table + r * ROW_SIZE + ROW_LEVEL);
            if (s && story_shadow(s) && (sl > l ? sl - l : l - sl) < gap) { gap = sl > l ? sl - l : l - sl; near = s; }
        }
        wr8(at + ROW_DARK, (u8)id);
        gptr d = dark + id * DT_SIZE;
        wr16(d + 2, species);
        wr16(d + 4, (u16)t);
        if (near) { wr16(d, rd16(dark + near * DT_SIZE)); wr16(d + 8, rd16(dark + near * DT_SIZE + 8)); }
        extras[nextras].id = (u16)id;
        extras[nextras].row = (u16)row;
        extras[nextras].was = species;
        extras[nextras].species = species;
        extras[nextras].gauge = rd16(d + 8);
        extras[nextras].trainer = (u16)t;
        extras[nextras].edit = 1;
        nextras++;
        placed++;
        u32 sharing = 0;
        for (u32 o = 0; o < count; o++) sharing += o != t && trainer_first(o) == first;
        colo_log("story edits: added Shadow Pokemon: trainer %u slot %u (row %u): species %u at level %u is Shadow id %u, catch rate %u, heart gauge %u (as story %u)\n",
                 t, slot, row, species, l, id, rd8(d), rd16(d + 8) * 100, near);
        if (t >= 1024 || !battled[t]) colo_log("story edits: added Shadow Pokemon: warning: trainer %u isn't one the story battles\n", t);
        else if (battled[t] & 4)
            colo_log("story edits: added Shadow Pokemon: warning: trainer %u is battled before the story's first Shadow Pokemon, when the player may have no Poke Balls (Colosseum never offers one that got away again)\n", t);
        if (sharing) colo_log("story edits: added Shadow Pokemon: warning: %u other trainers have trainer %u's team too, and this Shadow Pokemon with it\n", sharing, t);
    }
    return placed;
}

static u32 place_extras(const Run* run, const u8* uses, u32 rows, const u16* shadow_pool, u32 shadows, u8* taken)
{
    gptr table = rd32(ROW_TABLE), dark = rd32(DARK_TABLE), enc = rd32(ENCOUNTERS);
    u32 encounters = rd32(ENCOUNTER_COUNT) ? rd32(rd32(ENCOUNTER_COUNT)) : 0, count = trainer_count();
    nextras = 0;
    if (!dark || !enc || !darkPokemonSaveGetPtr(0)) return 0;
    if (!dark_clean_ok) { memcpy(dark_clean, G(dark), sizeof dark_clean); dark_clean_ok = 1; }
    for (u32 id = 1; id <= DT_MAX; id++) if (!story_shadow(id)) memcpy(G(dark + id * DT_SIZE), dark_clean + id * DT_SIZE, DT_SIZE);
    /* the trainers the story battles, each once, in id order; a map boss's encounter (kind 1) marks it */
    static u8 battled[1024];
    memset(battled, 0, sizeof battled);
    for (u32 e = 0; e < encounters; e++) {
        gptr at = enc + e * ENC_SIZE;
        u32 kind = rd8(at);
        if (!((kind >= 1 && kind <= 3) || (kind >= 5 && kind <= 7))) continue;
        for (u32 s = 0; s < 4; s++) {
            u32 t = rd16(at + ENC_SLOTS + s * 8), device = rd32(at + ENC_SLOTS + s * 8 + 4);
            if (t && t < count && t < 1024 && !device) battled[t] |= kind == 1 ? 2 : 1;
        }
    }
    /* none on a trainer met up to the story's first Shadow Pokemon (Trudly's Makuhita in the mayor's house): Willie,
     * Folly and Trudly. The battles come in story order, and the player may have no Poke Balls yet (the Outskirt Stand
     * clerk's five can be missed; the game's answer is Rui's "Why don't you have any POKe BALLS" and Makuhita again in
     * Trudly's next battle), and Colosseum never offers an extra that got away again. */
    u32 first_shadow = encounters;
    for (u32 e = 0; e < encounters && first_shadow == encounters; e++) {
        gptr at = enc + e * ENC_SIZE;
        u32 kind = rd8(at);
        if (!((kind >= 1 && kind <= 3) || (kind >= 5 && kind <= 7))) continue;
        for (u32 s = 0; s < 4; s++) {
            u32 t = rd16(at + ENC_SLOTS + s * 8), device = rd32(at + ENC_SLOTS + s * 8 + 4);
            u32 first = t && t < count && !device ? trainer_first(t) : 0;   /* (the player's slot has a device) */
            for (u32 i = 0; first && first + TEAM < rows && i < TEAM && rd16(table + (first + i) * ROW_SIZE + ROW_SPECIES); i++)
                if (story_shadow(rd8(table + (first + i) * ROW_SIZE + ROW_DARK))) first_shadow = e;
        }
    }
    for (u32 e = 0; e < encounters && e <= first_shadow; e++) {
        gptr at = enc + e * ENC_SIZE;
        u32 kind = rd8(at);
        if (!((kind >= 1 && kind <= 3) || (kind >= 5 && kind <= 7))) continue;
        for (u32 s = 0; s < 4; s++) {
            u32 t = rd16(at + ENC_SLOTS + s * 8), device = rd32(at + ENC_SLOTS + s * 8 + 4);
            if (t && t < count && t < 1024 && !device) battled[t] |= 4;
        }
    }
    /* the Story editor's added Shadow Pokemon first (the lowest ids), then More Shadow Pokemon's (uses: Difficulty's) */
    u32 edits = place_edit_shadows(rows, battled);
    if (edits) colo_log("story edits: %u added Shadow Pokemon\n", edits);
    if (!hard.shadows || !uses) { extras_follow_snags(); return 0; }
    /* the ids, from the last down */
    u16 ids[EXTRA_MAX];
    u32 nids = 0;
    for (u32 id = DT_MAX; id >= 1 && nids < EXTRA_MAX; id--) if (extra_free(id) && !colo_extra_shadow_reserved(id)) ids[nids++] = (u16)id;   /* (not the edits') */
    u32 want = hard.shadows < nids ? hard.shadows : nids;
    /* candidates: a battled story trainer with its own block and an ordinary Pokemon; bosses first */
    static u16 cand[1024];
    u32 ncand = 0, nboss = 0;
    for (int pass = 0; pass < 2; pass++)
        for (u32 t = 0; t < count && t < 1024; t++) {
            u32 first = trainer_first(t);
            if (!battled[t] || (battled[t] & 4) || ((battled[t] & 2) != 0) != (pass == 0) || !story_trainer(t) || !first || first + TEAM >= rows || uses[first] != 1) continue;
            int ordinary = 0;
            for (u32 i = 0; i < TEAM && rd16(table + (first + i) * ROW_SIZE + ROW_SPECIES); i++) ordinary |= !rd8(table + (first + i) * ROW_SIZE + ROW_DARK);
            if (!ordinary) continue;
            cand[ncand++] = (u16)t;
            if (pass == 0) nboss++;
        }
    /* a third to the bosses, spread evenly over them (a second each once each has one), the rest spread evenly over the
     * other trainers; with none of either kind, all to the other */
    static u8 picks[1024];
    memset(picks, 0, sizeof picks);
    u32 rest = ncand - nboss, to_bosses = !rest ? want : !nboss ? 0 : (want + 2) / 3, left = want - to_bosses;
    for (u32 k = 0; k < to_bosses && nboss; k++) picks[extra_spread(run, 0, k, to_bosses, nboss)]++;
    for (u32 k = 0; k < left && rest; k++) picks[nboss + extra_spread(run, 1, k, left, rest)]++;
    /* with a run that has Shadow Pokemon, each a roll of the run's, following the same rules (taken species/families,
     * starters, base forms, spread, and with no repeats the trainer's own team) */
    u32 rolls = (run->options & OPT_SHADOW) ? shadows : 0;
    u32 placed = 0, next = 0;
    for (u32 c = 0; c < ncand && next < want; c++) {
        u32 t = cand[c], first = trainer_first(t);
        for (u32 p = 0; p < picks[c] && next < want; p++) {
            u32 best = 0;   /* its highest-level ordinary Pokemon, never one the Story editor wrote (the editor showed it as it is) */
            int edited = 0;
            for (u32 i = 0; i < TEAM; i++) {
                gptr at = table + (first + i) * ROW_SIZE;
                if (!rd16(at + ROW_SPECIES)) break;
                if (rd8(at + ROW_DARK)) continue;
                if (colo_story_edits_row(0, first + i)) { edited = 1; continue; }
                if (!best || rd8(at + ROW_LEVEL) > rd8(table + best * ROW_SIZE + ROW_LEVEL)) best = first + i;
            }
            if (!best && edited) { next++; continue; }   /* (only the editor's Pokemon: its id is left out, so the trainers after
                                                          * it keep the ids they'd have without the edits) */
            if (!best) break;
            gptr at = table + best * ROW_SIZE;
            u32 id = ids[next++], level = rd8(at + ROW_LEVEL), near = 0, gap = 1000;
            for (u32 row = 0; row < rows; row++) {
                u32 sid = rd8(table + row * ROW_SIZE + ROW_DARK), l = rd8(table + row * ROW_SIZE + ROW_LEVEL);
                if (sid && story_shadow(sid) && (l > level ? l - level : level - l) < gap) { gap = l > level ? l - level : level - l; near = sid; }
            }
            u16 species = rd16(at + ROW_SPECIES);
            const u8* w = clean + best * ROW_SIZE;
            u16 orig = (u16)((u32)w[ROW_SPECIES] << 8 | w[ROW_SPECIES + 1]);
            if (!orig) orig = species;
            if (rolls) {
                u16 kept_extra = snagged_extra_shadow(id);
                if (kept_extra) {
                    species = kept_extra;
                    take(run, taken, species);
                } else {
                    const u8* avoid = taken;
                    u8 team_taken[MAX_SPECIES];
                    if (run->options & OPT_NO_REPEATS) {
                        memcpy(team_taken, taken, sizeof team_taken);
                        for (u32 i = 0; i < TEAM; i++) {
                            if (first + i == best) continue;
                            u16 mate = rd16(table + (first + i) * ROW_SIZE + ROW_SPECIES);
                            if (!mate) break;
                            take(run, team_taken, mate);
                        }
                        avoid = team_taken;
                    }
                    species = pick(run, shadow_pool, rolls, TAG_SHADOW, 0x100 + id, orig, avoid);
                    if (avoid != taken && is_taken(run, taken, species))
                        species = pick(run, shadow_pool, rolls, TAG_SHADOW, 0x100 + id, orig, taken);
                    take(run, taken, species);
                }
                rewrite_row(at, species);
            }
            wr8(at + ROW_DARK, (u8)id);
            gptr d = dark + id * DT_SIZE;
            wr16(d + 2, species);
            wr16(d + 4, (u16)t);
            if (near) { wr16(d, rd16(dark + near * DT_SIZE)); wr16(d + 8, rd16(dark + near * DT_SIZE + 8)); }
            extras[nextras].id = (u16)id;
            extras[nextras].row = (u16)best;
            extras[nextras].edit = 0;
            extras[nextras].was = orig;
            extras[nextras].species = species;
            extras[nextras].gauge = rd16(d + 8);
            extras[nextras].trainer = (u16)t;
            nextras++;
            placed++;
            if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: trainer %u row %u, species %u at level %u, gauge %u (as story %u)\n",
                                         id, t, best, species, level, rd16(d + 8) * 100, near);
        }
    }
    extras_follow_snags();
    return placed;
}

/* LEVELS, before a run chooses (its Pokemon know the moves of their new level) */
static u32 raise_levels(const u8* story, const u8* uses, u32 rows)
{
    gptr table = rd32(ROW_TABLE);
    u32 raised = 0;
    if (hard.party && hard.levels) {   /* each story trainer's team, to your strongest Pokemon's level */
        u32 target = party_target();
        for (u32 t = 0, count = trainer_count(); target && t < count; t++) {
            u32 first = trainer_first(t), top = 0, n = 0;
            if (!story_block(t, first, uses, rows)) continue;
            while (n < TEAM && rd16(table + (first + n) * ROW_SIZE + ROW_SPECIES)) { u32 l = rd8(table + (first + n) * ROW_SIZE + ROW_LEVEL); if (l > top) top = l; n++; }
            for (u32 i = 0; i < n; i++) {
                gptr at = table + (first + i) * ROW_SIZE;
                u32 was = rd8(at + ROW_LEVEL), now = to_target(was, top, target);
                if (now != was) { wr8(at + ROW_LEVEL, (u8)now); raised++; }
            }
        }
        return raised;
    }
    for (u32 row = 0; hard.levels && row < rows; row++) {
        gptr at = table + row * ROW_SIZE;
        if (!story[row] || !rd16(at + ROW_SPECIES)) continue;
        u32 was = rd8(at + ROW_LEVEL), now = scaled_level(was);
        if (now != was) { wr8(at + ROW_LEVEL, (u8)now); raised++; }
    }
    return raised;
}

/* EVOLVE, after: the run's Pokemon and the added ones too; the story's trainers', and the teams of Mt. Battle's and the
 * Colosseums' battles (Battle Mode's too: trainers 479-774, each a team of six at level 50 or 100, evolved by that
 * level; not 776 and 777 after them, the GBA heroes', whose rows are the unused trainers 7 and 8's) */
enum { BATTLE_FIRST = 479, BATTLE_LAST = 774 };
static u32 evolve_rows(const u8* story, u32 rows)
{
    gptr table = rd32(ROW_TABLE);
    u32 changed = 0;
    u8* battle = hard.evolve ? calloc(rows ? rows : 1, 1) : NULL;
    for (u32 t = BATTLE_FIRST, count = trainer_count(); battle && t <= BATTLE_LAST && t < count; t++) {
        u32 team[TEAM], n = team_rows(t, rows, team);
        for (u32 i = 0; i < n; i++) battle[team[i]] = 1;
    }
    for (u32 row = 0; battle && row < rows; row++) {
        gptr at = table + row * ROW_SIZE;
        u32 species = rd16(at + ROW_SPECIES);
        if ((!story[row] && !battle[row]) || !species || rd8(at + ROW_DARK)) continue;
        u32 now = evolved(species, rd8(at + ROW_LEVEL), row);
        if (now == species) continue;
        if (tracing_rows()) colo_log("difficulty: row %u: %u evolves into %u at level %u\n", row, species, now, rd8(at + ROW_LEVEL));
        rewrite_row(at, (u16)now);
        changed++;
    }
    free(battle);
    return changed;
}

/* SETS, last: every trainer's Pokemon in the table but a Shadow Pokemon's row. A team with a Shadow Pokemon (an extra's
 * row, too, whether or not its mark is on it yet) goes without the moves that hit its partner */
static u32 set_rows(void)
{
    gptr table = rd32(ROW_TABLE);
    u32 rows = rd32(rd32(ROW_COUNT)), changed = 0, careful_rows = 0;
    u8* careful = sets_on() ? calloc(rows ? rows : 1, 1) : NULL;
    for (u32 t = 0, trainers = trainer_count(); careful && t < trainers; t++) {
        u32 team[TEAM], n = team_rows(t, rows, team), shadow = 0;
        for (u32 i = 0; i < n && rd16(table + team[i] * ROW_SIZE + ROW_SPECIES); i++) {
            shadow |= rd8(table + team[i] * ROW_SIZE + ROW_DARK) != 0;
            for (u32 e = 0; e < nextras; e++) shadow |= extras[e].row == team[i];
        }
        for (u32 i = 0; shadow && i < n; i++) careful[team[i]] = 1;
    }
    for (u32 row = 0; careful && row < rows; row++) {
        gptr at = table + row * ROW_SIZE;
        u32 species = rd16(at + ROW_SPECIES);
        u16 moves[MOVES];
        if (!species || rd8(at + ROW_DARK) || !set_moves(species, rd8(at + ROW_LEVEL), moves, careful[row])) continue;
        careful_rows += careful[row];
        for (u32 i = 0; i < MOVES; i++) wr16(at + ROW_MOVES + i * ROW_MOVE_STEP, moves[i]);
        wr16(at + ROW_ITEM, item_for(rd16(at + ROW_ITEM), (u16)species, moves));
        if (tracing_rows()) colo_log("difficulty: row %u: species %u at level %u knows %u %u %u %u%s\n", row, species, rd8(at + ROW_LEVEL),
                                     moves[0], moves[1], moves[2], moves[3], careful[row] ? " (with a Shadow Pokemon)" : "");
        changed++;
    }
    free(careful);
    if (changed) colo_log("difficulty: Showdown sets: %u Pokemon on teams with a Shadow Pokemon go without moves that hit their partner\n", careful_rows);
    return changed;
}

static void apply(const Run* run)
{
    static u16 pool[MAX_SPECIES], obtainable[MAX_SPECIES];
    u16 dark[MAX_DARK] = {0};
    u8 taken[MAX_SPECIES] = {0};
    gptr table = rd32(ROW_TABLE);
    u32 rows = rd32(rd32(ROW_COUNT)), n = make_pool(run, pool), shadows = n;
    const u16* shadow_pool = pool;
    if (!clean) {
        clean = malloc(rows * ROW_SIZE);
        if (!clean) return;
        clean_rows = rows;
        memcpy(clean, G(table), rows * ROW_SIZE);
    }
    restore();
    u8* uses = NULL, * story = difficulty_on() ? story_rows(rows, &uses) : NULL;
    u32 raised = story ? raise_levels(story, uses, rows) : 0;
    /* the Shadow Pokemon may be only first forms; with no repeats, none is of a starter's family or of another's */
    if (run->options & OPT_BASE_FORMS) { shadows = make_obtainable_pool(run, obtainable); shadow_pool = obtainable; }
    take_starters(run, taken);
    take_save_taken(run, taken);
    take_gifts(run, taken);
    int spread = (run->options & OPT_SIMILAR) && (run->options & OPT_SPREAD);
    if (spread) {   /* the weights of the trainers' Pokemon and of the Shadow Pokemon, from the disc's table */
        static u16 originals[0x2000];
        u32 count = 0, shadows_seen = 0;
        u8 seen[MAX_DARK] = {0};
        for (u32 row = 0; row < rows && count < 0x2000; row++) {
            const u8* was = clean + row * ROW_SIZE;
            u16 species = (u16)(was[ROW_SPECIES] << 8 | was[ROW_SPECIES + 1]);
            if (species && !was[ROW_DARK]) originals[count++] = species;
        }
        weigh(run, LOAD_TRAINERS, pool, n, originals, count);
        for (u32 row = 0; row < rows && shadows_seen < 0x2000; row++) {
            const u8* was = clean + row * ROW_SIZE;
            u16 species = (u16)(was[ROW_SPECIES] << 8 | was[ROW_SPECIES + 1]);
            if (species && was[ROW_DARK] && !seen[was[ROW_DARK]]) { seen[was[ROW_DARK]] = 1; originals[shadows_seen++] = species; }
        }
        weigh(run, LOAD_SHADOWS, shadow_pool, shadows, originals, shadows_seen);
    }
    u8* chosen = (run->options & OPT_NO_REPEATS) && (run->options & OPT_TRAINERS) ? calloc(rows, 1) : NULL;
    int teams = chosen != NULL;
    if (chosen) {   /* the Shadow Pokemon first, as their teams avoid them */
        weights = spread ? loads[LOAD_SHADOWS] : NULL;
        for (u32 row = 0; row < rows; row++) {
            gptr at = table + row * ROW_SIZE;
            u32 species = rd16(at + ROW_SPECIES), id = rd8(at + ROW_DARK);
            if (!species || !id || !(run->options & OPT_SHADOW)) continue;
            if (!dark[id]) {
                u16 kept_species = frozen_story_shadow(id);
                dark[id] = kept_species ? kept_species : pick(run, shadow_pool, shadows, TAG_SHADOW, id, species, taken);
                take(run, taken, dark[id]);
                shadow_was[id] = (u16)species;
                shadow_now[id] = dark[id];
            }
            rewrite_row(at, dark[id]);
        }
        weights = spread ? loads[LOAD_TRAINERS] : NULL;
        choose_teams(run, pool, n, rows, chosen);
    }
    for (u32 row = 0; row < rows; row++) {
        gptr at = table + row * ROW_SIZE;
        u32 species = rd16(at + ROW_SPECIES), id = rd8(at + ROW_DARK);
        if (!species) continue;
        weights = spread ? loads[id ? LOAD_SHADOWS : LOAD_TRAINERS] : NULL;
        if (id) {
            if (!(run->options & OPT_SHADOW) || chosen) continue;
            if (!dark[id]) {
                u16 kept_species = frozen_story_shadow(id);
                dark[id] = kept_species ? kept_species : pick(run, shadow_pool, shadows, TAG_SHADOW, id, species, taken);
                take(run, taken, dark[id]);
                shadow_was[id] = (u16)species;
                shadow_now[id] = dark[id];
            }
            rewrite_row(at, dark[id]);
        } else if ((run->options & OPT_TRAINERS) && !(chosen && chosen[row])) rewrite_row(at, pick(run, pool, n, TAG_TRAINER, row, species, NULL));
    }
    weights = NULL;   /* (starters and gifts are weighted evenly) */
    free(chosen);
    int hard_log = story || getenv("COLO_DIFFICULTY_LOG");
    u32 hard_teams = 0, added = 0, evolved_rows = 0;
    if (hard_log) {
        if (!story) story = story_rows(rows, &uses);
        added = story ? fill_teams(run, uses, rows, &hard_teams) : 0;
        evolved_rows = story ? evolve_rows(story, rows) : 0;
    }
    /* the Story editor's added Shadow Pokemon, and More Shadow Pokemon's (with Difficulty's story rows) */
    u32 extra = place_extras(run, story ? uses : NULL, rows, shadow_pool, shadows, taken);
    if (hard_log) {
        if (extra) colo_log("difficulty: %u more Shadow Pokemon\n", extra);
        if (story) write_teams(uses, rows);
        colo_log("difficulty: %u trainers' Pokemon raised in level, %u evolved, %u added to %u teams\n", raised, evolved_rows, added, hard_teams);
    }
    free(story);
    free(uses);
    if (sets_on()) colo_log("difficulty: Showdown sets for %u trainers' Pokemon\n", set_rows());
    if (!run->options) return;
    colo_log("randomizer: seed %08X, options %u, generations %u: %u species\n", run->seed, run->options, run->generations, n);
    /* the launcher looks for these lines' starts in the game, to know a run can have these options */
    if (run->options & OPT_NO_REPEATS) colo_log("randomizer: no repeated families: starters and Shadow Pokemon%s\n", teams ? ", and each team" : "");
    if ((run->options & OPT_NO_REPEATS) && !(run->options & OPT_STARTERS) && (run->chosen[0] || run->chosen[1]))
        colo_log("randomizer: no repeats: the starters chosen, %u and %u, keep their families from the Shadow Pokemon\n", run->chosen[0], run->chosen[1]);
    if (run->options & OPT_BASE_FORMS) colo_log("randomizer: base forms only: %u of %u species for the starters and Shadow Pokemon\n", shadows, n);
    if (spread) log_band(run);
    if (run->generations & (8 | 16 | 32 | 64)) {
        /* the launcher looks for these lines' starts in the game, to know a run can have later generations */
        u32 later = 0;
        for (u32 i = 0; i < n; i++) later += colo_pokemon_packs_generation_species(pool[i]);
        colo_log("randomizer: later generations' Pokemon: %u%s\n", later, later ? "" : " (none loaded: the run chooses from the rest)");
        if (run->generations & (16 | 32)) colo_log("randomizer: gen 5 and 6\n");
        if (run->generations & 64) colo_log("randomizer: gen 7\n");
    }
    if (run->options & OPT_PACKS) {
        /* the launcher looks for this line's start in the game, to know a run can have packs' Pokemon */
        u32 packs = 0;
        for (u32 i = 0; i < n; i++) packs += pack_species(pool[i]);
        colo_log("randomizer: packs' Pokemon: %u%s\n", packs, packs ? "" : " (none loaded: the run chooses from the rest)");
    }
    write_log(run, rows);
    colo_story_edits_reapply();
}

#endif

/* A stamp's check word. Options from 256 on (OPT_BASE_FORMS) are in its byte 7, which a stamp from before them has as
 * 0, so those check as they did. */
static u32 check(u32 seed, u32 options, u32 generations)
{
    return seed ^ CHECK ^ (options & 0xFF) << 8 ^ generations ^ (options >> 8 & 0xFF) << 16;
}

/* The starters a player chose in the picker (host/starters.c) for a run that leaves them, in the stamp's second half:
 * CHOSEN_MAGIC, their species ids (first u16 Umbreon's place, then Espeon's; XD: Eevee's, then 0), and those four bytes
 * xor CHOSEN_CHECK. With no repeats the Shadow Pokemon and gifts keep clear of their families, as they do of the run's
 * own starters, from the new game on: they are chosen once the starters are, and the same at every load. A stamp without
 * them (zeros, as every stamp had before, and as the picker's YES leaves it) is the game's own starters, as before. */
enum { CHOSEN_AT = 0x10, CHOSEN_MAGIC = 0x43535452 /* CSTR */, CHOSEN_CHECK = 0x57A27E25u };

static void read_chosen(gptr at, Run* run)
{
    run->chosen[0] = run->chosen[1] = 0;
    u32 pair = rd32(at + CHOSEN_AT + 4), count = species_count();
    if (rd32(at + CHOSEN_AT) != CHOSEN_MAGIC || rd32(at + CHOSEN_AT + 8) != (pair ^ CHOSEN_CHECK)) return;
    for (u32 i = 0; i < 2; i++) {
        u32 s = i ? pair & 0xFFFF : pair >> 16;
        run->chosen[i] = s < count && s < MAX_SPECIES ? (u16)s : 0;
    }
}

/* the chosen starters into the stamp at `at`, when it holds a run and the player chose them */
static void write_chosen(gptr at, u16 first, u16 second)
{
    if (!at || rd32(at) != STAMP_MAGIC || (!first && !second)) return;
    u32 pair = (u32)first << 16 | second;
    wr32(at + CHOSEN_AT, CHOSEN_MAGIC);
    wr32(at + CHOSEN_AT + 4, pair);
    wr32(at + CHOSEN_AT + 8, pair ^ CHOSEN_CHECK);
    if (COLO_XD) colo_log("randomizer: the starter chosen, %u, is kept in the save's run\n", first);
    else colo_log("randomizer: the starters chosen, %u and %u, are kept in the save's run\n", first, second);
}

/* The run a stamp holds (at `place` + `offset`; no place, none), or 0. */
static int read_stamp_in(gptr place, u32 offset, Run* run)
{
    gptr at = place + offset;
    if (!place || rd32(at) != STAMP_MAGIC || rd8(at + 4) != STAMP_VERSION) return 0;
    run->options = (u16)(rd8(at + 5) | rd8(at + 7) << 8);
    run->generations = rd8(at + 6);
    run->seed = rd32(at + 8);
    read_chosen(at, run);
    return rd32(at + 12) == check(run->seed, run->options, run->generations);
}

/* Two runs choose alike: the same stamp (the starters chosen too) */
static int same_run(const Run* a, const Run* b)
{
    return a->seed == b->seed && a->options == b->options && a->generations == b->generations &&
           a->chosen[0] == b->chosen[0] && a->chosen[1] == b->chosen[1];
}

/* A stamp of COLO_RANDOMIZER's run at `place` + `offset`, or none (zeros) when it is unset */
static void write_stamp_in(gptr place, u32 offset)
{
    u32 seed = 0, options = 0, generations = 0;
    const char* e = getenv("COLO_RANDOMIZER");
    memset(G(place + offset), 0, STAMP_SIZE);
    if (!e || sscanf(e, "%x:%u:%u", &seed, &options, &generations) != 3 || !(options & 15) || !(generations & 127)) return;
    gptr at = place + offset;
    wr32(at, STAMP_MAGIC);
    wr8(at + 4, STAMP_VERSION);
    options &= 0xFFFF;
    wr8(at + 5, (u8)options);
    wr8(at + 6, (u8)generations);
    wr8(at + 7, (u8)(options >> 8));
    wr32(at + 8, seed);
    wr32(at + 12, check(seed, options, (u8)generations));
}

#if !COLO_XD
/* The run a save holds, or 0. */
static int read_stamp(gptr save, Run* run) { return read_stamp_in(save, STAMP, run); }
static void write_stamp(gptr save) { write_stamp_in(save, STAMP); }

/* Once a story Shadow Pokemon is snagged in a randomized run, record the run's species in its save record and mark it
 * frozen (FROZEN_MARK on REC_EXTRA, never used by story ids): updating or removing the save's randomizer settings later
 * then keeps what the player actually snagged in the Snag List. */
static void freeze_snagged_shadows(void)
{
    if (!(applied.options & OPT_SHADOW)) return;
    for (u32 i = 0; i < 48; i++) {
        u32 id = rd16(STORY_SHADOW_IDS + 2 * i);
        if (!id || id >= MAX_DARK || !shadow_now[id]) continue;
        gptr r = dark_record(id);
        if (!r || rd8(r + REC_EXTRA) == FROZEN_MARK) continue;
        if (!darkPokemonCheckFlag12(id) && !darkPokemonCheckFlag14(id)) continue;
        if (rd16(r + 0x10) == shadow_was[id]) wr16(r + 0x10, shadow_now[id]);
        wr8(r + REC_EXTRA, FROZEN_MARK);
    }
}

/* The Story editor's "Your run" (story_teams_begin): Colosseum's table of trainers' Pokemon as applied, the rows that
 * differ from the disc's and those the Story editor writes (its rows may have been in the table when it was copied) */
static void write_story_teams(const Run* run)
{
    char name[1100];
    gptr table = rd32(ROW_TABLE);
    u32 rows = table && rd32(ROW_COUNT) ? rd32(rd32(ROW_COUNT)) : 0;
    if (!rows || !clean) return;
    FILE* f = story_teams_begin("", name, sizeof name);
    if (!f) return;
    story_teams_header(f, run, "");
    u32 n = 0;
    for (u32 row = 0; row < rows; row++) {
        gptr at = table + row * ROW_SIZE;
        int differs = row >= clean_rows || memcmp(G(at), clean + row * ROW_SIZE, ROW_SIZE) != 0;
        if (!differs && !colo_story_edits_row(0, row)) continue;
        fprintf(f, "row %u ", row);
        story_teams_hex(f, at, ROW_SIZE);
        fputc('\n', f);
        n++;
    }
    story_teams_end(f, name);
    /* the launcher looks for this line's start in the game, to know it writes the file */
    static u32 said = ~0u;
    if (said != n) { said = n; colo_log("story teams: %u trainers' Pokemon differ from the disc for the Story editor\n", n); }
}

/* Each frame, on the game's thread: the table follows the save in use. */
void colo_randomizer_sync(void)
{
    Run run = {0};
    gptr save = rd32(CURRENT_SAVE);
    if (!save || !rd32(ROW_TABLE) || !species_count()) return;
    if (!read_stamp(save, &run)) memset(&run, 0, sizeof run);
    extras_follow_snags();
    if (party_moved()) hard_applied = 0;   /* (PARTY: the tables follow your strongest Pokemon) */
    if (edits_stale) {
        edits_stale = 0;
        hard_applied = 0;
        colo_log("story edits: added Shadow Pokemon: this save met some of their Shadow ids as other Pokemon: placed again for it\n");
    }
    /* test aid: COLO_DIFFICULTY_TEST_HOOH=retrace marks the story's 48 purified then, and logs what Ho-Oh's check says */
    static int hooh_tested;
    const char* th = getenv("COLO_DIFFICULTY_TEST_HOOH");
    if (th && !hooh_tested) {
        extern u32 VIGetRetraceCount(void);
        extern void _flagSet(u16 flag, s32 value);
        extern u8 fn_801EE398(void);
        if (VIGetRetraceCount() > (u32)atoi(th)) {
            hooh_tested = 1;
            for (u32 i = 0; i < 48; i++) { u16 f = rd16(rd32(DARK_TABLE) + rd16(STORY_SHADOW_IDS + 2 * i) * DT_SIZE + 0x14); if (f) _flagSet(f, 1); }
            colo_log("difficulty: test: story's 48 marked purified; every Shadow Pokemon purified: %u\n", fn_801EE398());
        }
    }
    if (same_run(&run, &applied) && hard_applied) {
        freeze_snagged_shadows();
        return;
    }
    hard_applied = 1;
    if (run.options || difficulty_on() || sets_on()) { apply(&run); write_story_teams(&run); }
    else story_teams_none("");
    if (!run.options) {
        /* the blank save the game starts with is stamped too: this is a save that isn't a run */
        const char* path = getenv("COLO_RANDOMIZER_LOG");
        if (path) remove(path);
        if (!difficulty_on() && !sets_on()) {
            restore();
            place_extras(&run, NULL, rd32(rd32(ROW_COUNT)), NULL, 0, NULL);   /* (the Story editor's added Shadow Pokemon) */
        }
        colo_log("randomizer: off\n");
    }
    applied = run;
    freeze_snagged_shadows();
}

/* host/storyedits.c has written its rows (each whole, a Shadow id's byte too): each extra's goes back */
void colo_randomizer_rows_edited(void) { if (rd32(CURRENT_SAVE)) extras_follow_snags(); }

/* common_rel was linked again, with the disc's table: nothing of a run is left in it */
void colo_randomizer_linked(u32 module)
{
    { extern void colo_story_edits_linked(u32 module); colo_story_edits_linked(module); }
    if (module != 125) return;
    memset(shadow_now, 0, sizeof shadow_now);
    free(clean);
    clean = NULL;
    memset(&applied, 0, sizeof applied);
    hard_applied = 0;
    nextras = 0;
    dark_clean_ok = 0;
}

extern void __real_savedataCreate(gptr save, gptr name);
void __wrap_savedataCreate(gptr save, gptr name)
{
    gptr target = save ? save : rd32(CURRENT_SAVE);
    if (target) write_stamp(target);
    if (target) { extern void colo_save_anywhere_created(gptr save); colo_save_anywhere_created(target); }
    if (target) { extern void colo_shadowtrade_created(gptr save); colo_shadowtrade_created(target); }   /* host/shadowtrade.c */
    if (target) { extern void colo_items_pocket_created(gptr save); colo_items_pocket_created(target); }   /* host/itemspocket.c */
    if (target) { extern void colo_gamecorner_created(gptr save); colo_gamecorner_created(target); }   /* host/gamecorner.c: no coins */
    /* a new game from the title, after its name: the player may choose the starters (host/starters.c), which the
     * stamp keeps for no repeats */
    if (!save && name) { extern void colo_starters_ask(void); colo_starters_ask(); }
    if (!save && name && target) write_chosen(target + STAMP, colo_starters_species(0), colo_starters_species(1));
    making = target;
    __real_savedataCreate(save, name);
    making = 0;
    /* the hero a save is played as (host/player.c): the title's new game's choice, or Wes for any other made afresh */
    if (target) { extern void colo_player_created(gptr save, int new_game); colo_player_created(target, !save && name); }
    { extern void colo_starters_done(void); colo_starters_done(); }
    if (target == rd32(CURRENT_SAVE)) colo_randomizer_sync();
}

/* The run a gift or starter belongs to: the save being made, or the one in use. */
static int current_run(Run* run)
{
    return species_count() && read_stamp(making ? making : rd32(CURRENT_SAVE), run);
}

static u32 as_gift(u32 (*real)(gptr, u32), gptr hero, u32 index, u16 species)
{
    override = species;
    u32 result = real(hero, index);
    override = 0;
    return result;
}

extern void colo_shiny_starter(int making);

#endif

/* A new save made now would have its starters chosen by a run: the picker (host/starters.c) asks nothing then. */
int colo_randomizer_makes_starters(void)
{
    u32 seed = 0, options = 0, generations = 0;
    const char* e = getenv("COLO_RANDOMIZER");
    return e && sscanf(e, "%x:%u:%u", &seed, &options, &generations) == 3 && (options & OPT_STARTERS) && (generations & 127);
}
#if !COLO_XD
extern u32 __real_heroPokemonGetBlacky(gptr hero, u32 index);
u32 __wrap_heroPokemonGetBlacky(gptr hero, u32 index)
{
    Run run;
    int on = current_run(&run) && (run.options & OPT_STARTERS);
    colo_shiny_starter(1);   /* host/shiny.c */
    u32 r = as_gift(__real_heroPokemonGetBlacky, hero, index, on ? starter_species(&run, 0, 197) : colo_starters_species(0));
    colo_shiny_starter(0);
    return r;
}

extern u32 __real_heroPokemonGetEifie(gptr hero, u32 index);
u32 __wrap_heroPokemonGetEifie(gptr hero, u32 index)
{
    Run run;
    int on = current_run(&run) && (run.options & OPT_STARTERS);
    colo_shiny_starter(1);   /* host/shiny.c */
    u32 r = as_gift(__real_heroPokemonGetEifie, hero, index, on ? starter_species(&run, 1, 196) : colo_starters_species(1));
    colo_shiny_starter(0);
    return r;
}

extern u32 __real_heroPokemonGetPrasle(gptr hero, u32 index);
u32 __wrap_heroPokemonGetPrasle(gptr hero, u32 index)
{
    Run run;
    int on = current_run(&run) && (run.options & OPT_GIFTS);
    return as_gift(__real_heroPokemonGetPrasle, hero, index, on ? gift_species(&run, GIFT_PLUSLE, 353) : 0);
}

extern u32 __real_heroPokemonGetHouou(gptr hero, u32 index);
u32 __wrap_heroPokemonGetHouou(gptr hero, u32 index)
{
    Run run;
    int on = current_run(&run) && (run.options & OPT_GIFTS);
    return as_gift(__real_heroPokemonGetHouou, hero, index, on ? gift_species(&run, GIFT_HOOH, 250) : 0);
}

/* Test aid: COLO_RANDOMIZER_STAMP=1 stamps the save in use with COLO_RANDOMIZER when it has no run (host/test.c calls
 * it as the game reads the pad), as XD's does: a run on a save made without one */
void colo_randomizer_test_stamp(void)
{
    Run run;
    gptr save = rd32(CURRENT_SAVE);
    if (!getenv("COLO_RANDOMIZER_STAMP") || !save || read_stamp(save, &run)) return;
    write_stamp(save);
    colo_log("randomizer: test stamp written into the save in use\n");
}

/* The species a run makes a gift (GIFT_PLUSLE, GIFT_HOOH), 0 when it leaves the gift as it is: host/gifttext.c names it
 * in the story's text */
u32 colo_randomizer_gift(u32 gift)
{
    Run run;
    if ((gift != GIFT_PLUSLE && gift != GIFT_HOOH) || !current_run(&run) || !(run.options & OPT_GIFTS)) return 0;
    return gift_species(&run, gift, gift == GIFT_PLUSLE ? 353 : 250);
}

extern void __real_pokemonCreate(gptr pokemon, u32 species, u32 level, u32 trainer);
void __wrap_pokemonCreate(gptr pokemon, u32 species, u32 level, u32 trainer)
{
    static int trace = -1;
    if (trace < 0) trace = getenv("COLO_RANDOMIZER_TRACE") != NULL;
    if (override) { species = override; override_level = (u8)level; }
    if (trace) colo_log("randomizer: pokemon %u at level %u\n", species & 0xFFFF, level & 0xFF);
    __real_pokemonCreate(pokemon, species, level, trainer);
    colo_form_move_give(pokemon);   /* (a Rotom form's own move) */
    { extern void colo_pokemon_size_roll(gptr pokemon); colo_pokemon_size_roll(pokemon); }   /* (host/pokemonsize.c) */
}

/* A gift's moves are written for the species it was: this one's own, at the gift's level. */
extern void __real_pokemonWazaCreate(gptr pokemon, u32 slot, u32 move);
void __wrap_pokemonWazaCreate(gptr pokemon, u32 slot, u32 move)
{
    if (override) {
        u16 moves[MOVES];
        moves_at(override, override_level, moves);
        move = moves[slot & 3];
        if (getenv("COLO_RANDOMIZER_TRACE")) colo_log("randomizer: pokemon %u's move %u is %u\n", override, (slot & 3) + 1, move);
    }
    __real_pokemonWazaCreate(pokemon, slot, move);
}

/* The species the save lists for a Shadow Pokemon (the Snag List's): the one the run made it. A
 * species the save was given some other way than from the disc's table, or frozen on snag, is left as it is. */
extern u32 __real_darkPokemonSaveGet4A0(u32 id);
u32 __wrap_darkPokemonSaveGet4A0(u32 id)
{
    { extern int colo_shadowtrade_side_species(u32 id, u32* species); u32 s; if (colo_shadowtrade_side_species(id, &s)) return s; }   /* host/shadowtrade.c */
    u32 species = __real_darkPokemonSaveGet4A0(id) & 0xFFFF;
    id &= 0xFFFF;
    { extern u16 colo_story_edits_shadow(u32 id, u32 species); u16 edited = colo_story_edits_shadow(id, species); if (edited) return edited; }
    if (id < MAX_DARK && shadow_now[id] && species == shadow_was[id]) {
        gptr r = dark_record(id);
        if (r && story_shadow(id) && rd8(r + REC_EXTRA) == FROZEN_MARK) return species;
        return shadow_now[id];
    }
    return species;
}
#endif

#if COLO_XD
/* ---- XD ---- */
static int read_stamp_at(gptr at, Run* run) { return read_stamp_in(at, 0, run); }
static void write_stamp_at(gptr at) { write_stamp_in(at, 0); }
enum {
    RESERVE1 = 0x11,                     /* savedataGetStatus's reserve 1 (body 0x1F940, 0x400 bytes): the stamp */
    HERO_IN_SAVE = 0x140,                /* savedataGetStatus 2: the hero, at this offset of its save */
    DECK_ROW = 0x20, DK_SPECIES = 0, DK_LEVEL = 2, DK_ITEM = 4, DK_MOVES = 0x14, DK_FLAGS = 0x1E,   /* a DPKM row */
    DARK_ROW = 0x18, DD_ROW = 4, DARK_IDS = 128, SHADOWS = 83,   /* a DDPK row: its DPKM row (u32) at 4 */
    /* a DTNR row (DeckTrainer): a bit for each of its six Pokemon that is a Shadow id, then their DPKM rows or Shadow ids */
    TRAINER_ROW = 0x38, TR_DARK_FLAGS = 4, TR_POKEMON = 0x1C, TEAM = 6,
    XD001 = 73, TOGEPI_GIFT = 81, LUGIA = 249,
    GIFT_FIRST = 8, GIFT_LAST = 14, MAX_DECKS = 8,
    STORY = 1, HUNDRED = 2, COLOSSEUM = 6, DARK = 0x10   /* the game's deck kinds (getDeckResourceID), and DDPK's */
};
static const u16 GIFTS[GIFT_LAST + 1] = { [8] = 239, [9] = 356, [10] = 213, [11] = 246, [12] = 152, [13] = 155, [14] = 158 };
typedef struct { u32 id, kind, count; gptr rows; u8* clean; gptr trainers; u32 ntrainers; } Deck;
static Deck decks[MAX_DECKS];
static gptr dark_rows;                   /* DeckData_DarkPokemon's DDPK rows, while it is registered */
static u16 pool[MAX_SPECIES], obtainable[MAX_SPECIES];   /* (obtainable: the Shadow Pokemon's, with OPT_BASE_FORMS) */
static u8 shadow_taken[MAX_SPECIES];                     /* species/families taken by Lugia, starters, Togepi, and story Shadow Pokemon */
static u32 pool_n, obtainable_n;
static u32 gift_kind;                    /* the scriptCatchPokemon running now */
static int trace = -1;

extern gptr savedataGetStatus(gptr save, u32 kind);
extern gptr GSresGetResource(u32 group, u32 id);
extern u16 darkPokemonListBiosGetPokemonID(u16 index);
extern u32 pokemonDB_GetGrowDataId(u16 species);
extern gptr pokemonGrowDataBiosGetPtr(u8 grow);
extern u32 pokemonGrowDataBiosGetExp(gptr grow, u8 level);

static int tracing(void) { if (trace < 0) trace = getenv("COLO_RANDOMIZER_TRACE") != NULL; return trace; }

/* the decks a run rewrites: the story's (trainers and the Shadow Pokemon), Mt. Battle's and the Orre Colosseum's;
 * DDPK's says which story row each Shadow Pokemon is. US and Japanese ids, then PAL's (fightReadResourceID). */
static u32 deck_kind(u32 id)
{
    switch (id >> 16) {
    case 0x1850: case 0x2257: return STORY;
    case 0x184E: case 0x2255: return HUNDRED;
    case 0x184C: case 0x2253: return COLOSSEUM;
    case 0x184D: case 0x2254: return DARK;
    }
    return 0;
}

/* a sub-chunk of a DECK resource: its rows, and how many */
static gptr deck_chunk(gptr data, u32 tag, u32* count)
{
    if (!data || rd32(data) != 0x4445434B /* DECK */) return 0;
    gptr end = data + rd32(data + 4), at = data + 0x10;
    while (at + 0x10 <= end) {
        u32 size = rd32(at + 4);
        if (rd32(at) == tag) { *count = rd32(at + 8); return at + 0x10; }
        if (size < 0x10) break;
        at += size;
    }
    return 0;
}

/* Shadow ids the game checks by species, kept: XD-001 (the Purification Chamber purifies it as a Lugia only) and the
 * Togepi a script gives (its trade for an Elekid asks for a Togepi or Togetic) */
static int kept(u32 id) { return id == XD001 || id == TOGEPI_GIFT; }

static void choose_shadows(const Run* run)
{
    memset(shadow_taken, 0, sizeof shadow_taken);
    memset(shadow_now, 0, sizeof shadow_now);
    if (!(run->options & OPT_SHADOW)) return;
    const u16* from = run->options & OPT_BASE_FORMS ? obtainable : pool;
    u32 n = run->options & OPT_BASE_FORMS ? obtainable_n : pool_n;
    take(run, shadow_taken, LUGIA);   /* no other Shadow Pokemon is a Lugia, which the chamber would take for XD-001 */
    take_starters(run, shadow_taken);
    if (run->options & OPT_NO_REPEATS)   /* nor of the kept Togepi's family */
        take(run, shadow_taken, darkPokemonListBiosGetPokemonID(TOGEPI_GIFT));
    take_save_taken(run, shadow_taken);
    take_gifts(run, shadow_taken);
    if ((run->options & OPT_SIMILAR) && (run->options & OPT_SPREAD)) {   /* the Shadow Pokemon's weights, from darkPokemonList */
        u16 originals[SHADOWS];
        u32 count = 0;
        for (u32 id = 1; id <= SHADOWS; id++) {
            u16 was = darkPokemonListBiosGetPokemonID((u16)id);
            if (was && !kept(id)) originals[count++] = was;
        }
        weigh(run, LOAD_SHADOWS, from, n, originals, count);
        weights = loads[LOAD_SHADOWS];
    }
    for (u32 id = 1; id <= SHADOWS; id++) {
        u16 was = darkPokemonListBiosGetPokemonID((u16)id);
        shadow_was[id] = was;
        if (!was || kept(id)) continue;
        u16 kept_species = frozen_story_shadow(id);
        u16 now = kept_species ? kept_species : pick(run, from, n, TAG_SHADOW, id, was, shadow_taken);
        take(run, shadow_taken, now);
        shadow_now[id] = now;
    }
    weights = NULL;
}

static void rewrite_deck_row(gptr row, u16 species)
{
    u16 moves[MOVES];
    moves_at(species, rd8(row + DK_LEVEL), moves);
    wr16(row + DK_SPECIES, species);
    wr16(row + DK_ITEM, item_for(rd16(row + DK_ITEM), species, moves));
    for (u32 i = 0; i < MOVES; i++) wr16(row + DK_MOVES + i * 2, moves[i]);
    /* the flags byte: nature (5 bits), sex (2), and the second ability (bit 0), which the species may not have */
    if ((rd8(row + DK_FLAGS) & 1) && !rd8(species_row(species) + SP_ABILITY2)) wr8(row + DK_FLAGS, rd8(row + DK_FLAGS) & ~1);
}

/* A deck's trainers' Pokemon (dark_of: each row's Shadow id, for a Shadow Pokemon's), and how many */
static u32 choose_deck_trainers(const Deck* k, const u16* dark_of)
{
    static u8 chosen[0x1000];
    static u16 originals[0x1000];
    u32 trainers = 0, count = 0;
    memset(chosen, 0, sizeof chosen);
    if ((applied.options & OPT_SIMILAR) && (applied.options & OPT_SPREAD)) {   /* this deck's weights, from its rows */
        for (u32 row = 0; row < k->count && row < 0x1000; row++) {
            u16 species = rd16(k->rows + row * DECK_ROW + DK_SPECIES);
            if (species && !dark_of[row]) originals[count++] = species;
        }
        weigh(&applied, LOAD_TRAINERS, pool, pool_n, originals, count);
        weights = loads[LOAD_TRAINERS];
    }
    if (applied.options & OPT_NO_REPEATS)
        /* each trainer's team has no two of a family, as in Colosseum (choose_teams): its rows are chosen trainer by
         * trainer, each avoiding its teammates' families, a Shadow Pokemon's too; a row met again stays */
        for (u32 t = 0; k->trainers && t < k->ntrainers; t++) {
            gptr tr = k->trainers + t * TRAINER_ROW;
            u32 flags = rd8(tr + TR_DARK_FLAGS), team[TEAM], members = 0;
            u8 taken[MAX_SPECIES] = {0};
            for (u32 i = 0; i < TEAM; i++) {
                u32 n = rd16(tr + TR_POKEMON + i * 2);
                if (flags & 1 << i) {   /* a Shadow id: its species in the run, or the disc's */
                    u32 row = n < DARK_IDS && dark_rows ? rd32(dark_rows + n * DARK_ROW + DD_ROW) : 0;
                    if (n < MAX_DARK && shadow_now[n]) take(&applied, taken, shadow_now[n]);
                    else if (row && row < k->count) take(&applied, taken, rd16(k->rows + row * DECK_ROW + DK_SPECIES));
                } else if (n && n < k->count && n < 0x1000 && rd16(k->rows + n * DECK_ROW + DK_SPECIES)) {
                    if (chosen[n] || dark_of[n]) take(&applied, taken, rd16(k->rows + n * DECK_ROW + DK_SPECIES));
                    else team[members++] = n;
                }
            }
            for (u32 i = 0; i < members; i++) {
                if (chosen[team[i]]) continue;   /* (twice in one team) */
                gptr at = k->rows + team[i] * DECK_ROW;
                u16 now = pick(&applied, pool, pool_n, TAG_TRAINER, k->kind << 12 | team[i], rd16(at + DK_SPECIES), taken);
                rewrite_deck_row(at, now);
                take(&applied, taken, now);
                chosen[team[i]] = 1;
                trainers++;
            }
        }
    for (u32 row = 0; row < k->count && row < 0x1000; row++) {
        gptr at = k->rows + row * DECK_ROW;
        u32 species = rd16(at + DK_SPECIES);
        if (!species || dark_of[row] || chosen[row]) continue;
        rewrite_deck_row(at, pick(&applied, pool, pool_n, TAG_TRAINER, k->kind << 12 | row, species, NULL));
        trainers++;
    }
    weights = NULL;
    return trainers;
}

/* Difficulty's TEAM in XD: the story deck's DPKM rows as a bigger copy (series-xd/460 has deckRegister ask for them), the
 * disc's rows then EXTRA_ROWS blank ones for the trainers' Pokemon it adds; every other deck's rows stay where they are.
 * The trainers' team slots (DTNR) are put back from their clean copy before each apply, and the added rows are given
 * out again from the first blank one. */
enum { EXTRA_ROWS = 1200, DTNR_SLOTS = 14 /* the Shadow flags at 4 (one byte, then the class), and the six slots at 0x1C */ };
static gptr rows_copy;            /* the copy (colo_low_alloc's, kept for the next time the deck is read) */
static u32 rows_copy_disc;        /* the disc's rows in it, from 0 */
static u8* teams_clean;           /* the story deck's DTNR flags and slots as the disc has them */
static u32 teams_clean_n;
extern gptr colo_low_alloc(u32 size);

gptr colo_deck_pokemon_rows(u32 id, gptr rows, gptr count)
{
    u32 n = count ? rd32(count) : 0;
    if (deck_kind(id) != STORY || !difficulty()->team || !rows || !n) return rows;
    static u32 room;
    if (!rows_copy || room < n + EXTRA_ROWS) {
        room = n + EXTRA_ROWS;
        rows_copy = colo_low_alloc(room * DECK_ROW);   /* (never freed: the deck is read again and again) */
        if (!rows_copy) { room = 0; return rows; }
    }
    memset(G(rows_copy), 0, (n + EXTRA_ROWS) * DECK_ROW);
    memcpy(G(rows_copy), G(rows), n * DECK_ROW);
    rows_copy_disc = n;
    wr32(count, n + EXTRA_ROWS);
    return rows_copy;
}

/* _fightTrainerCreateDeckUnderTaker picks one of these six base teams at a Poke Spot,
 * then appends up to two escaped Shadow Pokemon. */
static int miror_base_team(u32 t) { return t >= 2 && t <= 7; }

/* TEAM: a story trainer with fewer Pokemon than TEAM gets more, in its empty slots (a team ends at its first empty
 * slot: _fightTrainerCreateDeckNormal), each a new row from the copy's blank ones. Never Naps's first team (story
 * trainer 17, his Teddiursa alone): encounter 224 is the game's snag-only battle (fightFloorIsNowEncountSnatchOnly), where
 * FIGHT gets only Krane's "throw a POKe BALL", so a Pokemon of his that isn't a Shadow Pokemon could never leave it. */
enum { NAPS_FIRST_SNAG = 17, MIROR_CAVE = 72 };
static u32 fill_deck_teams(Deck* k, const u16* dark_of, u32* teams)
{
    static u16 from_pool[MAX_SPECIES];
    if (!hard.team || k->rows != rows_copy || !k->trainers || !teams_clean) return 0;
    Run from;
    added_run(&applied, &from);
    u32 n = make_pool(&from, from_pool), next = rows_copy_disc, added = 0;
    for (u32 t = 1; n && t < k->ntrainers && t < teams_clean_n; t++) {
        if (t == NAPS_FIRST_SNAG) continue;
        gptr tr = k->trainers + t * TRAINER_ROW;
        u32 flags = rd8(tr + TR_DARK_FLAGS), members = 0, strongest = 0, levels = 0, template_row = 0;
        u8 taken[MAX_SPECIES] = {0};
        while (members < TEAM) {
            u32 slot = rd16(tr + TR_POKEMON + members * 2), row = slot;
            if (!slot) break;
            if (flags & 1 << members) row = slot < DARK_IDS && dark_rows ? rd32(dark_rows + slot * DARK_ROW + DD_ROW) : 0;
            if (!row || row >= k->count) break;
            gptr at = k->rows + row * DECK_ROW;
            u32 species = rd16(at + DK_SPECIES), disc = k->clean ? (u32)k->clean[row * DECK_ROW + DK_SPECIES] << 8 | k->clean[row * DECK_ROW + DK_SPECIES + 1] : 0;
            if (!species) break;
            take(&from, taken, species);
            if (!disc) disc = species;
            if (!strongest || strength(disc) > strength(strongest)) strongest = disc;   /* (the disc's: added_run) */
            if (!template_row || ((flags & 1 << members) == 0 && dark_of[template_row])) template_row = row;
            levels += rd8(at + DK_LEVEL);
            members++;
        }
        u32 target = miror_base_team(t) && hard.shadows && hard.team > TEAM - 2 ? TEAM - 2 : hard.team;
        if (!members || members >= target) continue;
        u32 level = (levels + members / 2) / members;
        for (u32 i = members; i < target && next < k->count; i++, next++) {
            gptr at = k->rows + next * DECK_ROW;
            memcpy(G(at), G(k->rows + template_row * DECK_ROW), DECK_ROW);   /* a member's row: its AI role, IVs and EVs */
            wr8(at + DK_LEVEL, (u8)level);
            wr16(at + DK_ITEM, 0);
            u16 species = pick(&from, from_pool, n, TAG_ADDED, t << 3 | i, strongest, taken);
            rewrite_deck_row(at, species);
            if (tracing_rows()) colo_log("difficulty: trainer %u: %u added at level %u (strongest %u)\n", t, species, level, strongest);
            take(&from, taken, species);
            wr16(tr + TR_POKEMON + i * 2, (u16)next);
            wr8(tr + TR_DARK_FLAGS, rd8(tr + TR_DARK_FLAGS) & ~(1 << i));
            added++;
        }
        (*teams)++;
    }
    return added;
}

/* SHADOWS (XD): extra Shadow ids are DDPK rows 0x54..0x7F (zero on the disc), filled here from the story's Shadow Pokemon
 * nearest the level (catch rate, gauge, Shadow moves, Hyper pattern, worth: Miror B. takes one that got away), battling
 * with the trainer's own disc row (+4), with the story bit, which every count of the story's reads, once met. series-xd/320's
 * colo_xd_shadow_story leaves an id whose record names no story id (Shadowtrade's +0x43) as it is, so the game reads
 * these rows. The bosses' third goes to the trainers with five or six Pokemon on the disc. */
enum { XD_EXTRA_FIRST = 0x54, XD_EXTRA_MAX = DARK_IDS - XD_EXTRA_FIRST, XD_REC_STORY = 0x43, XD_REC_FROZEN = 0x43, XD_FROZEN_MARK = 0xD2,
       XD_REC_NEAR = 0x41, XD_REC_LEVEL = 0x42,   /* (with 0x43, the record's padding before its walk count at 0x44) */
       XD_REC_FLOOR = 0x16, XD_REC_ESCAPE = 0x20, XD_FLOOR_LISTED = 0xB5,
       XD_REC_GAUGE = 0x24, DD_WORTH = 0, DD_LEVEL = 2, DD_FLAGS = 3, DD_STORY_BIT = 0x80, DD_GAUGE = 8, DD_MOVES = 0x0C, DD_MIROR = 0x15,
       XD_SAVE_POKEMON = 0xC4, XD_CHAMBERS = 9, XD_CHAMBER_SIZE = 0x3D8 };
#define NOW_SAVEDATA_XD 0x804EB6F8u
extern gptr darkPokemonGetDarkPokemon(u32 id);
extern s32 _ZNK11DarkPokemon9getStatusEv(gptr record);
extern u16 _ZNK11DarkPokemon12getPokemonIDEv(gptr record);
extern u16 __real__ZNK11DarkPokemon12getPokemonIDEv(gptr dark);
extern u8 pokemonCheckValid(gptr pokemon);
extern void _ZN11DarkPokemon4initEv(gptr record);
extern void _ZN11DarkPokemon12setDarkPointEf(gptr record, f32 point);
extern void _ZN11DarkPokemon12setPokemonIDEt(gptr record, u16 id);
extern void _ZN11DarkPokemon16setDarkPokemonIDEt(gptr record, u16 id);
extern u16 _ZNK15DeckDarkPokemon16getInitDarkPointEv(gptr deck);

static u16 frozen_story_shadow(u32 id)
{
    if (!rd32(NOW_SAVEDATA_XD) || !savedataGetStatus(0, 0xF) || id < 1 || id > SHADOWS) return 0;
    gptr r = darkPokemonGetDarkPokemon(id);
    if (!r || rd8(r + XD_REC_FROZEN) != XD_FROZEN_MARK || _ZNK11DarkPokemon9getStatusEv(r) < 3) return 0;
    u32 sp = __real__ZNK11DarkPokemon12getPokemonIDEv(r), count = species_count();
    return sp && sp < count && sp < MAX_SPECIES ? (u16)sp : 0;
}

static int story_snagged(u32 id)   /* (as Colosseum's: status 3 is snagged) */
{
    if (!rd32(NOW_SAVEDATA_XD) || !savedataGetStatus(0, 0xF) || id < 1 || id > SHADOWS) return 0;
    gptr r = darkPokemonGetDarkPokemon(id);
    return r && _ZNK11DarkPokemon9getStatusEv(r) >= 3;
}

static u16 snagged_extra_shadow(u32 id)
{
    if (!rd32(NOW_SAVEDATA_XD) || !savedataGetStatus(0, 0xF) || id < XD_EXTRA_FIRST || id >= DARK_IDS) return 0;
    gptr r = darkPokemonGetDarkPokemon(id);
    if (!r || rd8(r + XD_REC_STORY) || _ZNK11DarkPokemon9getStatusEv(r) < 3) return 0;
    u32 sp = __real__ZNK11DarkPokemon12getPokemonIDEv(r), count = species_count();
    return sp && sp < count && sp < MAX_SPECIES ? (u16)sp : 0;
}

static void take_pokemon_if_valid(const Run* run, u8* taken, gptr p, u32 count)
{
    if (!p || pokemonCheckValid(p) != 1 || pokemonBiosGetTamagoFlag(p)) return;
    u32 sp = pokemonBiosGetPokemonDataId(p);
    if (sp && sp < count && sp < MAX_SPECIES) take(run, taken, sp);
}

static void take_save_taken(const Run* run, u8* taken)
{
    if (!rd32(NOW_SAVEDATA_XD)) return;
    u32 count = species_count();
    for (u32 id = 1; id <= SHADOWS; id++) {
        u16 sp = frozen_story_shadow(id);
        if (sp) take(run, taken, sp);
    }
    for (u32 id = XD_EXTRA_FIRST; id < DARK_IDS; id++) {
        u16 sp = snagged_extra_shadow(id);
        if (sp) take(run, taken, sp);
    }
    if (!(run->options & OPT_NO_REPEATS)) return;
    gptr hero = savedataGetStatus(0, 2);
    for (u16 i = 0; hero && i < 6; i++) take_pokemon_if_valid(run, taken, heroBiosGetPokemonPtr(hero, i), count);
    extern s32 colo_xd_pc_box_count(void);
    extern gptr colo_xd_pc_box_pokemon(s32 box, s32 slot);
    for (s32 b = 0; savedataGetStatus(0, 3) && b < colo_xd_pc_box_count(); b++)   /* (every box: host/xd/pcboxes.c) */
        for (s32 i = 0; i < 30; i++) {
            const gptr p = colo_xd_pc_box_pokemon(b, i);
            if (p) take_pokemon_if_valid(run, taken, p, count);
        }
    gptr care = savedataGetStatus(0, 0xB);
    if (care) take_pokemon_if_valid(run, taken, care + 8, count);
    gptr hall = savedataGetStatus(0, 0x15);
    for (u32 k = 0; hall && k < XD_CHAMBERS; k++)
        for (u32 i = 0; i < 5; i++)
            take_pokemon_if_valid(run, taken, hall + XD_CHAMBER_SIZE * k + XD_SAVE_POKEMON * i, count);
}
/* (edit: an addshadow line's; mirror: the same id on the other team of its trainer's snag pair, xd_mirror_extra: only its
 * slot is its own, the rest is the entry before it's) */
static struct { u16 id, trainer, slot, row, was, species; u8 near, level, edit, mirror; } xd_extras[XD_EXTRA_MAX * 2];
static u32 nxd_extras;
/* A story trainer's snag pair (xd_pairs_make): the Hexagon Brothers each have two teams for one battle, one with the
 * Shadow Pokemon the player may have missed earlier and one without it (the game plays that one once it's snagged),
 * the others the same Pokemon at the same levels as separate rows (the team without it may have one more). An extra
 * on one of them only would be lost to a player who meets the other, so it goes on both (xd_mirror_extra): a Shadow
 * id's Pokemon is its DDPK row's, so the two teams battle the same one, as they do the story's own Shadow Seedot.
 * xd_pair[t] the other team (0: none), xd_pair_slot[t][i] the other team's slot for t's slot i (0xFF: none). */
enum { XD_PAIRS = 0x400 };
static u16 xd_pair[XD_PAIRS];
static u8 xd_pair_slot[XD_PAIRS][TEAM];
static int xd_pairs_made;
static u8 xd_extra_placed[DARK_IDS];
extern int colo_story_edits_edited(u32 kind, u32 trainer, u32 slot, u32 row);   /* (host/storyedits.c: a Pokemon the editor set) */   /* each extra on a trainer when the story deck was last in (kept while it's out) */
static Deck* xd_story;
/* Each Story editor added Shadow Pokemon's Shadow moves by its id, as place_xd_edit_shadows made its row: kept
 * when the story deck is let go (the game frees it after each battle), when xd_extras_restore makes a met extra's row
 * again from its story row, so a snagged one keeps the moves the editor gave it (the summary and every battle read them
 * from the row) and not that story row's. `species` is the one it was placed as: another save's id is left alone. */
static struct { u16 species, moves[MOVES]; } xd_edit_rows[DARK_IDS];
static int xd_edit_rows_made;
static u8 shown[DARK_IDS];   /* each Shadow id's summary level as the disc has it (DDPK +2) */

int colo_extra_shadow_reserved(u32 id)
{
    for (u32 i = 0; i < nxd_extras; i++) if (xd_extras[i].id == id) return 1;
    return 0;
}

static int xd_story_row(u32 sid)
{
    return sid >= 1 && sid < XD_EXTRA_FIRST && (rd8(dark_rows + sid * DARK_ROW + DD_FLAGS) & DD_STORY_BIT);
}

/* The story row a met extra's row is made from. Its record's heart gauge was its row's when it was met, and the Shadow
 * Monitor and the summary draw the gauge as the record's share of the row's: a row with a smaller gauge (made from
 * another story row since: the extra on another trainer after a setting or the seed's spread changed, or its trainer's
 * level with PARTY) drew the fifth bar past the gauge's end, off the screen. So the one it was met with (its record
 * keeps it), else `near`, while that row's gauge holds the record's; else the story row with the closest level that
 * does (a save from before this). */
static u32 met_extra_near(gptr r, u32 near, u32 level)
{
    s32 gauge = (s32)rd32(r + XD_REC_GAUGE);
    u32 kept = rd8(r + XD_REC_NEAR);
    if (xd_story_row(kept) && (s32)rd16(dark_rows + kept * DARK_ROW + DD_GAUGE) >= gauge) return kept;
    if (xd_story_row(near) && (s32)rd16(dark_rows + near * DARK_ROW + DD_GAUGE) >= gauge) return near;
    u32 best = 0, gap = 1000;
    for (u32 sid = 1; sid < XD_EXTRA_FIRST; sid++) {
        if (!xd_story_row(sid) || (s32)rd16(dark_rows + sid * DARK_ROW + DD_GAUGE) < gauge) continue;
        u32 l = rd8(dark_rows + sid * DARK_ROW + DD_LEVEL), d = l > level ? l - level : level - l;
        if (d < gap) { gap = d; best = sid; }
    }
    return best ? best : near;
}

/* A met extra's DDPK row where the story deck didn't make it: the story deck isn't loaded (Mt. Battle, a save loaded
 * there) or More Shadow Pokemon is lower or off now. Its row is zero on the disc, so a snagged one showed no heart gauge
 * and only ???? for moves, and had none to use in battle. Made again from the story row its record names
 * (XD_REC_NEAR, as place_xd_extras made it), at its level; it battles with no trainer here, so no deck row and no worth
 * for one not snagged (Miror B. takes only those he can battle with). */
static void xd_extras_restore(void)
{
    if (!dark_rows || !savedataGetStatus(0, 0xF)) return;
    for (u32 id = XD_EXTRA_FIRST; id < DARK_IDS; id++) {
        if (colo_extra_shadow_reserved(id)) continue;
        gptr r = darkPokemonGetDarkPokemon(id);
        if (!r || rd8(r + XD_REC_STORY)) continue;
        s32 status = _ZNK11DarkPokemon9getStatusEv(r);
        u32 near = rd8(r + XD_REC_NEAR);
        if (status < 1 || !xd_story_row(near)) continue;
        near = met_extra_near(r, near, rd8(r + XD_REC_LEVEL));
        u8 want[DARK_ROW];
        memcpy(want, G(dark_rows + near * DARK_ROW), DARK_ROW);
        want[DD_LEVEL] = rd8(r + XD_REC_LEVEL);
        if (xd_edit_rows[id].species && xd_edit_rows[id].species == __real__ZNK11DarkPokemon12getPokemonIDEv(r))
            for (u32 m = 0; m < MOVES; m++) { want[DD_MOVES + m * 2] = (u8)(xd_edit_rows[id].moves[m] >> 8); want[DD_MOVES + m * 2 + 1] = (u8)xd_edit_rows[id].moves[m]; }
        want[DD_FLAGS] |= DD_STORY_BIT;
        memset(want + DD_ROW, 0, 4);
        want[DD_MIROR] = 0;
        /* Miror B. has it (status 2) and can battle with it (it was on a trainer when the story deck was last in, so it is
         * there again when his battle loads the deck): it keeps a worth, as the radar's check counts only those with one
         * (darkpokemonCheckUnderTaker), and the radar goes off as the player walks where the story deck isn't loaded */
        if (status == 2 && xd_extra_placed[id]) { if (!want[DD_WORTH]) want[DD_WORTH] = 1; }
        else if (status < 3) want[DD_WORTH] = 0;
        if (!memcmp(want, G(dark_rows + id * DARK_ROW), DARK_ROW)) continue;
        memcpy(G(dark_rows + id * DARK_ROW), want, DARK_ROW);
        if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: row made again from story %u at level %u (status %d, gauge %u of %u), moves %u %u %u %u%s\n",
                                     id, near, want[DD_LEVEL], (int)status, rd32(r + XD_REC_GAUGE), (u32)want[DD_GAUGE] << 8 | want[DD_GAUGE + 1],
                                     rd16(dark_rows + id * DARK_ROW + DD_MOVES), rd16(dark_rows + id * DARK_ROW + DD_MOVES + 2),
                                     rd16(dark_rows + id * DARK_ROW + DD_MOVES + 4), rd16(dark_rows + id * DARK_ROW + DD_MOVES + 6),
                                     xd_edit_rows[id].species ? " (the Story editor's)" : "");
    }
}

/* Each frame, for the save in use: an extra not met yet has its record as a new save would make it for its species
 * (as Shadowtrade's entry_clear does); one snagged (status 3, or 4 purified) battles as its ordinary row; one this save
 * gave Shadowtrade battles as its ordinary row too */
static void xd_extras_follow(void)
{
    gptr base = savedataGetStatus(0, 0xF);
    xd_extras_restore();
    for (u32 i = 0; base && dark_rows && xd_story && xd_story->trainers && i < nxd_extras; i++) {
        u32 id = xd_extras[i].id;
        gptr r = darkPokemonGetDarkPokemon(id), tr = xd_story->trainers + xd_extras[i].trainer * TRAINER_ROW;
        if (!r) continue;
        int theirs = rd8(r + XD_REC_STORY) != 0, own = !xd_extras[i].mirror;   /* (a mirror's record and row are its entry's) */
        s32 status = _ZNK11DarkPokemon9getStatusEv(r);
        if (own && !theirs && status == 0 && _ZNK11DarkPokemon12getPokemonIDEv(r) != xd_extras[i].species) {
            _ZN11DarkPokemon4initEv(r);
            _ZN11DarkPokemon12setDarkPointEf(r, _ZNK15DeckDarkPokemon16getInitDarkPointEv(dark_rows + id * DARK_ROW));
            _ZN11DarkPokemon12setPokemonIDEt(r, xd_extras[i].species);
            _ZN11DarkPokemon16setDarkPokemonIDEt(r, (u16)id);
        } else if (own && !theirs && status == 0 && rd32(r + XD_REC_GAUGE) != rd16(dark_rows + id * DARK_ROW + DD_GAUGE)) {
            /* not met, its gauge is its row's as that is now (the row is made again at every deck load), so the gauge
             * it is met with is the one its row has then */
            _ZN11DarkPokemon12setDarkPointEf(r, _ZNK15DeckDarkPokemon16getInitDarkPointEv(dark_rows + id * DARK_ROW));
        }
        /* met, its row from a story row whose gauge holds its record's (met_extra_near): the rest of the row as that
         * story row's, its own level, worth, flags, deck row and Miror B. byte kept */
        if (own && !theirs && status >= 1 && xd_extras[i].near) {
            u32 n = met_extra_near(r, xd_extras[i].near, xd_extras[i].level);
            if (n != xd_extras[i].near) {
                gptr dd = dark_rows + id * DARK_ROW;
                u8 row[DARK_ROW];
                memcpy(row, G(dark_rows + n * DARK_ROW), DARK_ROW);
                row[DD_WORTH] = rd8(dd + DD_WORTH);
                row[DD_LEVEL] = rd8(dd + DD_LEVEL);
                row[DD_FLAGS] = rd8(dd + DD_FLAGS);
                memcpy(row + DD_ROW, G(dd + DD_ROW), 4);
                row[DD_MIROR] = rd8(dd + DD_MIROR);
                if (xd_extras[i].edit) memcpy(row + DD_MOVES, G(dd + DD_MOVES), MOVES * 2);   /* (the editor's Shadow moves) */
                memcpy(G(dd), row, DARK_ROW);
                if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: row made from story %u, not %u (gauge %u)\n",
                                             id, n, xd_extras[i].near, rd32(r + XD_REC_GAUGE));
                xd_extras[i].near = (u8)n;
            }
        }
        /* met, the record keeps which story row it was made from, so its row can be made again where the story deck isn't
         * loaded (xd_extras_restore) */
        if (own && !theirs && status >= 1 && xd_extras[i].near &&
            (rd8(r + XD_REC_NEAR) != xd_extras[i].near || rd8(r + XD_REC_LEVEL) != xd_extras[i].level)) {
            wr8(r + XD_REC_NEAR, xd_extras[i].near);
            wr8(r + XD_REC_LEVEL, xd_extras[i].level);
        }
        /* met, it counts among the story's (the story bit every count of the story's reads) */
        gptr dd = dark_rows + id * DARK_ROW;
        u8 flags_now = rd8(dd + DD_FLAGS), story_flags = !theirs && status >= 1 ? flags_now | DD_STORY_BIT : flags_now & ~DD_STORY_BIT;
        if (own && story_flags != flags_now) {
            wr8(dd + DD_FLAGS, story_flags);
            if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: status %d, %s the story's counts\n", id, (int)status, story_flags & DD_STORY_BIT ? "in" : "out of");
        }
        /* A Shadow already in Miror B.'s pool mustn't also appear on his base team. */
        int shadow = !theirs && status < 3 && !(status == 2 && miror_base_team(xd_extras[i].trainer));
        u32 bit = 1u << xd_extras[i].slot, flags = rd8(tr + TR_DARK_FLAGS);
        u16 want = shadow ? (u16)id : xd_extras[i].row;
        if (((flags & bit) != 0) == shadow && rd16(tr + TR_POKEMON + xd_extras[i].slot * 2) == want) continue;
        if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: %s\n", id, shadow ? "a Shadow Pokemon" :
                                     theirs ? "Shadowtrade's in this save: ordinary" : status == 2 ? "in Miror B.'s pool" : "snagged: ordinary now");
        wr8(tr + TR_DARK_FLAGS, (u8)(shadow ? flags | bit : flags & ~bit));
        wr16(tr + TR_POKEMON + xd_extras[i].slot * 2, want);
    }
}

/* An extra met or listed (status 1 or 2: in battle, or the end of the story's list) but not snagged keeps the species
 * its record shows, as one snagged does */
static u16 met_extra_shadow(u32 id)
{
    if (!rd32(NOW_SAVEDATA_XD) || !savedataGetStatus(0, 0xF) || id < XD_EXTRA_FIRST || id >= DARK_IDS) return 0;
    gptr r = darkPokemonGetDarkPokemon(id);
    s32 status = r ? _ZNK11DarkPokemon9getStatusEv(r) : 0;
    if (!r || rd8(r + XD_REC_STORY) || status < 1 || status > 2) return 0;
    u32 sp = __real__ZNK11DarkPokemon12getPokemonIDEv(r), count = species_count();
    return sp && sp < count && sp < MAX_SPECIES ? (u16)sp : 0;
}

/* An extra at status 1: listed (the end of the story's list, floor 0xB5) or met in a battle it didn't leave for Miror B.
 * (_darkPokemonSetUnderTaker sets 2 only for one with a worth) */
static int listed_extra(u32 id)
{
    gptr r = savedataGetStatus(0, 0xF) && id >= XD_EXTRA_FIRST && id < DARK_IDS ? darkPokemonGetDarkPokemon(id) : 0;
    return r && !rd8(r + XD_REC_STORY) && _ZNK11DarkPokemon9getStatusEv(r) == 1;
}

/* Story trainer t has been battled: the game sets its name's "heard" flag as its battle starts
 * (fightTrainerSetNameHearFlag); a trainer whose name has no flag counts as not battled */
static int trainer_battled(u32 t)
{
    extern u16 fightTrainerDB_GetName(u16 trainer);
    extern u16 charNameBiosSearchIndex(u32 name);
    extern u16 charNameBiosGetHearFlag(u16 index);
    extern u8 GSflagTest(u32 flag);
    u16 index = charNameBiosSearchIndex(fightTrainerDB_GetName((u16)t));
    u16 flag = index ? charNameBiosGetHearFlag(index) : 0;
    return flag && GSflagTest(flag);
}

/* The game's own way not to lose a Shadow Pokemon that got away: Miror B. takes it (_darkPokemonSetUnderTaker: status
 * 2, the hero's step count then), and the Miror Radar finds him at the Poke Spots with it (darkpokemonCheckUnderTaker:
 * status 2, not snagged, a worth, a floor not the end of the story's list, 0xB5). An extra at status 1 on trainer t,
 * battled already (XD's story trainers battle once), or listed at the end of the story and never met, is given him the
 * same way, with the floor of t's battle. After Gorigan this also handles an unseen extra (status 0) on a
 * missable team, once xd_extras_follow has initialized its species and gauge. */
static u32 given_to_miror;
static void give_to_miror(u32 id, u32 t)
{
    extern u32 colo_xd_trainer_floor(u32 t);
    extern gptr _ZN4Hero10getHeroPtrEv(void);
    extern u32 _ZNK4Hero11getFootStepEv(gptr hero);
    gptr r = darkPokemonGetDarkPokemon(id), dd = dark_rows + id * DARK_ROW;
    if (!r || rd8(r + XD_REC_STORY)) return;
    s32 status = _ZNK11DarkPokemon9getStatusEv(r);
    if (status != 0 && status != 1) return;
    u32 floor = rd16(r + XD_REC_FLOOR);
    /* His rotating teams don't have their own battles. Use his Cave Poke Spot encounter. */
    if (floor == XD_FLOOR_LISTED || !floor) floor = colo_xd_trainer_floor(miror_base_team(t) ? MIROR_CAVE : t);
    if (!floor || floor == XD_FLOOR_LISTED) return;   /* (the radar wouldn't show him) */
    gptr hero = _ZN4Hero10getHeroPtrEv();
    if (!status) {
        /* A never-seen extra needs the same Shadow Monitor entry as the factory's
         * download (AppScript::cmpDarkPokemon command 0x15), exactly once. */
        extern u8 heroBiosGetMeetDarkPokemonCount(gptr hero);
        extern void heroBiosSetMeetDarkPokemonCount(gptr hero, u8 count);
        extern void _ZN11DarkPokemon14setSnatchIndexEh(gptr dark, u8 index);
        extern void _ZN11DarkPokemon9setUpdateEb(gptr dark, u8 update);
        if (!hero) return;
        u8 count = heroBiosGetMeetDarkPokemonCount(hero);
        heroBiosSetMeetDarkPokemonCount(hero, count + 1);
        _ZN11DarkPokemon14setSnatchIndexEh(r, count);
        _ZN11DarkPokemon9setUpdateEb(r, 1);
    }
    wr16(r + XD_REC_FLOOR, (u16)floor);
    wr32(r + XD_REC_ESCAPE, hero ? _ZNK4Hero11getFootStepEv(hero) : 0);
    wr8(r, (u8)((rd8(r) & 0x1F) | 2 << 5));
    given_to_miror++;
    if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: on trainer %u: Miror B. has it (floor %u, worth %u)\n",
                                 id, t, floor, rd8(dd + DD_WORTH));
}

/* The story deck's extras placed again: none yet, their DDPK rows empty (zero on the disc) */
static void xd_extras_reset(Deck* k)
{
    nxd_extras = 0;
    xd_story = k;
    memset(xd_extra_placed, 0, sizeof xd_extra_placed);
    for (u32 id = XD_EXTRA_FIRST; dark_rows && id < DARK_IDS; id++) memset(G(dark_rows + id * DARK_ROW), 0, DARK_ROW);
}

/* The story deck's snag pairs (xd_pair), from the disc's teams (teams_clean) and rows (k->clean): a trainer with a
 * Shadow Pokemon and one ordinary Pokemon at least, and the next trainer of its name with none whose team has its
 * ordinary ones, in order, each the same species at the same level. Made once for each read of the disc's teams. */
static void xd_pairs_make(Deck* k)
{
    extern u16 fightTrainerDB_GetName(u16 trainer);
    if (xd_pairs_made || !teams_clean || !k->clean) return;
    xd_pairs_made = 1;
    memset(xd_pair, 0, sizeof xd_pair);
    memset(xd_pair_slot, 0xFF, sizeof xd_pair_slot);
    u32 n = teams_clean_n < k->ntrainers ? teams_clean_n : k->ntrainers, disc = k->rows == rows_copy ? rows_copy_disc : k->count, pairs = 0;
    if (n > XD_PAIRS) n = XD_PAIRS;
    #define CLEAN_SLOT(t, i) ((u32)teams_clean[(t) * DTNR_SLOTS + 2 + (i) * 2] << 8 | teams_clean[(t) * DTNR_SLOTS + 3 + (i) * 2])
    #define CLEAN_SPECIES(row) ((u32)k->clean[(row) * DECK_ROW + DK_SPECIES] << 8 | k->clean[(row) * DECK_ROW + DK_SPECIES + 1])
    for (u32 a = 1; a < n; a++) {
        u32 flags = teams_clean[a * DTNR_SLOTS], shadow = 0, ord[TEAM], nord = 0;
        for (u32 i = 0; i < TEAM; i++) {
            u32 v = CLEAN_SLOT(a, i);
            if (!v) break;
            if (flags & 1u << i) shadow = 1;
            else if (v < disc && CLEAN_SPECIES(v)) ord[nord++] = i;
        }
        if (!shadow || !nord || xd_pair[a]) continue;
        u16 name = fightTrainerDB_GetName((u16)a);
        for (u32 tries = 0; tries < 2 && !xd_pair[a]; tries++)
            for (u32 b = tries ? 1 : a + 1; b < n && !xd_pair[a]; b++) {
                if (b == a || xd_pair[b] || teams_clean[b * DTNR_SLOTS] || fightTrainerDB_GetName((u16)b) != name) continue;
                u8 map[TEAM];
                u32 j = 0;
                for (u32 i = 0; i < TEAM; i++) {
                    u32 v = CLEAN_SLOT(b, i), w = j < nord ? CLEAN_SLOT(a, ord[j]) : 0;
                    if (!v) break;
                    if (w && v < disc && CLEAN_SPECIES(v) == CLEAN_SPECIES(w) && k->clean[v * DECK_ROW + DK_LEVEL] == k->clean[w * DECK_ROW + DK_LEVEL])
                        map[j++] = (u8)i;
                }
                if (j != nord) continue;
                xd_pair[a] = (u16)b;
                xd_pair[b] = (u16)a;
                for (j = 0; j < nord; j++) { xd_pair_slot[a][ord[j]] = map[j]; xd_pair_slot[b][map[j]] = (u8)ord[j]; }
                pairs++;
                if (tracing_rows()) colo_log("difficulty: story trainers %u and %u are one battle's two teams (with and without its Shadow Pokemon)\n", a, b);
            }
    }
    #undef CLEAN_SLOT
    #undef CLEAN_SPECIES
    if (difficulty()->shadows || colo_story_edits_shadow_count())
        colo_log("difficulty: story deck: %u trainers have a second team for when their Shadow Pokemon is snagged\n", pairs);
}

/* Trainer t's slot i as an extra can take it: an ordinary Pokemon (a disc row's) the Story editor didn't set (edited: or
 * did: an addshadow line's other team, which the editor gives the same Pokemon) */
static int xd_slot_ordinary(Deck* k, u32 t, u32 i, int edited)
{
    gptr tr = k->trainers + t * TRAINER_ROW;
    u32 slot = rd16(tr + TR_POKEMON + i * 2);
    for (u32 j = 0; j <= i; j++) if (!rd16(tr + TR_POKEMON + j * 2)) return 0;   /* (the team ends at its first empty slot) */
    return !(rd8(tr + TR_DARK_FLAGS) & 1 << i) && slot < (k->rows == rows_copy ? rows_copy_disc : k->count) &&
           rd16(k->rows + slot * DECK_ROW + DK_SPECIES) && (edited || !colo_story_edits_edited(k->kind, t, i, slot));
}

/* Trainer t's slot i's place on the other team of its snag pair: the other trainer (0: t has no pair), its slot in
 * *other_slot (TEAM: the other team has no such Pokemon, or not one an extra can take) */
static u32 xd_pair_place(Deck* k, u32 t, u32 i, u32* other_slot, int edited)
{
    u32 u = t < XD_PAIRS ? xd_pair[t] : 0, j = u ? xd_pair_slot[t][i] : 0xFF;
    *other_slot = u && j < TEAM && u < k->ntrainers && xd_slot_ordinary(k, u, j, edited) ? j : TEAM;
    return u;
}

/* Extra entry e (just placed) on the other team of its trainer's snag pair too, in that team's place for its Pokemon: the
 * same Shadow id, so whichever team the game plays has it (its record and DDPK row are the entry's) */
static void xd_mirror_extra(Deck* k, u32 e)
{
    u32 t = xd_extras[e].trainer, s = xd_extras[e].slot, j, u = xd_pair_place(k, t, s, &j, xd_extras[e].edit);
    if (!u) return;
    if (j == TEAM || nxd_extras >= sizeof xd_extras / sizeof xd_extras[0]) {
        colo_log("%s Shadow id %u: trainer %u's other team (%u) has no place for it: on trainer %u only\n",
                 xd_extras[e].edit ? "story edits: added" : "difficulty: extra", xd_extras[e].id, t, u, t);
        return;
    }
    gptr tr = k->trainers + u * TRAINER_ROW;
    u32 row = rd16(tr + TR_POKEMON + j * 2);
    wr8(tr + TR_DARK_FLAGS, rd8(tr + TR_DARK_FLAGS) | 1 << j);
    wr16(tr + TR_POKEMON + j * 2, xd_extras[e].id);
    xd_extras[nxd_extras] = xd_extras[e];
    xd_extras[nxd_extras].trainer = (u16)u;
    xd_extras[nxd_extras].slot = (u16)j;
    xd_extras[nxd_extras].row = (u16)row;
    xd_extras[nxd_extras].mirror = 1;
    nxd_extras++;
    if (tracing_rows() || xd_extras[e].edit)
        colo_log("%s Shadow id %u: also on trainer %u slot %u (row %u), trainer %u's other team\n",
                 xd_extras[e].edit ? "story edits: added" : "difficulty: extra", xd_extras[e].id, u, j, row, t);
}

/* An id an addshadow line's Shadow Pokemon may have: not Shadowtrade's, not one placed already, and not one this save
 * met as another species (same 1: only one it met as `species`, so a line keeps its id when others change) */
static int xd_edit_id_ok(u32 id, u32 species, int same)
{
    gptr r = savedataGetStatus(0, 0xF) ? darkPokemonGetDarkPokemon(id) : 0;
    if ((r && rd8(r + XD_REC_STORY)) || colo_extra_shadow_reserved(id)) return 0;
    int met = r && _ZNK11DarkPokemon9getStatusEv(r) >= 1, as = met && __real__ZNK11DarkPokemon12getPokemonIDEv(r) == species;
    return same ? as : !met || as;
}

/* The Story editor's added Shadow Pokemon (host/storyedits.c's addshadow lines) in the story deck, extras with the lowest
 * ids, before More Shadow Pokemon's: the trainer's slot as the team and row lines leave it (a row the editor added past
 * the deck's own too: host/storyedits.c serves those), the DDPK row made as place_xd_extra makes one (from the story's
 * Shadow Pokemon nearest the level: catch rate, gauge, Hyper pattern, worth, so Miror B. takes one that got away), at the
 * line's level and with its Shadow moves. */
static u32 place_xd_edit_shadows(Deck* k)
{
    extern gptr colo_story_edits_deck_row(u32 kind, u32 index, u32 count);
    u32 n = colo_story_edits_shadow_count(), placed = 0;
    gptr base = savedataGetStatus(0, 0xF);
    memset(xd_edit_rows, 0, sizeof xd_edit_rows);
    xd_edit_rows_made = 1;
    for (u32 e = 0; e < n; e++) {
        u32 deck, t, s, level;
        u16 moves[MOVES];
        if (!colo_story_edits_shadow_get(e, &deck, &t, &s, &level, moves)) continue;
        if (deck != STORY || !t || t >= k->ntrainers) {
            static u8 said[MAX_DARK];
            if (e < MAX_DARK && !said[e]++) colo_log("story edits: added Shadow Pokemon: deck %u trainer %u slot %u: only the story deck's trainers can have one: left out\n", deck, t, s);
            continue;
        }
        gptr tr = k->trainers + t * TRAINER_ROW;
        u32 v = rd16(tr + TR_POKEMON + s * 2), ends = 0;
        if (rd8(tr + TR_DARK_FLAGS) & 1 << s) { colo_log("story edits: added Shadow Pokemon: trainer %u slot %u is a Shadow Pokemon already (id %u): left as it is\n", t, s, v); continue; }
        for (u32 i = 0; i <= s; i++) ends |= !rd16(tr + TR_POKEMON + i * 2);
        gptr at = ends ? 0 : v < k->count ? k->rows + v * DECK_ROW : colo_story_edits_deck_row(k->kind, v, k->count);
        if (!at || !rd16(at + DK_SPECIES)) { colo_log("story edits: added Shadow Pokemon: trainer %u slot %u has no Pokemon (its team ends before it): left out\n", t, s); continue; }
        if (v < (k->rows == rows_copy ? rows_copy_disc : k->count) && k->clean && !colo_story_edits_row(k->kind, v)) {
            const u8* c = k->clean + v * DECK_ROW;   /* (the disc's Pokemon, which the editor showed, not a run's) */
            memcpy(G(at + DK_SPECIES), c + DK_SPECIES, 2);
            memcpy(G(at + DK_ITEM), c + DK_ITEM, 2);
            memcpy(G(at + DK_MOVES), c + DK_MOVES, 8);
            wr8(at + DK_FLAGS, c[DK_FLAGS]);
        }
        u16 species = rd16(at + DK_SPECIES);
        if (!level) level = rd8(at + DK_LEVEL);
        u32 id = 0;
        for (u32 c = XD_EXTRA_FIRST; c < DARK_IDS && !id; c++) if (xd_edit_id_ok(c, species, 1)) id = c;
        for (u32 c = XD_EXTRA_FIRST; c < DARK_IDS && !id; c++) if (xd_edit_id_ok(c, species, 0)) id = c;
        if (!id || nxd_extras >= sizeof xd_extras / sizeof xd_extras[0]) {
            colo_log("story edits: added Shadow Pokemon: trainer %u slot %u: no extra Shadow id is free (all taken, or this save gave them to Shadowtrade): an ordinary Pokemon\n", t, s);
            continue;
        }
        u32 near = 0, gap = 1000;
        for (u32 sid = 1; sid < XD_EXTRA_FIRST; sid++) {
            u32 srow = rd32(dark_rows + sid * DARK_ROW + DD_ROW);
            if (!srow || srow >= k->count || !(rd8(dark_rows + sid * DARK_ROW + DD_FLAGS) & DD_STORY_BIT)) continue;
            u32 l = rd8(dark_rows + sid * DARK_ROW + DD_LEVEL), d = l > level ? l - level : level - l;
            if (d < gap) { gap = d; near = sid; }
        }
        gptr rec = base ? darkPokemonGetDarkPokemon(id) : 0, dd = dark_rows + id * DARK_ROW;
        if (rec && !rd8(rec + XD_REC_STORY) && _ZNK11DarkPokemon9getStatusEv(rec) >= 1) near = met_extra_near(rec, near, level);
        if (near) memcpy(G(dd), G(dark_rows + near * DARK_ROW), DARK_ROW);
        if (!rd8(dd + DD_WORTH)) wr8(dd + DD_WORTH, 1);
        wr8(dd + DD_LEVEL, (u8)level);
        wr8(dd + DD_FLAGS, rd8(dd + DD_FLAGS) & ~DD_STORY_BIT);   /* (xd_extras_follow sets it once met) */
        wr32(dd + DD_ROW, v);
        wr8(dd + DD_MIROR, 0);
        if (moves[0] || moves[1] || moves[2] || moves[3])
            for (u32 m = 0; m < MOVES; m++) wr16(dd + DD_MOVES + m * 2, moves[m]);
        wr8(tr + TR_DARK_FLAGS, rd8(tr + TR_DARK_FLAGS) | 1 << s);
        wr16(tr + TR_POKEMON + s * 2, (u16)id);
        xd_extras[nxd_extras].id = (u16)id;
        xd_extra_placed[id] = 1;
        xd_extras[nxd_extras].trainer = (u16)t;
        xd_extras[nxd_extras].slot = (u16)s;
        xd_extras[nxd_extras].row = (u16)v;
        xd_extras[nxd_extras].was = species;
        xd_extras[nxd_extras].species = species;
        xd_extras[nxd_extras].near = (u8)near;
        xd_extras[nxd_extras].level = (u8)level;
        xd_extras[nxd_extras].edit = 1;
        xd_extras[nxd_extras].mirror = 0;
        nxd_extras++;
        xd_mirror_extra(k, nxd_extras - 1);
        xd_edit_rows[id].species = species;
        for (u32 m = 0; m < MOVES; m++) xd_edit_rows[id].moves[m] = rd16(dd + DD_MOVES + m * 2);
        placed++;
        colo_log("story edits: added Shadow Pokemon: trainer %u slot %u (row %u): species %u at level %u is Shadow id %u, moves %u %u %u %u, catch rate %u, heart gauge %u (as story %u)\n",
                 t, s, v, species, level, id, rd16(dd + DD_MOVES), rd16(dd + DD_MOVES + 2), rd16(dd + DD_MOVES + 4), rd16(dd + DD_MOVES + 6),
                 rd8(dd + 1), rd16(dd + DD_GAUGE), near);
    }
    return placed;
}

/* Trainer t's highest-level ordinary Pokemon (its slot), never one the Story editor set: the editor showed that one as
 * it is. TEAM for none; `edited` says whether the editor's were all it had. */
static u32 xd_extra_slot(Deck* k, u32 t, int* edited)
{
    gptr tr = k->trainers + t * TRAINER_ROW;
    u32 best = TEAM;
    *edited = 0;
    for (u32 i = 0; i < TEAM; i++) {
        u32 slot = rd16(tr + TR_POKEMON + i * 2);
        if (!slot) break;
        if ((rd8(tr + TR_DARK_FLAGS) & 1 << i) || slot >= (k->rows == rows_copy ? rows_copy_disc : k->count)) continue;   /* (a disc row: Miror B.'s deck has those) */
        if (colo_story_edits_edited(k->kind, t, i, slot)) { *edited = 1; continue; }
        u32 other;
        if (xd_pair_place(k, t, i, &other, 0) && other == TEAM) continue;   /* (one its snag pair's other team can't have too) */
        if (best == TEAM || rd8(k->rows + slot * DECK_ROW + DK_LEVEL) > rd8(k->rows + rd16(tr + TR_POKEMON + best * 2) * DECK_ROW + DK_LEVEL)) best = i;
    }
    if (best != TEAM) *edited = 0;
    return best;
}

/* Extra Shadow id `id` in place of trainer t's highest-level ordinary Pokemon (xd_extra_slot); 0 when it has none left
 * (keep: the species of one met or listed stays its record's) */
static int place_xd_extra(Deck* k, u32 t, u32 id, u8* taken, const u16* shadow_pool, u32 rolls, int keep)
{
    gptr tr = k->trainers + t * TRAINER_ROW;
    int edited;
    u32 best = xd_extra_slot(k, t, &edited);
    if (best == TEAM) return 0;
    u32 row = rd16(tr + TR_POKEMON + best * 2), level = rd8(k->rows + row * DECK_ROW + DK_LEVEL), near = 0, gap = 1000;
    for (u32 sid = 1; sid < XD_EXTRA_FIRST; sid++) {
        u32 srow = rd32(dark_rows + sid * DARK_ROW + DD_ROW);
        if (!srow || srow >= k->count || !(rd8(dark_rows + sid * DARK_ROW + DD_FLAGS) & DD_STORY_BIT)) continue;
        u32 l = rd8(k->rows + srow * DECK_ROW + DK_LEVEL), d = l > level ? l - level : level - l;
        if (d < gap) { gap = d; near = sid; }
    }
    gptr at = k->rows + row * DECK_ROW, dd = dark_rows + id * DARK_ROW;
    gptr rec = savedataGetStatus(0, 0xF) ? darkPokemonGetDarkPokemon(id) : 0;
    if (rec && !rd8(rec + XD_REC_STORY) && _ZNK11DarkPokemon9getStatusEv(rec) >= 1) near = met_extra_near(rec, near, level);
    u16 species = rd16(at + DK_SPECIES);
    const u8* cl = k->clean + row * DECK_ROW;
    u16 orig = (u16)((u32)cl[DK_SPECIES] << 8 | cl[DK_SPECIES + 1]);
    if (!orig) orig = species;
    u16 kept_extra = snagged_extra_shadow(id);
    if (!kept_extra && keep) kept_extra = met_extra_shadow(id);
    if (kept_extra && (rolls || keep)) {
        species = kept_extra;
        take(&applied, taken, species);
        rewrite_deck_row(at, species);
    } else if (rolls) {
        const u8* avoid = taken;
        u8 team_taken[MAX_SPECIES];
        if (applied.options & OPT_NO_REPEATS) {
            memcpy(team_taken, taken, sizeof team_taken);
            u32 flags = rd8(tr + TR_DARK_FLAGS);
            for (u32 i = 0; i < TEAM; i++) {
                if (i == best) continue;
                u32 slot = rd16(tr + TR_POKEMON + i * 2);
                if (!slot) break;
                u32 mrow = (flags & 1 << i) ? (slot < DARK_IDS && dark_rows ? rd32(dark_rows + slot * DARK_ROW + DD_ROW) : 0) : slot;
                if (mrow && mrow < k->count) {
                    u16 mate = rd16(k->rows + mrow * DECK_ROW + DK_SPECIES);
                    if (mate) take(&applied, team_taken, mate);
                }
            }
            avoid = team_taken;
        }
        species = pick(&applied, shadow_pool, rolls, TAG_SHADOW, 0x100 + id, orig, avoid);
        if (avoid != taken && is_taken(&applied, taken, species))
            species = pick(&applied, shadow_pool, rolls, TAG_SHADOW, 0x100 + id, orig, taken);
        take(&applied, taken, species);
        rewrite_deck_row(at, species);
    }
    if (near) memcpy(G(dd), G(dark_rows + near * DARK_ROW), DARK_ROW);   /* (its worth too: Miror B. takes it if it gets away) */
    if (!rd8(dd + DD_WORTH)) wr8(dd + DD_WORTH, 1);   /* (one with none he wouldn't) */
    wr8(dd + DD_LEVEL, (u8)level);
    wr8(dd + DD_FLAGS, rd8(dd + DD_FLAGS) & ~DD_STORY_BIT);   /* (xd_extras_follow sets it once met) */
    wr32(dd + DD_ROW, row);
    wr8(dd + DD_MIROR, 0);
    wr8(tr + TR_DARK_FLAGS, rd8(tr + TR_DARK_FLAGS) | 1 << best);
    wr16(tr + TR_POKEMON + best * 2, (u16)id);
    xd_extras[nxd_extras].id = (u16)id;
    xd_extra_placed[id] = 1;
    xd_extras[nxd_extras].trainer = (u16)t;
    xd_extras[nxd_extras].slot = (u16)best;
    xd_extras[nxd_extras].row = (u16)row;
    xd_extras[nxd_extras].was = orig;
    xd_extras[nxd_extras].species = species;
    xd_extras[nxd_extras].near = (u8)near;
    xd_extras[nxd_extras].level = (u8)level;
    xd_extras[nxd_extras].edit = 0;
    xd_extras[nxd_extras].mirror = 0;
    nxd_extras++;
    if (tracing_rows()) colo_log("difficulty: extra Shadow id %u: trainer %u slot %u row %u, species %u at level %u (as story %u)%s\n",
                                 id, t, best, row, species, level, near, keep ? " (its record's species)" : "");
    xd_mirror_extra(k, nxd_extras - 1);
    return 1;
}

/* The extra Shadow ids (from 0x7F down, not Shadowtrade's) go to story trainers, a share each, a third to those with
 * a full team of their own (bosses). A trainer's share it can't take (no ordinary Pokemon left: Difficulty's added
 * Pokemon don't count, nor those the Story editor set) goes to a trainer with room the save hasn't battled yet (one
 * with a name of its own first), one each round; and an extra the save has met or listed but
 * not snagged is placed even past the count (the count lowered later, or the shares short), so none it shows is left
 * with no trainer. One at status 1 (listed, or met) that ends up on a trainer already battled (a setting changed
 * since: XD's story trainers battle once) is given to Miror B., as one that got away is (give_to_miror); those placed
 * again go to battled trainers first for that, so the trainers still to battle keep their own teams. Otherwise the
 * first pass is as before, so no other extra moves. */
static u32 place_xd_extras(Deck* k)
{
    if (!dark_rows || !k->trainers || !hard.shadows) return 0;
    gptr base = savedataGetStatus(0, 0xF);
    u16 ids[XD_EXTRA_MAX];
    u32 nids = 0;
    for (u32 id = DARK_IDS - 1; id >= XD_EXTRA_FIRST; id--) {
        gptr r = base ? darkPokemonGetDarkPokemon(id) : 0;
        if ((!r || !rd8(r + XD_REC_STORY)) && !colo_extra_shadow_reserved(id)) ids[nids++] = (u16)id;   /* (not the edits') */
    }
    u32 want = hard.shadows < nids ? hard.shadows : nids;
    static u16 cand[0x400];
    u32 ncand = 0, nboss = 0;
    for (int pass = 0; pass < 2; pass++)
        for (u32 t = 1; t < k->ntrainers && t < teams_clean_n && t < 0x400; t++) {
            u32 disc_team = 0, ordinary = 0;
            for (u32 i = 0; i < TEAM; i++) disc_team += (teams_clean[t * DTNR_SLOTS + 2 + i * 2] | teams_clean[t * DTNR_SLOTS + 3 + i * 2]) != 0;
            if ((disc_team >= 5) != (pass == 0)) continue;
            gptr tr = k->trainers + t * TRAINER_ROW;
            for (u32 i = 0; i < TEAM; i++) {
                u32 slot = rd16(tr + TR_POKEMON + i * 2);
                if (!slot) break;
                if (!(rd8(tr + TR_DARK_FLAGS) & 1 << i) && slot < k->count && rd16(k->rows + slot * DECK_ROW + DK_SPECIES)) ordinary = 1;
            }
            if (!ordinary) continue;
            cand[ncand++] = (u16)t;
            if (pass == 0) nboss++;
        }
    static u8 picks[0x400];
    memset(picks, 0, sizeof picks);
    u32 rest = ncand - nboss, to_bosses = !rest ? want : !nboss ? 0 : (want + 2) / 3, left = want - to_bosses;
    for (u32 q = 0; q < to_bosses && nboss; q++) picks[extra_spread(&applied, 0, q, to_bosses, nboss)]++;
    for (u32 q = 0; q < left && rest; q++) picks[nboss + extra_spread(&applied, 1, q, left, rest)]++;
    const u16* shadow_pool = applied.options & OPT_BASE_FORMS ? obtainable : pool;
    u32 rolls = applied.options & OPT_SHADOW ? (applied.options & OPT_BASE_FORMS ? obtainable_n : pool_n) : 0;
    u8 taken[MAX_SPECIES];
    memcpy(taken, shadow_taken, sizeof taken);
    u32 placed = 0, next = 0, on_battled = 0, nedited = 0;
    u16 edited_out[XD_EXTRA_MAX];   /* ids whose trainer has only Pokemon the Story editor set: they wait for the second
                                     * pass, so the trainers after it keep the ids they'd have without the edits */
    given_to_miror = 0;
    for (u32 c = 0; c < ncand && next < want; c++)
        for (u32 p = 0; p < picks[c] && next < want; p++) {
            u32 id = ids[next];
            int stuck = listed_extra(id) && trainer_battled(cand[c]);   /* (where its share is, so no other extra moves) */
            if (!place_xd_extra(k, cand[c], id, taken, shadow_pool, rolls, stuck)) {
                int edited;
                if (xd_extra_slot(k, cand[c], &edited) != TEAM || !edited) break;
                edited_out[nedited++] = (u16)id;
                next++;
                continue;
            }
            if (stuck) { give_to_miror(id, cand[c]); on_battled++; }
            placed++;
            next++;
        }
    /* the second pass: the ids the shares left out, then those past the count the save has met or listed; one met or
     * listed (met_extra_shadow) to a trainer already battled first, to give Miror B., one not met to one not battled */
    u32 short_of = want - placed;
    u16 more[XD_EXTRA_MAX];
    u32 nmore = 0;
    for (u32 i = 0; i < nedited; i++) more[nmore++] = edited_out[i];
    for (u32 i = next; i < nids; i++)
        if (i < want || met_extra_shadow(ids[i])) more[nmore++] = ids[i];
    /* tiers: 0 a trainer not battled whose name is its own, 1 one not battled sharing a name with others (none of them
     * battled: maybe one the story never reaches), 2 battled */
    extern u16 fightTrainerDB_GetName(u16 trainer);
    u32 done = 0, battled = 0;
    static u8 tier[0x400], unplaced[XD_EXTRA_MAX];
    for (u32 c = 0; nmore && c < ncand; c++) {
        tier[c] = trainer_battled(cand[c]) ? 2 : 0;
        battled += tier[c] == 2;
    }
    for (u32 c = 0; nmore && c < ncand; c++)
        for (u32 o = 0; tier[c] == 0 && o < ncand; o++)
            if (o != c && fightTrainerDB_GetName(cand[o]) == fightTrainerDB_GetName(cand[c])) tier[c] = 1;
    for (u32 m = 0; m < nmore; m++) unplaced[m] = 1;
    /* (tier, met): met ones to battled trainers, ones not met to those not battled, then any met left over to those */
    static const u8 order[][2] = { { 2, 1 }, { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
    for (u32 u = 0; u < sizeof order / sizeof order[0]; u++)
        for (int round = 1; done < nmore && round; ) {
            round = 0;
            u32 m = 0;
            for (u32 c = 0; c < ncand && done < nmore; c++) {
                if (tier[c] != order[u][0]) continue;
                while (m < nmore && (!unplaced[m] || order[u][1] != (met_extra_shadow(more[m]) != 0))) m++;
                if (m == nmore) break;
                if (!place_xd_extra(k, cand[c], more[m], taken, shadow_pool, rolls, 1)) continue;
                if (order[u][0] == 2) give_to_miror(more[m], cand[c]);
                unplaced[m++] = 0;
                done++;
                round = 1;
            }
        }
    placed += done;
    /* One the end of the story's list shows (status 1 at floor 0xB5: never met) on a trainer not battled: that trainer may
     * be one the story has left behind (Citadark Isle's Grason, an ambush on the way to Greevil), so
     * Miror B. has it too, as one on a trainer battled does. If that trainer can still be battled, it's there as well. */
    u32 on_unbattled = 0;
    for (u32 i = 0; i < nxd_extras; i++) {
        gptr r = !xd_extras[i].mirror && listed_extra(xd_extras[i].id) ? darkPokemonGetDarkPokemon(xd_extras[i].id) : 0;
        if (!r || rd16(r + XD_REC_FLOOR) != XD_FLOOR_LISTED) continue;
        give_to_miror(xd_extras[i].id, xd_extras[i].trainer);
        on_unbattled++;
    }
    xd_extras_follow();   /* (the story bit of each met: the radar's check reads it) */
    if (on_battled || nmore || on_unbattled) {
        extern u8 GSflagTest(u32 flag);
        extern u8 darkpokemonCheckUnderTaker(void);
        gptr ut = rd32(0x804E87FCu);   /* undertakerdata: flagStart +0x0C, flagDisable +0x20 */
        colo_log("difficulty: extra Shadow Pokemon: %u listed on a trainer already battled, %u of %u the shares left out, %u met or"
                 " listed past the count; %u placed again (%u of %u trainers already battled); %u listed on a trainer not battled;"
                 " %u given to Miror B. (radar %s, %s)\n",
                 on_battled, short_of, want, nmore - short_of, done, battled, ncand, on_unbattled, given_to_miror,
                 !ut ? "?" : GSflagTest(rd32(ut + 0x20)) ? "off" : GSflagTest(rd32(ut + 0x0C)) ? "on" : "not yet",
                 darkpokemonCheckUnderTaker() ? "he has some" : "he has none");
    }
    return placed;
}

/* A deck's rows as the disc has them, then as the run has them. Only the parts a run changes are put back (the
 * game keeps what it rolled for a trainer's Pokemon in its row: deckCreate). */
/* SETS, last: every trainer's Pokemon of a deck but a Shadow Pokemon's row (any Shadow id's, an extra's too). The story
 * deck's are known by the Shadow Pokemon's deck, so without it in nothing there is changed: it is done again when that
 * deck comes in (__wrap_deckRegister). */
static u32 set_deck_rows(Deck* k)
{
    static u8 shadow[0x1000];
    u32 changed = 0, disc = k->rows == rows_copy ? rows_copy_disc : k->count;
    if (!sets_on() || (k->kind == STORY && !dark_rows)) return 0;
    memset(shadow, 0, sizeof shadow);
    for (u32 id = 1; k->kind == STORY && id < DARK_IDS; id++) {
        u32 row = rd32(dark_rows + id * DARK_ROW + DD_ROW);
        if (row && row < k->count && row < 0x1000) shadow[row] = 1;
    }
    for (u32 row = 0; row < k->count && row < 0x1000; row++) {
        gptr at = k->rows + row * DECK_ROW;
        u32 species = rd16(at + DK_SPECIES);
        u16 moves[MOVES];
        if (!species || shadow[row] || (row < disc && colo_story_edits_row(k->kind, row)) || !set_moves(species, rd8(at + DK_LEVEL), moves, 0)) continue;   /* (XD keeps every move; the editor's rows are its) */
        for (u32 i = 0; i < MOVES; i++) wr16(at + DK_MOVES + i * 2, moves[i]);
        wr16(at + DK_ITEM, item_for(rd16(at + DK_ITEM), (u16)species, moves));
        if (tracing_rows()) colo_log("difficulty: deck %u row %u: species %u at level %u knows %u %u %u %u\n", k->kind, row, species,
                                     rd8(at + DK_LEVEL), moves[0], moves[1], moves[2], moves[3]);
        changed++;
    }
    if (changed) colo_log("difficulty: Showdown sets for %u trainers' Pokemon of deck %u\n", changed, k->kind);
    return changed;
}

static void apply_deck_run(Deck* k);
static u32 deck_raised, deck_evolved, deck_added, deck_teams;   /* (apply_deck_run's, for the log) */
extern void colo_story_edits_deck(u32 kind, gptr rows, u32 count, u32 disc, gptr trainers, u32 ntrainers);
/* The Story editor's "Your run" (story_teams_begin): a deck as applied, FILE-deckKIND for the story's, Mt. Battle's and the
 * Orre Colosseum's: every trainer's six slots (DTNR: the Shadow flags, then DPKM rows or Shadow ids), the rows that differ
 * from the disc's (Difficulty's added ones past the disc's are blank there), the rows past the deck's own the Story editor
 * adds to teams, and in the story's the Shadow Pokemon's DDPK rows */
extern gptr colo_story_edits_deck_row(u32 kind, u32 index, u32 count);
static void write_story_teams_deck(const Deck* k)
{
    if (k->kind != STORY && k->kind != HUNDRED && k->kind != COLOSSEUM) return;
    char suffix[16], deck[16], name[1100];
    snprintf(suffix, sizeof suffix, "-deck%u", k->kind);
    if (!applied.options && !difficulty_on() && !sets_on()) { story_teams_none(suffix); return; }
    FILE* f = story_teams_begin(suffix, name, sizeof name);
    if (!f) return;
    snprintf(deck, sizeof deck, " deck %u", k->kind);
    story_teams_header(f, &applied, deck);
    fprintf(f, "count %u\n", k->count);
    u32 n = 0;
    for (u32 t = 0; k->trainers && t < k->ntrainers; t++) {
        gptr tr = k->trainers + t * TRAINER_ROW;
        fprintf(f, "dtnr %u %u", t, rd8(tr + TR_DARK_FLAGS));
        for (u32 i = 0; i < TEAM; i++) fprintf(f, " %u", rd16(tr + TR_POKEMON + i * 2));
        fputc('\n', f);
    }
    for (u32 row = 0; row < k->count; row++) {
        gptr at = k->rows + row * DECK_ROW;
        if (!memcmp(G(at), k->clean + row * DECK_ROW, DECK_ROW)) continue;
        fprintf(f, "row %u ", row);
        story_teams_hex(f, at, DECK_ROW);
        fputc('\n', f);
        n++;
    }
    for (u32 t = 0; k->trainers && t < k->ntrainers; t++)
        for (u32 i = 0; i < TEAM; i++) {
            gptr tr = k->trainers + t * TRAINER_ROW;
            u32 slot = rd16(tr + TR_POKEMON + i * 2);
            gptr at = slot >= k->count && !(rd8(tr + TR_DARK_FLAGS) & 1 << i) ? colo_story_edits_deck_row(k->kind, slot, k->count) : 0;
            if (!at) continue;
            fprintf(f, "row %u ", slot);
            story_teams_hex(f, at, DECK_ROW);
            fputc('\n', f);
        }
    for (u32 id = 1; k->kind == STORY && dark_rows && id < DARK_IDS; id++) {
        if (!rd32(dark_rows + id * DARK_ROW + DD_ROW)) continue;
        fprintf(f, "ddpk %u ", id);
        story_teams_hex(f, dark_rows + id * DARK_ROW, DARK_ROW);
        fputc('\n', f);
    }
    story_teams_end(f, name);
    /* the launcher looks for this line's start in the game, to know it writes the files */
    static u32 said[MAX_DECKS] = {0};
    u32 slot = k->kind == STORY ? 0 : k->kind == HUNDRED ? 1 : 2;
    if (said[slot] != n + 1) { said[slot] = n + 1; colo_log("story teams: deck %u: %u trainers' Pokemon differ from the disc for the Story editor\n", k->kind, n); }
}

/* The run's choices and Difficulty's levels, teams and evolutions; then the Story editor's rows and teams
 * (host/storyedits.c: an edit wins over a run's choice); then in the story deck the editor's added Shadow Pokemon and More
 * Shadow Pokemon's extras (never on a Pokemon the editor set); then Showdown sets, which leave the editor's rows as
 * they are */
static void apply_deck(Deck* k)
{
    apply_deck_run(k);
    colo_story_edits_deck(k->kind, k->rows, k->count, k->rows == rows_copy ? rows_copy_disc : k->count, k->trainers, k->ntrainers);   /* (past Difficulty's TEAM rows) */
    u32 edits = 0, extra = 0;
    if (k->kind == STORY) {
        xd_extras_reset(k);
        if (dark_rows && k->trainers) {
            xd_pairs_make(k);
            edits = place_xd_edit_shadows(k);
            extra = place_xd_extras(k);
            xd_extras_follow();
        }
    }
    set_deck_rows(k);
    write_story_teams_deck(k);
    if (edits) colo_log("story edits: story deck: %u added Shadow Pokemon\n", edits);
    if (k->kind != STORY && deck_evolved) colo_log("difficulty: deck %u: %u trainers' Pokemon evolved\n", k->kind, deck_evolved);
    if (k->kind == STORY && difficulty_on())
        colo_log("difficulty: story deck: %u trainers' Pokemon raised in level, %u evolved, %u added to %u teams, %u more Shadow Pokemon\n",
                 deck_raised, deck_evolved, deck_added, deck_teams, extra);
}
static void apply_deck_run(Deck* k)
{
    static u16 dark_of[0x1000];
    memset(dark_of, 0, sizeof dark_of);
    for (u32 row = 0; row < k->count; row++) {
        gptr at = k->rows + row * DECK_ROW;
        const u8* c = k->clean + row * DECK_ROW;
        memcpy(G(at + DK_SPECIES), c + DK_SPECIES, 2);
        wr8(at + DK_LEVEL, c[DK_LEVEL]);
        memcpy(G(at + DK_ITEM), c + DK_ITEM, 2);
        memcpy(G(at + DK_MOVES), c + DK_MOVES, 8);
        wr8(at + DK_FLAGS, c[DK_FLAGS]);
    }
    int hard_story = k->kind == STORY && difficulty_on();
    int hard_evolve = difficulty()->evolve != 0;   /* EVOLVE: Mt. Battle's and the Orre Colosseum's trainers too, not only the story's */
    if (k->kind == STORY && teams_clean && k->trainers)   /* the trainers' slots as the disc has them */
        for (u32 t = 0; t < k->ntrainers && t < teams_clean_n; t++) {
            wr8(k->trainers + t * TRAINER_ROW + TR_DARK_FLAGS, teams_clean[t * DTNR_SLOTS]);
            memcpy(G(k->trainers + t * TRAINER_ROW + TR_POKEMON), teams_clean + t * DTNR_SLOTS + 2, 12);
        }
    deck_raised = deck_evolved = deck_added = deck_teams = 0;
    if (!applied.options && !hard_story && !hard_evolve) return;   /* (SETS alone changes moves alone: apply_deck) */
    if (k->kind == STORY && dark_rows)
        for (u32 id = XD_EXTRA_FIRST - 1; id >= 1; id--) {   /* (the lowest id of a row's, as each is met) */
            u32 row = rd32(dark_rows + id * DARK_ROW + DD_ROW);
            if (row && row < k->count && row < 0x1000) dark_of[row] = (u16)id;
        }
    u32 shadows = 0, trainers = 0, raised = 0, evolved_rows = 0;
    for (u32 row = 0; hard_story && hard.levels && !hard.party && row < k->count; row++) {   /* LEVELS, before the run chooses */
        gptr at = k->rows + row * DECK_ROW;
        u32 was = rd8(at + DK_LEVEL), now = scaled_level(was);
        if (rd16(at + DK_SPECIES) && now != was) { wr8(at + DK_LEVEL, (u8)now); raised++; }
    }
    if (hard_story && hard.levels && hard.party && k->trainers) {   /* PARTY: each team to your strongest Pokemon's level */
        static u8 want[0x1000];
        memset(want, 0, sizeof want);
        u32 target = party_target();
        for (u32 t = 1; target && t < k->ntrainers; t++) {
            gptr tr = k->trainers + t * TRAINER_ROW;
            u32 rowsof[TEAM], n = 0, top = 0;
            for (u32 i = 0; i < TEAM; i++) {
                u32 slot = rd16(tr + TR_POKEMON + i * 2), row = slot;
                if (!slot) break;
                if (rd8(tr + TR_DARK_FLAGS) & 1 << i) row = slot < DARK_IDS && dark_rows ? rd32(dark_rows + slot * DARK_ROW + DD_ROW) : 0;
                if (!row || row >= k->count || row >= 0x1000 || !rd16(k->rows + row * DECK_ROW + DK_SPECIES)) continue;
                rowsof[n++] = row;
                if (k->clean[row * DECK_ROW + DK_LEVEL] > top) top = k->clean[row * DECK_ROW + DK_LEVEL];
            }
            for (u32 i = 0; i < n; i++) {
                u32 now = to_target(k->clean[rowsof[i] * DECK_ROW + DK_LEVEL], top, target);
                if (now > want[rowsof[i]]) want[rowsof[i]] = (u8)now;   /* (a Shadow Pokemon's row is in up to three teams) */
            }
        }
        for (u32 row = 0; row < k->count && row < 0x1000; row++)
            if (want[row] && want[row] != rd8(k->rows + row * DECK_ROW + DK_LEVEL)) { wr8(k->rows + row * DECK_ROW + DK_LEVEL, want[row]); raised++; }
        for (u32 id = 1; dark_rows && id < XD_EXTRA_FIRST; id++) {   /* the summary's level moves with its row */
            u32 row = rd32(dark_rows + id * DARK_ROW + DD_ROW);
            if (!row || row >= k->count) continue;
            u32 l = shown[id] + rd8(k->rows + row * DECK_ROW + DK_LEVEL) - k->clean[row * DECK_ROW + DK_LEVEL];
            wr8(dark_rows + id * DARK_ROW + DD_LEVEL, (u8)(l > 100 ? 100 : l));
        }
    }
    for (u32 row = 0; applied.options && row < k->count && row < 0x1000; row++) {
        gptr at = k->rows + row * DECK_ROW;
        u32 species = rd16(at + DK_SPECIES), id = dark_of[row];
        if (!species || !id) continue;
        /* a Shadow Pokemon's row is its Shadow id's, never a trainer's */
        if (id < MAX_DARK && shadow_now[id]) { rewrite_deck_row(at, shadow_now[id]); shadows++; }
    }
    if (applied.options & OPT_TRAINERS) trainers = choose_deck_trainers(k, dark_of);
    u32 teams = 0, added = hard_story ? fill_deck_teams(k, dark_of, &teams) : 0;
    for (u32 row = 0; hard_evolve && row < k->count && row < 0x1000; row++) {   /* EVOLVE, after */
        gptr at = k->rows + row * DECK_ROW;
        u32 species = rd16(at + DK_SPECIES), now;
        if (!species || dark_of[row] || (now = evolved(species, rd8(at + DK_LEVEL), row)) == species) continue;
        if (tracing_rows()) colo_log("difficulty: deck row %u: %u evolves into %u at level %u\n", row, species, now, rd8(at + DK_LEVEL));
        rewrite_deck_row(at, (u16)now);
        evolved_rows++;
    }
    deck_raised = raised; deck_evolved = evolved_rows; deck_added = added; deck_teams = teams;
    if (tracing()) colo_log("randomizer: deck %u (%08X): %u rows, %u Shadow Pokemon and %u trainers' Pokemon changed\n",
                            k->kind, k->id, k->count, shadows, trainers);
}

static void write_log_xd(void)
{
    const char* path = getenv("COLO_RANDOMIZER_LOG");
    if (!path || !applied.options) return;
    FILE* f = fopen(path, "w");
    if (!f) return;
    const Run* run = &applied;
    fprintf(f, "seed %08X options %u generations %u\n", run->seed, run->options, run->generations);
    if (run->options & OPT_STARTERS) fprintf(f, "starter %u %u\n", logged_as(FIRST_STARTER), logged_as(starter_species(run, 0, FIRST_STARTER)));
    if (run->options & OPT_GIFTS)
        for (u32 g = GIFT_FIRST; g <= GIFT_LAST; g++) fprintf(f, "gift %u %u\n", logged_as(GIFTS[g]), logged_as(gift_species(run, g, GIFTS[g])));
    for (u32 id = 1; id <= SHADOWS; id++)
        if (shadow_now[id]) fprintf(f, "shadow %u %u %u%s\n", id, logged_as(shadow_was[id]), logged_as(shadow_now[id]), story_snagged(id) ? " snagged" : "");
    for (u32 i = 0; i < nxd_extras; i++)
        if (!xd_extras[i].edit && !xd_extras[i].mirror) fprintf(f, "extra %u %u %u%s\n", xd_extras[i].id, logged_as(xd_extras[i].was), logged_as(xd_extras[i].species), snagged_extra_shadow(xd_extras[i].id) ? " snagged" : "");
    /* the rows of the decks loaded now, numbered by deck (its kind times 4096, and the row) */
    for (u32 d = 0; d < MAX_DECKS; d++) {
        const Deck* k = &decks[d];
        for (u32 row = 0; k->rows && row < k->count && row < 0x1000; row++) {
            const u8* c = k->clean + row * DECK_ROW;
            gptr at = k->rows + row * DECK_ROW;
            u32 before = (u32)c[DK_SPECIES] << 8 | c[DK_SPECIES + 1];
            if (!before) continue;
            fprintf(f, "row %u %u %u %u %u %u %u %u %u %u\n", k->kind << 12 | row, c[DK_LEVEL], logged_as(before), logged_as(rd16(at + DK_SPECIES)),
                    rd16(at + DK_MOVES), rd16(at + DK_MOVES + 2), rd16(at + DK_MOVES + 4), rd16(at + DK_MOVES + 6),
                    (u32)c[DK_ITEM] << 8 | c[DK_ITEM + 1], rd16(at + DK_ITEM));
        }
    }
    /* with no repeats, each trainer's team: its Pokemon's rows, numbered as above (a Shadow Pokemon's, the story's row
     * DDPK gives it); the launcher's spoilers leave these lines out, as they do rows */
    for (u32 d = 0; (run->options & OPT_NO_REPEATS) && d < MAX_DECKS; d++) {
        const Deck* k = &decks[d];
        for (u32 t = 0; k->rows && k->trainers && t < k->ntrainers; t++) {
            gptr tr = k->trainers + t * TRAINER_ROW;
            u32 flags = rd8(tr + TR_DARK_FLAGS), n = 0, members[TEAM];
            for (u32 i = 0; i < TEAM; i++) {
                u32 m = rd16(tr + TR_POKEMON + i * 2), kind = k->kind;
                if (flags & 1 << i) {
                    m = m < DARK_IDS && dark_rows ? rd32(dark_rows + m * DARK_ROW + DD_ROW) : 0;
                    kind = STORY;
                }
                if (m && m < 0x1000) members[n++] = kind << 12 | m;
            }
            if (!n) continue;
            fprintf(f, "team %u", k->kind << 12 | t);
            for (u32 i = 0; i < n; i++) fprintf(f, " %u", members[i]);
            fprintf(f, "\n");
        }
    }
    fclose(f);
}

/* The stamp of the save in use (its reserve 1), or 0 */
static int current_run(Run* run) { return species_count() && read_stamp_at(savedataGetStatus(0, RESERVE1), run); }

/* Test aid: COLO_RANDOMIZER_STAMP=1 stamps the save in use with COLO_RANDOMIZER, once the player can first move
 * (host/xd/warp.c), when it has no run: a run on a save made without one (CARD=fixtures/lab-save), for a battle. */
void colo_randomizer_test_stamp(void)
{
    Run run;
    gptr at = savedataGetStatus(0, RESERVE1);
    if (!getenv("COLO_RANDOMIZER_STAMP") || !at || read_stamp_at(at, &run)) return;
    write_stamp_at(at);
    colo_log("randomizer: test stamp written into the save in use\n");
}

/* Once a story Shadow Pokemon is snagged in a randomized run, record the run's species in its save record and mark it
 * frozen (XD_FROZEN_MARK on XD_REC_FROZEN, never accessed by the game and used by Shadowtrade only on ids >= 0x54):
 * updating or removing the save's randomizer settings later then keeps what the player actually snagged in the Shadow
 * Monitor. */
static void freeze_xd_snagged_shadows(void)
{
    gptr base = savedataGetStatus(0, 0xF);
    if (!base || !(applied.options & OPT_SHADOW)) return;
    for (u32 id = 1; id <= SHADOWS; id++) {
        if (!shadow_now[id]) continue;
        gptr r = darkPokemonGetDarkPokemon(id);
        if (!r || rd8(r + XD_REC_FROZEN) == XD_FROZEN_MARK) continue;
        if (_ZNK11DarkPokemon9getStatusEv(r) < 3) continue;
        if (__real__ZNK11DarkPokemon12getPokemonIDEv(r) == shadow_was[id])
            _ZN11DarkPokemon12setPokemonIDEt(r, shadow_now[id]);
        wr8(r + XD_REC_FROZEN, XD_FROZEN_MARK);
    }
}

/* Each frame, on the game's thread (host/xd/presence.c, after host/xd/packs.c has its rows in): the decks follow the
 * save in use. */
void colo_randomizer_sync(void)
{
    Run run = {0};
    gptr at = savedataGetStatus(0, RESERVE1);
    if (!at || !species_count()) return;
    xd_extras_follow();
    if (party_moved())   /* PARTY: the story deck follows your strongest Pokemon */
        for (u32 d = 0; d < MAX_DECKS; d++) if (decks[d].rows && decks[d].kind == STORY) apply_deck(&decks[d]);
    if (!read_stamp_at(at, &run)) memset(&run, 0, sizeof run);
    if (same_run(&run, &applied)) {
        freeze_xd_snagged_shadows();
        return;
    }
    applied = run;
    if (run.options) {
        obtainable_n = run.options & OPT_BASE_FORMS ? make_obtainable_pool(&run, obtainable) : 0;
        pool_n = make_pool(&run, pool);
        choose_shadows(&run);
        colo_log("randomizer: seed %08X, options %u, generations %u: %u species\n", run.seed, run.options, run.generations, pool_n);
        /* the launcher looks for these lines' starts in the game, to know a run can have these options */
        if (run.options & OPT_NO_REPEATS) colo_log("randomizer: no repeated families: starters and Shadow Pokemon%s\n",
                                                   run.options & OPT_TRAINERS ? ", and each team" : "");
        if ((run.options & OPT_NO_REPEATS) && !(run.options & OPT_STARTERS) && run.chosen[0])
            colo_log("randomizer: no repeats: the starter chosen, %u, keeps its family from the Shadow Pokemon\n", run.chosen[0]);
        if (run.options & OPT_BASE_FORMS)
            colo_log("randomizer: base forms only: %u of %u species for the starters and Shadow Pokemon\n", obtainable_n, pool_n);
        if ((run.options & OPT_SIMILAR) && (run.options & OPT_SPREAD))
            log_band(&run);
        if (run.generations & (8 | 16 | 32 | 64)) {
            /* the launcher looks for these lines' starts in the game, to know a run can have later generations */
            u32 later = 0;
            for (u32 i = 0; i < pool_n; i++) later += generation_species(pool[i]);
            colo_log("randomizer: later generations' Pokemon: %u%s\n", later, later ? "" : " (none loaded: the run chooses from the rest)");
            if (run.generations & (16 | 32)) colo_log("randomizer: gen 5 and 6\n");
            if (run.generations & 64) colo_log("randomizer: gen 7\n");
        }
        if (run.options & OPT_PACKS) {
            /* the launcher looks for this line's start in the game, to know a run can have packs' Pokemon */
            u32 packs = 0;
            for (u32 i = 0; i < pool_n; i++) packs += pack_species(pool[i]);
            colo_log("randomizer: packs' Pokemon: %u%s\n", packs, packs ? "" : " (none loaded: the run chooses from the rest)");
        }
    } else {
        const char* path = getenv("COLO_RANDOMIZER_LOG");
        if (path) remove(path);
        memset(shadow_taken, 0, sizeof shadow_taken);
        memset(shadow_now, 0, sizeof shadow_now);
        colo_log("randomizer: off\n");
    }
    for (u32 d = 0; d < MAX_DECKS; d++) if (decks[d].rows) apply_deck(&decks[d]);
    freeze_xd_snagged_shadows();
    write_log_xd();
}

/* A deck read from the disc: its DPKM rows as they are now are the disc's */
extern void __real_deckRegister(u32 group, u32 id);
void __wrap_deckRegister(u32 group, u32 id)
{
    __real_deckRegister(group, id);
    u32 kind = deck_kind(id), count = 0;
    /* (host/storyedits.c: which deck's rows getDeckPokemonObj reads now; DDPK's deck has none) */
    if (kind != DARK) { extern void colo_story_edits_registered(u32 kind); colo_story_edits_registered(kind); }
    if (!kind) return;
    gptr data = GSresGetResource(group, id);
    if (kind == DARK) {
        dark_rows = deck_chunk(data, 0x4444504B /* DDPK */, &count);
        if (count < DARK_IDS) dark_rows = 0;
        /* LEVELS: the level a Shadow Pokemon's summary shows (DDPK's +2), as its story row's is raised */
        static gptr seen;
        if (dark_rows && dark_rows != seen) { seen = dark_rows; for (u32 id = 0; id < DARK_IDS; id++) shown[id] = rd8(dark_rows + id * DARK_ROW + 2); }
        if (dark_rows && difficulty_on() && !hard.party) for (u32 id = 1; id < DARK_IDS; id++) wr8(dark_rows + id * DARK_ROW + 2, (u8)scaled_level(shown[id]));
        { extern void colo_story_edits_dark(gptr rows, u32 count); colo_story_edits_dark(dark_rows, count); }
        for (u32 d = 0; d < MAX_DECKS; d++) if (decks[d].rows && decks[d].kind == STORY) { apply_deck(&decks[d]); write_log_xd(); }
        return;
    }
    gptr rows = deck_chunk(data, 0x44504B4D /* DPKM */, &count);
    if (!rows || !count) return;
    if (kind == STORY && rows_copy && rows_copy_disc == count) { rows = rows_copy; count += EXTRA_ROWS; }   /* (Difficulty's TEAM) */
    Deck* k = NULL;
    for (u32 d = 0; d < MAX_DECKS && !k; d++) if (decks[d].rows && decks[d].kind == kind) k = &decks[d];   /* (only one of each) */
    for (u32 d = 0; d < MAX_DECKS && !k; d++) if (!decks[d].rows) k = &decks[d];
    if (!k) return;
    free(k->clean);
    k->clean = malloc(count * DECK_ROW);
    if (!k->clean) { memset(k, 0, sizeof *k); return; }
    memcpy(k->clean, G(rows), count * DECK_ROW);
    k->id = id; k->kind = kind; k->count = count; k->rows = rows;
    k->trainers = deck_chunk(data, 0x44544E52 /* DTNR */, &k->ntrainers);
    if (!k->trainers) k->ntrainers = 0;
    static gptr teams_seen;   /* (read once for where the deck is: read again there, it is the disc's, or still ours) */
    if (kind == STORY && k->trainers && k->trainers != teams_seen) {   /* the trainers' slots as the disc has them (TEAM) */
        teams_seen = k->trainers;
        xd_pairs_made = 0;
        free(teams_clean);
        teams_clean = malloc(k->ntrainers * DTNR_SLOTS);
        teams_clean_n = teams_clean ? k->ntrainers : 0;
        for (u32 t = 0; t < teams_clean_n; t++) {
            teams_clean[t * DTNR_SLOTS] = rd8(k->trainers + t * TRAINER_ROW + TR_DARK_FLAGS);
            teams_clean[t * DTNR_SLOTS + 1] = 0;
            memcpy(teams_clean + t * DTNR_SLOTS + 2, G(k->trainers + t * TRAINER_ROW + TR_POKEMON), 12);
        }
    }
    apply_deck(k);
    if (applied.options) write_log_xd();
    if (kind == STORY) { extern void colo_xd_snaglist_deck_in(void); colo_xd_snaglist_deck_in(); }   /* (host/snaglist.c) */
}

/* host/xd/warp.c, each field frame (heroMoveMain, on a game thread): the Story editor's "Your run" files for the save in
 * use, once its run or Difficulty is applied (and again when that changes): the game reads a deck only for a battle, so
 * each deck it hasn't now is read here, as a battle reads it (fightReadResourceID, which waits: as host/snaglist.c reads
 * the story's), its run applied and written (write_story_teams_deck, from deckRegister), and let go again. The Shadow
 * Pokemon's deck first, for the story's. Not while a Battle CD's deck is in (the story's isn't read then either). */
extern u8 fightReadResourceID(s32 fsys, s32 id);
extern void fightFreeResourceID(s32 fsys, s32 id);
extern s32 pokecoloGetCountryCode(void);
enum { DECK_FSYS = 0x842, DARK_RES = 0x184D3400, STORY_RES = 0x18503400, HUNDRED_RES = 0x184E3400, COLOSSEUM_RES = 0x184C3400 };
void colo_xd_story_teams_field(void)
{
    static Run written_for;
    static int written, frames, written_hard;
    if (!getenv("COLO_STORY_TEAMS") || !*getenv("COLO_STORY_TEAMS")) return;
    int hard = difficulty_on() || sets_on();
    if (!applied.options && !hard) return;
    if (written && same_run(&applied, &written_for) && written_hard == hard) return;
    if (++frames < 30) return;   /* (the run follows the save a few frames after it's loaded) */
    if (GSresGetResource(DECK_FSYS, pokecoloGetCountryCode() == 2 ? 0x22583400u : 0x18513400u)) return;
    written = 1; written_for = applied; written_hard = hard; frames = 0;
    int dark_read = !dark_rows && fightReadResourceID(DECK_FSYS, DARK_RES) != 0;
    static const u32 kinds[3] = { STORY, HUNDRED, COLOSSEUM }, res[3] = { STORY_RES, HUNDRED_RES, COLOSSEUM_RES };
    for (u32 i = 0; i < 3; i++) {
        Deck* k = NULL;
        for (u32 d = 0; d < MAX_DECKS && !k; d++) if (decks[d].rows && decks[d].kind == kinds[i]) k = &decks[d];
        if (k) { write_story_teams_deck(k); continue; }   /* (in already: as applied) */
        if (fightReadResourceID(DECK_FSYS, (s32)res[i])) fightFreeResourceID(DECK_FSYS, (s32)res[i]);
        else colo_log("story teams: deck %u wasn't read\n", kinds[i]);
    }
    if (dark_read) fightFreeResourceID(DECK_FSYS, DARK_RES);
}

/* These story teams can be skipped entirely: Miror B.'s rotating teams, Aferd's
 * earlier teams, the Hexagon Brothers' alternate teams at the lab and in Phenac,
 * and the scripted battles with Zook (Ardos and Biden). Leave later rematches alone. */
static int xd_missable_team(u32 t)
{
    return miror_base_team(t) || t == 8 || t == 69 || t == 70 || t == 146 ||
           (t >= 33 && t <= 44) || (t >= 112 && t <= 123) || t == 10 || t == 148;
}

/* D5_factory_hat sets story progress to 0x35C on beating Gorigan. Its download
 * walks a count of story Shadows, so unseen extras (sparse ids from 127 down)
 * can be outside the list. Read the deck once then, including on an older save,
 * so the radar works even before the next battle. */
static int miror_checked;

/* host/xd/warp.c, each field frame (heroMoveMain, on a game thread): a save loaded with a Story editor added Shadow
 * Pokemon met already, before any battle has read the story deck: its row would be made from its story row's
 * (xd_extras_restore), with that row's Shadow moves, until then. So the story deck is read here once, as a battle reads
 * it (as host/snaglist.c does), which places the added ones (xd_edit_rows), and let go again. */
void colo_xd_extra_shadows_field(void)
{
    extern u32 GSflagGet(u32 flag);
    int edits = !xd_edit_rows_made && colo_story_edits_shadow_count();
    int recover = !miror_checked && difficulty()->shadows;
    if ((!edits && !recover) || !rd32(NOW_SAVEDATA_XD) || !savedataGetStatus(0, 0xF)) return;
    recover = recover && GSflagGet(0x3C4) >= 0x35C;
    if (recover) {
        Run run = {0};
        if (!current_run(&run)) memset(&run, 0, sizeof run);
        if (!same_run(&run, &applied)) return;   /* let colo_randomizer_sync apply this save first */
    }
    int met = 0;
    for (u32 id = XD_EXTRA_FIRST; edits && id < DARK_IDS && !met; id++) {
        gptr r = darkPokemonGetDarkPokemon(id);
        met = r && !rd8(r + XD_REC_STORY) && _ZNK11DarkPokemon9getStatusEv(r) >= 1;
    }
    if (!met && !recover) return;
    if (GSresGetResource(DECK_FSYS, pokecoloGetCountryCode() == 2 ? 0x22583400u : 0x18513400u)) return;   /* Battle CD */
    int dark_read = !dark_rows && fightReadResourceID(DECK_FSYS, DARK_RES) != 0;
    int read = !xd_story && fightReadResourceID(DECK_FSYS, STORY_RES) != 0;
    if (met) colo_log("story edits: added Shadow Pokemon: the story deck read in the field for their Shadow moves (%s)\n", xd_edit_rows_made ? "placed" : "not read");
    if (recover && dark_rows && xd_story && xd_story->trainers) {
        miror_checked = 1;
        u32 before = given_to_miror;
        for (u32 i = 0; i < nxd_extras; i++)
            if (!xd_extras[i].edit && !xd_extras[i].mirror && xd_missable_team(xd_extras[i].trainer))
                give_to_miror(xd_extras[i].id, xd_extras[i].trainer);
        xd_extras_follow();   /* keep the story bit, level and gauge when the deck is freed */
        extern u8 darkpokemonCheckUnderTaker(void);
        colo_log("difficulty: after Gorigan: %u extra Shadow Pokemon given to Miror B. (radar: %s)\n",
                 given_to_miror - before, darkpokemonCheckUnderTaker() ? "he has some" : "he has none");
    }
    if (read) fightFreeResourceID(DECK_FSYS, STORY_RES);
    if (dark_read) fightFreeResourceID(DECK_FSYS, DARK_RES);
}

/* The deck is let go (its memory with it) */
extern void __real_deckUnRegister(u32 group, u32 id);
void __wrap_deckUnRegister(u32 group, u32 id)
{
    u32 kind = deck_kind(id);
    if (kind != DARK) { extern void colo_story_edits_unregistered(u32 kind); colo_story_edits_unregistered(kind); }
    if (kind == DARK) dark_rows = 0;
    if (kind == STORY) { nxd_extras = 0; xd_story = NULL; }
    if (kind && kind != DARK)
        for (u32 d = 0; d < MAX_DECKS; d++)
            if (decks[d].rows && decks[d].id == id) { free(decks[d].clean); memset(&decks[d], 0, sizeof decks[d]); }
    __real_deckUnRegister(group, id);
}

/* host/snaglist.c: the story trainer (its DTNR index) whose team has Shadow id `id` now, story or extra (as the run
 * placed it); -1 for none, -2 while the story deck isn't loaded (the game frees it after each battle) */
s32 colo_xd_shadow_trainer(u32 id)
{
    for (u32 d = 0; d < MAX_DECKS; d++) {
        const Deck* k = &decks[d];
        if (!k->rows || k->kind != STORY || !k->trainers) continue;
        for (u32 t = 1; id && t < k->ntrainers; t++) {
            gptr tr = k->trainers + t * TRAINER_ROW;
            u32 flags = rd8(tr + TR_DARK_FLAGS);
            for (u32 i = 0; i < TEAM; i++)
                if ((flags & 1u << i) && rd16(tr + TR_POKEMON + i * 2) == id) return (s32)t;
        }
        return -1;
    }
    return -2;
}

/* series-xd/70: the save in use's stamp into reserve 1's room of the pack being written (none: the room as retail
 * leaves it), and a loaded pack's into the save's reserve 1 (none: zeros) */
void colo_randomizer_xd_pack(gptr reserve)
{
    Run run;
    gptr at = savedataGetStatus(0, RESERVE1);
    if (reserve && read_stamp_at(at, &run)) memcpy(G(reserve), G(at), STAMP_SIZE);
    { extern void colo_xd_player_pack(gptr reserve); colo_xd_player_pack(reserve); }   /* the hero's stamp, after it (host/xd/player.c) */
    { extern void colo_xd_shadow_pack(gptr reserve); colo_xd_shadow_pack(reserve); }   /* Shadowtrade's sidecar stamp (host/xd/shadowtrade.c) */
    { extern void colo_xd_pc_boxes_pack(gptr reserve); colo_xd_pc_boxes_pack(reserve); }   /* boxes 9 to 32's stamp (host/xd/pcboxes.c) */
    { extern void colo_gamecorner_xd_pack(gptr reserve); colo_gamecorner_xd_pack(reserve); }   /* the Game Corner's coins (host/gamecorner.c) */
}

void colo_randomizer_xd_unpack(gptr reserve, gptr save)
{
    Run run;
    if (!save) return;
    miror_checked = 0;
    if (reserve && read_stamp_at(reserve, &run)) memcpy(G(save), G(reserve), STAMP_SIZE);
    else memset(G(save), 0, STAMP_SIZE);
    { extern void colo_xd_player_unpack(gptr reserve, gptr save); colo_xd_player_unpack(reserve, save); }
    { extern void colo_xd_shadow_unpack(gptr reserve, gptr save); colo_xd_shadow_unpack(reserve, save); }
    { extern void colo_xd_pc_boxes_unpack(gptr reserve, gptr save); colo_xd_pc_boxes_unpack(reserve, save); }
    { extern void colo_gamecorner_xd_unpack(gptr reserve, gptr save); colo_gamecorner_xd_unpack(reserve, save); }
}

/* The gift scriptCatchPokemon makes (its kind) */
extern s16 __real_scriptCatchPokemon(u8 kind);
s16 __wrap_scriptCatchPokemon(u8 kind)
{
    gift_kind = kind ? kind : 0xFF;
    s16 r = __real_scriptCatchPokemon(kind);
    gift_kind = 0;
    return r;
}

/* A Pokemon given the player as a run makes it (HeroPokemonGetParam: level at 1, species at 2, moves at 8, experience
 * points at 0x20): its own moves at the level, and its experience points kept in the level for its growth rate */
static void make_as(gptr param, u16 species)
{
    u16 moves[MOVES];
    u32 level = rd8(param + 1), exp = rd32(param + 0x20);
    moves_at(species, level, moves);
    wr16(param + 2, species);
    for (u32 i = 0; i < MOVES; i++) wr16(param + 8 + i * 2, moves[i]);
    gptr grow = pokemonGrowDataBiosGetPtr((u8)pokemonDB_GetGrowDataId(species));
    if (grow && level < 100) {
        u32 low = pokemonGrowDataBiosGetExp(grow, (u8)level), high = pokemonGrowDataBiosGetExp(grow, (u8)(level + 1)) - 1;
        wr32(param + 0x20, exp < low ? low : exp > high ? high : exp);
    }
}

/* The species a run makes a gift (scriptCatchPokemon's 8 to 14), 0 when it leaves the gift as it is: host/gifttext.c
 * names it in the story's text */
u32 colo_randomizer_gift(u32 gift)
{
    Run run;
    if (gift < GIFT_FIRST || gift > GIFT_LAST || !current_run(&run) || !(run.options & OPT_GIFTS)) return 0;
    return gift_species(&run, gift, GIFTS[gift]);
}

/* Hero::pokemonGet: from scriptCatchPokemon (a gift), or from savedataCreate (the starter, once the new save's
 * sections are cleared: it is stamped then, as Colosseum's savedataCreate stamps it) */
extern s16 __real__ZN4Hero10pokemonGetEP19HeroPokemonGetParamb(gptr hero, gptr param, _Bool flag);
s16 __wrap__ZN4Hero10pokemonGetEP19HeroPokemonGetParamb(gptr hero, gptr param, _Bool flag)
{
    Run run;
    u16 was = rd16(param + 2), species = 0;
    if (gift_kind) {
        if (gift_kind >= GIFT_FIRST && gift_kind <= GIFT_LAST && current_run(&run) && (run.options & OPT_GIFTS))
            species = gift_species(&run, gift_kind, was);
    } else {
        gptr save = hero - HERO_IN_SAVE, at = savedataGetStatus(save, RESERVE1);
        if (savedataGetStatus(save, 2) == hero && at) {
            write_stamp_at(at);
            write_chosen(at, colo_starters_species(0), 0);   /* (the picker's, which the stamp keeps for no repeats) */
            if (species_count() && read_stamp_at(at, &run) && (run.options & OPT_STARTERS)) species = starter_species(&run, 0, FIRST_STARTER);
        }
    }
    if (species && species != was) {
        make_as(param, species);
        colo_log("randomizer: %s %u: %u is now %u, moves %u %u %u %u, %u experience points\n", gift_kind ? "gift" : "starter", gift_kind, was,
                 species, rd16(param + 8), rd16(param + 10), rd16(param + 12), rd16(param + 14), rd32(param + 0x20));
    } else if (tracing()) colo_log("randomizer: %s %u: %u as it is\n", gift_kind ? "gift" : "starter", gift_kind, was);
    return __real__ZN4Hero10pokemonGetEP19HeroPokemonGetParamb(hero, param, flag);
}

/* The species the save lists for a Shadow Pokemon (the P*DA's Shadow Monitor's, and its Pokemon's in the party): the
 * one the run made it. A species the save holds some other way than from darkPokemonList, or frozen on snag, is left as it is. */
u16 __wrap__ZNK11DarkPokemon12getPokemonIDEv(gptr dark)
{
    u16 species = __real__ZNK11DarkPokemon12getPokemonIDEv(dark);
    u32 id = dark ? rd16(dark + 0x3E) : 0;   /* its Shadow id */
    { extern u16 colo_story_edits_shadow(u32 id, u32 species); u16 edited = colo_story_edits_shadow(id, species); if (edited) return edited; }
    if (id < MAX_DARK && shadow_now[id] && species == shadow_was[id]) {
        if (id >= 1 && id <= SHADOWS && rd8(dark + XD_REC_FROZEN) == XD_FROZEN_MARK) return species;
        if (tracing()) { static u8 said[MAX_DARK]; if (!said[id]) { said[id] = 1; colo_log("randomizer: Shadow id %u is listed as %u (was %u)\n", id, shadow_now[id], species); } }
        return shadow_now[id];
    }
    return species;
}
#endif

/* The Game Corner follows a randomized save's chosen generations. In an
 * ordinary game the base TM list is Gen 3, plus each imported generation.
 * Battle rules alone and custom packs don't enable a generation. */
u32 colo_gamecorner_generations(void)
{
    Run run;
    u32 available = 7;
    const u32 count = species_count();
    for (u32 id = 1; id < count && id < MAX_SPECIES; ++id)
        if (generation_species(id)) available |= generation_bit(national(id));
    return current_run(&run) ? run.generations & available : available & ~3u;
}
