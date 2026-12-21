/* Battle lighting, the launcher's setting (COLO_BATTLE_LIGHT, on unless 0): in a battle, the lights that shine on
 * the Pokemon from behind them come from the front instead, and every light is 15% brighter.
 *
 * A battle stage lights its models (the Pokemon and the trainers; the stage itself is drawn unlit) with lights far
 * away in fixed directions. Colosseum's stadium has two main ones at half strength, both high overhead (about 55
 * degrees up): one above and in front of the camera on its left, the other above and behind the Pokemon on the
 * right, and two dim fills (front right, back left). So the tops of the models get almost all the light, a side
 * facing the camera about 38% of it, and half of the main light falls on their backs: faces and fronts look dark,
 * the Generation 5 and 6 models' most of all. With the lights behind brought to the front (their depth in view space
 * turned round, so they stay as high and as far to the side) and all of them a little brighter, a model's front is
 * lit and its shading falls to its sides and back. The same frames compared at 0%, 10%, 15% and 30%: 15% keeps the
 * shading and loses the murk.
 *
 * The lights are changed as they are loaded (GXPC_SetLightHook): HSD sets each one up in view space every frame
 * (HSD_LObjSetup), an infinite light as a point about a million units away, so a light behind is one whose position
 * is that far and its Z below 0. Only those (attenuation 1, 0, 0: diffuse lights, not the specular lights made from
 * them) are turned round. Outside a battle nothing changes. Colosseum and XD alike.
 */
#include "colo.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define BRIGHTER 1.15f
#define FAR_AWAY 1e7f   /* HSD puts an infinite light about 1e6 to 1e9 units away; local lights are within a few hundred */

extern void GXPC_SetLightHook(void (*hook)(int light, uint32_t words[16]));   /* sms_gx/gx_pc.h */

static int setting = -1;    /* -1 not read yet, 0 off, 1 on */
static volatile int active; /* this frame is a battle's */

static float as_float(uint32_t w) { float f; memcpy(&f, &w, 4); return f; }
static uint32_t as_word(float f) { uint32_t w; memcpy(&w, &f, 4); return w; }

static void light_loaded(int light, uint32_t w[16])
{
    (void)light;
    if (!active) return;
    float x = as_float(w[10]), y = as_float(w[11]), z = as_float(w[12]);
    if (z < 0 && sqrtf(x * x + y * y + z * z) > FAR_AWAY && as_float(w[4]) == 1.0f && as_float(w[7]) == 1.0f)
        w[12] = as_word(-z);
    uint32_t c = w[3], out = c & 0xFF;   /* RGBA, red in the top byte: the three colours, not alpha */
    for (int shift = 8; shift < 32; shift += 8) {
        float v = (float)((c >> shift) & 0xFF) * BRIGHTER;
        out |= (uint32_t)(v > 255.0f ? 255.0f : v) << shift;
    }
    w[3] = out;
}

#if COLO_XD
extern int colo_gsthread_entry_running(gptr entry);
#define FIGHT_MAIN 0x801EEFC4u   /* fightMain: the battle's GS thread */
static int in_battle(void) { return colo_gsthread_entry_running(FIGHT_MAIN); }
#else
extern u8 fightIsBattleActive(void);
static int in_battle(void) { return fightIsBattleActive() != 0; }
#endif

/* Once a frame, on the game's thread (host/vi.c; XD: host/xd/presence.c) */
void colo_battle_light_frame(void)
{
    if (setting < 0) {
        const char* e = getenv("COLO_BATTLE_LIGHT");
        setting = !(e && e[0] == '0');
        if (setting) GXPC_SetLightHook(light_loaded);
    }
    active = setting && in_battle();
}
