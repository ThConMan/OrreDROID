// Touch controls drawn over the game (gx_touch_overlay.cpp): the Colosseum port's host/touch.c.
#ifndef SMS_GX_TOUCH_OVERLAY_H
#define SMS_GX_TOUCH_OVERLAY_H

namespace gx {

#ifdef SMS_GX_HAVE_SDL2
// On the GL thread, after the game's own panel and under the port's menus.
void touchOverlayRender(int winW, int winH);
#else
inline void touchOverlayRender(int, int) {}
#endif

}  // namespace gx

#endif
