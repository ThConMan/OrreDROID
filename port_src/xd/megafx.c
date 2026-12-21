/* The 3DS games' Mega Evolution effect about a Pokemon as it Mega Evolves: XD's glue for the player both games share
 * (port_src/megafx_core.inc has the player and the file; port_src/megafx.c is Colosseum's).
 *
 * The battle's Mega Evolution script starts it on the Pokemon's model, with the camera the Pokemon is drawn with
 * (host/gen6_mega.inc, colo_megafx_start: its ModelSequence's); the particle module's pre-update moves it on with the
 * steps the game's own particles take (through colo_pbrfx_update), and its render draws it in the pass of that camera
 * (none: the active camera's), in the particle link a model's particles have (through colo_pbrfx_has and
 * colo_pbrfx_draw).
 *
 * Compiled like game code (befix): the file and this file's own state are read and written as the console would. */
#include "dolphin/types.h"
#include "dolphin/gx/GXVert.h"

/* (GXGeometry.h's, which would bring its own prototypes of what the player declares) */
static inline void GXEnd(void) {}

extern void GSmodelUpdate(void* model);

#include "../megafx_core.inc"

/* _GSmodel (include/game/gsmodellayout.h): +0x00 flags (0x80 drawn from its JObj at +0x14), +0x0C its JObj */
static void* mfx_model_jobj(void* model) { return *(void**)((u8*)model + ((MU32(model, 0) & 0x80) ? 0x14 : 0x0C)); }
/* the model's place for this step (GSmodelUpdate: XD's GSmodelForceAnimTransformUpdate would run its animation again) */
static void mfx_model_matrices(void* model) { GSmodelUpdate(model); }

void colo_megafx_start(void* model, void* camera, u32 set) { mfx_start(model, camera, set); }
void colo_megafx_update(u32 steps) { mfx_update(steps); }
s32 colo_megafx_playing(void) { return mfx_any(); }
/* _particleRenderCamera's pass, in the particle link a model's particles have: the runs drawn with this pass's camera */
void colo_megafx_draw(void* cobj, void* dispCam) { mfx_draw(cobj, dispCam); }
