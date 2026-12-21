// Game Boy Advances' screens (gx_gba_overlay.cpp): the Colosseum port's GBAs on the controller
// sockets, at the bottom right of the game's picture or big in the middle, set from any thread with
// GXPC_GBAScreen and GXPC_GBAState (sms_gx/gx_pc.h).
#ifndef SMS_GX_GBA_OVERLAY_H
#define SMS_GX_GBA_OVERLAY_H

namespace gx {

#ifdef SMS_GX_HAVE_SDL2
// On the GL thread, between presenting the frame and the swap: over the picture, under the menus.
void gbaOverlayRender(int winW, int winH);
#else
inline void gbaOverlayRender(int, int) {}
#endif

}  // namespace gx

#endif
