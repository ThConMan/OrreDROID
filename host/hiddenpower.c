/* Hidden Power's type on the menus, both games. The move's row in the move table is Normal (Colosseum's and XD's, as
 * in Ruby and Sapphire), and every screen that shows a Pokemon's moves draws a move's type from its row, so Hidden
 * Power always showed NORMAL, though in battle it is used as the type the Pokemon's IVs give it (the game's own
 * pokemonGetMezamerupower: the low bit of each IV, Fighting to Dark, never Normal or ???). Here the screens show that
 * type: the battle's move window (its type picture, and the category tag over it, host/movecategory.c, which reads the
 * same row), the summary's moves, Colosseum's versus battle's Pokemon screen and Battle Mode's team screen, XD's
 * summary (its moves and the type matchups of the move under the cursor) and its versus battle's move panels.
 *
 * Only what is drawn changes: the battle works the type out as it always has (wsCmdC1 / CalcMoveType), so nothing a
 * battle does, online ones included, depends on this. Under Pokemon Platinum's rules Hidden Power is a special move
 * whatever its type (the rules' own category table), so the category tag shows SPECIAL as before. Hidden Power can't
 * be a Fairy-type move under any rules (host/types.c), and so is never shown as one.
 *
 * Each screen calls colo_hidden_power_shown_type where it asks the move table for a move's type
 * (patches/series/665-hidden-power-type.patch, series-xd/665-xd-hidden-power-type.patch).
 * COLO_HIDDEN_POWER_TYPE=0 shows the row's type (Normal), as before; COLO_HIDDEN_POWER_LOG=1 logs the type shown when it
 * changes. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum { MOVE_HIDDEN_POWER = 237 };

extern void pokemonGetMezamerupower(gptr pokemon, gptr power, gptr type);
extern gptr colo_low_alloc(u32 size);

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_HIDDEN_POWER_TYPE"); on = !(e && !strcmp(e, "0")); }
    return on;
}

/* the type to show for `move`, a move of `pokemon`, whose row says `type`: Hidden Power's from the Pokemon's IVs */
u32 colo_hidden_power_shown_type(gptr pokemon, u32 move, u32 type)
{
    if ((move & 0xFFFF) != MOVE_HIDDEN_POWER || !pokemon || !enabled()) return type;
    static gptr out;   /* the game's own working out, into the game's memory */
    if (!out) out = colo_low_alloc(4);
    wr16(out, 0);
    pokemonGetMezamerupower(pokemon, 0, out);
    const u32 shown = rd16(out);
    static u32 logged = ~0u;
    if (shown != logged && getenv("COLO_HIDDEN_POWER_LOG")) {
        extern u32 pokemonGetStatus(gptr pokemon, u32 a, u32 what, u32 b);
        colo_log("hidden power: shown as type %u (its row's %u), IVs %u %u %u %u %u %u (0x93 to 0x98)\n", logged = shown, type,
                 pokemonGetStatus(pokemon, 0, 0x93, 0) & 0xFF, pokemonGetStatus(pokemon, 0, 0x94, 0) & 0xFF, pokemonGetStatus(pokemon, 0, 0x95, 0) & 0xFF,
                 pokemonGetStatus(pokemon, 0, 0x96, 0) & 0xFF, pokemonGetStatus(pokemon, 0, 0x97, 0) & 0xFF, pokemonGetStatus(pokemon, 0, 0x98, 0) & 0xFF);
    }
    return shown ? shown : type;
}
