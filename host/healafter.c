/* Heal after each battle (COLO_HEAL_AFTER_BATTLE=1), both games: after a battle the player wins, the party is healed
 * as a Pokemon Center heals it (HP, PP and status, Shadow Pokemon too), with the game's own healing: Colosseum's
 * fn_801D0AFC, which its Pokemon Centers and the loss of a battle use, XD's recoveryPokemon.
 *
 * Which battles: the ones the game would send the player to a Pokemon Center for losing (the encounter's
 * zenmetuFlag, which the game reads at the same place to decide that), so the story's trainers, and XD's wild and
 * Poke Spot Pokemon, and XD's few story battles whose scripts go on after a loss (story_battle, below). Not the
 * battles in a row that the games deliberately don't heal between: Mt. Battle's, the Colosseums' rounds (in the
 * story and Battle Mode) and XD's Orre Colosseum, Battle CDs and Battle Bingo, nor Battle Mode's and online battles
 * (which don't play with the story's party anyway; an online battle is never healed after, whatever its encounter
 * says). A battle lost, or run from, is left as the game leaves it.
 *
 * Each game's battle from the field returns through fightStartEncount (Colosseum) / fightEncount (XD), wrapped in
 * host/coop.c and host/xd/coop.c, which call colo_heal_after_battle with the battle's result once it has returned.
 * Off (unset or 0), nothing happens there. COLO_HEAL_AFTER_BATTLE_LOG=1 logs each battle's encounter, whether it was
 * healed after (and why not), and the party's HP and PP before and after. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern gptr fightEncountDataBiosGetPtr(u32 id);
extern u32 fightEncountDataBiosGetZenmetuFlag(gptr encounter);
extern u32 fightEncountDataBiosGetFightKind(gptr encounter);
extern u32 __real_fightFloorIsGcHeroWin(gptr floor, u32 result);
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroBiosGetPokemonPtr(gptr hero, u32 index);
extern u32 pokemonGetStatus(gptr pokemon, u32 a, u32 what, u32 b);
extern int colo_online_enabled(void);
#if COLO_XD
extern void recoveryPokemon(void);
#else
extern u32 fn_801D0AFC(s32 mode);
#endif

static int on = -1;
void colo_heal_after_battle_rules_changed(void) { on = -1; }   /* online co-op's host's came (host/netcoop.c): read again */
static int enabled(void)
{
    if (on < 0) {
        const char* e = getenv("COLO_HEAL_AFTER_BATTLE");
        on = e && *e && strcmp(e, "0") != 0;
        if (on) colo_log("gameplay: the party is healed after each battle won\n");
    }
    return on;
}

static int log_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_HEAL_AFTER_BATTLE_LOG"); on = e && *e && strcmp(e, "0") != 0; }
    return on;
}

/* the party's HP and PP, for the log */
static void log_party(const char* when)
{
    gptr hero = savedataGetStatus(0, 2);
    char line[512];
    int n = snprintf(line, sizeof line, "heal after battle: %s:", when);
    for (u32 i = 0; hero && i < 6 && n < (int)sizeof line - 48; i++) {
        gptr p = heroBiosGetPokemonPtr(hero, i);
        if (!p || !(pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF)) continue;
        n += snprintf(line + n, sizeof line - (size_t)n, " [%u HP %u/%u PP %u %u %u %u]", pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF,
                      pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF,
                      pokemonGetStatus(p, 0, 0x80, 0) & 0xFF, pokemonGetStatus(p, 0, 0x80, 1) & 0xFF,
                      pokemonGetStatus(p, 0, 0x80, 2) & 0xFF, pokemonGetStatus(p, 0, 0x80, 3) & 0xFF);
    }
    colo_log("%s\n", line);
}

/* XD: a story trainer's battle (fight kind 2, a trainer, or 16, a boss) the game doesn't send the player to a Pokemon
 * Center for losing, as its script goes on either way: the disc's three, Miror B.'s first (encounter 278, at the Cave
 * Poke Spot), Zook's with Ardos at Gateon Port (217) and with Biden in the Cipher Key Lair (350). Each is a battle on its
 * own, not one of a row, so it's healed after as the other story battles are. Colosseum's are left as they were. */
static int story_battle(gptr encounter)
{
#if COLO_XD
    const u32 kind = fightEncountDataBiosGetFightKind(encounter) & 0xFF;
    return kind == 2 || kind == 16;
#else
    (void)encounter;
    return 0;
#endif
}

/* the battle of encounter `id` has returned with `result` (the game's battle result) */
void colo_heal_after_battle(u32 id, u32 result)
{
    if (!enabled()) return;
    gptr encounter = (id & 0xFFFF) ? fightEncountDataBiosGetPtr(id & 0xFFFF) : 0;
    const char* why = 0;
    if (!encounter) why = "no encounter";
    else if (colo_online_enabled()) why = "an online battle";
    else if (!(fightEncountDataBiosGetZenmetuFlag(encounter) & 0xFF) && !story_battle(encounter)) why = "a battle a loss of doesn't send the player to a Pokemon Center";
    else if (!(__real_fightFloorIsGcHeroWin(0, result & 0xFFFF) & 0xFF)) why = "not won";
    if (log_on())
        colo_log("heal after battle: encounter %u (kind %u, Pokemon Center if lost %u), result %u: %s%s\n", id & 0xFFFF,
                 encounter ? fightEncountDataBiosGetFightKind(encounter) & 0xFF : 0, encounter ? fightEncountDataBiosGetZenmetuFlag(encounter) & 0xFF : 0,
                 result & 0xFFFF, why ? "not healed, " : "healed", why ? why : "");
    if (why) return;
    if (log_on()) log_party("before");
#if COLO_XD
    recoveryPokemon();
#else
    fn_801D0AFC(0);
#endif
    if (log_on()) log_party("after");
}
