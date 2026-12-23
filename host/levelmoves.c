/* Skip the level-up move prompt (COLO_SKIP_MOVE_PROMPT=1), both games: when a Pokemon that already knows four moves
 * reaches a level at which it would learn a new one, the game doesn't ask whether to forget a move for it ("... is
 * trying to learn ..."), and the Pokemon doesn't learn it: its moves stay as they are. It can still be taught the move
 * later (Remember Moves in the Party menu, TMs, tutors). A Pokemon with a free move slot still learns its new move as before, with
 * its message, and nothing else changes: TMs, tutors and the relearners ask as they always have.
 *
 * The game offers a level-up move in four places, each asked here before its prompt:
 *   - in battle, the level-up's script (WS_WAZAOBOE_CHECK, both games, also after Exp All's panel): the move is passed
 *     over as one the Pokemon already knows is, and the next move for the level (if any) is checked;
 *   - a Rare Candy (Colosseum's _itemUseRareCandy, XD's menuUseItem), purification's stored EXP (_expRecover) and an
 *     evolution's new moves (evolutionRun / evolution's), which ask through evolutionWazaLearn: it isn't called, as
 *     when the player answers that the Pokemon shouldn't learn the move.
 * patches/series/666-skip-move-prompt.patch and series-xd/666-xd-skip-move-prompt.patch. Off (unset or 0), the game's
 * own. COLO_SKIP_MOVE_PROMPT_LOG=1 logs each move passed over. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

extern u32 pokemonGetStatus(gptr pokemon, u32 a, u32 what, u32 b);

static u32 move_in(gptr pokemon, u32 slot) { return pokemonGetStatus(pokemon, 0, 0x7F, slot) & 0xFFFF; }

static int on = -1;
void colo_skip_move_prompt_rules_changed(void) { on = -1; }   /* online co-op's host's came (host/netcoop.c): read again */
static int enabled(void)
{
    if (on < 0) {
        const char* e = getenv("COLO_SKIP_MOVE_PROMPT");
        on = e && *e && strcmp(e, "0") != 0;
        if (on) colo_log("gameplay: level-up moves aren't offered to a Pokemon with four moves\n");
    }
    return on;
}

/* whether `move`, which `pokemon` would learn at its new level, is passed over without asking: the option on and
 * every move slot full (as evolutionWazaLearn finds a free one: a slot whose move is 0) */
int colo_skip_move_prompt(gptr pokemon, u32 move)
{
    if (!enabled() || !pokemon) return 0;
    for (u32 slot = 0; slot < 4; slot++)
        if (move_in(pokemon, slot) == 0) return 0;
    if (getenv("COLO_SKIP_MOVE_PROMPT_LOG"))
        colo_log("skip move prompt: Pokemon %u (level %u) doesn't learn move %u; its moves stay %u %u %u %u\n",
                 pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF, pokemonGetStatus(pokemon, 0, 0x7A, 0) & 0xFF, move & 0xFFFF,
                 move_in(pokemon, 0), move_in(pokemon, 1),
                 move_in(pokemon, 2), move_in(pokemon, 3));
    return 1;
}
