/* Colosseum FSYS LZSS (Okumura: 4096-byte window starting at 0xFEE, flag bits LSB first,
 * 1 = literal, 0 = 12-bit offset + 4-bit length (+3)). Returns bytes written. */
#include <stddef.h>
#include <string.h>
size_t lzss(const unsigned char* src, size_t n, unsigned char* dst, size_t cap)
{
    unsigned char ring[4096]; memset(ring, 0, sizeof ring);
    size_t i = 0, o = 0; unsigned r = 0xFEE, flags = 0;
    while (i < n && o < cap) {
        if (!((flags >>= 1) & 0x100)) { flags = src[i++] | 0xFF00; if (i >= n) break; }
        if (flags & 1) { unsigned char c = src[i++]; dst[o++] = c; ring[r] = c; r = (r + 1) & 0xFFF; }
        else {
            if (i + 1 >= n) break;
            unsigned a = src[i], b = src[i + 1]; i += 2;
            unsigned off = a | ((b & 0xF0) << 4), len = (b & 0x0F) + 3;
            for (unsigned k = 0; k < len && o < cap; k++) {
                unsigned char c = ring[(off + k) & 0xFFF]; dst[o++] = c; ring[r] = c; r = (r + 1) & 0xFFF;
            }
        }
    }
    return o;
}

/* GameCube texture decoding to RGBA8 (row-major, w*h*4). fmt: GX texture format; pal: big-endian
 * palette entries for CI4/CI8/CI14x2 in tlut format tf (0 IA8, 1 RGB565, 2 RGB5A3). Returns 0 if
 * the format is unknown. */
#include <stdint.h>
static void px565(uint16_t v, uint8_t* o) { uint8_t r = v >> 11, g = (v >> 5) & 63, b = v & 31; o[0] = r << 3 | r >> 2; o[1] = g << 2 | g >> 4; o[2] = b << 3 | b >> 2; o[3] = 255; }
static void px5a3(uint16_t v, uint8_t* o)
{
    if (v & 0x8000) { uint8_t r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31; o[0] = r << 3 | r >> 2; o[1] = g << 3 | g >> 2; o[2] = b << 3 | b >> 2; o[3] = 255; }
    else { uint8_t a = (v >> 12) & 7, r = (v >> 8) & 15, g = (v >> 4) & 15, b = v & 15; o[0] = r * 17; o[1] = g * 17; o[2] = b * 17; o[3] = a << 5 | a << 2 | a >> 1; }
}
static void pxpal(const uint8_t* pal, int tf, unsigned i, uint8_t* o)
{
    uint16_t v = (uint16_t)(pal[2 * i] << 8 | pal[2 * i + 1]);
    if (tf == 0) { o[0] = o[1] = o[2] = v & 255; o[3] = v >> 8; } else if (tf == 1) px565(v, o); else px5a3(v, o);
}
int gxdecode(int fmt, int w, int h, const uint8_t* s, const uint8_t* pal, int tf, uint8_t* out)
{
    static const int TW[15] = {8, 8, 8, 4, 4, 4, 4, 0, 8, 8, 4, 0, 0, 0, 8}, TH[15] = {8, 4, 4, 4, 4, 4, 4, 0, 8, 4, 4, 0, 0, 0, 8};
    if (fmt < 0 || fmt > 14 || !TW[fmt]) return 0;
    int tw = TW[fmt], th = TH[fmt];
    for (int ty = 0; ty < h; ty += th)
        for (int tx = 0; tx < w; tx += tw) {
            if (fmt == 14) {   /* CMPR: 8x8 tile of four 4x4 DXT1 blocks */
                for (int b = 0; b < 4; b++, s += 8) {
                    uint16_t c0 = s[0] << 8 | s[1], c1 = s[2] << 8 | s[3]; uint8_t p[4][4];
                    px565(c0, p[0]); px565(c1, p[1]);
                    for (int k = 0; k < 3; k++)
                        if (c0 > c1) { p[2][k] = (2 * p[0][k] + p[1][k]) / 3; p[3][k] = (p[0][k] + 2 * p[1][k]) / 3; }
                        else { p[2][k] = (p[0][k] + p[1][k]) / 2; p[3][k] = p[2][k]; }  /* transparent, in index 2's colour */
                    p[2][3] = 255; p[3][3] = c0 > c1 ? 255 : 0;
                    int bx = tx + (b & 1) * 4, by = ty + (b >> 1) * 4;
                    for (int y = 0; y < 4; y++)
                        for (int x = 0; x < 4; x++) {
                            int X = bx + x, Y = by + y; if (X >= w || Y >= h) continue;
                            int i = (s[4 + y] >> (6 - 2 * x)) & 3; memcpy(out + 4 * (Y * w + X), p[i], 4);
                        }
                }
                continue;
            }
            if (fmt == 6) {   /* RGBA8: AR plane then GB plane */
                for (int i = 0; i < 16; i++) {
                    int X = tx + (i & 3), Y = ty + (i >> 2); if (X >= w || Y >= h) continue;
                    uint8_t* o = out + 4 * (Y * w + X); o[3] = s[2 * i]; o[0] = s[2 * i + 1]; o[1] = s[32 + 2 * i]; o[2] = s[33 + 2 * i];
                }
                s += 64; continue;
            }
            for (int y = 0; y < th; y++)
                for (int x = 0; x < tw; x++) {
                    int X = tx + x, Y = ty + y; uint8_t px[4]; int i = y * tw + x;
                    switch (fmt) {
                    case 0: { uint8_t v = (s[i >> 1] >> ((i & 1) ? 0 : 4)) & 15; px[0] = px[1] = px[2] = px[3] = v * 17; break; }
                    case 1: px[0] = px[1] = px[2] = px[3] = s[i]; break;
                    case 2: { uint8_t a = s[i] >> 4, v = s[i] & 15; px[0] = px[1] = px[2] = v * 17; px[3] = a * 17; break; }
                    case 3: px[0] = px[1] = px[2] = s[2 * i + 1]; px[3] = s[2 * i]; break;
                    case 4: px565(s[2 * i] << 8 | s[2 * i + 1], px); break;
                    case 5: px5a3(s[2 * i] << 8 | s[2 * i + 1], px); break;
                    case 8: pxpal(pal, tf, (s[i >> 1] >> ((i & 1) ? 0 : 4)) & 15, px); break;
                    case 9: pxpal(pal, tf, s[i], px); break;
                    case 10: pxpal(pal, tf, (s[2 * i] << 8 | s[2 * i + 1]) & 0x3FFF, px); break;
                    }
                    if (X < w && Y < h) memcpy(out + 4 * (Y * w + X), px, 4);
                }
            s += fmt == 0 || fmt == 8 ? 32 : fmt == 1 || fmt == 2 || fmt == 9 ? 32 : 32;
        }
    return 1;
}
