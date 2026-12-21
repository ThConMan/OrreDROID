/* A randomized gift's name in the story's text, a port fix for the randomizer (host/randomizer.c's gifts).
 *
 * The story's lines name some gifts in their text, not by a tag: Colosseum's Plusle, whom DUKING's family and the story
 * talk about from its kidnapping to its gift (21 lines in Phenac City, Pyrite Town and the cave; "PLUSLE was transferred
 * to the PC." too), and in XD Hordel's Elekid (the trade for the Togepi, 5 lines) and Mt. Battle's Chikorita, Cyndaquil
 * and Totodile (the choice's three names, which "So, you'll take my ...?" and "Obtained the ...!" repeat). A run that
 * randomizes gifts gives another Pokemon, and those lines still named the disc's.
 *
 * Each time the game opens a message group (GSmsgOpen, through host/language.c), each such line the game can find is
 * written again with the gift's species' name where its own was, into a group of this file's that goes first in the
 * game's list (as a language pack's do), so the game finds it there. The names are the game's own (the species' name
 * messages), so a language pack's lines and names are followed too. A line written is the same each time, so a group is
 * only written again when its lines change, and into the other of two buffers, so text a window is showing stays where
 * it is. With no run, or a run that leaves gifts, the group leaves the list and the game's lines show. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if COLO_XD
#define MSG_SYSTEM 0x804E8348u   /* _pMw (host/language.c) */
#define MSG_GROUPS 4u
#else
#define MSG_SYSTEM 0x80478B08u   /* lbl_80478B08 */
#define MSG_GROUPS 8u
#endif

extern u32 colo_randomizer_gift(u32 gift);   /* host/randomizer.c: the run's species for a gift, 0 for none */
extern u32 colo_species_name(u32 id);        /* and a species' name message */

typedef struct { u16 gift, species; u32 keys[24]; } GiftLines;
#if COLO_XD
static const GiftLines GIFT_LINES[] = {
    { 8, 239, { 0xA438, 0xA43B, 0xA43C, 0xA43E, 0xA443 } },   /* Elekid: Hordel (S1_shop_1F) */
    { 12, 152, { 0x7A49 } },   /* Chikorita, Cyndaquil and Totodile: Mt. Battle's choice (D2_crater_colo) */
    { 13, 155, { 0x7A4A } },
    { 14, 158, { 0x7A4B } },
};
#else
static const GiftLines GIFT_LINES[] = {
    { 1 /* GIFT_PLUSLE */, 353, { 0x4FDD, 0x5060, 0x5063, 0x511C,           /* M2_building_1F */
                                  0x5B32, 0x5B34,                           /* M2_building_4F */
                                  0x5AB9, 0x5B31, 0x5B40, 0x5B43,           /* M2_cave_1F_2 */
                                  0x5A8A, 0x5A8B, 0x5B04, 0x5B18, 0x5B1D, 0x5B1E,   /* M2_guild_1F_1 (DUKING's house) */
                                  0x50E0, 0x511D, 0x5558, 0x5A57, 0x5A69 } },       /* M2_guild_1F_2 */
};
#endif
enum { NLINES = sizeof GIFT_LINES / sizeof *GIFT_LINES, BUFFER = 0x10000, MAX_TEXT = 0x1000, MAX_ENTRIES = 64 };

static gptr buffers[2];   /* game memory: the group, in one or the other */
static int current = -1;  /* the buffer the listed group is in, -1 for none listed */

static int own(gptr g) { return buffers[0] && (g == buffers[0] || g == buffers[1]); }

/* a message's text as the game finds it (GSmsgFindMessage), passing over this file's group; 0 for none */
static gptr find(u32 key, u8* font)
{
    gptr sys = rd32(MSG_SYSTEM);
    u32 id = key >> 20, index = key & 0xFFFFF;
    for (gptr g = sys ? rd32(sys + MSG_GROUPS) : 0; g; g = rd32(g + 8)) {
        if (own(g) || rd16(g) != id) continue;
#if COLO_XD
        if (key < 60000 && (rd8(g + 6) != 'U' || rd8(g + 7) != 'S')) continue;   /* (the game's language's groups only) */
#endif
        u32 lo = 0, hi = rd16(g + 4);
        while (lo < hi) {
            u32 mid = (lo + hi) / 2, k = rd32(g + 0x10 + 8 * mid);
            if (k == index) { if (font) *font = rd8(g + 3); return g + rd32(g + 0x14 + 8 * mid); }
            if (k < index) lo = mid + 1; else hi = mid;
        }
    }
    return 0;
}

/* the bytes of a control code (0xFFFF, its byte, its argument bytes: the extras repository's colomsg.py ARGS) */
static u32 control_size(u8 code) { return 3 + (code == 0x07 || code == 0x09 || code == 0x38 || code == 0x53 || code == 0x5B || code == 0x5C); }

/* a name's characters (to its end or a control code), as UTF-16BE bytes; its length in bytes */
static u32 name_of(u32 species, u8* out, u32 room)
{
    gptr t = find(colo_species_name(species), NULL);
    u32 n = 0;
    for (; t && n + 2 <= room; n += 2) {
        u16 c = rd16(t + n);
        if (!c || c == 0xFFFF) break;
        out[n] = (u8)(c >> 8); out[n + 1] = (u8)c;
    }
    return n;
}

/* text with each `from` replaced by `to`; its length in bytes with its 0 end, 0 when it doesn't fit or has no `from` */
static u32 rewrite(gptr text, const u8* from, u32 from_n, const u8* to, u32 to_n, u8* out, u32 room)
{
    u32 n = 0, found = 0;
    for (gptr p = text; n + 2 <= room;) {
        u16 c = rd16(p);
        if (!c) { out[n++] = 0; out[n++] = 0; return found ? n : 0; }
        u32 step = c == 0xFFFF ? control_size(rd8(p + 2)) : 2;
        if (c != 0xFFFF && from_n && !memcmp(G(p), from, from_n)) {
            if (n + to_n > room) return 0;
            memcpy(out + n, to, to_n); n += to_n; p += from_n; found++;
            continue;
        }
        if (n + step > room) return 0;
        memcpy(out + n, G(p), step); n += step; p += step;
    }
    return 0;
}

static void unlink_group(gptr sys, gptr g)
{
    gptr next = rd32(g + 8), prev = rd32(g + 12);
    if (prev) wr32(prev + 8, next); else if (rd32(sys + MSG_GROUPS) == g) wr32(sys + MSG_GROUPS, next);
    if (next) wr32(next + 12, prev);
    wr32(g + 8, 0); wr32(g + 12, 0);
}

static void link_first(gptr sys, gptr g)
{
    gptr head = rd32(sys + MSG_GROUPS);
    wr32(g + 8, head); wr32(g + 12, 0);
    if (head) wr32(head + 12, g);
    wr32(sys + MSG_GROUPS, g);
}

/* Test aid: COLO_TEST_TEXT=key[,key...] (hex) logs each of those messages' text as the game finds it (GSmsgGetGSchar)
 * whenever it is another than the last logged, each time the game opens a message group; control codes as {xx} */
static void test_text(void)
{
    static u32 last[32];
    const char* e = getenv("COLO_TEST_TEXT");
    extern gptr GSmsgGetGSchar(u32 key);
    u32 i = 0;
    for (const char* k = e; k && *k && i < 32; k = strchr(k, ',') ? strchr(k, ',') + 1 : NULL, i++) {
        u32 key = (u32)strtoul(k, NULL, 16), sum = 0x811C9DC5u;
        gptr t = GSmsgGetGSchar(key);
        char out[1024];
        u32 n = 0;
        for (gptr p = t; p && n + 8 < sizeof out;) {
            u16 c = rd16(p);
            if (!c) break;
            if (c == 0xFFFF) { n += (u32)snprintf(out + n, sizeof out - n, "{%02x}", rd8(p + 2)); p += control_size(rd8(p + 2)); continue; }
            out[n++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
            p += 2;
        }
        out[n] = 0;
        for (u32 j = 0; j < n; j++) sum = (sum ^ (u8)out[j]) * 0x01000193u;
        if (!t) sum = 1;
        if (sum == last[i]) continue;
        last[i] = sum;
        colo_log("test text: %x: %s\n", key, t ? out : "(none)");
    }
}

static void gift_text(void);
/* the game opened a message group (host/language.c's __wrap_GSmsgOpen, after a language pack's groups) */
void colo_gift_text(void)
{
    gift_text();
    test_text();
}

static void gift_text(void)
{
    gptr sys = rd32(MSG_SYSTEM);
    if (!sys) return;
    for (int b = 0; b < 2 && buffers[0]; b++) {   /* out of the list while the game's lines are read */
        int listed = 0;
        for (gptr g = rd32(sys + MSG_GROUPS); g && !listed; g = rd32(g + 8)) listed = g == buffers[b];
        if (listed) unlink_group(sys, buffers[b]);
    }
    static u8 group[BUFFER];
    static struct { u32 key, off; } entries[MAX_ENTRIES];
    static u8 strings[BUFFER];
    u32 n = 0, size = 0;
    u8 font = 0;
    for (u32 i = 0; i < NLINES; i++) {
        u32 now = colo_randomizer_gift(GIFT_LINES[i].gift);
        if (!now || now == GIFT_LINES[i].species) continue;
        u8 from[64], to[64];
        u32 from_n = name_of(GIFT_LINES[i].species, from, sizeof from), to_n = name_of(now, to, sizeof to);
        if (!from_n || !to_n) continue;
        for (u32 k = 0; k < 24 && GIFT_LINES[i].keys[k] && n < MAX_ENTRIES; k++) {
            u8 f = 0;
            gptr text = find(GIFT_LINES[i].keys[k], &f);
            u32 m = text ? rewrite(text, from, from_n, to, to_n, strings + size, MAX_TEXT < sizeof strings - size ? MAX_TEXT : (u32)(sizeof strings - size)) : 0;
            if (!m) continue;
            if (!n) font = f;
            entries[n].key = GIFT_LINES[i].keys[k] & 0xFFFFF;
            entries[n++].off = size;
            size += m;
        }
    }
    if (!n) { current = -1; return; }
    /* the group (0x10-byte header, 8-byte entries by key, strings; host/language.c's make_group): the keys are in order */
    for (u32 i = 1; i < n; i++)
        for (u32 j = i; j > 0 && entries[j - 1].key > entries[j].key; j--) { __typeof__(entries[0]) t = entries[j]; entries[j] = entries[j - 1]; entries[j - 1] = t; }
    u32 table = 0x10 + 8 * n, total = table + size;
    if (total > BUFFER) { current = -1; return; }
    memset(group, 0, table);
    group[3] = font;
    group[4] = (u8)(n >> 8); group[5] = (u8)n;
#if COLO_XD
    group[6] = 'U'; group[7] = 'S';
#else
    group[6] = 'L'; group[7] = 'P';
#endif
    for (u32 i = 0; i < n; i++) {
        u32 at = 0x10 + 8 * i, off = table + entries[i].off;
        for (int b = 0; b < 4; b++) { group[at + b] = (u8)(entries[i].key >> (24 - 8 * b)); group[at + 4 + b] = (u8)(off >> (24 - 8 * b)); }
    }
    memcpy(group + table, strings, size);
    if (!buffers[0]) {
        buffers[0] = colo_low_alloc(BUFFER);
        buffers[1] = colo_low_alloc(BUFFER);
        if (!buffers[0] || !buffers[1]) { buffers[0] = buffers[1] = 0; return; }
        memset(G(buffers[0]), 0, BUFFER); memset(G(buffers[1]), 0, BUFFER);
    }
    /* the same lines as the listed group's: that group again, else the other buffer */
    int same = current >= 0 && !memcmp(G(buffers[current]) + 0x10, group + 0x10, total - 0x10) && rd8(buffers[current] + 3) == font;
    if (!same) {
        current = current == 0 ? 1 : 0;
        memcpy(G(buffers[current]), group, total);
        colo_log("gift text: %u line%s name the gift the run gives\n", n, n == 1 ? "" : "s");
    }
    link_first(sys, buffers[current]);
}

