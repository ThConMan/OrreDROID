#!/usr/bin/env python3
"""Upscale a texture dump (SMS_TEXTURE_DUMP) into a Dolphin-format texture pack.

    python3 upscale_dump.py DUMP_DIR PACK_DIR [--scale 4|8] [--only NAMES.txt]

Uses the Super Mario Sunshine HD texture extras pipeline (~/sms-hd-texture-extras,
tools/make_textures.py): Real-ESRGAN realesrgan-x4plus-anime, colour and transparency
upscaled separately (transparent pixels bled from their neighbours first), textures
wrapped around their edges so tiling ones stay seamless, at most 2048 pixels a side
(--max-side to change).
--scale 8 runs the model twice (16x) and scales down with Lanczos, as the extras do
for menus; with --fast8 the second step is the light realesr-animevideov3 model at
2x instead (8x directly, nothing made to be thrown away: several times faster on
large textures). Every image keeps its dump name, so PACK_DIR works as a pack as is.
"""
import argparse
import math
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

EXTRAS = os.path.expanduser("~/sms-hd-texture-extras/tools")
sys.path.insert(0, EXTRAS)
import make_textures as mt  # noqa: E402

MAX_SIDE = 2048


def run_model(exe, models, src, dst, model, scale):
    os.makedirs(dst, exist_ok=True)
    r = subprocess.run([exe, "-i", src, "-o", dst, "-n", model, "-s", str(scale), "-m", models, "-f", "png"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors='backslashreplace')
    missing = set(os.listdir(src)) - set(os.listdir(dst))
    if r.returncode != 0 or missing:
        sys.exit("realesrgan-ncnn-vulkan failed (%d files not written):\n%s" % (len(missing), r.stderr[-2000:]))


def scale_for(want, w, h, max_side=MAX_SIDE):
    return max(1, min(want, 2 ** int(math.log2(max_side / max(w, h)))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dump")
    ap.add_argument("pack")
    ap.add_argument("--scale", type=int, choices=(4, 8), default=4)
    ap.add_argument("--fast8", action="store_true", help="8x as 4x then realesr-animevideov3 at 2x")
    ap.add_argument("--max-side", type=int, default=MAX_SIDE, help="largest side of a result (default 2048)")
    ap.add_argument("--only", help="a file of texture names (one per line) to upscale; default all")
    ap.add_argument("--realesrgan", default=os.path.join(EXTRAS, "realesrgan", "realesrgan-ncnn-vulkan"))
    args = ap.parse_args()
    models = os.path.join(os.path.dirname(args.realesrgan), "models")
    only = None
    if args.only:
        only = {l.strip() for l in open(args.only) if l.strip()}

    jobs = {}
    for f in sorted(os.listdir(args.dump)):
        if not (f.startswith("tex1_") and f.endswith(".png")):
            continue
        name = f[:-4]
        if only is not None and name not in only:
            continue
        orig = Image.open(os.path.join(args.dump, f)).convert("RGBA")
        w, h = orig.size
        jobs[name] = dict(name=name, orig=orig, scale=scale_for(args.scale, w, h, args.max_side),
                          opaque=orig.getchannel("A").getextrema()[0] == 255)
    if not jobs:
        sys.exit("no tex1_*.png in " + args.dump)

    with tempfile.TemporaryDirectory(prefix="colo-upscale-") as tmp:
        p0, p1, p2 = (os.path.join(tmp, n) for n in ("in", "x4", "x16"))
        os.makedirs(p0)
        for j in jobs.values():
            img, j["pad"] = mt.padded(j["orig"], "model")
            mt.bleed(img).save(os.path.join(p0, j["name"] + ".png"))
            if not j["opaque"]:
                a = img.getchannel("A")
                Image.merge("RGB", (a, a, a)).save(os.path.join(p0, j["name"] + ".alpha.png"))
        mt.upscale_dir(args.realesrgan, models, p0, p1)
        second = [f for j in jobs.values() if j["scale"] > 4
                  for f in (j["name"] + ".png", j["name"] + ".alpha.png") if os.path.exists(os.path.join(p1, f))]
        if second:
            p1b = os.path.join(tmp, "x4-again")
            os.makedirs(p1b)
            for f in second:
                shutil.copy(os.path.join(p1, f), p1b)
            if args.fast8:
                run_model(args.realesrgan, models, p1b, p2, "realesr-animevideov3", 2)
            else:
                mt.upscale_dir(args.realesrgan, models, p1b, p2)

        os.makedirs(args.pack, exist_ok=True)
        for j in jobs.values():
            f = (8 if args.fast8 else 16) if j["scale"] > 4 else 4
            src = p2 if j["scale"] > 4 else p1
            big = Image.open(os.path.join(src, j["name"] + ".png")).convert("RGBA")
            big.putalpha(255 if j["opaque"] else Image.open(os.path.join(src, j["name"] + ".alpha.png")).getchannel("R"))
            w, h = j["orig"].size
            p = j["pad"] * f
            hd = big.crop((p, p, p + w * f, p + h * f)).resize((w * j["scale"], h * j["scale"]), Image.LANCZOS)
            if not j["opaque"]:
                hd = mt.keep_hidden(hd, j["orig"])
            hd.save(os.path.join(args.pack, j["name"] + ".png"))
    print("%d textures -> %s" % (len(jobs), args.pack))


if __name__ == "__main__":
    main()
