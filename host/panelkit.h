/* The port's own panels (the Settings screen, host/settingsmenu.c; a trade's arrival, host/arrival.c): drawing into an
 * RGBA picture with the Inter typeface the HD text uses, the renderer showing it over the game (GXPC_GamePanel). Each file
 * that draws includes this: its functions are static, so each has its own copy. */
#ifndef PANELKIT_H
#define PANELKIT_H
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../ext/stb/stb_truetype.h"

extern const u8 colo_inter_ttf[];   /* host/hdfont.c */

#if defined(__GNUC__)
#define PANEL_UNUSED __attribute__((unused))
#else
#define PANEL_UNUSED
#endif

typedef struct { u8* px; int w, h; } Canvas;
typedef struct { u8 r, g, b, a; } Rgba;

/* src over the canvas's pixel, the canvas holding straight (not premultiplied) alpha as the renderer blends it */
static PANEL_UNUSED void blend(Canvas* c, int x, int y, Rgba s, float cover)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || cover <= 0.0f) return;
    u8* d = c->px + ((size_t)y * c->w + x) * 4;
    const float sa = s.a / 255.0f * (cover > 1.0f ? 1.0f : cover), da = d[3] / 255.0f;
    const float oa = sa + da * (1.0f - sa);
    if (oa <= 0.0f) return;
    d[0] = (u8)((s.r * sa + d[0] * da * (1.0f - sa)) / oa + 0.5f);
    d[1] = (u8)((s.g * sa + d[1] * da * (1.0f - sa)) / oa + 0.5f);
    d[2] = (u8)((s.b * sa + d[2] * da * (1.0f - sa)) / oa + 0.5f);
    d[3] = (u8)(oa * 255.0f + 0.5f);
}

static PANEL_UNUSED float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

/* a rectangle with round corners, its edges smoothed; `bottom` gives a vertical gradient (NULL: one colour) */
static PANEL_UNUSED void round_rect(Canvas* c, float x0, float y0, float x1, float y1, float r, Rgba top, const Rgba* bottom)
{
    if (r > (x1 - x0) / 2) r = (x1 - x0) / 2;
    if (r > (y1 - y0) / 2) r = (y1 - y0) / 2;
    for (int y = (int)floorf(y0); y < (int)ceilf(y1); y++) {
        const float py = y + 0.5f;
        const float vy = clamp01(py - y0 + 0.5f) * clamp01(y1 - py + 0.5f);
        Rgba col = top;
        if (bottom) {
            const float t = clamp01((py - y0) / (y1 - y0));
            col.r = (u8)(top.r + (bottom->r - top.r) * t); col.g = (u8)(top.g + (bottom->g - top.g) * t);
            col.b = (u8)(top.b + (bottom->b - top.b) * t); col.a = (u8)(top.a + (bottom->a - top.a) * t);
        }
        /* (inside, pixel after pixel over the same colour: the last one's sums again) */
        u32 same_under = 0, same_out = 0;
        int same = 0;
        for (int x = (int)floorf(x0); x < (int)ceilf(x1); x++) {
            const float px = x + 0.5f;
            float cover = vy * clamp01(px - x0 + 0.5f) * clamp01(x1 - px + 0.5f);
            const float cx = px < x0 + r ? x0 + r : px > x1 - r ? x1 - r : px;
            const float cy = py < y0 + r ? y0 + r : py > y1 - r ? y1 - r : py;
            if (cx != px && cy != py) cover = clamp01(r - sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy)) + 0.5f);
            if (cover >= 1.0f && x >= 0 && y >= 0 && x < c->w && y < c->h) {
                u8* d = c->px + ((size_t)y * c->w + x) * 4;
                u32 under;
                memcpy(&under, d, 4);
                if (same && under == same_under) { memcpy(d, &same_out, 4); continue; }
                blend(c, x, y, col, 1.0f);
                same_under = under;
                memcpy(&same_out, d, 4);
                same = 1;
                continue;
            }
            blend(c, x, y, col, cover);
        }
    }
}

static PANEL_UNUSED void rect(Canvas* c, float x0, float y0, float x1, float y1, Rgba col) { round_rect(c, x0, y0, x1, y1, 0, col, NULL); }

/* a triangle pointing left (dir -1), right (1), up (-2) or down (2), centred at x, y, `s` across; 4x4 samples a pixel */
static PANEL_UNUSED void arrow(Canvas* c, float x, float y, float s, int dir, Rgba col)
{
    const float h = s / 2;
    float ax, ay, bx, by, qx, qy;   /* the tip, then the base's two ends */
    if (dir == -1 || dir == 1) { ax = x + dir * h * 0.8f; ay = y; bx = qx = x - dir * h * 0.8f; by = y - h; qy = y + h; }
    else { const int d = dir / 2; ay = y + d * h * 0.8f; ax = x; by = qy = y - d * h * 0.8f; bx = x - h; qx = x + h; }
    for (int py = (int)floorf(y - h - 1); py <= (int)ceilf(y + h + 1); py++)
        for (int px = (int)floorf(x - h - 1); px <= (int)ceilf(x + h + 1); px++) {
            int in = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    const float X = px + (sx + 0.5f) / 4, Y = py + (sy + 0.5f) / 4;
                    const float e0 = (bx - ax) * (Y - ay) - (by - ay) * (X - ax);
                    const float e1 = (qx - bx) * (Y - by) - (qy - by) * (X - bx);
                    const float e2 = (ax - qx) * (Y - qy) - (ay - qy) * (X - qx);
                    in += (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
                }
            blend(c, px, py, col, in / 16.0f);
        }
}

/* ---- text ---- */

static stbtt_fontinfo font;
static int font_ready;

static PANEL_UNUSED int next_char(const char** s)
{
    const u8* p = (const u8*)*s;
    int u = *p++;
    if (u >= 0xC0 && (*p & 0xC0) == 0x80) {
        if (u < 0xE0) u = (u & 0x1F) << 6 | (*p++ & 0x3F);
        else if (u < 0xF0 && (p[1] & 0xC0) == 0x80) { u = (u & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F); p += 2; }
    }
    *s = (const char*)p;
    return u;
}

static PANEL_UNUSED int font_init(void)
{
    if (!font_ready) font_ready = stbtt_InitFont(&font, colo_inter_ttf, stbtt_GetFontOffsetForIndex(colo_inter_ttf, 0)) ? 1 : -1;
    return font_ready > 0;
}

/* the width of `text` at `size` pixels to the em */
static PANEL_UNUSED float text_width(const char* text, float size)
{
    if (!font_init()) return 0;
    const float scale = stbtt_ScaleForMappingEmToPixels(&font, size);
    float w = 0;
    int prev = 0;
    for (const char* s = text; *s;) {
        const int u = next_char(&s);
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&font, u, &adv, &lsb);
        if (prev) w += stbtt_GetCodepointKernAdvance(&font, prev, u) * scale;
        w += adv * scale;
        prev = u;
    }
    return w;
}

/* `text` with its baseline at y, from x (align 0), centred on x (1) or ending at x (2) */
static PANEL_UNUSED void text(Canvas* c, float x, float y, float size, Rgba col, int align, const char* str)
{
    if (!font_init() || !*str) return;
    const float scale = stbtt_ScaleForMappingEmToPixels(&font, size);
    if (align) x -= text_width(str, size) * (align == 1 ? 0.5f : 1.0f);
    static u8 glyph[256 * 256];
    int prev = 0;
    for (const char* s = str; *s;) {
        const int u = next_char(&s);
        int adv, lsb, x0, y0, x1, y1;
        stbtt_GetCodepointHMetrics(&font, u, &adv, &lsb);
        if (prev) x += stbtt_GetCodepointKernAdvance(&font, prev, u) * scale;
        prev = u;
        const float ix = floorf(x), shift = x - ix;
        stbtt_GetCodepointBitmapBoxSubpixel(&font, u, scale, scale, shift, 0, &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0 && gw <= 256 && gh <= 256) {
            stbtt_MakeCodepointBitmapSubpixel(&font, glyph, gw, gh, gw, scale, scale, shift, 0, u);
            const int ox = (int)ix + x0, oy = (int)floorf(y + 0.5f) + y0;
            for (int j = 0; j < gh; j++)
                for (int i = 0; i < gw; i++)
                    if (glyph[j * gw + i]) blend(c, ox + i, oy + j, col, glyph[j * gw + i] / 255.0f);
        }
        x += adv * scale;
    }
}

/* `str` wrapped into lines no wider than `width`, at most `max` of them; returns how many */
static PANEL_UNUSED int wrap(const char* str, float size, float width, char lines[][160], int max)
{
    int n = 0;
    const char* s = str;
    while (*s && n < max) {
        while (*s == ' ') s++;
        char line[160] = "";
        const char* end = s;
        for (const char* p = s;;) {
            const char* word_end = p;
            while (*word_end && *word_end != ' ') word_end++;
            char trial[160];
            snprintf(trial, sizeof trial, "%.*s", (int)(word_end - s), s);
            if (end != s && text_width(trial, size) > width) break;
            snprintf(line, sizeof line, "%s", trial);
            end = word_end;
            if (!*word_end) break;
            p = word_end + 1;
        }
        snprintf(lines[n++], 160, "%s", line);
        s = end;
    }
    return n;
}

/* ---- a finger on the panel (host/touch.c) ---- */
int GXPC_GamePanelAt(int* x, int* y, int* w, int* h);
void GXPC_WindowSize(int* w, int* h);

typedef struct {
    int down, moved;
    float x, y;            /* where it went down, on the panel */
    volatile int by;       /* rows slid since it was last looked at, down the list above 0 */
    float row_y;
    volatile int tapped;   /* a tap ended at tap_x, tap_y */
    float tap_x, tap_y;
} PanelFinger;

/* what: 0 down, 1 moved, 2 up, below 0 forget it; across the window, 0 to 1. row_h: a slide this long is a row.
 * 1: it is on the panel. */
static inline int panel_finger(PanelFinger* f, int open, int what, float x, float y, float row_h)
{
    int px, py, pw, ph, ww = 0, wh = 0;
    if (what < 0 || !open || !GXPC_GamePanelAt(&px, &py, &pw, &ph)) { f->down = 0; return 0; }
    GXPC_WindowSize(&ww, &wh);
    x = x * (float)ww - (float)px; y = y * (float)wh - (float)py;
    if (what == 0) {
        if (f->down || x < 0 || y < 0 || x >= (float)pw || y >= (float)ph) return 0;
        f->down = 1; f->moved = 0;
        f->x = x; f->y = f->row_y = y;
        return 1;
    }
    if (!f->down) return 0;
    if (row_h < 1) row_h = 1;
    if (fabsf(y - f->y) > row_h * 0.5f || fabsf(x - f->x) > row_h) f->moved = 1;
    while (f->moved && fabsf(y - f->row_y) >= row_h) { const int up = y < f->row_y; f->row_y += up ? -row_h : row_h; f->by += up ? 1 : -1; }
    if (what == 1) return 1;
    f->down = 0;
    if (!f->moved) { f->tap_x = f->x; f->tap_y = f->y; f->tapped = 1; }
    return 1;
}

#endif
