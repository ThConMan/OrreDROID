/* XD: save anywhere. Unlike Colosseum, XD has it on the console: its field menu (Start or X in the field) has SAVE
 * above EXIT (choice 3, menuReport; menus 0x57 with the P★DA and 0x58 without), which asks "Would you like to save
 * your progress?" (and whether to overwrite the card's save), then saves (memcard task 4). That save keeps the place:
 * Hero::setRestertPos stores the player's position and facing in the hero's data, the save's floor is the current
 * one (gamedatasave status 5), and the floor's own state goes into the save too (floorMakeSaveData, its header
 * valid). Continue (menuTop: floorSetContinueMode(1), floorReturnSavePoint) starts that floor at that position when
 * the floor state is valid (floorCheckAnywaySaveData), and at the floor's entry point otherwise (a save made with
 * task 0xE, e.g. the opening's, keeps no floor state). SAVE is the game's own and only offered once the story allows
 * it (flag 0x3DE; before that it says saving isn't possible yet).
 *
 * So host/saveanywhere.c (Colosseum's, which adds the menu item and a stamp in the save body) has no part in XD.
 * This file only logs, as Colosseum's does, where a save puts the player and where Continue starts them, for
 * players' logs and tests. tools/link.py wraps the three functions. */
#include "../colo.h"

extern s32 GSfloorGetCurrent(void);
extern u8 floorIsContinueMode(void);
extern int floorCheckAnywaySaveData(void);
extern u32 gamedatasaveGetStatus(void* save, s32 kind);
extern void _ZNK4Hero13getRestertPosEP5GSvecRs(void* hero, void* vec, void* angle);   /* Hero::getRestertPos */
extern gptr colo_low_alloc(u32 size);

static int continuing;   /* Continue started a floor: log where the player is put, once */

static int restart_pos(void* hero, f32 v[3], s16* angle)
{
    static gptr buf;
    if (!buf) buf = colo_low_alloc(16);
    if (!buf || !hero) return 0;
    _ZNK4Hero13getRestertPosEP5GSvecRs(hero, G(buf), G(buf + 12));
    v[0] = rdf32(buf); v[1] = rdf32(buf + 4); v[2] = rdf32(buf + 8);
    *angle = (s16)rd16(buf + 12);
    return 1;
}

/* Hero::setRestertPos: a save (task 4) records where the player stands. One save calls it twice (the memcard
 * task's hero section and the floor state's _heroMakeStateData), so its line is logged twice. */
extern void __real__ZN4Hero13setRestertPosEv(void* hero);
void __wrap__ZN4Hero13setRestertPosEv(void* hero)
{
    __real__ZN4Hero13setRestertPosEv(hero);
    f32 v[3]; s16 a;
    if (restart_pos(hero, v, &a))
        colo_log("save anywhere: floor 0x%x at %.1f %.1f %.1f, facing %d\n", (u32)GSfloorGetCurrent(), v[0], v[1], v[2], a);
}

/* Continue (and a lost battle): the saved place, or the save's floor at its entry point */
extern void __real_floorReturnSavePoint(void);
void __wrap_floorReturnSavePoint(void)
{
    if (floorIsContinueMode()) {
        continuing = 1;
        if (floorCheckAnywaySaveData()) {
            extern void* savedataGetStatus(void* save, s32 kind);
            f32 v[3]; s16 a;
            if (restart_pos(savedataGetStatus(0, 2), v, &a))
                colo_log("save anywhere: continue at floor 0x%x at %.1f %.1f %.1f, facing %d\n", gamedatasaveGetStatus(0, 5), v[0], v[1], v[2], a);
        } else {
            colo_log("save anywhere: continue at floor 0x%x, entry %u (no saved place)\n", gamedatasaveGetStatus(0, 5), gamedatasaveGetStatus(0, 8) & 0xFF);
        }
    }
    __real_floorReturnSavePoint();
}

/* heroMoveInit: where the floor puts the player (once, after Continue) */
extern s32 __real_heroMoveInit(void* pos, void* rot);
s32 __wrap_heroMoveInit(void* pos, void* rot)
{
    if (continuing && pos) {
        continuing = 0;
        const gptr p = GA(pos), r = GA(rot);
        colo_log("save anywhere: floor 0x%x started at %.1f %.1f %.1f, facing %.2f\n", (u32)GSfloorGetCurrent(),
                 rdf32(p), rdf32(p + 4), rdf32(p + 8), r ? rdf32(r + 4) : 0.0f);
    }
    { extern void colo_netcoop_arrive(gptr pos, gptr rot); colo_netcoop_arrive(pos ? GA(pos) : 0, rot ? GA(rot) : 0); }   /* online co-op */
    const s32 r = __real_heroMoveInit(pos, rot);
    { extern void colo_xd_coop_floor(void); colo_xd_coop_floor(); }   /* coop.c: player 2 comes along */
    return r;
}
