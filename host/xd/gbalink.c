/* XD: the GBA link's hooks (host/gba.c, host/gba_virtual.c are shared with Colosseum).
 *
 * XD's link screens (menuGBAC.cpp: openMenuGBA, "Connect a Game Boy Advance ... and turn on the power") don't ask a
 * socket's type themselves: they read what gbaCommandKeyRead found, which probes every socket each frame whether or
 * not a link screen is open. So for XD a probe counts as the game looking for a GBA (gba.c's auto power) only while
 * openMenuGBA runs: tools/link.py wraps it.
 *
 * openMenuGBA sends one of two programs: the trade's (maxcng.bin, flags bit 0: the Pokemon Center trade,
 * menuPokemonChange.cpp) or Battle Mode's (maxbtl.bin, bit 1, menuColosseumBattle.cpp). In a trade the game reads
 * the GBA as port 2's controller (choosing its side's Pokemon, then agreeing to the trade), which a virtual GBA's
 * player does with controller 1 (gba_virtual.c, colo_gba_trading). */
#include "../colo.h"

extern s32 __real_openMenuGBA(s32 type, u32 flags, gptr heroes);

int colo_xd_gba_looking;   /* openMenuGBA is running: pad.cpp's SIProbe asks for a GBA */
static int trade_program;   /* the program openMenuGBA last sent is the trade's */

s32 __wrap_openMenuGBA(s32 type, u32 flags, gptr heroes)
{
    trade_program = (flags & 3) == 1;   /* (bit 1, Battle Mode's, wins when both are set, as _mainFlow has it) */
    colo_log("[gba] the game links with a GBA: %s (type %d, flags 0x%x)\n", trade_program ? "a trade" : "Battle Mode", (int)type, (unsigned)flags);
    colo_xd_gba_looking = 1;
    const s32 r = __real_openMenuGBA(type, flags, heroes);
    colo_xd_gba_looking = 0;
    colo_log("[gba] the link screen closed: %s\n", r < 0 ? "not linked" : "linked");
    return r;
}

/* gba_virtual.c: the GBA's buttons are controller 1's while a trade's program runs and the trade's menus take port 2's
 * buttons (menuSetEnablePort: 2 while the GBA's side chooses its Pokemon, 3 while both agree to the trade). Not while
 * player 1 chooses (port 1): the menus that read each port on its own would take one press as two */
int colo_gba_trading(void)
{
    extern u8 menuGetEnablePort(void);   /* (a byte of winSysWork, read from the GBA's thread) */
    return trade_program && (menuGetEnablePort() & 2);
}
