// A picture the game draws itself over its own (gx_game_panel.cpp): the Colosseum port's Settings
// screen, set from any thread with GXPC_GamePanel (sms_gx/gx_pc.h).
#ifndef SMS_GX_GAME_PANEL_H
#define SMS_GX_GAME_PANEL_H

namespace gx {

#ifdef SMS_GX_HAVE_SDL2
// On the GL thread, between presenting the frame and the swap: over the picture, under the menus.
void gamePanelRender(int winW, int winH);
#else
inline void gamePanelRender(int, int) {}
#endif

}  // namespace gx

#endif
