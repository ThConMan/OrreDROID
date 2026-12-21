/* XD: the battle's random numbers. XD's battle logic (the units under pxdvs/app/fight, and kaisuu: how long a
 * status lasts) draws from HSD_Rand directly,
 * on the seed its cameras, particles and menus draw from too (Colosseum's battle goes through GSrand instead). For
 * an online battle both games must draw the same numbers in the same order, which frames and animations moving the
 * shared seed would break: tools/link.py renames the battle units' calls of HSD_Rand to colo_fight_HSD_Rand, which
 * is the game's own HSD_Rand until colo_fight_rand_seed() gives the battle a stream of its own (HSD_Rand's
 * generator, seed * 214013 + 2531011, the top 16 bits). colo_fight_rand_state() is its state, for checking that two
 * games still agree. Online (host/xd/online.c), the battle draws from online.c's stream instead, the one Colosseum's
 * online battles draw from, so that an XD game and a Colosseum game draw the same numbers. Offline, nothing
 * changes. */
#include "../colo.h"

extern u32 HSD_Rand(void);

static int own;
static u32 seed;

extern s32 colo_online_rand(void);

u32 colo_fight_HSD_Rand(void)
{
    s32 online = colo_online_rand();
    if (online >= 0) return (u32)online;
    if (!own) return HSD_Rand();
    seed = seed * 214013u + 2531011u;
    return seed >> 16;
}

void colo_fight_rand_seed(u32 s) { seed = s; own = 1; }
void colo_fight_rand_off(void) { own = 0; }
u32 colo_fight_rand_state(void) { return own ? seed : 0; }
