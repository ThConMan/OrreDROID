/* The games' own textures, read from the disc for the port's panels, so they look like the game's own (the Game Corner's
 * slot reels show the games' Pokemon pictures).
 *
 * A texture is an fsys entry of type 9: a 0x80 byte header (width and height at 0 and 2, bits per pixel at 4, the
 * format at 0xB, the data's offset at 0x28 and the palette's at 0x48) and GameCube tiled data. The formats the two
 * games' menus use: 0x00 C4 and 0x01 C8 (RGB5A3 palettes), 0x40 I4, 0x44 IA8 (16 bpp) or IA4 (8 bpp), 0x90 RGB5A3,
 * 0x45 RGBA8 and 0xB0 CMPR. Decoded once to straight-alpha RGBA, top row first, and kept. Checked against the port's
 * own decode of the same textures (SMS_TEXTURE_DUMP), pixel for pixel.
 *
 * XD's animated PC box icons (poke_dance.fsys) aren't type 9: each is an animation header whose word at 0xC is where
 * its texture (the same header and data, three 64x64 frames one above the other) starts in the entry. */
#include "colo.h"
#include "gametex.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern s64 colo_disc_read(void* dst, u64 off, u64 len);
extern int colo_fst_find(const char* path, u32* off, u32* len);

static u32 gt_be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 gt_be16(const u8* p) { return (u32)p[0] << 8 | p[1]; }

static u8* gt_lzss(const u8* p, u32 stored, u32* out_n)
{
    if (stored < 16 || memcmp(p, "LZSS", 4)) return NULL;
    const u32 want = gt_be32(p + 4);
    u32 i = 16, o = 0, r = 0xFEE, flags = 0;
    u8 ring[4096];
    memset(ring, 0, sizeof ring);
    u8* out = (u8*)malloc(want ? want : 1);
    while (out && i < stored && o < want) {
        if (!((flags >>= 1) & 0x100)) { flags = p[i++] | 0xFF00u; if (i >= stored) break; }
        if (flags & 1) { const u8 c = p[i++]; out[o++] = c; ring[r] = c; r = (r + 1) & 0xFFF; }
        else {
            if (i + 1 >= stored) break;
            const u32 a = p[i], b = p[i + 1], off = a | (b & 0xF0) << 4, len = (b & 0xF) + 3;
            i += 2;
            for (u32 k = 0; k < len && o < want; k++) { const u8 c = ring[(off + k) & 0xFFF]; out[o++] = c; ring[r] = c; r = (r + 1) & 0xFFF; }
        }
    }
    if (out && o != want) { free(out); return NULL; }
    *out_n = want;
    return out;
}

/* the entry `id` of the fsys file, decompressed (the caller frees it) */
u8* colo_game_entry(const char* fsys, u32 id, u32* out_n, u32* out_type)
{
    u32 off = 0, len = 0;
    if (colo_fst_find(fsys, &off, &len) < 0 || len < 0x40) return NULL;
    u8* f = (u8*)malloc(len);
    if (!f || colo_disc_read(f, off, len) != (s64)len || memcmp(f, "FSYS", 4)) { free(f); return NULL; }
    u8* got = NULL;
    const u32 count = gt_be32(f + 0xC), table = gt_be32(f + 0x18);
    const u32 list = table + 4 <= len ? gt_be32(f + table) : len;
    for (u32 k = 0; k < count && list + k * 4 + 4 <= len && !got; k++) {
        const u32 e = gt_be32(f + list + k * 4);
        if (!e || e + 0x28 > len || gt_be32(f + e) != id) continue;
        const u32 o = gt_be32(f + e + 4), size = gt_be32(f + e + 8), flags = gt_be32(f + e + 0xC), stored = gt_be32(f + e + 0x14);
        *out_type = gt_be32(f + e + 0x20);
        if (o > len) break;
        if (flags & 0x80000000u) { if (stored <= len - o) got = gt_lzss(f + o, stored, out_n); }
        else if (size <= len - o && (got = (u8*)malloc(size ? size : 1))) { memcpy(got, f + o, size); *out_n = size; }
    }
    free(f);
    return got;
}

static void gt_rgb5a3(u32 v, u8* o)
{
    if (v & 0x8000) { o[0] = (u8)(((v >> 10) & 31) * 255 / 31); o[1] = (u8)(((v >> 5) & 31) * 255 / 31); o[2] = (u8)((v & 31) * 255 / 31); o[3] = 255; }
    else { o[0] = (u8)(((v >> 8) & 15) * 17); o[1] = (u8)(((v >> 4) & 15) * 17); o[2] = (u8)((v & 15) * 17); o[3] = (u8)(((v >> 12) & 7) * 255 / 7); }
}

static int gt_pixels(const u8* d, u32 n, GameTex* t, int w, int h, int bpp, int code, u32 data, u32 pal)
{
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || data >= n) return 0;
    u8* px = (u8*)calloc((size_t)w * h, 4);
    if (!px) return 0;
    const u8* p = d + data;
    const u8* end = d + n;
#define GT_PUT(X, Y) ((X) < w && (Y) < h ? px + ((size_t)(Y) * w + (X)) * 4 : NULL)
    int ok = 1;
    if (code == 0x00 || code == 0x01) {   /* C4 / C8 */
        const int entries = bpp == 4 ? 16 : 256;
        u8 P[256][4];
        if (pal + entries * 2 > n) ok = 0;
        for (int i = 0; ok && i < entries; i++) gt_rgb5a3(gt_be16(d + pal + i * 2), P[i]);
        if (ok && bpp == 4) {
            for (int ty = 0; ty < h && ok; ty += 8)
                for (int tx = 0; tx < w && ok; tx += 8)
                    for (int y = 0; y < 8; y++)
                        for (int x = 0; x < 8; x += 2) {
                            if (p >= end) { ok = 0; break; }
                            const u8 b = *p++;
                            u8* q;
                            if ((q = GT_PUT(tx + x, ty + y))) memcpy(q, P[b >> 4], 4);
                            if ((q = GT_PUT(tx + x + 1, ty + y))) memcpy(q, P[b & 15], 4);
                        }
        } else if (ok) {
            for (int ty = 0; ty < h && ok; ty += 4)
                for (int tx = 0; tx < w && ok; tx += 8)
                    for (int y = 0; y < 4; y++)
                        for (int x = 0; x < 8; x++) {
                            if (p >= end) { ok = 0; break; }
                            u8* q = GT_PUT(tx + x, ty + y);
                            const u8 v = *p++;
                            if (q) memcpy(q, P[v], 4);
                        }
        }
    } else if (code == 0x40) {   /* I4 */
        for (int ty = 0; ty < h && ok; ty += 8)
            for (int tx = 0; tx < w && ok; tx += 8)
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x += 2) {
                        if (p >= end) { ok = 0; break; }
                        const u8 b = *p++;
                        for (int k = 0; k < 2; k++) {
                            u8* q = GT_PUT(tx + x + k, ty + y);
                            const u8 i = (u8)(((k ? b : b >> 4) & 15) * 17);
                            if (q) { q[0] = q[1] = q[2] = q[3] = i; }
                        }
                    }
    } else if (code == 0x44 && bpp == 16) {   /* IA8: alpha, intensity */
        for (int ty = 0; ty < h && ok; ty += 4)
            for (int tx = 0; tx < w && ok; tx += 4)
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) {
                        if (p + 2 > end) { ok = 0; break; }
                        u8* q = GT_PUT(tx + x, ty + y);
                        if (q) { q[0] = q[1] = q[2] = p[1]; q[3] = p[0]; }
                        p += 2;
                    }
    } else if (code == 0x44 && bpp == 8) {   /* IA4 */
        for (int ty = 0; ty < h && ok; ty += 4)
            for (int tx = 0; tx < w && ok; tx += 8)
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 8; x++) {
                        if (p >= end) { ok = 0; break; }
                        u8* q = GT_PUT(tx + x, ty + y);
                        if (q) { q[0] = q[1] = q[2] = (u8)((*p & 15) * 17); q[3] = (u8)((*p >> 4) * 17); }
                        p++;
                    }
    } else if (code == 0x90) {   /* RGB5A3 */
        for (int ty = 0; ty < h && ok; ty += 4)
            for (int tx = 0; tx < w && ok; tx += 4)
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) {
                        if (p + 2 > end) { ok = 0; break; }
                        u8* q = GT_PUT(tx + x, ty + y);
                        if (q) gt_rgb5a3(gt_be16(p), q);
                        p += 2;
                    }
    } else if (code == 0x45) {   /* RGBA8: a 4x4 tile's AR pairs, then its GB pairs */
        for (int ty = 0; ty < h && ok; ty += 4)
            for (int tx = 0; tx < w && ok; tx += 4) {
                if (p + 64 > end) { ok = 0; break; }
                for (int i = 0; i < 16; i++) {
                    u8* q = GT_PUT(tx + i % 4, ty + i / 4);
                    if (q) { q[3] = p[2 * i]; q[0] = p[2 * i + 1]; q[1] = p[32 + 2 * i]; q[2] = p[33 + 2 * i]; }
                }
                p += 64;
            }
    } else if (code == 0xB0) {   /* CMPR: 8x8 tiles of four DXT1 blocks */
        for (int ty = 0; ty < h && ok; ty += 8)
            for (int tx = 0; tx < w && ok; tx += 8)
                for (int sb = 0; sb < 4; sb++) {
                    if (p + 8 > end) { ok = 0; break; }
                    const u32 c0 = gt_be16(p), c1 = gt_be16(p + 2), bits = gt_be32(p + 4);
                    p += 8;
                    u8 P[4][4];
                    const u32 cs[2] = { c0, c1 };
                    for (int k = 0; k < 2; k++) {
                        P[k][0] = (u8)(((cs[k] >> 11) & 31) * 255 / 31); P[k][1] = (u8)(((cs[k] >> 5) & 63) * 255 / 63);
                        P[k][2] = (u8)((cs[k] & 31) * 255 / 31); P[k][3] = 255;
                    }
                    for (int ch = 0; ch < 3; ch++) {
                        if (c0 > c1) { P[2][ch] = (u8)((2 * P[0][ch] + P[1][ch]) / 3); P[3][ch] = (u8)((P[0][ch] + 2 * P[1][ch]) / 3); }
                        else { P[2][ch] = (u8)((P[0][ch] + P[1][ch]) / 2); P[3][ch] = 0; }
                    }
                    P[2][3] = 255; P[3][3] = c0 > c1 ? 255 : 0;
                    const int bx = tx + (sb & 1) * 4, by = ty + (sb >> 1) * 4;
                    for (int i = 0; i < 16; i++) {
                        u8* q = GT_PUT(bx + i % 4, by + i / 4);
                        if (q) memcpy(q, P[(bits >> (30 - 2 * i)) & 3], 4);
                    }
                }
    } else ok = 0;
#undef GT_PUT
    if (!ok) { free(px); return 0; }
    t->px = px; t->w = w; t->h = h;
    return 1;
}

static int gt_decode(const u8* d, u32 n, GameTex* t)
{
    if (n < 0x80) return 0;
    return gt_pixels(d, n, t, gt_be16(d), gt_be16(d + 2), d[4], d[0xB], gt_be32(d + 0x28), gt_be32(d + 0x48));
}

/* Both games use the same HSD model for the boss room sign. In its DAT, the
 * image descriptor and its pixel offset are relative to the data section. */
int colo_snagem_sign(GameTex* out)
{
    const u32 base = 0x20, image = base + 0xD518;
    u32 n = 0, type = 0;
    u8* d = colo_game_entry("/S2_bossroom_1.fsys", 0x06DD0200u, &n, &type);
    int ok = 0;
    if (d && n >= image + 12) {
        const u8* desc = d + image;
        const u32 pixels = gt_be32(desc);
        if (gt_be16(desc + 4) == 256 && gt_be16(desc + 6) == 256 && gt_be32(desc + 8) == 14
            && pixels <= n - base - 256 * 256 / 2)
            ok = gt_pixels(d + base, n - base, out, 256, 256, 4, 0xB0, pixels, 0);
    }
    free(d);
    return ok;
}

typedef struct { char fsys[48]; u32 id; int tried; GameTex t; } GtSlot;
static GtSlot gt_slots[32];

const GameTex* colo_game_tex(const char* fsys, u32 id)
{
    GtSlot* s = NULL;
    for (int i = 0; i < (int)(sizeof gt_slots / sizeof *gt_slots); i++) {
        GtSlot* q = &gt_slots[i];
        if (q->tried && q->id == id && !strcmp(q->fsys, fsys)) return q->t.px ? &q->t : NULL;
        if (!q->tried && !s) s = q;
    }
    if (!s) return NULL;
    s->tried = 1;
    s->id = id;
    snprintf(s->fsys, sizeof s->fsys, "%s", fsys);
    u32 n = 0, type = 0, at = 0;
    u8* d = colo_game_entry(fsys, id, &n, &type);
    if (d && type != 9 && n >= 0x10) at = gt_be32(d + 0xC);   /* a box icon: its texture after the animation header */
    const int ok = d && at < n && gt_decode(d + at, n - at, &s->t);
    free(d);
    colo_log("game texture %s %08x: %s", fsys, id, ok ? "" : "not found\n");
    if (ok) colo_log("%dx%d\n", s->t.w, s->t.h);
    return ok ? &s->t : NULL;
}
