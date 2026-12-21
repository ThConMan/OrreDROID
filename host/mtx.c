/* The SDK's matrix, vector and quaternion library (MTX/VEC/QUAT), on the game's
 * big-endian matrices in guest memory. Mtx is f32[3][4], Mtx44 f32[4][4], Vec f32[3],
 * Quaternion f32[4]. Results are computed in float, unfused. */
#include "colo.h"
#include <math.h>

typedef f32 M34[3][4];
typedef f32 M44[4][4];
static void ldm(gptr a, M34 m) { for (int i = 0; i < 12; i++) ((f32*)m)[i] = rdf32(a + i * 4); }
static void stm(gptr a, M34 m) { for (int i = 0; i < 12; i++) wrf32(a + i * 4, ((f32*)m)[i]); }
static void ldv(gptr a, f32 v[3]) { v[0] = rdf32(a); v[1] = rdf32(a + 4); v[2] = rdf32(a + 8); }
static void stv(gptr a, const f32 v[3]) { wrf32(a, v[0]); wrf32(a + 4, v[1]); wrf32(a + 8, v[2]); }

#define MTXFN(n) void PSMTX##n
#define ALIAS(c, ps) __attribute__((alias(#ps)))

void PSMTXIdentity(gptr m) { M34 r = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}; stm(m, r); }
void PSMTXCopy(gptr s, gptr d) { if (s != d) memmove(G(d), G(s), 48); }
void PSMTXConcat(gptr a, gptr b, gptr ab)
{
    M34 A, B, R; ldm(a, A); ldm(b, B);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++)
            R[i][j] = A[i][0] * B[0][j] + A[i][1] * B[1][j] + A[i][2] * B[2][j] + (j == 3 ? A[i][3] : 0.0f);
    }
    stm(ab, R);
}
void PSMTXTranspose(gptr s, gptr d)
{
    M34 S, R; ldm(s, S);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i][j] = S[j][i];
    R[0][3] = R[1][3] = R[2][3] = 0; stm(d, R);
}
u32 PSMTXInverse(gptr s, gptr d)
{
    M34 m, r; ldm(s, m);
    f32 det = m[0][0] * m[1][1] * m[2][2] + m[0][1] * m[1][2] * m[2][0] + m[0][2] * m[1][0] * m[2][1]
            - m[2][0] * m[1][1] * m[0][2] - m[1][0] * m[0][1] * m[2][2] - m[0][0] * m[2][1] * m[1][2];
    if (det == 0.0f) return 0;
    det = 1.0f / det;
    r[0][0] = (m[1][1] * m[2][2] - m[2][1] * m[1][2]) * det;
    r[0][1] = -(m[0][1] * m[2][2] - m[2][1] * m[0][2]) * det;
    r[0][2] = (m[0][1] * m[1][2] - m[1][1] * m[0][2]) * det;
    r[1][0] = -(m[1][0] * m[2][2] - m[2][0] * m[1][2]) * det;
    r[1][1] = (m[0][0] * m[2][2] - m[2][0] * m[0][2]) * det;
    r[1][2] = -(m[0][0] * m[1][2] - m[1][0] * m[0][2]) * det;
    r[2][0] = (m[1][0] * m[2][1] - m[2][0] * m[1][1]) * det;
    r[2][1] = -(m[0][0] * m[2][1] - m[2][0] * m[0][1]) * det;
    r[2][2] = (m[0][0] * m[1][1] - m[1][0] * m[0][1]) * det;
    r[0][3] = -r[0][0] * m[0][3] - r[0][1] * m[1][3] - r[0][2] * m[2][3];
    r[1][3] = -r[1][0] * m[0][3] - r[1][1] * m[1][3] - r[1][2] * m[2][3];
    r[2][3] = -r[2][0] * m[0][3] - r[2][1] * m[1][3] - r[2][2] * m[2][3];
    stm(d, r);
    return 1;
}
u32 PSMTXInvXpose(gptr s, gptr d)
{
    M34 m, r; ldm(s, m);
    f32 det = m[0][0] * m[1][1] * m[2][2] + m[0][1] * m[1][2] * m[2][0] + m[0][2] * m[1][0] * m[2][1]
            - m[2][0] * m[1][1] * m[0][2] - m[1][0] * m[0][1] * m[2][2] - m[0][0] * m[2][1] * m[1][2];
    if (det == 0.0f) return 0;
    det = 1.0f / det;
    r[0][0] = (m[1][1] * m[2][2] - m[2][1] * m[1][2]) * det;
    r[0][1] = -(m[1][0] * m[2][2] - m[2][0] * m[1][2]) * det;
    r[0][2] = (m[1][0] * m[2][1] - m[2][0] * m[1][1]) * det;
    r[1][0] = -(m[0][1] * m[2][2] - m[2][1] * m[0][2]) * det;
    r[1][1] = (m[0][0] * m[2][2] - m[2][0] * m[0][2]) * det;
    r[1][2] = -(m[0][0] * m[2][1] - m[2][0] * m[0][1]) * det;
    r[2][0] = (m[0][1] * m[1][2] - m[1][1] * m[0][2]) * det;
    r[2][1] = -(m[0][0] * m[1][2] - m[1][0] * m[0][2]) * det;
    r[2][2] = (m[0][0] * m[1][1] - m[1][0] * m[0][1]) * det;
    r[0][3] = r[1][3] = r[2][3] = 0;
    stm(d, r);
    return 1;
}
void PSMTXRotTrig(gptr m, char axis, f32 s, f32 c)
{
    M34 r = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    switch (axis | 0x20) {
    case 'x': r[1][1] = c; r[1][2] = -s; r[2][1] = s; r[2][2] = c; break;
    case 'y': r[0][0] = c; r[0][2] = s; r[2][0] = -s; r[2][2] = c; break;
    case 'z': r[0][0] = c; r[0][1] = -s; r[1][0] = s; r[1][1] = c; break;
    }
    stm(m, r);
}
void PSMTXRotRad(gptr m, char axis, f32 rad) { PSMTXRotTrig(m, axis, sinf(rad), cosf(rad)); }
void PSMTXRotAxisRad(gptr m, gptr axis, f32 rad)
{
    f32 v[3]; ldv(axis, v);
    f32 s = sinf(rad), c = cosf(rad), t = 1.0f - c;
    f32 mag = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (mag > 0) { v[0] /= mag; v[1] /= mag; v[2] /= mag; }
    f32 x = v[0], y = v[1], z = v[2];
    M34 r = {{t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0},
             {t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0},
             {t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0}};
    stm(m, r);
}
void PSMTXTrans(gptr m, f32 x, f32 y, f32 z) { M34 r = {{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 1, z}}; stm(m, r); }
void PSMTXTransApply(gptr s, gptr d, f32 x, f32 y, f32 z)
{ M34 m; ldm(s, m); m[0][3] += x; m[1][3] += y; m[2][3] += z; stm(d, m); }
void PSMTXScale(gptr m, f32 x, f32 y, f32 z) { M34 r = {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, z, 0}}; stm(m, r); }
void PSMTXScaleApply(gptr s, gptr d, f32 x, f32 y, f32 z)
{
    M34 m; ldm(s, m);
    for (int j = 0; j < 4; j++) { m[0][j] *= x; m[1][j] *= y; m[2][j] *= z; }
    stm(d, m);
}
void PSMTXQuat(gptr m, gptr q)
{
    f32 x = rdf32(q), y = rdf32(q + 4), z = rdf32(q + 8), w = rdf32(q + 12);
    f32 n = x * x + y * y + z * z + w * w, s = n > 0 ? 2.0f / n : 0;
    M34 r = {{1 - s * (y * y + z * z), s * (x * y - w * z), s * (x * z + w * y), 0},
             {s * (x * y + w * z), 1 - s * (x * x + z * z), s * (y * z - w * x), 0},
             {s * (x * z - w * y), s * (y * z + w * x), 1 - s * (x * x + y * y), 0}};
    stm(m, r);
}
void PSMTXReflect(gptr m, gptr p, gptr n)
{
    f32 P[3], N[3]; ldv(p, P); ldv(n, N);
    f32 d = P[0] * N[0] + P[1] * N[1] + P[2] * N[2];
    M34 r;
    for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) r[i][j] = (i == j) - 2 * N[i] * N[j]; r[i][3] = 2 * d * N[i]; }
    stm(m, r);
}
void PSMTXMultVec(gptr m, gptr s, gptr d)
{
    M34 M; f32 v[3], r[3]; ldm(m, M); ldv(s, v);
    for (int i = 0; i < 3; i++) r[i] = M[i][0] * v[0] + M[i][1] * v[1] + M[i][2] * v[2] + M[i][3];
    stv(d, r);
}
void PSMTXMultVecSR(gptr m, gptr s, gptr d)
{
    M34 M; f32 v[3], r[3]; ldm(m, M); ldv(s, v);
    for (int i = 0; i < 3; i++) r[i] = M[i][0] * v[0] + M[i][1] * v[1] + M[i][2] * v[2];
    stv(d, r);
}
void PSMTXMultVecArray(gptr m, gptr s, gptr d, u32 n) { for (u32 i = 0; i < n; i++) PSMTXMultVec(m, s + i * 12, d + i * 12); }
void PSMTXMultVecArraySR(gptr m, gptr s, gptr d, u32 n) { for (u32 i = 0; i < n; i++) PSMTXMultVecSR(m, s + i * 12, d + i * 12); }

static f32 len3(const f32 v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
void PSVECAdd(gptr a, gptr b, gptr r) { f32 A[3], B[3]; ldv(a, A); ldv(b, B); for (int i = 0; i < 3; i++) A[i] += B[i]; stv(r, A); }
void PSVECSubtract(gptr a, gptr b, gptr r) { f32 A[3], B[3]; ldv(a, A); ldv(b, B); for (int i = 0; i < 3; i++) A[i] -= B[i]; stv(r, A); }
void PSVECScale(gptr a, gptr r, f32 s) { f32 A[3]; ldv(a, A); for (int i = 0; i < 3; i++) A[i] *= s; stv(r, A); }
void PSVECNormalize(gptr a, gptr r) { f32 A[3]; ldv(a, A); f32 l = len3(A); if (l > 0) for (int i = 0; i < 3; i++) A[i] /= l; stv(r, A); }
f32 PSVECMag(gptr a) { f32 A[3]; ldv(a, A); return len3(A); }
f32 PSVECSquareMag(gptr a) { f32 A[3]; ldv(a, A); return A[0] * A[0] + A[1] * A[1] + A[2] * A[2]; }
f32 PSVECDotProduct(gptr a, gptr b) { f32 A[3], B[3]; ldv(a, A); ldv(b, B); return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; }
void PSVECCrossProduct(gptr a, gptr b, gptr r)
{ f32 A[3], B[3], R[3]; ldv(a, A); ldv(b, B); R[0] = A[1] * B[2] - A[2] * B[1]; R[1] = A[2] * B[0] - A[0] * B[2]; R[2] = A[0] * B[1] - A[1] * B[0]; stv(r, R); }
f32 PSVECSquareDistance(gptr a, gptr b) { f32 A[3], B[3]; ldv(a, A); ldv(b, B); f32 x = A[0] - B[0], y = A[1] - B[1], z = A[2] - B[2]; return x * x + y * y + z * z; }
f32 PSVECDistance(gptr a, gptr b) { return sqrtf(PSVECSquareDistance(a, b)); }
void C_VECHalfAngle(gptr a, gptr b, gptr h)
{
    f32 A[3], B[3], H[3]; ldv(a, A); ldv(b, B);
    for (int i = 0; i < 3; i++) { A[i] = -A[i]; B[i] = -B[i]; }
    f32 la = len3(A), lb = len3(B);
    for (int i = 0; i < 3; i++) H[i] = (la > 0 ? A[i] / la : 0) + (lb > 0 ? B[i] / lb : 0);
    f32 l = len3(H); if (l > 0) for (int i = 0; i < 3; i++) H[i] /= l;
    stv(h, H);
}
void C_VECReflect(gptr s, gptr n, gptr d)
{
    f32 S[3], N[3], R[3]; ldv(s, S); ldv(n, N);
    for (int i = 0; i < 3; i++) S[i] = -S[i];
    f32 ls = len3(S), ln = len3(N);
    for (int i = 0; i < 3; i++) { if (ls > 0) S[i] /= ls; if (ln > 0) N[i] /= ln; }
    f32 c = S[0] * N[0] + S[1] * N[1] + S[2] * N[2];
    for (int i = 0; i < 3; i++) R[i] = 2 * c * N[i] - S[i];
    f32 l = len3(R); if (l > 0) for (int i = 0; i < 3; i++) R[i] /= l;
    stv(d, R);
}

void C_MTXLookAt(gptr m, gptr cam, gptr up, gptr tgt)
{
    f32 C[3], U[3], T[3], L[3], Uu[3], V[3];
    ldv(cam, C); ldv(up, U); ldv(tgt, T);
    for (int i = 0; i < 3; i++) L[i] = C[i] - T[i];
    f32 l = len3(L); if (l > 0) for (int i = 0; i < 3; i++) L[i] /= l;
    Uu[0] = U[1] * L[2] - U[2] * L[1]; Uu[1] = U[2] * L[0] - U[0] * L[2]; Uu[2] = U[0] * L[1] - U[1] * L[0];
    l = len3(Uu); if (l > 0) for (int i = 0; i < 3; i++) Uu[i] /= l;
    V[0] = L[1] * Uu[2] - L[2] * Uu[1]; V[1] = L[2] * Uu[0] - L[0] * Uu[2]; V[2] = L[0] * Uu[1] - L[1] * Uu[0];
    M34 r = {{Uu[0], Uu[1], Uu[2], -(C[0] * Uu[0] + C[1] * Uu[1] + C[2] * Uu[2])},
             {V[0], V[1], V[2], -(C[0] * V[0] + C[1] * V[1] + C[2] * V[2])},
             {L[0], L[1], L[2], -(C[0] * L[0] + C[1] * L[1] + C[2] * L[2])}};
    stm(m, r);
}
static void st44(gptr a, M44 m) { for (int i = 0; i < 16; i++) wrf32(a + i * 4, ((f32*)m)[i]); }
void C_MTXFrustum(gptr m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 f)
{
    M44 o = {{0}};
    o[0][0] = 2 * n / (r - l); o[0][2] = (r + l) / (r - l);
    o[1][1] = 2 * n / (t - b); o[1][2] = (t + b) / (t - b);
    o[2][2] = -n / (f - n); o[2][3] = -(f * n) / (f - n);
    o[3][2] = -1;
    st44(m, o);
}
void C_MTXPerspective(gptr m, f32 fovY, f32 aspect, f32 n, f32 f)
{
    static int dbg; if (dbg++ < 5) colo_log("C_MTXPerspective(%08x, %f, %f, %f, %f)\n", m, fovY, aspect, n, f);
#if COLO_XD
    /* XD, widescreen (COLO_WIDESCREEN, host/gx_glue.cpp widens the frame): its cameras' views widen with it. A
     * negative aspect is its sprite camera's (GSmsg sprite.cpp, mirrored), left as it is. The renderer is told each
     * projection widened here, so it doesn't widen one again: it can't tell by the aspect alone, as XD's cameras are
     * not all 4:3 (the HQ lab's are 1.18). A camera drawing into a part of the screen (a model in a menu's window) is
     * kept 4:3, as the renderer keeps that part (host/widescreen.c colo_xd_camera_in_part) */
    extern float GXPC_GetWidescreen(void);
    extern void GXPC_NoteWidenedProjection(float sx, float sy);
    extern int colo_xd_camera_in_part(void);
    const float wide = aspect > 0 && !colo_xd_camera_in_part() ? GXPC_GetWidescreen() : 1.0f;
    aspect *= wide;
#endif
    M44 o = {{0}};
    f32 c = 1.0f / tanf(fovY * 0.5f * 3.14159265358979323846f / 180.0f);
    o[0][0] = c / aspect; o[1][1] = c;
#if COLO_XD
    if (wide > 1.0f) GXPC_NoteWidenedProjection(o[0][0], o[1][1]);
#endif
    o[2][2] = -n / (f - n); o[2][3] = -(f * n) / (f - n);
    o[3][2] = -1;
    st44(m, o);
}
void C_MTXOrtho(gptr m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 f)
{
    M44 o = {{0}};
    o[0][0] = 2 / (r - l); o[0][3] = -(r + l) / (r - l);
    o[1][1] = 2 / (t - b); o[1][3] = -(t + b) / (t - b);
    o[2][2] = -1 / (f - n); o[2][3] = -f / (f - n);
    o[3][3] = 1;
    st44(m, o);
}
void C_MTXLightFrustum(gptr m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 sS, f32 sT, f32 tS, f32 tT)
{
    M34 o = {{0}};
    o[0][0] = 2 * n * sS / (r - l); o[0][2] = sS * (r + l) / (r - l) - tS;
    o[1][1] = 2 * n * sT / (t - b); o[1][2] = sT * (t + b) / (t - b) - tT;
    o[2][2] = -1;
    stm(m, o);
}
void C_MTXLightPerspective(gptr m, f32 fovY, f32 aspect, f32 sS, f32 sT, f32 tS, f32 tT)
{
    M34 o = {{0}};
    f32 c = 1.0f / tanf(fovY * 0.5f * 3.14159265358979323846f / 180.0f);
    o[0][0] = c / aspect * sS; o[0][2] = -tS;
    o[1][1] = c * sT; o[1][2] = -tT;
    o[2][2] = -1;
    stm(m, o);
}
void C_MTXLightOrtho(gptr m, f32 t, f32 b, f32 l, f32 r, f32 sS, f32 sT, f32 tS, f32 tT)
{
    M34 o = {{0}};
    o[0][0] = 2 / (r - l) * sS; o[0][3] = -(r + l) / (r - l) * sS + tS;
    o[1][1] = 2 / (t - b) * sT; o[1][3] = -(t + b) / (t - b) * sT + tT;
    o[2][3] = 1;
    stm(m, o);
}

/* quaternions: x, y, z, w */
void PSQUATMultiply(gptr a, gptr b, gptr r)
{
    f32 ax = rdf32(a), ay = rdf32(a + 4), az = rdf32(a + 8), aw = rdf32(a + 12);
    f32 bx = rdf32(b), by = rdf32(b + 4), bz = rdf32(b + 8), bw = rdf32(b + 12);
    wrf32(r, aw * bx + ax * bw + ay * bz - az * by);
    wrf32(r + 4, aw * by + ay * bw + az * bx - ax * bz);
    wrf32(r + 8, aw * bz + az * bw + ax * by - ay * bx);
    wrf32(r + 12, aw * bw - ax * bx - ay * by - az * bz);
}
void PSQUATNormalize(gptr a, gptr r)
{
    f32 q[4]; for (int i = 0; i < 4; i++) q[i] = rdf32(a + i * 4);
    f32 l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++) wrf32(r + i * 4, l > 0.00001f ? q[i] / l : 0);
}
void C_QUATRotAxisRad(gptr q, gptr axis, f32 rad)
{
    f32 v[3]; ldv(axis, v); f32 l = len3(v);
    f32 s = sinf(rad * 0.5f), c = cosf(rad * 0.5f);
    if (l > 0) for (int i = 0; i < 3; i++) v[i] /= l;
    wrf32(q, v[0] * s); wrf32(q + 4, v[1] * s); wrf32(q + 8, v[2] * s); wrf32(q + 12, c);
}
void C_QUATSlerp(gptr p, gptr q, gptr r, f32 t)
{
    f32 a[4], b[4]; for (int i = 0; i < 4; i++) { a[i] = rdf32(p + i * 4); b[i] = rdf32(q + i * 4); }
    f32 c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], sgn = 1;
    if (c < 0) { c = -c; sgn = -1; }
    f32 tp, tq;
    if (c <= 0.99999f) { f32 th = acosf(c), s = sinf(th); tp = sinf((1 - t) * th) / s; tq = sinf(t * th) / s; }
    else { tp = 1 - t; tq = t; }
    tq *= sgn;
    for (int i = 0; i < 4; i++) wrf32(r + i * 4, tp * a[i] + tq * b[i]);
}

/* C_ names the game may call: the same routines */
#ifdef __APPLE__   /* Mach-O has no alias attribute: the same symbols by assignment */
__asm__(".globl _C_MTXIdentity\n_C_MTXIdentity = _PSMTXIdentity");
__asm__(".globl _C_MTXCopy\n_C_MTXCopy = _PSMTXCopy");
__asm__(".globl _C_MTXConcat\n_C_MTXConcat = _PSMTXConcat");
__asm__(".globl _C_MTXInverse\n_C_MTXInverse = _PSMTXInverse");
__asm__(".globl _C_MTXTranspose\n_C_MTXTranspose = _PSMTXTranspose");
__asm__(".globl _C_MTXMultVec\n_C_MTXMultVec = _PSMTXMultVec");
__asm__(".globl _C_MTXMultVecSR\n_C_MTXMultVecSR = _PSMTXMultVecSR");
__asm__(".globl _C_MTXScale\n_C_MTXScale = _PSMTXScale");
__asm__(".globl _C_MTXTrans\n_C_MTXTrans = _PSMTXTrans");
__asm__(".globl _C_MTXRotRad\n_C_MTXRotRad = _PSMTXRotRad");
__asm__(".globl _C_MTXRotAxisRad\n_C_MTXRotAxisRad = _PSMTXRotAxisRad");
__asm__(".globl _C_MTXQuat\n_C_MTXQuat = _PSMTXQuat");
__asm__(".globl _C_VECAdd\n_C_VECAdd = _PSVECAdd");
__asm__(".globl _C_VECSubtract\n_C_VECSubtract = _PSVECSubtract");
__asm__(".globl _C_VECScale\n_C_VECScale = _PSVECScale");
__asm__(".globl _C_VECNormalize\n_C_VECNormalize = _PSVECNormalize");
__asm__(".globl _C_VECMag\n_C_VECMag = _PSVECMag");
__asm__(".globl _C_VECDotProduct\n_C_VECDotProduct = _PSVECDotProduct");
__asm__(".globl _C_VECCrossProduct\n_C_VECCrossProduct = _PSVECCrossProduct");
__asm__(".globl _C_VECDistance\n_C_VECDistance = _PSVECDistance");
__asm__(".globl _C_VECSquareMag\n_C_VECSquareMag = _PSVECSquareMag");
__asm__(".globl _C_VECSquareDistance\n_C_VECSquareDistance = _PSVECSquareDistance");
__asm__(".globl _C_QUATMultiply\n_C_QUATMultiply = _PSQUATMultiply");
__asm__(".globl _C_QUATNormalize\n_C_QUATNormalize = _PSQUATNormalize");
#else
void C_MTXIdentity(gptr m) __attribute__((alias("PSMTXIdentity")));
void C_MTXCopy(gptr s, gptr d) __attribute__((alias("PSMTXCopy")));
void C_MTXConcat(gptr a, gptr b, gptr ab) __attribute__((alias("PSMTXConcat")));
u32 C_MTXInverse(gptr s, gptr d) __attribute__((alias("PSMTXInverse")));
void C_MTXTranspose(gptr s, gptr d) __attribute__((alias("PSMTXTranspose")));
void C_MTXMultVec(gptr m, gptr s, gptr d) __attribute__((alias("PSMTXMultVec")));
void C_MTXMultVecSR(gptr m, gptr s, gptr d) __attribute__((alias("PSMTXMultVecSR")));
void C_MTXScale(gptr m, f32 x, f32 y, f32 z) __attribute__((alias("PSMTXScale")));
void C_MTXTrans(gptr m, f32 x, f32 y, f32 z) __attribute__((alias("PSMTXTrans")));
void C_MTXRotRad(gptr m, char a, f32 r) __attribute__((alias("PSMTXRotRad")));
void C_MTXRotAxisRad(gptr m, gptr a, f32 r) __attribute__((alias("PSMTXRotAxisRad")));
void C_MTXQuat(gptr m, gptr q) __attribute__((alias("PSMTXQuat")));
void C_VECAdd(gptr a, gptr b, gptr r) __attribute__((alias("PSVECAdd")));
void C_VECSubtract(gptr a, gptr b, gptr r) __attribute__((alias("PSVECSubtract")));
void C_VECScale(gptr a, gptr r, f32 s) __attribute__((alias("PSVECScale")));
void C_VECNormalize(gptr a, gptr r) __attribute__((alias("PSVECNormalize")));
f32 C_VECMag(gptr a) __attribute__((alias("PSVECMag")));
f32 C_VECDotProduct(gptr a, gptr b) __attribute__((alias("PSVECDotProduct")));
void C_VECCrossProduct(gptr a, gptr b, gptr r) __attribute__((alias("PSVECCrossProduct")));
f32 C_VECDistance(gptr a, gptr b) __attribute__((alias("PSVECDistance")));
f32 C_VECSquareMag(gptr a) __attribute__((alias("PSVECSquareMag")));
f32 C_VECSquareDistance(gptr a, gptr b) __attribute__((alias("PSVECSquareDistance")));
void C_QUATMultiply(gptr a, gptr b, gptr r) __attribute__((alias("PSQUATMultiply")));
void C_QUATNormalize(gptr a, gptr r) __attribute__((alias("PSQUATNormalize")));
#endif
