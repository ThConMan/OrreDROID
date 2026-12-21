// glmtl: render passes, pipelines, draws and clears, and the GL entry points.
#include "glmtl.h"
#include "glmtl_impl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace glmtl {

namespace {

// ------------------------------------------------------------------ render passes
struct RenderTarget {
    Image* color = nullptr;
    Image* depth = nullptr;
    uint32_t colorLevel = 0, depthLevel = 0;
    uint32_t w = 0, h = 0;
    bool operator==(const RenderTarget& o) const {
        return color == o.color && depth == o.depth && colorLevel == o.colorLevel && depthLevel == o.depthLevel;
    }
};
id<MTLRenderCommandEncoder> s_enc = nil;
RenderTarget s_rt;

// What the render encoder has been given: it starts with nothing.
struct CmdCache {
    __unsafe_unretained id<MTLRenderPipelineState> pipeline = nil;
    __unsafe_unretained id<MTLDepthStencilState> depth = nil;
    bool vpValid = false, scValid = false, bcValid = false, pcValid = false, biasValid = false;
    MTLViewport vp{};
    MTLScissorRect sc{};
    float bc[4] = {};
    float pc[4] = {};
    float bias[8] = {};
    int cull = -1, front = -1, clamp = -1;
    __unsafe_unretained id<MTLBuffer> vb[kSlotVertex0 + kMaxAttribs + 1] = {};  // vertex stage's slots
    size_t vbOff[kSlotVertex0 + kMaxAttribs + 1] = {};
    __unsafe_unretained id<MTLBuffer> fb[B_SAMPLER_ARRAY] = {};                 // fragment stage's uniform blocks
    size_t fbOff[B_SAMPLER_ARRAY] = {};
    __unsafe_unretained id<MTLTexture> tex[kSamplerArrayMax + B_SAMPLER_COUNT] = {};
    __unsafe_unretained id<MTLSamplerState> smp[kSamplerArrayMax + B_SAMPLER_COUNT] = {};
    __unsafe_unretained id<MTLTexture> vtex[kSamplerArrayMax + B_SAMPLER_COUNT] = {};
    __unsafe_unretained id<MTLSamplerState> vsmp[kSamplerArrayMax + B_SAMPLER_COUNT] = {};
};
CmdCache s_cc;
uint32_t s_constVersion = 1;  // bumped by glVertexAttrib*
uint32_t s_constSeen = 0;     // the version in s_constBuffer
id<MTLBuffer> s_constBuffer = nil;
size_t s_constOffset = 0;
uint64_t s_constSerial = 0;

bool resolveTarget(GLuint fbo, RenderTarget& rt) {
    rt = RenderTarget();
    if (fbo == 0) {
        rt.color = g_backbuffer;
    } else {
        Framebuffer* f = g_framebuffers.get(fbo);
        if (!f) return false;
        rt.color = attachmentImage(f->color, &rt.colorLevel);
        rt.depth = attachmentImage(f->depth, &rt.depthLevel);
    }
    if (!rt.color && !rt.depth) return false;
    uint32_t w = ~0u, h = ~0u;
    if (rt.color) {
        w = std::min(w, std::max(1u, rt.color->w >> rt.colorLevel));
        h = std::min(h, std::max(1u, rt.color->h >> rt.colorLevel));
    }
    if (rt.depth) {
        w = std::min(w, std::max(1u, rt.depth->w >> rt.depthLevel));
        h = std::min(h, std::max(1u, rt.depth->h >> rt.depthLevel));
    }
    rt.w = w;
    rt.h = h;
    return true;
}

void beginRendering(const RenderTarget& rt, const float* clearColor, const double* clearDepth) {
    if (s_enc) endRendering();
    endMainBlit();
    MTLRenderPassDescriptor* d = [MTLRenderPassDescriptor renderPassDescriptor];
    if (rt.color) {
        MTLRenderPassColorAttachmentDescriptor* a = d.colorAttachments[0];
        a.texture = rt.color->tex;
        a.level = rt.colorLevel;
        a.loadAction = clearColor ? MTLLoadActionClear : rt.color->written ? MTLLoadActionLoad : MTLLoadActionDontCare;
        a.storeAction = MTLStoreActionStore;
        if (clearColor) a.clearColor = MTLClearColorMake(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        rt.color->written = true;
        touch(rt.color);
    }
    if (rt.depth) {
        MTLRenderPassDepthAttachmentDescriptor* a = d.depthAttachment;
        a.texture = rt.depth->tex;
        a.level = rt.depthLevel;
        a.loadAction = clearDepth ? MTLLoadActionClear : rt.depth->written ? MTLLoadActionLoad : MTLLoadActionDontCare;
        a.storeAction = MTLStoreActionStore;
        if (clearDepth) a.clearDepth = *clearDepth;
        rt.depth->written = true;
        touch(rt.depth);
    }
    d.visibilityResultBuffer = visibilityBuffer();
    s_enc = [mainCmd() renderCommandEncoderWithDescriptor:d];
    g_stats.renderPasses++;
    s_rt = rt;
    s_cc = CmdCache();
    if (S.query) beginQueryPiece();
}

// Rendering into the draw framebuffer, begun if it is not already.
bool ensureRendering() {
    RenderTarget rt;
    if (!resolveTarget(S.drawFbo, rt)) return false;
    if (s_enc && rt == s_rt) return true;
    beginRendering(rt, nullptr, nullptr);
    return true;
}

// ------------------------------------------------------------------ vertex layouts
struct LayoutKey {
    GLuint vao;
    uint32_t version, inputMask, inputInteger;
    bool operator==(const LayoutKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};
struct LayoutKeyHash {
    size_t operator()(const LayoutKey& k) const {
        return size_t((uint64_t(k.vao) * 0x9E3779B97F4A7C15ull) ^ (uint64_t(k.version) << 20) ^ (uint64_t(k.inputMask) << 40) ^
                      k.inputInteger);
    }
};
struct VertexLayout {
    uint64_t hash = 0;  // of what pipelines depend on
    MTLVertexDescriptor* desc = nil;
    GLuint bufs[kMaxAttribs];
    size_t offs[kMaxAttribs];
    uint32_t narray = 0;  // array bindings; the constant one (if any) follows
    bool hasConst = false;
};
std::unordered_map<LayoutKey, VertexLayout*, LayoutKeyHash> s_layouts;

uint32_t typeBytes(GLenum t) {
    switch (t) {
    case GL_BYTE: case GL_UNSIGNED_BYTE: return 1;
    case GL_SHORT: case GL_UNSIGNED_SHORT: case GL_HALF_FLOAT: return 2;
    default: return 4;
    }
}

MTLVertexFormat attribFormat(const VertexAttrib& a) {
    const int n = std::max(1, std::min(4, int(a.size)));
    static const MTLVertexFormat f32[4] = {MTLVertexFormatFloat, MTLVertexFormatFloat2, MTLVertexFormatFloat3, MTLVertexFormatFloat4};
    static const MTLVertexFormat u32[4] = {MTLVertexFormatUInt, MTLVertexFormatUInt2, MTLVertexFormatUInt3, MTLVertexFormatUInt4};
    static const MTLVertexFormat s32[4] = {MTLVertexFormatInt, MTLVertexFormatInt2, MTLVertexFormatInt3, MTLVertexFormatInt4};
    static const MTLVertexFormat u8n[4] = {MTLVertexFormatUCharNormalized, MTLVertexFormatUChar2Normalized, MTLVertexFormatUChar3Normalized,
                                           MTLVertexFormatUChar4Normalized};
    static const MTLVertexFormat u8i[4] = {MTLVertexFormatUChar, MTLVertexFormatUChar2, MTLVertexFormatUChar3, MTLVertexFormatUChar4};
    static const MTLVertexFormat s8n[4] = {MTLVertexFormatCharNormalized, MTLVertexFormatChar2Normalized, MTLVertexFormatChar3Normalized,
                                           MTLVertexFormatChar4Normalized};
    static const MTLVertexFormat u16n[4] = {MTLVertexFormatUShortNormalized, MTLVertexFormatUShort2Normalized,
                                            MTLVertexFormatUShort3Normalized, MTLVertexFormatUShort4Normalized};
    static const MTLVertexFormat s16n[4] = {MTLVertexFormatShortNormalized, MTLVertexFormatShort2Normalized,
                                            MTLVertexFormatShort3Normalized, MTLVertexFormatShort4Normalized};
    // (Metal has no integers scaled to floats: nothing the renderer draws uses them)
    if ((a.type == GL_UNSIGNED_BYTE || a.type == GL_SHORT) && !a.normalized && !a.integer) {
        static int told = 0;
        if (told++ < 4) logmsg("glmtl: unnormalized integer attribute (type %#x) read as normalized", a.type);
    }
    switch (a.type) {
    case GL_FLOAT: return f32[n - 1];
    case GL_UNSIGNED_INT: return u32[n - 1];
    case GL_INT: return s32[n - 1];
    case GL_UNSIGNED_BYTE: return a.integer ? u8i[n - 1] : u8n[n - 1];
    case GL_BYTE: return s8n[n - 1];
    case GL_UNSIGNED_SHORT: return u16n[n - 1];
    case GL_SHORT: return s16n[n - 1];
    default: return f32[n - 1];
    }
}

uint64_t fnv(const void* data, size_t n, uint64_t h = 1469598103934665603ull) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

const VertexLayout* vertexLayout(const Program* p) {
    static const VertexArray s_none;
    const VertexArray* va = g_vertexArrays.get(S.vao);
    if (!va) va = &s_none;
    LayoutKey key{S.vao, va->version, p->inputMask, p->inputInteger};
    static LayoutKey lastKey{~0u, 0, 0, 0};
    static const VertexLayout* last = nullptr;
    if (last && key == lastKey) return last;
    auto it = s_layouts.find(key);
    if (it != s_layouts.end()) {
        lastKey = key;
        return last = it->second;
    }
    VertexLayout* L = new VertexLayout;
    L->desc = [MTLVertexDescriptor vertexDescriptor];
    uint32_t constMask = 0, strides[kMaxAttribs] = {};
    uint64_t h = fnv(&p->inputMask, 4);
    for (uint32_t loc = 0; loc < kMaxAttribs; loc++) {
        if (!(p->inputMask & (1u << loc))) continue;
        const VertexAttrib& a = va->attribs[loc];
        if (!a.enabled || !g_buffers.get(a.buffer)) {
            constMask |= 1u << loc;
            continue;
        }
        const uint32_t stride = a.stride ? uint32_t(a.stride) : uint32_t(std::max(1, int(a.size))) * typeBytes(a.type);
        uint32_t b = 0;
        for (; b < L->narray; b++)
            if (L->bufs[b] == a.buffer && strides[b] == stride) break;
        if (b == L->narray) {
            strides[b] = stride;
            L->bufs[b] = a.buffer;
            L->offs[b] = a.offset;  // the lowest offset of the binding's attributes
            L->narray++;
        } else if (a.offset < L->offs[b]) {
            L->offs[b] = a.offset;
        }
    }
    for (uint32_t b = 0; b < L->narray; b++) {
        L->desc.layouts[kSlotVertex0 + b].stride = strides[b];
        L->desc.layouts[kSlotVertex0 + b].stepFunction = MTLVertexStepFunctionPerVertex;
        h = fnv(&strides[b], 4, h);
    }
    for (uint32_t loc = 0; loc < kMaxAttribs; loc++) {
        if (!(p->inputMask & (1u << loc)) || (constMask & (1u << loc))) continue;
        const VertexAttrib& a = va->attribs[loc];
        const uint32_t stride = a.stride ? uint32_t(a.stride) : uint32_t(std::max(1, int(a.size))) * typeBytes(a.type);
        uint32_t b = 0;
        while (b < L->narray && !(L->bufs[b] == a.buffer && strides[b] == stride)) b++;
        const uint32_t rec[4] = {loc, b, uint32_t(attribFormat(a)), uint32_t(a.offset - L->offs[b])};
        L->desc.attributes[loc].format = MTLVertexFormat(rec[2]);
        L->desc.attributes[loc].offset = rec[3];
        L->desc.attributes[loc].bufferIndex = kSlotVertex0 + b;
        h = fnv(rec, sizeof rec, h);
    }
    if (constMask) {
        // attributes without an array read GL's current values, one vec4 each
        L->hasConst = true;
        const uint32_t cb = kSlotVertex0 + L->narray;
        L->desc.layouts[cb].stride = 16 * kMaxAttribs;
        L->desc.layouts[cb].stepFunction = MTLVertexStepFunctionConstant;
        L->desc.layouts[cb].stepRate = 0;
        for (uint32_t loc = 0; loc < kMaxAttribs; loc++)
            if (constMask & (1u << loc)) {
                const MTLVertexFormat f = (p->inputInteger & (1u << loc)) ? MTLVertexFormatUInt4 : MTLVertexFormatFloat4;
                L->desc.attributes[loc].format = f;
                L->desc.attributes[loc].offset = loc * 16;
                L->desc.attributes[loc].bufferIndex = cb;
                const uint32_t rec[3] = {loc, cb, uint32_t(f)};
                h = fnv(rec, sizeof rec, h);
            }
    }
    L->hash = h;
    s_layouts[key] = L;
    lastKey = key;
    return last = L;
}

// ------------------------------------------------------------------ pipelines
struct PipeKey {
    uint64_t layout;
    uint32_t colorFormat, depthFormat;
    uint8_t samples, blend, writeMask, opRGB;
    uint8_t srcRGB, dstRGB, srcA, dstA, opA, pad0, pad1, pad2;
};

MTLBlendFactor blendFactor(GLenum f) {
    switch (f) {
    case GL_ZERO: return MTLBlendFactorZero;
    case GL_ONE: return MTLBlendFactorOne;
    case GL_SRC_COLOR: return MTLBlendFactorSourceColor;
    case GL_ONE_MINUS_SRC_COLOR: return MTLBlendFactorOneMinusSourceColor;
    case GL_DST_COLOR: return MTLBlendFactorDestinationColor;
    case GL_ONE_MINUS_DST_COLOR: return MTLBlendFactorOneMinusDestinationColor;
    case GL_SRC_ALPHA: return MTLBlendFactorSourceAlpha;
    case GL_ONE_MINUS_SRC_ALPHA: return MTLBlendFactorOneMinusSourceAlpha;
    case GL_DST_ALPHA: return MTLBlendFactorDestinationAlpha;
    case GL_ONE_MINUS_DST_ALPHA: return MTLBlendFactorOneMinusDestinationAlpha;
    case GL_CONSTANT_COLOR: return MTLBlendFactorBlendColor;
    case GL_ONE_MINUS_CONSTANT_COLOR: return MTLBlendFactorOneMinusBlendColor;
    case GL_CONSTANT_ALPHA: return MTLBlendFactorBlendAlpha;
    case GL_ONE_MINUS_CONSTANT_ALPHA: return MTLBlendFactorOneMinusBlendAlpha;
    case GL_SRC_ALPHA_SATURATE: return MTLBlendFactorSourceAlphaSaturated;
    default: return MTLBlendFactorOne;
    }
}
MTLBlendOperation blendOp(GLenum e) {
    switch (e) {
    case GL_FUNC_SUBTRACT: return MTLBlendOperationSubtract;
    case GL_FUNC_REVERSE_SUBTRACT: return MTLBlendOperationReverseSubtract;
    case GL_MIN: return MTLBlendOperationMin;
    case GL_MAX: return MTLBlendOperationMax;
    default: return MTLBlendOperationAdd;
    }
}
MTLCompareFunction compareOp(GLenum f) {
    switch (f) {
    case GL_NEVER: return MTLCompareFunctionNever;
    case GL_LESS: return MTLCompareFunctionLess;
    case GL_EQUAL: return MTLCompareFunctionEqual;
    case GL_LEQUAL: return MTLCompareFunctionLessEqual;
    case GL_GREATER: return MTLCompareFunctionGreater;
    case GL_NOTEQUAL: return MTLCompareFunctionNotEqual;
    case GL_GEQUAL: return MTLCompareFunctionGreaterEqual;
    default: return MTLCompareFunctionAlways;
    }
}
MTLPrimitiveType primitiveType(GLenum mode) {
    switch (mode) {
    case GL_POINTS: return MTLPrimitiveTypePoint;
    case GL_LINES: return MTLPrimitiveTypeLine;
    case GL_LINE_STRIP: return MTLPrimitiveTypeLineStrip;
    case GL_TRIANGLE_STRIP: return MTLPrimitiveTypeTriangleStrip;
    default: return MTLPrimitiveTypeTriangle;  // (Metal has no fans, and the renderer draws none)
    }
}

// GL's bits are red first, Metal's alpha first
uint8_t colorWriteMask() {
    return uint8_t((S.colorMask[0] ? MTLColorWriteMaskRed : 0) | (S.colorMask[1] ? MTLColorWriteMaskGreen : 0) |
                   (S.colorMask[2] ? MTLColorWriteMaskBlue : 0) | (S.colorMask[3] ? MTLColorWriteMaskAlpha : 0));
}

PipeKey pipeKey(const VertexLayout* vl) {
    PipeKey k;
    memset(&k, 0, sizeof k);
    k.layout = vl->hash;
    k.colorFormat = s_rt.color ? uint32_t(s_rt.color->format) : 0;
    k.depthFormat = s_rt.depth ? uint32_t(s_rt.depth->format) : 0;
    k.samples = uint8_t(s_rt.color ? s_rt.color->samples : s_rt.depth ? s_rt.depth->samples : 1);
    k.writeMask = colorWriteMask();
    // (Metal has no logic ops: a draw that asks for one blends as set, as with MoltenVK)
    k.blend = S.blend;
    if (k.blend) {
        k.srcRGB = uint8_t(blendFactor(S.blendSrcRGB));
        k.dstRGB = uint8_t(blendFactor(S.blendDstRGB));
        k.srcA = uint8_t(blendFactor(S.blendSrcA));
        k.dstA = uint8_t(blendFactor(S.blendDstA));
        k.opRGB = uint8_t(blendOp(S.blendEqRGB));
        k.opA = uint8_t(blendOp(S.blendEqA));
    }
    return k;
}

id<MTLRenderPipelineState> createPipeline(Program* p, const VertexLayout* vl, const PipeKey& k) {
    MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
    d.vertexFunction = p->functions[0];
    d.fragmentFunction = p->functions[1];
    d.vertexDescriptor = vl->desc;
    d.rasterSampleCount = k.samples ? k.samples : 1;
    if (k.colorFormat) {
        MTLRenderPipelineColorAttachmentDescriptor* a = d.colorAttachments[0];
        a.pixelFormat = MTLPixelFormat(k.colorFormat);
        a.writeMask = k.writeMask;
        a.blendingEnabled = k.blend;
        a.sourceRGBBlendFactor = MTLBlendFactor(k.srcRGB);
        a.destinationRGBBlendFactor = MTLBlendFactor(k.dstRGB);
        a.rgbBlendOperation = MTLBlendOperation(k.opRGB);
        a.sourceAlphaBlendFactor = MTLBlendFactor(k.srcA);
        a.destinationAlphaBlendFactor = MTLBlendFactor(k.dstA);
        a.alphaBlendOperation = MTLBlendOperation(k.opA);
    }
    d.depthAttachmentPixelFormat = MTLPixelFormat(k.depthFormat);
    const double t0 = now();
    NSError* err = nil;
    id<MTLRenderPipelineState> pipe = [D.dev newRenderPipelineStateWithDescriptor:d error:&err];
    g_stats.pipelineSeconds += now() - t0;
    if (!pipe) {
        static int told = 0;
        if (told++ < 8) logmsg("Metal: a pipeline failed for program %u: %s", p->id, err.localizedDescription.UTF8String);
        return nil;
    }
    g_stats.pipelines++;
    return pipe;
}

id<MTLRenderPipelineState> pipelineFor(Program* p, const VertexLayout* vl) {
    const PipeKey k = pipeKey(vl);
    static PipeKey lastKey;
    static Program* lastProgram = nullptr;
    static __unsafe_unretained id<MTLRenderPipelineState> last = nil;
    if (p == lastProgram && last && !memcmp(&k, &lastKey, sizeof k)) return last;
    const uint64_t h = fnv(&k, sizeof k);
    auto it = p->pipelines.find(h);
    id<MTLRenderPipelineState> pipe = it != p->pipelines.end() ? it->second : (p->pipelines[h] = createPipeline(p, vl, k));
    lastKey = k;
    lastProgram = p;
    last = pipe;
    return pipe;
}

// Depth state objects, by test, write and function.
id<MTLDepthStencilState> s_depthStates[2][2][8];
id<MTLDepthStencilState> depthState(bool test, bool write, MTLCompareFunction f) {
    id<MTLDepthStencilState> __strong& s = s_depthStates[test][write][int(f)];
    if (!s) {
        MTLDepthStencilDescriptor* d = [[MTLDepthStencilDescriptor alloc] init];
        d.depthCompareFunction = f;
        d.depthWriteEnabled = write;
        s = [D.dev newDepthStencilStateWithDescriptor:d];
    }
    return s;
}

// ------------------------------------------------------------------ dynamic state
MTLScissorRect scissorRect() {
    if (!S.scissorTest) return MTLScissorRect{0, 0, s_rt.w, s_rt.h};
    const int32_t x0 = std::max(0, S.scissor[0]), y0 = std::max(0, S.scissor[1]);
    const int32_t x1 = std::min(int32_t(s_rt.w), S.scissor[0] + std::max(0, S.scissor[2]));
    const int32_t y1 = std::min(int32_t(s_rt.h), S.scissor[1] + std::max(0, S.scissor[3]));
    MTLScissorRect r{NSUInteger(x0), NSUInteger(y0), 0, 0};
    if (x1 > x0 && y1 > y0) {
        r.width = NSUInteger(x1 - x0);
        r.height = NSUInteger(y1 - y0);
    }
    return r;
}

bool applyDynamicState() {
    if (S.viewport[2] <= 0 || S.viewport[3] <= 0) return false;
    const MTLViewport vp{double(S.viewport[0]), double(S.viewport[1]), double(S.viewport[2]), double(S.viewport[3]),
                         S.depthRange[0], S.depthRange[1]};
    if (!s_cc.vpValid || memcmp(&vp, &s_cc.vp, sizeof vp) != 0) {
        [s_enc setViewport:vp];
        s_cc.vp = vp;
        s_cc.vpValid = true;
    }
    const MTLScissorRect sc = scissorRect();
    if (sc.width == 0 || sc.height == 0) return false;
    if (!s_cc.scValid || memcmp(&sc, &s_cc.sc, sizeof sc) != 0) {
        [s_enc setScissorRect:sc];
        s_cc.sc = sc;
        s_cc.scValid = true;
    }
    if (!s_cc.bcValid || memcmp(S.blendColor, s_cc.bc, sizeof s_cc.bc) != 0) {
        [s_enc setBlendColorRed:S.blendColor[0] green:S.blendColor[1] blue:S.blendColor[2] alpha:S.blendColor[3]];
        memcpy(s_cc.bc, S.blendColor, sizeof s_cc.bc);
        s_cc.bcValid = true;
    }
    const int cull = !S.cullFace ? int(MTLCullModeNone) : S.cullMode == GL_FRONT ? int(MTLCullModeFront) : int(MTLCullModeBack);
    if (cull != s_cc.cull) [s_enc setCullMode:MTLCullMode(s_cc.cull = cull)];
    // GL's signed area has the opposite sign of Metal's for the same window
    // coordinates, so its counter-clockwise is Metal's clockwise
    const int front = S.frontFace == GL_CW ? int(MTLWindingCounterClockwise) : int(MTLWindingClockwise);
    if (front != s_cc.front) [s_enc setFrontFacingWinding:MTLWinding(s_cc.front = front)];
    const int clamp = S.depthClamp ? int(MTLDepthClipModeClamp) : int(MTLDepthClipModeClip);
    if (clamp != s_cc.clamp) [s_enc setDepthClipMode:MTLDepthClipMode(s_cc.clamp = clamp)];
    // GL writes depth only where it tests it
    const bool test = S.depthTest && s_rt.depth;
    id<MTLDepthStencilState> ds = depthState(test, test && S.depthMask, test ? compareOp(S.depthFunc) : MTLCompareFunctionAlways);
    if (ds != s_cc.depth) {
        [s_enc setDepthStencilState:ds];
        s_cc.depth = ds;
    }
    const float pc[4] = {S.pointSize, 0.0f, 0.0f, 0.0f};
    if (!s_cc.pcValid || memcmp(pc, s_cc.pc, sizeof pc) != 0) {
        [s_enc setVertexBytes:pc length:sizeof pc atIndex:kSlotPush];
        memcpy(s_cc.pc, pc, sizeof pc);
        s_cc.pcValid = true;
    }
    return true;
}

// The textures of a draw: resolved before its render pass, since that can need a copy.
struct Bindings {
    id<MTLTexture> tex[kSamplerArrayMax + B_SAMPLER_COUNT];
    id<MTLSamplerState> smp[kSamplerArrayMax + B_SAMPLER_COUNT];
    float bias[8];  // the sampler array's LOD biases (Metal's samplers have none)
    uint32_t used;  // slots
};
Bindings s_bind;

void gatherTextures(Program* p) {
    memset(s_bind.bias, 0, sizeof s_bind.bias);
    s_bind.used = 0;
    for (const UniformInfo& u : p->uniforms) {
        if (u.block != -2) continue;
        for (int e = 0; e < u.arraySize; e++) {
            const int unit = u.units[size_t(e)];
            const GLuint tex = unit >= 0 && unit < kMaxUnits ? S.textures[unit] : 0;
            const GLuint smp = unit >= 0 && unit < kMaxUnits ? S.samplers[unit] : 0;
            const int slot = u.binding == B_SAMPLER_ARRAY ? e : kSamplerArrayMax + (u.binding - B_SAMPLERS);
            textureBinding(tex, smp, &s_bind.tex[slot], &s_bind.smp[slot]);
            s_bind.used |= 1u << slot;
            if (u.binding == B_SAMPLER_ARRAY && e < 8) {
                const SamplerObj* so = g_samplers.get(smp);
                const Texture* t = g_textures.get(tex);
                s_bind.bias[e] = so ? so->lodBias : t ? t->lodBias : 0.0f;
            }
        }
    }
}

void bindVertexBuffer(id<MTLBuffer> b, size_t off, uint32_t slot) {
    if (s_cc.vb[slot] == b) {
        if (s_cc.vbOff[slot] != off) {
            [s_enc setVertexBufferOffset:off atIndex:slot];
            s_cc.vbOff[slot] = off;
        }
        return;
    }
    [s_enc setVertexBuffer:b offset:off atIndex:slot];
    s_cc.vb[slot] = b;
    s_cc.vbOff[slot] = off;
}

void bindFragmentBuffer(id<MTLBuffer> b, size_t off, uint32_t slot) {
    if (s_cc.fb[slot] == b) {
        if (s_cc.fbOff[slot] != off) {
            [s_enc setFragmentBufferOffset:off atIndex:slot];
            s_cc.fbOff[slot] = off;
        }
        return;
    }
    [s_enc setFragmentBuffer:b offset:off atIndex:slot];
    s_cc.fb[slot] = b;
    s_cc.fbOff[slot] = off;
}

void bindUniforms(Program* p) {
    if (p->defaultDirty || p->defaultBoundSerial != currentSerial()) {
        RingAlloc a = g_dynamic.alloc(p->defaultBlock.size(), 256);
        memcpy(a.ptr, p->defaultBlock.data(), p->defaultBlock.size());
        p->defaultBuffer = a.buffer;
        p->defaultOffset = a.offset;
        p->defaultBoundSerial = currentSerial();
        p->defaultDirty = false;
    }
    bindVertexBuffer(p->defaultBuffer, p->defaultOffset, B_DEFAULT_UBO);
    bindFragmentBuffer(p->defaultBuffer, p->defaultOffset, B_DEFAULT_UBO);
    for (size_t i = 0; i < p->blockNames.size() && i < size_t(B_UBO_COUNT); i++) {
        const GLuint bp = p->blockBindings[i];
        const State::UboRange& r = S.ubo[bp < kMaxUboBindings ? bp : 0];
        Buffer* b = g_buffers.get(r.buffer);
        if (!b || !b->buf) continue;
        bindVertexBuffer(b->buf, size_t(r.offset), uint32_t(B_UBO0 + i));
        bindFragmentBuffer(b->buf, size_t(r.offset), uint32_t(B_UBO0 + i));
        b->lastUse = currentSerial();
    }
}

void bindTextures(Program* p) {
    for (uint32_t slot = 0; slot < kSamplerArrayMax + B_SAMPLER_COUNT; slot++) {
        if (!(s_bind.used & (1u << slot))) continue;
        if (s_cc.tex[slot] != s_bind.tex[slot]) {
            [s_enc setFragmentTexture:s_bind.tex[slot] atIndex:slot];
            s_cc.tex[slot] = s_bind.tex[slot];
        }
        if (s_cc.smp[slot] != s_bind.smp[slot]) {
            [s_enc setFragmentSamplerState:s_bind.smp[slot] atIndex:slot];
            s_cc.smp[slot] = s_bind.smp[slot];
        }
        if (!p->vertexSamplers) continue;
        if (s_cc.vtex[slot] != s_bind.tex[slot]) {
            [s_enc setVertexTexture:s_bind.tex[slot] atIndex:slot];
            s_cc.vtex[slot] = s_bind.tex[slot];
        }
        if (s_cc.vsmp[slot] != s_bind.smp[slot]) {
            [s_enc setVertexSamplerState:s_bind.smp[slot] atIndex:slot];
            s_cc.vsmp[slot] = s_bind.smp[slot];
        }
    }
    if (s_bind.used && (!s_cc.biasValid || memcmp(s_bind.bias, s_cc.bias, sizeof s_bind.bias) != 0)) {
        [s_enc setFragmentBytes:s_bind.bias length:sizeof s_bind.bias atIndex:kSlotPush];
        memcpy(s_cc.bias, s_bind.bias, sizeof s_bind.bias);
        s_cc.biasValid = true;
    }
}

bool bindVertexInput(const VertexLayout* vl) {
    for (uint32_t b = 0; b < vl->narray; b++) {
        Buffer* buf = g_buffers.get(vl->bufs[b]);
        if (!buf || !buf->buf) return false;
        buf->lastUse = currentSerial();
        bindVertexBuffer(buf->buf, vl->offs[b], kSlotVertex0 + b);
    }
    if (vl->hasConst) {
        if (s_constSeen != s_constVersion || s_constSerial != currentSerial()) {
            RingAlloc a = g_dynamic.alloc(16 * kMaxAttribs, 16);
            memcpy(a.ptr, S.attrib, 16 * kMaxAttribs);
            s_constBuffer = a.buffer;
            s_constOffset = a.offset;
            s_constSeen = s_constVersion;
            s_constSerial = currentSerial();
        }
        bindVertexBuffer(s_constBuffer, s_constOffset, kSlotVertex0 + vl->narray);
    }
    return true;
}

// Everything a draw needs, up to the draw command. False: nothing to draw.
bool prepareDraw(GLenum mode) {
    Program* p = g_programs.get(S.program);
    if (!p) return false;
    finishLink(p);
    if (!p->linked) return false;
    // GL's FRONT_AND_BACK culls every triangle, and Metal has no such mode
    if (S.cullFace && S.cullMode == GL_FRONT_AND_BACK && mode != GL_POINTS && mode != GL_LINES && mode != GL_LINE_STRIP) return false;
    gatherTextures(p);
    if (!ensureRendering()) return false;
    const VertexLayout* vl = vertexLayout(p);
    id<MTLRenderPipelineState> pipe = pipelineFor(p, vl);
    if (!pipe) return false;
    if (!applyDynamicState()) return false;
    if (s_cc.pipeline != pipe) {
        [s_enc setRenderPipelineState:pipe];
        s_cc.pipeline = pipe;
    }
    bindUniforms(p);
    bindTextures(p);
    return bindVertexInput(vl);
}

id<MTLBuffer> indexBuffer() {
    VertexArray* va = g_vertexArrays.get(S.vao);
    Buffer* b = va ? g_buffers.get(va->elementBuffer) : nullptr;
    if (!b || !b->buf) return nil;
    b->lastUse = currentSerial();
    return b->buf;
}

void drawElements(GLenum mode, GLsizei count, GLenum type, const void* indices, GLint base) {
    if (count <= 0 || !prepareDraw(mode)) return;
    id<MTLBuffer> ib = indexBuffer();
    if (!ib) return;
    [s_enc drawIndexedPrimitives:primitiveType(mode) indexCount:NSUInteger(count)
                       indexType:type == GL_UNSIGNED_SHORT ? MTLIndexTypeUInt16 : MTLIndexTypeUInt32 indexBuffer:ib
               indexBufferOffset:reinterpret_cast<uintptr_t>(indices) instanceCount:1 baseVertex:base baseInstance:0];
    g_stats.draws++;
}

// ------------------------------------------------------------------ glmtl's own drawing
// Clears of part of a target, scaled blits, multisample resolves and the picture
// going to the drawable: a quad, in pixels of the target, from these shaders.
const char kUtilitySource[] = R"MSL(
#include <metal_stdlib>
using namespace metal;
struct Quad { float4 dst; float4 src; float4 color; float depth; };
struct V { float4 pos [[position]]; float2 uv; };
vertex V quad_vs(uint vid [[vertex_id]], constant Quad& q [[buffer(0)]]) {
    float2 t = float2(float(vid & 1), float(vid >> 1));
    V o;
    o.pos = float4(mix(q.dst.xy, q.dst.zw, t), q.depth, 1.0);
    o.uv = mix(q.src.xy, q.src.zw, t);
    return o;
}
struct Depth { float d [[depth(any)]]; };
fragment float4 copy_fs(V i [[stage_in]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]]) { return t.sample(s, i.uv); }
fragment Depth copy_depth_fs(V i [[stage_in]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]]) {
    Depth o; o.d = t.sample(s, i.uv).r; return o;
}
fragment float4 resolve_fs(V i [[stage_in]], texture2d_ms<float> t [[texture(0)]]) {
    uint2 c = uint2(i.uv);
    uint n = t.get_num_samples();
    float4 sum = 0.0;
    for (uint k = 0; k < n; k++) sum += t.read(c, k);
    return sum / float(n);
}
fragment Depth resolve_depth_fs(V i [[stage_in]], depth2d_ms<float> t [[texture(0)]]) {
    Depth o; o.d = t.read(uint2(i.uv), 0); return o;
}
fragment float4 clear_fs(constant Quad& q [[buffer(0)]]) { return q.color; }
)MSL";
struct Quad {
    float dst[4], src[4], color[4], depth, pad[3];
};
enum Kind { K_COPY, K_COPY_DEPTH, K_RESOLVE, K_RESOLVE_DEPTH, K_CLEAR };
id<MTLLibrary> s_utility = nil;
std::unordered_map<uint64_t, id<MTLRenderPipelineState>> s_utilityPipes;

id<MTLRenderPipelineState> utilityPipeline(Kind kind, MTLPixelFormat color, MTLPixelFormat depth, uint32_t samples, uint8_t mask) {
    const uint64_t key = uint64_t(kind) | uint64_t(color) << 8 | uint64_t(depth) << 24 | uint64_t(samples) << 40 | uint64_t(mask) << 48;
    auto it = s_utilityPipes.find(key);
    if (it != s_utilityPipes.end()) return it->second;
    if (!s_utility) {
        NSError* err = nil;
        s_utility = [D.dev newLibraryWithSource:[NSString stringWithUTF8String:kUtilitySource] options:nil error:&err];
        if (!s_utility) {
            logmsg("Metal: glmtl's own shaders failed: %s", err.localizedDescription.UTF8String);
            return nil;
        }
    }
    static NSString* const kNames[] = {@"copy_fs", @"copy_depth_fs", @"resolve_fs", @"resolve_depth_fs", @"clear_fs"};
    MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
    d.vertexFunction = [s_utility newFunctionWithName:@"quad_vs"];
    d.fragmentFunction = [s_utility newFunctionWithName:kNames[kind]];
    d.rasterSampleCount = samples;
    d.colorAttachments[0].pixelFormat = color;
    d.colorAttachments[0].writeMask = mask;
    d.depthAttachmentPixelFormat = depth;
    NSError* err = nil;
    id<MTLRenderPipelineState> pipe = [D.dev newRenderPipelineStateWithDescriptor:d error:&err];
    if (!pipe) logmsg("Metal: a pipeline of glmtl's own failed: %s", err.localizedDescription.UTF8String);
    s_utilityPipes[key] = pipe;
    return pipe;
}

// Metal's clip space has +y at row 0.
void quadTarget(Quad& q, const float rect[4], uint32_t w, uint32_t h) {
    q.dst[0] = rect[0] / float(w) * 2.0f - 1.0f;
    q.dst[1] = 1.0f - rect[1] / float(h) * 2.0f;
    q.dst[2] = rect[2] / float(w) * 2.0f - 1.0f;
    q.dst[3] = 1.0f - rect[3] / float(h) * 2.0f;
}

void clear(GLbitfield mask) {
    RenderTarget rt;
    if (!resolveTarget(S.drawFbo, rt)) return;
    const bool anyColor = S.colorMask[0] || S.colorMask[1] || S.colorMask[2] || S.colorMask[3];
    const bool fullColor = S.colorMask[0] && S.colorMask[1] && S.colorMask[2] && S.colorMask[3];
    const bool doColor = (mask & GL_COLOR_BUFFER_BIT) && rt.color && anyColor;
    const bool doDepth = (mask & GL_DEPTH_BUFFER_BIT) && rt.depth && S.depthMask;
    if (!doColor && !doDepth) return;
    MTLScissorRect rect{0, 0, rt.w, rt.h};
    if (S.scissorTest) {
        const int32_t x0 = std::max(0, S.scissor[0]), y0 = std::max(0, S.scissor[1]);
        const int32_t x1 = std::min(int32_t(rt.w), S.scissor[0] + S.scissor[2]);
        const int32_t y1 = std::min(int32_t(rt.h), S.scissor[1] + S.scissor[3]);
        if (x1 <= x0 || y1 <= y0) return;
        rect = MTLScissorRect{NSUInteger(x0), NSUInteger(y0), NSUInteger(x1 - x0), NSUInteger(y1 - y0)};
    }
    const bool whole = rect.x == 0 && rect.y == 0 && rect.width == rt.w && rect.height == rt.h;
    const double depth = std::max(0.0, std::min(1.0, S.clearDepth));
    if (whole && (!doColor || fullColor) && !(s_enc && rt == s_rt)) {
        // a whole clear at the start of a render pass: the attachments' load action
        beginRendering(rt, doColor ? S.clearColor : nullptr, doDepth ? &depth : nullptr);
        return;
    }
    if (!s_enc || !(rt == s_rt)) beginRendering(rt, nullptr, nullptr);
    // a quad over the rectangle, outside any occlusion query
    const MTLPixelFormat cf = rt.color ? rt.color->format : MTLPixelFormatInvalid, df = rt.depth ? rt.depth->format : MTLPixelFormatInvalid;
    const uint32_t samples = rt.color ? rt.color->samples : rt.depth->samples;
    id<MTLRenderPipelineState> pipe = utilityPipeline(K_CLEAR, cf, df, samples, doColor ? colorWriteMask() : 0);
    if (!pipe) return;
    endQueryPiece();
    [s_enc setRenderPipelineState:pipe];
    [s_enc setDepthStencilState:depthState(doDepth, doDepth, MTLCompareFunctionAlways)];
    [s_enc setViewport:MTLViewport{0, 0, double(rt.w), double(rt.h), 0, 1}];
    [s_enc setScissorRect:rect];
    [s_enc setCullMode:MTLCullModeNone];
    Quad q{};
    const float all[4] = {0, 0, float(rt.w), float(rt.h)};
    quadTarget(q, all, rt.w, rt.h);
    memcpy(q.color, S.clearColor, sizeof q.color);
    q.depth = float(depth);
    [s_enc setVertexBytes:&q length:sizeof q atIndex:0];
    [s_enc setFragmentBytes:&q length:sizeof q atIndex:0];
    [s_enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    s_cc = CmdCache();  // everything is set again at the next draw
    if (S.query) beginQueryPiece();
}

}  // namespace

// ------------------------------------------------------------------ shared with the other files
void endRendering() {
    if (!s_enc) return;
    endQueryPiece();
    [s_enc endEncoding];
    s_enc = nil;
    s_rt = RenderTarget();
}

bool renderingActive() { return s_enc != nil; }
id<MTLRenderCommandEncoder> renderEncoder() { return s_enc; }
bool renderingInto(const Image* img) { return s_enc && (s_rt.color == img || s_rt.depth == img); }
void beforeSubmit() { endRendering(); }
void afterSubmit() {
    s_cc = CmdCache();
    queriesSegmentStart();
}

void drawImage(id<MTLTexture> src, id<MTLTexture> dstColor, id<MTLTexture> dstDepth, uint32_t dstLevel, uint32_t dstW, uint32_t dstH,
               const float dstRect[4], const float srcRect[4], bool linear, bool resolve, bool load) {
    endRendering();
    endMainBlit();
    MTLRenderPassDescriptor* d = [MTLRenderPassDescriptor renderPassDescriptor];
    if (dstColor) {
        d.colorAttachments[0].texture = dstColor;
        d.colorAttachments[0].level = dstLevel;
        d.colorAttachments[0].loadAction = load ? MTLLoadActionLoad : MTLLoadActionDontCare;
        d.colorAttachments[0].storeAction = MTLStoreActionStore;
    } else {
        d.depthAttachment.texture = dstDepth;
        d.depthAttachment.level = dstLevel;
        d.depthAttachment.loadAction = load ? MTLLoadActionLoad : MTLLoadActionDontCare;
        d.depthAttachment.storeAction = MTLStoreActionStore;
    }
    const Kind kind = dstColor ? (resolve ? K_RESOLVE : K_COPY) : (resolve ? K_RESOLVE_DEPTH : K_COPY_DEPTH);
    id<MTLRenderPipelineState> pipe = utilityPipeline(kind, dstColor ? dstColor.pixelFormat : MTLPixelFormatInvalid,
                                                      dstDepth ? dstDepth.pixelFormat : MTLPixelFormatInvalid, 1, 0xF);
    if (!pipe) return;
    id<MTLRenderCommandEncoder> e = [mainCmd() renderCommandEncoderWithDescriptor:d];
    [e setRenderPipelineState:pipe];
    if (dstDepth) [e setDepthStencilState:depthState(true, true, MTLCompareFunctionAlways)];
    [e setViewport:MTLViewport{0, 0, double(dstW), double(dstH), 0, 1}];
    Quad q{};
    quadTarget(q, dstRect, dstW, dstH);
    memcpy(q.src, srcRect, sizeof q.src);
    [e setVertexBytes:&q length:sizeof q atIndex:0];
    [e setFragmentTexture:src atIndex:0];
    if (!resolve) [e setFragmentSamplerState:utilitySampler(linear) atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    [e endEncoding];
    g_stats.renderPasses++;
}

void drawToDrawable(id<MTLTexture> drawable, Image* src, bool linear) {
    // framebuffer 0's row 0 is the bottom of the window (GL), the drawable's the top
    const float dst[4] = {0, 0, float(drawable.width), float(drawable.height)}, uv[4] = {0, 1, 1, 0};
    touch(src);
    drawImage(src->tex, drawable, nil, 0, uint32_t(drawable.width), uint32_t(drawable.height), dst, uv, linear, false, false);
}

void destroyDrawObjects() {
    s_utilityPipes.clear();
    s_utility = nil;
    for (auto& a : s_depthStates)
        for (auto& b : a)
            for (auto& c : b) c = nil;
    for (auto& kv : s_layouts) delete kv.second;
    s_layouts.clear();
    for (uint32_t i = 0; i < kSamplerArrayMax + B_SAMPLER_COUNT; i++) {
        s_bind.tex[i] = nil;
        s_bind.smp[i] = nil;
    }
    s_constBuffer = nil;
}

// ------------------------------------------------------------------ GL entry points
namespace {

const GLenum kBinaryFormat = 0x474C4D54;  // 'GLMT'

std::vector<std::string> extensions() {
    std::vector<std::string> e = {"GL_ARB_shader_image_load_store", "GL_ARB_buffer_storage", "GL_ARB_sampler_objects",
                                  "GL_KHR_parallel_shader_compile"};
    if (D.bc) {
        e.push_back("GL_EXT_texture_compression_s3tc");
        e.push_back("GL_ARB_texture_compression_bptc");
    }
    e.push_back("GL_ARB_texture_filter_anisotropic");
    return e;
}

#define GLAPI_FN(ret, name) ret APIENTRY name

GLAPI_FN(GLenum, x_glGetError)() { return GL_NO_ERROR; }

GLAPI_FN(const GLubyte*, x_glGetString)(GLenum name) {
    static std::string vendor, renderer, version;
    switch (name) {
    case GL_VENDOR:
        vendor = "glmtl";
        return reinterpret_cast<const GLubyte*>(vendor.c_str());
    case GL_RENDERER: {
        renderer = std::string(D.name) + " (Metal)";
        return reinterpret_cast<const GLubyte*>(renderer.c_str());
    }
    case GL_VERSION: {
        // the system's version, as the shader cache's key: Metal's compiler comes with it
        version = std::string("3.3 glmtl 1 (Metal, ") + (TARGET_OS_IPHONE ? "iOS " : "macOS ") + NSProcessInfo.processInfo.operatingSystemVersionString.UTF8String + ")";
        return reinterpret_cast<const GLubyte*>(version.c_str());
    }
    case GL_SHADING_LANGUAGE_VERSION: return reinterpret_cast<const GLubyte*>("3.30");
    default: return reinterpret_cast<const GLubyte*>("");
    }
}

GLAPI_FN(const GLubyte*, x_glGetStringi)(GLenum name, GLuint i) {
    static std::vector<std::string> ext;
    if (ext.empty()) ext = extensions();
    if (name != GL_EXTENSIONS || i >= ext.size()) return nullptr;
    return reinterpret_cast<const GLubyte*>(ext[i].c_str());
}

bool* capFlag(GLenum cap) {
    switch (cap) {
    case GL_BLEND: return &S.blend;
    case GL_DEPTH_TEST: return &S.depthTest;
    case GL_CULL_FACE: return &S.cullFace;
    case GL_SCISSOR_TEST: return &S.scissorTest;
    case GL_COLOR_LOGIC_OP: return &S.logicOp;
    case GL_CLIP_DISTANCE0: return &S.clip[0];
    case GL_CLIP_DISTANCE1: return &S.clip[1];
    case GL_DEPTH_CLAMP: return &S.depthClamp;
    case GL_STENCIL_TEST: return &S.stencilTest;
    default: return nullptr;
    }
}

GLAPI_FN(void, x_glGetIntegerv)(GLenum pname, GLint* v) {
    if (bool* flag = capFlag(pname)) {
        *v = *flag ? 1 : 0;
        return;
    }
    switch (pname) {
    case GL_NUM_EXTENSIONS: *v = GLint(extensions().size()); break;
    case GL_MAJOR_VERSION: *v = 3; break;
    case GL_MINOR_VERSION: *v = 3; break;
    case GL_MAX_SAMPLES: *v = GLint(D.maxSamples); break;
    case GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT: *v = D.unified ? 16 : 256; break;
    case GL_PIXEL_PACK_BUFFER_BINDING: *v = GLint(S.packBuffer); break;
    case GL_PIXEL_UNPACK_BUFFER_BINDING: *v = GLint(S.unpackBuffer); break;
    case GL_ARRAY_BUFFER_BINDING: *v = GLint(S.arrayBuffer); break;
    case GL_UNIFORM_BUFFER_BINDING: *v = GLint(S.uniformBuffer); break;
    case GL_ELEMENT_ARRAY_BUFFER_BINDING: {
        VertexArray* va = g_vertexArrays.get(S.vao);
        *v = va ? GLint(va->elementBuffer) : 0;
        break;
    }
    case 0x84FF: *v = 16; break;  // GL_MAX_TEXTURE_MAX_ANISOTROPY
    case GL_NUM_PROGRAM_BINARY_FORMATS: *v = 1; break;
    case GL_PROGRAM_BINARY_FORMATS: *v = GLint(kBinaryFormat); break;
    case GL_CURRENT_PROGRAM: *v = GLint(S.program); break;
    case GL_DRAW_FRAMEBUFFER_BINDING: *v = GLint(S.drawFbo); break;
    case GL_READ_FRAMEBUFFER_BINDING: *v = GLint(S.readFbo); break;
    case GL_RENDERBUFFER_BINDING: *v = GLint(S.renderbuffer); break;
    case GL_VIEWPORT: memcpy(v, S.viewport, sizeof S.viewport); break;
    case GL_SCISSOR_BOX: memcpy(v, S.scissor, sizeof S.scissor); break;
    case GL_ACTIVE_TEXTURE: *v = GLint(GL_TEXTURE0 + S.activeUnit); break;
    case GL_TEXTURE_BINDING_2D: *v = S.activeUnit < kMaxUnits ? GLint(S.textures[S.activeUnit]) : 0; break;
    case GL_SAMPLER_BINDING: *v = S.activeUnit < kMaxUnits ? GLint(S.samplers[S.activeUnit]) : 0; break;
    case GL_UNPACK_ROW_LENGTH: *v = S.unpackRowLength; break;
    case GL_UNPACK_ALIGNMENT: *v = S.unpackAlign; break;
    case GL_PACK_ALIGNMENT: *v = S.packAlign; break;
    case GL_PACK_ROW_LENGTH: *v = S.packRowLength; break;
    case GL_VERTEX_ARRAY_BINDING: *v = GLint(S.vao); break;
    case GL_COLOR_WRITEMASK:
        for (int i = 0; i < 4; i++) v[i] = S.colorMask[i] ? 1 : 0;
        break;
    case GL_DEPTH_WRITEMASK: *v = S.depthMask ? 1 : 0; break;
    case GL_DEPTH_FUNC: *v = GLint(S.depthFunc); break;
    case GL_BLEND_SRC_RGB: *v = GLint(S.blendSrcRGB); break;
    case GL_BLEND_DST_RGB: *v = GLint(S.blendDstRGB); break;
    case GL_BLEND_SRC_ALPHA: *v = GLint(S.blendSrcA); break;
    case GL_BLEND_DST_ALPHA: *v = GLint(S.blendDstA); break;
    case GL_BLEND_EQUATION_RGB: *v = GLint(S.blendEqRGB); break;
    case GL_BLEND_EQUATION_ALPHA: *v = GLint(S.blendEqA); break;
    case GL_CULL_FACE_MODE: *v = GLint(S.cullMode); break;
    case GL_FRONT_FACE: *v = GLint(S.frontFace); break;
    case GL_MAX_TEXTURE_SIZE: *v = GLint(D.maxTexture); break;
    case GL_MAX_TEXTURE_IMAGE_UNITS: case GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS: *v = kMaxUnits; break;
    case GL_MAX_VERTEX_ATTRIBS: *v = kMaxAttribs; break;
    case GL_MAX_UNIFORM_BUFFER_BINDINGS: *v = kMaxUboBindings; break;
    case GL_MAX_UNIFORM_BLOCK_SIZE: *v = 65536; break;
    case GL_MAX_VIEWPORT_DIMS:
        v[0] = v[1] = GLint(D.maxTexture);
        break;
    default: *v = 0; break;
    }
}

void setCap(GLenum cap, bool on) {
    if (bool* flag = capFlag(cap)) *flag = on;
}
GLAPI_FN(void, x_glEnable)(GLenum cap) { setCap(cap, true); }
GLAPI_FN(void, x_glDisable)(GLenum cap) { setCap(cap, false); }
GLAPI_FN(void, x_glViewport)(GLint x, GLint y, GLsizei w, GLsizei h) {
    S.viewport[0] = x;
    S.viewport[1] = y;
    S.viewport[2] = w;
    S.viewport[3] = h;
}
GLAPI_FN(void, x_glScissor)(GLint x, GLint y, GLsizei w, GLsizei h) {
    S.scissor[0] = x;
    S.scissor[1] = y;
    S.scissor[2] = w;
    S.scissor[3] = h;
}
GLAPI_FN(void, x_glBlendFuncSeparate)(GLenum sr, GLenum dr, GLenum sa, GLenum da) {
    S.blendSrcRGB = sr;
    S.blendDstRGB = dr;
    S.blendSrcA = sa;
    S.blendDstA = da;
}
GLAPI_FN(void, x_glBlendEquationSeparate)(GLenum rgb, GLenum a) {
    S.blendEqRGB = rgb;
    S.blendEqA = a;
}
GLAPI_FN(void, x_glBlendColor)(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    S.blendColor[0] = r;
    S.blendColor[1] = g;
    S.blendColor[2] = b;
    S.blendColor[3] = a;
}
GLAPI_FN(void, x_glLogicOp)(GLenum op) { S.logicOpMode = op; }
GLAPI_FN(void, x_glDepthFunc)(GLenum f) { S.depthFunc = f; }
GLAPI_FN(void, x_glDepthMask)(GLboolean m) { S.depthMask = m != GL_FALSE; }
GLAPI_FN(void, x_glColorMask)(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    S.colorMask[0] = r != GL_FALSE;
    S.colorMask[1] = g != GL_FALSE;
    S.colorMask[2] = b != GL_FALSE;
    S.colorMask[3] = a != GL_FALSE;
}
GLAPI_FN(void, x_glCullFace)(GLenum m) { S.cullMode = m; }
GLAPI_FN(void, x_glFrontFace)(GLenum m) { S.frontFace = m; }
GLAPI_FN(void, x_glClearColor)(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    S.clearColor[0] = r;
    S.clearColor[1] = g;
    S.clearColor[2] = b;
    S.clearColor[3] = a;
}
GLAPI_FN(void, x_glClearDepth)(GLdouble d) { S.clearDepth = d; }
GLAPI_FN(void, x_glClear)(GLbitfield mask) { clear(mask); }
GLAPI_FN(void, x_glDepthRange)(GLdouble n, GLdouble f) {
    S.depthRange[0] = n;
    S.depthRange[1] = f;
}
GLAPI_FN(void, x_glLineWidth)(GLfloat w) { S.lineWidth = w; }
GLAPI_FN(void, x_glPointSize)(GLfloat s) { S.pointSize = s; }
GLAPI_FN(void, x_glFinish)() { waitSerial(currentSerial()); }

// buffers
GLAPI_FN(void, x_glGenBuffers)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_buffers.gen();
}
GLAPI_FN(void, x_glDeleteBuffers)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) {
        Buffer* b = g_buffers.get(names[i]);
        if (!b) continue;
        destroyBuffer(b);
        if (S.arrayBuffer == names[i]) S.arrayBuffer = 0;
        if (S.packBuffer == names[i]) S.packBuffer = 0;
        if (S.uniformBuffer == names[i]) S.uniformBuffer = 0;
        g_buffers.remove(names[i]);
    }
}
GLAPI_FN(void, x_glBindBuffer)(GLenum target, GLuint b) {
    switch (target) {
    case GL_ARRAY_BUFFER: S.arrayBuffer = b; break;
    case GL_ELEMENT_ARRAY_BUFFER: {
        VertexArray* va = g_vertexArrays.get(S.vao);
        if (va && va->elementBuffer != b) {
            va->elementBuffer = b;
            va->version++;
        }
        break;
    }
    case GL_PIXEL_PACK_BUFFER: S.packBuffer = b; break;
    case GL_PIXEL_UNPACK_BUFFER: S.unpackBuffer = b; break;
    case GL_UNIFORM_BUFFER: S.uniformBuffer = b; break;
    default: break;
    }
}
GLAPI_FN(void, x_glBufferData)(GLenum target, GLsizeiptr size, const void* data, GLenum usage) { bufferData(target, size, data, usage); }
GLAPI_FN(void, x_glBufferStorage)(GLenum target, GLsizeiptr size, const void* data, GLbitfield flags) {
    bufferStorage(target, size, data, flags);
}
GLAPI_FN(void, x_glBufferSubData)(GLenum target, GLintptr off, GLsizeiptr size, const void* data) {
    bufferSubData(target, off, size, data);
}
GLAPI_FN(void, x_glBindBufferBase)(GLenum target, GLuint index, GLuint b) {
    if (target != GL_UNIFORM_BUFFER || index >= kMaxUboBindings) return;
    S.ubo[index] = State::UboRange{b, 0, 0};
    S.uniformBuffer = b;
}
GLAPI_FN(void, x_glBindBufferRange)(GLenum target, GLuint index, GLuint b, GLintptr off, GLsizeiptr size) {
    if (target != GL_UNIFORM_BUFFER || index >= kMaxUboBindings) return;
    S.ubo[index] = State::UboRange{b, off, size};
    S.uniformBuffer = b;
}
GLAPI_FN(void*, x_glMapBufferRange)(GLenum target, GLintptr off, GLsizeiptr len, GLbitfield access) {
    return mapBufferRange(target, off, len, access);
}
GLAPI_FN(GLboolean, x_glUnmapBuffer)(GLenum target) { return unmapBuffer(target); }

// vertex arrays
GLAPI_FN(void, x_glGenVertexArrays)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_vertexArrays.gen();
}
GLAPI_FN(void, x_glBindVertexArray)(GLuint v) { S.vao = v; }
GLAPI_FN(void, x_glDeleteVertexArrays)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) {
        if (S.vao == names[i]) S.vao = 0;
        g_vertexArrays.remove(names[i]);
    }
}
void attribPointer(GLuint i, GLint size, GLenum type, bool norm, bool integer, GLsizei stride, const void* ptr) {
    VertexArray* va = g_vertexArrays.get(S.vao);
    if (!va || i >= kMaxAttribs) return;
    VertexAttrib& a = va->attribs[i];
    a.size = size;
    a.type = type;
    a.normalized = norm;
    a.integer = integer;
    a.stride = stride;
    a.offset = reinterpret_cast<size_t>(ptr);
    a.buffer = S.arrayBuffer;
    va->version++;
}
GLAPI_FN(void, x_glVertexAttribPointer)(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void* ptr) {
    attribPointer(i, size, type, norm != GL_FALSE, false, stride, ptr);
}
GLAPI_FN(void, x_glVertexAttribIPointer)(GLuint i, GLint size, GLenum type, GLsizei stride, const void* ptr) {
    attribPointer(i, size, type, false, true, stride, ptr);
}
void attribArray(GLuint i, bool on) {
    VertexArray* va = g_vertexArrays.get(S.vao);
    if (!va || i >= kMaxAttribs || va->attribs[i].enabled == on) return;
    va->attribs[i].enabled = on;
    va->version++;
}
GLAPI_FN(void, x_glEnableVertexAttribArray)(GLuint i) { attribArray(i, true); }
GLAPI_FN(void, x_glDisableVertexAttribArray)(GLuint i) { attribArray(i, false); }
GLAPI_FN(void, x_glVertexAttrib4f)(GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
    if (i >= kMaxAttribs) return;
    const float v[4] = {x, y, z, w};
    memcpy(S.attrib[i], v, sizeof v);
    S.attribInteger &= ~(1u << i);
    s_constVersion++;
}
GLAPI_FN(void, x_glVertexAttribI4ui)(GLuint i, GLuint x, GLuint y, GLuint z, GLuint w) {
    if (i >= kMaxAttribs) return;
    const GLuint v[4] = {x, y, z, w};
    memcpy(S.attrib[i], v, sizeof v);
    S.attribInteger |= 1u << i;
    s_constVersion++;
}

// draws
GLAPI_FN(void, x_glDrawArrays)(GLenum mode, GLint first, GLsizei count) {
    if (count <= 0 || !prepareDraw(mode)) return;
    [s_enc drawPrimitives:primitiveType(mode) vertexStart:NSUInteger(first) vertexCount:NSUInteger(count)];
    g_stats.draws++;
}
GLAPI_FN(void, x_glDrawElements)(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    drawElements(mode, count, type, indices, 0);
}
GLAPI_FN(void, x_glDrawElementsBaseVertex)(GLenum mode, GLsizei count, GLenum type, const void* indices, GLint base) {
    drawElements(mode, count, type, indices, base);
}
GLAPI_FN(void, x_glMultiDrawElementsBaseVertex)(GLenum mode, const GLsizei* count, GLenum type, const void* const* indices,
                                               GLsizei drawcount, const GLint* base) {
    if (drawcount <= 0 || !prepareDraw(mode)) return;
    id<MTLBuffer> ib = indexBuffer();
    if (!ib) return;
    const MTLIndexType t = type == GL_UNSIGNED_SHORT ? MTLIndexTypeUInt16 : MTLIndexTypeUInt32;
    const MTLPrimitiveType prim = primitiveType(mode);
    for (GLsizei i = 0; i < drawcount; i++)
        if (count[i] > 0) {
            [s_enc drawIndexedPrimitives:prim indexCount:NSUInteger(count[i]) indexType:t indexBuffer:ib
                       indexBufferOffset:reinterpret_cast<uintptr_t>(indices[i]) instanceCount:1 baseVertex:base[i] baseInstance:0];
            g_stats.draws++;
        }
}

// shaders and programs
GLAPI_FN(GLuint, x_glCreateShader)(GLenum type) {
    GLuint n = g_shaders.gen();
    g_shaders.get(n)->type = type;
    return n;
}
GLAPI_FN(void, x_glShaderSource)(GLuint s, GLsizei count, const GLchar* const* str, const GLint* len) {
    Shader* sh = g_shaders.get(s);
    if (!sh) return;
    sh->source.clear();
    for (GLsizei i = 0; i < count; i++) {
        if (!str[i]) continue;
        if (len && len[i] >= 0) sh->source.append(str[i], size_t(len[i]));
        else sh->source.append(str[i]);
    }
}
GLAPI_FN(void, x_glCompileShader)(GLuint) {}  // compiled with the program it is linked into
GLAPI_FN(void, x_glGetShaderiv)(GLuint, GLenum pname, GLint* v) {
    *v = pname == GL_COMPILE_STATUS ? GL_TRUE : pname == GL_INFO_LOG_LENGTH ? 1 : 0;
}
GLAPI_FN(void, x_glGetShaderInfoLog)(GLuint, GLsizei size, GLsizei* len, GLchar* log) {
    if (len) *len = 0;
    if (log && size > 0) log[0] = 0;
}
GLAPI_FN(void, x_glDeleteShader)(GLuint s) { g_shaders.remove(s); }
GLAPI_FN(GLuint, x_glCreateProgram)() { return g_programs.gen(); }
GLAPI_FN(void, x_glAttachShader)(GLuint p, GLuint s) {
    if (Program* pr = g_programs.get(p)) pr->shaders.push_back(s);
}
GLAPI_FN(void, x_glLinkProgram)(GLuint p) {
    Program* pr = g_programs.get(p);
    if (!pr) return;
    if (!linkProgram(pr)) logmsg("glmtl: program link failed: %s", pr->log.c_str());
}
GLAPI_FN(void, x_glGetProgramiv)(GLuint p, GLenum pname, GLint* v) {
    Program* pr = g_programs.get(p);
    *v = 0;
    if (!pr) return;
    if (pname == 0x91B1) {  // GL_COMPLETION_STATUS_KHR: without waiting
        *v = linkDone(pr) ? GL_TRUE : GL_FALSE;
        return;
    }
    finishLink(pr);
    switch (pname) {
    case GL_LINK_STATUS: *v = pr->linked ? GL_TRUE : GL_FALSE; break;
    case GL_INFO_LOG_LENGTH: *v = GLint(pr->log.size() + 1); break;
    case GL_PROGRAM_BINARY_LENGTH: {
        std::vector<uint8_t> bin;
        *v = programBinary(pr, bin) ? GLint(bin.size()) : 0;
        break;
    }
    default: break;
    }
}
GLAPI_FN(void, x_glGetProgramInfoLog)(GLuint p, GLsizei size, GLsizei* len, GLchar* log) {
    Program* pr = g_programs.get(p);
    if (pr) finishLink(pr);
    const std::string s = pr ? pr->log : std::string();
    const GLsizei n = size > 0 ? GLsizei(std::min(s.size(), size_t(size - 1))) : 0;
    if (log && size > 0) {
        memcpy(log, s.data(), size_t(n));
        log[n] = 0;
    }
    if (len) *len = n;
}
GLAPI_FN(void, x_glUseProgram)(GLuint p) { S.program = p; }
GLAPI_FN(void, x_glDeleteProgram)(GLuint p) {
    Program* pr = g_programs.get(p);
    if (!pr) return;
    finishLink(pr);
    destroyProgramObjects(pr);
    if (S.program == p) S.program = 0;
    g_programs.remove(p);
}
GLAPI_FN(void, x_glBindAttribLocation)(GLuint p, GLuint i, const GLchar* name) {
    if (Program* pr = g_programs.get(p)) pr->attribLocations[name] = int(i);
}
GLAPI_FN(void, x_glBindFragDataLocation)(GLuint, GLuint, const GLchar*) {}  // one output, at location 0
GLAPI_FN(GLint, x_glGetUniformLocation)(GLuint p, const GLchar* name) {
    Program* pr = g_programs.get(p);
    if (!pr || !name) return -1;
    finishLink(pr);
    std::string n = name;
    int elem = 0;
    size_t b = n.find('[');
    if (b != std::string::npos) {
        elem = atoi(n.c_str() + b + 1);
        n = n.substr(0, b);
    }
    for (size_t i = 0; i < pr->uniforms.size(); i++)
        if (pr->uniforms[i].name == n && elem >= 0 && elem < pr->uniforms[i].arraySize) return GLint(i << 8) | elem;
    return -1;
}
GLAPI_FN(GLuint, x_glGetUniformBlockIndex)(GLuint p, const GLchar* name) {
    Program* pr = g_programs.get(p);
    if (!pr) return GL_INVALID_INDEX;
    finishLink(pr);
    for (size_t i = 0; i < pr->blockNames.size(); i++)
        if (pr->blockNames[i] == name) return GLuint(i);
    return GL_INVALID_INDEX;
}
GLAPI_FN(void, x_glUniformBlockBinding)(GLuint p, GLuint idx, GLuint binding) {
    Program* pr = g_programs.get(p);
    if (pr) finishLink(pr);
    if (pr && idx < GLuint(B_UBO_COUNT)) pr->blockBindings[idx] = binding;
}
Program* current() { return g_programs.get(S.program); }
GLAPI_FN(void, x_glUniform1i)(GLint loc, GLint v) { programUniform(current(), loc, 1, 1, &v, true); }
GLAPI_FN(void, x_glUniform1iv)(GLint loc, GLsizei n, const GLint* v) { programUniform(current(), loc, 1, n, v, true); }
GLAPI_FN(void, x_glUniform2iv)(GLint loc, GLsizei n, const GLint* v) { programUniform(current(), loc, 2, n, v, true); }
GLAPI_FN(void, x_glUniform4iv)(GLint loc, GLsizei n, const GLint* v) { programUniform(current(), loc, 4, n, v, true); }
GLAPI_FN(void, x_glUniform1f)(GLint loc, GLfloat v) { programUniform(current(), loc, 1, 1, &v, false); }
GLAPI_FN(void, x_glUniform2f)(GLint loc, GLfloat x, GLfloat y) {
    const float v[2] = {x, y};
    programUniform(current(), loc, 2, 1, v, false);
}
GLAPI_FN(void, x_glUniform1fv)(GLint loc, GLsizei n, const GLfloat* v) { programUniform(current(), loc, 1, n, v, false); }
GLAPI_FN(void, x_glUniform2fv)(GLint loc, GLsizei n, const GLfloat* v) { programUniform(current(), loc, 2, n, v, false); }
GLAPI_FN(void, x_glUniform4fv)(GLint loc, GLsizei n, const GLfloat* v) { programUniform(current(), loc, 4, n, v, false); }
GLAPI_FN(void, x_glGetProgramBinary)(GLuint p, GLsizei size, GLsizei* len, GLenum* format, void* out) {
    Program* pr = g_programs.get(p);
    std::vector<uint8_t> bin;
    if (len) *len = 0;
    if (!pr || !programBinary(pr, bin) || GLsizei(bin.size()) > size) return;
    memcpy(out, bin.data(), bin.size());
    if (len) *len = GLsizei(bin.size());
    if (format) *format = kBinaryFormat;
}
GLAPI_FN(void, x_glProgramBinary)(GLuint p, GLenum format, const void* data, GLsizei len) {
    Program* pr = g_programs.get(p);
    if (!pr) return;
    if (format != kBinaryFormat || !loadProgramBinary(pr, data, size_t(len))) pr->linked = false;
}
GLAPI_FN(void, x_glProgramParameteri)(GLuint, GLenum, GLint) {}
GLAPI_FN(void, x_glMaxShaderCompilerThreadsKHR)(GLuint n) { setCompileThreads(n); }

// textures
GLAPI_FN(void, x_glGenTextures)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_textures.gen();
}
GLAPI_FN(void, x_glDeleteTextures)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) deleteTexture(names[i]);
}
GLAPI_FN(void, x_glBindTexture)(GLenum, GLuint t) {
    if (S.activeUnit < kMaxUnits) S.textures[S.activeUnit] = t;
}
GLAPI_FN(void, x_glActiveTexture)(GLenum unit) { S.activeUnit = unit - GL_TEXTURE0; }
GLAPI_FN(void, x_glTexImage2D)(GLenum, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint, GLenum format, GLenum type,
                               const void* pixels) {
    texImage2D(level, ifmt, w, h, format, type, pixels, false, 0);
}
GLAPI_FN(void, x_glTexSubImage2D)(GLenum, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum,
                                  const void* pixels) {
    texSubImage2D(level, x, y, w, h, format, pixels, false, 0);
}
GLAPI_FN(void, x_glCompressedTexImage2D)(GLenum, GLint level, GLenum ifmt, GLsizei w, GLsizei h, GLint, GLsizei bytes,
                                         const void* data) {
    texImage2D(level, GLint(ifmt), w, h, 0, 0, data, true, bytes);
}
GLAPI_FN(void, x_glCompressedTexSubImage2D)(GLenum, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum, GLsizei bytes,
                                            const void* data) {
    texSubImage2D(level, x, y, w, h, 0, data, true, bytes);
}
GLAPI_FN(void, x_glTexParameteri)(GLenum, GLenum pname, GLint v) { texParameter(pname, v, 0, false); }
GLAPI_FN(void, x_glTexParameterf)(GLenum, GLenum pname, GLfloat v) { texParameter(pname, 0, v, true); }
GLAPI_FN(void, x_glGenerateMipmap)(GLenum) { generateMipmap(); }

// samplers
GLAPI_FN(void, x_glGenSamplers)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_samplers.gen();
}
GLAPI_FN(void, x_glDeleteSamplers)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) {
        for (GLuint& u : S.samplers)
            if (u == names[i]) u = 0;
        g_samplers.remove(names[i]);
    }
}
GLAPI_FN(void, x_glBindSampler)(GLuint unit, GLuint s) {
    if (unit < kMaxUnits) S.samplers[unit] = s;
}
GLAPI_FN(void, x_glSamplerParameteri)(GLuint s, GLenum pname, GLint v) { samplerParameter(s, pname, v, 0, false); }
GLAPI_FN(void, x_glSamplerParameterf)(GLuint s, GLenum pname, GLfloat v) { samplerParameter(s, pname, 0, v, true); }

// framebuffers and renderbuffers
GLAPI_FN(void, x_glGenFramebuffers)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_framebuffers.gen();
}
GLAPI_FN(void, x_glDeleteFramebuffers)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) {
        if (S.drawFbo == names[i]) S.drawFbo = 0;
        if (S.readFbo == names[i]) S.readFbo = 0;
        g_framebuffers.remove(names[i]);
    }
}
GLAPI_FN(void, x_glBindFramebuffer)(GLenum target, GLuint f) {
    if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) S.drawFbo = f;
    if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) S.readFbo = f;
}
Framebuffer* targetFbo(GLenum target) { return g_framebuffers.get(target == GL_READ_FRAMEBUFFER ? S.readFbo : S.drawFbo); }
void attach(GLenum target, GLenum attachment, GLenum kind, GLuint name, GLint level) {
    Framebuffer* f = targetFbo(target);
    if (!f) return;
    Attachment a{name ? kind : 0, name, level};
    if (attachment == GL_COLOR_ATTACHMENT0) f->color = a;
    else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT) f->depth = a;
    f->version++;
}
GLAPI_FN(void, x_glFramebufferTexture2D)(GLenum target, GLenum attachment, GLenum, GLuint tex, GLint level) {
    attach(target, attachment, GL_TEXTURE, tex, level);
}
GLAPI_FN(void, x_glFramebufferRenderbuffer)(GLenum target, GLenum attachment, GLenum, GLuint rb) {
    attach(target, attachment, GL_RENDERBUFFER, rb, 0);
}
GLAPI_FN(GLenum, x_glCheckFramebufferStatus)(GLenum target) {
    return checkFramebuffer(target == GL_READ_FRAMEBUFFER ? S.readFbo : S.drawFbo);
}
GLAPI_FN(void, x_glBlitFramebuffer)(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1,
                                    GLbitfield mask, GLenum filter) {
    blitFramebuffer(sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1, mask, filter);
}
GLAPI_FN(void, x_glReadPixels)(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* pixels) {
    readPixels(x, y, w, h, format, type, pixels);
}
GLAPI_FN(void, x_glPixelStorei)(GLenum pname, GLint v) {
    switch (pname) {
    case GL_PACK_ALIGNMENT: S.packAlign = v; break;
    case GL_UNPACK_ALIGNMENT: S.unpackAlign = v; break;
    case GL_UNPACK_ROW_LENGTH: S.unpackRowLength = v; break;
    case GL_PACK_ROW_LENGTH: S.packRowLength = v; break;
    default: break;
    }
}
GLAPI_FN(void, x_glGenRenderbuffers)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_renderbuffers.gen();
}
GLAPI_FN(void, x_glDeleteRenderbuffers)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) deleteRenderbuffer(names[i]);
}
GLAPI_FN(void, x_glBindRenderbuffer)(GLenum, GLuint r) { S.renderbuffer = r; }
GLAPI_FN(void, x_glRenderbufferStorage)(GLenum, GLenum ifmt, GLsizei w, GLsizei h) { renderbufferStorage(0, ifmt, w, h); }
GLAPI_FN(void, x_glRenderbufferStorageMultisample)(GLenum, GLsizei samples, GLenum ifmt, GLsizei w, GLsizei h) {
    renderbufferStorage(samples, ifmt, w, h);
}

// queries and sync objects
GLAPI_FN(void, x_glGenQueries)(GLsizei n, GLuint* out) {
    for (GLsizei i = 0; i < n; i++) out[i] = g_queries.gen();
}
GLAPI_FN(void, x_glDeleteQueries)(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; i++) deleteQuery(names[i]);
}
GLAPI_FN(void, x_glBeginQuery)(GLenum, GLuint id) { beginQuery(id); }
GLAPI_FN(void, x_glEndQuery)(GLenum) { endQuery(); }
GLAPI_FN(void, x_glGetQueryObjectuiv)(GLuint id, GLenum pname, GLuint* v) {
    *v = queryResult(id, pname == GL_QUERY_RESULT_AVAILABLE);
}
GLAPI_FN(GLsync, x_glFenceSync)(GLenum, GLbitfield) { return fenceSync(); }
GLAPI_FN(GLenum, x_glClientWaitSync)(GLsync s, GLbitfield flags, GLuint64 timeout) { return clientWaitSync(s, flags, timeout); }
GLAPI_FN(void, x_glDeleteSync)(GLsync s) { deleteSync(s); }

struct ProcEntry {
    const char* name;
    void* fn;
};
#define P(n) {#n, reinterpret_cast<void*>(&x_##n)}
const ProcEntry kProcs[] = {
    P(glGetError), P(glGetString), P(glGetStringi), P(glGetIntegerv), P(glEnable), P(glDisable), P(glViewport), P(glScissor),
    P(glBlendFuncSeparate), P(glBlendEquationSeparate), P(glBlendColor), P(glLogicOp), P(glDepthFunc), P(glDepthMask),
    P(glColorMask), P(glCullFace), P(glFrontFace), P(glClearColor), P(glClearDepth), P(glClear), P(glDepthRange),
    P(glLineWidth), P(glPointSize), P(glFinish), P(glGenBuffers), P(glDeleteBuffers), P(glBindBuffer), P(glBufferData),
    P(glBufferStorage), P(glBufferSubData), P(glBindBufferBase), P(glBindBufferRange), P(glMapBufferRange), P(glUnmapBuffer),
    P(glGenVertexArrays), P(glBindVertexArray), P(glDeleteVertexArrays), P(glVertexAttribPointer), P(glVertexAttribIPointer),
    P(glEnableVertexAttribArray), P(glDisableVertexAttribArray), P(glVertexAttrib4f), P(glVertexAttribI4ui), P(glDrawArrays),
    P(glDrawElements), P(glDrawElementsBaseVertex), P(glMultiDrawElementsBaseVertex), P(glCreateShader), P(glShaderSource),
    P(glCompileShader), P(glGetShaderiv), P(glGetShaderInfoLog), P(glDeleteShader), P(glCreateProgram), P(glAttachShader),
    P(glLinkProgram), P(glGetProgramiv), P(glGetProgramInfoLog), P(glUseProgram), P(glDeleteProgram), P(glBindAttribLocation),
    P(glBindFragDataLocation), P(glGetUniformLocation), P(glGetUniformBlockIndex), P(glUniformBlockBinding), P(glUniform1i),
    P(glUniform1iv), P(glUniform2iv), P(glUniform4iv), P(glUniform1f), P(glUniform2f), P(glUniform1fv), P(glUniform2fv),
    P(glUniform4fv), P(glGetProgramBinary), P(glProgramBinary), P(glProgramParameteri), P(glMaxShaderCompilerThreadsKHR),
    P(glGenTextures), P(glDeleteTextures),
    P(glBindTexture), P(glActiveTexture), P(glTexImage2D), P(glTexSubImage2D), P(glCompressedTexImage2D),
    P(glCompressedTexSubImage2D), P(glTexParameteri), P(glTexParameterf), P(glGenerateMipmap), P(glGenSamplers),
    P(glDeleteSamplers), P(glBindSampler), P(glSamplerParameteri), P(glSamplerParameterf), P(glGenFramebuffers),
    P(glDeleteFramebuffers), P(glBindFramebuffer), P(glFramebufferTexture2D), P(glFramebufferRenderbuffer),
    P(glCheckFramebufferStatus), P(glBlitFramebuffer), P(glReadPixels), P(glPixelStorei), P(glGenRenderbuffers), P(glDeleteRenderbuffers),
    P(glBindRenderbuffer), P(glRenderbufferStorage), P(glRenderbufferStorageMultisample), P(glGenQueries), P(glDeleteQueries),
    P(glBeginQuery), P(glEndQuery), P(glGetQueryObjectuiv), P(glFenceSync), P(glClientWaitSync), P(glDeleteSync),
};
#undef P

}  // namespace

void* getProc(const char* name) {
    for (const ProcEntry& e : kProcs)
        if (!strcmp(e.name, name)) return e.fn;
    return nullptr;
}

}  // namespace glmtl
