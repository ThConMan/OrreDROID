/* GX for the port: sms_gx (GX/GD over OpenGL or Vulkan) with the game's memory model.
 * Everything sms_gx reads from game memory (display lists, textures, vertex arrays)
 * is big-endian, which it handles; the API calls that pass matrices or structs by
 * pointer get the values converted here (colo_GX* wrappers, renamed in the game
 * objects by tools/link.py). */
#include "colo.h"
#include <stdlib.h>
#include <stdio.h>
#include <sms_gx/gx_pc.h>
#if COLO_XD
#include "xd/shader_keys.inc"
#include "xd/pipe_recipes.inc"
#else
#include "shader_keys.inc"
#include "pipe_recipes.inc"
#endif

extern "C" {
void colo_gx_invalidate(gptr addr, u32 len) { if (len) GXPC_InvalidateRange(G(addr), len); }
void colo_wgpipe_i8(u8 v) { GXPC_Write8(v); }
void colo_wgpipe_i16(u16 v) { GXPC_Write16(v); }
void colo_wgpipe_i32(u32 v) { GXPC_Write32(v); }
void colo_wgpipe_i64(u64 v) { GXPC_Write32((u32)(v >> 32)); GXPC_Write32((u32)v); }
u8 colo_mmio_read8(u32 a) { return *(volatile u8*)G(a); }
u16 colo_mmio_read16(u32 a) { return __builtin_bswap16(*(volatile u16*)G(a)); }
u32 colo_mmio_read32(u32 a) { return __builtin_bswap32(*(volatile u32*)G(a)); }
void colo_mmio_write8(u32 a, u8 v) { *(volatile u8*)G(a) = v; }
void colo_mmio_write16(u32 a, u16 v) { *(volatile u16*)G(a) = __builtin_bswap16(v); }
void colo_mmio_write32(u32 a, u32 v) { *(volatile u32*)G(a) = __builtin_bswap32(v); }

void colo_platform_init(void)
{
    GXPC_SetDefaultArrayBigEndian(1);
    GXPC_SetWindowTitle(GAME_TITLE);
    /* COLO_WIDESCREEN=16:9 (or 16:10, 21:9, ...): a wider picture. The renderer widens the view of
     * each full-screen 3D draw, stretches fades across the width and keeps 2D artwork (menus,
     * messages, movies) centred at its own shape. auto is as wide as the window, whatever its
     * shape (no side bars on a maximised window or a 16:10 or ultrawide display); the window
     * opens at 16:9 */
    if (const char* w = getenv("COLO_WIDESCREEN")) {
        float a = 0, b = 0;
        if (!strcmp(w, "auto")) {
            a = 16; b = 9;
            GXPC_SetWidescreenAuto(1);
        }
        if ((a > 0 || sscanf(w, "%f:%f", &a, &b) == 2) && a > 0 && b > 0) GXPC_SetWidescreen(a / b * 3.0f / 4.0f);
    }
#if COLO_XD
    /* XD lays its menu panels and bars from the 4:3 frame's edges: in widescreen they go on to the wide frame's
     * (host/widescreen.c) */
    GXPC_SetEdgeFill2D(1);
    /* The XD texture pack's image of the menus' gradient strip (16x193: a column per gradient, stretched across the
     * screen; the summary screen's corner shading is one) blends its columns, which drew dark blocks in the summary
     * screen's bottom right corner. The game's own is used; the pack tool leaves it out now (texall.py LEAVE_OUT). */
    GXPC_SkipPackTexture("tex1_16x193_3bb72f989ff90b70_6");
    /* The opening's ship scene (and wherever else they are drawn): the 2026.11.12 pack's images of the sea's three
     * noise textures have dark cracks the upscaler drew into them (the sea looked like rough rock), those of the
     * helicopters' searchlight glows (quarter glows, drawn mirrored) lost their soft falloff and needle and gained a
     * hard ring and a seam, and Shadow Lugia's shadow got a hard edge. The game's own are used, as on the console;
     * the pack tool leaves them out now (texall.py LEAVE_OUT). */
    static const char* const kSoftXD[] = {
        "tex1_256x256_fff55c532b52b5dd_14", "tex1_256x256_m_fff55c532b52b5dd_14",   /* the sea */
        "tex1_256x256_29edb9b5db949cd6_14", "tex1_256x256_m_29edb9b5db949cd6_14", "tex1_128x128_804b0199436fd0ec_1",
        "tex1_128x128_a3ac2674f50a4060_1", "tex1_128x128_36553f6d6f6a0443_1",      /* searchlight glows */
        "tex1_128x128_39a2154bfb76600a_1", "tex1_128x128_0f28d40b050e3138_1",
        "tex1_256x256_8a56e4a8b1914287_1",                                          /* Shadow Lugia's shadow */
    };
    for (const char* name : kSoftXD) GXPC_SkipPackTexture(name);
#endif
    /* The 2026.11.19 Battle Revolution HD texture pack has AI-upscaled images of Skarmory's 16x16 I4 reflection map
     * (normal and shiny, encoded as CMPR before converter version 21 so --smooth-intensity missed them): the model
     * hardened its soft gradient into sharp black and white bands across Skarmory's body. The model's own is used;
     * texall.py leaves them out now too (LEAVE_OUT). */
    GXPC_SkipPackTexture("tex1_16x16_717eea048ee42e15_14");
    GXPC_SkipPackTexture("tex1_16x16_0593ec5492254be8_14");
    /* The shader programs this game is known to draw with, for the shader warm-up (colo_shader_warmup_frame) */
    GXPC_SetShaderKeys(kWarmLayout, kWarmKeySize, kWarmFormat, kWarmKeys, sizeof kWarmKeys);
    GXPC_SetPipelineRecipes(COLO_XD ? "xd" : "colosseum", kPipeRecipes, sizeof kPipeRecipes);
}
/* The shader warm-up: sms_gx compiles the programs a floor is known to draw with as it loads, instead of each the
 * first time a draw needs it (the stutter of a place's first seconds, on a computer's first run). On Vulkan and Metal
 * it also compiles the whole list in the background from the first frame on. Called once a frame, between frames:
 * from VIWaitForRetrace (Colosseum) and GSgfxRender (XD, host/xd/presence.c). Before the floor manager starts it
 * is the boot stage (the logos, the title, the menus). GXPC_PrepareShaders is shaders only: HD textures load as
 * they did. The list (host/shader_keys.inc, host/xd/shader_keys.inc) is made by tools/gx/shader_keys.py from runs
 * with SMS_GX_SHADER_KEYS, which records each program under the floor named here. */
#if COLO_XD
#define FLOOR_MANAGER 0x804EB150u   /* _floorManager: 0 until the floor manager starts (as host/xd/presence.c) */
extern s32 GSfloorGetCurrent(void);
static u32 current_floor(void) { s32 f = rd32(FLOOR_MANAGER) ? GSfloorGetCurrent() : 0; return f > 0 ? (u32)f : 0; }
#else
#define FLOOR_CONTEXT 0x8047ACC8u   /* the floor manager's context, 0 until it starts (as host/presence.c) */
extern u32 std092_getCurrentRoomID(void);
static u32 current_floor(void) { return rd32(FLOOR_CONTEXT) ? std092_getCurrentRoomID() : 0; }
#endif
void colo_shader_warmup_frame(void)
{
    static int started;
    static u32 last;
    if (!started) { started = 1; GXPC_PrepareShaders(GXPC_STAGE_BOOT); }
    u32 floor = current_floor() & 0xFFFF;
    if (floor && floor != GXPC_STAGE_BOOT && floor != last) GXPC_PrepareShaders((int)floor);
    if (floor) last = floor;
    extern void colo_hdtext_frame(void);   /* (host/hdtext.c) */
    colo_hdtext_frame();
}
/* the battle status panels and the title's portraits at the screen edges (host/widescreen.c),
 * as the frame's recorded drawing reaches them */
void colo_edge_anchor(u32 on) { GXPC_SetEdgeAnchor2D(on != 0); }
}
