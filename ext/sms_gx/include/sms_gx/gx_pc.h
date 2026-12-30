/* Host-side entry points of sms_gx that have no GameCube equivalent.
 *
 * The GX and GD API itself is the one declared by decomp/libs/dolphin/include/dolphin/gx*.h
 * and gd*.h; sms_gx implements those symbols with C linkage.  This header only
 * adds what a PC host needs: context bring-up, the physical-address window,
 * cache-flush hooks, the write-gather pipe and XFB presentation.
 */
#ifndef SMS_GX_GX_PC_H
#define SMS_GX_GX_PC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void* (*GXPCGetProcFn)(const char* name);

/* ---- Window / context (gx_platform.cpp) ------------------------------------
 * GXInit calls GXPC_InitAuto(1) if no context exists yet, so the game needs no
 * changes: by default an SDL2 window with an OpenGL 3.3 core context opens when
 * a display is available (DISPLAY / WAYLAND_DISPLAY), otherwise an offscreen
 * EGL context is used.  Switches, checked in this order:
 *   GXPC_SetHeadless(1) or --headless (GXPC_ParseArgs)   force offscreen
 *   GXPC_SetHeadless(0) or --window                      force a window
 *   SMS_HEADLESS=1                                       force offscreen
 *   SMS_GX_BACKEND=none          no context at all: nothing is drawn (servers)
 * Other environment: SMS_GX_SCALE=n (internal EFB scale), SMS_WINDOW_SCALE=n
 * (preferred window size multiple of 640x480, fitted to the desktop). By default
 * the window is at most 1280x720, fitted and centered in the usable desktop on
 * the pointer's display; render scale does not change its size.
 * SMS_VSYNC=1 or --vsync (swap interval 1),
 * SMS_OVERLAY=1 (open the debug overlay at start),
 * SMS_GX_DUMP_EVERY=n + SMS_GX_DUMP_DIR=dir (write every n-th XFB as PPM; SMS_GX_DUMP_FROM/TO limit it to a frame range),
 * SMS_PRESENT_HZ=rate (testing: each swap also waits for a display at that rate;
 * SMS_PRESENT_QUEUE=n lets n swaps wait to be shown first, as a V-Sync'd swap chain does).
 * Every GXCopyDisp presents the copied XFB to the window and swaps (disable
 * with GXPC_SetAutoPresent(0) if the VI layer calls GXPC_Present itself). */
int GXPC_ParseArgs(int* argc, char** argv);  /* strips the options above; returns count removed */
void GXPC_SetHeadless(int headless);
/* --display-info: one line of JSON with each display's HDR state and
 * brightness as Windows reports it (an empty list elsewhere). */
void GXPC_PrintDisplayInfo(void);
int GXPC_InitAuto(float efbScale);           /* 1 on success */
int GXPC_IsHeadless(void);
void GXPC_SetAutoPresent(int enable);
void GXPC_Present(const void* xfb);          /* window mode: draw XFB, swap, pump events */
void GXPC_PresentAgain(void);                /* the last frame again, with the overlays as they are now */
void GXPC_SkipNextPresent(int skip);         /* the next GXCopyDisp is not presented (events still pumped): 1 if presenting is slow, 2 always */
void GXPC_PaceNextPresent(void);             /* the next GXCopyDisp is presented only when the display is due a picture (at its refresh rate, evenly) */
double GXPC_LastPresentSeconds(void);        /* the last GXCopyDisp's present, 0 if it was not presented */
void GXPC_SavePipelineCacheSoon(void);       /* Vulkan: save new pipelines at the next present, a moment a hitch goes unseen (pause, loading) */
uint32_t GXPC_FrameCount(void);              /* display copies so far */
/* Calls `hook` with each light as it is loaded (all 16 of its XF words: colour at 3, attenuation at 4 to 9, position at
 * 10 to 12, direction at 13 to 15), whichever way it comes (GXLoadLightObjImm, indexed, a recorded FIFO); what the hook
 * leaves in `words` is what is loaded. NULL: none. */
void GXPC_SetLightHook(void (*hook)(int light, uint32_t words[16]));
/* Window (taskbar / Dock) icon: w x h RGBA8 pixels, copied. Applied to the
 * SDL window now, or when it opens; ignored without a window. */
void GXPC_SetWindowIcon(const uint8_t* rgba, int w, int h);
/* Window title (UTF-8, copied; "Super Mario Sunshine" until set): applied to
 * the SDL window now, or when it opens, and shown in the debug overlay. */
void GXPC_SetWindowTitle(const char* title);
const char* GXPC_WindowTitle(void);
/* 1 while the window holds the mouse for mouse look (SMS_MOUSE_CAMERA). */
int GXPC_MouseCaptured(void);
/* 1 while the cheat menu (F9) is open: the PAD layer reports an idle controller. */
int GXPC_GameInputBlocked(void);
/* The warp menu by touch: whether it is up; how it is worked (0: not on a phone, 1: on a phone, by a controller, 2: by
 * touch); and a finger on it (what: 0 down, 1 moved, 2 up, below 0 forget it; across the window, 0 to 1). 1: it was the menu's. */
int GXPC_WarpMenuOpen(void);
void GXPC_WarpMenuTouch(int how);
int GXPC_WarpMenuFinger(int what, float x, float y);
// The game's settings menu is open (it has the pad, so the save state keys wait until it closes).
int GXPC_SettingsMenuIsOpen(void);
/* The quit key: opens the "are you sure" prompt, whose Quit button exits.
 * 0 without a window (headless), where the caller exits straight away. */
int GXPC_RequestQuit(void);
/* Texture packs and one of the game's textures (its image data, GX format and size; not
 * mipmapped, no palette): whether the packs, when on, replace it, and that replacement as RGBA8,
 * *outW x *outH, malloc'ed for the caller to free (null when they are off or have none). The pause
 * menu's QUIT GAME is made from the pack's letters (src/pause_quit.cpp). */
int GXPC_TexturePackHas(const void* data, unsigned fmt, unsigned w, unsigned h);
unsigned char* GXPC_TexturePackImage(const void* data, unsigned fmt, unsigned w, unsigned h, int* outW, int* outH);
/* A texture the packs are not to replace, by its pack name without ".png" (tex1_16x193_..._6): one a
 * published pack has an image for that the game draws wrong. Call it before the first frame. */
void GXPC_SkipPackTexture(const char* name);
/* The game's settings menu (src/settings_menu.cpp) is open (1) or closed (0). Like the cheat and
 * warp menus it frees the mouse mouse look holds, and mouse look takes it back when the menu
 * closes; the game keeps reading the pad. Call it on open and on close. */
void GXPC_SettingsMenuOpen(int open);
/* Widescreen: the displayed width over the GameCube's 4:3 (1 = off). Set
 * before the context exists; the EFB, the display and the window widen, and
 * draws map the game's 640-wide coordinates into it (see gx_render.cpp). The
 * game camera itself must be widened by the same factor to fill it. */
void GXPC_SetWidescreen(float widthOver43);
/* Widescreen that follows the window: once the window has kept a new shape for a few frames, the
 * frame is rebuilt between frames as wide as the window (never narrower than 4:3), so it fills
 * the window with no side bars. Only for games whose 3D the renderer widens by itself, not
 * through a widened game camera (Sunshine's is set once per area). Off by default. */
void GXPC_SetWidescreenAuto(int on);
/* With widescreen, draw the following 2D stretched across the whole frame
 * (the game's faders call it around their drawing); 0 goes back. */
void GXPC_SetStretch2D(int on);
// Split-screen co-op (ext/coop): while on, everything drawn lands in the part
// of the frame at x, y (its left and top edges) sized w, h, all as shares of
// the frame's width and height, as if that part were the whole frame:
// viewports, scissors, EFB copies and their clears, and peeks.
void GXPC_SetSplitView(int on, float x, float y, float w, float h);
// The game frame's height in EFB lines that a split view's y and h are shares of: 448 (SMS) unless set (Colosseum 480).
void GXPC_SetSplitFrameHeight(float h);
// Split-screen co-op: GXPC_SetViewFix(C) places the perspective draws that follow for another camera (C: the recorded
// view's space to the other's, 3x4 rows, applied to the view-space position before the projection only, so lighting and
// texture coordinates stay as made; NULL stops). With a GPU FIFO recorded through one camera (XD): GXPC_SetSplitProj scales a
// perspective projection's x for a part of the frame of another shape (1 stops); GXPC_SaveState/RestoreState keep and
// put back the GX state (SaveState allocates when given NULL); GXPC_SetReplay(1) while running a stretch again keeps its
// draw-sync tokens from interrupting the game.
void GXPC_SetViewFix(const float* m);
void GXPC_SetSplitProj(float xScale);
void* GXPC_SaveState(void* keep);
void GXPC_RestoreState(const void* kept);
void GXPC_SetReplay(int on);
/* What GXSetAlphaUpdate and GXSetZMode last set (GXPC_GetZMode: enable | func << 1 | update << 4, GXSetZMode's
 * arguments), for code that draws with a state of its own between the game's draws and puts the game's back after: a
 * GXCopyTex or GXCopyDisp clear writes only the alpha and depth these let through. */
int GXPC_GetAlphaUpdate(void);
uint32_t GXPC_GetZMode(void);
/* With widescreen, draw the following 2D at the 4:3 frame's scale, centred,
 * and past its edges: the game laid it out across the whole frame (the map
 * screen calls it around its drawing); 0 goes back. */
void GXPC_SetWide2D(int on);
/* Texture copies of w x h texels into `dest` keep that size at every internal
 * resolution instead of the scaled EFB's (0 x 0 forgets `dest`). Delfino's
 * goop layers call it: the game draws a layer's texture into the EFB and
 * copies it back each frame, so a scaled copy kept each texel a hard square,
 * where the GameCube's filtering of the small texture rounds the goop's edges. */
void GXPC_SetNativeCopy(const void* dest, int w, int h);
/* SMS_WIDESCREEN_HUD=edges: mark the gameplay HUD's drawing, and bracket
 * each J2D pane's drawing with its horizontal extent (game x), so HUD pieces
 * move to the screen edge on their side. */
void GXPC_SetHud(int on);
/* Widescreen, while on: 2D drawn through a perspective camera the game did not widen (its sprite
 * camera) that lies wholly on one side of the centre is drawn at the screen edge on its side
 * (Colosseum turns it on around its battle status panels and title portraits); off by default. */
void GXPC_SetEdgeAnchor2D(int on);
/* Widescreen, while on: quads of 2D drawn through a perspective camera the game did not widen that
 * reach an edge of the 4:3 frame and stay put are continued to the wide frame's edge (Pokemon XD's
 * menu panels and bars); off by default, when only frames with a menu backdrop gradient do it. */
void GXPC_SetEdgeFill2D(int on);
/* Widescreen: a projection the game widened itself, by its x and y scales (Pokemon XD's C_MTXPerspective). Once any
 * is noted, full-screen perspective draws count as widened exactly when their projection was noted, instead of by
 * their aspect. */
void GXPC_NoteWidenedProjection(float sx, float sy);
/* GXPC_SetEdgeAnchor2D where the game's drawing has got to: recorded into a FIFO the GPU runs later (Pokemon XD's
 * layers) when one is being recorded, so it takes effect when that FIFO runs; else at once. */
void GXPC_RecordEdgeAnchor2D(int on);
void GXPC_HudPaneBegin(float x1, float x2);
void GXPC_HudPaneEnd(void);
/* SMS_WIDESCREEN_HUD=edges: draw the following 2D as one HUD piece spanning
 * game x x1 to x2, moved to the screen edge on its side as the gameplay HUD's
 * pieces are, whether or not the HUD is being drawn (the port's and the mods'
 * own additions to the HUD and the pause menu); pairs nest. Nothing without
 * edges. */
void GXPC_HudPieceBegin(float x1, float x2);
void GXPC_HudPieceEnd(void);
float GXPC_GetWidescreen(void);
/* The EFB's width in the game's pixels: 640, or more while widescreen is on (a full-width copy takes
 * all of it). */
int GXPC_GetEfbWidth(void);
/* The settings menu's Screen Format only picks a width (platform/gx gx_settings_extra.cpp). The game
 * calls this where it sets its camera's aspect, as an area is made: the frame is rebuilt at the
 * chosen width (nothing is drawn in between) and the width now in force over 4:3 is returned. */
float GXPC_ApplyWidescreen(void);

/* Input hook for the PAD layer.  sms_gx_pump_events handles SDL's events (it is
 * also called after every present), opens game controllers as they appear and
 * hands every event to the registered callback.  Closing the window exits the
 * process.  The callback receives SDL2's `const SDL_Event*`. */
union SDL_Event;
void sms_gx_set_event_callback(void (*cb)(const union SDL_Event* ev));
void sms_gx_pump_events(void);
/* Windows holds the thread pumping the window's events, inside the pump, while the window is dragged or sized by the
 * mouse or held by its title bar. cb runs on that thread about every 10 ms meanwhile, only in a pump the host made with
 * sms_gx_pump_events_held_ok, where it can take what cb does (never inside cb itself, and nothing cb calls pumps
 * events). With cb set, while those pumps keep coming (a tenth of a second apart at most), a press on the title bar or
 * an edge waits for the next of them. Never on other systems (but in SMS_TEST_WINDOW_HOLD's test). */
void sms_gx_set_held_callback(void (*cb)(void));
/* A renderer error it can't go on from (the graphics device lost, out of memory) calls handler with what happened,
 * from whichever thread met it, instead of only abort(): the host can write its crash report and stop with that
 * reason. handler shouldn't return; if it does, abort() follows as before. */
void sms_gx_set_fatal_handler(void (*handler)(const char* message));
/* The game's thread waits for the GL thread (it runs the driver's calls): at a draw that needs a shader compiled, and at
 * each swap for whatever the frame queued before it. Once such a wait has gone on 5 ms, cb(0) runs on the waiting
 * thread about every 2 ms, and cb(1) once when the wait is over; never on the GL thread, never inside cb itself.
 * Without the GL thread (SMS_GX_GL_THREAD=0) the driver's calls run on the game's thread and nothing is called. */
void sms_gx_set_wait_callback(void (*cb)(int ended));
/* The window check: seconds since the window's own thread last took its messages (SDL_PumpEvents), and in `why` (n
 * bytes) what the pumps since did instead: inside one still, skipped for the controllers' lock (and who holds it), left a
 * title-bar press, or ran on another thread, which on Windows takes none of the window's messages. -1 without a window.
 * Windows calls a window Not Responding after 5 s of it. Safe from any thread. */
double sms_gx_window_quiet(char* why, size_t n);
void sms_gx_pump_events_held_ok(void);
/* Rumble on the game controller last used (0 stops it, 65535 is full).  Only
 * hands the motor's state to a thread that sends it, so every call is cheap;
 * a motor run on some frames only rumbles at that share of the strength.
 * Returns 0 without a controller. */
int sms_gx_rumble(unsigned short strength);
/* At exit: stops that thread and every controller's rumble. */
void sms_gx_rumble_shutdown(void);

/* Call once with an OpenGL 3.3 core context current (SDL, EGL, ...), before the
 * game calls GXInit.  efbScale multiplies the 640x528 EFB (1 = native; FSR 1's
 * modes make it fractional).
 * Returns 0 on failure (missing entry points, FBO creation failed). */
int GXPC_Init(GXPCGetProcFn getProc, float efbScale);
void GXPC_Shutdown(void);

/* Before endian conversion, discover HD replacements in BTI, J3D TEX1 and
 * JPA resources. Thread-safe; hashes synchronously and keeps no game pointers.
 * PreloadTextures drains those requests on the GL thread before gameplay.
 * PrepareStage, as a stage (0 to 65535: a level, a floor) finishes loading,
 * first compiles the shader programs that stage is known to draw with (the
 * warm-up), then preloads. GXPC_STAGE_BOOT is what is drawn before the first
 * stage: the logos, the title, the menus. */
#define GXPC_STAGE_BOOT 0xFFFE
void GXPC_PrefetchResource(const void* data, uint32_t size, const char* name);
void GXPC_PreloadTextures(void);
void GXPC_PrepareStage(int stage);
/* PrepareStage's shader half alone: the warm-up for a stage, the textures left as they were. */
void GXPC_PrepareShaders(int stage);
/* Before GXPC_Init: the program keys the game is known to draw with, for the
 * shader warm-up, as tools/gx/shader_keys.py writes them (its kWarmLayout,
 * kWarmKeySize, kWarmFormat and kWarmKeys). The data is kept, not copied.
 * Without one the warm-up is off. */
void GXPC_SetShaderKeys(uint32_t layout, uint32_t keySize, uint32_t format, const void* data, size_t size);
/* Before GXPC_Init: the pipelines those programs are known to be drawn with, for Vulkan drivers without pipeline
 * libraries (glvk_draw.cpp, "pipeline recipes"), as tools/gx/pipe_recipes.py writes them. `game` names the file of
 * the ones this device adds. The data is kept, not copied. */
void GXPC_SetPipelineRecipes(const char* game, const void* data, size_t size);

/* 32-bit "physical" addresses appear inside command streams: display lists
 * built by GD/J3D carry texture, TLUT, vertex-array and EFB-copy addresses.
 * sms_gx maps them as phys = ptr - base.  The default base is 0x80000000,
 * matching the unmodified OSCachedToPhysical macro and a MEM1 arena mapped at
 * the GameCube address; call this only if emulated MEM1 lives elsewhere, and
 * keep OSCachedToPhysical consistent with it.  API calls (GXInitTexObj,
 * GXSetArray, GXCopyTex, ...) keep full host pointers and work for memory
 * outside the window too. */
void GXPC_SetMemoryWindow(void* base, uint32_t size);
uint32_t GXPC_PtrToPhys(const void* ptr);
void* GXPC_PhysToPtr(uint32_t phys);

/* Cache hooks: call from DCFlushRange/DCStoreRange (and DCInvalidateRange) so
 * textures the CPU rewrote are re-decoded.  GXInvalidateTexAll re-checks every
 * cached texture's contents as well. */
void GXPC_InvalidateRange(const void* ptr, uint32_t size);
/* Something other than the CPU wrote game memory (DVD and ARAM transfers,
 * DCZeroRange): cached display-list decodes reading it are checked again. */
void GXPC_MemoryWritten(const void* ptr, uint32_t size);

/* Byte order of indexed vertex / matrix arrays (GXSetArray).  Display lists and
 * pipe data are always big-endian; arrays default to host order because most
 * are written by host code.  Arrays kept in their on-disc byte order (e.g. raw
 * BMD vertex data) must be flagged big-endian.  attr is a GXAttr value
 * (GX_VA_POS..GX_VA_TEX7, GX_POS_MTX_ARRAY..GX_LIGHT_ARRAY, GX_VA_NBT). */
void GXPC_SetArrayBigEndian(int attr, int bigEndian);
void GXPC_SetDefaultArrayBigEndian(int bigEndian);
/* Preferred: tell sms_gx which memory holds on-disc (big-endian) data, e.g.
 * every resource file loaded in place.  GXSetArray / CP array bases that point
 * into a registered range are then read big-endian automatically. */
void GXPC_AddBigEndianRange(const void* ptr, uint32_t size);
void GXPC_RemoveBigEndianRange(const void* ptr);

/* The write-gather pipe (0xCC008000).  GXVert.h's inline writers and direct
 * `GXWGFifo.u8 = ...` stores must end up here on PC; see README.md. */
void GXPC_Write8(uint8_t v);
void GXPC_Write16(uint16_t v);
void GXPC_Write32(uint32_t v);
void GXPC_WriteF32(float v);

/* The same, inline: while the bytes cannot complete a command
 * (GXPC_PipeLen + n <= GXPC_PipeFast; 0 while the pipe is redirected) they
 * are appended to the pipe's buffer directly, and the calls above take the
 * rest. The game writes tens of thousands of these a frame. */
extern uint8_t* GXPC_PipeBuf;
extern uint32_t GXPC_PipeLen, GXPC_PipeFast;
static inline void GXPC_Put8(uint8_t v) {
    if (GXPC_PipeLen + 1 <= GXPC_PipeFast) GXPC_PipeBuf[GXPC_PipeLen++] = v;
    else GXPC_Write8(v);
}
static inline void GXPC_Put16(uint16_t v) {
    if (GXPC_PipeLen + 2 <= GXPC_PipeFast) {
        uint8_t* p = GXPC_PipeBuf + GXPC_PipeLen;
        p[0] = (uint8_t)(v >> 8);
        p[1] = (uint8_t)v;
        GXPC_PipeLen += 2;
    } else {
        GXPC_Write16(v);
    }
}
static inline void GXPC_Put32(uint32_t v) {
    if (GXPC_PipeLen + 4 <= GXPC_PipeFast) {
        uint8_t* p = GXPC_PipeBuf + GXPC_PipeLen;
        p[0] = (uint8_t)(v >> 24);
        p[1] = (uint8_t)(v >> 16);
        p[2] = (uint8_t)(v >> 8);
        p[3] = (uint8_t)v;
        GXPC_PipeLen += 4;
    } else {
        GXPC_Write32(v);
    }
}
static inline void GXPC_PutF32(float v) {
    union { float f; uint32_t u; } b;
    b.f = v;
    GXPC_Put32(b.u);
}

/* Presentation.  GXCopyDisp(dest, ...) records the EFB region as the XFB at
 * `dest`.  PresentXFB draws that XFB into the currently bound default
 * framebuffer (window size winW x winH, letterboxed) - the VI layer calls it
 * on retrace for the buffer given to VISetNextFrameBuffer, then swaps.
 * xfb == NULL presents the most recent display copy.  Returns 0 if unknown. */
int GXPC_PresentXFB(const void* xfb, int winW, int winH);
void GXPC_EndPresent(void);  /* after the swap: rebind the EFB (PresentXFB leaves framebuffer 0 bound) */

/* Debug/test access: read back the EFB (RGBA8, top row first) or the XFB
 * texture at `xfb` (NULL = most recent).  Buffers are w*h*4 bytes; pass NULL to
 * query the size only. */
void GXPC_ReadEFB(uint8_t* rgba, int* w, int* h);
int GXPC_ReadXFB(const void* xfb, uint8_t* rgba, int* w, int* h);
/* Writes the next frame presented to `path` (a binary PPM), once: a test aid's own screenshot (the game's model tour) */
void GXPC_CaptureNext(const char* path);
/* ... or the frame presented `frames` after this one */
void GXPC_CaptureAfter(const char* path, int frames);

// Extensions' text in the window (gx_ext_overlay.cpp): `panel` is the notice
// near the top or the status panel in the top right; lines split at '\n',
// "" or NULL hides it. Any thread; only a window shows it, not SMS_SHOTS.
// The banner is big text in the middle of the window (a server mod's: a race's
// countdown, its winner); a text starting "#rrggbb " is drawn in that colour,
// and so is a line of it starting so. The board is lines at the left (a
// server mod's standings). The replay panel is centred across the top (the
// Colosseum port's replays of online battles), and a line of it "\x01bar AT OF"
// is drawn as a bar of OF steps, filled to AT, with a mark between each.
enum { GXPC_EXT_OVERLAY_NOTICE, GXPC_EXT_OVERLAY_STATUS, GXPC_EXT_OVERLAY_BANNER, GXPC_EXT_OVERLAY_BOARD,
       GXPC_EXT_OVERLAY_REPLAY, GXPC_EXT_OVERLAY_PANELS };
void GXPC_ExtOverlaySet(int panel, const char* text);
// Markers on the game's picture (a server mod's): text over a point, or a
// downward arrow when the text is "", in a colour (0xRRGGBBAA), at x, y (0..1
// of the picture, the marker's bottom centre). Replaces the last list. And a
// colour over the whole window (a fade, a flash): 0xRRGGBBAA, alpha 0 none.
#define GXPC_MAX_MARKERS 8
typedef struct GXPCMarker {
    char text[24];
    float x, y, alpha;
    uint32_t rgba;
} GXPCMarker;
void GXPC_ExtOverlayMarkers(const GXPCMarker* markers, int count);
void GXPC_ExtOverlayScreen(uint32_t rgba);

// Auto save's indicator (ext/autosave, gx_autosave_overlay.cpp): SAVING turns
// a Shine at the bottom left of the game's picture; SAVED stops it beside
// "Saved", FAILED says the game could not save, and either fades out by
// itself; OFF hides it. Any thread; only a window shows it, not SMS_SHOTS.
enum { GXPC_AUTOSAVE_OFF, GXPC_AUTOSAVE_SAVING, GXPC_AUTOSAVE_SAVED, GXPC_AUTOSAVE_FAILED };
void GXPC_AutoSaveIndicator(int state);

// Game Boy Advances' screens (the Colosseum port's host/gba.c, gx_gba_overlay.cpp): socket 0-3's
// latest picture (RGBA8, row 0 at the top; NULL when it is off), and how it shows: HIDDEN, SMALL
// at the bottom right of the game's picture, or FOCUSED, big in the middle; `caption` is a line
// over it ("" or NULL: none). Any thread; only a window shows them, not SMS_SHOTS.
enum { GXPC_GBA_HIDDEN, GXPC_GBA_SMALL, GXPC_GBA_FOCUSED };
void GXPC_GBAScreen(int socket, const uint8_t* rgba, int width, int height);
void GXPC_GBAState(int socket, int state, const char* caption);

// A picture the game draws itself (the Colosseum port's Settings screen, host/settingsmenu.c, gx_game_panel.cpp):
// RGBA8, width x height, row 0 at the top, shown centred in the window at one window pixel per pixel, over the
// picture and the GBA screens and under the port's menus, with the whole window dimmed behind it by `dim`
// (0xRRGGBBAA; 0 leaves it); NULL hides it. GXPC_GamePanelSize gives the window's
// size in pixels at the last present (0 x 0 before one), the size to draw it at for it to be sharp. Any
// thread; only a window shows it (and SMS_WINDOW_SHOTS), not SMS_SHOTS or the XFB dumps.
void GXPC_GamePanel(const uint8_t* rgba, int width, int height, uint32_t dim);
void GXPC_GamePanelSize(int* w, int* h);
// Where the panel was last shown, in the window's pixels (GXPC_WindowSize): 1, or 0 while none is.
int GXPC_GamePanelAt(int* x, int* y, int* w, int* h);
// The window's own size. GXPC_SetPictureArea: where the picture goes in a window of that size, {left, top, width, height}
// in its pixels, with GXPC_GamePanel's panels on the part of it that shows (a phone's picture that the player moved or
// sized, or a phone held upright, its controls underneath). `fit` is the area the picture's own shape is fitted into
// first; `area` is where that goes, so one of another shape stretches it, though a picture that follows the window's
// shape (GXPC_SetWidescreenAuto) follows the area's instead and fills it. Both NULL, the default, or a window of another
// size: in the window's middle, and the panels may use the whole window. Any thread.
void GXPC_WindowSize(int* w, int* h);
void GXPC_SetPictureArea(const float fit[4], const float area[4], int winW, int winH);
// Enable clicks in the native centred 640x480 game menus.
// GameClick consumes one event (1 left, 2 right, 3 wheel up, 4 wheel down, 0 none).
void GXPC_GamePointer(int open);
int GXPC_GameClick(int* x, int* y);
// Where the panel's top and left edges are, in window pixels from the window's top-left; below 0 (as it starts):
// centred on that axis. Each stays until set again.
void GXPC_GamePanelTop(int y);
void GXPC_GamePanelLeft(int x);
// Touch controls (the Colosseum port's host/touch.c, gx_touch_overlay.cpp): RGBA8 panels with their top left at (x, y)
// in window pixels, over the game's panel. NULL keeps the panel's picture and moves it; a width of 0 hides it. Any thread.
enum { GXPC_TOUCH_PANELS = 41 };
void GXPC_TouchPanel(int slot, const uint8_t* rgba, int width, int height, int x, int y);
// Captures every nth frame of the window as SMS_WINDOW_SHOTS does (0 stops): a test aid's recording.
void GXPC_WindowRecord(int every);

// Names over other players (multiplayer, gx_ext_overlay.cpp): each label's
// bottom centre at (x, y) across the game's picture (0..1 from its top left),
// `alpha` 0..1. Replaces the last list; count 0 hides them all. Any thread;
// only a window shows them, not SMS_SHOTS. Text is ASCII.
#define GXPC_MAX_LABELS 8
typedef struct GXPCLabel {
    char text[24];
    float x, y, alpha;
} GXPCLabel;
void GXPC_ExtOverlayLabels(const GXPCLabel* labels, int count);

// Native mods' drawing (ext/modapi, gx_mod_layer.cpp): triangles in canvas
// units (the game's picture, canvasW x canvasH from its top left), drawn at
// the window's resolution over the picture and under the port's menus. Each
// batch is `count` vertices from `first` (triangles), sampling `image` (0:
// none) and kept inside its clip rectangle (canvas units; clip[2] < 0: none).
// A submission replaces the last; it is drawn on every present until the
// next. Any thread; only a window shows it, not SMS_SHOTS.
typedef struct GXPCModVertex {
    float x, y, u, v;
    uint8_t rgba[4];
} GXPCModVertex;
typedef struct GXPCModBatch {
    uint32_t first, count, image;
    float clip[4];
} GXPCModBatch;
void GXPC_ModLayerSubmit(const GXPCModVertex* v, int nv, const GXPCModBatch* b, int nb, float canvasW, float canvasH);
// The canvas for the next submission: 480 high, as wide as the picture.
void GXPC_ModLayerCanvas(float* w, float* h);
// Images for the batches: RGBA8 pixels (copied), or a file stb_image reads;
// 0 on failure. Uploaded on the GL thread when first drawn. Any thread.
uint32_t GXPC_ModImageCreate(const uint8_t* rgba, int w, int h);
uint32_t GXPC_ModImageLoad(const char* path, int* w, int* h);
void GXPC_ModImageFree(uint32_t image);
// Keys for the native mods: the hook sees every key event the port's own
// menus and keys leave, before the controls; returning non-zero keeps it from
// them. Called on the game thread (in PADRead). mods: 1 shift, 2 ctrl, 4 alt.
typedef int (*GXPCKeyHook)(int scancode, int down, int repeat, int mods);
void GXPC_SetKeyHook(GXPCKeyHook hook);
// SDL key names and scancodes: "F3", "Space", "A"; -1 / "" when unknown.
int GXPC_KeyFromName(const char* name);
const char* GXPC_KeyName(int scancode);

// A picture shown in place of the texture whose data the game keeps at `data`
// (gx_texture.cpp): RGBA8, w x h, row 0 at the top, drawn with mipmaps at the
// texture's place, size and filtering. `bytes` of the data are hashed now and
// when it changes: different data there later (that memory reused) drops the
// picture. NULL `rgba` drops it now. For textures a game keeps a copy of its
// own, such as multiplayer's players, each in their own colours. Any thread:
// the picture is copied, and uploaded the next time the texture is drawn.
void GXPC_SetTextureOverride(const void* data, size_t bytes, const uint8_t* rgba, int w, int h);
// The texture whose data is at `data` drawn as it is (a texture pack's picture
// for it too), never Mario's look (SMS_MARIO_LOOK), whose pictures would find
// a copy of Mario's textures by their data as well: another player's, with no
// picture of theirs. Dropped as a picture is (GXPC_SetTextureOverride with
// NULL `rgba`, or the data changing).
void GXPC_SetTexturePlain(const void* data, size_t bytes);
// A live picture for the texture at `data`: w x h RGBA (a multiple of the texture's size), clear
// at first, kept while the game rewrites the data (unlike GXPC_SetTextureOverride, which drops
// its picture then); the port writes into it with GXPC_UpdateTextureLive (a glyph cache drawn
// at a higher resolution). Only changed rectangles are sent to the GPU.
void GXPC_SetTextureLive(const void* data, int w, int h);
void GXPC_PrepareTextureLive(const void* data);  // sends it now (the game's thread, between frames), not at its first draw
void GXPC_UpdateTextureLive(const void* data, int x, int y, int rw, int rh, const uint8_t* rgba);
// Whether the texture at `data` is still drawn plain (GXPC_SetTexturePlain): not
// since dropped, or its data changed.
int GXPC_TextureIsPlain(const void* data, size_t bytes);
// Drops every such picture, and every plain texture (a stage's memory is let go).
void GXPC_ClearTextureOverrides(void);

/* Statistics for the current frame (reset by GXCopyDisp). */
typedef struct GXPCStats {
    uint32_t draws, vertices, shaderCompiles, textureUploads, efbCopies;
} GXPCStats;
void GXPC_GetStats(GXPCStats* out);
void GXPC_GetLastFrameStats(GXPCStats* out); /* the last completed display frame */
double GXPC_GxSeconds(void);                   /* wall time spent inside sms_gx so far */
/* Where the game thread's time goes, as seconds since start. gx is all time
 * inside sms_gx apart from presenting; the parts of it (vertices .. gpuWait)
 * are measured only while GXPC_SetDetailedTimers(1) is on (the overlay turns
 * it on, as does SMS_GX_STATS). gpuWait is time blocked on the GPU (fences,
 * reading back copies, peeks and pixel counts); present is drawing the XFB to
 * the window, swap is SDL_GL_SwapWindow. idle is the time the game had no
 * runnable thread (waiting for the next retrace), from GXPC_SetIdleClock. */
typedef struct GXPCTimes {
    double gx, vertices, draws, textures, copies, peeks, gpuWait, present, swap, idle;
} GXPCTimes;
void GXPC_GetTimes(GXPCTimes* out);
void GXPC_SetDetailedTimers(int on);
void GXPC_SetIdleClock(double (*idleSeconds)(void));
/* Blend an RGBA image (row 0 = top) onto the window at (x, y) from its top-left,
 * magnified by scale. Call between GXPC_PresentXFB and the swap.
 * rgba = NULL reuses the last uploaded panel (w and h must match). */
void GXPC_DrawOverlay(const uint8_t* rgba, int w, int h, int x, int y, int scale, int winW, int winH);
/* Overlay (backtick in the window): the controls and the frame rate. Toggle, and draw it before a swap. */
void GXPC_OverlayToggle(void);
void GXPC_OverlayDraw(int winW, int winH);
// How the game runs, over the last second: frames shown a second, a frame's time and the slowest one's, the GPU's share of a
// frame (below 0 where it is not known: Metal says), and the size the game is drawn at. Any thread.
typedef struct GXPCLive {
    float fps, frameMs, worstMs, gpuMs;
    int width, height;
} GXPCLive;
void GXPC_LiveStats(GXPCLive* out);
int GXPC_FrameTimes(float* ms, int most); /* the last frames' times, oldest first; gives how many */
void GXPC_OverlayFrame(void);  /* every display copy, presented or not: the overlay's frame clock */
int GXPC_OverlayVisible(void);
/* The controls the overlay lists, as the game reads them (its own bindings, not defaults): one line per control,
 * "what\tkeyboard\tcontroller", any of them empty. A line with no tab is a note across the panel. Any thread. */
void GXPC_OverlaySetControls(const char* lines);

/* FIFOs the GPU runs later (Pokémon XD's layers): record what the game writes, raw or through the API, into memory
 * (the API merging register fields from a CPU-side copy of the state, as the SDK does), and run a stretch of it */
void GXPC_FifoRecord(void* dest, void* base, unsigned int size);   /* a ring: wraps at base + size */
void* GXPC_FifoRecordPtr(void);     /* where the next byte goes, or NULL when not recording */
unsigned int GXPC_FifoTakeWraps(void); /* how many times recording wrapped at base + size since last taken */
void GXPC_FifoRecordEnd(void);
void GXPC_FlushDirtyState(void);    /* GXFlush's part: the vertex descriptor and formats set since the last draw */
unsigned int GXPC_FifoRun(const void* data, unsigned int size);   /* bytes run: less when it ends inside a command */

#ifdef __cplusplus
}

/* C++ replacement for the write-gather pipe union: `GXWGFifo.f32 = x` becomes
 * a call into the pipe.  To use it, GXVert.h (TARGET_PC) does
 *     #define GXWGFifo GXPC_WGPipe
 * instead of the 0xCC008000 cast. */
struct GXPCWGPipe {
    struct U8 { void operator=(uint8_t v) const { GXPC_Put8(v); } } u8;
    struct S8 { void operator=(int8_t v) const { GXPC_Put8((uint8_t)v); } } s8;
    struct U16 { void operator=(uint16_t v) const { GXPC_Put16(v); } } u16;
    struct S16 { void operator=(int16_t v) const { GXPC_Put16((uint16_t)v); } } s16;
    struct U32 { void operator=(uint32_t v) const { GXPC_Put32(v); } } u32;
    struct S32 { void operator=(int32_t v) const { GXPC_Put32((uint32_t)v); } } s32;
    struct F32 { void operator=(float v) const { GXPC_PutF32(v); } } f32;
};
extern const GXPCWGPipe GXPC_WGPipe;
#endif

#endif
