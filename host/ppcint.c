/* A small PowerPC interpreter for module code that has no C source in the decomp.
 *
 * The decomp configures 25 of the game's ~165 REL modules. The rest are map modules
 * whose code is only _prolog/_epilog/_unresolved (they publish the module's data
 * tables into main.dol and clear them again). When the game calls code in such a
 * module, colo_fn routes the call here and these few hundred instructions are run
 * straight from the relocated module image. Calls out of it go through colo_fn. */
#include "colo.h"
#include <stdlib.h>
#include <stdio.h>

static __thread gptr target;
void colo_interp_set_target(gptr a) { target = a; }

typedef struct { u32 r[32]; f64 f[32]; u32 lr, ctr, cr, xer; } Cpu;

static int cond_ok(Cpu* c, u32 bo, u32 bi)
{
    int ctr_ok = 1, cond = 1;
    if (!(bo & 4)) { c->ctr--; ctr_ok = (c->ctr != 0) ^ ((bo >> 1) & 1); }
    if (!(bo & 16)) { int bit = (c->cr >> (31 - bi)) & 1; cond = bit == ((bo >> 3) & 1); }
    return ctr_ok && cond;
}
static void setcr(Cpu* c, int fld, s32 a, s32 b, int unsign)
{
    u32 v = unsign ? ((u32)a < (u32)b ? 8 : (u32)a > (u32)b ? 4 : 2) : (a < b ? 8 : a > b ? 4 : 2);
    c->cr = (c->cr & ~(0xFu << (28 - 4 * fld))) | (v << (28 - 4 * fld));
}
static u32 rotl(u32 x, u32 n) { n &= 31; return n ? (x << n) | (x >> (32 - n)) : x; }
static u32 mask(u32 mb, u32 me) { u32 a = 0xFFFFFFFFu >> mb, b = me >= 31 ? 0 : 0xFFFFFFFFu >> (me + 1); return mb <= me ? a & ~b : a | ~b; }

static int dbg_stores = -1;   /* COLO_DEBUG_PPCINT: every word store, to see what a module's _prolog publishes */
static u32 run(gptr pc, u32* args)
{
    if (dbg_stores < 0) dbg_stores = getenv("COLO_DEBUG_PPCINT") != NULL;
    Cpu c = {0};
    static __thread gptr stack;   /* guest memory: below 4 GiB */
    if (!stack) stack = colo_low_alloc(0x10000);
    for (int i = 0; i < 8; i++) c.r[3 + i] = args[i];
    c.r[1] = stack + 0xFF00;
    c.lr = 0xFFFFFFF0u;   /* return sentinel */
    for (int steps = 0; steps < 100000; steps++) {
        if (pc == 0xFFFFFFF0u) return c.r[3];
        u32 in = rd32(pc), op = in >> 26;
        u32 rD = (in >> 21) & 31, rA = (in >> 16) & 31, rB = (in >> 11) & 31;
        s32 simm = (s16)(in & 0xFFFF); u32 uimm = in & 0xFFFF;
        gptr next = pc + 4;
        #define RA0 (rA ? c.r[rA] : 0)
        switch (op) {
        case 7: c.r[rD] = c.r[rA] * simm; break;                                    /* mulli */
        case 8: c.r[rD] = simm - c.r[rA]; break;                                    /* subfic */
        case 10: setcr(&c, rD >> 2, c.r[rA], uimm, 1); break;                       /* cmpli */
        case 11: setcr(&c, rD >> 2, c.r[rA], simm, 0); break;                       /* cmpi */
        case 12: case 13: c.r[rD] = c.r[rA] + simm; if (op == 13) setcr(&c, 0, c.r[rD], 0, 0); break; /* addic(.) */
        case 14: c.r[rD] = RA0 + simm; break;                                       /* addi */
        case 15: c.r[rD] = RA0 + (uimm << 16); break;                               /* addis */
        case 16: { u32 bo = rD, bi = rA; s32 bd = (s16)(in & 0xFFFC);
                   if (in & 1) c.lr = next;
                   if (cond_ok(&c, bo, bi)) next = (in & 2) ? (u32)bd : pc + bd; break; }
        case 18: { s32 li = (s32)(in << 6) >> 6; li &= ~3;
                   gptr t = (in & 2) ? (u32)li : pc + li;
                   if (in & 1) {   /* bl: a call out */
                       colo_fn8 f = (colo_fn8)colo_fn_host(t);
                       c.r[3] = f(c.r[3], c.r[4], c.r[5], c.r[6], c.r[7], c.r[8], c.r[9], c.r[10]);
                   } else next = t;
                   break; }
        case 19: { u32 xo = (in >> 1) & 0x3FF;
                   if (xo == 16) { if (cond_ok(&c, rD, rA)) { gptr t = c.lr & ~3u; if (in & 1) c.lr = next; next = t; } }
                   else if (xo == 528) { if (cond_ok(&c, rD | 4, rA)) {
                       if (in & 1) { colo_fn8 f = (colo_fn8)colo_fn_host(c.ctr); c.r[3] = f(c.r[3], c.r[4], c.r[5], c.r[6], c.r[7], c.r[8], c.r[9], c.r[10]); }
                       else next = c.ctr & ~3u; } }
                   else if (xo == 150 || xo == 0) {}   /* isync, mcrf (unused) */
                   else if (xo == 193 || xo == 449 || xo == 33 || xo == 129 || xo == 257 || xo == 289 || xo == 225 || xo == 417) {}  /* cr logic: ignored (crclr/crset before calls) */
                   else goto bad;
                   break; }
        case 20: { u32 sh = rB, mb = (in >> 6) & 31, me = (in >> 1) & 31, m = mask(mb, me);
                   c.r[rA] = (rotl(c.r[rD], sh) & m) | (c.r[rA] & ~m); if (in & 1) setcr(&c, 0, c.r[rA], 0, 0); break; }  /* rlwimi */
        case 21: { u32 sh = rB, mb = (in >> 6) & 31, me = (in >> 1) & 31;
                   c.r[rA] = rotl(c.r[rD], sh) & mask(mb, me); if (in & 1) setcr(&c, 0, c.r[rA], 0, 0); break; }  /* rlwinm */
        case 24: c.r[rA] = c.r[rD] | uimm; break;                                   /* ori */
        case 25: c.r[rA] = c.r[rD] | (uimm << 16); break;                           /* oris */
        case 26: c.r[rA] = c.r[rD] ^ uimm; break;
        case 27: c.r[rA] = c.r[rD] ^ (uimm << 16); break;
        case 28: c.r[rA] = c.r[rD] & uimm; setcr(&c, 0, c.r[rA], 0, 0); break;      /* andi. */
        case 29: c.r[rA] = c.r[rD] & (uimm << 16); setcr(&c, 0, c.r[rA], 0, 0); break;
        case 31: { u32 xo = (in >> 1) & 0x3FF; u32 a = c.r[rA], b = c.r[rB], *d = &c.r[rD];
                   switch (xo) {
                   case 0: setcr(&c, rD >> 2, a, b, 0); break;
                   case 32: setcr(&c, rD >> 2, a, b, 1); break;
                   case 8: *d = b - a; break;
                   case 40: *d = b - a; break;
                   case 266: *d = a + b; break;
                   case 10: *d = a + b; break;
                   case 104: *d = -a; break;
                   case 235: *d = a * b; break;
                   case 491: *d = b ? (u32)((s32)a / (s32)b) : 0; break;
                   case 459: *d = b ? a / b : 0; break;
                   case 444: c.r[rA] = c.r[rD] | b; break;           /* or / mr */
                   case 28: c.r[rA] = c.r[rD] & b; break;
                   case 60: c.r[rA] = c.r[rD] & ~b; break;
                   case 316: c.r[rA] = c.r[rD] ^ b; break;
                   case 124: c.r[rA] = ~(c.r[rD] | b); break;
                   case 24: c.r[rA] = (b & 32) ? 0 : c.r[rD] << (b & 31); break;
                   case 536: c.r[rA] = (b & 32) ? 0 : c.r[rD] >> (b & 31); break;
                   case 792: c.r[rA] = (u32)((s32)c.r[rD] >> ((b & 32) ? 31 : (b & 31))); break;
                   case 824: c.r[rA] = (u32)((s32)c.r[rD] >> rB); break;   /* srawi */
                   case 922: c.r[rA] = (u32)(s32)(s16)c.r[rD]; break;
                   case 954: c.r[rA] = (u32)(s32)(s8)c.r[rD]; break;
                   case 26: c.r[rA] = __builtin_clz(c.r[rD] | 0) ; if (!c.r[rD]) c.r[rA] = 32; break;
                   case 339: { u32 spr = ((in >> 16) & 31) | (((in >> 11) & 31) << 5); *d = spr == 8 ? c.lr : spr == 9 ? c.ctr : spr == 1 ? c.xer : 0; break; }
                   case 467: { u32 spr = ((in >> 16) & 31) | (((in >> 11) & 31) << 5); if (spr == 8) c.lr = c.r[rD]; else if (spr == 9) c.ctr = c.r[rD]; else if (spr == 1) c.xer = c.r[rD]; break; }
                   case 19: *d = c.cr; break;
                   case 144: c.cr = c.r[rD]; break;
                   case 23: *d = rd32(RA0 + b); break;
                   case 87: *d = rd8(RA0 + b); break;
                   case 279: *d = rd16(RA0 + b); break;
                   case 343: *d = (u32)(s32)(s16)rd16(RA0 + b); break;
                   case 151: wr32(RA0 + b, *d); break;
                   case 215: wr8(RA0 + b, (u8)*d); break;
                   case 407: wr16(RA0 + b, (u16)*d); break;
                   case 598: case 854: case 86: case 1014: case 982: break;   /* sync, eieio, dcbf, dcbz(?), icbi */
                   default: goto bad;
                   }
                   if ((in & 1) && xo != 0 && xo != 32) setcr(&c, 0, (xo == 444 || xo == 28 || xo == 60 || xo == 316 || xo == 24 || xo == 536 || xo == 792 || xo == 824 || xo == 922 || xo == 954) ? c.r[rA] : *d, 0, 0);
                   break; }
        case 32: c.r[rD] = rd32(RA0 + simm); break;
        case 33: c.r[rA] += simm; c.r[rD] = rd32(c.r[rA]); break;
        case 34: c.r[rD] = rd8(RA0 + simm); break;
        case 35: c.r[rA] += simm; c.r[rD] = rd8(c.r[rA]); break;
        case 36: if (dbg_stores) colo_log("ppcint: stw %08x -> [%08x] at %08x\n", c.r[rD], RA0 + simm, pc); wr32(RA0 + simm, c.r[rD]); break;
        case 37: c.r[rA] += simm; wr32(c.r[rA], c.r[rD]); break;
        case 38: wr8(RA0 + simm, (u8)c.r[rD]); break;
        case 39: c.r[rA] += simm; wr8(c.r[rA], (u8)c.r[rD]); break;
        case 40: c.r[rD] = rd16(RA0 + simm); break;
        case 41: c.r[rA] += simm; c.r[rD] = rd16(c.r[rA]); break;
        case 42: c.r[rD] = (u32)(s32)(s16)rd16(RA0 + simm); break;
        case 44: wr16(RA0 + simm, (u16)c.r[rD]); break;
        case 45: c.r[rA] += simm; wr16(c.r[rA], (u16)c.r[rD]); break;
        case 46: for (u32 i = rD, a = RA0 + simm; i < 32; i++, a += 4) c.r[i] = rd32(a); break;   /* lmw */
        case 47: for (u32 i = rD, a = RA0 + simm; i < 32; i++, a += 4) wr32(a, c.r[i]); break;    /* stmw */
        case 48: c.f[rD] = rdf32(RA0 + simm); break;
        case 50: { u64 v = (u64)rd32(RA0 + simm) << 32 | rd32(RA0 + simm + 4); memcpy(&c.f[rD], &v, 8); break; }
        case 52: wrf32(RA0 + simm, (f32)c.f[rD]); break;
        case 54: { u64 v; memcpy(&v, &c.f[rD], 8); wr32(RA0 + simm, (u32)(v >> 32)); wr32(RA0 + simm + 4, (u32)v); break; }
        default: goto bad;
        }
        pc = next;
        continue;
    bad:
        colo_fatal("ppcint: unsupported instruction %08x at %08x", in, pc);
    }
    colo_fatal("ppcint: runaway at %08x", pc);
}

u32 colo_interp_entry(u32 a0, u32 a1, u32 a2, u32 a3, u32 a4, u32 a5, u32 a6, u32 a7)
{
    u32 args[8] = {a0, a1, a2, a3, a4, a5, a6, a7};
    gptr t = target;
    return run(t, args);
}
