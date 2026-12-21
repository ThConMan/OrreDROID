/* Widescreen fixes on the game's side. Both games: COLO_WIDESCREEN (16:9, auto, ...) widens the frame
 * (host/gx_glue.cpp), COLO_WIDESCREEN_HUD=center keeps the HUD in the 4:3 middle. Colosseum's fixes come first; XD's
 * (its HUD windows at the edges) are at the end. The renderer carries 2D backgrounds out to the sides for both
 * (gx_render.cpp: extendToSides, extendSheet, extendTiles, extendBackdrop; XD's own rules under GXPC_SetEdgeFill2D).
 *
 * Colosseum:
 *
 * Shadows: a shadow is drawn from its light into a corner of the frame, then copied out as a
 * texture. Battles draw them 640x480 (GSmodelSetShadowTextureSize): the whole GameCube frame
 * width, which the renderer's widescreen takes for the game's own 3D scene and widens, so the
 * shadow came out squeezed into the middle of its copy with unfilled sides, and the battle floor
 * (shaded by that copy) black outside a wedge. Kept a little narrower than the frame, a shadow
 * is drawn and copied 1:1 in the frame's 4:3 part, as the field's 384x384 ones are.
 *
 * The HUD: the battle status panels, the arrows that pick one of them as a target, and the title's
 * portraits go to the screen edges, the rest of the 2D (menus, the name entry) stays in the 4:3
 * middle, and backgrounds reach the sides. COLO_WIDESCREEN_HUD=center keeps the panels, arrows and
 * portraits in the middle too.
 *
 * What is on screen: gfxWorldToScreen projects through the game's 4:3 camera onto 640 columns, and
 * the game's only use of it (fn_80191118, the model bound test) calls anything past -100 or 740 off
 * screen. The renderer shows more than those 640 columns, so models vanished at the sides of a wide
 * frame. The test gets the place on the frame as it is shown, scaled back into its 640 columns, and
 * keeps its margin at any width.
 *
 * Heat haze: see __wrap_gfxProjectPoint. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int widened(void)
{
    static int w = -1;
    if (w < 0) {
        float a = 0, b = 0;
        const char* e = getenv("COLO_WIDESCREEN");
        w = e && (!strcmp(e, "auto") || (sscanf(e, "%f:%f", &a, &b) == 2 && b > 0 && a / b > 4.0f / 3.0f + 0.01f));
    }
    return w;
}

extern float GXPC_GetWidescreen(void);
#if !COLO_XD
extern s32 __real_gfxWorldToScreen(gptr point, gptr screen);
s32 __wrap_gfxWorldToScreen(gptr point, gptr screen)
{
    const s32 result = __real_gfxWorldToScreen(point, screen);
    const float wide = GXPC_GetWidescreen();
    if (result == 2 && wide > 1.0f) wrf32(screen, 320.0f + (rdf32(screen) - 320.0f) / wide);
    return result;
}

/* Heat haze (the distortion effect: Sweet Scent's last swirl, and other moves'): the scene is drawn
 * once more and copied out whole (a 640x480 copy, which takes the whole wide frame), then a quad
 * draws that copy back over the scene, rippled. _distortionEffectUpdateMatrices maps the quad onto
 * the copy by projecting its corners through the game's 4:3 camera onto 640 columns
 * (gfxProjectPoint) and dividing by 640. On a wide frame the quad stands s_ox further right and the
 * copy is wider, so the scene inside the quad came out stretched about the middle, with a hard edge
 * where the quad ended. While that function runs, its points are given as columns of the wide copy,
 * scaled back to 640. */
static int s_distortion;
extern int GXPC_GetEfbWidth(void);
extern s32 __real_gfxProjectPoint(gptr points, gptr out, s32 count);
s32 __wrap_gfxProjectPoint(gptr points, gptr out, s32 count)
{
    const s32 n = __real_gfxProjectPoint(points, out, count);
    const int w = s_distortion ? GXPC_GetEfbWidth() : 640;
    if (w > 640)
        for (s32 i = 0; i < n; i++) wrf32(out + 12 * (u32)i, (rdf32(out + 12 * (u32)i) + (float)(w - 640) / 2.0f) * 640.0f / (float)w);
    return n;
}
extern void __real__distortionEffectUpdateMatrices(gptr effect);
void __wrap__distortionEffectUpdateMatrices(gptr effect)
{
    s_distortion = 1;
    __real__distortionEffectUpdateMatrices(effect);
    s_distortion = 0;
}

#endif /* !COLO_XD */

/* Shadows, both games: XD draws its shadows 640x480 too on three floors (0x3B to 0x3D, Realgam Tower's:
 * _floorInitShadow), where people's shadows came out cut to a sliver at 16:9; its other floors and its battles draw
 * them 384x384 or 512x512, which this leaves as they are. */
extern void __real_HSD_ShadowSetSize(gptr shadow, u32 width, u32 height);
/* test aids: COLO_TEST_SHADOW_SIZE=WxH draws every shadow at that size (640x480 shows a battle's
 * shadows in the field); COLO_SHADOW_NARROW=0 turns the fix off */
void __wrap_HSD_ShadowSetSize(gptr shadow, u32 width, u32 height)
{
    static int tw = -1, th, narrow = -1;
    if (tw < 0) {
        const char* e = getenv("COLO_TEST_SHADOW_SIZE");
        tw = 0;
        if (e) sscanf(e, "%dx%d", &tw, &th);
        e = getenv("COLO_SHADOW_NARROW");
        narrow = !(e && e[0] == '0');
    }
    if (tw > 0) { width = (u32)tw; height = (u32)th; }
    if (narrow && widened() && (width & 0xFFFF) >= 640) width = 632;
    __real_HSD_ShadowSetSize(shadow, width & 0xFFFF, height & 0xFFFF);
}

/* The game records its frame's drawing (GSgfx's request buffer) and plays it back later, so which
 * window a draw came from is gone by the time it reaches GX. Command 92 (a port-only one, played
 * back by gfxPlayCommands: tools/manual_fixes.py) is recorded around the windows that go to the
 * edges, and turns the renderer's edge placement (GXPC_SetEdgeAnchor2D) on and off in step. */
static int hud_edges(void)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("COLO_WIDESCREEN_HUD");
        on = widened() && !(e && !strcmp(e, "center"));
    }
    return on;
}

#if !COLO_XD
/* menu ids: the battle status panels (0x45-0x4A), the trainers' Poke Ball rows above them
 * (0xF1-0xF4), the arrows beside those panels when picking a target (0xFF), the title's
 * portraits (0x13) and the field menu, at the screen's right edge as on a 4:3 screen (0x41, and
 * 0x109, its other form) */
static int at_edges(u32 id)
{
    return (id >= 0x45 && id <= 0x4A) || (id >= 0xF1 && id <= 0xF4) || id == 0xFF || id == 0x13 || id == 0x41 || id == 0x109;
}

void colo_edge_anchor(u32 on);
static void edge_anchor(u32 on)
{
    gptr gfx = rd32(0x8047AA80);           /* GSgfx's state */
    if (gfx && rd32(gfx) == 1) {           /* recording: append the command */
        gptr pos = rd32(gfx + 0x494);
        wr32(pos, 92);
        wr32(pos + 4, on);
        wr32(gfx + 0x494, pos + 8);
    } else {
        colo_edge_anchor(on);
    }
}

extern void __real_winSpriteDraw(gptr window, gptr sprite);
void __wrap_winSpriteDraw(gptr window, gptr sprite)
{
    extern int colo_move_panel_skip(gptr window, gptr sprite);
    if (colo_move_panel_skip(window, sprite)) return;   /* (the move window's labels: host/movecategory.c) */
    static int depth;   /* a window's sprite callbacks draw sprites of their own */
    const int edges = depth == 0 && window && hud_edges() && at_edges(rd32(window + 4));
    if (edges) edge_anchor(1);
    depth++;
    __real_winSpriteDraw(window, sprite);
    depth--;
    if (edges) edge_anchor(0);
}
#else /* XD */

/* XD's menu windows that go to the screen edges with the HUD (COLO_WIDESCREEN_HUD), as a 4:3 screen has them at its
 * edges: the battle status panels (0x37 and 0x40 the player's, 0x38 and 0x41 the opponent's, drawn mirrored) and the
 * Poke Ball rows above them (0x42 and 0x43 the player's side's, 0x44 and 0x45 the opponent's: a trainer each, two a
 * side in a four-trainer battle, menuFightGetKeyWaitMenuId); the field menu (0x57, 0x58: POKEMON, ITEMS, SAVE, EXIT) at the right
 * edge; the save file's name and play time panels at the left (0xDB on the Continue screen, 0x64 when saving in the
 * field); the field's notices at the left edge, a bar ending in a round icon that slides in from it (0x97: new P*DA
 * mail, Poke Snacks eaten at a Poke Spot, a Shadow Pokemon ready to purify; 0xC1: the Miror Radar), which left in the
 * 4:3 middle had its bar carried on out to the screen's edge, stretched to three times as long as a 4:3 screen has it.
 * XD records each layer's drawing into a FIFO the GPU runs later (host/xd/gxfifo.c), so the mark that turns the
 * renderer's edge placement on and off goes into the FIFO of the layer the window's sprite draws on, around its
 * drawing, and takes effect when that FIFO runs (GXPC_RecordEdgeAnchor2D). What the renderer moves is 2D through XD's sprite camera that lies
 * wholly on one side of the screen's centre, as for Colosseum. COLO_WIDESCREEN_LOG=1 logs each window id the first
 * time one of its sprites is drawn at a new place, with its layer and that place (to find ids). */
static int at_edges(u32 id)
{
    static u32 ids[32];
    static int n = -1;
    if (n < 0) {   /* COLO_WIDESCREEN_EDGES=id,id,... (hex): a test aid, in place of the list below */
        const char* e = getenv("COLO_WIDESCREEN_EDGES");
        n = 0;
        while (e && *e && n < 32) {
            char* end;
            ids[n++] = (u32)strtoul(e, &end, 16);
            e = *end ? end + 1 : end;
        }
        if (!e) {
            static const u32 dflt[] = {0x37, 0x38, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x57, 0x58, 0xDB, 0x64, 0x97, 0xC1, 0};
            for (n = 0; dflt[n]; n++) ids[n] = dflt[n];
        }
    }
    for (int i = 0; i < n; i++)
        if (ids[i] == id) return 1;
    return 0;
}

extern void GXPC_RecordEdgeAnchor2D(int on);
extern s32 winSpriteGetLayerID(gptr window, gptr sprite);
extern gptr GSgfxLayerFindByID(s32 id);
extern void _ZN10GSgfxLayer9SetupFifoEv(gptr layer);   /* GSgfxLayer::SetupFifo: makes its FIFO the CPU's */
#define XD_GSGFX_GPU_MODE 0x804EBD28u                 /* gsgfx_gpu_mode: 2 while layers record into FIFOs */
#define XD_LAYER_CUR_FIFO 0x1990u                     /* GSgfxLayer::curFifo: the PassFifo of its current pass */

/* Whether the layer's current pass has a FIFO to take the mark (its PassFifo's data, +0). A layer makes FIFOs only for
 * the passes it draws: the one Gateon Port's houses draw the save panel on has one for its opaque pass (0x2000 bytes)
 * and none for its other, which was its current pass. The game itself makes a pass's FIFO the CPU's only when it has
 * one (GSgfxLayer::PrerenderPass); made so here, the empty pass (all zeros: high watermark 0) became the active FIFO,
 * and the next layer's GSgfxLayer::SetupFifo waited forever for it to drain (layerFlushFifo: 0 bytes >= 0). */
static int has_fifo(gptr layer)
{
    const gptr pass = rd32(layer + XD_LAYER_CUR_FIFO);
    return pass && rd32(pass);
}

static void mark(gptr layer, int on)
{
    if (rd32(XD_GSGFX_GPU_MODE) == 2) _ZN10GSgfxLayer9SetupFifoEv(layer);
    GXPC_RecordEdgeAnchor2D(on);
}

/* host/xd/menulayer.c's wrap of winSpriteDraw calls this for the sprites it draws */
extern void __real_winSpriteDraw(gptr window, gptr sprite);
void colo_widescreen_sprite_draw(gptr window, gptr sprite)
{
    static int depth, log = -1;   /* a window's sprite callbacks draw sprites of their own */
    if (log < 0) log = getenv("COLO_WIDESCREEN_LOG") != NULL;
    const u32 id = window ? rd32(window + 4) : 0;
    if (log && window && depth == 0) {
        static u32 seen[512];
        static int nseen;
        const u32 key = id << 20 ^ rd32(sprite + 0x50) ^ rd32(sprite + 0x54) * 3;   /* a window and where its sprite is */
        int known = 0;
        for (int i = 0; i < nseen; i++) known |= seen[i] == key;
        if (!known && nseen < 512) {
            seen[nseen++] = key;
            colo_log("widescreen: window %#x, layer %d, sprite at %d,%d size %dx%d\n", id, winSpriteGetLayerID(window, sprite),
                     (s16)rd16(sprite + 0x50), (s16)rd16(sprite + 0x52), (s16)rd16(sprite + 0x54), (s16)rd16(sprite + 0x56));
        }
    }
    gptr layer = 0;
    if (depth == 0 && window && hud_edges() && at_edges(id)) layer = GSgfxLayerFindByID(winSpriteGetLayerID(window, sprite));
    if (layer && rd32(XD_GSGFX_GPU_MODE) == 2 && !has_fifo(layer)) layer = 0;   /* no FIFO to mark: drawn in place */
    if (layer) mark(layer, 1);
    depth++;
    __real_winSpriteDraw(window, sprite);
    depth--;
    if (layer) mark(layer, 0);
}

/* 3D models in windows: the summary's, the PC's, the P*DA's and others (menuModel) are drawn by a camera of their own
 * into a 4:3 part of the screen (GScameraSetViewport), which the renderer keeps at its shape, as the 2D around it. Its
 * view widened with the frame's (host/mtx.c C_MTXPerspective), a model came out squeezed to 3/4 of its width at 16:9.
 * Only a camera that draws across the whole width widens: while the game loads a camera's projection, this says
 * whether the camera draws into a part of the screen (its clipping on, its own viewport set and narrower than the
 * frame: GScamera flags 1 and 2, as _cameraLoadClipping reads them). The camera the projection is for is the one given,
 * or else the active one; tools/link.py wraps the three ways in. */
enum { CAM_COBJ = 0x08, CAM_FLAGS = 0x123, COBJ_VIEWPORT_LEFT = 0x0C, COBJ_VIEWPORT_RIGHT = 0x10 };
static gptr loading;   /* the camera whose projection is being loaded, or 0 */
int colo_xd_camera_in_part(void)
{
    if (!loading || (rd8(loading + CAM_FLAGS) & 3) != 3 || !rd32(loading + CAM_COBJ)) return 0;
    const gptr cobj = rd32(loading + CAM_COBJ);
    return rdf32(cobj + COBJ_VIEWPORT_RIGHT) - rdf32(cobj + COBJ_VIEWPORT_LEFT) < 638.0f;
}
extern gptr GScameraGetActiveCamera(void);
extern void __real_GScameraLoadCameraMatrix(gptr camera, s32 layer);
void __wrap_GScameraLoadCameraMatrix(gptr camera, s32 layer)
{
    const gptr was = loading;
    loading = camera ? camera : GScameraGetActiveCamera();
    __real_GScameraLoadCameraMatrix(camera, layer);
    loading = was;
}
extern void __real_GScameraLoadActiveCameraMatrix(s32 layer);
void __wrap_GScameraLoadActiveCameraMatrix(s32 layer)
{
    const gptr was = loading;
    loading = GScameraGetActiveCamera();
    __real_GScameraLoadActiveCameraMatrix(layer);
    loading = was;
}
extern void __real_GScameraLoadProjection(gptr camera, gptr layer);
void __wrap_GScameraLoadProjection(gptr camera, gptr layer)
{
    const gptr was = loading;
    loading = camera;
    __real_GScameraLoadProjection(camera, layer);
    loading = was;
}

/* Where a wide frame's right edge is, as a column of XD's 2D (its sprite camera keeps the 4:3 frame in the middle, so
 * column x is drawn at x + the frame's extra width / 2): 640 on a 4:3 frame. The PC box's page turn uses it
 * (patches/series-xd/623-xd-pc-box-widescreen.patch). */
extern int GXPC_GetEfbWidth(void);
s32 colo_xd_wide_right(void)
{
    const int w = GXPC_GetEfbWidth();
    return w > 640 ? 320 + (w + 1) / 2 : 640;
}
#endif /* XD */
