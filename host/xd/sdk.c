/* XD: the SDK and runtime functions XD calls that Colosseum's host does not have (host/sdk.c and the rest are shared):
 * REL modules linked in place, the locked cache's DMA, the GBA library with no GBA, quaternions, the C++ runtime's
 * guards, and what only a debug screen uses. */
#include "../colo.h"
#include <stdlib.h>
#include <strings.h>
#include <math.h>

/* ---------------------------------------------------------------- REL modules
 * XD keeps a few REL modules in its fsys archives (data only: every function the game runs is in the DOL) and links
 * each where it was loaded (GSfsysOSLinkPostFunc). OSLinkFixed does what the SDK's does: section offsets become
 * addresses, the bss gets its buffer, and the relocations against the module itself and against the DOL are applied;
 * the module joins the list at 0x800030C8 (__OSModuleInfoList). */
#define MODULE_LIST 0x800030C8u
static u32 module_section(gptr m, u32 i) { return rd32(rd32(m + 0x10) + i * 8) & ~1u; }
static void relocate(gptr m, gptr rel, gptr against_module)
{
    gptr p = 0;
    for (;; rel += 8) {
        u16 off = rd16(rel); u8 type = rd8(rel + 2), sec = rd8(rel + 3); u32 add = rd32(rel + 4);
        p += off;
        if (type == 203) break;                                       /* R_DOLPHIN_END */
        if (type == 202) { p = module_section(m, sec); continue; }    /* R_DOLPHIN_SECTION */
        if (type == 201 || type == 0) continue;                       /* R_DOLPHIN_NOP, R_PPC_NONE */
        u32 s = against_module ? module_section(against_module, sec) + add : add;
        switch (type) {
        case 1: wr32(p, s); break;                                                      /* ADDR32 */
        case 2: wr32(p, (rd32(p) & 0xFC000003u) | (s & 0x03FFFFFCu)); break;           /* ADDR24 */
        case 3: case 4: wr16(p, (u16)s); break;                                         /* ADDR16, ADDR16_LO */
        case 5: wr16(p, (u16)(s >> 16)); break;                                         /* ADDR16_HI */
        case 6: wr16(p, (u16)((s >> 16) + ((s & 0x8000) ? 1 : 0))); break;              /* ADDR16_HA */
        case 10: wr32(p, (rd32(p) & 0xFC000003u) | ((s - p) & 0x03FFFFFCu)); break;    /* REL24 */
        case 11: wr32(p, (rd32(p) & 0xFFFF0003u) | ((s - p) & 0xFFFCu)); break;        /* REL14 */
        default: { static int n; if (n++ < 20) colo_log("OSLinkFixed: relocation type %u not handled\n", type); }
        }
    }
}
/* the code sections of the modules linked, for host/fn.c: their _prolog/_epilog (which store the addresses of the
 * module's tables into the DOL's variables, and clear them) run in host/ppcint.c's interpreter */
static struct { gptr m, lo, hi; } code[64];
static int ncode;
int colo_xd_module_code(gptr a)
{
    for (int i = 0; i < ncode; i++) if (code[i].m && a >= code[i].lo && a < code[i].hi) return 1;
    return 0;
}
/* A code section joins the table in a slot OSUnlink freed, or a new one. Slots used to be taken only at the end and
 * never given back, so after 64 links in a session (a floor's script module each time a floor loads) a module's code
 * went unrecorded, and its _prolog was a call to an address with no host function: the game stopped after about 64
 * floor changes (player report: leaving a house in Agate Village, "call to retail address 807d497c"). XD has a few
 * modules linked at once. */
static void add_code(gptr m, gptr lo, gptr hi)
{
    int i = 0;
    while (i < ncode && code[i].m) i++;
    if (i == ncode) {
        if (ncode == 64) { static int said; if (!said++) colo_log("OSLinkFixed: 64 modules' code linked at once: module at %08x not recorded\n", m); return; }
        ncode++;
    }
    code[i].m = m; code[i].lo = lo; code[i].hi = hi;
}
int OSLinkFixed(gptr m, gptr bss)
{
    u32 id = rd32(m), nsec = rd32(m + 0xC);
    wr32(m + 0x10, rd32(m + 0x10) + m);                        /* the section table */
    for (u32 i = 0; i < nsec; i++) {
        gptr e = rd32(m + 0x10) + i * 8;
        u32 off = rd32(e), size = rd32(e + 4);
        if (off) {
            wr32(e, off + m);   /* (bit 0, the executable flag, stays: module_section masks it) */
            if ((off & 1) && size) add_code(m, (off & ~1u) + m, (off & ~1u) + m + size);
        }
        else if (size) { wr32(e, bss); memset(G(bss), 0, size); }   /* the bss */
    }
    for (int k = 0; k < 3; k++) {                              /* _prolog, _epilog, _unresolved: offsets in their sections */
        u8 sec = rd8(m + 0x30 + k);
        if (sec) wr32(m + 0x34 + k * 4, rd32(m + 0x34 + k * 4) + module_section(m, sec));
    }
    wr32(m + 0x24, rd32(m + 0x24) + m);                        /* relocations, imports */
    wr32(m + 0x28, rd32(m + 0x28) + m);
    if (rd32(m + 0x14)) wr32(m + 0x14, rd32(m + 0x14) + m);    /* the name */
    gptr imp = rd32(m + 0x28); u32 nimp = rd32(m + 0x2C) / 8;
    for (u32 i = 0; i < nimp; i++) {
        u32 from = rd32(imp + i * 8);
        wr32(imp + i * 8 + 4, rd32(imp + i * 8 + 4) + m);
        if (from == 0) relocate(m, rd32(imp + i * 8 + 4), 0);
        else if (from == id) relocate(m, rd32(imp + i * 8 + 4), m);
        else colo_log("OSLinkFixed: module %u imports from module %u: not linked\n", id, from);
    }
    /* the module list: append */
    gptr tail = rd32(MODULE_LIST + 4);
    wr32(m + 4, 0); wr32(m + 8, tail);
    if (tail) wr32(tail + 4, m); else wr32(MODULE_LIST, m);
    wr32(MODULE_LIST + 4, m);
    static int dbg = -1; if (dbg < 0) dbg = getenv("COLO_DEBUG_REL") != NULL;
    if (dbg) {
        int live = 0;
        for (int i = 0; i < ncode; i++) live += code[i].m != 0;
        colo_log("OSLinkFixed: module %u at %08x, %u sections, prolog %08x (code sections linked: %d)\n", id, m, nsec, rd32(m + 0x34), live);
    }
    return 1;
}
int OSUnlink(gptr m)
{
    for (int i = 0; i < ncode; i++) if (code[i].m == m) code[i].m = 0;
    gptr next = rd32(m + 4), prev = rd32(m + 8);
    if (next) wr32(next + 8, prev); else wr32(MODULE_LIST + 4, prev);
    if (prev) wr32(prev + 4, next); else wr32(MODULE_LIST, next);
    return 1;
}

/* ---------------------------------------------------------------- the locked cache (GSscratch)
 * The scratchpad at 0xE0000000 is plain memory here (host/main.c maps it); its DMA is a copy, done at once. */
u32 LCStoreData(gptr dest, gptr src, u32 n) { memmove(G(dest), G(src), n); return (n + 4095) / 4096; }
u32 LCLoadData(gptr dest, gptr src, u32 n) { memmove(G(dest), G(src), n); return (n + 4095) / 4096; }
u32 LCQueueLength(void) { return 0; }
void LCQueueWait(u32 n) { (void)n; }

/* ---------------------------------------------------------------- quaternions (x, y, z, w), as host/mtx.c */
void C_QUATLerp(gptr p, gptr q, gptr r, f32 t)
{
    for (int i = 0; i < 4; i++) { f32 a = rdf32(p + i * 4), b = rdf32(q + i * 4); wrf32(r + i * 4, a + t * (b - a)); }
}
void PSQUATInverse(gptr src, gptr inv)
{
    f32 x = rdf32(src), y = rdf32(src + 4), z = rdf32(src + 8), w = rdf32(src + 12);
    f32 n = x * x + y * y + z * z + w * w;
    f32 k = n == 0.0f ? 1.0f : 1.0f / n;
    wrf32(inv, -x * k); wrf32(inv + 4, -y * k); wrf32(inv + 8, -z * k); wrf32(inv + 12, w * k);
}
/* the SDK's C_QUATMtx: the rotation of a matrix's upper 3x3 */
void C_QUATMtx(gptr q, gptr m)
{
    f32 a[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) a[i][j] = rdf32(m + (i * 4 + j) * 4);
    f32 tr = a[0][0] + a[1][1] + a[2][2], r[4];
    if (tr > 0.0f) {
        f32 s = sqrtf(tr + 1.0f);
        r[3] = s * 0.5f; s = 0.5f / s;
        r[0] = (a[2][1] - a[1][2]) * s; r[1] = (a[0][2] - a[2][0]) * s; r[2] = (a[1][0] - a[0][1]) * s;
    } else {
        static const int nxt[3] = {1, 2, 0};
        int i = 0;
        if (a[1][1] > a[0][0]) i = 1;
        if (a[2][2] > a[i][i]) i = 2;
        int j = nxt[i], k = nxt[j];
        f32 s = sqrtf((a[i][i] - (a[j][j] + a[k][k])) + 1.0f);
        r[i] = s * 0.5f;
        if (s != 0.0f) s = 0.5f / s;
        r[3] = (a[k][j] - a[j][k]) * s; r[j] = (a[i][j] + a[j][i]) * s; r[k] = (a[i][k] + a[k][i]) * s;
    }
    for (int i = 0; i < 4; i++) wrf32(q + i * 4, r[i]);
}

/* ---------------------------------------------------------------- the rest */
extern s32 fn_800B5BE4(s32 chan, s32 n, u8 attr, gptr cb);   /* host/card.c (Colosseum's name for it) */
s32 CARDSetAttributesAsync(s32 chan, s32 n, u8 attr, gptr cb) { return fn_800B5BE4(chan, n, attr, cb); }
int DVDSeekAsync(gptr fi, s32 off, gptr cb);
int DVDSeekAsyncPrio(gptr fi, s32 off, gptr cb, s32 prio) { (void)prio; return DVDSeekAsync(fi, off, cb); }
void DVDSetAutoFatalMessaging(int on) { (void)on; }
gptr OSSetIdleFunction(gptr fn, gptr param, gptr stack, s32 size) { (void)fn; (void)param; (void)stack; (void)size; return 0; }
/* rumble: the game's four motor commands (GSinput's _inputUpdateMotors), as Colosseum's fn_800AB4FC sends them (pad.cpp) */
extern void PADControlMotor(s32 chan, u32 cmd);
void PADControlAllMotors(gptr commands) { for (s32 ch = 0; ch < 4; ch++) PADControlMotor(ch, rd32(commands + (u32)ch * 4)); }
/* the performance meter of a debug screen */
int PERFInit(u32 a, u32 b, u32 c, gptr d, gptr e, gptr f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return 1; }
void PERFStartFrame(void) {}
void PERFEndFrame(void) {}
void PERFPreDraw(void) {}
void PERFPostDraw(void) {}
void PERFDumpScreen(void) {}
void PERFStartAutoSampling(f32 ms) { (void)ms; }
void PERFStopAutoSampling(void) {}
void PERFSetDrawBWBarKey(int on) { (void)on; }
void PERFSetDrawSyncCallback(gptr cb) { (void)cb; }

/* the C++ runtime: a function's local static is made once (one game thread runs at a time). The game's calls only:
 * tools/link.py renames them in game objects (GAME_OWN), so the executable's own C++ (sms_gx) and every shared
 * library (a Vulkan driver, an overlay) keep the C++ library's, whose guards are host addresses */
int colo_game__cxa_guard_acquire(gptr g) { return rd8(g) == 0; }
void colo_game__cxa_guard_release(gptr g) { wr8(g, 1); }
void colo_game__cxa_guard_abort(gptr g) { (void)g; }
void __cxa_pure_virtual(void) { colo_fatal("pure virtual function called"); }
/* sized operator delete: the game's own operator delete (GSmem) */
/* sized operator delete: the game's own operator delete (GSmem; tools/link.py renames the game's to colo_game_*) */
extern void colo_game_ZdlPv(gptr p); extern void colo_game_ZdaPv(gptr p);
void colo_game_ZdlPvj(gptr p, u32 n) { (void)n; colo_game_ZdlPv(p); }
void colo_game_ZdaPvj(gptr p, u32 n) { (void)n; colo_game_ZdaPv(p); }
/* MSL */
/* MSL's stricmp, as the game calls it (its args are game addresses). Windows' string.h declares its own stricmp, so
 * there the C name differs and the symbol is still stricmp (Windows x64 adds no underscore to C names). */
#ifdef _WIN32
int colo_xd_stricmp(gptr a, gptr b) __asm__("stricmp");
int colo_xd_stricmp(gptr a, gptr b) { return strcasecmp((const char*)G(a), (const char*)G(b)); }
#else
int stricmp(gptr a, gptr b) { return strcasecmp((const char*)G(a), (const char*)G(b)); }
#endif
gptr __copy(gptr dst, gptr src, u32 n) { memmove(G(dst), G(src), n); return dst; }
gptr __va_arg(gptr ap, u32 type) { (void)ap; (void)type; colo_fatal("__va_arg: CodeWarrior's va_list in a host build"); }
/* DVDSeekAsyncPrio: nothing to wait for; the callback comes as a finished read's does (host/dvd.c) */
extern void colo_dvd_post_cb(gptr cb, s32 result, gptr block);
int DVDSeekAsync(gptr fi, s32 off, gptr cb) { (void)off; wr32(fi + 0x38, cb); colo_dvd_post_cb(cb, 0, fi); return 1; }
