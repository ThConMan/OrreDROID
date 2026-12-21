/* XD: the GPU's command FIFOs, as Pokémon XD's GS engine drives them.
 *
 * XD records each layer's commands into FIFO buffers in game memory (GXSetCPUFifo on a layer's FIFO) and has the GPU
 * run them later, a block at a time: GSgfxGPUProcessBlock points a FIFO at the block, sets a breakpoint at its end and
 * makes it the GP FIFO; the breakpoint's interrupt starts the next block, and the last copies the frame out. Colosseum
 * draws straight to the GPU, which is all sms_gx did.
 *
 * Here: while the CPU FIFO is not the one the GPU reads (buffered), sms_gx records what the game writes, raw writes
 * through the pipe and API calls alike, into the FIFO's memory at its write pointer (GXPC_FifoRecord). Setting a GP
 * FIFO runs what lies between its read pointer and the breakpoint (or its write pointer) at once (GXPC_FifoRun), and
 * the breakpoint's callback comes as an interrupt. When the CPU and GP FIFOs are the same, writes go to the GPU
 * directly, as before.
 *
 * The FIFO objects are the game's (it reads their fields itself), so they are kept big-endian, in the SDK's layout:
 * base +0, top +4, size +8, high/low watermarks +C/+10, read +14, write +18, count +1C, CPU/GP bound +20/+21.
 * tools/link.py renames the game's calls of these functions to the colo_ ones. */
#include "../colo.h"
#include <stdlib.h>
#include <stdio.h>

extern void* GXInit(void* base, u32 size);   /* sms_gx: the renderer */
extern void GXPC_FifoRecord(void* dest, void* base, unsigned int size);
extern void* GXPC_FifoRecordPtr(void);
extern unsigned int GXPC_FifoTakeWraps(void);
extern void GXPC_FifoRecordEnd(void);
extern unsigned int GXPC_FifoRun(const void* data, unsigned int size);

enum { F_BASE = 0x0, F_TOP = 0x4, F_SIZE = 0x8, F_HI = 0xC, F_LO = 0x10, F_RD = 0x14, F_WR = 0x18, F_COUNT = 0x1C, F_CPU = 0x20, F_GP = 0x21 };

static gptr cpu, gp;                 /* the CPU's and the GPU's FIFO */
static gptr bp; static int bp_on;  /* the breakpoint */
static int bp_hit;                  /* the GPU stopped at it */
static gptr bp_cb;                  /* the game's breakpoint callback */
static int dbg = -1;

__attribute__((constructor)) static void fifo_debug(void) { dbg = getenv("COLO_DEBUG_FIFO") != NULL; }
static int buffered(void) { return cpu && cpu != gp; }

/* The write pointer of the FIFO being recorded into, back into its object. Writes reach a FIFO through the
 * write-gather pipe in 32-byte bursts and the SDK's GXFlush pushes the last one out with zeros (NOPs), so the pointer
 * the game sees is on a burst boundary: the stream is padded to one here. The PI's write pointer register
 * (0xCC003014), which XD reads, holds it too, with bit 26 set once the ring has wrapped since the CPU FIFO was set. */
#define PI_FIFO_WRITE 0xCC003014u
static gptr last_w;         /* where the last sync left the write pointer, to see a wrap */
static int wrapped;
static u32 pending_wraps;   /* total ring wraps since CPU FIFO was attached */
static u32 last_flush_wraps;/* wraps observed on the last sync_cpu(), for layerFlushFifo */
extern void GXPC_Write8(u8 v);
extern void colo_print_addr(void* a);
static void* sync_caller;   /* (debugging: who asked for the write pointer) */
static void sync_cpu(void)
{
    if (!cpu) return;
    u8* p = GXPC_FifoRecordPtr();
    if (!p) return;
    if (dbg && GA(p) - 3 >= rd32(cpu + F_BASE) && p[-3] >= 0x80 && p[-3] < 0xC0 && (p[-2] || p[-1])) {
        static int n;
        if (n++ < 10) {
            extern void colo_backtrace(void);
            colo_log("FIFO sync right after a primitive's header %02x %02x %02x:\n", p[-3], p[-2], p[-1]);
            colo_backtrace();
        }
    }
    while (GA(p) & 31) { GXPC_Write8(0); p = GXPC_FifoRecordPtr(); }
    gptr w = GA(p);
    if (w > rd32(cpu + F_TOP) + 4 || w < rd32(cpu + F_BASE)) {
        static int n;
        if (n++ < 20) colo_log("FIFO %08x overflowed: write %08x past its end %08x (base %08x)\n", cpu, w, rd32(cpu + F_TOP) + 4, rd32(cpu + F_BASE));
    }
    /* Count exact ring wraps from pipePut (including full-ring wraps where w >= last_w, which w < last_w misses). */
    u32 new_wraps = GXPC_FifoTakeWraps();
    if (new_wraps == 0 && w < last_w) new_wraps = 1;
    if (new_wraps > 0) { wrapped = 1; pending_wraps += new_wraps; }
    if (pending_wraps > 0) last_flush_wraps = pending_wraps;
    last_w = w;
    wr32(cpu + F_WR, w);
    gptr r = rd32(cpu + F_RD);
    wr32(cpu + F_COUNT, w >= r ? w - r : w + rd32(cpu + F_SIZE) - r);
    wr32(PI_FIFO_WRITE, (w & 0x03FFFFFFu) | (wrapped ? 1u << 26 : 0));
}
/* Called by layer.cpp layerFlushFifo() right after reading bit 26 of PI_FIFO_WRITE so multi-wrap overflows increment
 * f->unkAC by the exact wrap count instead of only 1. */
u32 colo_xd_fifo_last_wraps(void)
{
    u32 w = last_flush_wraps;
    last_flush_wraps = 0;
    return w ? w : 1;
}
static void hexdump(char* out, size_t cap, gptr from, gptr to, gptr mark)
{
    int k = 0;
    for (gptr b = from; b < to && k + 4 < (int)cap; b++) k += snprintf(out + k, cap - k, "%02x%s", rd8(b), b + 1 == mark ? "|" : " ");
    if (k == 0) out[0] = 0;
}
/* (for the log) bytes of a command written straight to the GPU that recording would leave behind */
extern uint8_t* GXPC_PipeBuf;
extern uint32_t GXPC_PipeLen;
static void record(void)
{
    if (buffered() && GXPC_PipeLen) {
        static int n;
        if (n++ < 20) {
            char hex[80]; int k = 0;
            for (uint32_t i = 0; i < GXPC_PipeLen && i < 24; i++) k += snprintf(hex + k, sizeof hex - k, "%02x ", GXPC_PipeBuf[i]);
            colo_log("FIFO %08x: recording starts at %08x with %u bytes of a command still in the direct pipe: %s\n", cpu, rd32(cpu + F_WR), GXPC_PipeLen, hex);
        }
    }
    if (buffered()) {
        last_w = rd32(cpu + F_WR);
        GXPC_FifoRecord(G(last_w), G(rd32(cpu + F_BASE)), rd32(cpu + F_SIZE));
        wr32(PI_FIFO_WRITE, (last_w & 0x03FFFFFFu) | (wrapped ? 1u << 26 : 0));
    } else GXPC_FifoRecordEnd();
}

static void init_obj(gptr f, gptr base, u32 size)
{
    wr32(f + F_BASE, base); wr32(f + F_TOP, base + size - 4); wr32(f + F_SIZE, size);
    wr32(f + F_HI, size - 0x4000); wr32(f + F_LO, (size >> 1) & ~31u);
    wr32(f + F_RD, base); wr32(f + F_WR, base); wr32(f + F_COUNT, 0);
}

gptr colo_GXInit(gptr base, u32 size)
{
    GXInit(G(base), size);               /* the renderer, and its own state */
    static gptr obj;
    if (!obj) obj = colo_low_alloc(0x80);
    memset(G(obj), 0, 0x80);
    init_obj(obj, base, size);
    wr8(obj + F_CPU, 1); wr8(obj + F_GP, 1);
    cpu = gp = obj;
    bp_on = bp_hit = 0;
    record();
    return obj;
}

void colo_GXInitFifoBase(gptr f, gptr base, u32 size) { init_obj(f, base, size); }
void colo_GXInitFifoPtrs(gptr f, gptr rd, gptr wr)
{
    wr32(f + F_RD, rd); wr32(f + F_WR, wr); wr32(f + F_COUNT, wr - rd);
    if (f == cpu) { pending_wraps = 0; (void)GXPC_FifoTakeWraps(); record(); }   /* recording goes on from the new write pointer */
}
void colo_GXInitFifoLimits(gptr f, u32 hi, u32 lo) { wr32(f + F_HI, hi); wr32(f + F_LO, lo); }
void colo_GXGetFifoPtrs(gptr f, gptr rd, gptr wr)
{ sync_caller = __builtin_return_address(0);
    if (f == cpu) sync_cpu();
    if (rd) wr32(rd, rd32(f + F_RD));
    if (wr) wr32(wr, rd32(f + F_WR));
}
gptr colo_GXGetFifoBase(gptr f) { return rd32(f + F_BASE); }
u32 colo_GXGetFifoSize(gptr f) { return rd32(f + F_SIZE); }
void colo_GXGetFifoLimits(gptr f, gptr hi, gptr lo) { if (hi) wr32(hi, rd32(f + F_HI)); if (lo) wr32(lo, rd32(f + F_LO)); }
gptr colo_GXGetCPUFifo(void) { return cpu; }
gptr colo_GXGetGPFifo(void) { return gp; }
void colo_GXSaveCPUFifo(gptr f) { sync_caller = __builtin_return_address(0); if (f == cpu) sync_cpu(); }
void colo_GXSaveGPFifo(gptr f) { (void)f; }
extern void GXPC_FlushDirtyState(void);
void colo_GXFlush(void) { sync_caller = __builtin_return_address(0); GXPC_FlushDirtyState(); sync_cpu(); }

void colo_GXSetCPUFifo(gptr f)
{ sync_caller = __builtin_return_address(0);
    if (dbg) colo_log("CPU fifo %08x -> %08x (GP %08x)\n", cpu, f, gp);
    sync_cpu();
    if (cpu) wr8(cpu + F_CPU, 0);
    cpu = f;
    if (f) wr8(f + F_CPU, 1);
    wrapped = 0;   /* (the PI's wrap bit clears when a FIFO is attached) */
    pending_wraps = 0;
    (void)GXPC_FifoTakeWraps();
    record();
}

static void breakpoint_irq(void* p)
{
    (void)p;
    if (dbg) colo_log("breakpoint interrupt (%s)\n", bp_cb ? colo_fn_name(bp_cb) : "no callback");
    if (bp_cb) colo_call(bp_cb, 0, 0, 0, 0);
    if (dbg) colo_log("breakpoint interrupt done\n");
}

/* the GPU runs its FIFO from the read pointer to the breakpoint, or to the write pointer */
static void run_gp(void)
{
    if (!gp || buffered() == 0) return;
    gptr rd = rd32(gp + F_RD), wr = rd32(gp + F_WR), base = rd32(gp + F_BASE), top = rd32(gp + F_TOP);
    gptr end = bp_on ? bp : wr;
    if (dbg) {
        colo_log("GP fifo %08x: run %08x-%08x%s\n", gp, rd, end, bp_on ? " (breakpoint)" : "");
        if (end > rd) for (gptr a = rd; a + 5 <= end; a++)   /* the draw-sync tokens it holds */
            if (rd8(a) == 0x61 && rd8(a + 1) == 0x48) {
                char hex[200]; int k = 0;
                for (gptr b = (a >= rd + 24 ? a - 24 : rd); b < a + 12 && b < end; b++) k += snprintf(hex + k, sizeof hex - k, "%02x%s", rd8(b), b + 1 == a ? "|" : " ");
                colo_log("  token %u at %08x: %s\n", rd16(a + 3), a, hex);
            }
    }
    { extern void (*colo_xd_gp_hook)(gptr fifo, gptr from, gptr to, int after);   /* host/xd/coop.c: split screen */
      if (colo_xd_gp_hook) colo_xd_gp_hook(gp, rd, end, 0); }
    static gptr prev_end; static u32 prev_left;   /* (for the log) where the stretch before ended, and what it left */
    if (end >= rd) {
        u32 used = GXPC_FifoRun(G(rd), end - rd);
        if (used < end - rd) {
            static int n;
            if (n++ < 40) {
                char hex[200], before[40];
                hexdump(hex, sizeof hex, rd + used >= rd + 24 ? rd + used - 24 : rd, end < rd + used + 24 ? end : rd + used + 24, rd + used);
                hexdump(before, sizeof before, rd >= 0x80000008u ? rd - 8 : rd, rd, 0);
                colo_log("GP fifo %08x: stretch %08x-%08x ends inside a command at %08x: %s\n", gp, rd, end, rd + used, hex);
                colo_log("  before it: %s; the stretch before ended at %08x, %u bytes of it unparsed\n", before, prev_end, prev_left);
                u8 op = rd8(rd + used);
                if (op >= 0x80 && op < 0xC0) {
                    extern unsigned GXPC_DebugVtxState(unsigned, unsigned*, unsigned*, unsigned*, unsigned*, unsigned*);
                    unsigned lo, hi, a, b, c, sz = GXPC_DebugVtxState(op & 7, &lo, &hi, &a, &b, &c);
                    colo_log("  vertex: vcd %05x %04x vat %08x %08x %08x: %u bytes each\n", lo, hi, a, b, c, sz);
                    /* the CP writes of this format's attributes and of the descriptor earlier in the stretch */
                    for (gptr q = rd; q + 6 <= rd + used; q++)
                        if (rd8(q) == 0x08 && ((rd8(q + 1) & 0xF0) == 0x50 || (rd8(q + 1) & 0x0F) == (op & 7)) && (rd8(q + 1) >= 0x50 && rd8(q + 1) < 0xA0))
                            colo_log("  CP %02x = %08x at %08x\n", rd8(q + 1), rd32(q + 2), q);
                }
            }
        }
        prev_left = end - rd - used;
    }
    else {   /* the stretch wraps at the end of the buffer: one run of both pieces, as a command may straddle the wrap */
        u32 a = top + 4 - rd, b = end - base;
        static u8* buf; static u32 cap;
        if (a + b > cap) { cap = (a + b) * 2; buf = realloc(buf, cap); if (!buf) colo_fatal("out of memory joining a FIFO block"); }
        memcpy(buf, G(rd), a); memcpy(buf + a, G(base), b);
        u32 used = GXPC_FifoRun(buf, a + b);
        if (used < a + b) {
            static int n;
            if (n++ < 40) colo_log("GP fifo %08x: wrapped stretch %08x-%08x (%u+%u bytes) ends inside a command at +%u\n", gp, rd, end, a, b, used);
        }
        prev_left = a + b - used;
    }
    prev_end = end;
    { extern void (*colo_xd_gp_hook)(gptr fifo, gptr from, gptr to, int after);
      if (colo_xd_gp_hook) colo_xd_gp_hook(gp, rd, end, 1); }
    wr32(gp + F_RD, end);
    if (bp_on && end == bp) {
        bp_hit = 1;
        colo_defer(breakpoint_irq, NULL);
    }
}

void colo_GXSetGPFifo(gptr f)
{
    sync_caller = __builtin_return_address(0);
    if (dbg) colo_log("GP fifo %08x -> %08x (CPU %08x)\n", gp, f, cpu);
    /* The CPU's writes go on where they are: this comes from the breakpoint's interrupt too, which may land while the
     * game is in the middle of a primitive. Recording only changes when the CPU and GP FIFOs become, or stop being,
     * the same one. */
    int was = buffered();
    if (gp) wr8(gp + F_GP, 0);
    gp = f;
    if (f) wr8(f + F_GP, 1);
    bp_hit = 0;
    if (was != buffered()) { if (was) sync_cpu(); record(); }
    run_gp();
}

void colo_GXEnableBreakPt(gptr p) { bp = p; bp_on = 1; bp_hit = 0; }
void colo_GXDisableBreakPt(void) { bp_on = 0; bp_hit = 0; }
gptr colo_GXSetBreakPtCallback(gptr cb) { gptr old = bp_cb; bp_cb = cb; return old; }

void colo_GXGetGPStatus(gptr overhi, gptr underlow, gptr readIdle, gptr cmdIdle, gptr brkpt)
{
    if (overhi) wr8(overhi, 0);
    if (underlow) wr8(underlow, 1);
    if (readIdle) wr8(readIdle, 1);
    if (cmdIdle) wr8(cmdIdle, 1);
    if (brkpt) wr8(brkpt, (u8)bp_hit);
}
void colo_GXGetFifoStatus(gptr f, gptr overhi, gptr underflow, gptr count, gptr cpuWrite, gptr gpRead, gptr wrap)
{ sync_caller = __builtin_return_address(0);
    if (f == cpu) sync_cpu();
    if (overhi) wr8(overhi, 0);
    if (underflow) wr8(underflow, 1);
    if (count) wr32(count, rd32(f + F_COUNT));
    if (cpuWrite) wr8(cpuWrite, (u8)(f == cpu));
    if (gpRead) wr8(gpRead, (u8)(f == gp));
    if (wrap) wr8(wrap, 0);
}
void colo_GXAbortFrame(void) { bp_on = bp_hit = 0; }

/* GXSetDrawSync, for the log (COLO_DEBUG_FIFO): which FIFO a token goes into, and where */
extern void GXSetDrawSync(u16 token);
void colo_GXSetDrawSync(u16 token)
{
    if (dbg) { u8* p = GXPC_FifoRecordPtr(); colo_log("token %u into %s %08x at %08x\n", token, buffered() ? "FIFO" : "the GPU", cpu, p ? GA(p) : 0); }
    GXSetDrawSync(token);
}

extern u16 GXReadDrawSync(void);
u16 colo_GXReadDrawSync(void)
{
    u16 t = GXReadDrawSync();
    if (dbg) { static u16 last; static u32 n; if (t != last || (++n & 0xFFFFF) == 0) colo_log("GXReadDrawSync = %u%s\n", t, t == last ? " (still)" : ""); last = t; }
    return t;
}

/* The size of a layer's FIFO (layer.cpp CreateFifo and layerConfig.cpp Add, series-xd/200): Battle Revolution and 3DS
 * models (Pokemon packs, later generations) have far more joints and skinned envelopes than XD's own Pokemon — a single
 * 3DS model can write 130-225 KiB of opaque or translucent commands per frame. In battle, WazaSequence::Start also moves
 * entering/attacking Pokemon onto layer 4 ("secondary", retail opaque FIFO only 0x20000 = 128 KiB), and modelShadowRender
 * draws all battle models into "model shadow" (dynamic id >= 8, retail 0x40000 = 256 KiB). Enlarging the model-drawing
 * layers prevents FIFO overflows across battle, shadow, menu and hologram passes while keeping ~5 MiB of floor heap free. */
u32 colo_xd_layer_fifo_size(s32 id, s32 pass, u32 size)
{
    if (id == 2 && pass == 0 && size >= 0x80000) return 0x180000;
    if (id == 2 && size >= 0x50000) return 0xC0000;
    if (id == 4 && pass == 0 && size >= 0x20000) return 0x100000;
    if (id == 4 && pass == 0 && size >= 0x10000) return 0x40000;
    if (id == 4 && pass == 1 && size >= 0x80000) return 0x100000;
    if (id >= 8 && pass == 1 && size == 0x40000) return 0x100000;   /* "model shadow" / "menu extra" */
    if (id >= 8 && pass == 0 && size == 0x20000) return 0x80000;    /* "menu extra" */
    if (id >= 8 && pass == 0 && size == 0xE000)  return 0x80000;    /* "model z layer" */
    if (id >= 8 && pass == 1 && size == 0x2000)  return 0x40000;    /* "model z layer" */
    return size;
}

/* render.cpp's waits (series-xd/290) gave up on a frame: the GPU here is always idle, so a wait the frame's breakpoint
 * interrupt never ends (a lost write to GSgfxState) would spin for good. What the GPU had done, for the log. */
void colo_xd_frame_wait_abort(u32 xfb, s32 phase, s32 waited)
{
    colo_log("gfx: dropped a frame its GPU work never finished, after %d retraces (xfb %08x, phase %d; GP FIFO %08x, "
             "breakpoint %08x %s%s)\n", (int)waited, (unsigned)xfb, (int)phase, (unsigned)gp, (unsigned)bp,
             bp_on ? "on" : "off", bp_hit ? ", reached" : "");
}
