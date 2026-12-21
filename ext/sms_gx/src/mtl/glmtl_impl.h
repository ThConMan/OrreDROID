// glmtl internals: the Metal device, the GL objects and the GL state.
//
// GL objects keep GL's semantics on top of Metal's, as glvk's do on Vulkan's
// (src/vk/glvk_impl.h has the same shape), with less to do: Metal tracks hazards
// between encoders and keeps what a command buffer uses alive, so there are no
// barriers, layouts or deferred deletes here.
//  - Commands go into one command buffer at a time (a segment), committed at
//    present and wherever the GL caller needs a result (a synchronous read, a
//    fence wait, a query result). Each commit is the next serial.
//  - Texture uploads go into the segment's upload command buffer (committed
//    just before its main one) when the image is not used yet in the segment,
//    so they need not break a render pass; otherwise in order.
//  - A render pass begins at the first draw or clear into a framebuffer and ends
//    at anything that cannot happen inside it.
//
// Image rows are GL's: row 0 is the bottom of the picture, in every texture and
// framebuffer (the vertex shaders flip y for Metal's clip space, and framebuffer
// 0 is turned the right way up as it goes to the drawable).
#ifndef SMS_GX_GLMTL_IMPL_H
#define SMS_GX_GLMTL_IMPL_H

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <GL/glcorearb.h>

#include <stddef.h>
#include <stdint.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gx {
void logmsg(const char* fmt, ...);
}

namespace glmtl {

using gx::logmsg;

enum { kMaxUnits = 16, kMaxAttribs = 16, kMaxUboBindings = 8 };

// The bindings every program uses, whatever its GLSL declared: glslang's are
// patched to these in the SPIR-V, and SPIRV-Cross maps them to Metal's slots.
enum {
    B_DEFAULT_UBO = 0,  // the loose uniforms (gl_DefaultUniformBlock)
    B_UBO0 = 1,         // named uniform blocks, in order of appearance
    B_UBO_COUNT = 2,
    B_SAMPLER_ARRAY = 3,  // one sampler array, up to 8 elements
    B_SAMPLERS = 4,       // scalar samplers, in order of appearance
    B_SAMPLER_COUNT = 8,
    B_COUNT = B_SAMPLERS + B_SAMPLER_COUNT,
    kSamplerArrayMax = 8,
};
// Metal's buffer slots: the uniform blocks at their binding, then the push
// constants (the point size; the LOD biases), then the vertex buffers.
enum { kSlotPush = 3, kSlotVertex0 = 8 };

// ------------------------------------------------------------------ device
struct Device {
    id<MTLDevice> dev = nil;
    id<MTLCommandQueue> queue = nil;
    char name[256] = {};
    bool unified = true;      // Apple silicon's memory: small uniform offsets, no managed copies
    bool bc = false;          // BC texture compression
    uint32_t maxSamples = 1;
    uint32_t maxTexture = 16384;
    uint64_t submitted = 0;   // the last serial committed
    uint64_t completed = 0;   // the last serial known to have finished
};
extern Device D;

// The serial the commands being recorded now will have.
inline uint64_t currentSerial() { return D.submitted + 1; }
uint64_t pollCompleted();
// Waits until `serial` has finished, committing the current segment first if
// it is that one.
void waitSerial(uint64_t serial);
bool serialDone(uint64_t serial);
void submit();  // commits what has been recorded (the upload and main command buffers)

// SMS_GX_STATS: what glmtl spent.
struct Stats {
    uint32_t submits = 0, draws = 0, pipelines = 0, renderPasses = 0, frames = 0;
    uint32_t dropped = 0;  // frames not presented: the compositor had not shown the last ones (vsync off)
    double waitSeconds = 0, pipelineSeconds = 0;
};
extern Stats g_stats;
double now();

id<MTLCommandBuffer> mainCmd();
id<MTLBlitCommandEncoder> mainBlit();    // ends the render pass; in order with the draws
id<MTLBlitCommandEncoder> uploadBlit();  // ahead of the segment's main command buffer
void endMainBlit();                      // before a render pass, which cannot begin inside one

// Shared memory handed out linearly and recycled once the segments that used
// it have finished (staging data, uniform blocks, constant attributes).
struct RingAlloc {
    id<MTLBuffer> buffer;
    size_t offset;
    uint8_t* ptr;
};
struct Ring {
    struct Block {
        id<MTLBuffer> buf = nil;
        uint8_t* map = nullptr;
        size_t size = 0, used = 0;
        uint64_t serial = 0;  // the last segment that used it
    };
    size_t blockSize = 0;
    std::vector<Block> blocks;  // blocks[cur] is filled now
    int cur = -1;
    RingAlloc alloc(size_t bytes, size_t align);
    void destroy();
};
extern Ring g_staging, g_dynamic;

// ------------------------------------------------------------------ images
struct Image {
    id<MTLTexture> tex = nil;
    MTLPixelFormat format = MTLPixelFormatInvalid;
    uint32_t w = 0, h = 0, levels = 1, samples = 1;
    bool written = false;   // has contents: a render pass loads them
    uint64_t lastUse = 0;   // the last serial whose commands used it
    uint64_t lastMain = 0;  // the last serial whose main command buffer used it
    std::unordered_map<uint32_t, id<MTLTexture>> views;
};
Image* createImage(MTLPixelFormat fmt, uint32_t w, uint32_t h, uint32_t levels, uint32_t samples, bool attachment, bool opaque = false);
void destroyImage(Image* img);
id<MTLTexture> imageView(Image* img, uint32_t baseLevel, uint32_t levelCount);
inline void touch(Image* img) { img->lastUse = img->lastMain = currentSerial(); }
inline bool isDepthFormat(MTLPixelFormat f) { return f == MTLPixelFormatDepth32Float; }

// ------------------------------------------------------------------ GL objects
struct Buffer {
    id<MTLBuffer> buf = nil;
    uint8_t* map = nullptr;
    size_t size = 0;
    uint64_t lastUse = 0;    // the last serial that read or wrote it on the GPU
    uint64_t lastWrite = 0;  // the last serial that wrote it on the GPU
    // depth readbacks into it, converted to GL's 32-bit depth at the next map
    struct Conv {
        size_t offset, count;
    };
    std::vector<Conv> pendingConv;
    GLbitfield mapAccess = 0;
};

struct Texture {
    // what GL was told
    MTLPixelFormat format = MTLPixelFormatInvalid;
    bool opaque = false;       // BC1 without alpha: Metal has only BC1 with it
    uint32_t w = 0, h = 0;     // level 0
    uint32_t specified = 0;    // the levels given (bit per level)
    bool compressed = false;
    // parameters
    GLint minFilter = GL_NEAREST_MIPMAP_LINEAR, magFilter = GL_LINEAR;
    GLint wrapS = GL_REPEAT, wrapT = GL_REPEAT;
    GLint baseLevel = 0, maxLevel = 1000;
    float minLod = -1000.0f, maxLod = 1000.0f, lodBias = 0.0f, anisotropy = 1.0f;
    // the image (made at the first use: levels known by then)
    Image* img = nullptr;
    struct Pending {
        uint32_t level, x, y, w, h;
        std::vector<uint8_t> data;  // tightly packed rows, or compressed blocks
    };
    std::vector<Pending> pending;
    uint32_t version = 1;  // bumped when img, the levels or a parameter changes
    // what sampling it last resolved to, and what from
    struct SamplerObj* cacheSamplerObj = nullptr;
    uint32_t cacheVersion = 0, cacheSamplerVersion = 0;
    id<MTLTexture> cacheView = nil;
    id<MTLSamplerState> cacheSampler = nil;
    bool cacheComplete = false;
};

struct Renderbuffer {
    Image* img = nullptr;
    MTLPixelFormat format = MTLPixelFormatInvalid;
    uint32_t w = 0, h = 0, samples = 1;
};

struct Attachment {
    GLenum kind = 0;  // 0, GL_TEXTURE or GL_RENDERBUFFER
    GLuint name = 0;
    GLint level = 0;
};
struct Framebuffer {
    Attachment color, depth;
    uint32_t version = 0;
};

struct SamplerObj {
    GLint minFilter = GL_NEAREST_MIPMAP_LINEAR, magFilter = GL_LINEAR;
    GLint wrapS = GL_REPEAT, wrapT = GL_REPEAT;
    float minLod = -1000.0f, maxLod = 1000.0f, lodBias = 0.0f, anisotropy = 1.0f;
    uint32_t version = 1;
};

struct VertexAttrib {
    bool enabled = false;
    bool integer = false;
    bool normalized = false;
    GLint size = 4;
    GLenum type = GL_FLOAT;
    GLsizei stride = 0;
    size_t offset = 0;
    GLuint buffer = 0;
};
struct VertexArray {
    VertexAttrib attribs[kMaxAttribs];
    GLuint elementBuffer = 0;
    uint32_t version = 1;
};

struct Shader {
    GLenum type = 0;
    std::string source;
};

struct UniformInfo {
    std::string name;
    int block = -1;       // -1: the default block; samplers: -2
    int offset = 0;       // in the default block
    int arrayStride = 0;  // 0 for non-arrays
    int arraySize = 1;
    int glType = 0;       // GL_FLOAT_VEC4, GL_SAMPLER_2D, ...
    int binding = -1;     // samplers: the binding (B_SAMPLER_ARRAY or B_SAMPLERS + n)
    std::vector<int> units;  // samplers: the unit of each element
};

struct LinkJob;
struct Program {
    std::vector<GLuint> shaders;
    std::unordered_map<std::string, int> attribLocations;  // glBindAttribLocation
    bool linked = false;
    std::string log;
    id<MTLFunction> functions[2] = {nil, nil};  // vertex, fragment
    std::string msl[2];                         // their source, for the program binary
    std::vector<UniformInfo> uniforms;
    std::vector<std::string> blockNames;  // named uniform blocks: binding B_UBO0 + index
    std::vector<int> blockSizes;
    GLuint blockBindings[B_UBO_COUNT] = {0, 0};  // glUniformBlockBinding
    std::vector<uint8_t> defaultBlock;
    bool defaultDirty = true;
    id<MTLBuffer> defaultBuffer = nil;  // where the default block was last written
    size_t defaultOffset = 0;
    uint64_t defaultBoundSerial = 0;
    uint32_t inputMask = 0;     // the vertex shader's input locations
    uint32_t inputInteger = 0;  // those of integer type
    bool vertexSamplers = false;
    std::unordered_map<uint64_t, id<MTLRenderPipelineState>> pipelines;
    uint32_t id = 0;
    std::shared_ptr<LinkJob> job;  // a link still compiling on a worker thread
};

struct Query {
    struct Piece {
        uint32_t slot;    // a visibility result of this GL query, summed
        uint64_t serial;  // the segment it was recorded in
    };
    std::vector<Piece> pieces;
    uint64_t partial = 0;    // the pieces already summed and given back
    uint64_t serial = 0;     // the segment that ended it
    bool active = false;
    bool haveResult = false; // read (and its slots given back)
    bool lost = false;       // a piece found no free slot and was not counted
    uint64_t result = 0;
};

struct Sync {
    uint64_t serial;
};

// ------------------------------------------------------------------ GL state
struct State {
    GLuint drawFbo = 0, readFbo = 0;
    GLuint program = 0, vao = 0;
    GLuint arrayBuffer = 0, packBuffer = 0, unpackBuffer = 0, uniformBuffer = 0, renderbuffer = 0;
    struct UboRange {
        GLuint buffer = 0;
        GLintptr offset = 0;
        GLsizeiptr size = 0;
    } ubo[kMaxUboBindings];
    GLint viewport[4] = {0, 0, 0, 0};
    GLint scissor[4] = {0, 0, 0, 0};
    bool scissorTest = false, blend = false, depthTest = false, cullFace = false, logicOp = false;
    bool clip[2] = {false, false}, depthClamp = false, stencilTest = false;
    GLenum blendEqRGB = GL_FUNC_ADD, blendEqA = GL_FUNC_ADD;
    GLenum blendSrcRGB = GL_ONE, blendDstRGB = GL_ZERO, blendSrcA = GL_ONE, blendDstA = GL_ZERO;
    float blendColor[4] = {0, 0, 0, 0};
    GLenum depthFunc = GL_LESS;
    bool depthMask = true;
    bool colorMask[4] = {true, true, true, true};
    GLenum cullMode = GL_BACK, frontFace = GL_CCW, logicOpMode = GL_COPY;
    float clearColor[4] = {0, 0, 0, 0};
    double clearDepth = 1.0;
    float pointSize = 1.0f, lineWidth = 1.0f;
    double depthRange[2] = {0.0, 1.0};
    GLint packAlign = 4, unpackAlign = 4, unpackRowLength = 0, packRowLength = 0;
    GLuint activeUnit = 0;
    GLuint textures[kMaxUnits] = {};
    GLuint samplers[kMaxUnits] = {};
    float attrib[kMaxAttribs][4];
    uint32_t attribInteger = 0;  // the current values set with glVertexAttribI*
    GLuint query = 0;            // the active GL_SAMPLES_PASSED query
};
extern State S;

// Name tables: GL names index these (0 is never a generated name).
template <typename T> struct Names {
    std::vector<T*> objs{nullptr};
    std::vector<GLuint> free;
    GLuint gen() {
        GLuint n;
        if (!free.empty()) {
            n = free.back();
            free.pop_back();
        } else {
            n = GLuint(objs.size());
            objs.push_back(nullptr);
        }
        objs[n] = new T();
        return n;
    }
    T* get(GLuint n) const { return n < objs.size() ? objs[n] : nullptr; }
    void remove(GLuint n) {
        if (n == 0 || n >= objs.size() || !objs[n]) return;
        delete objs[n];
        objs[n] = nullptr;
        free.push_back(n);
    }
};
extern Names<Buffer> g_buffers;
extern Names<Texture> g_textures;
extern Names<Renderbuffer> g_renderbuffers;
extern Names<Framebuffer> g_framebuffers;
extern Names<SamplerObj> g_samplers;
extern Names<VertexArray> g_vertexArrays;
extern Names<Shader> g_shaders;    // shaders and programs share one name space in GL;
extern Names<Program> g_programs;  // here each has its own, which no caller can tell apart
extern Names<Query> g_queries;

// ------------------------------------------------------------------ framebuffer 0
extern Image* g_backbuffer;  // framebuffer 0's colour (null until sized)
void resizeBackbuffer(uint32_t w, uint32_t h);

// ------------------------------------------------------------------ draws (glmtl_draw.mm)
void endRendering();  // ends the render pass, if any
bool renderingActive();
id<MTLRenderCommandEncoder> renderEncoder();
bool renderingInto(const Image* img);
void beforeSubmit();  // ends what is open
void afterSubmit();   // the next command buffer starts with nothing bound
// A rectangle of `src` drawn into `dst` by a pass of its own. Pixels; the source
// rectangle may run backwards to flip. `resolve`: src is multisampled.
void drawImage(id<MTLTexture> src, id<MTLTexture> dstColor, id<MTLTexture> dstDepth, uint32_t dstLevel, uint32_t dstW, uint32_t dstH,
               const float dstRect[4], const float srcRect[4], bool linear, bool resolve, bool load);
// Ends a command buffer's picture: framebuffer 0 into the drawable, upright.
void drawToDrawable(id<MTLTexture> drawable, Image* src, bool linear);
void destroyDrawObjects();

// ------------------------------------------------------------------ objects (glmtl_objects.mm)
bool realizeTexture(Texture* t);
void realizePending();  // makes the images of textures still holding uploads
void destroyBuffer(Buffer* b);
void bufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
void bufferStorage(GLenum target, GLsizeiptr size, const void* data, GLbitfield flags);
void bufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data);
void* mapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
GLboolean unmapBuffer(GLenum target);
void texImage2D(GLint level, GLint ifmt, GLsizei w, GLsizei h, GLenum format, GLenum type, const void* pixels, bool compressed,
                GLsizei compressedBytes);
void texSubImage2D(GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, const void* pixels, bool compressed,
                   GLsizei compressedBytes);
void texParameter(GLenum pname, GLint i, float f, bool isFloat);
void generateMipmap();
void deleteTexture(GLuint n);
// What sampling texture `tex` with sampler object `smp` binds: a black texture
// when GL would call it incomplete.
void textureBinding(GLuint tex, GLuint smp, id<MTLTexture> __strong* outTex, id<MTLSamplerState> __strong* outSampler);
id<MTLSamplerState> utilitySampler(bool linear);
void samplerParameter(GLuint n, GLenum pname, GLint i, float f, bool isFloat);
void renderbufferStorage(GLsizei samples, GLenum ifmt, GLsizei w, GLsizei h);
void deleteRenderbuffer(GLuint n);
Image* attachmentImage(const Attachment& a, uint32_t* level);
Image* readImage(GLuint fbo, bool depth, uint32_t* level);
GLenum checkFramebuffer(GLuint fbo);
void readPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void* pixels);
void blitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask,
                     GLenum filter);
id<MTLBuffer> visibilityBuffer();  // null until a query has begun
void beginQueryPiece();
void endQueryPiece();
void beginQuery(GLuint id);
void endQuery();
GLuint queryResult(GLuint id, bool available);
void deleteQuery(GLuint id);
void queriesSegmentStart();
GLsync fenceSync();
GLenum clientWaitSync(GLsync s, GLbitfield flags, GLuint64 timeout);
void deleteSync(GLsync s);
void destroyAllObjects();

// ------------------------------------------------------------------ shaders (glmtl_shader.mm)
bool linkProgram(Program* p);
// GL_KHR_parallel_shader_compile: glLinkProgram hands the compile to a worker
// thread; anything that needs the program waits for it (finishLink).
void finishLink(Program* p);
bool linkDone(const Program* p);
void setCompileThreads(GLuint n);
void programUniform(Program* p, GLint loc, int comps, GLsizei count, const void* data, bool integer);
bool programBinary(Program* p, std::vector<uint8_t>& out);
bool loadProgramBinary(Program* p, const void* data, size_t len);
void destroyProgramObjects(Program* p);
void shaderShutdown();

}  // namespace glmtl

#endif
