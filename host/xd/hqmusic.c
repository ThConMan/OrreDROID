/* XD: Pokemon HQ's music after the meeting about Professor Krane's kidnapping, with fast-forward.
 *
 * HQ's floors (0x8A-0x8F) have no music of their own: floorsoundTbl gives each of them one row per story stage, chosen
 * by flags at floor start (floorsound.cpp floorSound_playSound, first row whose flag is set): 0x7BB the lab's own music,
 * 0x83E after the kidnapping, 0x83F stm_bgm_ev_sad (sound 0x583), 0x8AF stm_bgm_ev_ketsui2 (0x5A9), 0x8AE.
 * M5_labo_1F's script function sad_conference starts lilya_ketui2 in a thread (floorExecScriptIntegerThread
 * 0x100002F) and goes on with the scene, setting 0x83F alone. lilya_ketui2 plays 0x583, waits until it has played out
 * (soundPlayWait, about 74 seconds of stream) and only then plays 0x5A9 and sets 0x8AF alone. Leave the floor before
 * the song ends and the thread goes with it: 0x83F stays, and every visit to HQ plays the sad song until the Snag
 * Machine scene (snactch_machine_put) sets 0x7BB. That is the original game's script, and the same happens on a
 * console with a speed code; but fast-forward runs the scene up to 10 times faster while the song plays in real time,
 * so a player who fast-forwards through it nearly always leaves before the song ends.
 *
 * Here: once fast-forward has been on while that state lasts (0x83F set, 0x7BB, 0x83E, 0x8AE and 0x8AF clear) on an
 * HQ floor, entering an HQ floor finishes lilya_ketui2's flags (0x83F off, 0x8AF on) before its music is chosen, so
 * it plays 0x5A9 as it would have. Without fast-forward nothing changes. tools/link.py wraps floorSound_playSound.
 * Test aid: COLO_XD_BGM_LOG=1 logs the music each floor start leaves playing. */
#include "../colo.h"
#include <stdlib.h>

extern u32 GSflagGet(u32 id);
extern void GSflagSet(u32 id, u32 value);
extern u32 GSfloorGetCurrent(void);
extern u32 soundGetBGMID(void);
extern volatile int colo_fast_forward;

enum { F_LAB = 0x7BB, F_KIDNAP = 0x83E, F_SAD = 0x83F, F_8AE = 0x8AE, F_RESOLVE = 0x8AF };

static int hq_floor(u32 floor) { return floor >= 0x8A && floor <= 0x8F; }

/* the flags as sad_conference leaves them, before lilya_ketui2 has finished */
static int song_pending(void)
{
    return GSflagGet(F_SAD) && !GSflagGet(F_RESOLVE) && !GSflagGet(F_LAB) && !GSflagGet(F_KIDNAP) && !GSflagGet(F_8AE);
}

static int fast_forwarded;   /* fast-forward was on, on an HQ floor, while song_pending() */

/* once a frame (host/xd/presence.c) */
void colo_xd_hq_music_frame(void)
{
    if (!colo_fast_forward || fast_forwarded || !hq_floor(GSfloorGetCurrent())) return;
    if (song_pending()) {
        fast_forwarded = 1;
        colo_log("hq music: fast-forward during the song after the meeting (floor 0x%x)\n", GSfloorGetCurrent());
    }
}

extern u8 __real_floorSound_playSound(void);
u8 __wrap_floorSound_playSound(void)
{
    const u32 floor = GSfloorGetCurrent();
    if (fast_forwarded && hq_floor(floor)) {
        if (song_pending()) {
            GSflagSet(F_SAD, 0);
            GSflagSet(F_RESOLVE, 1);
            colo_log("hq music: the song after the meeting was cut short by fast-forward; HQ's next music from floor 0x%x\n", floor);
        }
        fast_forwarded = 0;
    }
    const u8 played = __real_floorSound_playSound();
    static int log = -1;
    if (log < 0) log = getenv("COLO_XD_BGM_LOG") != NULL;
    if (log) colo_log("bgm: floor 0x%x starts with sound 0x%x\n", floor, soundGetBGMID());
    return played;
}
