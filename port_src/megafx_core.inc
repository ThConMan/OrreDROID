/* The 3DS games' Mega Evolution effect, played about a Pokemon as it Mega Evolves: the player both games share, included by
 * each game's glue (port_src/megafx.c for Colosseum, port_src/xd/megafx.c for XD), which has what differs between them.
 *
 * The effect is the 3DS's own (Sun, Moon, Ultra Sun and Ultra Moon's em000): its models, their textures and their
 * motions, baked by the launcher from the player's ROM (scripts/3ds2pkx/megafx.py) into one file the port loads
 * (host/gen6_mega.inc, colo_megafx_file), with Primal Reversion's, Kyogre's and Groudon's (ee027, ee028): three effects,
 * each its own parts (mfx_set). It holds parts, each a small skinned model with its frames at 60 a second (every
 * bone's skinning matrix, every material's six constant colours and its texture coordinate matrices), the frame it
 * starts on, whether it stands at the Pokemon's feet or its middle, and whether it is turned to the camera; each
 * material's PICA200 texture combiner made into GameCube TEV stages.
 *
 * The battle script starts it on the Pokemon (colo_megafx_start, its X6_MEGA_FX command), changes the model while the
 * shell hides it and waits for its end (g6m_change). Here each step of the game's particles (1/60 s) moves it on a
 * frame and the particle pass draws it, with the camera of the pass, where the Pokemon stood when it began, sized to it.
 *
 * Compiled like game code (befix): the file and this file's own state are read and written as the console would. */
typedef struct { u32 w[8]; } MfxTexObj;   /* GXTexObj */
typedef struct { u8 r, g, b, a; } MfxColor;   /* GXColor */

extern void* HSD_CObjGetCurrent(void);
extern void HSD_CObjGetViewingMtx(void* cobj, f32 mtx[3][4]);
extern void HSD_StateInvalidate(u32 state);
extern void HSD_FogSet(void* fog);
extern void GXLoadPosMtxImm(f32 mtx[3][4], u32 id);
extern void GXLoadTexMtxImm(f32 mtx[][4], u32 id, u32 type);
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
extern void GXSetTevSwapModeTable(u32 table, u32 red, u32 green, u32 blue, u32 alpha);
extern void GXSetTevKColorSel(u32 stage, u32 sel);
extern void GXSetTevKAlphaSel(u32 stage, u32 sel);
extern void GXSetTevKColor(u32 id, MfxColor color);
extern void GXSetTevColor(u32 id, MfxColor color);
extern void GXSetBlendMode(s32 type, s32 src, s32 dst, s32 op);
extern void GXSetZMode(u32 enable, u32 func, u32 update);
extern void GXSetZCompLoc(u8 before_tex);
extern void GXSetAlphaCompare(s32 comp0, u8 ref0, s32 op, s32 comp1, u8 ref1);
extern void GXSetAlphaUpdate(u8 update);
extern void GXSetCullMode(s32 mode);
extern void GXInitTexObj(MfxTexObj* obj, void* image, u16 width, u16 height, u32 format, u32 wrap_s, u32 wrap_t, u8 mipmap);
extern void GXInitTexObjLOD(MfxTexObj* obj, u32 min_filt, u32 mag_filt, f32 min_lod, f32 max_lod, f32 lod_bias,
                            u8 bias_clamp, u8 do_edge_lod, u32 max_aniso);
extern void GXLoadTexObj(MfxTexObj* obj, u32 id);
extern void GXInvalidateTexAll(void);
extern void HSD_JObjSetupMatrixSub(void* jobj);

/* host/gen6_mega.inc: the effect file (0 when the launcher made none) and a line in the log */
extern u8* colo_megafx_file(void);
extern void colo_megafx_note(u32 what, u32 a, u32 b, u32 c);

#define MU8(p, o) (*(u8*)((u8*)(p) + (o)))
#define MU16(p, o) (*(u16*)((u8*)(p) + (o)))
#define MU32(p, o) (*(u32*)((u8*)(p) + (o)))
#define MF32(p, o) (*(f32*)((u8*)(p) + (o)))

#define MGFX 0x4D474658u
#define MFX_RUNS 2
#define MFX_BALL 3.0f        /* the ball's radius, in GameCube units (30 cm on the 3DS) */
#define MFX_VERTEX 40        /* position, colour, three texture coordinates */

/* A JObj (HSD's): +0x08 next, +0x10 child, +0x14 flags, +0x44 its world matrix */
#define MJOBJ_NEXT(j) (*(void**)((u8*)(j) + 0x08))
#define MJOBJ_CHILD(j) (*(void**)((u8*)(j) + 0x10))

typedef struct {
    u8 on;                   /* playing */
    u8 set;                  /* which of the file's effects */
    s32 frame;               /* the effect's frame (60 a second) */
    f32 feet[3], middle[3];  /* where the Pokemon stood when it began */
    f32 scale;               /* the effect's size for it: the ball about it */
    void* camera;            /* (XD: the camera the Pokemon is drawn with) */
} MfxRun;
static MfxRun mfx_runs[MFX_RUNS];

static u8* mfx_part(u8* file, u32 i) { return file + MU32(file, MU32(file, 0x0C) + 4 * i); }
/* an effect of the file (0 Mega Evolution, 1 and 2 Primal Reversion, Kyogre's and Groudon's): +0 its first part, +2 how
 * many, +4 the frame the model changes on, +6 its last frame */
static u8* mfx_set(u8* file, u32 set) { return file + MU32(file, 0x1C) + 16 * (set < MU32(file, 0x18) ? set : 0); }

/* ---- where the Pokemon is: its joints' places, as its model has them now ---- */
static void mfx_joints(void* j, f32 lo[3], f32 hi[3], u32* n)
{
    while (j) {
        f32* m = (f32*)((u8*)j + 0x44);
        u32 k;
        if (!(MU32(j, 0x14) & 0x800000) && (MU32(j, 0x14) & 0x40)) HSD_JObjSetupMatrixSub(j);
        for (k = 0; k < 3; k++) {
            f32 v = m[k * 4 + 3];
            if (*n == 0 || v < lo[k]) lo[k] = v;
            if (*n == 0 || v > hi[k]) hi[k] = v;
        }
        (*n)++;
        if (MJOBJ_CHILD(j)) mfx_joints(MJOBJ_CHILD(j), lo, hi, n);
        j = MJOBJ_NEXT(j);
    }
}

/* the farthest of its joints from a point, squared */
static f32 mfx_reach(void* j, const f32 c[3])
{
    f32 best = 0.0f;
    while (j) {
        f32* m = (f32*)((u8*)j + 0x44);
        f32 dx = m[3] - c[0], dy = m[7] - c[1], dz = m[11] - c[2], d = dx * dx + dy * dy + dz * dz, k;
        if (d > best) best = d;
        if (MJOBJ_CHILD(j) && (k = mfx_reach(MJOBJ_CHILD(j), c)) > best) best = k;
        j = MJOBJ_NEXT(j);
    }
    return best;
}
static f32 mfx_sqrt(f32 x)   /* (Newton's: the units of both games have their own square roots) */
{
    f32 r = x > 1.0f ? x : 1.0f;
    u32 i;
    if (x <= 0.0f) return 0.0f;
    for (i = 0; i < 24; i++) r = 0.5f * (r + x / r);
    return r;
}

/* the glue's: the model's root JObj, and its joints' world matrices brought up to date */
static void* mfx_model_jobj(void* model);
static void mfx_model_matrices(void* model);

/* start the effect on a model (where it stands now, sized to it); camera: XD's for it */
static MfxRun* mfx_start(void* model, void* camera, u32 set)
{
    u8* file = colo_megafx_file();
    MfxRun* r = &mfx_runs[0];
    f32 lo[3], hi[3], height, across, radius;
    u32 n = 0, i;
    if (!file || MU32(file, 0) != MGFX || !model) return NULL;
    for (i = 0; i < MFX_RUNS; i++)
        if (!mfx_runs[i].on) { r = &mfx_runs[i]; break; }
    mfx_model_matrices(model);
    mfx_joints(mfx_model_jobj(model), lo, hi, &n);
    if (n == 0) return NULL;
    /* where it stands: its root joint's place across (its body's, which a long tail or neck doesn't pull aside), the
     * lowest joint's height (its feet, on the ground) */
    {
        f32* root = (f32*)((u8*)mfx_model_jobj(model) + 0x44);
        r->feet[0] = root[3];
        r->feet[1] = lo[1];
        r->feet[2] = root[11];
    }
    height = hi[1] - lo[1];
    across = (hi[0] - lo[0]) > (hi[2] - lo[2]) ? hi[0] - lo[0] : hi[2] - lo[2];
    /* the ball (the shell, the jewel) about it: past its farthest joint from halfway up it, as joints stop short of the
     * top of its head, its snout and the ends of its wings; at most so big that a long tail doesn't make it fill the
     * screen */
    r->middle[0] = r->feet[0];
    r->middle[1] = lo[1] + height * 0.5f;
    r->middle[2] = r->feet[2];
    radius = mfx_sqrt(mfx_reach(mfx_model_jobj(model), r->middle)) * 0.9f;
    if (radius < height * 0.75f) radius = height * 0.75f;
    r->scale = radius / MFX_BALL;
    if (r->scale < 0.6f) r->scale = 0.6f;
    if (r->scale > 9.5f) r->scale = 9.5f;
    radius = r->scale * MFX_BALL;
    r->middle[1] = lo[1] + radius * 0.7f;   /* (the ball's bottom a little below its feet) */
    if (r->middle[1] > lo[1] + height * 0.75f) r->middle[1] = lo[1] + height * 0.75f;
    if (r->middle[1] < lo[1] + height * 0.4f) r->middle[1] = lo[1] + height * 0.4f;
    r->camera = camera;
    r->set = (u8)set;
    r->frame = 0;
    r->on = 1;
    colo_megafx_note(1, (u32)(s32)(r->scale * 1000.0f), (u32)(s32)(height * 1000.0f), (u32)(s32)(across * 1000.0f));
    return r;
}

static s32 mfx_any(void)
{
    u32 i;
    for (i = 0; i < MFX_RUNS; i++)
        if (mfx_runs[i].on) return 1;
    return 0;
}

/* each 1/60 s step of the game's particles */
static void mfx_update(u32 steps)
{
    u8* file;
    u32 i;
    if (!mfx_any()) return;   /* (the file is read the first time an effect starts, not on the title screen's first frame) */
    file = colo_megafx_file();
    for (i = 0; i < MFX_RUNS; i++) {
        MfxRun* r = &mfx_runs[i];
        if (!r->on) continue;
        r->frame += (s32)steps;
        if (!file || r->frame >= (s32)MU16(mfx_set(file, r->set), 6)) r->on = 0;
    }
}

/* ---- drawing ---- */
static void mfx_mul(f32 a[3][4], f32 b[3][4], f32 out[3][4])
{
    f32 t[3][4];
    u32 i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++)
            t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (j == 3 ? a[i][3] : 0.0f);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++) out[i][j] = t[i][j];
}

static MfxColor mfx_colour(u8* c)
{
    MfxColor k;
    k.r = c[0]; k.g = c[1]; k.b = c[2]; k.a = c[3];
    return k;
}

/* a material's state for a frame of its part */
static void mfx_material(u8* file, u8* part, u8* mat, u32 f)
{
    u32 nstages = MU8(mat, 8), nunits = MU8(mat, 9), nkonst = MU8(mat, 10), i;
    u8* frame = part + MU32(mat, 0x18) + MU32(mat, 0x1C) * f;
    MfxTexObj obj;
    for (i = 0; i < nunits; i++) {
        u8* tex = file + MU32(file, 0x14) + 16 * MU16(mat, 0x20 + 4 * i);
        f32 m[3][4];
        f32* uv = (f32*)(frame + 24 + 24 * i);
        GXInitTexObj(&obj, file + MU32(tex, 12), MU16(tex, 0), MU16(tex, 2), MU32(tex, 4), MU8(tex, 8), MU8(tex, 9), 0);
        GXInitTexObjLOD(&obj, 1, 1, 0.0f, 0.0f, 0.0f, 0, 0, 0);
        GXLoadTexObj(&obj, i);
        m[0][0] = uv[0]; m[0][1] = uv[1]; m[0][2] = 0.0f; m[0][3] = uv[2];
        m[1][0] = uv[3]; m[1][1] = uv[4]; m[1][2] = 0.0f; m[1][3] = uv[5];
        m[2][0] = 0.0f; m[2][1] = 0.0f; m[2][2] = 1.0f; m[2][3] = 0.0f;
        GXLoadTexMtxImm(m, 30 + 3 * i, 1);
        GXSetTexCoordGen2(i, 1, 4 + i, 30 + 3 * i, 0, 125);
    }
    GXSetNumTexGens((u8)nunits);
    for (i = 0; i < nkonst; i++) GXSetTevKColor(i, mfx_colour(frame + 4 * MU8(mat, 0x14 + i)));
    if (MU8(mat, 11)) GXSetTevColor(3, mfx_colour(frame + 4 * MU8(mat, 12)));
    else GXSetTevColor(3, mfx_colour(mat + 0x10));
    GXSetNumTevStages((u8)nstages);
    for (i = 0; i < nstages; i++) {
        u8* s = mat + 0x30 + 16 * i;
        u32 tex = MU8(s, 0), cp = MU8(s, 8), ap = MU8(s, 13);
        GXSetTevOrder(i, tex, tex, 4);
        GXSetTevDirect(i);
        GXSetTevSwapMode(i, 0, MU8(s, 1) ? 3 : 0);
        GXSetTevKColorSel(i, MU8(s, 2));
        GXSetTevKAlphaSel(i, MU8(s, 3));
        GXSetTevColorIn(i, MU8(s, 4), MU8(s, 5), MU8(s, 6), MU8(s, 7));
        GXSetTevColorOp(i, cp & 1, (cp >> 1) & 3, (cp >> 3) & 3, 1, cp >> 5);
        GXSetTevAlphaIn(i, MU8(s, 9), MU8(s, 10), MU8(s, 11), MU8(s, 12));
        GXSetTevAlphaOp(i, ap & 1, (ap >> 1) & 3, (ap >> 3) & 3, 1, ap >> 5);
    }
    if (MU8(mat, 0)) GXSetBlendMode(1, MU8(mat, 1), MU8(mat, 2), 0);
    else GXSetBlendMode(0, 1, 0, 0);
    GXSetZMode(1, 3, MU8(mat, 3));
    GXSetAlphaCompare(MU8(mat, 4), MU8(mat, 5), 0, 7, 0);
    GXSetZCompLoc(MU8(mat, 4) == 7 ? 1 : 0);
}

/* where a part stands for a run: at the feet or the middle, the run's size, as the battle has it or turned to the
 * camera (its +z toward it), times the camera's view */
static void mfx_place(MfxRun* r, u8* part, f32 view[3][4], f32 out[3][4])
{
    f32 p[3][4];
    f32* at = MU8(part, 0x2A) ? r->middle : r->feet;
    f32 s = r->scale, ahead = 0.0f;
    u32 i, j;
    if (MU8(part, 0x2B)) {
        /* one turned to the camera stands nearer it (along the view's third row, toward the camera): the shell, the
         * jewel and the mark in front of the Pokemon's head and snout, as in the 3DS's shots, which look at it from
         * straight ahead. Its near side (about 0.85 of the ball's radius in front of it) stays well short of a camera
         * that is close, and the part is made smaller where even that won't do */
        f32 d = -(view[2][0] * at[0] + view[2][1] * at[1] + view[2][2] * at[2] + view[2][3]), radius = s * MFX_BALL;
        ahead = radius * 0.5f;
        if (ahead + radius * 0.85f > d * 0.7f) {
            ahead = d * 0.7f - radius * 0.85f;
            if (ahead < 0.0f) {
                ahead = 0.0f;
                if (d > 0.0f) s = d * 0.7f / (0.85f * MFX_BALL);
            }
        }
    }
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            p[i][j] = MU8(part, 0x2B) ? view[j][i] * s : (i == j ? s : 0.0f);
    for (i = 0; i < 3; i++) p[i][3] = at[i] + view[2][i] * ahead;
    mfx_mul(view, p, out);
}

static u8 mfx_drawing;
static void mfx_begin(f32 view[3][4])
{
    mfx_drawing = 1;
    HSD_FogSet(NULL);
    GXInvalidateTexAll();   /* (its textures are new to the GPU's cache, which XD's keeps by address) */
    GXClearVtxDesc();
    GXSetVtxDesc(9, 1);
    GXSetVtxDesc(11, 1);
    GXSetVtxDesc(13, 1);
    GXSetVtxDesc(14, 1);
    GXSetVtxDesc(15, 1);
    GXSetVtxAttrFmt(7, 9, 1, 4, 0);
    GXSetVtxAttrFmt(7, 11, 1, 5, 0);
    GXSetVtxAttrFmt(7, 13, 1, 4, 0);
    GXSetVtxAttrFmt(7, 14, 1, 4, 0);
    GXSetVtxAttrFmt(7, 15, 1, 4, 0);
    GXSetNumChans(1);
    GXSetChanCtrl(4, 0, 0, 1, 0, 0, 2);
    GXSetNumIndStages(0);
    GXSetTevSwapModeTable(3, 0, 1, 2, 0);   /* a texture's red as its alpha (GX_TEV_SWAP3, put back after) */
    GXSetAlphaUpdate(0);
    GXSetCullMode(0);
    GXSetCurrentMtx(0);
    (void)view;
}
static void mfx_done(void)
{
    if (!mfx_drawing) return;
    GXSetTevSwapModeTable(3, 2, 2, 2, 3);   /* GX's own: blue */
    HSD_StateInvalidate(-1);
    mfx_drawing = 0;
}

static void mfx_batches(MfxRun* r, u8* file, u8* part, f32 view[3][4], u32 layer)
{
    u32 f = (u32)r->frame - MU16(part, 0x28), nbones = MU16(part, 0x22), nmats = MU16(part, 0x24);
    u32 nb = MU16(part, 0x26), b, lastMat = 0xFFFF;
    f32 place[3][4], m[3][4];
    u8* bones = part + MU32(part, 0x30);
    u8* mats = part + MU32(part, 0x34);
    u8* batches = part + MU32(part, 0x38);
    mfx_place(r, part, view, place);
    for (b = 0; b < nb; b++) {
        u8* batch = batches + 16 * b;
        u32 mi = MU16(batch, 0), bone = MU16(batch, 2), count = MU32(batch, 4), v;
        u8* mat = mats + 0x100 * mi;
        u8* vert = part + MU32(batch, 8);
        if (mi >= nmats || MU8(mat, 7) != layer || count == 0) continue;
        if (mi != lastMat) { mfx_material(file, part, mat, f); lastMat = mi; }
        mfx_mul(place, (f32(*)[4])(bones + 48 * (f * nbones + bone)), m);
        GXLoadPosMtxImm(m, 0);
        GXBegin(0x90, 7, (u16)count);
        for (v = 0; v < count; v++, vert += MFX_VERTEX) {
            GXPosition3f32(MF32(vert, 0), MF32(vert, 4), MF32(vert, 8));
            GXColor4u8(MU8(vert, 12), MU8(vert, 13), MU8(vert, 14), MU8(vert, 15));
            GXTexCoord2f32(MF32(vert, 16), MF32(vert, 20));
            GXTexCoord2f32(MF32(vert, 24), MF32(vert, 28));
            GXTexCoord2f32(MF32(vert, 32), MF32(vert, 36));
        }
        GXEnd();
    }
}

/* the effect's runs, drawn with this camera: the opaque shell first, then what is blended */
static void mfx_draw(void* cobj, void* camera)
{
    u8* file;
    f32 view[3][4];
    u32 i, p, layer;
    if (!mfx_any() || !cobj) return;
    file = colo_megafx_file();
    if (!file) return;
    HSD_CObjGetViewingMtx(cobj, view);
    for (layer = 0; layer < 2; layer++) {
        for (i = 0; i < MFX_RUNS; i++) {
            MfxRun* r = &mfx_runs[i];
            if (!r->on || r->camera != camera) continue;
            u8* set = mfx_set(file, r->set);
            for (p = MU16(set, 0); p < (u32)MU16(set, 0) + MU16(set, 2) && p < MU32(file, 8); p++) {
                u8* part = mfx_part(file, p);
                s32 f = r->frame - (s32)MU16(part, 0x28);
                if (f < 0 || f >= (s32)MU16(part, 0x20)) continue;
                if (!mfx_drawing) mfx_begin(view);
                mfx_batches(r, file, part, view, layer);
            }
        }
    }
    mfx_done();
}
