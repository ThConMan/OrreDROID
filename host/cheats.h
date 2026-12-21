/* Cheats (host/cheats.c): what the game's hooks ask. */
#ifndef COLO_CHEATS_H
#define COLO_CHEATS_H

enum CheatId {
    CHEAT_HP,       /* the player's Pokemon lose no HP in battle */
    CHEAT_OHKO,     /* a damaging hit by the player's Pokemon knocks out its target */
    CHEAT_PP,       /* the player's moves use no PP */
    CHEAT_EXP,      /* EXP x2, x5, x10 */
    CHEAT_SNAG,     /* every Snag Ball (and Poke Ball) catches */
    CHEAT_SNAG_ANY, /* the Snag Ball catches a trainer's Pokemon that isn't a Shadow Pokemon */
    CHEAT_SHINY,    /* every Shadow Pokemon the player meets is shiny */
    CHEAT_PURIFY,   /* the heart gauge opens 2, 5, 10 times as fast */
    CHEAT_MONEY,    /* money earned x2, x5, x10 */
    CHEAT_HEAL,     /* a button: heal the party */
    CHEAT_WALK,     /* the player walks and runs 1.5, 2, 3 times as fast */
    CHEAT_COUNT
};

int colo_cheat(int id);          /* the row's value (0 off), 0 for all of them online */
int colo_cheat_times(int id);    /* a multiplier row's factor: 1, 2, 5 or 10 */
float colo_cheat_walk_scale(void);
int colo_cheats_logging(void);
void colo_cheats_field_tick(void);
void colo_cheats_heal_party(void);  /* per game (host/cheathooks.c, host/xd/cheathooks.c) */
u32 colo_cheats_millis(void);
int colo_cheats_warp_allowed(void);
u32 colo_cheat_shiny_personality(u32 id, u32 rnd);
s32 colo_cheat_battle_damage(gptr target, u32 battler, s32 damage, u32 flags);   /* per game */
void colo_warp_field_tick(void);   /* per game: makes the warp menu's list once it is wanted */

#endif
