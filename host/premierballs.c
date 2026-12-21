/* The shops' bonus Premier Balls, a port setting (the launcher's Gameplay list), in both games.
 *
 * Both games give one Premier Ball when ten or more Poke Balls (item 4) are bought at once, and only for Poke Balls:
 * twenty give one too, and ten Great Balls none (Colosseum's menuShop.c buy list, fn_8002CE6C; XD's menuShop.cpp, the
 * shop's buy loop: `item == 4 && num >= 10`, then the clerk's "I'll even throw in a PREMIER BALL" line and one ball).
 * COLO_PREMIER_BALLS=1 gives one for each ten balls of any kind bought at once (Poke, Great, Ultra and the others a
 * shop sells: every ball but the Master Ball and the Premier Ball itself), as later Pokemon games do: ten Great Balls
 * give one, twenty-five Poke Balls two. The clerk says the game's own line once, and the bag takes as many as it has
 * room for. Unset, or 0, the shop is the original's (patches/series/664-premier-balls.patch,
 * series-xd/664-xd-premier-balls.patch: the shop asks colo_premier_balls how many to give, and checks the bag's room
 * as it did). XD's vending machines sell one at a time and give none, as on the disc. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum { POKE_BALL = 4, MASTER_BALL = 1, PREMIER_BALL = 12 };

static int modern(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_PREMIER_BALLS"); on = e && *e && strcmp(e, "0"); }
    return on;
}

/* how many Premier Balls a purchase of `count` of `item` earns (before the bag's room) */
s32 colo_premier_balls(u16 item, s32 count)
{
    s32 balls;
    if (!modern()) balls = item == POKE_BALL && count >= 10 ? 1 : 0;
    else balls = item > MASTER_BALL && item < PREMIER_BALL && count >= 10 ? count / 10 : 0;
    if (getenv("COLO_SHOP_LOG")) {   /* (a test aid: the bag's room for Premier Balls says how many it holds) */
        extern s32 heroItemCheckAddItemDataId(gptr hero, u32 item);
        colo_log("premier balls: %d of item %u bought, %d Premier Balls (%s rule); room for %d more before\n", count, item, balls,
                 modern() ? "one a ten" : "original", heroItemCheckAddItemDataId(0, PREMIER_BALL));
    }
    return balls;
}
