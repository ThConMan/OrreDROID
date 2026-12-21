/* Battle Revolution's own fire, gas and sparkles on its models, played as Battle Revolution plays them: XD's glue for
 * the player both games share (port_src/pbrfx_core.inc has the player and the format; port_src/pbrfx.c is
 * Colosseum's).
 *
 * patches/series-xd/420-xd-pbr-particles.patch: GSparticleLoad takes a model's PBRX section as a bank of its own (one
 * of the game's banks, its data the section, no generators), GSmodelLinkToGSparticleBank tells the player which model
 * it is on (colo_pbrfx_link), and _particleJObjCallback passes it the keys of the model's animation (colo_pbrfx_key).
 * The particle module's pre-update plays it (colo_pbrfx_update) with the steps the game's own particles take, whole
 * retraces of 1/60 s (at 120 fps, one every other frame), and its render draws it where the game's own are drawn:
 * with the particle link XD gives a model's particles (the first, in layer 2) and the camera of its bank
 * (GSparticleBankSetCamera: a battle Pokemon's is its model's camera; none, the active camera), after psDispParticles
 * and before the layer's state is invalidated (colo_pbrfx_has, colo_pbrfx_draw).
 *
 * Compiled like game code (befix): the files and this file's own state are read and written as the console would. */
#include "dolphin/types.h"
#include "dolphin/gx/GXVert.h"

/* (XD's units each have their own; these are the C library's) */
extern double sqrt(double x);
extern double sin(double x);
extern double cos(double x);
extern double acos(double x);
static f32 pbrfx_sqrtf(f32 x) { return (f32)sqrt((double)x); }
static f32 pbrfx_sinf(f32 x) { return (f32)sin((double)x); }
static f32 pbrfx_cosf(f32 x) { return (f32)cos((double)x); }
static f32 pbrfx_acosf(f32 x) { return (f32)acos((double)(x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x)); }
#define sqrtf pbrfx_sqrtf
#define sinf pbrfx_sinf
#define cosf pbrfx_cosf
#define acosf pbrfx_acosf

/* (GXGeometry.h's, which would bring its own prototypes of what the player declares) */
static inline void GXEnd(void) {}

extern void* GSmodelGetLinkedGSparticleBank(void* model);
extern void GSmodelUpdate(void* model);

#include "../pbrfx_core.inc"

extern s32 colo_megafx_playing(void);
extern void colo_megafx_draw(void* cobj, void* dispCam);

/* _GSmodel (include/game/gsmodellayout.h): +0x00 flags (0x80 drawn from its JObj at +0x14), +0x0C its JObj.
 * _GSparticleBank: +0x00 active, +0x08 its data (the file), +0x10 its camera (a GScamera). GScamera: +0x08 its cobj. */
#define BANK_CAMERA(b) (*(void**)((u8*)(b) + 0x10))
#define CAMERA_COBJ(c) (*(void**)((u8*)(c) + 0x08))

static void* model_jobj(void* model) { return *(void**)((u8*)model + ((MODEL_FLAGS(model) & 0x80) ? 0x14 : 0x0C)); }
static u8* bank_file(void* bank) { return *(u8**)((u8*)bank + 8); }
/* (a freed bank's place is taken by the next one loaded, so the file is checked too) */
static s32 fx_shown(Fx* fx)
{
    return (MODEL_FLAGS(fx->model) & 1) && GSmodelGetLinkedGSparticleBank(fx->model) == fx->bank && U8(fx->bank, 0) &&
           bank_file(fx->bank) == fx->section;
}
/* the model's place and attachments for this step, as GSpartGetTransform has them (GSmodelUpdate: XD's
 * GSmodelForceAnimTransformUpdate would run its animation again) */
static void model_matrices(void* model) { GSmodelUpdate(model); }

/* (fx_live: the model may have gone since the last step, its files with it) */
static s32 drawn(Fx* fx, u32 link) { return (link & 1) && fx_live(fx) && (MODEL_FLAGS(fx->model) & 2); }

/* _particleRender: 1 when there is something to draw in the particle link's pass, though the game has none of its own */
s32 colo_pbrfx_has(u32 link)
{
    u32 i, n;
    for (i = 0; i < MAX_FX; i++)
        if (drawn(&fxs[i], link))
            for (n = 0; n < fxs[i].count; n++)
                if (fxs[i].node[n].root && !fxs[i].node[n].hidden) return 1;
    return (link & 1) && colo_megafx_playing();   /* the Mega Evolution effect (port_src/xd/megafx.c) */
}

/* _particleRenderCamera, after psDispParticles: the effects of the banks with this pass's camera (none: the active
 * camera's pass), drawn with the camera whose projection the pass loaded */
void colo_pbrfx_draw(u32 link, void* camera, void* dispCam)
{
    u32 i;
    if (!camera || !CAMERA_COBJ(camera)) return;
    for (i = 0; i < MAX_FX; i++) {
        Fx* fx = &fxs[i];
        if (!drawn(fx, link) || BANK_CAMERA(fx->bank) != dispCam) continue;
        draw_fx(fx, CAMERA_COBJ(camera));
    }
    draw_done();
    if (link & 1) colo_megafx_draw(CAMERA_COBJ(camera), dispCam);   /* the Mega Evolution effect, in the same pass */
}
