/* Pokémon Colosseum, native: boot.
 *
 * Maps GameCube main memory (MEM1) at 0x80000000, loads the DOL's sections from
 * the user's disc image there (so every global the game code names is at its
 * retail address with its retail initial value), sets up the low-memory OS
 * globals the apploader would, and runs the game's main() on an emulated OS
 * thread. */
#define _GNU_SOURCE
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <signal.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/mman.h>
#include <fcntl.h>
#define MAP_FIXED_NOREPLACE 0   /* colo_mmap_noreplace (macos.c) */
#define mmap(...) colo_mmap_noreplace(__VA_ARGS__)
#else
#include <ucontext.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#endif

static const char* disc_path;
int colo_argc; char** colo_argv;
u32 colo_mem_window = COLO_MEM_WINDOW_MIN;   /* colo.h: what map_memory mapped */

/* The log check (host/os.c): when a write to the log began, while one is under way. The launcher reads the game's
 * output through a pipe; should it stop taking it, a write waits until it does, and the thread that logged with it. */
static volatile u64 log_since_ms;
static u64 mono_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000; }
/* Not every line goes through colo_log (sms_gx's are its own fprintf), and a write that waits holds stderr's lock: a
 * thread of its own takes that lock and lets it go each second, and when it can't, the age of its try counts too */
static volatile u64 probe_since_ms;
static void* log_probe(void* p)
{
    (void)p;
    for (;;) {
        struct timespec w = {1, 0}; nanosleep(&w, NULL);
        __atomic_store_n(&probe_since_ms, mono_ms(), __ATOMIC_RELAXED);
#ifdef _WIN32
        _lock_file(stderr); _unlock_file(stderr);
#else
        flockfile(stderr); funlockfile(stderr);
#endif
        __atomic_store_n(&probe_since_ms, 0, __ATOMIC_RELAXED);
    }
    return NULL;
}
void colo_log_probe_start(void) { pthread_t t; pthread_create(&t, NULL, log_probe, NULL); }
double colo_log_blocked(void)
{
    const u64 since = __atomic_load_n(&log_since_ms, __ATOMIC_RELAXED), probe = __atomic_load_n(&probe_since_ms, __ATOMIC_RELAXED);
    const u64 now = mono_ms(), a = since ? now - since : 0, b = probe ? now - probe : 0;
    return (double)(a > b ? a : b) / 1000.0;
}
/* this thread's lines also go to the hang file (host/crash.c colo_hang_write): 1 as well as the log, 2 instead of it
 * (the log's output is what waits), 0 not */
static __thread int log_tee;
void colo_log_tee(int how) { log_tee = how; }

void colo_log(const char* fmt, ...)
{
    char b[2048]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (log_tee) colo_hang_write(b);
    if (log_tee != 2) {
        u64 began = mono_ms();
        __atomic_store_n(&log_since_ms, began, __ATOMIC_RELAXED);
#if COLO_ANDROID   /* each line's time, for a report: how long a room or a menu took after the press that asked for it */
        static u64 first;
        static int inside;   /* the line has begun */
        if (!first) first = began;
        if (!inside) fprintf(stderr, "[%.2f] ", (double)(began - first) / 1000);
        inside = b[0] && b[strlen(b) - 1] != '\n';
#endif
        fputs(b, stderr); fflush(stderr);
        __atomic_compare_exchange_n(&log_since_ms, &began, 0, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
    }
    colo_ring_add(b);   /* kept for a crash report */
}
void colo_fatal(const char* fmt, ...)
{
    char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    char m[1100]; snprintf(m, sizeof m, "FATAL: %s", b);
    colo_crash_message(m);
}

static u32 be32p(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

static u32 dol_bss_end;
static void load_dol(void)
{
    u8 h[0x440]; colo_disc_read(h, 0, sizeof h);
    u32 dol = be32p(h + 0x420);
    u8 d[0x100]; colo_disc_read(d, dol, sizeof d);
    for (int i = 0; i < 18; i++) {
        u32 off = be32p(d + i * 4), addr = be32p(d + 0x48 + i * 4), size = be32p(d + 0x90 + i * 4);
        if (!size) continue;
        colo_disc_read(G(addr), dol + off, size);
        if (addr + size > dol_bss_end) dol_bss_end = addr + size;
    }
    u32 bss = be32p(d + 0xD8), bsz = be32p(d + 0xDC);
    /* the DOL's bss range covers .sdata/.sdata2 too: clear only what no section loaded */
    for (u32 a = bss; a < bss + bsz; a += 4) {
        int in_sec = 0;
        for (int i = 0; i < 18; i++) {
            u32 addr = be32p(d + 0x48 + i * 4), size = be32p(d + 0x90 + i * 4);
            if (size && a >= addr && a < addr + size) { in_sec = 1; break; }
        }
        if (!in_sec) *(u32*)G(a) = 0;
    }
    if (bss + bsz > dol_bss_end) dol_bss_end = bss + bsz;
    colo_log("DOL loaded, bss ends at %08x\n", dol_bss_end);
}

/* The game's main heap (GSmem) is the arena's first 0xE80000 bytes on the console (main), and the OS heap the HSD
 * library takes its objects from is the rest, up to 0x81700000. The arena here reaches COLO_REL_BASE: of the 5 MiB
 * more, the main heap gets 4 (the patched main adds this), the OS heap the last one. A battle against a Pokemon with a
 * 2.5 MB model (a pack's, under Replace all models) and a Shadow Pokemon had about 50 KB to spare; opening the bag
 * reloads every model, and when one didn't fit the game went on with no model and crashed (player report, Nov 19). */
u32 colo_gsmem_extra(void) { return COLO_XD ? 0 : COLO_REL_BASE - 0x81700000u - 0x100000u; }

static void low_memory(void)
{
    u8 h[0x40]; colo_disc_read(h, 0, sizeof h);
    memcpy(G(0x80000000), h, 0x20);            /* disc ID */
    wr32(0x80000020, 0x0D15EA5E);               /* boot magic */
    wr32(0x80000024, 1);
    wr32(0x80000028, MEM1_SIZE);                /* physical memory size */
    wr32(0x8000002C, 0x10000005);               /* console type: retail */
    u32 arenaLo = (dol_bss_end + 31) & ~31u;
#if COLO_XD
    /* the console's 0x81700000, and 5 MiB more, and the 16 MiB more mapped past 32 MiB where the system had room for
     * them (colo.h): XD's floor heap, which models, HSD's objects and particles share, is the arena's last part (main),
     * and battles with big pack and 3DS models ran out of it (player reports, Nov 21 and Dec 4) */
    u32 arenaHi = COLO_XD_ARENA_HI;
#else
    u32 arenaHi = COLO_REL_BASE;   /* the console's 0x81700000, and the room below the modules (colo_gsmem_extra) */
#endif
    wr32(0x80000030, arenaLo);
    wr32(0x80000034, arenaHi);
    wr32(0x800000F0, 0x01800000);               /* simulated memory size */
    wr32(0x800000F8, 162000000);                /* bus clock */
    wr32(0x800000FC, 486000000);                /* CPU clock */
    wr32(0x800030D8, 0); wr32(0x800030DC, 0);   /* time base */
    wr16(0x800030E0, 6);                        /* pad: production */
    colo_log("arena %08x-%08x\n", arenaLo, arenaHi);
}

/* The window's icon: the game's memory card icon (Espeon and Umbreon), the first frame of the
 * 32x32 CI8 icon the DOL keeps after the save file's banner (tools/make_icon.py makes the
 * executable's from the same), drawn 4x with sharp pixels. */
static u16 rgb5a3_rgba(u16 v, u8* o)
{
    if (v & 0x8000) { o[0] = ((v >> 10) & 31) * 255 / 31; o[1] = ((v >> 5) & 31) * 255 / 31; o[2] = (v & 31) * 255 / 31; o[3] = 255; }
    else { o[0] = ((v >> 8) & 15) * 17; o[1] = ((v >> 4) & 15) * 17; o[2] = (v & 15) * 17; o[3] = ((v >> 12) & 7) * 255 / 7; }
    return v;
}
static void window_icon(void)
{
    extern void GXPC_SetWindowIcon(const u8* rgba, int w, int h);
    const gptr icons = GAME_CARD_ICON, tlut = icons + 8 * 1024;
    static u8 px[32 * 32 * 4], big[128 * 128 * 4];
    u32 i = 0;
    for (int ty = 0; ty < 32; ty += 4)        /* CI8: 8x4 tiles */
        for (int tx = 0; tx < 32; tx += 8)
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 8; x++, i++)
                    rgb5a3_rgba(rd16(tlut + 2 * rd8(icons + i)), px + ((ty + y) * 32 + tx + x) * 4);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) memcpy(big + (y * 128 + x) * 4, px + ((y / 4) * 32 + x / 4) * 4, 4);
    GXPC_SetWindowIcon(big, 128, 128);
}

extern int colo_game_main(int argc, char** argv);
/* the game's C++ static constructors (tools/befix.py's colo_ctors table), in link order, before main as on the console */
#ifdef _WIN32
/* The linker sorts the game objects' .rdata$colo_ctors_m between these two markers. To GCC they are two separate
 * one-word arrays, so a walk from one past the first to the second reads out of bounds: -O2 dropped run_ctors whole,
 * and none of XD's constructors ran on Windows (its layer tables kept NULL names, so the title screen never drew).
 * The pointers go through an asm GCC can't see into, and it walks what is there. */
static inline const u32* colo_section_bound(const u32* p) { __asm__("" : "+r"(p)); return p; }
__attribute__((section(".rdata$colo_ctors_a"), aligned(4))) const u32 colo_ctors_a[1] = {0};
__attribute__((section(".rdata$colo_ctors_z"), aligned(4))) const u32 colo_ctors_z[1] = {0};
#define __start_colo_ctors colo_section_bound(colo_ctors_a + 1)
#define __stop_colo_ctors colo_section_bound(colo_ctors_z)
#elif COLO_AOT   /* the mobile object builder lists them in link order */
extern void (*const colo_ios_ctors[])(void);
extern const u32 colo_ios_ctors_n;
#define __start_colo_ctors colo_ios_ctors
#define __stop_colo_ctors (colo_ios_ctors + colo_ios_ctors_n)
#else
extern u32 __start_colo_ctors[] __attribute__((weak));
extern u32 __stop_colo_ctors[] __attribute__((weak));
#endif
static void run_ctors(void)
{
    int n = 0;
#if COLO_BASE
    /* a pointer is 8 bytes here (the game image is above 4 GiB): the entries are too */
    typedef void (*Ctor)(void);
    for (const Ctor* p = (const Ctor*)__start_colo_ctors; p < (const Ctor*)__stop_colo_ctors; p++) {
        if (!*p) continue;
        (*p)(); n++;
    }
#else
    for (const u32* p = __start_colo_ctors; p < __stop_colo_ctors; p++) {
        if (!*p) continue;   /* padding between the objects' tables */
        ((void (*)(void))(uintptr_t)*p)(); n++;
    }
#endif
    if (n) colo_log("C++ static constructors: %d\n", n);
}
static void game_entry(void)
{
    extern void colo_platform_init(void);
    colo_platform_init();
    run_ctors();
    colo_game_main(0, NULL);
}

#ifdef _WIN32
void colo_print_addr(void* a)
{
    /* the game function whose code holds a (addr2line -f -e colosseum.exe for host code) */
    extern const struct { u32 addr; void (*fn)(void); const char* name; } colo_fntab[];
    extern const u32 colo_fntab_n;
    const char* name = NULL; uintptr_t best = 0;
    for (u32 i = 0; i < colo_fntab_n; i++) {
        uintptr_t f = (uintptr_t)colo_fntab[i].fn;
        if (f <= (uintptr_t)a && f > best) { best = f; name = colo_fntab[i].name; }
    }
    if (name && (uintptr_t)a - best < 0x10000) colo_log("%s+0x%llx (%p)\n", name, (unsigned long long)((uintptr_t)a - best), a);
    else colo_log("%p\n", a);
}
void colo_backtrace(void)
{
    void* bt[64]; USHORT n = RtlCaptureStackBackTrace(0, 64, bt, NULL);
    for (USHORT i = 0; i < n; i++) colo_print_addr(bt[i]);
}

/* MEM1: one section seen at the cached (0x80000000) and uncached (0xC0000000) addresses and at
 * its physical addresses from 64 KiB (DMA-style uses of a pointer), as on the console. Its first 32 MiB are mapped
 * as they always were; XD's 16 more (colo.h COLO_MEM_WINDOW_WANT) only where the cached addresses are free. */
static void map_memory(void)
{
    const u32 base = COLO_MEM_WINDOW_MIN, want = COLO_MEM_WINDOW_WANT;
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, want, NULL);
    if (!h) colo_fatal("cannot create MEM1 (error %lu)", (unsigned long)GetLastError());
    colo_win32_unhold_mem1(MEM1_BASE);   /* held since the start (win32.c), so nothing else took them */
    colo_win32_unhold_mem1(0xC0000000u);
    if (MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, 0, base, G(MEM1_BASE)) != G(MEM1_BASE))
        colo_fatal("cannot map MEM1 at 0x80000000 (error %lu)", (unsigned long)GetLastError());
    if (MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, 0, base, G(0xC0000000)) != G(0xC0000000))
        colo_log("warning: no uncached view of MEM1\n");
    if (MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, 0x10000, base - 0x10000, G(0x00010000)) != G(0x00010000))
        colo_log("warning: no physical view of MEM1\n");
    if (want > base) {
        if (MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, base, want - base, G(MEM1_BASE + base)) == G(MEM1_BASE + base)) {
            colo_mem_window = want;
            if (MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, base, want - base, G(0xC0000000 + base)) != G(0xC0000000 + base))
                colo_log("warning: no uncached view of MEM1 past %u MiB\n", base >> 20);
            if (MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, base, want - base, G(base)) != G(base))
                colo_log("warning: no physical view of MEM1 past %u MiB\n", base >> 20);
        } else
            colo_log("warning: MEM1 past %u MiB could not be mapped (error %lu): the game's heap is %u MiB smaller\n",
                     base >> 20, (unsigned long)GetLastError(), (want - base) >> 20);
    }
    if (!colo_win32_fixed_page(0xCC000000u)) colo_log("warning: no hardware registers' page at 0xCC000000\n");
    if (!colo_win32_fixed_page(0xE0000000u)) colo_fatal("cannot map the locked cache at 0xE0000000: something else has its addresses");
}
#else
static void on_signal(int sig, siginfo_t* si, void* uc)
{
    colo_crash_signal(sig, si, uc);   /* crash.c: the report, then exit */
}

#include <execinfo.h>
#include <dlfcn.h>
void colo_print_addr(void* a)
{
    Dl_info i; if (dladdr(a, &i) && i.dli_sname) colo_log("%s+0x%lx\n", i.dli_sname, (long)((char*)a - (char*)i.dli_saddr)); else colo_log("%p\n", a);
}
void colo_backtrace(void)
{
    void* bt[64]; int n = backtrace(bt, 64);
    backtrace_symbols_fd(bt, n, 2);
}
#endif

#if !defined(_WIN32) && !COLO_IOS
/* MEM1 from `from` to `to` (XD's 16 MiB more: colo.h COLO_MEM_WINDOW_WANT), at its cached addresses, and if those are
 * free, at its uncached and physical ones too; where they aren't, MEM1 stays as it was */
static void* map_at(gptr at, u32 len, int memfd, u32 off)
{
    void* p = mmap(G(at), len, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memfd, off);
    if (p == G(at)) return p;
    if (p != MAP_FAILED) munmap(p, len);   /* (a kernel that ignores MAP_FIXED_NOREPLACE maps it elsewhere) */
    return NULL;
}
static void map_more(int memfd, u32 from, u32 to)
{
    if (!map_at(MEM1_BASE + from, to - from, memfd, from)) {
        colo_log("warning: MEM1 past %u MiB could not be mapped: the game's heap is %u MiB smaller\n", from >> 20, (to - from) >> 20);
        return;
    }
    colo_mem_window = to;
    if (!map_at(0xC0000000u + from, to - from, memfd, from)) colo_log("warning: no uncached view of MEM1 past %u MiB\n", from >> 20);
    if (!map_at(from, to - from, memfd, from)) colo_log("warning: no physical view of MEM1 past %u MiB\n", from >> 20);
}
#endif

static const char* find_disc(void)
{
    const char* e = getenv("COLO_DISC");
    if (e) return e;
    if (colo_bundle_find("disc.iso", NULL, NULL)) return "bundle:disc.iso";   /* a standalone executable */
#if COLO_XD
    static const char* cands[] = {"rom/GXXE01.iso", "rom/Pokemon XD - Gale of Darkness (USA).iso", "../rom/Pokemon XD - Gale of Darkness (USA).iso", NULL};
#else
    static const char* cands[] = {"rom/GC6E01.iso", "rom/Pokemon Colosseum (USA).iso", "../rom/Pokemon Colosseum (USA).iso", NULL};
#endif
    for (int i = 0; cands[i]; i++) if (access(cands[i], R_OK) == 0) return cands[i];
    return NULL;
}

static void gx_fatal(const char* message) { colo_fatal("%s", message); }

int colo_host_main(int argc, char** argv)
{
#ifdef _WIN32
    colo_win32_init();
#elif !defined(__APPLE__)
    if (getenv("COLO_PTRACE")) prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);   /* debugging: let gdb -p attach */
#endif
    colo_argc = argc; colo_argv = argv;
    /* the renderer's errors it can't go on from (a lost graphics device) stop the game as colo_fatal does: a crash
     * report whose FATAL line the launcher shows, instead of a bare abort() */
    extern void sms_gx_set_fatal_handler(void (*handler)(const char* message));
    sms_gx_set_fatal_handler(gx_fatal);
    disc_path = argc > 1 && argv[1][0] != '-' ? argv[1] : find_disc();
    if (!disc_path || !colo_disc_open(disc_path)) {
        fprintf(stderr, GAME_NAME " (" GAME_ID ") disc image needed: pass its path, set COLO_DISC, or put it in rom/\n");
        return 1;
    }
#ifdef _WIN32
    colo_crash_install();
    map_memory();
#else
    struct sigaction sa = {0}; sa.sa_sigaction = on_signal; sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL); sigaction(SIGILL, &sa, NULL); sigaction(SIGFPE, &sa, NULL); sigaction(SIGABRT, &sa, NULL);
    stack_t ss = {.ss_sp = malloc(1 << 16), .ss_size = 1 << 16}; sigaltstack(&ss, NULL);
    /* MEM1, plus the hardware register window the game may touch */
    /* one memory object seen at the cached (0x80000000) and uncached (0xC0000000) addresses
     * and at its physical addresses (DMA-style uses of a pointer), as on the console; the
     * first 64 KiB of the physical view cannot be mapped (vm.mmap_min_addr) */
#if COLO_IOS
    colo_ios_map_memory();
#else
#ifdef __APPLE__
    /* an unlinked shared memory object (macOS has no memfd_create) */
    char shm_name[64]; snprintf(shm_name, sizeof shm_name, "/colo-mem1-%d", (int)getpid());
    int memfd = shm_open(shm_name, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (memfd >= 0) shm_unlink(shm_name);
#else
    int memfd = memfd_create("colo-mem1", 0);
#endif
    const u32 base = COLO_MEM_WINDOW_MIN, want = COLO_MEM_WINDOW_WANT;
    if (memfd < 0 || ftruncate(memfd, want) != 0) colo_fatal("cannot create MEM1");
    if (mmap(G(MEM1_BASE), base, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memfd, 0) != G(MEM1_BASE))
        colo_fatal("cannot map MEM1 at 0x80000000");
    if (mmap(G(0xC0000000), base, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memfd, 0) != G(0xC0000000))
        colo_log("warning: no uncached view of MEM1\n");
#if defined(__APPLE__) && !defined(__aarch64__)
    /* from 4 MiB, over the executable's own reservation of the range (macos.c) */
    extern char colo_mem1_phys_reserve[];
    if (colo_mem1_phys_reserve != G(COLO_MEM1_PHYS_LO) ||
        (mmap)(G(COLO_MEM1_PHYS_LO), base - COLO_MEM1_PHYS_LO, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, memfd, COLO_MEM1_PHYS_LO) != G(COLO_MEM1_PHYS_LO))
#else
    if (mmap(G(0x00010000), base - 0x10000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memfd, 0x10000) != G(0x00010000))
#endif
        colo_log("warning: no physical view of MEM1\n");
    if (want > base) map_more(memfd, base, want);
#endif
    /* checked: a page something else had would be used as the game's (GSgfx's state is in the locked cache) */
    if (mmap(G(0xCC000000), 0x00010000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != G(0xCC000000))
        colo_log("warning: no hardware registers' page at 0xCC000000\n");
    if (mmap(G(0xE0000000), 0x00010000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != G(0xE0000000))
        colo_fatal("cannot map the locked cache at 0xE0000000: something else has its addresses");
#if COLO_BASE && !COLO_IOS
    /* On the console a pointer wraps at 4 GiB; here game code's arithmetic does not, so a file
     * offset plus a base in MEM1 (the i32 index a large unsigned value makes negative) or a
     * physical address plus 0x80000000 can land just outside the window. MEM1 is there too,
     * and the low 32 bits of those addresses are the guest address they mean. */
    static const u64 mirrors[] = { COLO_BASE - 0x80000000ull, COLO_BASE - 0x40000000ull, COLO_BASE + 0x100000000ull };
    for (size_t i = 0; i < sizeof mirrors / sizeof mirrors[0]; i++)
        if (mmap((void*)(uintptr_t)mirrors[i], colo_mem_window, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, memfd, 0) != (void*)(uintptr_t)mirrors[i])
            colo_log("warning: no mirror of MEM1 at %llx\n", (unsigned long long)mirrors[i]);
#endif
#endif
    if (colo_mem_window != COLO_MEM_WINDOW_MIN) {
        /* the graphics library reads textures and display lists in all of it (by default the first 32 MiB) */
        extern void GXPC_SetMemoryWindow(void* base, u32 size);
        GXPC_SetMemoryWindow(G(MEM1_BASE), colo_mem_window);
    }
    colo_os_init();
    load_dol();
    low_memory();
    window_icon();
    extern void colo_apply_fixups(void); colo_apply_fixups();
#if !COLO_XD
    extern void colo_summary_size_layout(void); colo_summary_size_layout();   /* (host/pokemonsize.c) */
#endif
#if COLO_BASE && !COLO_AOT
    extern void colo_fntab_resolve(void); colo_fntab_resolve();
#endif
    colo_os_start(game_entry);
    return 0;
}

#if COLO_AOT
#define main colo_main   /* the mobile host provides the platform entry point */
#endif
int main(int argc, char** argv)
{
#ifdef __APPLE__
    colo_macos_load_game();   /* the game's code and data (macos.c): before anything calls them */
    setvbuf(stderr, NULL, _IONBF, 0);
#elif COLO_ANDROID
    extern void colo_android_load_data(void);
    colo_android_load_data();
#endif
    extern void colo_pad_early_init(void);   /* pad.cpp: SDL hints for the controllers */
    colo_pad_early_init();
    /* the renderer's mouse look (a camera for games that have one) would capture the mouse: the
     * game has no use for it */
    /* a standalone executable (tools/bundle.py) starts with run.sh's HD settings: nothing runs it
     * through run.sh; each can still be set first */
    if (colo_bundle_find("disc.iso", NULL, NULL)) {
        static const char* const hd[][2] = {
#if defined(__APPLE__) && defined(__aarch64__)
            {"SMS_GX_BACKEND", "metal"},
#else
            {"SMS_GX_BACKEND", "vulkan"},
#endif
            {"SMS_GX_SCALE", "4"}, {"COLO_FPS", "60"}, {"COLO_WIDESCREEN", "auto"},
            {"SMS_ANISO", "16"}, {"SMS_TEXTURE_PACK_MB", "3000"},
        };
        for (size_t i = 0; i < sizeof hd / sizeof hd[0]; i++)
            if (!getenv(hd[i][0])) {
#ifdef _WIN32
                char b[96]; snprintf(b, sizeof b, "%s=%s", hd[i][0], hd[i][1]); _putenv(b);
#else
                setenv(hd[i][0], hd[i][1], 0);
#endif
            }
    }
#ifdef _WIN32
    if (!getenv("SMS_MOUSE_CAMERA")) _putenv("SMS_MOUSE_CAMERA=0");
    extern void SDL_SetMainReady(void);   /* main is ours, not SDL_main */
    SDL_SetMainReady();
#else
    setenv("SMS_MOUSE_CAMERA", "0", 0);
#endif
    return colo_host_main(argc, argv);
}

/* leftover game data with pointers was emitted little-endian; make it big-endian */
#ifdef _WIN32
/* the game objects' table is .rdata$colo_fixups_m (tools/coffasm.py): the linker sorts it
 * between these */
__attribute__((section(".rdata$colo_fixups_a"), aligned(4))) const u32 colo_fixups_a[1] = {0};
__attribute__((section(".rdata$colo_fixups_z"), aligned(4))) const u32 colo_fixups_z[1] = {0};
#define __start_colo_fixups colo_section_bound(colo_fixups_a + 1)   /* (as the constructors' table: GCC may drop the walk) */
#define __stop_colo_fixups colo_section_bound(colo_fixups_z)
#elif COLO_IOS   /* the app's own section (tools/ios_objects.py), not the image's */
extern u32 __start_colo_fixups[] __asm__("section$start$__DATA$__colo_fixups");
extern u32 __stop_colo_fixups[] __asm__("section$end$__DATA$__colo_fixups");
#else
extern u32 __start_colo_fixups[] __attribute__((weak));
extern u32 __stop_colo_fixups[] __attribute__((weak));
#endif
void colo_apply_fixups(void)
{
    int n = 0;
#if COLO_BASE
    /* a pointer is 8 bytes here and the slots are words: the table holds slot and address */
    typedef struct { u32* slot; const void* target; } Fixup;
    for (const Fixup* p = (const Fixup*)__start_colo_fixups; p < (const Fixup*)__stop_colo_fixups; p++) {
        if (!p->slot) continue;
        *p->slot = __builtin_bswap32((u32)(uintptr_t)p->target); n++;
    }
#else
    for (const u32* p = __start_colo_fixups; p < __stop_colo_fixups; p++) {
        if (!*p) continue;   /* padding between the objects' tables */
        u32* slot = (u32*)(uintptr_t)*p;
        *slot = __builtin_bswap32(*slot); n++;
    }
#endif
    colo_log("fixups: %d\n", n);
}
#if COLO_BASE
/* GA of an address outside the game's window: the game would keep the wrong pointer */
void colo_ga_outside(const void* p)
{
    static int count;
    if (count++ < 32) colo_log("warning: host address %p handed to the game\n", p);
}
#endif

/* byte-reversed loads (__lwbrx & co.): game memory is big-endian, so these are host-order reads */
u32 colo_lwbrx(const void* p, int off) { u32 v; memcpy(&v, (const u8*)p + off, 4); return v; }
u16 colo_lhbrx(const void* p, int off) { u16 v; memcpy(&v, (const u8*)p + off, 2); return v; }
void colo_stwbrx(u32 v, void* p, int off) { memcpy((u8*)p + off, &v, 4); }
void colo_sthbrx(u16 v, void* p, int off) { memcpy((u8*)p + off, &v, 2); }

void colo_asm_missing(const char* name)
{
    static int count;
    if (count++ < 200) colo_log("asm function not ported: %s\n", name);
}
