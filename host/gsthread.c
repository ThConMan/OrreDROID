/* The GS engine's cooperative threads (GSthread), as host coroutines.
 *
 * Retail switches them in assembly (threadExecute, _threadSwitch): the scheduler
 * resumes the context at lbl_8047AC20 until the thread yields, and the context block
 * carries the thread's entry (+0x80), the return address of the entry (+0x84), its
 * first three word arguments (+0x0C, +0x10, +0x14) and the two words passed back and
 * forth on a switch (+0x0C, +0x14). Here every thread gets a ucontext with its own
 * stack below 4 GiB.
 *
 * A stack belongs to a slot of the game's thread pool (lbl_8047AC00 holds the running
 * one), not to a context: the game has 20 slots (GSthread(0x14)), while each new thread
 * takes its context from the heap, at whatever address is free. A new thread in a slot
 * shows by its context holding an entry where the last switch left a token, and it
 * takes over the stack of the thread that was there, as retail's frees it. */
#define _GNU_SOURCE
#include "colo.h"
#include <stdlib.h>
#if defined(_WIN32) || defined(__APPLE__) || COLO_ANDROID
/* Windows and macOS: the same with colo_ctx_make / colo_ctx_swap (win32.c, macos.c) */
#define COLO_CTX 1
typedef ColoCtx CoCtx;
#define swapcontext(from, to) colo_ctx_swap((from), (to))
#else
#include <ucontext.h>
typedef ucontext_t CoCtx;
#endif

#define CUR_THREAD 0x8047AC00u
#define CUR_CTX 0x8047AC20u
#define STACK (512u << 10)

typedef struct Co {
    gptr thread;
    gptr ctx;
    u32 token;
    CoCtx uc;
    gptr stack;
    int dead;
    gptr entry;   /* the thread's function (for crash reports) */
} Co;

static Co cos[256];
static int ncos;
static __thread CoCtx sched_uc;
static __thread Co* running;
static u32 next_token = 0xC0DE0000u;

/* which GS thread is running (1 and up), or 0 outside them: host/vi.c keeps a frame step for each place and thread */
u32 colo_gsthread_running_index(void) { return running ? (u32)(running - cos) + 1 : 0; }

static Co* find(gptr thread) { for (int i = 0; i < ncos; i++) if (cos[i].thread == thread) return &cos[i]; return NULL; }

static void co_run(Co* co);
#ifdef COLO_CTX
static void co_main(void* p) { co_run(p); }
#else
static void co_main(unsigned lo, unsigned hi) { co_run((Co*)(((uintptr_t)hi << 32) | lo)); }
#endif
static void co_run(Co* co)
{
    gptr ctx = co->ctx;
    gptr entry = rd32(ctx + 0x80), lr = rd32(ctx + 0x84);
    colo_fn8 f = (colo_fn8)colo_fn_host(entry);
    u32 r = f(rd32(ctx + 0xC), rd32(ctx + 0x10), rd32(ctx + 0x14), rd32(ctx + 0x18), rd32(ctx + 0x1C), rd32(ctx + 0x20), rd32(ctx + 0x24), rd32(ctx + 0x28));
    if (lr) colo_call(lr, r, 0, 0, 0);
    /* the exit path is expected to switch away for good */
    co->dead = 1;
    for (;;) swapcontext(&co->uc, &sched_uc);
}

void colo_gsthread_execute(void)
{
    gptr thread = rd32(CUR_THREAD), ctx = rd32(CUR_CTX);
    if (!thread || !ctx) colo_fatal("threadExecute without a thread or context");
    Co* co = find(thread);
    if (!co || co->dead || rd32(ctx + 0x80) != co->token) {
        if (!co) {
            if (ncos >= 256) colo_fatal("too many GS threads");
            co = &cos[ncos++];
            co->thread = thread;
            co->stack = colo_low_alloc(STACK);
        }
        co->dead = 0; co->token = 0; co->entry = rd32(ctx + 0x80);
        static int dbg = -1; if (dbg < 0) dbg = getenv("COLO_DEBUG_GSTHREAD") != NULL;
        if (dbg) { extern u32 VIGetRetraceCount(void); colo_log("GSthread start: %s (ctx %08x) at retrace %u\n", colo_fn_name(rd32(ctx + 0x80)), ctx, VIGetRetraceCount()); }
#ifdef COLO_CTX
        colo_ctx_make(&co->uc, co->stack, STACK, co_main, co);
#else
        getcontext(&co->uc);
        co->uc.uc_stack.ss_sp = G(co->stack);
        co->uc.uc_stack.ss_size = STACK;
        co->uc.uc_link = NULL;
        makecontext(&co->uc, (void (*)(void))co_main, 2, (unsigned)(uintptr_t)co, (unsigned)((uintptr_t)co >> 32));
#endif
    }
    co->ctx = ctx;
    Co* prev = running;
    running = co;
    swapcontext(&sched_uc, &co->uc);
    running = prev;
}

/* the stacks GS threads have taken so far (crash reports): they are kept for reuse */
int colo_gsthread_stacks(void) { return ncos; }

/* the entry function of the GS thread running on this host thread, 0 outside one */
gptr colo_gsthread_running_entry(void) { return running ? running->entry : 0; }

/* _threadSwitch: back to the scheduler, until it runs this context again. Retail keeps every register in the context,
 * which needs nothing here: game code never reads them there, and nothing changes them while a thread sleeps. */
void colo_gsthread_switch(void)
{
    Co* co = running;
    if (!co) { colo_log("_threadSwitch outside a GS thread\n"); return; }
    gptr ctx = co->ctx;
    co->token = next_token++;
    wr32(ctx + 0x80, co->token);
    swapcontext(&co->uc, &sched_uc);
}
