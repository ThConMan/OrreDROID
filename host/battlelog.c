/* COLO_BATTLE_LOG=1, a test aid (and on in the battle lab, online.c): each message a battle shows, as its text and the
 * values put into it, with both Pokemon out at that moment, so a battle can be read back and checked turn by turn.
 *
 *   battle: msg 75f5 "..." | 0 #387 HP 120/120 [6 6 6 6 6 6 6] st 0 | 1 #390 HP 80/110 [7 6 6 6 6 6 6] st 0
 *   battle: value 28 = 00000123
 *
 * In a double battle the partners follow (side 0, then 1). The bracket is each Pokemon's stat stages (Attack, Defense, Speed, Sp. Atk, Sp. Def, accuracy, evasion; 6 is
 * none), st its major status condition's id. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern gptr GSmsgGetText(gptr destination, s32 capacity, u32 key);
extern gptr GSmsgGetGSchar(u32 key);
extern gptr colo_low_alloc(u32 size);
extern gptr fightFloorGetValidFightSidePtr(u32, u32);
extern gptr fightSideGetValidFightTrainerPtr(gptr, u32);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr, u32);
extern gptr fightOutPokemonGetPokemonPtr(gptr pokemon);
extern u16 pokemonBiosGetHp(gptr pokemon);
extern u16 pokemonBiosGetMaxHp(gptr pokemon);
extern u16 pokemonBiosGetPokemonDataId(gptr pokemon);
extern u32 pokemonGetJoutaiDataId(gptr pokemon);

enum { TEXT = 1024 };
static int on = -1;

int colo_battle_log_on(void)
{
    if (on < 0) on = (getenv("COLO_BATTLE_LOG") && strcmp(getenv("COLO_BATTLE_LOG"), "0")) || getenv("COLO_BATTLE_LAB");
    return on;
}

static gptr side_out_pokemon(int side, u32 slot)
{
    gptr s = fightFloorGetValidFightSidePtr(0, (u32)side);
    gptr trainer = s ? fightSideGetValidFightTrainerPtr(s, 0) : 0;
    return trainer ? fightTrainerGetValidFightOutPokemonPtr(trainer, slot) : 0;
}
static int battler(int side, u32 slot, char* out, size_t room)
{
    gptr out_pokemon = side_out_pokemon(side, slot);
    gptr p = out_pokemon ? fightOutPokemonGetPokemonPtr(out_pokemon) : 0;
    if (!p) return snprintf(out, room, " | %d -", side);
    if (getenv("COLO_BATTLE_LOG_FLAGS"))
        return snprintf(out, room, " | %d #%u HP %u/%u st %u f696 %u f695 %u f694 %u", side, pokemonBiosGetPokemonDataId(p),
                        pokemonBiosGetHp(p), pokemonBiosGetMaxHp(p), pokemonGetJoutaiDataId(p), rd8(out_pokemon + 0x696),
                        rd8(out_pokemon + 0x695), rd8(out_pokemon + 0x694));
    return snprintf(out, room, " | %d #%u HP %u/%u [%u %u %u %u %u %u %u] st %u", side, pokemonBiosGetPokemonDataId(p),
                    pokemonBiosGetHp(p), pokemonBiosGetMaxHp(p), rd8(out_pokemon + 0x604), rd8(out_pokemon + 0x605),
                    rd8(out_pokemon + 0x608), rd8(out_pokemon + 0x606), rd8(out_pokemon + 0x607), rd8(out_pokemon + 0x609),
                    rd8(out_pokemon + 0x60A), pokemonGetJoutaiDataId(p));
}

/* COLO_MSG_FIND=a,b,..: once, each battle text (ids 0x7500 to 0x7A00 of group 0) containing one of the words, by id */
static void find_messages(void)
{
    static int done;
    const char* find = getenv("COLO_MSG_FIND");
    if (done || !find) return;
    done = 1;
    for (u32 id = 0x7500; id < 0x7A00; id++) {
        gptr t = GSmsgGetGSchar(id);
        if (!t) continue;
        char text[256]; int n = 0;
        for (u32 at = 0; at < 400 && n < 250;) {
            u16 c = rd16(t + at); at += 2;
            if (!c) break;
            if (c == 0xFFFF) { n += snprintf(text + n, sizeof text - (size_t)n, "{%02x}", rd8(t + at)); at++; }
            else text[n++] = c < 0x7F ? (char)c : '?';
        }
        text[n] = 0;
        char words[256]; snprintf(words, sizeof words, "%s", find);
        for (char* w = strtok(words, ","); w; w = strtok(NULL, ","))
            if (strstr(text, w)) { colo_log("msg %x: %s\n", id, text); break; }
    }
}

static void log_message(u32 id)
{
    if (!colo_battle_log_on()) return;
    find_messages();
    char line[1024];
    int n = snprintf(line, sizeof line, "battle: msg %x \"", id);
    /* as the window will show it, with the names and numbers put in (GSmsgGetText); what controls are left are
     * shown by their number: a code (FFFF) then its control byte */
    static gptr text;
    if (!text) text = colo_low_alloc(TEXT);
    memset(G(text), 0, TEXT);
    GSmsgGetText(text, TEXT - 2, id);
    for (u32 at = 0; at + 1 < TEXT && n < 500;) {
        u16 c = rd16(text + at);
        at += 2;
        if (!c) break;
        if (c == 0xFFFF) { n += snprintf(line + n, sizeof line - (size_t)n, "{%x}", rd8(text + at)); at++; }
        else if (c >= 0x20 && c < 0x7F && c != '"') line[n++] = (char)c;
        else if (c == 0x0A) line[n++] = '/';
        else n += snprintf(line + n, sizeof line - (size_t)n, "{u%x}", c);
    }
    n += snprintf(line + n, sizeof line - (size_t)n, "\"");
    /* COLO_BATTLE_LOG=raw: the message as stored too, its controls and all */
    if (getenv("COLO_BATTLE_LOG") && !strcmp(getenv("COLO_BATTLE_LOG"), "raw")) {
        gptr raw = GSmsgGetGSchar(id);
        n += snprintf(line + n, sizeof line - (size_t)n, " raw");
        for (u32 at = 0; raw && at < 160 && n < 700; at += 2) {
            u16 c = rd16(raw + at);
            if (!c) break;
            n += snprintf(line + n, sizeof line - (size_t)n, " %04x", c);
        }
    }
    for (int side = 0; side < 2; side++) n += battler(side, 0, line + n, sizeof line - (size_t)n);
    /* a double battle's partners after */
    for (int side = 0; side < 2; side++) if (side_out_pokemon(side, 1)) n += battler(side, 1, line + n, sizeof line - (size_t)n);
    colo_log("%s\n", line);
}

void colo_battle_log_value(u32 id, u32 value)
{
    if (colo_battle_log_on()) colo_log("battle: value %x = %08x\n", id, value);
}

/* each battle message as it opens: Generation 4's own lines where the game's would be wrong (host/gen4.c), then logged */
extern u32 colo_gen4_message(u32 message);
extern s32 __real_winMsgOpenFight(u32 message, u32 wait, u8 pause);
s32 __wrap_winMsgOpenFight(u32 message, u32 wait, u8 pause)
{
    extern void colo_battle_msg_read(u32 message, u32 wait);
    message = colo_gen4_message(message);
    log_message(message);
    s32 opened = __real_winMsgOpenFight(message, wait, pause);
    colo_battle_msg_read(message, wait);   /* (host/battlespeed.c: read, it needn't stay up) */
    return opened;
}
extern s32 __real_winMsgOpenFightNoWait(u32 message, u32 wait, u8 pause);
s32 __wrap_winMsgOpenFightNoWait(u32 message, u32 wait, u8 pause)
{
    message = colo_gen4_message(message);
    log_message(message);
    return __real_winMsgOpenFightNoWait(message, wait, pause);
}
