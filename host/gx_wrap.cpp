/* GX calls whose arguments point at game memory (big-endian matrices, vectors,
 * output floats), pass a GXColor by value (it arrives byte-reversed: the game
 * loads it as one big-endian word), or register a callback (a retail address,
 * run as an interrupt). tools/link.py renames the game's references to these. */
#include "colo.h"
#include <dolphin/gx.h>

extern "C" {
static void ldf(gptr a, f32* o, int n) { for (int i = 0; i < n; i++) o[i] = rdf32(a + 4 * i); }
static void stf(gptr a, const f32* v, int n) { for (int i = 0; i < n; i++) wrf32(a + 4 * i, v[i]); }
static GXColor col(u32 c) { u32 v = __builtin_bswap32(c); GXColor g; memcpy(&g, &v, 4); return g; }

void colo_GXLoadPosMtxImm(gptr m, u32 id) { f32 t[12]; ldf(m, t, 12); GXLoadPosMtxImm((f32(*)[4])t, id); }
void colo_GXLoadNrmMtxImm(gptr m, u32 id) { f32 t[12]; ldf(m, t, 12); GXLoadNrmMtxImm((f32(*)[4])t, id); }
void colo_GXLoadTexMtxImm(gptr m, u32 id, u32 type) { f32 t[12]; ldf(m, t, type == GX_MTX2x4 ? 8 : 12); GXLoadTexMtxImm((f32(*)[4])t, id, (GXTexMtxType)type); }
void colo_GXSetProjection(gptr m, u32 type) { f32 t[16]; ldf(m, t, 16); GXSetProjection((f32(*)[4])t, (GXProjectionType)type); }
void colo_GXSetIndTexMtx(u32 id, gptr m, s8 scale) { f32 t[6]; ldf(m, t, 6); GXSetIndTexMtx((GXIndTexMtxID)id, (f32(*)[3])t, scale); }
/* The SDK's indirect texturing helpers, which the decomp only knows by address. Taking the
 * types the game declares them with: Windows' convention leaves a u8's upper bits unset. */
void fn_800BBC7C(u32 s, u8 ind, u8 signedOffsets, u8 replace, u8 mtx) { GXSetTevIndWarp((GXTevStageID)s, (GXIndTexStageID)ind, signedOffsets, replace, (GXIndTexMtxID)mtx); }
void fn_800BBCE0(u32 s, u8 ind, u16 sizeS, u16 sizeT, u16 spacingS, u16 spacingT, u8 fmt, u8 mtx, u8 bias, u8 alpha)
{
    GXSetTevIndTile((GXTevStageID)s, (GXIndTexStageID)ind, sizeS, sizeT, spacingS, spacingT, (GXIndTexFormat)fmt, (GXIndTexMtxID)mtx, (GXIndTexBiasSel)bias, (GXIndTexAlphaSel)alpha);
}
void fn_800BBE8C(u32 s, u8 ind, u8 mtx) { GXSetTevIndBumpST((GXTevStageID)s, (GXIndTexStageID)ind, (GXIndTexMtxID)mtx); }
void fn_800BBF98(u32 s, u8 ind, u8 mtx) { GXSetTevIndBumpXYZ((GXTevStageID)s, (GXIndTexStageID)ind, (GXIndTexMtxID)mtx); }
void fn_800BBFDC(u32 s) { GXSetTevIndRepeat((GXTevStageID)s); }
void colo_GXGetProjectionv(gptr p) { f32 t[7]; GXGetProjectionv(t); stf(p, t, 7); }
void colo_GXGetViewportv(gptr p) { f32 t[6]; GXGetViewportv(t); stf(p, t, 6); }
void colo_GXInitFogAdjTable(gptr tbl, u16 width, gptr m) { f32 t[16]; ldf(m, t, 16); GXInitFogAdjTable((GXFogAdjTable*)G(tbl), width, (f32(*)[4])t); }
void colo_GXProject(f32 x, f32 y, f32 z, gptr m, gptr pm, gptr vp, gptr sx, gptr sy, gptr sz)
{
    f32 M[12], P[7], V[6], ox, oy, oz;
    ldf(m, M, 12); ldf(pm, P, 7); ldf(vp, V, 6);
    GXProject(x, y, z, (f32(*)[4])M, P, V, &ox, &oy, &oz);
    if (sx) wrf32(sx, ox); if (sy) wrf32(sy, oy); if (sz) wrf32(sz, oz);
}
void colo_GXInitLightColor(gptr lt, u32 c) { GXInitLightColor((GXLightObj*)G(lt), col(c)); }
void colo_GXSetChanAmbColor(u32 ch, u32 c) { GXSetChanAmbColor((GXChannelID)ch, col(c)); }
void colo_GXSetChanMatColor(u32 ch, u32 c) { GXSetChanMatColor((GXChannelID)ch, col(c)); }
void colo_GXSetCopyClear(u32 c, u32 z) { GXSetCopyClear(col(c), z); }
void colo_GXSetTevColor(u32 id, u32 c) { GXSetTevColor((GXTevRegID)id, col(c)); }
void colo_GXSetTevKColor(u32 id, u32 c) { GXSetTevKColor((GXTevKColorID)id, col(c)); }
/* GXColorS10 by value: one 64-bit register holding the four s16 in memory (big-endian) order */
void colo_GXSetTevColorS10(u32 id, u64 v)
{
    GXColorS10 c = { (s16)(v >> 48), (s16)(v >> 32), (s16)(v >> 16), (s16)v };
    GXSetTevColorS10((GXTevRegID)id, c);
}
void colo_GXSetFog(u32 type, f32 startz, f32 endz, f32 nearz, f32 farz, u32 c) { GXSetFog((GXFogType)type, startz, endz, nearz, farz, col(c)); }

static gptr drawdone_cb, drawsync_cb;
static void run_drawdone(void*) { if (drawdone_cb) colo_call(drawdone_cb, 0, 0, 0, 0); }
static void host_drawdone(void) { run_drawdone(NULL); }   /* the GPU is done when GXSetDrawDone returns */
gptr colo_GXSetDrawDoneCallback(gptr cb) { gptr o = drawdone_cb; drawdone_cb = cb; GXSetDrawDoneCallback(cb ? host_drawdone : NULL); return o; }
static void run_drawsync(void* t) { if (drawsync_cb) colo_call(drawsync_cb, (u32)(uintptr_t)t, 0, 0, 0); }
static void host_drawsync(u16 token) { run_drawsync((void*)(uintptr_t)token); }
gptr colo_GXSetDrawSyncCallback(gptr cb) { gptr o = drawsync_cb; drawsync_cb = cb; GXSetDrawSyncCallback(cb ? host_drawsync : NULL); return o; }
}
