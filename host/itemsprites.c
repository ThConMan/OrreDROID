/* Item sprites: a picture of the item under the cursor, in a box on top of the bag's and a shop's description box
 * (drawn by host/tmnames.c, beside the TM tab), in both games. Neither disc has pictures of items, so they are the
 * player's: PNGs in a folder, COLO_ITEM_SPRITES, which the launcher makes from the player's 3DS Pokemon ROM. Unset (or
 * 0), there are none: nothing is read from the working directory, so what a run draws doesn't depend on stray files.
 *
 * A picture is found by the item's name as the game shows it, made a file name the way PokeAPI and Showdown name their
 * item sprites: lower case, a space a hyphen, other marks left out, é an e. HYPER POTION is hyper-potion.png, EXP. SHARE
 * exp-share.png, POKé BALL poke-ball.png, KING'S ROCK kings-rock.png. A TM or HM is first looked for by its move's type
 * (tm-electric.png for TM24, Thunderbolt), as later games picture them. Failing that, the game's own number
 * for the item (<number>.png, decimal). Failing both, the port's own picture by that name, for an item no 3DS ROM has
 * an icon for (host/itempictures.h: the Ability Patch). An item with none has no box. Any size of picture is fitted to the box,
 * keeping its shape: a small one enlarged a whole number of times (sharp pixels), a large one shrunk (each texel the
 * average of what it covers).
 *
 * A picture is read once and kept (host memory, 64 x 64 RGBA each, the ones not found remembered too). What the game
 * draws is one of SLOTS textures of the port's (low memory; XD's from its texture area, host/xd/menutex.c, which has
 * little room), given to the items most recently shown: a slot taken over is written again and the renderer told
 * (colo_gx_invalidate, as DCFlushRange tells it), so its texture cache reads it again. COLO_ITEM_SPRITES_LOG=1 logs
 * each item's file, found or not. */
#include "colo.h"
#if COLO_XD
extern gptr colo_xd_texture_alloc(u32 size);
#define TEX_ALLOC colo_xd_texture_alloc
#else
#define TEX_ALLOC colo_low_alloc
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBI_ONLY_PNG
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"   /* ext/sms_gx/src */
#include "itempictures.h"   /* own_pictures */
#include "tmbag.h"   /* the Game Corner balls' and added TMs' item numbers */

extern gptr itemDataBiosGetPtr(u32 item);
extern u32 itemDataBiosGetName(gptr data);
extern u8 itemDataBiosGetKind(gptr data);
extern u32 itemDataBiosGetWazaMachineNo(gptr data);
extern u32 itemDataBiosGetWazaIDByWazaMachineNo(u32 machine);
extern gptr wazaDataBiosGetPtr(u32 move);
extern u8 wazaDataBiosGetZokuseiDataId(gptr move);
extern gptr GSmsgGetGSchar(u32 key);
extern gptr GStextureLoad(gptr data);
extern void colo_gx_invalidate(gptr addr, u32 len);   /* host/gx_glue.cpp */

enum { ICON = 64, TEX_HEAD = 0x80, TEX_BYTES = ICON * ICON * 4, TEX_SIZE = TEX_HEAD + TEX_BYTES, SLOTS = 4 };
extern u32 colo_item_end(int all);   /* host/gen4.c: one past the last item number, with all: past every one the port adds */

static const char* folder(void)
{
    static const char* dir;
    static int known;
    if (!known) {
        known = 1;
        const char* e = getenv("COLO_ITEM_SPRITES");
        dir = e && *e && strcmp(e, "0") ? e : 0;
    }
    return dir;
}

static int logging(void)
{
    static int log = -1;
    if (log < 0) { const char* e = getenv("COLO_ITEM_SPRITES_LOG"); log = e && *e && strcmp(e, "0"); }
    return log;
}

/* the item's name as a file name: lower case, words joined by hyphens, other marks left out; "" if it has none */
static void slug_of(u32 item, char* out, size_t size)
{
    size_t n = 0;
    gptr data = itemDataBiosGetPtr(item);
    u32 key = data ? itemDataBiosGetName(data) : 0;
    gptr s = key ? GSmsgGetGSchar(key) : 0;
    int hyphen = 0;
    for (u32 i = 0; s && i < 40 && n + 2 < size; i++) {
        u32 c = rd16(s + i * 2);
        if (!c) break;
        if (c == 0xFFFF) { i++; continue; }   /* a control, its byte in the next half */
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        else if (c == 0xE9 || c == 0xC9) c = 'e';   /* é, É */
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (hyphen && n) out[n++] = '-';
            hyphen = 0;
            out[n++] = (char)c;
        } else if (c == ' ' || c == '-' || c == '_') hyphen = 1;
    }
    out[n] = 0;
}

/* a TM's or HM's file name by its move's type (tm-fire), "" for any other item: a TM's picture is its type's disc, as
 * later games draw them, which their TM numbers don't give (their TM01 teaches another move) */
static void tm_name_of(u32 item, char* out, size_t size)
{
    static const char* const types[] = { "normal", "fighting", "flying", "poison", "ground", "rock", "bug", "ghost",
        "steel", 0, "fire", "water", "grass", "electric", "psychic", "ice", "dragon", "dark" };   /* the game's order */
    gptr data = itemDataBiosGetPtr(item);
    u32 move = data && itemDataBiosGetKind(data) == 4
        ? itemDataBiosGetWazaIDByWazaMachineNo(itemDataBiosGetWazaMachineNo(data) & 0xFF) & 0xFFFF : 0;
    gptr waza = move ? wazaDataBiosGetPtr(move) : 0;
    u32 type = waza ? wazaDataBiosGetZokuseiDataId(waza) : 0xFF;
    *out = 0;
    if (type < sizeof types / sizeof types[0] && types[type]) snprintf(out, size, "tm-%s", types[type]);
}

/* a picture fitted into ICON x ICON (straight alpha, row-major), centred; 0 if it can't be read */
static u8* fit(const u8* px, int w, int h)
{
    u8* out = calloc(1, TEX_BYTES);
    if (!out || w <= 0 || h <= 0) return out;
    const int big = w > h ? w : h;
    if (big <= ICON) {   /* enlarged a whole number of times: its pixels stay sharp */
        const int k = ICON / big, ox = (ICON - w * k) / 2, oy = (ICON - h * k) / 2;
        for (int y = 0; y < h * k; y++)
            for (int x = 0; x < w * k; x++)
                memcpy(out + ((size_t)(oy + y) * ICON + ox + x) * 4, px + ((size_t)(y / k) * w + x / k) * 4, 4);
        return out;
    }
    /* shrunk: each texel the average of the pixels it covers, weighted by their alpha so edges don't darken */
    const int tw = w * ICON / big, th = h * ICON / big, ox = (ICON - tw) / 2, oy = (ICON - th) / 2;
    for (int y = 0; y < th; y++)
        for (int x = 0; x < tw; x++) {
            const int x0 = x * w / tw, x1 = (x + 1) * w / tw, y0 = y * h / th, y1 = (y + 1) * h / th;
            double sum[4] = {0, 0, 0, 0};
            int count = 0;
            for (int sy = y0; sy < (y1 > y0 ? y1 : y0 + 1); sy++)
                for (int sx = x0; sx < (x1 > x0 ? x1 : x0 + 1); sx++, count++) {
                    const u8* p = px + ((size_t)sy * w + sx) * 4;
                    for (int c = 0; c < 3; c++) sum[c] += p[c] * (double)p[3];
                    sum[3] += p[3];
                }
            u8* d = out + ((size_t)(oy + y) * ICON + ox + x) * 4;
            for (int c = 0; c < 3; c++) d[c] = sum[3] > 0 ? (u8)(sum[c] / sum[3] + 0.5) : 0;
            d[3] = count ? (u8)(sum[3] / count + 0.5) : 0;
        }
    return out;
}

/* the item's picture, read once: ICON x ICON RGBA, or 0 when it has none */
static u8* picture(u32 item)
{
    static u8** pictures;   /* by item number, up to colo_item_end(1) or the last added TM's */
    static u8* tried;
    static u32 items;
    if (!item || !folder()) return 0;
    if (!pictures) {
        items = colo_item_end(1);
        if (items < TM_FIRST_ITEM + TM_EXTRA) items = TM_FIRST_ITEM + TM_EXTRA;   /* the Game Corner balls (900 on), TMs past 50 (1200 on) */
        pictures = calloc(items, sizeof *pictures);
        tried = calloc(items, 1);
        if (!pictures || !tried) { items = 0; return 0; }
    }
    if (item >= items) return 0;
    if (tried[item]) return pictures[item];
    tried[item] = 1;
    char name[64], path[1024];
    int w = 0, h = 0, n = 0;
    u8* px = 0;
    tm_name_of(item, name, sizeof name);
    if (*name) {
        snprintf(path, sizeof path, "%s/%s.png", folder(), name);
        px = stbi_load(path, &w, &h, &n, 4);
    }
    if (!px) slug_of(item, name, sizeof name);
    if (!px && *name) {
        snprintf(path, sizeof path, "%s/%s.png", folder(), name);
        px = stbi_load(path, &w, &h, &n, 4);
    }
    if (!px) {
        snprintf(path, sizeof path, "%s/%u.png", folder(), item);
        px = stbi_load(path, &w, &h, &n, 4);
    }
    for (u32 i = 0; !px && *name && i < sizeof own_pictures / sizeof own_pictures[0]; i++)
        if (!strcmp(name, own_pictures[i].name)) {
            px = stbi_load_from_memory(own_pictures[i].png, (int)own_pictures[i].size, &w, &h, &n, 4);
            snprintf(path, sizeof path, "the port's %s", name);
        }
    if (logging())
        colo_log("item sprites: item %u (%s): %s\n", item, *name ? name : "no name",
                 px ? path : "no picture");
    if (!px) return 0;
    pictures[item] = fit(px, w, h);
    stbi_image_free(px);
    return pictures[item];
}

/* the picture in GX's tiled RGBA8 (4 x 4 blocks of AR then GB) */
static void tile(const u8* rgba, u8* out)
{
    for (int y = 0; y < ICON; y++)
        for (int x = 0; x < ICON; x++) {
            const u8* p = rgba + ((size_t)y * ICON + x) * 4;
            u32 block = ((u32)(y / 4) * (ICON / 4) + (u32)(x / 4)) * 64, i = (u32)(y % 4) * 4 + (u32)(x % 4);
            out[block + i * 2] = p[3]; out[block + i * 2 + 1] = p[0];
            out[block + 32 + i * 2] = p[1]; out[block + 32 + i * 2 + 1] = p[2];
        }
}

/* The texture showing `item`'s picture, ICON x ICON texels (a GStextureLoad'ed handle), or 0 when it has none: one of
 * the slots, the one longest unused written again if the item has none yet. `slot` says which (XD's picture numbers). */
gptr colo_item_sprite(u32 item, u32* slot)
{
    static gptr mem[SLOTS], tex[SLOTS];
    static u32 shows[SLOTS], used[SLOTS], clock;
    u8* rgba = picture(item);
    if (!rgba) return 0;
    int s = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (tex[i] && shows[i] == item) { s = i; goto found; }
        if (used[i] < used[s]) s = i;
    }
    if (!mem[s]) {
        if (!(mem[s] = TEX_ALLOC(TEX_SIZE))) return 0;
        memset(G(mem[s]), 0, TEX_HEAD);
        wr16(mem[s], ICON); wr16(mem[s] + 2, ICON); wr8(mem[s] + 4, 32); wr8(mem[s] + 5, 1); wr8(mem[s] + 6, 1);
        wr32(mem[s] + 8, 0x45); wr32(mem[s] + 0x18, 2); wr32(mem[s] + 0x1C, 2);
        wr32(mem[s] + 0x28, TEX_HEAD); wr32(mem[s] + 0x4C, TEX_BYTES);
    }
    tile(rgba, (u8*)G(mem[s] + TEX_HEAD));
    colo_gx_invalidate(mem[s] + TEX_HEAD, TEX_BYTES);
    if (!tex[s] && !(tex[s] = GStextureLoad(mem[s]))) return 0;
    shows[s] = item;
found:
    used[s] = ++clock;
    if (slot) *slot = (u32)s;
    return tex[s];
}
