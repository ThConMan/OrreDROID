/* VI: the retrace interrupt, callbacks and the frame buffer the game shows.
 * Presentation itself happens in sms_gx on GXCopyDisp. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static volatile u32 retrace_count;
/* 120 fps: the timer ticks twice a retrace. Only the frame loop goes on every tick: the retrace itself,
 * and what counts it (the game's frame step and timers, the pads), stays at the console's 59.94 Hz, so
 * the step reads 0, 1, 0, 1. The game's motion takes GSgetFrameStepF, which counts the ticks.
 * Unlimited (colo_fps() past 120): UNLIMITED_TICKS ticks a retrace in the same way, and a frame starts on the first tick
 * after the last one is done, so its step is whatever part of a retrace it took. */
enum { UNLIMITED_TICKS = 8 };   /* a power of two */
static volatile u32 half_ticks;
static u32 frame_half_ticks;
static u32 frame_retrace;
static float half_step;      /* retraces since the last frame, in halves (unlimited: eighths); 0 below 120 fps */
static int frame_waiting;    /* the next VIWaitForRetrace is the frame loop's */
int colo_vi_half_tick;       /* the callbacks are running between retraces */
int colo_vi_is_half_tick(void) { return colo_vi_half_tick; }
static gptr pre_cb, post_cb;
static gptr vi_waitq;   /* an OSThreadQueue: in memory the game can reach, as the OS emulation reads it there */
extern void colo_wake_queue(gptr q);
extern void OSSleepThread(gptr q);

extern unsigned int GXPC_FrameCount(void);
extern int colo_fps(void);
int colo_vi_ticks(void) { const int fps = colo_fps(); return fps > 120 ? UNLIMITED_TICKS : fps >= 120 ? 2 : 1; }
void colo_vi_retrace_locked(void)
{
    const u32 ticks = (u32)colo_vi_ticks();
    if (ticks > 1 && (++half_ticks & (ticks - 1)) != 1) {
        /* the frame buffers turn over on every tick; HSD leaves the game's own callbacks for the retrace */
        colo_vi_half_tick = 1;
        if (pre_cb) colo_call(pre_cb, retrace_count, 0, 0, 0);
        if (post_cb) colo_call(post_cb, retrace_count, 0, 0, 0);
        colo_vi_half_tick = 0;
        if (vi_waitq) colo_wake_queue(vi_waitq);
        return;
    }
    retrace_count++;
    static int log = -1; static unsigned last_frames; static u64 last_t;
    if (log < 0) log = getenv("COLO_FPS_LOG") != NULL;
    if (log && retrace_count % 600 == 0) {
        unsigned f = GXPC_FrameCount(); u64 t = colo_time_ticks();
        if (last_t) colo_log("fps: %.1f (retrace %u)\n", (f - last_frames) * 40500000.0 / (double)(t - last_t), retrace_count);
        last_frames = f; last_t = t;
    }
    if (pre_cb) colo_call(pre_cb, retrace_count, 0, 0, 0);
    if (post_cb) colo_call(post_cb, retrace_count, 0, 0, 0);
    extern void colo_pad_sample(void); colo_pad_sample();
    extern void colo_audio_retrace(void); colo_audio_retrace();
    extern void colo_test_retrace(u32 n); colo_test_retrace(retrace_count);
    if (vi_waitq) colo_wake_queue(vi_waitq);
}

void VIInit(void) { if (!vi_waitq) vi_waitq = colo_low_alloc(8); }
void VIConfigure(gptr rm) { (void)rm; }
void VIConfigurePan(u16 x, u16 y, u16 w, u16 h) { (void)x; (void)y; (void)w; (void)h; }
void VIFlush(void) {}
void VISetNextFrameBuffer(gptr fb) { (void)fb; }
gptr VIGetNextFrameBuffer(void) { return 0; }
gptr VIGetCurrentFrameBuffer(void) { return 0; }
void VISetBlack(int b) { (void)b; }
u32 VIGetRetraceCount(void) { colo_det_poll(); return retrace_count; }
u32 colo_retrace_count(void) { return retrace_count; }   /* (for logs: no deterministic spin counted) */
u32 VIGetNextField(void) { return retrace_count & 1; }
u32 VIGetCurrentLine(void) { return 0; }
u32 VIGetTvFormat(void) { return 0; }
u32 VIGetDTVStatus(void) { return 0; }
u32 VIGetScanMode(void) { return 0; }
gptr VISetPreRetraceCallback(gptr cb) { gptr o = pre_cb; pre_cb = cb; return o; }
gptr VISetPostRetraceCallback(gptr cb) { gptr o = post_cb; post_cb = cb; return o; }
/* Test aid: COLO_BOOT_FLOOR=id[@retrace][,id@retrace...] asks the game to change to those floors in
 * turn (at the given retraces, default 1500), from the main loop's frame boundary. Lid links to the
 * floor instead (floorLink, as the debug warp menu does): menu floors over the current map need it. */
static void boot_floor_check(void)
{
    static int init; static const char* next; static u32 floor, at; static int link;
    if (!init) { init = 1; next = getenv("COLO_BOOT_FLOOR"); }
    if (next && !at) {
        link = *next == 'L';
        char* end; floor = (u32)strtoul(next + link, &end, 0); at = 1500;
        if (*end == '@') at = (u32)strtoul(end + 1, &end, 0);
        next = *end == ',' ? end + 1 : NULL;
        if (!at) at = 1;
    }
    if (!COLO_XD && at && retrace_count >= at) {   /* (Colosseum's floors) */
        extern void floorRequestChange(u32);
        extern void floorLink(u32, u32);
        colo_log("boot: %s(0x%x) at retrace %u\n", link ? "floorLink" : "floorRequestChange", floor, retrace_count);
        if (link) floorLink(floor, 0); else floorRequestChange(floor);
        at = 0;
    }
}
/* Test aid: COLO_DUMP_MEM=dir and COLO_DUMP_MEM_AT=retrace,retrace,... write MEM1 to dir/mem<retrace>.bin
 * there, from the game's frame loop. With COLO_DETERMINISTIC, comparing two builds' dumps shows
 * the first word of game state that differs. */
#include <stdio.h>
static void dump_mem(void)
{
    static const char* dir; static const char* at; static int init;
    if (!init) { init = 1; dir = getenv("COLO_DUMP_MEM"); at = getenv("COLO_DUMP_MEM_AT"); }
    if (!dir || !at || !*at) return;
    char* end; unsigned long r = strtoul(at, &end, 10);
    if (retrace_count < r) return;
    at = *end ? end + 1 : end;
    char name[1024]; snprintf(name, sizeof name, "%s/mem%05lu.bin", dir, r);
    FILE* f = fopen(name, "wb");
    if (f) { fwrite(G(MEM1_BASE), 1, MEM1_SIZE, f); fclose(f); }
}
/* COLO_TEST_CRASH=<retrace>: fault there, from the game's frame loop (checks crash reports) */
static __attribute__((noinline)) void test_crash(void)
{
    static long at = -2;
    if (at == -2) { const char* e = getenv("COLO_TEST_CRASH"); at = e ? atol(e) : -1; }
    if (at >= 0 && retrace_count >= (u32)at) *(volatile u32*)(uintptr_t)0x10 = 1;
}
void colo_vi_frame_wait(void) { frame_waiting = colo_fps() >= 120; }
float colo_frame_half_step(void) { return half_step; }
/* For host code that counts frames (a picker's fade, its model's turn): at 120 fps a frame between retraces is no whole
 * frame (0, so a count keeps 60 fps's rate), and each frame is this share of one at 60 (0.5); 1 and 1 at 30 and 60. */
static int frame_between;
int colo_vi_whole_frame(void) { return !frame_between; }
float colo_vi_frame_share(void) { return half_step != 0 && half_step < 1 ? half_step : 1.0f; }
/* Colosseum's hero moves in a script, which waits for the retrace: whether it takes another step before that, on a frame
 * between (heroMoveMain), having taken so many. At 120 fps it does on a frame that began on a retrace, whatever that
 * frame's own length: going by the length, the hero missed the frame between after a late one, stood still for it and
 * went twice as far on the next (COLO_POSE_FIX=0 brings that back). Unlimited, the frames before a retrace are not known
 * ahead, and a hero back with the script misses those that still come, so it stays HELD retraces, then goes back from
 * what looks like the last frame before one. A missed frame costs no distance: a step counts the time since the last */
static float frame_ticks_lately;
int colo_vi_frame_between_next(int taken)
{
    enum { HELD = 8 };
    static u32 since;
    const int ticks = colo_vi_ticks();
    static int fix = -1;
    if (fix < 0) { const char* e = getenv("COLO_POSE_FIX"); fix = !e || atoi(e); }
    if (ticks < 2) return 0;
    if (ticks == 2) return fix ? half_step != 0 && taken < HELD && (frame_half_ticks & 1) : colo_vi_frame_share() < 1.0f && taken == 1;
    if (taken == 1) since = retrace_count;
    const u32 held = retrace_count - since, at = (frame_half_ticks - 1) & (u32)(ticks - 1);
    return held < HELD || (held < HELD + 4 && (float)at + frame_ticks_lately * 1.2f < (float)ticks);
}
/* fast-forward while the player steers holds a frame to the console's step (host/sdk.c colo_frame_step_cap) */
void colo_vi_cap_half_step(float step) { if (half_step != 0 && step > 0) half_step = step; }

/* GSgetFrameStepF: what has passed since `caller` last ran, in retraces. Each place in the game keeps its own time, as
 * code that runs on the retrace (a script's wait) needs 1 where every frame needs 0.5, and so does each GS thread at a
 * place: a function that a script's thread calls once a retrace and the frame's own code on every frame gets 1 in the
 * one and 0.5 in the other. One that has been idle gets a retrace at most, or the frame's own step if that is longer.
 * A place not seen for STEP_STALE retraces gives its slot to a new one, so threads that come and go never fill
 * the table. */
enum { STEP_SITES = 2048, STEP_STALE = 600 };
static struct { void* caller; u32 thread, last; float step; } step_sites[STEP_SITES];
float colo_frame_step_at(void* caller, u32 step)
{
    if (half_step == 0) return (float)step;
    const u32 ticks = (u32)colo_vi_ticks();
#if COLO_XD
    const u32 thread = 0;   /* (XD has no 120 fps) */
#else
    extern u32 colo_gsthread_running_index(void);   /* host/gsthread.c */
    const u32 thread = colo_gsthread_running_index();
#endif
    u32 i = (u32)(((uintptr_t)caller >> 2) ^ (thread * 0x9E37u)) % STEP_SITES, n = 0, reuse = STEP_SITES;
    while (step_sites[i].caller && (step_sites[i].caller != caller || step_sites[i].thread != thread)) {
        if (reuse == STEP_SITES && frame_half_ticks - step_sites[i].last > STEP_STALE * ticks) reuse = i;
        i = (i + 1) % STEP_SITES;
        if (++n == STEP_SITES) break;
    }
    if (!step_sites[i].caller || n == STEP_SITES) {
        if (reuse == STEP_SITES && n == STEP_SITES) return half_step;   /* (every slot in use: never seen) */
        if (reuse != STEP_SITES) i = reuse;
        step_sites[i].caller = caller; step_sites[i].thread = thread; step_sites[i].last = frame_half_ticks - ticks;
    }
    if (step_sites[i].last != frame_half_ticks) {
        float gap = (float)(frame_half_ticks - step_sites[i].last) / (float)ticks, most = half_step > 1 ? half_step : 1;
        step_sites[i].step = gap < most ? gap : most;
        step_sites[i].last = frame_half_ticks;
    }
    return step_sites[i].step;
}
/* Two ways a frame's length picked a pose that lasted one frame (patches/series/944). COLO_POSE_FIX=0 brings them back,
 * COLO_POSE_LOG=1 logs each; COLO_TEST_HITCH=n:ms holds every nth frame that long, as a phone does now and then. */
static int pose_env(const char* name, int otherwise) { const char* e = getenv(name); return e ? atoi(e) : otherwise; }
/* A partner steps to where the leader went on the frame before, so its way is as long as that frame was, and its speed is
 * that way over that frame's step. Over this frame's, one that took longer than the last read as standing still. A
 * partner that is behind goes no further than this frame's step, hence the shorter of the two. */
float colo_partner_step(float step, float length)
{
    static float last;
    static int fix = -1, log;
    if (fix < 0) { fix = pose_env("COLO_POSE_FIX", 1); log = pose_env("COLO_POSE_LOG", 0); }
    const float was = last, by = was > 0 && was < step ? was : step;
    last = step;
    if (log && length > 0) colo_log("pose: partner %u step %.3f before %.3f way %.3f speed %.3f, was %.3f\n", retrace_count, step, was, length,
                                    length / by > 1 ? 1 : length / by, length / step > 1 ? 1 : length / step);
    return fix ? by : step;
}
/* A place that has been idle gets a whole retrace (colo_frame_step_at), so at 120 fps a person who set off went twice as
 * far on that frame as the half their speed was then counted by, and ran for a frame. Whoever counts the speed holds
 * the step. */
static float people_step;
void colo_people_step_hold(float step) { people_step = step; }
float colo_people_step(float step)
{
    static int fix = -1, log;
    if (fix < 0) { fix = pose_env("COLO_POSE_FIX", 1); log = pose_env("COLO_POSE_LOG", 0); }
    if (people_step <= 0) return step;
    if (log && people_step != step) colo_log("pose: person %u step %.3f, was %.3f\n", retrace_count, people_step, step);
    return fix ? people_step : step;
}
/* The hero's own pose goes by the way they really went, which jumps for a frame when they rub along a wall or something
 * takes longer: the middle one of the last three, so a pose that would last one frame is never shown. After a pause
 * (a door, a talk) it starts afresh. */
float colo_leader_pose(float amount)
{
    static float a, b; static u32 seen;
    static int fix = -1, log;
    if (fix < 0) { fix = pose_env("COLO_POSE_FIX", 1); log = pose_env("COLO_POSE_LOG", 0); }
    if (retrace_count - seen > 6) a = b = amount;
    seen = retrace_count;
    const float lo = a < b ? a : b, hi = a < b ? b : a, mid = amount < lo ? lo : amount > hi ? hi : amount;
    a = b; b = amount;
    if (log) colo_log("pose: leader %u %.3f shown %.3f\n", retrace_count, amount, fix ? mid : amount);
    return fix ? mid : amount;
}
/* Test aid: COLO_TEST_PLACE=retrace:x:y:z[,...] puts Colosseum's player there, on the highest floor under it */
static void test_place(void)
{
#if !COLO_XD
    static const char* at; static int init;
    if (!init) { init = 1; at = getenv("COLO_TEST_PLACE"); }
    u32 when; float p[3];
    if (!at || sscanf(at, "%u:%f:%f:%f", &when, &p[0], &p[1], &p[2]) != 4 || retrace_count < when) return;
    at = strchr(at, ',');
    if (at) at++;
    extern void heroMoveGetHeroPos(u32 out);
    extern void std059_characterSetPosition(u32 group, u32 index, float x, float y, float z);
    extern u8 heroMoveGetResID(gptr group, gptr id, s32 member);
    static gptr m; if (!m) m = colo_low_alloc(32);
    heroMoveGetHeroPos(m);
    colo_log("place: %u from %.1f %.1f %.1f to %.1f %.1f %.1f\n", retrace_count, rdf32(m), rdf32(m + 4), rdf32(m + 8), p[0], p[1], p[2]);
    heroMoveGetResID(m + 16, m + 20, 0);
    if (p[1] > -9000) std059_characterSetPosition(rd32(m + 16), rd32(m + 20), p[0], p[1], p[2]);
#endif
}
void colo_test_hitch(void)
{
    test_place();
    static int every = -1, ms; static u32 n;
    if (every < 0) { const char* e = getenv("COLO_TEST_HITCH"); every = 0; if (e) sscanf(e, "%d:%d", &every, &ms); }
    if (every <= 0 || ++n % (u32)every) return;
    extern u64 colo_time_ticks(void);
    for (const u64 t = colo_time_ticks(); colo_time_ticks() - t < (u64)ms * 40500u; ) {}
}
/* Test aid: COLO_HALF_WRITES=file at 120 fps. The frames between retraces (step 0) should move only what is shown, so
 * this lists the words of game memory they change (snapshots at each frame's start, compared at its end: the game's
 * statics and the REL homes, or with COLO_HALF_WRITES_ALL=1 all its memory, one frame in 3), rewritten every 600 retraces. Every 4th frame on a retrace is held a tick longer (a whole retrace's step,
 * where the others have half), so each word also has its change on those frames against the frames on a retrace of
 * half a step: what goes by the frame's step changes twice as much on the long ones (a ratio of 2), and what changes by
 * a fixed amount every frame as much (1), which between retraces too is twice 60 fps's speed. */
#include <stdio.h>
enum { HW_SPAN = (COLO_REL_BASE + 0x00200000u - MEM1_BASE) / 4, HW_SLOTS = 1 << 20 };
enum { HW_SHORT, HW_HALF, HW_LONG };   /* a frame on a retrace of half a step, one between retraces, one held a tick longer */
typedef struct { u32 addr, n[3], last_d[3], first, last; float mag[3], lo[3]; } HalfWord;   /* lo: the least change */
static HalfWord* hw_tab;
static u32* hw_snap;
static int hw_on = -1, hw_kind = -1;   /* hw_kind: the frame running now */
static u32 hw_frames[3];
/* the game's statics (the DOL's data and bss) and the REL homes, every frame; COLO_HALF_WRITES_ALL=1: all of it, the
 * heap too (people, models), one frame in 3 */
#if COLO_XD   /* (XD's statics; its modules are in its heap) */
static u32 hw_regions[2][2] = { { (0x802E9F80u - MEM1_BASE) / 4, (0x804EFD84u - MEM1_BASE) / 4 } };
static u32 hw_nregions = 1;
#else
static u32 hw_regions[2][2] = { { (0x80266360u - MEM1_BASE) / 4, (0x8047E740u - MEM1_BASE) / 4 },
                                { (COLO_REL_BASE - MEM1_BASE) / 4, HW_SPAN } };
static u32 hw_nregions = 2;
#endif
static int hw_all;   /* COLO_HALF_WRITES_ALL */
static HalfWord* hw_find(u32 addr)
{
    u32 i = (addr * 2654435761u) & (HW_SLOTS - 1);
    for (u32 n = 0; n < HW_SLOTS; n++, i = (i + 1) & (HW_SLOTS - 1)) {
        if (hw_tab[i].addr == addr) return &hw_tab[i];
        if (!hw_tab[i].addr) { hw_tab[i].addr = addr; return &hw_tab[i]; }
    }
    return NULL;
}
static void hw_report(void)
{
    FILE* f = fopen(getenv("COLO_HALF_WRITES"), "w");
    if (!f) return;
    fprintf(f, "# frames short %u half %u long %u; addr n_short n_half n_long d_short d_half d_long mag_short mag_half mag_long first last lo_short lo_half lo_long\n",
            hw_frames[0], hw_frames[1], hw_frames[2]);
    for (u32 i = 0; i < HW_SLOTS; i++) {
        const HalfWord* w = &hw_tab[i];
        if (w->addr && w->n[HW_HALF])
            fprintf(f, "%08x %u %u %u %08x %08x %08x %g %g %g %08x %08x %g %g %g\n", w->addr, w->n[0], w->n[1], w->n[2], w->last_d[0], w->last_d[1],
                    w->last_d[2], w->mag[0], w->mag[1], w->mag[2], w->first, w->last, w->lo[0], w->lo[1], w->lo[2]);
    }
    fclose(f);
}
static float hw_float(u32 v) { float f; memcpy(&f, &v, 4); return f; }
/* at a frame's end (compare), then at the next one's start (snapshot) */
static void hw_frame_end(void)
{
    if (hw_on < 0) {
        hw_on = getenv("COLO_HALF_WRITES") && colo_fps() >= 120;
        if (hw_on) { hw_tab = calloc(HW_SLOTS, sizeof *hw_tab); hw_snap = malloc((size_t)HW_SPAN * 4); hw_on = hw_tab && hw_snap; }
        if (hw_on && getenv("COLO_HALF_WRITES_ALL")) { hw_regions[0][0] = 0; hw_regions[0][1] = HW_SPAN; hw_nregions = 1; hw_all = 1; }
        return;
    }
    if (!hw_on || hw_kind < 0) return;
    const u32* now = (const u32*)G(MEM1_BASE);
    hw_frames[hw_kind]++;
    for (u32 r = 0; r < hw_nregions; r++)
    for (u32 i = hw_regions[r][0]; i < hw_regions[r][1]; i++) {
        if ((i & 1023) == 0 && i + 1024 <= hw_regions[r][1] && !memcmp(now + i, hw_snap + i, 4096)) { i += 1023; continue; }
        if (now[i] == hw_snap[i]) continue;
        HalfWord* w = hw_find(MEM1_BASE + i * 4);
        if (!w) break;
        const u32 was = __builtin_bswap32(hw_snap[i]), is = __builtin_bswap32(now[i]);
        if (!w->n[0] && !w->n[1] && !w->n[2]) w->first = was;
        w->n[hw_kind]++;
        w->last_d[hw_kind] = is - was;
        const float fa = hw_float(was), fb = hw_float(is), d = fb - fa;
        if (fa == fa && fb == fb && fabsf(fa) < 1e6f && fabsf(fb) < 1e6f) {
            w->mag[hw_kind] += fabsf(d);
            if (d != 0 && (w->lo[hw_kind] == 0 || fabsf(d) < w->lo[hw_kind])) w->lo[hw_kind] = fabsf(d);
        }
        w->last = is;
    }
    hw_kind = -1;
    static u32 reported;
    if (retrace_count - reported >= 600) { reported = retrace_count; hw_report(); }
}
static void hw_frame_start(int between, float step)
{
    static u32 n;
    if (hw_on <= 0 || (hw_all && ++n % 3)) return;   /* all of it: one frame in 3, so the game keeps its speed */
    for (u32 r = 0; r < hw_nregions; r++)
        memcpy(hw_snap + hw_regions[r][0], (const u32*)G(MEM1_BASE) + hw_regions[r][0], (size_t)(hw_regions[r][1] - hw_regions[r][0]) * 4);
    hw_kind = between ? HW_HALF : step > 0.75f ? HW_LONG : HW_SHORT;
}
/* the frame to hold a tick longer (every 4th on a retrace, with the probe on) */
static int hw_long_next(void)
{
    static u32 n;
    return hw_on > 0 && ++n % 4 == 0;
}
/* 120 fps on a phone that can't keep to it (8x anti-aliasing, a hot phone): some frames take one tick and some two, at
 * random. The camera goes to where the hero was a frame before, so the hero and the partner were thrown about on the
 * screen by the difference, however right each step was. Once LATE of the last SEEN frames ran past their tick, every frame
 * takes a whole retrace, as at 60 fps. After a while 120 is tried again: 2 seconds, then twice as long each time it
 * fails at once, up to 32. COLO_STEADY=0 never holds. Fast-forward is left alone. */
static int steady_held;
static u32 steady_until, steady_freed, steady_wait;
static u64 steady_late;   /* the last frames, a bit each */
static int steady_heavy;  /* held: frames in a row whose own work ran past a tick (120 isn't worth a try) */
void colo_vi_try_again(void) { steady_held = steady_heavy = 0; steady_wait = 0; steady_late = 0; }
static void steady_frame(u32 took)
{
    enum { SEEN = 60, LATE = 8, FIRST = 120, MOST = 1920 };   /* frames, and retraces */
    extern volatile int colo_fast_forward;
    static int on = -1;
    if (on < 0) on = pose_env("COLO_STEADY", 1);
    if (!on || colo_fps() != 120 || colo_det || colo_fast_forward) { steady_held = 0; steady_late = 0; return; }
    if (steady_held) {
        if ((s32)(retrace_count - steady_until) < 0 || steady_heavy > 6) return;
        steady_held = 0; steady_late = 0; steady_freed = retrace_count;
        return;
    }
    steady_late = (steady_late << 1 | (took > 1)) & ((1ull << SEEN) - 1);
    if (__builtin_popcountll(steady_late) < LATE) return;
    steady_wait = steady_wait && retrace_count - steady_freed < 600 ? steady_wait * 2 : FIRST;
    if (steady_wait > MOST) steady_wait = MOST;
    steady_until = retrace_count + steady_wait;
    steady_held = 1; steady_heavy = 0;
    static int told;
    if (told++ < 40) colo_log("120 fps: too much for now, 60 for %u s\n", steady_wait / 60);
}
/* whether the frame that began at frame_half_ticks has to wait for another tick */
static int frame_must_wait(void)
{
    const u32 gone = half_ticks - frame_half_ticks;
    return !gone || (steady_held && (gone < 2 || !(half_ticks & 1)));   /* (odd: a retrace) */
}
/* a frame of the game's begins: its step in retraces (half_step), and whether it began between retraces */
static void frame_begins(void)
{
    const u32 took = half_ticks - frame_half_ticks;
    steady_frame(took);
    half_step = (float)took / (float)colo_vi_ticks(); frame_half_ticks = half_ticks;
    frame_ticks_lately += ((float)(took < UNLIMITED_TICKS ? took : UNLIMITED_TICKS) - frame_ticks_lately) * 0.2f;
    frame_between = retrace_count == frame_retrace && half_step != 0;
    static int step_log = -1;   /* test aid: COLO_STEP_LOG=1, each frame's step (frame dumps are numbered by GXPC_FrameCount) */
    if (step_log < 0) step_log = getenv("COLO_STEP_LOG") != NULL;
    if (step_log) colo_log("step %u %.1f %d\n", GXPC_FrameCount(), half_step, frame_between);
    hw_frame_start(frame_between, half_step);
    frame_retrace = retrace_count;
}
/* Frame rate changed at runtime (host/settings.c -> host/sdk.c): clear the half-tick state so leaving 120 fps or
 * unlimited restores whole-retrace timing immediately and entering them starts cleanly on the next tick. */
void colo_vi_fps_changed(void)
{
    half_ticks &= ~(UNLIMITED_TICKS - 1u);
    colo_vi_try_again();
    frame_ticks_lately = 0.0f;
    frame_half_ticks = half_ticks;
    half_step = 0.0f;
    frame_between = 0;
    frame_waiting = 0;
    frame_retrace = retrace_count - 1;
    memset(step_sites, 0, sizeof step_sites);
}
/* A frame that finds no frame buffer free waits for one here (HSD_VIWaitXFBDrawEnable, patches/series/946): at 120 fps
 * they turn over on every tick. Waiting for the retrace, one late frame left the next to begin on a retrace, find none
 * free again and wait for the one after: the game stayed at 60 fps, in and out of it, long after what was slow.
 * COLO_BUFFER_WAIT=0 brings that back. */
void VIWaitForRetrace(void);
void colo_vi_buffer_wait(void)
{
    static int fix = -1;
    if (fix < 0) fix = pose_env("COLO_BUFFER_WAIT", 1);
    if (!fix || colo_fps() < 120) { VIWaitForRetrace(); return; }
    extern void colo_poll(void);
    const u32 h = half_ticks;
    colo_poll();
    VIInit();
    while (half_ticks == h) OSSleepThread(vi_waitq);
}
void VIWaitForRetrace(void)
{
    test_crash();
    dump_mem();
    boot_floor_check();
#if !COLO_XD   /* (XD's frame is its GSgfxRender: host/xd/presence.c) */
    extern void colo_shader_warmup_frame(void);
    colo_shader_warmup_frame();
    extern void colo_presence_frame(void);
    colo_presence_frame();
    extern void colo_battle_speed_frame(void);
    colo_battle_speed_frame();
    extern void colo_battle_light_frame(void);
    colo_battle_light_frame();   /* (host/battlelight.c) */
    extern void colo_launcher_frame(void);
    colo_launcher_frame();   /* (host/launcherlink.c: before what it may answer) */
    extern void colo_shadowtrade_frame(void);
    colo_shadowtrade_frame();
#endif
    extern void colo_poll(void);
    u32 c = retrace_count, h = half_ticks;
    int frame = frame_waiting;
    frame_waiting = 0;
    colo_poll();
    VIInit();
    if (frame) hw_frame_end();
    /* 120 fps: a frame waits for a tick after the one it began on, and one that ran past it (a slow frame, a present
     * the display held) starts the next at once, as Super Mario Sunshine's port keeps its frames to a schedule: waiting
     * for a tick after the late one lost a frame each time, and a PC a little short of 120 drew 60, unevenly */
    if (frame) h = frame_half_ticks;
    if (frame && steady_held) steady_heavy = half_ticks - h > 1 ? steady_heavy + 1 : 0;
    if (frame && hw_long_next()) while (colo_fps() >= 120 && half_ticks - frame_half_ticks < 2) OSSleepThread(vi_waitq);   /* (COLO_HALF_WRITES) */
    while (frame && colo_fps() >= 120 ? frame_must_wait() : retrace_count == c) OSSleepThread(vi_waitq);
    if (frame && colo_fps() >= 120) frame_begins();
}

/* XD: a frame begins (GSgfxVideoSetupNextFrame, host/sdk.c colo_xd_frame_start). XD paces itself (its triple buffer
 * flips in the retrace callbacks, on the ticks between retraces too at 120 fps), so the frame's step and whether it
 * began between retraces are taken here instead of in VIWaitForRetrace, for host code and the test aids alike. */
void colo_vi_xd_frame(void)
{
    if (colo_fps() < 120) return;
    hw_frame_end();
    if (steady_held) steady_heavy = half_ticks - frame_half_ticks > 1 ? steady_heavy + 1 : 0;
    VIInit();
    while (steady_held && frame_must_wait()) OSSleepThread(vi_waitq);
    frame_begins();
    colo_test_hitch();
}
