// Game Boy Advances' screens over the window (the Colosseum port's host/gba.c): each GBA that is on
// shows its picture at the bottom right of the game's, small, or big in the middle while the player
// is using it, with a line above it saying how to switch. The pictures keep the GBA's shape and go
// up in whole steps (nearest, as the panels are drawn), so its pixels stay sharp.
#include "gx_gba_overlay.h"
#include "gx_internal.h"

#include <sms_gx/gx_pc.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

constexpr int kSockets = 4;
struct Screen {
    std::vector<uint8_t> px;   // RGBA8, w x h
    int w = 0, h = 0;
    bool fresh = false;        // changed since it was last drawn
    int state = 0;             // GXPC_GBA_*
    std::string caption;
    bool captionFresh = true;
    std::vector<uint8_t> text; // the caption's panel
    int textW = 0, textH = 0, textGlyph = 0;
};
std::mutex s_lock;
Screen s_screens[kSockets];

const uint8_t kPanelBg[4] = {16, 18, 24, 200};
const uint8_t kText[4] = {235, 238, 245, 255};
const uint8_t kFrame[4] = {8, 8, 10, 230};
constexpr int kCapH = 7;  // stb_easy_font's capital height

}  // namespace

extern "C" void GXPC_GBAScreen(int socket, const uint8_t* rgba, int width, int height) {
    if (socket < 0 || socket >= kSockets) return;
    std::lock_guard<std::mutex> lock(s_lock);
    Screen& s = s_screens[socket];
    if (!rgba || width <= 0 || height <= 0) {
        s.px.clear();
        s.w = s.h = 0;
    } else {
        // with a pixel of dark frame round it, so it stands apart from the game's picture
        s.w = width + 2;
        s.h = height + 2;
        s.px.resize(size_t(s.w) * s.h * 4);
        for (size_t i = 0; i < s.px.size(); i += 4) memcpy(&s.px[i], kFrame, 4);
        for (int y = 0; y < height; y++) memcpy(&s.px[(size_t(y + 1) * s.w + 1) * 4], rgba + size_t(y) * width * 4, size_t(width) * 4);
    }
    s.fresh = true;
}

extern "C" void GXPC_GBAState(int socket, int state, const char* caption) {
    if (socket < 0 || socket >= kSockets) return;
    std::lock_guard<std::mutex> lock(s_lock);
    Screen& s = s_screens[socket];
    s.state = state;
    const std::string c = caption ? caption : "";
    if (c != s.caption) {
        s.caption = c;
        s.captionFresh = true;
    }
}

namespace gx {

static void captionPanel(Screen& s, int glyph) {
    if (!s.captionFresh && s.textGlyph == glyph) return;
    s.captionFresh = false;
    s.textGlyph = glyph;
    if (s.caption.empty()) {
        s.text.clear();
        s.textW = s.textH = 0;
        return;
    }
    const int pad = 3 * glyph;
    s.textW = overlayTextWidth(s.caption.c_str()) * glyph + 2 * pad;
    s.textH = kCapH * glyph + 2 * pad;
    s.text.assign(size_t(s.textW) * s.textH * 4, 0);
    overlayFillRect(s.text, s.textW, s.textH, 0, 0, s.textW, s.textH, kPanelBg);
    overlayText(s.text, s.textW, s.textH, pad, pad, s.caption.c_str(), kText, glyph);
}

void gbaOverlayRender(int winW, int winH) {
    if (winW <= 0 || winH <= 0) return;
    std::lock_guard<std::mutex> lock(s_lock);
    bool any = false;
    for (const Screen& s : s_screens) any = any || (s.state && (s.w || !s.caption.empty()));
    if (!any) return;
    const PresentRect pic = lastPresentRect();
    // (the part of the picture that the window shows)
    const int x0 = std::max(0, pic.x), y0 = std::max(0, pic.y), x1 = std::min(winW, pic.x + pic.w), y1 = std::min(winH, pic.y + pic.h);
    const bool havePic = x1 > x0 && y1 > y0;
    const int px = havePic ? x0 : 0, py = havePic ? y0 : 0;
    const int pw = havePic ? x1 - x0 : winW, ph = havePic ? y1 - y0 : winH;
    const int margin = std::max(4, ph / 40);
    const int glyph = std::max(2, (winH + 360) / 720);
    // small ones from the right, along the bottom
    int right = px + pw - margin;
    for (int i = 0; i < kSockets; i++) {
        Screen& s = s_screens[i];
        if (!s.state) continue;
        captionPanel(s, glyph);
        const bool big = s.state == GXPC_GBA_FOCUSED;
        const int w = s.w ? s.w : 242, h = s.h ? s.h : 162;
        // big: most of the picture's height; small: about a quarter of it
        const int scale = std::max(1, big ? std::min(ph * 3 / 4 / h, pw * 9 / 10 / w) : ph / 4 / h);
        int x, y;
        if (big) {
            x = px + (pw - w * scale) / 2;
            y = py + (ph - h * scale) / 2 + (s.textH ? s.textH / 2 : 0);
        } else {
            x = right - w * scale;
            y = py + ph - margin - h * scale;
            right = x - margin;
        }
        if (s.w) {
            drawOverlayPanel(OverlaySlot(OVERLAY_GBA_SCREEN + i), s.fresh ? s.px.data() : nullptr, s.w, s.h, x, y, scale, winW, winH);
            s.fresh = false;
        }
        if (s.textW) {
            const int tx = std::max(px, std::min(x + (w * scale - s.textW) / 2, px + pw - s.textW));
            const int ty = s.w ? std::max(py, y - s.textH - glyph) : py + ph - margin - s.textH;
            drawOverlayPanel(OverlaySlot(OVERLAY_GBA_TEXT + i), s.text.data(), s.textW, s.textH, tx, ty, 1, winW, winH);
        }
    }
}

}  // namespace gx
