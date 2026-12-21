// glmtl: the OpenGL 3.3 subset sms_gx draws with, implemented on Metal.
//
// The same contract as glvk (src/vk/glvk.h): sms_gx fetches every GL entry
// point through one get-proc function, and with SMS_GX_BACKEND=metal the
// platform layer hands it glmtl::getProc, so the renderer itself (the GX state,
// EFB copies, peeks, pixel metrics, texture packs, post-processing) is the same
// code on every backend. Nothing here goes through Vulkan or MoltenVK.
//
// Everything here runs on the thread that makes the GL calls (the GL thread,
// gx_glthread.h), but for shader compiles, which have threads of their own.
#ifndef SMS_GX_GLMTL_H
#define SMS_GX_GLMTL_H

#include <stdint.h>

namespace glmtl {

struct InitInfo {
    void* sdlWindow = nullptr;  // an SDL_Window made with SDL_WINDOW_METAL, or null for headless
    int vsync = 0;              // as SDL_GL_SetSwapInterval: 0 off, 1 on, -1 adaptive
};

// Brings up the device and (with a window) its layer. False, with the reason
// logged, when Metal is unavailable: the caller then falls back.
bool init(const InitInfo& info);
void shutdown();
bool active();

// The GL entry points (for gl::load).
void* getProc(const char* name);

// The window's drawable size, which framebuffer 0 follows (call before
// drawing a frame into it).
void setDefaultFramebufferSize(int w, int h);
// Shows framebuffer 0 (SDL_GL_SwapWindow).
void present();
void setSwapInterval(int vsync);

// The GPU's time on finished frames, and the frames drawn but never shown, since the start. Any thread.
double gpuSeconds();
uint32_t droppedFrames();

// "Apple M4" and similar, for logs.
const char* deviceName();

}  // namespace glmtl

#endif
