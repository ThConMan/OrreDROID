/* HD fonts: the game's five main fonts (dialogue, menus, PC box names, battle numbers, battle
 * names) drawn from the Inter typeface at 4x, for the HD glyph cache (host/hdtext.c). XD's fonts
 * come from the disc as the game opens them (GSmsgFontOpen), each measured from its own H (xd_*).
 *
 * The fonts are glyph banks in main.dol's data: a count, a data offset, then for each character
 * its code, width, height and vertical offset and the offset of its 4-bit coverage bitmap. The
 * game copies a glyph's bitmap from there into its glyph cache, so the bitmap's address names the
 * font and character. Each glyph is drawn from Inter SemiBold (ext/inter, built into the
 * executable) the way the Colosseum HD Font Patcher draws them: at the size that gives the
 * original font's cap height, on the original's baseline, narrowed to the original glyph's ink
 * width when Inter's is wider (to half at most), its ink centred on the original's (and moved
 * onto the original's when a symbol sits elsewhere in its cell, as the tilde does). The
 * glyph advances stay the original font's. ♂ and ♀, which Inter lacks, are drawn as shapes.
 * Characters left as the game draws them: those outside the Latin set (the Pokédollar sign, dot
 * leaders, arrows, kana), as the patcher does.
 *
 * A drawn glyph may reach past the original glyph's cell; it then gets padding (texels on each
 * side), which the game's glyph cache adds to its cell (hdtext.c). */
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../ext/stb/stb_truetype.h"

#define SCALE 4

/* the font, built in (tools/link.py points the assembler at ext/inter) */
#ifdef _WIN32
#define FONT_SECTION ".section .rdata,\"dr\"\n"
#elif defined(__APPLE__)
#define FONT_SECTION ".section __TEXT,__const\n"
#else
#define FONT_SECTION ".section .rodata\n"
#endif
#ifdef __APPLE__
#define SYM_ "_"
#else
#define SYM_ ""
#endif
__asm__(FONT_SECTION ".balign 16\n.globl " SYM_ "colo_inter_ttf\n" SYM_ "colo_inter_ttf:\n.incbin \"Inter-SemiBold.ttf\"\n"
        ".globl " SYM_ "colo_inter_ttf_end\n" SYM_ "colo_inter_ttf_end:\n.text\n");
extern const u8 colo_inter_ttf[], colo_inter_ttf_end[];

/* Text drawn from Inter, for a picture of the port's (host/types.c: the Fairy type's): its coverage (0 to 255) put into
 * out (w x h texels, kept where it's already more), the capitals `height` texels tall and centred, narrowed to max_w at
 * most. Characters Inter lacks are left out. Gives the width it took. */
int colo_hdfont_text(const char* utf8, float height, u8* out, int w, int h, int max_w)
{
    static stbtt_fontinfo font;
    static int ready = -1;
    if (ready < 0) ready = stbtt_InitFont(&font, colo_inter_ttf, stbtt_GetFontOffsetForIndex(colo_inter_ttf, 0)) != 0;
    if (!ready || !utf8 || height <= 0) return 0;
    int codes[64], n = 0;
    for (const u8* c = (const u8*)utf8; *c && n < 64; ) {
        int u = *c++;
        if ((u & 0xE0) == 0xC0 && *c) u = (u & 0x1F) << 6 | (*c++ & 0x3F);
        else if ((u & 0xF0) == 0xE0 && c[0] && c[1]) { u = (u & 0xF) << 12 | (c[0] & 0x3F) << 6 | (c[1] & 0x3F); c += 2; }
        if (stbtt_FindGlyphIndex(&font, u)) codes[n++] = u;
    }
    if (!n) return 0;
    int x0, y0, x1, y1;
    stbtt_GetCodepointBox(&font, 'H', &x0, &y0, &x1, &y1);
    if (y1 <= 0) return 0;
    float sc = height / (float)y1, units = 0;
    for (int i = 0; i < n; i++) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&font, codes[i], &adv, &lsb);
        units += (float)adv + (i + 1 < n ? (float)stbtt_GetCodepointKernAdvance(&font, codes[i], codes[i + 1]) : 0);
    }
    float sx = units * sc > (float)max_w && max_w > 0 ? (float)max_w / (units * sc) : 1.0f;
    float pen = ((float)w - units * sc * sx) / 2, base = ((float)h + height) / 2;
    for (int i = 0; i < n; i++) {
        float shift = pen - (float)(int)pen;
        int bx0, by0, bx1, by1;
        stbtt_GetCodepointBitmapBoxSubpixel(&font, codes[i], sc * sx, sc, shift, 0, &bx0, &by0, &bx1, &by1);
        int gw = bx1 - bx0, gh = by1 - by0;
        if (gw > 0 && gh > 0) {
            u8* tmp = calloc((size_t)gw * (size_t)gh, 1);
            if (tmp) {
                stbtt_MakeCodepointBitmapSubpixel(&font, tmp, gw, gh, gw, sc * sx, sc, shift, 0, codes[i]);
                for (int y = 0; y < gh; y++)
                    for (int x = 0; x < gw; x++) {
                        int ox = (int)pen + bx0 + x, oy = (int)base + by0 + y;
                        if (ox < 0 || oy < 0 || ox >= w || oy >= h) continue;
                        if (tmp[y * gw + x] > out[oy * w + ox]) out[oy * w + ox] = tmp[y * gw + x];
                    }
                free(tmp);
            }
        }
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&font, codes[i], &adv, &lsb);
        pen += ((float)adv + (i + 1 < n ? (float)stbtt_GetCodepointKernAdvance(&font, codes[i], codes[i + 1]) : 0)) * sc * sx;
    }
    return (int)(units * sc * sx + 0.5f);
}

/* the fonts (GC6E01): their banks, cap heights and baselines (texels below the line's top) */
static const struct { u32 bank; u16 count; u8 cap, base; const char* what; } FONTS[] = {
    { 0x8027A508, 408, 15, 22, "dialogue" },
    { 0x8028F3D8, 408, 14, 18, "menus" },
    { 0x8029E7D8, 405, 14, 18, "PC box names" },
    { 0x802AC2D8, 405, 11, 14, "battle numbers" },
    { 0x802B4F48, 405, 12, 13, "battle names" },
};
#define NFONTS (int)(sizeof FONTS / sizeof FONTS[0])

/* each font's cap height and baseline, by the index glyphs keep: FONTS', then XD's as they open */
#define MAXFONTS 32
static u8 font_cap[MAXFONTS], font_base[MAXFONTS];

typedef struct {
    u32 src;          /* the original bitmap's address */
    u32 bank;         /* the bank it is in (XD: a font closed takes its glyphs) */
    u16 code;
    u8 font, w, h, yoff;
    s8 pad[4];        /* left, top, right, bottom, once drawn */
    s8 state;         /* 0 not drawn yet, 1 drawn, -1 not drawn here */
    u8* cov;          /* 4(w+left+right) x 4(h+top+bottom) coverage */
} Glyph;

static Glyph* glyphs;   /* sorted by src */
static int nglyphs, ready = -1;
static stbtt_fontinfo inter;
static float capUnits, stemUnits;

static int drawn_here(u16 c)
{
    if (c >= 0x21 && c <= 0x7E) return c != '$' && c != '\\' && c != '{' && c != '}';
    return (c >= 0xA1 && c <= 0xFF) || c == 0x152 || c == 0x153 || c == 0x2018 || c == 0x2019
        || c == 0x201C || c == 0x201D || c == 0x201E || c == 0x2640 || c == 0x2642;
}

static int by_src(const void* a, const void* b)
{
    u32 x = ((const Glyph*)a)->src, y = ((const Glyph*)b)->src;
    return x < y ? -1 : x > y;
}

static int cap_glyphs;

/* a bank's glyphs drawn as font f's */
static void add_bank(gptr bank, int f)
{
    u16 n = rd16(bank);
    if (nglyphs + n > cap_glyphs) {
        int cap = (nglyphs + n) * 2;
        Glyph* g = realloc(glyphs, (size_t)cap * sizeof(Glyph));
        if (!g) return;
        memset(g + cap_glyphs, 0, (size_t)(cap - cap_glyphs) * sizeof(Glyph));
        glyphs = g; cap_glyphs = cap;
    }
    gptr data = bank + rd32(bank + 4);
    for (int i = 0; i < n; i++) {
        gptr e = bank + 16 + 8 * i;
        u16 code = rd16(e);
        u32 off = rd32(e + 4);
        if (!drawn_here(code) || !rd8(e + 2) || !rd8(e + 3)) continue;
        Glyph* g = &glyphs[nglyphs++];
        memset(g, 0, sizeof *g);
        g->src = data + (off & 0xFFFFFF);
        g->bank = bank;
        g->code = code;
        g->font = (u8)f;
        g->w = rd8(e + 2);
        g->h = rd8(e + 3);
        g->yoff = (u8)(off >> 24);
    }
}

/* banks a language pack adds (language.c), by font id: drawn as that font's */
static gptr extra_banks[16];
static int extra_fonts[16], nextra;

static void init(void)
{
    ready = 0;
    if (!stbtt_InitFont(&inter, colo_inter_ttf, stbtt_GetFontOffsetForIndex(colo_inter_ttf, 0))) {
        colo_log("HD fonts: the built-in font does not load\n");
        return;
    }
    int x0, y0, x1, y1;
    stbtt_GetCodepointBox(&inter, 'H', &x0, &y0, &x1, &y1);
    capUnits = (float)(y1 - y0);
    stbtt_GetCodepointBox(&inter, 'l', &x0, &y0, &x1, &y1);
    stemUnits = (float)(x1 - x0);
    for (int f = 0; f < NFONTS; f++) { font_cap[f] = FONTS[f].cap; font_base[f] = FONTS[f].base; }
#if COLO_XD
    ready = 1;   /* XD's fonts come as the game opens them (colo_hdfont_xd_open) */
    colo_log("HD fonts: XD's fonts drawn from Inter as they open\n");
    return;
#endif
    for (int f = 0; f < NFONTS; f++) {
        gptr bank = FONTS[f].bank;
        u16 n = rd16(bank);
        if (n != FONTS[f].count) {   /* not the font this table is for: leave it as the game draws it */
            colo_log("HD fonts: no %s font at %08x (%u glyphs)\n", FONTS[f].what, bank, n);
            continue;
        }
        add_bank(bank, f);
    }
    for (int i = 0; i < nextra; i++) add_bank(extra_banks[i], extra_fonts[i]);
    if (!glyphs) return;
    qsort(glyphs, (size_t)nglyphs, sizeof(Glyph), by_src);
    ready = 1;
    colo_log("HD fonts: %d glyphs of %d fonts drawn from Inter\n", nglyphs, NFONTS);
}

#if COLO_XD
static void xd_add_bank(gptr bank, u16 id);
#endif
void colo_hdfont_add_bank(gptr bank, int font_id)
{
#if COLO_XD
    xd_add_bank(bank, (u16)font_id);   /* XD's font ids are its fonts' own */
    return;
#endif
    static const int font_of_id[5] = {0, 1, 3, 2, 4};   /* the font files' ids: dialogue 0, menus 1, PC box names 3, ... */
    if (font_id < 0 || font_id > 4 || nextra == 16) return;
    int f = font_of_id[font_id];
    extra_banks[nextra] = bank; extra_fonts[nextra] = f; nextra++;
    if (ready > 0) {
        add_bank(bank, f);
        qsort(glyphs, (size_t)nglyphs, sizeof(Glyph), by_src);
    }
}

/* the ink box of a w x h 4-bit bitmap (texels), and its ink centre; 0 when it has none */
static int ink(const u8* bm, int w, int h, int* bx0, int* by0, int* bx1, int* by1, float* cx, float* cy)
{
    int rb = (w + 1) / 2, any = 0;
    float s = 0, sx = 0, sy = 0;
    *bx0 = w; *by0 = h; *bx1 = *by1 = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            u8 b = bm[y * rb + x / 2];
            int v = (x & 1) ? (b & 15) : (b >> 4);
            if (v) { s += v; sx += v * (x + 0.5f); sy += v * (y + 0.5f); }
            if (v < 4) continue;
            any = 1;
            if (x < *bx0) *bx0 = x;
            if (y < *by0) *by0 = y;
            if (x + 1 > *bx1) *bx1 = x + 1;
            if (y + 1 > *by1) *by1 = y + 1;
        }
    if (!any || s <= 0) return 0;
    *cx = sx / s; *cy = sy / s;
    return 1;
}

/* ---- ♂ and ♀: a ring and strokes, by distance */
static float seg_dist(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy + 1e-6f);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypotf(px - (ax + t * dx), py - (ay + t * dy));
}

static void draw_symbol(u8* cov, int cw, int chh, u16 code, float x0, float y0, float x1, float y1, float stroke)
{
    float W = x1 - x0, H = y1 - y0, half = stroke / 2;
    float cx, cy, R, seg[4][4];
    int nseg;
    if (code == 0x2640) {   /* ♀: a ring, a stem and a bar below it */
        R = (fminf(W, H * 0.62f) - stroke) / 2;
        cx = (x0 + x1) / 2; cy = y0 + half + R;
        float top = cy + R, bar = top + (y1 - half - top) * 0.5f;
        float s0[4] = { cx, top, cx, y1 - half }, s1[4] = { cx - R * 0.8f, bar, cx + R * 0.8f, bar };
        memcpy(seg[0], s0, sizeof s0); memcpy(seg[1], s1, sizeof s1);
        nseg = 2;
    } else {                /* ♂: a ring low on the left, an arrow to the top right */
        float D = fminf(W, H) * 0.74f;
        R = (D - stroke) / 2;
        cx = x0 + half + R; cy = y1 - half - R;
        float tx = x1 - half, ty = y0 + half, dx = tx - cx, dy = ty - cy, l = hypotf(dx, dy), L = D * 0.42f;
        float s0[4] = { cx + dx / l * R, cy + dy / l * R, tx, ty }, s1[4] = { tx - L, ty, tx, ty }, s2[4] = { tx, ty + L, tx, ty };
        memcpy(seg[0], s0, sizeof s0); memcpy(seg[1], s1, sizeof s1); memcpy(seg[2], s2, sizeof s2);
        nseg = 3;
    }
    for (int y = 0; y < chh; y++)
        for (int x = 0; x < cw; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float d = fabsf(hypotf(px - cx, py - cy) - R);
            for (int k = 0; k < nseg; k++) d = fminf(d, seg_dist(px, py, seg[k][0], seg[k][1], seg[k][2], seg[k][3]));
            float v = half - d + 0.5f;
            v = v < 0 ? 0 : v > 1 ? 1 : v;
            u8 c = (u8)(v * 255 + 0.5f);
            if (c > cov[y * cw + x]) cov[y * cw + x] = c;
        }
}

static int ceil4(int v) { return v > 0 ? (v + SCALE - 1) / SCALE : 0; }

/* draw g: its padding and 4x coverage */
static void draw(Glyph* g)
{
    g->state = -1;
    const u8* bm = G(g->src);
    int ox0, oy0, ox1, oy1;
    float ocx, ocy;
    if (!ink(bm, g->w, g->h, &ox0, &oy0, &ox1, &oy1, &ocx, &ocy)) return;
    float sc = SCALE * font_cap[g->font] / capUnits;          /* pixels (4x) per font unit */
    float base = (float)SCALE * (font_base[g->font] - g->yoff); /* the baseline, below the cell's top */
    int sym = g->code == 0x2640 || g->code == 0x2642;
    int gi = sym ? 0 : stbtt_FindGlyphIndex(&inter, g->code);
    if (!sym && !gi) return;
    float sx = 1, X = 0, Y = base;   /* x scale; where the ink's left edge and the baseline go (4x) */
    int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;                     /* the drawing's box, from (X, Y) */
    int ux0, uy0, ux1, uy1;
    if (!sym) {
        if (!stbtt_GetGlyphBox(&inter, gi, &ux0, &uy0, &ux1, &uy1)) return;   /* blank in Inter */
        float inkw = (ux1 - ux0) * sc, want = (float)SCALE * (ox1 - ox0);
        if (inkw > want && inkw >= 4 * SCALE) sx = fmaxf(0.5f, want / inkw);
        X = SCALE * (ox0 + ox1) / 2.0f - inkw * sx / 2;
        /* a symbol that sits elsewhere in the original's cell (more than 5 texels from its ink centre) */
        float icy = Y - (uy0 + uy1) / 2.0f * sc;
        if (fabsf(icy - SCALE * ocy) > 5 * SCALE) Y += SCALE * ocy - icy;
    }
    /* the drawing's box in the cell, in 4x texels (it may reach outside the cell) */
    float orgx = X - (sym ? 0 : ux0 * sc * sx), orgy = Y;
    int ix = (int)floorf(orgx), iy = (int)floorf(orgy);
    float shx = orgx - ix, shy = orgy - iy;
    if (sym) { bx0 = SCALE * ox0; by0 = SCALE * oy0; bx1 = SCALE * ox1; by1 = SCALE * oy1; ix = iy = 0; }
    else { stbtt_GetGlyphBitmapBoxSubpixel(&inter, gi, sc * sx, sc, shx, shy, &bx0, &by0, &bx1, &by1); bx0 += ix; bx1 += ix; by0 += iy; by1 += iy; }
    int pl = ceil4(-bx0), pt = ceil4(-by0), pr = ceil4(bx1 - SCALE * g->w), pb = ceil4(by1 - SCALE * g->h);
    pl += pl & 1;   /* even: the game's cache holds two texels a byte */
    int cw = g->w + pl + pr, chh = g->h + pt + pb;
    if (cw > 255 || chh > 255 || pl > 127 || pt > 127 || pr > 127 || pb > 127) return;
    u8* cov = calloc((size_t)cw * SCALE * chh * SCALE, 1);
    if (!cov) return;
    int CW = cw * SCALE, CH = chh * SCALE;
    if (sym) {
        float stroke = stemUnits * sc * 0.9f;
        draw_symbol(cov, CW, CH, g->code, (float)(bx0 + SCALE * pl), (float)(by0 + SCALE * pt), (float)(bx1 + SCALE * pl), (float)(by1 + SCALE * pt), stroke);
    } else {
        int w = bx1 - bx0, h = by1 - by0;
        u8* tmp = malloc((size_t)(w > 0 ? w : 1) * (h > 0 ? h : 1));
        if (!tmp) { free(cov); return; }
        stbtt_MakeGlyphBitmapSubpixel(&inter, tmp, w, h, w, sc * sx, sc, shx, shy, gi);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int cx = bx0 + SCALE * pl + x, cy = by0 + SCALE * pt + y;
                if (cx >= 0 && cy >= 0 && cx < CW && cy < CH) cov[cy * CW + cx] = tmp[y * w + x];
            }
        free(tmp);
    }
    g->pad[0] = (s8)pl; g->pad[1] = (s8)pt; g->pad[2] = (s8)pr; g->pad[3] = (s8)pb;
    g->cov = cov;
    g->state = 1;
}

/* the drawn glyph whose original bitmap is the w x h one at src: its padding and coverage */
int colo_hdfont_glyph(u32 src, int w, int h, s8 pad[4], const u8** cov)
{
    if (ready < 0) init();
    if (ready <= 0) return 0;
    int lo = 0, hi = nglyphs;
    while (lo < hi) { int m = (lo + hi) / 2; if (glyphs[m].src < src) lo = m + 1; else hi = m; }
    if (lo >= nglyphs || glyphs[lo].src != src) return 0;
    Glyph* g = &glyphs[lo];
    if (g->w != w || g->h != h) return 0;
    if (!g->state) draw(g);
    if (g->state < 0) return 0;
    memcpy(pad, g->pad, 4);
    *cov = g->cov;
    return 1;
}

static double seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
/* Letters drawn before a text needs them, `ms` of them at a time: a first screen of text drew all of its own in one
 * frame. 1 while there are more. */
int colo_hdfont_ahead(double ms)
{
    static int at, of;
    if (ready < 0) init();
    if (ready <= 0) return 0;
    if (of != nglyphs) { of = nglyphs; at = 0; }   /* (XD's fonts open and close with the floors) */
    for (const double until = seconds() + ms / 1000; at < nglyphs; ) {
        if (glyphs[at].state) { at++; continue; }
        if (seconds() >= until) return 1;
        draw(&glyphs[at++]);
    }
    return 0;
}

#if COLO_XD
/* XD's fonts. The game opens a font file (GSmsgFontOpen: the resident and common fonts at boot, a floor's own with the
 * floor) and closes a floor's again (GSmsgFontClose), its memory then used for something else. A file is a chain of
 * blocks: an id (0xFFFF ends the chain), the cell's width and height, the offset of the next block (0 for the last),
 * then a bank laid out as Colosseum's (a count, the data offset, two links, 8-byte entries). Its glyphs are drawn as
 * that font id's, whose cap height and baseline are measured from its own H (the texels at least a quarter inked, as
 * ink() takes them): XD's fonts differ from Colosseum's, and from each other. A bank without an H, or without a
 * glyph this draws, is left as the game draws it. tools/link.py wraps the game's calls of both. */
static struct { u16 id; u8 cap, base; } xd_font[MAXFONTS];
static int nxd_font;
static gptr xd_banks[64];
static int nxd_banks;

static int xd_font_index(u16 id, gptr bank)
{
    for (int i = 0; i < nxd_font; i++) if (xd_font[i].id == id) return i;
    if (nxd_font == MAXFONTS) return -1;
    /* the H: its ink's top and bottom in its cell */
    u16 n = rd16(bank);
    gptr data = bank + rd32(bank + 4);
    for (int i = 0; i < n; i++) {
        gptr e = bank + 16 + 8 * i;
        if (rd16(e) != 'H') continue;
        u32 off = rd32(e + 4);
        int x0, y0, x1, y1;
        float cx, cy;
        if (!ink(G(data + (off & 0xFFFFFF)), rd8(e + 2), rd8(e + 3), &x0, &y0, &x1, &y1, &cx, &cy) || y1 - y0 < 4) return -1;
        int f = nxd_font++;
        xd_font[f].id = id;
        xd_font[f].cap = (u8)(y1 - y0);
        xd_font[f].base = (u8)((off >> 24) + y1);
        font_cap[f] = xd_font[f].cap;
        font_base[f] = xd_font[f].base;
        colo_log("HD fonts: XD font %u (cell %ux%u): cap %u, baseline %u\n", id, rd8(bank - 6), rd8(bank - 5), font_cap[f], font_base[f]);
        return f;
    }
    return -1;
}

typedef void (*xd_block_fn)(gptr block);
static void each_block(gptr first, xd_block_fn fn)
{
    gptr blk = first;
    for (int k = 0; blk && k < 64; k++) {
        if (rd16(blk) == 0xFFFF) break;
        fn(blk);
        u32 next = rd32(blk + 4);
        if (!next) break;
        blk += next;
    }
}

static void open_block(gptr blk)
{
    gptr bank = blk + 8;
    for (int i = 0; i < nxd_banks; i++) if (xd_banks[i] == bank) return;
    if (nxd_banks == 64) return;
    int f = xd_font_index(rd16(blk), bank);
    if (f < 0) return;
    xd_banks[nxd_banks++] = bank;
    add_bank(bank, f);
    qsort(glyphs, (size_t)nglyphs, sizeof(Glyph), by_src);
}

static void close_block(gptr blk)
{
    gptr bank = blk + 8;
    int i = 0;
    while (i < nxd_banks && xd_banks[i] != bank) i++;
    if (i == nxd_banks) return;
    xd_banks[i] = xd_banks[--nxd_banks];
    int k = 0;
    for (int j = 0; j < nglyphs; j++) {
        if (glyphs[j].bank == bank) { free(glyphs[j].cov); continue; }
        glyphs[k++] = glyphs[j];
    }
    nglyphs = k;   /* (still in order) */
}

static int xd_on(void)
{
    if (ready < 0) init();
    return ready > 0;
}

/* a language pack's bank (language.c), first in font id's chain: drawn as that font's, measured from the font's own H
 * (the game's banks of it are open by then) or from its own */
static void xd_add_bank(gptr bank, u16 id)
{
    if (!xd_on()) return;
    for (int i = 0; i < nxd_banks; i++) if (xd_banks[i] == bank) return;
    if (nxd_banks == 64) return;
    int f = xd_font_index(id, bank);
    if (f < 0) return;
    xd_banks[nxd_banks++] = bank;
    add_bank(bank, f);
    qsort(glyphs, (size_t)nglyphs, sizeof(Glyph), by_src);
}

extern gptr __real_GSmsgFontOpen(gptr first);
gptr __wrap_GSmsgFontOpen(gptr first)
{
    extern void colo_language_font_open(void);
    gptr r = __real_GSmsgFontOpen(first);
    if (first && xd_on()) each_block(first, open_block);
    if (first) colo_language_font_open();   /* a language pack's banks of the font go first (language.c) */
    return r;
}

extern s32 __real_GSmsgFontClose(gptr first);
s32 __wrap_GSmsgFontClose(gptr first)
{
    if (first && ready > 0) each_block(first, close_block);
    return __real_GSmsgFontClose(first);
}
#endif
