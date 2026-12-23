/* Shadow aura (the launcher's Gameplay switch; off unless COLO_SHADOW_AURA=1), both games: a Shadow Pokemon's black aura
 * stays on it for the whole battle once the player knows it is one, instead of only when Rui (or the Snag Machine) first
 * sees it and in Hyper Mode. Off, the game shows it as it always has. The aura is played by the game's own code:
 * port_src/shadowaura.c (Colosseum) and port_src/xd/shadowaura.cpp (XD); here are its switch and its random numbers.
 *
 * The aura is only a picture, so it rolls from a generator of its own: all the game's random numbers come from one seed
 * (HSD_Rand's, which Colosseum's battle shares through GSrand and XD's battle draws from directly), and particles roll as
 * they move. While the aura starts its effects (colo_shadow_aura_rolls_begin/end) the seed is swapped for the aura's, and
 * every particle generator made then is noted by its family (its idnum, which the particles it makes and the generators
 * they make keep); each retrace's particle step swaps the seed for those too (colo_shadow_aura_family_begin/end, around the
 * game's own step of each one). So a battle rolls the same numbers with
 * the aura on or off. XD's sequences use its own particle engine instead, whose generators are instances noted the same
 * way (colo_shadow_aura_inst_*). COLO_SHADOW_AURA_LOG=1 logs what it does. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

static int env_on(const char* name)
{
    const char* e = getenv(name);
    return e && *e && strcmp(e, "0") != 0;
}

s32 colo_shadow_aura_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("COLO_SHADOW_AURA");
        on = e && *e && strcmp(e, "0") != 0;
        if (on) colo_log("shadow aura: on\n");
    }
    return on;
}

static int log_on(void)
{
    static int on = -1;
    if (on < 0) on = env_on("COLO_SHADOW_AURA_LOG");
    return on;
}

void colo_shadow_aura_note(u32 what, u32 a, u32 b, u32 c)
{
    if (!log_on()) return;
    switch (what) {
    case 1: colo_log("shadow aura: loaded on owner %u (resource %u/%u)\n", a, b, c); break;
    case 2: colo_log("shadow aura: owner %u over again at %u (stopping/live %x)\n", a, b, c); break;
    case 3: colo_log("shadow aura: owner %u on\n", a); break;
    case 4: colo_log("shadow aura: owner %u off (wanted %u, flags %x)\n", a, b, c); break;
    case 5: colo_log("shadow aura: loaded\n"); break;
    case 0x100: colo_log("shadow aura: sequence flags %08x kind %u camera %u\n", a, b, c); break;
    case 0x101: colo_log("shadow aura:   entry kind %u res %u start %u len %u data %08x\n", a & 0xFF, a >> 8, b & 0xFFFF, b >> 16, c); break;
    default: colo_log("shadow aura: %u %x %x %x\n", what, a, b, c); break;
    }
}

/* the aura's own seed, swapped in for the game's while it rolls */
static u32 aura_seed = 0x5AD0A0A4u;
static int depth;
static void swap_seed(void)
{
    const gptr seed = rd32(GAME_RAND_SEED_PTR);
    const u32 game = rd32(seed);
    wr32(seed, aura_seed);
    aura_seed = game;
}

/* the generator families the aura made, each with the retrace it was last stepped on. A family's id is the game's
 * (psGeneratorAlloc counts them up from 0x100, wrapping at 0xFFFF). The aura makes six every few seconds, so the last
 * ones are all it can still have particles of; one not stepped for 20 seconds has none left, and is forgotten, so the
 * game's own generators never come to an id of the aura's when the count wraps. */
enum { FAMILIES = 128, FORGET = 1200 };
static struct { u16 id; u32 seen; } families[FAMILIES];
static u32 next_family;
static int stepping;   /* in one of the aura's generators' or particles' steps, not the aura's own */
extern u32 colo_retrace_count(void);

static int family_find(u32 id)
{
    if (id == 0 || next_family == 0) return -1;
    const u32 now = colo_retrace_count();
    for (int i = 0; i < FAMILIES; i++) {
        if (families[i].id != (u16)id) continue;
        if (now - families[i].seen > FORGET) { families[i].id = 0; return -1; }
        return i;
    }
    return -1;
}

/* around what the aura starts itself (port_src/shadowaura.c): its rolls, and the generators made then are its */
u32 colo_shadow_aura_rolls_begin(void)
{
    if (depth++ == 0) swap_seed();
    return 1;
}
void colo_shadow_aura_rolls_end(u32 own)
{
    if (own && --depth == 0) swap_seed();
}

/* a generator just made (psGeneratorAlloc): one of the aura's own if the aura is starting it. A generator one of its
 * particles makes takes that particle's family once made (psinterpret.c), so it needs no note of its own. */
void colo_shadow_aura_gen_made(u32 id)
{
    { extern void colo_follower_gen_made(u32 id); colo_follower_gen_made(id); }   /* (host/follower.c's, which roll here too) */
    if (depth == 0 || stepping || id == 0 || family_find(id) >= 0) return;
    const u32 i = next_family++ % FAMILIES;
    families[i].id = (u16)id;
    families[i].seen = colo_retrace_count();
}

/* around one generator's or one particle's step (psExecGenerator, psInterpretParticles): the aura's roll from its seed */
u32 colo_shadow_aura_family_begin(u32 id)
{
    if (depth != 0) return 0;
    const int i = family_find(id);
    if (i < 0) return 0;
    families[i].seen = colo_retrace_count();
    stepping = 1;
    return colo_shadow_aura_rolls_begin();
}
void colo_shadow_aura_family_end(u32 own)
{
    if (!own) return;
    colo_shadow_aura_rolls_end(own);
    stepping = 0;
}

/* XD's own particle engine (peBank, the one XD's sequences use): each generator is an instance of its own, made by
 * peBankCreate and stepped by particleEngineUpdate. One made while the aura starts it is the aura's until freed. */
enum { INSTANCES = 64 };
static gptr instances[INSTANCES];

static int instance_find(gptr bank)
{
    for (int i = 0; i < INSTANCES; i++)
        if (instances[i] == bank) return i;
    return -1;
}

void colo_shadow_aura_inst_made(gptr bank)
{
    if (depth == 0 || stepping || bank == 0 || instance_find(bank) >= 0) return;
    int i = instance_find(0);
    if (i < 0) return;   /* (the aura has at most a few dozen) */
    instances[i] = bank;
    if (log_on()) colo_log("shadow aura: emitter %08x\n", bank);
}

void colo_shadow_aura_inst_gone(gptr bank)
{
    const int i = bank ? instance_find(bank) : -1;
    if (i >= 0) instances[i] = 0;
}

u32 colo_shadow_aura_inst_begin(gptr bank)
{
    if (depth != 0 || bank == 0 || instance_find(bank) < 0) return 0;
    stepping = 1;
    return colo_shadow_aura_rolls_begin();
}
