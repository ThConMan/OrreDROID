/* The battle mechanics a later generation's rules can have, each a bit of the MECH chunk's features (host/mechanics.c
 * colo_mechanic). The launcher's src/mechanics.js lists the same, with what each does, and gives each generation's
 * preset of them; keep the two in step. The engine's (2 on) are played by host/gen4.c under rules of generation 4 or
 * later. */
#ifndef COLO_MECHANICS_H
#define COLO_MECHANICS_H
enum {
    M_SPLIT = 0,            /* physicalSpecialSplit */
    M_SANDSTORM_ROCK = 1,   /* sandstormRockSpecialDefense */
    M_CRITICAL = 2,         /* criticalHits: 1.5x, Gen 6's stages */
    M_SLEEP = 3,            /* sleep: 1 to 3 turns, not 1 to 4 */
    M_ELECTRIC_PARALYSIS = 4, /* electricParalysis: Electric types can't be paralyzed */
    M_POWDER = 5,           /* powder: Grass types and Overcoat ignore powder and spore moves */
    M_GHOST_TRAPPING = 6,   /* ghostTrapping: Ghost types can always switch out */
    M_WEATHER_TURNS = 7,    /* weatherTurns: weather abilities' weather lasts 5 turns (8 with its rock) */
    M_PROTECT = 8,          /* protect: each in a row a third as likely */
    M_MULTI_HIT = 9,        /* multiHit: 2-5 hits at 35/35/15/15% */
    M_DAMAGE = 10,          /* damage: generation 5 and 6's damage formula */
    M_SOUND_SUBSTITUTE = 11, /* soundSubstitute: sound moves and Infiltrator hit through a substitute */
    M_MOVES = 12,           /* moves: generation 6's move effects */
    M_ABILITIES = 13,       /* abilities: generation 6's abilities */
    M_ITEMS = 14,           /* items: generation 6's held items, and Assault Vest, Eviolite, Rocky Helmet, Weakness Policy */
    M_HIDDEN_ABILITIES = 15, /* hiddenAbilities: a Pokemon's hidden ability (its ability slot 2: host/species.c) */
    M_MEGA = 16,            /* megaEvolution: Mega Evolution with a Mega Stone, Primal Reversion with the Red and Blue Orbs */
    M_ZMOVES = 17,          /* zMoves: generation 7's Z-Moves, with the Z-Crystals (host/gen6_zmove.inc) */
    M_BURN = 18,            /* burn: a burn hurts a sixteenth */
    M_PARALYSIS = 19,       /* paralysis: Speed halved, not quartered */
    M_CONFUSION = 20,       /* confusion: hurts itself a third of the time */
    M_GEN7_MOVES = 21,      /* gen7Moves: generation 7's moves, and its changes to old moves (host/gen7_moves.inc) */
    M_GEN7_ABILITIES = 22,  /* gen7Abilities: generation 7's abilities, and its changes to old abilities (host/gen7_abilities.inc) */
    M_GEN7_ITEMS = 23,      /* gen7Items: generation 7's held items, and its changes to old items (host/gen7_items.inc) */
    M_MEGA_SPEED = 24       /* megaSpeed: a Mega Evolved Pokemon moves at its new Speed the same turn */
};
int colo_mechanic(unsigned bit);
/* hidden abilities (host/species.c): a species' (by the launcher's number; 0 none or the mechanic off), and marking a
 * Pokemon for its own */
unsigned colo_species_hidden_of(unsigned species);
void colo_pokemon_set_hidden(unsigned pokemon, int on);
#endif
