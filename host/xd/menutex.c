/* XD: a picture of the port's own in a menu window, for the battle menus' button prompts (host/quickmoves.c) and the
 * move window's category tag (host/movecategory.c). Colosseum's versions draw with its gfx calls; XD's windows draw a
 * picture with winSpriteDrawTexture, which takes the window's sprite (tagSPRITE_WORK, 0x78 bytes: x, y, w, h at +0x50,
 * its texture's resource id at +0x58, the part of the texture u, v, uw, uh at +0x5C, its colour at +0x64, scale at
 * +0x68 and +0x6C, rotation at +0x70, how it is placed at +0x76) and finds the texture by its id (GSres). So the
 * texture is registered under an id of the port's (group 0, as the menus' own common textures are, menu.cpp), and the
 * picture is drawn as a copy of the sprite being drawn (its layer and blending) with those fields changed. In an
 * item's draw function the item's place is the origin (winSpriteDraw: spriteSetOffset), and the window's colour and
 * fade multiply the picture's, as they do the window's own pictures.
 *
 * The texture itself must be in MEM1's physical range: XD's GX layer keeps a texture's address as the console's
 * texture registers do (host/xd/gxtex.c: the physical address in 32-byte units, 64 MiB of it), so the port's low
 * memory, where Colosseum's are, can't be named there. MEM1 is mapped 48 MiB long for XD (32 where the system has
 * no room for more: host/colo.h COLO_MEM_WINDOW_WANT), of which the console has 24, and the port's pictures go in its
 * last 4 MiB (colo_xd_texture_alloc: quickmoves.c's prompts, 0.23 MB for each controller style shown, tmnames.c's tabs
 * 0.5 MB, the Mega Evolution effect's textures 1.25 MB and the move window's Mega Evolution tab 0.2 MB, host/gen6_mega.inc
 * and movecategory.c), and XD's arena, its heaps, has the rest (host/main.c, COLO_XD_ARENA_HI). */
#include "../colo.h"
#include <string.h>

enum { SPRITE_SIZE = 0x78, SP_X = 0x50, SP_TEX = 0x58, SP_U = 0x5C, SP_COLOR = 0x64, SP_SCALE = 0x68, SP_ROT = 0x70, SP_PLACE = 0x76 };
#define RES_BASE 0x7C0E0000u   /* the port's resource ids: RES_BASE + n */

/* memory for a texture of the port's, 0 when the area is full: from COLO_XD_ARENA_HI to MEM1's mapped end */
gptr colo_xd_texture_alloc(u32 size)
{
    static gptr next;
    if (!next) next = COLO_XD_ARENA_HI;
    size = (size + 31) & ~31u;
    if (next + size > COLO_MEM_END) { colo_log("menu texture: no room for %#x bytes\n", size); return 0; }
    gptr a = next;
    next += size;
    memset(G(a), 0, size);
    return a;
}

extern gptr GSresGetResourceAllGroup(u32 id);
extern void GSresRegisterResource(gptr mem, u32 group, u32 id, gptr free_fn);
extern void winSpriteDrawTexture(gptr window, gptr sprite);

/* draws part u..u+uw (texels, full height th) of texture tex (a GStextureLoad'ed handle; the port's picture number n)
 * at x, y, w x h in the item's place, as the item sprite `sprite` of `window` would, in colour rgba (0xFFFFFFFF: as it
 * is; a sprite's own fade is its alpha) */
void colo_xd_menu_texture_rgba(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th, u32 rgba)
{
    static gptr copy;
    if (!window || !sprite || !tex) return;
    if (!copy && !(copy = colo_low_alloc(SPRITE_SIZE))) return;
    u32 id = RES_BASE + n;
    if (GSresGetResourceAllGroup(id) != tex) GSresRegisterResource(tex, 0, id, 0);
    memcpy(G(copy), G(sprite), SPRITE_SIZE);
    wr32(copy, 0);
    wr16(copy + SP_X, (u16)x); wr16(copy + SP_X + 2, (u16)y); wr16(copy + SP_X + 4, (u16)w); wr16(copy + SP_X + 6, (u16)h);
    wr32(copy + SP_TEX, id);
    wr16(copy + SP_U, (u16)u); wr16(copy + SP_U + 2, 0); wr16(copy + SP_U + 4, (u16)uw); wr16(copy + SP_U + 6, (u16)th);
    wr32(copy + SP_COLOR, rgba);
    wrf32(copy + SP_SCALE, 1.0f); wrf32(copy + SP_SCALE + 4, 1.0f); wrf32(copy + SP_ROT, 0.0f);
    wr8(copy + SP_PLACE, 0);
    winSpriteDrawTexture(window, copy);
}

void colo_xd_menu_texture(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th)
{
    colo_xd_menu_texture_rgba(window, sprite, n, tex, x, y, w, h, u, uw, th, 0xFFFFFFFFu);
}
