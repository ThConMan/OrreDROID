/* The Game Corner's screens (host/gamecorner.c includes this after its state): the slot machine's cabinet, the capsule
 * machine, the counter's menus and the prompt shown when the player faces a machine. Drawn with host/panelkit.h into
 * RGBA canvases the renderer shows over the game. Sizes are in u, 1/720 of the window's height. The cabinet's static
 * parts are drawn once into a cache for each window size; only the reels, lamps, counters and text change. */
#ifndef GAMECORNERUI_H
#define GAMECORNERUI_H

static const Rgba GC_WHITE = {255, 255, 255, 255}, GC_BLACK = {0, 0, 0, 255};
static const Rgba GC_TITLE = {252, 252, 252, 255}, GC_HINT = {241, 241, 241, 255};
static const Rgba GC_BADGE_A = {40, 168, 96, 255}, GC_BADGE_B = {214, 66, 66, 255}, GC_BADGE_K = {92, 104, 128, 255};
static const Rgba GC_GOLD = {255, 204, 72, 255}, GC_GOLD_DARK = {150, 96, 20, 255}, GC_RED = {226, 40, 40, 255};
static const Rgba GC_LED = {255, 70, 48, 255}, GC_LED_OFF = {70, 14, 10, 255};

static Rgba gc_alpha(Rgba c, float a) { c.a = (u8)(c.a * clamp01(a) + 0.5f); return c; }

static int gc_canvas(Canvas* c, int w, int h)
{
    if (w <= 0 || h <= 0) return 0;
    if (c->w != w || c->h != h || !c->px) {
        free(c->px);
        c->px = (u8*)malloc((size_t)w * h * 4);
        c->w = c->px ? w : 0; c->h = c->px ? h : 0;
        if (!c->px) return 0;
    }
    memset(c->px, 0, (size_t)w * h * 4);
    return 1;
}

static int gc_has_glyph(int cp) { return font_init() && stbtt_FindGlyphIndex(&font, cp) != 0; }

static void gc_disc(Canvas* c, float cx, float cy, float r, Rgba col)
{
    for (int y = (int)floorf(cy - r - 1); y <= (int)ceilf(cy + r + 1); y++)
        for (int x = (int)floorf(cx - r - 1); x <= (int)ceilf(cx + r + 1); x++) {
            const float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
            blend(c, x, y, col, clamp01(r - d + 0.5f));
        }
}

static void gc_ring(Canvas* c, float cx, float cy, float r, float th, Rgba col)
{
    for (int y = (int)floorf(cy - r - th); y <= (int)ceilf(cy + r + th); y++)
        for (int x = (int)floorf(cx - r - th); x <= (int)ceilf(cx + r + th); x++) {
            const float d = fabsf(sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy)) - r);
            blend(c, x, y, col, clamp01(th / 2 - d + 0.5f));
        }
}

static void gc_line(Canvas* c, float x0, float y0, float x1, float y1, float th, Rgba col)
{
    const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy, h = th / 2;
    if (len2 <= 0) return;
    for (int y = (int)floorf(fminf(y0, y1) - h - 1); y <= (int)ceilf(fmaxf(y0, y1) + h + 1); y++)
        for (int x = (int)floorf(fminf(x0, x1) - h - 1); x <= (int)ceilf(fmaxf(x0, x1) + h + 1); x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            float t = ((px - x0) * dx + (py - y0) * dy) / len2;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const float qx = x0 + dx * t - px, qy = y0 + dy * t - py;
            blend(c, x, y, col, clamp01(h - sqrtf(qx * qx + qy * qy) + 0.5f));
        }
}

/* src over dst at (x, y) */
static void gc_over(Canvas* dst, const Canvas* src, int x, int y)
{
    for (int j = 0; j < src->h; j++) {
        const int dy = y + j;
        if (dy < 0 || dy >= dst->h) continue;
        for (int i = 0; i < src->w; i++) {
            const u8* s = src->px + ((size_t)j * src->w + i) * 4;
            if (!s[3]) continue;
            const int dx = x + i;
            if (dx < 0 || dx >= dst->w) continue;
            if (s[3] == 255) { memcpy(dst->px + ((size_t)dy * dst->w + dx) * 4, s, 4); continue; }
            blend(dst, dx, dy, (Rgba){s[0], s[1], s[2], s[3]}, 1.0f);
        }
    }
}

/* part of a game texture, scaled into (dx, dy, dw, dh), bilinear */
static void gc_tex(Canvas* c, const GameTex* t, int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh, float alpha)
{
    if (!t || !t->px || dw < 1 || dh < 1) return;
    for (int y = (int)floorf(dy); y < (int)ceilf(dy + dh); y++)
        for (int x = (int)floorf(dx); x < (int)ceilf(dx + dw); x++) {
            float u = (x + 0.5f - dx) / dw * sw - 0.5f + sx, v = (y + 0.5f - dy) / dh * sh - 0.5f + sy;
            if (u < sx) u = (float)sx;
            if (v < sy) v = (float)sy;
            if (u > sx + sw - 1) u = (float)(sx + sw - 1);
            if (v > sy + sh - 1) v = (float)(sy + sh - 1);
            const int u0 = (int)u, v0 = (int)v, u1 = u0 + 1 < sx + sw ? u0 + 1 : u0, v1 = v0 + 1 < sy + sh ? v0 + 1 : v0;
            const float fu = u - u0, fv = v - v0;
            float o[4];
            for (int k = 0; k < 4; k++) {
                const float a = t->px[((size_t)v0 * t->w + u0) * 4 + k], b = t->px[((size_t)v0 * t->w + u1) * 4 + k];
                const float cc = t->px[((size_t)v1 * t->w + u0) * 4 + k], d = t->px[((size_t)v1 * t->w + u1) * 4 + k];
                o[k] = (a * (1 - fu) + b * fu) * (1 - fv) + (cc * (1 - fu) + d * fu) * fv;
            }
            if (o[3] < 1) continue;
            blend(c, x, y, (Rgba){(u8)o[0], (u8)o[1], (u8)o[2], (u8)o[3]}, alpha);
        }
}

/* text with an outline `ow` wide */
static void gc_outlined(Canvas* c, float x, float y, float size, Rgba fill, Rgba edge, float ow, int align, const char* s)
{
    for (int k = 0; k < 16; k++) {
        const float a = k * 0.3926991f;
        text(c, x + cosf(a) * ow, y + sinf(a) * ow, size, edge, align, s);
    }
    text(c, x, y, size, fill, align, s);
}

static float gc_badge(Canvas* c, float x, float baseline, float u, const char* label, Rgba col)
{
    const float h = 24 * u, w = text_width(label, 13 * u) > 12 * u ? text_width(label, 13 * u) + 16 * u : h;
    round_rect(c, x-u, baseline-h*0.78f-u, x+w+u, baseline+h*0.22f+u, h/2+u, GC_BLACK, NULL);
    round_rect(c, x, baseline-h*0.78f, x+w, baseline+h*0.22f, h/2, col, &GC_BLACK);
    round_rect(c, x+2*u, baseline-h*0.78f+u, x+w-2*u, baseline+h*0.22f-3*u, h/2, col, NULL);
    text(c, x + w / 2, baseline - h * 0.28f + 5 * u, 13 * u, GC_WHITE, 1, label);
    return w;
}

static float gc_hint(Canvas* c, float x, float base, float u, const char* key, Rgba kc, const char* what)
{
    x += gc_badge(c, x, base, u, key, kc) + 7 * u;
    text(c, x, base, 15 * u, GC_HINT, 0, what);
    return x + text_width(what, 15 * u) + 20 * u;
}

static float gc_hint_width(float u, const char* key, const char* what)
{
    const float h = 24 * u, w = text_width(key, 13 * u) > 12 * u ? text_width(key, 13 * u) + 16 * u : h;
    return w + 7 * u + text_width(what, 15 * u) + 20 * u;
}

static const char* gc_down_label(void) { return gc_has_glyph(0x2193) ? "\xE2\x86\x93" : "Down"; }
static const char* gc_right_label(void) { return gc_has_glyph(0x2192) ? "\xE2\x86\x92" : "Right"; }

/* ---- the reels' pictures ---- */

static const GameTex* gc_mon_tex[ICON_COUNT];
static int gc_mon_frames[ICON_COUNT];   /* frames one above the other (XD's PC box icons have three) */
static int gc_mon_box[ICON_COUNT][4];   /* the picture's opaque part in its first frame: x, y, w, h (square) */

static void gc_crop(int icon)
{
    const GameTex* t = gc_mon_tex[icon];
    const int fw = t->w;
    int x0 = fw, y0 = fw, x1 = -1, y1 = -1;
    for (int y = 0; y < fw && y < t->h; y++)
        for (int x = 0; x < fw; x++)
            if (t->px[((size_t)y * t->w + x) * 4 + 3] > 24) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (x1 < 0) { gc_mon_box[icon][0] = gc_mon_box[icon][1] = 0; gc_mon_box[icon][2] = gc_mon_box[icon][3] = fw; return; }
    /* a square around it, a pixel of margin, kept inside the frame */
    int side = (x1 - x0 > y1 - y0 ? x1 - x0 : y1 - y0) + 3;
    if (side > fw) side = fw;
    int cx = (x0 + x1 + 1) / 2 - side / 2, cy = (y0 + y1 + 1) / 2 - side / 2;
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;
    if (cx + side > fw) cx = fw - side;
    if (cy + side > fw) cy = fw - side;
    gc_mon_box[icon][0] = cx; gc_mon_box[icon][1] = cy; gc_mon_box[icon][2] = gc_mon_box[icon][3] = side;
}

static u16 gc_species_of(u16 national)
{
    const gptr table = rd32(SPECIES_TABLE), count_p = rd32(SPECIES_COUNT);
    const u32 count = table && count_p ? rd32(count_p) : 0;
    for (u32 id = 1; id < count && id < 1100; id++)
        if (rd16(table + id * SPECIES_SIZE + SP_NATIONAL) == national) return (u16)id;
    return 0;
}

/* Isolate the orange paint from the rusty metal of the Hideout sign. Average
 * over the source pixels once at each size so fine strokes survive on the paytable. */
static GameTex gc_miror, gc_miror_small, gc_snagem, gc_snagem_small;

/* The launcher renders the selected disc's battle model once (miror-icon.js).
 * A four-byte version/game tag precedes two top-down straight-alpha RGBA images.
 * Older launchers and standalone builds can still use the hideout sign. */
static int gc_load_miror(void)
{
    const char* path = getenv("COLO_MIROR_ICON");
    FILE* f = path && *path ? fopen(path, "rb") : NULL;
    if (!f) return 0;
    enum { LARGE = 128, SMALL = 32, LARGE_BYTES = 4 * LARGE * LARGE,
           BYTES = LARGE_BYTES + 4 * SMALL * SMALL };
    char tag[4];
    u8* pixels = NULL;
    if (fread(tag, 1, sizeof tag, f) == sizeof tag && !memcmp(tag, COLO_XD ? "MB1X" : "MB1C", 4))
        pixels = malloc(BYTES);
    const int ok = pixels && fread(pixels, 1, BYTES, f) == BYTES && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) { free(pixels); return 0; }
    gc_miror = (GameTex){pixels, LARGE, LARGE};
    gc_miror_small = (GameTex){pixels + LARGE_BYTES, SMALL, SMALL};
    return 1;
}

static void gc_emblem(GameTex* out, const GameTex* sign, int step)
{
    const int w = 192 / step, h = 126 / step;
    u8* px = malloc(w * h * 4);
    if (!px) return;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int coverage = 0;
        for (int j = 0; j < step; j++) for (int i = 0; i < step; i++) {
            const u8* p = sign->px + ((18 + y * step + j) * sign->w + 29 + x * step + i) * 4;
            const int paint = p[0] - p[1] - 47;
            coverage += paint < 0 ? 0 : paint > 31 ? 31 : paint;
        }
        u8* q = px + (y * w + x) * 4;
        q[0] = 255; q[1] = 178 - 72 * y / h; q[2] = 44;
        q[3] = coverage * 255 / (31 * step * step);
    }
    *out = (GameTex){px, w, h};
}

static void gc_load_icons(void)
{
    static int done;
    if (done) return;
    done = 1;
    GameTex sign;
    if (gc_load_miror()) {
        if (log_on()) colo_log("game corner: Miror B. from disc (%d and %d)\n", gc_miror.w, gc_miror_small.w);
    } else if (colo_snagem_sign(&sign)) {
        gc_emblem(&gc_snagem, &sign, 2);
        gc_emblem(&gc_snagem_small, &sign, 6);
        free(sign.px);
        if (log_on()) colo_log("game corner: Snagem emblem %dx%d\n", gc_snagem.w, gc_snagem.h);
    }
    static const struct { int icon; u16 national; } M[] = {
        {ICON_PIKACHU, 25}, {ICON_PSYDUCK, 54}, {ICON_MAGNEMITE, 81}, {ICON_SHELLDER, 90},
    };
    const gptr table = rd32(SPECIES_TABLE);
    for (size_t i = 0; i < sizeof M / sizeof *M; i++) {
        const u16 sp = gc_species_of(M[i].national);
        const u32 pic = sp && table ? rd32(table + sp * SPECIES_SIZE + SP_FACE + 4) : 0;
        const GameTex* t = pic ? colo_game_tex(COLO_XD ? "/poke_dance.fsys" : "/poke_body.fsys", pic) : NULL;
        if (t && t->w > 0) { gc_mon_tex[M[i].icon] = t; gc_mon_frames[M[i].icon] = t->h >= t->w * 3 ? 3 : 1; gc_crop(M[i].icon); }
        if (log_on()) colo_log("game corner: reel picture for #%u: species %u, entry 0x%08X, %dx%d\n", M[i].national, sp, pic, t ? t->w : 0, t ? t->h : 0);
    }
}

static void gc_cherries(Canvas* c, float cx, float cy, float s)
{
    const Rgba stem = {58, 140, 44, 255}, leaf = {84, 178, 64, 255}, red = {214, 24, 40, 255}, dark = {120, 8, 20, 255};
    gc_line(c, cx - s * 0.20f, cy + s * 0.10f, cx + s * 0.06f, cy - s * 0.36f, s * 0.05f, stem);
    gc_line(c, cx + s * 0.22f, cy + s * 0.14f, cx + s * 0.06f, cy - s * 0.36f, s * 0.05f, stem);
    gc_disc(c, cx + s * 0.14f, cy - s * 0.34f, s * 0.09f, leaf);
    gc_disc(c, cx + s * 0.24f, cy - s * 0.30f, s * 0.07f, leaf);
    for (int k = 0; k < 2; k++) {
        const float x = cx + (k ? s * 0.22f : -s * 0.20f), y = cy + (k ? s * 0.22f : s * 0.18f);
        gc_disc(c, x, y, s * 0.19f, dark);
        gc_disc(c, x - s * 0.01f, y - s * 0.01f, s * 0.17f, red);
        gc_disc(c, x - s * 0.06f, y - s * 0.07f, s * 0.05f, gc_alpha(GC_WHITE, 0.85f));
    }
}

static void gc_draw_icon(Canvas* c, int icon, float cx, float cy, float s, float clock)
{
    switch (icon) {
    case ICON_7:
        gc_outlined(c, cx + s * 0.02f, cy + s * 0.33f, s * 0.95f, GC_RED, (Rgba){90, 0, 8, 255}, s * 0.05f, 1, "7");
        text(c, cx - s * 0.03f, cy + s * 0.29f, s * 0.95f, gc_alpha((Rgba){255, 150, 140, 255}, 0.25f), 1, "7");
        break;
    case ICON_MIROR: {
        if (gc_miror.px) {
            const GameTex* head = s < 48 ? &gc_miror_small : &gc_miror;
            gc_tex(c, head, 0, 0, head->w, head->h, cx - s * 0.5f, cy - s * 0.5f, s, s, 1);
            break;
        }
        const GameTex* t = s < 48 && gc_snagem_small.px ? &gc_snagem_small : &gc_snagem;
        const float w = s * 0.53f, h = s * 0.42f, b = s * 0.035f;
        round_rect(c, cx-w, cy-h, cx+w, cy+h, s * 0.11f, (Rgba){50, 29, 21, 255}, NULL);
        round_rect(c, cx-w+b, cy-h+b, cx+w-b, cy+h-b, s * 0.09f, (Rgba){255, 198, 98, 255}, &(Rgba){161, 87, 37, 255});
        round_rect(c, cx-w+2*b, cy-h+2*b, cx+w-2*b, cy+h-2*b, s * 0.07f, (Rgba){50, 38, 44, 255}, &(Rgba){23, 16, 24, 255});
        if (t->px)
            gc_tex(c, t, 0, 0, t->w, t->h, cx - s * 0.42f, cy - s * 0.31f, s * 0.84f, s * 0.62f, 1);
        else
            text(c, cx, cy + s * 0.21f, s * 0.60f, GC_GOLD, 1, "S");
        break;
    }
    case ICON_CHERRIES:
        gc_cherries(c, cx, cy, s);
        break;
    default: {
        const GameTex* t = gc_mon_tex[icon];
        if (t) {
            const int fw = t->w, frames = gc_mon_frames[icon];
            const int f = frames == 3 ? (int)(clock * 4) % 4 : 0, fr = f == 3 ? 1 : f;
            const int* b = gc_mon_box[icon];
            const float d = s * 0.92f;
            gc_tex(c, t, b[0], fr * fw + b[1], b[2], b[3], cx - d * 0.5f, cy - d * 0.5f, d, d, 1.0f);
        } else {
            static const char* const N[ICON_COUNT] = {"", "", "PIKA", "PSY", "", "MAG", "SHEL"};
            static const Rgba K[ICON_COUNT] = {{0}, {0}, {250, 210, 40, 255}, {250, 190, 60, 255}, {0}, {150, 160, 180, 255}, {150, 110, 190, 255}};
            gc_disc(c, cx, cy, s * 0.36f, K[icon]);
            text(c, cx, cy + s * 0.08f, s * 0.22f, GC_BLACK, 1, N[icon]);
        }
    }
    }
}

/* ---- the slot machine ---- */

#define GC_REEL_W 168.0f
#define GC_ROW_H 96.0f
#define GC_REEL_GAP 14.0f

typedef struct { float w, h, rx, ry, rw, rh, lamp_x, led_y; } SlotLayout;

static SlotLayout gc_slot_layout(float u)
{
    SlotLayout L;
    L.w = 960 * u; L.h = 660 * u;
    L.rw = (3 * GC_REEL_W + 2 * GC_REEL_GAP) * u; L.rh = 3 * GC_ROW_H * u;
    L.rx = (L.w - L.rw) / 2; L.ry = 112 * u;
    /* the lamps sit one reel's step outside the outer reels, so each line runs straight from its lamp through the
       icons' centres to the other side's lamp, and the five lamps on a side are evenly spaced (the diagonals' lamps
       are one row beyond the top and bottom rows) */
    L.lamp_x = L.rx - (GC_REEL_W / 2 + GC_REEL_GAP) * u;
    L.led_y = L.ry + L.rh + 96 * u;
    return L;
}

static void gc_slot_base(Canvas* c, float u, const SlotLayout* L)
{
    const Rgba body_top = {96, 18, 24, 250}, body_bot = {40, 6, 12, 250}, trim = {214, 168, 70, 255}, trim_dark = {120, 82, 22, 255};
    round_rect(c, 0, 0, L->w, L->h, 26 * u, trim_dark, NULL);
    round_rect(c, 3 * u, 3 * u, L->w - 3 * u, L->h - 3 * u, 23 * u, trim, &(Rgba){168, 120, 40, 255});
    round_rect(c, 9 * u, 9 * u, L->w - 9 * u, L->h - 9 * u, 18 * u, body_top, &body_bot);
    /* the marquee */
    round_rect(c, 150 * u, 20 * u, L->w - 150 * u, 84 * u, 16 * u, (Rgba){20, 8, 10, 255}, NULL);
    round_rect(c, 154 * u, 24 * u, L->w - 154 * u, 80 * u, 13 * u, (Rgba){70, 20, 30, 255}, &(Rgba){30, 6, 12, 255});
    gc_outlined(c, L->w / 2, 68 * u, 40 * u, GC_GOLD, (Rgba){90, 40, 0, 255}, 2.2f * u, 1, "SLOTS");
    /* the reel window's frame */
    round_rect(c, L->rx - 14 * u, L->ry - 14 * u, L->rx + L->rw + 14 * u, L->ry + L->rh + 14 * u, 16 * u, trim_dark, NULL);
    round_rect(c, L->rx - 11 * u, L->ry - 11 * u, L->rx + L->rw + 11 * u, L->ry + L->rh + 11 * u, 14 * u, trim, &(Rgba){150, 100, 30, 255});
    round_rect(c, L->rx - 5 * u, L->ry - 5 * u, L->rx + L->rw + 5 * u, L->ry + L->rh + 5 * u, 9 * u, (Rgba){16, 10, 10, 255}, NULL);
    /* the lamps' sockets */
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 5; i++)
            gc_disc(c, side ? L->w - L->lamp_x : L->lamp_x, L->ry + (i - 0.5f) * GC_ROW_H * u, 19 * u, (Rgba){24, 8, 10, 255});
    /* the counters' panel */
    const float py0 = L->ry + L->rh + 74 * u;
    round_rect(c, 40 * u, py0, L->w - 40 * u, py0 + 74 * u, 14 * u, (Rgba){18, 8, 10, 255}, NULL);
    text(c, 70 * u, py0 + 26 * u, 13 * u, GC_GOLD, 0, "CREDIT");
    text(c, L->w - 70 * u, py0 + 26 * u, 13 * u, GC_GOLD, 2, "PAYOUT");
    text(c, L->w / 2, py0 + 26 * u, 13 * u, GC_GOLD, 1, "BET");
}

static void gc_led(Canvas* c, float x, float y, float u, int value, int digits, int align_right)
{
    const float cw = 24 * u, ch = 36 * u, w = digits * cw + 10 * u;
    const float x0 = align_right ? x - w : x;
    round_rect(c, x0, y, x0 + w, y + ch + 8 * u, 6 * u, (Rgba){10, 2, 2, 255}, NULL);
    char d[16];
    snprintf(d, sizeof d, "%*d", digits, value);
    for (int i = 0; i < digits; i++) {
        const char s[2] = {d[i] == ' ' ? '8' : d[i], 0};
        text(c, x0 + 5 * u + (i + 0.5f) * cw, y + ch - 1 * u, 31 * u, d[i] == ' ' ? GC_LED_OFF : GC_LED, 1, s);
    }
}

static int gc_lit_bet;   /* the bet the lines show (kept through the payout) */

static void gc_slot_reel(Canvas* rc, int reel, float u, float clock)
{
    const float w = GC_REEL_W * u, rowh = GC_ROW_H * u;
    round_rect(rc, 0, 0, w, rc->h, 0, (Rgba){252, 250, 244, 255}, &(Rgba){232, 226, 214, 255});
    const float off = S.reelSubpixel[reel] / 3.0f;
    for (int k = -1; k <= 3; k++) {
        int p = S.reelPositions[reel] + 1 + k;
        while (p < 0) p += REEL_LENGTH;
        while (p >= REEL_LENGTH) p -= REEL_LENGTH;
        const float cy = (k + off + 0.5f) * rowh;
        gc_draw_icon(rc, sReelIcons[reel][p], w / 2, cy, rowh * 0.84f, clock);
    }
    /* the curve's shading, top and bottom */
    for (int y = 0; y < rc->h; y++) {
        const float t = (y + 0.5f) / rc->h, e = fabsf(t - 0.5f) * 2;
        const float a = e > 0.55f ? (e - 0.55f) / 0.45f * 0.55f : 0;
        if (a <= 0) continue;
        for (int x = 0; x < rc->w; x++) blend(rc, x, y, (Rgba){20, 10, 10, 255}, a);
    }
}

static void gc_slot_lines(Canvas* c, float u, const SlotLayout* L, int bet, int flash)
{
    /* each line joins its two lamps: the left lamp's row and the right lamp's row, counted from the window's top in
       rows (the corner lamps are half a row outside it) */
    static const float ENDS[NUM_MATCH_LINES][2] = {{-0.5f, 3.5f}, {0.5f, 0.5f}, {1.5f, 1.5f}, {2.5f, 2.5f}, {3.5f, -0.5f}};
    const float rowh = GC_ROW_H * u, lx = L->lamp_x, rx = L->w - L->lamp_x, lamp_r = 15 * u;
    const float frame_l = L->rx - 13 * u, frame_r = L->rx + L->rw + 13 * u;
    const int showing_win = phase_ == SP_WIN || phase_ == SP_WIN_DONE;
    int lamp_lit[2][5] = {{0}}, lamp_win[2][5] = {{0}};
    for (int pass = 0; pass < 2; pass++)          /* the dark and lit stubs first, the winning lines over them */
        for (int i = 0; i < NUM_MATCH_LINES; i++) {
            const int lit = bet >= sRowAttributes[i][ROWATTR_MINBET], win = showing_win && S.winFlags[i];
            const float ya = L->ry + ENDS[i][0] * rowh, yb = L->ry + ENDS[i][1] * rowh;
            const float dx = rx - lx, dy = yb - ya, len = sqrtf(dx * dx + dy * dy), ux = dx / len, uy = dy / len;
            const int la = (int)(ENDS[i][0] + 0.5f), lb = (int)(ENDS[i][1] + 0.5f);
            if (pass == 0) {
                /* the short printed stubs between each lamp and the window's frame, lit when the bet plays the line */
                const Rgba col = lit ? GC_GOLD : (Rgba){84, 30, 30, 255};
                const float th = 3.5f * u, ta = (frame_l - lx) / ux, tb = (rx - frame_r) / ux;
                gc_line(c, lx + ux * lamp_r, ya + uy * lamp_r, lx + ux * ta, ya + uy * ta, th, col);
                gc_line(c, rx - ux * tb, yb - uy * tb, rx - ux * lamp_r, yb - uy * lamp_r, th, col);
                if (lit) { lamp_lit[0][la] = 1; lamp_lit[1][lb] = 1; }
                if (win) { lamp_win[0][la] = 1; lamp_win[1][lb] = 1; }
            } else if (win) {
                /* a winning line lights across the reels, lamp to lamp, and flashes */
                const float x0 = lx + ux * lamp_r, y0 = ya + uy * lamp_r, x1 = rx - ux * lamp_r, y1 = yb - uy * lamp_r;
                gc_line(c, x0, y0, x1, y1, 13 * u, gc_alpha(GC_GOLD, flash ? 0.45f : 0.25f));
                gc_line(c, x0, y0, x1, y1, 5 * u, flash ? GC_WHITE : GC_GOLD);
            }
        }
    /* the lamps: 3 at the diagonals' ends, 2 by the top and bottom rows, 1 by the middle row */
    static const int LAMP_BET[5] = {3, 2, 1, 2, 3};
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 5; i++) {
            const float cx = side ? rx : lx, cy = L->ry + (i - 0.5f) * rowh;
            const int lit = lamp_lit[side][i], hot = lamp_win[side][i] && flash;
            if (lit) gc_disc(c, cx, cy, 21 * u, gc_alpha(GC_GOLD, 0.22f));
            gc_disc(c, cx, cy, lamp_r, hot ? GC_WHITE : lit ? GC_GOLD : (Rgba){84, 44, 24, 255});
            char s[2] = {(char)('0' + LAMP_BET[i]), 0};
            text(c, cx, cy + 6 * u, 17 * u, lit ? (Rgba){80, 30, 0, 255} : (Rgba){140, 96, 56, 255}, 1, s);
        }
}

static const char* gc_slot_message(void)
{
    switch (phase_) {
    case SP_BET: case SP_BET_WAIT:
        return S.bet ? "Press A to spin the reels, or bet more." : "Bet with \xE2\x86\x93 (1 COIN) or R (3 COINS).";
    case SP_START: case SP_SPIN: case SP_STOP_WAIT: return "Press A to stop the reels!";
    case SP_LOSE: return "Darn...";
    case SP_WIN: case SP_WIN_DONE: return msg_ ? msg_ : "";
    default: return msg_ ? msg_ : "";
    }
}

/* The field menus differ between games. Match the Bag's warm transparent
 * panels and cyan cursor in Colosseum, and XD's black insets and red cursor. */
#if COLO_XD
static const Rgba GC_FRAME = {108,108,108,255}, GC_INSIDE = {24,24,24,255}, GC_FOOT = {24,24,24,255};
static const Rgba GC_FOCUS = {209,28,39,255}, GC_TRACK = {116,116,116,255};
#else
static const Rgba GC_FRAME = {202,203,202,255}, GC_INSIDE = {26,21,17,222}, GC_FOOT = {53,45,36,221};
static const Rgba GC_FOCUS = {0,196,244,255}, GC_TRACK = {2,170,205,255};
#endif

static void gc_window(Canvas* c, float u, float x, float y, float w, float h, int dialogue)
{
    const float rim = 10 * u, r = 16 * u;
    round_rect(c, x, y, x+w, y+h, r, (Rgba){0,0,0,200}, NULL);
    round_rect(c, x+2*u, y+2*u, x+w-2*u, y+h-2*u, r-2*u, GC_FRAME, NULL);
    const float left = x+rim, right = x+w-rim, top = y+rim, bottom = y+h-rim;
    /* Cut out the inner surface so the field remains visible through it. */
    for (int j = (int)top; j < (int)bottom; j++)
        memset(c->px + (j * c->w + (int)left) * 4, 0, ((int)right - (int)left) * 4);
    const int striped = dialogue && !COLO_XD;
    round_rect(c, left, top, right, bottom, 0, striped ? (Rgba){42,67,78,247} : GC_INSIDE,
               striped ? &(Rgba){28,48,56,248} : &GC_FOOT);
    if (striped) {
        for (float j = top; j < bottom; j += 5*u)
            rect(c, left, j, right, j+u, (Rgba){6,17,24,74});
        for (int i = 0; i < 2; i++) {
            const float cx = i ? right-44*u : left+44*u, cy = i ? top+42*u : bottom-42*u;
            const Rgba ink = {6,15,23,92};
            gc_ring(c, cx, cy, 31*u, 12*u, ink);
            gc_ring(c, cx, cy, 13*u, 6*u, ink);
            for (int k = -1; k <= 1; k += 2)
                gc_line(c, cx+16*k*u, cy-7*k*u, cx+35*k*u, cy-15*k*u, 6*u, ink);
        }
    }
}

static void gc_caption(Canvas* c, float u, float x, float y, float w, const char* title)
{
    round_rect(c, x, y, x+w, y+51*u, 25*u, GC_FRAME, NULL);
    round_rect(c, x+15*u, y+6*u, x+w-15*u, y+45*u, 20*u, GC_INSIDE, &GC_FOOT);
    text(c, x+w/2, y+34*u, 24*u, GC_WHITE, 1, title);
}

static void gc_cursor(Canvas* c, float u, float x, float y, float w)
{
    round_rect(c, x, y-21*u, x+w, y+21*u, 21*u, GC_TRACK, NULL);
    round_rect(c, x+2*u, y-19*u, x+w-2*u, y+19*u, 19*u, GC_INSIDE, &GC_FOOT);
    const float cx = x+21*u;
    gc_disc(c, cx, y, 21*u, GC_FOCUS);
    if (COLO_XD) {
        arrow(c, cx+2*u, y, 24*u, 1, GC_BLACK);
    } else {
        gc_disc(c, cx, y, 17*u, GC_INSIDE);
        rect(c, cx-18*u, y-2*u, cx+18*u, y+2*u, GC_FOCUS);
        gc_disc(c, cx, y, 9*u, GC_FOCUS);
        gc_disc(c, cx, y, 5*u, GC_INSIDE);
    }
}

static void gc_yes_no(Canvas* c, float u, float cx, float y, int yes)
{
    for (int i = 0; i < 2; i++) {
        const float x = cx + (i ? 10 : -130)*u;
        if (yes == !i) gc_cursor(c, u, x, y+21*u, 120*u);
        text(c, x+70*u, y+29*u, 23*u, GC_WHITE, 1, i ? "NO" : "YES");
    }
}

/* Shared field dialogue. Keep the question and the choice on screen together. */
static void gc_dialogue(Canvas* c, float u, int ask, int advance)
{
    gc_window(c, u, 0, 469*u, 940*u, 159*u, 1);
    char lines[3][160];
    const int n = wrap(msg_ ? msg_ : "", 27*u, 832*u, lines, 3);
    for (int i = 0; i < n; i++)
        text(c, 49*u, (521+36*i)*u, 27*u, GC_WHITE, 0, lines[i]);
    if (ask) gc_yes_no(c, u, 734*u, 565*u, yes_sel_);
    else if (advance) arrow(c, 882*u, (586+3*sinf(VIGetRetraceCount()*0.13f))*u, 21*u, 2, COLO_XD ? GC_WHITE : GC_FOCUS);
}

static void gc_paytable(Canvas* c, float u, const SlotLayout* L, float clock)
{
    const float x0 = L->rx - 30 * u, y0 = L->ry - 30 * u, x1 = L->rx + L->rw + 30 * u, y1 = L->ry + L->rh + 30 * u;
    gc_window(c, u, x0, y0, x1-x0, y1-y0, 0);
    text(c, (x0 + x1) / 2, y0 + 36 * u, 22 * u, GC_TITLE, 1, "PAYOUTS (for each line)");
    static const struct { int a, b, c; const char* pay; } R[] = {
        {ICON_7, ICON_7, ICON_7, "300"}, {ICON_MIROR, ICON_MIROR, ICON_MIROR, "100"},
        {ICON_PIKACHU, ICON_PIKACHU, ICON_PIKACHU, "15"}, {ICON_PSYDUCK, ICON_PSYDUCK, ICON_PSYDUCK, "15"},
        {ICON_MAGNEMITE, ICON_MAGNEMITE, ICON_MAGNEMITE, "8"}, {ICON_SHELLDER, ICON_SHELLDER, ICON_SHELLDER, "8"},
        {ICON_CHERRIES, ICON_CHERRIES, -1, "6"}, {ICON_CHERRIES, -1, -1, "2"},
    };
    const float s = 34 * u, colw = (x1 - x0 - 40 * u) / 2;
    for (int i = 0; i < 8; i++) {
        const float bx = x0 + 30 * u + (i / 4) * colw, cy = y0 + 76 * u + (i % 4) * 52 * u;
        const int ic[3] = {R[i].a, R[i].b, R[i].c};
        for (int k = 0; k < 3; k++) {
            round_rect(c, bx + k * (s + 6 * u), cy - s / 2 - 2 * u, bx + k * (s + 6 * u) + s, cy + s / 2 + 2 * u, 5 * u, (Rgba){240, 236, 226, 255}, NULL);
            if (ic[k] >= 0) gc_draw_icon(c, ic[k], bx + k * (s + 6 * u) + s / 2, cy, s * 0.9f, clock);
            else text(c, bx + k * (s + 6 * u) + s / 2, cy + 7 * u, 18 * u, (Rgba){150, 150, 150, 255}, 1, "-");
        }
        gc_outlined(c, bx + 3 * (s + 6 * u) + 20 * u, cy + 8 * u, 22 * u, GC_GOLD, (Rgba){60, 30, 0, 255}, 1.2f * u, 0, R[i].pay);
    }
    char l[2][160];
    const int n = wrap("1 COIN plays the middle line, 2 COINS the top and bottom lines too, 3 COINS the diagonals too. Cherries count from the left reel.",
                       14.5f * u, x1 - x0 - 50 * u, l, 2);
    for (int i = 0; i < n; i++) text(c, (x0 + x1) / 2, y1 - 40 * u + i * 20 * u, 14.5f * u, GC_HINT, 1, l[i]);
}

static const Canvas* gc_draw_slots(int pw, int ph)
{
    static Canvas c, base, reel;
    static int base_w, base_h;
    float u = ph / 720.0f;
    SlotLayout L = gc_slot_layout(u);
    if (L.w > pw * 0.97f) { u *= pw * 0.97f / L.w; L = gc_slot_layout(u); }
    const int w = (int)ceilf(L.w), h = (int)ceilf(L.h);
    gc_load_icons();
    if (base_w != w || base_h != h || !base.px) {
        if (!gc_canvas(&base, w, h)) return NULL;
        gc_slot_base(&base, u, &L);
        base_w = w; base_h = h;
    }
    if (!gc_canvas(&c, w, h)) return NULL;
    memcpy(c.px, base.px, (size_t)w * h * 4);
    const float clock = VIGetRetraceCount() / 60.0f;

    /* the marquee's lights */
    for (int i = 0; i < 18; i++) {
        const float x = 166 * u + i * (L.w - 332 * u) / 17;
        const int on = ((int)(clock * 6) + i) % 3 == 0 || phase_ == SP_WIN;
        gc_disc(&c, x, 30 * u, 3.2f * u, on ? GC_GOLD : (Rgba){110, 60, 30, 255});
        gc_disc(&c, x, 74 * u, 3.2f * u, on ? GC_GOLD : (Rgba){110, 60, 30, 255});
    }
    char no[24];
    snprintf(no, sizeof no, "No. %d", machine_ + 1);
    text(&c, L.w - 172 * u, 58 * u, 14 * u, gc_alpha(GC_GOLD, 0.8f), 2, no);

    /* the reels */
    const int rw = (int)ceilf(GC_REEL_W * u), rh = (int)ceilf(L.rh);
    for (int r = 0; r < NUM_REELS; r++) {
        if (!gc_canvas(&reel, rw, rh)) return NULL;
        gc_slot_reel(&reel, r, u, clock);
        gc_over(&c, &reel, (int)lroundf(L.rx + r * (GC_REEL_W + GC_REEL_GAP) * u), (int)lroundf(L.ry));
    }
    if (S.bet) gc_lit_bet = S.bet;
    else if (phase_ == SP_BET && phase_t_ == 0) gc_lit_bet = 0;
    gc_slot_lines(&c, u, &L, gc_lit_bet, (phase_t_ / 8) & 1);

    /* the stop buttons */
    for (int r = 0; r < NUM_REELS; r++) {
        const float cx = L.rx + (r + 0.5f) * GC_REEL_W * u + r * GC_REEL_GAP * u, cy = L.ry + L.rh + 40 * u;
        const int spinning = S.reelIsSpinning[r], current = (phase_ == SP_SPIN) && S.currentReel == r;
        gc_disc(&c, cx, cy + 3 * u, 21 * u, (Rgba){30, 4, 6, 255});
        gc_disc(&c, cx, cy + (spinning ? 0 : 2 * u), 19 * u, current ? (Rgba){255, 70, 60, 255} : spinning ? (Rgba){200, 40, 40, 255} : (Rgba){110, 24, 24, 255});
        if (current) gc_ring(&c, cx, cy, 25 * u + 2 * u * sinf(clock * 10), 3 * u, gc_alpha(GC_GOLD, 0.9f));
        text(&c, cx, cy + 6 * u + (spinning ? 0 : 2 * u), 14 * u, GC_WHITE, 1, "STOP");
    }

    /* the counters */
    const float py0 = L.ry + L.rh + 74 * u;
    gc_led(&c, 140 * u, py0 + 12 * u, u, get_coins(), 4, 0);
    gc_led(&c, L.w - 140 * u, py0 + 12 * u, u, (phase_ == SP_WIN || phase_ == SP_WIN_DONE) ? S.payout : 0, 4, 1);
    for (int i = 0; i < 3; i++) {
        const float cx = L.w / 2 + (i - 1) * 34 * u, cy = py0 + 50 * u;
        const int on = i < gc_lit_bet;
        gc_disc(&c, cx, cy, 13 * u, on ? GC_GOLD_DARK : (Rgba){50, 30, 20, 255});
        gc_disc(&c, cx, cy, 11 * u, on ? GC_GOLD : (Rgba){70, 44, 28, 255});
    }

    /* the message, and what the buttons do */
    const char* m = gc_slot_message();
    if (m && *m) gc_outlined(&c, L.w / 2, L.h - 58 * u, 19 * u, phase_ == SP_WIN || phase_ == SP_WIN_DONE ? GC_GOLD : GC_TITLE, (Rgba){20, 4, 6, 255}, 1.4f * u, 1, m);
    const char* r_label = "R";
    const float hw = gc_hint_width(u, gc_down_label(), "Bet 1") + gc_hint_width(u, r_label, "Bet 3") + gc_hint_width(u, "A", "Spin / Stop")
                   + gc_hint_width(u, gc_right_label(), "Payouts") + gc_hint_width(u, "B", "Quit") - 20 * u;
    float x = (L.w - hw) / 2;
    const float fb = L.h - 22 * u;
    x = gc_hint(&c, x, fb, u, gc_down_label(), GC_BADGE_K, "Bet 1");
    x = gc_hint(&c, x, fb, u, r_label, GC_BADGE_K, "Bet 3");
    x = gc_hint(&c, x, fb, u, "A", GC_BADGE_A, "Spin / Stop");
    x = gc_hint(&c, x, fb, u, gc_right_label(), GC_BADGE_K, "Payouts");
    gc_hint(&c, x, fb, u, "B", GC_BADGE_B, "Quit");

    if (phase_ == SP_HELP) gc_paytable(&c, u, &L, clock);
    if (phase_ == SP_QUIT_ASK || phase_ == SP_NO_COINS) {
        const float bx0 = L.w / 2 - 230 * u, bx1 = L.w / 2 + 230 * u, by0 = L.ry + 60 * u, by1 = by0 + (phase_ == SP_QUIT_ASK ? 150 : 120) * u;
        gc_window(&c, u, bx0, by0, bx1-bx0, by1-by0, 1);
        if (phase_ == SP_QUIT_ASK) {
            text(&c, L.w / 2, by0 + 46 * u, 21 * u, GC_TITLE, 1, "Quit playing?");
            gc_yes_no(&c, u, L.w / 2, by0 + 76 * u, yes_sel_);
        } else {
            char l[2][160];
            const int n = wrap(msg_ ? msg_ : "", 18 * u, bx1 - bx0 - 40 * u, l, 2);
            for (int i = 0; i < n; i++) text(&c, L.w / 2, by0 + 46 * u + i * 26 * u, 18 * u, GC_TITLE, 1, l[i]);
        }
    }
    return &c;
}

/* ---- the capsule machine ---- */

static const Rgba GC_CAPS[4] = {{226, 50, 46, 255}, {50, 110, 226, 255}, {60, 180, 80, 255}, {240, 200, 40, 255}};

static void gc_half_disc(Canvas* c, float cx, float cy, float r, int top, Rgba col)
{
    for (int y = (int)floorf(cy - r - 1); y <= (int)ceilf(cy + r + 1); y++)
        for (int x = (int)floorf(cx - r - 1); x <= (int)ceilf(cx + r + 1); x++) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy);
            if (top ? dy > 0.5f : dy < -0.5f) continue;
            blend(c, x, y, col, clamp01(r - d + 0.5f));
        }
}

/* a capsule: the bottom half white, the top half coloured, the top lifted by `open` (0 shut, 1 open) */
static void gc_capsule_ball(Canvas* c, float cx, float cy, float r, Rgba top, float open)
{
    const Rgba rim = {30, 30, 40, 255};
    const float lift = open * r * 1.4f;
    gc_half_disc(c, cx, cy, r + 1.5f, 0, rim);
    gc_half_disc(c, cx, cy, r, 0, (Rgba){246, 246, 250, 255});
    gc_half_disc(c, cx, cy - lift, r + 1.5f, 1, rim);
    gc_half_disc(c, cx, cy - lift, r, 1, top);
    gc_disc(c, cx - r * 0.35f, cy - lift - r * 0.45f, r * 0.18f, gc_alpha(GC_WHITE, 0.7f));
}

static void gc_capsule_machine(Canvas* c, float u, float cx, float top, float clock, float turn, float drop)
{
    const float dr = 92 * u, dcy = top + dr + 8 * u;
    /* the stand */
    round_rect(c, cx - 96 * u, dcy + dr * 0.6f, cx + 96 * u, dcy + dr * 0.6f + 150 * u, 14 * u, (Rgba){232, 236, 244, 255}, &(Rgba){176, 184, 200, 255});
    rect(c, cx - 96 * u, dcy + dr * 0.6f + 136 * u, cx + 96 * u, dcy + dr * 0.6f + 150 * u, (Rgba){40, 110, 210, 255});
    /* the dome and its capsules */
    gc_disc(c, cx, dcy, dr + 4 * u, (Rgba){120, 150, 190, 255});
    gc_disc(c, cx, dcy, dr, (Rgba){210, 230, 250, 120});
    for (int i = 0; i < 16; i++) {
        const float a = i * 2.39996f, rr = sqrtf((i + 0.5f) / 16.0f) * (dr - 22 * u);
        const float jig = turn > 0 && turn < 1 ? sinf(clock * 30 + i) * 3 * u : 0;
        const float x = cx + cosf(a) * rr + jig, y = dcy + 18 * u + sinf(a) * rr * 0.7f;
        gc_capsule_ball(c, x, y, 15 * u, GC_CAPS[i % 4], 0);
    }
    gc_disc(c, cx - dr * 0.45f, dcy - dr * 0.45f, dr * 0.16f, gc_alpha(GC_WHITE, 0.45f));
    /* the coin slot, the handle and the chute */
    const float hy = dcy + dr * 0.6f + 52 * u;
    rect(c, cx - 50 * u, hy - 30 * u, cx - 40 * u, hy - 6 * u, (Rgba){40, 40, 50, 255});
    gc_disc(c, cx + 36 * u, hy - 18 * u, 24 * u, (Rgba){200, 36, 40, 255});
    const float ang = turn * 6.2831853f;
    gc_line(c, cx + 36 * u - cosf(ang) * 20 * u, hy - 18 * u - sinf(ang) * 20 * u, cx + 36 * u + cosf(ang) * 20 * u, hy - 18 * u + sinf(ang) * 20 * u, 8 * u, (Rgba){250, 250, 250, 255});
    round_rect(c, cx - 34 * u, hy + 28 * u, cx + 34 * u, hy + 72 * u, 10 * u, (Rgba){30, 34, 44, 255}, NULL);
    if (drop > 0) gc_capsule_ball(c, cx, hy + 28 * u + fminf(drop, 1.0f) * 26 * u, 15 * u, GC_CAPS[capsule_prize_->tm->move & 3], 0);
}

static const Canvas* gc_draw_capsule(int pw, int ph)
{
    static Canvas c;
    const float u = fminf(ph/720.0f, pw/990.0f);
    if (!gc_canvas(&c, (int)ceilf(940*u), (int)ceilf(628*u))) return NULL;
    const float clock = VIGetRetraceCount() / 60.0f;
    const float turn = phase_ == CP_TURN ? fminf(phase_t_ / 45.0f, 1.0f) : 0;
    const float drop = phase_ == CP_TURN ? (phase_t_ - 45) / 25.0f : 0;
    const float x = (COLO_XD ? 0 : 510)*u, wallet = (COLO_XD ? 605 : 0)*u;
    gc_window(&c, u, wallet, 0, 335*u, 78*u, 0);
    text(&c, wallet+29*u, 48*u, 23*u, GC_WHITE, 0, capsule_coins_ ? "COINS" : "MONEY");
    text(&c, wallet+304*u, 48*u, 24*u, GC_GOLD, 2, capsule_coins_ ? num_text(get_coins()) : money_text(get_money()));
    gc_caption(&c, u, x, 0, 430*u, "CAPSULE MACHINE");
    gc_window(&c, u, x, 59*u, 430*u, 392*u, 0);
    const float bx = x+215*u;
    if (phase_ == CP_OPEN || phase_ == CP_RESULT) {
        const float open = phase_ == CP_OPEN ? fminf(phase_t_ / 30.0f, 1.0f) : 1.0f;
        const float by = 280*u;
        gc_capsule_ball(&c, bx, by, 72*u, GC_CAPS[capsule_prize_->tm->move & 3], open);
        if (open > 0) {
            const float cy = by-50*open*u, r = 43*open*u;
            gc_disc(&c, bx, cy, r, GC_GOLD);
            gc_ring(&c, bx, cy, r*0.87f, r*0.09f, GC_WHITE);
            gc_disc(&c, bx, cy, r*0.32f, GC_GOLD_DARK);
            gc_disc(&c, bx, cy, r*0.2f, GC_INSIDE);
        }
        if (open >= 1)
            for (int i = 0; i < 8; i++) {
                const float a = i * 0.785f + clock * 2, r = (133 + 8*sinf(clock*6+i))*u;
                const float px = bx + cosf(a)*r, py = by-47*u + sinf(a)*r;
                gc_line(&c, px-6*u, py, px+6*u, py, 3*u, GC_GOLD);
                gc_line(&c, px, py-8*u, px, py+8*u, 3*u, GC_WHITE);
            }
        if (phase_ == CP_RESULT) {
            const char* name = prize_name(capsule_prize_);
            const float size = 26*u * fminf(1, 378*u / fmaxf(1, text_width(name, 26*u)));
            text(&c, bx, 414*u, size, GC_GOLD, 1, name);
        }
    } else {
        gc_capsule_machine(&c, u, bx, 99*u, clock, turn, drop);
    }
    gc_dialogue(&c, u, phase_ == CP_ASK, phase_ == CP_MSG || phase_ == CP_RESULT);
    return &c;
}

/* ---- the counter ---- */

static void gc_row_label(int m, int i, char* label, size_t n, char* price, size_t pn)
{
    label[0] = price[0] = 0;
    const int rows = menu_rows(m);
    if (i == rows - 1) { snprintf(label, n, m == CT_MAIN ? "CANCEL" : "BACK"); return; }
    if (m == CT_MAIN) {
        if (COLO_XD && i == PLAY_BINGO) {
            snprintf(label, n, "Play Battle Bingo");
        } else if (i < BUY_COUPONS) {
            const u16 lot = COIN_LOTS[i - FIRST_COIN_LOT];
            snprintf(label, n, "%u COINS", lot);
            snprintf(price, pn, "%s", money_text(lot * COIN_PRICE));
        } else snprintf(label, n, "%s", i == BUY_COUPONS ? "TRADE FOR POKé COUPONS" : i == BUY_BALLS ? "EXCHANGE FOR BALLS" : "EXCHANGE FOR PRIZES");
    } else if (m == CT_COUPONS) {
        snprintf(label, n, "%s POKé COUPONS", num_text(COUPON_LOTS[i]));
        snprintf(price, pn, "%s COINS", num_text(COUPON_LOTS[i]));
    } else {
        const Prize* p = m == CT_BALLS ? &BALLS[i] : &prizes[i];
        snprintf(label, n, "%s", prize_name(p));
        snprintf(price, pn, "%s COINS", num_text(p->coins));
    }
}

static const Canvas* gc_draw_counter(int pw, int ph)
{
    static Canvas c;
    const float u = fminf(ph/720.0f, pw/990.0f);
    if (!gc_canvas(&c, (int)ceilf(940*u), (int)ceilf(628*u))) return NULL;
    const int m = menu_, rows = menu_rows(m), visible = m == CT_MAIN || rows < 7 ? rows : 7;
    const int pitch = visible == 8 ? 43 : 48;
    const float x = (COLO_XD ? 0 : 366)*u, stats = (COLO_XD ? 605 : 0)*u;
    gc_window(&c, u, stats, 0, 335*u, 156*u, 0);
    const char* labels[] = {"MONEY", "COINS", "COUPONS"};
    const char* values[] = {money_text(get_money()), num_text(get_coins()), num_text(get_coupons())};
    for (int i = 0; i < 3; i++) {
        text(&c, stats+27*u, (49+39*i)*u, 22*u, GC_WHITE, 0, labels[i]);
        text(&c, stats+308*u, (49+39*i)*u, 23*u, i == 1 ? GC_GOLD : GC_WHITE, 2, values[i]);
    }
    gc_caption(&c, u, x, 0, 574*u, m == CT_BALLS ? "POKé BALL EXCHANGE" : m == CT_PRIZES ? "PRIZE EXCHANGE" : m == CT_COUPONS ? "POKé COUPONS" : "GAME CORNER");
    gc_window(&c, u, x, 59*u, 574*u, (54+pitch*visible)*u, 0);
    if (cursor_ < top_) top_ = cursor_;
    if (cursor_ >= top_ + visible) top_ = cursor_ - visible + 1;
    for (int k = 0; k < visible; k++) {
        const int i = top_ + k;
        if (i >= rows) break;
        const float y = (110+pitch*k)*u;
        if (i == cursor_) gc_cursor(&c, u, x+13*u, y, 548*u);
        char label[96], price[40];
        gc_row_label(m, i, label, sizeof label, price, sizeof price);
        const float maxw = (price[0] ? 319 : 470)*u;
        const float size = 23*u * fminf(1, maxw / fmaxf(1, text_width(label, 23*u)));
        text(&c, x+61*u, y+8*u, size, GC_WHITE, 0, label);
        text(&c, x+538*u, y+8*u, 22*u, GC_GOLD, 2, price);
    }
    if (top_ > 0) arrow(&c, x+287*u, 76*u, 17*u, -2, GC_WHITE);
    if (top_ + visible < rows) arrow(&c, x+287*u, (96+pitch*visible)*u, 17*u, 2, GC_WHITE);
    if (phase_ == CT_QUANTITY) {
        const Prize* p = &BALLS[cursor_];
        char amount[32];
        snprintf(amount, sizeof amount, "x %02d", quantity_);
        gc_window(&c, u, stats, 172*u, 335*u, 120*u, 0);
        text(&c, stats+27*u, 219*u, 22*u, GC_WHITE, 0, prize_name(p));
        text(&c, stats+308*u, 219*u, 23*u, GC_WHITE, 2, amount);
        text(&c, stats+27*u, 260*u, 22*u, GC_WHITE, 0, "COINS");
        text(&c, stats+308*u, 260*u, 23*u, GC_GOLD, 2, num_text(quantity_ * p->coins));
    }
    gc_dialogue(&c, u, phase_ == CT_CONFIRM, phase_ == CT_MSG);
    return &c;
}

/* ---- the prompt by a machine ---- */

static const Canvas* gc_draw_prompt(int pw, int ph, int kind)
{
    static Canvas c;
    (void)pw;
    const float u = ph / 720.0f;
    const char* what = kind == K_SLOTS ? "Play the slots" : kind == K_CAPSULE ? "TM capsule" : "Game Corner counter";
    char coins[48] = "";
    if (kind == K_CAPSULE) snprintf(coins, sizeof coins, "%s", capsule_cost(current_floor() == CASINO_FLOOR));
    else snprintf(coins, sizeof coins, "COINS %s", num_text((u32)get_coins()));
    const float w = 24 * u + 30 * u + text_width(what, 17 * u) + (coins[0] ? text_width(coins, 14 * u) + 22 * u : 0) + 18 * u, h = 44 * u;
    if (!gc_canvas(&c, (int)ceilf(w), (int)ceilf(h))) return NULL;
    round_rect(&c, 0, 0, w, h, h / 2, GC_FRAME, NULL);
    round_rect(&c, 4*u, 4*u, w-4*u, h-4*u, h/2-4*u, GC_INSIDE, &GC_FOOT);
    const float x = 12 * u + gc_badge(&c, 12 * u, h / 2 + 7 * u, u, "A", GC_BADGE_A) + 8 * u;
    text(&c, x, h / 2 + 6 * u, 17 * u, GC_TITLE, 0, what);
    if (coins[0]) text(&c, w - 16 * u, h / 2 + 5 * u, 14 * u, GC_GOLD, 2, coins);
    return &c;
}

/* ---- COLO_GAMECORNER_DUMP_UI: each screen and phase once, as .ppm over a dark backdrop ---- */

static void gc_dump(const Canvas* c, int screen, int phase)
{
    static u32 seen[8];
    static int count;
    const char* dir = getenv("COLO_GAMECORNER_DUMP_UI");
    if (!dir || !*dir || !c || !c->px || count > 80) return;
    const int key = screen * 16 + phase + (screen == SCR_COUNTER ? menu_ * 4 : 0);
    if (key < 0 || key >= 256 || (seen[key / 32] & (1u << (key % 32)))) return;
    seen[key / 32] |= 1u << (key % 32);
    char path[512];
    snprintf(path, sizeof path, "%s/gc-%d-%02d.ppm", dir, screen, phase + (screen == SCR_COUNTER ? menu_ * 4 : 0));
    FILE* f = fopen(path, "wb");
    if (!f) return;
    count++;
    fprintf(f, "P6\n%d %d\n255\n", c->w, c->h);
    for (int i = 0; i < c->w * c->h; i++) {
        const u8* p = c->px + (size_t)i * 4;
        const int a = p[3];
        const u8 rgb[3] = {(u8)((p[0] * a + 40 * (255 - a)) / 255), (u8)((p[1] * a + 44 * (255 - a)) / 255), (u8)((p[2] * a + 52 * (255 - a)) / 255)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    colo_log("game corner: dumped %s (%dx%d)\n", path, c->w, c->h);
}

#endif
