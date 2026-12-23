/* The Dolphin OS for the port: threads, scheduling, interrupts, alarms, time,
 * message queues, mutexes and condition variables.
 *
 * Every OSThread runs on a host thread of its own, but exactly one of them runs
 * at a time, chosen as the GameCube scheduler chooses (highest priority first,
 * lowest number wins; a woken thread of higher priority preempts the current
 * one at the next scheduling point). Interrupts (retrace, alarms, completed DVD
 * and ARAM transfers, GX draw-done) are queued by host threads and delivered on
 * the running game thread at safe points: when it enables interrupts, waits,
 * sleeps, or reads the pad. Game structures (OSThread, OSMessageQueue, ...) keep
 * their retail layout in guest memory; the scheduler's own bookkeeping is here.
 */
#define _GNU_SOURCE
#include "colo.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include <errno.h>
#include <sched.h>
#include <setjmp.h>
#ifdef _WIN32
/* nothing may unwind through game frames (win32.c): only registers are restored */
typedef void* colo_jmp_buf[5];
#define colo_setjmp(b) __builtin_setjmp(b)
#define colo_longjmp(b) __builtin_longjmp(b, 1)
#else
#include <sys/mman.h>
#ifdef __APPLE__   /* colo_mmap_noreplace (macos.c) */
#define MAP_FIXED_NOREPLACE 0
#define mmap(...) colo_mmap_noreplace(__VA_ARGS__)
#endif
typedef jmp_buf colo_jmp_buf;
#define colo_setjmp(b) setjmp(b)
#define colo_longjmp(b) longjmp(b, 1)
/* a host thread running game code: its stack below 4 GiB */
static int colo_thread_create(pthread_t* t, void* (*fn)(void*), void* arg, gptr stack, u32 size)
{
    pthread_attr_t a; pthread_attr_init(&a);
    pthread_attr_setstack(&a, G(stack), size);
    int r = pthread_create(t, &a, fn, arg);
    pthread_attr_destroy(&a);
    return r;
}
#endif

#define TIMER_CLOCK (162000000u / 4u)
#define MAX_THREADS 64

/* TS_CANCELLED: retired by OSCancelThread (or by OSCreateThread reusing its OSThread); its host
 * thread is still parked in wait_turn until it wakes and ends, so the slot is not free yet */
enum { TS_READY = 1, TS_RUNNING = 2, TS_WAITING = 4, TS_MORIBUND = 8, TS_CANCELLED = 16 };

typedef struct HThread {
    gptr guest;          /* OSThread* */
    pthread_t pt;
#if COLO_ANDROID
    volatile int tid;    /* the system's number for it, once it runs (fullspeed.h) */
#endif
    pthread_cond_t cv;
    s32 prio;
    int state;
    s32 suspend;
    gptr waitq;          /* OSThreadQueue* it sleeps on */
    volatile int ie;     /* interrupts enabled (read by the async thread) */
    gptr func, param;
    u32 exitval;
    int detached;
    u64 order;           /* FIFO among equal priorities */
    gptr stack;
    u32 stack_size;
    int pooled;          /* its stack is OSCreateThread's: handed on (spare_locked) as its host thread ends */
    colo_jmp_buf exit_jb;   /* back to thread_main when cancelled */
    unsigned long os_id;    /* the system's id of its thread (the stuck check's notes: beside the window's) */
} HThread;

static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
static void colo_det_poll_now(void);
static pthread_cond_t ev_cv = PTHREAD_COND_INITIALIZER;
static HThread threads[MAX_THREADS];
/* The stacks of OSCreateThread's host threads that have ended, for the next ones. The game makes a thread for many
 * short jobs: each Colosseum movie makes three (the THP reader and the video and audio decoders), and the title's
 * attract demo plays one every three minutes. With a new 1 MiB stack apiece, a game left at the title
 * filled the stacks' region (256 MiB) in about four hours: "low_alloc 100000 failed" (a Dec 11 report). A host thread
 * puts its stack here as the last thing it does under L, while it still runs on it; the next OSCreateThread joins
 * that host thread (so it has really ended) before it starts another on the stack. The guard below each stack stays. */
typedef struct { pthread_t pt; gptr stack; } Spare;
static Spare spares[MAX_THREADS];
static int nspares;
unsigned colo_threads_made, colo_thread_stacks_made;
static void spare_locked(gptr stack)
{
    if (stack && nspares < MAX_THREADS) spares[nspares++] = (Spare){ pthread_self(), stack };
}
static int nthreads;
static HThread* cur;
static u64 order_ctr;
static int sched_disabled;
static int in_interrupt;
volatile int colo_quit;
static __thread HThread* self;

/* ---------------------------------------------------------------- time */
/* COLO_DETERMINISTIC=1, for tools/regress: no wall clock, so a run with the same input does the
 * same thing every time. A retrace happens only when no game thread can run (the console would
 * idle until it), or when a loop waiting for time has used up the field; the clock is the
 * retraces so far plus a small step per read inside a field. Nothing runs from a timer: no
 * retrace or async thread, and the AI interrupt follows the retraces (audio.c). */
int colo_det;
#define DET_START 0x100000ull
#define DET_FIELD ((u64)TIMER_CLOCK * 1001 / 60000)
#define DET_READ_STEP 64
#define DET_SPINS 4096
static u64 det_field_start = DET_START, det_step;
static u32 det_spins;
static u64 det_field_len(void)
{
    extern volatile int colo_battle_tenths;   /* a battle's animations: retraces come faster */
    return DET_FIELD * 10 / (u64)colo_battle_tenths;
}
static struct timespec t0;
u64 colo_time_ticks(void)
{
    if (colo_det) return det_field_start + det_step;
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    u64 ns = (u64)(t.tv_sec - t0.tv_sec) * 1000000000ull + (u64)(t.tv_nsec - t0.tv_nsec);
    return ns * (TIMER_CLOCK / 1000000) / 1000 + 0x100000ull;
}
/* the game reading the clock: deterministic time passes with each read */
static u64 game_clock(void)
{
    if (colo_det) {
        u64 len = det_field_len();
        det_step += DET_READ_STEP;
        if (det_step >= len) { det_step = len - 1; colo_det_poll_now(); }
    }
    return colo_time_ticks();
}
s64 OSGetTime(void) { return (s64)game_clock(); }
u32 OSGetTick(void) { return (u32)game_clock(); }
s64 __OSGetSystemTime(void) { return (s64)game_clock(); }

/* ---------------------------------------------------------------- low memory */
#ifndef _WIN32   /* win32.c */
static gptr low_next = COLO_LOW_BASE;
#ifndef __APPLE__   /* (macOS reserves it in colo_macos_load_game) */
/* The region, reserved before main. Linux starts the heap (brk) at a random point up to 1 GiB past
 * the executable's end (6.9 and later; 32 MiB before), and malloc grows it upward from there. The
 * executable ends near 0x21600000, so the heap can start as high as 0x61600000, and the packs the
 * game reads at start then took it past 0x70000000 before the first stack was mapped there:
 * "low_alloc 70000000 failed ... File exists". Reserved, the heap stops below it (malloc goes on
 * with mmap) and colo_low_alloc only makes its pages usable. Where it cannot be reserved, each
 * allocation maps its own pages, as before. */
static int low_reserved;
__attribute__((constructor)) static void reserve_low(void)
{
    void* p = mmap(G(COLO_LOW_BASE), COLO_LOW_END - COLO_LOW_BASE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == G(COLO_LOW_BASE)) low_reserved = 1;
    else if (p != MAP_FAILED) munmap(p, COLO_LOW_END - COLO_LOW_BASE);   /* (a kernel without MAP_FIXED_NOREPLACE) */
}
#endif
gptr colo_low_alloc(u32 size)
{
    size = (size + 0xFFFF) & ~0xFFFFu;
    pthread_mutex_lock(&L);
    gptr a = low_next; low_next += size + 0x10000;
    pthread_mutex_unlock(&L);
    if ((u64)a + size > COLO_LOW_END)
        colo_fatal("low_alloc %x failed: the game's thread stack region %x-%x is full after %u game threads (%u stacks made for "
                   "them; the rest is the port's buffers)", size, COLO_LOW_BASE, COLO_LOW_END, colo_threads_made, colo_thread_stacks_made);
#ifdef __APPLE__
    /* the region is reserved (colo_macos_load_game); what is not handed out stays a guard */
    int ok = mprotect(G(a), size, PROT_READ | PROT_WRITE) == 0;
#else
    int ok = low_reserved ? mprotect(G(a), size, PROT_READ | PROT_WRITE) == 0
                          : mmap(G(a), size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == G(a);
#endif
    if (!ok) {
        int err = errno;
        colo_crash_mark(a, size);   /* the report shows what is in the way */
        colo_fatal("low_alloc %x failed: %#x bytes, %#x already used from %x (%u game threads, %u stacks): %s", a, size,
                   a - COLO_LOW_BASE, COLO_LOW_BASE, colo_threads_made, colo_thread_stacks_made, strerror(err));
    }
    return a;
}
#endif

/* ---------------------------------------------------------------- deferred interrupts */
typedef struct { void (*fn)(void*); void* arg; } Deferred;
static Deferred dq[1024];
static unsigned dq_head, dq_tail;
static volatile int pending;          /* anything to deliver */
static volatile u32 retrace_pending;
volatile int colo_irq_hint;           /* pending | retrace_pending, read on the indirect-call path */

void colo_defer(void (*fn)(void*), void* arg)
{
    pthread_mutex_lock(&L);
    dq[dq_tail++ & 1023] = (Deferred){fn, arg};
    pending = 1; colo_irq_hint = 1;
    pthread_cond_broadcast(&ev_cv);
    pthread_mutex_unlock(&L);
}

/* Completion callbacks (DVD, ARAM) also get delivered beside a game thread that
 * keeps interrupts enabled but spins without reaching a safe point (a loop polling
 * the state the callback sets), as the console's interrupt would preempt it. */
static Deferred aq[1024];
static unsigned aq_head, aq_tail;
static volatile u64 last_safe_point;
static pthread_mutex_t async_lock = PTHREAD_MUTEX_INITIALIZER;
void colo_defer_async(void (*fn)(void*), void* arg)
{
    pthread_mutex_lock(&async_lock);
    aq[aq_tail++ & 1023] = (Deferred){fn, arg};
    pthread_mutex_unlock(&async_lock);
    colo_irq_hint = 1;
    pthread_mutex_lock(&L); pending = 1; pthread_cond_broadcast(&ev_cv); pthread_mutex_unlock(&L);
}
/* An ARAM transfer's completion, ahead of the queue: the hardware's DMA of a few KiB is done in microseconds, long
 * before the next disc read is. XD's file cache has 8 transfer slots, freed by these callbacks; behind a queue of disc
 * completions (each posting another transfer) it ran out of them */
static Deferred pq[256];
static unsigned pq_head, pq_tail;
void colo_defer_async_first(void (*fn)(void*), void* arg)
{
    pthread_mutex_lock(&async_lock);
    pq[pq_tail++ & 255] = (Deferred){fn, arg};
    pthread_mutex_unlock(&async_lock);
    colo_irq_hint = 1;
    pthread_mutex_lock(&L); pending = 1; pthread_cond_broadcast(&ev_cv); pthread_mutex_unlock(&L);
}
static int run_async_one(void)
{
    pthread_mutex_lock(&async_lock);
    if (pq_head != pq_tail) {
        Deferred d = pq[pq_head++ & 255];
        pthread_mutex_unlock(&async_lock);
        d.fn(d.arg);
        return 1;
    }
    if (aq_head == aq_tail) { pthread_mutex_unlock(&async_lock); return 0; }
    Deferred d = aq[aq_head++ & 1023];
    pthread_mutex_unlock(&async_lock);
    d.fn(d.arg);
    return 1;
}

/* alarms */
typedef struct { gptr alarm; u64 fire; u64 period; gptr handler; int used; } HAlarm;
static HAlarm alarms[256];
static void deliver_locked(void);
int alarm_due(void);

/* ---------------------------------------------------------------- scheduling */
#ifdef _WIN32
extern unsigned long colo_os_thread_id(void);   /* win32.c */
#elif defined(__APPLE__)
static unsigned long colo_os_thread_id(void) { uint64_t id = 0; pthread_threadid_np(NULL, &id); return (unsigned long)id; }
#else
#include <sys/syscall.h>
static unsigned long colo_os_thread_id(void) { return (unsigned long)syscall(SYS_gettid); }
#endif

static HThread* find(gptr g)
{
    for (int i = 0; i < nthreads; i++)
        if (threads[i].guest == g && threads[i].state) return &threads[i];
    return NULL;
}

static HThread* pick(void)
{
    HThread* best = NULL;
    for (int i = 0; i < nthreads; i++) {
        HThread* t = &threads[i];
        if (!(t->state & (TS_READY | TS_RUNNING)) || t->suspend > 0) continue;
        if (!best || t->prio < best->prio || (t->prio == best->prio && t->order < best->order)) best = t;
    }
    return best;
}

static void wait_turn(HThread* me)
{
    for (;;) {
        /* cancelled while parked: end the host thread (thread_main, with L held) */
        if (me->state == TS_CANCELLED) colo_longjmp(me->exit_jb);
        if (cur == me) return;
        pthread_cond_wait(&me->cv, &L);
    }
}

static u64 next_deadline(void);
static void det_advance_locked(void);

/* Choose the thread to run; the caller holds L and is `self`. Returns when self runs again. */
static void reschedule(void)
{
    HThread* me = self;
    for (;;) {
        HThread* n = sched_disabled && me && (me->state & (TS_READY | TS_RUNNING)) && me->suspend <= 0 ? me : pick();
        if (n) {
            if (n != cur) {
                if (cur && cur->state == TS_RUNNING) { cur->state = TS_READY; }
                cur = n; n->state = TS_RUNNING;
                pthread_cond_signal(&n->cv);
            }
            break;
        }
        /* nothing runnable: idle here, delivering interrupts on this thread (unless a handler
         * is running elsewhere: then wait, which lets it take L) */
        if ((pending || retrace_pending) && !in_interrupt) {
            HThread* saved = cur; cur = me;
            int ie = me->ie; me->ie = 1;
            deliver_locked(); me->ie = ie; cur = saved;
            continue;
        }
        if (colo_det && !in_interrupt) { det_advance_locked(); continue; }
        u64 dl = next_deadline();
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
        u64 now = colo_time_ticks();
        u64 wait_ns = dl > now ? (dl - now) * 1000ull / (TIMER_CLOCK / 1000000) : 0;
        if (wait_ns > 4000000) wait_ns = 4000000;
        ts.tv_nsec += wait_ns; while (ts.tv_nsec >= 1000000000) { ts.tv_nsec -= 1000000000; ts.tv_sec++; }
        pthread_cond_timedwait(&ev_cv, &L, &ts);
        if (alarm_due()) pending = 1;
    }
    if (me && me->state != TS_MORIBUND) wait_turn(me);
}

int alarm_due(void);

/* ---------------------------------------------------------------- interrupts */
static void* last_disable_ra;
/* completion callbacks the async thread runs beside the game (see async_thread): like an
 * interrupt, never inside a section that has interrupts off */
static volatile int async_busy;

s32 OSDisableInterrupts(void)
{
    HThread* t = self; if (!t) return 0;
    int o = t->ie; if (o) last_disable_ra = __builtin_return_address(0);
    t->ie = 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    while (__atomic_load_n(&async_busy, __ATOMIC_SEQ_CST)) sched_yield();
    return o;
}
s32 OSEnableInterrupts(void)
{
    HThread* t = self; if (!t) return 1;
    int o = t->ie; t->ie = 1;
    if (pending || retrace_pending) colo_poll();
    return o;
}
static void* last_restore_ra; static s32 last_restore_level;
s32 OSRestoreInterrupts(s32 level)
{
    HThread* t = self; if (!t) return 0;
    last_restore_ra = __builtin_return_address(0); last_restore_level = level;
    int o = t->ie; t->ie = level ? 1 : 0;
    if (level && (pending || retrace_pending)) colo_poll();
    return o;
}

void colo_vi_retrace_locked(void);   /* vi.c */

static int irq_outer_ie;   /* while a handler runs: whether the context it interrupted had interrupts on */
static void deliver_locked(void)
{
    if (in_interrupt) return;
    in_interrupt = 1;
    /* returning from an interrupt restores the interrupted context's MSR: a handler may
     * leave interrupts off (MusyX's AI handler ends with OSDisableInterrupts) */
    HThread* ctx = self;
    int saved_ie = ctx ? ctx->ie : 0;
    irq_outer_ie = saved_ie;
    for (int guard = 0; guard < 64; guard++) {
        int did = 0;
        while (retrace_pending) {
            retrace_pending--;
            pthread_mutex_unlock(&L);
            if (ctx) ctx->ie = 0;   /* handlers run with interrupts off, as on the console */
            colo_vi_retrace_locked();
            if (ctx) ctx->ie = saved_ie;
            pthread_mutex_lock(&L);
            did = 1;
        }
        while (dq_head != dq_tail) {
            Deferred d = dq[dq_head++ & 1023];
            pthread_mutex_unlock(&L);
            if (ctx) ctx->ie = 0;   /* handlers run with interrupts off, as on the console */
            d.fn(d.arg);
            if (ctx) ctx->ie = saved_ie;
            pthread_mutex_lock(&L);
            did = 1;
        }
        pthread_mutex_unlock(&L);
        if (ctx) ctx->ie = 0;
        while (run_async_one()) did = 1;
        if (ctx) ctx->ie = saved_ie;
        pthread_mutex_lock(&L);
        u64 now = colo_time_ticks();
        for (int i = 0; i < 256; i++) {
            HAlarm* a = &alarms[i];
            if (!a->used || a->fire > now) continue;
            gptr al = a->alarm, h = a->handler;
            if (a->period) { while (a->fire <= now) a->fire += a->period; }
            else a->used = 0;
            pthread_mutex_unlock(&L);
            if (ctx) ctx->ie = 0;   /* handlers run with interrupts off, as on the console */
            colo_call(h, al, 0, 0, 0);
            if (ctx) ctx->ie = saved_ie;
            pthread_mutex_lock(&L);
            did = 1;
        }
        if (!did) break;
    }
    pending = (dq_head != dq_tail) || (aq_head != aq_tail) || (pq_head != pq_tail) || alarm_due();
    colo_irq_hint = pending || retrace_pending;
    if (ctx) ctx->ie = saved_ie;
    in_interrupt = 0;
}

void colo_poll(void)
{
    HThread* me = self;
    static int dbg = -1; static unsigned blocked;
    if (dbg < 0) dbg = getenv("COLO_DEBUG_IRQ") != NULL;
    if (dbg && me && (pending || retrace_pending) && (!me->ie || in_interrupt || cur != me) && !(++blocked % 100000))
        { extern void colo_print_addr(void*); colo_log("poll blocked: ie=%d in_irq=%d cur=%d pending=%d retrace=%u thread=%08x last disable from ", me->ie, in_interrupt, cur == me, pending, retrace_pending, me->guest); colo_print_addr(last_disable_ra); colo_log("   last restore(%d) from ", last_restore_level); colo_print_addr(last_restore_ra); }
    if (me && me->ie && in_interrupt && cur == me) {
        /* a handler that re-enabled interrupts (MusyX's synth tick) may wait for a completion. Each runs with
         * interrupts off, as the console's would, and as deliver_locked runs them: run with them on, a completion
         * that restored them (OSRestoreInterrupts of its own OSDisableInterrupts) took the next one inside itself,
         * and that one the next, 17 deep at XD's start; XD's file cache holds a transfer slot (8 of them) for each
         * write until its completion returns, and the 9th wrote through NULL (_fsysGetNewArq: _fsysAddTAG) */
        me->ie = 0;
        while (run_async_one()) {}
        me->ie = 1;
        return;
    }
    if (!me || !me->ie || in_interrupt || cur != me) return;
    last_safe_point = colo_time_ticks();   /* only where interrupts can be taken */
    if (!pending && !retrace_pending && !alarm_due()) return;
    pthread_mutex_lock(&L);
    deliver_locked();
    /* a handler may have woken a thread of higher priority */
    HThread* n = pick();
    if (n && n != me && n->prio < me->prio && !sched_disabled) reschedule();
    pthread_mutex_unlock(&L);
}

/* fn(arg) as an interrupt, on this thread and now, if the context it is in could take one: Windows holds the game's
 * thread in the window's event pump while the player drags, resizes or holds the window by its title bar (sms_gx's
 * held callback, from inside that pump; audio.c). Interrupts are on there (or it is a handler, PADRead's in the
 * retrace, that interrupted a context with them on) and no handler of fn's kind is running (the caller sees to that).
 * As deliver_locked runs a handler: interrupts off while it runs, then as they were, and the async thread's
 * completions not beside it (OSDisableInterrupts' handshake). No thread switch: a thread fn wakes runs at the next
 * safe point, after the pump returns. Returns 0, having run nothing, where the console could take no interrupt. */
int colo_run_held_interrupt(void (*fn)(void*), void* arg)
{
    HThread* me = self;
    if (!me || cur != me || colo_det) return 0;
    const int ie = me->ie;
    me->ie = 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    while (__atomic_load_n(&async_busy, __ATOMIC_SEQ_CST)) sched_yield();
    pthread_mutex_lock(&L);
    const int nested = in_interrupt;
    if (!(nested ? irq_outer_ie : ie)) { pthread_mutex_unlock(&L); me->ie = ie; return 0; }
    in_interrupt = 1;
    pthread_mutex_unlock(&L);
    fn(arg);
    pthread_mutex_lock(&L);
    in_interrupt = nested;
    pthread_mutex_unlock(&L);
    me->ie = ie;
    return 1;
}

/* deterministic: the next field starts */
/* COLO_DETERMINISTIC_PACE=1 (a test aid, for recordings): deterministic retraces no faster than the console's, so a
 * run plays at its real speed (a run that falls behind just runs as fast as it can) */
static void det_pace(void)
{
    static int on = -1;
    static struct timespec start;
    static u64 fields;
    if (on < 0) { const char* e = getenv("COLO_DETERMINISTIC_PACE"); on = e && *e && strcmp(e, "0"); clock_gettime(CLOCK_MONOTONIC, &start); }
    if (!on) return;
    fields++;
    const u64 due = fields * 1001000000ull / 60000ull * 1000ull;   /* ns: 1001/60000 s a field */
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    const u64 at = (u64)(now.tv_sec - start.tv_sec) * 1000000000ull + (u64)(now.tv_nsec - start.tv_nsec);
    if (due > at) { const u64 w = due - at; struct timespec ts = { (time_t)(w / 1000000000ull), (long)(w % 1000000000ull) }; nanosleep(&ts, NULL); }
}
static void det_tick_locked(void)
{
    det_pace();
    det_field_start += det_field_len(); det_step = 0; det_spins = 0;
    retrace_pending++; colo_irq_hint = 1;
    pthread_cond_broadcast(&ev_cv);
}
/* nothing can run: on to what comes next, the earliest alarm or the next field */
static void det_advance_locked(void)
{
    u64 next = det_field_start + det_field_len(), fire = next;
    for (int i = 0; i < 256; i++) if (alarms[i].used && alarms[i].fire < fire) fire = alarms[i].fire;
    if (fire < next) {
        if (fire > det_field_start + det_step) det_step = fire - det_field_start;
        pending = 1; colo_irq_hint = 1;
    } else det_tick_locked();
}
static void colo_det_poll_now(void)
{
    pthread_mutex_lock(&L);
    if (!retrace_pending) det_tick_locked();
    pthread_mutex_unlock(&L);
}
void colo_det_poll(void) { if (colo_det && ++det_spins >= DET_SPINS) colo_det_poll_now(); }

void colo_retrace_tick(void)   /* host timer thread, 60 Hz */
{
    pthread_mutex_lock(&L);
    retrace_pending++; colo_irq_hint = 1;
    pthread_cond_broadcast(&ev_cv);
    pthread_mutex_unlock(&L);
}

/* ---------------------------------------------------------------- alarms */
int alarm_due(void)
{
    u64 now = colo_time_ticks();
    for (int i = 0; i < 256; i++) if (alarms[i].used && alarms[i].fire <= now) return 1;
    return 0;
}
static u64 next_deadline(void)
{
    u64 d = colo_time_ticks() + TIMER_CLOCK / 240;
    for (int i = 0; i < 256; i++) if (alarms[i].used && alarms[i].fire < d) d = alarms[i].fire;
    return d;
}
static void alarm_set(gptr alarm, u64 fire, u64 period, gptr handler)
{
    pthread_mutex_lock(&L);
    int slot = -1;
    for (int i = 0; i < 256; i++) if (alarms[i].used && alarms[i].alarm == alarm) slot = i;
    if (slot < 0) for (int i = 0; i < 256; i++) if (!alarms[i].used) { slot = i; break; }
    if (slot < 0) colo_fatal("out of alarms");
    alarms[slot] = (HAlarm){alarm, fire, period, handler, 1};
    wr32(alarm, handler);
    pthread_cond_broadcast(&ev_cv);
    pthread_mutex_unlock(&L);
}
void OSInitAlarm(void) {}
void OSCreateAlarm(gptr alarm) { memset(G(alarm), 0, 0x28); }
void OSSetAlarm(gptr alarm, s64 tick, gptr handler) { alarm_set(alarm, colo_time_ticks() + (u64)tick, 0, handler); }
void OSSetAbsAlarm(gptr alarm, s64 time, gptr handler) { alarm_set(alarm, (u64)time, 0, handler); }
void OSSetPeriodicAlarm(gptr alarm, s64 start, s64 period, gptr handler) { alarm_set(alarm, (u64)start + (u64)period, (u64)period, handler); }
void OSCancelAlarm(gptr alarm)
{
    pthread_mutex_lock(&L);
    for (int i = 0; i < 256; i++) if (alarms[i].used && alarms[i].alarm == alarm) alarms[i].used = 0;
    pthread_mutex_unlock(&L);
}
void OSSetAlarmTag(gptr alarm, u32 tag) { (void)alarm; (void)tag; }
void OSCancelAlarms(u32 tag) { (void)tag; }

/* ---------------------------------------------------------------- threads */
static void* thread_main(void* p)
{
    HThread* t = p;
    self = t;
#if COLO_ANDROID
    t->tid = gettid();
#endif
    t->os_id = colo_os_thread_id();
    pthread_mutex_lock(&L);
    if (colo_setjmp(t->exit_jb)) {   /* cancelled (wait_turn): the slot is free once this thread is gone */
        spare_locked(self->pooled ? self->stack : 0);
        self->state = 0;
        pthread_mutex_unlock(&L);
        return NULL;
    }
    wait_turn(t);
    pthread_mutex_unlock(&L);
    u32 r = colo_call(t->func, t->param, 0, 0, 0);
    extern void OSExitThread(u32);
    OSExitThread(r);
    return NULL;
}

static HThread* new_thread(gptr guest, gptr func, gptr param, s32 prio, u32 attr)
{
    HThread* t = NULL;
    for (int i = 0; i < nthreads; i++) if (!threads[i].state) { t = &threads[i]; break; }
    if (!t) { if (nthreads >= MAX_THREADS) colo_fatal("too many threads"); t = &threads[nthreads++]; }
    memset(t, 0, sizeof *t);
    t->guest = guest; t->func = func; t->param = param; t->prio = prio; t->ie = 1;
    t->detached = (attr & 1) != 0;
    pthread_cond_init(&t->cv, NULL);
    t->order = ++order_ctr;
    return t;
}

static void guest_sync(HThread* t)
{
    u16 st = t->state == TS_MORIBUND ? 8 : t->state == TS_WAITING ? 4 : t->state == TS_RUNNING ? 2 : 1;
    wr16(t->guest + 0x2C8, st);
    wr32(t->guest + 0x2CC, (u32)t->suspend);
    wr32(t->guest + 0x2D0, (u32)t->prio);
}

/* Retire a thread that is not running (the caller holds L): it can never be scheduled again,
 * nothing finds it by its OSThread any more, and its host thread wakes up and ends. */
static int wake_queue_locked(gptr queue);
static void retire_locked(HThread* t)
{
    if (t->state == TS_MORIBUND) { t->state = 0; return; }   /* already ended: just free the slot */
    gptr g = t->guest;
    t->state = TS_CANCELLED; t->guest = 0; t->waitq = 0;
    pthread_cond_signal(&t->cv);
    if (g) { wr16(g + 0x2C8, 8); wake_queue_locked(g + 0x2E8); }   /* terminated, as on the console; wake joiners */
}

int OSCreateThread(gptr thread, gptr func, gptr param, gptr stack, u32 stackSize, s32 prio, u16 attr)
{
    memset(G(thread), 0, 0x318);
    pthread_mutex_lock(&L);
    /* the OSThread is being reused: whatever thread it held is gone (as on the console, where
     * the structure is the thread) */
    for (HThread* old; (old = find(thread)) && old != self;) retire_locked(old);
    HThread* t = new_thread(thread, func, param, prio, attr);
    t->state = TS_READY; t->suspend = 1;
    t->stack_size = 1u << 20;
    t->pooled = 1;
    colo_threads_made++;
    Spare spare = { 0 };
    if (nspares) spare = spares[--nspares];
    pthread_mutex_unlock(&L);
    if (spare.stack) {
        pthread_join(spare.pt, NULL);   /* it has ended, or is a step from it: nothing runs on the stack any more */
        t->stack = spare.stack;
    } else {
        t->stack = colo_low_alloc(t->stack_size);
        colo_thread_stacks_made++;
    }
    wr16(thread + 0x2CA, attr); wr32(thread + 0x2D4, (u32)prio);
    wr32(thread + 0x304, stack); wr32(thread + 0x308, stack - stackSize);
    guest_sync(t);
    if (colo_thread_create(&t->pt, thread_main, t, t->stack, t->stack_size)) colo_fatal("pthread_create");
    return 1;
}

s32 OSResumeThread(gptr thread)
{
    pthread_mutex_lock(&L);
    HThread* t = find(thread);
    s32 old = 0;
    if (t) {
        old = t->suspend;
        if (t->suspend > 0 && --t->suspend == 0) {
            t->order = ++order_ctr;
            guest_sync(t);
            HThread* me = self;
            if (me && !in_interrupt && t->prio < me->prio && !sched_disabled) reschedule();   /* from a handler: after it returns (colo_poll) */
        }
    }
    pthread_mutex_unlock(&L);
    return old;
}

s32 OSSuspendThread(gptr thread)
{
    pthread_mutex_lock(&L);
    HThread* t = find(thread);
    s32 old = 0;
    if (t) {
        old = t->suspend++;
        guest_sync(t);
        if (t == self) reschedule();
    }
    pthread_mutex_unlock(&L);
    return old;
}

void OSSleepThread(gptr queue)
{
    pthread_mutex_lock(&L);
    HThread* me = self;
    me->state = TS_WAITING; me->waitq = queue;
    guest_sync(me);
    reschedule();
    pthread_mutex_unlock(&L);
}

static int wake_queue_locked(gptr queue)
{
    int best = 0x7fffffff, n = 0;
    for (int i = 0; i < nthreads; i++) {
        HThread* t = &threads[i];
        if (t->state == TS_WAITING && t->waitq == queue) {
            t->state = TS_READY; t->waitq = 0; t->order = ++order_ctr; n++;
            guest_sync(t);
            if (t->suspend <= 0 && t->prio < best) best = t->prio;
        }
    }
    return best;
}

void OSWakeupThread(gptr queue)
{
    pthread_mutex_lock(&L);
    int best = wake_queue_locked(queue);
    HThread* me = self;
    if (me && !in_interrupt && best < me->prio && !sched_disabled) reschedule();
    pthread_mutex_unlock(&L);
}

void colo_wake_queue(gptr queue) { OSWakeupThread(queue); }

void OSYieldThread(void)
{
    static int dbg = -1; static unsigned n;
    if (dbg < 0) dbg = getenv("COLO_DEBUG_IRQ") != NULL;
    if (dbg && !(++n % 600)) colo_log("yield: ie=%d in_irq=%d pending=%d retrace=%u\n", self->ie, in_interrupt, pending, retrace_pending);
    pthread_mutex_lock(&L);
    HThread* me = self;
    me->order = ++order_ctr;
    reschedule();
    pthread_mutex_unlock(&L);
#if COLO_XD
    /* XD waits for the frame's retrace yielding in a loop (render.cpp's waitForDrawComplete): a turn of a wait, as
     * colo_spin's, so the deterministic clock's field ends (Colosseum's recorded runs keep their timing) */
    colo_det_poll();
#endif
    colo_poll();
}

void OSExitThread(u32 val)
{
    pthread_mutex_lock(&L);
    HThread* me = self;
    me->exitval = val;
    me->state = TS_MORIBUND;
    /* (taken now: once it is moribund and reschedule lets go of L, a join can free the slot for another thread) */
    const gptr stack = me->pooled ? me->stack : 0;
    me->pooled = 0;
    guest_sync(me);
    wake_queue_locked(me->guest + 0x2E8);
    if (cur == me) cur = NULL;
    reschedule();
    if (me->detached && me->state == TS_MORIBUND) me->state = 0;   /* (not the slot's next thread's) */
    spare_locked(stack);
    pthread_mutex_unlock(&L);
#ifdef _WIN32
    colo_thread_exit();
#else
#ifdef __APPLE__
    if (pthread_main_np()) colo_thread_exit();   /* the boot thread: back to colo_os_start */
#endif
    pthread_exit(NULL);
#endif
}

void OSCancelThread(gptr thread)
{
    pthread_mutex_lock(&L);
    HThread* t = find(thread);
    if (t && t != self) retire_locked(t);   /* (before: state 0, and the parked thread could wake into the slot's next owner) */
    pthread_mutex_unlock(&L);
    if (t == self) OSExitThread(0);
}

int OSJoinThread(gptr thread, gptr val)
{
    for (;;) {
        pthread_mutex_lock(&L);
        HThread* t = find(thread);
        if (!t || t->state == TS_MORIBUND) {
            if (t && val) wr32(val, t->exitval);
            if (t) t->state = 0;
            pthread_mutex_unlock(&L);
            return 1;
        }
        pthread_mutex_unlock(&L);
        OSSleepThread(thread + 0x2E8);
    }
}
void OSDetachThread(gptr thread) { pthread_mutex_lock(&L); HThread* t = find(thread); if (t) t->detached = 1; pthread_mutex_unlock(&L); }
gptr OSGetCurrentThread(void) { return self ? self->guest : 0; }
int OSIsThreadTerminated(gptr thread) { HThread* t = find(thread); return !t || t->state == TS_MORIBUND; }
int OSIsThreadSuspended(gptr thread) { HThread* t = find(thread); return t && t->suspend > 0; }
s32 OSGetThreadPriority(gptr thread) { HThread* t = find(thread); return t ? t->prio : 16; }
int OSSetThreadPriority(gptr thread, s32 prio)
{
    pthread_mutex_lock(&L);
    HThread* t = find(thread);
    if (t) { t->prio = prio; guest_sync(t); if (!in_interrupt && self) reschedule(); }
    pthread_mutex_unlock(&L);
    return 1;
}
void OSInitThreadQueue(gptr q) { wr32(q, 0); wr32(q + 4, 0); }
s32 OSDisableScheduler(void) { return sched_disabled++; }
s32 OSEnableScheduler(void) { s32 o = sched_disabled; if (sched_disabled) sched_disabled--; return o; }
gptr OSSetSwitchThreadCallback(gptr cb) { (void)cb; return 0; }
void OSClearStack(u8 val) { (void)val; }
s32 OSCheckActiveThreads(void) { return nthreads; }
void __OSReschedule(void) { pthread_mutex_lock(&L); if (self) reschedule(); pthread_mutex_unlock(&L); }

/* ---------------------------------------------------------------- message queues (retail layout) */
/* 0x00 queueSend, 0x08 queueReceive, 0x10 msgArray, 0x14 msgCount, 0x18 firstIndex, 0x1C usedCount */
void OSInitMessageQueue(gptr mq, gptr msgArray, s32 count)
{
    OSInitThreadQueue(mq); OSInitThreadQueue(mq + 8);
    wr32(mq + 0x10, msgArray); wr32(mq + 0x14, (u32)count); wr32(mq + 0x18, 0); wr32(mq + 0x1C, 0);
}
int OSSendMessage(gptr mq, u32 msg, s32 flags)
{
    for (;;) {
        s32 count = (s32)rd32(mq + 0x14), used = (s32)rd32(mq + 0x1C);
        if (used < count) break;
        if (!(flags & 1)) return 0;
        OSSleepThread(mq);
    }
    s32 count = (s32)rd32(mq + 0x14), first = (s32)rd32(mq + 0x18), used = (s32)rd32(mq + 0x1C);
    wr32(rd32(mq + 0x10) + 4 * ((first + used) % count), msg);
    wr32(mq + 0x1C, (u32)(used + 1));
    OSWakeupThread(mq + 8);
    return 1;
}
int OSJamMessage(gptr mq, u32 msg, s32 flags)
{
    for (;;) {
        s32 count = (s32)rd32(mq + 0x14), used = (s32)rd32(mq + 0x1C);
        if (used < count) break;
        if (!(flags & 1)) return 0;
        OSSleepThread(mq);
    }
    s32 count = (s32)rd32(mq + 0x14), first = (s32)rd32(mq + 0x18), used = (s32)rd32(mq + 0x1C);
    first = (first + count - 1) % count;
    wr32(rd32(mq + 0x10) + 4 * first, msg);
    wr32(mq + 0x18, (u32)first); wr32(mq + 0x1C, (u32)(used + 1));
    OSWakeupThread(mq + 8);
    return 1;
}
int OSReceiveMessage(gptr mq, gptr msgOut, s32 flags)
{
    for (;;) {
        if ((s32)rd32(mq + 0x1C) > 0) break;
        if (!(flags & 1)) return 0;
        OSSleepThread(mq + 8);
    }
    s32 count = (s32)rd32(mq + 0x14), first = (s32)rd32(mq + 0x18), used = (s32)rd32(mq + 0x1C);
    if (msgOut) wr32(msgOut, rd32(rd32(mq + 0x10) + 4 * first));
    wr32(mq + 0x18, (u32)((first + 1) % count)); wr32(mq + 0x1C, (u32)(used - 1));
    OSWakeupThread(mq);
    return 1;
}

/* ---------------------------------------------------------------- mutexes and conditions */
/* OSMutex: 0x00 queue, 0x08 thread, 0x0C count, 0x10 link */
void OSInitMutex(gptr m) { memset(G(m), 0, 0x18); }
void OSLockMutex(gptr m)
{
    gptr me = OSGetCurrentThread();
    for (;;) {
        gptr owner = rd32(m + 8);
        if (!owner) { wr32(m + 8, me); wr32(m + 0xC, 1); return; }
        if (owner == me) { wr32(m + 0xC, rd32(m + 0xC) + 1); return; }
        OSSleepThread(m);
    }
}
void OSUnlockMutex(gptr m)
{
    if (rd32(m + 8) != OSGetCurrentThread()) return;
    u32 c = rd32(m + 0xC) - 1; wr32(m + 0xC, c);
    if (!c) { wr32(m + 8, 0); OSWakeupThread(m); }
}
int OSTryLockMutex(gptr m)
{
    gptr me = OSGetCurrentThread(), owner = rd32(m + 8);
    if (!owner) { wr32(m + 8, me); wr32(m + 0xC, 1); return 1; }
    if (owner == me) { wr32(m + 0xC, rd32(m + 0xC) + 1); return 1; }
    return 0;
}
void OSInitCond(gptr c) { OSInitThreadQueue(c); }
void OSWaitCond(gptr c, gptr m)
{
    u32 count = rd32(m + 0xC);
    wr32(m + 8, 0); wr32(m + 0xC, 0); OSWakeupThread(m);
    OSSleepThread(c);
    OSLockMutex(m); wr32(m + 0xC, count);
}
void OSSignalCond(gptr c) { OSWakeupThread(c); }

/* ---------------------------------------------------------------- boot */
void colo_os_init(void)
{
    const char* d = getenv("COLO_DETERMINISTIC");
    colo_det = d && *d && strcmp(d, "0");
    if (colo_det) colo_log("deterministic clock (COLO_DETERMINISTIC)\n");
#if defined(__linux__) && defined(__x86_64__)
    /* Game code copies structs it only partly filled, as on the console, so stale stack bytes
     * reach game memory: among them the C library's random stack canary. New threads copy
     * this one; tools/regress also turns address randomization off, for stale pointers. */
    if (colo_det) __asm__ volatile("movq %0, %%fs:0x28" :: "r"(0x436f6c6f506f7200ull));
#endif
    clock_gettime(CLOCK_MONOTONIC, &t0);
}

/* how fast the retrace clock runs now, in tenths (10 is the console's): a battle's animations (battlespeed.c), or
 * fast-forward when that is faster, and a replay's speed on top (replay.c); a deterministic run has no fast-forward
 * (its retraces follow det_field_len) */
int colo_clock_tenths(void)
{
    extern volatile int colo_fast_forward;   /* pad.cpp: L + R held, or toggled on */
    extern volatile int colo_fast_forward_tenths;   /* pad.cpp: its speed, 40 unless COLO_FAST_FORWARD_SPEED */
    extern volatile int colo_battle_tenths;   /* battlespeed.c: a battle's animations, 10 is normal */
    extern int colo_replay_clock(int tenths);
    const int ff = colo_fast_forward_tenths, battle = colo_battle_tenths;
    return colo_replay_clock(!colo_det && colo_fast_forward && battle < ff ? ff : battle);
}

#include "displayclock.h"   /* the clock follows a phone's screen */

static void* retrace_thread(void* p)
{
    (void)p;
    struct timespec next; clock_gettime(CLOCK_MONOTONIC, &next);
    double speed = getenv("COLO_SPEED") ? atof(getenv("COLO_SPEED")) : 1.0;   /* testing: run the console's clock faster */
    if (speed <= 0) speed = 1.0;
    extern int colo_vi_ticks(void);
    const long base = (long)(16683350 / speed);   /* 59.94 Hz */
    while (!colo_quit) {
        const int ticks = colo_vi_ticks();   /* 120 fps: vi.c takes two ticks to a retrace, and more with no limit */
        const long period = base / ticks, late = 4 * (base / (ticks > 2 ? 2 : ticks));
        int tenths = colo_clock_tenths();
        long p = period * 10 / tenths;
#if COLO_IOS || COLO_ANDROID
        if (tenths == 10 && speed == 1.0 && !colo_det) p = dc_tick((int64_t)next.tv_sec * 1000000000 + next.tv_nsec, base, ticks);
        static int told;
        if (dc_count((int64_t)next.tv_sec * 1000000000 + next.tv_nsec, told < 20)) told++;
#endif
        next.tv_nsec += p; while (next.tv_nsec >= 1000000000) { next.tv_nsec -= 1000000000; next.tv_sec++; }
#if defined(_WIN32) || defined(__APPLE__)
        colo_sleep_until(&next);
#else
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
#endif
        /* behind (a fast clock's period is short): no burst of retraces to catch up with */
        struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
        if ((now.tv_sec - next.tv_sec) * 1000000000LL + (now.tv_nsec - next.tv_nsec) > (long long)late) next = now;
        colo_retrace_tick();
    }
    return NULL;
}

static void* async_thread(void* p)
{
    (void)p;
    for (;;) {
        struct timespec ts = {0, 1000000}; nanosleep(&ts, NULL);
        if (aq_head == aq_tail && pq_head == pq_tail) continue;
        HThread* c = cur;
        if (!c || !c->ie) continue;
        u64 idle = colo_time_ticks() - last_safe_point;
        /* 2 ms without a safe point */
        if (idle < TIMER_CLOCK / 500) continue;
        pthread_mutex_lock(&L);
        __atomic_store_n(&async_busy, 1, __ATOMIC_SEQ_CST);
        if (cur == c && c->ie) {
            /* also beside an interrupt handler that waits for one (MusyX's synth tick runs in the
             * AI interrupt with interrupts re-enabled and can wait for its ARAM uploads) */
            int mine = !in_interrupt;   /* a handler may finish meanwhile: only undo our own mark */
            if (mine) in_interrupt = 1;
            pthread_mutex_unlock(&L);
            while (run_async_one()) {}
            pthread_mutex_lock(&L);
            if (mine) in_interrupt = 0;
            last_safe_point = colo_time_ticks();
        }
        __atomic_store_n(&async_busy, 0, __ATOMIC_SEQ_CST);
        pthread_mutex_unlock(&L);
    }
    return NULL;
}

static gptr boot_thread_struct;
static void (*boot_entry)(void);
static void* boot_main(void* p)
{
    HThread* t = p;
    self = t;
#if COLO_ANDROID
    self->tid = gettid();
#endif
    t->os_id = colo_os_thread_id();
    pthread_mutex_lock(&L);
    cur = t; t->state = TS_RUNNING;
    pthread_mutex_unlock(&L);
    boot_entry();
    OSExitThread(0);
    return NULL;
}

/* ---------------------------------------------------------------- the stuck check */
/* Every game reads the pad each frame. When it hasn't for COLO_STUCK_SECONDS (default 10) of real time, the main loop
 * has stopped: the picture holds while the sound plays on, and on Windows the window stops answering ("Not
 * Responding"; closed from there, the game exits with 0xCFFFFFFF and nothing in the log says where it was). What the
 * scheduler knows is logged once, with where the game thread whose turn it is stands, for a bug report; the game goes
 * on (or doesn't) as before, and a main loop that comes back says so. Ten seconds, as a player who sees the window
 * stop answering may close it soon after Windows offers to; three where the window's messages have waited that long too
 * (the window check below), before Windows offers to at five. Real-time runs only; 0 turns it off. */
void (*colo_stuck_more)(void);   /* the game's own part (XD: its GS threads, host/xd/gsthread.c) */
extern u32 colo_pad_reads(void);
extern void colo_describe_code(u64 a, char* o, size_t n);
extern void colo_log_stack_scan(u64 pc, u64 sp, int max);
#ifdef _WIN32
extern int colo_thread_pc_sp(pthread_t t, u64* pc, u64* sp);
extern int colo_handle_pc_sp(void* handle, u64* pc, u64* sp);
#elif !defined(__APPLE__)
#include <ucontext.h>
/* on Linux the thread reads its own registers, in a signal's handler */
static volatile u64 sig_pc, sig_sp; static volatile int sig_done;
static void stuck_signal(int sig, siginfo_t* si, void* uc)
{
    (void)sig; (void)si;
    const ucontext_t* u = uc;
#if COLO_ANDROID
    sig_pc = u->uc_mcontext.pc; sig_sp = u->uc_mcontext.sp;
#else
    sig_pc = (u64)u->uc_mcontext.gregs[REG_RIP]; sig_sp = (u64)u->uc_mcontext.gregs[REG_RSP];
#endif
    __atomic_store_n(&sig_done, 1, __ATOMIC_SEQ_CST);
}
static int colo_thread_pc_sp(pthread_t t, u64* pc, u64* sp)
{
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = stuck_signal; sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGRTMIN + 5, &sa, NULL);
    sig_done = 0;
    if (pthread_kill(t, SIGRTMIN + 5)) return 0;
    for (int i = 0; i < 60 && !__atomic_load_n(&sig_done, __ATOMIC_SEQ_CST); i++) { struct timespec w = {0, 5000000}; nanosleep(&w, NULL); }
    if (!sig_done) return -1;
    *pc = sig_pc; *sp = sig_sp;
    return 1;
}
#else
static int colo_thread_pc_sp(pthread_t t, u64* pc, u64* sp) { (void)t; (void)pc; (void)sp; return 0; }
#endif
/* sms_gx's GL thread, which makes the driver's calls, and how long the game's thread has waited for it now (0: it
 * isn't waiting): report 3dae8da9 (Dec 10) showed the game's thread waiting at the swap 6 to 50 s at a time, and not
 * what the GL thread was doing meanwhile */
extern double sms_gx_gl_wait_now(void);
extern uintptr_t sms_gx_gl_thread(void);
static int gl_thread_pc_sp(u64* pc, u64* sp)
{
    const uintptr_t t = sms_gx_gl_thread();
    if (!t) return 0;
#ifdef _WIN32
    return colo_handle_pc_sp((void*)t, pc, sp);
#else
    return colo_thread_pc_sp((pthread_t)t, pc, sp);
#endif
}
enum { STUCK_NEVER_READ, STUCK_STOPPED, STUCK_WINDOWS_HUNG };
/* why a thread's registers weren't read, for the report: colo_thread_pc_sp's -1 */
static const char* not_stopped(int r)
{
    return r < 0 ? " (it didn't stop to be looked at: it is inside a system call, the graphics driver's or the window system's)" : "";
}
static void stuck_report(int seconds, int kind)
{
    char d[300];
    /* (nothing here takes L: the stopped thread may hold it) */
    HThread* c = cur;
    /* the first word before anything that may wait: reading a thread's registers waits for it to stop (bounded, see
     * win32.c colo_handle_pc_sp: Stable 0.7.1's report waited there first and said nothing) */
    const double gl_wait = sms_gx_gl_wait_now();
    if (kind == STUCK_STOPPED) colo_log("stuck check: the game hasn't read the controller for %d s, so its main loop has stopped. For a bug report:\n", seconds);
    else if (kind == STUCK_NEVER_READ) colo_log("stuck check: the game hasn't read its controllers once in the %d s since it started, so it stopped on its "
                                                 "way in. For a bug report:\n", seconds);
    else colo_log("windows check: Windows takes the game's window as not responding, and the game last read its controllers %d s "
                  "ago. For a bug report:\n", seconds);
    /* then the GL thread's registers: describing the game thread's stack takes a second or two, and a wait may be over
     * by then */
    u64 gl_pc = 0, gl_sp = 0;
    const int gl_where = gl_wait > 0 ? gl_thread_pc_sp(&gl_pc, &gl_sp) : 0;
    colo_log("  thread %08x has the turn; interrupts %s; %s; %d pending, %u retraces waiting; scheduler %s; a completion %s\n",
             c ? c->guest : 0, c && c->ie ? "on" : "off", in_interrupt ? "in an interrupt" : "no interrupt running", pending,
             retrace_pending, sched_disabled ? "off" : "on", async_busy ? "running beside" : "not running");
    if (last_disable_ra) { colo_describe_code((u64)(uintptr_t)last_disable_ra, d, sizeof d); colo_log("  interrupts last turned off from %s\n", d); }
    if (last_restore_ra) { colo_describe_code((u64)(uintptr_t)last_restore_ra, d, sizeof d); colo_log("  and last restored (%d) from %s\n", last_restore_level, d); }
    for (int i = 0; i < nthreads; i++) {
        HThread* t = &threads[i];
        if (!t->state) continue;
        colo_log("  thread %08x: state %d, priority %d, interrupts %s, suspended %d, waiting on %08x, entry %s\n", t->guest, t->state,
                 t->prio, t->ie ? "on" : "off", t->suspend, t->waitq, t->func ? colo_fn_name(t->func) : "(boot)");
    }
    u64 pc = 0, sp = 0;
    const int where = c ? colo_thread_pc_sp(c->pt, &pc, &sp) : 0;
    if (where > 0) {
        colo_log("  where thread %08x is (innermost first; some are stale):\n", c->guest);
        colo_log_stack_scan(pc, sp, 32);
    } else if (where < 0) colo_log("  where thread %08x is: not known%s\n", c->guest, not_stopped(where));
    if (gl_wait > 0) {
        colo_log("  the game's thread has waited %.1f s for the GL thread (which makes the graphics driver's calls)%s%s\n", gl_wait,
                 gl_where < 0 ? "; where the GL thread is: not known" : "", not_stopped(gl_where));
        if (gl_where > 0) {
            colo_log("  where the GL thread was then (innermost first; some are stale):\n");
            colo_log_stack_scan(gl_pc, gl_sp, 32);
        }
    }
    if (colo_stuck_more) colo_stuck_more();
    fflush(NULL);
}
/* The window check, beside it (Windows; COLO_WINDOW_CHECK=1 elsewhere, for a test): the game goes on reading its
 * controllers but the window's own thread hasn't taken the window's messages for 3 s (at 5 Windows calls it Not
 * Responding), and a player who closes it leaves exit code 0xCFFFFFFF and a log that just stops (two player reports,
 * Dec 6: the stuck check never spoke, the game was running). What the window's pumps did instead is logged once
 * (sms_gx_window_quiet), and that it took its messages again when it does.
 * The log check: a write to the log has waited 3 s, so whatever reads the game's output has stopped taking it, and
 * every thread that logs waits with it, these checks too. That one goes to the hang file only.
 * Each note goes to the hang file as well as the log (host/crash.c colo_hang_write), which Send logs takes. */
extern double sms_gx_window_quiet(char* why, size_t n);
extern double colo_log_blocked(void);
extern void colo_log_probe_start(void);
extern void colo_log_tee(int how);
extern void colo_hang_write(const char* s);
extern void colo_hang_recent(unsigned lines);
static void hang_note(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void hang_note(const char* fmt, ...)
{
    char b[1200]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    colo_hang_write(b);
}
extern volatile int colo_away;
volatile int colo_background;   /* Android has the game off the screen, and SDL holds it still (host/android.c) */
static double stuck_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec / 1e9; }
/* a report asked for from outside (kill -USR2), of a game that runs but whose story has stopped: the same lines */
static volatile sig_atomic_t report_asked;
#ifndef _WIN32
static void ask_report(int sig) { (void)sig; report_asked = 1; }
#endif
/* The checks' first word: what they see, written with nothing any other thread can hold (host/crash.c colo_rawfmt and
 * colo_hang_raw: no C library lock, no lock of the game's), before anything goes through the log, which does take
 * them. Three XD reports (fd616db4 Dec 6, 69b7a2d6 Dec 9, 28f45785 Dec 11, the last with the 3 s checks) closed as Not
 * Responding with nothing from any check and no hang file. */
extern void colo_hang_open(void);
extern int colo_hang_raw(const char* s);
extern size_t colo_rawfmt(char* o, size_t n, const char* fmt, ...);
extern unsigned long sms_gx_window_thread(void);
extern u32 colo_retrace_count(void);
extern void* sms_gx_window_native(void);
extern int colo_crash_reporting(unsigned long* thread, unsigned* ms);   /* host/crash.c */
#ifdef _WIN32
extern int colo_win32_windows(char* out, size_t n);   /* win32.c: the game's windows, and how many Windows takes as hung */
extern int colo_win32_window_hung(void* hwnd);
#else
static int colo_win32_windows(char* out, size_t n) { if (n) out[0] = 0; return -1; }
static int colo_win32_window_hung(void* hwnd) { (void)hwnd; return 0; }
#endif
enum { J_SAY, J_WINDOW, J_STUCK, J_HUNG, J_LOG, J_WINDOWS };   /* the speaker's jobs (below) */
static void speak(int kind, int tee, int a, int b, double x, const char* text);
static void raw_state(const char* what, double still, double quiet, u32 r)
{
    char b[2000];
    HThread* c = cur;
    size_t at = colo_rawfmt(b, sizeof b, "%s: %.1f s since the last controller read (%u reads, retrace %u); ", what, still, r,
                            colo_retrace_count());
    if (quiet >= 0) at += colo_rawfmt(b + at, sizeof b - at, "the window's thread (%lu) took its messages %.1f s ago; ",
                                      sms_gx_window_thread(), quiet);
    else at += colo_rawfmt(b + at, sizeof b - at, "no window that took its messages yet; ");
    at += colo_rawfmt(b + at, sizeof b - at, "thread %08x has the turn (system thread %lu), interrupts %s, %s; %d pending, %u "
                      "retraces waiting", c ? c->guest : 0, c ? c->os_id : 0ul, c && c->ie ? "on" : "off",
                      in_interrupt ? "in an interrupt" : "no interrupt running", pending, retrace_pending);
    unsigned long rt; unsigned rms;
    if (colo_crash_reporting(&rt, &rms))
        at += colo_rawfmt(b + at, sizeof b - at, "; a crash report has been under way %u ms, on system thread %lu", rms, rt);
    colo_rawfmt(b + at, sizeof b - at, "\n");
    colo_hang_raw(b);
    /* then the game's windows as Windows sees them, the speaker's (EnumWindows takes the heap's lock) */
    speak(J_WINDOWS, 0, 0, 0, 0, NULL);
}

/* The speaker: what the checks say through the log and the C library (stuck_report, the window's reasons, the log
 * check's lines), on a thread of its own. Those take locks a stopped thread may hold (stderr's, the hang file's, the
 * C library's), so the checks (stuck_thread) only decide, write their first word (raw_state) and hand the rest over
 * here: should the speaker wait forever, the checks go on looking and noting. */
typedef struct { int kind, tee, a, b; double x; char text[400]; } SpeakJob;
static SpeakJob speak_jobs[16];
static volatile u32 speak_put, speak_took;
static void speak(int kind, int tee, int a, int b, double x, const char* text)
{
    const u32 put = __atomic_load_n(&speak_put, __ATOMIC_ACQUIRE);
    if (put - __atomic_load_n(&speak_took, __ATOMIC_ACQUIRE) >= 16) return;   /* (the speaker is stuck: the raw notes stand) */
    SpeakJob* j = &speak_jobs[put % 16];
    j->kind = kind; j->tee = tee; j->a = a; j->b = b; j->x = x;
    size_t i = 0;
    if (text) for (; text[i] && i + 1 < sizeof j->text; i++) j->text[i] = text[i];
    j->text[i] = 0;
    __atomic_store_n(&speak_put, put + 1, __ATOMIC_RELEASE);
}
static void* speaker_thread(void* p)
{
    (void)p;
    char why[900], wins[1000];
    for (;;) {
        struct timespec w = {0, 50000000}; nanosleep(&w, NULL);
        while (__atomic_load_n(&speak_took, __ATOMIC_ACQUIRE) != __atomic_load_n(&speak_put, __ATOMIC_ACQUIRE)) {
            const SpeakJob* j = &speak_jobs[speak_took % 16];
            colo_log_tee(j->tee);
            switch (j->kind) {
            case J_SAY: colo_log("%s", j->text); break;
            case J_WINDOWS:
                if (colo_win32_windows(wins, sizeof wins) >= 0) { char b[1100]; colo_rawfmt(b, sizeof b, "  windows: %s\n", wins); colo_hang_raw(b); }
                break;
            case J_WINDOW:
                sms_gx_window_quiet(why, sizeof why);
                colo_log("window check: the game runs (it reads its controllers) but its window hasn't taken its messages "
                         "for %.0f s, so Windows takes it as Not Responding. For a bug report: %s\n", j->x, why);
                break;
            case J_STUCK: {
                stuck_report(j->a, j->b);
                const double q = sms_gx_window_quiet(why, sizeof why);
                if (j->x > 0) colo_log("  window: %s, so Windows takes it as Not Responding\n", why);
                else if (q >= 0) colo_log("  window: %s\n", why);
                break;
            }
            case J_HUNG:
                colo_win32_windows(wins, sizeof wins);
                colo_log("windows check: %s\n", wins);
                if (j->b) {
                    stuck_report(j->a, STUCK_WINDOWS_HUNG);
                    if (sms_gx_window_quiet(why, sizeof why) >= 0) colo_log("  window: %s\n", why);
                }
                break;
            case J_LOG: {
                const double q = sms_gx_window_quiet(why, sizeof why);
                hang_note("log check: a line the game logged has waited %.0f s to be written: what reads the game's output "
                          "(the launcher) has stopped taking it, and each of the game's threads that logs waits for it. The "
                          "game %s its controllers.\n", j->x, j->a ? "still reads" : "has stopped reading");
                if (q >= 0) hang_note("  window: %s\n", why);
                colo_hang_recent(60);
                break;
            }
            }
            colo_log_tee(0);
            __atomic_store_n(&speak_took, speak_took + 1, __ATOMIC_RELEASE);
        }
    }
    return NULL;
}

static void* stuck_thread(void* p)
{
    /* Windows calls a window Not Responding after 5 s without its messages taken, and a player who has been pressing
     * on a frozen game closes it from there at once: a report has to be out before that. These look four times a
     * second and speak at quiet_limit, 3 s. Until Dec 9 they looked once a second and the stuck check spoke at 5 s of
     * the window quiet as counted in whole seconds, 6 or 7 s after the game stopped, too late for the player reports
     * below. never_limit: before the game's first controller read, a start with no window to go quiet (or none yet).
     * Nothing here takes a lock: each look reads atomics (the window's state as sms_gx keeps it, no text made), a
     * note's first word is raw_state's, and the log's lines are the speaker's. */
    const int limit = (int)(intptr_t)p, quiet_limit = limit < 3 ? limit : 3, never_limit = 6 * limit;
#ifdef _WIN32
    const int window_check = 1;
#else
    const int window_check = getenv("COLO_WINDOW_CHECK") && atoi(getenv("COLO_WINDOW_CHECK")) > 0;
#endif
    u32 last = 0; int logged = 0, window_noted = 0, log_noted = 0, alive_noted = 0, hung_noted = 0, looks = 0;
    double changed = stuck_now();   /* when the game last read its controllers (at first, when it started) */
    char line[400], wins[1000];
    colo_hang_open();
    colo_win32_windows(wins, sizeof wins);   /* (on Windows: this thread's first user32 call, here and not in a hang) */
    colo_log_probe_start();
#ifndef _WIN32
    signal(SIGUSR2, ask_report);
#endif
    { pthread_t sp; pthread_create(&sp, NULL, speaker_thread, NULL); }
    while (!colo_quit) {
        struct timespec w = {0, 250000000}; nanosleep(&w, NULL);
        const double now = stuck_now();
        const u32 r = colo_pad_reads();
        if (report_asked) {
            report_asked = 0;
            colo_log("asked for a report (SIGUSR2), %u controller reads so far; the lines below say where the game is:\n", r);
            stuck_report(0, 1);
        }
        if (colo_away || colo_background) { changed = now; continue; }   /* (the phone's launcher is over it: touch.c) */
        const double blocked = colo_log_blocked();
        const int tee = blocked > 1 ? 2 : 1;   /* (with the log's output waiting, the lines go to the hang file alone) */
        if (r != last) {
            if (logged) {
                colo_rawfmt(line, sizeof line, last ? "stuck check: the game read the controller again, after %.1f s\n"
                                                    : "stuck check: the game read its controllers at last, %.1f s after it started\n", now - changed);
                colo_hang_raw(line);
                speak(J_SAY, 0, 0, 0, 0, line);
            }
            last = r; changed = now; logged = 0;
        }
        const double still = now - changed;
        const int reading = r && still < 1;   /* the game read its controllers this last second */
        const double quiet = window_check ? sms_gx_window_quiet(NULL, 0) : -1;
        /* Windows' own view, once a second: the game's window, if Windows takes it as not responding, whatever the
         * game's threads seem to do */
        const int hung = ++looks % 4 ? hung_noted : colo_win32_window_hung(sms_gx_window_native());
        /* checks alive: once a session, the first time the controllers or the window look odd, so a report whose
         * checks never said more shows that they were looking */
        if (!alive_noted && ((r && still >= 2) || quiet >= 2 || hung)) {
            alive_noted = 1;
            raw_state("checks alive", still, quiet, r);
            colo_rawfmt(line, sizeof line, "checks alive: %.1f s since the last controller read, the window quiet %.1f s%s\n", still,
                        quiet, hung ? ", Windows takes the game's window as not responding" : "");
            speak(J_SAY, 0, 0, 0, 0, line);
        }
        if (blocked >= quiet_limit && !log_noted) {
            log_noted = 1;
            raw_state("log check", still, quiet, r);
            speak(J_LOG, 0, reading, 0, blocked, NULL);
        } else if (log_noted && blocked == 0) {
            log_noted = 0;
            speak(J_SAY, 1, 0, 0, 0, "log check: the game's log is written again\n");
        }
        if (window_check) {
            if (quiet >= quiet_limit && reading && !window_noted) {
                window_noted = 1;
                raw_state("window check", still, quiet, r);
                speak(J_WINDOW, tee, 0, 0, quiet, NULL);
            } else if (window_noted && quiet >= 0 && quiet < 1) {
                window_noted = 0;
                colo_hang_raw("window check: the window takes its messages again\n");
                speak(J_SAY, tee, 0, 0, 0, "window check: the window takes its messages again\n");
            }
        }
        /* The main loop has stopped: at `limit`, or at quiet_limit when its window is that quiet too, as nothing else
         * would speak in time then (the window check only speaks while the game reads its controllers; player report
         * 51c02511, Dec 7: Colosseum closed as Not Responding, nothing in the log). Before the game's first read (its
         * pads are read from the retrace interrupt once its input starts, about a second after its window opens) the
         * time counts from the start, and a game that stopped on its way in reports when its window is that quiet
         * (since it was made, if its thread never took its messages), or after never_limit without one. Until Dec 9 a
         * start with no read yet never spoke: the count began again while there were none. Player reports 69b7a2d6
         * (Dec 9) and fd616db4 (Dec 6): XD closed as Not Responding at its start, nothing in the log. */
        const int due = r ? still >= limit : still >= never_limit, quiet_too = still >= quiet_limit && quiet >= quiet_limit;
        if (!logged && (due || quiet_too)) {
            logged = 1;
            raw_state("stuck check", still, quiet, r);
            speak(J_STUCK, tee, (int)(still + 0.5), r ? STUCK_STOPPED : STUCK_NEVER_READ, quiet_too ? 1 : 0, NULL);
        }
        /* Windows takes the game's window as hung while nothing above has spoken: the game reads its controllers and its
         * window's thread pumps, as far as the game can tell */
        if (hung && !hung_noted) {
            hung_noted = 1;
            raw_state("windows check: Windows takes the game's window as not responding", still, quiet, r);
            speak(J_HUNG, tee, (int)(still + 0.5), !logged, 0, NULL);
            logged = 1;
        } else if (hung_noted && !(looks % 4) && !hung) {
            hung_noted = 0;
            colo_hang_raw("windows check: Windows takes the game's window as answering again\n");
            speak(J_SAY, tee, 0, 0, 0, "windows check: Windows takes the game's window as answering again\n");
        }
    }
    return NULL;
}

#if COLO_ANDROID
/* ---------------------------------------------------------------- the freeze check */
/* A player's phone is the only place some freezes happen (an AYN Thor at doors and menus, Dec 21), so its log says where
 * they come from: when a picture stays longer than FREEZE seconds, what the game's thread and the GL thread are doing
 * then, once it is over how long it took; and twice a minute, how fast the game ran. COLO_FREEZE_MS changes the length,
 * 0 turns it off. */
enum { DEEP = 10 };
typedef struct { u64 pc[DEEP]; int n; } Calls;
static Calls* volatile calls_to;
static volatile int calls_done;
static void calls_signal(int sig, siginfo_t* si, void* uc)
{
    (void)sig; (void)si;
    Calls* c = calls_to;
    if (!c) return;
    const mcontext_t* m = &((const ucontext_t*)uc)->uc_mcontext;
    u64 fp = m->regs[29], low = m->sp;
    c->pc[0] = m->pc; c->pc[1] = m->regs[30]; c->n = 2;
    /* each frame's record is above the one before, on the same stack */
    while (c->n < DEEP && fp >= low && fp < m->sp + (1u << 18) && !(fp & 7)) {
        const u64* record = (const u64*)(uintptr_t)fp;
        const u64 next = record[0], ra = record[1];
        if (!ra) break;
        if (ra != c->pc[c->n - 1]) c->pc[c->n++] = ra;
        low = fp + 16; fp = next;
    }
    __atomic_store_n(&calls_done, 1, __ATOMIC_RELEASE);
}
static int calls_of(pthread_t t, Calls* c)
{
    memset(c, 0, sizeof *c);
    calls_done = 0;
    __atomic_store_n(&calls_to, c, __ATOMIC_RELEASE);
    if (pthread_kill(t, SIGRTMIN + 6)) return 0;
    for (int i = 0; i < 100 && !__atomic_load_n(&calls_done, __ATOMIC_ACQUIRE); i++) { struct timespec w = {0, 1000000}; nanosleep(&w, NULL); }
    calls_to = NULL;
    return calls_done;
}
static void calls_log(const char* who, const Calls* c)
{
    char line[1400]; size_t n = 0;
    line[0] = 0;
    for (int i = 0; i < c->n && n < sizeof line - 220; i++) {
        char d[200];
        colo_describe_code(c->pc[i], d, sizeof d);
        n += (size_t)snprintf(line + n, sizeof line - n, "%s%s", i ? " < " : "", d);
    }
    colo_log("  %s: %s\n", who, line);
}
#if COLO_ANDROID
#include "fullspeed.h"
#endif
static void* freeze_thread(void* p)
{
    extern unsigned int GXPC_FrameCount(void);
    extern int colo_fps(void);
    extern const char* sms_gx_gl_busy(void);
    const double freeze = (double)(intptr_t)p / 1000;
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = calls_signal; sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGRTMIN + 6, &sa, NULL);
    extern long long sms_gx_spent(int kind);
    static const char* const kinds[] = {"pipelines", "textures", "the driver", "keeping the pipelines", "the disc", "auto save"};
    enum { KINDS = sizeof kinds / sizeof *kinds };
    long long spent[KINDS] = {0};
    double usual = 1.0 / 60;   /* how long a picture stays, of late: a phone that is slow all the time is not a freeze */
    unsigned last = GXPC_FrameCount(), first = last;
    double shown = stuck_now(), since = shown, worst = 0;
    int slow = 0, told = 0, looked = 0;
    static Calls game[2], gl[2]; const char* busy[2] = {0};
    while (!colo_quit) {
        struct timespec w = {0, 4000000}; nanosleep(&w, NULL);
        const double now = stuck_now();
        const unsigned f = GXPC_FrameCount();
        if (colo_away || colo_background) { last = first = f; shown = since = now; worst = 0; slow = looked = 0; continue; }
        const double held = now - shown;
        if (f == last) {
            /* twice: as it is found, and again as long after */
            if (told < 60 && last && looked < 2 && held > freeze * (looked + 1) && held > usual * 2.5) {
                HThread* c = cur;
                gl[looked].n = 0; busy[looked] = NULL;
                if (sms_gx_gl_wait_now() > 0) {
                    const uintptr_t t = sms_gx_gl_thread();
                    busy[looked] = sms_gx_gl_busy();
                    if (t) calls_of((pthread_t)t, &gl[looked]);
                }
                if (!c || !calls_of(c->pt, &game[looked])) game[looked].n = 0;
                looked++;
            }
            continue;
        }
        if (held > worst) worst = held;
        if (held > 0.05) slow++;
        if (looked && held < 10) {
            told++;
            char parts[300]; size_t n = 0;
            parts[0] = 0;
            for (int i = 0; i < KINDS; i++) {
                const double ms = (double)(sms_gx_spent(i) - spent[i]) / 1e6;
                if (ms >= 1) n += (size_t)snprintf(parts + n, sizeof parts - n, "%s%s %.0f", n ? ", " : ": ", kinds[i], ms);
            }
            colo_log("freeze: the picture before frame %u stayed %.0f ms%s\n", f, held * 1000, parts);
            for (int i = 0; i < looked; i++) {
                if (game[i].n) calls_log(i ? "game, later" : "game", &game[i]);
                if (gl[i].n) calls_log(busy[i] ? busy[i] : "GL thread", &gl[i]);
            }
        }
        for (int i = 0; i < KINDS; i++) spent[i] = sms_gx_spent(i);
        usual += (held - usual) / 30;
#if COLO_ANDROID
        { HThread* c = cur; if (c && f == last + 1) fs_frame(c->tid, held); }
#endif
        looked = 0; last = f; shown = stuck_now();
        if (now - since >= 30) {
            extern unsigned colo_audio_gaps(void);   /* audio.c */
            char where[160] = "";
#if COLO_ANDROID
            fs_tell(where, sizeof where);
#endif
            colo_log("speed: %.1f frames a second of %d, the longest %.0f ms, %d over 50 ms, %u gaps in the sound%s\n", (f - first) / (now - since), colo_fps(), worst * 1000, slow, colo_audio_gaps(), where);
            since = now; first = f; worst = 0; slow = 0;
        }
    }
    return NULL;
}
#endif

void colo_os_start(void (*entry)(void))
{
    boot_thread_struct = colo_low_alloc(0x1000);
    HThread* t = new_thread(boot_thread_struct, 0, 0, 16, 0);
    t->state = TS_RUNNING; t->suspend = 0;
    t->stack_size = 8u << 20;
    t->stack = colo_low_alloc(t->stack_size);
    guest_sync(t);
    boot_entry = entry;
    if (!colo_det) {
        pthread_t rt; pthread_create(&rt, NULL, retrace_thread, NULL);
        /* it runs game callbacks: game code needs its stack below 4 GiB */
        pthread_t at;
        colo_thread_create(&at, async_thread, NULL, colo_low_alloc(1u << 20), 1u << 20);
        const char* e = getenv("COLO_STUCK_SECONDS");
        const int stuck = e ? atoi(e) : 10;
        if (stuck > 0) { pthread_t st; pthread_create(&st, NULL, stuck_thread, (void*)(intptr_t)stuck); }
#if COLO_ANDROID
        const char* z = getenv("COLO_FREEZE_MS");
        const int freeze = z ? atoi(z) : 90;
        if (freeze > 0) { pthread_t ft; pthread_create(&ft, NULL, freeze_thread, (void*)(intptr_t)freeze); }
#endif
    }
#ifdef __APPLE__
    /* the main thread runs it: the window and its events belong to the main thread on macOS */
    t->pt = pthread_self();
    colo_run_on_stack(t->stack, t->stack_size, boot_main, t);
#else
    colo_thread_create(&t->pt, boot_main, t, t->stack, t->stack_size);
    pthread_join(t->pt, NULL);
#endif
}

/* a turn of a game busy-wait loop: deliver what is pending, let the other threads run */
void colo_spin(void)
{
    /* what it waits for is usually a completion callback: those run even with interrupts off */
    while (run_async_one()) {}
    colo_det_poll();
    colo_poll();
    sched_yield();
}
