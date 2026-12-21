/* The Purify Chamber's Pokemon with Battle Revolution models (patches/series-xd/614-xd-hologram-own-size.patch).
 * CMenuHologram::modelPokemonSetScale sizes each Pokemon by its model's idle box (menuGetPokemonScale), and
 * modelVisitorSetYPosition lowers the visitor by a table of species whose own models hover (Fearow 9, Lapras 6.5).
 * Both were made for the game's own models. Most Battle Revolution models of the game's own Pokemon are those models,
 * but a few are new ones of another shape: Battle Revolution's Fearow stands with its wings spread, twice as wide as the
 * game's hovering Fearow, so it was half the size of the others and sank into its plate.
 *
 * Such a model (host/packlooks.c colo_pack_looks_fit: its idle box beside the game's own model's) gets the scale the
 * game gives its own model of the species: the scale it was given times the ratio of the two boxes' biggest of width
 * and height. The visitor is put as low as the game put its own model's lowest point, never above its plate. A model
 * within 15% of its own model's size and half a unit of its lowest point (the game's own model, as most are, a little
 * otherwise posed) keeps what the game gave it, as do the game's own models and pack Pokemon. Measured against XD's
 * disc (version 24 models), the size is another for Fearow, Aipom, Wingull, Spearow, Bulbasaur, Pidgey, Golbat, Volbeat,
 * Ponyta, Tangela, Rapidash and Venomoth; the lowest point, of the ones the game lowers, for Fearow and Spearow. */
#include "../colo.h"
#include <math.h>

#define SAME_SIZE 0.15f    /* boxes this close in size are the same model (or near enough: kept as they were) */
#define SAME_FLOOR 0.5f    /* nor lowest points this close in units */

/* species: the Pokemon's (XD's numbers); scale: the one the game gives its model; y: 0, or the guest address of the
 * visitor's height (a float of the game's, modelVisitorSetYPosition's), changed in place. The scale to give it. */
f32 colo_xd_hologram_fit(u32 species, f32 scale, gptr y)
{
    f32 own_m, own_floor, look_m, look_floor;
    species &= 0xFFFF;
    if (species > 411 || !colo_pack_looks_fit(species, &own_m, &own_floor, &look_m, &look_floor)) return scale;
    const f32 was = scale, at = y ? rdf32(y) : 0.0f;
    f32 height = at;
    if (fabsf(look_m / own_m - 1.0f) > SAME_SIZE) scale *= look_m / own_m;
    /* the visitor the game lowered (its own model hovers): as low as the game put that model's lowest point */
    if (y && at < 0.0f && fabsf(own_floor - look_floor) > SAME_FLOOR) {
        const f32 low = at + scale * (own_floor - look_floor);
        height = low < 0.0f ? low : 0.0f;
        wrf32(y, height);
    }
    if (scale != was)
        colo_log("hologram: species %u's model is another shape than its own (idle size %.2f, own %.2f): scale %.3f -> %.3f\n",
                 species, look_m, own_m, was, scale);
    if (height != at)
        colo_log("hologram: species %u's model's lowest point is %.2f (its own model's %.2f): height %.2f -> %.2f\n",
                 species, look_floor, own_floor, at, height);
    return scale;
}
