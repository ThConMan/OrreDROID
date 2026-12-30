/* The rest of the Dolphin SDK the game calls: OS arena/cache/report, ARAM and its
 * DMA queue, the pad (keyboard and SDL game controllers), audio (silent for now),
 * and the printf family for game code (which passes x32 va_lists). */
#define _GNU_SOURCE
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <SDL.h>

/* ---------------------------------------------------------------- OS misc */
gptr OSGetArenaLo(void) { return rd32(0x80000030); }
gptr OSGetArenaHi(void) { return rd32(0x80000034); }
void OSSetArenaLo(gptr a) { wr32(0x80000030, a); }
void OSSetArenaHi(gptr a) { wr32(0x80000034, a); }
gptr OSAllocFromArenaLo(u32 size, u32 align)
{
    u32 lo = (OSGetArenaLo() + align - 1) & ~(align - 1);
    OSSetArenaLo((lo + size + align - 1) & ~(align - 1));
    return lo;
}
gptr OSAllocFromArenaHi(u32 size, u32 align)
{
    u32 hi = (OSGetArenaHi() - size) & ~(align - 1);
    OSSetArenaHi(hi);
    return hi;
}
void OSInit(void) {}
u32 OSGetConsoleType(void) { return 0x10000005; }
u32 OSGetPhysicalMemSize(void) { return MEM1_SIZE; }
u32 OSGetConsoleSimulatedMemSize(void) { return MEM1_SIZE; }
u32 OSGetResetCode(void) { return 0; }
u32 OSGetSoundMode(void) { return 1; }
void OSSetSoundMode(u32 m) { (void)m; }
u32 OSGetProgressiveMode(void) { return 0; }
void OSSetProgressiveMode(u32 m) { (void)m; }
u32 OSGetLanguage(void) { return 0; }
u16 OSGetFontEncode(void) { return 0; }
#if COLO_XD
int OSGetResetButtonState(void) { return 0; }   /* (XD's B+X+START is its own: pokecolo.cpp's _mainThreadExec) */
#else
/* Colosseum has no B+X+START reset of its own, only the console's Reset button, which main.c's mainCheckResetButton
 * reads each frame: pressed and then let go, the game resets (OSResetSystem below). B+X+START held for half a second,
 * as XD's resets, presses it and lets it go. */
int OSGetResetButtonState(void)
{
    extern volatile u16 colo_pad_now;   /* pad.cpp: controller 1 as the game sees it */
    extern u32 VIGetRetraceCount(void);
    static u32 since;
    static int pressed;
    if ((colo_pad_now & 0x1600) != 0x1600) { since = 0; pressed = 0; return 0; }
    const u32 now = VIGetRetraceCount();
    if (!since) since = now ? now : 1;
    if (pressed || now - since < 30) return 0;
    pressed = 1;
    return 1;
}
#endif
/* The console's reset: XD calls it when B, X and START are held together (once it has faded to black and ended its
 * sound), Colosseum when its Reset button is let go (B+X+START here, above), and a console then starts the game again. Here the game closes cleanly, as the Quit menu's Close
 * Game does. A launcher that starts it again asks for that with COLO_SOFT_RESET=restart: the game then closes with
 * COLO_EXIT_SOFT_RESET, which tells the launcher this was a reset, not a crash. It used to exit at once, and the
 * window closed as if the game had crashed. */
#define COLO_EXIT_SOFT_RESET 75
void OSResetSystem(int reset, u32 code, int force)
{
    extern void GXPC_Shutdown(void);
    const char* e = getenv("COLO_SOFT_RESET");
    const int restart = e && !strcmp(e, "restart");
    colo_log("soft reset (B+X+START): %s\n", restart ? "the launcher starts the game again" : "closing the game");
    (void)reset; (void)code; (void)force;
    colo_quit = 1;
    fflush(NULL);
    GXPC_Shutdown();
#ifdef __ANDROID__
    extern void colo_audio_end(void);
    colo_audio_end();
#endif
    exit(restart ? COLO_EXIT_SOFT_RESET : 0);
}
void OSProtectRange(u32 ch, gptr a, u32 n, u32 c) { (void)ch; (void)a; (void)n; (void)c; }

void colo_gx_invalidate(gptr addr, u32 len);
void DCFlushRange(gptr a, u32 n) { colo_gx_invalidate(a, n); }
void DCStoreRange(gptr a, u32 n) { colo_gx_invalidate(a, n); }
void DCFlushRangeNoSync(gptr a, u32 n) { colo_gx_invalidate(a, n); }
void DCStoreRangeNoSync(gptr a, u32 n) { colo_gx_invalidate(a, n); }
void DCInvalidateRange(gptr a, u32 n) { (void)a; (void)n; }
void DCZeroRange(gptr a, u32 n) { memset(G(a & ~31u), 0, (n + 31) & ~31u); colo_gx_invalidate(a, n); }
void DCTouchRange(gptr a, u32 n) { (void)a; (void)n; }
void ICInvalidateRange(gptr a, u32 n) { (void)a; (void)n; }
void ICFlashInvalidate(void) {}
void LCEnable(void) {}
void LCDisable(void) {}
void PPCSync(void) {}
void PPCHalt(void) { colo_fatal("PPCHalt"); }
u32 PPCMfmsr(void) { return 0x8000; }
void PPCMtmsr(u32 v) { (void)v; }
u32 PPCMfhid2(void) { return 0; }
void PPCMthid2(u32 v) { (void)v; }

static void vreport(const char* pfx, const char* fmt, va_list ap);
int colo_vsnprintf(char* buf, u32 n, const char* fmt, void* va);
void OSReport(const char* fmt, ...)
{
    char b[2048];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    static int on = -1; if (on < 0) on = getenv("COLO_OSREPORT") != NULL;
    if (on) colo_log("[OSReport] %s", b);   /* (colo_log keeps it for a crash report) */
    else { colo_ring_add("[OSReport] "); colo_ring_add(b); }
}
void OSPanic(const char* file, int line, const char* fmt, ...)
{
    char b[2048];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    char m[2300]; snprintf(m, sizeof m, "OSPanic %s:%d: %s", file, line, b);
    colo_crash_message(m);
}
void OSFatal(u32 fg, u32 bg, const char* msg) { (void)fg; (void)bg; colo_fatal("OSFatal: %s", msg); }
static void vreport(const char* pfx, const char* fmt, va_list ap) { (void)pfx; (void)fmt; (void)ap; }

/* ---------------------------------------------------------------- printf for game code
 * Game code is x32: its va_list is { u32 gp_offset, u32 fp_offset, u32 overflow, u32 reg_save }
 * over the same register save area layout as x86-64. */
typedef struct { u32 gp, fp, ovf, save; } X32VaList;
static u64 va_int(X32VaList* v)
{
    u64 x;
    if (v->gp < 48) { memcpy(&x, G(v->save + v->gp), 8); v->gp += 8; }
    else { memcpy(&x, G(v->ovf), 8); v->ovf += 8; }
    return x;
}
static double va_dbl(X32VaList* v)
{
    double d;
    if (v->fp < 176) { memcpy(&d, G(v->save + v->fp), 8); v->fp += 16; }
    else { memcpy(&d, G(v->ovf), 8); v->ovf += 8; }
    return d;
}
int colo_vsnprintf(char* out, u32 n, const char* fmt, void* vap)
{
    X32VaList* v = vap;
    char* o = out; char* end = n ? out + n - 1 : out;
    #define PUT(c) do { if (o < end) *o = (c); o++; } while (0)
    for (const char* p = fmt; *p; p++) {
        if (*p != '%') { PUT(*p); continue; }
        char spec[32]; int k = 0; spec[k++] = '%'; p++;
        while (*p && strchr("-+ #0123456789.*", *p) && k < 20) {
            if (*p == '*') { k += snprintf(spec + k, sizeof spec - k, "%d", (int)va_int(v)); p++; continue; }
            spec[k++] = *p++;
        }
        int lng = 0;
        while (*p == 'l' || *p == 'h' || *p == 'z' || *p == 'L') { if (*p == 'l') lng++; p++; }
        char c = *p; char tmp[512]; tmp[0] = 0;
        if (!c) break;
        switch (c) {
        case 'd': case 'i': spec[k++] = 'l'; spec[k++] = 'l'; spec[k++] = c; spec[k] = 0;
            snprintf(tmp, sizeof tmp, spec, lng >= 2 ? (long long)va_int(v) : (long long)(s32)va_int(v)); break;
        case 'u': case 'x': case 'X': case 'o': spec[k++] = 'l'; spec[k++] = 'l'; spec[k++] = c; spec[k] = 0;
            snprintf(tmp, sizeof tmp, spec, lng >= 2 ? (unsigned long long)va_int(v) : (unsigned long long)(u32)va_int(v)); break;
        case 'c': spec[k++] = 'c'; spec[k] = 0; snprintf(tmp, sizeof tmp, spec, (int)va_int(v)); break;
        case 's': { spec[k++] = 's'; spec[k] = 0; u32 s = (u32)va_int(v); snprintf(tmp, sizeof tmp, spec, s ? (const char*)G(s) : "(null)"); break; }
        case 'p': snprintf(tmp, sizeof tmp, "%08x", (u32)va_int(v)); break;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': spec[k++] = c; spec[k] = 0; snprintf(tmp, sizeof tmp, spec, va_dbl(v)); break;
        case '%': strcpy(tmp, "%"); break;
        case 'n': va_int(v); break;
        default: tmp[0] = '%'; tmp[1] = c; tmp[2] = 0;
        }
        for (char* t = tmp; *t; t++) PUT(*t);
    }
    if (n) { if (o < end) *o = 0; else *end = 0; }
    return (int)(o - out);
    #undef PUT
}
int colo_vsprintf(char* out, const char* fmt, void* vap) { return colo_vsnprintf(out, 0x7fffffff, fmt, vap); }
#ifdef _WIN32
/* a System V va_list (a host function game code calls as variadic, see colo.h): the same
 * register save area and 8-byte stack slots as x32's, with 64-bit pointers (below 4 GiB: the
 * game's stacks) */
int colo_vsnprintf_sysv(char* out, u32 n, const char* fmt, const void* sysv_va)
{
    struct { u32 gp, fp; u64 ovf, save; } s; memcpy(&s, sysv_va, sizeof s);
    X32VaList v = {s.gp, s.fp, (u32)s.ovf, (u32)s.save};
    return colo_vsnprintf(out, n, fmt, &v);
}
#endif
int colo_vprintf(const char* fmt, void* vap) { char b[2048]; int r = colo_vsnprintf(b, sizeof b, fmt, vap); colo_log("%s", b); return r; }

/* ---------------------------------------------------------------- ARAM */
static u8* aram;
static u32 aram_next = 0x4000;
/* below 4 GiB, so the DSP mixer (game code, 32-bit pointers) can read samples in place; with room past the game's
 * 16 MiB for packs' cries (host/packcries.c), which the game doesn't know is there */
static void aram_alloc(void)
{
    extern u32 colo_pack_cries_aram(void);
    if (!aram) aram = G(colo_low_alloc(ARAM_SIZE + colo_pack_cries_aram()));
}
gptr colo_aram_base(void) { aram_alloc(); return GA(aram); }
gptr ARInit(gptr stack, u32 n) { (void)stack; (void)n; aram_alloc(); return 0x4000; }
u32 ARAlloc(u32 size) { u32 a = aram_next; aram_next += (size + 31) & ~31u; return a; }
u32 ARFree(gptr len) { (void)len; return aram_next; }
u32 ARGetSize(void) { return ARAM_SIZE; }
u32 ARGetBaseAddress(void) { return 0x4000; }
int ARCheckInit(void) { return aram != NULL; }
void ARReset(void) {}
gptr ARRegisterDMACallback(gptr cb) { (void)cb; return 0; }
u32 ARGetDMAStatus(void) { return 0; }
void ARSetSize(void) {}
static void ar_copy(u32 type, u32 mram, u32 aaddr, u32 len)
{
    aram_alloc();
    if (aaddr >= ARAM_SIZE) return;
    if (aaddr + len > ARAM_SIZE) len = ARAM_SIZE - aaddr;
    if (type == 0) memcpy(aram + aaddr, G(mram), len);          /* MRAM -> ARAM */
    else { memcpy(G(mram), aram + aaddr, len); colo_gx_invalidate(mram, len); }
}
void ARStartDMA(u32 type, u32 mram, u32 aaddr, u32 len) { ar_copy(type, mram, aaddr, len); }
/* ARQRequest: 0x00 next, 0x04 owner, 0x08 type, 0x0C priority, 0x10 source, 0x14 dest, 0x18 length, 0x1C callback */
void ARQInit(void) {}
void ARQReset(void) {}
/* the chunk size, as the SDK keeps it (rounded up to 32 bytes; 4096 until set): transfers here are done at once, but XD
 * sizes its file cache's blocks by it (fsysBlock.cpp), and sets 0x8000 (main.cpp); Colosseum never sets it */
static u32 arq_chunk = 4096;
void ARQSetChunkSize(u32 n) { arq_chunk = (n & 31) ? n + (32 - (n & 31)) : n; }
u32 ARQGetChunkSize(void) { return arq_chunk; }
int ARQCheckInit(void) { return 1; }
static int arq_dbg = -1;
static void arq_done(void* p) { gptr req = (gptr)(uintptr_t)p; gptr cb = rd32(req + 0x1C); if (arq_dbg) colo_log("arq done %08x cb %08x\n", req, cb); if (cb) colo_call(cb, req, 0, 0, 0); }
void ARQPostRequest(gptr req, u32 owner, u32 type, u32 prio, u32 src, u32 dst, u32 len, gptr cb)
{
    wr32(req + 4, owner); wr32(req + 8, type); wr32(req + 0xC, prio);
    wr32(req + 0x10, src); wr32(req + 0x14, dst); wr32(req + 0x18, len); wr32(req + 0x1C, cb);
    if (arq_dbg < 0) arq_dbg = getenv("COLO_DEBUG_ARQ") != NULL;
    if (arq_dbg) colo_log("arq post %08x type %u %08x->%08x len %x cb %08x\n", req, type, src, dst, len, cb);
    if (type == 0) ar_copy(0, src, dst, len); else ar_copy(1, dst, src, len);
#if COLO_XD
    if (cb) colo_defer_async_first(arq_done, (void*)(uintptr_t)req);   /* (Colosseum's runs keep their order) */
#else
    if (cb) colo_defer_async(arq_done, (void*)(uintptr_t)req);
#endif
}
void ARQRemoveRequest(gptr req) { (void)req; }
void ARQRemoveOwnerRequest(u32 o) { (void)o; }
void ARQFlushQueue(void) {}

/* AI and DSP: host/audio.c */

/* ---------------------------------------------------------------- pad */
/* PADRead and the controllers: pad.cpp */
int fn_800AAD34(u32 mask) { (void)mask; return 1; }   /* PADReset, unnamed in the decomp: nothing to reset */
/* OSJoinThread, unnamed in the decomp (OSThread.c's fn_800A1E54): the GBA link waits for its
 * worker thread with it before freeing the worker's memory */
extern int OSJoinThread(gptr thread, gptr val);
int fn_800A1E54(gptr thread, gptr val) { return OSJoinThread(thread, val); }
static gptr pad_sampling_cb;
/* COLO_TEST_START_HANG=ms[:locks] (a test aid): the game's thread stops that long as its input starts, its window open
 * and no controller read yet, as a start that stops there would (host/os.c: the stuck check before the first read).
 * With :locks, another thread takes the log's locks (stderr's and the hang file's) and keeps them, as a thread stopped
 * inside a write would: the stuck check's first word still reaches the hang file (host/crash.c colo_hang_raw). */
static void test_start_hang(void)
{
    static int done;
    const char* e = getenv("COLO_TEST_START_HANG");
    if (done || !e || atoi(e) <= 0) return;
    done = 1;
    colo_log("test: the game's thread stops %d ms before its first controller read%s\n", atoi(e),
             strstr(e, ":locks") ? ", the log's locks held meanwhile" : "");
    if (strstr(e, ":locks")) { extern void colo_test_hold_log_locks(void); colo_test_hold_log_locks(); }
    struct timespec w = {atoi(e) / 1000, (long)(atoi(e) % 1000) * 1000000L};
    while (nanosleep(&w, &w) && errno == EINTR) {}   /* (the stuck check's look at the thread interrupts it) */
    colo_log("test: the game's thread goes on\n");
}
gptr PADSetSamplingCallback(gptr cb)
{
    test_start_hang();
    gptr o = pad_sampling_cb; pad_sampling_cb = cb; colo_log("PADSetSamplingCallback(%08x)\n", cb); return o;
}
void colo_pad_sample(void) { if (pad_sampling_cb) colo_call(pad_sampling_cb, 0, 0, 0, 0); }   /* each retrace, as SI polls */
void SISetSamplingRate(u32 msec) { (void)msec; }
/* SI transfers go to a GBA on the cable (gba.c); nothing else on the bus takes them */
extern int colo_gba_transfer(s32 chan, gptr out, u32 olen, gptr in, u32 ilen, gptr cb, s64 delay);
int SITransfer(s32 chan, gptr out, u32 olen, gptr in, u32 ilen, gptr cb, s64 delay) { return colo_gba_transfer(chan, out, olen, in, ilen, cb, delay); }

/* OS heaps: the decomp's OSAlloc (port_src/os_alloc*.c) */
s32 OSCheckHeap(s32 h) { (void)h; return 1; }
void OSDumpHeap(s32 h) { (void)h; }
u32 OSReferentSize(gptr p) { (void)p; return 0; }

/* ---------------------------------------------------------------- time, errors, stack */
#include <time.h>
#include <sys/time.h>
/* OSCalendarTime: sec, min, hour, mday, mon, year, wday, yday, msec, usec (s32 each) */
void OSTicksToCalendarTime(s64 ticks, gptr td)
{
    (void)ticks;
    struct timeval tv; gettimeofday(&tv, NULL);
    if (colo_det) { tv.tv_sec = 1069113600; tv.tv_usec = 0; }   /* a fixed date: 2003-11-18 */
    time_t t = tv.tv_sec; struct tm lt;
    if (colo_det) gmtime_r(&t, &lt); else localtime_r(&t, &lt);   /* calls: MinGW has no address for these */
    wr32(td + 0, lt.tm_sec); wr32(td + 4, lt.tm_min); wr32(td + 8, lt.tm_hour); wr32(td + 12, lt.tm_mday);
    wr32(td + 16, lt.tm_mon); wr32(td + 20, lt.tm_year + 1900); wr32(td + 24, lt.tm_wday); wr32(td + 28, lt.tm_yday);
    wr32(td + 32, tv.tv_usec / 1000); wr32(td + 36, tv.tv_usec % 1000);
}
s64 OSCalendarTimeToTicks(gptr td) { (void)td; return (s64)colo_time_ticks(); }
gptr OSSetErrorHandler(u16 err, gptr h) { (void)err; (void)h; return 0; }
int DBIsDebuggerPresent(void) { return 0; }
void DBPrintf(const char* fmt, ...) { (void)fmt; }
u32 OSGetStackPointer(void) { volatile u32 x = 0; return (u32)(uintptr_t)&x; }

/* The game's debug log (GSlogWrite), printed when COLO_GSLOG is set, always kept for a crash report. Game code calls it
 * like any variadic function, which the host's va_list reads (pointers arrive zero-extended). */
COLO_GAME_VA void colo_GSlogWrite(const char* fmt, ...)
{
    static int on = -1; if (on < 0) on = getenv("COLO_GSLOG") != NULL;
    if (!fmt) return;
    /* always formatted: a crash report lists the last lines even when they are not printed */
    char b[1024]; COLO_GAME_VA_FORMAT(b, sizeof b, fmt);
    size_t n = strlen(b);
    if (on) colo_log("[game] %s%s", b, n && b[n - 1] == '\n' ? "" : "\n");
    else { colo_ring_add("[game] "); colo_ring_add(b); if (!n || b[n - 1] != '\n') colo_ring_add("\n"); }
    /* "...: can't alloc %d bytes of memory": what the heap held then, for the report that usually follows */
    if (strstr(b, "can't alloc")) {
        char h[512]; colo_gsmem_summary(h, sizeof h);
        if (on) colo_log("%s", h); else colo_ring_add(h);
    }
}

#if COLO_XD
/* XD's heaps (its own OSAlloc, GSmemman/OSAlloc.cpp): HeapArray of NumHeaps descriptors of 0x30 bytes (the size at 0,
 * the free list at 4, the type at 0xC), each free block a cell (next at 4, size at 8). g_hFloorHeap (main) is the
 * arena's last part, which the floors, models, HSD's objects and particles take from. Reads only game memory and stops
 * at anything out of place, so a crash report can read a damaged heap. */
#define XD_HEAP_ARRAY 0x804EAA80u
#define XD_NUM_HEAPS 0x804EAA84u
#define XD_FLOOR_HEAP 0x804EA6E8u
static int xd_heap_line(char* out, size_t n, s32 heap)
{
    const gptr array = rd32(XD_HEAP_ARRAY);
    const s32 count = (s32)rd32(XD_NUM_HEAPS);
    const gptr hd = array + (u32)heap * 0x30;
    if (array < MEM1_BASE || array >= COLO_MEM_END || heap < 0 || heap >= count || count > 16 || (s32)rd32(hd) < 0)
        return snprintf(out, n, "heap %d: not set up", (int)heap);
    u32 blocks = 0, total = 0, largest = 0;
    for (gptr c = rd32(hd + 4); c && blocks < 100000; c = rd32(c + 4), blocks++) {
        if (c < MEM1_BASE || c >= COLO_MEM_END) break;
        u32 sz = rd32(c + 8); total += sz; if (sz > largest) largest = sz;
    }
    return snprintf(out, n, "heap %d: %u KiB free of %u KiB in %u blocks, the largest %u KiB", (int)heap, total >> 10,
                    rd32(hd) >> 10, blocks, largest >> 10);
}

/* An allocation one of XD's main-memory heaps couldn't make (GSmemAllocHeap, patches/series-xd/410-xd-heap-log.patch):
 * XD says nothing, and most of its callers go on with NULL, as _psListNew did into a crash as a Shadow Pokemon was
 * snagged with a big pack model in the battle (player report, Nov 21). The first 16 are logged, then the 32nd, 64th,
 * 128th and so on: a caller that tries again in a loop (as XD's archive reads did, Nov 29) fails millions of times a
 * minute, and a line for each 256th was still 99,000 lines, enough to stall the launcher that shows them. */
void colo_xd_alloc_failed(s32 heap, u32 size)
{
    static unsigned fails;
    if (++fails > 16 && (fails & (fails - 1))) return;
    char h[200], n[32] = ""; xd_heap_line(h, sizeof h, heap);
    if (fails > 16) snprintf(n, sizeof n, "; failure %u", fails);
    colo_log("GSmem: can't alloc %u bytes (%s)%s\n", size, h,
             fails == 16 ? "; from here only the 32nd, 64th, 128th and so on are logged" : n);
}

/* An archive's table that didn't fit XD's heap for them (patches/series-xd/561-xd-archive-tables-floor-heap.patch) and
 * went to the floor heap: what the archive heap held then. The first 8. */
void colo_xd_fsys_table_moved(s32 heap, u32 size)
{
    static unsigned moved;
    if (++moved > 8) return;
    char h[200]; xd_heap_line(h, sizeof h, heap);
    colo_log("fsys: an archive's table of %u bytes went to the floor heap (the archive tables' %s)%s\n", size, h,
             moved == 8 ? "; from here not logged" : "");
}
#endif

/* The game's heap (GSmem, gs_mem.c): its free blocks and its largest allocations, in a line. Reads only the
 * game's memory inside MEM1 and stops at anything out of place, so a crash report can call it on a damaged heap. */
void colo_gsmem_summary(char* out, size_t n)
{
#if COLO_XD
    char h[200]; xd_heap_line(h, sizeof h, (s32)rd32(XD_FLOOR_HEAP));
    snprintf(out, n, "heap: the floor %s\n", h);
#else
    const gptr head = rd32(0x8047AB30), top = rd32(0x8047AB34), bottom = rd32(0x8047AB38);
    const gptr start = rd32(0x8047AB68), end = rd32(0x8047AB64);
    const int ok = start >= MEM1_BASE && end <= COLO_MEM_END && start < end;
    u32 blocks = 0, total = 0, largest = 0;
    for (gptr b = head; ok && b && blocks < 100000; b = rd32(b + 4)) {
        if (b < start || b >= end) break;
        u32 sz = rd32(b + 8); blocks++; total += sz; if (sz > largest) largest = sz;
    }
    u32 used = 0, live = 0, big[4] = { 0 };
    for (gptr e = top; ok && e >= bottom && e >= start && e < end && live < 100000; e -= 16) {
        if (!rd16(e)) continue;
        u32 sz = rd32(e + 8); used += sz; live++;
        for (int i = 0; i < 4; i++) if (sz > big[i]) { for (int j = 3; j > i; j--) big[j] = big[j - 1]; big[i] = sz; break; }
    }
    /* GSres's table of loaded resources (gs_res.c: GSresInit's 300 entries of 0x14 bytes, the data pointer at 4, the
     * group at 8): a resource can't be read once it's full, however much heap is free (the PC's box pictures filled it
     * with 10 boxes: issue 516), so the line says how full it is and which archive holds the most */
    const gptr table = rd32(0x8047AC5C), slots = rd32(0x8047AC60);
    u32 in_use = 0, most = 0, most_group = 0;
    if (table >= start && slots <= 0x10000 && table + slots * 0x14 <= end)
        for (u32 i = 0; i < slots; i++) {
            const gptr e = table + i * 0x14;
            if (!rd32(e + 4)) continue;
            in_use++;
            u32 group = rd32(e + 8), same = 0;
            for (u32 j = 0; j < slots; j++) if (rd32(table + j * 0x14 + 4) && rd32(table + j * 0x14 + 8) == group) same++;
            if (same > most) { most = same; most_group = group; }
        }
    snprintf(out, n, "heap: %u KiB free in %u blocks, the largest %u KiB; %u allocations, %u KiB, the largest %u, %u, %u, %u KiB;"
             " resources: %u of %u in use, %u of archive 0x%x\n",
             total >> 10, blocks, largest >> 10, live, used >> 10, big[0] >> 10, big[1] >> 10, big[2] >> 10, big[3] >> 10,
             in_use, slots, most, most_group);
#endif
}

/* Frame rate: 60 (default), 120, the console's 30, or as many as can be drawn (COLO_FPS=30 ... unlimited / settings): then
 * frames are shown as the display can take them (fast_forward_present), so that it holds none back. */
static volatile int fps = -1;
static int frame_rate(void)
{
    int v = __atomic_load_n(&fps, __ATOMIC_RELAXED);
    if (v < 0) {
        const char* e = getenv("COLO_FPS");
        v = !e ? 60 : !strcmp(e, "unlimited") || atoi(e) > 120 ? COLO_FPS_UNLIMITED : atoi(e);
        __atomic_store_n(&fps, v, __ATOMIC_RELAXED);
    }
    return v;
}
int colo_fps(void) { return frame_rate(); }
#if COLO_XD
static float xd_carry;
static u32 xd_whole;
#endif
void colo_set_fps(int target)
{
    if (target != 30 && target != 60 && target != 120 && target != COLO_FPS_UNLIMITED) return;
    if (frame_rate() == target) return;
    __atomic_store_n(&fps, target, __ATOMIC_RELAXED);
    extern void colo_vi_fps_changed(void);
    colo_vi_fps_changed();
#if COLO_XD
    xd_carry = 0.0f;
    if (target >= 120) xd_whole = 1;
#endif
}
static u8 console_wait_mode;
u8 colo_frame_wait_mode(u8 mode)
{
    extern void colo_vi_frame_wait(void);
    console_wait_mode = mode;
    colo_vi_frame_wait();
    return frame_rate() >= 60 ? 0 : mode;
}

/* Fast-forward runs the game's clock faster (os.c), and the game moves everything by a frame's time (the retraces since
 * the last frame; XD: OSGetTime between two frames). A frame took as long as the display held its present, so at 8x on
 * a 60 Hz display with V-Sync a frame was 8 retraces and a walker's step 4 times the console's (which has 2 in the
 * field). A person's move is tested against walls once a frame, from where they stand to where the step ends: a long
 * step slid past a wall's corner the console's step stops at, and the floor's height then came from whatever floor lay
 * under the step's end (player reports: up a level or two left of Agate's Pokemon Center, out of the HQ lab by XD's
 * elevator, through a closed door).
 * Under fast-forward a frame counts no more than one of the console's frames (the retraces the console waits for one,
 * or 1 where it waits for none), and the game runs more frames instead, presented at the display's refresh rate, evenly
 * (GXPC_PaceNextPresent; the others are drawn but not shown, so the display's V-Sync doesn't hold them back). Presenting
 * the first frame a 60th of a second after the last one shown made each gap a 60th plus part of a frame: 50 to 55
 * presents a second, unevenly, where the display shows 60 (or 144, or 165). What a frame doesn't
 * count is owed to the next ones, each still no more than the console's, so a frame that took long (a present, a
 * texture load) costs fast-forward no speed where the frames after it come quickly; on a PC that can't draw frames that
 * fast, fast-forward is slower than its setting (no more than OWED_MOST is ever owed), and the game does everything as
 * it does at normal speed. Normal speed, battle speed and deterministic runs are as they were.
 * The cap holds only while the player steers (the stick or the Control Pad pushed, and STEER_HOLD retraces after),
 * which is when a step can meet a wall. Capped everywhere, fast-forward needed a frame drawn for each of the console's
 * frames it ran (at 4x, up to 240 a second), so a PC that draws few more than 60 at its settings (a slower graphics
 * card, 4x internal resolution) got little or no speed from it anywhere, battles and text included (player reports on
 * Beta: L + R, Q + E and Tab "ignored"). While the player doesn't steer, a frame's step is its own again, as it was
 * before the cap: fast-forward runs at its setting on any PC, in longer steps where the PC can't draw that many frames. */
extern void GXPC_PaceNextPresent(void);
extern u32 colo_retrace_count(void);
enum { OWED_MOST = 8 };   /* retraces */
enum { STEER_HOLD = 30 };   /* retraces: a walker has stopped by then once the stick is let go */
static int fast_forward_frames(void)
{
    extern volatile int colo_fast_forward, colo_fast_forward_tenths, colo_battle_tenths;
    return !colo_det && colo_fast_forward && colo_battle_tenths < colo_fast_forward_tenths;
}
/* the player steers now, or did within STEER_HOLD retraces: fast-forward's steps are capped (above) */
static int fast_forward_steering(void)
{
    extern volatile int colo_pad_steering;   /* pad.cpp */
    static u32 until;
    static int ever;
    const u32 now = colo_retrace_count();
    if (colo_pad_steering) { until = now + STEER_HOLD; ever = 1; }
    return ever && (s32)(until - now) > 0;
}
/* once a frame, before it is drawn */
static void fast_forward_present(void)
{
    if (fast_forward_frames() || frame_rate() > 120) GXPC_PaceNextPresent();
}
/* a frame's time (retraces) under fast-forward: no more than `most`, the rest owed to the next frames (`owed`, one for
 * each clock that is capped) */
static float fast_forward_step(float step, float most, float* owed)
{
    if (!fast_forward_frames() || !fast_forward_steering()) { *owed = 0.0f; return step; }
    if (most < 1.0f) most = 1.0f;
    const float want = step + *owed, give = want > most ? most : want;
    *owed = want - give;
    if (*owed > (float)OWED_MOST) *owed = (float)OWED_MOST;
    return give;
}

#if !COLO_XD
/* once a frame, after GSgfxWaitRetrace (main.c, patches/series/230): the frame's step (GSgfx state +0x54), and the
 * retraces the console waits for a frame (+0x58, when it waits: colo_frame_wait_mode) */
void colo_frame_step_cap(void)
{
    extern void colo_test_hitch(void);
    colo_test_hitch();
    fast_forward_present();
    const gptr gfx = rd32(0x8047AA80);
    const u32 most = console_wait_mode == 1 ? rd32(gfx + 0x58) : 1;
    static float owed, owed_half;
    const u32 step = rd32(gfx + 0x54), capped = (u32)fast_forward_step((float)step, (float)most, &owed);
    if (capped != step) wr32(gfx + 0x54, capped);
    /* 120 fps: what moves takes the frame's step in half retraces (GSgetFrameStepF, host/vi.c), held the same way */
    extern float colo_frame_half_step(void);
    extern void colo_vi_cap_half_step(float step);
    const float half = colo_frame_half_step();
    if (half != 0.0f) {
        const float held = fast_forward_step(half, (float)most, &owed_half);
        if (held != half) colo_vi_cap_half_step(held);
    }
}
#endif

#if COLO_XD
/* XD locks its own frame rate (GSgfxVideoSetLockFrameRate): its floors and battles hold each frame for one more
 * retrace, 30 fps, and its menus for none. The game keeps the rate it asked for; at 60 fps no frame is held, and as
 * in Colosseum the game's clock (the time between two frames) keeps it at the console's speed. */
int colo_xd_lock_hold(int rate)
{
    return frame_rate() >= 60 ? 0 : rate;
}

extern u32 colo_retrace_count(void);
/* each frame as it starts (GSgfxVideoSetupNextFrame): the retrace, and the console's and the port's frame length.
 * 120 fps: this frame's length in retraces, the time colo_xd_frame_time gave the last (0.5 when frames keep up) */
static u32 xd_frame_vsync, xd_last_vsync, xd_console_step = 1, xd_port_step = 1, xd_frame_retrace;
static float xd_frame_len = 0.5f, xd_next_len = 0.5f;
void colo_xd_frame_start(u32 vsync, s32 rate, u8 active)
{
    xd_frame_retrace = colo_retrace_count();
    xd_last_vsync = xd_frame_vsync;
    xd_frame_vsync = vsync;
    xd_console_step = active == 1 && rate > 0 ? (u32)rate + 1 : 1;
    xd_port_step = active == 1 && rate > 0 ? (u32)colo_xd_lock_hold(rate) + 1 : 1;
    xd_frame_len = xd_next_len > 0.0f ? xd_next_len : 0.5f;
    fast_forward_present();
    extern void colo_vi_xd_frame(void);
    colo_vi_xd_frame();   /* (vi.c: the frame's step for host code and the test aids) */
}

/* while frames start (not while drawing stops: a pause, a load), so what waits on the console's frames goes on */
static int xd_frames_starting(void)
{
    return colo_retrace_count() - xd_frame_retrace <= xd_console_step;
}

/* how many of the port's frames make one of the console's: 2 at 60 fps in a scene the console runs at 30, else 1. At
 * 120 fps a frame is half a retrace when frames keep up, so 4 in a scene at 30 and 2 at 60: the console's frame over
 * this one's length */
u32 colo_xd_console_frames(void)
{
    if (frame_rate() >= 120) {
        if (!xd_frames_starting()) return 1;
        const u32 n = (u32)((float)xd_console_step / xd_frame_len + 0.5f);
        return n ? n : 1;
    }
    return xd_console_step > xd_port_step && xd_frames_starting() ? xd_console_step / xd_port_step : 1;
}

/* A frame's time as the game measures it (OSGetTime between two finished frames, in retraces), rounded to whole
 * retraces on the real clock; what rounding leaves goes to the next frame, so the time adds up. The PC finishes its
 * frames up to a fifth of a retrace early or late, and the game adds frame times up and cuts them to whole retraces
 * (how long a battle message stays up, an HP bar's step), so at 60 fps a frame of 0.98 counted nothing and battles
 * ran slower than at 30. A deterministic run's frames already take whole retraces.
 * A frame that took at least half a retrace counts as one at least, and what is carried stays within half a
 * retrace: frames measure a little short of a retrace (0.98-0.99 at 60 fps), so the carry fell by that much each
 * frame and about once a second gave a frame of 0, which the console never has. On such a frame the hero's speed
 * (moveLeaderPosition: distance / frame time) was 0, so for one frame it stood (peopleUpdateAnimation) and its run
 * started over: it stuttered as it walked. */
float colo_xd_frame_time(float retraces)
{
    if (colo_det) return retraces;
    /* 120 fps: in half retraces, as the frames are: half retraces add up exactly, so the game's sums cut to whole
     * retraces still come out whole (two frames of 0.5 are one retrace); with no limit, in eighths. At 30 and 60 fps
     * whole retraces, as before */
    extern int colo_vi_ticks(void);
    const float q = 1.0f / (float)colo_vi_ticks();
    float want = retraces + xd_carry;
    float whole = q * (float)(s32)(want / q + 0.5f);
    if (whole < q && retraces >= 0.5f * q) whole = q;
    if (whole < 0.0f) whole = 0.0f;
    xd_carry = want - whole;
    if (xd_carry < -0.5f * q) xd_carry = -0.5f * q;
    if (xd_carry > 0.5f * q) xd_carry = 0.5f * q;
    static float owed;
    const float t = fast_forward_step(whole, (float)xd_console_step, &owed);   /* no more than one of the console's frames (above) */
    xd_next_len = t;
    return t;
}

/* 120 fps: timeGetLastFrameTime's whole retraces: the retraces this frame began past since the last began (XD's own
 * count, vsyncCount, which the retrace itself steps), 0, 1, 0, 1 when frames keep up. What the game counts in whole
 * retraces (menus' key repeat, text, timers) keeps its time, and a new press, which the pads take on the retrace, comes
 * on a frame that counts one: a sum of the frames' times reached its whole retraces out of step with that, so a press
 * could come on a frame of 0, and the menu's cursor, stepped by it, missed it (the Continue's YES). Called once a
 * frame with the frame's time (GSgfxVideoGetLastRenderTime: 0 while drawing is paused) */
void colo_xd_frame_whole(float t)
{
    if (frame_rate() < 120) return;
    xd_whole = t > 0.0f ? xd_frame_vsync - xd_last_vsync : 0;
    if (xd_whole > 60) xd_whole = 60;   /* (a load: as the game's own frame time after one, no more) */
}
u32 colo_xd_whole_frame_time(void) { return xd_whole; }

/* XD's time for a frame in a scene that doesn't lock its rate (a menu, GSgfxVideoGetLastRenderTime): the console's
 * frames (rate + 1 retraces each) counted once a frame, which at 120 fps would run twice as fast; there each frame is
 * its share of one (its length, half a retrace when frames keep up, a whole one at most) */
float colo_xd_unlocked_time(s32 rate)
{
    const float whole = (float)(u32)(rate + 1);
    if (frame_rate() < 120) return whole;
    return whole * (xd_frame_len < 1.0f ? xd_frame_len : 1.0f);
}

/* the part of one of the console's frames each of the port's is: for what changes by a fixed amount every frame */
float colo_xd_frame_part(void)
{
    return 1.0f / (float)colo_xd_console_frames();
}
#endif

/* Whether the console would have run this frame. It runs most scenes every second retrace, and the
 * port every retrace: what the game does once a frame, with no regard to the frame's length, happens
 * twice as often unless it is held to these frames. In GSgfx's state, the retrace the frame began on
 * and how many have passed since the last one (GSgfxWaitRetrace), and how many the console waits. */
u32 colo_console_frame(void)
{
#if COLO_XD
    /* XD: the console holds each frame for its lock's retraces (colo_xd_frame_start). At 120 fps a frame that began
     * between retraces (the same retrace as the last) is never one the console would have run */
    const u32 step = xd_console_step;
    if (frame_rate() >= 120)
        return (step < 2 ? xd_frame_vsync != xd_last_vsync : xd_frame_vsync / step != xd_last_vsync / step) || !xd_frames_starting();
    return step < 2 || xd_frame_vsync / step != xd_last_vsync / step || !xd_frames_starting();
#else
    const gptr gfx = rd32(0x8047AA80);
    const u32 step = console_wait_mode == 1 ? rd32(gfx + 0x58) : 1;
    const u32 now = rd32(gfx + 0x50);
    return step < 2 || now / step != (now - rd32(gfx + 0x54)) / step;
#endif
}

/* All the game's random numbers come from one generator, so a picture that rolls for every frame
 * drawn moves on the rolls of everything else, a battle's among them. On a frame the console would
 * not have run, these effects roll from a generator of their own: they still change every frame,
 * and the game's moves on as it does on the console. */
static u32 effect_seed = 1;
static void swap_seed(void)
{
    const gptr seed = rd32(GAME_RAND_SEED_PTR);
    const u32 game = rd32(seed);
    wr32(seed, effect_seed);
    effect_seed = game;
}
u32 colo_effect_rolls_begin(void)
{
    const u32 own = !colo_console_frame();
    if (own) swap_seed();
    return own;
}
void colo_effect_rolls_end(u32 own)
{
    if (own) swap_seed();
}

/* CodeWarrior's runtime conversion of a float to an unsigned word (the game's calls pass a
 * float): negative values and NaN give 0, values past the range the largest word */
u32 __cvt_fp2unsigned(float f)
{
    if (!(f > 0.0f)) return 0;
    if (f >= 4294967296.0f) return 0xFFFFFFFFu;
    return (u32)f;
}
