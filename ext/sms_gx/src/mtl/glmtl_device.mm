// glmtl: the device, command segments, memory rings, images and the layer.
#include "glmtl.h"
#include "glmtl_impl.h"

#include <TargetConditionals.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>

#ifdef SMS_GX_HAVE_SDL2
#include <SDL.h>
#include <SDL_metal.h>
#endif

extern "C" void* objc_autoreleasePoolPush(void);
extern "C" void objc_autoreleasePoolPop(void*);

#if TARGET_OS_IPHONE
// The game's clock follows the screen (host/displayclock.h): it hears of each refresh, and of each frame drawn.
#import <QuartzCore/QuartzCore.h>
#include <time.h>
extern "C" void colo_display_refresh(int64_t t);
extern "C" void colo_display_frame_done(int64_t t, double want);
extern "C" int colo_display_following(void);
extern "C" int colo_fps(void);

// CACurrentMediaTime's seconds in CLOCK_MONOTONIC's nanoseconds, which count the device's sleep too
static int64_t monotonicAt(double media) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec - int64_t((CACurrentMediaTime() - media) * 1e9);
}

@interface OrreScreenClock : NSObject
@end
@implementation OrreScreenClock {
    int _rate;
}
- (void)refresh:(CADisplayLink*)link {
    colo_display_refresh(monotonicAt(link.timestamp));
    [self ask:link];
}
// a 120 Hz screen's rate goes by what is asked of it
- (void)ask:(CADisplayLink*)link {
    const int rate = colo_fps() >= 120 ? 120 : 60;
    if (rate == _rate) return;
    _rate = rate;
    link.preferredFrameRateRange = CAFrameRateRangeMake(60, rate, rate);
}
- (void)run {
    @autoreleasepool {
        CADisplayLink* link = [CADisplayLink displayLinkWithTarget:self selector:@selector(refresh:)];
        [self ask:link];
        [link addToRunLoop:NSRunLoop.currentRunLoop forMode:NSDefaultRunLoopMode];
        [NSRunLoop.currentRunLoop run];
    }
}
+ (void)start {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSThread* t = [[NSThread alloc] initWithTarget:[OrreScreenClock new] selector:@selector(run) object:nil];
        t.name = @"Orre screen clock";
        t.qualityOfService = NSQualityOfServiceUserInteractive;
        [t start];
    });
}
@end
#endif

namespace glmtl {

Device D;
Ring g_staging, g_dynamic;
Stats g_stats;
Image* g_backbuffer = nullptr;

double now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

namespace {

bool s_active = false;

// ------------------------------------------------------------------ segments
id<MTLCommandBuffer> s_main = nil, s_upload = nil;
id<MTLBlitCommandEncoder> s_mainBlit = nil, s_uploadBlit = nil;
struct InFlight {
    uint64_t serial;
    id<MTLCommandBuffer> cb;
};
std::deque<InFlight> s_inFlight;

// ------------------------------------------------------------------ the layer
#ifdef SMS_GX_HAVE_SDL2
SDL_MetalView s_view = nullptr;
#endif
CAMetalLayer* s_layer = nil;
int s_vsync = 0;
uint32_t s_wantW = 0, s_wantH = 0;
uint32_t s_presents = 0;
enum { kFramesMax = 4 };
uint32_t s_frames = 2;  // frames in flight (SMS_VK_FRAMES, as with Vulkan)
uint64_t s_frameSerial[kFramesMax] = {};
uint32_t s_frame = 0;
// Presents the compositor has not shown yet. With vsync off, nextDrawable waits
// for the compositor to let a drawable go, which would hold the game to its pace
// (docs/VULKAN.md in the SMS port, from MoltenVK): while one is unshown, the
// frame is drawn but not presented, as Apple's OpenGL drops the frames the
// compositor has no time for. At 60 fps a frame is often still unshown when the
// next is ready: stopping at one dropped a fifth of all frames, on an M4 at 120 Hz,
// and three of them made more late frames than two, of the layer's three drawables.
enum { kUnshownMax = 2 };
std::atomic<int> s_unshown{0};
std::atomic<double> s_gpuSeconds{0};
std::atomic<uint32_t> s_droppedFrames{0};
void* s_pool = nullptr;  // the GL thread's autorelease pool, a frame long

bool envTrue(const char* name) {
    const char* e = getenv(name);
    return e && *e && strcmp(e, "0") != 0;
}

void applyVsync() {
#if !TARGET_OS_IPHONE  // (an iPhone's layer always waits for the display)
    if (s_layer) s_layer.displaySyncEnabled = s_vsync != 0;
#endif
}

}  // namespace

// ------------------------------------------------------------------ serials
uint64_t pollCompleted() {
    while (!s_inFlight.empty()) {
        const InFlight& f = s_inFlight.front();
        const MTLCommandBufferStatus st = f.cb.status;
        if (st < MTLCommandBufferStatusCompleted) break;
        if (st == MTLCommandBufferStatusError) {
            static int told = 0;
            if (told++ < 8) logmsg("Metal: a command buffer failed: %s", f.cb.error.localizedDescription.UTF8String);
        }
        else if (f.cb.GPUEndTime > f.cb.GPUStartTime)  // (only this thread adds to it)
            s_gpuSeconds.store(s_gpuSeconds.load(std::memory_order_relaxed) + (f.cb.GPUEndTime - f.cb.GPUStartTime), std::memory_order_relaxed);
        D.completed = f.serial;
        s_inFlight.pop_front();
    }
    return D.completed;
}

bool serialDone(uint64_t serial) { return serial <= D.completed || serial <= pollCompleted(); }

void waitSerial(uint64_t serial) {
    if (serial == 0 || serial <= D.completed) return;
    if (serial > D.submitted) submit();
    const double t0 = now();
    for (const InFlight& f : s_inFlight)
        if (f.serial >= serial) {
            [f.cb waitUntilCompleted];
            break;
        }
    g_stats.waitSeconds += now() - t0;
    pollCompleted();
}

id<MTLCommandBuffer> mainCmd() {
    if (!s_main) s_main = [D.queue commandBuffer];
    return s_main;
}

id<MTLBlitCommandEncoder> mainBlit() {
    if (renderingActive()) endRendering();
    if (!s_mainBlit) s_mainBlit = [mainCmd() blitCommandEncoder];
    return s_mainBlit;
}

void endMainBlit() {
    if (!s_mainBlit) return;
    [s_mainBlit endEncoding];
    s_mainBlit = nil;
}

id<MTLBlitCommandEncoder> uploadBlit() {
    if (!s_upload) s_upload = [D.queue commandBuffer];
    if (!s_uploadBlit) s_uploadBlit = [s_upload blitCommandEncoder];
    return s_uploadBlit;
}

void submit() {
    beforeSubmit();
    endMainBlit();
    if (s_uploadBlit) {
        [s_uploadBlit endEncoding];
        s_uploadBlit = nil;
    }
    if (s_upload) {
        [s_upload commit];
        s_upload = nil;
    }
    const uint64_t serial = currentSerial();
    id<MTLCommandBuffer> cb = mainCmd();  // (an empty one when nothing was recorded: the serial still ends)
    [cb commit];
    s_inFlight.push_back(InFlight{serial, cb});
    s_main = nil;
    D.submitted = serial;
    g_stats.submits++;
    afterSubmit();
    pollCompleted();
}

// ------------------------------------------------------------------ rings
RingAlloc Ring::alloc(size_t bytes, size_t align) {
    align = std::max<size_t>(align, 16);
    if (cur >= 0) {
        Block& b = blocks[size_t(cur)];
        const size_t at = (b.used + align - 1) / align * align;
        if (at + bytes <= b.size) {
            b.used = at + bytes;
            b.serial = currentSerial();
            return RingAlloc{b.buf, at, b.map + at};
        }
    }
    pollCompleted();
    for (size_t i = 0; i < blocks.size(); i++) {
        Block& b = blocks[i];
        if (int(i) == cur || b.size < bytes || b.serial > D.completed) continue;
        cur = int(i);
        b.used = bytes;
        b.serial = currentSerial();
        return RingAlloc{b.buf, 0, b.map};
    }
    Block b;
    b.size = std::max(blockSize, bytes);
    b.buf = [D.dev newBufferWithLength:b.size options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined |
                                                      MTLResourceHazardTrackingModeUntracked];
    if (!b.buf) {
        logmsg("Metal: could not make a %zu KiB buffer", b.size >> 10);
        abort();
    }
    b.map = static_cast<uint8_t*>(b.buf.contents);
    b.used = bytes;
    b.serial = currentSerial();
    blocks.push_back(b);
    cur = int(blocks.size()) - 1;
    return RingAlloc{b.buf, 0, b.map};
}

void Ring::destroy() {
    blocks.clear();
    cur = -1;
}

// ------------------------------------------------------------------ images
Image* createImage(MTLPixelFormat fmt, uint32_t w, uint32_t h, uint32_t levels, uint32_t samples, bool attachment, bool opaque) {
    MTLTextureDescriptor* d = [[MTLTextureDescriptor alloc] init];
    d.textureType = samples > 1 ? MTLTextureType2DMultisample : MTLTextureType2D;
    d.pixelFormat = fmt;
    d.width = w;
    d.height = h;
    d.mipmapLevelCount = levels;
    d.sampleCount = samples;
    d.storageMode = MTLStorageModePrivate;
    d.usage = MTLTextureUsageShaderRead | (attachment ? MTLTextureUsageRenderTarget : 0);
    if (opaque) d.swizzle = MTLTextureSwizzleChannelsMake(MTLTextureSwizzleRed, MTLTextureSwizzleGreen, MTLTextureSwizzleBlue, MTLTextureSwizzleOne);
    id<MTLTexture> t = [D.dev newTextureWithDescriptor:d];
    if (!t) {
        logmsg("Metal: could not make a %ux%u texture (format %d, %u levels, %u samples)", w, h, int(fmt), levels, samples);
        return nullptr;
    }
    Image* img = new Image();
    img->tex = t;
    img->format = fmt;
    img->w = w;
    img->h = h;
    img->levels = levels;
    img->samples = samples;
    return img;
}

void destroyImage(Image* img) {
    if (!img) return;
    if (renderingInto(img)) endRendering();
    delete img;  // (what a command buffer still uses, it keeps alive)
}

id<MTLTexture> imageView(Image* img, uint32_t base, uint32_t count) {
    if (base == 0 && count == img->levels) return img->tex;
    const uint32_t key = base << 8 | count;
    auto it = img->views.find(key);
    if (it != img->views.end()) return it->second;
    id<MTLTexture> v = [img->tex newTextureViewWithPixelFormat:img->format textureType:MTLTextureType2D
                                                        levels:NSMakeRange(base, count) slices:NSMakeRange(0, 1)];
    img->views[key] = v;
    return v;
}

void resizeBackbuffer(uint32_t w, uint32_t h) {
    if (g_backbuffer && g_backbuffer->w == w && g_backbuffer->h == h) return;
    if (renderingActive()) endRendering();
    destroyImage(g_backbuffer);
    g_backbuffer = createImage(MTLPixelFormatRGBA8Unorm, w, h, 1, 1, true);
}

// ------------------------------------------------------------------ the device
bool init(const InitInfo& info) {
    if (s_active) return true;
    @autoreleasepool {
        D = Device();
        D.dev = MTLCreateSystemDefaultDevice();
        if (!D.dev) {
            logmsg("Metal: no device");
            return false;
        }
        D.queue = [D.dev newCommandQueueWithMaxCommandBufferCount:64];
        if (!D.queue) {
            logmsg("Metal: no command queue");
            return false;
        }
        snprintf(D.name, sizeof D.name, "%s", D.dev.name.UTF8String);
        D.unified = D.dev.hasUnifiedMemory;
        if (@available(macOS 11.0, iOS 16.4, *)) D.bc = D.dev.supportsBCTextureCompression;
        for (uint32_t n : {8u, 4u, 2u})
            if ([D.dev supportsTextureSampleCount:n]) {
                D.maxSamples = n;
                break;
            }
        g_staging.blockSize = size_t(16) << 20;
        g_dynamic.blockSize = size_t(4) << 20;
        if (const char* e = getenv("SMS_VK_FRAMES")) s_frames = uint32_t(std::max(1, std::min(int(kFramesMax), atoi(e))));
        s_vsync = info.vsync;
#ifdef SMS_GX_HAVE_SDL2
        if (info.sdlWindow) {
            s_view = SDL_Metal_CreateView(static_cast<SDL_Window*>(info.sdlWindow));
            if (!s_view) {
                logmsg("Metal: no view on the window: %s", SDL_GetError());
                return false;
            }
            s_layer = (__bridge CAMetalLayer*)SDL_Metal_GetLayer(s_view);
            s_layer.device = D.dev;
            s_layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            s_layer.framebufferOnly = YES;
            s_layer.maximumDrawableCount = 3;
            // the game's colours are sRGB's: without this they would go to a wide-gamut screen as they are
            CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            s_layer.colorspace = srgb;
            CGColorSpaceRelease(srgb);
            applyVsync();
#if TARGET_OS_IPHONE
            [OrreScreenClock start];
#endif
        }
#endif
        s_active = true;
        logmsg("Metal: %s, %s memory, %s, up to %ux MSAA", D.name, D.unified ? "unified" : "discrete",
               D.bc ? "BC textures" : "no BC textures", D.maxSamples);
    }
    return true;
}

void shutdown() {
    if (!s_active) return;
    @autoreleasepool {
        submit();
        waitSerial(D.submitted);
        shaderShutdown();
        destroyAllObjects();
        destroyDrawObjects();
        destroyImage(g_backbuffer);
        g_backbuffer = nullptr;
        g_staging.destroy();
        g_dynamic.destroy();
        s_inFlight.clear();
        s_layer = nil;
#ifdef SMS_GX_HAVE_SDL2
        if (s_view) SDL_Metal_DestroyView(s_view);
        s_view = nullptr;
#endif
        D = Device();
    }
    s_active = false;
}

bool active() { return s_active; }
const char* deviceName() { return D.name; }

void setDefaultFramebufferSize(int w, int h) {
    if (w < 1 || h < 1) return;
    s_wantW = uint32_t(w);
    s_wantH = uint32_t(h);
    resizeBackbuffer(s_wantW, s_wantH);
}

double gpuSeconds() { return s_gpuSeconds.load(std::memory_order_relaxed); }
uint32_t droppedFrames() { return s_droppedFrames.load(std::memory_order_relaxed); }

void setSwapInterval(int vsync) {
    s_vsync = vsync;
    applyVsync();
}

static void statsFrame() {
    static int on = -1;
    if (on < 0) on = envTrue("SMS_GX_STATS");
    g_stats.frames++;
    if (!on || g_stats.frames < 300) return;
    logmsg("Metal: %u frames, %u dropped, %u submits, %u draws, %u render passes, %u pipelines (%.1f ms), waited %.1f ms", g_stats.frames,
           g_stats.dropped, g_stats.submits, g_stats.draws, g_stats.renderPasses, g_stats.pipelines, g_stats.pipelineSeconds * 1000.0,
           g_stats.waitSeconds * 1000.0);
    g_stats = Stats();
}

void present() {
    if (!s_active) return;
    s_presents++;
    statsFrame();
    realizePending();
    if (s_layer && g_backbuffer) {
        const bool off = s_vsync == 0;
        static double lastPresent = 0;
        const double now = CACurrentMediaTime();
#if TARGET_OS_IPHONE  // (a frame that has a refresh of its own is not left out)
        const int unshownMax = colo_display_following() ? kUnshownMax + 1 : kUnshownMax;
#else
        const int unshownMax = kUnshownMax;
#endif
        if (off && s_unshown.load() >= unshownMax && now - lastPresent < 0.05) {
            g_stats.dropped++;
            s_droppedFrames++;
        } else {
            if (renderingActive()) endRendering();
            if (s_layer.drawableSize.width != s_wantW || s_layer.drawableSize.height != s_wantH)
                s_layer.drawableSize = CGSizeMake(s_wantW, s_wantH);
            id<CAMetalDrawable> drawable = [s_layer nextDrawable];
            if (drawable) {
                endMainBlit();
                drawToDrawable(drawable.texture, g_backbuffer, g_backbuffer->w != drawable.texture.width ||
                                                                   g_backbuffer->h != drawable.texture.height);
#if !TARGET_OS_SIMULATOR   /* (whose Metal does not say when a frame was shown) */
                s_unshown++;
                [drawable addPresentedHandler:^(id<MTLDrawable>) { s_unshown--; }];
#endif
                [mainCmd() presentDrawable:drawable];
#if TARGET_OS_IPHONE
                [mainCmd() addCompletedHandler:^(id<MTLCommandBuffer> cb) {
                    if (cb.GPUEndTime > 0) colo_display_frame_done(monotonicAt(cb.GPUEndTime), 0.45);
                }];
#endif
                lastPresent = now;
            }
        }
    }
    submit();
    s_frameSerial[s_frame] = D.submitted;
    s_frame = (s_frame + 1) % s_frames;
    waitSerial(s_frameSerial[s_frame]);
    // what a frame autoreleased (encoders, command buffers, descriptors) goes here
    if (s_pool) objc_autoreleasePoolPop(s_pool);
    s_pool = objc_autoreleasePoolPush();
}

}  // namespace glmtl
