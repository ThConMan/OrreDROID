#!/bin/sh
# Run the port with the HD settings by default: Metal on Apple silicon and Vulkan elsewhere, 4x internal resolution, 60 fps,
# widescreen as wide as the window, 16x anisotropic filtering, texture packs from mods/textures/ (with room for them in
# video memory) and HD text (the fonts drawn from Inter; mods/hdtext.bin for the rest). Each can be changed by setting it first, e.g.
#   COLO_WIDESCREEN=4:3 ./run.sh       SMS_GX_SCALE=2 ./run.sh       SMS_TEXTURE_PACKS=0 ./run.sh
#   COLO_HD_TEXT=upscaled ./run.sh     (upscaled fonts instead of the ones drawn from Inter; see README)
#   ./run.sh [path/to/GC6E01.iso]   (default: rom/GC6E01.iso)
P=$(cd "$(dirname "$0")" && pwd)
cd "$P"
case "$(uname -sm)" in "Darwin arm64") default_backend=metal ;; *) default_backend=vulkan ;; esac
export SMS_GX_BACKEND=${SMS_GX_BACKEND:-$default_backend}
export SMS_GX_SCALE=${SMS_GX_SCALE:-4}            # internal resolution multiple
export COLO_FPS=${COLO_FPS:-60}
export COLO_WIDESCREEN=${COLO_WIDESCREEN:-auto}   # as wide as the window; 16:9 fixed, 4:3 for the original shape
export SMS_ANISO=${SMS_ANISO:-16}                 # anisotropic filtering: sharp floors at an angle
export SMS_TEXTURE_PACK_MB=${SMS_TEXTURE_PACK_MB:-3000}   # video memory kept for HD textures
export SMS_GX_SHADER_CACHE=${SMS_GX_SHADER_CACHE:-$HOME/.cache/colo-port/gx-programs.bin}
mkdir -p "$HOME/.cache/colo-port"
exec ./build/colosseum "$@"
