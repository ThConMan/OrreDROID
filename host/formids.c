/* A form with stats of its own as the save keeps it, for both games: its base species and its form, not a species of its
 * own.
 *
 * In the game a form with stats of its own (Deoxys' Attack Forme, Rotom's appliances, Giratina's Origin Forme...) is a
 * species row of its own, past the later generations' Pokemon (the launcher's src/form-rows.js: 748 to 773 in
 * Colosseum's numbers, XD's 2 later), so the game's code reads its types, stats and abilities as any species'. A save
 * keeps it as its base species with its form in the variant bytes host/pokemonlook.c reads ('F' 'V' then the form, its
 * number in the 3DS games, with 0x80 for a forced female model): the way the 3DS games keep a form, so the rows'
 * numbers are the game's alone and later Pokemon can be numbered as the others are. Each Pokemon of the save (the party,
 * every PC box, the day care's, XD's Purify Chamber's) is turned into its base and form before every memory card task
 * and back after it (host/test.c, host/xd/shadowtrade.c wrap the task), so whatever the task writes to the card has
 * forms so, and a save it loads has its rows again.
 *
 * A save made before this keeps a form's row (748 Deoxys' Attack Forme...); the rows keep those numbers for good, so it
 * loads as it is and is kept the new way at its next save. A game from before this reads a form kept so as its base
 * species with the form's look (its forced variant): nothing is lost, and this game reads it back as the form.
 *
 * FROW (the expansion file, host/pokemonpacks.c, host/xd/packs.c): u32 count, then each 8 bytes: u16 the form's row,
 * u16 its base species (both in Colosseum's numbers), u8 its form, three 0. Without it (no later generation's Pokemon)
 * nothing is turned either way: a Pokemon kept as its base and form stays so, its base species with the form's look.
 *
 * Test aid: COLO_FORM_ROWS_LOG=1 logs each Pokemon turned. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

#if COLO_XD
enum { POKEMON_SIZE = 0xC4, VARIANT_AT = 0xC1 };
extern s32 colo_xd_pc_box_count(void);                  /* host/xd/pcboxes.c: 32 (boxes 9 to 32 are its) */
extern gptr colo_xd_pc_box_pokemon(s32 box, s32 slot);
extern u32 colo_xd_species(u32 species);
#define GAME_SPECIES(s) colo_xd_species(s)
#else
enum { POKEMON_SIZE = 0x138, VARIANT_AT = 0x135 };
#define GAME_SPECIES(s) (s)
extern u32 pcboxGetNbPokemonBox(void);
extern gptr getPokemon__5PCBOXFScSc(gptr pc, s8 box, s8 slot);
#endif
enum { VARIANT_MARK0 = 'F', VARIANT_MARK1 = 'V', VARIANT_FEMALE = 0x80, ENTRY = 8, MAX_ROWS = 256 };

extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroBiosGetPokemonPtr(gptr hero, u32 index);

typedef struct { u16 row, base; u8 form; } FormRow;
static FormRow rows[MAX_ROWS];
static u32 nrows;
static int log_on = -1;

static int logging(void)
{
    if (log_on < 0) log_on = getenv("COLO_FORM_ROWS_LOG") && !strcmp(getenv("COLO_FORM_ROWS_LOG"), "1");
    return log_on;
}
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

/* The FROW chunk (its bytes are copied) */
void colo_form_rows_load(const u8* d, u32 n)
{
    nrows = 0;
    if (n < 4 || 4 + (u64)be32(d) * ENTRY > n) { colo_log("form rows: the FROW chunk is cut short\n"); return; }
    u32 count = be32(d);
    for (u32 i = 0; i < count && nrows < MAX_ROWS; i++) {
        const u8* e = d + 4 + i * ENTRY;
        u32 row = GAME_SPECIES(be16(e)), base = GAME_SPECIES(be16(e + 2));
        if (!row || !base || !e[4] || e[4] & VARIANT_FEMALE) continue;
        rows[nrows++] = (FormRow){ (u16)row, (u16)base, e[4] };
    }
    if (logging()) colo_log("form rows: %u forms kept as their base species and form\n", nrows);
}

static const FormRow* row_of(u32 species)
{
    for (u32 i = 0; i < nrows; i++) if (rows[i].row == species) return &rows[i];
    return NULL;
}
static const FormRow* form_of(u32 base, u32 form)
{
    for (u32 i = 0; i < nrows; i++) if (rows[i].base == base && rows[i].form == form) return &rows[i];
    return NULL;
}
static int marked(gptr p) { return rd8(p + VARIANT_AT) == VARIANT_MARK0 && rd8(p + VARIANT_AT + 1) == VARIANT_MARK1; }

/* One Pokemon: to its base and form (to_stored), or its base and form to its row. 1 if it changed. */
static int turn(gptr p, int to_stored)
{
    if (!p) return 0;
    u32 species = rd16(p);
    if (!species) return 0;
    if (to_stored) {
        const FormRow* r = row_of(species);
        if (!r) return 0;
        u32 female = marked(p) ? rd8(p + VARIANT_AT + 2) & VARIANT_FEMALE : 0;
        wr16(p, r->base);
        wr8(p + VARIANT_AT, VARIANT_MARK0); wr8(p + VARIANT_AT + 1, VARIANT_MARK1); wr8(p + VARIANT_AT + 2, (u8)(r->form | female));
        if (logging()) colo_log("form rows: species %u kept as %u form %u\n", species, r->base, r->form);
        return 1;
    }
    if (!marked(p)) return 0;
    u32 v = rd8(p + VARIANT_AT + 2);
    const FormRow* r = (v & 0x7F) ? form_of(species, v & 0x7F) : NULL;
    if (!r) return 0;
    wr16(p, r->row);
    if (v & VARIANT_FEMALE) wr8(p + VARIANT_AT + 2, VARIANT_FEMALE);   /* (its forced female model stays) */
    else { wr8(p + VARIANT_AT, 0); wr8(p + VARIANT_AT + 1, 0); wr8(p + VARIANT_AT + 2, 0); }
    if (logging()) colo_log("form rows: species %u form %u is %u\n", species, v & 0x7F, r->row);
    return 1;
}

/* Every Pokemon of the save in use */
static u32 turn_all(int to_stored)
{
    u32 n = 0;
    if (!nrows || !savedataGetStatus(0, 0)) return 0;
    gptr hero = savedataGetStatus(0, 2);
    for (u32 i = 0; hero && i < 6; i++) n += (u32)turn(heroBiosGetPokemonPtr(hero, i), to_stored);
#if COLO_XD
    for (s32 b = 0; savedataGetStatus(0, 3) && b < colo_xd_pc_box_count(); b++)
        for (s32 i = 0; i < 30; i++) n += (u32)turn(colo_xd_pc_box_pokemon(b, i), to_stored);
    gptr care = savedataGetStatus(0, 0xB);   /* SaveSodateya: the Pokemon at +8 */
    if (care) n += (u32)turn(care + 8, to_stored);
    gptr hall = savedataGetStatus(0, 0x15);  /* the Purify Chamber: 9 chambers of 0x3D8, 5 Pokemon each */
    for (u32 k = 0; hall && k < 9; k++)
        for (u32 i = 0; i < 5; i++) n += (u32)turn(hall + 0x3D8 * k + POKEMON_SIZE * i, to_stored);
#else
    u32 boxes = pcboxGetNbPokemonBox();   /* (host/pcboxes.c's 32: boxes 4 to 32 are its) */
    for (u32 b = 0; b < boxes; b++)
        for (u32 i = 0; i < 30; i++) n += (u32)turn(getPokemon__5PCBOXFScSc(0, (s8)b, (s8)i), to_stored);
    gptr care = savedataGetStatus(0, 11);    /* the day care: its Pokemon at +8 */
    if (care && rd8(care)) n += (u32)turn(care + 8, to_stored);
#endif
    return n;
}

/* The memory card task: before it (after = 0) every form to its base and form, after it back to its row */
void colo_form_rows_card(u32 task, int after)
{
    u32 n = turn_all(!after);
    if (n && logging()) colo_log("form rows: task %u %s: %u Pokemon\n", task, after ? "after" : "before", n);
}

/* A Pokemon put in the save from outside it (Shadowtrade, a trade): its row, if it came as its base and form */
void colo_form_rows_pokemon(gptr pokemon) { turn(pokemon, 0); }
