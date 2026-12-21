/* GBA trades from the start, XD's half (host/gbatrade.c is Colosseum's): the Trade Center under Gateon Port's Pokemon
 * Center (floor 0x66, M1_pc_B1) has its clerk at the counter only once the story's progress (flag 0x3C4) is 0x276, and
 * she trades only from 0x3CA ("We're still setting things up here" before). With COLO_GBA_TRADE_ANYTIME unset or 1 (the
 * launcher's default), the progress reads as at least 0x3CA while the player is on that floor, so the clerk is there
 * and trades whenever you visit; everywhere else it stays the story's. COLO_GBA_TRADE_ANYTIME=0 keeps the original
 * game's wait. */
#include "../colo.h"
#include <stdlib.h>
#include <string.h>

enum { TRADE_CENTER = 0x66, STORY_PROGRESS = 0x3C4, TRADE_OPENS = 0x3CA };
extern u32 GSfloorGetCurrent(void);

static int anytime(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_GBA_TRADE_ANYTIME"); on = !e || strcmp(e, "0") != 0; }
    return on;
}

extern u32 __real_GSflagGet(u32 id);
u32 __wrap_GSflagGet(u32 id)
{
    u32 value = __real_GSflagGet(id);
    if (id == STORY_PROGRESS && value < TRADE_OPENS && anytime() && GSfloorGetCurrent() == TRADE_CENTER) {
        static int told;
        if (!told) { told = 1; colo_log("gba trade: the Trade Center trades before the story gets there (COLO_GBA_TRADE_ANYTIME)\n"); }
        return TRADE_OPENS;
    }
    return value;
}
