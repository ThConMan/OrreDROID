// A picture the game draws itself and shows over its own (the Colosseum port's Settings screen,
// host/settingsmenu.c): set from any thread with GXPC_GamePanel, shown centred in the
// window at one window pixel per pixel, over the picture and the GBA screens and under the port's
// menus, with the window dimmed by a colour behind it. The game draws it at GXPC_GamePanelSize, the
// window's size in pixels, so it stays sharp; until it catches up with a new window size the
// old one is shown, centred.
#include "gx_game_panel.h"
#include "gx_internal.h"

#include <sms_gx/gx_pc.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

std::mutex s_lock;
std::vector<uint8_t> s_px;  // RGBA8, s_w x s_h; empty: hidden
int s_w = 0, s_h = 0;
bool s_fresh = false;       // changed since it was last uploaded
uint32_t s_dim = 0;         // 0xRRGGBBAA over the picture behind it; 0 none
std::vector<uint8_t> s_dimPx;  // that colour, as large as the picture (made again only when its size changes)
int s_dimW = 0, s_dimH = 0;
uint32_t s_dimShown = 0;
std::atomic<int> s_picW{0}, s_picH{0}, s_winW{0}, s_winH{0};
std::mutex s_areaLock;
gx::PictureArea s_fit{}, s_area{};  // GXPC_SetPictureArea's
int s_areaWinW = 0, s_areaWinH = 0;  // the window they are for; 0: none
std::atomic<int> s_top{-1};    // the panel's top in the window; below 0: centred
std::atomic<int> s_left{-1};   // the panel's left in the window; below 0: centred
int s_atX = 0, s_atY = 0;      // where it was last shown (s_lock)
bool s_shown = false;

}  // namespace

extern "C" void GXPC_GamePanel(const uint8_t* rgba, int width, int height, uint32_t dim) {
    std::lock_guard<std::mutex> lock(s_lock);
    s_dim = rgba ? dim : 0;
    if (!rgba || width <= 0 || height <= 0) {
        s_px.clear();
        s_w = s_h = 0;
        s_shown = false;
    } else {
        s_px.assign(rgba, rgba + size_t(width) * height * 4);
        s_w = width;
        s_h = height;
    }
    s_fresh = true;
}

extern "C" void GXPC_GamePanelTop(int y) { s_top = y; }
extern "C" void GXPC_GamePanelLeft(int x) { s_left = x; }

extern "C" void GXPC_GamePanelSize(int* w, int* h) {
    if (w) *w = s_picW.load();
    if (h) *h = s_picH.load();
}

extern "C" int GXPC_GamePanelAt(int* x, int* y, int* w, int* h) {
    std::lock_guard<std::mutex> lock(s_lock);
    if (!s_shown) return 0;
    *x = s_atX, *y = s_atY, *w = s_w, *h = s_h;
    return 1;
}

extern "C" void GXPC_WindowSize(int* w, int* h) {
    if (w) *w = s_winW.load();
    if (h) *h = s_winH.load();
}
extern "C" void GXPC_SetPictureArea(const float fit[4], const float area[4], int winW, int winH) {
    std::lock_guard<std::mutex> lock(s_areaLock);
    const bool on = fit && area && fit[2] >= 1 && fit[3] >= 1 && area[2] >= 1 && area[3] >= 1;
    s_areaWinW = on ? winW : 0;
    s_areaWinH = on ? winH : 0;
    if (!on) return;
    s_fit = {fit[0], fit[1], fit[2], fit[3]};
    s_area = {area[0], area[1], area[2], area[3]};
}

namespace gx {

bool pictureArea(int winW, int winH, PictureArea* fit, PictureArea* area) {
    std::lock_guard<std::mutex> lock(s_areaLock);
    const bool on = winW > 0 && winW == s_areaWinW && winH == s_areaWinH;
    *fit = on ? s_fit : PictureArea{0, 0, float(winW), float(winH)};
    *area = on ? s_area : *fit;
    return on;
}

void gamePanelRender(int winW, int winH) {
    if (winW <= 0 || winH <= 0) return;
    // the window, not the last present's picture: XD presents pictures of other sizes and places too (its menus' own
    // copies), and the picture is centred in the window anyway
    int px = 0, py = 0, pw = winW, ph = winH, dx = 0, dy = 0, dw = winW, dh = winH;  // the panel's room, and what is dimmed
    PictureArea fit, area;
    if (pictureArea(winW, winH, &fit, &area)) {
        // what shows of it; the panels are drawn for its height, and need four thirds of that across
        const int left = std::clamp(int(area.x + 0.5f), 0, winW - 1), right = std::clamp(int(area.x + area.w + 0.5f), left + 1, winW);
        const int top = std::clamp(int(area.y + 0.5f), 0, winH - 1), bottom = std::clamp(int(area.y + area.h + 0.5f), top + 1, winH);
        dx = left, dy = top, dw = right - left, dh = bottom - top;
        px = left, pw = right - left, ph = std::max(1, std::min(bottom - top, pw * 3 / 4));
        py = top + (bottom - top - ph) / 2;
    }
    s_winW = winW;
    s_winH = winH;
    s_picW = pw;
    s_picH = ph;
    std::lock_guard<std::mutex> lock(s_lock);
    if (!s_w) return;
    if (s_dim & 0xFF) {
        const bool fresh = dw != s_dimW || dh != s_dimH || s_dim != s_dimShown;
        if (fresh) {
            s_dimW = dw;
            s_dimH = dh;
            s_dimShown = s_dim;
            const uint8_t c[4] = {uint8_t(s_dim >> 24), uint8_t(s_dim >> 16), uint8_t(s_dim >> 8), uint8_t(s_dim)};
            s_dimPx.resize(size_t(dw) * dh * 4);
            for (size_t i = 0; i < s_dimPx.size(); i += 4) memcpy(&s_dimPx[i], c, 4);
        }
        drawOverlayPanel(OVERLAY_GAME_PANEL_DIM, fresh ? s_dimPx.data() : nullptr, dw, dh, dx, dy, 1, winW, winH);
    }
    const int top = s_top.load();
    const int left = s_left.load();
    s_atX = left >= 0 ? px + left : px + (pw - s_w) / 2;
    s_atY = top >= 0 ? py + top : py + (ph - s_h) / 2;
    s_shown = true;
    drawOverlayPanel(OVERLAY_GAME_PANEL, s_fresh ? s_px.data() : nullptr, s_w, s_h, s_atX, s_atY, 1, winW, winH);
    s_fresh = false;
}

}  // namespace gx
