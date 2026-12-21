/* Battle Revolution's own fire, gas and sparkles on its models, played as Battle Revolution plays them: Colosseum's
 * glue for the player both games share (port_src/pbrfx_core.inc has the player and the format).
 *
 * gsParticleBankLoad takes a model's PBRX section as a bank of its own (one of the game's banks, its file the section,
 * no generators), GSmodelLinkToGSparticleBank tells the player which model it is on (colo_pbrfx_link),
 * gsParticlePtclHook passes it the keys of the model's animation (colo_pbrfx_key), and each retrace's particle step
 * (gsParticleUpdate) and the particle pass of the draw (gsParticleDraw) play and draw it (colo_pbrfx_update,
 * colo_pbrfx_draw): patches/series/280-pbr-particles.patch. Each retrace step is 1/60 s, as in Battle Revolution at
 * 60 Hz.
 *
 * Compiled like game code (befix): the files and this file's own state are read and written as the console would. */
#include "dolphin/types.h"
#include "dolphin/gx/GX.h"
#include "dolphin/gx/GXVert.h"
#include "crt/math_ppc.h"

extern void GSmodelForceAnimTransformUpdate(void* model);
extern u32 fn_800E3CBC(void* model);   /* the model's particle link: 1 with its particle texture stage flag */

#include "pbrfx_core.inc"

extern void colo_megafx_draw(u32 link);

/* GSmodel: +0x00 flags (0x80 drawn from its second JObj), +0x08 its JObj, +0x0C its second, +0x144 its linked
 * particle bank. A bank: +0x00 active, +0x04 its file. */
#define MODEL_BANK(m) (*(void**)((u8*)(m) + 0x144))

static void* model_jobj(void* model) { return *(void**)((u8*)model + ((MODEL_FLAGS(model) & 0x80) ? 0x0C : 0x08)); }
static u8* bank_file(void* bank) { return *(u8**)((u8*)bank + 4); }
static s32 fx_shown(Fx* fx)
{
    /* (a freed bank's place is taken by the next one loaded, so the file is checked too) */
    return (MODEL_FLAGS(fx->model) & 1) && MODEL_BANK(fx->model) == fx->bank && U8(fx->bank, 0) &&
           bank_file(fx->bank) == fx->section;
}
/* the model's pose and place for this step, as GSpartGetTransform has them */
static void model_matrices(void* model) { GSmodelForceAnimTransformUpdate(model); }

/* the particle pass (gsParticleDraw's 0x2000, after the game's own): link is the pass's particle link */
void colo_pbrfx_draw(u32 link)
{
    u32 i;
    for (i = 0; i < MAX_FX; i++) {
        Fx* fx = &fxs[i];
        /* (fx_live: the model may have gone since the last step, its files with it) */
        if (!fx_live(fx) || !(MODEL_FLAGS(fx->model) & 2) || ((fn_800E3CBC(fx->model) & 0xFF) != 0) != (link != 0)) continue;
        draw_fx(fx, HSD_CObjGetCurrent());
    }
    draw_done();
    colo_megafx_draw(link);   /* the Mega Evolution effect, in the same pass (port_src/megafx.c) */
}
