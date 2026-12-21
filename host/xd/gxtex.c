/* XD: texture and palette objects in the SDK's own layout.
 *
 * XD's GS engine is its own GX layer: it reads GXTexObj and GXTlutObj field by field (the TLUT's load address, a
 * texture's mode and image words) to build GPU registers. sms_gx keeps those objects in a layout of its own, so for XD
 * these functions keep them as the SDK does (ported from the decomp's src/dolphin/gx/GXTexture.c), big-endian in game
 * memory, and loading one sends the registers the SDK sends, through the write-gather pipe: straight to the GPU, or
 * into the FIFO being recorded (host/xd/gxfifo.c). tools/link.py renames the game's calls to these colo_ functions.
 *
 * GXTexObj: mode0 +0, mode1 +4, image0 +8, image3 +C, userData +10, fmt +14, tlutName +18, loadCnt +1C (u16),
 * loadFmt +1E, flags +1F. GXTlutObj: tlut +0, loadTlut0 +4, numEntries +8 (u16). */
#include "../colo.h"
#include <math.h>

extern void GXPC_Write8(u8 v);
extern void GXPC_Write32(u32 v);

static u32 field(u32 reg, int size, int shift, u32 v) { u32 m = ((1u << size) - 1) << shift; return (reg & ~m) | ((v << shift) & m); }
static void bp(u32 v) { GXPC_Write8(0x61); GXPC_Write32(v); }

static const u8 Mode0Ids[8] = { 0x80, 0x81, 0x82, 0x83, 0xA0, 0xA1, 0xA2, 0xA3 };
static const u8 Mode1Ids[8] = { 0x84, 0x85, 0x86, 0x87, 0xA4, 0xA5, 0xA6, 0xA7 };
static const u8 Image0Ids[8] = { 0x88, 0x89, 0x8A, 0x8B, 0xA8, 0xA9, 0xAA, 0xAB };
static const u8 Image1Ids[8] = { 0x8C, 0x8D, 0x8E, 0x8F, 0xAC, 0xAD, 0xAE, 0xAF };
static const u8 Image2Ids[8] = { 0x90, 0x91, 0x92, 0x93, 0xB0, 0xB1, 0xB2, 0xB3 };
static const u8 Image3Ids[8] = { 0x94, 0x95, 0x96, 0x97, 0xB4, 0xB5, 0xB6, 0xB7 };
static const u8 TlutIds[8] = { 0x98, 0x99, 0x9A, 0x9B, 0xB8, 0xB9, 0xBA, 0xBB };
static const u8 GX2HWFiltConv[6] = { 0x00, 0x04, 0x01, 0x05, 0x02, 0x06 };

static int ilog2(u32 v) { return 31 - __builtin_clz(v ? v : 1); }

void colo_GXInitTexObj(gptr obj, gptr image, u16 width, u16 height, u32 format, u32 wrap_s, u32 wrap_t, u8 mipmap)
{
    u32 mode0 = 0, mode1 = 0, image0 = 0, image3 = 0; u8 flags = 0, loadFmt; int rowT, colT;
    memset(G(obj), 0, 0x20);
    mode0 = field(mode0, 2, 0, wrap_s); mode0 = field(mode0, 2, 2, wrap_t); mode0 = field(mode0, 1, 4, 1);
    if (mipmap) {
        flags |= 1;
        mode0 = field(mode0, 3, 5, (format == 8 || format == 9 || format == 10) ? 5 : 6);
        u32 maxLOD = width > height ? (u32)ilog2(width) : (u32)ilog2(height);
        mode1 = field(mode1, 8, 8, (u8)(16.0f * (f32)maxLOD));
    } else {
        mode0 = field(mode0, 3, 5, 4);
    }
    image0 = field(image0, 10, 0, width - 1u); image0 = field(image0, 10, 10, height - 1u); image0 = field(image0, 4, 20, format & 0xF);
    image3 = field(image3, 21, 0, (image >> 5) & 0x01FFFFFF);
    switch (format & 0xF) {
    case 0: case 8: loadFmt = 1; rowT = 3; colT = 3; break;
    case 1: case 2: case 9: loadFmt = 2; rowT = 3; colT = 2; break;
    case 3: case 4: case 5: case 10: loadFmt = 2; rowT = 2; colT = 2; break;
    case 6: loadFmt = 3; rowT = 2; colT = 2; break;
    case 14: loadFmt = 0; rowT = 3; colT = 3; break;
    default: loadFmt = 2; rowT = 2; colT = 2; break;
    }
    u32 rowC = (width + (1u << rowT) - 1) >> rowT, colC = (height + (1u << colT) - 1) >> colT;
    flags |= 2;
    wr32(obj + 0x0, mode0); wr32(obj + 0x4, mode1); wr32(obj + 0x8, image0); wr32(obj + 0xC, image3);
    wr32(obj + 0x14, format); wr16(obj + 0x1C, (u16)((rowC * colC) & 0x7FFF)); wr8(obj + 0x1E, loadFmt); wr8(obj + 0x1F, flags);
}

void colo_GXInitTexObjCI(gptr obj, gptr image, u16 width, u16 height, u32 format, u32 wrap_s, u32 wrap_t, u8 mipmap, u32 tlut_name)
{
    colo_GXInitTexObj(obj, image, width, height, format, wrap_s, wrap_t, mipmap);
    wr8(obj + 0x1F, rd8(obj + 0x1F) & ~2u);
    wr32(obj + 0x18, tlut_name);
}

void colo_GXInitTexObjLOD(gptr obj, u32 min_filt, u32 mag_filt, f32 min_lod, f32 max_lod, f32 lod_bias, u8 bias_clamp, u8 do_edge_lod, u32 max_aniso)
{
    u32 mode0 = rd32(obj), mode1 = rd32(obj + 4);
    if (lod_bias < -4.0f) lod_bias = -4.0f; else if (lod_bias >= 4.0f) lod_bias = 3.99f;
    mode0 = field(mode0, 8, 9, (u8)(s8)(32.0f * lod_bias));
    mode0 = field(mode0, 1, 4, mag_filt == 1 ? 1 : 0);
    mode0 = field(mode0, 3, 5, GX2HWFiltConv[min_filt < 6 ? min_filt : 0]);
    mode0 = field(mode0, 1, 8, do_edge_lod ? 0 : 1);
    mode0 = field(mode0, 1, 17, 0); mode0 = field(mode0, 1, 18, 0);
    mode0 = field(mode0, 2, 19, max_aniso); mode0 = field(mode0, 1, 21, bias_clamp);
    if (min_lod < 0.0f) min_lod = 0.0f; else if (min_lod > 10.0f) min_lod = 10.0f;
    if (max_lod < 0.0f) max_lod = 0.0f; else if (max_lod > 10.0f) max_lod = 10.0f;
    mode1 = field(mode1, 8, 0, (u8)(16.0f * min_lod)); mode1 = field(mode1, 8, 8, (u8)(16.0f * max_lod));
    wr32(obj, mode0); wr32(obj + 4, mode1);
}

void colo_GXInitTexObjWrapMode(gptr obj, u32 sm, u32 tm)
{
    u32 mode0 = rd32(obj);
    mode0 = field(mode0, 2, 0, sm); mode0 = field(mode0, 2, 2, tm);
    wr32(obj, mode0);
}
void colo_GXInitTexObjTlut(gptr obj, u32 tlut_name) { wr32(obj + 0x18, tlut_name); }

void colo_GXInitTlutObj(gptr t, gptr lut, u32 fmt, u16 n)
{
    wr32(t, field(0, 2, 10, fmt));
    wr32(t + 4, field(field(0, 21, 0, (lut & 0x3FFFFFFF) >> 5), 8, 24, 0x64));
    wr16(t + 8, n);
}

/* the SDK's default regions (GXInit): eight texture caches, sixteen 256-entry TLUTs and four 1024-entry ones */
static u32 tlut_load1(u32 name)
{
    u32 tmem, size;
    if (name < 16) { tmem = 0xC0000 + name * 0x2000; size = 16; }
    else { tmem = 0xE0000 + (name - 16) * 0x8000; size = 64; }
    return field(field(field(0, 10, 0, (tmem - 0x80000) >> 9), 11, 10, size), 8, 24, 0x65);
}
static u32 region_tlut[20];   /* each region's TLUT word as its last load left it (GXLoadTlut) */
static int next_region;

void colo_GXLoadTlut(gptr t, u32 name)
{
    if (name >= 20) return;
    u32 load1 = tlut_load1(name);
    bp(rd32(t + 4));
    bp(load1);
    u32 tl = field(rd32(t), 10, 0, load1 & 0x3FF);
    wr32(t, tl);
    region_tlut[name] = tl;
}

void colo_GXLoadTexObj(gptr obj, u32 id)
{
    if (id >= 8) return;
    int r = next_region++ & 7;
    u32 tmem_even = (u32)r * 0x8000, tmem_odd = 0x80000 + (u32)r * 0x8000;
    u32 img1 = field(field(field(0, 15, 0, tmem_even >> 5), 3, 15, 3), 3, 18, 3);
    u32 img2 = field(field(field(0, 15, 0, tmem_odd >> 5), 3, 15, 3), 3, 18, 3);
    bp(field(rd32(obj + 0x0), 8, 24, Mode0Ids[id]));
    bp(field(rd32(obj + 0x4), 8, 24, Mode1Ids[id]));
    bp(field(rd32(obj + 0x8), 8, 24, Image0Ids[id]));
    bp(field(img1, 8, 24, Image1Ids[id]));
    bp(field(img2, 8, 24, Image2Ids[id]));
    bp(field(rd32(obj + 0xC), 8, 24, Image3Ids[id]));
    if (!(rd8(obj + 0x1F) & 2)) {
        u32 name = rd32(obj + 0x18);
        if (name < 20) bp(field(region_tlut[name], 8, 24, TlutIds[id]));
    }
}
