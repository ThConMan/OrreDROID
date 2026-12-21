/* HD overworld models: a field model drawn with a detailed version of the same character. Retail has two models of most
 * people, a low one for the field and a detailed one for battles, with about twice the triangles and four times the texture
 * area. A battle model can't simply take a field model's place: it has no walking clips, and its joint tree is another
 * shape, so HSD_JObjAddAnimAll would never reach its body. So the detailed mesh moves to the field skeleton instead: the
 * joints, clips and everything the game knows about them stay as they are, and only the mesh changes.
 *
 * Each detailed joint goes to the field joint that moves the same part of the body: the vertices it drives vote, by weight,
 * for the field joints driving the field mesh at those places. Comparing joint positions doesn't work (a clavicle starts at
 * the base of the neck), and one choice per joint keeps a rigid part rigid.
 *
 * What the game can show or hide by itself stays: a hidden mesh, or one a clip switches, keeps its joint and stock mesh.
 *
 * All of this is made from the disc, as no game data ships with the port, the first time the game opens an archive that
 * holds one of these models. colo_disc_overlay() then serves the archive with those entries replaced, so the game loads
 * them as it would the originals. An online player's hero is served the same way (host/online.c). Whatever doesn't look as expected leaves that model as it is. COLO_HD_MODELS=0 turns this
 * off. */
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>

#define MAX_JOINTS 192
#define MAX_ENV_JOINTS 8
#define JOBJ_SKELETON 1u
#define JOBJ_SKELETON_ROOT 2u
#define JOBJ_HIDDEN (1u << 4)
#define JOBJ_NO_MESH (1u << 5 | 1u << 14)      /* a particle or spline joint: the union holds something else */
#define JOBJ_TRSP 0x1D0000u                    /* specular, and the passes a mesh is drawn in */
#define JOBJ_ROOT_TRSP 0x70000000u
#define POBJ_TYPE 0x3000
#define POBJ_ENVELOPE 0x2000
#define HSD_A_J_NODE 11
#define HSD_A_J_BRANCH 12

/* A field model, by file id, and where its detailed version is: a pkx archive's model, or an entry of people_archive */
typedef struct { u32 id; const char* file; u32 entry; } HdModel;
static const HdModel HD_MODELS[] = {
    {0xf30400, "people_archive.fsys", 0xd4e0400},   /* hizuki_b1 */
    {0xf40400, "pkx_hunter_m_a1.fsys", 0},   /* hunter_m_b1 */
    {0xf50400, "pkx_ippan_m_a1.fsys", 0},   /* ippan_m_b1 */
    {0xf60400, "pkx_ippan_f_a1.fsys", 0},   /* ippan_f_b1 */
    {0xf70400, "people_archive.fsys", 0xd1c0400},   /* ken_b1 */
    {0xf80400, "pkx_mania_a1.fsys", 0},   /* mania_b1 */
    {0xf90400, "pkx_sensei_a1.fsys", 0},   /* sensei_b1 */
    {0xfb0400, "pkx_jiji_a_a1.fsys", 0},   /* jiji_a_b1 */
    {0xfd0400, "pkx_baba_a_a1.fsys", 0},   /* baba_a_b1 */
    {0xff0400, "pkx_obo_a1.fsys", 0},   /* obo_b1 */
    {0x1000400, "pkx_ojisan_a1.fsys", 0},   /* ojisan_b1 */
    {0x1020400, "pkx_ojo_a1.fsys", 0},   /* ojo_b1 */
    {0x1030400, "pkx_powalen.fsys", 0},   /* powalen_b1 */
    {0x1040400, "pkx_rider_m_a1.fsys", 0},   /* rider_m_b1 */
    {0x1050400, "pkx_sport_m_a1.fsys", 0},   /* sport_m_b1 */
    {0x1060400, "pkx_traner_f_a1.fsys", 0},   /* traner_f_b1 */
    {0x1070400, "pkx_traner_m_a1.fsys", 0},   /* traner_m_b1 */
    {0x1080400, "pkx_boss555_a1.fsys", 0},   /* boss555_b1 */
    {0x1090400, "pkx_battleyama_a1.fsys", 0},   /* battleyama_b1 */
    {0x10c0400, "pkx_warugaki_a1.fsys", 0},   /* warugaki_b1 */
    {0x10d0400, "pkx_kenkyuin_a1.fsys", 0},   /* kenkyuin_b1 */
    {0x2560400, "pkx_agent_m_a1.fsys", 0},   /* agent_m_b1 */
    {0x2df0400, "pkx_sport_f_a1.fsys", 0},   /* sport_f_b1 */
    {0x2e10400, "pkx_gym_a_a1.fsys", 0},   /* gym_a_b1 */
    {0x2e20400, "pkx_thief_m_a1.fsys", 0},   /* thief_m_b1 */
    {0x2e70400, "pkx_worker_m_a1.fsys", 0},   /* worker_m_b1 */
    {0x2ef0400, "pkx_agent_f_a1.fsys", 0},   /* agent_f_b1 */
    {0x2f00400, "pkx_thief_f_a1.fsys", 0},   /* thief_f_b1 */
    {0x2fe0400, "pkx_rider_f_a1.fsys", 0},   /* rider_f_b1 */
    {0x2ff0400, "pkx_hunter_f_a1.fsys", 0},   /* hunter_f_b1 */
    {0x3000400, "pkx_niku_f_a1.fsys", 0},   /* niku_f_b1 */
    {0x30e0400, "pkx_grandpa_a1.fsys", 0},   /* grandpa_b1 */
    {0x31b0400, "pkx_gym_b_a1.fsys", 0},   /* gym_b_b1 */
    {0x31e0400, "pkx_agb_f_a1.fsys", 0},   /* agb_f_b1 */
    {0x31f0400, "pkx_boss777_a1.fsys", 0},   /* boss777_b1 */
    {0x3200400, "people_archive.fsys", 0x6bc0400},   /* boss_s_b1 */
    {0x3230400, "pkx_gym_c_a1.fsys", 0},   /* gym_c_b1 */
    {0x3240400, "pkx_boss999_a1.fsys", 0},   /* boss999_b1 */
    {0x3270400, "pkx_syotyou_a1.fsys", 0},   /* syotyou_b1 */
    {0x32b0400, "people_archive.fsys", 0x6be0400},   /* snach_zako_b1 */
    {0x5f50400, "pkx_niku_m_a1.fsys", 0},   /* niku_m_b1 */
    {0x6b00400, "pkx_hunter_m_a2.fsys", 0},   /* hunter_m_b2 */
    {0x6b10400, "pkx_hunter_m_a3.fsys", 0},   /* hunter_m_b3 */
    {0x6b40400, "pkx_agent_m_a2.fsys", 0},   /* agent_m_b2 */
    {0x6b50400, "pkx_agent_m_a3.fsys", 0},   /* agent_m_b3 */
    {0x6b60400, "pkx_agent_m_a4.fsys", 0},   /* agent_m_b4 */
    {0x6c40400, "pkx_gym_a_a3.fsys", 0},   /* gym_a_b3 */
    {0x6cc0400, "pkx_gym_a_a2.fsys", 0},   /* gym_a_b2 */
    {0x6ce0400, "pkx_agent_m_a5.fsys", 0},   /* agent_m_b5 */
    {0x6d40400, "pkx_thief_m_a2.fsys", 0},   /* thief_m_b2 */
    {0xc550400, "people_archive.fsys", 0xc560400},   /* rider_m_b2 */
    {0xc7e0400, "pkx_hunter_f_a2.fsys", 0},   /* hunter_f_b2 */
    {0xc7f0400, "pkx_hunter_f_a3.fsys", 0},   /* hunter_f_b3 */
    {0xd190400, "pkx_niku_m_a3.fsys", 0},   /* niku_m_b3 */
    {0xd220400, "pkx_agb_m_a1.fsys", 0},   /* agb_m_b1 */
    {0xd230400, "pkx_gym_c_a2.fsys", 0},   /* gym_c_b2 */
    {0xd260400, "pkx_akami_f_a1.fsys", 0},   /* akami_f_b1 */
    {0xd270400, "pkx_akami_m_a1.fsys", 0},   /* akami_m_b1 */
    {0xd280400, "pkx_gym_b_a3.fsys", 0},   /* gym_b_b3 */
    {0xd480400, "pkx_agent_m_a6.fsys", 0},   /* agent_m_b6 */
    {0xd490400, "pkx_grandpa_a2.fsys", 0},   /* grandpa_b2 */
    {0xd4a0400, "pkx_grandpa_a3.fsys", 0},   /* grandpa_b3 */
    {0xd4b0400, "pkx_niku_m_a2.fsys", 0},   /* niku_m_b2 */
    {0xd4c0400, "pkx_niku_m_a4.fsys", 0},   /* niku_m_b4 */
    {0xd4d0400, "pkx_thief_f_a2.fsys", 0},   /* thief_f_b2 */
    {0xd4f0400, "pkx_gym_a_a4.fsys", 0},   /* gym_a_b4 */
    {0xd500400, "pkx_obo_a4.fsys", 0},   /* obo_b4 */
    {0xd510400, "pkx_ojo_a4.fsys", 0},   /* ojo_b4 */
    {0xd520400, "pkx_thief_m_a3.fsys", 0},   /* thief_m_b3 */
    {0xd530400, "pkx_gym_b_a2.fsys", 0},   /* gym_b_b2 */
    {0x10b70400, "people_archive.fsys", 0xd240400},   /* snach_zako_b2 */
    {0x10b80400, "people_archive.fsys", 0xd290400},   /* snach_zako_b3 */
};
#define NMODELS (sizeof HD_MODELS / sizeof *HD_MODELS)

static u32 be32p(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16p(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static void put_be32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static void put_bef(u8* p, f32 f) { u32 v; memcpy(&v, &f, 4); put_be32(p, v); }

/* ---- a .dat, read-only: its joints in the order the engine walks them */
typedef struct { u32 off, flags, dobj; s32 parent; int has_inv; double inv[12], world[12]; } Joint;
typedef struct {
    const u8* d; u32 ds, rc, rn, en;     /* data, its size, and the header's counts */
    const u8* rel; const u8* tail; u32 tail_n;
    u32 scene, set; Joint j[MAX_JOINTS]; int nj; int bad;
} Dat;

static u32 D32(Dat* m, u32 o) { if (o > m->ds || m->ds - o < 4) { m->bad = 1; return 0; } return be32p(m->d + o); }
static u16 D16(Dat* m, u32 o) { if (o > m->ds || m->ds - o < 2) { m->bad = 1; return 0; } return be16p(m->d + o); }
static u8 D8(Dat* m, u32 o) { if (o >= m->ds) { m->bad = 1; return 0; } return m->d[o]; }
static f32 DF(Dat* m, u32 o) { u32 v = D32(m, o); f32 f; memcpy(&f, &v, 4); return f; }

/* 3x4 row-major */
static void mul_affine(const double* a, const double* b, double* o)
{
    double r[12];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 4; k++)
            r[i * 4 + k] = a[i * 4] * b[k] + a[i * 4 + 1] * b[4 + k] + a[i * 4 + 2] * b[8 + k] + (k == 3 ? a[i * 4 + 3] : 0);
    memcpy(o, r, sizeof r);
}
static void inv_affine(const double* m, double* o)
{
    double a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    double A = e * i - f * h, B = c * h - b * i, C = b * f - c * e, D = f * g - d * i, E = a * i - c * g, F = c * d - a * f;
    double G_ = d * h - e * g, H = b * g - a * h, I = a * e - b * d, det = a * A + b * D + c * G_;
    o[0] = A / det; o[1] = B / det; o[2] = C / det; o[4] = D / det; o[5] = E / det; o[6] = F / det; o[8] = G_ / det; o[9] = H / det; o[10] = I / det;
    for (int r = 0; r < 3; r++) o[r * 4 + 3] = -(o[r * 4] * m[3] + o[r * 4 + 1] * m[7] + o[r * 4 + 2] * m[11]);
}
static void xform(const double* m, const double* p, double* o)
{
    double r[3];
    for (int i = 0; i < 3; i++) r[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
    memcpy(o, r, sizeof r);
}
/* a normal through a matrix m is the inverse transpose of m; `inv` here is the inverse of m */
static void normal_by_inverse(const double* inv, const double* n, double* o)
{
    double r[3];
    for (int i = 0; i < 3; i++) r[i] = inv[i] * n[0] + inv[4 + i] * n[1] + inv[8 + i] * n[2];
    double l = sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (l > 1e-9) for (int i = 0; i < 3; i++) r[i] /= l;
    memcpy(o, r, sizeof r);
}
static void rest_local(Dat* m, u32 o, double* out)   /* T * Rz * Ry * Rx * S, as HSD_JObjSetupMatrix */
{
    double rx = DF(m, o + 0x14), ry = DF(m, o + 0x18), rz = DF(m, o + 0x1C), s[3] = {DF(m, o + 0x20), DF(m, o + 0x24), DF(m, o + 0x28)};
    double cx = cos(rx), sx = sin(rx), cy = cos(ry), sy = sin(ry), cz = cos(rz), sz = sin(rz);
    double R[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx, sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx, -sy, cy * sx, cy * cx};
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) out[i * 4 + k] = R[i * 3 + k] * s[k];
        out[i * 4 + 3] = DF(m, o + 0x2C + 4 * (u32)i);
    }
}

static void walk_joint(Dat* m, u32 o, s32 parent)
{
    for (; o && !m->bad; o = D32(m, o + 0xC)) {
        if (m->nj == MAX_JOINTS) { m->bad = 1; return; }
        s32 i = m->nj++;
        Joint* j = &m->j[i];
        j->off = o; j->parent = parent; j->flags = D32(m, o + 4); j->dobj = j->flags & JOBJ_NO_MESH ? 0 : D32(m, o + 0x10);
        u32 inv = D32(m, o + 0x38);
        j->has_inv = inv != 0;
        for (int k = 0; inv && k < 12; k++) j->inv[k] = DF(m, inv + 4 * k);
        double l[12]; rest_local(m, o, l);
        if (parent < 0) memcpy(j->world, l, sizeof l); else mul_affine(m->j[parent].world, l, j->world);
        walk_joint(m, D32(m, o + 8), i);
    }
}

static int dat_open(Dat* m, const u8* x, u32 n)
{
    memset(m, 0, sizeof *m);
    if (n < 0x20) return 0;
    u32 fs = be32p(x), ds = be32p(x + 4), rc = be32p(x + 8), rn = be32p(x + 12), en = be32p(x + 16);
    if (fs > n || ds > fs - 0x20 || rc > (fs - 0x20 - ds) / 4 || rn != 1 || en != 0) return 0;
    m->d = x + 0x20; m->ds = ds; m->rc = rc; m->rn = rn; m->en = en;
    m->rel = m->d + ds; m->tail = m->rel + rc * 4; m->tail_n = fs - 0x20 - ds - rc * 4;
    if (m->tail_n < 8) return 0;
    m->scene = be32p(m->tail);
    u32 sets = D32(m, m->scene);
    m->set = sets ? D32(m, sets) : 0;
    if (!m->set) return 0;
    walk_joint(m, D32(m, m->set), -1);
    return !m->bad && m->nj > 1;
}

/* the joint's bind matrix */
static void bind_of(const Joint* j, double* o) { if (j->has_inv) inv_affine(j->inv, o); else memcpy(o, j->world, sizeof j->world); }

/* _HSD_mkEnvelopeModelNodeMtx at rest: 0 if the owner is a skeleton root, which needs no correction */
static int envelope_right(const Dat* m, int owner, double* r)
{
    const Joint* j = &m->j[owner];
    if (j->flags & JOBJ_SKELETON_ROOT) return 0;
    int x = owner;
    while (x >= 0 && !(m->j[x].flags & (JOBJ_SKELETON | JOBJ_SKELETON_ROOT))) x = m->j[x].parent;
    if (x < 0) { static const double id[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; memcpy(r, id, sizeof id); return 1; }
    if (x == owner) { inv_affine(j->inv, r); return 1; }
    double b[12], c[12];
    if (m->j[x].flags & JOBJ_SKELETON_ROOT) memcpy(b, m->j[x].world, sizeof b); else mul_affine(m->j[x].world, m->j[x].inv, b);
    inv_affine(b, c); mul_affine(c, j->world, r);
    return 1;
}

/* ---- a mesh, in bind space */
typedef struct { int n; u8 j[MAX_ENV_JOINTS]; f32 w[MAX_ENV_JOINTS]; } Env;   /* joints in rising order */
typedef struct { double p[3], n[3]; f32 uv[2][2]; u8 clr[4]; int env; } Vert;
typedef struct { u32 mobj; u16 flags; int joint, has_n, has_clr, has_uv[2], texmtx, on_kept; Vert* v; int nv; int (*t)[3]; int nt; } Prim;
typedef struct { Env* env; int nenv; Prim* prim; int nprim; } Mesh;

static void mesh_free(Mesh* m)
{
    for (int i = 0; i < m->nprim; i++) { free(m->prim[i].v); free(m->prim[i].t); }
    free(m->prim); free(m->env); memset(m, 0, sizeof *m);
}
static int env_index(Mesh* mesh, const Env* e)
{
    for (int i = 0; i < mesh->nenv; i++) if (!memcmp(&mesh->env[i], e, sizeof *e)) return i;
    mesh->env = realloc(mesh->env, sizeof(Env) * (size_t)(mesh->nenv + 1));
    mesh->env[mesh->nenv] = *e;
    return mesh->nenv++;
}

typedef struct { u32 a, type, cnt, comp, stride, base; } Attr;
static u32 attr_index(Dat* m, const Attr* a, u32* p)
{
    u32 v;
    if (a->type == 2) v = D8(m, *p), *p += 1; else v = D16(m, *p), *p += 2;
    return v;
}

static int read_pobj(Dat* m, Mesh* mesh, u32 o, u32 mobj, int joint)
{
    u32 desc = D32(m, o + 8), disp = D32(m, o + 0x10), list = D32(m, o + 0x14);
    u16 flags = D16(m, o + 0xC), ndisp = D16(m, o + 0xE);
    int envelope = (flags & POBJ_TYPE) == POBJ_ENVELOPE;
    if ((flags & POBJ_TYPE) && !envelope) return 0;   /* a shape animation's */
    Attr at[8]; int na = 0, pos = -1, nrm = -1, clr = -1, uv[2] = {-1, -1}, pn = -1, tm = -1;
    for (u32 p = desc; D32(m, p) != 0xFF; p += 0x18) {
        if (na == 8 || m->bad) return 0;
        Attr a = {D32(m, p), D32(m, p + 4), D32(m, p + 8), D32(m, p + 12), D16(m, p + 0x12), D32(m, p + 0x14)};
        int indexed = a.type == 2 || a.type == 3;
        if (a.a == 0 && a.type == 1) pn = na;
        else if (a.a == 1 && a.type == 1) tm = na;
        else if (a.a == 9 && indexed && a.cnt == 1 && a.comp == 4 && a.stride == 12) pos = na;
        else if (a.a == 0xA && indexed && a.cnt == 0 && a.comp == 4 && a.stride == 12) nrm = na;
        else if (a.a == 0xB && indexed && a.comp == 5 && a.stride == 4) clr = na;
        else if ((a.a == 0xD || a.a == 0xE) && indexed && a.cnt == 1 && a.comp == 4 && a.stride == 8) uv[a.a - 0xD] = na;
        else return 0;
        at[na++] = a;
    }
    if (pos < 0) return 0;
    /* the envelopes, or the joint for a rigid polygon object */
    static Env raw[32]; int nraw = 0;
    if (envelope && list) {
        for (u32 q = list; D32(m, q); q += 4) {
            if (nraw == 32) return 0;
            Env* e = &raw[nraw++];
            memset(e, 0, sizeof *e);
            for (u32 l = D32(m, q); D32(m, l); l += 8) {
                int found = -1; u32 jo = D32(m, l);
                for (int i = 0; i < m->nj; i++) if (m->j[i].off == jo) found = i;
                if (found < 0 || e->n == MAX_ENV_JOINTS) return 0;
                e->j[e->n] = (u8)found; e->w[e->n++] = DF(m, l + 4);
            }
            if (!e->n) return 0;
        }
    }
    if (!nraw) { memset(&raw[0], 0, sizeof raw[0]); raw[0].n = 1; raw[0].j[0] = (u8)joint; raw[0].w[0] = 1; nraw = 1; }
    double right[12]; int has_right = envelope && envelope_right(m, joint, right);
    double right_inv[12]; if (has_right) inv_affine(right, right_inv);
    mesh->prim = realloc(mesh->prim, sizeof(Prim) * (size_t)(mesh->nprim + 1));
    Prim* pr = &mesh->prim[mesh->nprim++];
    memset(pr, 0, sizeof *pr);
    pr->mobj = mobj; pr->flags = flags; pr->joint = joint; pr->has_n = nrm >= 0; pr->has_clr = clr >= 0;
    pr->has_uv[0] = uv[0] >= 0; pr->has_uv[1] = uv[1] >= 0;
    pr->texmtx = tm >= 0 || uv[0] < 0;    /* no coordinates: it's made from the normal, through a matrix per slot */
    u32 p = disp, end = disp + (u32)ndisp * 32;
    while (p < end && !m->bad) {
        u8 op = D8(m, p);
        if (!op) break;
        u32 prim = op & 0xF8, n = D16(m, p + 1), base = (u32)pr->nv;
        p += 3;
        pr->v = realloc(pr->v, sizeof(Vert) * (size_t)(pr->nv + (int)n));
        for (u32 i = 0; i < n; i++) {
            u32 slot = 0, idx[8] = {0};
            for (int a = 0; a < na; a++) {
                if (a == pn) slot = (u32)D8(m, p++) / 3;
                else if (a == tm) p++;
                else idx[a] = attr_index(m, &at[a], &p);
            }
            if (slot >= (u32)nraw) return 0;
            const Env* e = &raw[slot];
            Vert* v = &pr->v[pr->nv++];
            memset(v, 0, sizeof *v);
            double rp[3], rn[3] = {0, 1, 0};
            for (int k = 0; k < 3; k++) rp[k] = DF(m, at[pos].base + idx[pos] * 12 + 4 * (u32)k);
            if (nrm >= 0) for (int k = 0; k < 3; k++) rn[k] = DF(m, at[nrm].base + idx[nrm] * 12 + 4 * (u32)k);
            /* SetupEnvelopeModelMtx: a weight of 1 is in the joint's space under a skeleton root; anything else is in
             * bind space, then corrected for an owner that isn't one */
            if (has_right) { xform(right, rp, v->p); normal_by_inverse(right_inv, rn, v->n); }
            else if (e->n == 1 && e->w[0] >= 1.0f) {
                double b[12], bi[12];
                bind_of(&m->j[e->j[0]], b); inv_affine(b, bi);
                xform(b, rp, v->p); normal_by_inverse(bi, rn, v->n);
            } else {
                static const double id[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
                memcpy(v->p, rp, sizeof rp); normal_by_inverse(id, rn, v->n);
            }
            for (int s = 0; s < 2; s++) if (uv[s] >= 0) {
                v->uv[s][0] = DF(m, at[uv[s]].base + idx[uv[s]] * 8);
                v->uv[s][1] = DF(m, at[uv[s]].base + idx[uv[s]] * 8 + 4);
            }
            if (clr >= 0) for (int k = 0; k < 4; k++) v->clr[k] = D8(m, at[clr].base + idx[clr] * 4 + (u32)k);
            v->env = env_index(mesh, e);
        }
        /* to triangles, each kept to the winding its primitive gives it */
        int cnt = prim == 0x90 ? (int)n / 3 : prim == 0x98 || prim == 0xA0 ? (int)n - 2 : prim == 0x80 ? (int)n / 2 : -1;
        if (cnt < 0) return 0;
        pr->t = realloc(pr->t, sizeof(int[3]) * (size_t)(pr->nt + cnt));
        for (int i = 0; i < cnt; i++) {
            int* t = pr->t[pr->nt++], b = (int)base;
            if (prim == 0x90) { t[0] = b + 3 * i; t[1] = b + 3 * i + 1; t[2] = b + 3 * i + 2; }
            else if (prim == 0x98) { t[0] = b + i + (i & 1); t[1] = b + i + 1 - (i & 1); t[2] = b + i + 2; }
            else if (prim == 0xA0) { t[0] = b; t[1] = b + i + 1; t[2] = b + i + 2; }
            else { int q = b + (i / 2) * 4; t[0] = q; t[1] = q + 1 + (i & 1); t[2] = q + 2 + (i & 1); }
        }
    }
    return !m->bad;
}

/* the mesh shown when nothing has been hidden or revealed */
static int read_mesh(Dat* m, Mesh* mesh)
{
    for (int j = 0; j < m->nj; j++) {
        if (m->j[j].flags & JOBJ_HIDDEN) continue;
        for (u32 d = m->j[j].dobj; d; d = D32(m, d + 4)) {
            if (m->bad) return 0;
            for (u32 p = D32(m, d + 0xC); p; p = D32(m, p + 4)) if (!read_pobj(m, mesh, p, D32(m, d + 8), j)) return 0;
        }
    }
    return mesh->nprim > 0 && !m->bad;
}

/* Joints a clip shows or hides: an AnimJoint tree has the joint tree's shape */
static void toggled_walk(Dat* m, u32 aj, int* j, u8* out)
{
    for (; aj && !m->bad; aj = D32(m, aj + 4)) {
        int me = (*j)++;
        u32 ao = D32(m, aj + 8);
        for (u32 f = ao ? D32(m, ao + 8) : 0; f; f = D32(m, f)) {
            u8 type = D8(m, f + 12);
            if ((type == HSD_A_J_NODE || type == HSD_A_J_BRANCH) && me < MAX_JOINTS) out[me] = 1;
        }
        toggled_walk(m, D32(m, aj), j, out);
    }
}
static void toggled_joints(Dat* m, u8* out)
{
    u32 sets = D32(m, m->set + 4);
    for (u32 i = 0; sets && D32(m, sets + 4 * i); i++) { int j = 0; toggled_walk(m, D32(m, sets + 4 * i), &j, out); }
}

/* ---- each high joint -> the field joint moving the same part of the body. on_kept counts the vertices of a high polygon
 * object closest to a mesh the field model keeps. */
static int vote_joints(const Mesh* low, Mesh* high, int* map, const u8* keep)
{
    int nl = 0;
    for (int i = 0; i < low->nprim; i++) nl += low->prim[i].nv;
    const Vert** lv = malloc(sizeof(Vert*) * (size_t)nl);
    u8* lkept = malloc((size_t)nl);
    int q = 0; double ylo = 1e30, yhi = -1e30;
    for (int i = 0; i < low->nprim; i++)
        for (int k = 0; k < low->prim[i].nv; k++) {
            const Vert* v = &low->prim[i].v[k]; lkept[q] = keep[low->prim[i].joint]; lv[q++] = v;
            if (v->p[1] < ylo) ylo = v->p[1];
            if (v->p[1] > yhi) yhi = v->p[1];
        }
    double height = yhi - ylo;
    static double votes[MAX_JOINTS][MAX_JOINTS];
    memset(votes, 0, sizeof votes);
    int kn = nl < 4 ? nl : 4;
    for (int i = 0; i < high->nprim; i++)
        for (int k = 0; k < high->prim[i].nv; k++) {
            const Vert* v = &high->prim[i].v[k];
            double best[4] = {1e30, 1e30, 1e30, 1e30}; int who[4] = {0, 0, 0, 0};
            for (int c = 0; c < nl; c++) {
                double dx = lv[c]->p[0] - v->p[0], dy = lv[c]->p[1] - v->p[1], dz = lv[c]->p[2] - v->p[2], d = dx * dx + dy * dy + dz * dz;
                if (d >= best[kn - 1]) continue;
                int s = kn - 1;
                while (s > 0 && best[s - 1] > d) { best[s] = best[s - 1]; who[s] = who[s - 1]; s--; }
                best[s] = d; who[s] = c;
            }
            high->prim[i].on_kept += lkept[who[0]];
            const Env* he = &high->env[v->env];
            for (int a = 0; a < he->n; a++)
                for (int s = 0; s < kn; s++) {
                    double c = he->w[a] / (sqrt(best[s]) / height + .01);
                    const Env* le = &low->env[lv[who[s]]->env];
                    for (int b = 0; b < le->n; b++) votes[he->j[a]][le->j[b]] += c * le->w[b];
                }
        }
    free(lv); free(lkept);
    for (int h = 0; h < MAX_JOINTS; h++) {
        map[h] = -1; double top = 0;
        for (int l = 0; l < MAX_JOINTS; l++) if (votes[h][l] > top) { top = votes[h][l]; map[h] = l; }
    }
    return 1;
}

/* a high envelope on the field joints. The engine blends through inverse bind matrices, so a joint without one can only
 * carry a vertex alone. */
static int map_env(const Env* he, const int* map, const Dat* field, Env* out)
{
    double w[MAX_JOINTS] = {0}, total = 0, kept = 0;
    for (int i = 0; i < he->n; i++) {
        if (map[he->j[i]] < 0) return 0;
        w[map[he->j[i]]] += he->w[i]; total += he->w[i];
    }
    memset(out, 0, sizeof *out);
    for (int b = 0; b < MAX_JOINTS; b++) if (w[b] / total >= .02) kept += w[b];   /* a trace of a joint only costs a matrix slot */
    for (int b = 0; b < MAX_JOINTS; b++) if (w[b] / total >= .02) {
        if (out->n == MAX_ENV_JOINTS) return 0;
        out->j[out->n] = (u8)b; out->w[out->n++] = (f32)(floor(w[b] / kept * 1000 + .5) / 1000);
    }
    if (!out->n) return 0;
    int missing = 0, top = 0;
    for (int i = 0; i < out->n; i++) { missing |= !field->j[out->j[i]].has_inv; if (out->w[i] > out->w[top]) top = i; }
    if (out->n > 1 && missing) { u8 j = out->j[top]; memset(out, 0, sizeof *out); out->n = 1; out->j[0] = j; out->w[0] = 1; }
    return 1;
}

/* ---- the new file */
typedef struct { u8* d; u32 n, cap; u32* rel; u32 nrel, relcap; } Out;
static void reserve(Out* o, u32 n)
{
    if (o->n + n <= o->cap) return;
    while (o->n + n > o->cap) o->cap = o->cap ? o->cap * 2 : 1 << 18;
    o->d = realloc(o->d, o->cap);
}
static void pad_to(Out* o, u32 align, u32 residue)
{
    u32 k = (residue + align - o->n % align) % align;
    if (!k) return;
    reserve(o, k); memset(o->d + o->n, 0, k); o->n += k;
}
static u32 put(Out* o, const void* p, u32 n, u32 align)
{
    pad_to(o, align, 0);
    u32 at = o->n;
    reserve(o, n); memcpy(o->d + at, p, n); o->n += n;
    return at;
}
static void add_rel(Out* o, u32 at)
{
    if (o->nrel == o->relcap) { o->relcap = o->relcap ? o->relcap * 2 : 4096; o->rel = realloc(o->rel, sizeof(u32) * o->relcap); }
    o->rel[o->nrel++] = at;
}
static void ptr(Out* o, u32 at, u32 target) { put_be32(o->d + at, target); add_rel(o, at); }

static int cmp_u32(const void* a, const void* b) { u32 x = *(const u32*)a, y = *(const u32*)b; return x < y ? -1 : x > y; }

/* Copies what can be reached from `roots` into `o`: a block runs from one pointer target to the next, and the pointers
 * in a kept block keep the blocks they name. Blocks stay in file order, so ones that touched still touch, and each keeps
 * its place modulo 32 for what must stay aligned. The pointers at `skip` aren't followed, and come out null. */
typedef struct { u32* t; u32* to; u8* keep; u32 n; } Blocks;
static u32 block_of(const Blocks* b, u32 off)
{
    u32 lo = 0, hi = b->n;
    while (hi - lo > 1) { u32 mid = (lo + hi) / 2; if (b->t[mid] <= off) lo = mid; else hi = mid; }
    return lo;
}
static u32 map_off(const Blocks* b, u32 off) { u32 i = block_of(b, off); return b->to[i] + (off - b->t[i]); }
static int skipped(const u32* skip, int nskip, u32 at) { for (int i = 0; i < nskip; i++) if (skip[i] == at) return 1; return 0; }

static int copy_reachable(Dat* m, Out* o, Blocks* b, const u32* roots, u32 nroots, const u32* skip, int nskip)
{
    u32* rel = malloc(sizeof(u32) * (m->rc + 1));
    u32* t = malloc(sizeof(u32) * (m->rc + nroots + 2));
    u32 nt = 0;
    t[nt++] = 0;
    for (u32 i = 0; i < m->rc; i++) {
        rel[i] = be32p(m->rel + 4 * i);
        if (rel[i] > m->ds - 4) { m->bad = 1; break; }
        u32 v = be32p(m->d + rel[i]);
        if (v >= m->ds) { m->bad = 1; break; }
        t[nt++] = v;
    }
    for (u32 i = 0; i < nroots; i++) t[nt++] = roots[i];
    if (m->bad) { free(rel); free(t); return 0; }
    qsort(rel, m->rc, 4, cmp_u32);
    qsort(t, nt, 4, cmp_u32);
    u32 u = 0;
    for (u32 i = 0; i < nt; i++) if (!u || t[i] != t[u - 1]) t[u++] = t[i];
    b->t = t; b->n = u; b->keep = calloc(u, 1); b->to = calloc(u, 4);
    u32* stack = malloc(sizeof(u32) * (u + nroots + 1)); u32 sp = 0;
    for (u32 i = 0; i < nroots; i++) { u32 k = block_of(b, roots[i]); if (!b->keep[k]) { b->keep[k] = 1; stack[sp++] = k; } }
    while (sp) {
        u32 k = stack[--sp], s = t[k], e = k + 1 < u ? t[k + 1] : m->ds;
        u32 lo = 0, hi = m->rc;
        while (lo < hi) { u32 mid = (lo + hi) / 2; if (rel[mid] < s) lo = mid + 1; else hi = mid; }
        for (; lo < m->rc && rel[lo] < e; lo++) {
            if (skipped(skip, nskip, rel[lo])) continue;
            u32 c = block_of(b, be32p(m->d + rel[lo]));
            if (!b->keep[c]) { b->keep[c] = 1; stack[sp++] = c; }
        }
    }
    free(stack);
    for (u32 k = 0; k < u; k++) {
        if (!b->keep[k]) continue;
        u32 s = t[k], e = k + 1 < u ? t[k + 1] : m->ds;
        if (!k || !b->keep[k - 1]) pad_to(o, 32, s % 32);
        b->to[k] = o->n;
        reserve(o, e - s); memcpy(o->d + o->n, m->d + s, e - s); o->n += e - s;
    }
    for (u32 i = 0; i < m->rc; i++) {
        u32 k = block_of(b, rel[i]);
        if (!b->keep[k]) continue;
        u32 at = map_off(b, rel[i]);
        if (skipped(skip, nskip, rel[i])) put_be32(o->d + at, 0);
        else ptr(o, at, map_off(b, be32p(m->d + rel[i])));
    }
    free(rel);
    return 1;
}

static void put_attr(u8* p, u32 a, u32 type, u32 cnt, u32 comp, u32 stride, u32 base)
{
    put_be32(p, a); put_be32(p + 4, type); put_be32(p + 8, cnt); put_be32(p + 12, comp);
    p[0x10] = p[0x11] = 0; p[0x12] = (u8)(stride >> 8); p[0x13] = (u8)stride;
    put_be32(p + 0x14, base);
}

static u32 put_floats(Out* o, u8* buf, const f32* src, int n, int per, int step)
{
    for (int i = 0; i < n; i++) for (int k = 0; k < per; k++) put_bef(buf + (i * per + k) * 4, src[i * step + k]);
    return put(o, buf, (u32)(n * per * 4), 32);
}

typedef struct { const Mesh* mesh; const Env* env; const Dat* field; const Blocks* fb; double (*inv)[12]; } Emit;

/* One polygon object of the given triangles, with up to 10 envelopes (SetupEnvelopeModelMtx loads no more): slots[env] is
 * an envelope's place in it, slot_env the reverse. Under a skeleton root a weight of 1 is in the joint's space. */
static u32 emit_pobj(Out* o, const Emit* em, const Prim* pr, const int* map_of, const int (*tris)[3], int count, const int* slots, const int* slot_env, int nslots)
{
    int cap = count * 3;
    f32* pos = malloc(sizeof(f32) * 3 * (size_t)cap); f32* nrm = malloc(sizeof(f32) * 3 * (size_t)cap);
    f32* uv = malloc(sizeof(f32) * 4 * (size_t)cap); u8* clr = malloc(4 * (size_t)cap);
    int* key = malloc(sizeof(int) * (size_t)cap);
    int nv = 0;
    int n_idx = 1 + pr->has_n + pr->has_clr + pr->has_uv[0] + pr->has_uv[1];
    u32 stride = 1 + (pr->texmtx ? 1 : 0) + 2 * (u32)n_idx;
    u32 dl_n = 3 + (u32)cap * stride, dl_pad = (dl_n + 31) & ~31u;
    u8* dl = calloc(dl_pad, 1); u32 q = 3;
    dl[0] = 0x90; dl[1] = (u8)(cap >> 8); dl[2] = (u8)cap;
    for (int t = 0; t < count; t++) {
        for (int c = 0; c < 3; c++) {
            const Vert* v = &pr->v[tris[t][c]];
            int env = map_of[v->env];
            const Env* e = &em->env[env];
            double p[3], n[3];
            if (e->n == 1) {
                const double* inv = em->inv[e->j[0]];
                double b[12]; inv_affine(inv, b);
                xform(inv, v->p, p); normal_by_inverse(b, v->n, n);
            } else { memcpy(p, v->p, sizeof p); memcpy(n, v->n, sizeof n); }
            f32 fp[3] = {(f32)p[0], (f32)p[1], (f32)p[2]}, fn[3] = {(f32)n[0], (f32)n[1], (f32)n[2]};
            int idx = -1;
            for (int i = 0; i < nv; i++)
                if (key[i] == env && !memcmp(pos + 3 * i, fp, sizeof fp) && !memcmp(nrm + 3 * i, fn, sizeof fn) &&
                    !memcmp(uv + 4 * i, v->uv, 16) && !memcmp(clr + 4 * i, v->clr, 4)) { idx = i; break; }
            if (idx < 0) {
                idx = nv++;
                memcpy(pos + 3 * idx, fp, sizeof fp); memcpy(nrm + 3 * idx, fn, sizeof fn); memcpy(uv + 4 * idx, v->uv, 16);
                memcpy(clr + 4 * idx, v->clr, 4); key[idx] = env;
            }
            int slot = slots[env];
            dl[q++] = (u8)(slot * 3);
            if (pr->texmtx) dl[q++] = (u8)(30 + slot * 3);
            for (int k = 0; k < n_idx; k++) { dl[q++] = (u8)(idx >> 8); dl[q++] = (u8)idx; }
        }
    }
    u8* buf = malloc((size_t)nv * 12 + 16);
    u32 o_pos = put_floats(o, buf, pos, nv, 3, 3), o_nrm = pr->has_n ? put_floats(o, buf, nrm, nv, 3, 3) : 0;
    u32 o_clr = pr->has_clr ? put(o, clr, (u32)nv * 4, 32) : 0;
    u32 o_uv0 = pr->has_uv[0] ? put_floats(o, buf, uv, nv, 2, 4) : 0, o_uv1 = pr->has_uv[1] ? put_floats(o, buf, uv + 2, nv, 2, 4) : 0;
    u32 o_dl = put(o, dl, dl_pad, 32);
    u8 desc[8 * 0x18]; int nd = 0, base_at[5], nb = 0;
    put_attr(desc + 0x18 * nd++, 0, 1, 0, 4, 0, 0);
    if (pr->texmtx) put_attr(desc + 0x18 * nd++, 1, 1, 0, 4, 0, 0);
    base_at[nb++] = 0x18 * nd + 0x14; put_attr(desc + 0x18 * nd++, 9, 3, 1, 4, 12, o_pos);
    if (pr->has_n) { base_at[nb++] = 0x18 * nd + 0x14; put_attr(desc + 0x18 * nd++, 0xA, 3, 0, 4, 12, o_nrm); }
    if (pr->has_clr) { base_at[nb++] = 0x18 * nd + 0x14; put_attr(desc + 0x18 * nd++, 0xB, 3, 1, 5, 4, o_clr); }
    if (pr->has_uv[0]) { base_at[nb++] = 0x18 * nd + 0x14; put_attr(desc + 0x18 * nd++, 0xD, 3, 1, 4, 8, o_uv0); }
    if (pr->has_uv[1]) { base_at[nb++] = 0x18 * nd + 0x14; put_attr(desc + 0x18 * nd++, 0xE, 3, 1, 4, 8, o_uv1); }
    put_attr(desc + 0x18 * nd++, 0xFF, 0, 0, 0, 0, 0);
    u32 o_desc = put(o, desc, (u32)(0x18 * nd), 4);
    for (int i = 0; i < nb; i++) add_rel(o, o_desc + (u32)base_at[i]);
    u32 lists[10];
    for (int s = 0; s < nslots; s++) {
        const Env* e = &em->env[slot_env[s]];
        u8 b8[(MAX_ENV_JOINTS + 1) * 8]; memset(b8, 0, sizeof b8);
        for (int i = 0; i < e->n; i++) { put_be32(b8 + 8 * i, map_off(em->fb, em->field->j[e->j[i]].off)); put_bef(b8 + 8 * i + 4, e->w[i]); }
        lists[s] = put(o, b8, (u32)(e->n + 1) * 8, 4);
        for (int i = 0; i < e->n; i++) add_rel(o, lists[s] + 8 * (u32)i);
    }
    u8 lst[11 * 4]; memset(lst, 0, sizeof lst);
    for (int s = 0; s < nslots; s++) put_be32(lst + 4 * s, lists[s]);
    u32 o_list = put(o, lst, (u32)(nslots + 1) * 4, 4);
    for (int s = 0; s < nslots; s++) add_rel(o, o_list + 4 * (u32)s);
    u16 flags = (u16)((pr->flags & ~POBJ_TYPE) | POBJ_ENVELOPE);
    u8 po[0x18]; memset(po, 0, sizeof po);
    put_be32(po + 8, o_desc); po[0xC] = (u8)(flags >> 8); po[0xD] = (u8)flags; po[0xE] = (u8)((dl_pad / 32) >> 8); po[0xF] = (u8)(dl_pad / 32);
    put_be32(po + 0x10, o_dl); put_be32(po + 0x14, o_list);
    u32 o_p = put(o, po, sizeof po, 4);
    add_rel(o, o_p + 8); add_rel(o, o_p + 0x10); add_rel(o, o_p + 0x14);
    free(pos); free(nrm); free(uv); free(clr); free(key); free(dl); free(buf);
    return o_p;
}

/* The field model's joints and clips, with the detailed model's mesh and materials. NULL if either isn't as expected. */
static u8* build_field_model(const u8* field_x, u32 field_n, const u8* high_x, u32 high_n, u32* out_n)
{
    static Dat field, high;
    static int map[MAX_JOINTS];
    static double field_inv[MAX_JOINTS][12];
    Mesh low, hm; memset(&low, 0, sizeof low); memset(&hm, 0, sizeof hm);
    Out o; memset(&o, 0, sizeof o);
    Blocks fb, bb; memset(&fb, 0, sizeof fb); memset(&bb, 0, sizeof bb);
    u8* result = NULL;
    Env* envs = NULL; int nenv = 0; int* map_of = NULL; int* slots = NULL;
    int (*tris)[3] = NULL;
    u32 mats[64], nm = 0, skip[MAX_JOINTS]; int nskip = 0;
    u8 keep[MAX_JOINTS]; memset(keep, 0, sizeof keep);
    if (!dat_open(&field, field_x, field_n) || !dat_open(&high, high_x, high_n)) goto done;
    if (!read_mesh(&field, &low) || !read_mesh(&high, &hm)) goto done;

    /* the joint to draw from: the shown skeleton root with the most of the mesh */
    int owner = -1, most = 0;
    for (int j = 0; j < field.nj; j++) {
        if (!(field.j[j].flags & JOBJ_SKELETON_ROOT) || (field.j[j].flags & JOBJ_HIDDEN)) continue;
        int n = 0;
        for (int i = 0; i < low.nprim; i++) if (low.prim[i].joint == j) n += low.prim[i].nt;
        if (n > most) { most = n; owner = j; }
    }
    if (owner < 0) goto done;
    toggled_joints(&field, keep);
    if (field.bad || keep[owner]) goto done;
    for (int j = 0; j < field.nj; j++) if (field.j[j].flags & JOBJ_HIDDEN) keep[j] = 1;
    for (int j = 0; j < field.nj; j++) if (field.j[j].dobj && !keep[j]) skip[nskip++] = field.j[j].off + 0x10;

    vote_joints(&low, &hm, map, keep);
    map_of = malloc(sizeof(int) * (size_t)hm.nenv);
    for (int i = 0; i < hm.nenv; i++) {
        Env e;
        if (!map_env(&hm.env[i], map, &field, &e)) goto done;
        int k = 0;
        while (k < nenv && memcmp(&envs[k], &e, sizeof e)) k++;
        if (k == nenv) { envs = realloc(envs, sizeof(Env) * (size_t)(nenv + 1)); envs[nenv++] = e; }
        map_of[i] = k;
    }
    for (int i = 0; i < field.nj; i++) {
        if (field.j[i].has_inv) memcpy(field_inv[i], field.j[i].inv, sizeof field_inv[i]);
        else inv_affine(field.j[i].world, field_inv[i]);
    }

    if (!copy_reachable(&field, &o, &fb, &field.scene, 1, skip, nskip)) goto done;
    for (int i = 0; i < hm.nprim; i++) {
        u32 k = 0;
        while (k < nm && mats[k] != hm.prim[i].mobj) k++;
        if (k == nm) { if (nm == 64) goto done; mats[nm++] = hm.prim[i].mobj; }
    }
    if (!copy_reachable(&high, &o, &bb, mats, nm, NULL, 0)) goto done;

    Emit em = {&hm, envs, &field, &fb, field_inv};
    u32 head = 0, cur_mobj = 0, last_pobj = 0, flags_all = 0; int have = 0;
    static u32 groups[256][2]; int ng = 0;   /* DObj: first PObj, MObj */
    slots = malloc(sizeof(int) * (size_t)nenv);
    for (int i = 0; i < hm.nprim; i++) {
        Prim* pr = &hm.prim[i];
        flags_all |= high.j[pr->joint].flags;
        /* a part the field model keeps for itself: its own mesh shows it, and hides it when a clip does */
        if (pr->on_kept * 10 >= pr->nv * 7) continue;
        tris = realloc(tris, sizeof(int[3]) * (size_t)(pr->nt + 1));
        int nt = pr->nt;
        memcpy(tris, pr->t, sizeof(int[3]) * (size_t)nt);
        int t = 0;
        while (t < nt) {
            for (int k = 0; k < nenv; k++) slots[k] = -1;
            int slot_env[10], ns = 0, first = t;
            for (; t < nt; t++) {
                int need[3], nn = 0;
                for (int c = 0; c < 3; c++) {
                    int e = map_of[pr->v[tris[t][c]].env], dup = slots[e] >= 0;
                    for (int k = 0; k < nn; k++) dup |= need[k] == e;
                    if (!dup) need[nn++] = e;
                }
                if (ns + nn > 10) break;
                for (int k = 0; k < nn; k++) { slots[need[k]] = ns; slot_env[ns++] = need[k]; }
            }
            if (t == first) goto done;
            u32 p = emit_pobj(&o, &em, pr, map_of, (const int (*)[3])tris + first, t - first, slots, slot_env, ns);
            if (have && cur_mobj == pr->mobj) ptr(&o, last_pobj + 4, p);
            else {
                if (ng == 256) goto done;
                groups[ng][0] = p; groups[ng++][1] = map_off(&bb, pr->mobj);
                cur_mobj = pr->mobj; have = 1;
            }
            last_pobj = p;
        }
    }
    for (int g = ng - 1; g >= 0; g--) {
        u8 d[0x10]; memset(d, 0, sizeof d);
        put_be32(d + 4, head); put_be32(d + 8, groups[g][1]); put_be32(d + 0xC, groups[g][0]);
        u32 at = put(&o, d, sizeof d, 4);
        if (head) add_rel(&o, at + 4);
        add_rel(&o, at + 8); add_rel(&o, at + 0xC);
        head = at;
    }
    /* the owner joint draws the new mesh. The skeleton's own flags stay, with the passes the new materials need. */
    u32 own = map_off(&fb, field.j[owner].off), root = map_off(&fb, field.j[0].off);
    ptr(&o, own + 0x10, head);
    put_be32(o.d + own + 4, field.j[owner].flags | (flags_all & JOBJ_TRSP));
    put_be32(o.d + root + 4, field.j[0].flags | (high.j[0].flags & JOBJ_ROOT_TRSP));
    pad_to(&o, 4, 0);

    qsort(o.rel, o.nrel, 4, cmp_u32);
    u32 total = 0x20 + o.n + o.nrel * 4 + field.tail_n;
    result = malloc(total);
    memset(result, 0, 0x20);
    put_be32(result, total); put_be32(result + 4, o.n); put_be32(result + 8, o.nrel); put_be32(result + 12, field.rn); put_be32(result + 16, field.en);
    memcpy(result + 0x20, o.d, o.n);
    u8* r = result + 0x20 + o.n;
    for (u32 i = 0; i < o.nrel; i++) put_be32(r + 4 * i, o.rel[i]);
    r += o.nrel * 4;
    memcpy(r, field.tail, field.tail_n);
    put_be32(r, map_off(&fb, field.scene));
    *out_n = total;
done:
    mesh_free(&low); mesh_free(&hm);
    free(o.d); free(o.rel); free(envs); free(map_of); free(slots); free(tris);
    free(fb.t); free(fb.to); free(fb.keep); free(bb.t); free(bb.to); free(bb.keep);
    return result;
}

/* ---- archives. An FSYS entry: 0 id, 4 offset, 8 size, 0xC flags (top bit: LZSS), 0x14 stored size, 0x20 type */
static u8* read_disc_file(const char* name, u32* n)
{
    u32 off;
    if (colo_fst_find(name, &off, n) < 0) return NULL;
    u8* d = malloc(*n);
    if (d && colo_disc_read(d, off, *n) != (s64)*n) { free(d); return NULL; }
    return d;
}

static u32 fsys_count(const u8* d, u32 n) { return n >= 0x40 && !memcmp(d, "FSYS", 4) ? be32p(d + 0xC) : 0; }
static u32 fsys_at(const u8* d, u32 n, u32 k)
{
    u32 table = be32p(d + 0x18);
    if (table > n - 4) return 0;
    u32 list = be32p(d + table);
    if (list > n - 4 || 4 * k > n - 4 - list) return 0;
    u32 e = be32p(d + list + 4 * k);
    return e && e <= n - 0x28 ? e : 0;
}

/* FSYS LZSS (Okumura's): a 4096-byte window starting at 0xFEE, flag bits low first, 1 a literal */
#define RING 4096u
#define RING_START 0xFEEu
#define MATCH_MIN 3u
#define MATCH_MAX 18u
static u8* lzss_read(const u8* p, u32 stored, u32* out_n)
{
    if (stored < 16 || memcmp(p, "LZSS", 4)) return NULL;
    u32 want = be32p(p + 4), i = 16, o = 0, r = RING_START, flags = 0;
    u8 ring[RING]; memset(ring, 0, sizeof ring);
    u8* out = malloc(want);
    while (out && i < stored && o < want) {
        if (!((flags >>= 1) & 0x100)) { flags = p[i++] | 0xFF00u; if (i >= stored) break; }
        if (flags & 1) { u8 c = p[i++]; out[o++] = c; ring[r] = c; r = (r + 1) & (RING - 1); }
        else {
            if (i + 1 >= stored) break;
            u32 a = p[i], b = p[i + 1], off = a | (b & 0xF0) << 4, len = (b & 0xF) + MATCH_MIN;
            i += 2;
            for (u32 k = 0; k < len && o < want; k++) { u8 c = ring[(off + k) & (RING - 1)]; out[o++] = c; ring[r] = c; r = (r + 1) & (RING - 1); }
        }
    }
    if (out && o != want) { free(out); return NULL; }
    *out_n = want;
    return out;
}

static u8* fsys_read(const u8* d, u32 n, u32 e, u32* out_n)
{
    u32 off = be32p(d + e + 4), flags = be32p(d + e + 0xC), stored = be32p(d + e + 0x14), size = be32p(d + e + 8);
    if (off > n) return NULL;
    if (flags & 0x80000000u) return stored > n - off ? NULL : lzss_read(d + off, stored, out_n);
    if (size > n - off) return NULL;
    u8* o = malloc(size);
    if (o) { memcpy(o, d + off, size); *out_n = size; }
    return o;
}

u8* colo_lzss_read(const u8* p, u32 stored, u32* out_n) { return lzss_read(p, stored, out_n); }

/* Greedy, through chains of the positions each three bytes were seen at */
u8* colo_lzss_write(const u8* x, u32 n, u32* out_n)
{
    enum { HASH = 1 << 14, CHAIN = 64 };
    int* head = malloc(sizeof(int) * HASH); int* prev = malloc(sizeof(int) * (size_t)(n + 1));
    u8* o = malloc(16 + n + n / 8 + 16);
    for (int i = 0; i < HASH; i++) head[i] = -1;
    u32 q = 16, i = 0, added = 0;
    #define H3(p) (((u32)x[p] * 2654435761u ^ (u32)x[(p) + 1] * 40503u ^ (u32)x[(p) + 2] * 2246822519u) & (HASH - 1))
    while (i < n) {
        u32 flag_at = q++; u8 flags = 0;
        for (int bit = 0; bit < 8 && i < n; bit++) {
            while (added + 2 < n && added < i) { u32 h = H3(added); prev[added] = head[h]; head[h] = (int)added; added++; }
            u32 best = 0, from = 0;
            if (i + MATCH_MIN <= n) {
                int c = head[H3(i)];
                for (int steps = 0; c >= 0 && steps < CHAIN && i - (u32)c < RING - MATCH_MAX; steps++, c = prev[c]) {
                    u32 l = 0;
                    while (l < MATCH_MAX && i + l < n && x[(u32)c + l] == x[i + l]) l++;
                    if (l > best) { best = l; from = (u32)c; if (l == MATCH_MAX) break; }
                }
            }
            if (best >= MATCH_MIN) {
                u32 ring_at = (RING_START + from) & (RING - 1);
                o[q++] = (u8)ring_at; o[q++] = (u8)((ring_at >> 4 & 0xF0) | (best - MATCH_MIN));
                i += best;
            } else { flags |= (u8)(1 << bit); o[q++] = x[i++]; }
        }
        o[flag_at] = flags;
    }
    #undef H3
    memcpy(o, "LZSS", 4); put_be32(o + 4, n); put_be32(o + 8, q); put_be32(o + 12, 0);
    free(head); free(prev);
    *out_n = q;
    return o;
}

/* ---- finding and caching: a model is made once, however many archives hold it */
typedef struct Made { struct Made* next; u32 id, raw_n, hash, stored_n, size; u8* stored; } Made;
static Made* made;

static u32 fnv(const u8* p, u32 n) { u32 h = 2166136261u; for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u; return h; }

/* a battle model is a .dat behind a header of its own, of a size that varies; the .dat starts with its size */
static const u8* pkx_dat(const u8* x, u32 n, u32* dat_n)
{
    for (u32 o = 0; o <= 0x200 && o + 0x20 < n; o += 0x20) {
        u32 fs = be32p(x + o), ds = be32p(x + o + 4), rn = be32p(x + o + 12), en = be32p(x + o + 16);
        if (fs > 0x40 && fs <= n - o && ds < fs && rn == 1 && en == 0 && o) { *dat_n = fs; return x + o; }
    }
    return NULL;
}

static const HdModel* hd_model(u32 id)
{
    for (size_t i = 0; i < NMODELS; i++) if (HD_MODELS[i].id == id) return &HD_MODELS[i];
    return NULL;
}

static u8* high_model(const HdModel* h, u32* n)
{
    static u8* people; static u32 people_n;   /* few models need it, and it's large */
    u32 fn = 0, raw_n = 0;
    u8* f = NULL; u8* raw = NULL; u8* out = NULL; int by_id = h->entry != 0;
    if (by_id) { if (!people) people = read_disc_file(h->file, &people_n); f = people; fn = people_n; }
    else f = read_disc_file(h->file, &fn);
    if (!f) return NULL;
    u32 count = fsys_count(f, fn);
    for (u32 k = 0; k < count && !raw; k++) {
        u32 e = fsys_at(f, fn, k);
        if (!e) break;
        if (by_id ? be32p(f + e) == h->entry : be32p(f + e + 0x20) == 0xF) raw = fsys_read(f, fn, e, &raw_n);
    }
    if (raw) {
        if (by_id) { out = raw; *n = raw_n; raw = NULL; }
        else {
            u32 dn = 0; const u8* d = pkx_dat(raw, raw_n, &dn);
            if (d) { out = malloc(dn); memcpy(out, d, dn); *n = dn; }
        }
    }
    free(raw);
    if (!by_id) free(f);
    return out;
}

/* (made ahead on a thread of its own, below: one model at a time, as build_field_model keeps its work in statics) */
static pthread_mutex_t make_lock = PTHREAD_MUTEX_INITIALIZER;
static const Made* make_model_locked(const HdModel* h, const u8* low, u32 low_n);
static const Made* make_model(const HdModel* h, const u8* low, u32 low_n)
{
    pthread_mutex_lock(&make_lock);
    const Made* m = make_model_locked(h, low, low_n);
    pthread_mutex_unlock(&make_lock);
    return m;
}
static const Made* make_model_locked(const HdModel* h, const u8* low, u32 low_n)
{
    u32 hash = fnv(low, low_n);
    for (Made* m = made; m; m = m->next) if (m->id == h->id && m->raw_n == low_n && m->hash == hash) return m;
    Made* m = calloc(1, sizeof *m);
    m->id = h->id; m->raw_n = low_n; m->hash = hash; m->next = made; made = m;
    u32 high_n = 0, model_n = 0;
    u8* high = high_model(h, &high_n);
    u8* model = high ? build_field_model(low, low_n, high, high_n, &model_n) : NULL;
    if (model) { m->stored = colo_lzss_write(model, model_n, &m->stored_n); m->size = model_n; }
    else colo_log("hd models: left model %08x as it is\n", h->id);
    free(high); free(model);
    return m;
}

extern int colo_language_archive(const char* archive);
extern u8* colo_language_member(const char* archive, const char* member, u32 type, u32* n);
extern int colo_online_look_archive(const char* archive);   /* online.c */
extern u8* colo_online_look(const char* archive, u32* n);
extern int colo_player_snag_archive(const char* archive);   /* player.c */
extern u8* colo_player_snag(const char* archive, u32* n);
extern int colo_player_model_archive(const char* archive);   /* player.c: an imported character's models */
extern u8* colo_player_model_battle(const char* archive, u32* n);
extern u8* colo_player_model_field(const char* archive, u32 id, u32* n);
extern int colo_player_vehicle_archive(const char* archive);   /* player.c: the rides with the hero on them */
extern u8* colo_player_vehicle(const char* archive, u32 id, u32* n);

/* An archive as it is, with the entries of the models above (hd), of a language pack's members (language.c), of an
 * online player's hero (look: the archive's battle model, online.c), of an imported character's models and of the
 * rides with the hero on them (player.c) pointing past its end, and a trailer there */
static void prepare_archive(int entry, const char* name, int hd)
{
    u32 off, n; int dir;
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x40) return;
    u8* f = malloc(n);
    if (!f || colo_disc_read(f, off, n) != (s64)n) { free(f); return; }
    u32 look_n = 0;
    u8* look = colo_online_look(name, &look_n);
    if (!look) look = colo_player_snag(name, &look_n);   /* player.c: a hero's battle model with Wes's snag motions */
    if (!look) look = colo_player_model_battle(name, &look_n);   /* player.c: an imported character's battle model */
    u32 count = fsys_count(f, n), head_n = n, tail_n = 0, tail_cap = 0; int done = 0, from_pack = 0;
    u8* tail = NULL;
    u8* patched = NULL;
    for (u32 k = 0; k < count; k++) {
        u32 e = fsys_at(f, n, k);
        if (!e) break;
        if (be32p(f + e + 4) < head_n) head_n = be32p(f + e + 4);
    }
    if (head_n < n) for (u32 k = 0; k < count; k++) {
        u32 e = fsys_at(f, n, k);
        if (!e) break;
        if (e + 0x28 > head_n) continue;
        const u8* stored = NULL; u32 stored_n = 0, size = 0; u8* own = NULL;
        u32 name_at = be32p(f + e + 0x24), lang_n = 0;
        u8* lang = NULL;
        if (name_at < head_n && memchr(f + name_at, 0, head_n - name_at))
            lang = colo_language_member(name, (const char*)f + name_at, be32p(f + e) >> 8 & 0xFF, &lang_n);
        u32 mine_n = 0;
        u8* mine = lang ? NULL : colo_player_model_field(name, be32p(f + e), &mine_n);   /* player.c: an imported character */
        if (!lang && !mine) mine = colo_player_vehicle(name, be32p(f + e), &mine_n);       /* player.c: a ride with the hero on it */
        if (lang) { own = colo_lzss_write(lang, lang_n, &stored_n); stored = own; size = lang_n; free(lang); from_pack++; }
        else if (mine) { own = colo_lzss_write(mine, mine_n, &stored_n); stored = own; size = mine_n; free(mine); }
        else if (look) {
            if (be32p(f + e + 0x20) != 0xF) continue;   /* the battle model */
            own = colo_lzss_write(look, look_n, &stored_n); stored = own; size = look_n;
        }
        else if (hd) {
            const HdModel* h = hd_model(be32p(f + e));
            if (!h) continue;
            u32 raw_n = 0;
            u8* raw = fsys_read(f, n, e, &raw_n);
            const Made* m = raw ? make_model(h, raw, raw_n) : NULL;
            free(raw);
            if (!m || !m->stored) continue;
            stored = m->stored; stored_n = m->stored_n; size = m->size;
        }
        if (!stored) continue;
        if (!patched) { patched = malloc(head_n); memcpy(patched, f, head_n); }
        u32 at = (tail_n + 31) & ~31u;
        if (at + stored_n + 32 > tail_cap) { tail_cap = (at + stored_n + 32) * 2; tail = realloc(tail, tail_cap); }
        memset(tail + tail_n, 0, at - tail_n);
        memcpy(tail + at, stored, stored_n);
        tail_n = at + stored_n;
        free(own);
        u32 base = (n + 31) & ~31u;
        put_be32(patched + e + 4, base + at); put_be32(patched + e + 8, size); put_be32(patched + e + 0x14, stored_n);
        put_be32(patched + e + 0xC, be32p(f + e + 0xC) | 0x80000000u);
        done++;
    }
    if (done) {
        u32 base = (n + 31) & ~31u, pad = (tail_n + 31) & ~31u;
        tail = realloc(tail, pad + 0x20 + (base - n));
        /* what the reader sees past the end of the original: padding, the entries, then the trailer again */
        memmove(tail + (base - n), tail, tail_n);
        memset(tail, 0, base - n);
        memset(tail + (base - n) + tail_n, 0, pad - tail_n);
        memcpy(tail + (base - n) + pad, f + n - 0x20, 0x20);
        u32 total = n + (base - n) + pad + 0x20;
        put_be32(patched + 0x20, total);
        if (colo_disc_overlay(entry, patched, head_n, tail, total - n)) {
            if (from_pack) colo_log("language: %s: %d of %u from the pack%s\n", name, from_pack, count, done > from_pack ? ", and HD models" : "");
            else if (look && colo_online_look_archive(name)) colo_log("online: %s is a player's hero\n", name);
            else colo_log("hd models: %s: %d of %u\n", name, done, count);
        }
        else { free(patched); free(tail); }
    } else { free(patched); free(tail); }
    free(look);
    free(f);
}

/* A people model's file as the game would load it from people_archive.fsys, the HD version when HD models are on
 * (host/coop.c opens split-screen co-op's player 2 from it); NULL when the disc has no such entry */
u8* colo_people_model(u32 id, u32* out_n)
{
    u32 n = 0, raw_n = 0;
    u8* f = read_disc_file("people_archive.fsys", &n);
    u8* raw = NULL;
    if (!f) return NULL;
    u32 count = fsys_count(f, n);
    for (u32 k = 0; k < count && !raw; k++) {
        u32 e = fsys_at(f, n, k);
        if (!e) break;
        if (be32p(f + e) == id) raw = fsys_read(f, n, e, &raw_n);
    }
    free(f);
    if (!raw) return NULL;
    const char* off = getenv("COLO_HD_MODELS");
    const HdModel* h = off && !strcmp(off, "0") ? NULL : hd_model(id);
    const Made* m = h ? make_model(h, raw, raw_n) : NULL;
    u32 hd_n = 0;
    u8* hd = m && m->stored ? lzss_read(m->stored, m->stored_n, &hd_n) : NULL;
    if (hd) { free(raw); raw = hd; raw_n = hd_n; }
    *out_n = raw_n;
    return raw;
}

/* Made ahead. The first time the game opens people_archive.fsys, which holds most of the field models above, all 70 of
 * them were made there and then, about a second on the game's thread: on the way into the field that was a pause in a
 * loading screen, but a hero other than Wes (host/player.c) has the title's Continue screen open the archive for the
 * hero's model, and the screen froze for that second before it showed. So from the first file the game opens, a thread
 * of its own makes every model people_archive has an HD version for, and the game then finds each made (make_model,
 * which holds one model at a time; a model the game wants before the thread gets to it is made by the game, as
 * before, and the thread finds it made). The models are the same either way. A deterministic run (COLO_DETERMINISTIC)
 * makes them as before, so that its log comes out the same. */
static void* ahead_main(void* p)
{
    (void)p;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    u32 n = 0, done = 0;
    u8* f = read_disc_file("people_archive.fsys", &n);
    u32 count = f ? fsys_count(f, n) : 0;
    for (u32 k = 0; k < count; k++) {
        u32 e = fsys_at(f, n, k), raw_n = 0;
        if (!e) break;
        const HdModel* h = hd_model(be32p(f + e));
        if (!h) continue;
        u8* raw = fsys_read(f, n, e, &raw_n);
        if (raw && make_model(h, raw, raw_n)) done++;
        free(raw);
    }
    free(f);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (done) colo_log("hd models: %u of people_archive.fsys made ahead in %.0f ms\n", done,
                       (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
    return NULL;
}

/* The game is opening a file. An archive of models it may use, or with members a language pack replaces, is made
 * ready first. */
void colo_hd_models_open(int entry)
{
    static int off = -1;
    static u8* seen;
    if (off < 0) {
        const char* e = getenv("COLO_HD_MODELS");
        off = e && !strcmp(e, "0");
        seen = calloc(colo_fst_count() + 1, 1);
        pthread_t ahead;
        if (!off && !colo_det && pthread_create(&ahead, NULL, ahead_main, NULL) == 0) pthread_detach(ahead);
    }
    if (entry < 0 || (u32)entry >= colo_fst_count() || seen[entry]) return;
    seen[entry] = 1;
    const char* name = colo_fst_name(entry);
    size_t len = strlen(name);
    if (len < 5 || strcmp(name + len - 5, ".fsys")) return;
    int hd = !off && strncmp(name, "pkx_", 4) && strncmp(name, "wzx_", 4);
    if (hd || colo_language_archive(name) || colo_online_look_archive(name) || colo_player_snag_archive(name) || colo_player_model_archive(name) ||
        colo_player_vehicle_archive(name))
        prepare_archive(entry, name, hd);
}
