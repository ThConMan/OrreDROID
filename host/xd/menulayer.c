/* XD: a menu sprite whose layer is gone is not drawn. This is a guard, not a timing fix.
 *
 * The sprites of a window with the "menu extra" flag draw on the layer floorGetMenuLayerID() names, an ID
 * floorLayerConfig() sets only for the menu floors (kinds 5-7); the fight floor's layers have no such layer, and
 * GSgfxLayerFindByID() gives NULL for it. winSpriteDraw() writes the layer's alpha mode through that pointer before
 * it looks at anything else, which faults.
 *
 * It happens on a Quick Battle rematch (menuToolBattleMain, result 0xB1): the flash window 0x105 stays open into the
 * next battle, menuCloseFloor() closes it as the fight floor is pushed, and the window takes two menuDaemon passes to
 * close. For the first battle, _floorCreateCommon() waits for archive 0xC (GSfsysReadWait), so the window is gone
 * before floorLayerConfig() removes the menu layers. For the rematch 0xC is still loaded, nothing between
 * menuCloseFloor() and floorLayerConfig() waits, and the next menuDaemon pass draws the closing window on the missing
 * layer. The only places in that stretch where a GS thread can yield are _floorFsysFree(0xB), _floorFsysFree(0x9A)
 * and that GSfsysReadWait(0xC); each depends only on what the game has loaded, not on how long the disc or ARAM
 * takes, and retail's code for all of it is the same as the decomp's. So this is not something the port finishes
 * sooner than a GameCube does, and how retail avoids the fault is not proven.
 *
 * What is skipped can't be seen: its layer no longer exists, so nothing drawn to it can reach the screen, and the
 * window is closing (menuCloseFloor set its close flag; menuDaemon deletes it a pass later). Every case is logged
 * once per window, marked if the window wasn't closing. tools/link.py wraps the game's calls of winSpriteDraw. */
#include "../colo.h"

extern void colo_widescreen_sprite_draw(gptr window, gptr sprite);
extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
extern gptr GSgfxLayerFindByID(s32 id);

void __wrap_winSpriteDraw(gptr window, gptr sprite)
{
    extern int colo_move_panel_skip(gptr window, gptr sprite);
    if (colo_move_panel_skip(window, sprite)) return;   /* (the move window's labels: host/movecategory.c) */
    s32 layer = winSpriteGetLayerID(window, sprite);
    if (GSgfxLayerFindByID(layer) == 0) {
        static s32 logged[8];
        s32 id = (s32)rd32(window + 4);
        int closing = rd8(window + 0xA) != 0;   /* tagWINDOW_WORK.closeFlag */
        int seen = 0;
        for (int i = 0; i < 8 && logged[i]; i++) seen |= logged[i] == id;
        if (!seen) {
            for (int i = 0; i < 8; i++) if (!logged[i]) { logged[i] = id; break; }
            colo_log("menu: window %#x draws on layer %d, which this floor doesn't have (phase %d, %s): sprite not drawn\n",
                     id, layer, (s8)rd8(window + 1), closing ? "closing" : "NOT closing");
        }
        return;
    }
    colo_widescreen_sprite_draw(window, sprite);   /* host/widescreen.c: the HUD's windows at the screen edges */
}
