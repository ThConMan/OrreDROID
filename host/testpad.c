/* Test aids both games share: scripted pad input. COLO_INPUT is a comma list of entries, buttons as GC pad
 * bits in hex (1000=Start 0100=A 0008=Up 0004=Down 0002=Right 0001=Left; the C-stick 10000 up, 20000 down,
 * 40000 left, 80000 right):
 *   READ:BUTTONS[:X:Y]   press at pad read READ
 *   FROM-TO:BUTTONS[:X:Y] hold from read FROM to read TO (X, Y: main stick, -128..127)
 *   wID:DELAY:BUTTONS[:X:Y] press DELAY reads after menu window ID (hex) opens, each time it opens
 *   wID#N:DELAY:BUTTONS  the same, only the Nth time it opens (from 1)
 *   w*:DELAY:BUTTONS     after any window opens (put it last: the first entry that matches wins)
 * 4000 holds the GBA control (pad.cpp: a tap switches to a GBA and back, a second's hold powers it).
 * Each press is held for COLO_INPUT_HOLD reads (default 6). COLO_INPUT_FILE names a file of more entries. */
#include "colo.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* COLO_STATE_HASH=N,N,...: log a hash of the game's memory at those retraces (tools/regress);
 * COLO_EXIT_AT=N: end the run at that retrace, cleanly */
static u32 hash_at[256], hash_n, hash_i;
static void state_hash(u32 at)
{
    /* MEM1, as words: FNV-1a over them, in four lanes so a hash is quick. Game memory holds addresses of
     * the executable (function pointers, stale return addresses), in both byte orders: they move
     * whenever code changes size, which says nothing about what the game does, so they don't count */
    const u32* m = G(0x80000000u);
    u64 h[4] = {0xcbf29ce484222325ull, 0x84222325cbf29ce4ull, 0x9ce484222325cbf2ull, 0x2325cbf29ce48422ull};
    for (u32 i = 0; i < (24u << 20) / 4; i += 4)
        for (int k = 0; k < 4; k++) {
            u32 w = m[i + k], b = __builtin_bswap32(w);
            if ((w >> 24) == 0x20 || (b >> 24) == 0x20) w = 0;
            h[k] = (h[k] ^ w) * 0x100000001b3ull;
        }
    colo_log("state @%u %016llx%016llx\n", at, (unsigned long long)(h[0] ^ h[1] * 3), (unsigned long long)(h[2] ^ h[3] * 5));
    const char* dump = getenv("COLO_STATE_DUMP");   /* a folder: what differs when two runs do */
    if (dump) {
        char path[1024]; snprintf(path, sizeof path, "%s/mem1-%u.bin", dump, at);
        FILE* f = fopen(path, "wb");
        if (f) { fwrite(m, 1, 24u << 20, f); fclose(f); }
    }
}
void colo_test_retrace(u32 n)
{
    static int init; static u32 exit_at;
    if (!init) {
        init = 1;
        for (const char* s = getenv("COLO_STATE_HASH"); s && *s && hash_n < 256;) {
            hash_at[hash_n++] = (u32)strtoul(s, NULL, 0);
            s = strchr(s, ','); if (s) s++;
        }
        if (getenv("COLO_EXIT_AT")) exit_at = (u32)atol(getenv("COLO_EXIT_AT"));
    }
    { extern void colo_online_retrace(u32 n); colo_online_retrace(n); }   /* online.c, or host/xd/online.c */
    { extern int colo_netcoop_on(void); colo_netcoop_on(); }   /* online co-op (host/netcoop.c): a host listens from the start */
    { extern void colo_netcoop_retrace(u32 n); colo_netcoop_retrace(n); }   /* and its player stays shown while busy */
    while (hash_i < hash_n && n >= hash_at[hash_i]) { if (n == hash_at[hash_i]) state_hash(n); hash_i++; }
    if (exit_at && n >= exit_at) {
#if COLO_XD
        if (getenv("COLO_DEBUG_THREADS")) { extern void colo_xd_dump_threads(void); colo_xd_dump_threads(); }
#endif
        colo_log("exit at retrace %u\n", n); fflush(NULL); _exit(0);
    }
}

u32 colo_test_reads;   /* pad reads so far */
#define reads colo_test_reads
static u32 win_id = 0xFFFFFFFFu, win_read;   /* the last window opened, and when */
static u16 win_opens[1024], win_nth;         /* how often each window has opened; the last one's count */
/* a menu window opened (each game's test.c sees the game open one) */
void colo_test_window_opened(u32 id) { win_id = id; win_read = reads; win_nth = ++win_opens[id & 1023]; }
static int hold_reads(void) { static int h = -1; if (h < 0) h = getenv("COLO_INPUT_HOLD") ? atoi(getenv("COLO_INPUT_HOLD")) : 6; return h; }
/* the script, parsed once (a long one parsed on every read slowed the game to a crawl) */
typedef struct { u8 kind; u32 from, to, win; u16 buttons, nth; s8 x, y; u8 cstick; } Entry;   /* kind: 0 range, 1 window */
static Entry* entries; static u32 nentries;
static void parse_script(const char* script)
{
    u32 cap = nentries + 1;
    for (const char* p = script; *p; p++) if (*p == ',') cap++;
    Entry* grown = realloc(entries, cap * sizeof *entries);
    if (!grown) return;
    entries = grown; memset(entries + nentries, 0, (cap - nentries) * sizeof *entries);
    for (const char* p = script; *p;) {
        unsigned f = 0, b = 0, w = 0, d = 0; int sx = 0, sy = 0;
        unsigned f2 = 0;
        Entry* e = &entries[nentries];
        int ok = 1;
        if (*p == 'w') {
            unsigned nth = 0;
            if (p[1] == '*' && sscanf(p, "w*:%u:%x", &d, &b) == 2) { e->kind = 1; e->win = 0xFFFFFFFFu; e->from = d; e->to = d + (unsigned)hold_reads(); }
            else if (sscanf(p, "w%x#%u:%u:%x:%d:%d", &w, &nth, &d, &b, &sx, &sy) >= 4 || (nth = 0, sx = sy = 0, sscanf(p, "w%x:%u:%x:%d:%d", &w, &d, &b, &sx, &sy) >= 3)) {
                e->kind = 1; e->win = w; e->from = d; e->to = d + (unsigned)hold_reads(); e->nth = (u16)nth;
            }
            else ok = 0;
        } else if (sscanf(p, "%u-%u:%x:%d:%d", &f, &f2, &b, &sx, &sy) == 5 || (sx = sy = 0, sscanf(p, "%u-%u:%x", &f, &f2, &b) == 3)) {
            e->from = f; e->to = f2;
        } else if (sscanf(p, "%u:%x:%d:%d", &f, &b, &sx, &sy) == 4 || (sx = sy = 0, sscanf(p, "%u:%x", &f, &b) == 2)) {
            e->from = f; e->to = f + (unsigned)hold_reads();
        } else ok = 0;
        if (ok) { e->buttons = (u16)b; e->cstick = (u8)(b >> 16); e->x = (s8)sx; e->y = (s8)sy; nentries++; }
        const char* c = strchr(p, ','); if (!c) break; p = c + 1;
    }
}
s8 colo_test_cx, colo_test_cy;   /* the C-stick, for pad.cpp: buttons 10000 C up, 20000 C down, 40000 C left, 80000 C right */
static void cstick(u8 c) { colo_test_cx = (c & 8) ? 100 : (c & 4) ? -100 : 0; colo_test_cy = (c & 1) ? 100 : (c & 2) ? -100 : 0; }
/* a game's step mode (host/xd/story.c, COLO_STEP): sees each read before the script does, may stop there for
 * commands (which add entries), and may give the read's input itself when no entry does (what it gives, it logs
 * as entries, so the session replays as a plain COLO_INPUT) */
void (*colo_test_step_before)(void);
int (*colo_test_step_input)(u16* buttons, s8* x, s8* y);
void colo_test_add_input(const char* script) { parse_script(script); }
u32 colo_test_window(u32* opened_at) { if (opened_at) *opened_at = win_read; return win_id; }
static int script_pad(u16* buttons, s8* x, s8* y)
{
    for (u32 i = 0; i < nentries; i++) {
        const Entry* e = &entries[i];
        if (e->kind == 1) {
            if ((e->win == win_id || e->win == 0xFFFFFFFFu) && (!e->nth || e->nth == win_nth) && reads >= win_read + e->from && reads < win_read + e->to) { *buttons = e->buttons; *x = e->x; *y = e->y; cstick(e->cstick); return 1; }
        } else if (reads >= e->from && reads < e->to) { *buttons = e->buttons; *x = e->x; *y = e->y; cstick(e->cstick); return 1; }
    }
    return 0;
}
int colo_test_pad(u16* buttons, s8* x, s8* y)
{
    static int init;
    if (!init) {
        const char* s = getenv("COLO_INPUT"); if (s) parse_script(s);
        /* COLO_INPUT_FILE: entries from a file too (one or more a line, comma or newline between: a long route) */
        FILE* f = getenv("COLO_INPUT_FILE") ? fopen(getenv("COLO_INPUT_FILE"), "rb") : NULL;
        if (f) {
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            char* b = n > 0 ? malloc((size_t)n + 1) : NULL;
            if (b && fread(b, 1, (size_t)n, f) == (size_t)n) {
                b[n] = 0;
                for (char* c = b; *c; c++) if (*c == '\n' || *c == '\r') *c = ',';
                parse_script(b);
            }
            free(b); fclose(f);
        }
        init = 1;
    }
    reads++;
    *buttons = 0; *x = 0; *y = 0; colo_test_cx = colo_test_cy = 0;
    if (colo_test_step_before) colo_test_step_before();
    if (script_pad(buttons, x, y)) return 1;
    return colo_test_step_input ? colo_test_step_input(buttons, x, y) : 0;
}
u32 colo_pad_reads(void) { return reads; }

/* COLO_INPUT2: the second controller's script, READ:BUTTONS[:X:Y] and FROM-TO:BUTTONS[:X:Y] entries at the first
 * controller's reads (pad.cpp: the controller counts as plugged in), for split-screen co-op's tests */
int colo_test_pad2(u16* buttons, s8* x, s8* y)
{
    static Entry* list; static u32 n; static int init;
    if (!init) {
        init = 1;
        const char* s = getenv("COLO_INPUT2");
        if (s) {
            Entry* const kept = entries; const u32 nkept = nentries;
            entries = NULL; nentries = 0;
            parse_script(s);
            list = entries; n = nentries;
            entries = kept; nentries = nkept;
        }
    }
    *buttons = 0; *x = 0; *y = 0;
    if (!n) return 0;
    for (u32 i = 0; i < n; i++)
        if (list[i].kind == 0 && reads >= list[i].from && reads < list[i].to) { *buttons = list[i].buttons; *x = list[i].x; *y = list[i].y; break; }
    return 1;
}


/* COLO_STOP_AFTER=seconds: raise SIGTRAP (a breakpoint) then (run under gdb to see every thread's stack). */
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
static void* stopper(void* p) { Sleep((DWORD)(uintptr_t)p * 1000); DebugBreak(); return NULL; }
#else
static void* stopper(void* p) { sleep((unsigned)(uintptr_t)p); raise(SIGTRAP); return NULL; }
#endif
__attribute__((constructor)) static void colo_test_init(void)
{
    const char* s = getenv("COLO_STOP_AFTER");
    if (s) { pthread_t t; pthread_create(&t, NULL, stopper, (void*)(uintptr_t)atoi(s)); pthread_detach(t); }
}

/* COLO_TRACE_NATIVES=1: log every native the game's script VM calls. */
#include "colo.h"
void colo_trace_native(u32 fn, u32* args)
{
    static int on = -1; if (on < 0) on = getenv("COLO_TRACE_NATIVES") != NULL;
    if (!on) return;
    extern u32 VIGetRetraceCount(void);
    colo_log("native %s(%x, %x, %x) @%u\n", colo_fn_name(fn), __builtin_bswap32(args[0]), __builtin_bswap32(args[1]), __builtin_bswap32(args[2]), VIGetRetraceCount());
}

