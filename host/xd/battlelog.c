/* XD: COLO_BATTLE_LOG=1, a test aid as host/battlelog.c is Colosseum's: each message a battle shows, as the game stores
 * it (its controls by number: {0f} the attacker's name, {10} the defender's, {1e} a script's Pokemon, {1c} an ability,
 * {29} an item...), with both Pokemon out at that moment, so a battle can be read back and checked against Colosseum's:
 *
 *   battle: msg 4f29 "But it failed!" | 0 #227 HP 140/140 [6 6 6 6 6 6 6] st 0 | 1 #6 HP 77/153 [6 6 6 6 6 6 6] st 0
 *
 * The bracket is the stat stages (Attack, Defense, Speed, Sp. Atk, Sp. Def, accuracy, evasion; 6 is none), st the major
 * status condition's id. host/battlespeed.c's winMsgOpenFight wraps call this, after Generation 4's own line for the
 * message (colo_gen4_message: Magma Storm's). */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern gptr GSmsgGetGSchar(u32 key);
extern gptr fightFloorGetValidFightSidePtr(u32, u32);
extern gptr fightSideGetValidFightTrainerPtr(gptr, u32);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr, u32);
extern gptr fightOutPokemonGetPokemonPtr(gptr pokemon);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern u32 pokemonGetJoutaiDataId(gptr pokemon);

static int on = -1;

static int battler(int side, char* out, size_t room)
{
    gptr s = fightFloorGetValidFightSidePtr(0, (u32)side);
    gptr trainer = s ? fightSideGetValidFightTrainerPtr(s, 0) : 0;
    gptr fop = trainer ? fightTrainerGetValidFightOutPokemonPtr(trainer, 0) : 0;
    gptr p = fop ? fightOutPokemonGetPokemonPtr(fop) : 0;
    if (!p) return snprintf(out, room, " | %d -", side);
    return snprintf(out, room, " | %d #%u HP %u/%u [%u %u %u %u %u %u %u] st %u", side, pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF,
                    pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF,
                    pokemonGetStatus(fop, 0, 0xE6, 0) & 0xFF, pokemonGetStatus(fop, 0, 0xE7, 0) & 0xFF, pokemonGetStatus(fop, 0, 0xEA, 0) & 0xFF,
                    pokemonGetStatus(fop, 0, 0xE8, 0) & 0xFF, pokemonGetStatus(fop, 0, 0xE9, 0) & 0xFF, pokemonGetStatus(fop, 0, 0xEB, 0) & 0xFF,
                    pokemonGetStatus(fop, 0, 0xEC, 0) & 0xFF, pokemonGetJoutaiDataId(p) & 0xFFFF);
}

void colo_xd_battle_log(u32 message)
{
    if (on < 0) on = getenv("COLO_BATTLE_LOG") && strcmp(getenv("COLO_BATTLE_LOG"), "0");
    if (!on) return;
    char line[1024];
    int n = snprintf(line, sizeof line, "battle: msg %x \"", message);
    gptr t = message ? GSmsgGetGSchar(message) : 0;
    for (u32 at = 0; t && at < 600 && n < 500;) {
        u16 c = rd16(t + at);
        at += 2;
        if (!c) break;
        if (c == 0xFFFF) { n += snprintf(line + n, sizeof line - (size_t)n, "{%02x}", rd8(t + at)); at++; }
        else if (c >= 0x20 && c < 0x7F && c != '"') line[n++] = (char)c;
        else n += snprintf(line + n, sizeof line - (size_t)n, "{u%x}", c);
    }
    n += snprintf(line + n, sizeof line - (size_t)n, "\"");
    for (int side = 0; side < 2; side++) n += battler(side, line + n, sizeof line - (size_t)n);
    extern u32 VIGetRetraceCount(void);
    colo_log("%s @%u\n", line, VIGetRetraceCount());   /* (the retrace: a battle's pace at any frame rate) */
}
