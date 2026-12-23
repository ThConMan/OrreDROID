/* TMs by their moves' names: the bag's TM list and a shop's list name a TM (or HM) by the move it teaches, THUNDERBOLT
 * rather than TM24, and the TM's own name goes in a tab on top of the description box while the cursor is on it.
 * COLO_TM_NAMES=0 keeps the game's own lists (the launcher's switch); it is on unless turned off.
 *
 * The lists' calls are patches/series/150-tm-move-names.patch (Colosseum) and series-xd's (XD): a shop row's name is
 * colo_tm_list_name's, and the bag's TM row leaves out its "No."/HM label and number when colo_tm_move_names() is on.
 * A TM is an item of kind 4; its move is the TM's machine number's (itemDataBiosGetWazaMachineNo, then
 * itemDataBiosGetWazaIDByWazaMachineNo), so a TM teaches what the game's table says, later generations' rules too.
 *
 * The tab: the description boxes draw one message, the description of the item under the cursor (the bag's
 * lbl_8047A2DC, drawn by fn_8001501C; a shop's lbl_8047A3E4, by fn_8002B088). Their draws are wrapped; when that
 * message is a TM's description, the TM's name is drawn in a tab whose foot is the box's top frame, in the frame's
 * colour (the bag's TM pocket is pale green, a shop's frames grey). The tab is a texture made here (low memory,
 * GStextureLoad, as host/movecategory.c's pill), its rounded ends and stretched middle drawn as three quads.
 *
 * A shop's SELL list is the bag's own screen, so it lists TMs the same way. The PC's item box is left as it is.
 *
 * The same boxes show the item's picture (host/itemsprites.c, the player's PNGs) in a box of the tab's style, square,
 * its foot on the box's top frame at its left; a TM's tab then goes to its right. An item with no picture has no box.
 *
 * XD (COLO_XD): the bag's TM row is _printItemWazaMachine, a shop's row menuShopDrawListText (getItemNameMsg); the
 * description boxes are menuPocket2PrintExplanation (the bag) and menuShopDrawExpText (a shop), whose messages are
 * static in their files, so series-xd's 250-xd-tm-move-names.patch calls colo_tm_tab from them. XD's boxes are drawn
 * differently (a black line, a grey frame, a black line round dark grey), and so is its tab.
 *
 * Test aids (Colosseum, host/test.c): COLO_TEST_ITEMS=read:item[*count],... puts items in the bag (TM24 is 312) and
 * COLO_TEST_SHOP=read:shop opens a shop (11: the Poke Coupon shop's TMs). XD (host/xd/warp.c): COLO_XD_TEST_ITEMS and
 * COLO_XD_TEST_SHOP, after N field frames (shop 9: the coupon exchange's TMs). */
#include "colo.h"
#include "tmbag.h"
#if COLO_XD
extern gptr colo_xd_texture_alloc(u32 size);
#define TEX_ALLOC colo_xd_texture_alloc
#else
#define TEX_ALLOC colo_low_alloc
#endif
#include <stdlib.h>
#include <string.h>

extern gptr itemDataBiosGetPtr(u32 item);
extern u8 itemDataBiosGetKind(gptr data);
extern u32 itemDataBiosGetName(gptr data);
extern u32 itemDataBiosGetDoc(gptr data);
extern u32 itemDataBiosGetWazaMachineNo(gptr data);
extern u32 itemDataBiosGetWazaIDByWazaMachineNo(u32 machine);
extern gptr wazaDataBiosGetPtr(u32 move);
extern u32 wazaDataBiosGetName(gptr move);
extern u32 GSmsgGetRect(u32 key);
extern gptr GStextureLoad(gptr data);
extern u32 menuSubCalcColor(gptr window, gptr sprite);
extern gptr colo_item_sprite(u32 item, u32* slot);   /* host/itemsprites.c: the item's picture, ICON_TEX square */
enum { ICON_TEX = 64 };

int colo_tm_move_names(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_TM_NAMES"); on = !(e && !strcmp(e, "0")); }
    return on;
}

/* the name a list gives `item`: its move's, for a TM or HM, when the switch is on; else `name`, the item's own */
u32 colo_tm_list_name(u32 item, u32 name)
{
    if (!colo_tm_move_names()) return name;
    gptr data = itemDataBiosGetPtr(item & 0xFFFF);
    if (!data || itemDataBiosGetKind(data) != 4) return name;
    u32 move = itemDataBiosGetWazaIDByWazaMachineNo(itemDataBiosGetWazaMachineNo(data) & 0xFF) & 0xFFFF;
    gptr waza = move ? wazaDataBiosGetPtr(move) : 0;
    u32 moveName = waza ? wazaDataBiosGetName(waza) : 0;
    return moveName ? moveName : name;
}

/* the item whose description `doc` is, or 0: the first with it, from the game's own items, and Generation 4 and 6's under
 * their rules (past the game's own, itemDataBiosGetPtr gives their rows: host/gen4.c). Without those rules the lookup
 * stays among the game's items, as gen4.c would only log each number past them and give none. Looked up again only
 * when it changes. */
extern u32 colo_item_end(int all);   /* host/gen4.c: one past the last item number, under the rules or with all */
static u32 item_of_doc(u32 doc)
{
    static u32 last_doc, last_item;
    if (!doc) return 0;
    const u32 extra = doc - TM_MESSAGE(TM_DOC);
    if (extra < TM_EXTRA) return TM_FIRST_ITEM + extra;
    const u32 ball = doc - ITEM_TEXT(BALL_DOC);
    if (ball <= CHERISH_ITEM - DUSK_ITEM) return DUSK_ITEM + ball;   /* the Game Corner's balls, past the item numbers searched */
    if (doc == last_doc) return last_item;
    last_doc = doc;
    last_item = 0;
    const u32 end = colo_item_end(0);
    for (u32 item = 1; item < end; item++) {
        gptr data = itemDataBiosGetPtr(item);
        if (data && itemDataBiosGetDoc(data) == doc) { last_item = item; break; }
    }
    return last_item;
}

/* The tab's texture: a rounded rectangle filling it, drawn as the game's own boxes are, in layers from its edge in.
 * Colosseum's: a frame in the screen's colour (a shop's grey, the bag's TM pocket pale green) darkening into a dark
 * brown, lighter towards the foot. XD's: a black line, a grey frame, a black line, then dark grey. In window units;
 * the texture has TEX_H / TAB_H texels to one. In GX's tiled RGBA8. */
enum { TEX_W = 256, TEX_H = 128, TEX_HEAD = 0x80, TEX_SIZE = TEX_HEAD + TEX_W * TEX_H * 4 };
typedef struct TabStyle {
    u32 rim;                  /* the frame's colour, 0xRRGGBB */
    float radius;             /* the corners' */
    float outline, frame, line;   /* a black line round it (XD), the frame, and a line inside it */
    float line_dark;          /* the inner line's colour, a share of the frame's, which goes over to the inside */
    u8 top[3], foot[3];       /* the inside, at the top and the foot */
} TabStyle;
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static gptr tab_texture(const TabStyle* st, s32 tab_h)
{
    static const TabStyle* styles[6];
    static s32 heights[6];
    static gptr made[6];
    int slot = 0;
    for (; slot < 6 && made[slot]; slot++)
        if (styles[slot] == st && heights[slot] == tab_h) return made[slot];
    if (slot == 6) return 0;
    gptr t = TEX_ALLOC(TEX_SIZE);
    if (!t) return 0;
    memset(G(t), 0, TEX_HEAD);
    wr16(t, TEX_W); wr16(t + 2, TEX_H); wr8(t + 4, 32); wr8(t + 5, 1); wr8(t + 6, 1);
    wr32(t + 8, 0x45); wr32(t + 0x18, 2); wr32(t + 0x1C, 2);
    wr32(t + 0x28, TEX_HEAD); wr32(t + 0x4C, TEX_W * TEX_H * 4);
    const float k = (float)TEX_H / tab_h;   /* texels to a unit */
    const float radius = st->radius * k, b0 = st->outline * k, b1 = b0 + st->frame * k, b2 = b1 + st->line * k;
    const float rim[3] = { (float)(st->rim >> 16 & 0xFF), (float)(st->rim >> 8 & 0xFF), (float)(st->rim & 0xFF) };
    u8* out = (u8*)G(t + TEX_HEAD);
    for (int y = 0; y < TEX_H; y++)
        for (int x = 0; x < TEX_W; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float cx = clampf(px, radius, TEX_W - radius), cy = clampf(py, radius, TEX_H - radius);
            float dx = px - cx, dy = py - cy;
            float d = radius - __builtin_sqrtf(dx * dx + dy * dy);   /* inside the edge, in texels */
            float v = py / TEX_H;
            u8 rgba[4];
            for (int c = 0; c < 3; c++) {
                float inside = st->top[c] + (st->foot[c] - st->top[c]) * v, col;
                if (d < b0) col = 0;
                else if (d < b1) col = rim[c];
                else if (d < b2) col = rim[c] * st->line_dark + (inside - rim[c] * st->line_dark) * (d - b1) / (b2 - b1);
                else col = inside;
                if (b0 > 0 && d >= b0 && d < b0 + 1) col *= d - b0;   /* the outline's inner edge smooth */
                rgba[c] = (u8)clampf(col, 0, 255);
            }
            rgba[3] = (u8)(255 * clampf(d, 0, 1));
            u32 block = ((u32)(y / 4) * (TEX_W / 4) + (u32)(x / 4)) * 64, i = (u32)(y % 4) * 4 + (u32)(x % 4);
            out[block + i * 2] = rgba[3]; out[block + i * 2 + 1] = rgba[0];
            out[block + 32 + i * 2] = rgba[1]; out[block + 32 + i * 2 + 1] = rgba[2];
        }
    styles[slot] = st;
    heights[slot] = tab_h;
    return made[slot] = GStextureLoad(t);
}

/* where the tab goes, from the description's origin (its first line): up to the foot of the box's top frame, and left
 * to the box's edge; and its size: its height, and the room each side of its word. The picture's box: its side, the
 * room inside it round the picture, the gap to the tab, and how far above the box's top frame the tab and the picture's
 * box stand, clear of it rather than over it. */
typedef struct TabPlace { s32 foot, left, h, pad, box, inset, gap, lift; } TabPlace;

/* the tab's word: the item's name when it is a TM or HM and the switch is on, else 0 */
static u32 tab_word(u32 item)
{
    gptr data = item && colo_tm_move_names() ? itemDataBiosGetPtr(item) : 0;
    return data && itemDataBiosGetKind(data) == 4 ? itemDataBiosGetName(data) : 0;
}

#if !COLO_XD
extern s32 GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key);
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
#define VTX_TEXTURE 0x80314F98u   /* lbl_80314F98: position, colour and texture (winSpriteDrawTexture's) */
/* the bag's frames take the TM pocket's colour (lbl_80266918[3]); a shop's are grey */
static const TabStyle BAG = { 0xAED3B2, 8, 0, 5, 2, 0.7f, {25, 21, 16}, {53, 45, 36} };
static const TabStyle SHOP = { 0xC0C0C0, 8, 0, 5, 2, 0.7f, {25, 21, 16}, {53, 45, 36} };
static const TabPlace PLACE = { 20, 10, 32, 14, 56, 9, 6, 6 };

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

/* over the description drawn at the sprite's origin: the picture of the item whose description `doc` is, in a box, and
 * the tab naming it if it is a TM; the tab's ends a quarter of the texture each, its middle the texture's middle
 * stretched, and the box the tab's ends alone */
static void draw_tab(gptr window, gptr sprite, u32 doc, const TabStyle* style)
{
    u32 item = window && sprite ? item_of_doc(doc) : 0;
    u32 word = tab_word(item);
    gptr icon = item ? colo_item_sprite(item, 0) : 0;
    gptr box = icon ? tab_texture(style, PLACE.box) : 0;
    gptr tex = word ? tab_texture(style, PLACE.h) : 0;
    if (!box && !tex) return;
    s32 x = -PLACE.left;
    u32 alpha = rd8(window + 0x8B);   /* the window's fade */
    gfxSetFlags(3);
    gfxClearFlags(4);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_TEXTURE);
    if (box) {
        s32 b = PLACE.box, y = -PLACE.foot - PLACE.lift - b, in = PLACE.inset;
        gfxLoadTexture(0, box);
        quad(x, y, x + b / 2, y + b, 0, 0.25f, alpha);
        quad(x + b / 2, y, x + b, y + b, 0.75f, 1, alpha);
        gfxLoadTexture(0, icon);
        quad(x + in, y + in, x + b - in, y + b - in, 0, 1, alpha);
        x += b + PLACE.gap;
    }
    if (!tex) return;
    u32 rect = GSmsgGetRect(word);
    s32 h = PLACE.h, w = (s16)(rect >> 16) + 2 * PLACE.pad, end = h / 2;
    s32 y = -PLACE.foot - PLACE.lift - h;
    gfxLoadTexture(0, tex);
    quad(x, y, x + end, y + h, 0, 0.25f, alpha);
    quad(x + end, y, x + w - end, y + h, 0.25f, 0.75f, alpha);
    quad(x + w - end, y, x + w, y + h, 0.75f, 1, alpha);
    GSmsgPrintColor(x + PLACE.pad, y + (h - (s16)rect) / 2, (s32)menuSubCalcColor(window, sprite), word);
}

/* the bag's description box */
extern s32 __real_fn_8001501C(gptr window, gptr sprite);
s32 __wrap_fn_8001501C(gptr window, gptr sprite)
{
    s32 r = __real_fn_8001501C(window, sprite);
    draw_tab(window, sprite, rd32(0x8047A2DC), &BAG);
    return r;
}

/* a shop's description box */
extern s32 __real_fn_8002B088(gptr window, gptr sprite);
s32 __wrap_fn_8002B088(gptr window, gptr sprite)
{
    s32 r = __real_fn_8002B088(window, sprite);
    draw_tab(window, sprite, rd32(0x8047A3E4), &SHOP);
    return r;
}
#else
extern void colo_xd_menu_texture(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th);
extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
/* the bag's and a shop's description boxes are alike: a black line, a grey frame, a black line, dark grey */
static const TabStyle STYLE = { 0x6B6B6B, 7, 1, 4, 1, 0, {24, 24, 24}, {24, 24, 24} };
static const TabPlace PLACE = { 8, 17, 28, 12, 52, 8, 6, 6 };
/* host/xd/menutex.c's picture numbers, after movecategory.c's: the tab, the picture's box, and the pictures' slots */
enum { TAB_PICTURE = 0x120, BOX_PICTURE = 0x130, ICON_PICTURES = 0x131 };

/* over the description drawn at the sprite's origin: the picture of the item whose description `doc` is, in a box, and
 * the tab naming it if it is a TM. The call is series-xd's, from the bag's description box (menuPocket2PrintExplanation)
 * and a shop's (menuShopDrawExpText). */
void colo_tm_tab(gptr window, gptr sprite, u32 doc)
{
    u32 item = window && sprite ? item_of_doc(doc) : 0, slot = 0;
    u32 word = tab_word(item);
    gptr icon = item ? colo_item_sprite(item, &slot) : 0;
    gptr box = icon ? tab_texture(&STYLE, PLACE.box) : 0;
    gptr tex = word ? tab_texture(&STYLE, PLACE.h) : 0;
    s32 x = -PLACE.left;
    if (box) {
        s32 b = PLACE.box, y = -PLACE.foot - PLACE.lift - b, in = PLACE.inset;
        colo_xd_menu_texture(window, sprite, BOX_PICTURE, box, x, y, b / 2, b, 0, TEX_W / 4, TEX_H);
        colo_xd_menu_texture(window, sprite, BOX_PICTURE, box, x + b / 2, y, b - b / 2, b, TEX_W * 3 / 4, TEX_W / 4, TEX_H);
        colo_xd_menu_texture(window, sprite, ICON_PICTURES + slot, icon, x + in, y + in, b - 2 * in, b - 2 * in, 0, ICON_TEX, ICON_TEX);
        x += b + PLACE.gap;
    }
    if (!tex) return;
    u32 rect = GSmsgGetRect(word);
    s32 h = PLACE.h, w = (s16)(rect >> 16) + 2 * PLACE.pad, end = h / 2;
    s32 y = -PLACE.foot - PLACE.lift - h;
    colo_xd_menu_texture(window, sprite, TAB_PICTURE, tex, x, y, end, h, 0, TEX_W / 4, TEX_H);
    colo_xd_menu_texture(window, sprite, TAB_PICTURE, tex, x + end, y, w - 2 * end, h, TEX_W / 4, TEX_W / 2, TEX_H);
    colo_xd_menu_texture(window, sprite, TAB_PICTURE, tex, x + w - end, y, end, h, TEX_W * 3 / 4, TEX_W / 4, TEX_H);
    GSmsgPrint2(winSpriteGetLayerID(window, sprite), x + PLACE.pad, y + (h - (s16)rect) / 2, menuSubCalcColor(window, sprite), word);
}
#endif
