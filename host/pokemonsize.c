/* A Pokemon's size, a port feature: every Pokemon has one of seven sizes, and within it a scale of its own, so its
 * battle model is drawn anywhere from 0.30x to 2.00x its species' size, in hundredths (171 scales: a Normal Pokemon
 * can be 0.92x, or 1.04x). Normal is 0.85x to 1.15x, around 1x, and the three sizes either side of it share the rest
 * of their side evenly, 18 hundredths each below and 28 each above, besides the ends' own 0.30x and 2.00x (FIRST):
 *   Minuscule   Tiny        Small       Normal      Big         Humongous   Gigantic
 *   0.30-0.48x  0.49-0.66x  0.67-0.84x  0.85-1.15x  1.16-1.43x  1.44-1.71x  1.72-2.00x
 *   1%          3%          11%         70%         11%         3%          1%
 * (ODDS, out of 1000). Within its size a Pokemon's scale follows a bell curve that runs on through all seven (CURVE
 * below): scales nearer 1x are likelier than those further out, smoothly, with no step where one size meets the next.
 * Each hundredth has the curve's share within half a hundredth of it. The very ends have names and odds of their own,
 * for the players who hunt them: 0.30x is Microscopic and 2.00x Gargantuan, each 1 in 1,000, taken from
 * Minuscule's and Gigantic's 1%, whose other scales share the 0.9% left.
 *
 * Where it comes from: a random roll when the game makes the Pokemon (colo_pokemon_size_roll, from the pokemonCreate
 * wraps: host/randomizer.c, host/xd/packs.c), or the size the launcher's Pokemon editor gave it, kept with the Pokemon
 * either way (SIZE_AT: three bytes the games keep with it and never use, just before host/pokemonlook.c's variant:
 * Colosseum's 0x132-0x134 of its 0x138, which can hold leftover memory, XD's 0xBE-0xC0 of its 0xC4, in its unk5):
 * 'S' 'Z' then the scale in hundredths, LOWEST to HIGHEST. A Pokemon without them has the size its personality
 * (status 0x6F) gives it: those made before sizes were rolled, and traded ones, keep theirs, with nothing to convert.
 * So do, made now:
 *   - a Shadow Pokemon (unroll): the game makes it again at every meeting until it is snagged, and
 *     keeps its personality, so its size stays with it too.
 *   - a lockstep battle's Pokemon, online or together: both games make them, and have to draw them alike (a Story
 *     party's bring the sizes their save keeps, in their member lines: host/online.c).
 *   - any Pokemon made while playing together (host/netcoop.c): both games play the same scenes, a gift's included,
 *     and share one save, so they can't each roll their own.
 * An editor that changes the personality (a new nature or shininess) writes a personality's size down first, so that
 * keeps it too. The roll draws from a stream of the port's own, so the game's random numbers, and every battle and
 * online check with them, are as they were. A personality's size is taken from all 32 of its bits mixed (murmur3's
 * finaliser), as its nature, gender, ability and shininess come from those bits too. A Pokemon that Transforms takes
 * its target's size with its look: that of the Pokemon out whose personality it copies (copied_hundredths).
 *
 * The personality's size is in whole numbers, so the launcher (src/pokemon-size.js) works it out to the same
 * hundredth: the hash picks a size at ODDS and a place k in its share of them (ODDS[size] * 1000 places), and START
 * says where each hundredth's places begin. START is CURVE's (below) as the port first worked it out in floats, made
 * once by tools/pokemon_size_table.c, so every Pokemon has the size it had then; change it with ODDS or CURVE.
 *
 * How it is drawn: the size belongs to the battle model (its GSmodel), not to the scale the game gives the model. The
 * game sets that scale itself, from nothing, in the animations of coming out of the ball and of fainting, so a size
 * folded into it was lost there. Instead the joint gets the model's scale times colo_model_size wherever the game
 * copies the one to the other (below): whatever scale the game gives the model, it is drawn at its Pokemon's size.
 *
 * Hooks:
 *   - XD (patches/series-xd/701-xd-pokemon-size.patch): pokemonCreateSequence, which makes a battle Pokemon's model,
 *     fightOutPokemonCreateSequence, which makes it again when it changes form (Mega Evolution, Castform, Transform),
 *     and fightGSfloorPopData, which makes them again when a battle rebuilds its floor: colo_pokemon_size_model and
 *     (the latter two, with the battle Pokemon) colo_pokemon_size_fight_out say whose model it is.
 *     modelUpdateTransform: colo_model_size. GSmodelFree: colo_model_size_forget.
 *   - Colosseum (patches/series/701-pokemon-size.patch): the same three battle loaders, pokemonCreateSequence
 *     (colo_pokemon_size_sequence), fightOutPokemonCreateSequence and fightGSfloorPopData (colo_pokemon_size_fight_out),
 *     say whose model fn_801DE190 loaded. Models outside battle
 *     (the summary screen, evolution, purification) are left at their species' size. Colosseum has no per-frame copy
 *     of the scale: GSmodelSetScale and modelSetScl write the joint's scale themselves, so they multiply by
 *     colo_model_size, and size_model sets the model's scale again once it is sized. GSmodelFree: colo_model_size_forget.
 *
 * Off unless COLO_POKEMON_SIZES=1 (the launcher's Pokemon sizes switch): off, every Pokemon is drawn at its species'
 * size. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern u32 pokemonGetStatus(gptr pokemon, s32 a, s32 what, s32 b);
extern gptr fightOutPokemonGetPokemonPtr(gptr fight_out);
extern void fightOutPokemonGetRndStatus(gptr fight_out, u32* personality, u32* other);   /* the personality it is drawn with */
extern u32 VIGetRetraceCount(void);
extern int colo_online_enabled(void);
extern int colo_netcoop_on(void);
extern gptr fightFloorGetValidFightSidePtr(u32 floor, u32 side);
extern gptr fightSideGetValidFightTrainerPtr(gptr side, u32 trainer);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr trainer, u32 slot);
extern gptr colo_gen6_illusion_pokemon(gptr fight_out);   /* the one it looks like with Illusion, else 0 */
extern void msgctrlSetValue(u32 slot, u32 value);
extern u32 GSmsgGetRect(u32 key);   /* a message's width (<< 16) and height */
extern const char* colo_language_code(void);
extern void winSpriteDrawTexture(gptr window, gptr sprite);
#if COLO_XD
extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
extern u32 menuSubCalcColor(gptr window, gptr sprite);
extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
enum { SIZE_AT = 0xBE };
#else
extern gptr wazaSequenceOwnerGetModel(gptr seq);
extern gptr GSmodelGetScalePtr(gptr model);
extern void GSmodelSetScale(gptr model, gptr scale);
enum { SIZE_AT = 0x132 };
extern s32 GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key);
extern gptr menuSpriteBiosGetPtr(u32 id);
extern void windowDrawSprite2(s16 x, s16 y, s16 w, s16 h, u32 color, gptr window, s32 sprite, u32 flags);
#endif

enum { SIZE_COUNT = 7, MAX_SIZED = 32, LOWEST = 30, HIGHEST = 200,   /* the scales' ends, in hundredths */
       SIZE_MARK0 = 'S', SIZE_MARK1 = 'Z' };
/* each size's first scale, in hundredths, and one past the last */
static const u8 FIRST[SIZE_COUNT + 1] = {LOWEST, 49, 67, 85, 116, 144, 172, HIGHEST + 1};
static const u16 ODDS[SIZE_COUNT] = {10, 30, 110, 700, 110, 30, 10};   /* out of 1000 */
/* the first of its size's places each hundredth has, LOWEST to HIGHEST (tools/pokemon_size_table.c): CURVE, with LOWEST
 * and HIGHEST each 1 in 1000 of all Pokemon (their size's first or last 1000 places) */
static const u32 START[HIGHEST - LOWEST + 1] = {   /* within its size's places */
    0, 1000, 1220, 1460, 1723, 2010, 2325, 2668, 3042, 3450, 3893, 4376,
    4899, 5468, 6084, 6751, 7472, 8252, 9093, 0, 879, 1814, 2808, 3866,
    4992, 6194, 7478, 8850, 10321, 11898, 13594, 15420, 17390, 19518, 21824, 24324,
    27042, 0, 3176, 6539, 10107, 13898, 17936, 22247, 26860, 31806, 37124, 42852,
    49037, 55729, 62982, 70857, 79422, 88747, 98912, 0, 12314, 26139, 41542, 58572,
    77262, 97621, 119629, 143236, 168357, 194870, 222619, 251411, 281026, 311217, 341721, 372263,
    402570, 432372, 461421, 489485, 516367, 541899, 565950, 588424, 609260, 628429, 645931, 661789,
    676047, 688762, 0, 9991, 18990, 27100, 34418, 41028, 47009, 52431, 57358, 61847,
    65948, 69709, 73170, 76371, 79344, 82120, 84728, 87192, 89536, 91780, 93943, 96042,
    98092, 100107, 102098, 104075, 106047, 108020, 0, 1931, 3759, 5490, 7131, 8687,
    10164, 11568, 12902, 14172, 15380, 16532, 17631, 18679, 19680, 20637, 21552, 22428,
    23267, 24071, 24842, 25581, 26291, 26972, 27627, 28256, 28860, 29442, 0, 592,
    1155, 1691, 2202, 2688, 3151, 3590, 4008, 4405, 4783, 5141, 5480, 5802,
    6108, 6397, 6671, 6931, 7177, 7409, 7629, 7837, 8033, 8219, 8394, 8559,
    8715, 8862, 9000
};

/* the battle models drawn at their Pokemon's size (a battle has at most eight Pokemon models at once) */
static struct { gptr model; f32 scale; } sized[MAX_SIZED];

static int sizes_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_POKEMON_SIZES"); on = e && atoi(e) != 0; }
    return on;
}

/* The bell curve (CURVE): how many Pokemon in 1 are at most a scale, a normal distribution's share at z(scale) standard
 * deviations. At the bounds between sizes z is where ODDS put it (1% at most 0.485x: z there is -2.326), and between
 * them it runs on smoothly (a monotone cubic through those points), so the curve passes through every size's odds
 * exactly and its slope, how likely each scale is, has no step. Beyond the outermost bounds z runs on straight, out to
 * 0.3x and 2x (Minuscule's and Gigantic's 1% are their own, so the curve needn't reach 0 and 1 there). START holds it. */

/* the scale a personality gives, in hundredths: a size at ODDS, then the hundredth its place k among the size's
 * ODDS[size] * 1000 places falls on */
static u32 hundredths_from(u32 personality)
{
    u32 h = personality;   /* murmur3's finaliser: every bit of the personality moves every bit of h */
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    u32 roll = h % 1000, size = 0;
    while (roll >= ODDS[size]) roll -= ODDS[size++];
    const u32 k = roll * 1000 + h / 1000 % 1000;   /* (the roll made finer by bits it did not take) */
    u32 v = FIRST[size];
    while (v + 1 < FIRST[size + 1] && k >= START[v + 1 - LOWEST]) v++;
    return v;
}

/* the size kept with `pokemon` (SIZE_AT: rolled, or the editor's), in hundredths; 0 for none */
static u32 stored_hundredths(gptr pokemon)
{
    if (!pokemon || rd8(pokemon + SIZE_AT) != SIZE_MARK0 || rd8(pokemon + SIZE_AT + 1) != SIZE_MARK1) return 0;
    const u32 v = rd8(pokemon + SIZE_AT + 2);
    return v >= LOWEST && v <= HIGHEST ? v : 0;
}

/* `pokemon`'s scale in hundredths: the one kept with it, else the one `personality` gives (the personality it is drawn with) */
static u32 hundredths_of(gptr pokemon, u32 personality)
{
    const u32 stored = stored_hundredths(pokemon);
    return stored ? stored : hundredths_from(personality);
}

/* `pokemon`'s own scale in hundredths, with its own personality */
static u32 own_hundredths(gptr pokemon) { return hundredths_of(pokemon, pokemonGetStatus(pokemon, 0, 0x6F, 0)); }

/* give `pokemon` a size as the launcher's Pokemon editor does, in hundredths (0: its personality's again); the test aid
 * COLO_TEST_SIZE (host/evolutions.c) */
void colo_pokemon_set_size(gptr pokemon, u32 hundredths)
{
    if (!pokemon) return;
    const int on = hundredths >= LOWEST && hundredths <= HIGHEST;
    wr8(pokemon + SIZE_AT, on ? SIZE_MARK0 : 0);
    wr8(pokemon + SIZE_AT + 1, on ? SIZE_MARK1 : 0);
    wr8(pokemon + SIZE_AT + 2, on ? (u8)hundredths : 0);
}

/* a new scale at the personality's odds: its rule over a number of the port's own stream (a fixed one with
 * COLO_DETERMINISTIC, so a run repeats) */
static u32 roll_hundredths(void)
{
    static u32 next;
    if (!next) next = colo_det ? 1 : (u32)time(NULL) ^ (VIGetRetraceCount() * 0x9E3779B1u);
    next += 0x9E3779B9u;
    return hundredths_from(next);
}

/* take a size off `pokemon`, leaving its personality's: nothing is written where there is none */
static void unroll(gptr pokemon)
{
    if (stored_hundredths(pokemon)) colo_pokemon_set_size(pokemon, 0);
}

/* the game has just made `pokemon` (pokemonCreate): roll its size. Its bytes can be left over from the Pokemon there
 * before, so without a roll they are cleared */
void colo_pokemon_size_roll(gptr pokemon)
{
    if (!pokemon) return;
    if (sizes_on() && !colo_online_enabled() && !colo_netcoop_on()) colo_pokemon_set_size(pokemon, roll_hundredths());
    else unroll(pokemon);
}

/* the sizes Transformed Pokemon took, for when one's model is made again with its target gone (a floor rebuilt) */
enum { MAX_COPIES = 8 };
static struct { gptr fight_out; u32 personality, hundredths; } copies[MAX_COPIES];
static u32 copies_next;

/* the scale a Transformed `fight_out` takes with the personality it copied: that of the Pokemon out whose personality it
 * is (the one under an Illusion, too), one on the other side first, as a Transform's target mostly is (and a mirror
 * match's twin of it is on its own side); else the one it took last with that personality; else the personality's */
static u32 copied_hundredths(gptr fight_out, u32 personality)
{
    gptr found[2] = {0, 0};
    int own = -1;
    for (u32 side = 0; side < 2; side++) {
        const gptr s = fightFloorGetValidFightSidePtr(0, side);
        for (u32 t = 0; s && t < 2; t++) {
            const gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
            for (u32 k = 0; trainer && k < 2; k++) {
                const gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
                const gptr p = o && o != fight_out ? fightOutPokemonGetPokemonPtr(o) : 0;
                if (o == fight_out) own = (int)side;
                if (p && !found[side] && pokemonGetStatus(p, 0, 0x6F, 0) == personality) found[side] = p;
            }
        }
    }
    const gptr target = own >= 0 && found[1 - own] ? found[1 - own] : found[0] ? found[0] : found[1];
    u32 i = 0;
    while (i < MAX_COPIES && !(copies[i].fight_out == fight_out && copies[i].personality == personality)) i++;
    if (!target) return i < MAX_COPIES ? copies[i].hundredths : hundredths_from(personality);
    if (i == MAX_COPIES) i = copies_next, copies_next = (copies_next + 1) % MAX_COPIES;
    copies[i].fight_out = fight_out;
    copies[i].personality = personality;
    return copies[i].hundredths = hundredths_of(target, personality);
}

void colo_model_size_forget(gptr model)
{
    for (int i = 0; i < MAX_SIZED; i++) if (sized[i].model == model) sized[i].model = 0;
}

/* draw `model` at this scale, in hundredths, from now on */
static void size_model(gptr model, u32 hundredths)
{
    if (!model) return;
    colo_model_size_forget(model);
    if (!sizes_on()) return;
    f32 scale = hundredths / 100.0f;
    for (int i = 0; i < MAX_SIZED; i++) {
        if (sized[i].model) continue;
        sized[i].model = model;
        sized[i].scale = scale;
#if !COLO_XD
        GSmodelSetScale(model, GSmodelGetScalePtr(model));   /* its joint is drawn at its size from now, not at its next scale */
#endif
        return;
    }
}

/* a Pokemon made a Shadow Pokemon keeps its personality's size (the game calls this as it makes one for a battle) */
extern void __real_pokemonSetDarkPokemonStatus(gptr pokemon, u32 id);
void __wrap_pokemonSetDarkPokemonStatus(gptr pokemon, u32 id)
{
    __real_pokemonSetDarkPokemonStatus(pokemon, id);
    if (id & 0xFFFF) unroll(pokemon);
}

/* a Pokemon read from a GBA game has its personality's size: the game fills the fields it knows of a Pokemon that may have
 * held another (the trainer it traded with, read again), and would leave that one's size */
#if COLO_XD
extern void __real_gbaPokemonToGC(gptr pokemon, gptr gba);
void __wrap_gbaPokemonToGC(gptr pokemon, gptr gba)
{
    __real_gbaPokemonToGC(pokemon, gba);
    unroll(pokemon);
}
#else
extern void __real_pokeconvPokemonFromGBA(gptr pokemon, gptr gba);
void __wrap_pokeconvPokemonFromGBA(gptr pokemon, gptr gba)
{
    __real_pokeconvPokemonFromGBA(pokemon, gba);
    unroll(pokemon);
}
#endif

#if COLO_XD
/* `model` is `pokemon`'s battle model */
void colo_pokemon_size_model(gptr model, gptr pokemon)
{
    if (pokemon) size_model(model, own_hundredths(pokemon));
    else colo_model_size_forget(model);
}
#else
/* `sequence` is the model fn_801DE190 just loaded for `pokemon` */
void colo_pokemon_size_sequence(gptr sequence, gptr pokemon)
{
    if (sequence && pokemon) size_model(wazaSequenceOwnerGetModel(sequence), own_hundredths(pokemon));
}
#endif

/* `model` (Colosseum: the sequence fn_801DE190 loaded) is `fight_out`'s, drawn with the personality it has now (its
 * Transform target's, transformed), or as the one it looks like with Illusion, whose size it has too */
void colo_pokemon_size_fight_out(gptr model, gptr fight_out)
{
#if !COLO_XD
    model = model ? wazaSequenceOwnerGetModel(model) : 0;
#endif
    if (!model || !fight_out) return;
    if (!sizes_on()) { colo_model_size_forget(model); return; }
    const gptr disguise = colo_gen6_illusion_pokemon(fight_out);
    if (disguise) { size_model(model, own_hundredths(disguise)); return; }
    u32 personality = 0, other = 0;
    fightOutPokemonGetRndStatus(fight_out, &personality, &other);
    personality = __builtin_bswap32(personality);   /* (the game writes it as it keeps everything, big-endian) */
    const gptr own = fightOutPokemonGetPokemonPtr(fight_out);
    size_model(model, own && pokemonGetStatus(own, 0, 0x6F, 0) == personality ? hundredths_of(own, personality)
                                                                               : copied_hundredths(fight_out, personality));
}

/* ---- the summary ----
 * A Pokemon's model keeps its species' size there, so its size is named: XD's first page has a SIZE row, Colosseum's
 * ribbons page a SIZE box (both below). The words are strings in the game's characters, given to a message as its
 * {37}. With sizes off neither is there. They name the Pokemon's size, or at the very ends of the scales the names of
 * their own: MICROSCOPIC at 0.30x and GARGANTUAN at 2.00x. They are in the language pack's language (host/language.c),
 * English without one or for a pack WORDS hasn't. */
enum { LABEL_RGB = 0xFFAD00 };  /* the labels' orange, in both games */

typedef struct {
    const char *code, *label, *name[SIZE_COUNT + 2];   /* name: size + 1; the ends' own first and last */
} Words;
static const Words WORDS[] = {   /* a name fits in 10 of the font's widest capitals: the row runs off the screen's edge */
    {"", "SIZE", {"MICROSCOPIC", "MINUSCULE", "TINY", "SMALL", "NORMAL", "BIG", "HUMONGOUS", "GIGANTIC", "GARGANTUAN"}},
    {"fr", "TAILLE", {"INFIME", "MINUSCULE", "TOUT PETIT", "PETIT", "NORMAL", "GRAND", "ÉNORME", "GÉANT", "COLOSSAL"}},
    {"de", "GRÖSSE", {"MINIMAL", "WINZIG", "SEHR KLEIN", "KLEIN", "NORMAL", "GROSS", "RIESIG", "GIGANTISCH", "KOLOSSAL"}},
    {"es", "TAMAÑO", {"ÍNFIMO", "MINÚSCULO", "DIMINUTO", "PEQUEÑO", "NORMAL", "GRANDE", "ENORME", "GIGANTE", "COLOSAL"}},
    {"it", "TAGLIA", {"INFIMO", "MINUSCOLO", "MINUTO", "PICCOLO", "NORMALE", "GRANDE", "ENORME", "GIGANTESCO", "COLOSSALE"}},
};

/* the language's words, found the first time (the pack is the same all game) */
static const Words* words(void)
{
    static const Words* found;
    if (found) return found;
    const char* code = colo_language_code();
    for (u32 i = 1; i < sizeof WORDS / sizeof WORDS[0]; i++)
        if (!strcmp(code, WORDS[i].code)) return found = &WORDS[i];
    return found = &WORDS[0];
}

/* `s` (UTF-8, one- and two-byte) in the game's characters (UTF-16, big-endian), in memory of the port's own, made the
 * first time into *made */
static gptr game_string(gptr* made, const char* s)
{
    if (*made) return *made;
    gptr t = colo_low_alloc(2 * ((u32)strlen(s) + 1));
    if (!t) return 0;
    u32 n = 0;
    for (; *s; s++) {
        u32 c = (u8)*s;
        if ((c & 0xE0) == 0xC0 && s[1]) c = (c & 0x1F) << 6 | ((u8)*++s & 0x3F);
        wr16(t + 2 * n++, (u16)c);
    }
    wr16(t + 2 * n, 0);
    return *made = t;
}

/* the size (0 to SIZE_COUNT - 1) a scale in hundredths is */
static u32 size_of(u32 hundredths)
{
    u32 size = 0;
    while (hundredths >= FIRST[size + 1]) size++;
    return size;
}

/* the name of `pokemon`'s size ("BIG"); 0 with sizes off */
static gptr size_name(gptr pokemon)
{
    static gptr text[SIZE_COUNT + 2];
    if (!sizes_on() || !pokemon) return 0;
    const u32 hundredths = own_hundredths(pokemon);
    const u32 name = hundredths == LOWEST ? 0 : hundredths == HIGHEST ? SIZE_COUNT + 1 : size_of(hundredths) + 1;
    return game_string(&text[name], words()->name[name]);
}

#if COLO_XD
/* ---- XD's summary ----
 * series-xd's 850-xd-pokemon-size-summary.patch has the trainer memo's text on the first page
 * (menuPokemonStatusDrawStatus, item 0x25C) call colo_xd_summary_size, which draws a SIZE row under ITEM while the
 * memo is shown.
 *
 * The page's window items (tagSPRITE_WORK: id +6, place and size +0x50), in its window's units (640 x 480). Its rows
 * (NAME, TYPE, OT, ID No., ITEM) are each a rounded left end and a black middle that runs off the screen's right edge,
 * ITEM's the lowest and ID No.'s the one above. The trainer memo is under the rows' left part, its right end its last
 * piece. The size's row is one row more, as far below ITEM's as ITEM's is below ID No.'s, from ROW_GAP right of the
 * memo; its label and value are where a row has them, the value nearer: SIZE is short. */
enum { ITEM_MIDDLE = 0x211, ID_MIDDLE = 0x212, ITEM_END = 0x216, MEMO_END = 0x20C, SP_ID = 6, SP_POS = 0x50,
       SP_SIZE = 0x78, ROW_GAP = 10, LABEL_X = 16, VALUE_X = LABEL_X + 64, LABEL_GAP = 12, TEXT_Y = 8,
       MSG_STRING = 0x4276,     /* "{37}": the string given */
       MSG_NAME = 0x4277 };     /* "{37}": the string given, in the font of the rows' values (ITEM's "None") */

static gptr window_item(gptr window, u32 id)
{
    for (gptr p = rd32(window + 0x24); p; p = rd32(p)) if (rd16(p + SP_ID) == id) return p;
    return 0;
}

/* an item's x (k 0), y (2) or width (4) */
static s32 sp(gptr item, u32 k) { return (s16)rd16(item + SP_POS + k); }

/* `item` drawn again at x, y, w wide, while `sprite` is drawn (an item is drawn from the sprite's place) */
static void draw_piece(gptr window, gptr sprite, gptr item, s32 x, s32 y, s32 w)
{
    static gptr copy;
    if (!copy && !(copy = colo_low_alloc(SP_SIZE))) return;
    memcpy(G(copy), G(item), SP_SIZE);
    wr32(copy, 0);
    wr16(copy + SP_POS, (u16)(x - sp(sprite, 0)));
    wr16(copy + SP_POS + 2, (u16)(y - sp(sprite, 2)));
    wr16(copy + SP_POS + 4, (u16)w);
    winSpriteDrawTexture(window, copy);
}

/* while the memo's text (`sprite`, item 0x25C) is drawn: the size's row */
void colo_xd_summary_size(gptr window, gptr sprite, gptr pokemon)
{
    static gptr label;
    gptr name = size_name(pokemon), text = game_string(&label, words()->label);
    gptr end = window_item(window, ITEM_END), middle = window_item(window, ITEM_MIDDLE);
    gptr above = window_item(window, ID_MIDDLE), memo = window_item(window, MEMO_END);
    if (!name || !text || !end || !middle || !above || !memo) return;
    const s32 x = sp(memo, 0) + sp(memo, 4) + ROW_GAP, y = 2 * sp(middle, 2) - sp(above, 2);
    const s32 cap = sp(end, 4);
    draw_piece(window, sprite, end, x, y, cap);
    draw_piece(window, sprite, middle, x + cap, y, sp(middle, 0) + sp(middle, 4) - x - cap);
    const s32 layer = winSpriteGetLayerID(window, sprite), tx = x - sp(sprite, 0), ty = y + TEXT_Y - sp(sprite, 2);
    const u32 color = menuSubCalcColor(window, sprite);   /* white, in the window's fade */
    msgctrlSetValue(0x37, text);
    GSmsgPrint2(layer, tx + LABEL_X, ty, (u32)LABEL_RGB << 8 | (color & 0xFF), MSG_STRING);
    static s32 value_x;   /* past a longer label (TAMAÑO), measured the first time */
    if (!value_x) {
        const s32 label_end = LABEL_X + (s16)(GSmsgGetRect(MSG_STRING) >> 16) + LABEL_GAP;
        value_x = label_end > VALUE_X ? label_end : VALUE_X;
    }
    msgctrlSetValue(0x37, name);
    GSmsgPrint2(layer, tx + value_x, ty, color, MSG_NAME);
}
#else
/* ---- Colosseum's summary ----
 * The ribbons page (window 0x53's third) is a panel with RIBBONS TOTAL and their count along its top, the ribbons' box
 * under it and the chosen ribbon's description at the bottom. With sizes on, a box of one line goes in at the top, with
 * the Pokemon's size, and the ribbons' box is as much shorter: RIBBONS TOTAL and the count move down onto a heading of
 * its own, a bar across the panel between the two boxes. The four rows of ribbons still fit at their full size.
 *
 * colo_summary_size_layout changes the page's items in the menu item table, once, before the game starts (host/main.c),
 * if they are all as the game has them.
 * The bar's pieces have no items of their own: they are drawn with the frame's last (FRAME_LAST), through the
 * items' draw call fn_80096C48, wrapped, which gives a piece its page's colour. The size is drawn with the ribbons'
 * count, through fn_80093B4C, wrapped. Both calls are made with the item's place as the origin. */
enum { ITEM_TABLE = 0x802EF0A8,    /* lbl_802EF0A8: 0x1C bytes each, place and size at +2, picture at +0xA */
       STATUS_WORK = 0x803FB380,   /* lbl_803FB380: the summary's work, its Pokemon at +0xC */
       FRAME_LAST = 0x1F2, RIBBON_COUNT = 0x1F7, MSG_STRING = 0xCF,   /* "{37}": the string given */
       PANEL_TOP = 82, BAR_TOP = 122, BAR_BOTTOM = 140,   /* (its two dividers) */
       SIZE_X = 253, SIZE_Y = 96, SIZE_GAP = 8 };   /* (the size starts where the description does) */

/* a piece of the page: its place and size, and its picture */
typedef struct { s16 x, y, w, h; u16 picture; } Piece;

static int laid_out;   /* the page has room for the size */

void colo_summary_size_layout(void)
{
    static const struct { u16 item; Piece retail, piece; } MOVED[] = {
        /* the ribbons' box: its right side, and left */
        {0x1EB, {620, 135, 15, 236, 0x106}, {620, BAR_BOTTOM + 24, 15, 371 - BAR_BOTTOM - 24, 0x106}},
        {0x1EC, {223, 135, 15, 236, 0x106}, {223, BAR_BOTTOM + 24, 15, 371 - BAR_BOTTOM - 24, 0x106}},
        /* the panel's top, as the other pages have it */
        {0x1F0, {600, 82, 35, 53, 0x113}, {605, PANEL_TOP, 30, 30, 0x10A}},
        {0x1F1, {258, 82, 342, 40, 0x114}, {250, PANEL_TOP, 355, 15, 0x109}},
        {FRAME_LAST, {223, 82, -35, 53, 0x113}, {223, PANEL_TOP, 30, 30, 0x108}},
        {0x1F4, {231, 88, 171, 24, 0x120}, {231, BAR_TOP + 2, 171, 24, 0x120}},   /* RIBBONS TOTAL */
        {0x1F5, {445, 87, 45, 27, 0x11A}, {425, BAR_TOP + 4, 45, 20, 0x11A}},     /* the count's box, shorter, to fit the bar */
        {RIBBON_COUNT, {443, 87, 44, 22, 0}, {423, BAR_TOP - 1, 44, 22, 0}},
        {0x1291, {238, 134, 379, 232, 0}, {238, 160, 379, 224, 0}},               /* the ribbons, nine by four */
    };
    enum { COUNT = sizeof MOVED / sizeof MOVED[0] };
    if (!sizes_on()) return;
    for (u32 i = 0; i < COUNT; i++) {   /* all of them or none: a page something else has changed is left as it is */
        const gptr item = ITEM_TABLE + 0x1Cu * MOVED[i].item;
        const Piece* p = &MOVED[i].retail;
        if ((s16)rd16(item + 2) == p->x && (s16)rd16(item + 4) == p->y && (s16)rd16(item + 6) == p->w
            && (s16)rd16(item + 8) == p->h && rd16(item + 0xA) == p->picture) continue;
        colo_log("pokemon size: the ribbons page's item %#x isn't the game's, so the page has no SIZE box\n", MOVED[i].item);
        return;
    }
    for (u32 i = 0; i < COUNT; i++) {
        const gptr item = ITEM_TABLE + 0x1Cu * MOVED[i].item;
        const Piece* p = &MOVED[i].piece;
        wr16(item + 2, (u16)p->x); wr16(item + 4, (u16)p->y); wr16(item + 6, (u16)p->w); wr16(item + 8, (u16)p->h);
        wr16(item + 0xA, p->picture);
    }
    laid_out = 1;
}

/* the bar: two dividers as the page has above the description, so both boxes' corners are the game's, and between them
 * the plain green from the middle of a tab's picture, over their inner edges */
static void draw_bar(gptr window, gptr sprite)
{
    static const Piece PIECES[] = {
        {605, -10, 30, 34, 0x110}, {223, -10, 27, 34, 0x10F}, {250, 0, 355, 15, 0x109},   /* a divider, from its top */
    };
    const u32 color = rd32(sprite + 0x64) | 0xFF;   /* the page's */
    const s32 x = (s16)rd16(sprite + 0x50), y = (s16)rd16(sprite + 0x52);
    for (s32 top = BAR_TOP; top <= BAR_BOTTOM; top += BAR_BOTTOM - BAR_TOP)
        for (u32 i = 0; i < sizeof PIECES / sizeof PIECES[0]; i++) {
            const Piece* p = &PIECES[i];
            windowDrawSprite2(p->x - x, top + p->y - y, p->w, p->h, color, window, p->picture, 0);
        }

    static gptr fill;
    if (!fill && !(fill = colo_low_alloc(0x78))) return;
    const gptr tab = menuSpriteBiosGetPtr(0x10C);   /* its place in its texture at +8, the texture at +0x10 */
    const u16 w = rd16(tab + 0xC), h = rd16(tab + 0xE);
    memcpy(G(fill), G(sprite), 0x78);
    wr16(fill + 0x50, (u16)(230 - x)); wr16(fill + 0x52, (u16)(BAR_TOP + 3 - y));
    wr16(fill + 0x54, 397); wr16(fill + 0x56, BAR_BOTTOM - BAR_TOP + 2);
    wr32(fill + 0x58, rd32(tab + 0x10));
    wr16(fill + 0x5C, rd16(tab + 8) + w / 4); wr16(fill + 0x5E, rd16(tab + 0xA) + h * 3 / 8);
    wr16(fill + 0x60, w / 2); wr16(fill + 0x62, h / 4);
    winSpriteDrawTexture(window, fill);
}

extern void __real_fn_80096C48(gptr window, gptr sprite);
void __wrap_fn_80096C48(gptr window, gptr sprite)
{
    __real_fn_80096C48(window, sprite);
    if (laid_out && rd16(sprite + 6) == FRAME_LAST) draw_bar(window, sprite);
}

extern void __real_fn_80093B4C(gptr window, gptr sprite);
void __wrap_fn_80093B4C(gptr window, gptr sprite)
{
    __real_fn_80093B4C(window, sprite);
    if (!laid_out || rd16(sprite + 6) != RIBBON_COUNT) return;
    const gptr name = size_name(rd32(STATUS_WORK + 0xC));
    if (!name) return;
    static gptr label;
    if (!label) {
        char text[16];
        snprintf(text, sizeof text, "%s/", words()->label);   /* ("OT/", "TYPE/") */
        if (!game_string(&label, text)) return;
    }
    const s32 x = SIZE_X - (s16)rd16(sprite + 0x50), y = SIZE_Y - (s16)rd16(sprite + 0x52);
    const u32 alpha = rd8(window + 0x8B);
    msgctrlSetValue(0x37, label);
    GSmsgPrintColor(x, y, (s32)((u32)LABEL_RGB << 8 | alpha), MSG_STRING);
    const s32 name_x = x + (s16)(GSmsgGetRect(MSG_STRING) >> 16) + SIZE_GAP;
    msgctrlSetValue(0x37, name);
    GSmsgPrintColor(name_x, y, (s32)(0xFFFFFF00u | alpha), MSG_STRING);
}
#endif

/* how much larger than the scale the game gives it a model is drawn (each frame, for every model) */
f32 colo_model_size(gptr model)
{
    for (int i = 0; i < MAX_SIZED; i++) if (sized[i].model == model) return sized[i].scale;
    return 1.0f;
}
