#!/bin/bash
# A PC build with the touch controls (COLO_TOUCH=1), made from Orre Launcher's own build: only what they change is compiled,
# into build/pc-touch. The launcher's folder is read, never written.   . tools/ios_env.sh; tools/touch_pc.sh [GAME=launcher's game folder]
#   OFFSCREEN=1: its window opens off the screen, for automatic tests
set -e
cd "$(dirname "$0")/.."
P=$(pwd -W 2>/dev/null || pwd)
GAME=${GAME:-$(cygpath -m "$APPDATA")/colosseum-launcher/game}
OUT=$P/build/pc-touch
mkdir -p "$OUT"
HOST="-c -O2 -g -fno-strict-aliasing -Wall -Wno-unused-function -Wno-unused-variable -D_POSIX_THREAD_SAFE_FUNCTIONS=200112L -D_FILE_OFFSET_BITS=64"
X=$P/ext/sms_gx
INC="-I$P/host -I$X/include -I$X/src -I$X/port_include -I$P/ext/port_headers/port_include -I$P/ext/dolphin_sdk/include -I$P/ext/port_headers -I$(cygpath -m "$(dirname "$(command -v gcc)")/..")/include/SDL2"
for f in touch autosave autosavegame audio os quitmenu packlooks pokemonpacks card saveslots saveanywhere pcboxes shadowtrade shadowtrade_io test cheathooks vi sdk settings battlespeed; do gcc -std=gnu11 $HOST $INC host/$f.c -o "$OUT/$f.o"; done
g++ -std=gnu++17 $HOST $INC host/pad.cpp -o "$OUT/pad.o"
# the game's own files this folder changes (patches/series 930), with the launcher's compiler settings
mkdir -p "$OUT/game"
for u in hero_move; do
    ( unset COLO_TARGET; export COLO_PORT=$GAME
      python3 -X utf8 -I "$GAME/tools/cc_unit.py" ir "$P/build/mirror/src/game/$u.c" "$OUT/game/$u.be.ll" game_$u game/$u.c "$GAME/build/syms_main.json"
      python3 -X utf8 -I "$GAME/tools/cc_unit.py" obj "$OUT/game/$u.be.ll" "$OUT/game/$u.o" )
done
# the renderer's files the panels are in, with the launcher's own flags and this folder's headers first
flag() { sed -n "/sms_gx.dir\/src\/gx_platform.cpp.obj:/,/^$/s/^  $1 = //p" "$GAME/build/sms_gx/build.ninja"; }
platform=$X/src/gx_platform.cpp
if [ -n "$OFFSCREEN" ]; then
    platform=$OUT/gx_platform_offscreen.cpp
    { echo '#include <SDL2/SDL.h>'; echo 'static void offscreen(SDL_Window* w, int, int) { SDL_SetWindowPosition(w, -20000, -20000); }'
      sed -e 's/s_title.c_str(), layout.x, layout.y,/s_title.c_str(), -20000, -20000,/' -e 's/SDL_WINDOW_HIDDEN)/SDL_WINDOW_HIDDEN | SDL_WINDOW_SKIP_TASKBAR)/' \
          -e 's/SDL_SetWindowPosition(/offscreen(/' "$X/src/gx_platform.cpp"; } > "$platform"
    [ "$(grep -c 'offscreen(\|-20000, -20000,' "$platform")" = 4 ]
fi
for f in "$platform" "$X/src/gx_render.cpp" "$X/src/gx_touch_overlay.cpp" "$X/src/gx_overlay.cpp" "$X/src/gx_game_panel.cpp" "$X/src/gx_gba_overlay.cpp"; do
    g++ -c $(flag DEFINES) $(flag FLAGS) -I"$X/include" -I"$X/src" $(flag INCLUDES) "$f" -o "$OUT/$(basename "$f" .cpp | sed s/_offscreen//).o" &
done
wait
cp "$GAME/build/sms_gx/libsms_gx.a" "$OUT/libsms_gx.a"
for f in gx_platform gx_render gx_touch_overlay gx_overlay gx_game_panel gx_gba_overlay; do cp "$OUT/$f.o" "$OUT/$f.cpp.obj"; done
ar r "$OUT/libsms_gx.a" "$OUT"/gx_platform.cpp.obj "$OUT"/gx_render.cpp.obj "$OUT"/gx_touch_overlay.cpp.obj "$OUT"/gx_overlay.cpp.obj "$OUT"/gx_game_panel.cpp.obj "$OUT"/gx_gba_overlay.cpp.obj
sed -E -e "s#^\"build/host/(audio|os|quitmenu|packlooks|pokemonpacks|card|saveslots|saveanywhere|pcboxes|shadowtrade|shadowtrade_io|test|cheathooks|vi|sdk|settings|battlespeed)\.c\.o\"#\"$OUT/\1.o\"#" -e "s|^\"build/colosseum.exe\"|\"$OUT/colosseum-touch.exe\"|" -e "s|^\"build/host/pad.cpp.o\"|\"$OUT/pad.o\"\n\"$OUT/touch.o\"\n\"$OUT/autosave.o\"\n\"$OUT/autosavegame.o\"|" \
    -e "s|^\"build/obj/game/(hero_move)\.o\"|\"$OUT/game/\1.o\"|" -e "s|^\"build/sms_gx/libsms_gx.a\"|\"$OUT/libsms_gx.a\"|" "$GAME/build/link/cmd.rsp" > "$OUT/cmd.rsp"
# (wrapped here and not yet in the launcher's game)
grep -q "wrap=heroMoveTermEvent" "$OUT/cmd.rsp" || sed -i "s/--wrap=_flagSet,/--wrap=_flagSet,--wrap=heroMoveTermEvent,/" "$OUT/cmd.rsp"
grep -q "wrap=heroMoveTermEvent" "$OUT/cmd.rsp"
[ "$(grep -c "$OUT/" "$OUT/cmd.rsp")" = 24 ]
rm -f "$OUT"/old-*.exe 2>/dev/null || true
[ ! -f "$OUT/colosseum-touch.exe" ] || mv "$OUT/colosseum-touch.exe" "$OUT/old-$$.exe"   # (one Windows is still closing keeps its file)
(cd "$GAME" && g++ "@$OUT/cmd.rsp")
echo "$OUT/colosseum-touch.exe"
