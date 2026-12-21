#!/bin/sh
# Build the native PC port of Pokémon Colosseum (GC6E01): build/colosseum, or on Windows
# (an MSYS2 MINGW64 shell, or build.cmd) build/colosseum.exe. On macOS build/colosseum is native:
# arm64 on Apple silicon, x86_64 on Intel (tools/macos_deps.sh fetches SDL2 and MoltenVK).
#   DECOMP=path/to/pkmn-colosseum (with orig/GC6E01 set up and `ninja build.ninja` run once;
#          default ../pkmn-colosseum)
#   COLO_CLANG="clang command" (default, downloaded to build/deps: on Windows llvm-mingw's clang 19,
#          on macOS zig 0.14.1's clang)
#   COLO_UNIT_CACHE=dir keep what game units compile to there, for builds in other folders
#          (tools/unit_cache.py; default: none)
#   COLO_ARCH=x86_64 on Apple silicon: the Intel build, which runs under Rosetta 2
#   JOBS=n parallel jobs
set -e
P=$(cd "$(dirname "$0")" && pwd)
. "$P/tools/env.sh"
mkdir -p "$P/build" "$GB"
[ -z "$MAC" ] || "$P/tools/macos_deps.sh"
$PY -I "$P/tools/cflags.py"
# XD: the decomp's build file and unit list (its configure.py; no game files needed), which tools/units.py reads
[ "$COLO_GAME" != xd ] || [ -f "$DECOMP/objdiff.json" ] || (cd "$DECOMP" && $PY configure.py > /dev/null)
# (XD: every unit is in the DOL, and its list comes from the decomp's objdiff.json: tools/units.py)
[ "$COLO_GAME" = xd ] || $PY -I "$P/tools/colo-tools/manifest.py" "$DECOMP" "$P/manifest.json" > /dev/null
$PY -I "$P/tools/symbols.py" "$DECOMP/config/$GAME_ID" "$GB/syms_main.json" $([ "$COLO_GAME" = xd ] && echo --cxx)
[ "$COLO_GAME" = xd ] || $PY -I "$P/tools/rels.py" > /dev/null
$PY -I "$P/tools/units.py" > /dev/null
$PY -I "$P/tools/unit_cache.py" id
$PY -I "$P/tools/decomp_patch.py" apply
$PY -I "$P/tools/gen_build.py"
ninja -C "$GB" -f build.ninja -j"$JOBS" game
# every call against every definition, across units
$PY -I "$P/tools/check_calls.py"
# macOS: Apple's clang and the universal SDL2.framework
[ -z "$MAC" ] || set -- "-DCMAKE_OSX_ARCHITECTURES=$COLO_ARCH" "-DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET" -DCMAKE_C_COMPILER=/usr/bin/clang \
    -DCMAKE_CXX_COMPILER=/usr/bin/clang++ "-DSMS_SDL2_FRAMEWORK=$P/build/deps/SDL2.framework"
[ -f "$P/build/sms_gx/build.ninja" ] || cmake -G Ninja -S "$P/ext/sms_gx" -B "$P/build/sms_gx" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DSMS_GX_BUILD_TESTS=OFF -DSMS_GX_VULKAN=ON "$@"
ninja -C "$P/build/sms_gx" -j"$JOBS"   # rebuilds what changed
# the GBA core: mGBA (ext/mgba) and its wrapper (ext/gba_link), for host/gba.c
[ -f "$P/build/gba_link/build.ninja" ] || cmake -G Ninja -S "$P/ext/gba_link" -B "$P/build/gba_link" -DCMAKE_BUILD_TYPE=Release "$@"
ninja -C "$P/build/gba_link" -j"$JOBS" colo_gba mgba
$PY -I "$P/tools/link.py"
