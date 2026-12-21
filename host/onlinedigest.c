/* The battle's state as a digest, which both games of an online battle compare at each choice, beside CHECK.
 *
 * CHECK (host/online.c, host/xd/online.c) is the battle's random state and its count of draws: it sees two battles
 * part only once they draw differently. A difference that draws nothing differently goes past it: a damage
 * roll's result (XD's Low Kick in kilograms against Colosseum's in pounds gave 43 and 84 with CHECK agreeing), an
 * ability or held item that does a little more in one game. So each game also hashes what a player can see of the
 * battle, at the same point as CHECK, and the other game compares it with its own (an act or irekae line's " d=").
 *
 * What is in it, in this order (each value as a 32-bit word, hashed by FNV-1a, so that both games and every machine
 * get the same digest of the same state):
 * - each side (0, the host's, then 1), in it:
 *   - its conditions (side joutai 0x48 Reflect, 0x49 Light Screen, 0x4A Spikes, 0x4B Safeguard, 0x4C Mist, 0x4D),
 *     each as whether it's on and, when it is, its turns (kaisuu), the turns it has run (nowKaisuu) and its count
 *     (Spikes' layers);
 *   - each of its trainer's six party places (fightTrainer_GetFightPokemonPtr, benched and fainted ones too): the
 *     species, HP, max HP, held item, fainted, and the major status (pokemonGetJoutaiDataId: 3 poison, 4 bad poison,
 *     5 paralysis, 6 burn, 7 freeze, 8 sleep), and for sleep its turns and the turns slept, for bad poison its count;
 *   - each Pokemon out (slots 0 and 1): which party place it is, its seven stat stages (pokemonGetStatus 0xE6 to 0xEC:
 *     Attack, Defense, Sp. Atk, Sp. Def, Speed, accuracy, evasion; 6 is none), its two types and ability as the battle
 *     has them now (0xFF, 0x100: Conversion, Trace), its turns out (0xED), its Substitute's HP, and each of its
 *     conditions (fight-out joutai 0x09 to 0x3C: confusion 0x09, Leech Seed, Focus Energy 0x0F, Foresight 0x19,
 *     charging and Dig/Fly/Dive 0x1F to 0x21, Charge 0x24, Ingrain 0x25, Stockpile 0x2D, Flash Fire 0x3A, and the
 *     rest the table has), as its id, turns, turns run, count and its move (the condition's idBuff: Disable's, Encore's);
 * - the field: the weather (fightFloorGetNowTenkouDataId, before Cloud Nine: 1 sun, 2 rain, 3 sandstorm, 4 hail),
 *   whether it is an ability's (for good) and the turns of a move's.
 *
 * Species, items and the conditions' moves are Colosseum's numbers in both (XD's later generation's are its own, past
 * its rows, host/mechanics.c). Both games read it through the same accessors, by ids that mean the same in both: the joutai table (rows of 0x14
 * bytes, in each main.dol) is identical in the two discs from 0 to 0x4E, and the stat, type and ability fields are the same
 * pokemonGetStatus ids in both. The functions' names differ (the two decomps named them apart), so each game's are
 * below. Left out:
 * - the weather's own joutai ids: XD put Shadow Sky at 0x52 (Colosseum's hail), so hail and the moves' weathers are
 *   one id later in XD. The weather goes in as fightFloorGetNowTenkouDataId's number, and its turns by each game's id;
 * - joutai 0x3D and 0x3E (Colosseum's Hyper Mode, XD's Reverse Mode and the like): Shadow Pokemon's, which an online
 *   battle doesn't have, and which mean a different thing in each game;
 * - the trainer's conditions (joutai 0x3F to 0x47) and each condition's user and its 32-bit buffer (some hold game
 *   addresses, which differ between the games);
 * - PP: both games keep it, but the digest is what a battle's outcome turns on, and a difference in PP shows up as a
 *   different move or Struggle before long;
 * - a Transformed Pokemon's copied stats.
 *
 * The digest is only made online, at each choice (the games' online.c), never in a single-player battle. */
#include "onlinedigest.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern gptr fightFloorGetValidFightSidePtr(u32 floor, u32 side);
extern gptr fightSideGetValidFightTrainerPtr(gptr side, u32 index);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr trainer, u32 slot);
extern gptr fightTrainer_GetFightPokemonPtr(gptr trainer, u32 index);
extern gptr fightPokemonGetPokemonPtr(gptr fight_pokemon);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern u32 pokemonGetJoutaiDataId(gptr pokemon);

/* (A condition's turns and the turns it has run are one byte in both games, 0xFF for "until something ends it"; the
 * accessors give them at different widths, Colosseum's as 255 and XD's as -1, so each is read as that byte, s8.)
 * each game's accessors, by what they do: a condition (joutai) of a Pokemon out, of a Pokemon's major status, of a
 * side, of the field; is it on, its turns (kaisuu), the turns it has run (nowKaisuu), its count, its idBuff */
#if COLO_XD
extern u8 fightOutPokemonIsJoutaiDataId(gptr fop, u32 id);
extern s32 fightOutPokemonGetKaisuuJoutaiDataId(gptr fop, u32 id);
extern s32 fightOutPokemonGetNowKaisuuJoutaiDataId(gptr fop, u32 id);
extern s32 fightOutPokemonGetCountAsJoutaiDataId(gptr fop, u32 id);
extern u16 fightOutPokemonGetIdBuffJoutaiDataId(gptr fop, u32 id);
extern s32 fightOutPokemonGetJoutaiMigawariHp(gptr fop);
extern s32 pokemonGetKaisuuJoutaiDataId(gptr pokemon, u32 id);
extern s32 pokemonGetNowKaisuuJoutaiDataId(gptr pokemon, u32 id);
extern s32 pokemonGetCountAsJoutaiDataId(gptr pokemon, u32 id);
extern u8 fightSideIsJoutaiDataId(gptr side, u32 id);
extern s32 fightSideGetKaisuuJoutaiDataId(gptr side, u32 id);
extern s32 fightSideGetNowKaisuuJoutaiDataId(gptr side, u32 id);
extern s32 fightSideGetCountAsJoutaiDataId(gptr side, u32 id);
extern u8 fightFloorIsJoutaiDataId(gptr floor, u32 id);
extern s8 fightFloorGetKaisuuJoutaiDataId(gptr floor, u32 id);
extern s8 fightFloorGetNowKaisuuJoutaiDataId(gptr floor, u32 id);
extern u8 fightFloorGetNowTenkouDataId(u32 floor, u32 abilities);
static u32 out_is(gptr fop, u32 id) { return fightOutPokemonIsJoutaiDataId(fop, id); }
static s32 out_kaisuu(gptr fop, u32 id) { return (s8)(fightOutPokemonGetKaisuuJoutaiDataId(fop, id)); }
static s32 out_now(gptr fop, u32 id) { return (s8)(fightOutPokemonGetNowKaisuuJoutaiDataId(fop, id)); }
static s32 out_count(gptr fop, u32 id) { return fightOutPokemonGetCountAsJoutaiDataId(fop, id); }
static u32 out_move(gptr fop, u32 id) { return fightOutPokemonGetIdBuffJoutaiDataId(fop, id); }
static u32 out_substitute(gptr fop) { return (u32)fightOutPokemonGetJoutaiMigawariHp(fop); }
static s32 status_kaisuu(gptr p, u32 id) { return (s8)(pokemonGetKaisuuJoutaiDataId(p, id)); }
static s32 status_now(gptr p, u32 id) { return (s8)(pokemonGetNowKaisuuJoutaiDataId(p, id)); }
static s32 status_count(gptr p, u32 id) { return pokemonGetCountAsJoutaiDataId(p, id); }
static u32 side_is(gptr side, u32 id) { return fightSideIsJoutaiDataId(side, id); }
static s32 side_kaisuu(gptr side, u32 id) { return (s8)(fightSideGetKaisuuJoutaiDataId(side, id)); }
static s32 side_now(gptr side, u32 id) { return (s8)(fightSideGetNowKaisuuJoutaiDataId(side, id)); }
static s32 side_count(gptr side, u32 id) { return fightSideGetCountAsJoutaiDataId(side, id); }
static u32 floor_is(u32 id) { return fightFloorIsJoutaiDataId(0, id); }
static s32 floor_kaisuu(u32 id) { return (s8)(fightFloorGetKaisuuJoutaiDataId(0, id)); }
static s32 floor_now(u32 id) { return (s8)(fightFloorGetNowKaisuuJoutaiDataId(0, id)); }
static u32 weather_now(void) { return fightFloorGetNowTenkouDataId(0, 0); }
/* the field's joutai for a weather (fightFloorGetNowTenkouDataId's order): an ability's, which lasts, and a move's */
static const u8 weather_lasting[5] = { 0, 0x4F, 0x50, 0x51, 0 };
static const u8 weather_move[5] = { 0, 0x54, 0x55, 0x56, 0x53 };
/* species, items and moves by Colosseum's numbers, which are XD's up to the third generation's (host/mechanics.c): a
 * later generation's are numbered on past XD's own rows */
extern u32 colo_rules_species(u32 species);
extern u32 colo_rules_item(u32 item);
extern u32 colo_rules_move(u32 move);
static u32 wire_species(u32 species) { return colo_rules_species(species); }
static u32 wire_item(u32 item) { return colo_rules_item(item); }
/* (a condition's idBuff, a move's for Disable and Encore: only a later generation's is renumbered, past XD's Shadow
 * moves, which an online battle has none of, so that any other value reads as it did) */
static u32 wire_move(u32 move) { return move >= 375 ? colo_rules_move(move) : move; }
#else
extern s16 fightOutPokemonIsPokemonJoutaiDataId(gptr fop, u32 id);
extern s16 fn_80202234(gptr fop, u32 id);   /* the condition's turns (kaisuu) */
extern s16 fn_80202108(gptr fop, u32 id);   /* the turns it has run (nowKaisuu, statusGetJoutai05) */
extern s16 fightOutPokemonGetPokemonJoutaiStack(gptr fop, u32 id);
extern u16 fightOutPokemonGetPokemonJoutai0C(gptr fop, u32 id);
extern u8 fightOutPokemonGetJoutaiMigawariHp(gptr fop);
extern s32 pokemonGetJoutaiKaisuu(gptr pokemon, u32 id);
extern s32 fn_8012182C(gptr pokemon, u32 id);   /* a Pokemon's status's nowKaisuu */
extern s32 pokemonGetJoutaiStack(gptr pokemon, u32 id);
extern u32 fightSideIsJoutaiDataId(gptr side, u32 id);
extern u32 fightSideGetKaisuuJoutaiDataId(gptr side, u32 id);
extern u32 fightSideGetNowKaisuuJoutaiDataId(gptr side, u32 id);
extern u32 fightSideGetCountAsJoutaiDataId(gptr side, u32 id);
extern u32 fightFloorIsJoutaiDataId(gptr floor, u32 id);
extern u32 fightFloorGetKaisuuJoutaiDataId(gptr floor, u32 id);
extern u32 fightFloorGetNowKaisuuJoutaiDataId(gptr floor, u32 id);
extern s32 fightFloorGetNowTenkouDataId(gptr floor, u32 abilities);
static u32 out_is(gptr fop, u32 id) { return (u32)(u16)fightOutPokemonIsPokemonJoutaiDataId(fop, id); }
static s32 out_kaisuu(gptr fop, u32 id) { return (s8)(fn_80202234(fop, id)); }
static s32 out_now(gptr fop, u32 id) { return (s8)(fn_80202108(fop, id)); }
static s32 out_count(gptr fop, u32 id) { return fightOutPokemonGetPokemonJoutaiStack(fop, id); }
static u32 out_move(gptr fop, u32 id) { return fightOutPokemonGetPokemonJoutai0C(fop, id); }
static u32 out_substitute(gptr fop) { return fightOutPokemonGetJoutaiMigawariHp(fop); }
static s32 status_kaisuu(gptr p, u32 id) { return (s8)(pokemonGetJoutaiKaisuu(p, id)); }
static s32 status_now(gptr p, u32 id) { return (s8)(fn_8012182C(p, id)); }
static s32 status_count(gptr p, u32 id) { return pokemonGetJoutaiStack(p, id); }
static u32 side_is(gptr side, u32 id) { return fightSideIsJoutaiDataId(side, id) & 0xFF; }
static s32 side_kaisuu(gptr side, u32 id) { return (s8)((s32)fightSideGetKaisuuJoutaiDataId(side, id)); }
static s32 side_now(gptr side, u32 id) { return (s8)((s32)fightSideGetNowKaisuuJoutaiDataId(side, id)); }
static s32 side_count(gptr side, u32 id) { return (s32)fightSideGetCountAsJoutaiDataId(side, id); }
static u32 floor_is(u32 id) { return fightFloorIsJoutaiDataId(0, id) & 0xFF; }
static s32 floor_kaisuu(u32 id) { return (s8)((s32)fightFloorGetKaisuuJoutaiDataId(0, id)); }
static s32 floor_now(u32 id) { return (s8)((s32)fightFloorGetNowKaisuuJoutaiDataId(0, id)); }
static u32 weather_now(void) { return (u32)fightFloorGetNowTenkouDataId(0, 0) & 0xFF; }
static const u8 weather_lasting[5] = { 0, 0x4F, 0x50, 0x51, 0 };
static const u8 weather_move[5] = { 0, 0x53, 0x54, 0x55, 0x52 };
#define wire_species(species) (species)
#define wire_item(item) (item)
#define wire_move(move) (move)
#endif

enum { STATUS_BAD_POISON = 4, STATUS_SLEEP = 8 };
enum { SIDE_FIRST = 0x48, SIDE_LAST = 0x4D, OUT_FIRST = 0x09, OUT_LAST = 0x3C, PARTY = 6 };
enum { F_SPECIES = 0x6E, F_FAINTED = 0x7B, F_ITEM = 0x82, F_HP = 0x83, F_MAX_HP = 0x87, F_MOTO_FIGHT_POKEMON = 0xD5,
       F_FIGHT_POKEMON = 0xD6, F_STAGE_FIRST = 0xE6, F_STAGE_LAST = 0xEC, F_TURNS_OUT = 0xED, F_TYPE = 0xFF, F_ABILITY = 0x100 };

typedef struct { u32 hash; char* text; size_t at; } Feed;

static void word(Feed* f, u32 value)
{
    for (int i = 0; i < 4; i++) { f->hash ^= (value >> (8 * i)) & 0xFF; f->hash *= 16777619u; }
}

static void say(Feed* f, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void say(Feed* f, const char* fmt, ...)
{
    if (f->at >= DIGEST_TEXT - 1) return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(f->text + f->at, DIGEST_TEXT - f->at, fmt, args);
    va_end(args);
    if (n > 0) f->at += (size_t)n < DIGEST_TEXT - f->at ? (size_t)n : DIGEST_TEXT - 1 - f->at;
}

static u32 field(gptr p, u32 id, u32 index) { return pokemonGetStatus(p, 0, id, index); }

static void party_place(Feed* f, gptr trainer, u32 m)
{
    gptr fp = fightTrainer_GetFightPokemonPtr(trainer, m);
    gptr p = fp ? fightPokemonGetPokemonPtr(fp) : 0;
    if (!p) { word(f, 0xFFFFFFFFu); say(f, " %u:-", m + 1); return; }
    u32 species = wire_species(field(p, F_SPECIES, 0) & 0xFFFF), hp = field(p, F_HP, 0) & 0xFFFF, max = field(p, F_MAX_HP, 0) & 0xFFFF;
    u32 item = wire_item(field(p, F_ITEM, 0) & 0xFFFF), fainted = field(p, F_FAINTED, 0) & 0xFF, status = pokemonGetJoutaiDataId(p);
    word(f, species); word(f, hp); word(f, max); word(f, item); word(f, fainted); word(f, status);
    say(f, " %u:#%u %u/%u i%u", m + 1, species, hp, max, item);
    if (fainted) say(f, " fnt");
    if (status) say(f, " st%u", status);
    /* the counters the games keep alike: sleep's turns and those it has slept, bad poison's count. Colosseum keeps
     * other statuses' turns as 255 and XD as 0, which nothing reads */
    if (status == STATUS_SLEEP) {
        s32 k = status_kaisuu(p, status), n = status_now(p, status);
        word(f, (u32)k); word(f, (u32)n);
        say(f, "(%d/%d)", k, n);
    } else if (status == STATUS_BAD_POISON) {
        s32 c = status_count(p, status);
        word(f, (u32)c);
        say(f, "(%d)", c);
    }
}

static int place_of(gptr trainer, gptr fop)
{
    gptr fp = (gptr)field(fop, F_MOTO_FIGHT_POKEMON, 0);
    if (!fp) fp = (gptr)field(fop, F_FIGHT_POKEMON, 0);
    for (u32 m = 0; m < PARTY; m++) if (fp && fightTrainer_GetFightPokemonPtr(trainer, m) == fp) return (int)m + 1;
    return 0;
}

static void out_pokemon(Feed* f, gptr trainer, u32 slot)
{
    gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
    if (!fop) { word(f, 0xFFFFFFFFu); say(f, " | out%u -", slot); return; }
    int place = place_of(trainer, fop);
    word(f, (u32)place);
    say(f, " | out%u %d [", slot, place);
    for (u32 id = F_STAGE_FIRST; id <= F_STAGE_LAST; id++) {
        u32 stage = field(fop, id, 0) & 0xFF;
        word(f, stage); say(f, id == F_STAGE_FIRST ? "%u" : " %u", stage);
    }
    u32 t0 = field(fop, F_TYPE, 0) & 0xFFFF, t1 = field(fop, F_TYPE, 1) & 0xFFFF, ability = field(fop, F_ABILITY, 0) & 0xFFFF;
    u32 turns = field(fop, F_TURNS_OUT, 0) & 0xFFFF, sub = out_substitute(fop);
    word(f, t0); word(f, t1); word(f, ability); word(f, turns); word(f, sub);
    say(f, "] t%u/%u a%u o%u", t0, t1, ability, turns);
    if (sub) say(f, " sub%u", sub);
    for (u32 id = OUT_FIRST; id <= OUT_LAST; id++) {
        if (out_is(fop, id) != 1) continue;
        s32 k = out_kaisuu(fop, id), n = out_now(fop, id), c = out_count(fop, id);
        u32 move = wire_move(out_move(fop, id));
        word(f, id); word(f, (u32)k); word(f, (u32)n); word(f, (u32)c); word(f, move);
        say(f, " j%02x(%d/%d/%d", id, k, n, c);
        if (move) say(f, " m%u", move);
        say(f, ")");
    }
    word(f, 0);   /* the end of its conditions */
}

void colo_digest_make(ColoDigest* d)
{
    Feed f = { 2166136261u, d->text, 0 };
    d->text[0] = 0;
    for (int s = 0; s < 2; s++) {
        gptr side = fightFloorGetValidFightSidePtr(0, (u32)s);
        gptr trainer = side ? fightSideGetValidFightTrainerPtr(side, 0) : 0;
        say(&f, "%sside %d:", s ? "\n" : "", s);
        for (u32 id = SIDE_FIRST; id <= SIDE_LAST; id++) {
            u32 on = side ? side_is(side, id) == 1 : 0;
            word(&f, on);
            if (!on) continue;
            s32 k = side_kaisuu(side, id), n = side_now(side, id), c = side_count(side, id);
            word(&f, (u32)k); word(&f, (u32)n); word(&f, (u32)c);
            say(&f, " j%02x(%d/%d/%d)", id, k, n, c);
        }
        if (!trainer) { word(&f, 0xFFFFFFFFu); say(&f, " no trainer"); continue; }
        for (u32 m = 0; m < PARTY; m++) party_place(&f, trainer, m);
        for (u32 slot = 0; slot < 2; slot++) out_pokemon(&f, trainer, slot);
    }
    u32 weather = weather_now();
    u32 lasting = weather < 5 && weather_lasting[weather] ? floor_is(weather_lasting[weather]) == 1 : 0;
    u32 move = weather < 5 && weather_move[weather] ? floor_is(weather_move[weather]) == 1 : 0;
    s32 k = move ? floor_kaisuu(weather_move[weather]) : -1, n = move ? floor_now(weather_move[weather]) : -1;
    word(&f, weather); word(&f, lasting); word(&f, move); word(&f, (u32)k); word(&f, (u32)n);
    say(&f, "\nfield: weather %u%s", weather, lasting ? " lasting" : "");
    if (move) say(&f, " move (%d/%d)", k, n);
    d->hash = f.hash;
}

void colo_digest_log(const ColoDigest* d, const char* what)
{
    const char* at = d->text;
    while (*at) {
        size_t n = strcspn(at, "\n");
        colo_log("online: state %s %08x %.*s\n", what, d->hash, (int)n, at);
        at += n;
        if (*at == '\n') at++;
    }
}

int colo_digest_parse(const char* line, u32* out)
{
    const char* at = strstr(line, " d=");
    unsigned value;
    if (!at || sscanf(at + 3, "%8x", &value) != 1) return 0;
    *out = value;
    return 1;
}
