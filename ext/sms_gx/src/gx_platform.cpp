// Window / context bring-up for sms_gx.
//
// Default: an SDL2 window with an OpenGL 3.3 core context whenever a display
// is available.  Headless (tests, CI, no display): an EGL context without a
// surface.  GXInit brings this up automatically if the host has not called
// GXPC_Init itself, and every GXCopyDisp presents the XFB to the window.
#ifdef __APPLE__
#include <pthread.h>
#endif
#include "gx_internal.h"
#include "gx_cheat_menu.h"
#include "gx_warp_menu.h"
#include "gx_quit_prompt.h"
#include "gx_savestate_overlay.h"
#include "gx_autosave_overlay.h"
#include "gx_gba_overlay.h"
#include "gx_game_panel.h"
#include "gx_touch_overlay.h"
#include "gx_ext_overlay.h"
#include "gx_glthread.h"
#include "gx_settings_extra.h"
#include "gx_window_layout.h"
#include "sms_gx/gx_pc.h"

#include <atomic>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#ifdef SMS_GX_HAVE_SDL2
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#include "gx_borderless_window.h"
#endif
#endif
#ifdef SMS_GX_HAVE_EGL
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif
#ifdef SMS_GX_HAVE_METAL
#include "mtl/glmtl.h"
#include <SDL_metal.h>
#endif
#ifdef SMS_GX_HAVE_VULKAN
#include "vk/glvk.h"
#ifdef SMS_GX_HAVE_SDL2
#include <SDL_vulkan.h>
#endif
#endif

// USB ids of the GameCube adapters the PAD layer reads itself, which SDL must
// leave alone (platform/pad/gc_adapter.cpp); none without it.
extern "C" __attribute__((weak)) const char* port_gc_adapter_sdl_ignore(void) { return nullptr; }

namespace gx {
extern void (*g_displayCopyHook)(const void* xfb);
bool rendererReady();
extern double g_presentSeconds, g_swapSeconds;
}

using namespace gx;

namespace {
enum Mode { MODE_NONE, MODE_WINDOW, MODE_HEADLESS, MODE_EXTERNAL };
Mode s_mode = MODE_NONE;
int s_forceHeadless = -1;  // -1: decide from the environment
bool s_autoPresent = true;
int s_skipPresent = 0;
// Average seconds a present takes (drawing the XFB, the overlay and the swap).
// A skip request (GXPC_SkipNextPresent) is only followed when presenting is
// that slow: then the swap waits for the display and skipping one catches the
// game up; a quick present gains nothing by being left out.
double s_presentCost = 0;
const double kSkipPresentCost = 0.002;
double s_lastPresent = 0;  // the last display copy's present, 0 when skipped
// Paced presents (GXPC_PaceNextPresent), for a game running faster than it is shown (fast-forward): display copies
// are presented only once the display is due a new picture, at the display's refresh rate, and the others are left
// out. The schedule keeps its phase: each present moves the deadline on by one refresh, so a present that comes a
// little late (the game's frames only come so often) doesn't put the next one later as well. The copy nearest the
// deadline is taken: one that comes within half a frame before it is presented. One later than that (a slow frame)
// moves the schedule on from itself, so no burst of presents follows to catch up. While the game asks for pacing,
// copies it didn't ask for (now and then a frame has two) follow the schedule too; a quarter of a second without
// a request ends it.
// With V-Sync a swap waits for the display once the swap chain is full, which holds the game back, and any present
// over the display's rate takes a place in it that is slow to come free. The refresh is taken as a little longer than
// the display says (its "60" is 59.94 Hz on many displays), so presents don't come faster than it shows them; the
// cost is a picture held for two refreshes in every 500. If a swap still waits for the display a quarter refresh or
// more (one slower than it says), the next present is due a refresh after the swap came back, less half a
// millisecond, so presents follow the display's refreshes and a swap waits a little rather than a refresh at a time.
bool s_paceNext = false;   // the next display copy is paced
bool s_pacedPresent = false;   // the present now drawing is a paced one
struct Pacing {
    bool on = false;
    double period = 0;    // seconds per present
    double next = 0;      // when the next present is due
    double lastCopy = 0;  // when the last paced display copy came
    double lastAsked = 0; // when the game last asked for one
    double gap = 0;       // seconds between display copies, lately
} s_pace;
int s_vsync = 0;
std::atomic<int> s_fullscreenRequest{-1};  // the settings menu's: 1 fullscreen, 0 window, -1 none; the event pump applies it
// The same, for the rest of what the settings menu changes in the window: the fullscreen type (1 exclusive,
// 0 borderless), the exclusive size (width << 16 | height, 0 for the desktop's), the display to be on, and
// mouse look and raw mouse input (1 on, 0 off); -1 for none. The event pump applies them.
std::atomic<int> s_exclusiveRequest{-1}, s_sizeRequest{-1}, s_displayRequest{-1}, s_mouseLookRequest{-1},
    s_rawMouseRequest{-1};
std::atomic<bool> s_settingsMenuOpen{false};  // GXPC_SettingsMenuOpen: the game's settings menu is up
// Pointer input for a game menu. The SDL thread queues a click, the menu
// thread consumes it. A transition clears any remaining input.
std::atomic<bool> s_gamePointer{false};
std::atomic<uint32_t> s_gameClick{0};
uint32_t s_frame = 0;
// SMS_GX_BACKEND=vulkan (or --vulkan): the renderer's GL calls go to glvk
// (src/vk), on Vulkan; when Vulkan cannot start, OpenGL as usual.
int s_wantVulkan = -1;  // -1: from the environment
bool s_vulkan = false;  // the backend in use is Vulkan
// Why the Vulkan asked for is not what draws ("" while it is, or OpenGL was
// asked for). OpenGL can be much slower on the same computer (a laptop's GPU
// on Windows), and players only see that the game got slower, so besides the
// log it is a notice in the window for a while (showVulkanNotice) and a line in
// the debug overlay (gx::vulkanMissing).
std::string s_vulkanMissing;
std::string s_vulkanFailure;  // why the Vulkan window could not start, for the error when OpenGL can't either
// SMS_GX_BACKEND=metal (or --metal; macOS): the renderer's GL calls go to glmtl
// (src/mtl), on Metal, with nothing between. It is the default where it is built
// in on Apple silicon, and when it cannot start, Vulkan, then OpenGL.
int s_wantMetal = -1;  // -1: from the environment
bool s_metal = false;  // the backend in use is Metal
bool wantMetal() {
#ifdef SMS_GX_HAVE_METAL
    if (s_wantMetal < 0) {
        const char* e = getenv("SMS_GX_BACKEND");
#ifdef __aarch64__
        s_wantMetal = !e || !*e || !strcmp(e, "metal");
#else
        s_wantMetal = e && !strcmp(e, "metal");
#endif
    }
    return s_wantMetal == 1;
#else
    return false;
#endif
}
bool wantVulkan() {
    if (s_wantVulkan < 0) {
        const char* e = getenv("SMS_GX_BACKEND");
        // (when Metal could not start: Vulkan is next)
        s_wantVulkan = e && (!strcmp(e, "vulkan") || !strcmp(e, "vk") || !strcmp(e, "metal"));
    }
#ifdef SMS_GX_HAVE_VULKAN
    return s_wantVulkan == 1;
#else
    static bool told = false;
    if (s_wantVulkan == 1 && !told) {
        told = true;
        gx::logmsg("Vulkan was asked for, but this build has no Vulkan backend; OpenGL instead");
        s_vulkanMissing = "this build has no Vulkan backend";
    }
    return false;
#endif
}
#ifdef SMS_GX_HAVE_VULKAN
void* vkGetProc(const char* name) { return glvk::getProc(name); }
#endif
#ifdef SMS_GX_HAVE_METAL
void* mtlGetProc(const char* name) { return glmtl::getProc(name); }
#endif

#ifdef SMS_GX_HAVE_SDL2
SDL_Window* s_window = nullptr;
SDL_GLContext s_glctx = nullptr;
void (*s_eventCb)(const SDL_Event*) = nullptr;
// The controllers open, with what the button prompts need kept from opening:
// asking SDL takes its joystick lock, which a rumble send holds.
struct Pad {
    SDL_GameController* c;
    SDL_JoystickID id;
    int type;
    std::string name;
};
std::vector<Pad> s_pads;
// sms_gx_rumble: the controller it goes to (the one last pressed or pushed,
// else the first opened; -1 for none).
SDL_JoystickID s_rumblePad = -1;
// The motor as the game sets it, handed to the rumble thread (rumbleThread).
// Never destroyed, as that thread is still running at exit.
struct RumbleState {
    std::mutex lock;  // held only briefly: the game never waits for a send
    std::condition_variable wake;
    Uint16 level = 0;            // strength asked for now, 0 for off
    Uint16 full = 0;             // strength while on
    SDL_JoystickID pad = -1;     // s_rumblePad
    double onSince = 0;          // when the motor last went on
    double onTime = 0;           // seconds on that the thread has not counted yet
    bool called = false;         // set since the thread's last send
    bool resting = true;         // nothing sent is rumbling
    bool kick = false;           // went on while resting: send at once
    bool started = false;
};
RumbleState& s_rumble = *new RumbleState;
std::atomic<bool> s_rumbleQuit{false};
std::mutex& s_padLock = *new std::mutex;  // held while a controller is rumbled or closed
#ifdef _WIN32
// Windows cancels the I/O a thread started when that thread ends, and SDL reads
// a HIDAPI controller (PlayStation, Switch Pro, ...) through a read it leaves
// pending from one update to the next. Events are pumped on whichever game
// thread runs, and some of those end (several do while the game boots), so the
// read failed, SDL took the controller for unplugged, and it stayed gone until
// it was plugged in again. Controllers are updated on one thread of their own
// instead, which lasts as long as the game (SDL_AUTO_UPDATE_JOYSTICKS=0 keeps
// SDL_PumpEvents from updating them).
//
// SDL holds its controllers' lock through each update, and the game's thread takes that lock for every button it reads
// (host/pad.cpp) and for every report Windows sends SDL's raw input window. An update that takes long (SDL 2.32's
// Switch Pro driver writes to a wired controller that has sent nothing for 100 ms, waiting up to 500 ms each time, as
// when Steam has taken the controller over) then held the game up for most of a second at each of those, and with the
// lock taken again 2 ms after each update its main loop stopped for 40 s at a time (report 03582002, Dec 16: the stuck
// check found the game's thread in SDL_LockJoysticks). After a slow update the thread now waits four times as long
// before the next (a second at most), so the game runs between them; a controller that sends nothing loses nothing.
std::atomic<bool> s_padThreadStarted{false};
std::atomic<double> s_padUpdateSince{0};  // when the update under way began (0: none), for the window check
std::atomic<int> s_padSlowest{0};         // the slowest update yet, ms
void padThread() {
    int slowNotes = 0;
    bool slow = false;
    for (;;) {
        const double start = gx::monoSeconds();
        s_padUpdateSince = start;
        SDL_JoystickUpdate();
        s_padUpdateSince = 0;
        const int ms = int((gx::monoSeconds() - start) * 1000);
        if (ms > s_padSlowest) s_padSlowest = ms;
        if (ms >= 50 && !slow && slowNotes < 8) {
            slowNotes++;
            gx::logmsg("controllers: SDL's update of the controllers took %d ms (a controller that doesn't answer, such as a "
                       "Switch Pro controller Steam has taken over); the game waits for it, so they update less often until "
                       "it answers", ms);
        } else if (ms < 10 && slow && slowNotes < 8) {
            gx::logmsg("controllers: SDL's updates are quick again");
        }
        if (ms >= 50) slow = true;
        else if (ms < 10) slow = false;
        SDL_Delay(Uint32(ms >= 50 ? std::min(ms * 4, 1000) : 2));
    }
}
#endif
#endif
std::vector<uint8_t> s_icon;  // GXPC_SetWindowIcon, RGBA8
int s_iconW = 0, s_iconH = 0;
std::string s_title = "Game";  // GXPC_SetWindowTitle (the game names itself at start)

double nowSeconds() { return gx::monoSeconds(); }

// s_padLock held, with who holds it and since when, for the window check (sms_gx_window_quiet): a pump that finds it
// held leaves the window's messages for the next
std::atomic<const char*> s_padHolder{nullptr};
std::atomic<double> s_padHeldSince{0};
struct PadHold {
    std::lock_guard<std::mutex> lock;
    explicit PadHold(const char* who) : lock(s_padLock) {
        s_padHeldSince = nowSeconds();
        s_padHolder = who;
    }
    ~PadHold() { s_padHolder = nullptr; }
};

// The window check. Windows takes a window as Not Responding when the thread that made it hasn't taken its messages
// for 5 s, and a player who closes it from there leaves exit code 0xCFFFFFFF and a log that stops anywhere, the game
// still running and reading its controllers (two player reports, Dec 6, neither log saying why). What the pumps have
// done since the window's own thread last took its messages, for the host to log (sms_gx_window_quiet).
std::atomic<double> s_pumpedAt{0};       // when SDL_PumpEvents last returned on the window's own thread
std::atomic<double> s_windowMadeAt{0};   // when the window was made: a window whose thread never took its messages
                                         // goes Not Responding as surely, counted from then (0: no window)
std::atomic<double> s_pumpingSince{0};   // when the one under way began, on the window's thread (0: none)
std::atomic<unsigned> s_skippedLock{0};  // pumps since that left the messages: the controllers' lock was held
std::atomic<unsigned> s_skippedPress{0}; // title-bar presses the last pump left for a held-ok pump
std::atomic<unsigned> s_otherPumps{0};   //   pumps on a thread that isn't the window's (they take none of its messages)
std::atomic<unsigned long> s_otherThread{0}, s_windowThread{0};
std::atomic<void*> s_windowNative{nullptr};   // the window's own handle (Windows: its HWND), as the pumps found it

bool envTrue(const char* name) {
    const char* v = getenv(name);
    return v && *v && strcmp(v, "0") != 0;
}

#ifdef SMS_GX_HAVE_SDL2
void* sdlGetProc(const char* name) { return SDL_GL_GetProcAddress(name); }

// SMS_PRESENT_HZ=<rate> (testing): each swap also waits for the next refresh
// of a display at that rate, as a compositor that forces vsync does (macOS,
// the Steam Deck's gamescope), whatever the vsync setting.
// SMS_PRESENT_QUEUE=<n> with it: up to n swaps wait to be shown, one at each
// refresh, as a V-Sync'd swap chain's do (Vulkan's FIFO with three images
// has two), and a swap waits only while n are waiting, until the first of
// them is shown.
void sleepUntil(double when) {
    for (double now; (now = nowSeconds()) < when;)
        if (when - now > 0.002) SDL_Delay(Uint32((when - now) * 1000) - 1);
}
void waitSimulatedRefresh() {
    static double period = -1;
    static int queue = 0;
    static int64_t waiting[8], shown = 0;  // the refreshes the waiting swaps are shown at, the last one's
    static int nWaiting = 0;
    if (period < 0) {
        const char* e = getenv("SMS_PRESENT_HZ");
        period = e && atof(e) > 0 ? 1.0 / atof(e) : 0;
        const char* q = getenv("SMS_PRESENT_QUEUE");
        queue = q ? std::max(0, std::min(8, atoi(q))) : 0;
    }
    if (period == 0) return;
    const auto nextRefresh = [](double t) { return int64_t(t / period) + 1; };
    if (queue == 0) {
        sleepUntil(double(nextRefresh(nowSeconds())) * period);
        return;
    }
    const auto drop = [](double now) {  // the swaps shown by now
        int k = 0;
        while (k < nWaiting && double(waiting[k]) * period <= now) k++;
        std::copy(waiting + k, waiting + nWaiting, waiting);
        nWaiting -= k;
    };
    drop(nowSeconds());
    if (nWaiting >= queue) {
        sleepUntil(double(waiting[0]) * period);
        drop(nowSeconds());
    }
    shown = std::max(nextRefresh(nowSeconds()), shown + 1);
    waiting[nWaiting++] = shown;
}

// SMS_MOUSE_CAMERA: mouse look, on unless 0 (the default keys are laid out
// for it). The mouse is captured (relative mode) while the window has focus;
// F10 releases it, a click in the window takes it back, and losing focus
// always frees it.
bool s_mouseCamera = false, s_mouseCaptured = false, s_mouseReleased = false;

// SMS_MOUSE_RAW: raw mouse input, on unless 0. Off, mouse look follows the
// system's pointer speed and acceleration, as the desktop's cursor does, which
// some laptops' touchpads and mice need to feel right. SDL2 decides how
// relative mode reads the mouse when it is turned on (captureMouse), from hints:
// - Windows: raw input either way; off, SDL scales it with the system's pointer
//   speed and Enhance pointer precision curve (SDL_MOUSE_RELATIVE_SYSTEM_SCALE,
//   SDL 2.26 and later; SDL3 under sdl2-compat reads the same hint).
// - X11: on, XInput2's raw motion; off, the cursor's own motion, kept in the
//   window by moving it back to the middle (SDL_MOUSE_RELATIVE_MODE_WARP).
// Elsewhere it changes nothing: SDL2's Wayland backend only takes the
// compositor's unaccelerated motion, and macOS's motion is the cursor's anyway.
// A hint set in the environment wins (SDL_SetHint does not override it).
bool s_rawMouse = true;
bool rawMouseMatters();  // below, with the video driver

void setMouseHints() {
#ifdef _WIN32
#ifdef SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, s_rawMouse ? "0" : "1");
#endif
#else
    if (rawMouseMatters()) SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_MODE_WARP, s_rawMouse ? "0" : "1");
#endif
}

void captureMouse(bool on) {
    if (!s_mouseCamera) on = false;
    if (on == s_mouseCaptured) return;
    if (on) setMouseHints();
    if (SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE) == 0) s_mouseCaptured = on;
}

// Raw mouse input on or off while the game runs (the settings menu's): a captured mouse is let go and
// taken again, as relative mode reads the hints only when it starts.
void applyRawMouse(bool on) {
    if (on == s_rawMouse) return;
    s_rawMouse = on;
    logmsg("raw mouse input %s%s", on ? "on" : "off", rawMouseMatters() ? "" : " (no difference with this video driver)");
    if (!s_mouseCaptured) return;
    captureMouse(false);
    captureMouse(true);
}

// SMS_FULLSCREEN: 1 or desktop (borderless, at the desktop's resolution), or
// exclusive (the display switches to SMS_FULLSCREEN_MODE=WxH[@Hz], else the
// desktop's mode). F11 or Alt+Enter toggles between the window and that
// fullscreen (when SMS_FULLSCREEN is unset or 0, SMS_FULLSCREEN_TYPE's:
// exclusive, else desktop).
bool s_exclusive = false, s_isFullscreen = false;
// The size exclusive fullscreen switches the display to (SMS_FULLSCREEN_MODE, or the settings menu's): 0 x 0
// is the desktop's, and the refresh rate is the desktop's unless SMS_FULLSCREEN_MODE named one.
int s_fsW = 0, s_fsH = 0, s_fsHz = 0;
#ifdef _WIN32
BorderlessWindow s_borderless;
#endif

#ifdef _WIN32
// Whether Windows HDR ("advanced colour") is on for the monitor showing the
// window. An exclusive mode switch (ChangeDisplaySettingsEx) on an HDR display
// can leave the desktop's colours wrong after the game, until HDR is turned off
// and on again, so the game stays borderless there.
bool windowsHdrOn() {
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(s_window, &wm) || wm.subsystem != SDL_SYSWM_WINDOWS) return false;
    MONITORINFOEXW monitor = {};
    monitor.cbSize = sizeof monitor;
    if (!GetMonitorInfoW(MonitorFromWindow(wm.info.win.window, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS) return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS)
        return false;
    for (UINT32 i = 0; i < pathCount; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
        source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        source.header.size = sizeof source;
        source.header.adapterId = paths[i].sourceInfo.adapterId;
        source.header.id = paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS || wcscmp(source.viewGdiDeviceName, monitor.szDevice) != 0)
            continue;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO color = {};
        color.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO;
        color.header.size = sizeof color;
        color.header.adapterId = paths[i].targetInfo.adapterId;
        color.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&color.header) == ERROR_SUCCESS && color.advancedColorEnabled) return true;
    }
    return false;
}
#else
bool windowsHdrOn() { return false; }
#endif

// Quitting (the quit key, closing the window) leaves exclusive fullscreen
// first, so the display returns to the desktop's mode before the process ends
// rather than Windows restoring it after.
void leaveFullscreenAtExit() {
    if (!s_window || !s_isFullscreen) return;
#ifdef _WIN32
    if (s_borderless.active) {
        s_borderless.leave(s_window);
        return;
    }
#endif
    SDL_SetWindowFullscreen(s_window, 0);
}

void setFullscreen(bool on) {
    if (!s_window) return;
    Uint32 flags = 0;
    if (on && s_exclusive && windowsHdrOn()) {
        static bool told = false;
        if (!told) logmsg("Windows HDR is on: borderless fullscreen instead of exclusive, which can leave HDR's colours wrong");
        told = true;
        flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
    } else if (on && s_exclusive) {
        SDL_DisplayMode want = {}, got = {};
        const int display = std::max(0, SDL_GetWindowDisplayIndex(s_window));
        SDL_GetDesktopDisplayMode(display, &want);
        if (s_fsW > 0 && s_fsH > 0) {
            want.w = s_fsW;
            want.h = s_fsH;
            if (s_fsHz > 0) want.refresh_rate = s_fsHz;
        }
        if (SDL_GetClosestDisplayMode(display, &want, &got)) SDL_SetWindowDisplayMode(s_window, &got);
        flags = SDL_WINDOW_FULLSCREEN;
        logmsg("exclusive fullscreen %dx%d@%dHz", got.w, got.h, got.refresh_rate);
    } else if (on) {
        flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
#ifdef _WIN32
    // Borderless and the HDR fallback never enter SDL fullscreen on Windows.
    // Remember the decorated window so F11/Alt+Enter restores its size and position.
    if (flags == SDL_WINDOW_FULLSCREEN_DESKTOP) {
        if (!s_borderless.enter(s_window)) {
            logmsg("borderless change failed: %s; continuing as before", SDL_GetError());
            return;
        }
    } else if (s_borderless.active && !on) {
        s_borderless.leave(s_window);
    } else
#endif
    if (SDL_SetWindowFullscreen(s_window, flags) != 0) {
        logmsg("fullscreen change failed: %s; continuing as before", SDL_GetError());
        return;
    }
    s_isFullscreen = on;
    SDL_ShowCursor(on ? SDL_DISABLE : SDL_ENABLE);
}

// An open menu (cheats, warps, the quit prompt or the game's settings menu) has a free mouse; closing it
// gives mouse look back the capture it had. The cheat and warp menus and the quit prompt also show the
// cursor, which they click with.
bool s_menuOpen = false, s_capturedBeforeMenu = false, s_menuCursor = false;

bool menuVisible() { return cheatMenuVisible() || warpMenuVisible() || quitPromptVisible(); }
bool mouseFree() { return menuVisible() || s_settingsMenuOpen || s_gamePointer; }
// Fullscreen (borderless or exclusive) hides the cursor. When F10 releases
// mouse look the cursor must come back, or the release looks like it did
// nothing; capturing it again hides it as before.
void showReleasedCursor() {
    SDL_ShowCursor(s_mouseReleased || !s_isFullscreen ? SDL_ENABLE : SDL_DISABLE);
}
// F8 and the Back button ([0] and [1]) went down to open or close the warp
// menu: their release is the menu's too.
bool s_warpToggleHeld[2];

void syncMenuInput() {
    const bool cursor = menuVisible() || s_gamePointer;
    if (cursor != s_menuCursor) {
        s_menuCursor = cursor;
        SDL_ShowCursor(cursor || !s_isFullscreen ? SDL_ENABLE : SDL_DISABLE);
    }
    const bool open = mouseFree();
    if (open == s_menuOpen) return;
    s_menuOpen = open;
    if (open) {
        s_capturedBeforeMenu = s_mouseCaptured;
        captureMouse(false);
        return;
    }
    if (s_capturedBeforeMenu && (SDL_GetWindowFlags(s_window) & SDL_WINDOW_INPUT_FOCUS)) captureMouse(true);
}

// Mouse look on or off while the game runs (the settings menu's). Turned on in a menu, it takes the mouse
// when the menu closes.
void applyMouseLook(bool on) {
    if (on == s_mouseCamera) return;
    s_mouseCamera = on;
    s_mouseReleased = false;
    if (on) {
        logmsg("mouse look on (F10 releases the mouse)");
        if (mouseFree()) s_capturedBeforeMenu = true;
        else captureMouse((SDL_GetWindowFlags(s_window) & SDL_WINDOW_INPUT_FOCUS) != 0);
        return;
    }
    logmsg("mouse look off");
    captureMouse(false);  // frees it: with mouse look off there is nothing to capture for
    s_capturedBeforeMenu = false;
    if (!s_menuCursor) SDL_ShowCursor(s_isFullscreen ? SDL_DISABLE : SDL_ENABLE);
}

// Puts the window, not fullscreen, in the middle of another display's usable area, smaller if it does not fit.
void moveToDisplay(int display) {
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(display, &usable) != 0 && SDL_GetDisplayBounds(display, &usable) != 0) return;
    WindowBorders borders = {48, 8, 8, 8};
    if (SDL_GetWindowBordersSize(s_window, &borders.top, &borders.left, &borders.bottom, &borders.right) != 0)
        borders = {48, 8, 8, 8};
    int w = 0, h = 0;
    SDL_GetWindowSize(s_window, &w, &h);
    const int roomW = std::max(1, usable.w - borders.left - borders.right);
    const int roomH = std::max(1, usable.h - borders.top - borders.bottom);
    if (w > roomW || h > roomH) {
        const double fit = std::min(double(roomW) / w, double(roomH) / h);
        w = std::max(1, int(w * fit));
        h = std::max(1, int(h * fit));
        SDL_SetWindowSize(s_window, w, h);
    }
    SDL_SetWindowPosition(s_window,
        usable.x + (usable.w - w - borders.left - borders.right) / 2 + borders.left,
        usable.y + (usable.h - h - borders.top - borders.bottom) / 2 + borders.top);
    SDL_PumpEvents();  // where the window is now decides the display fullscreen then uses
}

// What the settings menu asked of the window and the mouse since the last pump (gx_settings.cpp). A
// fullscreen window that changes type, size or display leaves fullscreen and enters it again.
void applyWindowRequests() {
    const int fullscreen = s_fullscreenRequest.exchange(-1);
    const int exclusive = s_exclusiveRequest.exchange(-1);
    const int size = s_sizeRequest.exchange(-1);
    const int display = s_displayRequest.exchange(-1);
    const int look = s_mouseLookRequest.exchange(-1);
    const int raw = s_rawMouseRequest.exchange(-1);
    bool restyle = false;
    if (exclusive >= 0 && (exclusive != 0) != s_exclusive) {
        s_exclusive = exclusive != 0;
        restyle = true;
    }
    if (size >= 0 && ((size >> 16) != s_fsW || (size & 0xffff) != s_fsH)) {
        s_fsW = size >> 16;
        s_fsH = size & 0xffff;
        s_fsHz = 0;
        restyle = restyle || s_exclusive;
    }
    const bool wasFullscreen = s_isFullscreen;
    const bool moving = display >= 0 && display < SDL_GetNumVideoDisplays() && display != SDL_GetWindowDisplayIndex(s_window);
    if (wasFullscreen && (restyle || moving)) setFullscreen(false);
    if (moving && !s_isFullscreen) moveToDisplay(display);
    const bool want = fullscreen >= 0 ? fullscreen != 0 : wasFullscreen;
    if (want != s_isFullscreen) setFullscreen(want);
    syncMenuInput();
    if (look >= 0) applyMouseLook(look != 0);
    if (raw >= 0) applyRawMouse(raw != 0);
}

void applyIcon() {
    if (!s_window || s_icon.empty()) return;
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(s_icon.data(), s_iconW, s_iconH, 32, s_iconW * 4,
                                                        SDL_PIXELFORMAT_RGBA32);
    if (!s) return;
    SDL_SetWindowIcon(s_window, s);
    SDL_FreeSurface(s);
}

// Why the last openWindow failed: no display to open a window on (SDL's video
// init failed), or a display whose window or OpenGL context could not be made.
enum WindowFailure { WF_NONE, WF_NO_DISPLAY, WF_WINDOW };
WindowFailure s_windowFailure = WF_NONE;
char s_videoDriver[32];     // the SDL video driver of the last attempt ("x11", "wayland", ...)
char s_windowError[256];    // and its SDL error

// Whether raw mouse input (s_rawMouse) changes anything with this video driver.
bool rawMouseMatters() {
#ifdef _WIN32
    return true;
#else
    return !strcmp(s_videoDriver, "x11");
#endif
}

// SMS_FSR_MODE (with SMS_PRESENT_FILTER=fsr or nis) sets the internal resolution
// from the picture's width on screen (outW x outH pixels): native renders it
// at that width, quality at 1/1.5 of it, balanced 1/1.7, performance 1/2 and
// ultraperformance 1/3, and FSR 1 or NIS upscales the rest of the way. Never below
// the GameCube's own resolution, nor above 8 times it. The settings menu does the same
// for a mode it picks (platformFsrScale), from the window as it is then.
const struct { const char* name; float ratio; } kFsrModes[] = {
    {"native", 1.0f}, {"quality", 1.5f}, {"balanced", 1.7f}, {"performance", 2.0f}, {"ultraperformance", 3.0f}};
const int kFsrModeCount = int(sizeof kFsrModes / sizeof kFsrModes[0]);

// The internal resolution that draws the picture at 1/ratio of its width on screen; the picture is as
// wide as the window, or as the window's height allows at the game's shape unless it is stretched.
float fsrInternalScale(float ratio, float outW, float outH, bool stretch, float* picWidth) {
    const float wide = GXPC_GetWidescreen();
    const float aspect = 4.0f / 3.0f * wide;
    const float picW = stretch ? outW : std::min(outW, outH * aspect);
    if (picWidth) *picWidth = picW;
    return std::max(1.0f, std::min(8.0f, picW / (640.0f * wide * ratio)));
}

int fsrModeByName(const char* mode) {
    for (int i = 0; i < kFsrModeCount; i++)
        if (mode && !strcmp(mode, kFsrModes[i].name)) return i;
    return -1;
}

static float fsrScale(float scale, float outW, float outH) {
    const char* filter = getenv("SMS_PRESENT_FILTER");
    const char* mode = getenv("SMS_FSR_MODE");
    if (!filter || (strcmp(filter, "fsr") != 0 && strcmp(filter, "nis") != 0) || !mode || !*mode) return scale;
    const int index = fsrModeByName(mode);
    if (index < 0 || outW <= 0.0f || outH <= 0.0f) return scale;
    const char* fit = getenv("SMS_ASPECT");
    float picW = 0.0f;
    const float s = fsrInternalScale(kFsrModes[index].ratio, outW, outH, fit && !strcmp(fit, "stretch"), &picW);
    logmsg("%s %s: the picture is %d pixels wide on screen, so internal resolution scale %.2f",
           strcmp(filter, "nis") == 0 ? "NIS" : "FSR 1", mode,
           int(picW + 0.5f), double(s));
    return s;
}

// The notice for s_vulkanMissing, at the top of the window for its first
// kVulkanNoticeSeconds (expireVulkanNotice takes it down), unless something else's notice
// (multiplayer's) has replaced it by then. The overlay's font is ASCII only.
const double kVulkanNoticeSeconds = 20.0;
double s_vulkanNoticeUntil = 0;
std::string s_vulkanNotice;
void showVulkanNotice() {
    if (s_vulkanMissing.empty() || !s_vulkanNotice.empty()) return;
    s_vulkanNotice = s_vulkanMissing == "this build has no Vulkan backend"
        ? "Vulkan isn't built into this game, so it is drawing with OpenGL, which can be much slower.\n"
          "Build the game again for Vulkan: in the launcher, Settings > Manage game > Rebuild game."
        : "The game is drawing with OpenGL, which can be slower than the Vulkan you chose.\n" + s_vulkanMissing.substr(0, 160);
    GXPC_ExtOverlaySet(GXPC_EXT_OVERLAY_NOTICE, s_vulkanNotice.c_str());
    s_vulkanNoticeUntil = nowSeconds() + kVulkanNoticeSeconds;
}
void expireVulkanNotice() {
    if (s_vulkanNoticeUntil == 0 || nowSeconds() < s_vulkanNoticeUntil) return;
    s_vulkanNoticeUntil = 0;
    gx::extOverlayClearIf(GXPC_EXT_OVERLAY_NOTICE, s_vulkanNotice);
}

// The window's drawable size in pixels, whichever backend it is for.
#ifdef SMS_GX_HAVE_SDL2
void windowDrawableSize(int* w, int* h) {
#ifdef SMS_GX_HAVE_METAL
    if (s_metal) {
        SDL_Metal_GetDrawableSize(s_window, w, h);
        return;
    }
#endif
#ifdef SMS_GX_HAVE_VULKAN
    if (s_vulkan) {
        SDL_Vulkan_GetDrawableSize(s_window, w, h);
        return;
    }
#endif
    SDL_GL_GetDrawableSize(s_window, w, h);
}
#endif

#if !defined(_WIN32) && !defined(__APPLE__)
// ---------------------------------------------------------------- X11 errors and DRI3 fences
// Xlib's own error handler prints an X error and exit()s, so a request the X
// server refused (a driver's, SDL's) ended the game there and then. The game
// logs X errors and goes on instead (they are counted, and a window or context
// that made one while it was being made is a failed one: Vulkan falls back to
// OpenGL, OpenGL to the "no graphics driver" error).
//
// Mesa's Vulkan and OpenGL drivers show frames on X11 through DRI3 and Present,
// with a fence (DRI3 FenceFromFD) for each swapchain image. An X server whose
// screen has DRI3 but no fences for it (the SYNC extension's shared-memory
// fences) refuses that with BadMatch: the image is never handed back, so the
// window can't show a frame. Player reports 47d4d842 and 193572e3 (Dec 11, Intel
// HD 530, Mesa 25.2.8, X11): BadMatch on request 149.4 just after the Vulkan
// swapchain was made, and the game was gone. 149 is DRI3 in Xorg's extension
// order, 4 its FenceFromFD, which Mesa sends unchecked for each swapchain image,
// so the error came back later (and Xlib didn't know the extension's name: only
// xcb had used it); the X server answers BadMatch there only for a screen with
// no fence support (miSyncInitFenceFromFD). The game asks the
// X server itself first (x11Dri3FencesWork): when it refuses, Vulkan is not
// tried on X11, and Mesa's OpenGL uses DRI2 (LIBGL_DRI3_DISABLE=1), which needs
// no fences.
struct XErrorEventLite {  // Xlib's XErrorEvent
    int type;
    void* display;
    unsigned long resourceid;
    unsigned long serial;
    unsigned char error_code, request_code, minor_code;
};
std::atomic<unsigned> s_xErrors{0};
std::mutex s_xErrorMu;
std::string s_xLastError;  // the last one, as logged
int (*s_xGetErrorText)(void*, int, char*, int) = nullptr;
std::atomic<int> s_xOpcodeDri3{-1}, s_xOpcodePresent{-1}, s_xOpcodeGlx{-1};  // the X server's, for the log

const char* xRequestName(int major) {
    if (major == s_xOpcodeDri3.load()) return "DRI3 ";
    if (major == s_xOpcodePresent.load()) return "Present ";
    if (major == s_xOpcodeGlx.load()) return "GLX ";
    return "";
}

int onXError(void* display, XErrorEventLite* e) {
    char text[128] = "";
    if (s_xGetErrorText) s_xGetErrorText(display, e->error_code, text, sizeof text);
    char line[256];
    snprintf(line, sizeof line, "%s (error %u, request %s%u.%u)", text[0] ? text : "X error", e->error_code,
             xRequestName(e->request_code), e->request_code, e->minor_code);
    const unsigned n = ++s_xErrors;
    {
        std::lock_guard<std::mutex> lk(s_xErrorMu);
        s_xLastError = line;
    }
    if (n <= 20) gx::logmsg("X error, which the game goes on from: %s%s", line, n == 20 ? " (no more are logged)" : "");
    return 0;
}

std::string lastXError() {
    std::lock_guard<std::mutex> lk(s_xErrorMu);
    return s_xLastError;
}

// After SDL_Init, on SDL's X11 driver: the game's error handler in place of
// Xlib's (SDL loaded libX11; its SDL_Quit puts back the one before it).
void installXErrorHandler() {
    if (strcmp(s_videoDriver, "x11") != 0) return;
    void* x11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_NOLOAD);
    if (!x11) x11 = dlopen("libX11.so", RTLD_LAZY | RTLD_NOLOAD);
    if (!x11) return;
    using Handler = int (*)(void*, XErrorEventLite*);
    auto setHandler = reinterpret_cast<Handler (*)(Handler)>(dlsym(x11, "XSetErrorHandler"));
    s_xGetErrorText = reinterpret_cast<int (*)(void*, int, char*, int)>(dlsym(x11, "XGetErrorText"));
    if (setHandler) setHandler(onXError);
}

// Whether the X server makes DRI3 fences on the default screen (true when it
// has no DRI3, or there is nothing to ask it with: Mesa's drivers need the same
// libraries). Asked once, on a connection of its own. SMS_X11_FENCE_CHECK=0
// skips it.
bool x11Dri3FencesWork(std::string* why) {
    static int s_result = -1;
    static std::string s_why;
    if (s_result >= 0) {
        *why = s_why;
        return s_result == 1;
    }
    s_result = 1;
    if (const char* e = getenv("SMS_X11_FENCE_CHECK"))
        if (!strcmp(e, "0")) return true;
    struct Cookie { unsigned int sequence; };
    struct GenericError { uint8_t response_type, error_code; uint16_t sequence; uint32_t resource_id; uint16_t minor_code; uint8_t major_code; };
    struct ExtensionReply { uint8_t response_type, pad0; uint16_t sequence; uint32_t length; uint8_t present, major_opcode, first_event, first_error; };
    struct ScreenIterator { void* data; int rem; int index; };
    void* xcb = dlopen("libxcb.so.1", RTLD_LAZY | RTLD_LOCAL);
    void* dri3 = dlopen("libxcb-dri3.so.0", RTLD_LAZY | RTLD_LOCAL);
    void* shmfence = dlopen("libxshmfence.so.1", RTLD_LAZY | RTLD_LOCAL);
    auto connect = xcb ? reinterpret_cast<void* (*)(const char*, int*)>(dlsym(xcb, "xcb_connect")) : nullptr;
    auto hasError = xcb ? reinterpret_cast<int (*)(void*)>(dlsym(xcb, "xcb_connection_has_error")) : nullptr;
    auto disconnect = xcb ? reinterpret_cast<void (*)(void*)>(dlsym(xcb, "xcb_disconnect")) : nullptr;
    auto getSetup = xcb ? reinterpret_cast<const void* (*)(void*)>(dlsym(xcb, "xcb_get_setup")) : nullptr;
    auto roots = xcb ? reinterpret_cast<ScreenIterator (*)(const void*)>(dlsym(xcb, "xcb_setup_roots_iterator")) : nullptr;
    auto nextScreen = xcb ? reinterpret_cast<void (*)(ScreenIterator*)>(dlsym(xcb, "xcb_screen_next")) : nullptr;
    auto generateId = xcb ? reinterpret_cast<uint32_t (*)(void*)>(dlsym(xcb, "xcb_generate_id")) : nullptr;
    auto requestCheck = xcb ? reinterpret_cast<GenericError* (*)(void*, Cookie)>(dlsym(xcb, "xcb_request_check")) : nullptr;
    auto extensionData = xcb ? reinterpret_cast<const ExtensionReply* (*)(void*, void*)>(dlsym(xcb, "xcb_get_extension_data")) : nullptr;
    auto queryExtension = xcb ? reinterpret_cast<Cookie (*)(void*, uint16_t, const char*)>(dlsym(xcb, "xcb_query_extension")) : nullptr;
    auto queryExtensionReply = xcb ? reinterpret_cast<ExtensionReply* (*)(void*, Cookie, GenericError**)>(dlsym(xcb, "xcb_query_extension_reply")) : nullptr;
    void* dri3Id = dri3 ? dlsym(dri3, "xcb_dri3_id") : nullptr;
    // (the process's own first, as the drivers call it: one an LD_PRELOAD library wraps, for a test)
    void* fenceFn = dri3 ? dlsym(RTLD_DEFAULT, "xcb_dri3_fence_from_fd_checked") : nullptr;
    if (dri3 && !fenceFn) fenceFn = dlsym(dri3, "xcb_dri3_fence_from_fd_checked");
    auto fenceFromFd = reinterpret_cast<Cookie (*)(void*, uint32_t, uint32_t, uint8_t, int32_t)>(fenceFn);
    auto allocFence = shmfence ? reinterpret_cast<int (*)()>(dlsym(shmfence, "xshmfence_alloc_shm")) : nullptr;
    if (!connect || !hasError || !disconnect || !getSetup || !roots || !nextScreen || !generateId || !requestCheck ||
        !extensionData || !queryExtension || !queryExtensionReply || !dri3Id || !fenceFromFd || !allocFence)
        return true;
    int screen = 0;
    void* conn = connect(nullptr, &screen);
    if (!conn || hasError(conn)) {
        if (conn) disconnect(conn);
        return true;
    }
    // (the opcodes, to name the requests of X errors in the log)
    const struct { const char* name; std::atomic<int>* opcode; } names[] = {{"Present", &s_xOpcodePresent}, {"GLX", &s_xOpcodeGlx}};
    for (const auto& n : names) {
        if (ExtensionReply* r = queryExtensionReply(conn, queryExtension(conn, uint16_t(strlen(n.name)), n.name), nullptr)) {
            if (r->present) n.opcode->store(r->major_opcode);
            free(r);
        }
    }
    const ExtensionReply* ext = extensionData(conn, dri3Id);
    if (ext && ext->present) {
        s_xOpcodeDri3.store(ext->major_opcode);
        ScreenIterator it = roots(getSetup(conn));
        for (int i = 0; i < screen && it.rem > 0; ++i) nextScreen(&it);
        const int fd = it.data ? allocFence() : -1;
        if (fd >= 0) {
            const uint32_t root = *static_cast<const uint32_t*>(it.data);  // xcb_screen_t starts with its root window
            // (xcb closes fd once it is sent)
            if (GenericError* err = requestCheck(conn, fenceFromFd(conn, root, generateId(conn), 0, fd))) {
                const unsigned code = err->error_code;
                free(err);
                char buf[160];
                static const char* const names[] = {"", "BadRequest", "BadValue", "BadWindow", "BadPixmap", "BadAtom", "BadCursor",
                    "BadFont", "BadMatch", "BadDrawable", "BadAccess", "BadAlloc", "BadColor", "BadGC", "BadIDChoice", "BadName",
                    "BadLength", "BadImplementation"};
                snprintf(buf, sizeof buf, "it refused a DRI3 fence: %s (error %u, request DRI3 %d.4)",
                         code < sizeof names / sizeof *names && code ? names[code] : "X error", code, ext->major_opcode);
                s_why = buf;
                s_result = 0;
            }
        }
    }
    disconnect(conn);
    *why = s_why;
    return s_result == 1;
}

// For an X11 window, after SDL_Init: Xlib's errors handled, and false (with
// s_windowError) when the X server can't take the frames of the backend asked
// for (Vulkan: no DRI3 fences). OpenGL then goes without DRI3.
bool x11Ready(bool vulkan) {
    if (strcmp(s_videoDriver, "x11") != 0) return true;
    installXErrorHandler();
    std::string why;
    if (x11Dri3FencesWork(&why)) return true;
    static bool told = false;
    if (!told) {
        told = true;
        logmsg("X11: the X server can't make the fences Mesa's Vulkan and OpenGL drivers show frames with (%s)", why.c_str());
    }
    if (vulkan) {
        snprintf(s_windowError, sizeof s_windowError, "the X server can't make the DRI3 fences Vulkan shows frames with; %s", why.c_str());
        return false;
    }
    const char* had = getenv("LIBGL_DRI3_DISABLE");
    if (!had || !*had) {
        setenv("LIBGL_DRI3_DISABLE", "1", 1);
        logmsg("X11: OpenGL through DRI2 instead (LIBGL_DRI3_DISABLE=1)");
    }
    return true;
}
#endif

// `vulkan` and `metal`: which backend (neither: OpenGL).
bool openWindow(float scale, bool vulkan, bool metal = false) {
    const bool native = vulkan || metal;  // not a GL context
    const char* const deviceWord = metal ? "Metal device" : vulkan ? "Vulkan device" : "OpenGL context";
#ifdef SDL_HINT_WINDOWS_DPI_SCALING
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
#endif
    s_windowFailure = WF_NONE;
    s_videoDriver[0] = 0;
    // GameCube adapters: SDL's HIDAPI driver turns each plugged port into a
    // mapped game controller (EVORETRO and other PC-mode adapters). Set before
    // SDL_Init; an SDL_JOYSTICK_HIDAPI_GAMECUBE environment value wins.
    SDL_SetHint("SDL_JOYSTICK_HIDAPI", "1");
    SDL_SetHint("SDL_JOYSTICK_HIDAPI_GAMECUBE", "1");
#ifdef __APPLE__
    // Switch Pro Controllers: SDL's HIDAPI driver reads a wired one. Apple's
    // GameController framework (SDL's MFi driver, on as SDL has it) reads one on
    // Bluetooth when the host found it there, and none wired, before SDL started:
    // the host then sets SDL_JOYSTICK_HIDAPI_SWITCH=0 in the environment
    // (host/pad.cpp, colo_pad_early_init). An environment value wins.
    if (!getenv("SDL_JOYSTICK_HIDAPI_SWITCH")) SDL_SetHint("SDL_JOYSTICK_HIDAPI_SWITCH", "1");
#endif
    // Wii U-mode adapters (057e:0337) are the PAD layer's own
    // (platform/pad/gc_adapter.cpp): SDL leaves them alone, so they are not read
    // twice or taken from under it. Added to any SDL_HIDAPI_IGNORE_DEVICES set.
    if (const char* ids = port_gc_adapter_sdl_ignore()) {
        const char* had = getenv("SDL_HIDAPI_IGNORE_DEVICES");
        char list[512];
        snprintf(list, sizeof list, "%s%s%s", had && *had ? had : "", had && *had ? "," : "", ids);
        SDL_SetHintWithPriority("SDL_HIDAPI_IGNORE_DEVICES", list, SDL_HINT_OVERRIDE);
    }
    SDL_SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
#ifdef _WIN32
    SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0");  // padThread updates them
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
        logmsg("SDL_Init failed: %s", SDL_GetError());
        snprintf(s_windowError, sizeof s_windowError, "%s", SDL_GetError());
        s_windowFailure = WF_NO_DISPLAY;
        return false;
    }
    if (const char* d = SDL_GetCurrentVideoDriver()) snprintf(s_videoDriver, sizeof s_videoDriver, "%s", d);
    // from here on a display exists: a failure is the window's or the context's
    s_windowFailure = WF_WINDOW;
#if !defined(_WIN32) && !defined(__APPLE__)
    if (!x11Ready(vulkan)) {
        logmsg("no %s window on %s: %s", vulkan ? "Vulkan" : "OpenGL", s_videoDriver, s_windowError);
        SDL_Quit();
        return false;
    }
    // an X error while the window and its device or context are made: they are no good
    const unsigned xErrorsBefore = s_xErrors.load();
    auto xErrorWhileMade = [&](const char* what) {
        if (s_xErrors.load() == xErrorsBefore) return false;
        snprintf(s_windowError, sizeof s_windowError, "the X server refused %s: %s", what, lastXError().c_str());
        logmsg("%s", s_windowError);
        return true;
    };
#endif
    if (!native) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    }
    // Open on the monitor containing the pointer (usually the launcher's Play
    // button). Fall back to the primary display if global coordinates are unavailable.
    SDL_Point pointer = {};
    SDL_GetGlobalMouseState(&pointer.x, &pointer.y);
    int display = 0;
    for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
        SDL_Rect bounds;
        if (SDL_GetDisplayBounds(i, &bounds) == 0 && SDL_PointInRect(&pointer, &bounds)) {
            display = i;
            break;
        }
    }
    // SMS_DISPLAY=n picks the monitor instead (0 is the primary one)
    if (const char* e = getenv("SMS_DISPLAY")) {
        const int want = atoi(e);
        if (*e && want >= 0 && want < SDL_GetNumVideoDisplays()) display = want;
    }
    SDL_Rect desktop = {0, 0, 1280, 800};
    if (SDL_GetDisplayUsableBounds(display, &desktop) != 0 &&
        SDL_GetDisplayBounds(display, &desktop) != 0) desktop = {0, 0, 1280, 800};
    int windowScale = 0;
    if (const char* e = getenv("SMS_WINDOW_SCALE")) {
        const long requested = strtol(e, nullptr, 10);
        if (requested > 0) windowScale = int(std::min(requested, 16L));
    }
    WindowArea layout = initialWindowLayout({desktop.x, desktop.y, desktop.w, desktop.h},
                                            640.0 * GXPC_GetWidescreen() / 480.0, windowScale);
    // SMS_WINDOW_SIZE=WxH: exactly that size, whatever the display (captures)
    if (const char* e = getenv("SMS_WINDOW_SIZE")) {
        int w = 0, h = 0;
        if (sscanf(e, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 240) {
            layout.w = w;
            layout.h = h;
        }
    }
#ifdef SMS_GX_HAVE_VULKAN
    // SDL opens a Vulkan library for a Vulkan window: the one glvk will use
    // (the bundled MoltenVK on macOS), or the system's loader
    if (vulkan && glvk::libraryPath() && SDL_Vulkan_LoadLibrary(glvk::libraryPath()) != 0)
        logmsg("SDL could not load %s: %s", glvk::libraryPath(), SDL_GetError());
#endif
#ifdef _WIN32
    // No ghost window. Windows covers a window it takes as Not Responding with a "ghost" (white, or the last frame,
    // "(Not Responding)" in its title, its X offering to close the program: exit code 0xCFFFFFFF). Report 40649126
    // (Dec 14, XD, game 7a72f5a, so with the filtered peeks of !417 gone) still had IsHungAppWindow true over and over
    // with the window's messages taken 0.0 s before and the controllers read 0.0 s before: the game ran and took its
    // messages each frame, yet Windows ghosted it whenever the player went to another window ("tabbed out and it
    // crashed", "the launcher kept flashing over the game", the ghost and the window trading places), as in the ten
    // Dec 13 reports. With ghosting off the window stays the game's: it keeps drawing, its X brings up the game's own
    // quit prompt, and the window and stuck checks still log what Windows thinks (IsHungAppWindow). A game that has
    // really stopped is still found by the stuck check, and the launcher's Stop still ends it. SMS_WINDOW_GHOST=1
    // (testing) leaves Windows' ghosting on.
    static bool ghostDone = false;
    if (!ghostDone) {
        ghostDone = true;
        if (envTrue("SMS_WINDOW_GHOST")) logmsg("window: Windows' ghost window left on (SMS_WINDOW_GHOST)");
        else DisableProcessWindowsGhosting();
    }
#endif
    // Text input is off while the window is made. sdl2-compat before 2.32.60
    // (the Linux build tools have 2.32.56) starts text input on the new window
    // even when making it failed, which replaces the real reason (no Vulkan
    // device, no GL or EGL library) with "Invalid window". It goes back on after.
    const bool textInput = SDL_IsTextInputActive();
    if (textInput) SDL_StopTextInput();
    s_window = SDL_CreateWindow(s_title.c_str(), layout.x, layout.y, layout.w, layout.h,
                                (metal ? SDL_WINDOW_METAL : vulkan ? SDL_WINDOW_VULKAN : SDL_WINDOW_OPENGL) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                                SDL_WINDOW_HIDDEN);
#ifndef __ANDROID__
    if (s_window && textInput) SDL_StartTextInput();
#endif
    if (!s_window) {
        logmsg("SDL_CreateWindow failed (%s): %s", s_videoDriver, SDL_GetError());
        snprintf(s_windowError, sizeof s_windowError, "%s", SDL_GetError());
        SDL_Quit();
        return false;
    }
    SDL_SetWindowMinimumSize(s_window, std::min(320, layout.w), std::min(240, layout.h));
    static bool atExit = false;
    if (!atExit) atExit = atexit(leaveFullscreenAtExit) == 0;
    applyIcon();
#ifdef SMS_GX_HAVE_VULKAN
    if (vulkan) {
        glvk::InitInfo vi;
        vi.sdlWindow = s_window;
        vi.vsync = s_vsync;
        if (!glvk::init(vi)) {
            snprintf(s_windowError, sizeof s_windowError, "%s", glvk::failure());
            SDL_DestroyWindow(s_window);
            s_window = nullptr;
            SDL_Quit();
            return false;
        }
#if !defined(_WIN32) && !defined(__APPLE__)
        if (xErrorWhileMade("the Vulkan window")) {
            glvk::shutdown();
            SDL_DestroyWindow(s_window);
            s_window = nullptr;
            SDL_Quit();
            return false;
        }
#endif
    }
#endif
#ifdef SMS_GX_HAVE_METAL
    if (metal) {
        glmtl::InitInfo mi;
        mi.sdlWindow = s_window;
        mi.vsync = s_vsync;
        if (!glmtl::init(mi)) {
            snprintf(s_windowError, sizeof s_windowError, "Metal could not start");
            SDL_DestroyWindow(s_window);
            s_window = nullptr;
            SDL_Quit();
            return false;
        }
    }
#endif
    if (!native) s_glctx = SDL_GL_CreateContext(s_window);
    if (!native && !s_glctx) {
        logmsg("OpenGL 3.3 core context failed (%s): %s", s_videoDriver, SDL_GetError());
        snprintf(s_windowError, sizeof s_windowError, "OpenGL 3.3: %s", SDL_GetError());
        SDL_DestroyWindow(s_window);
        s_window = nullptr;
        SDL_Quit();
        return false;
    }
    if (!native) {
        SDL_GL_MakeCurrent(s_window, s_glctx);
        // adaptive vsync (-1) tears only when a frame is late; not every driver has it
        if (SDL_GL_SetSwapInterval(s_vsync) != 0 && s_vsync < 0) SDL_GL_SetSwapInterval(1);
#if !defined(_WIN32) && !defined(__APPLE__)
        // (an X server with no working GLX for this context: GLXBadContext, Player reports f3f17eea, bc126a5f)
        if (xErrorWhileMade("the OpenGL context")) {
            SDL_GL_MakeCurrent(s_window, nullptr);
            SDL_GL_DeleteContext(s_glctx);
            SDL_DestroyWindow(s_window);
            s_glctx = nullptr;
            s_window = nullptr;
            SDL_Quit();
            return false;
        }
#endif
    }
    {  // the picture's size on screen, for FSR 1's modes: the window, or the display it will fill
        int drawW = layout.w, drawH = layout.h;
        s_vulkan = vulkan;
        s_metal = metal;
        windowDrawableSize(&drawW, &drawH);
        float outW = float(drawW), outH = float(drawH);
        if (envTrue("SMS_FULLSCREEN")) {
#ifdef __ANDROID__
            // the display is measured in pixels here, and the window was never layout's size: its shape made a
            // 1920 wide screen 3200 (native then drew 2.8 times the pixels there are)
            const float dpi = 1.0f;
#else
            const float dpi = layout.w > 0 ? float(drawW) / float(layout.w) : 1.0f;
#endif
            SDL_Rect bounds;
            bool whole = SDL_GetDisplayBounds(display, &bounds) == 0;
#ifdef __ANDROID__
            // a phone the game has just turned sideways: SDL may still have its display upright
            whole = whole && (bounds.w > bounds.h) == (drawW > drawH);
#endif
            if (whole) {
                outW = float(bounds.w) * dpi;
                outH = float(bounds.h) * dpi;
            }
            int mw = 0, mh = 0;
            const char* fs = getenv("SMS_FULLSCREEN");
            const char* fm = getenv("SMS_FULLSCREEN_MODE");
            if (fs && !strcmp(fs, "exclusive") && fm && sscanf(fm, "%dx%d", &mw, &mh) == 2 && mw > 0 && mh > 0) {
                outW = float(mw);
                outH = float(mh);
            }
        }
        scale = fsrScale(scale, outW, outH);
    }
    void* (*getProc)(const char*) = sdlGetProc;
#ifdef SMS_GX_HAVE_VULKAN
    if (vulkan) getProc = vkGetProc;
#endif
#ifdef SMS_GX_HAVE_METAL
    if (metal) getProc = mtlGetProc;
#endif
    const bool started = GXPC_Init(getProc, scale);
    if (!started) {
        snprintf(s_windowError, sizeof s_windowError, "the renderer could not start on this %s", deviceWord);
#ifdef SMS_GX_HAVE_VULKAN
        if (vulkan) glvk::shutdown();
#endif
#ifdef SMS_GX_HAVE_METAL
        if (metal) glmtl::shutdown();
#endif
        s_vulkan = false;
        s_metal = false;
        if (s_glctx) SDL_GL_DeleteContext(s_glctx);
        SDL_DestroyWindow(s_window);
        s_glctx = nullptr;
        s_window = nullptr;
        SDL_Quit();
        return false;
    }
    SDL_ShowWindow(s_window);
#ifdef _WIN32
    // SDL stays up from here on (each SDL_Quit above is before a fallback)
    if (!s_padThreadStarted.exchange(true)) std::thread(padThread).detach();
    // A launcher that starts the game with its console hidden (SW_HIDE in the
    // startup info, as SMS Launcher does) makes Windows apply that to the first
    // ShowWindow too, which leaves the game window hidden. Windows honours the
    // next one, so show it again.
    STARTUPINFOW startup = {};
    startup.cb = sizeof startup;
    GetStartupInfoW(&startup);
    if ((startup.dwFlags & STARTF_USESHOWWINDOW) && startup.wShowWindow == SW_HIDE) {
        SDL_HideWindow(s_window);
        SDL_ShowWindow(s_window);
    }
#endif
    // Some window managers choose their own placement when mapping a hidden
    // window. Center the decorated frame after showing it, using a conservative
    // title-bar allowance if the platform cannot report its borders yet.
    WindowBorders borders = {48, 8, 8, 8};
    if (SDL_GetWindowBordersSize(s_window, &borders.top, &borders.left, &borders.bottom, &borders.right) != 0)
        borders = {48, 8, 8, 8};
    SDL_SetWindowPosition(s_window,
        desktop.x + (desktop.w - layout.w - borders.left - borders.right) / 2 + borders.left,
        desktop.y + (desktop.h - layout.h - borders.top - borders.bottom) / 2 + borders.top);
    // Apply the launcher's choice after normal placement so fullscreen uses
    // the same monitor. Desktop fullscreen keeps the display's native mode;
    // rendering quality and aspect ratio are still handled by the renderer.
    // Exclusive fullscreen switches the display to the mode asked for.
    const char* fullscreen = getenv("SMS_FULLSCREEN");
    s_exclusive = fullscreen && strcmp(fullscreen, "exclusive") == 0;
    // Started in a window: SMS_FULLSCREEN_TYPE=exclusive is the type F11 and the settings menu's Fullscreen go to.
    if (const char* type = getenv("SMS_FULLSCREEN_TYPE"))
        if (!envTrue("SMS_FULLSCREEN")) s_exclusive = strcmp(type, "exclusive") == 0;
    if (const char* e = getenv("SMS_FULLSCREEN_MODE")) {
        int w = 0, h = 0, hz = 0;
        if (sscanf(e, "%dx%d@%d", &w, &h, &hz) >= 2 && w > 0 && h > 0) {
            s_fsW = std::min(w, 0xffff);
            s_fsH = std::min(h, 0xffff);
            s_fsHz = std::max(hz, 0);
        }
    }
    if (windowsHdrOn()) logmsg("Windows HDR is on for this monitor");
    if (envTrue("SMS_FULLSCREEN")) setFullscreen(true);
#ifdef _WIN32
    {  // SMS_HDR: present in HDR through Direct3D (gx_hdr.cpp)
        SDL_SysWMinfo wm;
        SDL_VERSION(&wm.version);
        if (native) {
            if (getenv("SMS_HDR") && strcmp(getenv("SMS_HDR"), "0") != 0) logmsg("HDR: not with Vulkan yet; the game shows in SDR");
        } else if (SDL_GetWindowWMInfo(s_window, &wm) && wm.subsystem == SDL_SYSWM_WINDOWS) {
            hdrInit(wm.info.win.window);
        }
    }
#else
    if (!native) hdrInit(nullptr);
#endif
    if (s_isFullscreen)
        logmsg("%s fullscreen on display %d (%s), internal resolution scale %g, %s ready",
               (SDL_GetWindowFlags(s_window) & SDL_WINDOW_FULLSCREEN) &&
               (SDL_GetWindowFlags(s_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != SDL_WINDOW_FULLSCREEN_DESKTOP ? "exclusive" : "desktop",
               display, s_videoDriver, scale, deviceWord);
    else
        logmsg("window %dx%d centered on display %d (%s), internal resolution scale %g, %s ready",
               layout.w, layout.h, display, s_videoDriver, scale, deviceWord);
    s_windowFailure = WF_NONE;
    if (!native) showVulkanNotice();
    s_mouseCamera = !getenv("SMS_MOUSE_CAMERA") || !*getenv("SMS_MOUSE_CAMERA") || envTrue("SMS_MOUSE_CAMERA");
    s_rawMouse = !getenv("SMS_MOUSE_RAW") || !*getenv("SMS_MOUSE_RAW") || envTrue("SMS_MOUSE_RAW");
    if (!s_rawMouse)
        logmsg("raw mouse input off: mouse look follows the system's pointer speed%s",
               rawMouseMatters() ? "" : " (no difference with this video driver)");
    if (s_mouseCamera) {
        logmsg("mouse look on (F10 releases the mouse)");
        captureMouse((SDL_GetWindowFlags(s_window) & SDL_WINDOW_INPUT_FOCUS) != 0);
    }
    if (native) {  // glvk and glmtl move to the GL thread with nothing to bind
        if (glt::start([](void*) {}, nullptr)) glt::installProxies();
        return true;
    }
    // the context moves to the GL thread (gx_glthread.h)
    SDL_GL_MakeCurrent(s_window, nullptr);
    if (glt::start([](void*) { SDL_GL_MakeCurrent(s_window, s_glctx); }, nullptr)) glt::installProxies();
    else SDL_GL_MakeCurrent(s_window, s_glctx);
    return true;
}

#if !defined(_WIN32) && !defined(__APPLE__)
// A program started without DISPLAY and WAYLAND_DISPLAY (by some desktop
// launchers, services and sandboxes) still has the user's desktop when its
// sockets are there: point SDL at them instead of deciding there is no screen.
void findDesktop() {
    const char* d = getenv("DISPLAY");
    const char* w = getenv("WAYLAND_DISPLAY");
    if ((d && *d) || (w && *w)) return;
    struct stat st;
    std::string runtime;
    if (const char* x = getenv("XDG_RUNTIME_DIR")) runtime = x;
    if (runtime.empty()) {
        char buf[64];
        snprintf(buf, sizeof buf, "/run/user/%u", (unsigned)getuid());
        runtime = buf;
        if (stat(runtime.c_str(), &st) == 0) setenv("XDG_RUNTIME_DIR", runtime.c_str(), 1);
    }
    if (stat((runtime + "/wayland-0").c_str(), &st) == 0) {
        setenv("WAYLAND_DISPLAY", "wayland-0", 1);
        logmsg("WAYLAND_DISPLAY was not set; using the desktop's Wayland socket %s/wayland-0", runtime.c_str());
    }
    if (stat("/tmp/.X11-unix/X0", &st) == 0) {
        setenv("DISPLAY", ":0", 1);
        logmsg("DISPLAY was not set; using the desktop's X11 display :0");
    }
}

// SDL_VIDEODRIVER for SDL2, SDL_VIDEO_DRIVER for SDL3 (and sdl2-compat on it)
void forceVideoDriver(const char* name) {
    setenv("SDL_VIDEODRIVER", name, 1);
    setenv("SDL_VIDEO_DRIVER", name, 1);
}

// The backend the last attempt didn't use, when this session has it.
const char* otherVideoDriver() {
    const char* other = !strcmp(s_videoDriver, "wayland") ? "x11" : !strcmp(s_videoDriver, "x11") ? "wayland" : nullptr;
    return other && getenv(!strcmp(other, "x11") ? "DISPLAY" : "WAYLAND_DISPLAY") ? other : nullptr;
}
#endif

// openWindow, and when a display's window fails, again on its other backend
// (Wayland and X11: a desktop session usually has both, and a driver or
// library problem often affects only one).
bool openWindowAnyBackend(float scale) {
#if !defined(_WIN32) && !defined(__APPLE__)
    findDesktop();
#endif
    if (wantMetal()) {
        if (openWindow(scale, false, true)) return true;
        if (s_windowFailure != WF_WINDOW) return false;
        logmsg("Metal could not start (%s); Vulkan instead", s_windowError);
        s_wantVulkan = 1;
    }
    if (wantVulkan()) {
        if (openWindow(scale, true)) return true;
        if (s_windowFailure != WF_WINDOW) return false;
#if defined(__ANDROID__)
        return false;  // Android exposes OpenGL ES, not the desktop GL fallback.
#else
        const std::string why = s_windowError;
#if !defined(_WIN32) && !defined(__APPLE__)
        // Vulkan on the other backend comes before OpenGL on this one. OpenGL
        // then starts where it would have, on the backend tried first.
        if (const char* other = otherVideoDriver()) {
            const std::string first = s_videoDriver;
            logmsg("Vulkan could not start on %s (%s); trying %s", first.c_str(), why.c_str(), other);
            forceVideoDriver(other);
            if (openWindow(scale, true)) return true;
            forceVideoDriver(first.c_str());
        }
#endif
        logmsg("Vulkan could not start (%s); OpenGL instead", why.c_str());
        s_vulkanMissing = "Vulkan could not start: " + why;
        s_vulkanFailure = why;
#endif
    }
    if (openWindow(scale, false)) return true;
#if !defined(_WIN32) && !defined(__APPLE__)
    if (s_windowFailure != WF_WINDOW) return false;
    if (const char* other = otherVideoDriver()) {
        const std::string first = s_videoDriver, firstError = s_windowError;
        logmsg("no window on %s (%s); trying %s", first.c_str(), firstError.c_str(), other);
        forceVideoDriver(other);
        if (openWindow(scale, false)) return true;
        snprintf(s_windowError, sizeof s_windowError, "%s: %s; %s: %s", first.c_str(), firstError.c_str(), other,
                 std::string(s_windowError).c_str());
        s_windowFailure = WF_WINDOW;
    }
#endif
    return false;
}
#endif

#ifdef SMS_GX_HAVE_EGL
void* eglGetProc(const char* name) { return reinterpret_cast<void*>(eglGetProcAddress(name)); }

bool tryEglDisplay(EGLDisplay dpy) {
    EGLint major, minor;
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &major, &minor)) return false;
    if (!eglBindAPI(EGL_OPENGL_API)) return false;
    const EGLint cfgAttr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n) || n < 1) return false;
    const EGLint ctxAttr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                              EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    if (ctx == EGL_NO_CONTEXT) return false;
    if (eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return true;
    // no surfaceless support: fall back to a tiny pbuffer
    const EGLint pbAttr[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLSurface pb = eglCreatePbufferSurface(dpy, cfg, pbAttr);
    return pb != EGL_NO_SURFACE && eglMakeCurrent(dpy, pb, pb, ctx);
}

bool openHeadless(float scale) {
    auto getPlatformDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    auto queryDevices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(eglGetProcAddress("eglQueryDevicesEXT"));
    bool ok = false;
    // Mesa crashes initialising a hardware EGL device when software rendering
    // is forced; go straight to the surfaceless platform then.
    if (getPlatformDisplay && queryDevices && !envTrue("LIBGL_ALWAYS_SOFTWARE")) {
        EGLDeviceEXT devs[8];
        EGLint n = 0;
        if (queryDevices(8, devs, &n))
            for (EGLint i = 0; i < n && !ok; i++) ok = tryEglDisplay(getPlatformDisplay(EGL_PLATFORM_DEVICE_EXT, devs[i], nullptr));
    }
    if (!ok && getPlatformDisplay)
        ok = tryEglDisplay(getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr));
    if (!ok) ok = tryEglDisplay(eglGetDisplay(EGL_DEFAULT_DISPLAY));
    if (!ok) {
        logmsg("headless: no EGL OpenGL 3.3 context (try LIBGL_ALWAYS_SOFTWARE=1)");
        return false;
    }
    if (!GXPC_Init(eglGetProc, scale)) return false;
    // the context moves to the GL thread (gx_glthread.h)
    static EGLDisplay dpy;
    static EGLSurface surf;
    static EGLContext ctx;
    dpy = eglGetCurrentDisplay();
    surf = eglGetCurrentSurface(EGL_DRAW);
    ctx = eglGetCurrentContext();
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (glt::start([](void*) { eglMakeCurrent(dpy, surf, surf, ctx); }, nullptr)) glt::installProxies();
    else eglMakeCurrent(dpy, surf, surf, ctx);
    return true;
}
#endif

#ifdef SMS_GX_HAVE_VULKAN
bool openHeadlessVulkan(float scale) {
    glvk::InitInfo vi;
    vi.vsync = 0;
    if (!glvk::init(vi)) return false;
    s_vulkan = true;
    if (!GXPC_Init(vkGetProc, scale)) {
        glvk::shutdown();
        s_vulkan = false;
        return false;
    }
    if (glt::start([](void*) {}, nullptr)) glt::installProxies();
    return true;
}
#endif

#ifdef SMS_GX_HAVE_METAL
bool openHeadlessMetal(float scale) {
    glmtl::InitInfo mi;
    if (!glmtl::init(mi)) return false;
    s_metal = true;
    if (!GXPC_Init(mtlGetProc, scale)) {
        glmtl::shutdown();
        s_metal = false;
        return false;
    }
    if (glt::start([](void*) {}, nullptr)) glt::installProxies();
    return true;
}
#endif

static char s_capture[1024];   // GXPC_CaptureNext's path, until the next frame is written there
static int s_capture_wait;
extern "C" void GXPC_CaptureNext(const char* path) { snprintf(s_capture, sizeof s_capture, "%s", path ? path : ""); s_capture_wait = 0; }
extern "C" void GXPC_CaptureAfter(const char* path, int frames) { GXPC_CaptureNext(path); s_capture_wait = frames > 0 ? frames : 0; }
static void writeFrame(const void* xfb, const char* path) {
    int w = 0, h = 0;
    if (!GXPC_ReadXFB(xfb, nullptr, &w, &h)) return;
    std::vector<uint8_t> px(size_t(w) * h * 4);
    GXPC_ReadXFB(xfb, px.data(), &w, &h);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(&px[size_t(i) * 4], 1, 3, f);
    fclose(f);
}
void dumpFrame(const void* xfb) {
    if (s_capture[0] && s_capture_wait-- <= 0) { writeFrame(xfb, s_capture); s_capture[0] = 0; }
    static int every = -1;
    static uint32_t from = 0, to = 0xFFFFFFFFu;   // SMS_GX_DUMP_FROM/TO: only frames in [from, to]
    static const char* dir = nullptr;
    if (every < 0) {
        const char* e = getenv("SMS_GX_DUMP_EVERY");
        every = e ? atoi(e) : 0;
        dir = getenv("SMS_GX_DUMP_DIR");
        if (!dir) dir = ".";
        if (const char* f = getenv("SMS_GX_DUMP_FROM")) from = uint32_t(strtoul(f, nullptr, 10));
        if (const char* t = getenv("SMS_GX_DUMP_TO")) to = uint32_t(strtoul(t, nullptr, 10));
    }
    if (every <= 0 || s_frame % uint32_t(every) != 0 || s_frame < from || s_frame > to) return;
    char path[1024];
    snprintf(path, sizeof path, "%s/frame_%06u.ppm", dir, s_frame);
    writeFrame(xfb, path);
}

const void* s_lastXfb;  // the last frame shown (GXPC_PresentAgain)

// The refresh rate paced presents follow: SMS_PRESENT_HZ's (a simulated display), else the window's display's (SDL's
// whole number, which some systems cut to 59 for 59.94 Hz), else 60. At most 240 a second.
double pacedHz() {
    static const double simulated = getenv("SMS_PRESENT_HZ") ? atof(getenv("SMS_PRESENT_HZ")) : 0;
    double hz = simulated;
#ifdef SMS_GX_HAVE_SDL2
    SDL_DisplayMode mode;
    if (hz <= 0 && s_mode == MODE_WINDOW && s_window) {
        const int display = SDL_GetWindowDisplayIndex(s_window);
        if (display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0) hz = mode.refresh_rate % 10 == 9 ? mode.refresh_rate + 1 : mode.refresh_rate;
    }
#endif
    return hz < 30 ? 60 : hz > 240 ? 240 : hz;
}
// how early a copy may come and still be the one presented: half the time between copies, at most a quarter refresh
double pacedMargin() { return std::min(s_pace.gap * 0.5, s_pace.period * 0.25); }
// a paced display copy: whether it is left out (above)
bool pacedSkip(double now) {
    Pacing& p = s_pace;
    if (!p.on || now - p.lastCopy > 0.25) {  // the first in a while is shown, and the schedule starts from it
        p.on = true;
        p.period = 1.002 / pacedHz();
        p.next = now + p.period;
        p.lastCopy = now;
        p.gap = 0;
        return false;
    }
    p.gap = p.gap > 0 ? p.gap + (now - p.lastCopy - p.gap) * 0.1 : now - p.lastCopy;
    p.lastCopy = now;
    const double margin = pacedMargin();
    if (now < p.next - margin) return true;
    p.next = std::max(p.next + p.period, now + p.period - margin);
    return false;
}
// after a paced present that came back at `back`, having waited `waited` for the display (above)
void pacedPresented(double back, double waited) {
    if (waited > s_pace.period * 0.25) s_pace.next = std::max(s_pace.next, back + s_pace.period - 0.0005);
}

// Test aid: SMS_GX_SLOW_MS=n makes each frame of the game n ms longer, as a slower device's would be, from display copy
// SMS_GX_SLOW_FROM on; and each copy's time goes to the log
void slowFrame() {
    static const int ms = getenv("SMS_GX_SLOW_MS") ? atoi(getenv("SMS_GX_SLOW_MS")) : -1;
    if (ms < 0) return;
    static const uint32_t from = getenv("SMS_GX_SLOW_FROM") ? uint32_t(atoi(getenv("SMS_GX_SLOW_FROM"))) : 0;
    if (s_frame < from) return;
    fprintf(stderr, "copy %u at %.1f ms\n", s_frame, nowSeconds() * 1000);
    if (ms) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

void onDisplayCopy(const void* xfb) {
    s_frame++;
    slowFrame();
    s_lastXfb = xfb;
    GXPC_OverlayFrame();
    dumpFrame(xfb);
    const double now = nowSeconds();
    if (s_paceNext) s_pace.lastAsked = now;
    const bool paced = s_paceNext || (s_pace.on && now - s_pace.lastAsked < 0.25);
    s_paceNext = false;
    bool skip = s_skipPresent == 2 || (s_skipPresent && s_presentCost >= kSkipPresentCost);
    if (paced && !skip) skip = pacedSkip(now);
    s_pacedPresent = paced && !skip;
    s_skipPresent = 0;
    s_lastPresent = 0;
    if (!s_autoPresent) return;
    if (skip) sms_gx_pump_events();
    else GXPC_Present(xfb);
}
}  // namespace

namespace gx {
const char* vulkanMissing() { return s_vulkanMissing.c_str(); }

// GXPC_Shutdown: the GL thread ends and the context is current on the
// calling thread again, so the caller may destroy it.
void releaseGlThread() {
#ifdef SMS_GX_HAVE_METAL
    if (s_metal) {  // nothing to unbind; the device ends with the renderer
        glt::stop();
        glmtl::shutdown();
        s_metal = false;
        return;
    }
#endif
#ifdef SMS_GX_HAVE_VULKAN
    if (s_vulkan) {  // nothing to unbind; the device ends with the renderer
        glt::stop();
        glvk::shutdown();
        s_vulkan = false;
        return;
    }
#endif
    if (!glt::active()) return;
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode == MODE_WINDOW && s_window) {
        glt::sync([] { SDL_GL_MakeCurrent(s_window, nullptr); });
        glt::stop();
        SDL_GL_MakeCurrent(s_window, s_glctx);
        return;
    }
#endif
#ifdef SMS_GX_HAVE_EGL
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
    glt::sync([&] {
        dpy = eglGetCurrentDisplay();
        surf = eglGetCurrentSurface(EGL_DRAW);
        ctx = eglGetCurrentContext();
        if (dpy != EGL_NO_DISPLAY) eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    });
    glt::stop();
    if (dpy != EGL_NO_DISPLAY) eglMakeCurrent(dpy, surf, surf, ctx);
#else
    glt::stop();
#endif
}

// What the settings menu (gx_settings.cpp) changes in the window. 0 when there is no window.
bool platformHasWindow() { return s_mode == MODE_WINDOW; }
int platformVsync() { return s_vsync; }  // 0 off, 1 on, -1 adaptive
// The GL thread: the swap interval is the context's. Adaptive is on where the driver has no adaptive
// vsync, and the call says so by returning false.
bool platformSetVsync(int mode) {
    s_vsync = mode;
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode != MODE_WINDOW || hdrActive()) return true;  // HDR waits for the display itself (hdrFramePresent)
#ifdef SMS_GX_HAVE_METAL
    if (s_metal) {
        glmtl::setSwapInterval(mode);
        return true;
    }
#endif
#ifdef SMS_GX_HAVE_VULKAN
    if (s_vulkan) {  // the swap chain is made again with the present mode at the next present
        glvk::setSwapInterval(mode);
        return true;
    }
#endif
    if (SDL_GL_SetSwapInterval(mode) != 0 && mode < 0) {
        SDL_GL_SetSwapInterval(1);
        s_vsync = 1;
        return false;
    }
#endif
    return true;
}
// What the window is, or will be when the event pump has done what was asked of it.
bool platformFullscreen() {
#ifdef SMS_GX_HAVE_SDL2
    const int asked = s_fullscreenRequest;
    return asked >= 0 ? asked != 0 : s_isFullscreen;
#else
    return false;
#endif
}
// The window is the event pump's: this only asks, and the next pump does it.
void platformRequestFullscreen(bool on) { s_fullscreenRequest = on ? 1 : 0; }

// The fullscreen type: exclusive (the display switches to a size) or borderless. As with fullscreen, what
// is asked counts until the pump has done it.
bool platformExclusive() {
#ifdef SMS_GX_HAVE_SDL2
    const int asked = s_exclusiveRequest;
    return asked >= 0 ? asked != 0 : s_exclusive;
#else
    return false;
#endif
}
void platformRequestExclusive(bool on) { s_exclusiveRequest = on ? 1 : 0; }

// The size exclusive fullscreen switches to; 0 x 0 is the desktop's.
void platformFullscreenSize(int* w, int* h) {
#ifdef SMS_GX_HAVE_SDL2
    const int asked = s_sizeRequest;
    *w = asked >= 0 ? asked >> 16 : s_fsW;
    *h = asked >= 0 ? asked & 0xffff : s_fsH;
#else
    *w = *h = 0;
#endif
}
void platformRequestFullscreenSize(int w, int h) {
    s_sizeRequest = (std::min(std::max(w, 0), 0xffff) << 16) | std::min(std::max(h, 0), 0xffff);
}
// The sizes a display can switch to at its desktop's refresh rate (every mode when the driver names none
// at it), each once, ascending. Sizes below the game's own 640x480 (320x240 and the like, which drivers
// still list) are left out: the picture would be smaller than the game draws it.
std::vector<DisplaySize> platformFullscreenSizes(int display) {
    std::vector<DisplaySize> sizes;
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode != MODE_WINDOW) return sizes;
    SDL_DisplayMode desktop = {};
    if (SDL_GetDesktopDisplayMode(display, &desktop) != 0) return sizes;
    const int modes = SDL_GetNumDisplayModes(display);
    for (int pass = 0; pass < 2 && sizes.empty(); pass++)
        for (int i = 0; i < modes; i++) {
            SDL_DisplayMode m = {};
            if (SDL_GetDisplayMode(display, i, &m) != 0 || m.w < 640 || m.h < 480) continue;
            if (pass == 0 && m.refresh_rate != desktop.refresh_rate) continue;
            sizes.push_back({m.w, m.h});
        }
    std::sort(sizes.begin(), sizes.end(),
              [](const DisplaySize& a, const DisplaySize& b) { return a.w != b.w ? a.w < b.w : a.h < b.h; });
    sizes.erase(std::unique(sizes.begin(), sizes.end(),
                            [](const DisplaySize& a, const DisplaySize& b) { return a.w == b.w && a.h == b.h; }),
                sizes.end());
#else
    (void)display;
#endif
    return sizes;
}

// The displays (0 is the primary one, SDL's order), and the one the window is on, or will be.
int platformDisplayCount() {
#ifdef SMS_GX_HAVE_SDL2
    return s_mode == MODE_WINDOW ? std::max(0, SDL_GetNumVideoDisplays()) : 0;
#else
    return 0;
#endif
}
int platformDisplay() {
#ifdef SMS_GX_HAVE_SDL2
    const int asked = s_displayRequest;
    if (asked >= 0) return asked;
    return s_mode == MODE_WINDOW && s_window ? std::max(0, SDL_GetWindowDisplayIndex(s_window)) : 0;
#else
    return 0;
#endif
}
void platformRequestDisplay(int index) { s_displayRequest = std::max(0, index); }

// Mouse look (SMS_MOUSE_CAMERA).
bool platformMouseLook() {
#ifdef SMS_GX_HAVE_SDL2
    const int asked = s_mouseLookRequest;
    return asked >= 0 ? asked != 0 : s_mouseCamera;
#else
    return false;
#endif
}
void platformRequestMouseLook(bool on) { s_mouseLookRequest = on ? 1 : 0; }

// Raw mouse input (SMS_MOUSE_RAW), and whether it makes a difference here (Windows, X11).
bool platformRawMouse() {
#ifdef SMS_GX_HAVE_SDL2
    const int asked = s_rawMouseRequest;
    return asked >= 0 ? asked != 0 : s_rawMouse;
#else
    return true;
#endif
}
bool platformRawMouseMatters() {
#ifdef SMS_GX_HAVE_SDL2
    return s_window && rawMouseMatters();
#else
    return false;
#endif
}
void platformRequestRawMouse(bool on) { s_rawMouseRequest = on ? 1 : 0; }

// FSR 1 and NIS modes (see fsrScale): the one SMS_FSR_MODE named, or -1; and the internal resolution a mode
// makes for the picture as it is on screen now, 0 where there is no window to measure.
int platformFsrModeAtStart() {
#ifdef SMS_GX_HAVE_SDL2
    return fsrModeByName(getenv("SMS_FSR_MODE"));
#else
    return -1;
#endif
}
float platformFsrScale(int mode) {
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode != MODE_WINDOW || !s_window || mode < 0 || mode >= kFsrModeCount) return 0.0f;
    int w = 0, h = 0;
    windowDrawableSize(&w, &h);
    if (w <= 0 || h <= 0) return 0.0f;
    return fsrInternalScale(kFsrModes[mode].ratio, float(w), float(h), postSettings().aspect == 1, nullptr);
#else
    (void)mode;
    return 0.0f;
#endif
}
}  // namespace gx

extern "C" {

int GXPC_ParseArgs(int* argc, char** argv) {
    int out = 1;
    for (int i = 1; i < *argc; i++) {
        const char* a = argv[i];
        if (strcmp(a, "--headless") == 0) s_forceHeadless = 1;
        else if (strcmp(a, "--window") == 0) s_forceHeadless = 0;
        else if (strcmp(a, "--vsync") == 0) s_vsync = 1;
        else if (strcmp(a, "--metal") == 0) s_wantMetal = 1;
        else if (strcmp(a, "--vulkan") == 0) s_wantVulkan = 1, s_wantMetal = 0;
        else if (strcmp(a, "--opengl") == 0) s_wantVulkan = 0, s_wantMetal = 0;
        else if (strcmp(a, "--display-info") == 0) {  // for the launcher: what Windows reports for each display
            GXPC_PrintDisplayInfo();
            exit(0);
        }
        else {
            argv[out++] = argv[i];
            continue;
        }
    }
    int removed = *argc - out;
    *argc = out;
    argv[out] = nullptr;
    return removed;
}

void GXPC_SetHeadless(int headless) { s_forceHeadless = headless ? 1 : 0; }

void GXPC_SetWindowIcon(const uint8_t* rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return;
    s_icon.assign(rgba, rgba + (size_t)w * h * 4);
    s_iconW = w;
    s_iconH = h;
#ifdef SMS_GX_HAVE_SDL2
    applyIcon();
#endif
}
void GXPC_SetWindowTitle(const char* title) {
    if (!title || !*title) return;
    s_title = title;
#ifdef SMS_GX_HAVE_SDL2
    if (s_window) SDL_SetWindowTitle(s_window, s_title.c_str());
#endif
}
const char* GXPC_WindowTitle(void) { return s_title.c_str(); }
void GXPC_SetAutoPresent(int enable) { s_autoPresent = enable != 0; }
void GXPC_SkipNextPresent(int skip) { s_skipPresent = skip; }
void GXPC_PaceNextPresent(void) { s_paceNext = true; }
double GXPC_LastPresentSeconds(void) { return s_lastPresent; }
void GXPC_SavePipelineCacheSoon(void) {
#ifdef SMS_GX_HAVE_VULKAN
    if (s_vulkan) glvk::savePipelineCacheSoon();
#endif
}
int GXPC_MouseCaptured(void) {
#ifdef SMS_GX_HAVE_SDL2
    return s_mouseCaptured;
#else
    return 0;
#endif
}
int GXPC_GameInputBlocked(void) { return menuVisible(); }
int GXPC_RequestQuit(void) {
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode != MODE_WINDOW || !s_window) return 0;
    if (cheatMenuVisible()) cheatMenuToggle();
    if (warpMenuVisible()) warpMenuToggle();
    quitPromptOpen();
    syncMenuInput();
    return 1;
#else
    return 0;
#endif
}
void GXPC_GamePointer(int open) {
    s_gamePointer = open != 0;
    s_gameClick = 0;
}

int GXPC_GameClick(int* x, int* y) {
    const uint32_t e = s_gameClick.exchange(0);
    *x = int((e >> 14) & 0x3FFF) - 8192;
    *y = int(e & 0x3FFF);
    return int(e >> 28);
}

// The game's settings menu is up (1) or closed (0): like the cheat and warp menus, it frees the mouse
// that mouse look holds, and mouse look takes it back when the menu closes. The event pump does it.
void GXPC_SettingsMenuOpen(int open) {
    s_settingsMenuOpen = open != 0;
    if (open) GXPC_SavePipelineCacheSoon();
}
int GXPC_SettingsMenuIsOpen(void) { return s_settingsMenuOpen ? 1 : 0; }
int GXPC_IsHeadless(void) { return s_mode != MODE_WINDOW; }
uint32_t GXPC_FrameCount(void) { return s_frame; }

#if defined(_WIN32) && defined(SMS_GX_HAVE_SDL2)
// Whether Windows is out of window handles (USER objects: the process's quota or the session's table) or the desktop
// heap they come from: the error a window of its own is refused with, or 0 when one can be made.
static unsigned long windowsOutOfWindows() {
    SetLastError(0);
    if (const HWND probe = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr)) {
        DestroyWindow(probe);
        return 0;
    }
    const DWORD code = GetLastError();
    return code == ERROR_NO_MORE_USER_HANDLES || code == ERROR_NOT_ENOUGH_MEMORY || code == ERROR_OUTOFMEMORY ? code : 0;
}
#endif

int GXPC_InitAuto(float efbScale) {
    if (rendererReady()) return 1;
    if (const char* e = getenv("SMS_GX_SCALE")) efbScale = atof(e) >= 1.0 ? std::min(8.0f, float(atof(e))) : efbScale;
    if (envTrue("SMS_VSYNC")) s_vsync = strcmp(getenv("SMS_VSYNC"), "adaptive") == 0 ? -1 : 1;
    // SMS_GX_BACKEND=none: no window, no context, nothing drawn (a dedicated
    // server: the game runs on, as on a computer with no OpenGL at all)
    const char* backend = getenv("SMS_GX_BACKEND");
    if (backend && !strcmp(backend, "none")) {
        logmsg("renderer none: nothing is drawn");
        return 0;
    }
    bool headless;
    if (s_forceHeadless >= 0) headless = s_forceHeadless != 0;
    else if (envTrue("SMS_HEADLESS")) headless = true;
    // Otherwise a window: SDL finds out whether there is a display (see
    // findDesktop for a session that lost DISPLAY / WAYLAND_DISPLAY).
    else headless = false;
    g_displayCopyHook = onDisplayCopy;
#ifdef SMS_GX_HAVE_SDL2
    if (!headless) {
        if (openWindowAnyBackend(efbScale)) {
            s_mode = MODE_WINDOW;
            s_windowMadeAt = nowSeconds();
            return 1;
        }
        if (s_windowFailure == WF_WINDOW) {
            // A display is there but no window could be made. Running on
            // invisibly (sound, no picture) would leave the player nothing to
            // close; say why and stop instead, with the reason as the FATAL line
            // the launcher shows. --headless / SMS_HEADLESS=1 still run without
            // a window.
            char reason[768];
#ifdef _WIN32
            // Windows out of window handles (player report 1584013915, Dec 20: a fresh game's window, Vulkan and
            // OpenGL alike, refused with ERROR_NO_MORE_USER_HANDLES): no driver is at fault, and updating one
            // won't help. Asked again with a window of no consequence, as SDL's own error is in Windows' language.
            if (const unsigned long code = windowsOutOfWindows()) {
                snprintf(reason, sizeof reason,
                         "Windows had no room for the game's window: it has run out of window handles (error %lu: %s). "
                         "Restart the computer to free them. If it happens again, a program left running is using them up",
                         code, s_windowError);
                logmsg("no window could be opened: Windows is out of window handles (error %lu; the game holds %lu of its own)",
                       code, (unsigned long)GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
                fatal("%s", reason);
            }
#endif
            if (!s_vulkanFailure.empty())  // both backends tried (Player reports f3f17eea, bc126a5f: no GPU driver at all)
                snprintf(reason, sizeof reason,
                         "no working graphics driver: Vulkan (%s) and OpenGL (%s). This system needs a Vulkan or OpenGL 3.3 driver",
                         s_vulkanFailure.c_str(), s_windowError);
            else
                snprintf(reason, sizeof reason, "%s could not open its window (%s)", s_title.c_str(), s_windowError);
            char msg[1024];
#ifdef __ANDROID__
            snprintf(msg, sizeof msg, "%s can't draw on this phone (%s).\n\nPlease export the game log and send it, so it can be fixed.",
                     s_title.c_str(), s_windowError);
#else
            snprintf(msg, sizeof msg, "%s.\n\nUpdating your graphics drivers, or setting SDL_VIDEODRIVER=x11 or =wayland, may help.",
                     reason);
#endif
            logmsg("no window could be opened on this display (%s); exiting", s_windowError);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, s_title.c_str(), msg, nullptr);
#ifdef __ANDROID__
            _exit(1);  // (exit takes the libraries down under Android's drawing thread, which then crashes)
#else
            fatal("%s", reason);
#endif
        }
        logmsg("no display (%s), continuing headless", s_windowError);
    }
#endif
#ifdef SMS_GX_HAVE_METAL
    if (wantMetal()) {
        if (openHeadlessMetal(efbScale)) {
            s_mode = MODE_HEADLESS;
            logmsg("headless Metal device ready");
            return 1;
        }
        logmsg("headless: Metal could not start; Vulkan instead");
        s_wantVulkan = 1;
    }
#endif
#ifdef SMS_GX_HAVE_VULKAN
    if (wantVulkan()) {
        if (openHeadlessVulkan(efbScale)) {
            s_mode = MODE_HEADLESS;
            logmsg("headless Vulkan device ready");
            return 1;
        }
        logmsg("headless: Vulkan could not start; OpenGL instead");
        s_vulkanMissing = "Vulkan could not start";
    }
#endif
#ifdef SMS_GX_HAVE_EGL
    if (openHeadless(efbScale)) {
        s_mode = MODE_HEADLESS;
        logmsg("headless OpenGL context ready");
        return 1;
    }
#endif
    (void)headless;
    logmsg("no OpenGL context could be created; rendering is disabled");
    return 0;
}

static std::atomic<bool> s_wideAuto{false};  // GXPC_SetWidescreenAuto
void GXPC_SetWidescreenAuto(int on) { s_wideAuto = on != 0; }

#ifdef SMS_GX_HAVE_SDL2
// GXPC_SetWidescreenAuto: on the game thread, between frames. A shape is taken once the window has
// kept it for a few frames, so dragging an edge does not rebuild the frame at every step.
#ifdef __ANDROID__
// FSR 1's and NIS's modes follow the window too: a phone opens it upright and turns it sideways after, and
// the player can turn the phone in the middle of a game.
static void followFsrScale() {
    static float seen = 0.0f;
    static int steady = 0;
    const int mode = settingsFsrMode();
    if (mode < 0 || !rendererReady() || (SDL_GetWindowFlags(s_window) & SDL_WINDOW_MINIMIZED)) return;
    const float want = platformFsrScale(mode);
    if (want <= 0.0f) return;
    if (fabsf(want - seen) > 0.005f) {
        seen = want;
        steady = 0;
        return;
    }
    if (++steady != 10) return;
    bool ok = true;
    glt::sync([&] {
        if (fabsf(want - efbScale()) < 0.005f) return;
        ok = rendererResize(want, rendererMsaa());
        if (ok) textureResetSamplers(textureAniso());
        logmsg("the window's size: internal resolution scale %.2f%s", double(want), ok ? "" : ": failed");
    });
}
#endif

static void followWindowShape() {
    static int lastW = 0, lastH = 0, steady = 0;
    if (!s_wideAuto || !rendererReady() || (SDL_GetWindowFlags(s_window) & SDL_WINDOW_MINIMIZED)) return;
    int w = 0, h = 0;
    windowDrawableSize(&w, &h);
    if (w <= 0 || h <= 0) return;
    PictureArea fit, area;
    if (pictureArea(w, h, &fit, &area)) w = int(area.w + 0.5f), h = int(area.h + 0.5f);  // (its shape, then)
    if (w <= 0 || h <= 0) return;
    if (w != lastW || h != lastH) {
        lastW = w;
        lastH = h;
        steady = 0;
        return;
    }
    if (++steady != 10) return;
    // as wide as the window, 4:3 at the narrowest and 4:1 at the widest
    const float want = std::max(1.0f, std::min(3.0f, float(w) / float(h) * 0.75f));
    if (int(640.0f * want + 1.0f) / 2 == int(640.0f * GXPC_GetWidescreen() + 1.0f) / 2) return;  // the same EFB
    bool ok = true;
    glt::sync([&] { ok = rendererSetWide(want); });
    if (ok) logmsg("widescreen: following the window (%dx%d), %.3f times 4:3", w, h, double(want));
    else logmsg("widescreen: a frame %.3f times 4:3 wide did not fit; keeping %.3f", double(want),
                double(GXPC_GetWidescreen()));
}
#endif

// SMS_TEST_GL_STALL=frame:ms[:busy][,frame:ms...] (a test aid): the swap of that frame stands still ms milliseconds
// where the driver's calls run (the GL thread, else the game's), as a driver compiling a shader the frame drew does;
// with busy, marked as a swapchain call is (glt::busy), as glvk's vkQueuePresentKHR is.
static void testGlStall() {
    static long at[8][3];
    static int n = -1;
    if (n < 0) {
        n = 0;
        for (const char* e = getenv("SMS_TEST_GL_STALL"); e && *e && n < 8;) {
            if (sscanf(e, "%ld:%ld", &at[n][0], &at[n][1]) == 2) {
                const char* next = strchr(e, ',');
                const char* busy = strstr(e, ":busy");
                at[n][2] = busy && (!next || busy < next);
                n++;
            }
            e = strchr(e, ',');
            if (e) e++;
        }
    }
    for (int i = 0; i < n; i++)
        if (at[i][0] == long(s_frame)) {
            logmsg("test: the swap of frame %u stands still %ld ms%s", s_frame, at[i][1], at[i][2] ? ", in a marked call" : "");
            const char* before = at[i][2] ? glt::busy("the SMS_TEST_GL_STALL test's call") : nullptr;
            std::this_thread::sleep_for(std::chrono::milliseconds(at[i][1]));
            if (at[i][2]) glt::busy(before);
        }
}

void GXPC_Present(const void* xfb) {
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode == MODE_WINDOW && s_window) {
        int w = 0, h = 0;
        windowDrawableSize(&w, &h);
        double t0 = 0, t1 = 0, tSwapped = 0;
        // HDR (gx_hdr.cpp): Direct3D's swap chain is used on this thread, the window's, because DXGI may wait
        // for the window's thread, which must not be the one waiting for the GL thread below. So the picture's
        // size is settled here, and Direct3D presents here once the GL thread has drawn the picture. Settling
        // it can end HDR (then this frame goes to the window as usual).
        const bool hdrReady = hdrActive() && hdrFramePrepare(w, h);
        const bool hdr = hdrActive();
        // on the GL thread, after what the frame queued before (the frame's
        // own work, which is not timed as presenting); this thread waits for
        // the swap, as it did when it made it
        bool shown = true;
        const double waited0 = glt::waitedSeconds();
        glt::sync([&] {
            t0 = nowSeconds();
            testGlStall();
            if (hdr && !(hdrReady && hdrFrameBegin())) {  // minimised: nothing to show
                shown = false;
                return;
            }
#ifdef SMS_GX_HAVE_VULKAN
            if (s_vulkan) glvk::setDefaultFramebufferSize(w, h);
#endif
#ifdef SMS_GX_HAVE_METAL
            if (s_metal) glmtl::setDefaultFramebufferSize(w, h);
#endif
            GXPC_PresentXFB(xfb, w, h);
            modLayerRender(w, h);
            gbaOverlayRender(w, h);
            gamePanelRender(w, h);
            touchOverlayRender(w, h);
            GXPC_OverlayDraw(w, h);
            cheatMenuRender(w, h);
            warpMenuRender(w, h);
            quitPromptRender(w, h);
            savestateOverlayRender(w, h);
            autosaveOverlayRender(w, h);
            extOverlayRender(w, h);
            captureWindow(s_frame, w, h);
            t1 = nowSeconds();
            if (hdr) hdrFrameEnd();  // unlock the picture (or copy it) for Direct3D, which presents it below
#ifdef SMS_GX_HAVE_VULKAN
            else if (s_vulkan) glvk::present();
#endif
#ifdef SMS_GX_HAVE_METAL
            else if (s_metal) glmtl::present();
#endif
            else SDL_GL_SwapWindow(s_window);
            tSwapped = nowSeconds();
        });
        {  // the wait for the frame's queued work counts as GX's, the rest is presenting
            const double waited = glt::waitedSeconds() - waited0;
            g_presentWaited += waited;
            g_presentDrain += std::max(0.0, waited - (shown ? tSwapped - t0 : 0.0));
        }
        if (!shown) return;
        if (hdr) {  // Direct3D's part of the swap, with its wait for the display
            const double tPresent = nowSeconds();
            hdrFramePresent(s_vsync != 0);
            tSwapped += nowSeconds() - tPresent;
        }
        const double tBack = nowSeconds();
        waitSimulatedRefresh();
        double t2 = nowSeconds();
        g_presentSeconds += t1 - t0;
        g_swapSeconds += (tSwapped - t1) + (t2 - tBack);
        s_lastPresent = (tSwapped - t0) + (t2 - tBack);
        s_presentCost += (s_lastPresent - s_presentCost) * 0.1;
        if (s_pacedPresent) pacedPresented(t2, (tSwapped - t1) + (t2 - tBack));
        GXPC_EndPresent();
        sms_gx_pump_events();
        followWindowShape();
#ifdef __ANDROID__
        followFsrScale();
#endif
    }
#else
    (void)xfb;
#endif
#ifdef SMS_GX_HAVE_VULKAN
    // headless: no window to show, but the frame's commands are submitted
    // (with as many frames in flight as a window has), as a GL driver would
    if (s_mode == MODE_HEADLESS && s_vulkan) glt::post([] { glvk::present(); });
#endif
#ifdef SMS_GX_HAVE_METAL
    if (s_mode == MODE_HEADLESS && s_metal) glt::post([] { glmtl::present(); });
#endif
}

// The last frame again, with the overlays as they are now: a game held still (a
// paused replay) keeps its window drawn and answering.
void GXPC_PresentAgain(void) {
    if (s_autoPresent && s_lastXfb) GXPC_Present(s_lastXfb);
    else sms_gx_pump_events();
}

void sms_gx_set_event_callback(void (*cb)(const union SDL_Event*)) {
#ifdef SMS_GX_HAVE_SDL2
    s_eventCb = cb;
#else
    (void)cb;
#endif
}

// Native mods' key hook (GXPC_SetKeyHook): set and called on the game thread.
static GXPCKeyHook s_modKeyHook;
extern "C" void GXPC_SetKeyHook(GXPCKeyHook hook) { s_modKeyHook = hook; }

#ifdef SMS_GX_HAVE_SDL2
// A key event for the native mods; true when one consumed it.
static bool modKeyEvent(const SDL_Event& ev) {
    if (!s_modKeyHook) return false;
    const Uint16 m = ev.key.keysym.mod;
    const int mods = (m & KMOD_SHIFT ? 1 : 0) | (m & KMOD_CTRL ? 2 : 0) | (m & KMOD_ALT ? 4 : 0);
    return s_modKeyHook(int(ev.key.keysym.scancode), ev.type == SDL_KEYDOWN, ev.key.repeat != 0, mods) != 0;
}

extern "C" void GXPC_NoteInputDevice(int controller, int sdlType, const char* name);

// The controllers connected, pressed yet or not (split-screen co-op's hint, platform/pad).
extern "C" int GXPC_ControllerCount(void) { return int(s_pads.size()); }

// A multiplayer guest (SMS_MULTIPLAYER=join): the warp and cheat menus are the
// host's, as the stage and the game's rules are (a guest's warp left the others).
static bool multiplayerGuest() {
    static const bool guest = [] {
        const char* e = getenv("SMS_MULTIPLAYER");
        return e && !strcmp(e, "join");
    }();
    return guest;
}
static void guestMenuRefused(const char* menu) {
    static bool told[2];
    bool& t = told[menu[0] == 'c'];
    if (!t) logmsg("multiplayer: the %s menu is the host's; not opening it in a joined game", menu);
    t = true;
}

// Tell the button prompts which device the player last used: a key, mouse
// click or mouse movement means keyboard and mouse; a button or a stick pushed
// well off centre means that controller.
static void noteInputDevice(const SDL_Event& ev) {
    SDL_JoystickID which = -1;
    if (ev.type == SDL_CONTROLLERBUTTONDOWN) which = ev.cbutton.which;
    else if (ev.type == SDL_CONTROLLERAXISMOTION && (ev.caxis.value > 16000 || ev.caxis.value < -16000))
        which = ev.caxis.which;
    else if (ev.type == SDL_KEYDOWN || ev.type == SDL_MOUSEBUTTONDOWN ||
             (ev.type == SDL_MOUSEMOTION && ev.motion.xrel * ev.motion.xrel + ev.motion.yrel * ev.motion.yrel > 25)) {
        GXPC_NoteInputDevice(0, 0, "");
        return;
    }
    if (which < 0) return;
    s_rumblePad = which;
    for (const Pad& p : s_pads)
        if (p.id == which) GXPC_NoteInputDevice(1, p.type, p.name.c_str());
}
#endif

#ifdef SMS_GX_HAVE_SDL2
// SMS_TEST_KEYS=frame:key,... (a test aid): a press and release of each key (SDL's name: F9, Down, Return)
// at that GX frame, as if typed, for checking the menus with SMS_WINDOW_SHOTS.
static void pushTestKeys() {
    static std::vector<std::pair<uint32_t, SDL_Scancode>> keys;
    static bool parsed = false;
    static size_t next = 0;
    if (!parsed) {
        parsed = true;
        if (const char* e = getenv("SMS_TEST_KEYS")) {
            std::string all = e;
            size_t at = 0;
            while (at < all.size()) {
                size_t end = all.find(',', at);
                if (end == std::string::npos) end = all.size();
                const std::string item = all.substr(at, end - at);
                const size_t colon = item.find(':');
                if (colon != std::string::npos) {
                    const SDL_Scancode sc = SDL_GetScancodeFromName(item.substr(colon + 1).c_str());
                    if (sc != SDL_SCANCODE_UNKNOWN) keys.push_back({uint32_t(strtoul(item.c_str(), nullptr, 10)), sc});
                }
                at = end + 1;
            }
        }
    }
    while (next < keys.size() && keys[next].first <= s_frame) {
        for (int up = 0; up < 2; up++) {
            SDL_Event ev{};
            ev.type = up ? SDL_KEYUP : SDL_KEYDOWN;
            ev.key.type = ev.type;
            ev.key.state = up ? SDL_RELEASED : SDL_PRESSED;
            ev.key.keysym.scancode = keys[next].second;
            ev.key.keysym.sym = SDL_GetKeyFromScancode(keys[next].second);
            ev.key.windowID = s_window ? SDL_GetWindowID(s_window) : 0;
            SDL_PushEvent(&ev);
        }
        logmsg("test key %s at frame %u", SDL_GetScancodeName(keys[next].second), s_frame);
        next++;
    }
}
#endif

// sms_gx_set_held_callback. On Windows, pressing the mouse on the window's title bar or edge has DefWindowProc run
// a loop of its own to move or size the window, inside the SDL_PumpEvents that dispatched the press, until the button
// is let go: the game's thread is held there, and the game with it. The host says which of its pumps are places where
// its callback may run (sms_gx_pump_events_held_ok); a press waiting at any other pump is left for the next of those.
// A timer set on the window for each such pump goes off only inside that loop (a pump is over in well under its
// 10 ms), and runs the callback, every 10 ms while held.
#ifdef SMS_GX_HAVE_SDL2
static void (*s_heldCb)(void);
static bool s_heldOk;        // the pump in progress is sms_gx_pump_events_held_ok's
static bool s_inHeld;        // the callback is running (whatever it does, the window's events wait)
static double s_pumpStart;   // when that pump's SDL_PumpEvents began; 0 outside one
static void runHeld() {
    if (!s_heldCb || !s_heldOk || s_inHeld || s_pumpStart == 0 || nowSeconds() - s_pumpStart < 0.02) return;
    s_inHeld = true;
    s_heldCb();
    s_inHeld = false;
}
#endif
#if defined(SMS_GX_HAVE_SDL2) && defined(_WIN32)
static double s_heldOkLast;  // when the last held-ok pump on the window's thread began
static void CALLBACK heldTimer(HWND, UINT, UINT_PTR, DWORD) { runHeld(); }
// the window, for a pump on its own thread (only that thread gets its messages and can be held)
static HWND ownWindow() {
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!s_window || !SDL_GetWindowWMInfo(s_window, &wm) || wm.subsystem != SDL_SYSWM_WINDOWS) return nullptr;
    return GetWindowThreadProcessId(wm.info.win.window, nullptr) == GetCurrentThreadId() ? wm.info.win.window : nullptr;
}
struct HeldTimer {
    HWND hwnd = nullptr;
    HeldTimer() {
        if (!s_heldCb || !s_heldOk || !(hwnd = ownWindow())) return;
        s_heldOkLast = s_pumpStart = nowSeconds();
        SetTimer(hwnd, reinterpret_cast<UINT_PTR>(&s_pumpStart), USER_TIMER_MINIMUM, heldTimer);
    }
    ~HeldTimer() {
        if (!hwnd) return;
        KillTimer(hwnd, reinterpret_cast<UINT_PTR>(&s_pumpStart));
        s_pumpStart = 0;
    }
};
// Any other pump leaves a press on the title bar or edge (or a click there) for the next held-ok pump, a retrace away
// at most, while those keep coming on the window's thread (the game reads its controllers each retrace); without them
// for a tenth of a second, every pump takes it as before. The window's own procedure, put in front of SDL's
// (leftPressProc), keeps those messages back in such a pump, as handled, and the pump posts them again once
// SDL_PumpEvents is over (postLeftPresses), in their order, for the next.
// Until Dec 13 each such pump first looked for a press with a PeekMessage filtered to those messages, and left the
// whole pump for the next when it found one. Windows takes the window of a thread that keeps looking at its queue
// with a filter as Not Responding (IsHungAppWindow, the ghost window: "the screen went white"), though every frame's
// pump took all of its messages: player reports 33249854, 73195553 and 89636190 (Dec 13, Beta, all Vulkan, each after
// the player went to another window) logged IsHungAppWindow true with the window's messages taken 0.0 s before, and
// smoovplay's IsHungAppWindow measurements found the same for a PeekMessage filtered to WM_HOTKEY each frame (hung at
// 5 s, never without it). So no pump looks at the queue that way now.
static bool s_pumpLeavesPresses;   // the SDL_PumpEvents under way is a pump that leaves presses (window's thread)
static HWND s_procWindow;          // the window leftPressProc is in front of
static WNDPROC s_sdlProc;          //   and SDL's procedure behind it
static struct LeftPress { UINT msg; WPARAM w; LPARAM l; } s_leftPresses[8];
static int s_leftCount;
static LRESULT CALLBACK leftPressProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg >= WM_NCLBUTTONDOWN && msg <= WM_NCMBUTTONDBLCLK && hwnd == s_procWindow && s_pumpLeavesPresses &&
        s_leftCount < int(sizeof s_leftPresses / sizeof s_leftPresses[0])) {
        s_leftPresses[s_leftCount++] = {msg, w, l};
        return 0;
    }
    return CallWindowProcW(s_sdlProc, hwnd, msg, w, l);
}
// Before a pump on the window's thread: whether it leaves presses for the next held-ok pump, with leftPressProc in
// front of SDL's procedure (once for each window SDL makes)
static bool leavePressesForHeldOk(HWND own) {
    if (!s_heldCb || s_heldOk || !own || nowSeconds() - s_heldOkLast > 0.1) return false;
    if (own != s_procWindow) {
        const WNDPROC sdl = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(own, GWLP_WNDPROC));
        if (!sdl || sdl == leftPressProc) return false;
        s_sdlProc = sdl;
        s_procWindow = own;
        SetWindowLongPtrW(own, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(leftPressProc));
    }
    return true;
}
// After it: the presses it left, posted again for the next pump; how many
static unsigned postLeftPresses() {
    const int n = s_leftCount;
    for (int i = 0; i < n; i++) PostMessageW(s_procWindow, s_leftPresses[i].msg, s_leftPresses[i].w, s_leftPresses[i].l);
    s_leftCount = 0;
    return unsigned(n);
}
// Pressed on the title bar and held still, Windows first waits for the mouse to move (about half a second) before
// that loop starts. A mouse move at the cursor, posted with the press, starts it at once, and the timer with it, as
// SDL 3 does (SDL_windowsevents.c, WM_NCLBUTTONDOWN: "fix for 500ms hang after user clicks on the title bar").
// SDL's hook sees each message SDL takes from the queue, before dispatching it.
static void SDLCALL heldHook(void*, void* hwnd, unsigned int message, Uint64 wParam, Sint64) {
    if (message != WM_NCLBUTTONDOWN || wParam != HTCAPTION || !s_heldCb || !s_heldOk) return;
    POINT at;
    if (!GetCursorPos(&at) || !ScreenToClient(static_cast<HWND>(hwnd), &at)) return;
    PostMessageW(static_cast<HWND>(hwnd), WM_MOUSEMOVE, 0, MAKELPARAM(at.x, at.y));
}
#endif
#ifdef SMS_GX_HAVE_SDL2
static unsigned long currentThreadId() {
#ifdef _WIN32
    return GetCurrentThreadId();
#else
    return (unsigned long)std::hash<std::thread::id>{}(std::this_thread::get_id());
#endif
}
// Whether this thread is the window's, the one Windows gives its messages to (elsewhere, any thread pumps them)
static bool onWindowThread() {
#ifdef _WIN32
    static HWND hwnd = nullptr;
    DWORD owner = hwnd ? GetWindowThreadProcessId(hwnd, nullptr) : 0;
    if (!owner) {   // (found once, and again should the window be made anew)
        SDL_SysWMinfo wm;
        SDL_VERSION(&wm.version);
        if (!s_window || !SDL_GetWindowWMInfo(s_window, &wm) || wm.subsystem != SDL_SYSWM_WINDOWS) return true;
        hwnd = wm.info.win.window;
        owner = GetWindowThreadProcessId(hwnd, nullptr);
        s_windowNative = hwnd;
    }
    s_windowThread = owner;
    return owner == GetCurrentThreadId();
#else
    return true;
#endif
}
// SMS_TEST_PAD_LOCK=frame:ms (a test aid, any system): from that GX frame on, another thread holds the controllers'
// lock ms milliseconds, as a rumble send that doesn't come back would: the game goes on and the window's messages wait
static void testPadLockHold() {
    static long frame = -1, ms = 0;
    static bool done = false;
    if (done) return;
    if (frame < 0) {
        const char* e = getenv("SMS_TEST_PAD_LOCK");
        if (!e || sscanf(e, "%ld:%ld", &frame, &ms) != 2) { done = true; return; }
    }
    if (s_frame < unsigned(frame)) return;
    done = true;
    logmsg("test: the controllers' lock held %ld ms from frame %u", ms, s_frame);
    std::thread([] {
        PadHold l("the SMS_TEST_PAD_LOCK test");
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }).detach();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));   // (so this very pump finds it held)
}
#endif
#ifdef SMS_GX_HAVE_SDL2
// SMS_TEST_WINDOW_HOLD=frame:ms[:off] (a test aid, any system): the first held-ok pump from that GX frame on is held
// ms milliseconds, as Windows holds one while the window is dragged, the held callback running every 10 ms as on
// Windows (with off, not at all: Windows before the callback).
static void testWindowHold() {
    static long frame = -1, ms = 0;
    static bool off = false, done = false;
    if (done || !s_heldOk) return;
    if (frame < 0) {
        const char* e = getenv("SMS_TEST_WINDOW_HOLD");
        if (!e || sscanf(e, "%ld:%ld", &frame, &ms) != 2) { done = true; return; }
        off = strstr(e, ":off") != nullptr;
    }
    if (s_frame < unsigned(frame)) return;
    done = true;
    logmsg("test: window held %ld ms at frame %u%s", ms, s_frame, off ? ", nothing run meanwhile" : "");
    s_pumpStart = nowSeconds();
    for (const double end = s_pumpStart + ms / 1000.0; nowSeconds() < end;) {
        SDL_Delay(10);
        if (!off) runHeld();
    }
    s_pumpStart = 0;
    logmsg("test: window let go");
}
#endif

// The thread the window belongs to (its OS id, as GetCurrentThreadId has it on Windows; 0 until a pump has asked), for
// the host's checks to set beside the game's own threads
unsigned long sms_gx_window_thread(void) { return s_windowThread.load(); }
// The window's own handle (Windows: its HWND, for IsHungAppWindow), or null until a pump has asked
void* sms_gx_window_native(void) { return s_windowNative.load(); }

double sms_gx_window_quiet(char* why, size_t n) {
    if (n) why[0] = 0;
#ifdef SMS_GX_HAVE_SDL2
    const double pumped = s_pumpedAt.load(), made = s_windowMadeAt.load();
    if (s_mode != MODE_WINDOW || (pumped <= 0 && made <= 0)) return -1;
    const double now = nowSeconds(), since = s_pumpingSince.load();
    size_t at = 0;
    auto add = [&](const char* fmt, auto... args) {
        if (at < n) at += size_t(std::max(0, snprintf(why + at, n - at, fmt, args...)));
    };
    // (never yet: from when the window was made, which Windows counts from too)
    const double from = pumped > 0 ? pumped : made;
    const char* last = pumped > 0 ? "last took its messages" : "hasn't taken its messages once since the window was made,";
    if (const unsigned long owner = s_windowThread) add("the window's thread (%lu) %s %.1f s ago", owner, last, now - from);
    else add("the window's thread %s %.1f s ago", last, now - from);
    if (since > 0)
        add("; it has been inside SDL_PumpEvents for %.1f s (Windows moving or sizing the window, or a message that "
            "doesn't come back)%s", now - since, s_inHeld ? ", the held callback running" : "");
    const unsigned lock = s_skippedLock, press = s_skippedPress, other = s_otherPumps;
    if (lock) {
        const char* who = s_padHolder.load();
        add("; %u pumps since found the controllers' lock held", lock);
        if (who) add(" (now by %s, for %.1f s)", who, now - s_padHeldSince.load());
    }
    if (press) add("; its last pump left %u title-bar presses for the next", press);
    if (other) add("; %u pumps since ran on another thread (%lu), which takes none of the window's messages", other, s_otherThread.load());
    if (!since && !lock && !press && !other && now - pumped >= 1) add("%s", "; no pump has run on it since");
    if (const char* gl = glt::busyNow()) add("; the GL thread is in %s", gl);
#ifdef _WIN32
    if (const double in = s_padUpdateSince.load(); in > 0 && now - in >= 0.1)
        add("; the controllers' thread has been in SDL's update of them for %.1f s (holding their lock)", now - in);
    if (const int worst = s_padSlowest; worst >= 50) add("; SDL's slowest update of the controllers took %d ms", worst);
#endif
    double quiet = now - from;
#ifdef _WIN32
    // What Windows itself goes by, beside what the pumps did: player reports 60ced22d, 3106ed4d and 6e8eeef9 (Dec 12,
    // Stable 0.7.1) were closed as Not Responding with no check line at all, so Windows may take the window as hung
    // while the pumps' own count says it took its messages. IsHungAppWindow asks Windows, sending the window nothing;
    // a window it takes as hung counts as quiet for 5 s at least (when Windows does), so the checks speak.
    if (HWND hw = static_cast<HWND>(s_windowNative.load()); hw && IsWindow(hw) && IsHungAppWindow(hw)) {
        add("; Windows takes the window as not responding (IsHungAppWindow)%s", quiet < 5 ? ", though its pumps say otherwise" : "");
        quiet = std::max(quiet, 5.0);
    }
#endif
    return quiet;
#else
    (void)why;
    return -1;
#endif
}

void sms_gx_set_held_callback(void (*cb)(void)) {
#ifdef SMS_GX_HAVE_SDL2
    s_heldCb = cb;
#ifdef _WIN32
    SDL_SetWindowsMessageHook(heldHook, nullptr);
#endif
#else
    (void)cb;
#endif
}

void sms_gx_pump_events_held_ok(void) {
#ifdef SMS_GX_HAVE_SDL2
    if (s_inHeld) return;
    s_heldOk = true;
    sms_gx_pump_events();
    s_heldOk = false;
#endif
}

#ifdef SMS_GX_HAVE_SDL2
// SDL_PumpEvents is under way on this thread (whatever the window does with a message may come back here)
static thread_local bool t_inPump;
// SDL takes the window's messages (and reads the controllers) into its queue, for the pumps
// (sms_gx_pump_events) and the game's long waits for the GL thread (pumpWhileWaiting).
// Controllers are read over SDL's joystick lock, which the rumble thread
// holds through a send: during one, only the events already queued are
// handled, and the rest wait for the next frame instead of the game.
static void takeWindowMessages() {
    {
        std::unique_lock<std::mutex> pads(s_padLock, std::try_to_lock);
        testPadLockHold();
        const bool own = onWindowThread();
        if (pads.owns_lock()) {
#ifdef _WIN32
            HeldTimer held;
            s_pumpLeavesPresses = own && leavePressesForHeldOk(ownWindow());
#endif
            if (own) s_pumpingSince = nowSeconds();
            t_inPump = true;
            SDL_PumpEvents();
            testWindowHold();
            t_inPump = false;
            unsigned left = 0;
#ifdef _WIN32
            s_pumpLeavesPresses = false;
            left = postLeftPresses();
#endif
            if (own) {
                s_pumpedAt = nowSeconds();
                s_pumpingSince = 0;
                s_skippedLock = s_otherPumps = 0;
                s_skippedPress = left;
            } else {
                s_otherPumps++;
                s_otherThread = currentThreadId();
            }
        } else if (own) {
            s_skippedLock++;
        }
    }
}
#endif

void sms_gx_pump_events(void) {
#ifdef SMS_GX_HAVE_SDL2
    if (s_mode != MODE_WINDOW || s_inHeld) return;
#ifdef __APPLE__
    // AppKit's events (and the window) belong to the main thread: a host that runs the game on
    // several threads pumps them only when the main thread asks
    if (!pthread_main_np()) return;
#endif
    applyWindowRequests();
    expireVulkanNotice();
    takeWindowMessages();
    pushTestKeys();
    SDL_Event ev;
    while (SDL_PeepEvents(&ev, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) > 0) {
        if (!menuVisible()) noteInputDevice(ev);
        switch (ev.type) {
        case SDL_CONTROLLERDEVICEADDED:
            if (SDL_IsGameController(ev.cdevice.which)) {
                if (SDL_GameController* c = SDL_GameControllerOpen(ev.cdevice.which)) {
                    const char* name = SDL_GameControllerName(c);
                    s_pads.push_back({c, SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)),
                                      int(SDL_GameControllerGetType(c)), name ? name : ""});
                    // in the log, so one controller seen twice (a remapper's beside it) shows
                    logmsg("controller %d connected: %s", int(s_pads.back().id), name ? name : "(no name)");
                    if (s_rumblePad < 0) s_rumblePad = s_pads.back().id;
                }
            }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (size_t i = 0; i < s_pads.size(); i++)
                if (s_pads[i].id == ev.cdevice.which) {
                    PadHold l("closing a controller");  // not while the rumble thread uses it
                    SDL_GameControllerClose(s_pads[i].c);
                    s_pads.erase(s_pads.begin() + long(i));
                    break;
                }
            if (s_rumblePad == ev.cdevice.which)
                s_rumblePad = s_pads.empty() ? -1 : s_pads[0].id;
            break;
        default:
            break;
        }
        // The quit prompt, while open, has every key and button; Quit ends the game
        if (quitPromptHandleEvent(ev)) {
            syncMenuInput();
            if (quitPromptConfirmed()) {
                logmsg("quit confirmed, exiting");
                GXPC_Shutdown();
                exit(0);
            }
            continue;
        }
        // backtick toggles the overlay (controls, frame rate) and is kept from the pad layer
        if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && ev.key.keysym.scancode == SDL_SCANCODE_GRAVE) {
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) GXPC_OverlayToggle();
            continue;
        }
        // F12: a trace of the next frame (every draw with its state) for bug reports
        if (ev.type == SDL_KEYDOWN && !ev.key.repeat && ev.key.keysym.scancode == SDL_SCANCODE_F12) {
            gx::traceArmNextFrame();
            continue;
        }
        // F9 opens and closes the cheat menu and is kept from the pad layer
        if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && ev.key.keysym.scancode == SDL_SCANCODE_F9) {
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat && multiplayerGuest() && !cheatMenuVisible()) {
                guestMenuRefused("cheat");
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                if (warpMenuVisible()) warpMenuToggle();
                cheatMenuToggle();
                syncMenuInput();
            }
            continue;
        }
        // F8 opens and closes the warp menu, and so does a controller's Back
        // (Select) button while the debug overlay is open; a press that does
        // either is kept from the pad layer, release included. Otherwise Back
        // reaches the pad layer as any button does (PAD_BACK can be bound).
        const bool warpKey = (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && ev.key.keysym.scancode == SDL_SCANCODE_F8;
        const bool warpButton = (ev.type == SDL_CONTROLLERBUTTONDOWN || ev.type == SDL_CONTROLLERBUTTONUP) &&
                                ev.cbutton.button == SDL_CONTROLLER_BUTTON_BACK;
        if (warpKey || warpButton) {
            bool& held = s_warpToggleHeld[warpButton];
            const bool down = ev.type == SDL_KEYDOWN || ev.type == SDL_CONTROLLERBUTTONDOWN;
            const bool repeat = warpKey && ev.key.repeat;
            const bool opens = warpKey || GXPC_OverlayVisible();
            if (down && !repeat && !warpMenuVisible() && opens && multiplayerGuest()) {
                guestMenuRefused("warp");
            } else if (down && !repeat && (warpMenuVisible() || opens)) {
                if (cheatMenuVisible()) cheatMenuToggle();
                warpMenuToggle();
                syncMenuInput();
                held = true;
                continue;
            }
            if (held) {
                if (!down) held = false;
                continue;
            }
        }
        if (s_mouseCamera && !mouseFree()) {
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) captureMouse(false);
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED && !s_mouseReleased)
                captureMouse(true);
            // The click that takes the mouse back presses nothing; where the mouse
            // cannot be taken it is a click like any other (left click jumps).
            if (ev.type == SDL_MOUSEBUTTONDOWN && !s_mouseCaptured) {
                s_mouseReleased = false;
                captureMouse(true);
                showReleasedCursor();
                if (s_mouseCaptured) continue;
            }
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.scancode == SDL_SCANCODE_F10) {
                if (!ev.key.repeat) {
                    s_mouseReleased = s_mouseCaptured;
                    captureMouse(!s_mouseCaptured);
                    showReleasedCursor();
                }
                continue;
            }
        }
        // F11 or Alt+Enter toggles fullscreen and is kept from the pad layer
        if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) &&
            (ev.key.keysym.scancode == SDL_SCANCODE_F11 ||
             ((ev.key.keysym.scancode == SDL_SCANCODE_RETURN || ev.key.keysym.scancode == SDL_SCANCODE_KP_ENTER) &&
              (ev.key.keysym.mod & KMOD_ALT)))) {
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) setFullscreen(!s_isFullscreen);
            continue;
        }
        // The menus' own keys, buttons and clicks never reach the pad layer (Escape would quit)
        if (cheatMenuHandleEvent(ev) || warpMenuHandleEvent(ev)) {
            syncMenuInput();
            continue;
        }
        if (s_gamePointer && !menuVisible() && (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEWHEEL)) {
            if (ev.type == SDL_MOUSEWHEEL) {
                if (ev.wheel.y) s_gameClick = (ev.wheel.y > 0 ? 3u : 4u) << 28;
            } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                s_gameClick = 2u << 28;
            } else if (ev.button.button == SDL_BUTTON_LEFT) {
                int w, h, pw, ph;
                SDL_GetWindowSize(s_window, &w, &h);
                GXPC_GamePanelSize(&pw, &ph);
                if (w <= 0 || h <= 0 || pw <= 0 || ph <= 0) continue;
                int x = ev.button.x * pw / w, y = ev.button.y * ph / h;
                // Native menus are centred in the expanded game picture.
                const auto r = gx::lastPresentRect();
                if (!r.w || !r.h) continue;
                x = 320 + int((x - r.x - r.w / 2) * 640.f * GXPC_GetWidescreen() / r.w);
                y = (y - r.y) * 480 / r.h;
                x += 8192; // The left of a widescreen menu has negative native x.
                if (x >= 0 && y >= 0 && x < 16384 && y < 16384)
                    s_gameClick = (1u << 28) | (uint32_t(x) << 14) | uint32_t(y);
            }
            continue;
        }
        // native mods' keys (ext/modapi): a key a mod consumes never reaches the pad layer
        if ((ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) && modKeyEvent(ev)) continue;
        if (s_eventCb) s_eventCb(&ev);
        syncMenuInput();  // the pad layer's quit key opens the quit prompt (GXPC_RequestQuit)
        if (ev.type == SDL_QUIT ||
            (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE)) {
            logmsg("window closed, exiting");
            GXPC_Shutdown();
            exit(0);
        }
    }
    warpMenuTick();
#endif
}

#ifdef SMS_GX_HAVE_SDL2
namespace {
// Rumble is sent from a thread of its own. A send can take milliseconds (on
// Linux each change uploads a force-feedback effect, and a controller passed
// through uinput by Steam Input or InputPlumber waits for that program to take
// it), and the game rumbles weakly by running its motor on some frames only
// (RumbleMgr), changing it as often as every frame: sent from the game thread,
// rumble slowed the game for as long as it lasted. The thread sends the share
// of time the motor was on as the strength instead, a few sends per rumble;
// sends go over SDL's joystick lock, which the game's event polling also
// takes, so their number matters as well as the thread they are made on.
const double kRumbleTick = 0.010;    // how often the thread looks
const int kRumbleWindow = 6;         // ticks averaged into the strength
const double kRumbleRest = 0.050;    // off this long stops the controller
const double kRumbleResend = 1.0;    // a rumble still on is sent again; each send lasts two

void rumbleSend(SDL_JoystickID pad, Uint16 strength) {
    PadHold l("sending rumble to a controller");
    if (strength && s_rumbleQuit) return;
    if (SDL_GameController* c = pad >= 0 ? SDL_GameControllerFromInstanceID(pad) : nullptr)
        SDL_GameControllerRumble(c, strength, strength, strength ? 2000 : 0);
}

void rumbleThread() {
    double on[kRumbleWindow] = {}, span[kRumbleWindow] = {};  // the last ticks since the rumble began
    int ticks = 0;
    Uint16 sent = 0;
    SDL_JoystickID sentPad = -1;
    double last = nowSeconds(), lastOn = 0, sentAt = 0;
    std::unique_lock<std::mutex> l(s_rumble.lock);
    while (!s_rumbleQuit) {
        s_rumble.wake.wait_for(l, std::chrono::duration<double>(kRumbleTick),
                               [] { return s_rumble.kick || s_rumbleQuit; });
        if (s_rumbleQuit) break;
        const double now = nowSeconds();
        double onTime = s_rumble.onTime;
        if (s_rumble.level) {
            onTime += now - s_rumble.onSince;
            s_rumble.onSince = now;
        }
        s_rumble.onTime = 0;
        const bool kick = s_rumble.kick, called = s_rumble.called;
        s_rumble.kick = false;
        const Uint16 full = s_rumble.full;
        const SDL_JoystickID pad = s_rumble.pad;
        l.unlock();

        if (sent && pad != sentPad) {  // the player picked up another controller
            rumbleSend(sentPad, 0);
            sent = 0;
        }
        Uint16 want = sent;
        if (onTime > 0) lastOn = now;
        if (kick || !sent) {
            // A rumble starts at full strength, so a knock is felt at once;
            // the average takes over from the next tick.
            ticks = 0;
            if (kick || onTime > 0) want = full;
        } else {
            on[ticks % kRumbleWindow] = onTime;
            span[ticks % kRumbleWindow] = now - last;
            ticks++;
            if (now - lastOn >= kRumbleRest) {
                want = 0;
            } else if (onTime > 0) {  // between the motor's frames the strength holds
                double sumOn = 0, sumSpan = 0;
                for (int i = 0; i < kRumbleWindow && i < ticks; i++) {
                    sumOn += on[i];
                    sumSpan += span[i];
                }
                const double share = sumSpan > 0 ? SDL_min(sumOn / sumSpan, 1.0) : 1.0;
                const Uint16 avg = Uint16(full * share + 0.5);
                if (abs(int(avg) - int(sent)) >= SDL_max(full / 5, 1)) want = avg ? avg : 1;
            }
        }
        last = now;
        const bool send = want != sent || (want && called && now - sentAt >= kRumbleResend);
        if (send) {
            rumbleSend(pad, want);
            sent = want;
            sentPad = pad;
            sentAt = now;
        }
        l.lock();
        if (send) s_rumble.called = false;
        s_rumble.resting = !sent;
    }
}
}  // namespace
#endif

// Rumble on the controller in use (both motors at one strength). Only hands the
// state to the rumble thread, so it costs the game nothing; that thread sends
// a rumble still on again each second, each send lasting two, while the game
// keeps setting its motor, so a motor left on by a stalled game stops by itself.
int sms_gx_rumble(unsigned short strength) {
#ifdef SMS_GX_HAVE_SDL2
    std::lock_guard<std::mutex> l(s_rumble.lock);
    if (!s_rumble.started) {
        if (!strength || s_rumblePad < 0) return s_rumblePad >= 0;
        s_rumble.started = true;
        std::thread(rumbleThread).detach();
    }
    const double now = nowSeconds();
    if (strength && !s_rumble.level) {
        s_rumble.onSince = now;
        if (s_rumble.resting && !s_rumble.kick) {
            s_rumble.kick = true;
            s_rumble.wake.notify_one();
        }
    } else if (!strength && s_rumble.level) {
        s_rumble.onTime += now - s_rumble.onSince;
    }
    s_rumble.level = strength;
    if (strength) s_rumble.full = strength;
    s_rumble.pad = s_rumblePad;
    s_rumble.called = true;
    return s_rumblePad >= 0;
#else
    (void)strength;
    return 0;
#endif
}

void sms_gx_rumble_shutdown(void) {
#ifdef SMS_GX_HAVE_SDL2
    {
        std::lock_guard<std::mutex> l(s_rumble.lock);
        if (!s_rumble.started) return;
        s_rumbleQuit = true;
        s_rumble.wake.notify_one();
    }
    PadHold l("stopping rumble at exit");
    for (const Pad& p : s_pads) SDL_GameControllerRumble(p.c, 0, 0, 0);
#endif
}

}  // extern "C"

namespace gx {

bool widescreenAuto() { return s_wideAuto; }
// The game's thread has waited a second or more for the GL thread (glt mainWait, gx_glthread.cpp: report 3dae8da9).
// The window's messages are taken there, every 10 ms, as a pump takes them, so Windows doesn't take the window as Not
// Responding: SDL queues what they say, and the game's next pump handles it once the wait is over (the X: the quit
// prompt). Only on the window's own thread (only that one gets its messages), and never inside a pump or the held
// callback. It is a held-ok pump: the wait callback takes the sound's interrupts here anyway (host/audio.c
// colo_audio_gl_wait), so a press on the title bar or an edge starts Windows' loop to move or size the window at once,
// the held callback keeping the sound going in it (sms_gx_set_held_callback), and the wait goes on once the button is
// let go. macOS's main thread runs its run loop in the wait instead.
//
// Not while the GL thread is in a swapchain or present call, or waits for the GPU (glt::busyNow: glvk's
// vkQueuePresentKHR, vkAcquireNextImageKHR, vkCreateSwapchainKHR, ...). NVIDIA's Vulkan can present a window through
// DXGI, which sends the window messages from those calls and waits for them, and can watch the window's own messages
// too. A posted message (focus, activation, a click) dispatched in the middle of such a call is the one thing this
// pump added there, and the likely way the game stood still for good in player reports 60ced22d, 3106ed4d and 6e8eeef9
// (Dec 12, Stable 0.7.1, the first with this pump: Vulkan on NVIDIA, each after the player went to another window and
// back; not proven). There the wait takes only the messages sent to the window, as it did before (takeSentMessages),
// which is what DXGI waits for. OpenGL's swap is not marked (report 3dae8da9's waits were there) and still gets the
// window's messages.
void pumpWhileWaiting() {
#if defined(SMS_GX_HAVE_SDL2) && !defined(__APPLE__)
    if (s_mode != MODE_WINDOW || !s_window || s_inHeld || t_inPump || glt::busyNow() || !onWindowThread()) return;
    const bool heldOk = s_heldOk;
    s_heldOk = true;
    takeWindowMessages();
    s_heldOk = heldOk;
#endif
}
}  // namespace gx
