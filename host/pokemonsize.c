/* A Pokemon's size, a port feature: every Pokemon has one of seven sizes, and its battle model is drawn that much
 * smaller or larger: Normal at its species' size, even steps from there down to Microscopic's 0.3x and up to
 * Gigantic's 2x:
 *   Microscopic 0.3x   Tiny 0.53x  Small 0.77x  Normal 1x  Big 1.33x  Humongous 1.67x  Gigantic 2x
 *   1%                 10%        24%         30%        24%        10%              1%
 * The odds fall off from Normal as a bell curve does: 1% at each end, 10% each for Tiny and Humongous, and the 78% left
 * within one size of Normal shared as a normal distribution shares it there (Normal 30%, Small and Big 24% each)
 * (ODDS, out of 1000).
 *
 * Where it comes from: the Pokemon's personality (status 0x6F), as later games work out a Pokemon's height from
 * theirs. Nothing is rolled or kept: a Pokemon has the same size every time, in every save, on whichever game it is
 * drawn, those made before this feature and those traded in included. Its nature, gender, ability and shininess
 * come from the personality's bits too, so the size is taken from all 32 of them mixed (murmur3's finaliser): a size
 * says nothing about the rest, nor they about it. No random number is drawn, so no battle or online check changes.
 *
 * How it is drawn: the size belongs to the battle model (its GSmodel), not to the scale the game gives the model. The
 * game sets that scale itself, from nothing, in the animations of coming out of the ball and of fainting, so a size
 * folded into it was lost there. Instead the joint gets the model's scale times colo_model_size wherever the game
 * copies the one to the other (below): whatever scale the game gives the model, it is drawn at its Pokemon's size.
 *
 * Hooks:
 *   - XD (patches/series-xd/701-xd-pokemon-size.patch): pokemonCreateSequence, which makes a battle Pokemon's model,
 *     fightOutPokemonCreateSequence, which makes it again when it changes form (Mega Evolution, Castform, Transform),
 *     and fightGSfloorPopData, which makes them again when a battle rebuilds its floor: colo_pokemon_size_model says
 *     whose model it is. modelUpdateTransform: colo_model_size. GSmodelFree: colo_model_size_forget.
 *   - Colosseum (patches/series/701-pokemon-size.patch): the same three battle loaders, pokemonCreateSequence,
 *     fightOutPokemonCreateSequence and fightGSfloorPopData, call colo_pokemon_size_sequence with the model
 *     fn_801DE190 loaded and the personality it was loaded with. Models outside battle (the summary screen,
 *     evolution, purification) are left at their species' size. Colosseum has no per-frame copy of the scale:
 *     GSmodelSetScale and modelSetScl write the joint's scale themselves, so they multiply by colo_model_size, and
 *     size_model sets the model's scale again once it is sized. GSmodelFree: colo_model_size_forget.
 *
 * Off unless COLO_POKEMON_SIZES=1 (the launcher's Pokemon sizes switch): off, every Pokemon is drawn at its species'
 * size. */
#include "colo.h"
#include <stdlib.h>

#if COLO_XD
extern u32 pokemonGetStatus(gptr pokemon, s32 a, s32 what, s32 b);
#else
extern gptr wazaSequenceOwnerGetModel(gptr seq);
extern gptr GSmodelGetScalePtr(gptr model);
extern void GSmodelSetScale(gptr model, gptr scale);
#endif

enum { SIZE_COUNT = 7, SIZE_NORMAL = 3, MAX_SIZED = 32 };
static const f32 SCALE[SIZE_COUNT] = {0.3f, 0.3f + 0.7f / 3, 0.3f + 1.4f / 3, 1.0f, 1.0f + 1.0f / 3, 1.0f + 2.0f / 3, 2.0f};
static const u16 ODDS[SIZE_COUNT] = {10, 100, 240, 300, 240, 100, 10};   /* out of 1000 */

/* the battle models drawn at another size than their species' (a battle has at most eight Pokemon models at once) */
static struct { gptr model; f32 scale; } sized[MAX_SIZED];

static int sizes_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_POKEMON_SIZES"); on = e && atoi(e) != 0; }
    return on;
}

/* the size a personality gives, at ODDS */
static u32 size_from(u32 personality)
{
    u32 h = personality;   /* murmur3's finaliser: every bit of the personality moves every bit of h */
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    u32 roll = h % 1000, size = 0;
    while (roll >= ODDS[size]) roll -= ODDS[size++];
    return size;
}

void colo_model_size_forget(gptr model)
{
    for (int i = 0; i < MAX_SIZED; i++) if (sized[i].model == model) sized[i].model = 0;
}

/* `model` belongs to a Pokemon with this personality: draw it at its size from now on */
static void size_model(gptr model, u32 personality)
{
    if (!model) return;
    colo_model_size_forget(model);
    if (!sizes_on()) return;
    u32 size = size_from(personality);
    if (size == SIZE_NORMAL) return;
    for (int i = 0; i < MAX_SIZED; i++) {
        if (sized[i].model) continue;
        sized[i].model = model;
        sized[i].scale = SCALE[size];
#if !COLO_XD
        GSmodelSetScale(model, GSmodelGetScalePtr(model));   /* its joint is drawn at its size from now, not at its next scale */
#endif
        return;
    }
}

#if COLO_XD
/* `model` is `pokemon`'s battle model */
void colo_pokemon_size_model(gptr model, gptr pokemon)
{
    if (pokemon) size_model(model, pokemonGetStatus(pokemon, 0, 0x6F, 0));
    else colo_model_size_forget(model);
}
#else
/* `sequence` is the model fn_801DE190 just loaded for a battle Pokemon with this personality */
void colo_pokemon_size_sequence(gptr sequence, u32 personality)
{
    if (sequence) size_model(wazaSequenceOwnerGetModel(sequence), personality);
}
#endif

/* how much larger than the scale the game gives it a model is drawn (each frame, for every model) */
f32 colo_model_size(gptr model)
{
    for (int i = 0; i < MAX_SIZED; i++) if (sized[i].model == model) return sized[i].scale;
    return 1.0f;
}
