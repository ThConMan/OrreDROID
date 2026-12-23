/* The 3DS games' Mega Evolution effect about a Pokemon as it Mega Evolves: Colosseum's glue for the player both games
 * share (port_src/megafx_core.inc has the player and the file).
 *
 * The battle's Mega Evolution script starts it on the Pokemon's model (host/gen6_mega.inc, colo_megafx_start); each
 * step of the game's particles moves it on (gsParticleUpdate, through colo_pbrfx_update) and the particle pass of the
 * draw draws it (gsParticleDraw's, through colo_pbrfx_draw, in its first link's pass), with the pass's camera.
 *
 * Compiled like game code (befix): the file and this file's own state are read and written as the console would. */
#include "dolphin/types.h"
#include "dolphin/gx/GXVert.h"

extern void GSmodelForceAnimTransformUpdate(void* model);

#include "megafx_core.inc"

/* GSmodel: +0x00 flags (0x80 drawn from its second JObj), +0x08 its JObj, +0x0C its second */
static void* mfx_model_jobj(void* model) { return *(void**)((u8*)model + ((MU32(model, 0) & 0x80) ? 0x0C : 0x08)); }
/* the model's pose and place for this step, as GSpartGetTransform has them */
static void mfx_model_matrices(void* model) { GSmodelForceAnimTransformUpdate(model); }

/* A Primal reveal keeps the camera here after the jewel's particles have finished.
 * The run lives in the fixed pool, and the next transformation replaces it. */
static MfxRun* focus;
void colo_megafx_start(void* model, void* camera, u32 set) { (void)camera; focus = mfx_start(model, NULL, set); }
void colo_megafx_update(u32 steps) { mfx_update(steps); }
s32 colo_megafx_playing(void) { return mfx_any(); }
/* gsParticleDraw's particle pass (link: the pass's particle link): drawn once, in the first link's */
void colo_megafx_draw(u32 link)
{
    if (link == 0) mfx_draw(HSD_CObjGetCurrent(), NULL);
}

/* A hidden replacement model may not have its final world position until it
 * starts animating. Keep the camera on the effect's original position instead. */
void colo_megafx_focus(void)
{
    extern void cameraSetTargetExt(u32, u32, u32);
    extern u32 cameraSetTargetPosXYZ(f32, f32, f32);
    extern u32 cameraSetTargetOfsXYZ(f32, f32, f32);
    extern f32 colo_mega_primal_height(void);
    f32 height = colo_mega_primal_height();
    MfxRun* r = focus;
    if (!r) return;
    cameraSetTargetExt(0, (u32)-1, (u32)-1);   /* no model for cameraRefreshTargetPos */
    cameraSetTargetPosXYZ(r->feet[0], r->feet[1], r->feet[2]);
    cameraSetTargetOfsXYZ(0.0f, height > 0.0f ? height : r->middle[1] - r->feet[1], 0.0f);
}
