/* Text speed, the launcher's setting: COLO_TEXT_SPEED=fast prints messages FAST_CHARS times as fast, and
 * COLO_TEXT_SPEED=instant shows each page of a message at once. Unset (or anything else) is the game's own speed.
 *
 * Both games print a message in their message task (Colosseum's msgTaskDraw, XD's _msgMainSub): each retrace it
 * reads the text until one character has been added, a control code asks it to stop (a page that waits for A, a
 * timed pause, the end), or, for a message the game shows at once, to the end. Here a step goes on for more
 * characters (patches/series/661-text-speed.patch, series-xd/661-xd-text-speed.patch). Only the printing changes:
 * a page still waits for its button and a timed pause in the text lasts as long (it takes its steps as before).
 * Battle messages are left as they are: both games already show them whole at once (Colosseum's winMsgOpenFight and
 * XD's open them as messages that show at once, msgTaskDraw's arg1 / _msgMainSub's layer), and the battle script
 * times them from when they open, so a battle, online too, plays out frame for frame as before. Instant text has
 * no typing sound, as the game's own messages that show at once have none. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum { FAST_CHARS = 3 };

#if !COLO_XD
extern volatile u16 colo_pad_now;   /* pad.cpp: GameCube button mask (BTN_B = 0x0200) */
#endif

/* characters a step prints: 1 as the game does, more for fast, 0 for every one up to the next stop */
s32 colo_text_chars(void)
{
    static s32 chars = -1;
    if (chars < 0) {
        const char* e = getenv("COLO_TEXT_SPEED");
        chars = 1;
        if (e && !strcmp(e, "fast")) chars = FAST_CHARS;
        else if (e && !strcmp(e, "instant")) chars = 0;
        if (chars != 1) colo_log("text speed: %s\n", e);
    }
#if !COLO_XD
    /* Hold B in Colosseum to fast-forward dialogue printing, as in XD. */
    if (chars == 1 && (colo_pad_now & 0x0200)) return FAST_CHARS;
#endif
    return chars;
}
