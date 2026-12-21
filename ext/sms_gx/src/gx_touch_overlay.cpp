// The touch controls' pictures (the Colosseum port's host/touch.c draws them): a panel each, so a
// button pressed or a stick moved uploads that one or nothing.
#include "gx_touch_overlay.h"
#include "gx_internal.h"

#include <sms_gx/gx_pc.h>

#include <mutex>
#include <vector>

namespace {

struct Panel {
    std::vector<uint8_t> px;
    int w = 0, h = 0, x = 0, y = 0;
    bool fresh = false;  // changed since it was last uploaded
};
std::mutex s_lock;
Panel s_panels[GXPC_TOUCH_PANELS];

}  // namespace

extern "C" void GXPC_TouchPanel(int slot, const uint8_t* rgba, int width, int height, int x, int y) {
    if (slot < 0 || slot >= GXPC_TOUCH_PANELS) return;
    std::lock_guard<std::mutex> lock(s_lock);
    Panel& p = s_panels[slot];
    p.x = x;
    p.y = y;
    if (width <= 0 || height <= 0) {
        p.w = p.h = 0;
    } else if (rgba) {
        p.px.assign(rgba, rgba + size_t(width) * height * 4);
        p.w = width;
        p.h = height;
        p.fresh = true;
    }
}

namespace gx {

void touchOverlayRender(int winW, int winH) {
    static_assert(int(OVERLAY_TOUCH) + int(GXPC_TOUCH_PANELS) == int(OVERLAY_SLOTS), "a slot for each panel");
    std::lock_guard<std::mutex> lock(s_lock);
    for (int i = 0; i < GXPC_TOUCH_PANELS; i++) {
        Panel& p = s_panels[i];
        if (!p.w) continue;
        drawOverlayPanel(OverlaySlot(OVERLAY_TOUCH + i), p.fresh ? p.px.data() : nullptr, p.w, p.h, p.x, p.y, 1, winW, winH);
        p.fresh = false;
    }
}

}  // namespace gx
