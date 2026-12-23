/* The move window's category tag: under rules with the physical/special split (Platinum's, host/mechanics.c), a
 * battle's move window shows whether the move under the cursor is PHYSICAL, SPECIAL or STATUS, in a tag like its
 * MOVE TYPE one, on the frame above the PP and MOVE TYPE panel. Colosseum's own rules (a move's type decides) show
 * none, so the tag also says the rules are on.
 *
 * The panel is item 0xC3 of the move window (0x4C), drawn by menuFightDrawType, wrapped: the game draws the cursor
 * move's type picture there (the cursor's move, as menuFightDrawWaza marks it: the window's free work +2), and the
 * tag goes over its right end, as wide as its word needs. Not when the game draws no type there (its checks of the
 * Pokemon: pokemonGetStatus 0x7F, 0x164 or 0x165).
 *
 * The tag is a pill of the port's own: a texture made here (low memory, GStextureLoad, as host/quickmoves.c's button
 * pictures), its rounded ends and stretched middle drawn as three quads, and the word in the battle text's font
 * (GSmsgPrintColor, the port's text, host/gen4.c), so HD text draws it sharp as it does the rest.
 *
 * COLO_MOVE_CATEGORY=0 hides it. COLO_MOVE_CATEGORY_LOG=1 logs the move and category when they change.
 *
 * XD (COLO_XD): the move window is 0x39 (0x90 in a link battle), its panel's draw is menuFightDrawType too, the moves'
 * rows and the window's Pokemon are where Colosseum's are (work +4, 12 bytes each; +0x40), the cursor is the window's
 * +0x9E, the pill's three parts are drawn through winSpriteDrawTexture (host/xd/menutex.c) and the word with
 * GSmsgPrint2. XD draws no type for its Shadow moves (355 to 373) but they still get a tag: the category XD gives them
 * (colo_move_category_shown: a Shadow move with power is physical or special as XD's own table has it,
 * waza_GetZokuseiKindData; one without, Shadow Hold or Shadow Mist, is a status move). Move 374 (0x176, the slot of a
 * move a Shadow Pokemon has not remembered yet) has none.
 *
 * XD's Quick Battle (VS MODE) has no such window: its moves are all on one panel, each with its type, picked with the
 * C-stick, and R with the C-stick shows one move's details (window 0x114, 0x115 for the second player: the move, its
 * PP and type, power, accuracy and what it does, drawn by menuFightDrawSecretWazaDoc, wrapped; its type picture is
 * item 0x252, 0x268). There the tag sits on the window's top edge above the type picture, right-aligned with it, as a
 * tab: the row below it has the accuracy up to the picture's left.
 *
 * XD's summary (its moves page) shows the tag too, for the move under the cursor, left of its description's box:
 * colo_xd_summary_category. There the word has the category's symbol before it, a shape drawn here. Colosseum's shows
 * every move's symbol in its row, before its PP: colo_summary_category. */
#include "colo.h"
#include "mechanics.h"
#if COLO_XD   /* (host/xd/menutex.c: where XD's GX can name a texture) */
extern gptr colo_xd_texture_alloc(u32 size);
#define TEX_ALLOC colo_xd_texture_alloc
#else
#define TEX_ALLOC colo_low_alloc
#endif
#include <stdlib.h>
#include <string.h>

#if COLO_XD
enum { MOVE_MENU = 0x39, MOVE_MENU2 = 0x90, PILL_PICTURES = 0x100 };
#else
enum { MOVE_MENU = 0x4C };
#endif
enum { TEX_W = 128, TEX_H = 64, TEX_HEAD = 0x80, TEX_SIZE = TEX_HEAD + TEX_W * TEX_H * 4 };
/* the tag in the window's units, from the type picture's place: its height, the word's room each side, how far
 * above the picture it sits */
#if COLO_XD
enum { TAG_H = 24, TAG_PAD = 10, TAG_RISE = 58 };   /* (XD's panel is taller: on its frame, above the PP row) */
#else
enum { TAG_H = 24, TAG_PAD = 10, TAG_RISE = 50 };
#endif
#define VTX_TEXTURE 0x80314F98u   /* lbl_80314F98: position, colour and texture (winSpriteDrawTexture's) */

extern gptr windowGetAllocPtr(gptr window);
extern gptr fightOutPokemonGetPokemonPtr(gptr out);
extern u32 pokemonGetStatus(gptr pokemon, s32 a, s32 what, s32 b);
extern u32 menuSubCalcColor(gptr window, gptr sprite);
extern gptr GStextureLoad(gptr data);
extern s32 GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key);
extern u32 GSmsgGetRect(u32 key);
extern void gfxSetFlags(s32 flags);
extern void gfxClearFlags(s32 flags);
extern void gfxLoadTexture(s32 slot, gptr texture);
extern void gfxSetPrimitive(s32 primitive);
extern void gfxSetVtxDesc(gptr desc);
extern void gfxBegin(s32 count);
extern void gfxVtxPos2s16(s32 x, s32 y);
extern void gfxVtxColor4u8(s32 slot, u32 r, u32 g, u32 b, u32 a);
extern void gfxVtxTexCoord(s32 slot, f32 u, f32 v);
extern void gfxEnd(void);
extern u32 colo_move_category_shown(u32 move);
extern u32 colo_gen4_category_message(u32 category);

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_MOVE_CATEGORY"); on = !(e && !strcmp(e, "0")); }
    return on;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the pill of category c (1 physical, 2 special, 3 status): a stadium filling the texture, its colour lighter at the
 * top with a gloss across its upper half and a dark rim, as the type pictures have; in GX's tiled RGBA8 */
enum { PILL_MEGA = 4, PILL_MEGA_ON = 5, PILL_Z = 6, PILL_Z_ON = 7 };   /* (the Mega Evolution and Z-Move switches', off and on: below) */
static gptr pill_texture(u32 c)
{
    static const u8 colors[7][3] = { {222, 82, 44}, {68, 110, 206}, {150, 150, 150}, {92, 74, 120}, {214, 72, 196}, {112, 96, 52}, {226, 168, 36} };
    static gptr made[7];
    if (c < 1 || c > 7) return 0;
    if (made[c - 1]) return made[c - 1];
    gptr t = TEX_ALLOC(TEX_SIZE);
    if (!t) return 0;
    memset(G(t), 0, TEX_HEAD);
    wr16(t, TEX_W); wr16(t + 2, TEX_H); wr8(t + 4, 32); wr8(t + 5, 1); wr8(t + 6, 1);
    wr32(t + 8, 0x45); wr32(t + 0x18, 2); wr32(t + 0x1C, 2);
    wr32(t + 0x28, TEX_HEAD); wr32(t + 0x4C, TEX_W * TEX_H * 4);
    const u8* base = colors[c - 1];
    const float r = TEX_H / 2.0f, rim = 4.5f;
    u8* out = (u8*)G(t + TEX_HEAD);
    for (int y = 0; y < TEX_H; y++)
        for (int x = 0; x < TEX_W; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float cx = clampf(px, r, TEX_W - r), dx = px - cx, dy = py - r;
            float d = r - __builtin_sqrtf(dx * dx + dy * dy);   /* inside the edge, in texels */
            float alpha = clampf(d, 0, 1);
            float v = py / TEX_H;
            float shade = 1.18f - 0.38f * v;                     /* lighter at the top */
            float gloss = v < 0.5f && d > rim + 2 ? 0.30f * (1 - v / 0.5f) * clampf((d - rim - 2) / 3, 0, 1) : 0;
            float inner = clampf(d - rim, 0, 1);                 /* 0 on the rim, 1 inside */
            u8 rgba[4];
            for (int k = 0; k < 3; k++) {
                float body = clampf(base[k] * shade + 255 * gloss, 0, 255), dark = base[k] * 0.28f;
                rgba[k] = (u8)(dark + (body - dark) * inner);
            }
            rgba[3] = (u8)(255 * alpha);
            /* 4x4 blocks in rows; a block's 16 AR pairs, then its 16 GB pairs */
            u32 block = ((u32)(y / 4) * (TEX_W / 4) + (u32)(x / 4)) * 64, i = (u32)(y % 4) * 4 + (u32)(x % 4);
            out[block + i * 2] = rgba[3]; out[block + i * 2 + 1] = rgba[0];
            out[block + 32 + i * 2] = rgba[1]; out[block + 32 + i * 2 + 1] = rgba[2];
        }
    return made[c - 1] = GStextureLoad(t);
}

#if !COLO_XD
static void quad(s32 x0, s32 y0, s32 x1, s32 y1, f32 u0, f32 u1, u32 alpha)
{
    const s32 x[4] = {x0, x0, x1, x1}, y[4] = {y1, y0, y0, y1};
    const f32 u[4] = {u0, u0, u1, u1}, v[4] = {1, 0, 0, 1};
    gfxBegin(4);
    for (int i = 0; i < 4; i++) {
        gfxVtxPos2s16(x[i], y[i]);
        gfxVtxColor4u8(0, 255, 255, 255, alpha);
        gfxVtxTexCoord(0, u[i], v[i]);
    }
    gfxEnd();
}

/* the pill from x to x + w at y: its ends a half circle each, the middle the texture's middle stretched */
static void draw_pill(gptr tex, s32 x, s32 y, s32 w, s32 h, u32 alpha)
{
    s32 end = h / 2;
    gfxSetFlags(3);
    gfxClearFlags(4);
    gfxLoadTexture(0, tex);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_TEXTURE);
    quad(x, y, x + end, y + h, 0, 0.25f, alpha);
    quad(x + end, y, x + w - end, y + h, 0.25f, 0.75f, alpha);
    quad(x + w - end, y, x + w, y + h, 0.75f, 1, alpha);
}
#endif

/* ---- the Mega Evolution switch (host/gen6_mega.inc, its key host/quickmoves.c): for a Pokemon that can Mega Evolve
 * this turn, a pill on the panel's frame at its left, as the category tag is at its right: R's button as the
 * controller in use shows it, and MEGA EVOLUTION, lit (pink) while it's on, dim while it's off. ---- */
extern int colo_gen6_mega_possible(gptr out);
extern int colo_gen6_mega_armed(gptr out, int on);
extern u32 colo_gen6_mega_message(int on);
extern int colo_gen6_z_possible(gptr out);
extern int colo_gen6_z_armed(gptr out, int on);
extern u32 colo_gen6_z_message(int on);
/* the switch the window's Pokemon has: 1 Mega Evolution, 2 a Z-Move, 0 none */
static int special_of(gptr out) { return !out ? 0 : colo_gen6_mega_possible(out) ? 1 : colo_gen6_z_possible(out) ? 2 : 0; }
extern int colo_menu_button(gptr window, gptr sprite, int glyph, s32 x, s32 y, s32 size, u32 alpha);
extern int colo_menu_button_shown(int glyph);
enum { MEGA_BUTTON = 6 /* R */, MEGA_ICON = 18, MEGA_GAP = 4 };
static int panel_on(void);
static void draw_mega_at(gptr window, gptr sprite, gptr out, s32 left, s32 top, int at_left);
static int draw_button(gptr window, gptr sprite, gptr out);
static void draw_mega(gptr window, gptr sprite, gptr out, u32 move)
{
    if (!special_of(out)) return;
    if (draw_button(window, sprite, out)) return;   /* (the tab, when the effect file has the symbol: below) */
    /* its right end before the category tag's left (as the tag works its width out), else the panel's right */
    s32 right = (s16)rd16(sprite + 0x54);
    u32 tag = enabled() && move ? colo_gen4_category_message(colo_move_category_shown(move)) : 0;
    if (tag && !panel_on()) { s32 tw = (s16)(GSmsgGetRect(tag) >> 16) + 2 * TAG_PAD; right -= (tw < 2 * TAG_H ? 2 * TAG_H : tw) + MEGA_GAP; }
    draw_mega_at(window, sprite, out, right, 2 - TAG_RISE, 0);
}
/* XD's Quick Battle panel (host/quickmoves.c): the switch with its left end at x, its top at y, in the item's units */
void colo_mega_pill_at(gptr window, gptr sprite, gptr out, s32 x, s32 y)
{
    if (special_of(out)) draw_mega_at(window, sprite, out, x, y, 1);
}
/* the pill: its right end at `left` (at_left: its left end), its top at `top` */
static void draw_mega_at(gptr window, gptr sprite, gptr out, s32 left, s32 top, int at_left)
{
    int z = special_of(out) == 2;
    int on = z ? colo_gen6_z_armed(out, -1) : colo_gen6_mega_armed(out, -1), button = colo_menu_button_shown(MEGA_BUTTON);
    u32 key = (z ? colo_gen6_z_message : colo_gen6_mega_message)(on | (button ? 0 : 2));   /* (no picture: "R: " in its words) */
    u32 c = z ? (on ? PILL_Z_ON : PILL_Z) : (on ? PILL_MEGA_ON : PILL_MEGA);
    s32 icon = button ? MEGA_ICON + MEGA_GAP : 0;
    gptr tex = key ? pill_texture(c) : 0;
    if (!tex) return;
    u32 rect = GSmsgGetRect(key);
    s32 w = (s16)(rect >> 16) + 2 * TAG_PAD + icon, y = top;
    s32 x = at_left ? left : left - w;
#if COLO_XD
    extern void colo_xd_menu_texture(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th);
    extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
    extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
    s32 end = TAG_H / 2;
    u32 n = PILL_PICTURES + c;
    colo_xd_menu_texture(window, sprite, n, tex, x, y, end, TAG_H, 0, TEX_W / 4, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + end, y, w - 2 * end, TAG_H, TEX_W / 4, TEX_W / 2, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + w - end, y, end, TAG_H, TEX_W * 3 / 4, TEX_W / 4, TEX_H);
    if (button) colo_menu_button(window, sprite, MEGA_BUTTON, x + TAG_PAD / 2, y + (TAG_H - MEGA_ICON) / 2, MEGA_ICON, 255);
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), x + (button ? TAG_PAD / 2 : TAG_PAD) + icon, y + (TAG_H - (s16)rect) / 2, menuSubCalcColor(window, sprite), key);
#else
    u32 alpha = rd8(window + 0x8B);
    draw_pill(tex, x, y, w, TAG_H, alpha);
    if (button) colo_menu_button(window, sprite, MEGA_BUTTON, x + TAG_PAD / 2, y + (TAG_H - MEGA_ICON) / 2, MEGA_ICON, alpha);
    GSmsgPrintColor(x + (button ? TAG_PAD / 2 : TAG_PAD) + icon, y + (TAG_H - (s16)rect) / 2, (s32)menuSubCalcColor(window, sprite), key);
#endif
}


/* ---- the Mega Evolution switch as a tab of the move window's own: for a Pokemon that can Mega Evolve (or use a
 * Z-Move) this turn, a tab beside the Pokemon's name tab, on the window's top edge, as the window draws its tabs (in
 * Colosseum the name tab's grey-green with its light rim; in XD a pill of its own after the name bar, as its bars
 * are), with the 3DS's Mega Evolution symbol (or the Z-Power emblem) and MEGA EVOLUTION (Z-MOVE) in the window's words.
 * Up from the top row of moves puts the window's own cursor on it (host/quickmoves.c; the cursor's sprites are moved
 * there, and in XD the tab is ringed as XD rings the move under its cursor), A switches it. Switched on it takes the
 * 3DS button's surface, its pearly rainbow (the Z-Power button's gold), in a glow of the colour, its words dark.
 *
 * The symbol, the emblem and the surfaces are the launcher's, from the player's 3DS ROM (the Mega Evolution effect
 * file, version 4: scripts/3ds2pkx/megafx.py UI_PICTURES); the tab's shape is drawn here, a texture of the game's own
 * per look, its ends kept and its middle stretched to the words. Without the file the switch is the tag above. ---- */
extern gptr colo_gen6_ui_picture(u32 i);
extern gptr colo_gen6_ui_file(void);
extern int colo_special_button_focus(gptr window);
extern u32 colo_retrace_count(void);
#if COLO_XD
enum { W_ITEMS = 0x24, W_CURSOR_SPRITES = 0x28 };   /* the window's item and cursor sprites (their places +0x50, the screen's) */
enum { NAME_LEFT = 0x10A, NAME_MID = 0x109, NAME_RIGHT = 0x108 };   /* the name bar's three pieces */
#else
enum { W_ITEMS = 0x1C, W_CURSOR_SPRITES = 0x20 };
enum { NAME_LEFT = 0xB9, NAME_MID = 0xBA, NAME_RIGHT = 0xBB, BODY_TOP = 0xBC };   /* the name tab's, the body's first */
#endif
enum { UI_MEGA_SYMBOL, UI_Z_SYMBOL, UI_PEARL, UI_GOLD, UI_COUNT, UI_PICTURES_N = 0x180 };
enum { LOOK_PLAIN, LOOK_CURSOR, LOOK_PEARL, LOOK_GOLD, LOOK_GLOW, LOOKS };
enum { TAB_W = 64, TAB_H = 32, TAB_SIZE = TEX_HEAD + TAB_W * TAB_H * 4, GLOW_PAD = 8 };
#if COLO_XD
enum { TAB_PAD = 9, TAB_SYMBOL = 22, TAB_GAP = 3, TAB_ARROW = 19, TAB_SPACE = 6, TAB_HEIGHT = 26 };
#else
enum { TAB_PAD = 8, TAB_SYMBOL = 30, TAB_GAP = 3, TAB_ARROW = 22, TAB_SPACE = 4, TAB_DROP = 3 };
#endif
static gptr make_texture(u32 w, u32 h, const u8* rgba)   /* rows top to bottom -> a GStextureHandle, GX RGBA8 */
{
    gptr t = TEX_ALLOC(TEX_HEAD + w * h * 4);
    if (!t) return 0;
    memset(G(t), 0, TEX_HEAD);
    wr16(t, (u16)w); wr16(t + 2, (u16)h); wr8(t + 4, 32); wr8(t + 5, 1); wr8(t + 6, 1);
    wr32(t + 8, 0x45); wr32(t + 0x18, 2); wr32(t + 0x1C, 2);
    wr32(t + 0x28, TEX_HEAD); wr32(t + 0x4C, w * h * 4);
    u8* out = (u8*)G(t + TEX_HEAD);
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            const u8* c = rgba + (y * w + x) * 4;
            u32 block = ((y / 4) * (w / 4) + x / 4) * 64, i = (y % 4) * 4 + x % 4;
            out[block + i * 2] = c[3]; out[block + i * 2 + 1] = c[0];
            out[block + 32 + i * 2] = c[1]; out[block + 32 + i * 2 + 1] = c[2];
        }
    return GStextureLoad(t);
}
/* picture i of the file, a texture (made once) */
static gptr ui_texture(u32 i)
{
    static gptr made[UI_COUNT];
    gptr rec = i < UI_COUNT ? colo_gen6_ui_picture(i) : 0;
    if (!rec) return 0;
    if (!made[i]) {
        const u32 w = rd16(rec), h = rd16(rec + 2), bytes = w * h * 4;
        gptr t = TEX_ALLOC(TEX_HEAD + bytes);
        if (!t) return 0;
        memset(G(t), 0, TEX_HEAD);
        wr16(t, (u16)w); wr16(t + 2, (u16)h); wr8(t + 4, 32); wr8(t + 5, 1); wr8(t + 6, 1);
        wr32(t + 8, 0x45); wr32(t + 0x18, 2); wr32(t + 0x1C, 2);
        wr32(t + 0x28, TEX_HEAD); wr32(t + 0x4C, bytes);
        memcpy(G(t + TEX_HEAD), G(colo_gen6_ui_file() + rd32(rec + 12)), bytes);   /* (GX's tiled RGBA8 already) */
        made[i] = GStextureLoad(t);
    }
    return made[i];
}
/* the file's surface picture i's texel (x, y) of its rows top to bottom, from its GX tiles */
static void surface_texel(u32 i, u32 x, u32 y, u8* rgb)
{
    gptr rec = colo_gen6_ui_picture(i);
    const u32 w = rec ? rd16(rec) : 0, h = rec ? rd16(rec + 2) : 0;
    if (!w || !h) { rgb[0] = rgb[1] = rgb[2] = 200; return; }
    x %= w; y %= h;
    const u8* d = (const u8*)G(colo_gen6_ui_file() + rd32(rec + 12));
    u32 block = ((y / 4) * (w / 4) + x / 4) * 64, k = (y % 4) * 4 + x % 4;
    rgb[0] = d[block + k * 2 + 1]; rgb[1] = d[block + 32 + k * 2]; rgb[2] = d[block + 32 + k * 2 + 1];
}
/* the tab's look `look`: a rounded box filling TAB_W x TAB_H (Colosseum's tab corners; XD's pill ends), or, for
 * LOOK_GLOW, a soft white halo for a box GLOW_PAD inside it */
static gptr tab_texture(int look)
{
    static gptr made[LOOKS];
    if (look < 0 || look >= LOOKS) return 0;
    if (made[look]) return made[look];
    static u8 px[TAB_W * TAB_H * 4];
#if COLO_XD
    const float radius = look == LOOK_GLOW ? (TAB_H - 2 * GLOW_PAD) / 2.0f : TAB_H / 2.0f, rim = 2.2f;
    const u8 fill[4] = {24, 24, 26, 176}, edge[4] = {150, 150, 150, 255};
#else
    const float radius = look == LOOK_GLOW ? 5.0f : 6.0f, rim = 2.2f;
    const u8 fill[4] = {78, 92, 88, 205}, edge[4] = {205, 214, 210, 255};
#endif
    const float pad = look == LOOK_GLOW ? GLOW_PAD : 0.5f;
    for (int y = 0; y < TAB_H; y++)
        for (int x = 0; x < TAB_W; x++) {
            /* distance inside the rounded box (negative outside) */
            float px_ = x + 0.5f, py = y + 0.5f;
            float cx = clampf(px_, pad + radius, TAB_W - pad - radius), cy = clampf(py, pad + radius, TAB_H - pad - radius);
            float dx = px_ - cx, dy = py - cy;
            float d = radius - __builtin_sqrtf(dx * dx + dy * dy);
            u8* o = px + (y * TAB_W + x) * 4;
            if (look == LOOK_GLOW) {
                float a = d >= 0 ? 1.0f : clampf(1.0f + d / GLOW_PAD, 0, 1);
                o[0] = o[1] = o[2] = 255; o[3] = (u8)(255 * a * a);
                continue;
            }
            float alpha = clampf(d + 0.5f, 0, 1), inner = clampf(d - rim, 0, 1);
            u8 body[4], line[4];
            if (look == LOOK_PEARL || look == LOOK_GOLD) {
                /* the surface (its middle stretched as the tab's is) and a white rim */
                surface_texel(look == LOOK_PEARL ? UI_PEARL : UI_GOLD, (u32)x * 2, (u32)y, body);
                body[3] = 255;
                line[0] = line[1] = line[2] = line[3] = 255;
            } else {
                memcpy(body, fill, 4);
                memcpy(line, edge, 4);
                if (look == LOOK_CURSOR) line[0] = line[1] = line[2] = 255;
            }
            /* the light line across its top, inside the rim, as the game's tabs have */
            float shine = (look == LOOK_PLAIN || look == LOOK_CURSOR) && py > rim + 1 && py < rim + 2.2f && d > rim ? 0.27f : 0.0f;
            for (int k = 0; k < 3; k++) {
                float b = body[k] + (255 - body[k]) * shine;
                o[k] = (u8)(line[k] + (b - line[k]) * inner);
            }
            o[3] = (u8)((line[3] + (body[3] + (255 - body[3]) * shine - line[3]) * inner) * alpha);
        }
    return made[look] = make_texture(TAB_W, TAB_H, px);
}
/* part u..u+uw of texture tex (tw x th texels) at x, y, w x h, in colour rgb and alpha a */
static void tex_quad(gptr window, gptr sprite, u32 n, gptr tex, u32 tw, u32 th, s32 x, s32 y, s32 w, s32 h, u32 u, u32 uw, u32 rgb, u32 a)
{
#if COLO_XD
    extern void colo_xd_menu_texture_rgba(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th, u32 rgba);
    colo_xd_menu_texture_rgba(window, sprite, UI_PICTURES_N + n, tex, x, y, w, h, (s32)u, (s32)uw, (s32)th, rgb << 8 | (a & 0xFF));
#else
    (void)window; (void)sprite; (void)n; (void)th;
    const s32 xs[4] = {x, x, x + w, x + w}, ys[4] = {y + h, y, y, y + h};
    const f32 u0 = (f32)u / (f32)tw, u1 = (f32)(u + uw) / (f32)tw;
    const f32 us[4] = {u0, u0, u1, u1}, vs[4] = {1, 0, 0, 1};
    gfxSetFlags(3);
    gfxClearFlags(4);
    gfxLoadTexture(0, tex);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_TEXTURE);
    gfxBegin(4);
    for (int i = 0; i < 4; i++) {
        gfxVtxPos2s16(xs[i], ys[i]);
        gfxVtxColor4u8(0, rgb >> 16 & 0xFF, rgb >> 8 & 0xFF, rgb & 0xFF, a);
        gfxVtxTexCoord(0, us[i], vs[i]);
    }
    gfxEnd();
#endif
}
/* a tab texture (its ends kept, its middle stretched) at x, y, w x h */
static void tab_draw(gptr window, gptr sprite, int look, s32 x, s32 y, s32 w, s32 h, u32 rgb, u32 a)
{
    gptr tex = tab_texture(look);
    if (!tex) return;
    s32 end = h * (TAB_W / 4) / TAB_H;   /* (an end as wide as it is in the texture, to the tab's height) */
    if (2 * end > w) end = w / 2;
    const u32 n = 0x10 + (u32)look;
    tex_quad(window, sprite, n, tex, TAB_W, TAB_H, x, y, end, h, 0, TAB_W / 4, rgb, a);
    tex_quad(window, sprite, n, tex, TAB_W, TAB_H, x + end, y, w - 2 * end, h, TAB_W / 4, TAB_W / 2, rgb, a);
    tex_quad(window, sprite, n, tex, TAB_W, TAB_H, x + w - end, y, end, h, TAB_W * 3 / 4, TAB_W / 4, rgb, a);
}
static gptr item_sprite(gptr window, u32 id)
{
    for (gptr p = rd32(window + W_ITEMS); p; p = rd32(p)) if (rd16(p + 6) == id) return p;
    return 0;
}
/* where the tab is, in the screen's units: its left, top, width and height; 0 when the window's pieces aren't there */
static int tab_place(gptr window, u32 key, s32* x, s32* y, s32* w, s32* h)
{
    const s32 words = (s16)(GSmsgGetRect(key) >> 16);
#if COLO_XD
    gptr bar = item_sprite(window, NAME_RIGHT);   /* (drawn mirrored: its width is negative) */
    if (!bar) return 0;
    *h = TAB_HEIGHT;
    *w = TAB_PAD + TAB_ARROW + TAB_SYMBOL + TAB_GAP + words + TAB_PAD;
    *x = (s16)rd16(bar + 0x50) - (s16)rd16(bar + 0x54) + TAB_SPACE;
    *y = (s16)rd16(bar + 0x52) + ((s16)rd16(bar + 0x56) - *h) / 2;   /* (centred on the name bar) */
#else
    gptr right = item_sprite(window, NAME_RIGHT), body = item_sprite(window, BODY_TOP);
    if (!right || !body) return 0;
    *x = (s16)rd16(right + 0x50) + (s16)rd16(right + 0x54) + TAB_SPACE;
    *y = (s16)rd16(right + 0x52) + TAB_DROP;
    *h = (s16)rd16(body + 0x52) + 2 - *y;
    *w = TAB_PAD + TAB_ARROW + TAB_SYMBOL + TAB_GAP + words + TAB_PAD;
#endif
    return 1;
}
/* the window's cursor, on the tab: its own sprites (the arrow, and its moving part) drawn at the tab's left, x and the
 * middle cy, as from where the game put them on the move (which they're hidden from). A sprite's copy is drawn as the
 * window draws a sprite's picture (winSpriteDrawTexture), from the item's place: its own animation goes on. */
static void cursor_to_tab(gptr window, s32 x, s32 cy, s32 ox, s32 oy)
{
    extern void winSpriteDrawTexture(gptr window, gptr sprite);
    extern void winSpriteSetDisp(gptr sprite, u32 enable);
    static gptr copy;
    enum { SPRITE_BYTES = 0x78 };
    if (!copy && !(copy = colo_low_alloc(SPRITE_BYTES))) return;
    gptr first = rd32(window + W_CURSOR_SPRITES);
    if (!first) return;
    s32 top = 0x7FFF, bottom = -0x7FFF;
    for (gptr c = first; c; c = rd32(c)) {
        s32 cy0 = (s16)rd16(c + 0x52), ch = (s16)rd16(c + 0x56);
        if (cy0 < top) top = cy0;
        if (cy0 + ch > bottom) bottom = cy0 + ch;
    }
    const s32 left = (s16)rd16(first + 0x50) - 9;   /* (from the arrow, not its moving part: still) */
    const s32 dx = x - left, dy = cy - (top + bottom) / 2;
    for (gptr c = rd32(window + W_CURSOR_SPRITES); c; c = rd32(c)) {
        memcpy(G(copy), G(c), SPRITE_BYTES);
        wr32(copy, 0);
        wr16(copy + 0x50, (u16)((s16)rd16(c + 0x50) + dx - ox));
        wr16(copy + 0x52, (u16)((s16)rd16(c + 0x52) + dy - oy));
        winSpriteDrawTexture(window, copy);
        winSpriteSetDisp(c, 0);
    }
}
static int draw_button(gptr window, gptr sprite, gptr out)
{
    const int z = special_of(out) == 2;
    const int on = z ? colo_gen6_z_armed(out, -1) : colo_gen6_mega_armed(out, -1);
    const int focus = colo_special_button_focus(window);
    gptr symbol = ui_texture(z ? UI_Z_SYMBOL : UI_MEGA_SYMBOL);
    gptr rec = colo_gen6_ui_picture(z ? UI_Z_SYMBOL : UI_MEGA_SYMBOL);
    const u32 key = (z ? colo_gen6_z_message : colo_gen6_mega_message)(on);
    s32 x, y, w, h;
    if (!symbol || !rec || !key || !tab_place(window, key, &x, &y, &w, &h)) return 0;
    /* the item's place is the drawing's origin */
    const s32 ox = (s16)rd16(sprite + 0x50), oy = (s16)rd16(sprite + 0x52);
#if COLO_XD
    const u32 alpha = 255;   /* (the sprite's own fade applies) */
#else
    const u32 alpha = rd8(window + 0x8B);
#endif
    const u32 t = colo_retrace_count() % 60, wave = t < 30 ? t : 60 - t;   /* 0..30..0 each second */
    if (on) {
        const u32 glow = z ? 0xFFC83Cu : 0xFF60DCu;
        tab_draw(window, sprite, LOOK_GLOW, x - ox - GLOW_PAD, y - oy - GLOW_PAD, w + 2 * GLOW_PAD, h + 2 * GLOW_PAD, glow, (170 + wave * 60 / 30) * alpha / 255);
        tab_draw(window, sprite, z ? LOOK_GOLD : LOOK_PEARL, x - ox, y - oy, w, h, 0xFFFFFFu, alpha);
    } else {
        if (focus) tab_draw(window, sprite, LOOK_GLOW, x - ox - GLOW_PAD, y - oy - GLOW_PAD, w + 2 * GLOW_PAD, h + 2 * GLOW_PAD, 0xFFFFFFu, (60 + wave * 60 / 30) * alpha / 255);
        tab_draw(window, sprite, focus ? LOOK_CURSOR : LOOK_PLAIN, x - ox, y - oy, w, h, 0xFFFFFFu, alpha);
    }
    /* the cursor (when it's here) at its left, then the symbol and the words (centred when it's not) */
    s32 cx = x + TAB_PAD;
    if (focus) { cursor_to_tab(window, cx - 2, y + h / 2, ox, oy); cx += TAB_ARROW; }
    else cx += TAB_ARROW / 2;
    const s32 side = TAB_SYMBOL;
    tex_quad(window, sprite, z ? 2 : 1, symbol, rd16(rec), rd16(rec + 2), cx - ox, y + (h - side) / 2 - oy, side, side, 0, rd16(rec), 0xFFFFFFu, alpha);
    cx += side + TAB_GAP;
    const u32 rect = GSmsgGetRect(key);
    const s32 ty = y + (h - (s16)rect) / 2 - oy;
    u32 colour = menuSubCalcColor(window, sprite);
    if (on) colour = (z ? 0x5A3200u : 0x3A2860u) << 8 | (colour & 0xFF);
#if COLO_XD
    extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
    extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), cx - ox, ty, colour, key);
#else
    GSmsgPrintColor(cx - ox, ty, (s32)colour, key);
#endif
    if (getenv("COLO_MOVE_CATEGORY_LOG")) {
        static u32 last = 0xFFFFFFFFu;
        const u32 now = (u32)(z << 2 | on << 1 | focus);
        if (now != last) { last = now; colo_log("special tab: %s, %s%s, at %d, %d, %d x %d\n", z ? "Z-Move" : "Mega Evolution", on ? "on" : "off", focus ? ", the cursor on it" : "", x, y, w, h); }
    }
    return 1;
}

/* ---- the move window's panel, uncluttered: no "PP" and "MOVE TYPE" labels (Colosseum's picture of them, item 0xC0;
 * XD's two label items, 0x11B and 0x11C); the panel holds the cursor's move's category tag over its type picture, and
 * its PP (the game's own "/" and number messages) at their left, at their middle, the three centred in it. The game's own PP item (0xC2, its menuFightDrawPP; XD draws its PP
 * in 0x11B) isn't drawn: colo_move_panel_skip, from the windows' sprite draw (host/widescreen.c, host/xd/menulayer.c).
 * COLO_MOVE_PANEL=0 keeps the game's own panel (and the tag on the window's frame). ---- */
#if COLO_XD
enum { PANEL_LABELS = 0x11C, PANEL_PP = 0x11B, PANEL_TYPE = 0x11E,
       MSG_SLASH = 0x42C4, MSG_NUMBER = 0x4351, VALUE_NUMBER = 0x5F, MSG_DASHES = 0x3AF5, MSG_UNKNOWN = 0x3AD1 };
#else
enum { PANEL_LABELS = 0xC0, PANEL_PP = 0xC2, PANEL_TYPE = 0xC3,
       MSG_SLASH = 0x197, MSG_NUMBER = 0xD2, VALUE_NUMBER = 0x34, MSG_DASHES = 0x2BE1, MSG_UNKNOWN = 0x2B6D };
#endif
#if COLO_XD
enum { TYPE_EDGE = 1 };
#else
enum { TYPE_EDGE = 3 };
#endif
enum { PANEL_TAG_GAP = 2, PANEL_PP_GAP = 12, TAG_MIN_PAD = 6, TAG_SIDE = 7 };
static int panel_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_MOVE_PANEL"); on = !(e && !strcmp(e, "0")); }
    return on;
}
static int move_window(gptr window)
{
    if (!window) return 0;
    const u32 id = rd32(window + 4);
    return id == MOVE_MENU
#if COLO_XD
        || id == MOVE_MENU2
#endif
        ;
}
int colo_move_panel_on(void) { return panel_on(); }
int colo_move_panel_skip(gptr window, gptr sprite)
{
    if (!panel_on() || !sprite || !move_window(window)) return 0;
    const u32 item = rd16(sprite + 6);
    return item == PANEL_LABELS || item == PANEL_PP;
}
extern void msgctrlSetValue(s32 key, u32 value);
#if COLO_XD
extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
#endif
/* text key ending at `right`, its top at y; where it starts */
static s32 pp_part(gptr window, gptr sprite, s32 right, s32 y, u32 key, u32 colour)
{
    const s32 w = (s16)(GSmsgGetRect(key) >> 16);
#if COLO_XD
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), right - w, y, colour, key);
#else
    (void)window; (void)sprite;
    GSmsgPrintColor(right - w, y, (s32)colour, key);
#endif
    return right - w;
}
/* the PP of the move in row `row` (the window's work: the move's name, ..., type, PP max at +0xA, PP at +0xB), its
 * right end at `right`, its middle at `mid` (as the game's own PP: a move with none shows dashes); its width when
 * `measure` (nothing drawn) */
static s32 draw_pp(gptr window, gptr sprite, gptr row, u32 move, s32 right, s32 mid, int measure)
{
#if COLO_XD
    const u32 none = move == 0 || (move >= 0x164 && move <= 0x175) ? MSG_DASHES : move == 0x176 ? MSG_UNKNOWN : 0;
#else
    const u32 none = move == 0 || move == 0x164 ? MSG_DASHES : move == 0x165 ? MSG_UNKNOWN : 0;
#endif
    const u32 number = none ? none : MSG_NUMBER, colour = menuSubCalcColor(window, sprite);
    if (!none) msgctrlSetValue(VALUE_NUMBER, rd8(row + 0xA));
    const s32 most = (s16)(GSmsgGetRect(number) >> 16), slash = (s16)(GSmsgGetRect(MSG_SLASH) >> 16);
    if (!none) msgctrlSetValue(VALUE_NUMBER, rd8(row + 0xB));
    const s32 left = (s16)(GSmsgGetRect(number) >> 16), h = (s16)GSmsgGetRect(number);
    if (measure) return most + slash + left;
    /* right to left: the most, the "/", the PP left, each as wide as the game measures it */
    const s32 y = mid - h / 2;
    if (!none) msgctrlSetValue(VALUE_NUMBER, rd8(row + 0xA));
    s32 at = pp_part(window, sprite, right, y, number, colour);
    at = pp_part(window, sprite, at, y, MSG_SLASH, colour);
    if (!none) msgctrlSetValue(VALUE_NUMBER, rd8(row + 0xB));
    pp_part(window, sprite, at, y, number, colour);
    return most + slash + left;
}
/* the category tag at x, y (from the item's place), w wide */
static void draw_tag(gptr window, gptr sprite, u32 category, u32 key, s32 x, s32 y, s32 w, s32 h)
{
    gptr tex = pill_texture(category);
    if (!tex) return;
    const u32 rect = GSmsgGetRect(key);
#if COLO_XD
    extern void colo_xd_menu_texture(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th);
    const s32 end = h / 2;
    const u32 n = PILL_PICTURES + category;   /* (host/xd/menutex.c's numbers, after quickmoves.c's) */
    colo_xd_menu_texture(window, sprite, n, tex, x, y, end, h, 0, TEX_W / 4, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + end, y, w - 2 * end, h, TEX_W / 4, TEX_W / 2, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + w - end, y, end, h, TEX_W * 3 / 4, TEX_W / 4, TEX_H);
#else
    draw_pill(tex, x, y, w, h, rd8(window + 0x8B));
#endif
    /* the word centred (narrowed in Colosseum when the tag is narrower than it) */
    const s32 words = (s16)(rect >> 16), room = w - 2 * TAG_MIN_PAD, ty = y + (h - (s16)rect) / 2;
    const u32 colour = menuSubCalcColor(window, sprite);
#if COLO_XD
    (void)room;
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), x + (w - words) / 2, ty, colour, key);
#else
    extern void GSmsgPrintRect(s32 x, s32 y, s32 w, s32 h, u32 color, u32 key);
    if (words > room) GSmsgPrintRect(x + TAG_MIN_PAD, ty, room, (s16)rect, colour, key);
    else GSmsgPrintColor(x + (w - words) / 2, ty, (s32)colour, key);
#endif
}
extern gptr menuSpriteBiosGetPtr(u32 id);
#if COLO_XD
extern u32 zokuseiBiosGetSpriteID(u32 type);
extern void windowDrawSprite(s32 x, s32 y, gptr window, u32 id, u32 flags, s32 layer);
#else
extern void windowDrawSprite(s32 x, s32 y, gptr window, u32 id, u32 flags);
#endif
/* the panel: the cursor's move's category tag over its type picture, centred in it */
static void draw_panel(gptr window, gptr sprite, gptr work, s32 cursor, u32 move)
{
    gptr left_item = item_sprite(window, PANEL_LABELS), pp_item = item_sprite(window, PANEL_PP);
#if COLO_XD
    gptr width_item = pp_item;
#else
    gptr width_item = sprite;
#endif
    if (!left_item || !pp_item || !width_item || cursor < 0 || cursor > 3 || !rd32(work + 4 + 12 * (u32)cursor)) return;
    const s32 ox = (s16)rd16(sprite + 0x50), oy = (s16)rd16(sprite + 0x52);
#if COLO_XD
    const s32 left = (s16)rd16(pp_item + 0x50) - ox, right = (s16)rd16(pp_item + 0x50) + (s16)rd16(pp_item + 0x54) - ox;
#else
    const s32 left = (s16)rd16(left_item + 0x50) - ox, right = (s16)rd16(sprite + 0x50) + (s16)rd16(sprite + 0x54) - ox;
#endif
    const s32 top = (s16)rd16(pp_item + 0x52) - oy, bottom = (s16)rd16(sprite + 0x52) + (s16)rd16(sprite + 0x56) - oy;
    /* the type's picture (none for a move without one: as the game's) */
    u32 type = rd16(work + 4 + 12 * (u32)cursor + 8);
#if COLO_XD
    type = move == 0 || (move >= 0x164 && move <= 0x176) ? 0 : zokuseiBiosGetSpriteID(type);
#else
    type = move == 0 || move == 0x164 ? 0 : move == 0x165 ? 0x5D : type;
#endif
    gptr pic = type ? menuSpriteBiosGetPtr(type) : 0;
    const s32 tw = pic ? (s16)rd16(pic + 0x0C) : 0, th = pic ? (s16)rd16(pic + 0x0E) : 0;
    /* the tag */
    const u32 category = enabled() && move && type ? colo_move_category_shown(move) : 0;
    const u32 key = category ? colo_gen4_category_message(category) : 0;
    /* as wide as the type picture under it (its pill: the picture less its clear edge); when the widest word (PHYSICAL)
     * wouldn't have room each side in that, the two a little wider, the type picture drawn stretched to match: the same
     * width for every move */
    s32 w = key ? (s16)(GSmsgGetRect(key) >> 16) + 2 * TAG_PAD : 0;
    if (key && w < 2 * TAG_H) w = 2 * TAG_H;
    s32 pw = tw;   /* (the type picture's width as drawn) */
    if (key && tw) {
        const s32 widest = (s16)(GSmsgGetRect(colo_gen4_category_message(1)) >> 16) + 2 * TAG_SIDE;
        w = tw - TYPE_EDGE;
        if (w < widest) { w = widest; pw = w + TYPE_EDGE; }
    }
#if COLO_XD
    const s32 tag_h = th ? th : TAG_H;   /* (as tall as the type picture too) */
#else
    const s32 tag_h = TAG_H;
#endif
    const s32 height = (key ? tag_h + PANEL_TAG_GAP : 0) + th;
    s32 y = top + (bottom - top - height) / 2;
    /* the PP at the left of the tag and type, at their middle; the three centred in the panel */
    gptr row = work + 4 + 12 * (u32)cursor;
    const s32 stack = w > pw ? w : pw, ppw = draw_pp(window, sprite, row, move, 0, 0, 1);
    const s32 group = ppw + PANEL_PP_GAP + stack, gx = (left + right - group) / 2;
    draw_pp(window, sprite, row, move, gx + ppw, y + height / 2, 0);
    const s32 mid = gx + ppw + PANEL_PP_GAP + stack / 2;
    if (key) { draw_tag(window, sprite, category, key, mid - w / 2, y, w, tag_h); y += tag_h + PANEL_TAG_GAP; }
#if COLO_XD
    extern void windowDrawSprite2(s32 x, s32 y, s32 w, s32 h, u32 color, gptr window, u32 id, u32 flags, s32 layer);
    if (pic) windowDrawSprite2(mid - pw / 2, y, pw, th, 0xFFFFFFFFu, window, type, 0, winSpriteGetLayerID(window, sprite));
#else
    extern void windowDrawSprite2(s32 x, s32 y, s32 w, s32 h, u32 color, gptr window, u32 id, u32 flags);
    if (pic) windowDrawSprite2(mid - pw / 2, y, pw, th, 0xFFFFFFFFu, window, type, 0);
#endif
    if (getenv("COLO_MOVE_CATEGORY_LOG")) {
        static u32 last = 0xFFFFFFFFu;
        if (last != (move << 4 | category)) { last = move << 4 | category; colo_log("move panel: move %u, category %u, type picture %#x (%d x %d), panel %d..%d, %d..%d\n", move, category, type, tw, th, left, right, top, bottom); }
    }
}

extern void __real_menuFightDrawType(gptr window, gptr sprite);
void __wrap_menuFightDrawType(gptr window, gptr sprite)
{
    if (!move_window(window) || !sprite) { __real_menuFightDrawType(window, sprite); return; }
    gptr work = windowGetAllocPtr(window);
    gptr out = work ? rd32(work + 0x40) : 0, p = out ? fightOutPokemonGetPokemonPtr(out) : 0;
#if COLO_XD
    const s32 cursor = (s16)rd16(window + 0x9E);
#else
    const s32 cursor = (s8)rd8(window + 0x95);
#endif
    const u32 move = p && cursor >= 0 && cursor <= 3 ? pokemonGetStatus(p, 0, 0x7F, cursor) & 0xFFFF : 0;
    if (panel_on() && work) draw_panel(window, sprite, work, cursor, move);
    else __real_menuFightDrawType(window, sprite);
    draw_mega(window, sprite, out, move);
    if (panel_on() || !enabled() || !work || cursor < 0 || cursor > 3 || !rd32(work + 4 + 12 * (u32)cursor)) return;
    /* the game's own panel (COLO_MOVE_PANEL=0): the tag on the window's frame above the type picture, at its right */
#if COLO_XD
    if (move == 0 || move == 0x176) return;
#else
    if (move == 0 || move == 0x164) return;
#endif
    const u32 category = colo_move_category_shown(move), key = colo_gen4_category_message(category);
    if (!key) return;
    s32 w = (s16)(GSmsgGetRect(key) >> 16) + 2 * TAG_PAD;
    if (w < 2 * TAG_H) w = 2 * TAG_H;
    draw_tag(window, sprite, category, key, (s16)rd16(sprite + 0x54) - w, 2 - TAG_RISE, w, TAG_H);
}

/* The category's symbol, white on the pill: an outlined burst for physical, a ring round a dot for special, a half-filled circle
 * for status. Shapes of the port's own, drawn here (32 x 32, each texel the share of 4 x 4 samples inside). */
enum { SYMBOL_TEX = 32, SYMBOL_PICTURES = 0x20 };   /* (tex_quad's numbers: after the tabs' 0x10..) */
static int symbol_inside(u32 c, float u, float v)   /* u, v in -1..1, v down */
{
    const float r = __builtin_sqrtf(u * u + v * v);
    if (c == 1) {   /* an outlined burst of eight spikes: its edge goes in and out between radius 1 and 0.46 as the angle
                     * turns, and the inside of a burst 0.55 its size is left out */
        float t = __builtin_atan2f(v, u) / 6.2831853f * 8.0f + 0.25f;
        t -= __builtin_floorf(t);
        const float edge = 0.46f + 0.54f * __builtin_fabsf(1.0f - 2.0f * t);
        return r < edge && r > edge * 0.55f;
    }
    if (c == 2) return (r > 0.62f && r < 0.96f) || r < 0.32f;
    if (c == 3) return r < 0.96f && (r > 0.72f || u < 0.0f);
    return 0;
}
/* category c's symbol (SYMBOL_TEX square) */
static gptr symbol_texture(u32 c)
{
    static gptr made[3];
    if (c < 1 || c > 3) return 0;
    if (made[c - 1]) return made[c - 1];
    static u8 px[SYMBOL_TEX * SYMBOL_TEX * 4];
    for (int y = 0; y < SYMBOL_TEX; y++)
        for (int x = 0; x < SYMBOL_TEX; x++) {
            int in = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    const float u = ((float)x + (sx + 0.5f) / 4.0f) / SYMBOL_TEX * 2.0f - 1.0f;
                    const float v = ((float)y + (sy + 0.5f) / 4.0f) / SYMBOL_TEX * 2.0f - 1.0f;
                    in += symbol_inside(c, u * 1.06f, v * 1.06f);   /* (a texel's room at the edge) */
                }
            u8* o = px + (y * SYMBOL_TEX + x) * 4;
            o[0] = o[1] = o[2] = 255;
            o[3] = (u8)(in * 255 / 16);
        }
    return made[c - 1] = make_texture(SYMBOL_TEX, SYMBOL_TEX, px);
}

#if COLO_XD
/* Quick Battle's move details (0x114, 0x115): the window's first parameter is the panel's id, the second points at
 * the move's slot */
enum { DETAILS = 0x114, DETAILS2 = 0x115, DETAILS_TYPE = 0x252, DETAILS2_TYPE = 0x268, DETAILS_RISE = 5 };
extern void __real_menuFightDrawSecretWazaDoc(gptr window, gptr sprite);
void __wrap_menuFightDrawSecretWazaDoc(gptr window, gptr sprite)
{
    extern u32 windowGetParam(gptr window, u32 index);
    extern gptr windowSearchID(u32 id);
    extern void colo_xd_menu_texture(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th);
    extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
    extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
    __real_menuFightDrawSecretWazaDoc(window, sprite);
    if (!enabled() || !window || !sprite) return;
    u32 id = rd32(window + 4);
    s32 item = (s16)rd16(sprite + 6);
    if (!((id == DETAILS && item == DETAILS_TYPE) || (id == DETAILS2 && item == DETAILS2_TYPE))) return;
    gptr panel = windowSearchID(windowGetParam(window, 0)), slot = windowGetParam(window, 1);
    gptr work = panel ? windowGetAllocPtr(panel) : 0;
    s32 sel = slot ? (s32)rd32(slot) : -1;
    if (!work || sel < 0 || sel > 3) return;
    gptr pokemon = fightOutPokemonGetPokemonPtr(rd32(work + 0x40));
    u32 move = pokemon ? pokemonGetStatus(pokemon, 0, 0x7F, sel) & 0xFFFF : 0;
    if (move == 0 || move == 0x176) return;
    u32 category = colo_move_category_shown(move), key = colo_gen4_category_message(category);
    if (getenv("COLO_MOVE_CATEGORY_LOG")) {
        static u32 last = 0xFFFFFFFFu;
        if (last != (move << 4 | category)) { last = move << 4 | category; colo_log("move category: details: move %u, category %u\n", move, category); }
    }
    gptr tex = key ? pill_texture(category) : 0;
    if (!tex) return;
    s32 right = (s16)rd16(sprite + 0x54);   /* the type picture's width; its place is the origin */
    u32 rect = GSmsgGetRect(key);
    s32 w = (s16)(rect >> 16) + 2 * TAG_PAD;
    if (w < 2 * TAG_H) w = 2 * TAG_H;
    s32 x = right - w, y = -(s16)rd16(sprite + 0x52) - TAG_H + DETAILS_RISE;   /* its foot on the window's top edge */
    s32 end = TAG_H / 2;
    u32 n = PILL_PICTURES + category;
    colo_xd_menu_texture(window, sprite, n, tex, x, y, end, TAG_H, 0, TEX_W / 4, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + end, y, w - 2 * end, TAG_H, TEX_W / 4, TEX_W / 2, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + w - end, y, end, TAG_H, TEX_W * 3 / 4, TEX_W / 4, TEX_H);
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), x + TAG_PAD, y + (TAG_H - (s16)rect) / 2, menuSubCalcColor(window, sprite), key);
}

/* The summary's moves page (menuPokemonStatusDrawWaza): series-xd's 631-xd-summary-move-category.patch calls this from
 * the description's draw (item 0x24C, its origin the description's first line) with the move under the cursor. The tag
 * goes in the black space left of the description's box, level with the POWER row: centred in that space when the
 * window reaches far enough left of the box for it, else right up against the box. In the window's units, from the
 * description's origin: the box's left edge, the room kept from it, and the POWER row's middle. */
enum { SUMMARY_BOX_LEFT = -12, SUMMARY_GAP = 10, SUMMARY_POWER_ROW = -19, SUMMARY_TAG_H = 20, SUMMARY_PAD = 9,
       SUMMARY_WORD_DROP = 2,     /* the word a little below the pill's middle: its capitals sit high in their line */
       SUMMARY_SYMBOL = 14, SUMMARY_SYMBOL_LEFT = 6, SUMMARY_SYMBOL_GAP = 4 };   /* the category's symbol, before it */

void colo_xd_summary_category(gptr window, gptr sprite, u32 move)
{
    extern void colo_xd_menu_texture(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th);
    extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
    extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
    move &= 0xFFFF;
    if (!enabled() || !window || !sprite || move == 0 || move == 0x176) return;
    u32 category = colo_move_category_shown(move), key = colo_gen4_category_message(category);
    if (getenv("COLO_MOVE_CATEGORY_LOG")) {
        static u32 last = 0xFFFFFFFFu;
        if (last != (move << 4 | category)) { last = move << 4 | category; colo_log("move category: summary: move %u, category %u\n", move, category); }
    }
    gptr tex = key ? pill_texture(category) : 0;
    if (!tex) return;
    u32 rect = GSmsgGetRect(key);
    gptr symbol = symbol_texture(category);
    const s32 lead = symbol ? SUMMARY_SYMBOL_LEFT + SUMMARY_SYMBOL + SUMMARY_SYMBOL_GAP : SUMMARY_PAD;   /* before the word */
    s32 h = SUMMARY_TAG_H, w = (s16)(rect >> 16) + lead + SUMMARY_PAD;
    if (w < 2 * h) w = 2 * h;
    s32 right = SUMMARY_BOX_LEFT - SUMMARY_GAP;           /* up against the box */
    s32 window_left = -(s16)rd16(sprite + 0x50);          /* the window's left edge, from the sprite's place */
    s32 x = right - w;
    if (window_left + SUMMARY_GAP <= x) x = (window_left + right - w) / 2;   /* room to spare: centred in it */
    s32 y = SUMMARY_POWER_ROW - h / 2, end = h / 2;
    u32 n = PILL_PICTURES + category;
    colo_xd_menu_texture(window, sprite, n, tex, x, y, end, h, 0, TEX_W / 4, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + end, y, w - 2 * end, h, TEX_W / 4, TEX_W / 2, TEX_H);
    colo_xd_menu_texture(window, sprite, n, tex, x + w - end, y, end, h, TEX_W * 3 / 4, TEX_W / 4, TEX_H);
    if (symbol) {
        /* (alpha 255: the sprite's own fade applies, as the Mega Evolution tab's symbol has it) */
        tex_quad(window, sprite, SYMBOL_PICTURES + category, symbol, SYMBOL_TEX, SYMBOL_TEX, x + SUMMARY_SYMBOL_LEFT,
                 y + (h - SUMMARY_SYMBOL) / 2, SUMMARY_SYMBOL, SUMMARY_SYMBOL, 0, SYMBOL_TEX, 0xFFFFFFu, 255);
    }
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), x + lead, y + (h - (s16)rect) / 2 + SUMMARY_WORD_DROP, menuSubCalcColor(window, sprite), key);
}
#else
/* The summary's moves page and the page a new move is learned on (menuStatusDrawMoveDetail): each row is the move's
 * type, its name, "PP:" and its PP. Where a row can have its category's symbol, on a small pill of its colour, the symbol
 * goes before the "PP:", and the "PP:", an item of its own far left of the numbers, goes up against them to make room; with
 * no split, or COLO_MOVE_CATEGORY=0, the row stays the game's. The places are worked out from the words' widths, so a
 * language pack's "PP:" fits too. patches/series/941-summary-move-category.patch calls colo_summary_category from a
 * row's PP, its place the origin. */
enum { MSG_PP = 0x2BE8, MSG_ROW_SLASH = 0x2BD4,
       LEARN_PP = 0x196, LEARN_LABEL = 0x19B, MOVES_PP = 0x1DD, MOVES_LABEL = 0x1E1,   /* (a page's PP items, and its labels, in one order) */
       ROW_LABEL_GAP = 5, ROW_PILL_GAP = 6, ROW_PILL_Y = 0, ROW_PILL_W = 32, ROW_PILL_H = 22, ROW_SYMBOL = 18 };

void colo_summary_category(gptr window, gptr sprite, u32 move)
{
    move &= 0xFFFF;
    if (!enabled() || !colo_mechanic(M_SPLIT)) return;
    const u32 item = rd16(sprite + 6);
    gptr label = item_sprite(window, item < MOVES_PP ? item - LEARN_PP + LEARN_LABEL : item - MOVES_PP + MOVES_LABEL);
    if (!label) return;
    /* the PP left ends at the "/", which is in the item's middle: "PP:" ends before two digits of it */
    msgctrlSetValue(VALUE_NUMBER, 88);
    const s32 slash = (s16)(GSmsgGetRect(MSG_ROW_SLASH) >> 16), number = (s16)(GSmsgGetRect(MSG_NUMBER) >> 16);
    const s32 x = ((s16)rd16(sprite + 0x54) - slash) / 2 - number - ROW_LABEL_GAP - (s16)(GSmsgGetRect(MSG_PP) >> 16);
    wr16(label + 0x50, (u16)((s16)rd16(sprite + 0x50) + x));
    if (move == 0x164 || move == 0x165) return;   /* (Shadow Rush, whose type and PP the row doesn't show either, and one
                                                   * not remembered yet) */
    const u32 category = colo_move_category_shown(move), alpha = rd8(window + 0x8B);
    if (getenv("COLO_MOVE_CATEGORY_LOG")) {
        static u32 last[8];   /* (by the row's item: a page's are in a run) */
        u32* row = &last[item & 7];
        if (*row != (move << 4 | category)) { *row = move << 4 | category; colo_log("move category: summary: item %#x, move %u, category %u\n", item, move, category); }
    }
    gptr pill = pill_texture(category), symbol = symbol_texture(category);
    if (!pill || !symbol) return;   /* (no move) */
    const s32 px = x - ROW_PILL_GAP - ROW_PILL_W;
    draw_pill(pill, px, ROW_PILL_Y, ROW_PILL_W, ROW_PILL_H, alpha);
    tex_quad(window, sprite, SYMBOL_PICTURES + category, symbol, SYMBOL_TEX, SYMBOL_TEX, px + (ROW_PILL_W - ROW_SYMBOL) / 2,
             ROW_PILL_Y + (ROW_PILL_H - ROW_SYMBOL) / 2, ROW_SYMBOL, ROW_SYMBOL, 0, SYMBOL_TEX, 0xFFFFFFu, alpha);
}
#endif
