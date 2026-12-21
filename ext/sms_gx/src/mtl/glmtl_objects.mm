// glmtl: buffers, textures, samplers, renderbuffers, framebuffers, queries,
// sync objects, pixel reads and blits.
#include "glmtl_impl.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace glmtl {

State S;
Names<Buffer> g_buffers;
Names<Texture> g_textures;
Names<Renderbuffer> g_renderbuffers;
Names<Framebuffer> g_framebuffers;
Names<SamplerObj> g_samplers;
Names<VertexArray> g_vertexArrays;
Names<Shader> g_shaders;
Names<Program> g_programs;
Names<Query> g_queries;

// ------------------------------------------------------------------ buffers
static bool bufferBusy(const Buffer* b) { return b->lastUse >= currentSerial() || !serialDone(b->lastUse); }

void destroyBuffer(Buffer* b) {
    b->buf = nil;
    b->map = nullptr;
    b->size = 0;
    b->pendingConv.clear();
}

// (Re)allocates b's storage: shared memory, which the CPU writes and the GPU
// reads in place, as GL's persistently mapped buffers.
static bool allocBuffer(Buffer* b, size_t size) {
    destroyBuffer(b);
    b->buf = [D.dev newBufferWithLength:std::max<size_t>(size, 16) options:MTLResourceStorageModeShared];
    if (!b->buf) {
        logmsg("Metal: could not make a %zu KiB buffer", size >> 10);
        return false;
    }
    b->map = static_cast<uint8_t*>(b->buf.contents);
    b->size = size;
    b->lastUse = b->lastWrite = 0;
    return true;
}

static Buffer* boundBuffer(GLenum target) {
    GLuint n = 0;
    switch (target) {
    case GL_ARRAY_BUFFER: n = S.arrayBuffer; break;
    case GL_ELEMENT_ARRAY_BUFFER: {
        VertexArray* va = g_vertexArrays.get(S.vao);
        n = va ? va->elementBuffer : 0;
        break;
    }
    case GL_PIXEL_PACK_BUFFER: n = S.packBuffer; break;
    case GL_PIXEL_UNPACK_BUFFER: n = S.unpackBuffer; break;
    case GL_UNIFORM_BUFFER: n = S.uniformBuffer; break;
    default: break;
    }
    return g_buffers.get(n);
}

void bufferData(GLenum target, GLsizeiptr size, const void* data, GLenum) {
    Buffer* b = boundBuffer(target);
    if (!b) return;
    if (!b->buf || bufferBusy(b) || b->size != size_t(size)) {
        if (!allocBuffer(b, size_t(size))) return;
    }
    b->pendingConv.clear();
    if (data && size > 0) memcpy(b->map, data, size_t(size));
}

void bufferStorage(GLenum target, GLsizeiptr size, const void* data, GLbitfield) {
    Buffer* b = boundBuffer(target);
    if (!b) return;
    if (!allocBuffer(b, size_t(size))) return;
    if (data && size > 0) memcpy(b->map, data, size_t(size));
}

void bufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) {
    Buffer* b = boundBuffer(target);
    if (!b || !b->buf || size <= 0 || size_t(offset + size) > b->size) return;
    if (!bufferBusy(b)) {
        memcpy(b->map + offset, data, size_t(size));
        return;
    }
    // queued draws still read it: copy in order on the GPU
    RingAlloc st = g_staging.alloc(size_t(size), 16);
    memcpy(st.ptr, data, size_t(size));
    [mainBlit() copyFromBuffer:st.buffer sourceOffset:st.offset toBuffer:b->buf destinationOffset:NSUInteger(offset) size:NSUInteger(size)];
    b->lastUse = b->lastWrite = currentSerial();
}

// Depth read into a buffer is 32-bit float: GL's unsigned 32-bit values.
static void convertDepth(uint8_t* at, size_t count) {
    uint32_t* p = reinterpret_cast<uint32_t*>(at);
    for (size_t i = 0; i < count; i++) {
        float f;
        memcpy(&f, &p[i], 4);
        f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
        p[i] = uint32_t(double(f) * 4294967295.0 + 0.5);
    }
}

static void applyConversions(Buffer* b) {
    for (const Buffer::Conv& c : b->pendingConv) {
        if (c.offset + c.count * 4 > b->size) continue;
        convertDepth(b->map + c.offset, c.count);
    }
    b->pendingConv.clear();
}

void* mapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access) {
    Buffer* b = boundBuffer(target);
    if (!b || !b->buf || size_t(offset + length) > b->size) return nullptr;
    if (!(access & GL_MAP_UNSYNCHRONIZED_BIT)) {
        if (access & GL_MAP_READ_BIT) waitSerial(b->lastWrite);
        if (access & GL_MAP_WRITE_BIT) {
            if ((access & GL_MAP_INVALIDATE_BUFFER_BIT) && bufferBusy(b)) allocBuffer(b, b->size);
            else waitSerial(b->lastUse);
        }
    }
    if ((access & GL_MAP_READ_BIT) && !b->pendingConv.empty()) applyConversions(b);
    b->mapAccess = access;
    return b->map + offset;
}

GLboolean unmapBuffer(GLenum target) {
    Buffer* b = boundBuffer(target);
    if (!b || !b->buf) return GL_FALSE;
    b->mapAccess = 0;
    return GL_TRUE;
}

// ------------------------------------------------------------------ textures
static MTLPixelFormat textureFormat(GLint ifmt) {
    switch (ifmt) {
    case GL_RGBA8: case GL_RGBA: return MTLPixelFormatRGBA8Unorm;
    case GL_RGBA32F: return MTLPixelFormatRGBA32Float;
    case GL_R8: case GL_RED: return MTLPixelFormatR8Unorm;
    case GL_RG8: case GL_RG: return MTLPixelFormatRG8Unorm;
    // Apple's GPUs have no 24-bit depth
    case GL_DEPTH_COMPONENT24: case GL_DEPTH_COMPONENT: case GL_DEPTH_COMPONENT32F: case GL_DEPTH_COMPONENT32:
    case GL_DEPTH_COMPONENT16:
        return MTLPixelFormatDepth32Float;
    case 0x83F0: case 0x83F1: return MTLPixelFormatBC1_RGBA;  // GL_COMPRESSED_RGB(A)_S3TC_DXT1_EXT
    case 0x83F2: return MTLPixelFormatBC2_RGBA;               // DXT3
    case 0x83F3: return MTLPixelFormatBC3_RGBA;               // DXT5
    case 0x8E8C: return MTLPixelFormatBC7_RGBAUnorm;          // GL_COMPRESSED_RGBA_BPTC_UNORM
    default: return MTLPixelFormatRGBA8Unorm;
    }
}

static uint32_t texelBytes(MTLPixelFormat f) {
    switch (f) {
    case MTLPixelFormatRGBA32Float: return 16;
    case MTLPixelFormatR8Unorm: return 1;
    case MTLPixelFormatRG8Unorm: return 2;
    default: return 4;
    }
}

static bool isCompressed(MTLPixelFormat f) {
    return f == MTLPixelFormatBC1_RGBA || f == MTLPixelFormatBC2_RGBA || f == MTLPixelFormatBC3_RGBA || f == MTLPixelFormatBC7_RGBAUnorm;
}
static uint32_t blockBytes(MTLPixelFormat f) { return f == MTLPixelFormatBC1_RGBA ? 8 : 16; }

static uint32_t fullChain(uint32_t w, uint32_t h) {
    uint32_t n = 1, m = std::max(w, h);
    while (m > 1) {
        m >>= 1;
        n++;
    }
    return n;
}

static Texture* boundTexture() { return S.activeUnit < kMaxUnits ? g_textures.get(S.textures[S.activeUnit]) : nullptr; }

// Uploads tightly packed data into a level region. Into the segment's upload
// command buffer when the main one has not used the image yet, else in order.
static void uploadRegion(Image* img, uint32_t level, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void* data, size_t bytes) {
    RingAlloc st = g_staging.alloc(bytes, 16);
    memcpy(st.ptr, data, bytes);
    const bool hoist = img->lastMain < currentSerial();
    id<MTLBlitCommandEncoder> enc = hoist ? uploadBlit() : mainBlit();
    const bool comp = isCompressed(img->format);
    const size_t row = comp ? size_t((w + 3) / 4) * blockBytes(img->format) : size_t(w) * texelBytes(img->format);
    [enc copyFromBuffer:st.buffer sourceOffset:st.offset sourceBytesPerRow:row sourceBytesPerImage:bytes
             sourceSize:MTLSizeMake(w, h, 1) toTexture:img->tex destinationSlice:0 destinationLevel:level
      destinationOrigin:MTLOriginMake(x, y, 0)];
    img->written = true;
    img->lastUse = currentSerial();
    if (!hoist) img->lastMain = currentSerial();
}

static size_t levelBytes(MTLPixelFormat f, uint32_t w, uint32_t h) {
    if (isCompressed(f)) return size_t((w + 3) / 4) * ((h + 3) / 4) * blockBytes(f);
    return size_t(w) * h * texelBytes(f);
}

// Makes (or remakes, with more levels) t's image and gives it the pending uploads.
bool realizeTexture(Texture* t) {
    if (!t || t->format == MTLPixelFormatInvalid || !t->w || !t->h || !t->specified) return t && t->img;
    uint32_t top = 0;
    for (uint32_t l = 0; l < 32; l++)
        if (t->specified & (1u << l)) top = l;
    const uint32_t full = fullChain(t->w, t->h);
    uint32_t levels = top + 1;
    if (t->maxLevel < 1000) levels = std::max(levels, std::min(full, uint32_t(t->maxLevel) + 1));
    levels = std::min(levels, full);
    const bool attachment = !isCompressed(t->format);
    Image* img = t->img;
    if (img && (img->format != t->format || img->w != t->w || img->h != t->h)) {
        destroyImage(img);
        img = t->img = nullptr;
    }
    if (img && img->levels <= top) {  // levels added after the first use: a bigger image, the old levels copied over
        Image* bigger = createImage(t->format, t->w, t->h, levels, 1, attachment, t->opaque);
        if (!bigger) return false;
        const bool hoist = img->lastMain < currentSerial();
        id<MTLBlitCommandEncoder> enc = hoist ? uploadBlit() : mainBlit();
        for (uint32_t l = 0; l < img->levels; l++)
            [enc copyFromTexture:img->tex sourceSlice:0 sourceLevel:l toTexture:bigger->tex destinationSlice:0 destinationLevel:l
                      sliceCount:1 levelCount:1];
        bigger->written = img->written;
        bigger->lastUse = currentSerial();
        if (!hoist) bigger->lastMain = currentSerial();
        destroyImage(img);
        img = t->img = bigger;
        t->version++;
    }
    if (!img) {
        img = t->img = createImage(t->format, t->w, t->h, levels, 1, attachment, t->opaque);
        if (!img) return false;
        t->version++;
    }
    if (!t->pending.empty()) {
        for (const Texture::Pending& p : t->pending)
            if (p.level < img->levels) uploadRegion(img, p.level, p.x, p.y, p.w, p.h, p.data.data(), p.data.size());
        t->pending.clear();
    }
    return true;
}

// Takes GL's client-memory pixels (unpack row length and alignment) as tight rows.
static void packRows(const void* pixels, uint32_t w, uint32_t h, uint32_t bpp, std::vector<uint8_t>& out) {
    const size_t row = size_t(w) * bpp;
    size_t pitch = size_t(S.unpackRowLength > 0 ? S.unpackRowLength : GLint(w)) * bpp;
    const size_t align = size_t(S.unpackAlign > 0 ? S.unpackAlign : 1);
    pitch = (pitch + align - 1) / align * align;
    out.resize(row * h);
    const uint8_t* src = static_cast<const uint8_t*>(pixels);
    if (pitch == row) memcpy(out.data(), src, row * h);
    else
        for (uint32_t y = 0; y < h; y++) memcpy(out.data() + row * y, src + pitch * y, row);
}

// Textures holding uploads until their image is made (their levels known):
// made at the end of the frame, or at once when they hold over 64 MiB, so
// the copies do not pile up in memory (a texture pack sends hundreds of
// replacements before any of them is drawn).
static std::vector<GLuint> s_pendingTex;
static size_t s_pendingBytes = 0;

void realizePending() {
    std::vector<GLuint> names;
    names.swap(s_pendingTex);
    s_pendingBytes = 0;
    for (GLuint n : names)
        if (Texture* t = g_textures.get(n))
            if (!t->pending.empty()) realizeTexture(t);
}

static void storeLevel(Texture* t, uint32_t level, uint32_t x, uint32_t y, uint32_t w, uint32_t h, std::vector<uint8_t>&& data) {
    if (t->img && level < t->img->levels && t->img->format == t->format) {
        uploadRegion(t->img, level, x, y, w, h, data.data(), data.size());
        return;
    }
    // not made yet (or without this level): kept until the first use. A whole
    // level replaces what was kept for it.
    if (x == 0 && y == 0 && w == std::max(1u, t->w >> level) && h == std::max(1u, t->h >> level))
        t->pending.erase(std::remove_if(t->pending.begin(), t->pending.end(),
                                        [level](const Texture::Pending& p) { return p.level == level; }),
                         t->pending.end());
    if (t->pending.empty() && S.activeUnit < kMaxUnits) s_pendingTex.push_back(S.textures[S.activeUnit]);
    s_pendingBytes += data.size();
    t->pending.push_back(Texture::Pending{level, x, y, w, h, std::move(data)});
    if (s_pendingBytes > (size_t(64) << 20)) realizePending();
}

void texImage2D(GLint level, GLint ifmt, GLsizei w, GLsizei h, GLenum format, GLenum type, const void* pixels, bool compressed,
                GLsizei compressedBytes) {
    Texture* t = boundTexture();
    if (!t || w <= 0 || h <= 0 || level < 0 || level > 15) return;
    const MTLPixelFormat f = textureFormat(ifmt);
    const uint32_t lw = uint32_t(w), lh = uint32_t(h);
    if (level == 0) {
        if (f != t->format || lw != t->w || lh != t->h) {
            // a new size or format: GL forgets the other levels
            destroyImage(t->img);
            t->img = nullptr;
            t->pending.clear();
            t->specified = 0;
            t->format = f;
            t->opaque = ifmt == 0x83F0;
            t->w = lw;
            t->h = lh;
            t->compressed = compressed;
        } else if (t->img && t->img->lastUse >= currentSerial() && pixels && !(t->specified & ~1u)) {
            // the whole (single-level) image again while this segment uses
            // the old one: a fresh image, so the upload need not wait for it
            destroyImage(t->img);
            t->img = nullptr;
        }
    } else if (t->format == MTLPixelFormatInvalid) {
        t->format = f;
        t->opaque = ifmt == 0x83F0;
        t->w = lw << level;
        t->h = lh << level;
    }
    t->specified |= 1u << level;
    t->version++;
    if (!pixels) return;
    std::vector<uint8_t> data;
    if (compressed) {
        const size_t need = levelBytes(f, lw, lh);
        data.assign(static_cast<const uint8_t*>(pixels), static_cast<const uint8_t*>(pixels) + std::min(size_t(compressedBytes), need));
        data.resize(need);
    } else {
        packRows(pixels, lw, lh, texelBytes(f), data);
        if (format == GL_BGRA && f == MTLPixelFormatRGBA8Unorm)
            for (size_t i = 0; i + 3 < data.size(); i += 4) std::swap(data[i], data[i + 2]);
        (void)type;
    }
    storeLevel(t, uint32_t(level), 0, 0, lw, lh, std::move(data));
}

void texSubImage2D(GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, const void* pixels, bool compressed,
                   GLsizei compressedBytes) {
    Texture* t = boundTexture();
    if (!t || !pixels || w <= 0 || h <= 0 || level < 0 || t->format == MTLPixelFormatInvalid) return;
    std::vector<uint8_t> data;
    if (compressed) {
        const size_t need = levelBytes(t->format, uint32_t(w), uint32_t(h));
        data.assign(static_cast<const uint8_t*>(pixels), static_cast<const uint8_t*>(pixels) + std::min(size_t(compressedBytes), need));
        data.resize(need);
    } else {
        packRows(pixels, uint32_t(w), uint32_t(h), texelBytes(t->format), data);
        if (format == GL_BGRA && t->format == MTLPixelFormatRGBA8Unorm)
            for (size_t i = 0; i + 3 < data.size(); i += 4) std::swap(data[i], data[i + 2]);
    }
    storeLevel(t, uint32_t(level), uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h), std::move(data));
}

void texParameter(GLenum pname, GLint i, float f, bool isFloat) {
    Texture* t = boundTexture();
    if (!t) return;
    const GLint v = isFloat ? GLint(f) : i;
    const float fv = isFloat ? f : float(i);
    switch (pname) {
    case GL_TEXTURE_MIN_FILTER: t->minFilter = v; break;
    case GL_TEXTURE_MAG_FILTER: t->magFilter = v; break;
    case GL_TEXTURE_WRAP_S: t->wrapS = v; break;
    case GL_TEXTURE_WRAP_T: t->wrapT = v; break;
    case GL_TEXTURE_BASE_LEVEL: t->baseLevel = std::max(0, v); break;
    case GL_TEXTURE_MAX_LEVEL: t->maxLevel = std::max(0, v); break;
    case GL_TEXTURE_MIN_LOD: t->minLod = fv; break;
    case GL_TEXTURE_MAX_LOD: t->maxLod = fv; break;
    case GL_TEXTURE_LOD_BIAS: t->lodBias = fv; break;
    case 0x84FE: t->anisotropy = fv; break;  // GL_TEXTURE_MAX_ANISOTROPY
    default: return;
    }
    t->version++;
}

void generateMipmap() {
    Texture* t = boundTexture();
    if (!t || !t->w || t->compressed) return;
    const uint32_t full = fullChain(t->w, t->h);
    const uint32_t base = uint32_t(std::min<GLint>(t->baseLevel, GLint(full - 1)));
    const uint32_t top = std::min<uint32_t>(full - 1, uint32_t(std::min<GLint>(t->maxLevel, 31)));
    if (top <= base) return;
    for (uint32_t l = base + 1; l <= top; l++) t->specified |= 1u << l;
    t->version++;
    if (!realizeTexture(t)) return;
    Image* img = t->img;
    const bool hoist = img->lastMain < currentSerial();
    id<MTLBlitCommandEncoder> enc = hoist ? uploadBlit() : mainBlit();
    // a view from the base level to the top: Metal makes every level of what it is given from its first
    [enc generateMipmapsForTexture:imageView(img, base, std::min(top + 1, img->levels) - base)];
    img->lastUse = currentSerial();
    if (!hoist) img->lastMain = currentSerial();
}

void deleteTexture(GLuint n) {
    Texture* t = g_textures.get(n);
    if (!t) return;
    destroyImage(t->img);
    t->img = nullptr;
    for (GLuint& u : S.textures)
        if (u == n) u = 0;
    g_textures.remove(n);
}

// ------------------------------------------------------------------ samplers
namespace {
struct SamplerKey {
    uint32_t mag, min, mip, u, v;
    float minLod, maxLod, aniso;
    bool operator==(const SamplerKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};
struct SamplerKeyHash {
    size_t operator()(const SamplerKey& k) const {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&k);
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < sizeof k; i++) h = (h ^ p[i]) * 1099511628211ull;
        return size_t(h);
    }
};
std::unordered_map<SamplerKey, id<MTLSamplerState>, SamplerKeyHash> s_mtlSamplers;

MTLSamplerAddressMode wrapMode(GLint w) {
    switch (w) {
    case GL_CLAMP_TO_EDGE: return MTLSamplerAddressModeClampToEdge;
    case GL_MIRRORED_REPEAT: return MTLSamplerAddressModeMirrorRepeat;
    case GL_CLAMP_TO_BORDER: return MTLSamplerAddressModeClampToZero;  // GL's default border, transparent black
    default: return MTLSamplerAddressModeRepeat;
    }
}
bool mipFilter(GLint f) { return f != GL_NEAREST && f != GL_LINEAR; }
}  // namespace

static id<MTLSamplerState> mtlSampler(GLint minF, GLint magF, GLint wrapS, GLint wrapT, float minLod, float maxLod, float aniso) {
    SamplerKey k;
    memset(&k, 0, sizeof k);
    k.mag = magF == GL_NEAREST ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
    k.min = (minF == GL_NEAREST || minF == GL_NEAREST_MIPMAP_NEAREST || minF == GL_NEAREST_MIPMAP_LINEAR) ? MTLSamplerMinMagFilterNearest
                                                                                                          : MTLSamplerMinMagFilterLinear;
    k.mip = (minF == GL_NEAREST_MIPMAP_LINEAR || minF == GL_LINEAR_MIPMAP_LINEAR) ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNearest;
    k.u = uint32_t(wrapMode(wrapS));
    k.v = uint32_t(wrapMode(wrapT));
    // a filter without mipmaps samples the base level only: the view has one
    // level, and the LOD range only picks magnification or minification.
    // Metal's clamps are not below 0. (Each texture's LOD bias is the shaders',
    // as Metal's samplers have none.)
    k.minLod = std::max(0.0f, std::min(1000.0f, minLod));
    k.maxLod = std::max(k.minLod, std::min(1000.0f, maxLod));
    k.aniso = aniso > 1.0f ? std::min(aniso, 16.0f) : 1.0f;
    auto it = s_mtlSamplers.find(k);
    if (it != s_mtlSamplers.end()) return it->second;
    MTLSamplerDescriptor* d = [[MTLSamplerDescriptor alloc] init];
    d.magFilter = MTLSamplerMinMagFilter(k.mag);
    d.minFilter = MTLSamplerMinMagFilter(k.min);
    d.mipFilter = MTLSamplerMipFilter(k.mip);
    d.sAddressMode = MTLSamplerAddressMode(k.u);
    d.tAddressMode = MTLSamplerAddressMode(k.v);
    d.lodMinClamp = k.minLod;
    d.lodMaxClamp = k.maxLod;
    d.maxAnisotropy = NSUInteger(k.aniso);
    id<MTLSamplerState> s = [D.dev newSamplerStateWithDescriptor:d];
    s_mtlSamplers[k] = s;
    return s;
}

id<MTLSamplerState> utilitySampler(bool linear) {
    const GLint f = linear ? GL_LINEAR : GL_NEAREST;
    return mtlSampler(f, f, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, 0, 0, 1);
}

static Image* s_black = nullptr;

void textureBinding(GLuint n, GLuint sn, id<MTLTexture> __strong* outTex, id<MTLSamplerState> __strong* outSampler) {
    Texture* t = g_textures.get(n);
    bool ok = t && realizeTexture(t) && t->img;
    if (ok) {
        SamplerObj* so = g_samplers.get(sn);
        if (t->cacheVersion != t->version || t->cacheSamplerObj != so || (so && t->cacheSamplerVersion != so->version)) {
            const GLint minF = so ? so->minFilter : t->minFilter;
            const bool mip = mipFilter(minF);
            const uint32_t full = fullChain(t->w, t->h);
            const uint32_t base = uint32_t(std::min<GLint>(t->baseLevel, GLint(t->img->levels - 1)));
            uint32_t top = mip ? std::min<uint32_t>(uint32_t(std::min<GLint>(t->maxLevel, 31)), full - 1) : base;
            bool complete = (t->specified & (1u << base)) != 0;
            for (uint32_t l = base + 1; complete && l <= top; l++) complete = (t->specified & (1u << l)) != 0;
            top = std::min(top, t->img->levels - 1);
            t->cacheComplete = complete;
            if (complete) {
                t->cacheView = imageView(t->img, base, top - base + 1);
                t->cacheSampler = so ? mtlSampler(so->minFilter, so->magFilter, so->wrapS, so->wrapT, so->minLod, so->maxLod, so->anisotropy)
                                     : mtlSampler(t->minFilter, t->magFilter, t->wrapS, t->wrapT, t->minLod, t->maxLod, t->anisotropy);
            }
            t->cacheVersion = t->version;
            t->cacheSamplerObj = so;
            t->cacheSamplerVersion = so ? so->version : 0;
        }
        ok = t->cacheComplete;
    }
    if (!ok) {
        if (!s_black) {
            s_black = createImage(MTLPixelFormatRGBA8Unorm, 1, 1, 1, 1, false);
            const uint8_t px[4] = {0, 0, 0, 255};
            uploadRegion(s_black, 0, 0, 0, 1, 1, px, 4);
        }
        touch(s_black);
        *outTex = s_black->tex;
        *outSampler = utilitySampler(false);
        return;
    }
    touch(t->img);
    *outTex = t->cacheView;
    *outSampler = t->cacheSampler;
}

void samplerParameter(GLuint n, GLenum pname, GLint i, float f, bool isFloat) {
    SamplerObj* s = g_samplers.get(n);
    if (!s) return;
    const GLint v = isFloat ? GLint(f) : i;
    const float fv = isFloat ? f : float(i);
    switch (pname) {
    case GL_TEXTURE_MIN_FILTER: s->minFilter = v; break;
    case GL_TEXTURE_MAG_FILTER: s->magFilter = v; break;
    case GL_TEXTURE_WRAP_S: s->wrapS = v; break;
    case GL_TEXTURE_WRAP_T: s->wrapT = v; break;
    case GL_TEXTURE_MIN_LOD: s->minLod = fv; break;
    case GL_TEXTURE_MAX_LOD: s->maxLod = fv; break;
    case GL_TEXTURE_LOD_BIAS: s->lodBias = fv; break;
    case 0x84FE: s->anisotropy = fv; break;
    default: return;
    }
    s->version++;
}

// ------------------------------------------------------------------ renderbuffers
void renderbufferStorage(GLsizei samples, GLenum ifmt, GLsizei w, GLsizei h) {
    Renderbuffer* r = g_renderbuffers.get(S.renderbuffer);
    if (!r || w <= 0 || h <= 0) return;
    destroyImage(r->img);
    r->format = textureFormat(GLint(ifmt));
    r->w = uint32_t(w);
    r->h = uint32_t(h);
    r->samples = samples > 1 ? uint32_t(samples) : 1;
    r->img = createImage(r->format, r->w, r->h, 1, r->samples, true);
    for (Framebuffer* f : g_framebuffers.objs)
        if (f) f->version++;
}

void deleteRenderbuffer(GLuint n) {
    Renderbuffer* r = g_renderbuffers.get(n);
    if (!r) return;
    if (renderingActive()) endRendering();  // (the pass may be drawing into it)
    destroyImage(r->img);
    r->img = nullptr;
    if (S.renderbuffer == n) S.renderbuffer = 0;
    g_renderbuffers.remove(n);
    for (Framebuffer* f : g_framebuffers.objs)
        if (f) f->version++;
}

// ------------------------------------------------------------------ framebuffers
// The image and level of an attachment (textures are made here if need be).
Image* attachmentImage(const Attachment& a, uint32_t* level) {
    *level = 0;
    if (a.kind == GL_TEXTURE) {
        Texture* t = g_textures.get(a.name);
        if (!t || !realizeTexture(t) || !t->img) return nullptr;
        *level = uint32_t(a.level) < t->img->levels ? uint32_t(a.level) : 0;
        return t->img;
    }
    if (a.kind == GL_RENDERBUFFER) {
        Renderbuffer* r = g_renderbuffers.get(a.name);
        return r ? r->img : nullptr;
    }
    return nullptr;
}

// The colour (or depth) image a read from framebuffer `fbo` reads.
Image* readImage(GLuint fbo, bool depth, uint32_t* level) {
    *level = 0;
    if (fbo == 0) return depth ? nullptr : g_backbuffer;
    Framebuffer* f = g_framebuffers.get(fbo);
    if (!f) return nullptr;
    return attachmentImage(depth ? f->depth : f->color, level);
}

GLenum checkFramebuffer(GLuint fbo) {
    if (fbo == 0) return GL_FRAMEBUFFER_COMPLETE;
    Framebuffer* f = g_framebuffers.get(fbo);
    if (!f) return GL_FRAMEBUFFER_UNDEFINED;
    uint32_t l;
    Image* c = attachmentImage(f->color, &l);
    Image* d = attachmentImage(f->depth, &l);
    if (!c && !d) return GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT;
    if (c && d && c->samples != d->samples) return GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE;
    return GL_FRAMEBUFFER_COMPLETE;
}

// ------------------------------------------------------------------ pixel reads
namespace {
id<MTLBuffer> s_readBuf = nil;
size_t s_readSize = 0;

uint8_t* readbackSpace(size_t bytes) {
    if (bytes > s_readSize) {
        s_readSize = std::max<size_t>(bytes, size_t(4) << 20);
        s_readBuf = [D.dev newBufferWithLength:s_readSize options:MTLResourceStorageModeShared];
        if (!s_readBuf) {
            s_readSize = 0;
            return nullptr;
        }
    }
    return static_cast<uint8_t*>(s_readBuf.contents);
}
}  // namespace

void readPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* pixels) {
    const bool depth = format == GL_DEPTH_COMPONENT;
    uint32_t level = 0;
    Image* img = readImage(S.readFbo, depth, &level);
    if (!img || w <= 0 || h <= 0 || img->samples != 1) return;
    if ((!depth && (format != GL_RGBA || type != GL_UNSIGNED_BYTE)) || (depth && type != GL_UNSIGNED_INT)) {
        static int told = 0;
        if (told++ < 4) logmsg("glmtl: glReadPixels format %#x type %#x is not handled", format, type);
        return;
    }
    const uint32_t lw = std::max(1u, img->w >> level), lh = std::max(1u, img->h >> level);
    // the part inside the image (GL leaves the rest of the destination alone)
    const int32_t x0 = std::max(0, x), y0 = std::max(0, y);
    const int32_t x1 = std::min(int32_t(lw), x + w), y1 = std::min(int32_t(lh), y + h);
    if (x1 <= x0 || y1 <= y0) return;
    const uint32_t rw = uint32_t(x1 - x0), rh = uint32_t(y1 - y0);
    const size_t rowBytes = size_t(w) * 4;  // 4 bytes per pixel, so any pack alignment up to 4 adds nothing
    touch(img);
    if (S.packBuffer) {
        Buffer* b = g_buffers.get(S.packBuffer);
        if (!b || !b->buf) return;
        const size_t off = size_t(reinterpret_cast<uintptr_t>(pixels)) + size_t(y0 - y) * rowBytes + size_t(x0 - x) * 4;
        if (off + size_t(rh - 1) * rowBytes + size_t(rw) * 4 > b->size) return;
        [mainBlit() copyFromTexture:img->tex sourceSlice:0 sourceLevel:level sourceOrigin:MTLOriginMake(NSUInteger(x0), NSUInteger(y0), 0)
                         sourceSize:MTLSizeMake(rw, rh, 1) toBuffer:b->buf destinationOffset:off destinationBytesPerRow:rowBytes
            destinationBytesPerImage:rowBytes * rh];
        b->lastUse = b->lastWrite = currentSerial();
        if (depth)
            for (uint32_t r = 0; r < rh; r++) b->pendingConv.push_back(Buffer::Conv{off + size_t(r) * rowBytes, rw});
        return;
    }
    uint8_t* map = readbackSpace(size_t(rw) * rh * 4);
    if (!map) return;
    [mainBlit() copyFromTexture:img->tex sourceSlice:0 sourceLevel:level sourceOrigin:MTLOriginMake(NSUInteger(x0), NSUInteger(y0), 0)
                     sourceSize:MTLSizeMake(rw, rh, 1) toBuffer:s_readBuf destinationOffset:0 destinationBytesPerRow:size_t(rw) * 4
        destinationBytesPerImage:size_t(rw) * rh * 4];
    waitSerial(currentSerial());
    uint8_t* dst = static_cast<uint8_t*>(pixels);
    for (uint32_t r = 0; r < rh; r++) {
        uint8_t* row = dst + size_t(y0 - y + int32_t(r)) * rowBytes + size_t(x0 - x) * 4;
        memcpy(row, map + size_t(r) * rw * 4, size_t(rw) * 4);
        if (depth) convertDepth(row, rw);
    }
}

// ------------------------------------------------------------------ blits
void blitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask,
                     GLenum filter) {
    if (renderingActive()) endRendering();
    for (int pass = 0; pass < 2; pass++) {
        const bool depth = pass == 1;
        if (!(mask & (depth ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT))) continue;
        uint32_t sl = 0, dl = 0;
        Image* src = readImage(S.readFbo, depth, &sl);
        Image* dst = readImage(S.drawFbo, depth, &dl);
        if (!src || !dst || src == dst) continue;
        if (S.scissorTest) {
            static int told = 0;
            if (told++ < 2) logmsg("glmtl: a blit with the scissor test on ignores it");
        }
        const int32_t sw = int32_t(std::max(1u, src->w >> sl)), sh = int32_t(std::max(1u, src->h >> sl));
        const int32_t dw = int32_t(std::max(1u, dst->w >> dl)), dh = int32_t(std::max(1u, dst->h >> dl));
        const bool same = sx1 - sx0 == dx1 - dx0 && sy1 - sy0 == dy1 - dy0 && sx1 > sx0 && sy1 > sy0;
        touch(src);
        touch(dst);
        id<MTLTexture> dstColor = depth ? nil : dst->tex, dstDepth = depth ? dst->tex : nil;
        // writing all of the image: what was there need not be loaded
        if (src->samples != 1) {
            if (!same) {
                static int told = 0;
                if (told++ < 2) logmsg("glmtl: a scaled multisampled blit is not handled");
                continue;
            }
            // Metal resolves whole attachments, and the EFB's copies are rectangles of it:
            // a pass of its own over the rectangle, averaging colour, taking depth's sample 0
            const int32_t x0 = std::max(0, std::max(sx0, sx0 - dx0)), y0 = std::max(0, std::max(sy0, sy0 - dy0));
            const int32_t x1 = std::min(std::min(sx1, sw), sx0 + (dw - dx0)), y1 = std::min(std::min(sy1, sh), sy0 + (dh - dy0));
            if (x1 <= x0 || y1 <= y0) continue;
            const float dr[4] = {float(dx0 + (x0 - sx0)), float(dy0 + (y0 - sy0)), float(dx0 + (x1 - sx0)), float(dy0 + (y1 - sy0))};
            const float sr[4] = {float(x0), float(y0), float(x1), float(y1)};
            const bool whole = dr[0] == 0 && dr[1] == 0 && dr[2] == dw && dr[3] == dh;
            drawImage(src->tex, dstColor, dstDepth, dl, uint32_t(dw), uint32_t(dh), dr, sr, false, true, dst->written && !whole);
            dst->written = true;
            continue;
        }
        if (same && src->format == dst->format) {
            // clipped to both images, as GL clips a blit
            const int32_t x0 = std::max(std::max(sx0, 0), sx0 - dx0), y0 = std::max(std::max(sy0, 0), sy0 - dy0);
            const int32_t x1 = std::min(std::min(sx1, sw), sx0 + (dw - dx0)), y1 = std::min(std::min(sy1, sh), sy0 + (dh - dy0));
            if (x1 <= x0 || y1 <= y0) continue;
            [mainBlit() copyFromTexture:src->tex sourceSlice:0 sourceLevel:sl sourceOrigin:MTLOriginMake(NSUInteger(x0), NSUInteger(y0), 0)
                             sourceSize:MTLSizeMake(NSUInteger(x1 - x0), NSUInteger(y1 - y0), 1) toTexture:dst->tex destinationSlice:0
                       destinationLevel:dl destinationOrigin:MTLOriginMake(NSUInteger(dx0 + (x0 - sx0)), NSUInteger(dy0 + (y0 - sy0)), 0)];
            dst->written = true;
            continue;
        }
        auto clampTo = [](int32_t v, int32_t w) { return float(std::max(0, std::min(w, v))); };
        const float dr[4] = {clampTo(dx0, dw), clampTo(dy0, dh), clampTo(dx1, dw), clampTo(dy1, dh)};
        const float sr[4] = {clampTo(sx0, sw) / float(sw), clampTo(sy0, sh) / float(sh), clampTo(sx1, sw) / float(sw), clampTo(sy1, sh) / float(sh)};
        const bool whole = dr[0] == 0 && dr[1] == 0 && dr[2] == dw && dr[3] == dh;
        drawImage(imageView(src, sl, 1), dstColor, dstDepth, dl, uint32_t(dw), uint32_t(dh), dr, sr, !depth && filter != GL_NEAREST, false,
                  dst->written && !whole);
        dst->written = true;
    }
}

// ------------------------------------------------------------------ queries
// A GL query is a run of Metal visibility results: one per render pass it spans
// (the mode's offset is the pass's), summed at the read. They are 8-byte slots of
// one buffer, which every pass names, and go back once the result has been read
// (or the GL query restarts or goes away). A GL query that is never read would
// keep its slots, and one left running would take a slot per render pass for as
// long as it runs: when they run short, ended queries whose segments have
// finished have their results read into the query (as a read would), and a
// running query folds its finished pieces into a partial sum every kFoldPieces
// pieces. If the slots still run out, the piece is not counted and the query
// reports at least one sample (visible) rather than stopping the game.
namespace {
const uint32_t kSlots = 8192, kFoldPieces = 64;  // 64 KiB: the largest offset Metal takes
id<MTLBuffer> s_visibility = nil;
std::vector<uint32_t> s_freeSlots;
struct Retired {
    uint64_t serial;
    uint32_t slot;
};
std::vector<Retired> s_retired;  // slots to reuse once their segment has finished
uint32_t s_nextSlot = 0;
int s_openSlot = -1;  // the slot recording now
bool s_warnedOut = false;
const uint32_t kNoSlot = ~0u;

uint64_t* slotAt(uint32_t slot) { return static_cast<uint64_t*>(s_visibility.contents) + slot; }

void retire(Query* q, uint64_t serial) {
    for (const Query::Piece& p : q->pieces) s_retired.push_back(Retired{std::max(serial, p.serial), p.slot});
    q->pieces.clear();
}

// Adds the query's pieces whose segments have finished to its partial sum
// and retires their slots (none of them is the piece recording now).
void fold(Query* q) {
    size_t keep = 0;
    for (const Query::Piece& p : q->pieces) {
        if (int(p.slot) != s_openSlot && serialDone(p.serial)) {
            q->partial += *slotAt(p.slot);
            s_retired.push_back(Retired{p.serial, p.slot});
        } else {
            q->pieces[keep++] = p;
        }
    }
    q->pieces.resize(keep);
}

// Every ended, unread query whose segment has finished: its result is
// read now (kept for the read) and its slots taken back.
void harvest() {
    pollCompleted();
    for (size_t i = 1; i < g_queries.objs.size(); i++) {
        Query* q = g_queries.objs[i];
        if (!q || q->pieces.empty()) continue;
        if (q->active) {
            fold(q);
        } else if (!q->haveResult && serialDone(q->serial)) {
            fold(q);
            if (q->pieces.empty()) {
                q->result = q->partial;
                q->haveResult = true;
            }
        }
    }
}

void recycle() {
    pollCompleted();
    size_t keep = 0;
    for (const Retired& r : s_retired) {
        if (r.serial <= D.completed) s_freeSlots.push_back(r.slot);
        else s_retired[keep++] = r;
    }
    s_retired.resize(keep);
}

uint32_t allocSlot() {
    if (s_freeSlots.empty() && s_nextSlot >= kSlots) recycle();
    if (s_freeSlots.empty() && s_nextSlot >= kSlots) {
        harvest();
        recycle();
    }
    if (s_freeSlots.empty()) {
        if (s_nextSlot < kSlots) return s_nextSlot++;
        while (s_freeSlots.empty() && !s_retired.empty()) {  // all in use: wait for the oldest retired ones
            waitSerial(s_retired.front().serial);
            recycle();
        }
        if (s_freeSlots.empty()) {
            if (!s_warnedOut) logmsg("glmtl: out of occlusion queries: not counting some draws");
            s_warnedOut = true;
            return kNoSlot;
        }
    }
    uint32_t s = s_freeSlots.back();
    s_freeSlots.pop_back();
    return s;
}
}  // namespace

id<MTLBuffer> visibilityBuffer() { return s_visibility; }

void beginQueryPiece() {
    Query* q = g_queries.get(S.query);
    if (!q || s_openSlot >= 0) return;
    id<MTLRenderCommandEncoder> enc = renderEncoder();
    if (!enc) return;
    if (q->pieces.size() >= kFoldPieces) fold(q);  // a query left running: its finished pieces
    const uint32_t slot = allocSlot();
    if (slot == kNoSlot) {
        q->lost = true;
        return;
    }
    *slotAt(slot) = 0;
    [enc setVisibilityResultMode:MTLVisibilityResultModeCounting offset:NSUInteger(slot) * 8];
    q->pieces.push_back(Query::Piece{slot, currentSerial()});
    s_openSlot = int(slot);
}

void endQueryPiece() {
    if (s_openSlot < 0) return;
    if (id<MTLRenderCommandEncoder> enc = renderEncoder()) [enc setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
    s_openSlot = -1;
}

void beginQuery(GLuint id) {
    Query* q = g_queries.get(id);
    if (!q) return;
    if (!s_visibility) {
        // every pass from now on names it; one under way began without
        s_visibility = [D.dev newBufferWithLength:kSlots * 8 options:MTLResourceStorageModeShared];
        if (renderingActive()) endRendering();
    }
    retire(q, std::max(q->serial, currentSerial()));
    q->active = true;
    q->haveResult = false;
    q->lost = false;
    q->partial = 0;
    S.query = id;
    if (renderingActive()) beginQueryPiece();
}

void endQuery() {
    Query* q = g_queries.get(S.query);
    if (renderingActive()) endQueryPiece();
    if (q) {
        q->serial = currentSerial();
        q->active = false;
    }
    S.query = 0;
}

GLuint queryResult(GLuint id, bool available) {
    Query* q = g_queries.get(id);
    if (!q) return 0;
    if (available) return q->haveResult || serialDone(q->serial) ? 1 : 0;
    if (!q->haveResult) {
        waitSerial(q->serial);
        uint64_t sum = q->partial;
        for (const Query::Piece& p : q->pieces) sum += *slotAt(p.slot);
        q->result = sum;
        q->haveResult = true;
        retire(q, q->serial);  // read: the slots can go back
    }
    // pieces that found no slot were not counted: say it was visible
    const uint64_t r = q->lost ? std::max<uint64_t>(q->result, 1) : q->result;
    return r > 0xFFFFFFFFull ? 0xFFFFFFFFu : GLuint(r);
}

void deleteQuery(GLuint id) {
    Query* q = g_queries.get(id);
    if (!q) return;
    if (S.query == id) endQuery();
    retire(q, std::max(q->serial, currentSerial()));
    g_queries.remove(id);
}

void queriesSegmentStart() { s_openSlot = -1; }

void destroyAllObjects() {
    for (size_t i = 1; i < g_buffers.objs.size(); i++)
        if (g_buffers.objs[i]) destroyBuffer(g_buffers.objs[i]);
    for (size_t i = 1; i < g_textures.objs.size(); i++)
        if (g_textures.objs[i]) {
            destroyImage(g_textures.objs[i]->img);
            g_textures.objs[i]->img = nullptr;
            g_textures.objs[i]->cacheView = nil;
            g_textures.objs[i]->cacheSampler = nil;
        }
    for (size_t i = 1; i < g_renderbuffers.objs.size(); i++)
        if (g_renderbuffers.objs[i]) {
            destroyImage(g_renderbuffers.objs[i]->img);
            g_renderbuffers.objs[i]->img = nullptr;
        }
    for (size_t i = 1; i < g_programs.objs.size(); i++)
        if (g_programs.objs[i]) destroyProgramObjects(g_programs.objs[i]);
    destroyImage(s_black);
    s_black = nullptr;
    s_mtlSamplers.clear();
    s_readBuf = nil;
    s_readSize = 0;
    s_visibility = nil;
    s_freeSlots.clear();
    s_retired.clear();
    s_nextSlot = 0;
}

// ------------------------------------------------------------------ sync objects
// A fence covers the commands so far, which are committed now: it signals
// as soon as the GPU has done them, not at the end of the frame.
GLsync fenceSync() {
    Sync* s = new Sync{currentSerial()};
    submit();
    return reinterpret_cast<GLsync>(s);
}

GLenum clientWaitSync(GLsync s, GLbitfield flags, GLuint64 timeout) {
    Sync* y = reinterpret_cast<Sync*>(s);
    if (!y) return GL_WAIT_FAILED;
    if (serialDone(y->serial)) return GL_ALREADY_SIGNALED;
    if ((flags & GL_SYNC_FLUSH_COMMANDS_BIT) && y->serial > D.submitted) submit();
    if (timeout == 0) return GL_TIMEOUT_EXPIRED;
    waitSerial(y->serial);
    return GL_CONDITION_SATISFIED;
}

void deleteSync(GLsync s) { delete reinterpret_cast<Sync*>(s); }

}  // namespace glmtl
