/* Rooms for both games (the rules line's crossplay=1): the Pokemon that Colosseum and XD make alike. host/crossplay.c. */
#ifndef COLO_CROSSPLAY_H
#define COLO_CROSSPLAY_H
#include "colo.h"

enum { CROSS_NICKNAME = 10, CROSS_DEFAULT_BALL = 4 /* Poke Ball */ };

/* A party member as both games' online.c read it from its member line (their Member, without `set`). */
typedef struct {
    u32 species, rnd, trainer, ball, ability, item, friendship;
    u32 moves[4], ups[4], ivs[6], evs[6];
    u16 nickname[CROSS_NICKNAME + 1];
} ColoCrossMember;

/* the shared set */
int colo_cross_species(u32 species);
int colo_cross_second_ability(u32 species);
int colo_cross_item(u32 item);
int colo_cross_move(u32 move);
int colo_cross_letter(u16 c);

/* What both games make of party slot SIDE.SLOT of SPECIES (the start line's), from its member line (NULL when there's
 * none for that species): 1 with *out filled in, every value one of the shared set or put in its place the same way;
 * 0 when the species isn't one both games have, and the slot is left out. Logs what it changed. */
int colo_cross_member(int side, int slot, u32 species, const ColoCrossMember* in, ColoCrossMember* out);

/* Gives POKEMON (made by pokemonCreate at the room's level) everything in M, with NICKNAME a guest buffer of
 * CROSS_NICKNAME + 1 letters for its name. Both games run this same code on their own pokemonSetStatus. */
void colo_cross_make(gptr pokemon, const ColoCrossMember* m, gptr nickname);

#endif
