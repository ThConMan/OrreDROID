/* Pokemon follow: a party Pokemon (the first by default, or any chosen with FOLLOW in the Party menu) walks after the
 * player in the field, in both games. Off unless COLO_FOLLOWER=1 (the launcher's switch), and on and off live from the
 * in-game Settings (host/settings.c).
 *
 * It is a model of its own and nothing more: a GSmodel, as the engine's other models are, which the game's people,
 * collision, scripts and saves never hear of. So nothing collides with it and it collides with nothing. Once a frame,
 * after the game has moved everyone and before it draws (Colosseum: GSmodelApplyAll; XD: GSgfxRender, both wrapped by
 * tools/link.py), colo_follower_frame places it.
 *
 * Which model: the one the summary and battles show for that Pokemon (colo_battle_pkx: the disc's, a pack's, a Battle
 * Revolution or 3DS one; host/pokemonlook.c's form or female model; shiny colours as the model loader gives them), with
 * the particles the model has (Charizard's flame, Gastly's gas). Not the battle's own model sequence (fn_801DE190, XD's
 * ModelSequence): a sequence belongs to the battle system's list, which each battle, summary screen and evolution makes
 * again from nothing, keeps the model's whole file in the game's heap, and rolls the game's random numbers to blink.
 * Spinda's spots are the sequence's, so a following Spinda has none.
 *
 * Its clips: the model's own battle idle, and a walk and a run from the launcher's file (COLO_POKEMON_WALKS), whose
 * AnimJoint trees fit the model's joints and are found by a hash of them (walks_find has the format). They go in an
 * animation list of ours ({idle, walk, run, stand}) in a model set of ours; the model's joints, meshes and textures are the
 * file's. One without clips keeps its idle and bobs as it moves. The engine's own animation blending makes a second
 * copy of the model (two more in Colosseum), drawn in its place without the shiny colours, so a change of clip is
 * blended here instead: pose() eases the joints from where they were to where the new clip has them, after the engine
 * has animated them (Colosseum: after GSmodelApplyAll; XD: modelApplyAnimation, wrapped).
 *
 * Memory. The model's file is read once (a lead's: lead_read) and kept in the host's memory. Colosseum's copy for the
 * game is in memory of the port's, outside the game's heaps (colo_low_alloc, one buffer, reused). XD's GPU reads only
 * the console's memory, so there it is in the floor heap while the model is out. What the engine makes of it (joints,
 * meshes, materials, animations) is in the games' heaps in both, so the model is let go before anything heavy loads:
 * at every floor change, battle and menu floor (colo_follower_floor_down, from psRemoveParticle, which the floor
 * managers call as a floor's files go), and it isn't loaded where the heaps are short (room()), which is logged.
 *
 * Where: a trail of where the player has been; it stands GAP behind on it, eased, so it stops when the player does.
 * Heights are the trail's. On a floor just entered it stands behind the player if there's floor there at their height
 * and no wall between; else it comes out of where they stood as they walk on. Where a floor carries the player (a
 * lift), the trail and the Pokemon are carried too. A player who turns back walks through it, and it waits. Behind a
 * partner (Rui, Jovi) who follows the player, it goes behind them. Its size: follower_scale.
 *
 * Shown on field floors only, while the player's model is. Talking to people it stays by; in a scene with a camera of its
 * own it goes in (the scene's people stand where it might), as it does while it's right before the camera.
 *
 * Nothing of the game's is written, and its random numbers aren't drawn: the particles roll from the Shadow aura's own
 * (host/shadowaura.c; colo_follower_rolls_begin, patches/series/930 and series-xd/930).
 *
 * Test aids: COLO_FOLLOWER_LOG=1 logs (=2: every 30 frames where everyone is), COLO_FOLLOWER_HEAP=1 the heaps as it
 * loads and goes; COLO_FOLLOWER_SHINY=1 shows a shiny one's colours; COLO_FOLLOWER_TOUR: lead_now. */
#include "colo.h"
#include "partymoves.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#define mkdir(p, m) mkdir(p)
#endif

/* ---- the game ---- */

extern s32 HSD_ArchiveParse(gptr archive, gptr src, u32 size);
extern gptr HSD_ArchiveGetPublicAddress(gptr archive, gptr name);
extern gptr GSmodelLoad(gptr set, gptr header, gptr bound);
extern void GSmodelFree(gptr model);
extern void GSmodelSetVisibility(gptr model, u32 visible);
extern u32 GSmodelGetVisibility(gptr model);
extern void GSmodelSetPosition(gptr model, gptr vec);
extern void GSmodelGetPosition(gptr model, gptr vec);
extern void GSmodelSetRotation(gptr model, gptr vec);
extern void GSmodelGetRotation(gptr model, gptr vec);
extern void GSmodelSetScale(gptr model, gptr vec);
extern void GSmodelSetAnimIndex(gptr model, s32 index);
extern void GSmodelSetAnimFrame(gptr model, f32 frame);
extern f32 GSmodelGetAnimFrame(gptr model);
extern void GSmodelSetAnimRate(gptr model, f32 rate);
extern void GSmodelSetAnimType(gptr model, s32 type);
extern void GSmodelStartAnimation(gptr model);
extern void GSmodelLinkTexAnimToAnim(gptr model, u32 link);
extern void GSmodelSetTexAnimIndex(gptr model, s32 index);
extern void GSmodelSetTexAnimRate(gptr model, f32 rate);
extern void GSmodelSetTexAnimType(gptr model, s32 type);
extern void GSmodelStartTexAnimation(gptr model);
extern void GSmodelSetBoundCheck(gptr model, u32 on);
extern void GSmodelSetShadowFlags(gptr model, u32 flags);
extern void GSmodelSetShadowLight(gptr model, gptr light);
extern void GSmodelSetShadowSurface(gptr model, s32 count, gptr surfaces);
extern void GSmodelLinkToGSparticleBank(gptr model, gptr bank);
extern void GSmodelSetGSparticleLinkAttachMode(gptr model, u32 mode);
extern gptr GSresGetResource(u32 group, u32 id);
extern u32 GScolsys2WalkGetLayer(gptr pos, gptr layer, gptr sub);
extern s32 GScolsys2HitNpcCollision(gptr start, gptr end, f32 radius, gptr hit);
extern gptr floorDataBiosGetCurrentPtr(void);
extern u32 floorDataBiosGetShadowLightID(gptr floor);
extern s32 floorDataBiosGetShadowReciveNum(gptr floor);
extern u32 floorDataBiosGetShadowReciveID(gptr floor, u32 layer);
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 slot);
extern u16 pokemonBiosGetPokemonDataId(gptr pokemon);
extern u8 pokemonCheckValid(gptr pokemon);
extern u8 pokemonBiosGetTamagoFlag(gptr pokemon);
extern u32 pokemonCheckRare(gptr pokemon);
extern u32 pokemonGetStatus(gptr pokemon, s32 a, s32 what, s32 b);
extern u32 colo_pokemon_look(gptr pokemon, u32 species, u32 model);
extern u8* colo_battle_pkx(u32 id, int rare, u32 rnd, int* own_shiny, u32* out_n);
extern void DCFlushRange(gptr a, u32 n);
extern gptr GScameraGetActiveCamera(void);
extern u32 colo_retrace_count(void);

#if COLO_XD
extern void GSmodelEnableColorSwap(gptr model, gptr channels);
extern void GSmodelEnableModulation(gptr model, gptr color);
extern void GSmodelDisableColorSwap(gptr model);
extern void GSmodelDisableModulation(gptr model);
extern void GSmodelSetSkipFractionalFramesFlag(gptr model, u32 on);
extern void GSmodelRemoveRootJointAnimation(gptr model);
extern gptr GSparticleLoad(gptr data);
extern void GSparticleFree(gptr bank);
extern gptr GSmemAllocHeap(s32 heap, u32 size);
extern void GSmemFreeHeap(s32 heap, gptr p);
extern s32 GScolsys2WalkGetHeight(gptr pos, gptr hits);
extern u32 floorGetCurrentGroupID(void);
extern u32 GSfloorGetCurrent(void);
extern s32 floorGetFloorState(void);
extern u32 fightIsFight(void);
extern f32 GSgfxVideoGetLastRenderTime(void);
extern void GScameraGetPosition(gptr camera, gptr vec);
extern void HSD_JObjSetMtxDirtySub(gptr jobj);
extern int colo_xd_free_to_walk(void);
extern u8 cameraGetType(void);
#define FLOOR_HEAP 0x804EA6E8u      /* g_hFloorHeap */
#define HEAP_ARRAY 0x804EAA80u      /* its descriptor is 0x30 bytes: the free list at 4 (next 4, size 8) */
#define HEAP_DESC 0x30u
#define SHADOW_LIGHTS 0x804EBBE8u   /* shadowLight: [0] the party's, [1] everyone else's */
#define MODEL_JOBJ 0x0Cu            /* _GSmodel's jobj */
#define FLOORDATA_PTR 0x804E8A34u
#define FLOORDATA_NUM_PTR 0x804E8A30u
#define FLOOR_MANAGER 0x804EB150u   /* _floorManager: 0 until the floor manager starts */
#define DPTCL_CALLBACK 0x804EBA38u  /* dptcl_callback: what a particle key of an animation calls */
#define jobj_set_dirty HSD_JObjSetMtxDirtySub
#define walk_heights GScolsys2WalkGetHeight
#define current_group floorGetCurrentGroupID
#else
extern void GSmodelEnableColorSwap(gptr model, s32 r, s32 g, s32 b, s32 a);
extern void GSmodelEnableModulation(gptr model, gptr color);
extern void GSmodelDisableColorSwap(gptr model);
extern void GSmodelDisableModulation(gptr model);
extern gptr gsParticleBankLoad(gptr data);
extern void gsParticleKillAll(gptr bank);
extern void gsParticlePtclHook(u32 a, u32 bank, u32 id, gptr jobj);
extern s32 fn_8010E138(gptr pos, gptr hits);   /* the floor's heights under a point: count, 12-byte hits (XD's GScolsys2WalkGetHeight) */
extern u32 std093_getCurrentGroupID(void);
extern u32 std092_getCurrentRoomID(void);
extern gptr floorDataBiosGetPtr(u32 floor);
extern u8 fightIsBattleActive(void);
extern void fn_800E3B44(gptr model, u32 on);   /* animate out of view too (its particles go on) */
extern void HSD_CObjGetEyePosition(gptr cobj, gptr out);
extern void fn_8019D620(gptr jobj);            /* HSD_JObjSetMtxDirtySub */
extern u32 GSscene_GetMode(void);
extern int colo_field_free_to_walk(void);      /* host/cheathooks.c */
extern float colo_frame_half_step(void);
#define SHADOW_LIGHTS 0x8047B1F0u   /* lbl_8047B1F0: [0] the party's, [1] everyone else's */
#define MODEL_JOBJ 0x08u
#define MODEL_BOUND 0x4Cu           /* its box: the least at 0x10, the most at 0x1C */
#define MODELS 0x8047AB74u          /* the GSmodel table, its count at +4; 0x170 bytes each, bit 0 of the first word in use */
#define MODEL_SIZE 0x170u
#define HERO_MOVE 0x80426BD0u       /* lbl_80426BD0: +0 the leader, 0 (Wes) or 1 (Rui) */
#define FLOOR_CONTEXT 0x8047ACC8u   /* the floor manager's context: +0x10 what its floor is doing (1 to 6; 4: playing) */
#define FLOOR_STATE 0x8047ACD8u     /* the floor manager's state: 2 a floor is running */
#define OS_HEAPS 0x8047A6E8u        /* OSAlloc's heaps: 12-byte descriptors (size, free list, allocated), cells {prev, next, size} */
#define OS_HEAP 0x80478980u         /* the one HSD takes from */
#define GSMEM_HEAD 0x8047AB30u      /* GSmem's free list: {prev, next, size} */
#define jobj_set_dirty fn_8019D620
#define walk_heights fn_8010E138
#define current_group std093_getCurrentGroupID
#endif

enum { HERO = 100 };   /* the party's people are group 0: the player 100 (XD 0x64), Colosseum's Rui 101, XD's followers 0x65, 0x68, 0x69 */

/* ---- the switch and the log ---- */

static int on = -1, log_level = -1, heap_log;

static void read_env(void)
{
    if (on >= 0) return;
    const char* e = getenv("COLO_FOLLOWER");
    on = e && *e && strcmp(e, "0") != 0;
    const char* l = getenv("COLO_FOLLOWER_LOG");
    log_level = l ? atoi(l) : 0;
    heap_log = getenv("COLO_FOLLOWER_HEAP") != NULL;
    if (on) colo_log("follower: on\n");
}
int colo_follower_on(void) { read_env(); return on; }
void colo_follower_set(int v) { read_env(); on = v != 0; }

/* ---- bytes ---- */

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static f32 bef(const u8* p) { u32 u = be32(p); f32 f; memcpy(&f, &u, 4); return f; }
static u32 align32(u32 n) { return (n + 31) & ~31u; }

/* game memory of ours for vectors and the like: 16 bytes each */
static gptr vec(int i)
{
    static gptr scratch;
    if (!scratch) scratch = colo_low_alloc(0x400);
    return scratch + (u32)i * 16;
}
static void put3(gptr v, const f32* o) { for (int i = 0; i < 3; i++) wrf32(v + (u32)i * 4, o[i]); }
static void get3(gptr v, f32* o) { for (int i = 0; i < 3; i++) o[i] = rdf32(v + (u32)i * 4); }

/* ---- the walks file ---- */

/* pokemon-walks.bin, from the launcher: 'CWLK', version 1, count, 0, then count rows of {hash (8 bytes), offset, size}
 * by hash; all big-endian. Each blob: +0 flags (1: it floats), +4 the walk's frames, +8 its speed (model units a frame), +0xC the
 * run's, +0x10, +0x14 the joint count, +0x18 the walk's AnimJoint tree and +0x1C the run's (0: none; offsets in the
 * data), +0x20 the model's height, +0x24 front, +0x28 back, +0x2C half width, +0x30 a standing clip's AnimJoint tree (0: the model's battle idle) and +0x34 its frames,
 * +0x38 the data's size, +0x3C how many
 * relocations, +0x40 the data, then the relocations (offsets in the data of its pointers, themselves offsets). */
enum { BLOB_HEAD = 0x40, MAX_JOINTS = 512 };
static u8* walks;
static u32 walks_n, walks_count;

/* The launcher can still be making it when the game starts (it puts the finished one in its place): looked for, and read
 * again if it's another, each time a model is about to be used. 1 if it changed. */
static int walks_open(void)
{
    static long long had_time = -1, had_size = -1;
    const char* path = getenv("COLO_POKEMON_WALKS");
    struct stat st;
    if (!path || !*path) return 0;
    const int found = stat(path, &st) == 0;
    const long long time = found ? (long long)st.st_mtime : -1, size = found ? (long long)st.st_size : -1;
    if (time == had_time && size == had_size) return 0;
    had_time = time; had_size = size;
    free(walks);
    walks = NULL;
    walks_n = walks_count = 0;
    FILE* f = found ? fopen(path, "rb") : NULL;
    u8* d = f && size > 16 && size < 0x40000000 ? malloc((size_t)size) : NULL;
    const u32 n = (u32)size;
    if (d && fread(d, 1, n, f) == n && be32(d) == 0x43574C4Bu && be32(d + 4) == 1 && be32(d + 8) <= (n - 16) / 16) {
        walks = d; walks_n = n; walks_count = be32(d + 8);
        colo_log("follower: walks of %u models\n", walks_count);
    } else { free(d); if (f) colo_log("follower: %s isn't a walks file\n", path); }
    if (f) fclose(f);
    return 1;
}

static const u8* walks_find(u64 hash, u32 joints, u32* out_n)
{
    u32 lo = 0, hi = walks_count;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        const u8* r = walks + 16 + mid * 16;
        const u64 h = (u64)be32(r) << 32 | be32(r + 4);
        if (h < hash) lo = mid + 1;
        else if (h > hash) hi = mid;
        else {
            const u32 at = be32(r + 8), n = be32(r + 12);
            if (at > walks_n || n > walks_n - at || n < BLOB_HEAD) return NULL;
            const u8* b = walks + at;
            const u32 size = be32(b + 0x38), relocs = be32(b + 0x3C);
            if (size > n - BLOB_HEAD || relocs > (n - BLOB_HEAD - size) / 4 || be32(b + 0x14) != joints) return NULL;
            *out_n = n;
            return b;
        }
    }
    return NULL;
}

/* ---- the lead's model, in the host's memory ---- */

enum { CLIP_IDLE, CLIP_WALK, CLIP_RUN, CLIP_STAND, CLIPS };   /* its battle idle, and the walks file's */
enum { JOBJ_INSTANCE_FLAG = 0x1000, JOBJ_QUATERNION = 0x20000, MAX_KEYS = 24, MAX_MODEL = 12u << 20 };
typedef struct { u32 model, rnd; int rare; } Key;   /* a model id (host/pokemonlook.c), the personality, shiny */
typedef struct { u32 joint, value; f32 frame; } PtclKey;   /* a particle key of the idle: a joint's, its value, when */
typedef struct {
    int ok;
    u8* dat; u32 dat_n;      /* the model archive (an HSD .dat) */
    u8* gpt; u32 gpt_n;      /* its particles' file, or NULL */
    u32 set;                 /* its model set (an offset in the data) */
    u32 idle;                /* its idle's place in the animation list */
    u32 anims, mats, shapes; /* its idle's AnimJoint, MatAnimJoint and ShapeAnimJoint trees (offsets, 0 none) */
    u8 pkx_flags;            /* XD's pkx flags */
    int tint_swap, tint_mod; /* shiny: by a colour swap, by a colour */
    u8 swap[4], mod[4];
    u32 joints;
    f32 rest[MAX_JOINTS][9]; /* each joint's rotation, scale and translation */
    u32 roots[CLIPS];        /* its walks' AnimJoint trees (offsets in the blob's data) */
    u16 keyed[CLIPS][MAX_JOINTS];   /* which of those each clip animates, a bit each */
    const u8* blob; u32 blob_n;     /* its walks, in the walks file, or NULL */
    int has[CLIPS], stand;          /* which clips it has; what it stands in (CLIP_STAND or CLIP_IDLE) */
    f32 frames[CLIPS], speed[CLIPS];   /* each clip's length, and its units a frame (0: no feet on the ground, any will do) */
    f32 height, front, back, side;     /* the model's size in its idle */
    int guessed;             /* which isn't known */
    int nkeys; PtclKey keys[MAX_KEYS]; /* its idle's particle keys */
} Lead;
static Key lead_key;      /* whose `lead` is */
static Lead lead;
static int lead_tried;    /* lead_key was read (or couldn't be) */

/* a joint's fields in the file: +4 flags, +8 child, +0xC next, +0x14 rotation, scale, translation */
static u64 walk_joints(Lead* l, const u8* data, u32 n, u32 at, u64 h, int depth)
{
    while (at && at <= n - 0x40 && l->joints < MAX_JOINTS && depth < 128) {
        const u8* j = data + at;
        for (int i = 0x14; i < 0x38; i++) h = (h ^ j[i]) * 0x100000001b3ull;
        for (int c = 0; c < 9; c++) l->rest[l->joints][c] = bef(j + 0x14 + c * 4);
        l->joints++;
        if (!(be32(j + 4) & JOBJ_INSTANCE_FLAG) && be32(j + 8)) h = walk_joints(l, data, n, be32(j + 8), h, depth + 1);
        at = be32(j + 0xC);
    }
    return h;
}

static f32 key_value(const u8** p, u8 frac)
{
    const u8* d = *p;
    const f32 denom = (f32)(1u << (frac & 0x1F));
    switch (frac & 0xE0) {
    case 0x00: { u32 u = d[0] | (u32)d[1] << 8 | (u32)d[2] << 16 | (u32)d[3] << 24; f32 f; memcpy(&f, &u, 4); *p += 4; return f; }
    case 0x20: *p += 2; return (f32)(s16)(d[0] | d[1] << 8) / denom;
    case 0x40: *p += 2; return (f32)(u16)(d[0] | d[1] << 8) / denom;
    case 0x60: *p += 1; return (f32)(s8)d[0] / denom;
    case 0x80: *p += 1; return (f32)d[0] / denom;
    }
    return 0;
}

/* a particle track's keys (an FObj of KEYs: opcode 6, a value whose bits are the particle's number, a wait) */
static void particle_keys(Lead* l, u32 joint, const u8* data, u32 n, const u8* f)
{
    const u32 len = be32(f + 4), ad = be32(f + 0x10);
    const u8 frac = f[0xD];
    if (!ad || ad > n || len > n - ad) return;
    const u8* p = data + ad, *end = p + len;
    f32 time = -bef(f + 8);
    while (p < end && l->nkeys < MAX_KEYS) {
        const u8 op = p[0] & 0xF;
        u32 packs = (p[0] >> 4 & 7) + 1, shift = 3;
        for (u8 c = *p++; c & 0x80 && p < end; shift += 7) { c = *p++; packs += (u32)(c & 0x7F) << shift; }
        for (u32 k = 0; k < packs && p + 1 <= end && l->nkeys < MAX_KEYS; k++) {
            const f32 v = key_value(&p, frac);
            u32 bits; memcpy(&bits, &v, 4);
            u32 wait = 0, s = 0;
            while (p < end) { const u8 c = *p++; wait |= (u32)(c & 0x7F) << s; s += 7; if (!(c & 0x80)) break; }
            if (op == 6) l->keys[l->nkeys++] = (PtclKey){ joint, bits, time < 0 ? 0 : time };
            time += (f32)wait;
            if (op != 6) return;   /* (not keys: nothing known of it) */
        }
    }
}

/* Which joints' channels a clip animates (its AnimJoint tree beside the joints'), its length, and the idle's particle
 * keys. `at` and the joint `jat` are offsets in their data. */
static u32 walk_anims(Lead* l, int clip, const u8* data, u32 n, u32 at, const u8* jdata, u32 jn, u32 jat, u32 joint, int depth)
{
    while (jat && jat <= jn - 0x40 && joint < MAX_JOINTS && depth < 128) {
        const u8* j = jdata + jat;
        const u8* a = at && at <= n - 0x14 ? data + at : NULL;
        const u32 me = joint++;
        const u32 aobj = a ? be32(a + 8) : 0;
        if (aobj && aobj <= n - 0x10) {
            const f32 end = bef(data + aobj + 4);
            if (end > l->frames[clip]) l->frames[clip] = end;
            for (u32 f = be32(data + aobj + 8), guard = 0; f && f <= n - 0x14 && guard < 32; f = be32(data + f), guard++) {
                const u8 type = data[f + 0xC];
                if (type >= 1 && type <= 3) l->keyed[clip][me] |= (u16)(1u << (type - 1));          /* rotation */
                else if (type >= 5 && type <= 7) l->keyed[clip][me] |= (u16)(1u << (type - 5 + 6)); /* translation */
                else if (type >= 8 && type <= 10) l->keyed[clip][me] |= (u16)(1u << (type - 8 + 3)); /* scale */
                else if (type == 4) l->keyed[clip][me] |= 7u << 6;                                   /* a path */
                else if (type == 40 && clip == CLIP_IDLE) particle_keys(l, me, data, n, data + f);
            }
        }
        if (!(be32(j + 4) & JOBJ_INSTANCE_FLAG) && be32(j + 8))
            joint = walk_anims(l, clip, data, n, a ? be32(a) : 0, jdata, jn, be32(j + 8), joint, depth + 1);
        jat = be32(j + 0xC);
        at = a ? be32(a + 4) : 0;
    }
    return joint;
}

/* the idle's box on its first frame, from the .dat's bound_box (host/packlooks.c pkx_measure), for a model without walks */
static void measure(Lead* l, const u8* d, u32 dat_n, u32 data, u32 nroot, u64 roots, u64 names)
{
    l->height = 12; l->front = l->back = 5; l->side = 4;
    l->guessed = 1;
    for (u32 r = 0; r < nroot; r++) {
        const u32 at = be32(d + roots + r * 8), name = be32(d + roots + r * 8 + 4);
        if (names + name + 10 > dat_n || memcmp(d + names + name, "bound_box", 10) || (u64)at + 0x24 > data) continue;
        const u8* b = d + 0x20 + at;
        u32 q = 4;
        for (u32 s = 0, sets = be16(b); s < sets && q + 4 <= data - at; s++) {
            const u32 frames = be32(b + q);
            if (s == l->idle && frames && q + 28 <= data - at) {
                f32 box[6];
                for (int i = 0; i < 6; i++) box[i] = bef(b + q + 4 + i * 4);
                l->height = box[4]; l->front = box[5]; l->back = -box[2];
                l->side = (box[3] - box[0]) * 0.5f;
                l->guessed = 0;
                return;
            }
            if (frames > (data - at) / 24) return;
            q += 4 + frames * 24;
        }
    }
}

static void sane(Lead* l)
{
    if (!(l->height > 0.1f)) l->height = 0.1f;
    if (!(l->front > 0)) l->front = 0;
    if (!(l->back > 0)) l->back = 0;
    if (!(l->side > 0)) l->side = 0;
    l->guessed = 0;
}

/* A pkx's parts: Colosseum's layout (0x40 or 0x20 bytes of header, the .dat, the particles, the animation table, the
 * shiny colours) or XD's (0x84 of header, the table, the particles, the .dat). 1 if it's as expected. */
static int pkx_parts(Lead* l, const u8* x, u32 n, u8 swap[4], u8 mod[4])
{
    if (n < 0xA0) return 0;
    const u32 dat_n = be32(x), gpt = be32(x + (COLO_XD ? 8 : 4)), count = be32(x + (COLO_XD ? 0x10 : 8));
    if (!dat_n || dat_n > n || gpt > n || !count || count > 64 || dat_n > MAX_MODEL) return 0;
    u32 slots, dat, gat;
#if COLO_XD
    if (be16(x + 0x1A) != 0xC) return 0;
    slots = 0x84; gat = align32(slots + count * 0xD0); dat = gat + align32(gpt);
    if ((u64)dat + dat_n > n) return 0;
    for (int i = 0; i < 4; i++) { const s32 v = (s32)be32(x + 0x70 + i * 4); swap[i] = (u8)(v >= 0 && v < 4 ? v : i); }
    memcpy(mod, x + 0x80, 4);
    l->pkx_flags = x[0x68];
#else
    const u32 mode = be32(x + 0x10);
    dat = mode >= 1 && mode <= 4 ? 0x20 : 0x40; gat = dat + align32(dat_n); slots = gat + align32(gpt);
    u32 colours = slots + (mode >= 1 && mode < 4 ? count * 0xD0 : align32(count * 0xD0));
    if ((u64)slots + count * 0xD0 > n) return 0;
    const u32 tinted = mode == 1 || mode == 2 ? 0 : mode == 3 ? be32(x + 0x14) != 0 : be32(x + 0x14) >> 31;
    for (int i = 0; i < 4; i++) { swap[i] = (u8)i; mod[i] = 0x7F; }
    if (tinted && (u64)colours + 0x14 <= n) {
        for (int i = 0; i < 4; i++) { const u32 v = be32(x + colours + i * 4); swap[i] = (u8)(v < 4 ? v : (u32)i); mod[i] = x[colours + 0x13 - i]; }
    }
#endif
    l->idle = 0;
    for (u32 k = 0, c = be32(x + slots + 4); k < c && k < 8; k++) {   /* (the first motion of the first slot that plays) */
        const u8* m = x + slots + 0x8C + k * 8;
        if ((be32(m) != 0) == (COLO_XD != 0)) { l->idle = be32(m + 4); break; }
    }
    l->dat = malloc(dat_n); l->dat_n = dat_n;
    if (!l->dat) return 0;
    memcpy(l->dat, x + dat, dat_n);
    if (gpt) {
        l->gpt = malloc(align32(gpt)); l->gpt_n = gpt;
        if (l->gpt) { memset(l->gpt, 0, align32(gpt)); memcpy(l->gpt, x + gat, gpt); }
    }
    return 1;
}

static void lead_free(void) { free(lead.dat); free(lead.gpt); memset(&lead, 0, sizeof lead); }

/* read `key`'s model: its file, clips and size */
static int lead_read(const Key* key)
{
    Lead* l = &lead;
    const clock_t t0 = clock();
    lead_free();
    u32 n = 0;
    int own_shiny = 0;
    u8 swap[4], mod[4];
    u8* x = colo_battle_pkx(key->model, key->rare, key->rnd, &own_shiny, &n);
    if (!x) { colo_log("follower: no model %x\n", key->model); return 0; }
    const int parts = pkx_parts(l, x, n, swap, mod);
    free(x);
    if (!parts) { colo_log("follower: model %x isn't one it can show\n", key->model); lead_free(); return 0; }
    if (key->rare && !own_shiny) {
        for (int i = 0; i < 4; i++) { l->tint_swap |= swap[i] != i; l->tint_mod |= mod[i] != 0x7F; }
        memcpy(l->swap, swap, 4); memcpy(l->mod, mod, 4);
        l->mod[3] = 0xFF;
    }
    /* the .dat: a 0x20-byte header (size, data size, relocations, roots, references), the data, its relocations, then
     * the roots ({offset, name}) and references, then their names */
    const u8* d = l->dat;
    const u32 dat_n = l->dat_n;
    if (dat_n < 0x80) { lead_free(); return 0; }
    const u32 data_n = be32(d + 4), relocs = be32(d + 8), roots = be32(d + 0xC), refs = be32(d + 0x10);
    const u64 rt = 0x20 + (u64)data_n + (u64)relocs * 4, names = rt + ((u64)roots + refs) * 8;
    const u8* data = d + 0x20;
    u32 set = 0;
    for (u32 i = 0; names <= dat_n && data_n >= 0x40 && i < roots; i++) {
        const u32 at = be32(d + rt + i * 8), name = be32(d + rt + i * 8 + 4);
        if (names + name + 11 > dat_n || memcmp(d + names + name, "scene_data", 11)) continue;
        const u32 models = at <= data_n - 4 ? be32(data + at) : 0;
        set = models && models <= data_n - 4 ? be32(data + models) : 0;
        break;
    }
    if (!set || set > data_n - 16) { colo_log("follower: model %x has no model set\n", key->model); lead_free(); return 0; }
    l->set = set;
    const u32 joint = be32(data + set);
    const u64 hash = walk_joints(l, data, data_n, joint, 0xcbf29ce484222325ull, 0);
    u32* lists[3] = { &l->anims, &l->mats, &l->shapes };
    for (int k = 0; k < 3; k++) {
        const u32 list = be32(data + set + 4 + k * 4);
        u32 len = 0;
        if (!list || list > data_n - 4) continue;
        while (list + len * 4 <= data_n - 4 && be32(data + list + len * 4)) len++;
        if (!len) continue;
        *lists[k] = be32(data + list + (l->idle < len ? l->idle : 0) * 4);
    }
    if (!joint || !l->anims) { colo_log("follower: model %x has no idle\n", key->model); lead_free(); return 0; }
    walk_anims(l, CLIP_IDLE, data, data_n, l->anims, data, data_n, joint, 0, 0);
    measure(l, d, dat_n, data_n, roots, rt, names);
    walks_open();
    l->blob = walks_find(hash, l->joints, &l->blob_n);
    if (l->blob) {
        const u8* b = l->blob, *w = b + BLOB_HEAD;
        const u32 size = be32(b + 0x38);
        static const struct { u8 root, frames, speed; } AT[CLIPS] = { { 0 }, { 0x18, 0x04, 0x08 }, { 0x1C, 0x0C, 0x10 }, { 0x30, 0x34, 0 } };
        for (int c = CLIP_WALK; c < CLIPS; c++) {
            const u32 root = be32(b + AT[c].root);
            const f32 frames = bef(b + AT[c].frames), pace = AT[c].speed ? bef(b + AT[c].speed) : 0;
            if (!root || size < 0x40 || root > size - 0x14 || !(frames > 0)) continue;
            walk_anims(l, c, w, size, root, data, data_n, joint, 0, 0);
            l->roots[c] = root;
            l->has[c] = 1;
            l->frames[c] = frames;
            l->speed[c] = pace > 0 && pace < 100 && !(be32(b) & 1) ? pace : 0;
        }
        l->height = bef(b + 0x20); l->front = bef(b + 0x24); l->back = bef(b + 0x28); l->side = bef(b + 0x2C);
        l->guessed = 0;
    }
    l->has[CLIP_IDLE] = 1;
    l->stand = l->has[CLIP_STAND] ? CLIP_STAND : CLIP_IDLE;
    { const int g = l->guessed; sane(l); l->guessed = g; }
    l->ok = 1;
    if (log_level > 0)
        colo_log("follower: model %x%s: %u bytes, %u of particles (%d keys), %u joints, hash %016llx, idle %u (%.0f frames), walk %.3f, run %.3f,"
                 " size %.1f high %.1f front %.1f back %.1f side; read in %.1f ms\n", key->model, key->rare ? own_shiny ? " (its shiny model)" : " (shiny)" : "", l->dat_n, l->gpt_n,
                 l->nkeys, l->joints, hash, l->idle, l->frames[CLIP_IDLE], l->speed[CLIP_WALK], l->speed[CLIP_RUN], l->height, l->front, l->back, l->side, (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC);
    return 1;
}

/* ---- chosen follower (Party menu's FOLLOW) and its persistence ---- */

enum { PICK_MAX = 16 };
typedef struct { u32 rnd; u16 slot; } PickEntry;
static PickEntry picks[PICK_MAX];
static int npicks;
static int picks_loaded;
static u32 looked_at;

static void pick_file_path(char* dir, size_t dn, char* path, size_t pn)
{
    char base[400];
#ifdef _WIN32
    const char* ad = getenv("APPDATA");
    snprintf(base, sizeof base, "%s/colo-port", ad && *ad ? ad : ".");
    for (char* p = base; *p; p++) if (*p == '\\') *p = '/';
#else
    const char* x = getenv("XDG_DATA_HOME"); const char* h = getenv("HOME");
    if (x && *x) snprintf(base, sizeof base, "%s/colo-port", x);
    else snprintf(base, sizeof base, "%s/.local/share/colo-port", h ? h : ".");
#endif
    snprintf(dir, dn, "%s%s", base, COLO_XD ? "/xd" : "");
    snprintf(path, pn, "%s/follower-pick", dir);
}

static void pick_make_dirs(const char* path)
{
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char* p = tmp + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    mkdir(tmp, 0755);
}

static void pick_load(void)
{
    if (picks_loaded) return;
    picks_loaded = 1;
    char dir[440], path[480];
    pick_file_path(dir, sizeof dir, path, sizeof path);
    FILE* f = fopen(path, "rb");
    if (!f) return;
    u32 rnd = 0, slot = 0;
    while (npicks < PICK_MAX && fscanf(f, "%x %u", &rnd, &slot) == 2) {
        if (slot < 6) { picks[npicks].rnd = rnd; picks[npicks].slot = (u16)slot; npicks++; }
    }
    fclose(f);
}

static void pick_save(void)
{
    char dir[440], path[480], tmp[500];
    pick_file_path(dir, sizeof dir, path, sizeof path);
    pick_make_dirs(dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    for (int i = 0; i < npicks; i++) fprintf(f, "%08x %u\n", picks[i].rnd, (unsigned)picks[i].slot);
    const int ok = fclose(f) == 0;
    remove(path);
    if (!ok || rename(tmp, path)) colo_log("follower: could not write %s\n", path);
}

static gptr party_pokemon_at(gptr hero, u16 slot)
{
    if (!hero || slot >= 6) return 0;
    const gptr p = heroBiosGetPokemonPtr(hero, slot);
    if (!p) return 0;
    const u32 species = pokemonBiosGetPokemonDataId(p) & 0xFFFF;
    if (!species || (pokemonBiosGetTamagoFlag(p) & 0xFF)) return 0;
    return p;
}

/* which party slot currently follows the player (0..5), or -1 if none */
static int current_follower_slot(gptr hero)
{
    if (!hero) return -1;
    pick_load();
    for (int e = 0; e < npicks; e++) {
        const gptr at = party_pokemon_at(hero, picks[e].slot);
        if (at && pokemonGetStatus(at, 0, 0x6F, 0) == picks[e].rnd) return (int)picks[e].slot;
        for (u16 i = 0; i < 6; i++) {
            const gptr p = party_pokemon_at(hero, i);
            if (p && pokemonGetStatus(p, 0, 0x6F, 0) == picks[e].rnd) {
                picks[e].slot = i;
                return (int)i;
            }
        }
    }
    return party_pokemon_at(hero, 0) ? 0 : -1;
}

static void pick_party_slot(s8 slot)
{
    if (slot < 0 || slot >= 6) return;
    const gptr hero = savedataGetStatus(0, 2);
    const gptr chosen = party_pokemon_at(hero, (u16)slot);
    if (!chosen) return;
    pick_load();
    const u32 rnd = pokemonGetStatus(chosen, 0, 0x6F, 0);
    const u32 species = pokemonBiosGetPokemonDataId(chosen) & 0xFFFF;
    /* drop any earlier pick belonging to this party so switching followers in one save replaces its entry,
     * while leaving picks for other saves/slots intact */
    u32 party_rnds[6]; int nparty = 0;
    for (u16 i = 0; i < 6; i++) {
        const gptr p = party_pokemon_at(hero, i);
        if (p) party_rnds[nparty++] = pokemonGetStatus(p, 0, 0x6F, 0);
    }
    int out = 0;
    for (int i = 0; i < npicks; i++) {
        int in_party = 0;
        for (int j = 0; j < nparty; j++) if (picks[i].rnd == party_rnds[j]) { in_party = 1; break; }
        if (!in_party) picks[out++] = picks[i];
    }
    if (out >= PICK_MAX) out = PICK_MAX - 1;
    for (int i = out; i > 0; i--) picks[i] = picks[i - 1];
    picks[0].rnd = rnd;
    picks[0].slot = (u16)slot;
    npicks = out + 1;
    pick_save();
    looked_at = 0;
    colo_log("follower: party pick slot %d (species %u, rnd %08x)\n", (int)slot, species, rnd);
}

/* whose model the following party Pokemon has; 0 for nobody (an empty slot, an egg) */
static int lead_now(Key* k)
{
    memset(k, 0, sizeof *k);
    /* test aid: COLO_FOLLOWER_TOUR=FROM-TO:EVERY[@START]: each of those species in turn, EVERY retraces (from START) */
    static int tour = -1;
    static u32 from, to, every, start;
    if (tour < 0) { const char* e = getenv("COLO_FOLLOWER_TOUR"); tour = e && sscanf(e, "%u-%u:%u@%u", &from, &to, &every, &start) >= 3 && every; }
    if (tour && colo_retrace_count() >= start) {
        const u32 sp = from + (colo_retrace_count() - start) / every;
        k->model = sp <= to ? pokemonGetStatus(0, (s32)sp, 0x66, 0) & 0xFFFF : 0;
        k->rare = getenv("COLO_FOLLOWER_SHINY") != NULL;
        return k->model != 0;
    }
    const gptr hero = savedataGetStatus(0, 2);
    const int slot = current_follower_slot(hero);
    const gptr p = slot >= 0 ? party_pokemon_at(hero, (u16)slot) : 0;
    if (!p) return 0;
    const u32 species = pokemonBiosGetPokemonDataId(p) & 0xFFFF;
    const u32 row = pokemonGetStatus(0, (s32)species, 0x66, 0);
    if (!row) return 0;
    k->model = colo_pokemon_look(p, species, row) & 0xFFFF;
    k->rnd = pokemonGetStatus(p, 0, 0x6F, 0);
    k->rare = (pokemonCheckRare(p) & 0xFF) != 0 || getenv("COLO_FOLLOWER_SHINY");
    return k->model != 0;
}
static int same_key(const Key* a, const Key* b) { return a->model == b->model && a->rnd == b->rnd && a->rare == b->rare; }

/* ---- the heaps ---- */

static void free_list(gptr c, u32* total, u32* largest)
{
    *total = *largest = 0;
    for (u32 k = 0; c >= MEM1_BASE && c < COLO_MEM_END && k < 100000; c = rd32(c + 4), k++) {
        const u32 sz = rd32(c + 8);
        *total += sz;
        if (sz > *largest) *largest = sz;
    }
}
#if COLO_XD
/* the floor heap, which holds the floor's models, HSD's objects and the particles */
static void heaps(u32 free_[2], u32 largest[2])
{
    free_list(rd32(rd32(HEAP_ARRAY) + rd32(FLOOR_HEAP) * HEAP_DESC + 4), &free_[0], &largest[0]);
    free_[1] = free_[0]; largest[1] = largest[0];
}
#else
/* [0] HSD's (joints, meshes, materials, animations), [1] GSmem (files, and the little the model layer takes) */
static void heaps(u32 free_[2], u32 largest[2])
{
    const s32 heap = (s32)rd32(OS_HEAP);
    const gptr all = rd32(OS_HEAPS);
    free_[0] = largest[0] = 0;
    if (all && heap >= 0 && heap < 16) free_list(rd32(all + (u32)heap * 12 + 4), &free_[0], &largest[0]);
    free_list(rd32(GSMEM_HEAD), &free_[1], &largest[1]);
}
#endif

static void log_heaps(const char* when)
{
    if (!heap_log) return;
    u32 f[2], g[2];
    heaps(f, g);
    colo_log("follower: heap %s: %u KiB free, the largest %u KiB%s", when, f[0] >> 10, g[0] >> 10, COLO_XD ? "\n" : "; ");
    if (!COLO_XD) colo_log("GSmem %u KiB, %u KiB\n", f[1] >> 10, g[1] >> 10);
}

/* What has to be free before the model loads, and what it must leave: a floor goes on taking memory after it is up (a
 * scene's people, a message window, a script's models), and the games don't check for running out. */
#if COLO_XD
enum { ROOM_LEFT = 2048u << 10, ROOM_OBJECTS = 1024u << 10 };
#else
enum { ROOM_LEFT = 512u << 10, ROOM_OBJECTS = 768u << 10, ROOM_GSMEM = 256u << 10 };
#endif
static int room(void)
{
    u32 f[2], g[2];
    heaps(f, g);
#if COLO_XD
    const u32 file = align32(lead.dat_n) + align32(lead.gpt_n);
    return f[0] >= file + ROOM_OBJECTS + ROOM_LEFT && g[0] >= file + 0x40000;
#else
    u32 used = 0;
    for (u32 i = 0, n = rd32(MODELS + 4); i < n && n <= 256; i++) used += rd32(rd32(MODELS) + i * MODEL_SIZE) & 1;
    if (used + 8 > rd32(MODELS + 4)) return 0;
    return f[0] >= ROOM_OBJECTS + ROOM_LEFT && f[1] >= ROOM_GSMEM;
#endif
}
static int room_after(void)
{
    u32 f[2], g[2];
    heaps(f, g);
    return f[0] >= ROOM_LEFT;
}
/* while it's out, the floor has taken nearly all there is (a scene's people): it goes, for what comes next */
static int running_out(void)
{
    u32 f[2], g[2];
    heaps(f, g);
#if COLO_XD
    return f[0] < ROOM_LEFT / 2;
#else
    return f[0] < ROOM_LEFT / 2 || f[1] < ROOM_GSMEM / 2;
#endif
}

/* ---- the model, in the game ---- */

static gptr model;         /* the GSmodel, or 0 */
static gptr bank;          /* its particles' bank, or 0 */
static u32 model_at;       /* the retrace it loaded at */
static int swapped, modulated;
static gptr jobjs[MAX_JOINTS];
static u32 njobjs;
static int clip;           /* the clip it plays */
static int refused;        /* it didn't fit on this floor */
static int busy;           /* it is loading or going */
static u32 next_family;    /* (its particles', below) */
static f32 idle_clock;     /* its battle idle's frames, going on in its other clips: when its particles start again */

/* memory of the port's the game reads, kept and reused: `n` bytes of it, or 0 */
typedef struct { gptr at; u32 n; } Buffer;
static gptr buffer(Buffer* b, u32 n)
{
    if (b->n < n) {
        const u32 want = (n + 0x7FFFF) & ~0x7FFFFu;   /* (half a megabyte at a time: a bigger model's is a new buffer) */
        b->at = colo_low_alloc(want);
        b->n = b->at ? want : 0;
    }
    return b->at;
}
static Buffer anim_buffer, set_buffer;
#if COLO_XD
static gptr xd_file;       /* the files, in the floor heap while the model is out */
#else
static Buffer file_buffer;
static u32 parsed;         /* the lead whose file is in file_buffer, parsed (lead_serial), or 0 */
#endif
static u32 lead_serial;

static u32 collect_jobjs(gptr j, u32 n)
{
    while (j && n < MAX_JOINTS) {
        jobjs[n++] = j;
        if (!(rd32(j + 0x14) & JOBJ_INSTANCE_FLAG) && rd32(j + 0x10)) n = collect_jobjs(rd32(j + 0x10), n);
        j = rd32(j + 8);
    }
    return n;
}

static void ease_reset(void);

void colo_follower_drop(void)
{
    if (!model || busy) return;
    busy = 1;
    GSmodelSetVisibility(model, 0);
    if (swapped) GSmodelDisableColorSwap(model);
    if (modulated) GSmodelDisableModulation(model);
#if COLO_XD
    if (bank) { GSmodelLinkToGSparticleBank(model, 0); GSparticleFree(bank); }
    GSmodelFree(model);
    if (xd_file) GSmemFreeHeap((s32)rd32(FLOOR_HEAP), xd_file);
    xd_file = 0;
#else
    if (bank) gsParticleKillAll(bank);
    GSmodelFree(model);
#endif
    model = bank = 0;
    swapped = modulated = 0;
    njobjs = 0;
    next_family = 0;
    busy = 0;
    if (log_level > 0) colo_log("follower: gone @%u\n", colo_retrace_count());
    log_heaps("without it");
}

/* a blob's data with its pointers made the game's, at `at` */
static void relocate(const u8* b, gptr at)
{
    const u32 size = be32(b + 0x38), n = be32(b + 0x3C);
    const u8* r = b + BLOB_HEAD + size;
    memcpy(G(at), b + BLOB_HEAD, size);
    for (u32 i = 0; i < n; i++) {
        const u32 o = be32(r + i * 4);
        if (o <= size - 4) wr32(at + o, rd32(at + o) + at);
    }
}

static void load(void)
{
    Lead* l = &lead;
    if (!room()) {
        char h[512];
        refused = 1;
        colo_gsmem_summary(h, sizeof h);
        colo_log("follower: no room for model %x (%u bytes) on this floor; %s", lead_key.model, l->dat_n, h);
        return;
    }
    busy = 1;
    const clock_t t0 = clock();
    log_heaps("before it");
    gptr file, gpt;
#if COLO_XD
    const u32 all = align32(l->dat_n) + align32(l->gpt_n);
    xd_file = GSmemAllocHeap((s32)rd32(FLOOR_HEAP), all);
    if (!xd_file) { refused = 1; busy = 0; return; }
    file = xd_file; gpt = file + align32(l->dat_n);
    const int parse = 1;
#else
    file = buffer(&file_buffer, align32(l->dat_n) + align32(l->gpt_n));
    gpt = file + align32(l->dat_n);
    const int parse = parsed != lead_serial;   /* (parsed once: it stays as it is in memory of ours) */
#endif
    const gptr sets = buffer(&set_buffer, 0x400), archive = sets + 0x100, name = sets + 0x80;
    if (!file || !sets) { refused = 1; busy = 0; return; }
    if (parse) {
        memcpy(G(file), l->dat, l->dat_n);
        memset(G(archive), 0, 0x100);
        if (HSD_ArchiveParse(archive, file, l->dat_n) < 0) { refused = 1; busy = 0; colo_log("follower: model %x isn't a model file\n", lead_key.model); return; }
        if (l->blob) {
            const gptr a = buffer(&anim_buffer, be32(l->blob + 0x38));
            if (a) relocate(l->blob, a);
        }
#if !COLO_XD
        parsed = lead_serial;
#endif
    }
    if (l->gpt) memcpy(G(gpt), l->gpt, l->gpt_n);   /* (the particle engine makes its offsets pointers each time) */
    DCFlushRange(file, align32(l->dat_n) + align32(l->gpt_n));
    (void)name;
    /* our model set: the file's joints, and lists of {idle, walk, run, stand} (their materials' and shapes' the idle's) */
    const gptr data = file + 0x20;
    const u32 want[3] = { l->anims, l->mats, l->shapes };
    wr32(sets, rd32(data + l->set));
    for (int k = 0; k < 3; k++) {
        const gptr list = sets + 0x10 + (u32)k * 0x14;
        wr32(sets + 4 + (u32)k * 4, want[k] ? list : 0);
        for (u32 c = 0; c < CLIPS; c++) {
            u32 a = want[k] ? data + want[k] : 0;
            if (k == 0 && c != CLIP_IDLE && l->has[c]) a = anim_buffer.at + l->roots[c];
            wr32(list + c * 4, a);
        }
        wr32(list + CLIPS * 4, 0);
    }
    model = GSmodelLoad(sets, 0, 0);
    if (!model) {
        refused = 1;
        colo_log("follower: model %x didn't load\n", lead_key.model);
#if COLO_XD
        GSmemFreeHeap((s32)rd32(FLOOR_HEAP), xd_file);
        xd_file = 0;
#endif
        busy = 0;
        return;
    }
    model_at = colo_retrace_count();
    GSmodelSetVisibility(model, 0);
    GSmodelSetBoundCheck(model, 0);
#if COLO_XD
    if (l->pkx_flags & 0x40) GSmodelRemoveRootJointAnimation(model);
    if (l->pkx_flags & 0x80) GSmodelSetSkipFractionalFramesFlag(model, 1);
#endif
    GSmodelLinkTexAnimToAnim(model, 0);
    clip = l->stand;
    idle_clock = 0;
    GSmodelSetAnimIndex(model, clip);
    GSmodelSetAnimType(model, 1);
    GSmodelSetAnimRate(model, 0.5f);
    GSmodelStartAnimation(model);
    if (l->mats) {
        GSmodelSetTexAnimIndex(model, CLIP_IDLE);
        GSmodelSetTexAnimType(model, 1);
        GSmodelSetTexAnimRate(model, 0.5f);
        GSmodelStartTexAnimation(model);
    }
#if !COLO_XD
    if (l->guessed) {   /* (the box of its meshes, which the engine measures as it loads) */
        l->front = rdf32(model + MODEL_BOUND + 0x24);
        l->height = rdf32(model + MODEL_BOUND + 0x20);
        l->back = -rdf32(model + MODEL_BOUND + 0x18);
        l->side = (rdf32(model + MODEL_BOUND + 0x1C) - rdf32(model + MODEL_BOUND + 0x10)) * 0.5f;
        sane(l);
    }
#endif
    njobjs = collect_jobjs(rd32(model + MODEL_JOBJ), 0);
    if (njobjs != l->joints && log_level > 0) colo_log("follower: model %x has %u joints, its file %u\n", lead_key.model, njobjs, l->joints);
    ease_reset();
    if (l->tint_swap) {
#if COLO_XD
        for (u32 i = 0; i < 4; i++) wr8(vec(0) + i, l->swap[i]);
        GSmodelEnableColorSwap(model, vec(0));
#else
        GSmodelEnableColorSwap(model, l->swap[0], l->swap[1], l->swap[2], l->swap[3]);
#endif
        swapped = 1;
    }
    if (l->tint_mod) {
        for (u32 i = 0; i < 4; i++) wr8(vec(0) + i, l->mod[i]);
        GSmodelEnableModulation(model, vec(0));
        modulated = 1;
    }
    if (l->gpt) {
#if COLO_XD
        bank = GSparticleLoad(gpt);
        if (bank) {
            GSmodelLinkToGSparticleBank(model, bank);
            GSmodelSetGSparticleLinkAttachMode(model, l->pkx_flags & 0x20 ? 1 : 6);
        }
#else
        bank = gsParticleBankLoad(gpt);
        if (bank) {
            GSmodelLinkToGSparticleBank(model, bank);
            fn_800E3B44(model, 1);
        }
#endif
    }
    const gptr floor = floorDataBiosGetCurrentPtr();
    const u32 light = floor ? floorDataBiosGetShadowLightID(floor) : 0;
    GSmodelSetShadowFlags(model, 1);
    GSmodelSetShadowLight(model, light ? GSresGetResource(current_group(), light) : rd32(SHADOW_LIGHTS));
    busy = 0;
    if (log_level > 0) colo_log("follower: model %x out @%u in %.1f ms\n", lead_key.model, colo_retrace_count(), (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC);
    log_heaps("with it");
    if (!room_after()) {
        colo_log("follower: model %x leaves this floor too little room\n", lead_key.model);
        refused = 1;
        colo_follower_drop();
    }
}

/* its shadow falls on the floor's layer it stands on, as a person's does (_peopleUpdateShadows) */
static void shadow_surface(const f32* p)
{
    const gptr floor = floorDataBiosGetCurrentPtr();
    if (!floor) return;
    u8 layer = 0, sub = 0;
    put3(vec(1), p);
    if (GScolsys2WalkGetLayer(vec(1), vec(2), vec(2) + 4) & 0xFF) { layer = rd8(vec(2)); sub = rd8(vec(2) + 4); }
    const s32 num = floorDataBiosGetShadowReciveNum(floor);
    if (layer >= num || sub >= num) return;
    const u32 group = current_group();
    s32 count = 1;
    wr32(vec(3), GSresGetResource(group, floorDataBiosGetShadowReciveID(floor, layer)));
    if (layer != sub) { wr32(vec(3) + 4, GSresGetResource(group, floorDataBiosGetShadowReciveID(floor, sub))); count = 2; }
    GSmodelSetShadowSurface(model, count, vec(3));
}

/* ---- its particles ---- */

/* A model's particle key makes a generator (patches/series/930, series-xd/930). If it's this model's, its particles
 * roll numbers of their own (host/shadowaura.c), and its family (its number, which its particles have) is kept. */
extern u32 colo_shadow_aura_rolls_begin(void);
extern void colo_shadow_aura_rolls_end(u32 own);
extern gptr _psListGetFirst(s32 link);
enum { FAMILIES = 64, LINKS = 16 };
static u16 families[FAMILIES];
static int making;
u32 colo_follower_rolls_begin(gptr m)
{
    if (!m || m != model) return 0;
    making = 1;
    return colo_shadow_aura_rolls_begin();
}
void colo_follower_rolls_end(u32 own)
{
    if (!own) return;
    making = 0;
    colo_shadow_aura_rolls_end(own);
}
/* a generator just made (host/shadowaura.c, from psGeneratorAlloc) */
void colo_follower_gen_made(u32 id) { if (making) families[next_family++ % FAMILIES] = (u16)id; }

/* The particles of a battle model are left in the air where they were made, as it never walks: Charizard's flame was a
 * streak along the ground behind it. So they go most of the way with it as it moves and turns. */
#define CARRIED 0.9f
static void carry_particles(const f32* from, f32 from_yaw, const f32* to, f32 to_yaw)
{
    const f32 turn = (to_yaw - from_yaw) * CARRIED, c = cosf(turn), s = sinf(turn);
    const f32 d[3] = { (to[0] - from[0]) * CARRIED, (to[1] - from[1]) * CARRIED, (to[2] - from[2]) * CARRIED };
    if (!bank || !next_family || (fabsf(turn) < 1e-4f && fabsf(d[0]) + fabsf(d[1]) + fabsf(d[2]) < 1e-4f)) return;
    for (s32 link = 0; link < LINKS; link++) {
        gptr p = _psListGetFirst(link);
        for (u32 n = 0; p && n < 4096; p = rd32(p), n++) {
            const u16 id = rd16(p + 0x1E);
            if (rd32(p + 0x90)) continue;   /* (one that moves with what it's on) */
            for (u32 k = 0; k < FAMILIES && k < next_family; k++) {
                if (families[k] != id) continue;
                f32 q[3];
                get3(p + 0x40, q);
                const f32 x = q[0] - from[0], z = q[2] - from[2];
                q[0] = from[0] + x * c + z * s + d[0]; q[1] += d[1]; q[2] = from[2] - x * s + z * c + d[2];
                put3(p + 0x40, q);
                break;
            }
        }
    }
}

/* ---- a change of clip, eased ---- */

#define EASE 12.0f   /* retraces */
static f32 ease_t;   /* 0 to 1: how far, 1 done */
static int ease_last;   /* the pose is written once more as it ends */
static f32 ease_from[MAX_JOINTS][9], ease_to[MAX_JOINTS][9], ease_wrote[MAX_JOINTS][9];
static const u8 CHANNEL[9] = { 0x1C, 0x20, 0x24, 0x2C, 0x30, 0x34, 0x38, 0x3C, 0x40 };   /* a JObj's rotation, scale, translation */

static void ease_reset(void) { ease_t = 1.0f; ease_last = 0; }
static void ease_start(void)
{
    const u32 n = njobjs < lead.joints ? njobjs : lead.joints;
    for (u32 j = 1; j < n; j++) for (int c = 0; c < 9; c++) {
        ease_from[j][c] = rdf32(jobjs[j] + CHANNEL[c]);
        ease_to[j][c] = lead.rest[j][c];
        ease_wrote[j][c] = NAN;
    }
    ease_t = 0.0f;
    ease_last = 1;
}

/* After the engine has animated the joints: those of the clip's, `ease_t` of the way there from where they were; those
 * it doesn't animate, to where the model has them at rest (the clip before may have left them elsewhere). */
static void pose(void)
{
    if (!model || !ease_last || njobjs < 2) return;
    const u32 n = njobjs < lead.joints ? njobjs : lead.joints;
    const f32 k = ease_t >= 1.0f ? 1.0f : ease_t * ease_t * (3.0f - 2.0f * ease_t);
    for (u32 j = 1; j < n; j++) {
        const gptr at = jobjs[j];
        const int quat = (rd32(at + 0x14) & JOBJ_QUATERNION) != 0;
        for (int c = quat ? 3 : 0; c < 9; c++) {
            if (lead.keyed[clip][j] & 1u << c) {
                const f32 now = rdf32(at + CHANNEL[c]);
                if (memcmp(&now, &ease_wrote[j][c], 4)) ease_to[j][c] = now;   /* (the engine wrote it since) */
            }
            f32 d = ease_to[j][c] - ease_from[j][c];
            if (c < 3) d -= 2.0f * (f32)M_PI * floorf(d / (2.0f * (f32)M_PI) + 0.5f);
            const f32 v = k >= 1.0f ? ease_to[j][c] : ease_from[j][c] + d * k;
            wrf32(at + CHANNEL[c], v);
            ease_wrote[j][c] = v;
        }
    }
    jobj_set_dirty(jobjs[0]);
    if (ease_t >= 1.0f) ease_last = 0;
}

static void play(int to, f32 frame)
{
    ease_start();
    clip = to;
    GSmodelSetAnimIndex(model, to);
    GSmodelSetAnimType(model, 1);
    GSmodelSetAnimFrame(model, frame);
    GSmodelStartAnimation(model);
}

/* ---- its size ---- */

/* How large its model is drawn: as in battle (the field's people are on the battle's scale: ten units a metre), but the
 * largest eased under a limit and the smallest over one. What counts is the model's height, or 0.6 of its length or 0.7
 * of its width if more (a long Pokemon may be longer than a tall one is high). Up to FULL units, about the player's
 * height, it is its own size; past that it nears LARGEST, 1.5 times the player, and never reaches it: in Colosseum
 * Charizard (17.6 high) is drawn at 17.5, Onix and Steelix come to 21 to 23 units, Wailord to 23.5. Under SMALL it is
 * drawn a little larger, at least SMALLEST: Joltik, 1 unit, at 3. (XD's Michael is a head shorter than Wes.) */
#define FULL (COLO_XD ? 13.0f : 16.0f)
#define LARGEST (COLO_XD ? 20.0f : 24.0f)
#define SMALL 6.0f
#define SMALLEST 3.0f
static f32 follower_scale(const Lead* l)
{
    f32 x = l->height;
    if ((l->front + l->back) * 0.6f > x) x = (l->front + l->back) * 0.6f;
    if (l->side * 2.0f * 0.7f > x) x = l->side * 2.0f * 0.7f;
    f32 y = x;
    if (x > FULL) y = FULL + (LARGEST - FULL) * (1.0f - expf(-(x - FULL) / (LARGEST - FULL)));
    else if (x < SMALL) y = SMALLEST + (SMALL - SMALLEST) * (x / SMALL) * (x / SMALL);
    return y / x;
}

/* ---- where it is ---- */

enum { TRAIL = 1024 };
static struct { f32 p[3], s; } trail[TRAIL];   /* where the player has been, and how far along each is */
static int head, count;
static f32 at_s;          /* how far along the trail it is */
static f32 pos[3], yaw, speed;   /* where it is, which way it faces, its units a retrace */
static f32 shown;         /* 0 to 1: how far it has come out (its scale) */
static int waiting;       /* it comes out once the player has gone on */
static int placed;        /* the trail is this floor's */
static f32 last_hero[3];
static u32 this_floor;
static f32 bob, scale_now = 1;
static int turning;       /* to the player, on the spot */

static f32 dist2d(const f32* a, const f32* b) { return hypotf(a[0] - b[0], a[2] - b[2]); }
static f32 dist3d(const f32* a, const f32* b) { const f32 dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2]; return sqrtf(dx * dx + dy * dy + dz * dz); }
static f32 trail_end(void) { return trail[head].s; }
static void trail_set(const f32* a, const f32* b)
{
    head = count = 0;
    memcpy(trail[0].p, a, 12); trail[0].s = 0;
    count = 1;
    if (b) { head = 1; count = 2; memcpy(trail[1].p, b, 12); trail[1].s = dist3d(a, b); }
}
static void trail_push(const f32* p)
{
    const f32 d = dist3d(p, trail[head].p);
    if (d < 1e-4f) return;
    const int before = (head + TRAIL - 1) % TRAIL;
    /* the newest point is the player's own place: it moves along until it is a step from the one before */
    if (count > 1 && trail[head].s - trail[before].s < 0.25f) {
        memcpy(trail[head].p, p, 12);
        trail[head].s = trail[before].s + dist3d(p, trail[before].p);
        return;
    }
    const f32 s = trail[head].s + d;
    head = (head + 1) % TRAIL;
    memcpy(trail[head].p, p, 12);
    trail[head].s = s;
    if (count < TRAIL) count++;
}
static void trail_at(f32 s, f32* out)
{
    int i = head;
    for (int k = 1; k < count; k++) {
        const int b = (i + TRAIL - 1) % TRAIL;
        if (trail[b].s <= s) {
            const f32 len = trail[i].s - trail[b].s, f = len > 1e-5f ? (s - trail[b].s) / len : 1.0f;
            for (int c = 0; c < 3; c++) out[c] = trail[b].p[c] + (trail[i].p[c] - trail[b].p[c]) * (f > 1 ? 1 : f);
            return;
        }
        i = b;
    }
    memcpy(out, trail[i].p, 12);
}

static int wall_between(const f32* a, const f32* b)
{
    put3(vec(4), a); put3(vec(5), b);
    return (GScolsys2HitNpcCollision(vec(4), vec(5), 2.0f, vec(6)) & 0xFF) != 0;
}
/* the floor under p within `most` of its height: 1, and its height */
static int floor_at(const f32* p, f32 most, f32* y)
{
    put3(vec(4), p);
    const s32 n = walk_heights(vec(4), vec(8));
    int found = 0;
    for (s32 i = 0; i < n && i < 8; i++) {
        const f32 h = rdf32(vec(8) + (u32)i * 12);
        if (fabsf(h - p[1]) < most && (!found || fabsf(h - p[1]) < fabsf(*y - p[1]))) { *y = h; found = 1; }
    }
    return found;
}

/* how far behind the player it goes: clear of them (a partner who follows them too) by its own length */
static f32 follow_gap(f32 scale, f32 partner) { const f32 g = 7.0f + lead.front * scale; return (g > 22 ? 22 : g) + partner; }

/* on a floor just entered: behind the player if it can stand there, else out of where they are as they go on */
static void place_start(const f32* hero, f32 hero_yaw, f32 gap)
{
    f32 c[3] = { hero[0] - sinf(hero_yaw) * gap, hero[1], hero[2] - cosf(hero_yaw) * gap }, y = hero[1], m, half[3];
    for (int i = 0; i < 3; i++) half[i] = (hero[i] + c[i]) * 0.5f;
    const f32 reach[3] = { hero[0] - sinf(hero_yaw) * (gap + lead.back * scale_now), hero[1], hero[2] - cosf(hero_yaw) * (gap + lead.back * scale_now) };
    waiting = !(floor_at(c, 3.0f, &y) && floor_at(half, 3.0f, &m) && !wall_between(hero, c) && !wall_between(hero, reach));
    if (!waiting) { c[1] = y; trail_set(c, hero); }
    else trail_set(hero, NULL);
    at_s = 0;
    memcpy(pos, trail[0].p, 12);
    yaw = hero_yaw;
    speed = 0;
    shown = 0;
    placed = 1;
    if (log_level > 0)
        colo_log("follower: at %.1f %.1f %.1f, the player at %.1f %.1f %.1f facing %.2f: %s @%u\n", pos[0], pos[1], pos[2], hero[0], hero[1], hero[2], hero_yaw,
                 waiting ? "waits to come out" : "behind them", colo_retrace_count());
}

static f32 ease_toward(f32 from, f32 to, f32 dt, f32 tau) { return from + (to - from) * (1.0f - expf(-dt / tau)); }
static f32 turned(f32 from, f32 to, f32 k)
{
    f32 d = to - from;
    d -= 2.0f * (f32)M_PI * floorf(d / (2.0f * (f32)M_PI) + 0.5f);
    return from + d * k;
}

/* ---- the field ---- */

static int floor_down;   /* a floor's files went, and the next isn't up */

/* where it was when its floor went, to stand there again if the player comes back to it where they were (a menu's floor
 * or a battle's over it, gone again) */
static struct { u32 floor; f32 hero[3]; int placed; } left;
static u32 floor_id(void)
{
#if COLO_XD
    return GSfloorGetCurrent();
#else
    return std092_getCurrentRoomID();
#endif
}

/* what the floor is: 0 nothing to follow on, 1 a field floor up (its model may load), 2 one still coming up or going (the
 * model stays if it's there) */
static int field_state(void)
{
#if COLO_XD
    if (!rd32(FLOOR_MANAGER)) return 0;
    const s32 state = floorGetFloorState();
    if (floor_down && state == 2) floor_down = 0;
    if (floor_down || fightIsFight()) return 0;
    const gptr t = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
    const u32 id = GSfloorGetCurrent(), n = np ? rd32(np) : 0;
    static u32 last = ~0u;
    static int kind;
    if (id != last) {
        last = id;
        kind = 0;
        for (u32 i = 0; t && i < n && i < 1024; i++) if (rd16(t + i * 64 + 2) == id) kind = rd8(t + i * 64 + 1);
    }
    if (kind != 1) return 0;
    return state == 4 || state == 5 ? 1 : 2;
#else
    const gptr ctx = rd32(FLOOR_CONTEXT);
    if (!ctx) return 0;
    const u32 running = rd32(FLOOR_STATE) == 2, phase = rd32(ctx + 0x10);
    if (floor_down && running) floor_down = 0;
    if (floor_down || fightIsBattleActive()) return 0;
    const u32 id = std092_getCurrentRoomID();
    const gptr floor = id ? floorDataBiosGetPtr(id) : 0;
    if (!floor || (rd8(floor) >> 5 & 7) != 1) return 0;   /* (the table's kind: floorDataBiosGetFloorKind has a stadium out of battle as a field) */
    return running && phase >= 3 && phase <= 4 ? 1 : 2;
#endif
}

/* the floor managers, as a floor's files go and before the next one's load (psRemoveParticle, tools/link.py) */
extern void __real_psRemoveParticle(void);
void __wrap_psRemoveParticle(void)
{
    read_env();
    if (on > 0) {
        if (model && placed) {
            left.floor = this_floor;
            memcpy(left.hero, last_hero, sizeof left.hero);
            left.placed = 1;
        }
        floor_down = 1;
        colo_follower_drop();
        placed = 0;
        refused = 0;
    }
    log_heaps("as a floor goes");
    __real_psRemoveParticle();
}

/* a frame's length in retraces */
static f32 frame_step(void)
{
#if COLO_XD
    return GSgfxVideoGetLastRenderTime();
#else
    const f32 half = colo_frame_half_step();
    return half != 0.0f ? half : (f32)rd32(rd32(0x8047AA80u) + 0x54);
#endif
}

static int free_to_walk(void)
{
#if COLO_XD
    return colo_xd_free_to_walk();
#else
    return colo_field_free_to_walk();
#endif
}

static int camera_eye(f32* eye)
{
    const gptr camera = GScameraGetActiveCamera();
    if (!camera) return 0;
#if COLO_XD
    GScameraGetPosition(camera, vec(6));
#else
    const gptr cobj = rd32(camera + 0xC);
    if (!cobj) return 0;
    HSD_CObjGetEyePosition(cobj, vec(6));
#endif
    get3(vec(6), eye);
    return 1;
}

/* whether it should keep out of the picture: in a scene with a camera of its own (its actors stand where it might), in
 * one with the field's between the camera and the player, and anywhere right before the camera */
static int in_the_way(const f32* hero)
{
    f32 eye[3];
    const int free = free_to_walk();
#if COLO_XD
    const u32 mode = cameraGetType() & 0xFF;
#else
    const u32 mode = GSscene_GetMode();
#endif
    static int was_free = -1; static u32 was_mode;
    if (log_level > 0 && (free != was_free || mode != was_mode)) colo_log("follower: free %d, camera %u @%u\n", free, mode, colo_retrace_count());
    was_free = free; was_mode = mode;
    if (mode == 4 || (!free && mode != 0 && mode != 1 && mode != 5 && mode != 7)) return 1;   /* (0: the field's camera; 4: one that plays a scene's path) */
    if (!camera_eye(eye)) return 0;
    const f32 h = lead.height * scale_now, size = fmaxf(h, (lead.front + lead.back) * 0.6f * scale_now);
    const f32 mid[3] = { pos[0], pos[1] + h * 0.5f, pos[2] };
    if (dist3d(eye, mid) < size + 8.0f) return 1;
    if (free) return 0;
    f32 to[3] = { hero[0] - eye[0], hero[1] + 10.0f - eye[1], hero[2] - eye[2] }, len = 0, along = 0, off = 0;
    for (int i = 0; i < 3; i++) len += to[i] * to[i];
    len = sqrtf(len);
    if (len < 1) return 0;
    for (int i = 0; i < 3; i++) { to[i] /= len; along += (mid[i] - eye[i]) * to[i]; }
    if (along < 0 || along > len * 0.85f) return 0;
    for (int i = 0; i < 3; i++) { const f32 d = mid[i] - eye[i] - to[i] * along; off += d * d; }
    return sqrtf(off) < size * 0.5f + 3.0f;
}

/* how far the partner who follows the player stands from them, or 0 */
static f32 partner_behind(const f32* hero)
{
#if COLO_XD
    static const u32 who[] = { 0x65, 0x68, 0x69 };
#else
    const u32 who[] = { rd32(HERO_MOVE) == 1 ? 100u : 101u };
#endif
    f32 most = 0;
    for (u32 i = 0; i < sizeof who / sizeof *who; i++) {
        const gptr m = GSresGetResource(0, who[i]);
        if (!m || !(GSmodelGetVisibility(m) & 0xFF)) continue;
        f32 p[3];
        GSmodelGetPosition(m, vec(7)); get3(vec(7), p);
        const f32 d = dist2d(p, hero);
        if (d < 30 && fabsf(p[1] - hero[1]) < 10 && d > most) most = d;
    }
    return most > 24 ? 24 : most;
}

/* its clip for the speed it moves at (units a retrace): standing, walking or running, at the rate its feet don't slide */
static void animate(f32 dt)
{
    const Lead* l = &lead;
    int want = l->stand;
    f32 rate = 0.5f;
    if (l->has[CLIP_WALK]) {
        /* units a retrace at the clip's own pace (30 frames a second); about the player's where it's nothing in particular */
        const f32 walk = l->speed[CLIP_WALK] > 0 ? l->speed[CLIP_WALK] * scale_now * 0.5f : 0.25f;
        const f32 run = !l->has[CLIP_RUN] ? 0 : l->speed[CLIP_RUN] > 0 ? l->speed[CLIP_RUN] * scale_now * 0.5f : 0.7f;
        const f32 still = clip == l->stand ? 0.12f : 0.07f;
        if (speed > fminf(walk, 0.3f) * still && speed > 0.01f) {
            want = CLIP_WALK;
            if (run > walk) {   /* the one whose own pace is nearer, as a ratio, but walking as the player does (they run at
                                 * 0.72) while its legs go no more than three times as fast; the one it plays a little longer */
                const f32 mid = fmaxf(sqrtf(walk * run), fminf(walk * 3.0f, 0.5f)) * (clip == CLIP_RUN ? 0.9f : 1.1f);
                if (speed > mid) want = CLIP_RUN;
            }
            f32 pace = speed / (want == CLIP_RUN ? run : walk), most = 3.0f, least = 0.35f;
            if (!(l->speed[want] > 0)) { most = 1.3f; least = 0.8f; }
            if (pace > most) pace = most;
            if (pace < least) pace = least;
            rate = 0.5f * pace;
        } else if (turning) {
            want = CLIP_WALK;
            rate = 0.35f;
        }
    }
    if (want != clip) {
        f32 frame = 0;
        if (clip != l->stand && want != l->stand) {   /* walk and run keep step */
            const f32 f = GSmodelGetAnimFrame(model) / l->frames[clip];
            frame = (f - floorf(f)) * l->frames[want];
        }
        if (clip == CLIP_IDLE) idle_clock = GSmodelGetAnimFrame(model);
        if (want == CLIP_IDLE && l->frames[CLIP_IDLE] > 0) frame = fmodf(idle_clock, l->frames[CLIP_IDLE]);
        play(want, frame);
    }
    GSmodelSetAnimRate(model, rate);
    /* the idle's particles go on while it walks: the walks have none of their own */
    if (clip != CLIP_IDLE && l->frames[CLIP_IDLE] > 1) {
        const f32 was = idle_clock, end = l->frames[CLIP_IDLE];
        idle_clock += dt * 0.5f;
        const int wrap = idle_clock >= end;
        for (int i = 0; bank && i < l->nkeys; i++) {
            const PtclKey* k = &l->keys[i];
            const f32 f = k->frame < end ? k->frame : 0;
            if (k->joint >= njobjs || !((f >= was && f < idle_clock) || (wrap && f < idle_clock - end))) continue;
            const u32 lo = k->value & 0x3F, hi = k->value >> 6 & 0xFFFFFF;
#if COLO_XD
            const gptr cb = rd32(DPTCL_CALLBACK);
            if (cb) colo_call(cb, 0, lo, hi, jobjs[k->joint]);
#else
            gsParticlePtclHook(0, lo, hi, jobjs[k->joint]);
#endif
        }
        if (wrap) idle_clock -= end;
    }
}

static void place(void)
{
    const f32 s = scale_now * (shown < 0.02f ? 0.02f : shown * shown * (3.0f - 2.0f * shown));
    const f32 p[3] = { pos[0], pos[1] + (lead.has[CLIP_WALK] ? 0 : fabsf(sinf(bob)) * lead.height * scale_now * 0.05f * fminf(speed * 10.0f, 1.0f)), pos[2] };
    const f32 r[3] = { 0, yaw, 0 }, k[3] = { s, s, s };
    put3(vec(0), p); GSmodelSetPosition(model, vec(0));
    put3(vec(0), r); GSmodelSetRotation(model, vec(0));
    put3(vec(0), k); GSmodelSetScale(model, vec(0));
}

static gptr hero_model(void)
{
#if COLO_XD
    return GSresGetResource(0, HERO);
#else
    const u32 leader = rd32(HERO_MOVE);
    return GSresGetResource(0, HERO + (leader == 1 ? 1 : 0));
#endif
}

static void hide(void)
{
    if (model && GSmodelGetVisibility(model) & 0xFF) GSmodelSetVisibility(model, 0);
    shown = 0;
}

/* once a frame, after the game has moved everyone and before it draws */
void colo_follower_frame(void)
{
    read_env();
    if (!on) { if (model) colo_follower_drop(); placed = 0; return; }
    const int state = field_state();
    if (!state) { hide(); if (model) colo_follower_drop(); placed = 0; return; }
    const gptr hero = hero_model();
    if (!hero) { hide(); return; }
    /* who it is: looked at a few times a second */
    static int anyone;
    const u32 now = colo_retrace_count();
    if (now - looked_at >= 10 || !looked_at) {
        looked_at = now ? now : 1;
        if (model && running_out()) {
            colo_log("follower: this floor is running out of room, so it goes\n");
            refused = 1;
            colo_follower_drop();
        }
        Key k;
        anyone = lead_now(&k);
        if (anyone && (!lead_tried || !same_key(&k, &lead_key))) {
            colo_follower_drop();
            lead_key = k;
            lead_tried = 1;
            lead_serial++;
            refused = 0;
            left.placed = 0;
            lead_read(&k);
        }
    }
    if (!anyone || !lead.ok) { hide(); if (model) colo_follower_drop(); return; }
    if (!model) {
        if (state != 1 || refused) return;
        if (walks_open()) {   /* (the launcher has made the walks since) */
            lead_serial++;
            if (!lead_read(&lead_key)) return;
        }
        load();
        if (!model) return;
        placed = 0;
    }
    scale_now = follower_scale(&lead);
    f32 hp[3], hr[3];
    GSmodelGetPosition(hero, vec(0)); get3(vec(0), hp);
    GSmodelGetRotation(hero, vec(0)); get3(vec(0), hr);
    if (!(GSmodelGetVisibility(hero) & 0xFF)) { hide(); memcpy(last_hero, hp, 12); return; }
    const f32 dt = frame_step();
    f32 old_pos[3], old_yaw = yaw;
    const f32 partner = partner_behind(hp), gap = follow_gap(scale_now, partner);
    this_floor = floor_id();
    if (!placed && left.placed) {
        left.placed = 0;
        if (left.floor == this_floor && dist3d(hp, left.hero) < 1.0f) {
            placed = 1;
            speed = 0;
            shown = waiting ? 0.0f : 1.0f;
            memcpy(last_hero, hp, 12);
        }
    }
    const f32 jump = placed ? dist2d(hp, last_hero) : 0;
    if (!placed || jump > 12.0f + 6.0f * dt || fabsf(hp[1] - last_hero[1]) > 12.0f + 6.0f * dt) {
        hide();
        place_start(hp, hr[1], gap);
        memcpy(last_hero, hp, 12);
    }
    memcpy(old_pos, pos, 12);
    old_yaw = yaw;
    /* carried, by a lift or a moving floor: up or down much more than along, or along with the stick let go. The trail,
     * and it, are carried too */
    extern volatile int colo_pad_moving;   /* pad.cpp */
    static f32 still;   /* retraces since the player could last have walked */
    still = colo_pad_moving || !free_to_walk() ? 0 : still + dt;
    const f32 by[3] = { hp[0] - last_hero[0], hp[1] - last_hero[1], hp[2] - last_hero[2] }, along = hypotf(by[0], by[2]);
    const int lifted = fabsf(by[1]) > 0.02f && fabsf(by[1]) > along * 2.5f;
    if (lifted || (still > 20.0f && along > 0.002f)) {
        for (int k = 0; k < count; k++) for (int c = 0; c < 3; c++) if (c == 1 || !lifted) trail[(head + TRAIL - k) % TRAIL].p[c] += by[c];
        for (int c = 0; c < 3; c++) if (c == 1 || !lifted) pos[c] += by[c];
    }
    memcpy(last_hero, hp, 12);
    trail_push(hp);
    /* the player turned back towards it: it waits where it is, and follows on from there once they're past */
    const f32 apart = dist2d(hp, pos);
    if (!waiting && apart < gap * 0.8f && trail_end() - at_s > apart + 4.0f && fabsf(hp[1] - pos[1]) < 4.0f) {
        trail_set(pos, hp);
        at_s = 0;
    }
    if (waiting) {
        if (trail_end() >= gap * 0.85f) waiting = 0;
    }
    if (dt > 0) {
        const f32 target = trail_end() - gap;
        f32 moved = 0;
        if (!waiting && target > at_s) {
            f32 next = ease_toward(at_s, target, dt, 7.0f);
            f32 was[3], p[3], ahead[3];
            memcpy(was, pos, 12);
            trail_at(next, p);
            trail_at(fminf(next + 2.0f, trail_end()), ahead);
            moved = dist2d(p, was);
            at_s = next;
            memcpy(pos, p, 12);
            if (dist2d(ahead, p) > 0.3f && moved > 0.002f)
                yaw = turned(yaw, atan2f(ahead[0] - p[0], ahead[2] - p[2]), 1.0f - expf(-dt / 5.0f));
        }
        speed = ease_toward(speed, moved / dt, dt, 4.0f);
        if (speed < 0.002f) speed = 0;
        /* standing with its back to the player, who walked past it: it turns to them */
        const f32 face = atan2f(hp[0] - pos[0], hp[2] - pos[2]), off = fabsf(turned(0, face - yaw, 1.0f));
        if (speed > 0.01f || waiting || apart < 4.0f || off < 0.15f) turning = 0;
        else if (off > 1.2f) turning = 1;
        if (turning) yaw = turned(yaw, face, 1.0f - expf(-dt / 12.0f));
        if (ease_t < 1.0f) { ease_t += dt / EASE; if (ease_t > 1.0f) ease_t = 1.0f; }
        bob += speed * dt * 0.5f;
        /* it comes out, and goes in, over a third of a second */
        const f32 want = waiting || in_the_way(hp) ? 0.0f : 1.0f;
        if (shown < want) { shown += dt / 20.0f; if (shown > want) shown = want; }
        else if (shown > want) { shown -= dt / 12.0f; if (shown < want) shown = want; }
        animate(dt);
    }
    carry_particles(old_pos, old_yaw, pos, yaw);
    place();
    shadow_surface(pos);
    const u32 visible = shown > 0.01f;
    if (((GSmodelGetVisibility(model) & 0xFF) != 0) != visible) GSmodelSetVisibility(model, visible);
    static u32 logged;
    if (log_level > 1 && now - logged >= 30) {
        logged = now;
        colo_log("follower: @%u %.1f %.1f %.1f facing %.2f, speed %.3f clip %d shown %.2f; the player %.1f %.1f %.1f, %.1f behind (gap %.1f, partner %.1f)\n", now,
                 pos[0], pos[1], pos[2], yaw, speed, clip, shown, hp[0], hp[1], hp[2], trail_end() - at_s, gap, partner);
    }
}

/* ---- Party menu's MOVES and FOLLOW options (patches/series/931, series-xd/931) ---- */

extern s32 menuOpen(s32 menu, u8 check_cursor);
extern void menuClose(s32 menu);
#if COLO_XD
extern gptr __real_menuItemBiosGetPtr(s32 menu, u32 index);
#else
extern gptr __real_menuItemBiosGetPtr(s32 index);
#endif

enum {
    FM_MSG_GROUP = 0x7D3,
    FM_M_FOLLOW = 1,
    FM_M_FOLLOWING = 2,
    FM_M_MOVES = 3,
    FM_ITEM_SIZE = 0x1C,
#if COLO_XD
    FM_MENU = 0x4F,
    FM_FIRST = 0x165,
    FM_LAST = 0x179,
    FM_BASE_COUNT = FM_LAST - FM_FIRST + 1,
    FM_EXTRA = 0x7F40,   /* each extra row: next highlight, selectable stop, label */
    FM_MOVES_ITEM = FM_EXTRA + 1,
    FM_FOLLOW_ITEM = FM_EXTRA + 4,
    FM_CANCEL_ITEM = 0x175,
    FM_STEP = 30,
    FM_FONT_KEY = 0x3AA3,
    FM_MSG_SYS = 0x804E8348u,
    FM_MSG_OFF = 4,
#else
    FM_MENU = 0x6B,
    FM_FIRST = 0x3CC,
    FM_LAST = 0x3D2,
    FM_BASE_COUNT = FM_LAST - FM_FIRST + 1,
    FM_MOVES_ITEM = 4824,   /* past host/saveanywhere.c's 4818..4823 */
    FM_FOLLOW_ITEM = 4825,
    FM_CANCEL_ITEM = 0x3D2,
    FM_STEP = 25,
    FM_FONT_KEY = 0x2B0F,
    FM_MSG_SYS = 0x80478B08u,
    FM_MSG_OFF = 8,
#endif
};
#define FM_MSG(k) ((u32)FM_MSG_GROUP << 20 | (u32)(k))

static gptr fm_msg_group;
static gptr fm_items;
static int fm_active;

static void fm_attach_messages(void)
{
    const gptr system = rd32(FM_MSG_SYS);
    if (!system || !rd32(system + FM_MSG_OFF)) return;
    if (!fm_msg_group) {
        static const char* const texts[] = { "FOLLOW", "FOLLOWING", "MOVES" };
        const u32 count = sizeof texts / sizeof texts[0];
        u32 size = 0x10 + count * 8;
        for (u32 k = 0; k < count; k++) size += ((u32)strlen(texts[k]) + 1) * 2;
        fm_msg_group = colo_low_alloc(size);
        if (!fm_msg_group) return;
        memset(G(fm_msg_group), 0, size);
        wr16(fm_msg_group, FM_MSG_GROUP);
        wr16(fm_msg_group + 4, count);
        u32 at = 0x10 + count * 8;
        for (u32 k = 0; k < count; k++) {
            const u32 n = (u32)strlen(texts[k]);
            wr32(fm_msg_group + 0x10 + k * 8, k + 1);
            wr32(fm_msg_group + 0x14 + k * 8, at);
            for (u32 i = 0; i < n; i++) wr16(fm_msg_group + at + i * 2, (u8)texts[k][i]);
            at += (n + 1) * 2;
        }
    }
    colo_msg_group_join(rd32(system + FM_MSG_OFF), fm_msg_group, FM_FONT_KEY, 0);
}

/* MOVES is always row 3. When following is enabled, insert FOLLOW after it.
 * Start from the disc's layout each time since the setting can change in the field. */
static void fm_build_items(u32 follow_msg)
{
    const int rows = follow_msg ? 2 : 1;
    const int offset = rows * FM_STEP;
    const u32 labels[] = { FM_MSG(FM_M_MOVES), follow_msg };
#if COLO_XD
    if (!fm_items) fm_items = colo_low_alloc((FM_BASE_COUNT + 6) * FM_ITEM_SIZE);
    if (!fm_items) return;
    for (u32 i = 0; i < FM_BASE_COUNT; i++)
        memcpy(G(fm_items + i * FM_ITEM_SIZE), G(__real_menuItemBiosGetPtr(FM_MENU, FM_FIRST + i)), FM_ITEM_SIZE);
    /* Three runs in the list: frame pieces, pairs of highlights and cursor stops, then labels. */
    for (int k = 0; k < 3; k++) {
        gptr mid = fm_items + (1 + 3 * k) * FM_ITEM_SIZE, top = mid + FM_ITEM_SIZE;
        wr16(top + 8, rd16(top + 8) - offset);
        wr16(mid + 8, rd16(mid + 8) - offset);
        wr16(mid + 12, rd16(mid + 12) + offset);
    }
    const gptr last = fm_items + (0x174 - FM_FIRST) * FM_ITEM_SIZE;
    const gptr cancel = last + FM_ITEM_SIZE;
    const gptr item = fm_items + (0x178 - FM_FIRST) * FM_ITEM_SIZE;
    for (int k = 0; k < rows; k++) {
        const u16 id = FM_EXTRA + 3 * k;
        const gptr hl = fm_items + (FM_BASE_COUNT + 3 * k) * FM_ITEM_SIZE;
        const gptr stop = hl + FM_ITEM_SIZE, label = stop + FM_ITEM_SIZE;
        memcpy(G(hl), G(last), FM_ITEM_SIZE);
        memcpy(G(stop), G(cancel), FM_ITEM_SIZE);
        memcpy(G(label), G(item), FM_ITEM_SIZE);
        wr16(hl + 8, rd16(last + 8) - (rows - k - 1) * FM_STEP);
        wr16(hl + 0x18, k + 1 == rows ? FM_CANCEL_ITEM : id + 4);
        wr16(stop + 8, rd16(cancel + 8) - (rows - k) * FM_STEP);
        wr16(stop + 0x18, id);
        wr16(label + 8, rd16(item + 8) - (rows - k - 1) * FM_STEP);
        wr16(label + 0x18, k + 1 == rows ? 0x179 : id + 5);
        wr32(label + 0x10, labels[k]);
    }
    wr16(last + 0x18, FM_MOVES_ITEM);
    wr16(item + 0x18, FM_EXTRA + 2);
    for (int id = 0x16E; id <= 0x178; id++) {
        if (id == FM_CANCEL_ITEM) continue;
        gptr it = fm_items + (id - FM_FIRST) * FM_ITEM_SIZE;
        wr16(it + 8, rd16(it + 8) - offset);
    }
#else
    if (!fm_items) fm_items = colo_low_alloc((FM_BASE_COUNT + 2) * FM_ITEM_SIZE);
    if (!fm_items) return;
    for (u32 i = 0; i < FM_BASE_COUNT; i++)
        memcpy(G(fm_items + i * FM_ITEM_SIZE), G(__real_menuItemBiosGetPtr((s32)(FM_FIRST + i))), FM_ITEM_SIZE);
    const gptr summary = fm_items + (0x3CF - FM_FIRST) * FM_ITEM_SIZE;
    const gptr item = fm_items + (0x3D1 - FM_FIRST) * FM_ITEM_SIZE;
    for (int k = 0; k < rows; k++) {
        const gptr it = fm_items + (FM_BASE_COUNT + k) * FM_ITEM_SIZE;
        memcpy(G(it), G(summary), FM_ITEM_SIZE);
        wr16(it + 4, rd16(item + 4) - (rows - k - 1) * FM_STEP);
        wr16(it + 6, 112);
        wr32(it + 0x10, labels[k]);
        wr16(it + 0x18, k + 1 == rows ? FM_CANCEL_ITEM : FM_FOLLOW_ITEM);
    }
    for (u32 i = 0; i < 6; i++) {
        gptr it = fm_items + i * FM_ITEM_SIZE;
        wr16(it + 4, rd16(it + 4) - offset);
        if (i < 3) wr16(it + 8, rd16(it + 8) + offset);
    }
    wr16(item + 0x18, FM_MOVES_ITEM);
#endif
}

#if COLO_XD
gptr colo_follower_menu_item(s32 menu, u32 index)
{
    if (!fm_items || menu != FM_MENU) return 0;
    const s32 i = (s16)index;
    if (i >= FM_EXTRA && i < FM_EXTRA + 6) return fm_items + (FM_BASE_COUNT + i - FM_EXTRA) * FM_ITEM_SIZE;
#else
gptr colo_follower_menu_item(s32 index)
{
    if (!fm_items) return 0;
    const s32 i = (s16)index;
    if (i == FM_MOVES_ITEM || i == FM_FOLLOW_ITEM) return fm_items + (FM_BASE_COUNT + i - FM_MOVES_ITEM) * FM_ITEM_SIZE;
#endif
    if (fm_active && i >= FM_FIRST && i <= FM_LAST) return fm_items + (u32)(i - FM_FIRST) * FM_ITEM_SIZE;
    return 0;
}

/* Only the field party list (1) and its action menu (4 to 6 rows) accept
 * clicks. Battle, swap, trade and item selection use the same windows. */
static int pointer_rows;
void colo_party_pointer(int rows)
{
    pointer_rows = rows;
    GXPC_GamePointer(rows != 0);
}

void colo_party_click(gptr keys)
{
    extern u32 windowGetActiveID(void);
    extern gptr windowSearchID(u32 id);
    extern s32 menuSetCursor(u32 id, s32 cursor);
    if (!pointer_rows) return;
    int x, y;
    int click = GXPC_GameClick(&x, &y);
    if (!click) return;
    const int list = pointer_rows == 1;
    const u32 id = list ? (COLO_XD ? 0x4C : 0x63) : FM_MENU;
    const gptr w = windowSearchID(id);
    if (!w || windowGetActiveID() != id || rd8(w + 1) != 2 || rd8(w + (COLO_XD ? 0xA4 : 0x98))) return;
    if (click == 2) { wr16(keys + 4, 0x20); return; }
    if (click != 1) return;
    int at;
    if (list) {
        const int exit_left = COLO_XD ? 533 : 481;
        if (x >= exit_left && x < (COLO_XD ? 677 : 569) && y >= 390 && y < 439) {
            wr16(keys + 4, 0x20);
            return;
        }
        /* Two large panels on the left, four smaller panels on the right. */
        if (x >= (COLO_XD ? 21 : 40) && x < (COLO_XD ? 277 : 284)) {
            if (y >= (COLO_XD ? 70 : 82) && y < 183) at = 0;
            else if (y >= (COLO_XD ? 238 : 218) && y < (COLO_XD ? 346 : 316)) at = 1;
            else return;
        } else {
            const int top = COLO_XD ? 54 : 46, step = COLO_XD ? 83 : 80;
            if (x < (COLO_XD ? 281 : 298) || x >= (COLO_XD ? 630 : 613) || y < top ||
                y >= top + 4 * step || (y - top) % step >= 62) return;
            at = 2 + (y - top) / step;
        }
        gptr hero = savedataGetStatus(0, 2);
        gptr pokemon = hero ? heroBiosGetPokemonPtr(hero, (u16)at) : 0;
        if (!pokemon || !pokemonCheckValid(pokemon)) return;
    } else {
        const int top = (COLO_XD ? 432 : 433) - pointer_rows * FM_STEP;
        if (x < (COLO_XD ? 390 : 426) || x >= 604 || y < top || y >= top + pointer_rows * FM_STEP) return;
        at = (y - top) / FM_STEP;
    }
    if (menuSetCursor(id, at) == 0) wr16(keys + 4, 0x10);   /* A */
}

/* Called by menuPokemon's field submenu in place of menuOpen(FM_MENU, 1) + menuClose(FM_MENU) */
s32 colo_follower_party_menu(s8 slot)
{
    read_env();
    const gptr hero = savedataGetStatus(0, 2);
    const gptr pokemon = party_pokemon_at(hero, (u16)slot);
    fm_active = 0;
    if (pokemon) {
        fm_attach_messages();
        fm_build_items(on > 0 ? FM_MSG(current_follower_slot(hero) == slot ? FM_M_FOLLOWING : FM_M_FOLLOW) : 0);
        fm_active = fm_msg_group && fm_items;
    }
    colo_party_pointer(!fm_active ? 4 : on > 0 ? 6 : 5);
    const s32 r = menuOpen(FM_MENU, 1);
    colo_party_pointer(0);
    menuClose(FM_MENU);
    if (fm_active && r == FM_MOVES_ITEM) {
        colo_party_moves(pokemon);
        return FM_CANCEL_ITEM;
    }
    if (fm_active && r == FM_FOLLOW_ITEM) {
        pick_party_slot(slot);
        return FM_CANCEL_ITEM;
    }
    return r;
}

/* ---- the game's frame ---- */

#if COLO_XD
/* (XD's frame: host/xd/presence.c's GSgfxRender; the animation: GSmodel.cpp's modelApplyAnimation) */
extern void __real__Z19modelApplyAnimationP8_GSmodel(gptr m);
void __wrap__Z19modelApplyAnimationP8_GSmodel(gptr m)
{
    __real__Z19modelApplyAnimationP8_GSmodel(m);
    if (m == model && m) pose();
}
#else
extern void __real_GSmodelApplyAll(u32 dt);
void __wrap_GSmodelApplyAll(u32 dt)
{
    colo_follower_frame();
    __real_GSmodelApplyAll(dt);
    if (model) { pose(); place(); }   /* (a clip may have moved the root joint) */
}
#endif
