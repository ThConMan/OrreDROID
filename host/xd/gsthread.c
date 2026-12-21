/* XD: the GS engine's cooperative threads (GSthread), as host coroutines.
 *
 * Retail switches them in assembly; the decomp's other branch (patches/series-xd/01-clang.patch) calls these hooks
 * instead: a thread is created with its entry and exit functions, gets its word arguments, runs until it calls
 * _threadSwitch, and is destroyed when the game frees it. Each GSthread (a slot of the game's thread pool) keeps one
 * host stack below 4 GiB, reused by the next thread created in the slot. Colosseum's host/gsthread.c does the same
 * from the retail context block, which XD's C code no longer fills in. */
#define _GNU_SOURCE
#include "../colo.h"
#include <stdlib.h>
#if defined(_WIN32) || defined(__APPLE__) || COLO_ANDROID
#define COLO_CTX 1
typedef ColoCtx CoCtx;
#define swapcontext(from, to) colo_ctx_swap((from), (to))
#else
#include <ucontext.h>
typedef ucontext_t CoCtx;
#endif

#define STACK (512u << 10)

typedef struct Co {
    gptr thread;              /* the game's GSthread */
    gptr entry, exit;         /* retail (or host) code addresses */
    u32 args[16];
    CoCtx uc;
    gptr stack;
    int state;                /* 0 created, 1 running, 2 finished */
} Co;

static Co cos[256];
static int ncos;
static CoCtx sched_uc;
static Co* running;

static Co* find(gptr thread, int add)
{
    for (int i = 0; i < ncos; i++) if (cos[i].thread == thread) return &cos[i];
    if (!add) return NULL;
    if (ncos >= 256) colo_fatal("too many GS threads");
    Co* co = &cos[ncos++];
    co->thread = thread;
    co->stack = colo_low_alloc(STACK);
    return co;
}

static void co_run(Co* co)
{
    colo_fn8 f = (colo_fn8)colo_fn_host(co->entry);
    u32 r = f(co->args[0], co->args[1], co->args[2], co->args[3], co->args[4], co->args[5], co->args[6], co->args[7]);
    if (co->exit) colo_call(co->exit, r, 0, 0, 0);   /* threadExitFunc: switches away for good */
    co->state = 2;
    for (;;) swapcontext(&co->uc, &sched_uc);
}
#ifdef COLO_CTX
static void co_main(void* p) { co_run(p); }
#else
static void co_main(unsigned lo, unsigned hi) { co_run((Co*)(((uintptr_t)hi << 32) | lo)); }
#endif

void PortGSthread_Create(gptr thread, gptr entry, gptr exitFunc, u32 stackSize)
{
    (void)stackSize;
    { extern void (*colo_stuck_more)(void); extern void colo_xd_dump_threads(void); colo_stuck_more = colo_xd_dump_threads; }   /* (host/os.c's stuck check) */
    Co* co = find(thread, 1);
    co->entry = entry; co->exit = exitFunc; co->state = 0;
    memset(co->args, 0, sizeof co->args);
    static int dbg = -1; if (dbg < 0) dbg = getenv("COLO_DEBUG_GSTHREAD") != NULL;
    if (dbg) colo_log("GSthread create %08x: %s\n", thread, colo_fn_name(entry));
}

void PortGSthread_SetArg(gptr thread, int index, u32 value)
{
    Co* co = find(thread, 0);
    if (co && index >= 0 && index < 16) co->args[index] = value;
}

void PortGSthread_Run(gptr thread)
{
    Co* co = find(thread, 0);
    if (!co) colo_fatal("GSthread %08x run before it was created", thread);
    if (co->state == 2) return;
    if (co->state == 0) {
#ifdef COLO_CTX
        colo_ctx_make(&co->uc, co->stack, STACK, co_main, co);
#else
        getcontext(&co->uc);
        co->uc.uc_stack.ss_sp = G(co->stack);
        co->uc.uc_stack.ss_size = STACK;
        co->uc.uc_link = NULL;
        makecontext(&co->uc, (void (*)(void))co_main, 2, (unsigned)(uintptr_t)co, (unsigned)((uintptr_t)co >> 32));
#endif
        co->state = 1;
    }
    Co* prev = running;
    running = co;
    swapcontext(&sched_uc, &co->uc);
    running = prev;
}

void PortGSthread_SwitchToScheduler(void)
{
    Co* co = running;
    if (!co) { colo_log("_threadSwitch outside a GS thread\n"); return; }
    swapcontext(&co->uc, &sched_uc);
}

void PortGSthread_Destroy(gptr thread)
{
    Co* co = find(thread, 0);
    if (co) co->state = 2;   /* its stack waits for the next thread in the slot */
}

int colo_gsthread_stacks(void) { return ncos; }
/* a GS thread running entry now (presence.c: a battle is fightMain's) */
int colo_gsthread_entry_running(gptr entry)
{
    for (int i = 0; i < ncos; i++) if (cos[i].state == 1 && cos[i].entry == entry) return 1;
    return 0;
}
gptr colo_gsthread_running_entry(void) { return running ? running->entry : 0; }

/* COLO_DEBUG_THREADS (at COLO_EXIT_AT, host/testpad.c), and the stuck check (host/os.c):
 * each GS thread waiting in a switch, with the code addresses on its stack (innermost first; some are stale), to see
 * what a stuck thread waits for. On every system: a switched-out thread's stack pointer is in its context. */
extern int colo_is_code(u64 a);
extern void colo_describe_code(u64 a, char* o, size_t n);
void colo_xd_dump_threads(void)
{
    colo_log("  the GS threads:\n");
    for (int i = 0; i < ncos; i++) {
        Co* co = &cos[i];
        if (co->state != 1) continue;
        colo_log("GS thread %08x %s%s:\n", co->thread, colo_fn_name(co->entry), co == running ? " (running: its stack as it was)" : "");
#ifdef COLO_CTX
        u64 sp = (u64)(uintptr_t)co->uc.sp;
#else
        u64 sp = (u64)co->uc.uc_mcontext.gregs[REG_RSP];
#endif
        u64 top = (u64)(uintptr_t)G(co->stack) + STACK;
        if (sp < (u64)(uintptr_t)G(co->stack) || sp >= top) { colo_log("    (no stack yet)\n"); continue; }
        int shown = 0;
        for (u64 p = sp & ~7ull; p + 8 <= top && shown < 24; p += 8) {
            u64 v = *(u64*)(uintptr_t)p;
            if (!colo_is_code(v)) continue;
            char b[300]; colo_describe_code(v, b, sizeof b);
            colo_log("    %s\n", b); shown++;
        }
    }
}
