/* The nature's stats on the summary, both games. A nature raises one stat by a tenth and lowers another (or, for the
 * five neutral natures, neither), but the summary showed every stat in white, so which were which could only be read
 * from a table. Here, as later games' summaries do, the stat a Pokemon's nature raises is drawn in red and the one it
 * lowers in blue; HP, and every stat of a neutral nature, keep the game's colour. A Shadow Pokemon whose nature the
 * summary hides (???? until its heart is open enough, pokemonGetDarkPokemonLevel under 3, as the memo has it) keeps the
 * game's colours too, so they don't give its nature away.
 *
 * Each game's summary calls colo_summary_nature_color for the colour of a stat's number
 * (patches/series/940-summary-nature-colors.patch, series-xd/940-xd-summary-nature-colors.patch).
 * COLO_NATURE_COLORS=0 shows them all in white, as before. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

extern u32 pokemonGetStatus(gptr pokemon, u32 a, u32 what, u32 b);
extern u8 pokemonGetDarkPokemonLevel(gptr pokemon);

static const u32 RAISED = 0xFF6060, LOWERED = 0x60A0FF;   /* (as RGB; the game's colours are RGBA) */

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_NATURE_COLORS"); on = !(e && !strcmp(e, "0")); }
    return on;
}

/* the colour to draw stat `kind` (pokemonGetStatus's 0x88 Attack, 0x89 Defense, 0x8A Sp. Atk, 0x8B Sp. Def, 0x8C Speed)
 * of `pokemon` in, where the game would draw it in `color` (RGBA): its alpha is kept */
u32 colo_summary_nature_color(gptr pokemon, u32 kind, u32 color)
{
    if (!pokemon || kind < 0x88 || kind > 0x8C || !enabled() || pokemonGetDarkPokemonLevel(pokemon) < 3) return color;
    static const u8 by_nature[5] = { 0, 1, 3, 4, 2 };   /* the kinds as the natures order them: Atk Def Spe SpA SpD */
    const u32 nature = (pokemonGetStatus(pokemon, 0, 0xBF, 0) & 0xFF) % 25;   /* (the nature the memo names) */
    const u32 up = nature / 5, down = nature % 5, k = by_nature[kind - 0x88];
    if (up == down) return color;
    if (k == up) return RAISED << 8 | (color & 0xFF);
    if (k == down) return LOWERED << 8 | (color & 0xFF);
    return color;
}
