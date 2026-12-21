/* Battle Revolution's own fire, gas and sparkles on its models: the player both games share, included by each game's
 * glue (port_src/pbrfx.c for Colosseum, port_src/xd/pbrfx.c for XD), which has what differs between them.
 *
 * A Battle Revolution model made by tools/pbr2pkx carries, where a GameCube model carries its particles (a GPT1 after
 * its DAT), a 'PBRX' section: the particle files of its emitter nodes (magic 0x01F056DA, version 0x30009), each with the
 * model joint it is on (tools/pbr2pkx/pbrfx.py). The game's particle code takes that section as a bank of its own (its
 * file the section, no generators), linking a model to the bank tells this player which model it is on
 * (colo_pbrfx_link), and the game's particle step and particle pass play and draw it here (colo_pbrfx_update and the
 * glue's colo_pbrfx_draw).
 *
 * The player follows Battle Revolution's "pe" engine as its main.dol does it (docs/pbr-particles.md has the format and
 * the addresses): each file is a tree whose root emitter sits at the joint and loops; an emitter makes children, more
 * emitters or camera-facing quads, at its rate (children a second, a random part rolled each frame, at least one on its
 * first frame), each at a point of its shape (a line, a sphere or cone, a point or a disc) with a velocity in a cone
 * about a direction, both in its own space; with flag 0x40 a child keeps the emitter's place at its birth and no longer
 * follows it. Emitters turn by their spin, scale and move by their curves, and tint and fade their children; a quad
 * grows and fades by its curves and is drawn alpha blended or added, depth tested and not written, its texture times
 * its colour. Time is in seconds: each step is 1/60 of one, as in Battle Revolution at 60 Hz.
 *
 * The glue includes the game's headers (types, GXVert.h's vertex writes, sqrtf, sinf, cosf and acosf) first, and after
 * this file defines what it declares at its top: where a model's JObjs and a bank's file are, whether the model still
 * shows the bank, and how the model's joint matrices are brought up to date.
 *
 * Compiled like game code (befix): the files and this file's own state are read and written as the console would. */
typedef struct { u32 w[8]; } TexObj;   /* GXTexObj */

extern void* HSD_CObjGetCurrent(void);
extern void HSD_CObjGetViewingMtx(void* cobj, f32 mtx[3][4]);
extern void HSD_StateInvalidate(u32 state);
extern void HSD_FogSet(void* fog);
extern void GXLoadPosMtxImm(f32 mtx[3][4], u32 id);
extern void GXSetCurrentMtx(u32 id);
extern void GXClearVtxDesc(void);
extern void GXSetVtxDesc(s32 attr, s32 type);
extern void GXSetVtxAttrFmt(s32 fmt, s32 attr, s32 cnt, s32 type, u8 frac);
extern void GXBegin(s32 type, s32 vtxfmt, u16 nverts);
extern void GXSetNumChans(u8 num);
extern void GXSetChanCtrl(s32 chan, u8 enable, s32 amb_src, s32 mat_src, u32 light_mask, s32 diff_fn, s32 attn_fn);
extern void GXSetNumTexGens(u8 num);
extern void GXSetTexCoordGen2(u32 dst_coord, u32 func, u32 src_param, u32 mtx, u8 normalize, u32 pt_texmtx);
extern void GXSetNumTevStages(u8 num);
extern void GXSetNumIndStages(u32 num);
extern void GXSetTevDirect(u32 stage);
extern void GXSetTevOrder(u32 stage, u32 coord, u32 map, u32 color);
extern void GXSetTevColorIn(u32 stage, u32 a, u32 b, u32 c, u32 d);
extern void GXSetTevAlphaIn(u32 stage, u32 a, u32 b, u32 c, u32 d);
extern void GXSetTevColorOp(u32 stage, u32 op, u32 bias, u32 scale, u8 clamp, u32 out);
extern void GXSetTevAlphaOp(u32 stage, u32 op, u32 bias, u32 scale, u8 clamp, u32 out);
extern void GXSetTevSwapMode(u32 stage, u32 ras_sel, u32 tex_sel);
extern void GXSetBlendMode(s32 type, s32 src, s32 dst, s32 op);
extern void GXSetZMode(u32 enable, u32 func, u32 update);
extern void GXSetZCompLoc(u8 before_tex);
extern void GXSetAlphaCompare(s32 comp0, u8 ref0, s32 op, s32 comp1, u8 ref1);
extern void GXSetAlphaUpdate(u8 update);
extern s32 GXPC_GetAlphaUpdate(void);   /* (sms_gx: what GXSetAlphaUpdate and GXSetZMode last set) */
extern u32 GXPC_GetZMode(void);
extern void GXSetCullMode(s32 mode);
extern void GXInitTexObj(TexObj* obj, void* image, u16 width, u16 height, u32 format, u32 wrap_s, u32 wrap_t, u8 mipmap);
extern void GXInitTexObjLOD(TexObj* obj, u32 min_filt, u32 mag_filt, f32 min_lod, f32 max_lod, f32 lod_bias,
                            u8 bias_clamp, u8 do_edge_lod, u32 max_aniso);
extern void GXLoadTexObj(TexObj* obj, u32 id);
extern u32 GSmodelIsRootNullAdded(void* model);
extern void HSD_JObjSetupMatrixSub(void* jobj);

#define U8(p, o) (*(u8*)((u8*)(p) + (o)))
#define U16(p, o) (*(u16*)((u8*)(p) + (o)))
#define U32(p, o) (*(u32*)((u8*)(p) + (o)))
#define S32(p, o) (*(s32*)((u8*)(p) + (o)))
#define F32(p, o) (*(f32*)((u8*)(p) + (o)))

#define PBRX 0x50425258u
#define PE_MAGIC 0x01F056DAu
#define PE_VERSION 0x00030009u
#define DT (1.0f / 60.0f)
#define TWO_PI 6.2831853f
#define MAX_FX 8
#define MAX_NODES 40
#define MAX_KIDS 4
#define MAX_EMITS 4096
#define MAX_PARTS 8192
#define MAX_SPAWN 64

/* GSmodel (both games): +0x00 flags (1 active, 2 visible). A bank: +0x00 active. A JObj (HSD's): +0x08 next, +0x10
 * child, +0x14 flags, +0x44 its world matrix. */
#define MODEL_FLAGS(m) U32(m, 0x00)
#define JOBJ_NEXT(j) (*(void**)((u8*)(j) + 0x08))
#define JOBJ_CHILD(j) (*(void**)((u8*)(j) + 0x10))

typedef struct { f32 x, y, z; } V3;
/* (a fifth word, so that a quaternion is returned through memory: returned in registers, as a pair of float vectors,
 * befix.py left the callee's aggregate load as it was and the caller swapped it, so qid() came back with w 0 and
 * qnorm() with garbage or NaN, which in XD drew flames the size of the screen) */
typedef struct { f32 x, y, z, w, unused; } Q4;
typedef struct { V3 t; Q4 q; V3 s; } Frame;

typedef struct Emit Emit;
typedef struct Part Part;
typedef struct Fx Fx;

struct Emit {
    Emit* next;                 /* in its parent's container */
    u8* file;
    u8* def;
    Emit* parent;               /* NULL: the root, whose frame is the joint's */
    Fx* fx;
    s32 node;
    u8 frozen, young, burst, stopped;
    f32 sign[3];                /* random signs of its rotation */
    Frame pframe;               /* frozen: the parent's frame at its birth */
    f32 life, remaining, age, window, acc;
    u32 emitted;
    V3 p, v;
    f32 weight;
    Q4 qrand, qrot;
    V3 spin, scale, trans, force;
    f32 tint[3], alpha;
    Frame world, prev;
    u8 nkids;
    u8 kind[MAX_KIDS];
    u16 count[MAX_KIDS];
    u8* kdef[MAX_KIDS];
    void* kids[MAX_KIDS];       /* each a list, newest first: Emit* or Part* */
};

struct Part {
    Part* next;
    u8* def;
    Emit* owner;
    u8 frozen, flip;
    Frame frame;
    f32 life, remaining, weight;
    V3 p, v;
    f32 hx, hy, aoff, angle, spin;
};

struct Fx {
    void* model;
    void* bank;
    u8* section;                /* the bank's file when the model was linked to it */
    u32 count;
    struct { u8* file; void* jobj; Emit* root; Frame frame; u8 hidden, framed; } node[MAX_NODES];
};

typedef struct {
    f32 life, weight;
    V3 p, v;
    Frame frame;
} Record;

/* the glue's (port_src/pbrfx.c, port_src/xd/pbrfx.c) */
static void* model_jobj(void* model);       /* the JObj the model draws, its root null's when it has one */
static u8* bank_file(void* bank);           /* the bank's file */
static s32 fx_shown(Fx* fx);                /* the model is still there and shows the bank it was linked to */
static void model_matrices(void* model);    /* the model's joints posed for this step, before their world matrices */

static Fx fxs[MAX_FX];
static Emit emits[MAX_EMITS];
static Part parts[MAX_PARTS];
static Emit* freeEmit;
static Part* freePart;
static u8 ready;
static u32 seed = 0x2545F491u;

static f32 rnd(void)
{
    seed = seed * 0x343FDu + 0x269EC3u;
    return (f32)(seed >> 16) / 65536.0f;
}

static void pools(void)
{
    s32 i;
    if (ready) return;
    ready = 1;
    freeEmit = NULL;
    for (i = MAX_EMITS - 1; i >= 0; i--) { emits[i].next = freeEmit; freeEmit = &emits[i]; }
    freePart = NULL;
    for (i = MAX_PARTS - 1; i >= 0; i--) { parts[i].next = freePart; freePart = &parts[i]; }
}

/* ---- vectors, quaternions, frames ---- */
/* (vec3, not v3: arm64's assembler reads "bl v3" as a branch to vector register 3, and the Apple silicon build stops) */
static V3 vec3(f32 x, f32 y, f32 z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
static V3 vadd(V3 a, V3 b) { return vec3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 vsub(V3 a, V3 b) { return vec3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 vmul(V3 a, f32 k) { return vec3(a.x * k, a.y * k, a.z * k); }
static V3 vhad(V3 a, V3 b) { return vec3(a.x * b.x, a.y * b.y, a.z * b.z); }
static f32 vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 vcross(V3 a, V3 b) { return vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static f32 vlen(V3 a) { return sqrtf(vdot(a, a)); }
static V3 vnorm(V3 a) { f32 l = vlen(a); return l > 1e-12f ? vmul(a, 1.0f / l) : vec3(0, 0, 0); }
static V3 vread(u8* p) { return vec3(F32(p, 0), F32(p, 4), F32(p, 8)); }

static Q4 qid(void) { Q4 q; q.x = q.y = q.z = 0.0f; q.w = 1.0f; return q; }
static Q4 qmul(Q4 a, Q4 b)
{
    Q4 r;
    r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return r;
}
static Q4 qconj(Q4 q) { q.x = -q.x; q.y = -q.y; q.z = -q.z; return q; }
static V3 qrot(Q4 q, V3 v)
{
    V3 u = vec3(q.x, q.y, q.z);
    V3 t = vmul(vcross(u, v), 2.0f);
    return vadd(vadd(v, vmul(t, q.w)), vcross(u, t));
}
static Q4 qaxis(V3 axis, f32 angle)
{
    Q4 q;
    f32 s = sinf(angle * 0.5f);
    q.x = axis.x * s; q.y = axis.y * s; q.z = axis.z * s; q.w = cosf(angle * 0.5f);
    return q;
}
/* Euler angles as PBR turns them (0x80228248): q = qZ qY qX, X first */
static Q4 qeuler(f32 x, f32 y, f32 z)
{
    return qmul(qaxis(vec3(0, 0, 1), z), qmul(qaxis(vec3(0, 1, 0), y), qaxis(vec3(1, 0, 0), x)));
}
static Q4 qnorm(Q4 q)
{
    f32 l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l < 1e-12f) return qid();
    l = 1.0f / l;
    q.x *= l; q.y *= l; q.z *= l; q.w *= l;
    return q;
}
static Q4 qslerp(Q4 a, Q4 b, f32 t)
{
    f32 d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, k0, k1;
    Q4 r;
    if (d < 0.0f) { d = -d; b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w; }
    if (d > 0.9995f) { k0 = 1.0f - t; k1 = t; }
    else {
        f32 th = acosf(d), s = sinf(th);
        k0 = sinf((1.0f - t) * th) / s; k1 = sinf(t * th) / s;
    }
    r.x = a.x * k0 + b.x * k1; r.y = a.y * k0 + b.y * k1; r.z = a.z * k0 + b.z * k1; r.w = a.w * k0 + b.w * k1;
    return qnorm(r);
}
static V3 rotate_about(V3 v, V3 axis, f32 angle) { return qrot(qaxis(vnorm(axis), angle), v); }

/* a frame's point: T + Q (S * p) */
static V3 fpoint(const Frame* f, V3 p) { return vadd(f->t, qrot(f->q, vhad(f->s, p))); }
/* parent * local, as 0x80211CB8: T = Tp + Rp (Sp * T), R = Rp R, S = Sp * S */
static Frame fcompose(const Frame* parent, V3 t, Q4 q, V3 s)
{
    Frame r;
    r.t = fpoint(parent, t);
    r.q = qnorm(qmul(parent->q, q));
    r.s = vhad(parent->s, s);
    return r;
}
static Frame flerp(const Frame* a, const Frame* b, f32 t)
{
    Frame r;
    r.t = vadd(a->t, vmul(vsub(b->t, a->t), t));
    r.q = qslerp(a->q, b->q, t);
    r.s = vadd(a->s, vmul(vsub(b->s, a->s), t));
    return r;
}
/* a joint's world matrix as translation, rotation and scale (as 0x801FE840 takes the node's apart) */
static Frame fmatrix(f32 m[3][4])
{
    Frame f;
    V3 c0 = vec3(m[0][0], m[1][0], m[2][0]), c1 = vec3(m[0][1], m[1][1], m[2][1]), c2 = vec3(m[0][2], m[1][2], m[2][2]);
    f32 r[3][3], tr;
    s32 i;
    f.t = vec3(m[0][3], m[1][3], m[2][3]);
    f.s = vec3(vlen(c0), vlen(c1), vlen(c2));
    c0 = vnorm(c0); c1 = vnorm(c1); c2 = vnorm(c2);
    r[0][0] = c0.x; r[1][0] = c0.y; r[2][0] = c0.z;
    r[0][1] = c1.x; r[1][1] = c1.y; r[2][1] = c1.z;
    r[0][2] = c2.x; r[1][2] = c2.y; r[2][2] = c2.z;
    tr = r[0][0] + r[1][1] + r[2][2];
    if (tr > 0.0f) {
        f32 s = sqrtf(tr + 1.0f) * 2.0f;
        f.q.w = 0.25f * s; f.q.x = (r[2][1] - r[1][2]) / s; f.q.y = (r[0][2] - r[2][0]) / s; f.q.z = (r[1][0] - r[0][1]) / s;
    } else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        f32 s = sqrtf(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2.0f;
        f.q.w = (r[2][1] - r[1][2]) / s; f.q.x = 0.25f * s; f.q.y = (r[0][1] + r[1][0]) / s; f.q.z = (r[0][2] + r[2][0]) / s;
    } else if (r[1][1] > r[2][2]) {
        f32 s = sqrtf(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2.0f;
        f.q.w = (r[0][2] - r[2][0]) / s; f.q.x = (r[0][1] + r[1][0]) / s; f.q.y = 0.25f * s; f.q.z = (r[1][2] + r[2][1]) / s;
    } else {
        f32 s = sqrtf(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2.0f;
        f.q.w = (r[1][0] - r[0][1]) / s; f.q.x = (r[0][2] + r[2][0]) / s; f.q.y = (r[1][2] + r[2][1]) / s; f.q.z = 0.25f * s;
    }
    (void)i;
    f.q = qnorm(f.q);
    return f;
}

/* ---- curves (0x802160EC, 0x802162E8) ---- */
/* a scalar curve at t: +0 kind (&3: 1 linear, 2 step, 3 hermite; 4 clamps hermite to -1..1), +1 keys n, +0x0C values[n],
 * durations[n-1], 1/durations[n-1], slopes out[n-1], slopes in[n-1]; none (or kind 0) is 1 */
static f32 curve_or(u8* file, u32 off, f32 t, s32 none_is_t)
{
    u8* c;
    s32 kind, n, m, i;
    f32 *v, *dur, *rec, *tout, *tin, u;
    if (!off) return none_is_t ? t : 1.0f;
    c = file + off;
    kind = c[0] & 3;
    n = c[1];
    if (kind == 0) return none_is_t ? t : 1.0f;
    if (n < 2) return 1.0f;
    m = n - 1;
    v = (f32*)(c + 0x0C); dur = v + n; rec = dur + m; tout = rec + m; tin = tout + m;
    if (t <= 0.0f) return v[0];
    if (t >= 1.0f) return v[n - 1];
    if (n == 2) return kind == 2 ? v[1] : v[0] + t * tout[0];
    i = 0;
    while (dur[i] < t) {
        t -= dur[i];
        if (++i >= m) return 1.0f;
    }
    u = t * rec[i];
    if (kind == 2) return v[i + 1];
    if (kind == 1) return v[i] + u * tout[i];
    {
        f32 u2 = u * u, u3 = u2 * u, h01 = 3.0f * u2 - 2.0f * u3, h00 = 1.0f - h01, h10 = u3 - 2.0f * u2 + u, h11 = u3 - u2;
        f32 r = h00 * v[i] + h01 * v[i + 1] + dur[i] * (h10 * tout[i] + h11 * tin[i]);
        f32 lo = (c[0] & 4) ? -1.0f : 0.0f;
        return r < lo ? lo : r > 1.0f ? 1.0f : r;
    }
}
#define CURVE(file, def, o, t) curve_or(file, U32(def, o), t, 0)
#define SHAPE_CURVE(file, def, o, t) curve_or(file, U32(def, o), t, 1)

/* a colour curve at t: +0 keys n, +0x0C RGBA8 keys[n] (alpha not used), f32 times[n], f32 1/(t[i+1]-t[i])[n-1];
 * fewer than two keys leave the colour as it was (returns 0) */
static s32 colour(u8* file, u32 off, f32 t, s32 rgb[3])
{
    u8 *c, *k;
    s32 n, i, j;
    f32 *times, *rec, u;
    if (!off) return 0;
    c = file + off;
    n = c[0];
    if (n < 2) return 0;
    k = c + 0x0C;
    times = (f32*)(k + 4 * n);
    rec = times + n;
    if (t <= 0.0f) { for (j = 0; j < 3; j++) rgb[j] = k[j]; return 1; }
    if (t >= 1.0f) { for (j = 0; j < 3; j++) rgb[j] = k[4 * (n - 1) + j]; return 1; }
    if (n == 2) { i = 0; u = t; }
    else {
        i = 0;
        while (i + 1 < n && times[i + 1] < t) i++;
        if (i + 1 >= n) return 0;
        u = (t - times[i]) * rec[i];
    }
    for (j = 0; j < 3; j++) {
        s32 a = k[4 * i + j], b = k[4 * (i + 1) + j];
        rgb[j] = (s32)((f32)a + u * (f32)(b - a)) & 0xFF;
    }
    return 1;
}

/* ---- the tree ---- */
static void free_kids(Emit* e);

static void free_emit(Emit* e)
{
    free_kids(e);
    e->next = freeEmit;
    freeEmit = e;
}

static void free_kids(Emit* e)
{
    u32 k;
    for (k = 0; k < e->nkids; k++) {
        if (e->kind[k] == 0) {
            Emit* c = (Emit*)e->kids[k];
            while (c) { Emit* n = c->next; free_emit(c); c = n; }
        } else {
            Part* c = (Part*)e->kids[k];
            while (c) { Part* n = c->next; c->next = freePart; freePart = c; c = n; }
        }
        e->kids[k] = NULL;
        e->count[k] = 0;
    }
}

/* where a child starts, in the emitter's space (the shape block at +0x38, 0x8020C7D4), and the direction for radial
 * velocity */
static V3 shape_point(Emit* e, f32 phase, V3* dir)
{
    u8* a = e->def + 0x38;
    u16 flags = U16(a, 0);
    u8* f = e->file;
    u8* d = e->def;
    V3 p = vec3(0, 0, 0);
    *dir = vec3(0, 0, 0);
    switch (flags & 3) {
    case 0: {   /* a line: start + delta u, then out to a radius about its axis */
        f32 u = (flags & 0x10) ? SHAPE_CURVE(f, d, 0x144, phase) : rnd();
        f32 radius = F32(a, 0x34), radius_random = F32(a, 0x38);
        p = vadd(vread(a + 0x04), vmul(vread(a + 0x10), u));
        if (radius != 0.0f || radius_random != 0.0f) {
            f32 r = radius + radius_random * ((flags & 0x20) ? SHAPE_CURVE(f, d, 0x148, phase) : rnd());
            f32 az = (flags & 0x80) ? SHAPE_CURVE(f, d, 0x150, phase) * F32(a, 0x3C) : rnd();
            p = vadd(p, vmul(rotate_about(vread(a + 0x28), vread(a + 0x1C), TWO_PI * az), r));
        }
        *dir = vnorm(p);
        break;
    }
    case 1: {   /* a sphere or cone: the direction tilted, then spun about it */
        f32 r = F32(a, 0x1C) + F32(a, 0x20) * ((flags & 0x20) ? SHAPE_CURVE(f, d, 0x148, phase) : rnd());
        f32 el = F32(a, 0x24) + F32(a, 0x28) * ((flags & 0x40) ? SHAPE_CURVE(f, d, 0x14C, phase) * F32(a, 0x2C) : rnd());
        f32 az = (flags & 0x80) ? SHAPE_CURVE(f, d, 0x150, phase) * F32(a, 0x30) : rnd();
        V3 base = vread(a + 0x04);
        V3 dd = rotate_about(rotate_about(base, vread(a + 0x10), el), base, TWO_PI * az);
        *dir = dd;
        p = vmul(dd, r);
        break;
    }
    case 2:
        break;
    case 3: {   /* a disc */
        f32 r = F32(a, 0x28) + F32(a, 0x2C) * ((flags & 0x20) ? SHAPE_CURVE(f, d, 0x148, phase) : rnd());
        f32 az = (flags & 0x80) ? SHAPE_CURVE(f, d, 0x150, phase) * F32(a, 0x30) : rnd();
        p = vadd(vread(a + 0x04), vmul(rotate_about(vread(a + 0x1C), vread(a + 0x10), TWO_PI * az), r));
        *dir = vread(a + 0x10);
        break;
    }
    }
    return p;
}

/* a child's velocity, in the emitter's space (the block at +0x78, 0x8020D1D8) */
static V3 start_velocity(Emit* e, f32 phase, V3 dir)
{
    u8* a = e->def + 0x78;
    u16 flags = U16(a, 0);
    if (flags & 2) {
        f32 speed = F32(a, 0x04) + F32(a, 0x08) * rnd();
        if (flags & 0x20) speed *= SHAPE_CURVE(e->file, e->def, 0x154, phase);
        return vmul(dir, speed);
    } else {
        V3 direction = vread(a + 0x04);
        f32 angle = F32(a, 0x24) + F32(a, 0x28) * rnd();
        f32 spin = TWO_PI * rnd();
        f32 speed = F32(a, 0x1C) + F32(a, 0x20) * rnd();
        if (flags & 0x20) speed *= SHAPE_CURVE(e->file, e->def, 0x154, phase);
        return vmul(rotate_about(rotate_about(direction, vread(a + 0x10), angle), direction, spin), speed);
    }
}

static void emit_init(Emit* e, Fx* fx, s32 node, u8* file, u8* def, Emit* parent, const Record* rec)
{
    u32 flags = U32(def, 0), k;
    u8* r;
    f32 life = F32(def, 0x2C);
    if (life < 1e-5f && life > -1e-5f) life = life < 0.0f ? -1e-5f : 1e-5f;
    e->next = NULL; e->file = file; e->def = def; e->parent = parent; e->fx = fx; e->node = node;
    e->young = 1; e->burst = 0; e->stopped = 0;
    e->life = life;
    e->remaining = life;
    e->window = F32(def, 0x1C) + F32(def, 0x20) * rnd();
    if (!parent && (flags & 1)) e->remaining = F32(def, 0x18) + e->window;
    e->age = 0.0f; e->acc = 0.0f; e->emitted = 0;
    e->qrand = qeuler((flags & 0x08) ? rnd() * TWO_PI : 0.0f, (flags & 0x10) ? rnd() * TWO_PI : 0.0f,
                      (flags & 0x20) ? rnd() * TWO_PI : 0.0f);
    e->sign[0] = (flags & 0x100000) && rnd() < 0.5f ? -1.0f : 1.0f;
    e->sign[1] = (flags & 0x200000) && rnd() < 0.5f ? -1.0f : 1.0f;
    e->sign[2] = (flags & 0x400000) && rnd() < 0.5f ? -1.0f : 1.0f;
    e->qrot = qid();
    e->spin = vec3(F32(def, 0xF8) + F32(def, 0x104) * rnd(), F32(def, 0xFC) + F32(def, 0x108) * rnd(),
                 F32(def, 0x100) + F32(def, 0x10C) * rnd());
    e->scale = vec3(1, 1, 1); e->trans = vec3(0, 0, 0); e->force = vec3(0, 0, 0);
    e->tint[0] = e->tint[1] = e->tint[2] = 0.0f; e->alpha = 1.0f;
    if (rec) {
        e->p = rec->p; e->v = rec->v; e->weight = rec->weight;
        e->frozen = parent && (U32(parent->def, 0) & 0x40);
        if (e->frozen) e->pframe = rec->frame;
    } else {
        e->p = vec3(0, 0, 0); e->v = vec3(0, 0, 0); e->weight = 0.0f; e->frozen = 0;
    }
    /* its children: the record at +0x13C, then each record's next */
    e->nkids = 0;
    for (r = U32(def, 0x13C) ? file + U32(def, 0x13C) : NULL; r && e->nkids < MAX_KIDS;
         r = U32(r, 12) ? file + U32(r, 12) : NULL) {
        s32 type = S32(r, 4);
        if (type != 0 && type != 1) continue;
        k = e->nkids++;
        e->kind[k] = (u8)type;
        e->kdef[k] = file + U32(r, 8);
        e->kids[k] = NULL;
        e->count[k] = 0;
    }
}

static void part_init(Part* p, Emit* owner, u8* def, const Record* rec)
{
    u32 flags = U32(def, 0);
    f32 r = rnd();
    p->next = NULL; p->def = def; p->owner = owner;
    p->life = p->remaining = rec->life;
    p->weight = rec->weight;
    p->p = rec->p; p->v = rec->v;
    p->frozen = (U32(owner->def, 0) & 0x40) != 0;
    if (p->frozen) p->frame = rec->frame;
    p->hx = F32(def, 0x04) + F32(def, 0x0C) * r;
    p->hy = F32(def, 0x08) + F32(def, 0x10) * r;
    p->aoff = (flags & 0x40) ? rnd() * TWO_PI : 0.0f;
    p->flip = (flags & 0x20) && rnd() < 0.5f;
    p->angle = F32(def, 0x2C);
    p->spin = F32(def, 0x30) + F32(def, 0x34) * rnd();
}

/* how many children this frame (0x8020DB88) */
static s32 count(Emit* e, f32 t)
{
    u8* d = e->def;
    f32 start = F32(d, 0x18), rate;
    s32 n;
    s32 loops = !e->parent && (U32(d, 0) & 1);
    if (e->stopped) return 0;
    if (e->emitted == 0 && e->age < start) return 0;
    if (!loops && e->age > start + e->window) { e->stopped = 1; return 0; }
    rate = (F32(d, 0x0C) + F32(d, 0x10) * rnd()) * CURVE(e->file, d, 0x14, t);
    if (e->window < 1e-5f) {
        if (e->burst) return 0;
        e->burst = 1;
        n = (s32)rate;
    } else {
        e->acc += rate * DT;
        n = (s32)e->acc;
        e->acc -= (f32)n;
        if (n == 0 && e->emitted == 0) n = 1;
    }
    return n < 0 ? 0 : n > MAX_SPAWN ? MAX_SPAWN : n;
}

static s32 emit_update(Emit* e, const Frame* parent, const f32* ptint, f32 palpha);

static void spawn(Emit* e, s32 n)
{
    static Record recs[MAX_SPAWN];
    u8* d = e->def;
    u32 flags = U32(d, 0), k;
    f32 sdt = DT / (f32)n;
    s32 i;
    for (i = 0; i < n; i++) {
        Record* r = &recs[i];
        f32 phase = F32(d, 0x08) * (f32)(e->emitted + (u32)n - (u32)i);
        V3 dir, pt = shape_point(e, phase, &dir), v = start_velocity(e, phase, dir);
        r->life = F32(d, 0x24) + F32(d, 0x28) * rnd() - (f32)i * sdt;
        r->weight = F32(d, 0x30) + F32(d, 0x34) * rnd();
        r->p = vadd(pt, vmul(v, (f32)i * sdt));
        r->v = v;
        if (flags & 0x40) r->frame = flerp(&e->prev, &e->world, 1.0f - (f32)i / (f32)n);
    }
    e->emitted += (u32)n;
    for (k = 0; k < e->nkids; k++) {
        u32 pool = U32(d, 0x04) & 0xFFFF;
        s32 room = (s32)pool - (s32)e->count[k];
        s32 m = n < room ? n : room;
        for (i = m - 1; i >= 0; i--) {   /* the newest (record 0) ends up first */
            if (e->kind[k] == 0) {
                Emit* c = freeEmit;
                if (!c) break;
                freeEmit = c->next;
                emit_init(c, e->fx, e->node, e->file, e->kdef[k], e, &recs[i]);
                c->next = (Emit*)e->kids[k];
                e->kids[k] = c;
            } else {
                Part* c = freePart;
                if (!c) break;
                freePart = c->next;
                part_init(c, e, e->kdef[k], &recs[i]);
                c->next = (Part*)e->kids[k];
                e->kids[k] = c;
            }
            e->count[k]++;
        }
    }
}

/* a child's motion (0x802116B0): life, its parent's force, drag, then its velocity; 0 when it dies */
static s32 move(f32* remaining, V3* p, V3* v, f32 weight, Emit* parent)
{
    *remaining -= DT;
    if (*remaining <= 0.0f) return 0;
    if (parent && (weight > 1e-5f || weight < -1e-5f)) {
        f32 drag = F32(parent->def, 0xA4);
        *v = vadd(*v, vmul(parent->force, weight * DT));
        if (drag != 0.0f) *v = vmul(*v, 1.0f - drag * DT * 60.0f);
    }
    *p = vadd(*p, vmul(*v, DT));
    return 1;
}

static void update_kids(Emit* e)
{
    u32 k;
    for (k = 0; k < e->nkids; k++) {
        if (e->kind[k] == 0) {
            Emit **link = (Emit**)&e->kids[k], *c;
            while ((c = *link) != NULL) {
                if (emit_update(c, c->frozen ? &c->pframe : &e->world, e->tint, e->alpha)) link = &c->next;
                else { *link = c->next; free_emit(c); e->count[k]--; }
            }
        } else {
            Part **link = (Part**)&e->kids[k], *c;
            while ((c = *link) != NULL) {
                if (move(&c->remaining, &c->p, &c->v, c->weight, e)) {
                    c->angle += c->spin * DT;
                    link = &c->next;
                } else { *link = c->next; c->next = freePart; freePart = c; e->count[k]--; }
            }
        }
    }
}

/* one step of an emitter (0x8020E554); 0 when it dies */
static s32 emit_update(Emit* e, const Frame* parent, const f32* ptint, f32 palpha)
{
    u8* d = e->def;
    u8* f = e->file;
    u32 flags = U32(d, 0);
    f32 t;
    s32 rgb[3], n, i;
    Q4 q;
    if (e->parent) {
        if (!move(&e->remaining, &e->p, &e->v, e->weight, e->parent)) return 0;
    } else {
        e->remaining -= DT;
        if (e->remaining <= 0.0f) {
            if (!(flags & 1)) return 0;
            /* (the root's life here is its emission window from its start: so it emits on without a break) */
            e->remaining += e->window;
            e->age -= e->window;
            e->emitted = 0;
            e->young = 0;
        }
    }
    t = e->young ? 1.0f - e->remaining / e->life : 1.0f;
    if (colour(f, U32(d, 0x134), t, rgb))
        for (i = 0; i < 3; i++) e->tint[i] = (f32)rgb[i] / 256.0f;
    e->alpha = CURVE(f, d, 0x138, t);
    if (ptint) {
        for (i = 0; i < 3; i++) e->tint[i] = e->tint[i] * (1.0f - ptint[i]) + ptint[i];
        e->alpha *= palpha;
    }
    if (flags & 0x80)
        e->qrot = qeuler(F32(d, 0xE0) * CURVE(f, d, 0xEC, t), F32(d, 0xE4) * CURVE(f, d, 0xF0, t),
                         F32(d, 0xE8) * CURVE(f, d, 0xF4, t));
    else if (!(flags & 2))
        e->qrot = qnorm(qmul(e->qrot, qeuler(e->spin.x * CURVE(f, d, 0x110, t) * DT, e->spin.y * CURVE(f, d, 0x114, t) * DT,
                                             e->spin.z * CURVE(f, d, 0x118, t) * DT)));
    e->scale = vec3(F32(d, 0x11C) * CURVE(f, d, 0x128, t), F32(d, 0x120) * CURVE(f, d, 0x12C, t),
                  F32(d, 0x124) * CURVE(f, d, 0x130, t));
    e->trans = vec3(F32(d, 0xC8) * CURVE(f, d, 0xD4, t), F32(d, 0xCC) * CURVE(f, d, 0xD8, t),
                  F32(d, 0xD0) * CURVE(f, d, 0xDC, t));
    e->force = vec3(F32(d, 0xB0) * CURVE(f, d, 0xBC, t), F32(d, 0xB4) * CURVE(f, d, 0xC0, t),
                  F32(d, 0xB8) * CURVE(f, d, 0xC4, t));
    q = e->qrot;
    q.x *= e->sign[0]; q.y *= e->sign[1]; q.z *= e->sign[2];
    e->prev = e->world;
    e->world = fcompose(parent, vadd(e->p, e->trans), qmul(e->qrand, q), e->scale);
    if (e->age == 0.0f && e->emitted == 0) e->prev = e->world;
    n = count(e, t);
    if (n > 0) spawn(e, n);
    update_kids(e);
    e->age += DT;
    return 1;
}

/* ---- the models ---- */
static void* nth_jobj(void* j, u32* left)
{
    while (j) {
        void* found;
        if ((*left)-- == 0) return j;
        if (JOBJ_CHILD(j) && (found = nth_jobj(JOBJ_CHILD(j), left)) != NULL) return found;
        j = JOBJ_NEXT(j);
    }
    return NULL;
}

static void* model_root(void* model)
{
    void* j = model_jobj(model);
    if (j && (GSmodelIsRootNullAdded(model) & 0xFF)) j = JOBJ_CHILD(j);
    return j;
}

static void fx_free(Fx* fx)
{
    u32 i;
    for (i = 0; i < fx->count; i++)
        if (fx->node[i].root) { free_emit(fx->node[i].root); fx->node[i].root = NULL; }
    fx->model = NULL;
    fx->bank = NULL;
    fx->section = NULL;
    fx->count = 0;
}

/* 1 while the effect's model is still there and shows the bank it was linked to; otherwise the effect goes, before
 * anything reads its files. Leaving a floor frees its models (flags 0) and the files their particles are in, and the
 * next model made takes a freed model's place, shown and with no bank: XD's POKeMON menu in a battle (floor 933) frees
 * the battle's, and back in the battle another model is made where a Moltres was. Only the step asked, so an effect
 * whose model went with no step after it (at 120 fps, a frame in two has none) was drawn from files that were no
 * longer there: a crash in curve_or, a curve's offset read from memory then holding 0xFEFEFEFE. Every step, key and
 * draw asks now. */
static s32 fx_live(Fx* fx)
{
    if (!fx->model) return 0;
    if (fx_shown(fx)) return 1;
    fx_free(fx);
    return 0;
}

static u8* root_def(u8* file) { return file + U32(file, 0x10 + 12 * U16(file, 0x0A) + 8); }
static s32 loops(Emit* root) { return root && (U32(root->def, 0) & 1) && !root->stopped; }

/* the node's effect from its start (0x8020BC6C: whatever was there goes at once) */
static void start(Fx* fx, u32 n)
{
    Emit* e;
    if (fx->node[n].root) { free_emit(fx->node[n].root); fx->node[n].root = NULL; }
    if (!(e = freeEmit)) return;
    freeEmit = e->next;
    emit_init(e, fx, (s32)n, fx->node[n].file, root_def(fx->node[n].file), NULL, NULL);
    e->world = e->prev = fx->node[n].frame;
    e->young = 1;
    fx->node[n].root = e;
}

/* the game's bank load: a PBRX section is a bank with no generators; 1 when it is one */
s32 colo_pbrfx_is_section(void* file) { return file && U32(file, 0) == PBRX; }

/* GSmodelLinkToGSparticleBank: the model now shows this bank's effects (or another's, or none) */
void colo_pbrfx_link(void* model, void* bank)
{
    u32 i;
    Fx* fx = NULL;
    u8* section;
    void* root;
    pools();
    for (i = 0; i < MAX_FX; i++)
        if (fxs[i].model == model) fx_free(&fxs[i]);
    if (!bank || !U8(bank, 0)) return;
    section = bank_file(bank);
    if (!colo_pbrfx_is_section(section)) return;
    for (i = 0; i < MAX_FX && !fx; i++)
        if (!fxs[i].model) fx = &fxs[i];
    if (!fx) return;
    root = model_root(model);
    fx->model = model;
    fx->bank = bank;
    fx->section = section;
    fx->count = 0;
    for (i = 0; i < U32(section, 8) && fx->count < MAX_NODES; i++) {
        u8* entry = section + 12 + 12 * i;
        u8* file = section + U32(entry, 4);
        u32 left = U32(entry, 0);
        void* jobj = root ? nth_jobj(root, &left) : NULL;
        if (U32(file, 0) != PE_MAGIC || U32(file, 4) != PE_VERSION || !jobj) continue;
        fx->node[fx->count].file = file;
        fx->node[fx->count].jobj = jobj;
        fx->node[fx->count].root = NULL;
        fx->node[fx->count].hidden = 0;
        fx->node[fx->count].framed = 0;
        fx->count++;
    }
}

/* the game's particle key hook: a particle key of the model's animation on a node's joint (tools/pbr2pkx/pbrfx.py's keys: what
 * PBR does when an action starts, at its delays: 1 start, 2 stop, 4 hide, 8 show). A start leaves a looping effect
 * that is going as it is, and starts anything else again; a stop ends a looping one's emission (what it made goes
 * on) and a one-shot one at once (0x8020C3EC, 0x8020C360, 0x8020C1D4); hidden, it goes on unseen (0x801F8868). */
void colo_pbrfx_key(void* model, void* jobj, u32 what)
{
    u32 i, n;
    for (i = 0; i < MAX_FX; i++) {
        Fx* fx = &fxs[i];
        if (fx->model != model || !fx_live(fx)) continue;
        for (n = 0; n < fx->count; n++) {
            if (fx->node[n].jobj != jobj) continue;
            if (what & 4) fx->node[n].hidden = 1;
            if (what & 8) fx->node[n].hidden = 0;
            if (what & 2) {
                Emit* r = fx->node[n].root;
                if (loops(r)) r->stopped = 1;
                else if (r) { free_emit(r); fx->node[n].root = NULL; }
            }
            if ((what & 1) && !loops(fx->node[n].root)) start(fx, n);
        }
    }
}

/* each 1/60 s step of the game's particles */
extern void colo_megafx_update(u32 steps);   /* port_src/megafx.c, port_src/xd/megafx.c: the Mega Evolution effect */
void colo_pbrfx_update(u32 steps)
{
    u32 s, i, n;
    colo_megafx_update(steps);   /* (it takes the same steps) */
    pools();
    for (s = 0; s < steps; s++) {
        for (i = 0; i < MAX_FX; i++) {
            Fx* fx = &fxs[i];
            if (!fx_live(fx)) continue;
            /* the joints' world matrices, as GSpartGetTransform has them made (HSD makes one only when it's wanted) */
            model_matrices(fx->model);
            for (n = 0; n < fx->count; n++) {
                void* j = fx->node[n].jobj;
                if (!(U32(j, 0x14) & 0x800000) && (U32(j, 0x14) & 0x40)) HSD_JObjSetupMatrixSub(j);
                fx->node[n].frame = fmatrix((f32(*)[4])((u8*)j + 0x44));
                /* a looping effect goes from the model's start, as PBR's first action starts every node's */
                if (!fx->node[n].framed) {
                    fx->node[n].framed = 1;
                    if (U32(root_def(fx->node[n].file), 0) & 1) start(fx, n);
                }
                if (fx->node[n].root && !emit_update(fx->node[n].root, &fx->node[n].frame, NULL, 1.0f)) {
                    free_emit(fx->node[n].root);
                    fx->node[n].root = NULL;   /* until a key starts it again */
                }
            }
        }
    }
}

/* ---- drawing ---- */
static V3 camRight, camUp;
static u8* lastDef;

static void set_state(u8* file, u8* def)
{
    u32 flags = U32(def, 0), blend = flags & 7;
    u8* tex = NULL;
    s32 two = (flags & 0x02000000) && U32(def, 0x44);
    u32 res = U32(def, 0x54), i, nres = U16(file, 0x0A);
    TexObj obj;
    for (i = 0; i < nres; i++) {
        u8* r = file + 0x10 + 12 * i;
        if (U8(r, 0) == (u8)res && U32(r, 4) == 0) { tex = file + U32(r, 8); break; }
    }
    if (tex) {
        static const u8 gx[16] = { 0 };
        u32 fmt = U32(tex, 8), g;
        (void)gx;
        switch (fmt) {
        case 0x40: g = 0; break;     /* I4 */
        case 0x42: g = 1; break;     /* I8 */
        case 0x41: g = 2; break;     /* IA4 */
        case 0x43: g = 3; break;     /* IA8 */
        case 0x44: g = 4; break;     /* RGB565 */
        case 0x90: g = 5; break;     /* RGB5A3 */
        case 0x45: g = 6; break;     /* RGBA8 */
        case 0xB0: g = 14; break;    /* CMPR */
        default: g = 1; tex = NULL; break;
        }
        if (tex) {
            GXInitTexObj(&obj, tex + U32(tex, 0x28), U16(tex, 0), U16(tex, 2), g, (flags >> 12) & 3, (flags >> 14) & 3, 0);
            GXInitTexObjLOD(&obj, (flags & 0x80) ? 1 : 0, (flags & 0x100) ? 1 : 0, 0.0f, 0.0f, 0.0f, 0, 0, 0);
            GXLoadTexObj(&obj, 0);
        }
    }
    GXSetNumTexGens(tex ? 1 : 0);
    GXSetNumTevStages(two ? 2 : 1);
    /* one colour: colour x texture; two: colour0 x texture + colour1 x (1 - texture); alpha: vertex x texture */
    GXSetTevOrder(0, tex ? 0 : 0xFF, tex ? 0 : 0xFF, 4);
    GXSetTevColorIn(0, 15, tex ? 8 : 12, 10, 15);
    GXSetTevAlphaIn(0, 7, tex ? 4 : 6, 5, 7);
    if (!tex) GXSetTevAlphaIn(0, 7, 7, 7, 5);
    GXSetTevColorOp(0, 0, 0, 0, 1, 0);
    GXSetTevAlphaOp(0, 0, 0, 0, 1, 0);
    if (two) {
        GXSetTevOrder(1, tex ? 0 : 0xFF, tex ? 0 : 0xFF, 5);
        GXSetTevColorIn(1, 10, 15, tex ? 8 : 12, 0);
        GXSetTevAlphaIn(1, 7, 7, 7, 0);
        GXSetTevColorOp(1, 0, 0, 0, 1, 0);
        GXSetTevAlphaOp(1, 0, 0, 0, 1, 0);
        GXSetTevDirect(1);
        GXSetTevSwapMode(1, 0, 0);
    }
    switch (blend) {
    case 0: GXSetBlendMode(1, 4, 1, 0); break;       /* added */
    case 1: GXSetBlendMode(3, 4, 1, 0); break;       /* subtracted */
    case 3: GXSetBlendMode(0, 1, 0, 0); break;       /* opaque */
    default: GXSetBlendMode(1, 4, 5, 0); break;      /* alpha */
    }
    GXSetZMode((flags & 0x04000000) ? 0 : 1, 1, 0);
}

static void draw_part(Part* p, u8* file)
{
    u8* d = p->def;
    u32 flags = U32(d, 0);
    const Frame* fr = p->frozen ? &p->frame : &p->owner->world;
    f32 t = p->life > 0.0f ? 1.0f - p->remaining / p->life : 1.0f;
    V3 c = fpoint(fr, p->p), R = camRight, U = camUp, r2, u2;
    f32 hx = p->hx * CURVE(file, d, 0x14, t), hy = p->hy * CURVE(file, d, 0x18, t);
    f32 angle = (flags & 0x10000) ? F32(d, 0x2C) * CURVE(file, d, 0x3C, t) : p->angle;
    f32 drawn = ((flags & 0x200) ? F32(d, 0x24) : 0.0f) + (p->flip ? -1.0f : 1.0f) * (p->aoff + angle);
    f32 cs = cosf(drawn), sn = sinf(drawn);
    s32 c0[3] = { 255, 255, 255 }, c1[3] = { 255, 255, 255 }, i, a;
    f32 s0, t0, s1, t1;
    if (hx * hx + hy * hy < 1e-12f) return;
    /* the frame's scale along a direction: R (Q (S * (Q^-1 R))) */
#define ALONG(dirv) vdot(dirv, qrot(fr->q, vhad(fr->s, qrot(qconj(fr->q), dirv))))
    if (flags & 0x10) {   /* rotate, then the frame's scale */
        r2 = vadd(vmul(R, cs), vmul(U, sn));
        u2 = vsub(vmul(U, cs), vmul(R, sn));
        R = vmul(r2, ALONG(r2) * hx);
        U = vmul(u2, ALONG(u2) * hy);
    } else {
        f32 sr = ALONG(R) * hx, su = ALONG(U) * hy;
        r2 = vadd(vmul(R, cs), vmul(U, sn));
        u2 = vsub(vmul(U, cs), vmul(R, sn));
        R = vmul(r2, sr);
        U = vmul(u2, su);
    }
#undef ALONG
    colour(file, U32(d, 0x40), t, c0);
    if (flags & 0x02000000) colour(file, U32(d, 0x44), t, c1);
    for (i = 0; i < 3; i++) {
        c0[i] += (s32)((f32)(255 - c0[i]) * p->owner->tint[i] + 0.5f);
        c1[i] += (s32)((f32)(255 - c1[i]) * p->owner->tint[i] + 0.5f);
        if (c0[i] > 255) c0[i] = 255;
        if (c1[i] > 255) c1[i] = 255;
    }
    a = (s32)(255.0f * CURVE(file, d, 0x48, t) * p->owner->alpha + 0.5f);
    a = a < 0 ? 0 : a > 255 ? 255 : a;
    s0 = (f32)(s16)U16(d, 0x4C) / 1024.0f; t0 = (f32)(s16)U16(d, 0x4E) / 1024.0f;
    s1 = (f32)(s16)U16(d, 0x50) / 1024.0f; t1 = (f32)(s16)U16(d, 0x52) / 1024.0f;
    if (lastDef != d) { set_state(file, d); lastDef = d; }
    GXBegin(0x80, 7, 4);
    {
        V3 v;
        v = vadd(vsub(c, R), U);
        GXPosition3f32(v.x, v.y, v.z); GXColor4u8(c0[0], c0[1], c0[2], a); GXColor4u8(c1[0], c1[1], c1[2], a); GXTexCoord2f32(s0, t0);
        v = vadd(vadd(c, R), U);
        GXPosition3f32(v.x, v.y, v.z); GXColor4u8(c0[0], c0[1], c0[2], a); GXColor4u8(c1[0], c1[1], c1[2], a); GXTexCoord2f32(s1, t0);
        v = vsub(vadd(c, R), U);
        GXPosition3f32(v.x, v.y, v.z); GXColor4u8(c0[0], c0[1], c0[2], a); GXColor4u8(c1[0], c1[1], c1[2], a); GXTexCoord2f32(s1, t1);
        v = vsub(vsub(c, R), U);
        GXPosition3f32(v.x, v.y, v.z); GXColor4u8(c0[0], c0[1], c0[2], a); GXColor4u8(c1[0], c1[1], c1[2], a); GXTexCoord2f32(s0, t1);
    }
    GXEnd();
}

static void draw_emit(Emit* e)
{
    u32 k;
    if (U32(e->def, 0) & 0x80000000u) return;
    for (k = 0; k < e->nkids; k++) {
        if (e->kind[k] == 0) {
            Emit* c;
            for (c = (Emit*)e->kids[k]; c; c = c->next) draw_emit(c);
        } else {
            Part* c;
            for (c = (Part*)e->kids[k]; c; c = c->next) draw_part(c, e->file);
        }
    }
}

/* the particle pass's setup, before the first effect drawn with the camera cobj (its viewing matrix) */
static u8 drawing;
static s32 keptAlphaUpdate;
static u32 keptZMode;
static void draw_begin(void* cobj)
{
    f32 vm[3][4];
    drawing = 1;
    /* the game's, put back by draw_done: Battle Revolution's pass turns the alpha update off and the quads aren't
     * depth written, while the game's own particles change neither */
    keptAlphaUpdate = GXPC_GetAlphaUpdate();
    keptZMode = GXPC_GetZMode();
    HSD_CObjGetViewingMtx(cobj, vm);
    camRight = vec3(vm[0][0], vm[0][1], vm[0][2]);
    camUp = vec3(vm[1][0], vm[1][1], vm[1][2]);
    HSD_FogSet(NULL);
    GXLoadPosMtxImm(vm, 0);
    GXSetCurrentMtx(0);
    GXClearVtxDesc();
    GXSetVtxDesc(9, 1);
    GXSetVtxDesc(11, 1);
    GXSetVtxDesc(12, 1);
    GXSetVtxDesc(13, 1);
    GXSetVtxAttrFmt(7, 9, 1, 4, 0);
    GXSetVtxAttrFmt(7, 11, 1, 5, 0);
    GXSetVtxAttrFmt(7, 12, 1, 5, 0);
    GXSetVtxAttrFmt(7, 13, 1, 4, 0);
    GXSetNumChans(2);
    GXSetChanCtrl(4, 0, 0, 1, 0, 0, 2);
    GXSetChanCtrl(5, 0, 0, 1, 0, 0, 2);
    GXSetTexCoordGen2(0, 1, 4, 60, 0, 125);
    GXSetNumIndStages(0);
    GXSetTevDirect(0);
    GXSetTevSwapMode(0, 0, 0);
    GXSetAlphaCompare(7, 0, 0, 7, 0);
    GXSetZCompLoc(1);
    GXSetAlphaUpdate(0);
    GXSetCullMode(0);
    lastDef = NULL;
}

/* one model's effects in the pass */
static void draw_fx(Fx* fx, void* cobj)
{
    u32 n;
    if (!drawing) draw_begin(cobj);
    for (n = 0; n < fx->count; n++)
        if (fx->node[n].root && !fx->node[n].hidden) draw_emit(fx->node[n].root);
}

/* the pass's end: what was set here is the game's to set again. The game sets most of it again itself before its next
 * draw, but not the alpha update and Z mode a copy's clear goes by: a menu draws its Pokemon into a texture and copies
 * it out with a clear, which then left the alpha and depth of every frame before where they were off (the PC's and the
 * summary's Shadow Pokemon trailed black smoke, its own puffs left black edges on the Pokemon) */
static void draw_done(void)
{
    if (drawing) {
        GXSetAlphaUpdate((u8)keptAlphaUpdate);
        GXSetZMode(keptZMode & 1, (keptZMode >> 1) & 7, (keptZMode >> 4) & 1);
        HSD_StateInvalidate(-1);
    }
    drawing = 0;
}
