#!/bin/bash
# On a Mac: build the libraries the iPhone app links into build/ios-deps (SDL2, the renderer, the GBA core).
# A part that fails does not stop the others, so one run shows every error.
set -uo pipefail
P=$(cd "$(dirname "$0")/.." && pwd)
D=${COLO_DEPS:-$P/build/ios-deps}
W=$D-work
SDL_TAG=release-2.32.10
SDL_COMMIT=5d249570393f7a37e037abf22cd6012a4cc56a71
IOS=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0)
[ -z "${COLO_SIM:-}" ] || IOS+=(-DCMAKE_OSX_SYSROOT=iphonesimulator)
[ -z "${COLO_DEPS_HERE:-}" ] || IOS=(-G Ninja -DCMAKE_BUILD_TYPE=Release)   # (to try this script: for the computer it runs on)
mkdir -p "$D/include" "$W"
# (a Mac's disk, like Windows', ignores case: no two folders in $W may differ only by that)

if [ ! -d "$W/sdl-source" ]; then
    git clone -q --depth 1 --branch "$SDL_TAG" https://github.com/libsdl-org/SDL.git "$W/sdl-source" || exit 1
    [ "$(git -C "$W/sdl-source" rev-parse HEAD)" = "$SDL_COMMIT" ] || { echo "SDL's $SDL_TAG is not the commit expected" >&2; rm -rf "$W/sdl-source"; exit 1; }
fi
rm -rf "$D/include/SDL2"
cp -R "$W/sdl-source/include" "$D/include/SDL2"   # what the rest needs to compile, even if SDL does not

sdl() {
    cmake -S "$W/sdl-source" -B "$W/sdl-build" "${IOS[@]}" -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DCMAKE_INSTALL_PREFIX="$W/sdl-out" &&
    cmake --build "$W/sdl-build" -- -k 0 &&
    cmake --install "$W/sdl-build" >/dev/null &&
    cp -R "$W/sdl-out/include/SDL2/." "$D/include/SDL2/" &&
    cp "$W/sdl-out/lib/libSDL2.a" "$D/"
}

renderer() {
    cmake -S "$P/ext/sms_gx" -B "$W/sms_gx" "${IOS[@]}" -DSMS_GX_METAL=ON -DSMS_GX_VULKAN=OFF -DSMS_GX_BUILD_TESTS=OFF -DSMS_SDL2_HEADERS="$D/include/SDL2" || return 1
    ls -d "$W"/sms_gx/_vkdeps/spirv-cross-*.d >/dev/null || { echo "the renderer was set up without Metal" >&2; return 1; }
    cmake --build "$W/sms_gx" --target sms_gx -- -k 0 &&
    find "$W/sms_gx" -name '*.a' -exec cp {} "$D/" \;
}

gba() {
    cmake -S "$P/ext/gba_link" -B "$W/gba" "${IOS[@]}" &&
    cmake --build "$W/gba" --target colo_gba -- -k 0 &&
    find "$W/gba" -name '*.a' -exec cp {} "$D/" \;
}

failed=
for part in sdl renderer gba; do
    "$part" || failed="$failed $part"
done
[ -z "$failed" ] || { echo "did not build:$failed" >&2; exit 1; }
for lib in libSDL2.a libsms_gx.a libcolo_gba.a libmgba.a; do
    [ -f "$D/$lib" ] || { echo "$lib is missing" >&2; exit 1; }
    [ -n "${COLO_DEPS_HERE:-}" ] || [ "$(lipo -archs "$D/$lib")" = arm64 ] || { echo "$lib is not for arm64" >&2; exit 1; }
done
ls -l "$D"
