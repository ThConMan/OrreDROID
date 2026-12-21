/* Mute the Shadow Pokemon Lab's alarm, the launcher's setting (COLO_MUTE_ALARM=1; unset or 0, the game as it is).
 *
 * Colosseum's Shadow Pokemon Lab (d1_labo_1f, _b1, _b2, _b3: floors 0x42 to 0x45) sounds its alarm as music:
 * each floor's script plays sound 0x4CC, siren_atmos in bgm_archive.fsys (a 7-second loop of the atmosphere bank), in
 * place of the lab's music while the alarm is on, through std104_soundSetBackgroundMusic(0x4CC, 0, 0xFF). No other
 * script on the disc plays it. Here it plays as before, so the game's sound state is the same (what is playing, what
 * a later song replaces, what a script stops), at volume 0: soundStart takes its volume (the sound's work), which the
 * game keeps for it (ducking under a message takes the lower of the two and puts it back, a paused song resumes at
 * it), and a script's soundSetVolume for it keeps it at 0 too.
 *
 * Pokemon XD has no such alarm: its Cipher Lab (the same rooms, floors 7 to 0xA) plays its own music (stream 0x42B,
 * floorsoundTbl) and its scripts only play a theme or a jingle, and XD's music archive has no siren (null_bgm and
 * wind_atmos_loop only).
 *
 * Test aid: COLO_SOUND_LOG=1 logs each sound the game starts, with its volume. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum { ALARM = 0x4CC };   /* siren_atmos */

static int mute(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_MUTE_ALARM"); on = e && *e && strcmp(e, "0"); }
    return on;
}

static int logging(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_SOUND_LOG"); on = e && *e && strcmp(e, "0"); }
    return on;
}

extern u32 __real_soundStart(u32 id, u32 fade, u32 volume, u32 arg3);
u32 __wrap_soundStart(u32 id, u32 fade, u32 volume, u32 arg3)
{
    if (id == ALARM && mute()) {
        if (volume) colo_log("mute alarm: the Shadow Pokemon Lab's alarm plays at volume 0\n");
        volume = 0;
    }
    if (logging()) colo_log("sound: start 0x%x, volume %u\n", id, volume);
    return __real_soundStart(id, fade, volume, arg3);
}

extern u32 __real_soundSetVolume(u32 id, u32 time, u32 volume);
u32 __wrap_soundSetVolume(u32 id, u32 time, u32 volume)
{
    if (id == ALARM && mute()) volume = 0;
    if (logging()) colo_log("sound: volume 0x%x to %u in %u ms\n", id, volume, time);
    return __real_soundSetVolume(id, time, volume);
}
