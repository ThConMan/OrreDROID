// glvk: instance, device, command segments, memory rings, images and the
// swapchain.
#include "glvk.h"
#include "glvk_impl.h"
#include "sms_gx/gx_pc.h"

#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <chrono>
#include <deque>
#include <string>
#include <thread>

#ifdef SMS_GX_HAVE_SDL2
#include <SDL.h>
#include <SDL_vulkan.h>
#endif
#ifndef _WIN32
#include <dlfcn.h>
#include <unistd.h>
#endif
#ifdef __ANDROID__
#include <SDL_syswm.h>
#include <vulkan/vulkan_android.h>
#endif

namespace gx {
std::string userCacheDir();
}

namespace glvk {

Device D;
Ring g_staging, g_dynamic;
Stats g_stats;
uint32_t g_segmentPasses = 0;

double now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
Image* g_backbuffer = nullptr;

namespace {

bool s_active = false;

// ------------------------------------------------------------------ segments
struct Segment {
    VkCommandPool pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorPool> descriptorPools;
    uint32_t descriptorSetsUsed = 0;
    VkCommandBuffer upload = VK_NULL_HANDLE, main = VK_NULL_HANDLE;
    uint64_t serial = 0;
    bool uploadBegun = false;
    double sent = 0;                // when it was submitted, and what it holds, for deviceLost
    uint32_t draws = 0, passes = 0;
};
std::vector<Segment*> s_idle;
std::deque<Segment*> s_busy;
Segment* s_cur = nullptr;

void destroySegment(Segment* s) {
    for (VkDescriptorPool pool : s->descriptorPools) vkDestroyDescriptorPool(D.dev, pool, nullptr);
    vkDestroyCommandPool(D.dev, s->pool, nullptr);
    delete s;
}

struct Garbage {
    uint64_t serial;
    std::function<void()> fn;
};
std::deque<Garbage> s_garbage;

// ------------------------------------------------------------------ swapchain
enum { kFramesMax = 4 };
struct Swapchain {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR handle = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D extent{0, 0};
    std::vector<VkImage> images;
    std::vector<VkSemaphore> renderDone;
    VkSemaphore acquire[kFramesMax] = {};
    uint64_t frameSerial[kFramesMax] = {};
    uint32_t frame = 0, frames = 2;
    int vsync = 0;
    bool immediate = false;  // present mode immediate (vsync off)
    uint32_t unshown = 0;    // presents the compositor has not shown yet (displayTiming)
    uint32_t unshownMax = 0; // presents left unshown before frames are dropped
    uint32_t clean = 0;      // presents since one waited for a drawable
    double lastPresent = 0;
    bool dirty = false;
    bool blitDst = true;
    void* window = nullptr;
};
Swapchain s_sc;
uint32_t s_wantW = 0, s_wantH = 0;  // setDefaultFramebufferSize
uint64_t s_headlessFrames[kFramesMax] = {};
uint32_t s_headlessFrame = 0;
uint32_t s_presents = 0;

bool envTrue(const char* name) {
    const char* v = getenv(name);
    return v && *v && strcmp(v, "0") != 0;
}

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data,
                                             void*) {
    static int count = 0;
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT && count < 400) {
        count++;
        logmsg("Vulkan validation: %s", data->pMessage);
    }
    return VK_FALSE;
}

// VkPhysicalDevicePortabilitySubsetFeaturesKHR (vulkan_beta.h, which volk is
// not built with): what MoltenVK leaves out.
struct PortabilityFeatures {
    VkStructureType sType;
    void* pNext;
    VkBool32 constantAlphaColorBlendFactors, events, imageViewFormatReinterpretation, imageViewFormatSwizzle,
        imageView2DOn3DImage, multisampleArrayImage, mutableComparisonSamplers, pointPolygons, samplerMipLodBias,
        separateStencilMaskRef, shaderSampleRateInterpolationFunctions, tessellationIsolines, tessellationPointMode,
        triangleFans, vertexAttributeAccessBeyondStride;
};
const VkStructureType kPortabilityFeaturesType = VkStructureType(1000163000);

std::string s_libPath;
bool s_libPathSet = false;

bool hasExtension(const std::vector<VkExtensionProperties>& list, const char* name) {
    for (const VkExtensionProperties& e : list)
        if (!strcmp(e.extensionName, name)) return true;
    return false;
}

}  // namespace

VmaAllocationCreateInfo hostBufferAllocInfo(bool readback) {
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | (readback ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT
                                                             : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
    if (readback) aci.preferredFlags = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    else aci.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    return aci;
}

#ifdef __ANDROID__
// the app's own driver: see init()
constexpr int kSettled = 300;
bool s_ownDriver = false;     // this instance is on it
bool s_ownStarting = false;
int s_ownShown = 0;

void driverState(const char* text) {
    const char* path = getenv("SMS_VK_DRIVER_STATE");
    if (!path || !*path) return;
    if (FILE* f = fopen(path, "w")) {
        fputs(text, f);
        fflush(f);
        fsync(fileno(f));  // it may be the phone that goes down
        fclose(f);
    }
}

#endif

namespace {

bool fileExists(const std::string& p) {
#ifdef _WIN32
    FILE* f = fopen(p.c_str(), "rb");
    if (f) fclose(f);
    return f != nullptr;
#else
    return access(p.c_str(), R_OK) == 0;
#endif
}

void beginSegment() {
    Segment* s = nullptr;
    pollCompleted();
    while (!s_busy.empty() && s_busy.front()->serial <= D.completed) {
        s_idle.push_back(s_busy.front());
        s_busy.pop_front();
    }
    if (s_idle.empty() && s_busy.size() >= 64) {  // bound the command memory: wait for the oldest
        waitSerial(s_busy.front()->serial);
        s_idle.push_back(s_busy.front());
        s_busy.pop_front();
    }
    if (!s_idle.empty()) {
        s = s_idle.back();
        s_idle.pop_back();
        vkResetCommandPool(D.dev, s->pool, 0);
        for (VkDescriptorPool pool : s->descriptorPools) {
            const VkResult r = vkResetDescriptorPool(D.dev, pool, 0);
            if (r != VK_SUCCESS) fatal("could not reset a Vulkan descriptor pool (%d)", int(r));
        }
    } else {
        s = new Segment;
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pci.queueFamilyIndex = D.queueFamily;
        vkCreateCommandPool(D.dev, &pci, nullptr, &s->pool);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = s->pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 2;
        VkCommandBuffer cbs[2];
        vkAllocateCommandBuffers(D.dev, &ai, cbs);
        s->upload = cbs[0];
        s->main = cbs[1];
    }
    s->uploadBegun = false;
    s->descriptorSetsUsed = 0;
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(s->main, &bi);
    s_cur = s;
    onSegmentStart();
}

void flushRings() {
    for (Ring* r : {&g_staging, &g_dynamic})
        for (Ring::Block& b : r->blocks)
            if (b.serial == currentSerial()) vmaFlushAllocation(D.vma, b.alloc, 0, b.used);
}

// ---- what has finished
// A timeline semaphore counts the submits as they finish. Without one (D.oldFences) each submit has a fence: they
// signal in the order of the submits. FrameWatch's thread waits on them too, so a fence isn't reset while it may be.
struct FenceLine {
    std::mutex mu;
    std::deque<std::pair<uint64_t, VkFence>> busy;
    std::vector<VkFence> idle, limbo;  // limbo: signalled while something waited
    uint64_t done = 0;
    int waiting = 0;
};
FenceLine s_fences;

VkFence fenceFor(uint64_t serial) {
    std::lock_guard<std::mutex> lk(s_fences.mu);
    VkFence f = VK_NULL_HANDLE;
    if (!s_fences.idle.empty()) {
        f = s_fences.idle.back();
        s_fences.idle.pop_back();
        vkResetFences(D.dev, 1, &f);
    } else {
        VkFenceCreateInfo ci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        const VkResult r = vkCreateFence(D.dev, &ci, nullptr, &f);
        if (r != VK_SUCCESS) fatal("could not make a Vulkan fence (%d)", int(r));
    }
    s_fences.busy.emplace_back(serial, f);
    return f;
}

bool finishedCount(uint64_t* v) {
    if (!D.oldFences) return D.getSemaphoreCounterValue(D.dev, D.timeline, v) == VK_SUCCESS;
    std::lock_guard<std::mutex> lk(s_fences.mu);
    while (!s_fences.busy.empty() && vkGetFenceStatus(D.dev, s_fences.busy.front().second) == VK_SUCCESS) {
        s_fences.done = s_fences.busy.front().first;
        (s_fences.waiting ? s_fences.limbo : s_fences.idle).push_back(s_fences.busy.front().second);
        s_fences.busy.pop_front();
    }
    *v = s_fences.done;
    return true;
}

VkResult waitFinished(uint64_t serial, uint64_t ns) {
    if (!D.oldFences) {
        VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
        wi.semaphoreCount = 1;
        wi.pSemaphores = &D.timeline;
        wi.pValues = &serial;
        return D.waitSemaphores(D.dev, &wi, ns);
    }
    VkFence f = VK_NULL_HANDLE;
    {
        std::lock_guard<std::mutex> lk(s_fences.mu);
        for (const auto& b : s_fences.busy)
            if (b.first >= serial) {
                f = b.second;
                break;
            }
        if (!f) return VK_SUCCESS;
        s_fences.waiting++;
    }
    const VkResult r = vkWaitForFences(D.dev, 1, &f, VK_TRUE, ns);
    std::lock_guard<std::mutex> lk(s_fences.mu);
    if (--s_fences.waiting == 0) {
        s_fences.idle.insert(s_fences.idle.end(), s_fences.limbo.begin(), s_fences.limbo.end());
        s_fences.limbo.clear();
    }
    return r;
}

void destroyFences() {  // the device is idle
    for (const auto& b : s_fences.busy) vkDestroyFence(D.dev, b.second, nullptr);
    for (VkFence f : s_fences.idle) vkDestroyFence(D.dev, f, nullptr);
    for (VkFence f : s_fences.limbo) vkDestroyFence(D.dev, f, nullptr);
    s_fences.busy.clear();
    s_fences.idle.clear();
    s_fences.limbo.clear();
    s_fences.done = 0;
}

// Ends and submits the segment's command buffers, signalling the next serial
// (and `signal`, after waiting for `wait`, for presenting).
uint32_t s_drawsSinceSubmit = 0;
double s_swapchainMade = 0;  // when the swapchain was last made
uint32_t s_flushDraws = 0;  // SMS_VK_FLUSH_DRAWS (0: only at fences and presents)

void submitSegment(VkSemaphore wait, VkPipelineStageFlags waitStage, VkSemaphore signal) {
    const double t0 = now();
    s_cur->draws = s_drawsSinceSubmit;
    s_cur->passes = g_segmentPasses;
    s_drawsSinceSubmit = g_segmentPasses = 0;
    beforeSubmit();
    flushRings();
    // copies into pixel pack buffers are read on the CPU once the serial passes
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(s_cur->main, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0,
                         nullptr, 0, nullptr);
    vkEndCommandBuffer(s_cur->main);
    VkCommandBuffer cbs[2];
    uint32_t n = 0;
    if (s_cur->uploadBegun) {
        vkEndCommandBuffer(s_cur->upload);
        cbs[n++] = s_cur->upload;
    }
    cbs[n++] = s_cur->main;
    const uint64_t serial = D.submitted + 1;
    VkSemaphore signals[2] = {D.timeline, signal};
    uint64_t signalValues[2] = {serial, 0};
    uint64_t waitValues[1] = {0};
    VkTimelineSemaphoreSubmitInfo ti{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    ti.waitSemaphoreValueCount = wait ? 1 : 0;
    ti.pWaitSemaphoreValues = waitValues;
    ti.signalSemaphoreValueCount = signal ? 2 : 1;
    ti.pSignalSemaphoreValues = signalValues;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    if (!D.oldFences) si.pNext = &ti;
    si.waitSemaphoreCount = wait ? 1 : 0;
    si.pWaitSemaphores = &wait;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = n;
    si.pCommandBuffers = cbs;
    si.signalSemaphoreCount = signal ? 2 : 1;
    si.pSignalSemaphores = signals;
    if (D.oldFences) {
        si.signalSemaphoreCount = signal ? 1 : 0;
        si.pSignalSemaphores = &signal;
    }
    VkResult r;
    {
        Busy busy("vkQueueSubmit");
        r = vkQueueSubmit(D.queue, 1, &si, D.oldFences ? fenceFor(serial) : VK_NULL_HANDLE);
    }
    // SMS_TEST_DEVICE_LOST=n (a test aid): the nth submit is taken as the device lost, as a driver reset leaves it
    static const long s_testLost = getenv("SMS_TEST_DEVICE_LOST") ? atol(getenv("SMS_TEST_DEVICE_LOST")) : 0;
    static long s_submits = 0;
    if (s_testLost > 0 && ++s_submits == s_testLost) r = VK_ERROR_DEVICE_LOST;
    if (r != VK_SUCCESS) {
        logmsg("Vulkan: vkQueueSubmit failed (%d)%s", int(r), r == VK_ERROR_DEVICE_LOST ? ": the device was lost" : "");
        if (r == VK_ERROR_DEVICE_LOST) deviceLost("vkQueueSubmit");
    }
    D.submitted = serial;
    s_cur->serial = serial;
    s_cur->sent = now();
    s_busy.push_back(s_cur);
    s_cur = nullptr;
    beginSegment();
    collectGarbage();
    g_stats.submits++;
    g_stats.submitSeconds += now() - t0;
}

// ------------------------------------------------------------------ pipeline cache file
void loadPipelineCache() {
    std::vector<uint8_t> data;
    const std::string dir = gx::userCacheDir();
    if (!dir.empty() && !(getenv("SMS_GX_SHADER_CACHE") && !strcmp(getenv("SMS_GX_SHADER_CACHE"), "0"))) {
        char name[160];
        snprintf(name, sizeof name, "/vk-pipelines-%04x-%04x-%08x-%d.bin", D.props.vendorID, D.props.deviceID,
                 D.props.driverVersion, int(sizeof(void*) * 8));
        D.pipelineCachePath = dir + name;
        if (FILE* f = fopen(D.pipelineCachePath.c_str(), "rb")) {
            fseek(f, 0, SEEK_END);
            long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (n > 32 && n < (256L << 20)) {
                data.resize(size_t(n));
                if (fread(data.data(), 1, data.size(), f) != data.size()) data.clear();
            }
            fclose(f);
        }
        // the header names the device and driver; a mismatch would be ignored
        // by the driver anyway, but checking spares it the work
        if (data.size() > 32) {
            uint32_t vendor, device;
            memcpy(&vendor, &data[8], 4);
            memcpy(&device, &data[12], 4);
            if (vendor != D.props.vendorID || device != D.props.deviceID || memcmp(&data[16], D.props.pipelineCacheUUID, VK_UUID_SIZE))
                data.clear();
        }
    }
    VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    ci.initialDataSize = data.size();
    ci.pInitialData = data.empty() ? nullptr : data.data();
    if (vkCreatePipelineCache(D.dev, &ci, nullptr, &D.pipelineCache) != VK_SUCCESS) {
        ci.initialDataSize = 0;
        ci.pInitialData = nullptr;
        vkCreatePipelineCache(D.dev, &ci, nullptr, &D.pipelineCache);
        data.clear();
    }
    D.pipelineCacheSavedSize = data.size();
    if (!D.pipelineCachePath.empty())
        logmsg("Vulkan pipeline cache: %s (%zu KiB)", D.pipelineCachePath.c_str(), data.size() / 1024);
}

// Pipelines built, and how many there were when the cache was last saved.
// Asking the driver for the cache serialises all of it (about 3 ms for 5 MB on
// NVIDIA, inside a present), so it is saved only at shutdown and when asked
// (savePipelineCacheSoon: a pause menu, a stage loading), never in play, and
// only when something was built since.
std::atomic<uint32_t> s_pipelinesBuilt{0};
uint32_t s_pipelinesSaved = 0;
std::atomic<bool> s_saveSoon{false};

std::mutex s_cacheSaveMu;

// (never destroyed, as the compile threads' own: glvk_shader.cpp)
std::mutex& s_turnMu = *new std::mutex;
std::condition_variable& s_turnCv = *new std::condition_variable;
bool s_turnTaken = false;
int s_turnDraws = 0;  // draws waiting for theirs

void savePipelineCache(bool force);
}  // namespace

PipelineTurn::PipelineTurn(bool draw) : on(D.onePipeline) {
    if (!on) return;
    std::unique_lock<std::mutex> lk(s_turnMu);
    if (draw) s_turnDraws++;
    s_turnCv.wait(lk, [&] { return !s_turnTaken && (draw || !s_turnDraws); });
    if (draw) s_turnDraws--;
    s_turnTaken = true;
}

PipelineTurn::~PipelineTurn() {
    if (!on) return;
    {
        std::lock_guard<std::mutex> lk(s_turnMu);
        s_turnTaken = false;
    }
    s_turnCv.notify_all();
}

namespace {
void savePipelineCache(bool force) {
    std::lock_guard<std::mutex> lk(s_cacheSaveMu);
    gx::glt::Spent spent(gx::glt::SPENT_CACHE);
    if (D.pipelineCachePath.empty() || !D.pipelineCache) return;
    const uint32_t built = s_pipelinesBuilt.load();
    if (!force && built == s_pipelinesSaved) return;
    s_pipelinesSaved = built;
    size_t size = 0;
    std::vector<uint8_t> data;
    {
        PipelineTurn turn(false);
        if (vkGetPipelineCacheData(D.dev, D.pipelineCache, &size, nullptr) != VK_SUCCESS) return;
        if (size <= D.pipelineCacheSavedSize) return;
        data.resize(size);
        if (vkGetPipelineCacheData(D.dev, D.pipelineCache, &size, data.data()) != VK_SUCCESS) return;
    }
    const std::string tmp = D.pipelineCachePath + ".tmp";
    if (FILE* f = fopen(tmp.c_str(), "wb")) {
        const bool ok = fwrite(data.data(), 1, size, f) == size;
        fclose(f);
        if (ok && rename(tmp.c_str(), D.pipelineCachePath.c_str()) == 0) {
            D.pipelineCacheSavedSize = size;
            logmsg("Vulkan pipeline cache saved (%zu KiB)", size / 1024);
        } else remove(tmp.c_str());
    }
}

// ------------------------------------------------------------------ swapchain
VkPresentModeKHR pickPresentMode(int vsync) {
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(D.phys, s_sc.surface, &n, nullptr);
    std::vector<VkPresentModeKHR> modes(n);
    vkGetPhysicalDeviceSurfacePresentModesKHR(D.phys, s_sc.surface, &n, modes.data());
    auto has = [&](VkPresentModeKHR m) { return std::find(modes.begin(), modes.end(), m) != modes.end(); };
    if (vsync == 0) {
        if (has(VK_PRESENT_MODE_IMMEDIATE_KHR)) return VK_PRESENT_MODE_IMMEDIATE_KHR;
        if (has(VK_PRESENT_MODE_MAILBOX_KHR)) return VK_PRESENT_MODE_MAILBOX_KHR;
    }
    if (vsync < 0 && has(VK_PRESENT_MODE_FIFO_RELAXED_KHR)) return VK_PRESENT_MODE_FIFO_RELAXED_KHR;
    return VK_PRESENT_MODE_FIFO_KHR;
}

// How many presents may wait to be shown before frames are dropped (vsync
// off, MoltenVK; see droppingFrame). Measured on an M4 at 120 Hz with 3
// images: the x86_64 build (MoltenVK under Rosetta) waits for a drawable in
// nextDrawable, on the CPU, past 5; the native arm64 build's GPU waits for it
// past 1 (where about half of all frames are still shown, some 350 a second).
uint32_t unshownLimit(uint32_t images) {
#if defined(__aarch64__)
    (void)images;
    return 1;
#else
    return images + 2;
#endif
}

// Android takes the window's surface away while the game is off the screen, and
// gives it another when it is back: the old one never shows a frame again
bool s_surfaceLost = false;

bool createSwapchain() {
    VkSurfaceCapabilitiesKHR caps;
    const VkResult asked = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(D.phys, s_sc.surface, &caps);
    if (asked == VK_ERROR_SURFACE_LOST_KHR) s_surfaceLost = true;
    if (asked != VK_SUCCESS) return false;
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu) {
        extent.width = s_wantW ? s_wantW : 640;
        extent.height = s_wantH ? s_wantH : 480;
    }
    extent.width = std::max(caps.minImageExtent.width, std::min(caps.maxImageExtent.width, extent.width));
    extent.height = std::max(caps.minImageExtent.height, std::min(caps.maxImageExtent.height, extent.height));
    if (extent.width == 0 || extent.height == 0) return false;  // minimised
    if (s_sc.format == VK_FORMAT_UNDEFINED) {
        uint32_t n = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(D.phys, s_sc.surface, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> fmts(n);
        vkGetPhysicalDeviceSurfaceFormatsKHR(D.phys, s_sc.surface, &n, fmts.data());
        s_sc.format = fmts.empty() ? VK_FORMAT_B8G8R8A8_UNORM : fmts[0].format;
        for (const VkSurfaceFormatKHR& f : fmts)  // GL's default framebuffer is not sRGB
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                s_sc.format = f.format;
                break;
            }
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(D.phys, s_sc.format, &fp);
        s_sc.blitDst = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) != 0;
        if (!s_sc.blitDst) logmsg("Vulkan: the swapchain format cannot be blitted to; the window shows black");
    }
    uint32_t count = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount) count = std::min(count, caps.maxImageCount);
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = s_sc.surface;
    ci.minImageCount = count;
    ci.imageFormat = s_sc.format;
    ci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                                                                                         : caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (VkCompositeAlphaFlagBitsKHR a : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                                          VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
        if (caps.supportedCompositeAlpha & a) {
            ci.compositeAlpha = a;
            break;
        }
    ci.presentMode = pickPresentMode(s_sc.vsync);
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = s_sc.handle;
    VkSwapchainKHR sc = VK_NULL_HANDLE;
    VkResult r;
    {
        Busy busy("vkCreateSwapchainKHR");
        r = vkCreateSwapchainKHR(D.dev, &ci, nullptr, &sc);
    }
    if (s_sc.handle) vkDestroySwapchainKHR(D.dev, s_sc.handle, nullptr);
    s_sc.handle = VK_NULL_HANDLE;
    for (VkSemaphore s : s_sc.renderDone) vkDestroySemaphore(D.dev, s, nullptr);
    s_sc.renderDone.clear();
    if (r != VK_SUCCESS) {
        logmsg("Vulkan: vkCreateSwapchainKHR failed (%d)", int(r));
        if (r == VK_ERROR_SURFACE_LOST_KHR) s_surfaceLost = true;
        return false;
    }
    s_sc.handle = sc;
    s_sc.extent = extent;
    s_sc.immediate = ci.presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR;
    s_sc.unshown = 0;
    s_sc.clean = 0;
    uint32_t n = 0;
    vkGetSwapchainImagesKHR(D.dev, sc, &n, nullptr);
    s_sc.images.resize(n);
    s_sc.unshownMax = unshownLimit(n);
    vkGetSwapchainImagesKHR(D.dev, sc, &n, s_sc.images.data());
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    s_sc.renderDone.resize(n);
    for (VkSemaphore& s : s_sc.renderDone) vkCreateSemaphore(D.dev, &si, nullptr, &s);
    static const char* const kModes[] = {"immediate", "mailbox", "fifo", "fifo relaxed"};
    logmsg("Vulkan swapchain %ux%u, %u images, present mode %s", extent.width, extent.height, n,
           int(ci.presentMode) < 4 ? kModes[ci.presentMode] : "?");
    s_sc.dirty = false;
    s_swapchainMade = now();
    return true;
}

// VK_SUBOPTIMAL_KHR: the picture is shown, though not in the best way. Android says so of every present while the
// screen is turned from the way its panel is built (a phone held sideways, an AYN Thor always), since the swapchain
// leaves the turning to the compositor (preTransform). Making the swapchain again changes nothing then, and doing it
// for every frame waited for the GPU each time and halved the frame rate. So only when the window's size has changed.
void suboptimal() {
#ifdef __ANDROID__
    // (the size is another process's to tell: asked four times a second, not twice a frame)
    static double asked = 0;
    if (now() - asked < 0.25) return;
    asked = now();
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(D.phys, s_sc.surface, &caps) == VK_SUCCESS &&
        (caps.currentExtent.width == 0xFFFFFFFFu ||
         (caps.currentExtent.width == s_sc.extent.width && caps.currentExtent.height == s_sc.extent.height)))
        return;
#endif
    s_sc.dirty = true;
}

void recreateSwapchain() {
    Busy busy("making the swapchain again");
    waitSerial(D.submitted);
    {
        Busy idle("vkQueueWaitIdle");
        vkQueueWaitIdle(D.queue);
    }
    createSwapchain();
}

bool createSurface(void* window);

// false while there is no window to show frames in
bool replaceSurface() {
    submit();
    waitSerial(D.submitted);
    vkQueueWaitIdle(D.queue);
    if (s_sc.handle) vkDestroySwapchainKHR(D.dev, s_sc.handle, nullptr);
    s_sc.handle = VK_NULL_HANDLE;
    if (s_sc.surface) vkDestroySurfaceKHR(D.instance, s_sc.surface, nullptr);
    s_sc.surface = VK_NULL_HANDLE;
    if (!createSurface(s_sc.window)) return false;
    s_surfaceLost = false;
    if (!createSwapchain()) return false;
    logmsg("Vulkan: the window has a new surface");
    return true;
}

}  // namespace

void pipelineBuilt() { s_pipelinesBuilt++; }
void savePipelineCacheSoon() { s_saveSoon = true; }

// Without pipeline libraries a pipeline is a whole compile (tens of
// milliseconds on a phone), and a phone's games are mostly ended by the system
// or a swipe, not by shutdown(): so the cache is also saved in play, on a
// compile thread, once nothing was built for some seconds.
void savePipelineCacheWhenQuiet() {
    static uint32_t seen = 0;
    static double builtAt = 0, savedAt = -1e9;
    if (D.gpl) return;
    const uint32_t built = s_pipelinesBuilt.load();
    const double t = now();
    if (built != seen) seen = built, builtAt = t;
    static uint32_t asked = 0;
    if (built == asked || t - builtAt < 2.0 || t - savedAt < 8.0 || !compileThreadsIdle()) return;
    if (postCompileTask([] { savePipelineCache(false); }, false)) asked = built, savedAt = t;
}

// ------------------------------------------------------------------ serials
uint64_t pollCompleted() {
    uint64_t v = 0;
    if (finishedCount(&v) && v > D.completed) D.completed = v;
    return D.completed;
}

bool serialDone(uint64_t serial) { return serial <= D.completed || serial <= pollCompleted(); }

void waitSerial(uint64_t serial) {
    if (serial <= D.completed) return;
    if (serial > D.submitted) submit();
    if (serial > D.submitted) serial = D.submitted;
    const double t0 = now();
    VkResult r;
    {
        Busy busy("waiting for the GPU");
        r = waitFinished(serial, 10ull * 1000 * 1000 * 1000);
    }
    g_stats.waitSeconds += now() - t0;
    if (r == VK_TIMEOUT) logmsg("Vulkan: the GPU took over 10 seconds for one segment");
    else if (r != VK_SUCCESS) logmsg("Vulkan: waiting for the GPU failed (%d)", int(r));
    if (r == VK_ERROR_DEVICE_LOST) deviceLost("vkWaitSemaphores");
    pollCompleted();
}

#ifdef __ANDROID__
// The game's clock follows the screen (host/displayclock.h), and hears when the GPU is done with each frame: a thread
// of its own waits for that, as the GL thread waits only for the frame before
extern "C" void colo_display_frame_done(int64_t t, double want);
struct FrameWatch {
    std::thread thread;
    std::mutex mu;
    std::condition_variable cv;
    uint64_t serial = 0;  // the last frame presented, 0 once it is seen to
    int64_t sent = 0, last = 0;      // when it was given to the GPU, and when the one before was done
    std::atomic<int64_t> busy{0};    // the GPU's time on frames so far, as near as this tells
    bool quit = false;
    void frame(uint64_t s) {
        std::lock_guard<std::mutex> lk(mu);
        serial = s;
        timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        sent = int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
        if (!thread.joinable()) thread = std::thread([this] { run(); });
        cv.notify_one();
    }
    void run() {
        std::unique_lock<std::mutex> lk(mu);
        for (;;) {
            cv.wait(lk, [this] { return quit || serial; });
            if (quit) return;
            uint64_t s = serial;
            const int64_t from = sent;
            serial = 0;
            lk.unlock();
            if (waitFinished(s, 200ull * 1000 * 1000) == VK_SUCCESS) {
                timespec t;
                clock_gettime(CLOCK_MONOTONIC, &t);
                const int64_t at = int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
                busy += at - std::max(from, last);
                last = at;
                colo_display_frame_done(at, 0.45);
            }
            lk.lock();
        }
    }
    void stop() {
        {
            std::lock_guard<std::mutex> lk(mu);
            quit = true;
            cv.notify_one();
        }
        if (thread.joinable()) thread.join();
        quit = false;
        serial = 0;
    }
};
FrameWatch s_frameWatch;
extern "C" double sms_gx_gpu_busy(void) { return double(s_frameWatch.busy.load()) / 1e9; }
#endif

// The driver reset the graphics card (Windows does when it stops answering,
// often under a heavy load such as streaming or recording beside the game):
// nothing it held can be used again. Work the GPU was on for seconds is work
// it hung on; work sent just before was caught in a reset of another
// program's doing.
void deviceLost(const char* call) {
    static bool once = false;
    if (!once) {
        once = true;
#ifdef __ANDROID__
        if (s_ownDriver) {  // the next start is on the phone's own
            s_ownStarting = false;
            driverState("failed: the driver lost the graphics chip");
        }
#endif
        const double t = now();
        uint64_t done = D.completed, v = 0;  // a lost device may count on past the last serial
        if (finishedCount(&v) && v > done && v <= D.submitted) done = v;
        const Segment* oldest = nullptr;
        uint32_t unfinished = 0;
        for (const Segment* s : s_busy)
            if (s->serial > done) {
                if (!oldest) oldest = s;
                unfinished++;
            }
        logmsg("Vulkan: the device was lost in %s: the GPU had finished %llu of %llu submits", call,
               static_cast<unsigned long long>(done), static_cast<unsigned long long>(D.submitted));
        if (oldest)
            logmsg("Vulkan: %u unfinished, the oldest sent %.0f ms ago (%u draws in %u render passes)", unfinished,
                   (t - oldest->sent) * 1000.0, oldest->draws, oldest->passes);
        if (s_swapchainMade > 0)
            logmsg("Vulkan: the swapchain was made %.1f s ago, and last shown a frame %.0f ms ago", t - s_swapchainMade,
                   s_sc.lastPresent > 0 ? (t - s_sc.lastPresent) * 1000.0 : -1.0);
        if (D.deviceFault && vkGetDeviceFaultInfoEXT) {
            VkDeviceFaultCountsEXT n{VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
            if (vkGetDeviceFaultInfoEXT(D.dev, &n, nullptr) == VK_SUCCESS) {
                std::vector<VkDeviceFaultAddressInfoEXT> addr(n.addressInfoCount);
                std::vector<VkDeviceFaultVendorInfoEXT> vendor(n.vendorInfoCount);
                n.vendorBinarySize = 0;
                VkDeviceFaultInfoEXT info{VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT};
                info.pAddressInfos = addr.empty() ? nullptr : addr.data();
                info.pVendorInfos = vendor.empty() ? nullptr : vendor.data();
                const VkResult r = vkGetDeviceFaultInfoEXT(D.dev, &n, &info);
                if (r == VK_SUCCESS || r == VK_INCOMPLETE) {
                    logmsg("Vulkan: the driver's account of the fault: %.*s", int(sizeof info.description), info.description);
                    for (uint32_t i = 0; i < std::min(8u, n.addressInfoCount); i++)
                        logmsg("Vulkan: fault address type %d at %#llx (to within %#llx)", int(addr[i].addressType),
                               static_cast<unsigned long long>(addr[i].reportedAddress),
                               static_cast<unsigned long long>(addr[i].addressPrecision));
                    for (uint32_t i = 0; i < std::min(8u, n.vendorInfoCount); i++)
                        logmsg("Vulkan: fault detail %.*s: code %#llx, data %#llx", int(sizeof vendor[i].description),
                               vendor[i].description, static_cast<unsigned long long>(vendor[i].vendorFaultCode),
                               static_cast<unsigned long long>(vendor[i].vendorFaultData));
                }
            }
        }
        logMemory("device lost");
    }
    fatal("the graphics driver stopped and reset (Vulkan: the device was lost), often from a heavy load on the "
          "graphics card such as streaming or recording, or an out-of-date driver. Update your graphics driver, "
          "or choose OpenGL under Settings, Graphics, Renderer, then play again");
}

void submit() { submitSegment(VK_NULL_HANDLE, 0, VK_NULL_HANDLE); }

void drawRecorded() {
    g_stats.draws++;
    s_drawsSinceSubmit++;
    if (s_flushDraws && s_drawsSinceSubmit >= s_flushDraws) submit();
    else stagingCheckpoint();
}

static void statsFrame() {
    static int every = -1;
    if (every < 0) {
        const char* e = getenv("SMS_GX_STATS");
        every = e ? atoi(e) : 0;
    }
    if (every <= 0 || ++g_stats.frames < uint32_t(every)) return;
    const double f = g_stats.frames;
    logmsg("Vulkan stats: %.1f submits/frame (%.2f ms), %.2f ms/frame waiting for the GPU, %.0f draws/frame, "
           "%.1f render passes/frame, %u pipelines made (%.2f ms/frame)", g_stats.submits / f,
           g_stats.submitSeconds * 1000.0 / f, g_stats.waitSeconds * 1000.0 / f, g_stats.draws / f,
           g_stats.renderPasses / f, g_stats.pipelines, g_stats.pipelineSeconds * 1000.0 / f);
    {
        const QueryUsage q = queryUsage();
        logmsg("Vulkan queries: %u held, %u retired, %u pools of 4096", q.held, q.retired, q.pools);
    }
    if (g_stats.dropped) logmsg("Vulkan stats: %u of %u frames not presented (no drawable free)", g_stats.dropped, g_stats.frames);
    {
        VmaBudget budgets[VK_MAX_MEMORY_HEAPS];
        vmaGetHeapBudgets(D.vma, budgets);
        const VkPhysicalDeviceMemoryProperties* mp = nullptr;
        vmaGetMemoryProperties(D.vma, &mp);
        size_t ring[2] = {0, 0};
        for (int r = 0; r < 2; r++)
            for (const Ring::Block& b : (r ? g_dynamic : g_staging).blocks) ring[r] += size_t(b.size);
        char heaps[256];
        int len = 0;
        for (uint32_t h = 0; h < mp->memoryHeapCount && len < 200; h++)
            len += snprintf(heaps + len, sizeof heaps - size_t(len), "%s%s %zu MiB", h ? ", " : "",
                            (mp->memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? "device" : "host",
                            size_t(budgets[h].statistics.allocationBytes >> 20));
        logmsg("Vulkan memory: %s; staging ring %zu MiB (%u blocks made), dynamic ring %zu MiB (%u made)", heaps,
               ring[0] >> 20, g_staging.made, ring[1] >> 20, g_dynamic.made);
    }
    const uint32_t pipelines = g_stats.pipelines;
    g_stats = Stats();
    g_stats.pipelines = pipelines;
}

void deferDelete(std::function<void()> fn) { s_garbage.push_back(Garbage{currentSerial(), std::move(fn)}); }

void collectGarbage() {
    pollCompleted();
    while (!s_garbage.empty() && s_garbage.front().serial <= D.completed) {
        s_garbage.front().fn();
        s_garbage.pop_front();
    }
}

VkCommandBuffer mainCmd() { return s_cur->main; }

// A segment owns its descriptors until the GPU finishes executing it.
VkDescriptorSet allocateDrawDescriptorSet() {
    constexpr uint32_t setsPerPool = 256;
    auto& pools = s_cur->descriptorPools;
    const uint32_t index = s_cur->descriptorSetsUsed / setsPerPool;
    if (index == pools.size()) {
        const VkDescriptorPoolSize sizes[] = {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, setsPerPool * B_SAMPLER_ARRAY},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, setsPerPool * (kSamplerArrayMax + B_SAMPLER_COUNT)},
        };
        VkDescriptorPoolCreateInfo create{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        create.maxSets = setsPerPool;
        create.poolSizeCount = 2;
        create.pPoolSizes = sizes;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        const VkResult r = vkCreateDescriptorPool(D.dev, &create, nullptr, &pool);
        if (r != VK_SUCCESS) fatal("could not create a Vulkan descriptor pool (%d)", int(r));
        pools.push_back(pool);
    }
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = pools[index];
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &D.setLayout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    const VkResult r = vkAllocateDescriptorSets(D.dev, &alloc, &set);
    if (r != VK_SUCCESS) fatal("could not allocate a Vulkan descriptor set (%d)", int(r));
    ++s_cur->descriptorSetsUsed;
    return set;
}

VkCommandBuffer uploadCmd() {
    if (!s_cur->uploadBegun) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(s_cur->upload, &bi);
        s_cur->uploadBegun = true;
    }
    return s_cur->upload;
}

void resetQueries(VkQueryPool pool, uint32_t first, uint32_t count) {
    // without host query reset, in the upload commands: outside any render pass, before the main ones
    if (D.hostQueryReset) D.resetQueryPool(D.dev, pool, first, count);
    else vkCmdResetQueryPool(uploadCmd(), pool, first, count);
}

// ------------------------------------------------------------------ rings
namespace {

// SMS_TEST_VK_OOM=n[@k] (a test aid): the first n tries for each ring block from the kth (1st) fail, as when the PC is
// out of memory: 12 fail every try at a full block (smaller ones then work), 100 every try
int testOomTries() {
    static const char* e = getenv("SMS_TEST_VK_OOM");
    static const int n = e ? atoi(e) : 0, from = e && strchr(e, '@') ? atoi(strchr(e, '@') + 1) : 1;
    static int blocks = 0;
    return ++blocks >= from ? n : 0;
}

void sleepMs(int ms) {
    if (ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

// Gives back what can be without changing what is being recorded: waits for
// the submitted segments, then frees finished ring blocks and deleted objects.
void makeRoom() {
    if (D.submitted > D.completed) waitSerial(D.submitted);
    g_staging.releaseIdle();
    g_dynamic.releaseIdle();
    collectGarbage();
}

}  // namespace

VkResult createHostBuffer(const VkBufferCreateInfo& bci, const VmaAllocationCreateInfo& want, VkBuffer* buf,
                          VmaAllocation* alloc, VmaAllocationInfo* info, int* testFails, bool tryHard) {
    VmaAllocationCreateInfo shared = want;  // from VMA's blocks, which may have room
    shared.flags &= ~VmaAllocationCreateFlags(VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT);
    shared.pool = VK_NULL_HANDLE;
    const bool both = shared.flags != want.flags || want.pool;
    int tries = 0;
    VkResult r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    auto attempt = [&](const VmaAllocationCreateInfo& aci) {
        tries++;
        if (testFails && *testFails > 0) return --*testFails, false;
        r = vmaCreateBuffer(D.vma, &bci, &aci, buf, alloc, info);
        return r == VK_SUCCESS;
    };
    if (attempt(want) || (both && attempt(shared))) return VK_SUCCESS;
    static const int kWaitMs[] = {0, 50, 100, 200, 400};
    for (int ms : kWaitMs) {
        if (!tryHard) break;
        sleepMs(ms);
        makeRoom();
        if (attempt(want) || (both && attempt(shared))) {
            logmsg("Vulkan: found memory for a %zu KiB buffer on another try (%d)", size_t(bci.size >> 10), tries);
            return VK_SUCCESS;
        }
    }
    *buf = VK_NULL_HANDLE;
    *alloc = VK_NULL_HANDLE;
    return r;
}

void logMemory(const char* why) {
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS];
    vmaGetHeapBudgets(D.vma, budgets);
    const VkPhysicalDeviceMemoryProperties* mp = nullptr;
    vmaGetMemoryProperties(D.vma, &mp);
    uint32_t objects = 0;
    for (uint32_t h = 0; h < mp->memoryHeapCount; h++) {
        const VmaBudget& b = budgets[h];
        objects += b.statistics.blockCount;
        uint32_t types = 0;
        for (uint32_t t = 0; t < mp->memoryTypeCount; t++)
            if (mp->memoryTypes[t].heapIndex == h) types |= mp->memoryTypes[t].propertyFlags;
        logmsg("Vulkan memory (%s): heap %u, %s%s, %zu MiB: budget %zu MiB, used %zu MiB, %zu MiB of it the renderer's in %u "
               "allocations", why, h, (mp->memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? "video memory" : "system memory",
               (types & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) ? ", CPU-visible" : "", size_t(mp->memoryHeaps[h].size >> 20),
               size_t(b.budget >> 20), size_t(b.usage >> 20), size_t(b.statistics.blockBytes >> 20), b.statistics.blockCount);
    }
    logmsg("Vulkan memory (%s): %u of %u allocations; staging ring %zu MiB in %zu blocks (%u made), dynamic ring %zu MiB in "
           "%zu blocks (%u made)%s", why, objects, D.props.limits.maxMemoryAllocationCount, size_t(g_staging.totalBytes() >> 20),
           g_staging.blocks.size(), g_staging.made, size_t(g_dynamic.totalBytes() >> 20), g_dynamic.blocks.size(),
           g_dynamic.made, D.memoryBudget ? "" : "; budgets estimated (no VK_EXT_memory_budget)");
}

void stagingCheckpoint() {
    if (s_cur && g_staging.busyLimit && g_staging.segmentBytes() > g_staging.busyLimit / 4) submit();
}

VkDeviceSize Ring::totalBytes() const {
    VkDeviceSize n = 0;
    for (const Block& b : blocks) n += b.size;
    return n;
}

VkDeviceSize Ring::segmentBytes() const {
    VkDeviceSize n = 0;
    for (const Block& b : blocks)
        if (b.serial == currentSerial()) n += b.used;
    return n;
}

void Ring::releaseIdle() {
    for (size_t i = 0; i < blocks.size();) {
        if (int(i) != cur && serialDone(blocks[i].serial)) {
            vmaDestroyBuffer(D.vma, blocks[i].buf, blocks[i].alloc);
            blocks.erase(blocks.begin() + long(i));
            if (cur > int(i)) cur--;
        } else {
            i++;
        }
    }
}

int Ring::findFree(VkDeviceSize bytes) {
    for (size_t i = 0; i < blocks.size(); i++)
        if (int(i) != cur && blocks[i].size >= bytes && serialDone(blocks[i].serial)) return int(i);
    return -1;
}

// The block big enough that a submitted segment used longest ago, once it is
// done (-1: every one fitting is used by the commands being recorded).
int Ring::waitForBlock(VkDeviceSize bytes) {
    int pick = -1;
    for (size_t i = 0; i < blocks.size(); i++)
        if (blocks[i].size >= bytes && blocks[i].serial <= D.submitted &&
            (pick < 0 || blocks[i].serial < blocks[size_t(pick)].serial))
            pick = int(i);
    if (pick >= 0) waitSerial(blocks[size_t(pick)].serial);
    return pick;
}

int Ring::makeBlock(VkDeviceSize bytes) {
    Block b;
    b.size = std::max(blockSize, (bytes + 0xFFFF) & ~VkDeviceSize(0xFFFF));
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = b.size;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    // its own memory, given back when the block is let go after a burst
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT |
                VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    VmaAllocationInfo info{};
    int testFails = testOomTries();
    VkResult r = createHostBuffer(bci, aci, &b.buf, &b.alloc, &info, &testFails);
    if (r != VK_SUCCESS) {
        // no memory for another: one the GPU is still reading, once it is done
        const int pick = waitForBlock(bytes);
        if (pick >= 0) {
            logmsg("Vulkan: no memory for another %zu KiB %s block (%d): waited for one in use", size_t(b.size >> 10), name,
                   int(r));
            return pick;
        }
        // a smaller one, down to what is asked (a few bytes, often)
        const VkDeviceSize need = (bytes + 0xFFFF) & ~VkDeviceSize(0xFFFF);
        for (VkDeviceSize size = b.size / 4; need < b.size; size /= 4) {
            bci.size = std::max(size, need);
            r = createHostBuffer(bci, aci, &b.buf, &b.alloc, &info, &testFails, false);
            if (r == VK_SUCCESS) {
                logmsg("Vulkan: no memory for a %zu KiB %s block: made one of %zu KiB", size_t(b.size >> 10), name,
                       size_t(bci.size >> 10));
                b.size = bci.size;
                break;
            }
            if (bci.size == need) break;
        }
    }
    if (r != VK_SUCCESS) {
        logMemory("out of it");
        fatal("the PC ran out of memory for the graphics driver (Vulkan: no %zu KiB %s block, %d). Close other programs and "
              "play again; if it happens again, lower the resolution or turn off HD textures under Settings, Graphics",
              size_t(b.size >> 10), name, int(r));
    }
    b.map = static_cast<uint8_t*>(info.pMappedData);
    blocks.push_back(b);
    made++;
    const VkDeviceSize total = totalBytes();
    peakBlocks = std::max(peakBlocks, uint32_t(blocks.size()));
    if (total > peakBytes) {
        peakBytes = total;
        // a ring past 64 MiB is a burst of uploads: each doubling is logged
        if (total >= (VkDeviceSize(64) << 20) && total >= loggedBytes * 2) {
            loggedBytes = total;
            logmsg("Vulkan: %s ring at %zu MiB in %zu blocks", name, size_t(total >> 20), blocks.size());
        }
    }
    return int(blocks.size() - 1);
}

RingAlloc Ring::alloc(VkDeviceSize bytes, VkDeviceSize align) {
    if (align < 1) align = 1;
    if (cur >= 0) {
        Block& b = blocks[size_t(cur)];
        VkDeviceSize off = (b.used + align - 1) / align * align;
        if (off + bytes <= b.size) {
            b.used = off + bytes;
            b.serial = currentSerial();
            return RingAlloc{b.buf, off, b.map + off};
        }
    }
    int pick = findFree(bytes);
    // past its limit: wait for an older block rather than grow
    if (pick < 0 && busyLimit && totalBytes() + std::max(blockSize, bytes) > busyLimit) pick = waitForBlock(bytes);
    if (pick < 0) pick = makeBlock(bytes);
    // blocks past the first few that are free and not this one: let them go
    // (a texture pack's burst of uploads should not keep its staging forever)
    if (blocks.size() > 2) {
        for (size_t i = 0; i < blocks.size();) {
            if (int(i) != pick && int(i) != cur && serialDone(blocks[i].serial) && blocks.size() > 2) {
                vmaDestroyBuffer(D.vma, blocks[i].buf, blocks[i].alloc);
                blocks.erase(blocks.begin() + long(i));
                if (pick > int(i)) pick--;
                if (cur > int(i)) cur--;
            } else {
                i++;
            }
        }
    }
    cur = pick;
    Block& b = blocks[size_t(cur)];
    b.used = bytes;
    b.serial = currentSerial();
    return RingAlloc{b.buf, 0, b.map};
}

void Ring::destroy() {
    for (Block& b : blocks) vmaDestroyBuffer(D.vma, b.buf, b.alloc);
    blocks.clear();
    cur = -1;
}

// ------------------------------------------------------------------ images
bool isDepthFormat(VkFormat f) {
    return f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_X8_D24_UNORM_PACK32 || f == VK_FORMAT_D32_SFLOAT ||
           f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D32_SFLOAT_S8_UINT || f == VK_FORMAT_D16_UNORM_S8_UINT;
}

static bool isCompressedFormat(VkFormat f) { return f >= VK_FORMAT_BC1_RGB_UNORM_BLOCK && f <= VK_FORMAT_BC7_SRGB_BLOCK; }

Image* createImage(VkFormat fmt, uint32_t w, uint32_t h, uint32_t levels, VkSampleCountFlagBits samples, bool attachment) {
    Image* img = new Image;
    img->format = fmt;
    img->w = std::max(1u, w);
    img->h = std::max(1u, h);
    img->levels = std::max(1u, levels);
    img->samples = samples;
    const bool depth = isDepthFormat(fmt);
    img->aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = {img->w, img->h, 1};
    ci.mipLevels = img->levels;
    ci.arrayLayers = 1;
    ci.samples = samples;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    // multisampled images are only drawn to and resolved (no sampling, which
    // not every sample count supports)
    ci.usage = (samples != VK_SAMPLE_COUNT_1_BIT ? 0 : VK_IMAGE_USAGE_SAMPLED_BIT) | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (attachment && !isCompressedFormat(fmt) && fmt != VK_FORMAT_R32G32B32A32_SFLOAT)
        ci.usage |= depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (attachment && (ci.usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) &&
        uint64_t(w) * h >= 512u * 512u)
        aci.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    VkResult r = vmaCreateImage(D.vma, &ci, &aci, &img->image, &img->alloc, nullptr);
    if (r != VK_SUCCESS) {
        logmsg("Vulkan: could not make a %ux%u image (format %d, %u levels): %d", w, h, int(fmt), levels, int(r));
        delete img;
        return nullptr;
    }
    return img;
}

void destroyImageLater(Image* img) {
    if (!img) return;
    VkImage image = img->image;
    VmaAllocation alloc = img->alloc;
    std::vector<VkImageView> views;
    for (auto& kv : img->views) views.push_back(kv.second);
    const bool owned = img->owned;
    delete img;
    dropFramebuffers(views);
    deferDelete([image, alloc, views, owned] {
        for (VkImageView v : views) vkDestroyImageView(D.dev, v, nullptr);
        if (owned) vmaDestroyImage(D.vma, image, alloc);
    });
}

VkImageView imageView(Image* img, uint32_t base, uint32_t count) {
    if (base >= img->levels) base = img->levels - 1;
    if (count == 0 || base + count > img->levels) count = img->levels - base;
    const uint32_t key = base | count << 8;
    auto it = img->views.find(key);
    if (it != img->views.end()) return it->second;
    VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    ci.image = img->image;
    ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ci.format = img->format;
    ci.subresourceRange = {img->aspect, base, count, 0, 1};
    VkImageView v = VK_NULL_HANDLE;
    vkCreateImageView(D.dev, &ci, nullptr, &v);
    img->views[key] = v;
    return v;
}

void use(Image* img, VkImageLayout layout, VkPipelineStageFlags stage, VkAccessFlags access, bool write, VkCommandBuffer cb) {
    const bool main = cb == VK_NULL_HANDLE || cb == s_cur->main;
    if (img->layout != layout || img->lastWrite || write) {
        if (main) {
            if (renderingActive()) endRendering();
            cb = s_cur->main;
        }
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = img->lastWrite ? img->access : 0;
        b.dstAccessMask = access;
        b.oldLayout = img->layout;
        b.newLayout = layout;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img->image;
        b.subresourceRange = {img->aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1};
        vkCmdPipelineBarrier(cb, img->stage, stage, 0, 0, nullptr, 0, nullptr, 1, &b);
        img->stage = stage;
        img->access = access;
        img->lastWrite = write;
    } else {
        if (main) cb = s_cur->main;
        img->stage |= stage;
        img->access |= access;
    }
    img->layout = layout;
    img->lastUse = currentSerial();
    if (main) img->lastMain = currentSerial();
}

void resizeBackbuffer(uint32_t w, uint32_t h) {
    if (g_backbuffer && g_backbuffer->w == w && g_backbuffer->h == h) return;
    if (renderingActive()) endRendering();
    destroyImageLater(g_backbuffer);
    g_backbuffer = createImage(VK_FORMAT_R8G8B8A8_UNORM, w, h, 1, VK_SAMPLE_COUNT_1_BIT, true);
}

// ------------------------------------------------------------------ init
static char s_failure[192];  // failure()

// Logs why init can't go on, and keeps it for failure().
static void fail(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_failure, sizeof s_failure, fmt, ap);
    va_end(ap);
    logmsg("Vulkan: %s", s_failure);
}

// What a Vulkan 1.1 driver may lack and glvk has an older way for: "passes" (dynamic rendering), "fences" (timeline
// semaphores), "queries" (host query reset) and "clip" (clip distances). SMS_VK_OLD names those to do the old way
// anywhere, or 1 for all of them, to try them on a GPU that has it all.
static bool forcedOld(const char* what) {
    const char* e = getenv("SMS_VK_OLD");
    return e && (!strcmp(e, "1") || strstr(e, what));
}
#ifdef __ANDROID__
// The phone's own driver is refused rather than used the old way: the app has a newer one for this GPU to try first.
static bool s_newWaysOnly = false;
#else
static const bool s_newWaysOnly = false;
#endif

// Picks the best GPU. Each one it turns down is logged with the reason; when
// none is left, the first of those reasons is failure().
static bool pickDevice(VkSurfaceKHR surface, bool wantSwapchain) {
    uint32_t n = 0;
    const VkResult listed = vkEnumeratePhysicalDevices(D.instance, &n, nullptr);
    if (n == 0) {
        fail("the Vulkan driver found no GPU (%d)", int(listed));
        return false;
    }
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(D.instance, &n, devs.data());
    const char* want = getenv("SMS_VK_DEVICE");
    int best = -1, bestScore = -1;
    uint32_t bestFamily = 0;
    std::string firstReason;
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devs[i], &p);
        const auto reject = [&](const std::string& why) {
            const std::string reason = std::string(p.deviceName) + ": " + why;
            logmsg("Vulkan: %s", reason.c_str());
            if (firstReason.empty()) firstReason = reason;
        };
        if (p.apiVersion < VK_API_VERSION_1_1) {
            reject("Vulkan " + std::to_string(VK_VERSION_MAJOR(p.apiVersion)) + "." + std::to_string(VK_VERSION_MINOR(p.apiVersion)) +
                   ", and 1.1 or newer is needed");
            continue;
        }
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, qf.data());
        int family = -1;
        bool graphics = false;
        VkResult surfaceResult = VK_SUCCESS;
        for (uint32_t q = 0; q < qn && family < 0; q++) {
            if (!(qf[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            graphics = true;
            VkBool32 present = VK_TRUE;
            if (surface) {
                const VkResult r = vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], q, surface, &present);
                if (r != VK_SUCCESS) surfaceResult = r, present = VK_FALSE;
            }
            if (present) family = int(q);
        }
        if (family < 0) {
            reject(!graphics ? "no graphics queue"
                   : surfaceResult != VK_SUCCESS ? "could not ask if it can show this window (" + std::to_string(int(surfaceResult)) + ")"
                                                 : "cannot show this window");
            continue;
        }
        uint32_t en = 0;
        vkEnumerateDeviceExtensionProperties(devs[i], nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> exts(en);
        vkEnumerateDeviceExtensionProperties(devs[i], nullptr, &en, exts.data());
        const char* missing = wantSwapchain && !hasExtension(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ? "swapchains"
            : s_newWaysOnly && p.apiVersion < VK_API_VERSION_1_3 && !hasExtension(exts, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) ? "dynamic rendering"
            : s_newWaysOnly && p.apiVersion < VK_API_VERSION_1_2 && !hasExtension(exts, VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME) ? "timeline semaphores"
            : nullptr;
        if (missing) {
            reject(std::string("no ") + missing);
            continue;
        }
        int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000
                  : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 500
                  : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 100 : 10;
        if (want && *want) {
            char idx[16];
            snprintf(idx, sizeof idx, "%u", i);
            if (!strcmp(want, idx) || strstr(p.deviceName, want)) score += 100000;
        }
        if (score > bestScore) {
            bestScore = score;
            best = int(i);
            bestFamily = uint32_t(family);
        }
    }
    if (best < 0) {
        snprintf(s_failure, sizeof s_failure, "%s", firstReason.c_str());
        return false;
    }
    D.phys = devs[size_t(best)];
    D.queueFamily = bestFamily;
    vkGetPhysicalDeviceProperties(D.phys, &D.props);
    snprintf(D.name, sizeof D.name, "%s", D.props.deviceName);
    return true;
}

static void chooseDepthFormat() {
    struct Cand {
        VkFormat f;
        bool d24;
    };
    // depth-only formats: GL's EFB has no stencil, and a view of a combined
    // depth/stencil image would need both aspects attached
    const Cand cands[] = {{VK_FORMAT_X8_D24_UNORM_PACK32, true}, {VK_FORMAT_D32_SFLOAT, false}};
    for (const Cand& c : cands) {
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(D.phys, c.f, &fp);
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                          VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        if ((fp.optimalTilingFeatures & need) == need) {
            D.depthFormat = c.f;
            D.depthIsD24 = c.d24;
            D.depthBlit = (fp.optimalTilingFeatures & (VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT)) ==
                          (VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT);
            return;
        }
    }
    D.depthFormat = VK_FORMAT_D32_SFLOAT;
    D.depthIsD24 = false;
}

#ifdef __ANDROID__
// Vulkan on a driver the app brings, Mesa's Turnip, where the phone's own
// draws wrongly (Driver.java decides, and sets these):
//   SMS_VK_DRIVER        the driver's file
//   SMS_VK_DRIVER_TURNIP 0 for a driver the player added that isn't Turnip:
//                        its name can't show that it is the one in use
//   SMS_VK_DRIVER_HOOKS  the folder of libadrenotools' libraries
//   SMS_VK_DRIVER_STATE  "starting" while it may yet take the game down with
//                        it, "fine" once it has shown kSettled frames,
//                        "failed" when it can't be used
//   SMS_VK_DRIVER_SPARE  in place of SMS_VK_DRIVER: only for when the phone's
//                        own can't run the game at all (Adreno 650s with a
//                        Vulkan 1.1 driver have no dynamic rendering)
// SMS_VK_DRIVER_TEST stands the system's loader in for it, to try the way
// here on a phone without an Adreno: "ok" goes on as if it were Turnip,
// "swapchain" fails at the last step, anything else at the driver's name.
// With SMS_VK_DRIVER_SPARE set, the phone's own is refused first.
const char* driverTest() {
    const char* e = getenv("SMS_VK_DRIVER_TEST");
    return e && *e ? e : nullptr;
}

PFN_vkGetInstanceProcAddr openOwnDriver() {
    void* h = nullptr;
    if (driverTest()) {
        h = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    } else {
        const char* spare = getenv("SMS_VK_DRIVER_SPARE");
        const std::string file = spare && *spare ? spare : getenv("SMS_VK_DRIVER");
        const char* hooks = getenv("SMS_VK_DRIVER_HOOKS");
        const size_t slash = file.rfind('/');
        void* lib = hooks && slash != std::string::npos ? dlopen("liborre_driver.so", RTLD_NOW | RTLD_LOCAL) : nullptr;
        using Open = void* (*)(const char*, const char*, const char*);
        const Open open = lib ? reinterpret_cast<Open>(dlsym(lib, "orre_open_driver")) : nullptr;
        if (open) h = open(file.substr(0, slash + 1).c_str(), file.c_str() + slash + 1, hooks);
    }
    return h ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(h, "vkGetInstanceProcAddr")) : nullptr;
}

// SDL makes a surface with its own copy of the loader, which is not on our driver
bool createOwnSurface(void* window) {
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    const auto create = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(vkGetInstanceProcAddr(D.instance, "vkCreateAndroidSurfaceKHR"));
    if (!create || !SDL_GetWindowWMInfo(static_cast<SDL_Window*>(window), &wm) || !wm.info.android.window) return false;
    VkAndroidSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    ci.window = wm.info.android.window;
    return create(D.instance, &ci, nullptr, &s_sc.surface) == VK_SUCCESS;
}

// a driver that couldn't be loaded leaves the phone's own in its place, without a word
bool isOwnDriver() {
    if (const char* test = driverTest()) return !strcmp(test, "ok") || !strcmp(test, "swapchain");
    const char* turnip = getenv("SMS_VK_DRIVER_TURNIP");
    if (turnip && !strcmp(turnip, "0")) return true;
    if (D.props.apiVersion < VK_API_VERSION_1_2) return false;
    VkPhysicalDeviceDriverProperties drv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p2.pNext = &drv;
    vkGetPhysicalDeviceProperties2(D.phys, &p2);
    return drv.driverID == VK_DRIVER_ID_MESA_TURNIP;
}
#endif

namespace {
bool createSurface(void* window) {
#ifdef __ANDROID__
    if (s_ownDriver) return createOwnSurface(window);
#endif
#ifdef SMS_GX_HAVE_SDL2
    return SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(window), D.instance, &s_sc.surface);
#else
    return false;
#endif
}
}  // namespace

static bool initOnce(const InitInfo& info);

bool init(const InitInfo& info) {
    if (s_active) return true;
#ifdef __ANDROID__
    const char* driver = getenv("SMS_VK_DRIVER");
    const char* spare = getenv("SMS_VK_DRIVER_SPARE");
    const bool hasSpare = spare && *spare;
    std::string phones;  // why the phone's own can't be used
    if (hasSpare) {
        s_newWaysOnly = true;
        const bool own = !driverTest() && initOnce(info);
        s_newWaysOnly = false;
        if (own) return true;
        phones = driverTest() ? "SMS_VK_DRIVER_TEST" : s_failure;
        logmsg("Vulkan: the phone's driver can't run the game (%s); trying the app's own", phones.c_str());
        s_sc.format = VK_FORMAT_UNDEFINED;
    }
    if (hasSpare || (driver && *driver) || driverTest()) {
        s_ownDriver = s_ownStarting = true;
        driverState("starting");
        if (initOnce(info)) {
            logmsg("Vulkan: on the app's own driver");
            return true;
        }
        logmsg("Vulkan: the app's own driver can't be used here (%s); back to the phone's", s_failure);
        s_ownDriver = s_ownStarting = false;
        s_sc.format = VK_FORMAT_UNDEFINED;
        driverState((std::string("failed: ") + s_failure).c_str());
    }
#endif
    return initOnce(info);
}

static bool initOnce(const InitInfo& info) {
    s_failure[0] = 0;
    VkResult vr = VK_ERROR_INITIALIZATION_FAILED;
#ifdef __ANDROID__
    if (s_ownDriver) {
        const PFN_vkGetInstanceProcAddr gipa = openOwnDriver();
        if (!gipa) {
            const char* why = dlerror();
            fail("it did not open: %s", why ? why : "no reason given");
            return false;
        }
        volkInitializeCustom(gipa);
        vr = VK_SUCCESS;
    }
#endif
#ifndef _WIN32
    if (const char* lib = vr != VK_SUCCESS ? libraryPath() : nullptr) {
        // a bundled library (MoltenVK): its entry points stand in for the loader's
        void* h = dlopen(lib, RTLD_NOW | RTLD_LOCAL);
        auto gipa = h ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(h, "vkGetInstanceProcAddr")) : nullptr;
        if (gipa) {
            volkInitializeCustom(gipa);
            vr = VK_SUCCESS;
            logmsg("Vulkan: using %s", lib);
        } else {
            logmsg("Vulkan: could not load %s (%s)", lib, dlerror());
        }
    }
#endif
    if (vr != VK_SUCCESS) vr = volkInitialize();
    if (vr != VK_SUCCESS) {
        fail("no Vulkan loader found");
        return false;
    }
    const uint32_t loader = volkGetInstanceVersion();
    if (loader < VK_API_VERSION_1_1) {
        fail("the loader is Vulkan %u.%u; 1.1 or newer is needed", VK_VERSION_MAJOR(loader), VK_VERSION_MINOR(loader));
        return false;
    }
    // instance
    std::vector<const char*> exts, layers;
#ifdef SMS_GX_HAVE_SDL2
    if (info.sdlWindow) {
        unsigned n = 0;
        SDL_Vulkan_GetInstanceExtensions(static_cast<SDL_Window*>(info.sdlWindow), &n, nullptr);
        static std::vector<const char*> sdlExts;
        sdlExts.resize(n);
        if (!SDL_Vulkan_GetInstanceExtensions(static_cast<SDL_Window*>(info.sdlWindow), &n, sdlExts.data())) {
            fail("SDL has no Vulkan surface support here (%s)", SDL_GetError());
            return false;
        }
        exts.insert(exts.end(), sdlExts.begin(), sdlExts.begin() + n);
    }
#else
    if (info.sdlWindow) {
        fail("this build has no SDL");
        return false;
    }
#endif
    uint32_t ien = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &ien, nullptr);
    std::vector<VkExtensionProperties> iexts(ien);
    vkEnumerateInstanceExtensionProperties(nullptr, &ien, iexts.data());
    VkInstanceCreateFlags iflags = 0;
    if (hasExtension(iexts, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
        exts.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        iflags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    const bool validation = envTrue("SMS_VK_VALIDATION");
    if (validation) {
        uint32_t ln = 0;
        vkEnumerateInstanceLayerProperties(&ln, nullptr);
        std::vector<VkLayerProperties> ls(ln);
        vkEnumerateInstanceLayerProperties(&ln, ls.data());
        bool found = false;
        for (const VkLayerProperties& l : ls) found = found || !strcmp(l.layerName, "VK_LAYER_KHRONOS_validation");
        if (found) layers.push_back("VK_LAYER_KHRONOS_validation");
        else logmsg("Vulkan: SMS_VK_VALIDATION is set but VK_LAYER_KHRONOS_validation is not installed");
        if (hasExtension(iexts, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = GXPC_WindowTitle();  // the game's name (set before the window opens)
    app.pEngineName = "sms_gx glvk";
    app.apiVersion = std::min(loader, uint32_t(VK_API_VERSION_1_3));
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.flags = iflags;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = uint32_t(exts.size());
    ici.ppEnabledExtensionNames = exts.data();
    ici.enabledLayerCount = uint32_t(layers.size());
    ici.ppEnabledLayerNames = layers.data();
    VkResult r = vkCreateInstance(&ici, nullptr, &D.instance);
    if (r != VK_SUCCESS) {
        fail("vkCreateInstance failed (%d)", int(r));
        return false;
    }
    volkLoadInstance(D.instance);
    if (validation && vkCreateDebugUtilsMessengerEXT) {
        VkDebugUtilsMessengerCreateInfoEXT mci{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        mci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                          VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mci.pfnUserCallback = debugCallback;
        vkCreateDebugUtilsMessengerEXT(D.instance, &mci, nullptr, &D.messenger);
    }
    // surface
#ifdef SMS_GX_HAVE_SDL2
    if (info.sdlWindow) {
        if (!createSurface(info.sdlWindow)) {
            fail("SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
            shutdown();
            return false;
        }
        s_sc.window = info.sdlWindow;
    }
#endif
    if (!pickDevice(s_sc.surface, info.sdlWindow != nullptr)) {
        shutdown();
        return false;
    }
#ifdef __ANDROID__
    if (s_ownDriver && !isOwnDriver()) {
        fail("the system gave %s's own driver", D.name);
        shutdown();
        return false;
    }
#endif
    D.apiVersion = std::min(D.props.apiVersion, app.apiVersion);

    // device extensions and features
    uint32_t en = 0;
    vkEnumerateDeviceExtensionProperties(D.phys, nullptr, &en, nullptr);
    std::vector<VkExtensionProperties> dexts(en);
    vkEnumerateDeviceExtensionProperties(D.phys, nullptr, &en, dexts.data());
    std::vector<const char*> want;
    auto add = [&](const char* e) {
        if (!hasExtension(dexts, e)) return false;
        want.push_back(e);
        return true;
    };
    const bool pushDescriptors = add(VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME);
    if (info.sdlWindow) add(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    const bool core12 = D.apiVersion >= VK_API_VERSION_1_2, core13 = D.apiVersion >= VK_API_VERSION_1_3;
    bool dynamicExt = false, timelineExt = false;
    if (!core13 && !forcedOld("passes") && (dynamicExt = add(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME))) {
        add(VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME);
        add(VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME);
    }
    if (!core12) {
        timelineExt = add(VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME);
        D.hostQueryReset = add(VK_EXT_HOST_QUERY_RESET_EXTENSION_NAME);
    }
    const bool edsExt = !core13 && add(VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME);
    const bool clipCtl = add(VK_EXT_DEPTH_CLIP_CONTROL_EXTENSION_NAME);
    D.memoryBudget = add(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    const bool faultExt = hasExtension(dexts, VK_EXT_DEVICE_FAULT_EXTENSION_NAME);
    const char* gplEnv = getenv("SMS_VK_PIPELINE_LIBRARY");
    const bool gplExt = !(gplEnv && !strcmp(gplEnv, "0")) && hasExtension(dexts, VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME) &&
                        hasExtension(dexts, VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME);
    if (gplExt) {
        add(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
        add(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME);
    }
    D.portability = add("VK_KHR_portability_subset");
    // Core Animation's drawables are given back only as the compositor shows
    // frames; presentFrame drops a frame rather than wait for one (vsync off)
    if (D.portability && info.sdlWindow) D.displayTiming = add(VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME);

    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceTimelineSemaphoreFeatures fts{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES};
    VkPhysicalDeviceHostQueryResetFeatures fhq{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_QUERY_RESET_FEATURES};
    VkPhysicalDeviceDynamicRenderingFeatures fdr{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
    VkPhysicalDeviceExtendedDynamicStateFeaturesEXT feds{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT};
    VkPhysicalDeviceDepthClipControlFeaturesEXT fcc{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_CONTROL_FEATURES_EXT};
    PortabilityFeatures fps{};
    fps.sType = kPortabilityFeaturesType;
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT fgpl{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
    VkPhysicalDeviceFaultFeaturesEXT ffault{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT};
    void** tail = &f2.pNext;
    auto chain = [&](void* s, void** next) {
        *tail = s;
        tail = next;
    };
    if (core12) chain(&f12, &f12.pNext);
    else {
        if (timelineExt) chain(&fts, &fts.pNext);
        if (D.hostQueryReset) chain(&fhq, &fhq.pNext);
    }
    if (core13) chain(&f13, &f13.pNext);
    else if (dynamicExt) chain(&fdr, &fdr.pNext);
    if (edsExt) chain(&feds, &feds.pNext);
    if (clipCtl) chain(&fcc, &fcc.pNext);
    if (D.portability) chain(&fps, &fps.pNext);
    if (gplExt) chain(&fgpl, &fgpl.pNext);
    if (faultExt) chain(&ffault, &ffault.pNext);
    vkGetPhysicalDeviceFeatures2(D.phys, &f2);
    if (gplExt) {
        VkPhysicalDeviceGraphicsPipelineLibraryPropertiesEXT pgpl{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_PROPERTIES_EXT};
        VkPhysicalDeviceProperties2 pp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        pp.pNext = &pgpl;
        vkGetPhysicalDeviceProperties2(D.phys, &pp);
        D.gpl = fgpl.graphicsPipelineLibrary && pgpl.graphicsPipelineLibraryFastLinking;
        fgpl.graphicsPipelineLibrary = D.gpl;
    }
    if (D.portability) {
        // enable only what glvk uses; samplers without LOD bias leave it to the shaders
        const VkBool32 lodBias = fps.samplerMipLodBias, alpha = fps.constantAlphaColorBlendFactors;
        void* next = fps.pNext;
        fps = PortabilityFeatures{};
        fps.sType = kPortabilityFeaturesType;
        fps.pNext = next;
        fps.samplerMipLodBias = lodBias;
        fps.constantAlphaColorBlendFactors = alpha;
        fps.vertexAttributeAccessBeyondStride = VK_FALSE;
        D.noLodBias = !lodBias;
        if (!alpha) logmsg("Vulkan: no constant alpha blend factors: destination alpha writes may differ");
    }
    const VkPhysicalDeviceFeatures have = f2.features;
    VkPhysicalDeviceFeatures& en0 = f2.features;
    en0 = VkPhysicalDeviceFeatures{};
    en0.geometryShader = have.geometryShader;
    en0.logicOp = have.logicOp;
    en0.depthClamp = have.depthClamp;
    en0.largePoints = have.largePoints;
    en0.samplerAnisotropy = have.samplerAnisotropy;
    en0.occlusionQueryPrecise = have.occlusionQueryPrecise;
    en0.textureCompressionBC = have.textureCompressionBC;
    en0.shaderClipDistance = have.shaderClipDistance;
    // SMS_VK_PORTABILITY_TEST=1: behave as on MoltenVK (no geometry shaders,
    // logic ops or sampler LOD bias, 32-bit float depth) to try those paths
    // on a desktop GPU
    const bool emulate = envTrue("SMS_VK_PORTABILITY_TEST");
    if (emulate) {
        en0.geometryShader = VK_FALSE;
        en0.logicOp = VK_FALSE;
        D.noLodBias = true;
        logmsg("Vulkan: SMS_VK_PORTABILITY_TEST: no geometry shaders, logic ops or sampler LOD bias, float depth");
    }
    if (forcedOld("clip")) en0.shaderClipDistance = VK_FALSE;
    if (!en0.shaderClipDistance) en0.depthClamp = VK_FALSE;  // depth clipping then stands in for the clip distances
    D.features = en0;
    if (core12) {
        D.oldFences = !f12.timelineSemaphore || forcedOld("fences");
        D.hostQueryReset = f12.hostQueryReset && !forcedOld("queries");
        VkPhysicalDeviceVulkan12Features keep{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        keep.pNext = f12.pNext;
        keep.timelineSemaphore = !D.oldFences;
        keep.hostQueryReset = D.hostQueryReset;
        f12 = keep;
    } else {
        D.oldFences = !fts.timelineSemaphore || forcedOld("fences");
        fts.timelineSemaphore = !D.oldFences;
        D.hostQueryReset = D.hostQueryReset && fhq.hostQueryReset && !forcedOld("queries");
    }
    if (core13) {
        D.oldPasses = !f13.dynamicRendering || forcedOld("passes");
        VkPhysicalDeviceVulkan13Features keep{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        keep.pNext = f13.pNext;
        keep.dynamicRendering = !D.oldPasses;
        f13 = keep;
        D.eds = true;  // core in 1.3
    } else {
        D.oldPasses = !fdr.dynamicRendering;
        D.eds = edsExt && feds.extendedDynamicState;
    }
    if (D.oldPasses) {  // pipeline libraries are only made for dynamic rendering
        D.gpl = false;
        fgpl.graphicsPipelineLibrary = VK_FALSE;
    }
    // Qualcomm's own driver (Android's Adreno GPUs) offers extended dynamic
    // state but now and then draws with the wrong cull, front face or depth
    // test: models show their insides or turn into black shapes (yuzu turns it
    // off there too). There the pipelines carry that state, and so no
    // pipeline libraries, which leave it to dynamic state. Mesa's Turnip and
    // every other driver keep it. SMS_VK_DYNAMIC_STATE=0 or 1 decides.
    {
        bool qualcomm = D.props.vendorID == 0x5143;
        if (qualcomm && core12) {
            VkPhysicalDeviceDriverProperties drv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
            VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            p2.pNext = &drv;
            vkGetPhysicalDeviceProperties2(D.phys, &p2);
            qualcomm = drv.driverID == VK_DRIVER_ID_QUALCOMM_PROPRIETARY;
        }
        const char* e = getenv("SMS_VK_DYNAMIC_STATE");
        const bool off = e && *e ? !strcmp(e, "0") : qualcomm;
        if (off && D.eds) {
            logmsg("Vulkan: extended dynamic state and pipeline libraries off (%s)",
                   e && *e ? "SMS_VK_DYNAMIC_STATE=0" : "Qualcomm's driver");
            D.eds = false;
            D.gpl = false;
            fgpl.graphicsPipelineLibrary = VK_FALSE;
            feds.extendedDynamicState = VK_FALSE;
        }
        // Adreno 8xx on it: menu cursors and text went missing with no error, and it crashed on a null pointer inside
        // vkCreateGraphicsPipelines (Galaxy S26 Ultra, driver 0842.19.13). Both are what PPSSPP found older ones to do
        // when several threads make pipelines at once (its PR 23690). SMS_VK_ONE_PIPELINE=0 or 1 decides.
        const char* one = getenv("SMS_VK_ONE_PIPELINE");
        D.onePipeline = one && *one ? strcmp(one, "0") != 0 : qualcomm && strstr(D.props.deviceName, "Adreno (TM) 8") != nullptr;
        if (D.onePipeline) logmsg("Vulkan: one pipeline is made at a time");
    }
    D.depthClipControl = clipCtl && fcc.depthClipControl;
    if (faultExt && ffault.deviceFault) D.deviceFault = add(VK_EXT_DEVICE_FAULT_EXTENSION_NAME);
    ffault.deviceFaultVendorBinary = VK_FALSE;
    if (D.oldPasses || D.oldFences || !D.hostQueryReset || !D.features.shaderClipDistance)
        logmsg("Vulkan: done the older way on this driver:%s%s%s%s", D.oldPasses ? " render passes (no MSAA)" : "",
               D.oldFences ? " fences" : "", D.hostQueryReset ? "" : " query resets",
               D.features.shaderClipDistance ? "" : " depth clipping");
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = D.queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &f2;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = uint32_t(want.size());
    dci.ppEnabledExtensionNames = want.data();
    r = vkCreateDevice(D.phys, &dci, nullptr, &D.dev);
    if (r != VK_SUCCESS) {
        fail("vkCreateDevice failed (%d)", int(r));
        shutdown();
        return false;
    }
    volkLoadDevice(D.dev);
    vkGetDeviceQueue(D.dev, D.queueFamily, 0, &D.queue);
    D.cmdBeginRendering = core13 ? vkCmdBeginRendering : vkCmdBeginRenderingKHR;
    D.cmdEndRendering = core13 ? vkCmdEndRendering : vkCmdEndRenderingKHR;
    D.cmdPushDescriptorSet = pushDescriptors ? vkCmdPushDescriptorSetKHR : nullptr;
    D.waitSemaphores = core12 ? vkWaitSemaphores : vkWaitSemaphoresKHR;
    D.getSemaphoreCounterValue = core12 ? vkGetSemaphoreCounterValue : vkGetSemaphoreCounterValueKHR;
    D.resetQueryPool = core12 ? vkResetQueryPool : vkResetQueryPoolEXT;
    if (D.eds) {
        D.cmdSetCullMode = core13 ? vkCmdSetCullMode : vkCmdSetCullModeEXT;
        D.cmdSetFrontFace = core13 ? vkCmdSetFrontFace : vkCmdSetFrontFaceEXT;
        D.cmdSetDepthTestEnable = core13 ? vkCmdSetDepthTestEnable : vkCmdSetDepthTestEnableEXT;
        D.cmdSetDepthWriteEnable = core13 ? vkCmdSetDepthWriteEnable : vkCmdSetDepthWriteEnableEXT;
        D.cmdSetDepthCompareOp = core13 ? vkCmdSetDepthCompareOp : vkCmdSetDepthCompareOpEXT;
        D.cmdSetPrimitiveTopology = core13 ? vkCmdSetPrimitiveTopology : vkCmdSetPrimitiveTopologyEXT;
        D.eds = D.cmdSetCullMode && D.cmdSetFrontFace && D.cmdSetDepthTestEnable && D.cmdSetDepthWriteEnable &&
                D.cmdSetDepthCompareOp && D.cmdSetPrimitiveTopology;
    }
    D.gpl = D.gpl && D.eds;  // the libraries leave cull, front face and depth to dynamic state
    if ((!D.oldPasses && !D.cmdBeginRendering) || (!D.oldFences && !D.waitSemaphores)) {
        fail("%s is missing entry points it reported", D.name);
        shutdown();
        return false;
    }
    D.maxAnisotropy = D.features.samplerAnisotropy ? D.props.limits.maxSamplerAnisotropy : 1.0f;

    VmaVulkanFunctions vf{};
    vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo vci{};
    vci.vulkanApiVersion = D.apiVersion;
    vci.physicalDevice = D.phys;
    vci.device = D.dev;
    vci.instance = D.instance;
    vci.pVulkanFunctions = &vf;
    if (D.memoryBudget) vci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    if (vmaCreateAllocator(&vci, &D.vma) != VK_SUCCESS) {
        fail("the memory allocator failed to start");
        shutdown();
        return false;
    }

    // GL buffers live in system memory, in pools of 16 MiB blocks (VMA's own
    // are 256 MiB, which the process would keep while any buffer lived in
    // one); large ones get memory of their own
    for (int readback = 0; readback < 2; readback++) {
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = 65536;
        bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci = hostBufferAllocInfo(readback != 0);
        uint32_t type = 0;
        if (vmaFindMemoryTypeIndexForBufferInfo(D.vma, &bci, &aci, &type) != VK_SUCCESS) continue;
        VmaPoolCreateInfo pci{};
        pci.memoryTypeIndex = type;
        pci.blockSize = VkDeviceSize(16) << 20;
        vmaCreatePool(D.vma, &pci, &D.hostPools[readback]);
    }

    VkSemaphoreTypeCreateInfo stci{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    stci.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    sci.pNext = &stci;
    if (!D.oldFences) vkCreateSemaphore(D.dev, &sci, nullptr, &D.timeline);

    chooseDepthFormat();
    if (emulate) {
        D.depthFormat = VK_FORMAT_D32_SFLOAT;
        D.depthIsD24 = false;
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(D.phys, D.depthFormat, &fp);
        D.depthBlit = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) != 0;
    }
    loadPipelineCache();

    // the descriptor set and pipeline layout every program shares
    VkDescriptorSetLayoutBinding binds[B_COUNT];
    const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT |
                                      (D.features.geometryShader ? VK_SHADER_STAGE_GEOMETRY_BIT : 0);
    for (uint32_t b = 0; b < B_COUNT; b++) {
        binds[b] = VkDescriptorSetLayoutBinding{};
        binds[b].binding = b;
        binds[b].stageFlags = stages;
        if (b < B_SAMPLER_ARRAY) {
            binds[b].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            binds[b].descriptorCount = 1;
        } else {
            binds[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            binds[b].descriptorCount = b == B_SAMPLER_ARRAY ? kSamplerArrayMax : 1;
        }
    }
    VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    if (D.cmdPushDescriptorSet) dsl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dsl.bindingCount = B_COUNT;
    dsl.pBindings = binds;
    vkCreateDescriptorSetLayout(D.dev, &dsl, nullptr, &D.setLayout);
    // bytes 0-15: the point size (vertex and geometry stages); 16-47: the
    // LOD bias of each of u_tex's eight samplers, without sampler LOD bias
    D.pushStages = stages & ~VkShaderStageFlags(VK_SHADER_STAGE_FRAGMENT_BIT);
    VkPushConstantRange pcr[2] = {{D.pushStages, 0, 16}, {VK_SHADER_STAGE_FRAGMENT_BIT, 16, 32}};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &D.setLayout;
    plci.pushConstantRangeCount = 2;
    plci.pPushConstantRanges = pcr;
    vkCreatePipelineLayout(D.dev, &plci, nullptr, &D.pipeLayout);


    g_staging.name = "staging";
    g_staging.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    g_staging.blockSize = VkDeviceSize(16) << 20;
    // SMS_VK_STAGING_MB: the staging ring's limit (256; 0: none, nor submits for it, as before)
    g_staging.busyLimit = VkDeviceSize(getenv("SMS_VK_STAGING_MB") ? std::max(0, atoi(getenv("SMS_VK_STAGING_MB"))) : 256) << 20;
    g_dynamic.name = "dynamic";
    g_dynamic.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                      VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    g_dynamic.blockSize = VkDeviceSize(4) << 20;
    g_dynamic.busyLimit = VkDeviceSize(64) << 20;

    s_sc.vsync = info.vsync;
    s_flushDraws = 200;
    if (const char* e = getenv("SMS_VK_FLUSH_DRAWS")) s_flushDraws = uint32_t(std::max(0, atoi(e)));
    if (const char* e = getenv("SMS_VK_FRAMES")) s_sc.frames = uint32_t(std::max(1, std::min(int(kFramesMax), atoi(e))));
    if (s_sc.surface) {
        VkSemaphoreCreateInfo bsci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (VkSemaphore& s : s_sc.acquire) vkCreateSemaphore(D.dev, &bsci, nullptr, &s);
#ifdef SMS_GX_HAVE_SDL2
        int w = 0, h = 0;
        SDL_Vulkan_GetDrawableSize(static_cast<SDL_Window*>(info.sdlWindow), &w, &h);
        s_wantW = uint32_t(std::max(1, w));
        s_wantH = uint32_t(std::max(1, h));
#endif
        if (!createSwapchain()) {
            fail("no swapchain for this window");
            shutdown();
            return false;
        }
#ifdef __ANDROID__
        if (s_ownDriver && driverTest() && !strcmp(driverTest(), "swapchain")) {
            fail("SMS_VK_DRIVER_TEST");
            shutdown();
            return false;
        }
#endif
    }
    s_active = true;
    beginSegment();
    VkPhysicalDeviceDriverProperties drv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    if (core12) p2.pNext = &drv;
    vkGetPhysicalDeviceProperties2(D.phys, &p2);
    logmsg("Vulkan %u.%u.%u on %s (%s %s)%s%s%s, depth %s%s", VK_VERSION_MAJOR(D.apiVersion), VK_VERSION_MINOR(D.apiVersion),
           VK_VERSION_PATCH(D.props.apiVersion), D.name, core12 ? drv.driverName : "driver", core12 ? drv.driverInfo : "",
           D.gpl ? ", pipeline libraries" : D.eds ? ", extended dynamic state" : "", D.depthClipControl ? ", depth clip control" : "",
           D.portability ? ", portability subset" : "", D.depthIsD24 ? "24-bit" : "32-bit float",
           validation ? ", validation on" : "");
    if (!D.features.geometryShader) logmsg("Vulkan: no geometry shaders: wide lines are drawn 1 pixel wide");
    if (!D.features.logicOp) logmsg("Vulkan: no logic ops: drawn as plain copies");
    if (!D.cmdPushDescriptorSet) logmsg("Vulkan: using descriptor pools");
    return true;
}

void shutdown() {
#ifdef __ANDROID__
    s_frameWatch.stop();
#endif
    if (D.dev) {
        if (s_active) {
            if (s_cur) submit();
            vkDeviceWaitIdle(D.dev);
            D.completed = D.submitted;
            collectGarbage();
            savePipelineCache(true);
        }
        if (s_active) {
            destroyAllObjects();
            destroyDrawObjects();
        }
        shaderShutdown();
        destroyImageLater(g_backbuffer);
        g_backbuffer = nullptr;
        vkDeviceWaitIdle(D.dev);
        D.completed = ~0ull;
        collectGarbage();
        if (s_active) destroySamplers();
        for (const Ring* r : {&g_staging, &g_dynamic})
            logmsg("Vulkan: %s ring made %u blocks, the most at once %u (%zu MiB)", r->name, r->made, r->peakBlocks,
                   size_t(r->peakBytes >> 20));
        g_staging.destroy();
        g_dynamic.destroy();
        for (Segment* s : s_idle) destroySegment(s);
        for (Segment* s : s_busy) destroySegment(s);
        if (s_cur) destroySegment(s_cur);
        s_idle.clear();
        s_busy.clear();
        s_cur = nullptr;
        if (s_sc.handle) vkDestroySwapchainKHR(D.dev, s_sc.handle, nullptr);
        for (VkSemaphore s : s_sc.renderDone) vkDestroySemaphore(D.dev, s, nullptr);
        for (VkSemaphore& s : s_sc.acquire)
            if (s) vkDestroySemaphore(D.dev, s, nullptr), s = VK_NULL_HANDLE;
        s_sc.renderDone.clear();
        s_sc.handle = VK_NULL_HANDLE;
        if (D.pipeLayout) vkDestroyPipelineLayout(D.dev, D.pipeLayout, nullptr);
        if (D.setLayout) vkDestroyDescriptorSetLayout(D.dev, D.setLayout, nullptr);
        if (D.pipelineCache) vkDestroyPipelineCache(D.dev, D.pipelineCache, nullptr);
        if (D.timeline) vkDestroySemaphore(D.dev, D.timeline, nullptr);
        destroyFences();
        destroyRenderPasses();
        for (VmaPool& pool : D.hostPools)
            if (pool) vmaDestroyPool(D.vma, pool), pool = VK_NULL_HANDLE;
        if (D.vma) vmaDestroyAllocator(D.vma);
        vkDestroyDevice(D.dev, nullptr);
    }
    if (s_sc.surface) vkDestroySurfaceKHR(D.instance, s_sc.surface, nullptr);
    s_sc.surface = VK_NULL_HANDLE;
    if (D.messenger) vkDestroyDebugUtilsMessengerEXT(D.instance, D.messenger, nullptr);
    if (D.instance) vkDestroyInstance(D.instance, nullptr);
    D = Device();
    s_active = false;
}

bool active() { return s_active; }

#ifdef __ANDROID__
extern "C" void sms_gx_driver_settled(void) {
    if (!s_ownStarting) return;
    s_ownStarting = false;
    driverState("fine");
}
#endif

const char* libraryPath() {
    if (!s_libPathSet) {
        s_libPathSet = true;
        if (const char* e = getenv("SMS_VK_LIBRARY")) {
            if (*e) s_libPath = e;
        } else {
#if defined(__APPLE__) && defined(SMS_GX_HAVE_SDL2)
            if (char* base = SDL_GetBasePath()) {
                const std::string b = base;
                SDL_free(base);
                for (const char* rel : {"libMoltenVK.dylib", "../Frameworks/libMoltenVK.dylib", "libvulkan.1.dylib",
                                        "../Frameworks/libvulkan.1.dylib"})
                    if (fileExists(b + rel)) {
                        s_libPath = b + rel;
                        break;
                    }
            }
#endif
        }
    }
    return s_libPath.empty() ? nullptr : s_libPath.c_str();
}
const char* deviceName() { return D.name; }
const char* failure() { return s_failure; }

void setDefaultFramebufferSize(int w, int h) {
    if (w < 1 || h < 1) return;
    s_wantW = uint32_t(w);
    s_wantH = uint32_t(h);
    resizeBackbuffer(s_wantW, s_wantH);
    if (s_sc.handle && (s_sc.extent.width != s_wantW || s_sc.extent.height != s_wantH)) s_sc.dirty = true;
}

void setSwapInterval(int vsync) {
    if (s_sc.vsync == vsync) return;
    s_sc.vsync = vsync;
    if (s_sc.handle) s_sc.dirty = true;
}

// With vsync off on MoltenVK, Metal still hands out a swapchain's drawables
// (one per image) only as the compositor lets them go, and the blit into the
// next one waits for it in nextDrawable: the game would run at the
// compositor's pace. So a frame is not presented (as a GL driver's compositor
// drops frames it has no time for) while too many presents are not reported
// shown yet (unshownLimit). Where the wait is on the CPU (x86_64 under
// Rosetta), the limit drops by one (to 2 at least) whenever a present still
// waited and comes back after 120 that did not. A frame is presented at least
// every 50 ms, in case the compositor stops reporting (a hidden window).
bool droppingFrame() {
    VkPastPresentationTimingGOOGLE shown[16];
    for (;;) {
        uint32_t n = 16;
        if (vkGetPastPresentationTimingGOOGLE(D.dev, s_sc.handle, &n, shown) < 0) return false;
        s_sc.unshown -= std::min(s_sc.unshown, n);
        if (n < 16) break;
    }
    return s_sc.unshown >= s_sc.unshownMax && now() - s_sc.lastPresent < 0.05;
}

bool presentFrame() {
    s_presents++;
    statsFrame();
    realizePending();
    pipelineFrameEnd(s_presents);
    if (s_saveSoon.exchange(false)) savePipelineCache(false);
    savePipelineCacheWhenQuiet();
    if (s_surfaceLost && !replaceSurface()) return false;
    if (!s_sc.surface) {  // headless: submit, keeping as many frames in flight as with a window
        submit();
        s_headlessFrames[s_headlessFrame] = D.submitted;
        s_headlessFrame = (s_headlessFrame + 1) % s_sc.frames;
        waitSerial(s_headlessFrames[s_headlessFrame]);
        return true;
    }
    if (s_sc.dirty || !s_sc.handle) recreateSwapchain();
    if (!s_sc.handle) {  // minimised
        submit();
        return false;
    }
    const uint32_t f = s_sc.frame;
    if (s_sc.immediate && D.displayTiming && droppingFrame()) {
        g_stats.dropped++;
        submit();
        s_sc.frameSerial[f] = D.submitted;
        s_sc.frame = (f + 1) % s_sc.frames;
        waitSerial(s_sc.frameSerial[s_sc.frame]);
        return true;
    }
    uint32_t idx = 0;
    VkResult r;
    {
        Busy busy("vkAcquireNextImageKHR");
        r = vkAcquireNextImageKHR(D.dev, s_sc.handle, UINT64_MAX, s_sc.acquire[f], VK_NULL_HANDLE, &idx);
    }
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
        if (!s_sc.handle) {
            submit();
            return false;
        }
        Busy busy("vkAcquireNextImageKHR");
        r = vkAcquireNextImageKHR(D.dev, s_sc.handle, UINT64_MAX, s_sc.acquire[f], VK_NULL_HANDLE, &idx);
    }
    if (r == VK_ERROR_SURFACE_LOST_KHR) {
        s_surfaceLost = true;
        submit();
        return false;
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
        logmsg("Vulkan: vkAcquireNextImageKHR failed (%d)", int(r));
        if (r == VK_ERROR_DEVICE_LOST) deviceLost("vkAcquireNextImageKHR");
        submit();
        return false;
    }
    if (r == VK_SUBOPTIMAL_KHR) suboptimal();
    if (renderingActive()) endRendering();
    VkCommandBuffer cb = mainCmd();
    VkImage sci = s_sc.images[idx];
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = sci;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    if (g_backbuffer && s_sc.blitDst) {
        use(g_backbuffer, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, false);
        // framebuffer 0's row 0 is the bottom of the window (GL), the swapchain's the top
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, int32_t(g_backbuffer->h), 0};
        blit.srcOffsets[1] = {int32_t(g_backbuffer->w), 0, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {0, 0, 0};
        blit.dstOffsets[1] = {int32_t(s_sc.extent.width), int32_t(s_sc.extent.height), 1};
        const bool same = g_backbuffer->w == s_sc.extent.width && g_backbuffer->h == s_sc.extent.height;
        vkCmdBlitImage(cb, g_backbuffer->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sci, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       1, &blit, same ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    } else {
        VkClearColorValue black{};
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, sci, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
    }
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = 0;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr,
                         1, &b);
    VkSemaphore done = s_sc.renderDone[idx];
    const double t0 = now();
    submitSegment(s_sc.acquire[f], VK_PIPELINE_STAGE_TRANSFER_BIT, done);
    if (s_sc.immediate && D.displayTiming) {
        if (now() - t0 > 0.002 && s_sc.unshown >= 2) {  // waited for a drawable (taken as the blit is encoded)
            s_sc.unshownMax = std::max(std::min(2u, unshownLimit(uint32_t(s_sc.images.size()))), s_sc.unshownMax - 1);
            s_sc.clean = 0;
        } else if (++s_sc.clean >= 120 && s_sc.unshownMax < unshownLimit(uint32_t(s_sc.images.size()))) {
            s_sc.unshownMax++;
            s_sc.clean = 0;
        }
    }
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &done;
    pi.swapchainCount = 1;
    pi.pSwapchains = &s_sc.handle;
    pi.pImageIndices = &idx;
    {
        Busy busy("vkQueuePresentKHR");
        r = vkQueuePresentKHR(D.queue, &pi);
    }
    s_sc.unshown++;
    s_sc.lastPresent = now();
#ifdef __ANDROID__
    s_frameWatch.frame(D.submitted);
    if (s_ownStarting && r >= 0 && ++s_ownShown >= kSettled) sms_gx_driver_settled();
#endif
    if (r == VK_ERROR_OUT_OF_DATE_KHR) s_sc.dirty = true;
    else if (r == VK_ERROR_SURFACE_LOST_KHR) s_surfaceLost = true;
    else if (r == VK_SUBOPTIMAL_KHR) suboptimal();
    else if (r != VK_SUCCESS) logmsg("Vulkan: vkQueuePresentKHR failed (%d)", int(r));
    if (r == VK_ERROR_DEVICE_LOST) deviceLost("vkQueuePresentKHR");
    s_sc.frameSerial[f] = D.submitted;
    s_sc.frame = (f + 1) % s_sc.frames;
    // as many frames in flight as SMS_VK_FRAMES (2): the acquire semaphore
    // about to be reused was waited for by that frame
    waitSerial(s_sc.frameSerial[s_sc.frame]);
    return true;
}

// The device-local heap's budget and use, read every 30 presents on the GL thread for videoMemory (any thread)
std::atomic<uint64_t> s_vidBudget{0}, s_vidUsed{0};

void notePresentMemory() {
    static uint32_t n = 0;
    if (!D.vma || n++ % 30) return;
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS];
    vmaGetHeapBudgets(D.vma, budgets);
    const VkPhysicalDeviceMemoryProperties* mp = nullptr;
    vmaGetMemoryProperties(D.vma, &mp);
    int best = -1;
    for (uint32_t h = 0; h < mp->memoryHeapCount; h++)
        if ((mp->memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) &&
            (best < 0 || mp->memoryHeaps[h].size > mp->memoryHeaps[best].size))
            best = int(h);
    if (best < 0) return;
    s_vidUsed.store(budgets[best].usage);
    s_vidBudget.store(budgets[best].budget);
}

void present() {
    if (!s_active) return;
    presentFrame();
    notePresentMemory();
}

bool videoMemory(uint64_t* budget, uint64_t* used) {
    uint64_t b = s_vidBudget.load();
    if (!b || !s_active) return false;
    // SMS_TEST_VIDEO_BUDGET_MB=<n> (testing): a device with that budget, as a small integrated GPU has
    static const uint64_t test = [] {
        const char* e = getenv("SMS_TEST_VIDEO_BUDGET_MB");
        return e && atoi(e) > 0 ? uint64_t(atoi(e)) << 20 : 0;
    }();
    if (test) b = test;
    *budget = b;
    *used = s_vidUsed.load();
    return true;
}

}  // namespace glvk
