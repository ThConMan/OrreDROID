/* GBA trades from the start, a port feature (Colosseum): the Trade Center under Phenac City's Pokemon Center (floor
 * 119, M1_pc_B1) trades with a Game Boy Advance only once the story is over: its clerk's script asks
 * std081_flagCheckTrue(0x478), the flag the story's end sets (Ho-Oh's gift asks it too), and otherwise says "I'm terribly
 * sorry. Please come back again later." With COLO_GBA_TRADE_ANYTIME unset or 1 (the launcher's default), that flag reads as
 * set while the player is on that floor, so the clerk trades whenever you visit; nothing else asks it there, and the
 * flag itself, everywhere else, stays the story's. COLO_GBA_TRADE_ANYTIME=0 keeps the original game's wait. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

#define FLOOR_CONTEXT 0x8047ACC8u   /* lbl_8047ACC8: the floor manager's context, 0 until it starts (std092_getCurrentRoomID) */
enum { TRADE_CENTER = 119, STORY_OVER = 0x478 };
extern u32 std092_getCurrentRoomID(void);

static int anytime(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_GBA_TRADE_ANYTIME"); on = !e || strcmp(e, "0") != 0; }
    return on;
}

extern u8 __real_std081_flagCheckTrue(s32 id);
u8 __wrap_std081_flagCheckTrue(s32 id)
{
    u8 set = __real_std081_flagCheckTrue(id);
    { extern void colo_save_anywhere_flag_checked(s32 flag, u32 set); colo_save_anywhere_flag_checked(id, set); }   /* (host/saveanywhere.c) */
    if (id == STORY_OVER && !set && anytime() && rd32(FLOOR_CONTEXT) && std092_getCurrentRoomID() == TRADE_CENTER) {
        static int told;
        if (!told) { told = 1; colo_log("gba trade: the Trade Center trades before the story's end (COLO_GBA_TRADE_ANYTIME)\n"); }
        return 1;
    }
    return set;
}
