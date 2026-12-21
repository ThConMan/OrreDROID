#!/bin/sh
# macOS: what build.sh needs beyond Homebrew's tools, fetched once into build/deps:
#   SDL2.framework (universal; Homebrew's SDL2 is one architecture only)
#   MoltenVK (libMoltenVK.dylib, universal: Vulkan on Metal for SMS_GX_BACKEND=vulkan)
# and a check for the Homebrew tools: cmake, ninja, llvm (llvm-objcopy, llvm-nm) and lld.
set -e
P=${P:-$(cd "$(dirname "$0")/.." && pwd)}
D=$P/build/deps
SDL_VER=2.32.10
MVK_VER=v1.4.2
mkdir -p "$D"

if [ "${COLO_ARCH:-$(uname -m)}" = x86_64 ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] && ! arch -x86_64 /usr/bin/true 2>/dev/null; then
    echo "Rosetta 2 is needed to run an x86_64 build on Apple silicon: softwareupdate --install-rosetta" >&2
fi
missing=
for t in cmake ninja; do command -v $t >/dev/null || missing="$missing $t"; done
B=$(brew --prefix 2>/dev/null || echo /opt/homebrew)
[ -x "$B/opt/llvm/bin/llvm-objcopy" ] || command -v llvm-objcopy >/dev/null || missing="$missing llvm"
[ -x "$B/bin/ld.lld" ] || command -v ld.lld >/dev/null || missing="$missing lld"
if [ -n "$missing" ]; then
    echo "missing:$missing (brew install$missing)" >&2
    exit 1
fi

if [ ! -f "$D/SDL2.framework/SDL2" ]; then
    echo "downloading SDL2 $SDL_VER (universal framework)"
    curl -fsSLo "$D/SDL2.dmg" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL2-$SDL_VER.dmg"
    M=$(mktemp -d)
    hdiutil attach -nobrowse -readonly -mountpoint "$M" "$D/SDL2.dmg" >/dev/null
    rm -rf "$D/SDL2.framework"
    cp -R "$M/SDL2.framework" "$D/"
    hdiutil detach "$M" >/dev/null
    rm -f "$D/SDL2.dmg"; rmdir "$M" 2>/dev/null || true
fi
if [ ! -f "$D/mvk/MoltenVK/MoltenVK/dynamic/dylib/macOS/libMoltenVK.dylib" ]; then
    echo "downloading MoltenVK $MVK_VER"
    curl -fsSLo "$D/MoltenVK-macos.tar" "https://github.com/KhronosGroup/MoltenVK/releases/download/$MVK_VER/MoltenVK-macos.tar"
    rm -rf "$D/mvk"; mkdir -p "$D/mvk"
    tar xf "$D/MoltenVK-macos.tar" -C "$D/mvk"
    rm -f "$D/MoltenVK-macos.tar"
fi
