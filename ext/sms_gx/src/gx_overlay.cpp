// The overlay: backtick (`) in the window toggles a panel with the game's controls, as it reads
// them (GXPC_OverlaySetControls: the player's bindings, not defaults), the port's own keys, and
// below them the frame rate, frame times, sms_gx counters and the GL renderer.
// Text is rasterised on the CPU with stb_easy_font and blended on top of the
// presented frame (GXPC_DrawOverlay), so it touches no game-visible GL state.
#include "gx_internal.h"
#include "gl_funcs.h"
#include "sms_gx/gx_pc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "third_party/stb_easy_font.h"
#ifdef SMS_GX_HAVE_METAL
#include "mtl/glmtl.h"
#endif

namespace {

bool s_visible = false;
std::atomic<bool> s_panelDirty(true);
std::mutex s_controlsLock;
std::string s_controls;  // GXPC_OverlaySetControls

double nowSeconds() { return gx::monoSeconds(); }

std::mutex s_liveLock;  // GXPC_LiveStats, GXPC_FrameTimes
GXPCLive s_live = {0, 0, 0, -1, 0, 0};
enum { kTimes = 120 };
float s_times[kTimes];
unsigned s_timesSeen = 0;
double s_gpuAtWindow = 0;
uint32_t s_droppedAtWindow = 0;

// Frame timing over a sliding one-second window, refreshed once a second so
// the numbers are readable, with where the game thread's time went. It counts
// the game's frames (display copies); frames the VI layer does not present
// (GXPC_SkipNextPresent) are counted apart as not shown.
struct FrameClock {
    double start = 0, windowStart = 0, last = 0;
    GXPCTimes atWindow = {};
    int frames = 0;
    std::atomic<int> shownFrames{0};  // (counted where frames are presented)
    double worst = 0;
    // shown values, ms per frame
    double fps = 0, shownFps = 0, avgMs = 0, maxMs = 0;
    GXPCTimes per = {};
    double gameMs = 0;
    uint32_t total = 0;

    void tick() {
        double t = nowSeconds();
        if (start == 0) {
            start = windowStart = last = t;
            GXPC_GetTimes(&atWindow);
            return;
        }
        double dt = t - last;
        last = t;
        if (dt > worst) worst = dt;
        frames++;
        total++;
        {
            std::lock_guard<std::mutex> l(s_liveLock);
            s_times[s_timesSeen++ % kTimes] = float(dt * 1000.0);
        }
        double span = t - windowStart;
        if (span >= 1.0) {
            GXPCTimes now;
            GXPC_GetTimes(&now);
            double k = 1000.0 / frames;
            per.gx = (now.gx - atWindow.gx) * k;
            per.vertices = (now.vertices - atWindow.vertices) * k;
            per.draws = (now.draws - atWindow.draws) * k;
            per.textures = (now.textures - atWindow.textures) * k;
            per.copies = (now.copies - atWindow.copies) * k;
            per.peeks = (now.peeks - atWindow.peeks) * k;
            per.gpuWait = (now.gpuWait - atWindow.gpuWait) * k;
            per.present = (now.present - atWindow.present) * k;
            per.swap = (now.swap - atWindow.swap) * k;
            per.idle = (now.idle - atWindow.idle) * k;
            fps = frames / span;
            int seen = shownFrames.exchange(0);
            double gpuMs = -1;
#ifdef SMS_GX_HAVE_METAL
            if (glmtl::active()) {
                const double gpu = glmtl::gpuSeconds();
                const uint32_t dropped = glmtl::droppedFrames();
                gpuMs = seen > 0 ? (gpu - s_gpuAtWindow) * 1000.0 / seen : 0;
                seen = std::max(0, seen - int(dropped - s_droppedAtWindow));
                s_gpuAtWindow = gpu;
                s_droppedAtWindow = dropped;
            }
#endif
            shownFps = seen / span;
            avgMs = span * 1000.0 / frames;
            maxMs = worst * 1000.0;
            gameMs = avgMs - per.gx - per.present - per.swap - per.idle;
            if (gameMs < 0) gameMs = 0;
            {
                std::lock_guard<std::mutex> l(s_liveLock);
                s_live.fps = float(shownFps);
                s_live.frameMs = float(avgMs);
                s_live.worstMs = float(maxMs);
                s_live.gpuMs = float(gpuMs);
                s_live.width = int(lroundf(float(GXPC_GetEfbWidth()) * gx::efbScale()));
                s_live.height = int(lroundf(480.0f * gx::efbScale()));
            }
            atWindow = now;
            windowStart = t;
            frames = 0;
            worst = 0;
        }
    }
} s_clock;

std::string s_renderer;

}  // namespace

namespace gx {
void invalidateOverlay() {
    s_panelDirty = true;
    s_renderer.clear();
}

void overlayFillRect(std::vector<uint8_t>& px, int w, int h, int x0, int y0, int x1, int y1, const uint8_t c[4]) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) memcpy(&px[(size_t(y) * w + x) * 4], c, 4);
}

// stb_easy_font draws only printable ASCII (a byte past it reads outside its tables): UTF-8 letters
// with accents (the "e" in the game's name) lose them, anything else is a "?".
static std::string printable(const char* text) {
    // Latin-1 Supplement U+00C0 to U+00FF without their accents
    static const char kLatin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    std::string out;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p;) {
        if (*p == '\n' || (*p >= 32 && *p < 127)) {
            out += char(*p++);
        } else if (*p == 0xC3 && (p[1] & 0xC0) == 0x80) {
            out += kLatin[p[1] & 0x3F];
            p += 2;
        } else {
            out += '?';
            p++;
            while ((*p & 0xC0) == 0x80) p++;  // the rest of a UTF-8 character
        }
    }
    return out;
}

// stb_easy_font emits axis-aligned quads (4 vertices of x, y, z, rgba).
void overlayText(std::vector<uint8_t>& px, int w, int h, int x, int y, const char* text, const uint8_t c[4], int scale) {
    static char buf[256 * 1024];  // 64 bytes per quad
    std::string shown = printable(text);
    int quads = stb_easy_font_print(0, 0, &shown[0], nullptr, buf, sizeof buf);
    for (int q = 0; q < quads; q++) {
        const float* v = reinterpret_cast<const float*>(buf + q * 64);
        float minX = v[0], maxX = v[0], minY = v[1], maxY = v[1];
        for (int i = 1; i < 4; i++) {
            const float* p = reinterpret_cast<const float*>(buf + q * 64 + i * 16);
            if (p[0] < minX) minX = p[0];
            if (p[0] > maxX) maxX = p[0];
            if (p[1] < minY) minY = p[1];
            if (p[1] > maxY) maxY = p[1];
        }
        overlayFillRect(px, w, h, x + int(minX + 0.5f) * scale, y + int(minY + 0.5f) * scale,
                        x + int(maxX + 0.5f) * scale, y + int(maxY + 0.5f) * scale, c);
    }
}

int overlayTextWidth(const char* text) {
    std::string shown = printable(text);
    return stb_easy_font_width(&shown[0]);
}
}

extern "C" {

void GXPC_OverlayToggle(void) {
    s_visible = !s_visible;
    s_panelDirty = true;
    GXPC_SetDetailedTimers(s_visible);
}
int GXPC_OverlayVisible(void) { return s_visible; }

void GXPC_OverlaySetControls(const char* lines) {
    std::lock_guard<std::mutex> l(s_controlsLock);
    s_controls = lines ? lines : "";
    s_panelDirty = true;
}

void GXPC_OverlayFrame(void) { s_clock.tick(); }

void GXPC_LiveStats(GXPCLive* out) {
    std::lock_guard<std::mutex> l(s_liveLock);
    *out = s_live;
}

int GXPC_FrameTimes(float* ms, int most) {
    std::lock_guard<std::mutex> l(s_liveLock);
    const int n = std::min(std::min(most, int(kTimes)), int(std::min(s_timesSeen, unsigned(kTimes))));
    for (int i = 0; i < n; i++) ms[i] = s_times[(s_timesSeen - unsigned(n - i)) % kTimes];
    return n;
}

void GXPC_OverlayDraw(int winW, int winH) {
    static bool s_envChecked = false;
    if (!s_envChecked) {  // SMS_OVERLAY=1: start with the overlay open
        s_envChecked = true;
        const char* e = getenv("SMS_OVERLAY");
        if (e && *e && strcmp(e, "0") != 0 && !s_visible) GXPC_OverlayToggle();
    }
    s_clock.shownFrames++;
    if (!s_visible) return;
    if (s_renderer.empty()) {
        const char* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        s_renderer = r ? r : "?";
        bool soft = strstr(s_renderer.c_str(), "llvmpipe") || strstr(s_renderer.c_str(), "softpipe") ||
                    strstr(s_renderer.c_str(), "Software");
        if (s_renderer.size() > 44) s_renderer.resize(44);
        if (soft) s_renderer += "\nSOFTWARE RENDERING (no GPU driver): see README";
        if (const char* missing = gx::vulkanMissing(); *missing) {
            std::string why = missing;
            if (why.size() > 60) why.resize(60);
            s_renderer += "\nVULKAN ASKED FOR, DRAWING WITH OPENGL: " + why;
        }
    }
    // Keep drawing the cached panel every frame, but only rasterise and upload
    // at 4 Hz. Rebuilding it at the game's frame rate can miss a retrace and
    // makes the performance display itself distort the measurement.
    static double lastUpdate = 0;
    static int lastWinW = 0, lastWinH = 0;
    static int w = 0, h = 0;
    bool update = s_panelDirty || s_clock.last - lastUpdate >= 0.25 || winW != lastWinW || winH != lastWinH;
    const uint8_t* upload = nullptr;
    static std::vector<uint8_t> px;
    if (update) {
        GXPCStats st;
        GXPC_GetLastFrameStats(&st);
        double up = s_clock.last - s_clock.start;

        // The controls: a table of what, keyboard, controller, with the port's own keys under it
        struct Row {
            std::string cell[3];
            int cells;
        };
        std::vector<Row> rows;
        {
            std::lock_guard<std::mutex> l(s_controlsLock);
            const char* p = s_controls.c_str();
            while (*p) {
                const char* nl = strchr(p, '\n');
                std::string line(p, nl ? size_t(nl - p) : strlen(p));
                p = nl ? nl + 1 : p + line.size();
                Row r{{}, 0};
                for (size_t at = 0; r.cells < 3;) {
                    size_t tab = line.find('\t', at);
                    r.cell[r.cells++] = line.substr(at, tab == std::string::npos ? std::string::npos : tab - at);
                    if (tab == std::string::npos) break;
                    at = tab + 1;
                }
                rows.push_back(r);
            }
        }
        static const char* const kPortKeys[] = {
            "`: this panel     F9: cheat menu     F8: warp menu (or Back while this panel is open)",
            "F11 or Alt+Enter: fullscreen     F12: a trace of the next frame, for bug reports",
        };

        char stats[2048];
        snprintf(stats, sizeof stats,
                 "FPS %.1f (%.1f shown)   frame %.1f ms avg, %.1f ms worst\n"
                 "ms/frame: game %.1f  GX %.1f  present %.1f  swap %.1f  idle %.1f\n"
                 "GX: vertices %.1f  batches %.1f  textures %.1f  copies %.1f  peeks %.1f  GPU wait %.1f\n"
                 "draws %u  vertices %u  EFB copies %u  texture uploads %u  shader compiles %u\n"
                 "frames %u   up %d:%02d   window %dx%d\n"
                 "GL %s",
                 s_clock.fps, s_clock.shownFps, s_clock.avgMs, s_clock.maxMs, s_clock.gameMs, s_clock.per.gx,
                 s_clock.per.present, s_clock.per.swap, s_clock.per.idle, s_clock.per.vertices, s_clock.per.draws,
                 s_clock.per.textures, s_clock.per.copies, s_clock.per.peeks, s_clock.per.gpuWait, st.draws, st.vertices,
                 st.efbCopies, st.textureUploads, st.shaderCompiles, s_clock.total, int(up) / 60, int(up) % 60, winW, winH,
                 s_renderer.c_str());
        const std::string title = std::string(GXPC_WindowTitle()) + " - controls";

        const int pad = 4, line = 12, gap = 10;
        int colW[3] = {0, 0, 0}, noteW = 0;
        for (const Row& r : rows) {
            if (r.cells == 1) noteW = std::max(noteW, gx::overlayTextWidth(r.cell[0].c_str()));
            else
                for (int c = 0; c < r.cells; c++) colW[c] = std::max(colW[c], gx::overlayTextWidth(r.cell[c].c_str()));
        }
        const int tableW = colW[0] + gap + colW[1] + gap + colW[2];
        int textW = std::max({tableW, noteW, gx::overlayTextWidth(title.c_str()), stb_easy_font_width(stats)});
        for (const char* k : kPortKeys) textW = std::max(textW, gx::overlayTextWidth(k));
        const int tableH = int(rows.size()) * line;
        const int portY = pad + line + 4 + tableH + (rows.empty() ? 0 : 6);
        const int statsY = portY + int(sizeof kPortKeys / sizeof kPortKeys[0]) * line + 8;
        w = textW + pad * 2;
        h = statsY + stb_easy_font_height(stats) + pad;
        px.resize(size_t(w) * h * 4);
        const uint8_t bg[4] = {16, 16, 24, 160};
        const uint8_t fg[4] = {255, 255, 255, 255};
        const uint8_t hi[4] = {255, 220, 64, 255};
        const uint8_t dim[4] = {176, 184, 200, 255};
        const uint8_t rule[4] = {96, 104, 128, 255};
        gx::overlayFillRect(px, w, h, 0, 0, w, h, bg);
        gx::overlayText(px, w, h, pad, pad, title.c_str(), hi);
        int y = pad + line + 4;
        for (const Row& r : rows) {
            if (r.cells == 1) {
                gx::overlayText(px, w, h, pad, y, r.cell[0].c_str(), dim);
            } else {
                int x = pad;
                for (int c = 0; c < r.cells; c++) {
                    gx::overlayText(px, w, h, x, y, r.cell[c].c_str(), c == 0 ? hi : fg);
                    x += colW[c] + gap;
                }
            }
            y += line;
        }
        y = portY;
        for (const char* k : kPortKeys) {
            gx::overlayText(px, w, h, pad, y, k, fg);
            y += line;
        }
        gx::overlayFillRect(px, w, h, pad, statsY - 5, w - pad, statsY - 4, rule);
        gx::overlayText(px, w, h, pad, statsY, stats, dim);

        upload = px.data();
        lastUpdate = s_clock.last;
        lastWinW = winW;
        lastWinH = winH;
        s_panelDirty = false;
    }

    int scale = winH >= 720 ? 3 : 2;
    while (scale > 1 && (w * scale > winW || h * scale > winH)) scale--;
    GXPC_DrawOverlay(upload, w, h, 8, 8, scale, winW, winH);
}

}  // extern "C"
