/* Windows host pieces: what Linux gives os.c, gsthread.c and main.c directly.
 *
 * Game code is x32: it keeps stack addresses in 32-bit registers, so every thread that runs
 * it needs a stack below 4 GiB. Windows picks a thread's stack itself, so a game thread is
 * an ordinary pthread that switches to a stack of ours (colo_run_on_stack, after sms-pc-port's
 * platform/port_runtime.cpp) and the GS engine's coroutines switch between stacks of ours
 * with colo_ctx_swap. Both keep the TEB's stack bounds in step: exception dispatch checks
 * frames against them.
 *
 * The game's functions have no unwind tables (tools/coffasm.py), so nothing may unwind
 * through them: a thread leaves its stack with __builtin_longjmp (which only restores
 * registers), never with longjmp or pthread_exit (which unwind). */
#ifdef _WIN32
#include "colo.h"
#include "win32.h"
#include <windows.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

/* ---------------------------------------------------------------- memory below 4 GiB */
/* Windows hands out the host's memory from the bottom up (the image keeps a fixed address, so no
 * ASLR moves it high): texture packs and the graphics driver soon fill everything below 2 GiB.
 * The game's region (0x70000000..MEM1, as on Linux) is reserved first thing (colo_win32_init)
 * and its stacks are committed from it. */
#define LOW_BASE 0x70000000u
#define LOW_END  0x7FFE0000u   /* KUSER_SHARED_DATA is at 0x7FFE0000 */
static SRWLOCK low_lock = SRWLOCK_INIT;
static uintptr_t low_next = LOW_BASE;
static int low_reserved;
gptr colo_low_alloc(u32 size)
{
    size = (size + 0xFFFF) & ~0xFFFFu;
    AcquireSRWLockExclusive(&low_lock);
    void* p = NULL;
    DWORD err = 0;
    const int full = low_reserved && low_next + size > LOW_END;
    if (low_reserved && !full) {
        p = VirtualAlloc((void*)low_next, size, MEM_COMMIT, PAGE_READWRITE);
        if (p) low_next += size + 0x10000;   /* an uncommitted page between stacks catches overflows */
        else err = GetLastError();
    }
    /* from 0x70000000 up, past whatever Windows already put there; then from 256 MiB */
    for (int pass = 0; pass < 2 && !p; pass++) {
        uintptr_t at = pass ? 0x10000000u : low_next, end = pass ? 0x70000000u : 0x80000000u;
        for (; at + size <= end; at += 0x10000) {
            p = VirtualAlloc((void*)at, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (p) break;
        }
        if (p && !pass) low_next = (uintptr_t)p + size + 0x10000;
    }
    const uintptr_t used = low_next - LOW_BASE;
    ReleaseSRWLockExclusive(&low_lock);
    /* what ran out: the region (the Dec 11 report: a stack per movie thread, never reused), or Windows's memory (its
     * commit limit: every allocation fails, wherever it is; the Nov 14 report) */
    if (!p && full)
        colo_fatal("low_alloc %x failed: the game's thread stack region %x-%x is full after %u game threads (%u stacks made for "
                   "them; the rest is the port's buffers), and nothing below it was free", size, LOW_BASE, LOW_END,
                   colo_threads_made, colo_thread_stacks_made);
    if (!p && low_reserved)
        colo_fatal("low_alloc %x failed: Windows has no memory left to give (error %lu, with %u KiB of the game's thread stack "
                   "region used, %u game threads, %u stacks)", size, err, (unsigned)(used >> 10), colo_threads_made, colo_thread_stacks_made);
    if (!p) colo_fatal("low_alloc %x failed: the game's thread stack region %x-%x could not be reserved, and nothing below 4 GiB "
                       "was free (%u game threads, %u stacks)", size, LOW_BASE, LOW_END, colo_threads_made, colo_thread_stacks_made);
    return GA(p);
}
/* MEM1's cached and uncached addresses (main.c map_memory), held the same way until it maps them. Windows hands out
 * memory from the bottom up, and the region above stops it at 0x7FFE0000: once what the game reads at start (the Pokémon
 * packs) and the graphics driver have filled the room below 0x70000000, the next allocation lands at 0x80000000, and
 * MEM1 could not be mapped there ("cannot map MEM1 at 0x80000000 (error 487)", a Dec 6 report with 480 pack Pokémon). */
static const gptr mem1_views[2] = {MEM1_BASE, 0xC0000000u};
static int mem1_held[2];
/* The two 64 KiB pages the game uses past MEM1, the hardware registers' (0xCC000000) and the locked cache's
 * (0xE0000000: GSgfx's state and the GS scratch blocks), committed first thing too. map_memory committed them after the
 * packs were read, without a check: with MEM1's views held, the room under 4 GiB ran out further up, and with 1371 pack
 * Pokemon something of the host's was already at 0xE0000000 (Dec 12 report 7f4b5f91). The game kept its graphics state
 * in that memory: GSgfx found a request buffer "already alloced" there, recorded its commands through a pointer it
 * never set, and crashed at start in gfxRecordCommand. */
static const gptr fixed_pages[2] = {0xCC000000u, 0xE0000000u};
static int fixed_ours[2];
__attribute__((constructor(101))) static void low_reserve(void)
{
    low_reserved = VirtualAlloc((void*)LOW_BASE, LOW_END - LOW_BASE, MEM_RESERVE, PAGE_READWRITE) == (void*)LOW_BASE;
    for (int i = 0; i < 2; i++)
        mem1_held[i] = VirtualAlloc(G(mem1_views[i]), COLO_MEM_WINDOW_WANT, MEM_RESERVE, PAGE_NOACCESS) == G(mem1_views[i]);
    for (int i = 0; i < 2; i++)
        fixed_ours[i] = VirtualAlloc(G(fixed_pages[i]), 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) == G(fixed_pages[i]);
}
/* 1 if the page at `at` (0xCC000000 or 0xE0000000) is the game's: committed at the start, or now */
int colo_win32_fixed_page(gptr at)
{
    for (int i = 0; i < 2; i++)
        if (fixed_pages[i] == at) {
            if (!fixed_ours[i]) fixed_ours[i] = VirtualAlloc(G(at), 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) == G(at);
            return fixed_ours[i];
        }
    return 0;
}
/* the hold at `at` let go, right before MEM1 is mapped there (a mapping cannot go over a reservation) */
void colo_win32_unhold_mem1(gptr at)
{
    for (int i = 0; i < 2; i++)
        if (mem1_views[i] == at && mem1_held[i]) {
            VirtualFree(G(at), 0, MEM_RELEASE);
            mem1_held[i] = 0;
        }
}

/* ---------------------------------------------------------------- running on a low stack */
typedef struct StackRun {
    void* jb[5];      /* __builtin_setjmp buffer (on this thread's own stack) */
    void* base;       /* the thread's own stack bounds */
    void* limit;
    struct StackRun* outer;
} StackRun;
static __thread StackRun* t_run;

/* Microsoft x64: fn's argument in rcx, 32 bytes of home space, rsp 16-byte aligned at the
 * call. rbx (callee-saved) keeps the thread's own rsp. */
__attribute__((noinline)) static void* call_on(void* top, void* (*fn)(void*), void* arg)
{
    void* ret;
    __asm__ volatile(
        "mov %%rsp, %%rbx\n\t"
        "mov %1, %%rsp\n\t"
        "sub $32, %%rsp\n\t"
        "mov %3, %%rcx\n\t"
        "call *%2\n\t"
        "mov %%rbx, %%rsp"
        : "=a"(ret)
        : "r"(top), "r"(fn), "r"(arg)
        : "rbx", "rcx", "rdx", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory", "cc");
    return ret;
}

void* colo_run_on_stack(gptr stack, u32 size, void* (*fn)(void*), void* arg)
{
    NT_TIB* tib = (NT_TIB*)NtCurrentTeb();
    StackRun run;
    run.base = tib->StackBase;
    run.limit = tib->StackLimit;
    run.outer = t_run;
    void* volatile ret = NULL;
    if (__builtin_setjmp(run.jb) == 0) {
        t_run = &run;
        void* top = (void*)(((uintptr_t)stack + size) & ~(uintptr_t)15);
        tib->StackBase = top;
        tib->StackLimit = G(stack);
        ret = call_on(top, fn, arg);
    }
    tib->StackBase = run.base;
    tib->StackLimit = run.limit;
    t_run = run.outer;
    return ret;
}

void colo_thread_exit(void)
{
    if (t_run) __builtin_longjmp(t_run->jb, 1);
    ExitThread(0);
}

typedef struct { void* (*fn)(void*); void* arg; gptr stack; u32 size; } Start;
static void* start_low(void* p)
{
    Start s = *(Start*)p;
    free(p);
    return colo_run_on_stack(s.stack, s.size, s.fn, s.arg);
}
int colo_thread_create(pthread_t* t, void* (*fn)(void*), void* arg, gptr stack, u32 size)
{
    Start* s = malloc(sizeof *s);
    s->fn = fn; s->arg = arg; s->stack = stack; s->size = size;
    int r = pthread_create(t, NULL, start_low, s);
    if (r) free(s);
    return r;
}

/* where a thread is now, by its handle (the stuck check, host/os.c: a game thread, sms_gx's GL thread): stopped for a
 * moment to read its registers. Returns 1 with them, 0 when it can't, -1 when the thread didn't stop within 300 ms.
 * SuspendThread only asks; GetThreadContext waits until the thread has stopped, and a thread inside some system calls
 * (a graphics driver's, the window system's) doesn't stop until it comes out of them. The stuck check waited there
 * before its first word, and said nothing at all (Stable 0.7.1, which read the GL thread's registers first: player
 * reports 60ced22d, 3106ed4d, 6e8eeef9, Dec 12). So a thread of its own does it, and the check waits for it 300 ms; one
 * that doesn't come back is left to finish (it resumes the thread once it has stopped), and the next asks say -1. */
static HANDLE peek_go, peek_done, peek_target;
static CONTEXT peek_ctx;
static volatile LONG peek_busy;   /* a look is under way (or one that didn't come back in time is still waiting) */
static volatile int peek_ok;
static DWORD WINAPI peeker(LPVOID p)
{
    (void)p;
    for (;;) {
        WaitForSingleObject(peek_go, INFINITE);
        int ok = 0;
        if (SuspendThread(peek_target) != (DWORD)-1) {
            memset(&peek_ctx, 0, sizeof peek_ctx);
            peek_ctx.ContextFlags = CONTEXT_CONTROL;
            ok = GetThreadContext(peek_target, &peek_ctx) != 0;
            ResumeThread(peek_target);
        }
        peek_ok = ok;
        SetEvent(peek_done);
        InterlockedExchange(&peek_busy, 0);   /* (after the event: a new ask resets it first) */
    }
    return 0;
}
int colo_handle_pc_sp(void* handle, u64* pc, u64* sp)
{
    if (!handle) return 0;
    if (!peek_go) {
        HANDLE go = CreateEventA(NULL, FALSE, FALSE, NULL), done = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE t = go && done ? CreateThread(NULL, 64 << 10, peeker, NULL, 0, NULL) : NULL;
        if (!t) return 0;
        CloseHandle(t);
        peek_done = done;
        peek_go = go;
    }
    if (InterlockedCompareExchange(&peek_busy, 1, 0) != 0) return -1;
    ResetEvent(peek_done);
    peek_target = (HANDLE)handle;
    SetEvent(peek_go);
    if (WaitForSingleObject(peek_done, 300) != WAIT_OBJECT_0) return -1;
    if (peek_ok) { *pc = peek_ctx.Rip; *sp = peek_ctx.Rsp; }
    return peek_ok;
}
/* where a game thread is now (the stuck check, host/os.c) */
int colo_thread_pc_sp(pthread_t t, u64* pc, u64* sp) { return colo_handle_pc_sp((void*)pthread_gethandle(t), pc, sp); }

/* ---------------------------------------------------------------- coroutines */
/* colo_ctx_swap(from, to): save the callee-saved registers (rbx rbp rdi rsi r12-r15,
 * xmm6-15) and the TEB's stack bounds on the current stack, store rsp in from, load to's. */
__asm__(
    ".text\n"
    ".globl colo_ctx_swap\n"
    "colo_ctx_swap:\n"
    "  push %rbp\n  push %rbx\n  push %rdi\n  push %rsi\n"
    "  push %r12\n  push %r13\n  push %r14\n  push %r15\n"
    "  sub $168, %rsp\n"
    "  movaps %xmm6, 0(%rsp)\n  movaps %xmm7, 16(%rsp)\n  movaps %xmm8, 32(%rsp)\n  movaps %xmm9, 48(%rsp)\n"
    "  movaps %xmm10, 64(%rsp)\n  movaps %xmm11, 80(%rsp)\n  movaps %xmm12, 96(%rsp)\n  movaps %xmm13, 112(%rsp)\n"
    "  movaps %xmm14, 128(%rsp)\n  movaps %xmm15, 144(%rsp)\n"
    "  mov %gs:8, %rax\n  mov %rax, 8(%rcx)\n"
    "  mov %gs:16, %rax\n  mov %rax, 16(%rcx)\n"
    "  mov %rsp, 0(%rcx)\n"
    "  mov 0(%rdx), %rsp\n"
    "  mov 8(%rdx), %rax\n  mov %rax, %gs:8\n"
    "  mov 16(%rdx), %rax\n  mov %rax, %gs:16\n"
    "  movaps 0(%rsp), %xmm6\n  movaps 16(%rsp), %xmm7\n  movaps 32(%rsp), %xmm8\n  movaps 48(%rsp), %xmm9\n"
    "  movaps 64(%rsp), %xmm10\n  movaps 80(%rsp), %xmm11\n  movaps 96(%rsp), %xmm12\n  movaps 112(%rsp), %xmm13\n"
    "  movaps 128(%rsp), %xmm14\n  movaps 144(%rsp), %xmm15\n"
    "  add $168, %rsp\n"
    "  pop %r15\n  pop %r14\n  pop %r13\n  pop %r12\n"
    "  pop %rsi\n  pop %rdi\n  pop %rbx\n  pop %rbp\n"
    "  ret\n"
    /* a new context's first switch returns here, with the function in rbx, its argument in r12 */
    "colo_ctx_start:\n"
    "  mov %r12, %rcx\n"
    "  sub $32, %rsp\n"
    "  call *%rbx\n"
    "  ud2\n");
extern char colo_ctx_start[];

void colo_ctx_make(ColoCtx* c, gptr stack, u32 size, void (*fn)(void*), void* arg)
{
    uintptr_t top = ((uintptr_t)stack + size) & ~(uintptr_t)15;
    u64* sp = (u64*)top;
    *--sp = (u64)(uintptr_t)colo_ctx_start;     /* the first switch's return: rsp = top, 16-byte aligned */
    u64 regs[8] = {0};                          /* popped: r15 r14 r13 r12 rsi rdi rbx rbp */
    regs[3] = (u64)(uintptr_t)arg;              /* r12 */
    regs[6] = (u64)(uintptr_t)fn;               /* rbx */
    for (int i = 7; i >= 0; i--) *--sp = regs[i];
    sp -= 168 / 8;
    memset(sp, 0, 168);
    c->sp = sp;
    c->base = (void*)top;
    c->limit = G(stack);
}

/* ---------------------------------------------------------------- the backend's C library calls */
/* The x86 backend calls some C library functions on its own from game code (memcpy for a large
 * copy, fmod for frem, ...): those calls use the System V convention and x32 sizes, and
 * tools/coffasm.py sends them here. */
#include <math.h>
#define SV __attribute__((sysv_abi))
SV u32 colo_sysv_memcpy(u32 d, u32 s, u32 n) { memcpy(G(d), G(s), n); return d; }
SV u32 colo_sysv_memmove(u32 d, u32 s, u32 n) { memmove(G(d), G(s), n); return d; }
SV u32 colo_sysv_memset(u32 d, int c, u32 n) { memset(G(d), c, n); return d; }
#define F1(n) SV double colo_sysv_##n(double x) { return n(x); } SV float colo_sysv_##n##f(float x) { return n##f(x); }
#define F2(n) SV double colo_sysv_##n(double x, double y) { return n(x, y); } SV float colo_sysv_##n##f(float x, float y) { return n##f(x, y); }
F1(floor) F1(ceil) F1(trunc) F1(round) F1(rint) F1(nearbyint) F1(sqrt) F1(exp2)
F2(fmod) F2(fmin) F2(fmax)
SV double colo_sysv_fma(double x, double y, double z) { return fma(x, y, z); }
SV float colo_sysv_fmaf(float x, float y, float z) { return fmaf(x, y, z); }
SV double colo_sysv_ldexp(double x, int e) { return ldexp(x, e); }
SV float colo_sysv_ldexpf(float x, int e) { return ldexpf(x, e); }
SV s32 colo_sysv_lround(double x) { return (s32)lround(x); }   /* x32's long is 32 bits */
SV s32 colo_sysv_lroundf(float x) { return (s32)lroundf(x); }
SV s64 colo_sysv_llround(double x) { return llround(x); }
SV s64 colo_sysv_llroundf(float x) { return llroundf(x); }

/* ---------------------------------------------------------------- the GS VM's native calls */
/* The script VM calls a native with eight word arguments and eight float arguments
 * (cms_CallStdTrampoline). On PowerPC, as in System V, each class has its own registers, so
 * that one call fits every native; the Microsoft convention assigns registers by position (a
 * native's float after two words is in xmm2, not xmm0). The arguments are laid out in the
 * native's parameter order (colo_fn_sig) and colo_call16_win64 passes the first four in both
 * register files, as a variadic call does, and the rest on the stack. */
__asm__(
    ".text\n"
    ".globl colo_call16_win64\n"
    "colo_call16_win64:\n"                 /* u32 colo_call16_win64(void* fn, const u64 slot[16]) */
    "  push %rbp\n"
    "  mov %rsp, %rbp\n"
    "  sub $128, %rsp\n"                   /* 32 bytes of home space, slots 4..15 */
    "  mov %rcx, %r10\n"
    "  xor %eax, %eax\n"
    "1:\n"
    "  mov 32(%rdx,%rax,8), %rcx\n"
    "  mov %rcx, 32(%rsp,%rax,8)\n"
    "  inc %eax\n"
    "  cmp $12, %eax\n"
    "  jb 1b\n"
    "  mov 24(%rdx), %r9\n  movq %r9, %xmm3\n"
    "  mov 16(%rdx), %r8\n  movq %r8, %xmm2\n"
    "  mov 8(%rdx), %rcx\n  movq %rcx, %xmm1\n"
    "  mov 0(%rdx), %rcx\n  movq %rcx, %xmm0\n"
    "  mov 8(%rdx), %rdx\n"
    "  call *%r10\n"
    "  leave\n"
    "  ret\n");
u32 colo_call16_win64(void* fn, const u64* slot);
void* colo_fn(u32 a);

u32 colo_vm_native_win64(gptr fnaddr, gptr args, gptr fargs)
{
    void* fn = colo_fn(fnaddr);
    const char* sig = colo_fn_sig(fnaddr);
    const u32* a = G(args);
    const u32* f = G(fargs);
    u64 slot[16] = {0};
    int ni = 0, nf = 0;
    for (int k = 0; k < 16; k++) {
        char c = sig ? sig[k] : (k < 8 ? 'i' : 0);
        if (!c) break;
        if (c == 'i') { if (ni < 8) slot[k] = __builtin_bswap32(a[ni++]); continue; }
        if (nf >= 8) continue;
        u32 bits = __builtin_bswap32(f[nf++]);
        if (c == 'd') { float v; double d; memcpy(&v, &bits, 4); d = v; memcpy(&slot[k], &d, 8); }
        else slot[k] = bits;
    }
    if (sig && getenv("COLO_TRACE_NATIVES")) {   /* with the natives trace: a float native's arguments */
        colo_log("  fp-native %s sig=%s", colo_fn_name(fnaddr), sig);
        for (int k = 0; sig[k] && k < 16; k++) { if (sig[k] == 'f') { float v; u32 b = (u32)slot[k]; memcpy(&v, &b, 4); colo_log(" [%d]=%g", k, v); } else colo_log(" [%d]=%llx", k, slot[k]); }
        colo_log("\n");
    }
    return colo_call16_win64(fn, slot);
}

/* ---------------------------------------------------------------- timing */
/* sleep until CLOCK_MONOTONIC reaches t (winpthreads' clock_nanosleep returns at once for an
 * absolute time): a high-resolution waitable timer, and a short spin for the rest */
void colo_sleep_until(const struct timespec* t)
{
    static __thread HANDLE timer;
    if (!timer) {
        timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
        if (!timer) timer = CreateWaitableTimerW(NULL, TRUE, NULL);
    }
    for (;;) {
        struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
        s64 ns = (s64)(t->tv_sec - now.tv_sec) * 1000000000ll + (t->tv_nsec - now.tv_nsec);
        if (ns <= 0) return;
        if (ns < 200000) { YieldProcessor(); continue; }
        LARGE_INTEGER due; due.QuadPart = -(ns - 100000) / 100;   /* 100 ns units, relative; wake a little early */
        if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, INFINITE);
        else Sleep((DWORD)(ns / 1000000));
    }
}

/* ---------------------------------------------------------------- the stuck check's look at the windows */
unsigned long colo_os_thread_id(void) { return GetCurrentThreadId(); }

/* The game's own top-level windows as Windows sees them, for the stuck check (host/os.c): each one's thread, whether
 * it shows, and whether Windows takes it as not responding (IsHungAppWindow: what makes it offer to close the game).
 * Only user32's calls, no lock of the C library's. Returns how many of them are hung; `out` describes them all. */
extern size_t colo_rawfmt(char* o, size_t n, const char* fmt, ...);
typedef struct { char* out; size_t n, at; int hung, count; } WindowList;
static BOOL CALLBACK window_one(HWND w, LPARAM p)
{
    WindowList* l = (WindowList*)p;
    DWORD pid = 0;
    const DWORD tid = GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    const int shown = IsWindowVisible(w) != 0, hung = IsHungAppWindow(w) != 0;
    l->hung += hung;
    if (l->count++ >= 8 || l->at + 1 >= l->n) return TRUE;
    char cls[64]; cls[0] = 0;
    GetClassNameA(w, cls, sizeof cls);
    l->at += colo_rawfmt(l->out + l->at, l->n - l->at, "%swindow %lx (%s) of thread %lu, %s%s", l->count > 1 ? "; " : "",
                         (unsigned long)(uintptr_t)w, cls, (unsigned long)tid, shown ? "shown" : "hidden",
                         hung ? ", NOT RESPONDING to Windows" : "");
    return TRUE;
}
/* Whether Windows takes the game's window as not responding: one call into the system for its HWND, nothing to
 * enumerate (EnumWindows takes the heap's lock, which a thread that stopped in the heap would hold) */
int colo_win32_window_hung(void* hwnd) { return hwnd && IsWindow((HWND)hwnd) && IsHungAppWindow((HWND)hwnd); }
int colo_win32_windows(char* out, size_t n)
{
    WindowList l = { out, n, 0, 0, 0 };
    if (n) out[0] = 0;
    EnumWindows(window_one, (LPARAM)&l);
    if (!l.count && n) colo_rawfmt(out, n, "no window of the game's");
    return l.hung;
}

/* ---------------------------------------------------------------- startup */
void colo_win32_init(void)
{
    timeBeginPeriod(1);   /* sleeps and timed waits to the millisecond: the 60 Hz retrace and the audio clock */
    /* a console's output as it comes */
    setvbuf(stderr, NULL, _IONBF, 0);
}
#endif
