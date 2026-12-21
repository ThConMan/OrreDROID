/* New moves' descriptions (Generation 4's and packs' moves, host/pokemonpacks.c and host/xd/packs.c), broken into
 * lines that fit the windows the game shows a move's description in: the summary's moves page, learning a move, the
 * Move Deleter and relearner, XD's tutor and the rest.
 *
 * The game doesn't wrap text: a description's lines are the message's own line breaks (0xFFFF then control 0), and
 * every window was made for the descriptions the disc has, which all fit it. So the room a description has is the
 * room the game's own descriptions take: the widest and the tallest of them as the game measures them (GSmsgGetRect,
 * the font's own glyph widths, in the font of the description's message group). A new description is broken at its
 * spaces, a word to the line while it still fits that width (measured the same way; two lines are then evened out),
 * and should then be no taller than the tallest of the game's (two lines in both games). One that is still too tall or too wide is logged: the
 * launcher's descriptions are written to fit. A line feed in a description (U+000A) breaks the line there.
 *
 * A description's text in its group needs room for its line breaks, which take a byte more than the spaces they
 * replace: colo_move_doc_bytes. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

extern s32 GSmsgGetRect(u32 key);
extern gptr GSmsgGetGSchar(u32 key);

typedef struct { int w, h; } Room;

static int width_of(s32 rect) { return (s16)((u32)rect >> 16) + 1; }
static int height_of(s32 rect) { return (s16)(rect & 0xFFFF); }

/* The group in the game's list (from `first`) that message `key` is drawn from: the one the game finds it in
 * (GSmsgGetGSchar), as many of the game's groups share an id (most are 0, as the game's own keys have no group) */
static gptr group_of(gptr first, u32 key)
{
    gptr text = key ? (gptr)GSmsgGetGSchar(key) : 0;
    if (!text) return 0;
    for (gptr g = first; g; g = rd32(g + 8)) {
        if (rd16(g) != key >> 20) continue;
        for (u32 i = 0, n = rd16(g + 4); i < n; i++)
            if (rd32(g + 0x10 + i * 8) == (key & 0xFFFFF) && g + rd32(g + 0x14 + i * 8) == text) return g;
    }
    return 0;
}

/* Puts one of the port's message groups at the end of the game's list of groups (from `first`), in the font of the
 * group message `font_key` is in (a group has one font, the header's byte 3, and its line spacing goes with it). With
 * `need_font` it waits (returns 0) until that message is there; without, it takes the font of the last group with
 * `font_key`'s group id meanwhile (as the names always did), so the group never joins in font 0 when another is there.
 * Returns 1 once `group` is in the list. */
int colo_msg_group_join(gptr first, gptr group, u32 font_key, int need_font)
{
    extern gptr GSmsgOpen(gptr group);
    if (!group) return 0;
    u32 id = rd16(group);
    for (gptr g = first; g; g = rd32(g + 8)) {
        if (g == group) return 1;
        if (rd16(g) == id) {
            static u32 said[8]; static u32 n_said;
            u32 k = 0;
            while (k < n_said && said[k] != id) k++;
            if (k == n_said && n_said < 8) { said[n_said++] = id; colo_log("messages: message group %x is the game's own\n", id); }
            return 1;
        }
    }
    gptr from = group_of(first, font_key);
    if (!from && need_font) return 0;
    if (!from)   /* (its exact group isn't there yet: the last with its id) */
        for (gptr g = first; g; g = rd32(g + 8)) if (rd16(g) == font_key >> 20) from = g;
    if (from) wr8(group + 3, rd8(from + 3));
    GSmsgOpen(group);
    colo_log("messages: group %x joins in font %u (message %x's)\n", id, rd8(group + 3), font_key);
    return 1;
}

/* the bytes a description of `units` characters takes in its message group, with its line breaks and its end */
u32 colo_move_doc_bytes(u32 units) { return ((units + 1) * 2 + units + 1) & ~1u; }

/* The room the game's own descriptions take: rows 1 to rows - 1 of the move table. 0 while the font isn't there to
 * measure with (a description would measure 0 wide). */
static int game_room(gptr table, u32 rows, u32 row, u32 doc_at, Room* room)
{
    room->w = room->h = 0;
    u32 widest = 0;
    for (u32 r = 1; r < rows; r++) {
        u32 key = rd32(table + r * row + doc_at);
        if (!key || !GSmsgGetGSchar(key)) continue;
        s32 rect = GSmsgGetRect(key);
        if (width_of(rect) > room->w) { room->w = width_of(rect); widest = r; }
        if (height_of(rect) > room->h) room->h = height_of(rect);
    }
    if (room->w > 32 && room->h > 8) {
        u32 key = rd32(table + widest * row + doc_at);
        colo_log("move descriptions: the game's widest is move %u's (message %x)\n", widest, key);
        return 1;
    }
    return 0;
}

/* a description's text as ASCII for the log, lines split by | */
static void say(const u8* t, u32 bytes, char* o, size_t n)
{
    size_t k = 0;
    for (u32 i = 0; i + 1 < bytes && k + 2 < n;) {
        u16 c = (u16)(t[i] << 8 | t[i + 1]);
        if (!c) break;
        if (c == 0xFFFF) { o[k++] = '|'; i += 3; continue; }
        o[k++] = c < 0x80 ? (char)c : '?';
        i += 2;
    }
    o[k] = 0;
}

/* a line of words [from, to) of the text `doc`, measured as message `key` (written at `at` for it) */
typedef struct { u32 at, end; int forced; } Word;
static u32 put_line(u8* o, const u8* doc, const Word* w, u32 from, u32 to)
{
    u32 n = 0;
    for (u32 k = from; k < to; k++) {
        if (k > from) { o[n++] = 0; o[n++] = ' '; }
        memcpy(o + n, doc + w[k].at * 2, (w[k].end - w[k].at) * 2);
        n += (w[k].end - w[k].at) * 2;
    }
    return n;
}
static int line_width(u32 key, gptr at, const u8* doc, const Word* w, u32 from, u32 to)
{
    static u8 o[2 * 512 + 2];
    u32 n = put_line(o, doc, w, from, to);
    o[n++] = 0; o[n++] = 0;
    memcpy(G(at), o, n);
    return width_of(GSmsgGetRect(key));
}

/* One description, `key` in the game's messages, from the launcher's text (UTF-16, big-endian, `n` characters): broken
 * into lines in place. Each line takes words while they fit (a line feed always ends one); two lines are then evened
 * out, the break put where the wider of them is narrowest, as the game's own two-line descriptions have it. Returns 1
 * when it fits the room. */
static int fit(const Room* room, u32 key, const u8* doc, u32 n, u32 move, int log_each)
{
    static Word w[512];
    static u32 starts[512];   /* the word each line starts with */
    static u8 out[3 * 512 + 8];
    gptr at = GSmsgGetGSchar(key);
    if (!at || n > 512) return 1;
    u32 words = 0;
    #define SPACE(i) (doc[(i) * 2] == 0 && (doc[(i) * 2 + 1] == ' ' || doc[(i) * 2 + 1] == '\n'))
    for (u32 i = 0; i < n;) {
        int forced = 0;
        for (; i < n && SPACE(i); i++) if (doc[i * 2 + 1] == '\n') forced = 1;
        if (i >= n) break;
        u32 j = i;
        while (j < n && !SPACE(j)) j++;
        w[words].at = i; w[words].end = j; w[words].forced = forced && words; words++;
        i = j;
    }
    #undef SPACE
    if (!words) return 1;
    /* a word to the line while it fits */
    u32 lines = 0, any_forced = 0;
    starts[lines++] = 0;
    for (u32 k = 1; k < words; k++) {
        any_forced |= (u32)w[k].forced;
        if (w[k].forced || line_width(key, at, doc, w, starts[lines - 1], k + 1) > room->w) starts[lines++] = k;
    }
    /* two lines, evened out */
    if (lines == 2 && !any_forced) {
        int best = 0x7FFF;
        for (u32 k = 1; k < words; k++) {
            int a = line_width(key, at, doc, w, 0, k), b = line_width(key, at, doc, w, k, words), wider = a > b ? a : b;
            if (wider <= room->w && wider < best) { best = wider; starts[1] = k; }
        }
    }
    u32 len = 0;
    for (u32 l = 0; l < lines; l++) {
        if (l) { out[len++] = 0xFF; out[len++] = 0xFF; out[len++] = 0; }
        len += put_line(out + len, doc, w, starts[l], l + 1 < lines ? starts[l + 1] : words);
    }
    out[len++] = 0; out[len++] = 0;
    memcpy(G(at), out, len);
    s32 rect = GSmsgGetRect(key);
    int fits = width_of(rect) <= room->w && height_of(rect) <= room->h;
    if (log_each || !fits) {
        char text[1024];
        say(out, len, text, sizeof text);
        colo_log("move descriptions: move %u %s %dx%d (room %dx%d): %s\n", move, fits ? "fits" : "DOES NOT FIT",
                 width_of(rect), height_of(rect), room->w, room->h, text);
    }
    return fits;
}

/* Fits the new moves' descriptions once the game's are there to measure: `table` is the move table (rows of `row`
 * bytes, the description's message key at `doc_at`) whose first `rows` rows are the game's own; description i is
 * message `group` << 20 | (first + i), docs[i] its text of doc_n[i] characters, moves[i] its move. Returns 1 when done
 * (call it again until then). */
int colo_move_docs_fit(gptr table, u32 rows, u32 row, u32 doc_at, u32 group, u32 first, u32 count,
                       const u8* const* docs, const u16* doc_n, const u16* moves)
{
    Room room;
    if (!table || !rows || !count || !GSmsgGetGSchar(group << 20 | first)) return 0;
    if (!game_room(table, rows, row, doc_at, &room)) return 0;
    static int log_each = -1;
    if (log_each < 0) log_each = getenv("COLO_MOVE_DOCS_LOG") && !strcmp(getenv("COLO_MOVE_DOCS_LOG"), "1");
    u32 fitting = 0;
    for (u32 i = 0; i < count; i++) fitting += (u32)fit(&room, group << 20 | (first + i), docs[i], doc_n[i], moves[i], log_each);
    colo_log("move descriptions: %u of %u new ones fit the game's own room, %dx%d\n", fitting, count, room.w, room.h);
    return 1;
}
