/* Language packs: the game in another language, on the US disc. COLO_LANGUAGE names a pack: a code
 * (fr, de, es, it, or any other a pack is made for), read from mods/languages/<code>, or a pack's
 * folder. The launcher installs the packs, made from the European disc by the extras repository's
 * tools/languages/make_language_packs.py; its README.txt describes the files. Both games read them,
 * each its own packs (a pack's keys are its game's):
 *
 *   text.txt     the text, by message key. The game finds a message by walking its message groups
 *                (GSmsgFindMessage) and taking the first that has the key, so the pack's lines, as
 *                one group per font, go at the front of that list (each time the game opens a
 *                group, as the list may have been emptied). A key a pack leaves out keeps the
 *                game's own line.
 *   font.bin     glyph banks put first in the chains of the fonts they name (_msgGetCodeInfo looks
 *                a character up bank by bank), so they add characters and replace drawings; HD text
 *                draws them as it draws the font's own (hdfont.c).
 *   sprites.txt  menu pictures cut from translated sheets: the sprite table's rectangles and
 *                textures (menuSpriteBiosGetPtr), changed once, each line checking the original.
 *                The menu items that show them take PAL's fit (below), so a picture cut to another
 *                size than the English one keeps its size, as PAL draws it, instead of stretching.
 *   files/       archive members used in place of the disc's (hdmodels.c serves the archive).
 *
 * XD: its message system is laid out as Colosseum's but for where its fields are (MSG_*), and it looks a key up only
 * in the groups whose id is the key's top 12 bits, and, for keys under 60000, whose region tag is the game's language
 * (the US disc's: "US"); a key above 0xFFFFF goes in a group of that id. XD opens a floor's own fonts with the floor
 * and closes them again (GSmsgFontOpen, GSmsgFontClose): a bank goes first in its font's chain once the game has that
 * font, and stays there when the game's own banks of it close. The archive members are served here, stored as they
 * are (colo_language_open, from host/xd/online.c's colo_hd_models_open). sprites.txt and PAL's item fits are
 * Colosseum's tables: XD leaves them out.
 *
 * Nothing changes without COLO_LANGUAGE, and a pack's missing file changes nothing of its kind. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if COLO_XD
#define MSG_SYSTEM 0x804E8348u      /* _pMw: the message system (MsgSys) */
#define MSG_GROUPS 4u               /* its groups (banks) */
#define MSG_FONT_COUNT 2u
#define MSG_FONT_SLOTS 0x20u
#define GROUP_TAG "US"              /* a group's region tag: the language the game plays in (fn_8010B208) */
#define MAX_KEY 0xFFFFFFFFul        /* a key's top 12 bits are its group's id */
#else
#define MSG_SYSTEM 0x80478B08u      /* lbl_80478B08: the message system (groups +8, font count +4, font slots +0x24) */
#define MSG_GROUPS 8u
#define MSG_FONT_COUNT 4u
#define MSG_FONT_SLOTS 0x24u
#define GROUP_TAG "LP"
#define MAX_KEY 0xFFFFFul           /* keys are the game's, global */
#endif
#if !COLO_XD
#define SPRITES 0x802E7CE8u         /* lbl_802E7CE8: the menu sprites, 0x18 bytes each */
#define NSPRITES 986u               /* lbl_80478908[0] */
#define ITEMS 0x802EF0A8u           /* lbl_802EF0A8: the menu items, 0x1C bytes each */
#define NITEMS 4818u
#endif

static int state = -1;              /* -1 not looked at, 0 no pack, 1 a pack */
static char dir[1024];
static char code[64];
#define MAX_GROUPS 64
static gptr groups[MAX_GROUPS];     /* the text: a group for each font (0 or 1) and, in XD, each group id */
static int ngroups;
static gptr font_files;             /* font.bin, in game memory */
static u32 font_n;
#if !COLO_XD
static int fonts_done, sprites_done;
#endif

#if COLO_XD
/* ---- the title menu's big buttons (NEW GAME, CONTINUE, VS MODE: _menu_item_xd's items 68-70, at 0x803CD508). Each
 * label is drawn from its item's top, and the US table places each item for its English label's lines: NEW GAME's two
 * at y 272, CONTINUE's and VS MODE's one at 284, half a line (12) lower. (PAL's table leaves the labels out: its code
 * fills them in.) A pack's label with more or fewer lines (German STORY-\nMODUS and KAMPF-\nMODUS, Italian
 * MODALITÀ\nVS) moves its item by as much, so it stays centred on its button instead of hanging below it. */
#define TITLE_ITEMS 0x803CDC78u
static const u32 TITLE_KEYS[3] = {0x4449, 0x444A, 0x444C};
static int title_lines[3];          /* the pack's label's lines, 0 when it has none */

/* the lines a text.txt line's text shows: a trailing line break (Spanish CONTINUAR\n) or one followed only by control
 * codes adds none */
static int shown_lines(const char* s, const char* end)
{
    int lines = 1, breaks = 0;
    while (s < end) {
        if (*s == '{') { const char* close = memchr(s, '}', (size_t)(end - s)); s = close ? close + 1 : end; continue; }
        if (*s == '\\' && s + 1 < end && s[1] == 'n') { breaks++; s += 2; continue; }
        lines += breaks; breaks = 0;
        s += *s == '\\' && s + 1 < end ? 2 : 1;
    }
    return lines;
}

static void title_buttons(void)
{
    static int done;
    if (done) return;
    done = 1;
    int moved = 0;
    for (int i = 0; i < 3; i++) {
        gptr item = TITLE_ITEMS + 0x1C * (u32)i;
        int lines = title_lines[i] > 3 ? 3 : title_lines[i];
        /* the US item this is for (its message and English place), else leave it */
        if (!lines || rd32(item + 0x10) != TITLE_KEYS[i] || (s16)rd16(item + 8) != (i ? 284 : 272)) continue;
        s16 y = (s16)(284 - 12 * (lines - 1));
        if (y != (s16)rd16(item + 8)) { wr16(item + 8, (u16)y); moved++; }
    }
    if (moved) colo_log("language %s: %d title menu label%s moved for %s lines\n", code, moved, moved == 1 ? "" : "s", "its");
}
#endif


static u8* read_file(const char* name, u32* n)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8* d = len >= 0 ? malloc((size_t)len + 1) : NULL;
    if (d && fread(d, 1, (size_t)len, f) != (size_t)len) { free(d); d = NULL; }
    fclose(f);
    if (d) { d[len] = 0; *n = (u32)len; }
    return d;
}

/* ---- text.txt: "key<TAB>text" lines under "[font N]"; the text's escapes as colomsg.py writes them */
typedef struct { u32 key; u32 off, n; } Line;
typedef struct { Line* v; int n, cap; u8* data; u32 data_n, data_cap; u16 id; u8 font; } Lines;

static void put(Lines* t, const u8* p, u32 n)
{
    if (t->data_n + n > t->data_cap) { t->data_cap = (t->data_n + n) * 2 + 4096; t->data = realloc(t->data, t->data_cap); }
    memcpy(t->data + t->data_n, p, n); t->data_n += n;
}
static void put16(Lines* t, u32 c) { u8 b[2] = {(u8)(c >> 8), (u8)c}; put(t, b, 2); }
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* one line's text into UTF-16BE with the game's control codes; 0 when it can't be read */
static int encode(Lines* t, const char* s, const char* end)
{
    while (s < end) {
        unsigned char c = (unsigned char)*s;
        if (c == '\\' && s + 1 < end) {
            char e = s[1];
            if (e == 'n') { u8 b[3] = {0xFF, 0xFF, 0}; put(t, b, 3); s += 2; }
            else if (e == '\\' || e == '{' || e == '}') { put16(t, (u8)e); s += 2; }
            else if (e == 'u' && end - s >= 6) { u32 v = 0; for (int i = 2; i < 6; i++) { int h = hexv(s[i]); if (h < 0) return 0; v = v << 4 | (u32)h; } put16(t, v); s += 6; }
            else if (e == 'x' && end - s >= 4) { int a = hexv(s[2]), b = hexv(s[3]); if (a < 0 || b < 0) return 0; u8 v = (u8)(a << 4 | b); put(t, &v, 1); s += 4; }
            else return 0;
        } else if (c == '{') {
            const char* close = memchr(s, '}', (size_t)(end - s));
            if (!close) return 0;
            const char* body = s + 1;
            size_t len = (size_t)(close - body);
            u8 b[3] = {0xFF, 0xFF, 0};
            if (len == 5 && !memcmp(body, "clear", 5)) { b[2] = 2; put(t, b, 3); }
            else if (len == 4 && !memcmp(body, "page", 4)) { b[2] = 3; put(t, b, 3); }
            else {
                if (len < 2 || hexv(body[0]) < 0 || hexv(body[1]) < 0) return 0;
                b[2] = (u8)(hexv(body[0]) << 4 | hexv(body[1]));
                put(t, b, 3);
                if (len > 2) {
                    if (body[2] != ':' || (len - 3) % 2) return 0;
                    for (size_t i = 3; i < len; i += 2) {
                        int x = hexv(body[i]), y = hexv(body[i + 1]);
                        if (x < 0 || y < 0) return 0;
                        u8 v = (u8)(x << 4 | y); put(t, &v, 1);
                    }
                }
            }
            s = close + 1;
        } else {   /* UTF-8 */
            u32 cp; int k;
            if (c < 0x80) { cp = c; k = 1; }
            else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; k = 2; }
            else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; k = 3; }
            else return 0;   /* outside the game's 16-bit characters */
            if (end - s < k) return 0;
            for (int i = 1; i < k; i++) { if (((unsigned char)s[i] & 0xC0) != 0x80) return 0; cp = cp << 6 | ((unsigned char)s[i] & 0x3F); }
            put16(t, cp);
            s += k;
        }
    }
    put16(t, 0);
    return 1;
}

static int by_key(const void* a, const void* b) { u32 x = ((const Line*)a)->key, y = ((const Line*)b)->key; return x < y ? -1 : x > y; }

/* a message group (0x10-byte header, sorted 8-byte entries, strings) in game memory */
static gptr make_group(Lines* t)
{
    if (!t->n) return 0;
    qsort(t->v, (size_t)t->n, sizeof(Line), by_key);
    int n = 0;   /* a key twice: the later line */
    for (int i = 0; i < t->n; i++) { if (n && t->v[n - 1].key == t->v[i].key) n--; t->v[n++] = t->v[i]; }
    u32 table = 0x10 + 8u * (u32)n, size = table + t->data_n;
    gptr g = colo_low_alloc(size);
    if (!g) return 0;
    memset(G(g), 0, size);
    wr16(g, t->id);
    wr8(g + 3, t->font);
    wr16(g + 4, (u16)n);
    wr8(g + 6, (u8)GROUP_TAG[0]); wr8(g + 7, (u8)GROUP_TAG[1]);
    for (int i = 0; i < n; i++) { wr32(g + 0x10 + 8 * i, t->v[i].key); wr32(g + 0x14 + 8 * i, table + t->v[i].off); }
    memcpy(G(g + table), t->data, t->data_n);
    return g;
}

static int load_text(void)
{
    u32 n;
    char* d = (char*)read_file("text.txt", &n);
    if (!d) return 0;
    static Lines t[MAX_GROUPS];
    int nt = 0, font = 0, bad = 0, lineno = 0, dropped = 0;
    char* p = d;
    if (n >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    while (*p) {
        char* eol = strchr(p, '\n');
        char* end = eol ? eol : p + strlen(p);
        char* next = eol ? eol + 1 : end;
        if (end > p && end[-1] == '\r') end--;
        lineno++;
        if (end == p || *p == '#') { p = next; continue; }
        if (*p == '[') {
            if (!strncmp(p, "[font ", 6)) font = atoi(p + 6) == 1;
            p = next; continue;
        }
        char* tab = memchr(p, '\t', (size_t)(end - p));
        char* k_end;
        unsigned long key = strtoul(p, &k_end, 16);
        if (!tab || k_end != tab || key == 0 || key > MAX_KEY) { if (bad++ < 5) colo_log("language: text.txt line %d isn't \"key<TAB>text\"\n", lineno); p = next; continue; }
        u16 id = (u16)(key >> 20);
        Lines* l = NULL;
        for (int i = 0; i < nt && !l; i++) if (t[i].id == id && t[i].font == font) l = &t[i];
        if (!l) {
            if (nt == MAX_GROUPS) { dropped++; p = next; continue; }
            l = &t[nt++];
            memset(l, 0, sizeof *l);
            l->id = id; l->font = (u8)font;
        }
        key &= 0xFFFFF;
#if COLO_XD
        for (int i = 0; i < 3; i++) if (key == TITLE_KEYS[i] && !id) title_lines[i] = shown_lines(tab + 1, end);
#endif
        u32 at = l->data_n;
        if (!encode(l, tab + 1, end)) { l->data_n = at; if (bad++ < 5) colo_log("language: text.txt line %d: can't read the text\n", lineno); p = next; continue; }
        if (l->n == l->cap) { l->cap = l->cap * 2 + 1024; l->v = realloc(l->v, sizeof(Line) * (size_t)l->cap); }
        l->v[l->n++] = (Line){(u32)key, at, l->data_n - at};
        p = next;
    }
    free(d);
    int total = 0;
    for (int f = 0; f < 2; f++)   /* font 0's groups, then font 1's */
        for (int i = 0; i < nt; i++) {
            if (t[i].font != f) continue;
            total += t[i].n;
            gptr g = make_group(&t[i]);
            if (g) groups[ngroups++] = g;
            free(t[i].v); free(t[i].data);
        }
    colo_log("language %s: %d lines%s%s\n", code, total, bad ? " (some unreadable, left out)" : "",
             dropped ? " (more group ids than a pack can have: some left out)" : "");
    return total;
}

/* ---- font.bin: font files (8-byte header: id, cell w, h, next file's offset), each with one bank */
static void load_fonts(void)
{
    u32 n;
    u8* d = read_file("font.bin", &n);
    if (!d) return;
    if (n >= 0x18 && (font_files = colo_low_alloc(n))) { memcpy(G(font_files), d, n); font_n = n; }
    free(d);
}

extern void colo_hdfont_add_bank(gptr bank, int font_id);

#if COLO_XD
/* XD: each bank first in its font's chain once the game has that font: at boot, or with the floor that opens it */
static void attach_fonts(void)
{
    if (!font_files) return;
    gptr sys = rd32(MSG_SYSTEM);
    if (!sys || !rd32(sys + MSG_FONT_SLOTS)) return;
    u32 count = rd16(sys + MSG_FONT_COUNT);
    gptr slots = rd32(sys + MSG_FONT_SLOTS);
    int added = 0;
    for (u32 off = 0;;) {
        u16 id = rd16(font_files + off);
        gptr bank = font_files + off + 8;
        for (u32 i = 0; i < count; i++) {
            gptr slot = slots + 8 * i;
            gptr head = rd32(slot + 4);
            if (!head || rd16(slot) != id) continue;
            int there = 0;
            for (gptr b = head; b && !there; b = rd32(b + 8)) there = b == bank;
            if (!there) {
                wr32(bank + 8, head); wr32(bank + 12, 0);
                wr32(head + 12, bank);
                wr32(slot + 4, bank);
                colo_hdfont_add_bank(bank, id);
                added += rd16(bank);
            }
            break;
        }
        u32 next = rd32(font_files + off + 4);
        if (!next || off + next + 0x18 > font_n) break;
        off += next;
    }
    if (added) colo_log("language %s: %d glyphs added to the fonts\n", code, added);
}

/* the game has opened a font (host/hdfont.c's GSmsgFontOpen) */
void colo_language_font_open(void)
{
    if (state == 1) attach_fonts();
}
#else
/* each bank first in its font's chain, once the game has the fonts */
static void attach_fonts(void)
{
    if (fonts_done || !font_files) return;
    gptr sys = rd32(MSG_SYSTEM);
    if (!sys || !rd32(sys + MSG_FONT_SLOTS)) return;
    u32 count = rd16(sys + MSG_FONT_COUNT);
    gptr slots = rd32(sys + MSG_FONT_SLOTS);
    /* every font the pack names must be there first */
    for (u32 off = 0;;) {
        u16 id = rd16(font_files + off);
        u32 i;
        for (i = 0; i < count; i++) if (rd32(slots + 8 * i + 4) && rd16(slots + 8 * i) == id) break;
        if (i == count) return;
        u32 next = rd32(font_files + off + 4);
        if (!next || off + next + 0x18 > font_n) break;
        off += next;
    }
    int added = 0;
    for (u32 off = 0;;) {
        u16 id = rd16(font_files + off);
        gptr bank = font_files + off + 8;
        for (u32 i = 0; i < count; i++) {
            gptr slot = slots + 8 * i;
            if (rd16(slot) != id || !rd32(slot + 4)) continue;
            gptr head = rd32(slot + 4);
            wr32(bank + 8, head); wr32(bank + 12, 0);
            wr32(head + 12, bank);
            wr32(slot + 4, bank);
            colo_hdfont_add_bank(bank, id);
            added += rd16(bank);
            break;
        }
        u32 next = rd32(font_files + off + 4);
        if (!next || off + next + 0x18 > font_n) break;
        off += next;
    }
    fonts_done = 1;
    colo_log("language %s: %d glyphs added to the fonts\n", code, added);
}
#endif

#if !COLO_XD
/* ---- sprites.txt: "index tex x y w h<TAB>tex x y w h" */
static void patch_sprites(void)
{
    if (sprites_done) return;
    sprites_done = 1;
    u32 n;
    char* d = (char*)read_file("sprites.txt", &n);
    if (!d) return;
    int done = 0, skipped = 0;
    for (char* p = d; *p;) {
        char* eol = strchr(p, '\n');
        if (eol) *eol = 0;
        if (*p && *p != '#') {
            unsigned idx, t0, t1; int x0, y0, w0, h0, x1, y1, w1, h1;
            if (sscanf(p, "%u %x %d %d %d %d %x %d %d %d %d", &idx, &t0, &x0, &y0, &w0, &h0, &t1, &x1, &y1, &w1, &h1) == 11 && idx < NSPRITES) {
                gptr r = SPRITES + 0x18 * idx;
                if (rd32(r + 0x10) == t0 && (s16)rd16(r + 8) == x0 && (s16)rd16(r + 10) == y0 && (s16)rd16(r + 12) == w0 && (s16)rd16(r + 14) == h0) {
                    wr32(r + 0x10, t1);
                    wr16(r + 8, (u16)x1); wr16(r + 10, (u16)y1); wr16(r + 12, (u16)w1); wr16(r + 14, (u16)h1);
                    done++;
                } else skipped++;
            } else skipped++;
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(d);
    colo_log("language %s: %d menu sprites moved%s\n", code, done, skipped ? " (some lines didn't match the game, skipped)" : "");
}

/* ---- PAL's item fits. The European release's menu items carry a fit in the low bits of their first byte, 0 in every
 * US item: a picture whose item has one is drawn at its own size, centred in the item's box (1), at its bottom left (2)
 * or its bottom right (3), not stretched to the box (_windowCreateItemSprite and winSpriteDrawTexture, series patch 74).
 * PAL's item table lines up with the US one item for item; these are the items with a fit that show a picture in both. */
static const struct { u16 item; u8 fit; } ITEM_FITS[] = {
    {0x0C0, 1}, {0x10F, 1}, {0x110, 1}, {0x111, 1}, {0x112, 1}, {0x13D, 2}, {0x13E, 2}, {0x13F, 2},
    {0x140, 2}, {0x181, 2}, {0x188, 2}, {0x189, 2}, {0x18A, 1}, {0x1C9, 2}, {0x1D0, 2}, {0x1D1, 2},
    {0x1D2, 2}, {0x1F4, 1}, {0x2C3, 2}, {0x2C4, 1}, {0x491, 1}, {0x492, 1}, {0x4C0, 1}, {0x4C1, 1},
    {0x517, 1}, {0x518, 1}, {0x519, 1}, {0x57E, 2}, {0x57F, 2}, {0x580, 2}, {0x890, 1}, {0x891, 1},
    {0x892, 1}, {0x893, 1}, {0x894, 1}, {0x903, 1}, {0x92D, 1}, {0x958, 1}, {0x959, 1}, {0x95A, 1},
    {0x95B, 1}, {0x95C, 1}, {0x95F, 1}, {0x974, 1}, {0x975, 1}, {0x97E, 1}, {0x983, 1}, {0x987, 1},
    {0x98A, 1}, {0x98D, 1}, {0x98E, 1}, {0x9A1, 1}, {0x9A2, 1}, {0x9A3, 1}, {0xA5B, 1}, {0xA5C, 1},
    {0xA5D, 1}, {0xA5E, 1}, {0xC9A, 1}, {0xD37, 1}, {0xD38, 1}, {0xDD4, 1}, {0xDD5, 1}, {0xDD6, 1},
    {0xDD7, 1}, {0xE9D, 1}, {0xE9F, 1}, {0xEFA, 1}, {0xF94, 1}, {0xF95, 1}, {0xF96, 1}, {0xF97, 1},
    {0xFCC, 1}, {0x102C, 1}, {0x102D, 1}, {0x11A8, 1}, {0x11A9, 1}, {0x1253, 1}, {0x1254, 1}, {0x125F, 1},
    {0x1260, 1}, {0x1261, 1}, {0x1262, 1}, {0x12AC, 1}
};

static void patch_items(void)
{
    static int done;
    if (done) return;
    done = 1;
    int n = 0;
    for (size_t i = 0; i < sizeof ITEM_FITS / sizeof ITEM_FITS[0]; i++) {
        if (ITEM_FITS[i].item >= NITEMS) continue;
        gptr r = ITEMS + 0x1C * ITEM_FITS[i].item;
        u8 b = rd8(r);
        if ((b & 0xF) || !rd16(r + 10)) continue;   /* not the US item this is for: leave it */
        wr8(r, (u8)(b | ITEM_FITS[i].fit));
        n++;
    }
    colo_log("language %s: %d menu pictures keep their size\n", code, n);
}

#endif

/* ---- the pack */
static int pack(void)
{
    if (state >= 0) return state;
    state = 0;
    const char* e = getenv("COLO_LANGUAGE");
    if (!e || !*e || !strcmp(e, "en") || !strcmp(e, "0")) return 0;
    if (strchr(e, '/') || strchr(e, '\\')) snprintf(dir, sizeof dir, "%s", e);
    else snprintf(dir, sizeof dir, "mods/languages/%s", e);
    const char* slash = strrchr(dir, '/');
    snprintf(code, sizeof code, "%s", slash ? slash + 1 : dir);
    struct stat st;
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) { colo_log("language: no pack at %s; the game stays in English\n", dir); return 0; }
    state = 1;
    load_text();
    load_fonts();
    return 1;
}

/* the language pack's code (fr, de, es, it, ja, or a pack folder's name), "" without one: host/types.c names the Fairy
 * type in it */
const char* colo_language_code(void) { return pack() ? code : ""; }

#if COLO_XD
/* XD: the game's language from the save's (patches/series-xd/840, each floor load). XD looks a message up only in the
 * groups of the game's language (for keys under 60000), and the US disc's groups and a pack's are all language 2 (tag
 * US): a save made in a European game says 3 to 6 (German, French, Italian, Spanish), and with it no menu had any text
 * and the name screen crashed. Such a save plays in the disc's language, as do 0 (no save yet) and 2. */
unsigned int colo_xd_game_language(unsigned int saved)
{
    enum { US = 2 };
    if (saved != 0 && saved != US) {
        static unsigned int said;
        if (said != saved) { said = saved; colo_log("saves: the save says language %u; the game plays in the disc's (%u)\n", saved, US); }
        return US;
    }
    return saved;
}
#endif

/* the pack's groups at the front of the message list */
static void attach_text(void)
{
    gptr sys = rd32(MSG_SYSTEM);
    if (!sys) return;
    for (int i = ngroups - 1; i >= 0; i--) {
        gptr g = groups[i];
        int listed = 0;
        for (gptr node = rd32(sys + MSG_GROUPS); node && !listed; node = rd32(node + 8)) listed = node == g;
        if (listed) continue;
        gptr head = rd32(sys + MSG_GROUPS);
        wr32(g + 8, head); wr32(g + 12, 0);
        if (head) wr32(head + 12, g);
        wr32(sys + MSG_GROUPS, g);
    }
}

extern gptr __real_GSmsgOpen(gptr group);
gptr __wrap_GSmsgOpen(gptr group)
{
    if (pack()) {
#if COLO_XD
        static int said;
        u32 n;
        u8* sprites = !said++ ? read_file("sprites.txt", &n) : NULL;
        if (sprites) { colo_log("language %s: its sprites.txt is for Colosseum's menus; XD leaves it out\n", code); free(sprites); }
        title_buttons();
#else
        patch_sprites();
        patch_items();
#endif
        attach_fonts();
    }
    gptr r = __real_GSmsgOpen(group);
    if (state == 1) attach_text();
    { extern void colo_gift_text(void); colo_gift_text(); }   /* host/gifttext.c: a randomized gift's lines, first of all */
    return r;
}

/* ---- archive members (Colosseum: hdmodels.c asks while it reads an archive's table; XD: colo_language_open) */
static const char* type_ext(u32 t)
{
    static const struct { u8 t; const char* e; } T[] = {
        {0x02, "rdat"}, {0x04, "dat"}, {0x06, "ccd"}, {0x08, "samp"}, {0x0A, "msg"}, {0x0C, "fnt"}, {0x0E, "scd"},
        {0x10, "dats"}, {0x12, "gtx"}, {0x14, "gpt1"}, {0x18, "cam"}, {0x1C, "rel"}, {0x1E, "pkx"}, {0x20, "wzx"},
        {0x28, "isd"}, {0x2A, "ish"}, {0x2C, "thh"}, {0x2E, "thd"}, {0x30, "gsw"}, {0x32, "atx"}, {0x34, "bin"}};
    static char hex[4];
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i].t == t) return T[i].e;
    snprintf(hex, sizeof hex, "%02x", t & 0xFF);
    return hex;
}

int colo_language_archive(const char* archive)
{
    if (!pack()) return 0;
    char path[1200];
    struct stat st;
    snprintf(path, sizeof path, "%s/files/%s", dir, archive);
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

/* the pack's version of an archive member, or NULL; the caller frees it */
u8* colo_language_member(const char* archive, const char* member, u32 type, u32* n)
{
    if (!pack()) return NULL;
    char name[600];
    snprintf(name, sizeof name, "files/%s/%s.%s", archive, member, type_ext(type));
    return read_file(name, n);
}

#if COLO_XD
static u32 be32p(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put_be32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

/* XD: the game is opening a file (host/dvd.c, through host/xd/online.c's colo_hd_models_open). An archive the pack has
 * members of is served from now on as it is with those entries pointing past its end, each stored there as it is
 * (uncompressed), and its trailer after them, as hdmodels.c serves Colosseum's. An FSYS entry: 0 id, 4 offset, 8 size,
 * 0xC flags (top bit: LZSS), 0x14 stored size, 0x24 its name's offset. */
void colo_language_open(int entry)
{
    static u8* seen;
    static u32 seen_n;
    if (entry < 0 || !pack()) return;
    if ((u32)entry >= seen_n) {
        u32 n = colo_fst_count() + 64;
        u8* grown = realloc(seen, n);
        if (!grown) return;
        memset(grown + seen_n, 0, n - seen_n);
        seen = grown; seen_n = n;
    }
    if (seen[entry]) return;
    seen[entry] = 1;
    const char* name = colo_fst_name(entry);
    if (!colo_language_archive(name)) return;
    u32 off, n; int dir;
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x40) return;
    u8* f = malloc(n);
    if (!f || colo_disc_read(f, off, n) != (s64)n || memcmp(f, "FSYS", 4)) { free(f); return; }
    u32 count = be32p(f + 0xC), table = be32p(f + 0x18), head_n = n;
    u32 list = table <= n - 4 ? be32p(f + table) : n;
    if (list > n - 4 || count > (n - 4 - list) / 4) { free(f); return; }
    /* the header (the table, names and entries) ends where the first member's bytes start */
    for (u32 k = 0; k < count; k++) {
        u32 e = be32p(f + list + 4 * k);
        if (!e || e > n - 0x28) break;
        if (be32p(f + e + 4) < head_n) head_n = be32p(f + e + 4);
    }
    u8* patched = NULL;
    u8* tail = NULL;
    u32 tail_n = 0, tail_cap = 0, base = (n + 31) & ~31u;
    int done = 0;
    for (u32 k = 0; k < count && head_n < n; k++) {
        u32 e = be32p(f + list + 4 * k);
        if (!e || e + 0x28 > head_n) break;
        u32 name_at = be32p(f + e + 0x24), lang_n = 0;
        if (name_at >= head_n || !memchr(f + name_at, 0, head_n - name_at)) continue;
        u8* lang = colo_language_member(name, (const char*)f + name_at, be32p(f + e) >> 8 & 0xFF, &lang_n);
        if (!lang) continue;
        if (!patched) { patched = malloc(head_n); memcpy(patched, f, head_n); }
        u32 at = (tail_n + 31) & ~31u;
        if (at + lang_n + 32 > tail_cap) { tail_cap = (at + lang_n + 32) * 2; tail = realloc(tail, tail_cap); }
        memset(tail + tail_n, 0, at - tail_n);
        memcpy(tail + at, lang, lang_n);
        tail_n = at + lang_n;
        free(lang);
        put_be32(patched + e + 4, base + at); put_be32(patched + e + 8, lang_n); put_be32(patched + e + 0x14, lang_n);
        put_be32(patched + e + 0xC, be32p(f + e + 0xC) & ~0x80000000u);
        done++;
    }
    if (done) {
        u32 pad = (tail_n + 31) & ~31u;
        u8* t = calloc(1, (base - n) + pad + 0x20);
        memcpy(t + (base - n), tail, tail_n);
        memcpy(t + (base - n) + pad, f + n - 0x20, 0x20);   /* the trailer again */
        u32 total = base + pad + 0x20;
        put_be32(patched + 0x20, total);
        if (colo_disc_overlay(entry, patched, head_n, t, total - n)) colo_log("language: %s: %d of %u from the pack\n", name, done, count);
        else { free(patched); free(t); }
    } else free(patched);
    free(tail);
    free(f);
}
#endif
