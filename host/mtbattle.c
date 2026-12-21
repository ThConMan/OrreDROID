/* Mt. Battle's "Advance to the next ZONE?" answered Yes without asking, a port option (COLO_SKIP_MT_BATTLE_QUESTION=1).
 *
 * Each of Mt. Battle's ten AREA floors (d2_valley_1-3, d2_magma_1-3, d2_cloud_1-4) has ten ZONES, each a platform with
 * its trainer, joined by bridges. The floor's script keeps a rectangle per ZONE on the way on (and one on the way
 * back), and once the player has beaten that ZONE's trainer, walking into the one ahead runs the same function in all
 * ten scripts (d2_valley_1's func 47, the others' func 24):
 *
 *   heroMoveInitEvent();
 *   winMsgOpenField(ADVANCE, 1, 0);                      "Advance to the next ZONE?"
 *   if (std011_dialogDisplayYesNoMenu() != 0) {          No:
 *       winMsgOpenField(TELEPORT, 1, 0);                   "TELEPORT to the registration counter?"
 *       if (yes/no == 0) {
 *           winMsgOpenField(NOT_RECORDED, 1, 0);           "Your win(s) in this AREA will not be recorded. Is that okay?"
 *           if (yes/no == 0) { winMsgCloseField(1); ...ABRA's TELEPORT to the counter... }
 *       }
 *   }
 *   winMsgCloseField(1); passed = passed + 1; heroMoveTermEvent();
 *
 * Yes moves nothing: the player walks on as before, and the count only stops the question coming again for that
 * bridge (two Noes do the same). So the question is only a way out of the challenge, and the next trainer still
 * waits on the next platform. With the option on, the ADVANCE message isn't opened and the yes/no that follows
 * answers Yes (0) without its menu; the script's own close and count then run as they always do (winMsgCloseField
 * closes nothing when no message is open). Ways out stay: walking back across a bridge still asks "TELEPORT to the
 * registration counter?" (func 48 / 25, its own message), and each BREAK ROOM's attendant still asks whether to go on
 * to the next AREA, suspend or stop (d2_rest_N). Only the ten ADVANCE messages are skipped.
 *
 * The messages are found by id: each floor's ADVANCE message is its own (the floors' scripts push no other ids for
 * it), and ids are the same in every language. Pokémon XD has no such question: its Mt. Battle ZONES are booths whose
 * battle starts as the player steps in (the scripts' booth_battle_N), and its one question there is the way back
 * ("Would you like to TELEPORT back to the reception counter?", 0x7A4E). So this file is Colosseum's
 * (tools/game.py COLOSSEUM_ONLY).
 *
 * Test aid: COLO_TEST_FLAG_VALUES=read:FLAG=VALUE,... (hex flag ids) sets story flags' values once, as a script's
 * _flagSet does (e.g. 2400:8AE=1 makes Mt. Battle's floors run a knockout challenge, as its registration does). */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

extern u32 VIGetRetraceCount(void);

/* each AREA floor's "Advance to the next ZONE?" (the first of the two each floor's messages hold: the second is unused) */
static const u32 advance[] = {
    0x5395, 0x52AD, 0x5385,           /* d2_valley_1-3: AREAS 1-3 */
    0x53AB, 0x53D1, 0x52E6,           /* d2_magma_1-3: AREAS 4-6 */
    0x542D, 0x535D, 0x5428, 0x534D,   /* d2_cloud_1-4: AREAS 7-10 */
};

static int skip_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_SKIP_MT_BATTLE_QUESTION"); on = e && *e && strcmp(e, "0"); }
    return on;
}

static int answered = -1;   /* the retrace the question was skipped at: its yes/no follows at once */

/* host/ecard.c's __wrap_winMsgOpenField: 1 when the message isn't to be opened */
int colo_mtbattle_skip_question(u32 message)
{
    if (!skip_on()) return 0;
    for (u32 i = 0; i < sizeof advance / sizeof advance[0]; i++)
        if (message == advance[i]) {
            answered = (int)VIGetRetraceCount();
            colo_log("mt battle: \"Advance to the next ZONE?\" (%#x) answered Yes\n", message);
            return 1;
        }
    return 0;
}

/* the yes/no menu (window 0x12): Yes (0) without it, right after a skipped question */
extern s32 __real_std011_dialogDisplayYesNoMenu(void);
s32 __wrap_std011_dialogDisplayYesNoMenu(void)
{
    if (answered >= 0) {
        const u32 now = VIGetRetraceCount(), at = (u32)answered;
        answered = -1;
        if (now - at <= 1) return 0;
    }
    return __real_std011_dialogDisplayYesNoMenu();
}

/* host/test.c, each pad read: COLO_TEST_FLAG_VALUES */
void colo_mtbattle_test(u32 reads)
{
    static int done;
    const char* e = getenv("COLO_TEST_FLAG_VALUES");
    if (!e || done || reads <= (u32)atoi(e)) return;
    extern void _flagSet(s32 flag, u32 value);
    done = 1;
    for (const char* p = strchr(e, ':'); p && *++p;) {
        char* end;
        const s32 id = (s32)strtol(p, &end, 16);
        const u32 value = *end == '=' ? (u32)strtoul(end + 1, &end, 0) : 1;
        _flagSet(id, value);
        colo_log("test flags: %#x = %u @%u\n", (unsigned)id, value, reads);
        p = strchr(end, ',');
    }
}
