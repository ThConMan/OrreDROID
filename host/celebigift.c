/* Celebi from Eagun, a port feature: once every Shadow Pokemon of the story is purified, talking to EAGUN in his
 * house in Agate Village gives the player CELEBI, as the Japanese extra disc did.
 *
 * Retail has the whole event, unused: the extra disc was this executable with version minor 4 (GSgetVersionMinor),
 * which boots to its own title (floor 0x320) instead of the game's, reads the player's story save from the card, and
 * on floor 0x323 has EAGUN give CELEBI (exDiscCelebiEvent, src/game/menu/menu_range_8007109C.c) once
 * fn_801EE398 says every story Shadow Pokemon is purified. The game disc's executable is minor 6, so nothing reaches
 * it, but its text (the system_tool messages 0x43A1-0x43AC), the gift (heroPokemonGetCelebi: level 10, OT AGATE,
 * ID 31121) and its flag (0xAB1, set once CELEBI is given; std078_flagSetFalse sets a flag to 1 despite its name)
 * are all in the US game. This plays the event's lines in order when EAGUN speaks in his house, in place of his line:
 *
 *   0x43A1 "...You've managed to purify all the SHADOW POKeMON in the ORRE REGION?!"
 *   0x43A2 "Hm? Wh-What's that?! It... It's CELEBI!"
 *   0x43A3 "CELEBI appears to be celebrating your success too"
 *   0x43A4 "CELEBI descended to settle in front of <player>!"
 *   then, with room in the party, the gift, the fanfare and 0x43A8 "<player> obtained CELEBI!";
 *   without, 0x43A6 (make room in your party, then come back), and the event waits for the next talk.
 *
 * The extra disc's lines about sharing CELEBI with a friend's game (0x43AA on) are left out: that was a feature of
 * the extra disc, not of the story. The last line is left open for EAGUN's script to close, as his own line would be.
 *
 * EAGUN speaking: his house's script opens each of his lines with std054_characterTalk, which opens it with
 * winMsgOpenFieldWithSE (wrapped in host/shadowtrade.c), which calls in here. The speaker's name it sets (msgctrl
 * 0x59) reads 0 in the port, so EAGUN is told by his own lines on his house's floor (0x2C, M3_houseC_1F). Only lines
 * of his that are a statement are replaced (EAGUN_LINES), never one his script follows with a question.
 *
 * The event's lines are system_tool messages, a group the menus load (carde_menu.fsys and others), not the field.
 * The first time the event is due, they are copied from the player's disc into a message group of the port's own,
 * which joins the game's groups as host/starters.c's does. Its id is the game's (0), not one of the port's (0x7C5 on):
 * GSmsgGetGSchar searches only the groups whose id is the key's top 12 bits, and moves on to the next group of that id
 * when one hasn't the key, so the lines keep their own keys. No text is kept here.
 *
 * COLO_EAGUN_CELEBI=0 turns it off. COLO_EAGUN_CELEBI_LOG=1 logs every line EAGUN speaks and why it was kept. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

extern void __real_winMsgOpenFieldWithSE(u32 message, s32 window, s32 a, s32 b);
extern void winMsgClose(s32 wait);
extern void soundStartSE(u32 id);
extern void std130_soundUnk_801653cc(u32 id, u32 a, u32 volume);
extern u8 std081_flagCheckTrue(s32 flag);
extern void std078_flagSetFalse(s32 flag);   /* sets the flag to 1 */
extern u8 fn_801EE398(void);                 /* every story Shadow Pokemon purified */
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroGetStatus(gptr hero, u32 field, u32 index);
extern u8 pokemonCheckValid(gptr pokemon);
extern void heroPokemonGetCelebi(gptr hero);
extern gptr floorDataBiosGetCurrentPtr(void);
extern u32 floorDataBiosGetFloorID(gptr floor);
extern gptr GSmsgGetGSchar(u32 key);
extern gptr GSmsgOpen(gptr group);
extern s64 colo_disc_read(void* dst, u64 off, u64 len);

#define MESSAGES       0x80478B08u   /* the message system: its first group at +8 */
#define MESSAGE_GROUPS 8
#define GAME_GROUP     0             /* the group id of the game's own messages: a key's top 12 bits name its group */
#define EVENT_ARCHIVE  "/carde_menu.fsys"
#define EVENT_MEMBER   "system_tool"
#define TYPE_MSG       0x0A

#define EAGUN_HOUSE    0x2C
#define FLAG_GIVEN     0xAB1
#define SE_CELEBI      0x4C7
#define JINGLE_GOT     0x3D2

#define MSG_ALL_PURIFIED 0x43A1
#define MSG_ITS_CELEBI   0x43A2
#define MSG_CELEBRATING  0x43A3
#define MSG_DESCENDED    0x43A4
#define MSG_PARTY_FULL   0x43A6
#define MSG_OBTAINED     0x43A8

/* EAGUN's lines in his house (M3_houseC_1F's messages) that end his talk with no question after them; 0x557C,
 * "Bring down the criminal syndicate threatening world peace.", is the one he says once the story has reached him */
static const u32 EAGUN_LINES[] = { 0x51DB, 0x51DD, 0x51E1, 0x51EB, 0x51ED, 0x557C };

static const u32 EVENT_KEYS[] = { MSG_ALL_PURIFIED, MSG_ITS_CELEBI, MSG_CELEBRATING, MSG_DESCENDED, MSG_PARTY_FULL, MSG_OBTAINED };
#define EVENT_COUNT (sizeof EVENT_KEYS / sizeof *EVENT_KEYS)

static int running;
static gptr group;
static int group_failed;

static u32 be16p(const u8* p) { return (u32)p[0] << 8 | p[1]; }
static u32 be32p(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

/* a message's bytes up to its end (a 0 unit): UTF-16 big-endian, a control being 0xFFFF and a byte */
static u32 text_bytes(const u8* d, u32 n, u32 at)
{
    u32 i = at;
    while (i + 2 <= n) {
        const u32 unit = be16p(d + i);
        if (!unit) return i - at;
        i += unit == 0xFFFF ? 3 : 2;
    }
    return 0;
}

/* the member `name` of type `type` in an FSYS archive, unpacked (NULL if absent) */
static u8* archive_member(const u8* f, u32 n, const char* name, u32 type, u32* out_n)
{
    if (n < 0x40 || memcmp(f, "FSYS", 4)) return NULL;
    const u32 count = be32p(f + 0xC), table = be32p(f + 0x18);
    if (table > n - 4) return NULL;
    const u32 list = be32p(f + table);
    for (u32 k = 0; list <= n - 4 && k < count && 4 * k <= n - 4 - list; k++) {
        const u32 e = be32p(f + list + 4 * k);
        if (!e || e > n - 0x28) break;
        const u32 name_at = be32p(f + e + 0x24);
        if ((be32p(f + e) >> 8 & 0xFF) != type || name_at >= n || !memchr(f + name_at, 0, n - name_at)
            || strcmp((const char*)f + name_at, name)) continue;
        const u32 off = be32p(f + e + 4), size = be32p(f + e + 8), stored = be32p(f + e + 0x14);
        if (be32p(f + e + 0xC) & 0x80000000u) return off <= n && stored <= n - off ? colo_lzss_read(f + off, stored, out_n) : NULL;
        if (off > n || size > n - off) return NULL;
        u8* o = malloc(size);
        if (o) { memcpy(o, f + off, size); *out_n = size; }
        return o;
    }
    return NULL;
}

/* the event's lines, copied from the disc's system_tool messages into a group of their own (0 if they can't be) */
static gptr make_group(void)
{
    u32 off, n;
    if (colo_fst_find(EVENT_ARCHIVE, &off, &n) < 0) return 0;
    u8* f = malloc(n);
    if (!f || colo_disc_read(f, off, n) != (s64)n) { free(f); return 0; }
    u32 mn = 0;
    u8* m = archive_member(f, n, EVENT_MEMBER, TYPE_MSG, &mn);
    free(f);
    if (!m || mn < 0x10) { free(m); return 0; }
    u32 at[EVENT_COUNT], len[EVENT_COUNT], size = 0x10 + EVENT_COUNT * 8;
    const u32 entries = be16p(m + 4);
    for (u32 k = 0; k < EVENT_COUNT; k++) {
        at[k] = len[k] = 0;
        for (u32 i = 0; i < entries && 0x18 + i * 8 <= mn; i++)
            if (be32p(m + 0x10 + i * 8) == EVENT_KEYS[k]) { at[k] = be32p(m + 0x14 + i * 8); break; }
        if (at[k] && at[k] < mn) len[k] = text_bytes(m, mn, at[k]);
        if (!len[k]) { free(m); return 0; }
        size += len[k] + 2;
    }
    const gptr g = colo_low_alloc(size);
    memset(G(g), 0, size);
    wr16(g, GAME_GROUP); wr16(g + 4, (u16)EVENT_COUNT);
    u32 to = 0x10 + EVENT_COUNT * 8;
    for (u32 k = 0; k < EVENT_COUNT; k++) {   /* EVENT_KEYS is in key order, as the game's search needs */
        wr32(g + 0x10 + k * 8, EVENT_KEYS[k]); wr32(g + 0x14 + k * 8, to);
        for (u32 i = 0; i < len[k]; i++) wr8(g + to + i, m[at[k] + i]);
        to += len[k] + 2;
    }
    free(m);
    return g;
}

/* the group joins the game's (once per message system), with the font of its first group */
static int attach_group(void)
{
    if (!group && !group_failed && !(group = make_group())) {
        group_failed = 1;
        colo_log("eagun celebi: the event's messages (%s, %s) couldn't be read from the disc\n", EVENT_ARCHIVE, EVENT_MEMBER);
    }
    const gptr system = rd32(MESSAGES);
    if (!group || !system || !rd32(system + MESSAGE_GROUPS)) return 0;
    for (gptr g = rd32(system + MESSAGE_GROUPS); g; g = rd32(g + 8)) {
        if (g == group) return 1;
        if (rd16(g) == 0) wr8(group + 3, rd8(g + 3));
    }
    GSmsgOpen(group);
    return 1;
}

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_EAGUN_CELEBI"); on = !(e && e[0] == '0'); }
    return on;
}
static int logging(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_EAGUN_CELEBI_LOG"); on = e && e[0] == '1'; }
    return on;
}

static int party_has_room(gptr hero)
{
    for (u32 i = 0; i < 6; i++)
        if (pokemonCheckValid(heroGetStatus(hero, 3, i)) != 1) return 1;
    return 0;
}

static void say(u32 message, s32 window, s32 a, s32 b) { __real_winMsgOpenFieldWithSE(message, window, a, b); }
static void say_and_close(u32 message, s32 window, s32 a, s32 b) { say(message, window, a, b); winMsgClose(1); }

/* winMsgOpenFieldWithSE (host/shadowtrade.c): 1 when the line was EAGUN's and the event was played instead */
int colo_celebi_gift_line(u32 message, s32 window, s32 a, s32 b)
{
    if (!enabled() || running) return 0;
    int listed = 0;
    for (u32 i = 0; i < sizeof EAGUN_LINES / sizeof *EAGUN_LINES; i++) listed |= EAGUN_LINES[i] == message;
    if (!listed) return 0;
    const gptr floor = floorDataBiosGetCurrentPtr();
    if (!floor || floorDataBiosGetFloorID(floor) != EAGUN_HOUSE) return 0;
    const int given = std081_flagCheckTrue(FLAG_GIVEN) == 1;
    const int purified = !given && fn_801EE398() == 1;
    const int text = purified && attach_group() && GSmsgGetGSchar(MSG_ALL_PURIFIED) && GSmsgGetGSchar(MSG_OBTAINED);
    if (logging()) {
        colo_log("eagun celebi: line %#x: %s\n", message, given ? "CELEBI already given" : !purified ? "not every Shadow Pokemon is purified"
                 : !text ? "the event's messages aren't loaded" : "giving CELEBI");
    }
    if (!text) return 0;

    running = 1;
    say_and_close(MSG_ALL_PURIFIED, window, a, b);
    say_and_close(MSG_ITS_CELEBI, window, a, b);
    soundStartSE(SE_CELEBI);
    say_and_close(MSG_CELEBRATING, window, a, b);
    say_and_close(MSG_DESCENDED, window, a, b);
    const gptr hero = savedataGetStatus(0, 2);
    if (!party_has_room(hero)) {
        if (logging()) colo_log("eagun celebi: the party is full: EAGUN asks for room\n");
        say(MSG_PARTY_FULL, window, a, b);
    } else {
        heroPokemonGetCelebi(hero);
        std078_flagSetFalse(FLAG_GIVEN);
        if (logging()) colo_log("eagun celebi: CELEBI given, flag %#x now %u\n", FLAG_GIVEN, std081_flagCheckTrue(FLAG_GIVEN));
        std130_soundUnk_801653cc(JINGLE_GOT, 0, 0xFF);
        say(MSG_OBTAINED, window, a, b);
    }
    running = 0;
    return 1;
}
