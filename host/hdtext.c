/* HD text. The game draws text by copying each glyph's 4-bit coverage bitmap from its font into
 * a 512x512 glyph cache (_msgMakeTexture; two caches, used in turn) and drawing a quad from it.
 * The port keeps a 4x copy of each cache (a live picture in the renderer, drawn in its place,
 * GXPC_SetTextureLive): every glyph copied into the game's cache is written into the copy at 4x
 * its position. The quads' texture coordinates are fractions of the cache, so they need no change.
 *
 * The glyphs at 4x: the main fonts' are drawn from the Inter typeface (host/hdfont.c); the others
 * come from mods/hdtext.bin when it exists (the fonts' glyphs upscaled with Real-ESRGAN, made by
 * colo-texall/scripts/hdfont.py), keyed by the FNV-1a hash of the glyph's bitmap; a glyph neither
 * has is enlarged smoothly. A drawn glyph can reach past the original's cell, so it has padding
 * (texels on each side): the game asks for it first (colo_msg_glyph_pad, from _msgMakeTexture,
 * tools/manual_fixes.py) and gives the glyph a cell and a quad that much larger, the glyph's
 * advance unchanged.
 *
 * COLO_HD_TEXT=upscaled leaves the main fonts upscaled too (mods/hdtext.bin), not drawn;
 * COLO_HD_TEXT=path uses another glyph file; COLO_HD_TEXT=0 turns HD text off. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void GXPC_SetTextureLive(const void* data, int w, int h);
extern void GXPC_UpdateTextureLive(const void* data, int x, int y, int rw, int rh, const u8* rgba);
extern int colo_hdfont_glyph(u32 src, int w, int h, s8 pad[4], const u8** cov);
extern void GXPC_PrepareTextureLive(const void* data);
extern int colo_hdfont_ahead(double ms);

#define SCALE 4
#define CACHE 512
#define MSG_SYSTEM 0x80478B08u   /* lbl_80478B08: the message system; its glyph cache image at +0x14 */

typedef struct { u64 key; u16 w, h; u32 off; } __attribute__((packed)) Glyph;
static const Glyph* glyphs;
static u32 nglyphs;
static const u8* coverage;
static int state = -1;   /* -1 not loaded, 0 off, 1 on */
static int drawn;        /* the main fonts drawn (hdfont.c) */
static gptr caches[4];

static void load(void)
{
    state = 0;
    const char* path = getenv("COLO_HD_TEXT");
    if (path && !strcmp(path, "0")) return;
    state = 1;
    drawn = !path || strcmp(path, "upscaled");
    int dflt = !path || !*path || !strcmp(path, "upscaled");
    if (dflt) path = "mods/hdtext.bin";
    FILE* f = fopen(path, "rb");
    u8* d; long n;
    if (f) {
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        d = malloc((size_t)n);
        if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return; }
        fclose(f);
    } else {   /* a standalone executable's own (tools/bundle.py) */
        size_t m = 0;
        d = dflt ? colo_bundle_load("mods/hdtext.bin", &m) : NULL;
        if (!d) { colo_log("HD text: no %s (%s)\n", path, drawn ? "the main fonts drawn, the rest enlarged" : "enlarged"); return; }
        n = (long)m;
    }
    if (n < 12 || memcmp(d, "CHDF", 4) || *(u32*)(d + 4) != 1 || 12 + (size_t)*(u32*)(d + 8) * sizeof(Glyph) > (size_t)n) {
        colo_log("HD text: %s is not a glyph file this build reads\n", path);
        free(d); return;
    }
    nglyphs = *(u32*)(d + 8);
    glyphs = (const Glyph*)(d + 12);
    coverage = d + 12 + (size_t)nglyphs * sizeof(Glyph);
    colo_log("HD text: %u glyphs from %s%s\n", nglyphs, path, drawn ? ", the main fonts drawn" : "");
}

static u64 fnv1a(const u8* p, size_t n)
{
    u64 h = 0xCBF29CE484222325ull;
    while (n--) h = (h ^ *p++) * 0x100000001B3ull;
    return h;
}

static const Glyph* find(u64 key, int w, int h)
{
    u32 lo = 0, hi = nglyphs;
    while (lo < hi) { u32 m = (lo + hi) / 2; if (glyphs[m].key < key) lo = m + 1; else hi = m; }
    for (; lo < nglyphs && glyphs[lo].key == key; lo++)
        if (glyphs[lo].w == w && glyphs[lo].h == h) return &glyphs[lo];
    return NULL;
}

/* the renderer's picture for the game's glyph cache at img, the first time it is seen */
static int show_cache(gptr img)
{
    for (int i = 0; i < 4; i++) if (caches[i] == img) return 0;
    for (int i = 0; i < 4; i++) if (!caches[i]) { caches[i] = img; break; }
    GXPC_SetTextureLive(G(img), CACHE * SCALE, CACHE * SCALE);
    return 1;
}

/* Each frame (host/gx_glue.cpp): what the first text needs, made while the game starts. The two caches' pictures are
 * 16 MB each and were made at the first draw of each, so the first menu or message stood still twice, its box already
 * there and its text not. One a frame; then the letters, a little each frame. */
#if COLO_XD
#define MSG_POINTER 0x804E8348u   /* _pMw; its two textures from +8 */
#define MSG_TEXTURES 8
#else
#define MSG_POINTER MSG_SYSTEM
#define MSG_TEXTURES 0xC
#endif
void colo_hdtext_frame(void)
{
    if (state == 0) return;
    gptr sys = rd32(MSG_POINTER);
    if (!sys) return;
    gptr img[2];
    for (int i = 0; i < 2; i++) {
        gptr tex = rd32(sys + MSG_TEXTURES + 4 * i);
        if (!tex || !(img[i] = rd32(tex + 0x28))) return;   /* (GStextureHandle.mipData[0]) */
    }
    if (state < 0) load();
    if (state <= 0) return;
    for (int i = 0; i < 2; i++)
        if (show_cache(img[i])) { GXPC_PrepareTextureLive(G(img[i])); return; }
    if (drawn) colo_hdfont_ahead(1);
}

/* called by _msgMakeTexture (tools/manual_fixes.py; XD's: patches/series-xd/190) before it places the w x h glyph at src: the
 * texels to add to its cell on the left, top, right and bottom, a byte each (left is even) */
u32 colo_msg_glyph_pad(u32 src, s32 w, s32 h)
{
    if (state < 0) load();
    s8 pad[4];
    const u8* cov;
    if (state <= 0 || !drawn || w <= 0 || h <= 0 || w > 255 || h > 255 || !colo_hdfont_glyph(src, w, h, pad, &cov)) return 0;
    return (u32)(u8)pad[0] | (u32)(u8)pad[1] << 8 | (u32)(u8)pad[2] << 16 | (u32)(u8)pad[3] << 24;
}

/* called by _msgMakeTexture after it copied the w x h glyph at src into the cache, its cell (the
 * glyph with the padding colo_msg_glyph_pad gave) at x, y */
void colo_msg_glyph_at(u32 src, s32 w, s32 h, s32 x, s32 y, u32 img);
void colo_msg_glyph(u32 src, s32 w, s32 h, s32 x, s32 y)
{
    if (state < 0) load();
    if (state <= 0 || w <= 0 || h <= 0 || w > 255 || h > 255) return;
    colo_msg_glyph_at(src, w, h, x, y, rd32(rd32(MSG_SYSTEM) + 0x14));
}
/* the same, the cache's image given: XD's _msgMakeTexture (patches/series-xd/02) */
void colo_msg_glyph_at(u32 src, s32 w, s32 h, s32 x, s32 y, u32 img)
{
    if (state < 0) load();
    if (state <= 0 || w <= 0 || h <= 0 || w > 255 || h > 255) return;
    if (!img) return;
    if (show_cache(img)) colo_log("HD text: the glyph cache at %08x was not made ahead\n", img);
    int rb = ((w + 1) & ~1) / 2;
    const u8* bm = G(src);
    s8 pad[4] = { 0, 0, 0, 0 };
    const u8* hd = NULL;   /* the 4x coverage of the cell */
    int kind = 0;          /* 0 enlarged, 1 drawn, 2 upscaled */
    if (drawn && colo_hdfont_glyph(src, w, h, pad, &hd)) kind = 1;
    else {
        const Glyph* f = find(fnv1a(bm, (size_t)rb * h), w, h);
        if (f) { hd = coverage + f->off; kind = 2; }
    }
    int cw = w + pad[0] + pad[2], ch = h + pad[1] + pad[3];   /* the cell */
    {   /* COLO_HD_TEXT_LOG=1: where glyphs come from (the first ones of each kind) */
        static int log = -1, seen[3];
        static const char* what[3] = { "enlarged (no HD glyph)", "drawn", "upscaled" };
        if (log < 0) log = getenv("COLO_HD_TEXT_LOG") != NULL;
        if (log && seen[kind]++ < (kind ? 5 : 20))
            colo_log("HD text: %dx%d glyph %s (src %08x, at %d,%d, padding %d %d %d %d)\n", w, h, what[kind], src, x, y, pad[0], pad[1], pad[2], pad[3]);
    }
    /* the area the game clears around the cell: 2 texels each side, a row above and below */
    int rw = (cw + 4) * SCALE, rh = (ch + 2) * SCALE;
    static u8 buf[(255 + 4) * SCALE * (255 + 2) * SCALE * 4];
    memset(buf, 0, (size_t)rw * rh * 4);
    for (int yy = 0; yy < ch * SCALE; yy++)
        for (int xx = 0; xx < cw * SCALE; xx++) {
            u8 v;
            if (hd) v = hd[(size_t)yy * cw * SCALE + xx];
            else {   /* no HD glyph: bilinear from the 4-bit bitmap */
                float fx = (xx + 0.5f) / SCALE - 0.5f, fy = (yy + 0.5f) / SCALE - 0.5f;
                int x0 = (int)(fx < 0 ? -1 : fx), y0 = (int)(fy < 0 ? -1 : fy);
                float ax = fx - x0, ay = fy - y0, s = 0;
                for (int k = 0; k < 4; k++) {
                    int px = x0 + (k & 1), py = y0 + (k >> 1);
                    float wgt = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay);
                    if (px >= 0 && py >= 0 && px < w && py < h) {
                        u8 b = bm[py * rb + px / 2];
                        s += wgt * (((px & 1) ? (b & 15) : (b >> 4)) * 17);
                    }
                }
                v = (u8)(s + 0.5f);
            }
            u8* o = buf + ((size_t)(yy + SCALE) * rw + xx + 2 * SCALE) * 4;
            o[0] = o[1] = o[2] = o[3] = v;
        }
    GXPC_UpdateTextureLive(G(img), (x - 2) * SCALE, (y - 1) * SCALE, rw, rh, buf);
}
