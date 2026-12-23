/* Port: force-included into every game unit. CodeWarrior's PowerPC intrinsics in C,
 * and the runtime hooks the prep step (tools/prep.py) inserts. */
#ifndef COLO_COMPAT_H
#define COLO_COMPAT_H

void colo_asm_missing(const char* name);

static inline unsigned int __cntlzw(unsigned int x) { return x ? __builtin_clz(x) : 32; }
static inline unsigned int colo_rotl32(unsigned int x, unsigned int n) { n &= 31; return n ? (x << n) | (x >> (32 - n)) : x; }
static inline unsigned int colo_ppcmask(unsigned int mb, unsigned int me)
{
    unsigned int a = 0xFFFFFFFFu >> mb, b = me >= 31 ? 0 : 0xFFFFFFFFu >> (me + 1);
    return mb <= me ? a & ~b : a | ~b;
}
#define __rlwinm(x, sh, mb, me) (colo_rotl32((x), (sh)) & colo_ppcmask((mb), (me)))
#define __rlwimi(a, s, sh, mb, me) (((a) & ~colo_ppcmask((mb), (me))) | (colo_rotl32((s), (sh)) & colo_ppcmask((mb), (me))))
static inline double __fabs(double x) { return __builtin_fabs(x); }
static inline float __fabsf(float x) { return __builtin_fabsf(x); }
static inline double __fnabs(double x) { return -__builtin_fabs(x); }
static inline double __frsqrte(double x) { return 1.0 / __builtin_sqrt(x); }
static inline float __fres(float x) { return 1.0f / x; }
static inline double __fmadd(double a, double c, double b) { return a * c + b; }
static inline float __fmadds(float a, float c, float b) { return a * c + b; }
static inline double __fmsub(double a, double c, double b) { return a * c - b; }
static inline float __fmsubs(float a, float c, float b) { return a * c - b; }
static inline double __fnmadd(double a, double c, double b) { return -(a * c + b); }
static inline float __fnmadds(float a, float c, float b) { return -(a * c + b); }
static inline double __fnmsub(double a, double c, double b) { return -(a * c - b); }
static inline float __fnmsubs(float a, float c, float b) { return -(a * c - b); }
static inline double __fsel(double a, double b, double c) { return a >= 0 ? b : c; }
static inline int __abs(int x) { return x < 0 ? -x : x; }
#define __sync() ((void)0)
#define __isync() ((void)0)
#define __eieio() ((void)0)
#define __dcbf(p, o) ((void)0)
#define __dcbst(p, o) ((void)0)
#define __dcbi(p, o) ((void)0)
#define __dcbt(p, o) ((void)0)
#define __dcbz(p, o) __builtin_memset((void*)(((unsigned int)(p) + (unsigned int)(o)) & ~31u), 0, 32)
#define __memcpy __builtin_memcpy
/* Byte-reversed loads: game memory is big-endian, so these read it in host order. */
unsigned int colo_lwbrx(const void* p, int off);
unsigned short colo_lhbrx(const void* p, int off);
void colo_stwbrx(unsigned int v, void* p, int off);
void colo_sthbrx(unsigned short v, void* p, int off);
#define __lwbrx(p, o) colo_lwbrx((p), (o))
#define __lhbrx(p, o) colo_lhbrx((p), (o))
#define __stwbrx(v, p, o) colo_stwbrx((v), (p), (o))
#define __sthbrx(v, p, o) colo_sthbrx((v), (p), (o))
#define __builtin_va_info(x) colo_va_info_unported()
/* CodeWarrior keywords and pragmas the host compiler does not know. */
#define __declspec(x)
#define __attribute_used__
#define _var_arg_typeof(t) 0
#define at_address(x)
#endif

/* host/os.c: a busy-wait turn (tools/manual_fixes.py puts it in empty loop bodies) */
#ifdef __cplusplus
extern "C" void colo_spin(void);
#else
void colo_spin(void);
#endif

/* 120 fps (gs_gfx_range_800D2B90.c): the frame step for motion, and for per-frame logic with no step */
#ifdef __cplusplus
extern "C" {
#endif
float GSgetFrameStepF(void);
float colo_frame_share(void);
int colo_whole_frame(void);
float colo_frame_half_step(void);   /* host/vi.c: the frame's step in retraces at 120 fps (0.5 on time), 0 below */
int colo_vi_is_half_tick(void);
float colo_partner_step(float step, float length);
float colo_leader_pose(float amount);   /* host/vi.c: the step a partner's speed counts by */
void colo_people_step_hold(float step);              /* host/vi.c: people move by this step until it is 0 again */
float colo_people_step(float step);
#define colo_vi_half_tick colo_vi_is_half_tick()
#ifdef __cplusplus
}
#endif
