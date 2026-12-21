/* Shininess, two port settings, both on unless set to 0.
 *
 * A Pokemon is shiny when the halves of its personality (status 0x6F) and of its original trainer's
 * id (0x75, the trainer id and secret id) XOR to under 8 (pokemonCheckRare). Retail rolls the
 * Pokemon it makes so that they can't be shiny (pokemonCreateRndFit with its "rare" argument 0).
 *
 * COLO_SHINY_SHADOW: a Shadow Pokemon in battle shows what it will be once snagged. The enemy that
 * has one is made for each battle with a random id (heroCreate), and the Shadow Pokemon's personality
 * is rolled to be not shiny against that id, the first time it is met, then kept in the save
 * (fightTrainerCreateFightTrainerPokemonDataIdToPokemon, darkPokemonSaveSet8). Snagging keeps the
 * personality and gives it the player's id (heroCatchPokemon, pokemonSetCatchStatus), so one that is
 * shiny for the player never looked it, and one that met a later enemy's id could look shiny and not
 * be. For a Shadow Pokemon whose trainer isn't the player, the answer here is against the player's
 * id, wherever a battle asks:
 *   - its model as it is sent out (pokemonCreateSequence, wrapped, which tests shininess itself and
 *     hands the answer to the model's loader, fn_801DE190, wrapped) and as it is made again
 *     (fightOutPokemonCreateSequence, asking pokemonCheckRare);
 *   - its sparkle after it comes out (fightOutPokemonDasuEffect) and its face on the battle's panel
 *     (pokemonFaceKey), both asking pokemonCheckRare (wrapped).
 * Online battles keep the game's answers, as the other player's Pokemon are theirs. Battle Mode
 * takes no Shadow Pokemon. Neither do a Shadow Pokemon received by Shadowtrade (colo_shadowtrade_received: its entry):
 * it was snagged already, by the player who sent it, and its trainer is theirs for good, so it is as shiny as the game
 * says, still a Shadow or purified, as the launcher shows it.
 *
 * COLO_SHINY_STARTERS: Espeon and Umbreon (heroPokemonGetEifie, heroPokemonGetBlacky; host/randomizer.c
 * wraps them and says when one is being made) are rolled without the lock, so they are shiny at the
 * usual 1 in 8192, the odds of every other Pokemon the player can get. Their gender stays as it was.
 *
 * XD (COLO_XD; hooks in patches/series-xd/50-xd-shiny.patch). XD rolls a Shadow Pokemon's personality the first
 * time it is met (fightTrainerCreateFightTrainerPokemonDataIdToPokemon, kept in its DarkPokemon record, darkPokemonBiosSetRnd)
 * locked against the player's own id, not an enemy's as Colosseum does, so in retail none can ever be shiny once
 * snagged; and the enemy that has it gets an id that shows none of its team shiny (_fightTrainerCreateRndCheckRare). So:
 *   - COLO_SHINY_SHADOW rolls that first personality with no lock (colo_xd_shadow_rare): the usual 1 in 8192 for the
 *     player, as a snagged Shadow Pokemon is in Colosseum. The roll takes the first personality drawn, as retail does
 *     unless that one is shiny for the player, so the random numbers are the same but then. One already met keeps
 *     the personality it has.
 *   - and every shiny question about a Shadow Pokemon that isn't the player's (its trainer's id isn't the player's)
 *     and has its saved personality, which is what is snagged, is answered against the player's id (pokemonCheckRare:
 *     colo_xd_shiny_check). That is all of XD's: the send-out model (pokemonCreateSequence), the sparkle
 *     (fightOutPokemonDasuEffect and its kin in fightPokemon.cpp), the battle face (menuFace), pokemonGetStatus 0xC1.
 *     The Shadow Monitor's pictures are of a Pokemon it makes with a personality of its own, so they keep the
 *     game's answer. So does a Shadow Pokemon received by Shadowtrade (its record is an entry, as in Colosseum above).
 *   - COLO_SHINY_STARTERS changes nothing: retail XD already rolls Eevee with no lock (Hero::pokemonGet passes -1 for
 *     a Pokemon that isn't a Shadow Pokemon, the code matches retail's), so Eevee is shiny at 1 in 8192, with no
 *     gender asked for, and so is a starter chosen in its place (host/starters.c).
 *   - Poke Spot Pokemon (esaba.cpp, kind 12) aren't Shadow Pokemon and aren't touched.
 * COLO_SHINY_ODDS (both games): 1 in how many of the Pokemon that can be shiny for the player are, from 1 to 8192; unset,
 * or anything else, is the games' own 1 in 8192, and then nothing here draws a random number or changes a personality.
 * Otherwise, as the game makes one of them, a draw from its random numbers (HSD_Rand, twice) says shiny or not at those
 * odds, exactly, and the game's personality is changed to match if it doesn't (colo_shiny_odds): to one with the same
 * nature and low byte, so its gender and ability stay as rolled. Which Pokemon those are:
 *   - any rolled with no lock against the player's id (pokemonCreateRndFit with `rare` below 0): the starters (Espeon and
 *     Umbreon under COLO_SHINY_STARTERS, XD's Eevee, a chosen starter in their place), and in XD a Shadow Pokemon's first
 *     personality under COLO_SHINY_SHADOW;
 *   - XD's Poke Spot visitors (pokemonCreateRnd, which only esaba.cpp calls from outside pokemon.cpp), Munchlax and
 *     Bonsly aside, as the game locks them;
 *   - a Colosseum Shadow Pokemon's personality the first time it is met (host/cheathooks.c), as it can be shiny once
 *     snagged.
 * Gifts locked against their own trainers' ids stay as they are, and online nothing changes.
 * COLO_SHINY_TEST=1 (a test aid) makes a Shadow Pokemon's first roll and a New Game's starter shiny for the player.
 *
 * COLO_SHINY_LOG=1 logs each answer this changes or could have changed. */
#include "colo.h"
#include "cheats.h"
#include <stdlib.h>
#include <string.h>

extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern gptr savedataGetStatus(u32 index, u32 type);
extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern int colo_online_enabled(void);

static int setting(const char* name)
{
    const char* e = getenv(name);
    return !(e && !strcmp(e, "0"));
}

static int logging(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_SHINY_LOG") != NULL;
    return on;
}

extern int colo_shadowtrade_received(u32 id);   /* host/shadowtrade.c, host/xd/shadowtrade.c */
static u32 shiny_for(u32 id, u32 personality)
{
    return ((id >> 16) ^ (id & 0xFFFF) ^ (personality >> 16) ^ (personality & 0xFFFF)) < 8;
}

static u32 player_id(void)
{
    gptr hero = savedataGetStatus(0, 2);
    return hero ? heroGetStatus(hero, 2, 0) : 0;
}

/* COLO_SHINY_ODDS, read once (again when online co-op's host's comes, host/netcoop.c): 8192 unless it is a whole
 * number from 1 to 8192 */
static u32 odds;
void colo_shiny_rules_changed(void) { odds = 0; }
static u32 shiny_odds(void)
{
    if (!odds) {
        const char* e = getenv("COLO_SHINY_ODDS");
        char* end = NULL;
        const long n = e ? strtol(e, &end, 10) : 0;
        odds = e && end != e && !*end && n >= 1 && n <= 8192 ? (u32)n : 8192;
        if (logging()) colo_log("shiny: odds 1 in %u\n", odds);
    }
    return odds;
}

/* a personality with `rnd`'s nature and low byte (gender, ability) that is shiny for `id`, or isn't */
extern u32 colo_cheat_shiny_personality(u32 id, u32 rnd);   /* host/cheats.c */
static u32 personality_for(u32 id, u32 rnd, int shiny)
{
    if ((int)shiny_for(id, rnd) == shiny) return rnd;
    if (shiny) return colo_cheat_shiny_personality(id, rnd);
    for (u32 m = 8; m < 0x10000; m++) {
        const u32 p = rnd ^ (m << 16);
        if (!shiny_for(id, p) && p % 25 == rnd % 25) return p;
    }
    return rnd;
}

/* COLO_SHINY_ODDS for `rnd`, a personality the game just rolled for a Pokemon that can be shiny for the player, whose id is
 * `id`: as it is at the games' own odds or online, else shiny or not at the set odds */
extern s32 HSD_Rand(void);
u32 colo_shiny_odds(u32 id, u32 rnd, const char* what)
{
    const u32 odds = shiny_odds();
    if (odds == 8192 || colo_online_enabled()) return rnd;
    const u32 draw = ((u32)HSD_Rand() & 0xFFFF) << 16 | ((u32)HSD_Rand() & 0xFFFF);
    const int shiny = draw % odds == 0;
    const u32 p = personality_for(id, rnd, shiny);
    if (logging()) colo_log("shiny: %s, odds 1 in %u: %s, personality %08x made %08x (player %08x)\n", what, odds,
                            shiny ? "shiny" : "not shiny", rnd, p, id);
    return p;
}

#if COLO_XD
extern u32 darkPokemonBiosGetRnd(u16 id);

static int shadow_setting(void)
{
    static int on = -1;
    if (on < 0) on = setting("COLO_SHINY_SHADOW");
    return on;
}

static int testing(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_SHINY_TEST") && !strcmp(getenv("COLO_SHINY_TEST"), "1");
    return on;
}

/* pokemonCheckRare's answer: `rare` is the game's, for a Pokemon of Shadow record `dark` (0 for none), its trainer's id
 * and its personality */
u32 colo_xd_shiny_check(u32 dark, u32 trainer, u32 personality, u32 rare)
{
    dark &= 0xFFFF;
    rare &= 0xFF;
    if (!dark || !(shadow_setting() || colo_cheat(CHEAT_SHINY)) || colo_online_enabled()) return rare;
    u32 id = player_id();
    if (!id || trainer == id || darkPokemonBiosGetRnd((u16)dark) != personality) return rare;   /* the player's, or not its own */
    if (colo_shadowtrade_received(dark)) return rare;   /* someone's snag, traded in: its own trainer's answer */
    u32 shiny = shiny_for(id, personality);
    if (logging()) {
        static u32 said[8][3];   /* each new answer once, not each frame's */
        int seen = 0;
        for (int k = 0; k < 8; k++) seen |= said[k][0] == dark && said[k][1] == personality && said[k][2] == trainer;
        if (!seen) {
            static int next;
            said[next][0] = dark; said[next][1] = personality; said[next][2] = trainer; next = (next + 1) % 8;
            colo_log("shiny: Shadow Pokemon %u, personality %08x, trainer %08x, player %08x: %u (the game's %u)\n",
                     dark, personality, trainer, id, shiny, rare);
        }
    }
    return shiny;
}

/* the lock for a Shadow Pokemon's first personality: retail's 0, -1 for none, 1 (COLO_SHINY_TEST) for shiny */
s8 colo_xd_shadow_rare(void)
{
    s8 rare = testing() || colo_cheat(CHEAT_SHINY) ? 1 : shadow_setting() && !colo_online_enabled() ? -1 : 0;   /* (the cheat: shiny) */
    if (logging()) colo_log("shiny: a Shadow Pokemon's first personality, lock %s\n", rare < 0 ? "off" : rare ? "shiny (test)" : "on");
    return rare;
}

static int making_starter;
void colo_shiny_starter(int making) { making_starter = making; }

/* the New Game's starter (Hero::pokemonGet from savedataCreate): retail's roll, logged, or shiny under COLO_SHINY_TEST */
extern u32 __real_pokemonCreateRndFit(gptr pokemon, s8 sex, s8 nature, s8 rare, u32 id);
u32 __wrap_pokemonCreateRndFit(gptr pokemon, u32 sex, u32 nature, u32 rare, u32 id)
{
    s8 r = (s8)rare;
    if (making_starter && testing()) r = 1;
    u32 personality = __real_pokemonCreateRndFit(pokemon, (s8)sex, (s8)nature, r, id);
    if (r < 0 && (making_starter || id == player_id()))   /* no lock, and for the player: COLO_SHINY_ODDS */
        personality = colo_shiny_odds(id, personality, making_starter ? "starter" : "a Pokemon with no lock");
    if (making_starter && logging())
        colo_log("shiny: starter %u, personality %08x, player %08x, lock %s: %u\n", pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF,
                 personality, id, r == 0 ? "on" : r < 0 ? "off (retail)" : "shiny (test)", shiny_for(id, personality));
    return personality;
}

/* a Poke Spot visitor's personality (esaba.cpp's setPokemon and esabaSetPokemon, the only callers outside pokemon.cpp):
 * COLO_SHINY_ODDS */
extern u32 __real_pokemonCreateRnd(void);
u32 __wrap_pokemonCreateRnd(void)
{
    const u32 rnd = __real_pokemonCreateRnd();
    return colo_shiny_odds(player_id(), rnd, "Poke Spot Pokemon");
}
#else
/* 1 or 0 for a Shadow Pokemon that isn't the player's yet, as it will be once snagged; -1 otherwise */
static int shadow_shiny(gptr pokemon, const char* what)
{
    static int on = -1;
    if (on < 0) on = setting("COLO_SHINY_SHADOW");
    if (!(on || colo_cheat(CHEAT_SHINY)) || !pokemon || colo_online_enabled()) return -1;   /* (the Shiny Shadow Pokemon cheat shows it too) */
    if (!(u8)pokemonGetStatus(pokemon, 0, 0xC2, 0)) return -1;   /* not a Shadow Pokemon */
    gptr hero = savedataGetStatus(0, 2);
    if (!hero) return -1;
    u32 id = heroGetStatus(hero, 2, 0), trainer = pokemonGetStatus(pokemon, 0, 0x75, 0);
    if (trainer == id) return -1;   /* already the player's */
    if (colo_shadowtrade_received(pokemonGetStatus(pokemon, 0, 0xC3, 0) & 0xFFFF)) return -1;   /* someone's snag, traded in */
    u32 personality = pokemonGetStatus(pokemon, 0, 0x6F, 0), shiny = shiny_for(id, personality);
    if (logging())
        colo_log("shiny: %s of Shadow Pokemon %u, personality %08x, trainer %08x, player %08x: %u (the game's %u)\n", what,
                 pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF, personality, trainer, id, shiny, shiny_for(trainer, personality));
    return (int)shiny;
}

extern u32 __real_pokemonCheckRare(gptr pokemon);
u32 __wrap_pokemonCheckRare(gptr pokemon)
{
    int shiny = shadow_shiny(pokemon, "check");
    return shiny >= 0 ? (u32)shiny : __real_pokemonCheckRare(pokemon);
}

static int model_shiny = -1;   /* the answer for the model pokemonCreateSequence loads next */

extern gptr __real_pokemonCreateSequence(gptr pokemon);
gptr __wrap_pokemonCreateSequence(gptr pokemon)
{
    model_shiny = shadow_shiny(pokemon, "model");
    gptr sequence = __real_pokemonCreateSequence(pokemon);
    model_shiny = -1;
    return sequence;
}

/* `variant` 1 loads a Pokemon's shiny colours */
extern gptr __real_fn_801DE190(u16 index, u32 personality, u8 variant);
gptr __wrap_fn_801DE190(u16 index, u32 personality, u8 variant)
{
    if (model_shiny >= 0) variant = (u8)model_shiny;
    model_shiny = -1;
    return __real_fn_801DE190(index, personality, variant);
}

static int making_starter;
void colo_shiny_starter(int making) { making_starter = making; }

/* `rare` is 1 for shiny, 0 for not, below 0 for either */
extern u32 __real_pokemonCreateRndFit(gptr pokemon, s8 sex, s8 nature, s8 rare, u32 id);
u32 __wrap_pokemonCreateRndFit(gptr pokemon, u32 sex, u32 nature, u32 rare, u32 id)
{
    static int starters = -1;
    if (starters < 0) starters = setting("COLO_SHINY_STARTERS");
    s8 r = (s8)rare;
    if (making_starter && starters && r == 0) r = -1;
    u32 personality = __real_pokemonCreateRndFit(pokemon, (s8)sex, (s8)nature, r, id);
    if (r < 0 && (making_starter || id == player_id()))   /* no lock, and for the player: COLO_SHINY_ODDS */
        personality = colo_shiny_odds(id, personality, making_starter ? "starter" : "a Pokemon with no lock");
    if (making_starter && logging())
        colo_log("shiny: starter %u, personality %08x, player %08x, lock %s: %u\n", pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF,
                 personality, id, r == 0 ? "on" : "off", shiny_for(id, personality));
    return personality;
}
#endif
