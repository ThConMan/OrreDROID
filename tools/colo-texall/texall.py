#!/usr/bin/env python3
"""Upscale every texture on a Pokemon Colosseum or XD disc into a texture pack for the PC port.

    texall.py extract ISO WORK          originals of every disc texture (WORK/orig/*.png) and
                                        WORK/manifest.tsv (key, kind, pack names, wrap)
    texall.py pbr FILES MODELS WORK     the same for Battle Revolution models (tools/pbr2pkx): the
                                        textures of each MODELS/N/*.pkx, with PBR's own image of
                                        each from FILES (the disc's files, make_models.py keeps
                                        them) as its original (see pbr_sources())
    texall.py pbr-sprites MODELS PACK   upscale Battle Revolution's 2D battle portraits (face.png,
                                        face-shiny.png) and body sprites (body.png, body-shiny.png)
                                        into PACK/, under the texture names Colosseum (RGBA8) and XD
                                        (round RGB5A3) look up for the launcher's packs.bin
    texall.py 3ds TOOLS ROM MODELS WORK the same for Nintendo 3DS models (the launcher's
                                        scripts/3ds2pkx, TOOLS): the textures of each
                                        MODELS/N/*.pkx and MODELS/N/forms/NAME/*.pkx (a
                                        Pokemon's other forms), with the image from the player's
                                        decrypted Ultra Sun / Ultra Moon ROM as its original
                                        (see usum_sources())
    texall.py upscale WORK PACK [--redo KIND|KEY[,KEY...]|@FILE] [--max-side N] [--max-drift D] [--smooth-intensity]
                     [--keep-colour]
                                        4x Real-ESRGAN, as the Super Mario Sunshine HD texture
                                        extras do it, into PACK/; --redo world (a kind: ui,
                                        model, world) or --redo KEY,... makes those again
                                        (@FILE: the kinds or keys in FILE, one a line)
    texall.py edges WORK PACK           clamp_edges() on a finished pack's images in place (a pack
                                        upscaled before it), without the upscaler: only the images
                                        it changes are written, their keys in PACK/../edges-changed.txt

The manifest's second column is the kind: "world" for an image only a room's own map model uses
(ground, walls, floors and the signs on them), "model" for other 3D textures (people, Pokemon,
props) and "ui". World textures are upscaled with realesr-animevideov3 (WORLD_MODEL), which
keeps the grain of grass, dirt, rock and metal that realesrgan-x4plus-anime (MODEL, for the
rest) wipes flat, their empty atlas space and gutters are filled before upscaling
(world_masks()), and the finest grain the model still loses is added back (restore_grain()).

The manifest's fourth column is how the game samples each texture on each axis (s, t), read
from the HSD texture objects that use it: C clamp, R repeat, M mirror, * mixed, ? unknown. A
model texture is padded for the upscaler the same way (padded()), so the edge pixels come out
of the model as the game will stretch or tile them.

Past a clamped edge the game stretches the edge texels across the model, so near such an edge a model
texture's HD pixels are kept within the colours of the original texels around them (clamp_edges()): the
model's halos and lifted highlights there drew lines and caps on models (Wooper's forehead, Lapras's horn).

A few disc images are repaired before upscaling (SOURCE_FIXES): flaws a pixel wide that
nobody sees at 1x, but that the model draws out into clear shapes at 4x.

A few are upscaled another way (METHODS), where the model takes detail for noise or noise
for detail:
  smooth  Lanczos 4x, no model: soft glows, smoke and sparkle sprites, where the model draws
          hard rings, holes and even faces into what is a blur
  pre2x   bicubic 2x first, then the model, then down to 4x: icons a few pixels big (the
          battle HUD's D-pad arrows and party balls), which the model sees as noise at 1x;
          KEEP_MODEL names sprites of such a texture that keep the plain model (the HUD
          timers, whose blue stripes pre2x turns beige)
An I4 or I8 texture (intensity()) is one value the hardware reads as colour and alpha alike, so
it is upscaled once, its clear texels left black (no bleed), and its HD image has that value in
all four channels.
LEAVE_OUT names textures the pack has no image for, where the game's own reads right and no
upscale does (window atlases whose texel-wide rows and columns the game stretches).
FULL_SCALE lets a texture be 4x past MAX_SIDE (a menu sheet with icons a few pixels big), and
POST_FIXES edit a finished image: the choose-Pokemon sheet's 26-pixel D-pads, too small for
any upscale, are the battle HUD's (the same design, 36 pixels) scaled down.

An original may be bigger than its texture (WORK/orig/KEY.png larger than KEY's size): the pack's image
is still SCALE times the texture, made from the bigger original, and an original that big already is
only resized (no model).

The upscale is a pipeline: while the GPU works on one batch, the processor prepares the next
(edge bleed, wrapping or a clear border) and finishes the one before (crop, transparency,
saving every pack name of the image), so neither waits for the other. Resumable: images whose
pack files exist are skipped. COLO_TEX_TILE=128 (default 256) needs less video memory, for when
the game or something else holds part of it.
"""
import math
import os
import shutil
import subprocess
import sys
import threading
import time
from multiprocessing import Pool

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageMath, ImageStat

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.expanduser("~/sms-hd-texture-extras/tools"))
import colodisc as cd  # noqa: E402
import make_textures as mt  # noqa: E402

EXE = os.path.expanduser("~/sms-hd-texture-extras/tools/realesrgan/realesrgan-ncnn-vulkan")
MODELS = os.path.join(os.path.dirname(EXE), "models")
SCALE, MAX_SIDE, BATCH, MIN_SIDE = 4, 2048, 600, 8
MAX_DRIFT = None   # upscale --max-drift: see strays()
SMOOTH_INTENSITY = False   # upscale --smooth-intensity: see method_of()
KEEP_COLOUR = False   # upscale --keep-colour: see keep_colour()
# The model for ui and model textures (people, Pokemon, props, menus), and the one for world
# textures (a room's map model), whose grass, dirt, rock and metal the anime model wipes flat
MODEL, WORLD_MODEL = "realesrgan-x4plus-anime", "realesr-animevideov3"


# ------------------------------------------------------------------ extract
def wrap_code(wraps):
    """The manifest's wrap column: a letter for each axis (s, then t) from the (wrap_s, wrap_t)
    of every texture object using the image. C clamp, R repeat, M mirror; * when uses differ,
    ? when no texture object names it (a texture animation's frames, every ui texture)."""
    def axis(i):
        modes = {w[i] for w in wraps}
        return "?" if not modes else "*" if len(modes) > 1 else "CRM"[modes.pop()]
    return axis(0) + axis(1)


def padded(img, kind, wrap="??", known=False):
    """mt.padded, except that a model texture's border on each axis follows how the game samples
    it: its edge pixels repeated where it clamps, a mirror image where it mirrors, and its far
    side (tiled, as mt.padded does everywhere) where it repeats or is not known. Tiling a clamped
    texture put its far edge into the upscaled edge pixels, which clamping stretches across
    whatever lies past the edge: Pikachu's ears, black at the top, drew black at their base.
    known: the wrap is SAMPLED's, for a ui texture too (else a ui texture gets a clear border)."""
    if (kind == "ui" and not known) or not set(wrap) & set("CM"):
        return mt.padded(img, kind)
    w, h = img.size
    pad = min(16, w, h)

    def border(im, axis, mode):
        """im with pad pixels added on both sides along axis (0: left and right, 1: top and bottom)."""
        iw, ih = im.size
        n = iw if axis == 0 else ih
        box = (lambda a, b: (a, 0, b, ih)) if axis == 0 else (lambda a, b: (0, a, iw, b))
        flip = Image.FLIP_LEFT_RIGHT if axis == 0 else Image.FLIP_TOP_BOTTOM
        size = (pad, ih) if axis == 0 else (iw, pad)
        if mode == "C":
            lo, hi = im.crop(box(0, 1)).resize(size, Image.NEAREST), im.crop(box(n - 1, n)).resize(size, Image.NEAREST)
        elif mode == "M":
            lo, hi = im.crop(box(0, pad)).transpose(flip), im.crop(box(n - pad, n)).transpose(flip)
        else:
            lo, hi = im.crop(box(n - pad, n)), im.crop(box(0, pad))
        out = Image.new("RGBA", (iw + 2 * pad, ih) if axis == 0 else (iw, ih + 2 * pad))
        out.paste(lo, (0, 0))
        out.paste(im, (pad, 0) if axis == 0 else (0, pad))
        out.paste(hi, (iw + pad, 0) if axis == 0 else (0, ih + pad))
        return out

    return border(border(img, 0, wrap[0]), 1, wrap[1]), pad


def _extract_archive(args):
    iso, work, arc, a, b = args
    with open(iso, "rb") as f:
        f.seek(a)
        d = f.read(b)
    rows = {}
    for en, typ, data in cd.fsys_entries(d):
        for fmt, w, h, mip, img, pal, tf, kind, wraps in cd.textures_with_wrap(typ, data):
            key = cd.name(fmt, w, h, img, pal, False)
            names = {key, cd.name(fmt, w, h, img, pal, True)} if mip else {key}
            r = rows.setdefault(key, [kind, set(), set()])
            if r[0] == "world":  # world only when nothing else uses the image
                r[0] = kind
            r[1] |= names
            r[2] |= wraps
            out = os.path.join(work, "orig", key + ".png")
            if not os.path.exists(out):
                im = cd.decode(fmt, w, h, img, pal, tf)
                if im is not None:
                    tmp = out + ".%d.tmp" % os.getpid()
                    im.save(tmp, format="PNG", compress_level=1)
                    os.replace(tmp, out)
    return rows


def extract(iso, work):
    os.makedirs(os.path.join(work, "orig"), exist_ok=True)
    items = sorted(((iso, work, k, a, b) for k, (a, b) in cd.disc_files(iso).items() if k.endswith(".fsys")),
                   key=lambda t: -t[4])
    allrows = {}
    with Pool(os.cpu_count()) as p:
        for rows in p.imap_unordered(_extract_archive, items, chunksize=2):
            for k, (kind, names, wraps) in rows.items():
                r = allrows.setdefault(k, [kind, set(), set()])
                if r[0] == "world":
                    r[0] = kind
                r[1] |= names
                r[2] |= wraps
    with open(os.path.join(work, "manifest.tsv"), "w") as o:
        for k in sorted(allrows):
            if os.path.exists(os.path.join(work, "orig", k + ".png")):
                kind, names, wraps = allrows[k]
                o.write("%s\t%s\t%s\t%s\n" % (k, kind, ",".join(sorted(names)), wrap_code(wraps)))
    print("%d unique textures" % len(allrows))


# ------------------------------------------------------------------ Battle Revolution models
PBR_LOOSE = 16   # the most a converted texture's mean difference from its PBR image may be, out of 255 (RGB5A3's
                 # four bits of colour and three of alpha are the loosest)


def _pbr_images(files, number):
    """PBR's own images for a Pokemon, as the disc has them (each model of its pkx_NNN.fsys: normal, shiny,
    any form's): [(full-size RGBA image, a copy as pbr2pkx may write it)]. pbr2pkx keeps a model's textures at
    their own size unless they're over its budget, then halves the biggest (convert.texture_plan), so each
    image comes at every size halving gives; and a shiny model's textures are the normal ones with its
    materials' colour swaps made their own (convert.image_of), so each comes with each swap too, its full
    size swapped alike."""
    import fsys as pbr_fsys
    import sdr
    path = os.path.join(files, "pkx_%03d.fsys" % number)
    if not os.path.exists(path):
        return []
    out = []
    for e in pbr_fsys.entries(open(path, "rb").read()):
        if e.id >> 8 & 0xFF != 4:   # models only (Spinda's spot textures come first)
            continue
        data = e.data()
        r = sdr.Reader(data)
        try:
            swaps = {m["swap"] for m in sdr.read_sdr(data)["materials"] if m.get("swap") not in (None, (0, 1, 2, 3))}
        except Exception:
            swaps = set()
        at, count = r.u32(0x0C), r.u16(0x1A)
        for i in range(count):
            t = sdr.read_texture(r, r.u32(at + i * 4))
            if t["gx_format"] is None:
                continue
            im = cd.decode(t["gx_format"], t["width"], t["height"], t["data"], t["palette"] or b"",
                           t["palette_format"] or 0)
            if im is None:
                continue
            im = im.convert("RGBA")
            for swap in [None] + sorted(swaps):
                full = im if swap is None else Image.merge("RGBA", [im.split()[c] for c in swap])
                small = full
                out.append((full, small))
                while min(small.size) >= 8:   # textures.shrink: halved, each pixel a 2x2 block's mean
                    small = small.reduce(2) if small.width % 2 == 0 and small.height % 2 == 0 else \
                        small.resize((small.width // 2, small.height // 2), Image.BOX)
                    out.append((full, small))
    return out


def _pbr_peak(img):
    """An image's brightest grey, near enough: the 99th percentile of its grey where it shows (everywhere, for an
    image that shows nowhere so much)."""
    grey = img.convert("L")
    mask = img.getchannel("A").point(lambda v: 255 if v >= 128 else 0)
    hist = grey.histogram(mask if mask.getbbox() else None)
    total, run = sum(hist), 0
    for v in range(255, -1, -1):
        run += hist[v]
        if run >= total / 100:
            return v
    return 0


def _pbr_difference(a, b):
    """The mean difference of two images' colour where both are seen (half opaque or more), out of 255; for an
    image seen nowhere so much (a faint wing, Unown's I8), of colour and alpha everywhere."""
    from PIL import ImageStat
    seen = ImageChops.multiply(a.getchannel("A").point(lambda v: 255 if v >= 128 else 0),
                               b.getchannel("A").point(lambda v: 255 if v >= 128 else 0))
    if not seen.getbbox():
        return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 4
    d = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
    return sum(ImageStat.Stat(d, seen).mean) / 3


def _pbr_extract(args):
    files, models, work, number = args
    folder = os.path.join(models, str(number))
    sources = _pbr_images(files, number)
    sizes = {small.size for _, small in sources}
    rows, unmatched = {}, []
    for f in sorted(os.listdir(folder)):
        if not f.endswith(".pkx"):
            continue
        for fmt, w, h, mip, img, pal, tf, kind, wraps in cd.textures_with_wrap(15, open(os.path.join(folder, f), "rb").read()):
            # hsd_textures finds images by their look, and keyframe data can pass for one (1x328, 4x976, 3x556): a
            # texture pbr2pkx wrote is one of PBR's images at some size halving gives, and a texture object names it
            if not wraps or (w, h) not in sizes:
                continue
            key = cd.name(fmt, w, h, img, pal, False)
            names = {key, cd.name(fmt, w, h, img, pal, True)} if mip else {key}
            r = rows.setdefault(key, [kind, set(), set()])
            r[1] |= names
            r[2] |= wraps
            out = os.path.join(work, "orig", key + ".png")
            if os.path.exists(out):
                continue
            game = cd.decode(fmt, w, h, img, pal, tf)
            if game is None:
                continue
            best, least = None, PBR_LOOSE
            for full, small in sources:
                # a glint pbr2pkx scales down (convert.material_of: added times its factor) is close to the PBR
                # image for being dark, and the HD image made from that added it at full strength: Groudon pink
                if small.size == game.size and abs(_pbr_peak(small) - _pbr_peak(game)) <= 8 + _pbr_peak(small) // 8:
                    d = _pbr_difference(small, game)
                    if d < least or (d == least and best is not None and full.size > best.size):
                        best, least = full, d
            if best is None:
                unmatched.append("%d %s %s" % (number, f, key))
            tmp = out + ".%d.tmp" % os.getpid()
            (best or game).save(tmp, format="PNG", compress_level=1)
            os.replace(tmp, out)
    return rows, unmatched


def pbr_sources(files, models, work):
    """extract() for Battle Revolution models: every texture of each Pokemon's converted models
    (MODELS/N/*.pkx: the launcher's folder, or make_pack.py --by-number's), named as the game names it.
    Its original is PBR's own image (FILES/pkx_NNN.fsys), full size: pbr2pkx halves a model's biggest
    textures where they're over its budget, and its CMPR is lossy. A converted texture is PBR's image
    whose copy at its size differs from it least (under PBR_LOOSE: _pbr_images);
    a texture with none (none that close) keeps itself as its original, and is listed in
    WORK/unmatched.txt. Every one is a "model" texture."""
    sys.path.insert(0, os.path.join(HERE, "..", "pbr2pkx"))
    os.makedirs(os.path.join(work, "orig"), exist_ok=True)
    numbers = sorted(int(n) for n in os.listdir(models) if n.isdigit())
    allrows, unmatched = {}, []
    with Pool(os.cpu_count()) as p:
        for rows, missed in p.imap_unordered(_pbr_extract, [(files, models, work, n) for n in numbers]):
            unmatched += missed
            for k, (kind, names, wraps) in rows.items():
                r = allrows.setdefault(k, [kind, set(), set()])
                r[1] |= names
                r[2] |= wraps
    with open(os.path.join(work, "manifest.tsv"), "w") as o:
        for k in sorted(allrows):
            if os.path.exists(os.path.join(work, "orig", k + ".png")):
                kind, names, wraps = allrows[k]
                o.write("%s\t%s\t%s\t%s\n" % (k, kind, ",".join(sorted(names)), wrap_code(wraps)))
    with open(os.path.join(work, "unmatched.txt"), "w") as o:
        o.write("".join(line + "\n" for line in sorted(unmatched)))
    print("%d unique textures from %d Pokemon, %d without a PBR image" % (len(allrows), len(numbers), len(unmatched)))


PBR_FACE_CROP, PBR_FACE_RADIUS = 40.0 / 48.0, 21.0 / 48.0   # pokemon-packs.js battleRevolutionFace
XD_FACE_SIDE, XD_FACE_ROUND = 42, 45                         # host/xd/packs.c xd_sprite


def _js_round(x):
    return math.floor(x + 0.5)


def _pbr_resize(im, width, height):
    """Exact match to pokemon-packs.js resize() so texture hashes match packs.bin bit-for-bit."""
    im = im.convert("RGBA")
    iw, ih = im.size
    if iw == width and ih == height:
        return im
    src, out = im.tobytes(), bytearray(width * height * 4)
    for y in range(height):
        y0, y1 = math.floor(y * ih / height), max(math.floor(y * ih / height) + 1, math.floor((y + 1) * ih / height))
        for x in range(width):
            x0, x1 = math.floor(x * iw / width), max(math.floor(x * iw / width) + 1, math.floor((x + 1) * iw / width))
            s0 = s1 = s2 = s3 = weight = 0
            for sy in range(y0, y1):
                for sx in range(x0, x1):
                    o = (sy * iw + sx) * 4
                    a = src[o + 3]
                    s0 += src[o] * a; s1 += src[o + 1] * a; s2 += src[o + 2] * a; s3 += a; weight += 1
            o = (y * width + x) * 4
            if s3:
                out[o], out[o + 1], out[o + 2] = _js_round(s0 / s3), _js_round(s1 / s3), _js_round(s2 / s3)
            out[o + 3] = _js_round(s3 / weight)
    return Image.frombytes("RGBA", (width, height), bytes(out))


def _pbr_face_crop(im, out_w=42, out_h=42):
    """Exact match to pokemon-packs.js battleRevolutionFace() at 1x (42x42) or 4x (168x168)."""
    im = im.convert("RGBA")
    w, size = im.size
    if w < size:
        return _pbr_resize(im, out_w, out_h)
    src, out = im.tobytes(), bytearray(out_w * out_h * 4)
    middle, radius, scale = size / 2.0 - 0.5, PBR_FACE_RADIUS * size, PBR_FACE_CROP * size / out_w
    for y in range(out_h):
        for x in range(out_w):
            sx, sy = middle + (x + 0.5 - out_w / 2.0) * scale, middle + (y + 0.5 - out_h / 2.0) * scale
            dist = math.hypot(sx - middle, sy - middle)
            if dist > radius:
                sx = middle + (sx - middle) * radius / dist
                sy = middle + (sy - middle) * radius / dist
            x0, y0 = math.floor(sx), math.floor(sy)
            fx, fy = sx - x0, sy - y0
            cx0, cx1 = min(size - 1, max(0, x0)), min(size - 1, max(0, x0 + 1))
            cy0, cy1 = min(size - 1, max(0, y0)), min(size - 1, max(0, y0 + 1))
            o00, o10, o01, o11 = (cy0 * w + cx0) * 4, (cy0 * w + cx1) * 4, (cy1 * w + cx0) * 4, (cy1 * w + cx1) * 4
            w00, w10, w01, w11 = (1.0 - fx) * (1.0 - fy), fx * (1.0 - fy), (1.0 - fx) * fy, fx * fy
            o = (y * out_w + x) * 4
            for c in range(3):
                out[o + c] = _js_round(src[o00 + c] * w00 + src[o10 + c] * w10 + src[o01 + c] * w01 + src[o11 + c] * w11)
            out[o + 3] = 255
    return Image.frombytes("RGBA", (out_w, out_h), bytes(out))


def _encode_rgba8(im):
    w, h = im.size
    rgba = im.convert("RGBA").tobytes()
    out, at = bytearray(((w + 3) // 4) * ((h + 3) // 4) * 64), 0
    for ty in range(0, h, 4):
        for tx in range(0, w, 4):
            for i in range(16):
                x, y = tx + (i & 3), ty + (i >> 2)
                if x < w and y < h:
                    o = (y * w + x) * 4
                    out[at + i * 2], out[at + i * 2 + 1] = rgba[o + 3], rgba[o]
                    out[at + 32 + i * 2], out[at + 32 + i * 2 + 1] = rgba[o + 1], rgba[o + 2]
            at += 64
    return bytes(out)


def _xd_face_rgb5a3(rgba8, w=42, h=84):
    """Exact match to host/xd/packs.c xd_sprite(..., round=1)."""
    tw, th = (w + 3) // 4, (h + 3) // 4
    out = bytearray(tw * th * 32)
    for t in range(tw * th):
        in_o, out_o, tx, ty = t * 64, t * 32, t % tw, t // tw
        for i in range(16):
            a, r, g, b = rgba8[in_o + i * 2], rgba8[in_o + i * 2 + 1], rgba8[in_o + 32 + i * 2], rgba8[in_o + 32 + i * 2 + 1]
            v = (0x8000 | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)) if a >= 0xE0 else \
                (((a >> 5) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4))
            dx = (tx * 8 + (i & 3) * 2) - (XD_FACE_SIDE - 1)
            dy = ((ty * 4 + (i >> 2)) % XD_FACE_SIDE) * 2 - (XD_FACE_SIDE - 1)
            if dx * dx + dy * dy > XD_FACE_ROUND * XD_FACE_ROUND:
                v = 0
            out[out_o + i * 2], out[out_o + i * 2 + 1] = (v >> 8) & 0xFF, v & 0xFF
    return bytes(out)


def _xd_round_mask(im):
    """Smooth circular alpha matching host/xd/packs.c xd_sprite (radius 22.5 * scale)."""
    im = im.convert("RGBA")
    w, h = im.size
    px, cx, cy = bytearray(im.tobytes()), w / 2.0, h / 2.0
    rad = (XD_FACE_ROUND / 2.0) * (w / XD_FACE_SIDE)
    for y in range(h):
        dy = (y + 0.5) - cy
        for x in range(w):
            d = math.hypot((x + 0.5) - cx, dy)
            px[(y * w + x) * 4 + 3] = 0 if d > rad + 0.5 else 255 if d < rad - 0.5 else int(round((rad + 0.5 - d) * 255))
    return Image.frombytes("RGBA", (w, h), bytes(px))


def pbr_sprites(models, pack):
    """Upscale Battle Revolution's 2D battle portraits (face.png / face-shiny.png) and body sprites
    (body.png / body-shiny.png) directly into PACK/. Portraits are upscaled from PBR's native 48x48 icon
    first so the grey ring stays sharp and doesn't bleed inward, then cropped with battleRevolutionFace's
    exact geometry to 168x168 (168x336 stacked) for both Colosseum (RGBA8) and XD (round RGB5A3)."""
    import tempfile
    os.makedirs(pack, exist_ok=True)
    numbers = sorted(int(n) for n in os.listdir(models) if n.isdigit() and os.path.exists(os.path.join(models, n, "face.png")))
    tmp = tempfile.mkdtemp(prefix="texall-pbr-sprites-")
    try:
        face_in, face_out, body_in, body_out = (os.path.join(tmp, d) for d in ("fi", "fo", "bi", "bo"))
        for d in (face_in, face_out, body_in, body_out):
            os.makedirs(d)
        meta = {}
        for n in numbers:
            folder = os.path.join(models, str(n))
            f_im = Image.open(os.path.join(folder, "face.png")).convert("RGBA")
            fs_path = os.path.join(folder, "face-shiny.png")
            fs_im = Image.open(fs_path).convert("RGBA") if os.path.exists(fs_path) else f_im
            f42, fs42 = _pbr_face_crop(f_im, 42, 42), _pbr_face_crop(fs_im, 42, 42)
            stacked = Image.new("RGBA", (42, 84))
            stacked.paste(f42, (0, 0)); stacked.paste(fs42, (0, 42))
            f_rgba8 = _encode_rgba8(stacked)
            entry = {"colo_face": cd.name(6, 42, 84, f_rgba8), "xd_face": cd.name(5, 42, 84, _xd_face_rgb5a3(f_rgba8)), "bodies": {}}
            for tag, im in (("n", f_im), ("s", fs_im)):
                mt.bleed(im.crop((0, 0, im.height, im.height))).save(os.path.join(face_in, "%d_%s.png" % (n, tag)), compress_level=1)
            for tag, fname in (("n", "body.png"), ("s", "body-shiny.png")):
                p = os.path.join(folder, fname)
                if not os.path.exists(p):
                    continue
                b_im = Image.open(p).convert("RGBA")
                b64 = _pbr_resize(b_im, 64, 64)
                padded_im, pad = mt.padded(b_im, "ui")
                mt.bleed(padded_im).save(os.path.join(body_in, "%d_%s.png" % (n, tag)), compress_level=1)
                a = padded_im.getchannel("A")
                Image.merge("RGB", (a, a, a)).save(os.path.join(body_in, "%d_%s.alpha.png" % (n, tag)), compress_level=1)
                entry["bodies"][tag] = (cd.name(6, 64, 64, _encode_rgba8(b64)), pad, b_im.size, b64)
            meta[n] = entry
        for src, dst in ((face_in, face_out), (body_in, body_out)):
            if not os.listdir(src):
                continue
            r = subprocess.run([EXE, "-i", src, "-o", dst, "-n", MODEL, "-s", "4", "-m", MODELS, "-f", "png",
                                "-j", "2:1:2", "-t", os.environ.get("COLO_TEX_TILE", "256")],
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="backslashreplace")
            if r.returncode != 0:
                sys.exit("realesrgan failed:\n%s" % r.stderr[-2000:])
        written = 0
        for n in numbers:
            entry = meta[n]
            fn = _pbr_face_crop(Image.open(os.path.join(face_out, "%d_n.png" % n)), 168, 168)
            fs = _pbr_face_crop(Image.open(os.path.join(face_out, "%d_s.png" % n)), 168, 168)
            colo = Image.new("RGB", (168, 336))
            colo.paste(fn.convert("RGB"), (0, 0)); colo.paste(fs.convert("RGB"), (0, 168))
            colo.save(os.path.join(pack, entry["colo_face"] + ".png"), compress_level=9)
            xd = Image.new("RGBA", (168, 336), (0, 0, 0, 0))
            xd.paste(_xd_round_mask(fn), (0, 0)); xd.paste(_xd_round_mask(fs), (0, 168))
            xd.save(os.path.join(pack, entry["xd_face"] + ".png"), compress_level=9)
            written += 2
            for tag, (name, pad, (bw, bh), orig64) in entry["bodies"].items():
                p = pad * 4
                rgb = Image.open(os.path.join(body_out, "%d_%s.png" % (n, tag))).convert("RGB").crop((p, p, p + bw * 4, p + bh * 4))
                a = Image.open(os.path.join(body_out, "%d_%s.alpha.png" % (n, tag))).getchannel("R").crop((p, p, p + bw * 4, p + bh * 4))
                hd = Image.merge("RGBA", (*rgb.resize((256, 256), Image.LANCZOS).split(), a.resize((256, 256), Image.LANCZOS)))
                hd = mt.keep_hidden(hd, orig64)
                hd.save(os.path.join(pack, name + ".png"), compress_level=9)
                written += 1
        print("wrote %d PBR sprite textures from %d Pokemon" % (written, len(numbers)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


# ------------------------------------------------------------------ Nintendo 3DS models
USUM = {}   # each worker's open ROM (_usum_open)


def _usum_open(tools, rom):
    sys.path.insert(0, tools)
    import rom3ds
    USUM["rom"] = rom3ds.Rom3DS(rom)


def _usum_images(number):
    """The 3DS images for a Pokemon's models (the normal and shiny textures of its base model and of each other
    model the ROM has of it: rom3ds.variations), as 3ds2pkx may write them: [(full-size RGBA image, a copy at a
    size 3ds2pkx may give it)]. 3ds2pkx halves a texture until it's no bigger than its max_texture
    (convert._make_ir_image, textures.shrink: each pixel a 2x2 block's rounded mean), so each image comes at every
    size halving gives. It also makes two white images of a texture: one with the texture's alpha (the mask an
    iris is seen through: convert._material_of) and one with its red as alpha (what a flame's core is cut out by:
    convert._alpha_image), so each comes as those too. Rows are top to bottom, as the game shows them."""
    import gftexture
    rom = USUM["rom"]
    out, seen = [], set()
    for form, female in [(0, False)] + [(form, female) for form, female, _ in rom.variations(number)]:
        slot = rom.read_pokemon_slot(number, form, female)
        for blob in slot["normal_tex_pc"] + slot["shiny_tex_pc"]:
            t = gftexture.read_gftexture(blob) if blob else None
            if not t or (t["width"], t["height"], bytes(t["rgba"])) in seen:
                continue
            seen.add((t["width"], t["height"], bytes(t["rgba"])))
            own = Image.frombytes("RGBA", (t["width"], t["height"]), t["rgba"])
            white = Image.new("L", own.size, 255)
            for full in (own, Image.merge("RGBA", (white, white, white, own.getchannel("A"))),
                         Image.merge("RGBA", (white, white, white, own.getchannel("R")))):
                small = full
                out.append((full, small))
                while min(small.size) >= 8:
                    small = small.reduce(2) if small.width % 2 == 0 and small.height % 2 == 0 else \
                        small.resize((small.width // 2, small.height // 2), Image.BOX)
                    out.append((full, small))
    return out


def _usum_models(folder):
    """A Pokemon's converted models: its own (FOLDER/*.pkx) and each other form's (FOLDER/forms/NAME/*.pkx), as
    paths from FOLDER."""
    out = [f for f in sorted(os.listdir(folder)) if f.endswith(".pkx")]
    forms = os.path.join(folder, "forms")
    for name in sorted(os.listdir(forms)) if os.path.isdir(forms) else []:
        if os.path.isdir(os.path.join(forms, name)):
            out += [os.path.join("forms", name, f) for f in sorted(os.listdir(os.path.join(forms, name))) if f.endswith(".pkx")]
    return out


def _usum_extract(args):
    from PIL import ImageStat
    models, work, number = args
    folder = os.path.join(models, str(number))
    sources = _usum_images(number)
    sizes = {small.size for _, small in sources}
    rows, unmatched = {}, []
    for f in _usum_models(folder):
        for fmt, w, h, mip, img, pal, tf, kind, wraps in cd.textures_with_wrap(15, open(os.path.join(folder, f), "rb").read()):
            # as for PBR: only a texture a texture object names, at a size some 3DS image halves to
            if not wraps or (w, h) not in sizes:
                continue
            key = cd.name(fmt, w, h, img, pal, False)
            names = {key, cd.name(fmt, w, h, img, pal, True)} if mip else {key}
            r = rows.setdefault(key, [kind, set(), set()])
            r[1] |= names
            r[2] |= wraps
            out = os.path.join(work, "orig", key + ".png")
            if os.path.exists(out):
                continue
            game = cd.decode(fmt, w, h, img, pal, tf)
            if game is None:
                continue
            # the image whose colour differs least, and among those as close (white images of two textures'
            # alphas are the same colour) the one whose alpha does
            best, least = None, None
            for full, small in sources:
                if small.size == game.size:
                    d = _pbr_difference(small, game)
                    if d >= PBR_LOOSE:
                        continue
                    d += ImageStat.Stat(ImageChops.difference(small.getchannel("A"), game.getchannel("A"))).mean[0]
                    if least is None or d < least or (d == least and full.size > best.size):
                        best, least = full, d
            if best is None:
                unmatched.append("%d %s %s" % (number, f, key))
            tmp = out + ".%d.tmp" % os.getpid()
            (best or game).save(tmp, format="PNG", compress_level=1)
            os.replace(tmp, out)
    return rows, unmatched


def usum_sources(tools, rom, models, work):
    """pbr_sources() for Nintendo 3DS models (the launcher's scripts/3ds2pkx, TOOLS): every texture of each
    Pokemon's converted models (MODELS/N/*.pkx and its other forms' MODELS/N/forms/NAME/*.pkx, the launcher's
    usum-models/models), named as the game names
    it. Its original is the ROM's own image at full size: 3ds2pkx halves textures over 256 and its CMPR is
    lossy. A converted texture is the 3DS image whose copy at its size differs from it least (under
    PBR_LOOSE: _usum_images); a texture with none keeps itself as its original and is listed in
    WORK/unmatched.txt. Every one is a "model" texture."""
    os.makedirs(os.path.join(work, "orig"), exist_ok=True)
    numbers = sorted(int(n) for n in os.listdir(models) if n.isdigit())
    allrows, unmatched = {}, []
    with Pool(os.cpu_count(), _usum_open, (os.path.abspath(tools), rom)) as p:
        for rows, missed in p.imap_unordered(_usum_extract, [(models, work, n) for n in numbers]):
            unmatched += missed
            for k, (kind, names, wraps) in rows.items():
                r = allrows.setdefault(k, [kind, set(), set()])
                r[1] |= names
                r[2] |= wraps
    with open(os.path.join(work, "manifest.tsv"), "w") as o:
        for k in sorted(allrows):
            if os.path.exists(os.path.join(work, "orig", k + ".png")):
                kind, names, wraps = allrows[k]
                o.write("%s\t%s\t%s\t%s\n" % (k, kind, ",".join(sorted(names)), wrap_code(wraps)))
    with open(os.path.join(work, "unmatched.txt"), "w") as o:
        o.write("".join(line + "\n" for line in sorted(unmatched)))
    print("%d unique textures from %d Pokemon, %d without a 3DS image" % (len(allrows), len(numbers), len(unmatched)))


# ------------------------------------------------------------------ upscale
def key_size(key):
    w, h = key.split("_")[1].split("x")
    return int(w), int(h)


def scale_for(w, h, key=None):
    if key and key.split("_", 2)[2] in FULL_SCALE:
        return SCALE
    return max(1, min(SCALE, 2 ** int(mt.math.log2(MAX_SIDE / max(w, h)))))


def _mirror_rim(x0, y0, size, rows):
    """A ball's rim on its top-left arc restored from its top-right (the ball size pixels wide
    from x0, the rows y0 to y0 + rows - 1): each pixel takes its mirror's where that is more
    opaque, so the missing rim comes back and the fill and highlight stay."""
    def fix(im):
        for y in range(y0, y0 + rows):
            for i in range(size // 2):
                own, mir = im.getpixel((x0 + i, y)), im.getpixel((x0 + size - 1 - i, y))
                if mir[3] > own[3]:
                    im.putpixel((x0 + i, y), mir)
        return im
    return fix


SOURCE_FIXES = {
    # battle HUD (common.fsys): the red party Poke Ball lacks its rim on the top-left arc
    # (one pixel eaten, unlike the black and grey balls beside it); at 4x it read as clipped
    "tex1_256x239_592cd77b475e4a80_5": _mirror_rim(198, 4, 15, 8),
}


_SMOOTH = """063c8a41f46adf42_1 19045c144aa8ec0f_1 33d5892acb3d2011_1 44b9755a895fc6f7_1 8377a73a16472b80_1
a4ab467f9fadb85b_1 b7e6866a6c48e779_1 baa139f38e74f31d_1 c1b488df75924224_1 81388af98d873a77_1
d1af77db28020a43_1 ecc0cb96abb98c66_1 eff02bb56b017320_0 1b5bbf2fccf82148_1 58ebc9727515eaaa_3
913d51ff41fab70a_1 f111168604d85e2c_1 54adfecd18436a30_1 47feb45429c06cc3_1 c24d2c4460386f36_1
795ad06cbd38cf40_1 93e792c3c3c9debc_1 37f35c86619bac4a_0 a11b45475a778948_1 24b9bf6f9bfdbe15_0"""
# found by a wider pass (soft intensity textures whose model upscale strayed far from a plain
# enlarge, each checked by eye): move-effect clouds, smoke, fog, glows and needle flares
_SMOOTH_FX = """494426e18b4f472b_1 9bc1b3d9b01e975a_1 45394e9631fd89e7_1 afbd2f66841e5cbb_1 782c1346c5efbf96_1
22f049d9bc334425_1 2173b496bfac3470_1 fca892c7108cd8b2_2 d02d8f2b3cb06251_2 7bb19f7471690c36_1
53f80f56145ee1d6_1 74c37a22761543df_0 1fde999d7af1c082_1 dc336929d1560563_1 7073ad6bbeec927f_1
d4b9c9f7e84a6c21_1 934393343e7bbad0_1 4ba62b7f00900926_1 f7b169c1cfb5c02e_1 0121fe31110bf56d_1
f1e0f2083329d015_1 d8e3ed23b415745d_1 1a6150c825f90959_1 5325d07f130487a6_1 b9b8f0fc72b2c383_1
23531a17ae281244_1 c0185c9150d4369e_1 15c6182ca265af6c_1 b8d2e8cd53e51585_1 d9c30f78e314b2c2_1
a312b4c3fae61c9a_1 e2b247a7fe5c7f77_1 163e38618a44dbd9_1 c3f5c82996de789e_1 f18c2e49be69d59d_1
19ebe29335d800ef_1 8360ec90b2a031fd_1 681a2b6f0b513f2b_0 40d8ebed6d90582d_1 1ca50c21a172737f_1
f7d7d591877d201d_1 835d13acb534606e_1 0f89fd958c7034b6_1 ab5471f28f53465d_1 f00b730d8f5823ad_1
96ade20ef106d21f_1 9b2c21d34cf0e43d_1 e191c4a7a6fe9bf2_1 438f51789b3078cc_1 e172069edf70bf91_1
17112c6eb51119e3_1 6b14bdbec303c19a_1 88ffbf1daf65ab6f_1 5ad0fc602287352b_1 e31ff26b99b984e3_1
8dfcdacfe688eede_1 1ebcd9c2ac788ca2_1 e6907a31d8653238_1 2fee34eb9d6ce416_1 00994120773fe88c_1
99fe648712cfb843_1 d135df112fe6ba37_1 ae1c451e602e630b_1 33044b9e6886504d_1 7176c960e875e8f6_1"""
# move effects, found by comparing every texture's model upscale with a plain enlarge for edges
# the original lacks (each checked by eye): Yawn's glow (a hard disc with a black dot), Thunder
# Wave's and Confusion's rings and swirls, Shock Wave's star flares, soft sparks, smoke and orbs;
# then Mist's quarter glow (a hard rim and a bright last column, which its mirrored puffs drew as
# stripes) and cloud, and Sweet Scent's two swirls (hard strokes in a blur)
_SMOOTH_MOVES = """1f389f4e8e2df657_1 688c85e90f1d2c74_0 cffd13ddd1f93323_0 5c3d3ada5658bd79_1 c6baf696ab92088b_1
73c85209d22e7bd7_1 30ab93096923cce9_1 feba1239f444f9f2_1 5aacd82b5b70a5bd_1 cfe4f037aa981dee_1
7999b85f66fa6f9a_1 f329d2c27505f2bb_1 4a9d8114af7b75b8_0 59407e33cc94ae92_1 5b1169c9b61d9738_1
97479825eeb91fa9_1 d132e8c6eb87f512_1 eb709916b703b9ff_1 b41051be74685bd7_6 d722ee6a6a8c0a9f_3
619c1dec978b7077_14 4d2d2487df033f5f_14 c0632c2d0d7fc839_14 b8a7f1bb04693990_6 6efd36460a2f3653_1
21c3f7b75befcb28_3 3a613ed59a88300c_3 aeb8d789562cffb9_1 1f57b038f9685831_1 d2348401f8a19a7b_1
cd44cdfde67da5c8_1 9870d8d6d80850ef_1 117fb0b697fe4201_1 ab993f00c50bc525_1 a1624d922d6f0a83_1
59fbaeeddd2f673c_1 523e4bbfbbbd03f7_6 d6c9a622a5fc9665_1 f5bc61bfa7c0843a_1 b6b9737c1886f70d_1
179d071d8072e8d0_8eb80c8020aa01fe_9 6282a4e29497cc57_0 9df89ea0cf98ab3d_1 84249c2d4b0ace4e_1
0fe3d3361d9b5ce2_1 b59b9c94bb2dac93_1 e8acfc21ae739202_0
90711904d3e2672c_1 ae7b8ca960e5e2d4_3 00f4599fd37fecfc_1 ca6bfc8fa4e24574_1"""
# How the game samples a texture no texture object names (the manifest's "??"), where its edge
# isn't clear: Mist's and Sweet Scent's quarter glow is brightest at two edges and drawn mirrored
# across them, so a clear border before the enlarge darkened its last column and rang just inside
# it, a dark and a bright line through the middle of every puff
SAMPLED = {"90711904d3e2672c_1": "MM"}
# the 3DS pack's (texall.py 3ds), found among the images that drift most from their originals, checked by eye:
# Cryogonal's soft glow (a hard disc with a ring), Braixen's soft fur streaks (jagged spikes) and Zygarde's fine cell
# grain (big blotches), its 10% Forme's too
_SMOOTH_3DS = "7c3f823107ae211d_14 d6a7a9a88db7ce4c_14 51cdcfc3678e814a_14 61e29f7598eae4ed_14"
# Small textures whose faint shading the model draws as shapes the original hasn't (strays() finds such images):
# Hariyama's 16x16 fists, lit a little lighter along the fingers, came out with white stripes, Krabby's 8x8
# claw with a pale hand on it, and Lapras's 32x32 horn, whose pale tip fades into the blue: drawn as a hard white
# band (a pale box once its clamped edge was fixed). And Miror B.'s (people boss555): his suit and hair sheet, whose
# gold glitter the model smoothed into flat satin and whose hair's stepped red and white edge it drew as a soft wavy
# line, and his 32x16 gold reflection strip, given darker bands and harder highlights: a suit far too shiny
_SMOOTH_SHAPES = "82705c30fc6f32e4_14 76088bdd34b56010_14 f507cd73df5ad160_14 6399a2b481e82520_14 5de6c3cf2c43b587_14"
_PRE2X = "592cd77b475e4a80_5 e38ff2445118d3f7_1 19778b285f763bad_1 7bcec66781e8d16c_6"
# 4x even past MAX_SIDE: menu sheets whose icons are a few pixels big, so that 2x leaves them
# blocky at the game's 4x (the choose-Pokemon sheet: 13-pixel D-pads, the Y/X buttons, balls)
FULL_SCALE = {"7bcec66781e8d16c_6"}
# Left out of the pack (the game draws its own image): XD's message and menu window atlases, rows
# and columns a texel wide that the game stretches into a window's frame, fill and dividers. Any
# smoothing moves their colours into the texels the game samples: the battle message box came out
# pale, with its pieces out of line (uv_common_kaiwa00; uv_common_win_01 is made the same way). The 206x38 atlas
# of the name screen's "Your name?" bar and other title bars: the model darkened the last 16 texels of the bar's end
# piece, where the art is cut, and the game stretches that last column across the bar's middle, which came out
# darkening toward the right end and stepping back where the end piece starts. The menus' gradient strip (16x193
# RGBA8) is a column per gradient, each stretched across the screen: its columns blended into dark blocks in the
# summary screen's corner (the port skips the 2026.11.12 pack's image too: host/gx_glue.cpp).
# XD's opening ship scene: the sea's three noise textures (the model drew dark cracks into them: the sea looked like
# rough rock), the helicopters' searchlight glows (quarter glows drawn mirrored: the model wiped their needle and soft
# falloff, drew a hard ring and a seam at the mirrored edge) and Shadow Lugia's soft shadow (a hard edge). The port
# skips the 2026.11.12 pack's images of these too (host/gx_glue.cpp).
# Battle Revolution Skarmory's 16x16 I4 reflection map (normal and shiny, CMPR before converter version 21): the model
# hardened its soft gradient into sharp black and white bands (the port skips the 2026.11.19 pack's images too).
LEAVE_OUT = {"e739a26d84bdf715_71b82e99a6464294_8", "e5e7de4a37df7c26_47a924ef5e8ef0ba_8",
             "e68a1e9c283fc1f5_aab65f9f2b104709_9", "3bb72f989ff90b70_6",
             "fff55c532b52b5dd_14", "29edb9b5db949cd6_14", "804b0199436fd0ec_1", "a3ac2674f50a4060_1",
             "36553f6d6f6a0443_1", "39a2154bfb76600a_1", "0f28d40b050e3138_1", "8a56e4a8b1914287_1",
             "717eea048ee42e15_14", "0593ec5492254be8_14"}
# by the hash part of the key (the size is part of the key too, but these hashes are unique)
METHODS = dict([(h, "smooth") for h in (_SMOOTH + " " + _SMOOTH_FX + " " + _SMOOTH_MOVES + " " + _SMOOTH_3DS + " " + _SMOOTH_SHAPES).split()] + [(h, "pre2x") for h in _PRE2X.split()])
KEEP_MODEL = {"592cd77b475e4a80_5": [(103, 190), (205, 165)]}  # a pixel of each sprite (1x)


def _hud_dpads(hd, pack):
    """The choose-Pokemon sheet's four 26-pixel D-pads (pressed up, left, right, down, side by
    side from (540, 250)), whose 2-pixel arrows no upscale draws cleanly, replaced by the
    battle HUD's 36-pixel ones (the same design) from the pack, scaled down. The HUD has no
    pressed-down pad: it is the pressed-up one with an unpressed top arm and the red arm
    turned to point down."""
    src = os.path.join(pack, "tex1_256x239_592cd77b475e4a80_5.png")
    if not os.path.exists(src):
        print("texall: %s missing, D-pads left as upscaled" % src, flush=True)
        return hd
    hud = Image.open(src).convert("RGBA")
    f = hud.width // 256
    pad = lambda y: hud.crop((218 * f, y * f, 254 * f, (y + 36) * f))
    up, left, right = pad(92), pad(4), pad(54)
    down, arm = up.copy(), 12 * f
    down.paste(right.crop((0, 0, 36 * f, arm)), (0, 0))
    down.paste(up.crop((0, 0, 36 * f, arm)).transpose(Image.FLIP_TOP_BOTTOM), (0, 36 * f - arm))
    s = hd.width // 650
    for i, p in enumerate((up, left, right, down)):
        hd.paste(p.resize((26 * s, 26 * s), Image.LANCZOS), ((540 + 26 * i) * s, 250 * s))
    return hd


# applied to the finished HD image; they read other pack files, so their textures are made
# in a last batch, after everything else
POST_FIXES = {"7bcec66781e8d16c_6": _hud_dpads}


def intensity(key):
    """An I4 or I8 texture (the key's last field is the GX format): the hardware reads its one
    value as colour and alpha alike, so its HD image must have the same in all four channels.
    Upscaled apart (bleed() on the colour, the alpha on its own) they drifted: grey haze and
    blocks around move effects, and a bright halo where a glow fades to black."""
    return key.rsplit("_", 1)[1] in ("0", "1")


def method_of(key):
    """How a texture is upscaled (METHODS). With --smooth-intensity (the Battle Revolution pack) every I4 and I8 one
    is smooth: there they are glows, gas and reflection maps, soft by nature, and the model hardened each soft blob
    into a sharp-edged shape (Gastly's gas a ring of white flecks, Chinchou's lights two solid discs)."""
    if SMOOTH_INTENSITY and intensity(key):
        return "smooth"
    return METHODS.get(key.split("_", 2)[2], "model")


def keep_model_mask(orig, seeds, size):
    """The sprites of orig holding the seed pixels (2 pixels wider), as a mask of size."""
    m = orig.getchannel("A").point(lambda v: 255 if v else 0)
    for xy in seeds:
        ImageDraw.floodfill(m, xy, 128)
    m = m.point(lambda v: 255 if v == 128 else 0).filter(ImageFilter.MaxFilter(5))
    return m.resize(size, Image.NEAREST)


def _padded_mask(orig, pad, seeds, size):
    """keep_model_mask for the padded image (orig with pad clear pixels around it, as ui
    textures are padded; KEEP_MODEL is for those)."""
    padded = Image.new("RGBA", (orig.width + 2 * pad, orig.height + 2 * pad), (0, 0, 0, 0))
    padded.paste(orig, (pad, pad))
    return keep_model_mask(padded, [(x + pad, y + pad) for x, y in seeds], size)


def _runs(mask, length, axis):
    """The pixels of mask (L, 255 set) in a straight run of at least length set pixels along
    axis (0 across, 1 down)."""
    w, h = mask.size
    if (w if axis == 0 else h) < length:
        return Image.new("L", (w, h), 0)

    def shifted(im, k):
        out = Image.new("L", (w, h), 0)
        out.paste(im.crop((k, 0, w, h)) if axis == 0 else im.crop((0, k, w, h)), (0, 0))
        return out

    def shifted_back(im, k):
        out = Image.new("L", (w, h), 0)
        out.paste(im.crop((0, 0, w - k, h)) if axis == 0 else im.crop((0, 0, w, h - k)), (k, 0) if axis == 0 else (0, k))
        return out

    start = mask  # pixels where a run of length starts
    for k in range(1, length):
        start = ImageChops.darker(start, shifted(mask, k))
    run = start
    for k in range(1, length):
        run = ImageChops.lighter(run, shifted_back(start, k))
    return run


def world_masks(img):
    """(fill, restore) L masks of a world atlas's empty space, or None where it has none.

    A world atlas packs its pieces on opaque pure black: wide areas, and gutters between
    pieces, from one pixel wide to eight. The model sharpens each piece's edge against the black into a bright or
    dark line, and the game samples that line at every tile edge (seams in Agate's grass and
    Pyrite's dirt). fill (wide areas, and all the black joined to them by gutters)
    is coloured like transparency before upscaling (bleed). restore is the wide areas, which turn
    black again after (some are a sign's own background). Gutters stay filled: they only ever
    reach the screen through the game's filtering at a piece's edge, as that piece's colour."""
    r, g, b, a = img.convert("RGBA").split()
    black = lambda c: c.point(lambda v: 255 if v == 0 else 0)
    blk = ImageChops.multiply(ImageChops.multiply(black(r), black(g)), black(b))
    blk = ImageChops.multiply(blk, a.point(lambda v: 255 if v == 255 else 0))
    if not blk.getbbox():
        return None
    wide = ImageChops.multiply(blk.filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(9)), blk)
    # seeds: the wide areas, and straight runs of 32 or more at most 2 thick (gutters); the fill is
    # all the black joined to them, gutters of any width included. Black drawn inside a piece (a
    # slot, a panel line) touches no seed and is left as it is.
    thin = ImageChops.subtract(blk, blk.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.MaxFilter(3)))
    seeds = ImageChops.lighter(wide, ImageChops.multiply(ImageChops.lighter(_runs(blk, 32, 0), _runs(blk, 32, 1)), thin))
    work = blk.copy()
    while True:
        left = ImageChops.multiply(seeds, work.point(lambda v: 255 if v == 255 else 0))
        bb = left.getbbox()
        if not bb:
            break
        row = left.crop((bb[0], bb[1], bb[2], bb[1] + 1)).tobytes()
        ImageDraw.floodfill(work, (bb[0] + next(i for i, v in enumerate(row) if v), bb[1]), 128)
    fill = work.point(lambda v: 255 if v == 128 else 0)
    if not fill.getbbox():
        return None
    return fill, wide


def restore_grain(hd, src):
    """hd (RGB) with src's fine detail added back where the model lost it. WORLD_MODEL keeps far
    more grain than MODEL but still smooths the finest (Pyrite's dirt kept a quarter of its
    detail). The detail is src enlarged to hd's size less its blur, added in proportion to the
    share of it hd lacks there (measured over an area 4 source pixels wide), so a texture the
    model kept sharp (rock, lettering) is left as it is."""
    s = hd.width / src.width
    sigma, radius = s, 4 * s  # detail finer than a source pixel is the model's own, not src's
    L = src.convert("RGB").resize(hd.size, Image.LANCZOS)
    gL, gH = L.convert("L"), hd.convert("L")
    eL = ImageChops.difference(gL, gL.filter(ImageFilter.GaussianBlur(sigma))).filter(ImageFilter.GaussianBlur(radius))
    eH = ImageChops.difference(gH, gH.filter(ImageFilter.GaussianBlur(sigma))).filter(ImageFilter.GaussianBlur(radius))
    lack = ImageMath.eval("convert(min(max((float(l) - h) * 255 / max(float(l), 1), 0), 255), 'L')", l=eL, h=eH)
    out = []
    for cL, cH in zip(L.split(), hd.split()):
        d = ImageMath.eval("float(a) - float(b)", a=cL, b=cL.filter(ImageFilter.GaussianBlur(sigma)))
        out.append(ImageMath.eval("convert(min(max(float(h) + d * m / 255.0, 0), 255), 'L')", h=cH, d=d, m=lack))
    return Image.merge("RGB", out)


def load_orig(work, key):
    orig = Image.open(os.path.join(work, "orig", key + ".png")).convert("RGBA")
    return SOURCE_FIXES[key](orig) if key in SOURCE_FIXES else orig


def _prep(args):
    work, tmp, key, kind, wrap = args
    orig = load_orig(work, key)
    w, h = key_size(key)
    if orig.width >= w * scale_for(w, h, key):   # an original as big as the pack's image: only resized
        return key, None, orig.getchannel("A").getextrema()[0] == 255, False
    sampled = SAMPLED.get(key.split("_", 2)[2])
    img, pad = padded(orig, kind, sampled or wrap, known=bool(sampled))
    opaque = orig.getchannel("A").getextrema()[0] == 255
    m = method_of(key)
    world = kind == "world" and m == "model"
    if intensity(key):
        # one value is both colour and alpha: upscaled once, with its clear texels black as they
        # are (bleed() would colour them like their neighbours: a bright halo where there is none)
        for d in {"model": ["inv" if world else "in"], "smooth": ["smooth"], "pre2x": ["in2"]}[m]:
            im = img.convert("RGB")
            if d == "in2":
                im = im.resize((im.width * 2, im.height * 2), Image.BICUBIC)
            im.save(os.path.join(tmp, d, key + ".png"), compress_level=1)
        return key, pad, True, world
    masks = world_masks(img) if world else None
    if masks:
        filled = img.convert("RGBA")
        filled.putalpha(ImageChops.darker(filled.getchannel("A"), ImageChops.invert(masks[0])))
        layers = [(key + ".png", mt.bleed(filled))]
    else:
        layers = [(key + ".png", mt.bleed(img))]
    if not opaque:
        a = img.getchannel("A")
        layers.append((key + ".alpha.png", Image.merge("RGB", (a, a, a))))
    dirs = {"model": ["inv" if world else "in"], "smooth": ["smooth"], "pre2x": ["in2"] + (["in"] if key.split("_", 2)[2] in KEEP_MODEL else [])}[m]
    for d in dirs:
        for n, im in layers:
            if d == "in2":
                im = im.resize((im.width * 2, im.height * 2), Image.BICUBIC)
            im.save(os.path.join(tmp, d, n), compress_level=1)
    return key, pad, opaque, world


GAIN = 1.6   # strays(): how much more contrast an image may gain


def strays(hd, orig):
    """Whether an upscaled image draws shapes its original hasn't: shrunk back to the original's size, its colour
    differs from the original's by more than MAX_DRIFT (upscale --max-drift; 0-255, the mean over texels that show)
    and its contrast (the spread of its grey) is GAIN times the original's or more. The model sharpens the faint
    shading of a few small textures into shapes that aren't there: Hariyama's 16x16 fists, lit a little lighter
    along the fingers, came out red with white stripes (drift 16, contrast 2.3 times), and grainy rock and cloth
    came out as drawings. Pupils and outlines it only sharpens drift as far but keep their contrast (1.1-1.3).
    Such an image is only resized."""
    small = hd.convert("RGB").resize(orig.size, Image.BOX)
    diff = ImageChops.difference(small, orig.convert("RGB")).convert("L")
    shown = orig.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    count = sum(shown.histogram()[255:])
    if not count:
        return False
    hist = Image.composite(diff, Image.new("L", diff.size, 0), shown).histogram()
    if sum(i * n for i, n in enumerate(hist)) / count <= MAX_DRIFT:
        return False
    spread = lambda im: ImageStat.Stat(im.convert("L")).stddev[0]
    return spread(small) >= GAIN * max(spread(orig.convert("RGB")), 1.0)


KEEP_FLAT, KEEP_RADIUS = 6, 1.5   # keep_colour(): how far a flat texel's 3x3 neighbours may differ; the spread


def keep_colour(hd, orig):
    """hd's flat colours put back to its original's, its edges kept as the model drew them. The model lifts near-whites
    to white and moves some flat colours a little: Sylveon's light grey (235) came out 249, and 144 of the 3DS pack's
    1,344 images were 2 or more lighter overall. hd shrunk to orig's size is compared with orig where orig is flat (its
    3x3 neighbourhood within KEEP_FLAT on every channel) and shows; that difference, spread to the texels around from
    the flat ones near them (a weighted blur), is enlarged and added to hd. A curve per channel fits the whites as
    well but turns other colours: Sylveon's blue ribbon went purple."""
    rgb = orig.convert("RGB")
    small = hd.convert("RGB").resize(orig.size, Image.BOX)
    spread = None
    for c in rgb.split():
        r = ImageChops.subtract(c.filter(ImageFilter.MaxFilter(3)), c.filter(ImageFilter.MinFilter(3)))
        spread = r if spread is None else ImageChops.lighter(spread, r)
    flat = spread.point(lambda v: 255 if v <= KEEP_FLAT else 0)
    weight = ImageChops.multiply(flat, orig.getchannel("A").point(lambda v: 255 if v >= 128 else 0))
    if sum(weight.histogram()[255:]) < 16:
        return hd
    blur = ImageFilter.GaussianBlur(KEEP_RADIUS)
    wb = weight.filter(blur)
    planes = []
    for o, s, h in zip(rgb.split(), small.split(), hd.convert("RGB").split()):
        # PIL blurs only 8-bit images: where orig is lighter and where it's darker apart
        up = ImageChops.multiply(ImageChops.subtract(o, s), weight).filter(blur)
        down = ImageChops.multiply(ImageChops.subtract(s, o), weight).filter(blur)
        corr = ImageMath.eval("(float(u) - float(d)) * 255.0 / max(float(w), 1.0) * (float(w) > 2)", u=up, d=down, w=wb)
        corr = corr.resize(hd.size, Image.BICUBIC)
        planes.append(ImageMath.eval("convert(min(max(float(h) + c, 0), 255), 'L')", h=h, c=corr))
    return Image.merge("RGBA", (*planes, hd.getchannel("A")))


def _texel_range(o, size, rows):
    """The darkest and lightest of channel o (an L image) over the 2x2 texels the hardware blends for each pixel
    of an image size times o's (its edge texels repeated past the edge, as clamping does), for the top rows."""
    n, m = o.size
    deep = min(m, rows * m // size[1] + 2)
    pad = Image.new("L", (n + 2, deep + 2))
    pad.paste(o.crop((0, 0, n, deep)), (1, 1))
    pad.paste(o.crop((0, 0, n, 1)), (1, 0))
    pad.paste(pad.crop((1, 0, 2, deep + 2)), (0, 0))
    pad.paste(pad.crop((n, 0, n + 1, deep + 2)), (n + 1, 0))
    quad = [pad.crop((x, y, x + n + 1, y + deep + 1)) for x in (0, 1) for y in (0, 1)]
    lo, hi = quad[0], quad[0]
    for q in quad[1:]:
        lo, hi = ImageChops.darker(lo, q), ImageChops.lighter(hi, q)
    # pixel x of the enlarged image blends texels floor(u) and floor(u) + 1, u = (x + 0.5) / scale - 0.5: entry
    # floor(u) + 1 of these, half a texel in; read bilinearly, so the bounds have no steps of their own
    scale_y = size[1] / m
    box = (0.5, 0.5, n + 0.5, 0.5 + rows / scale_y)
    return [im.resize((size[0], rows), Image.BILINEAR, box=box) for im in (lo, hi)]


def _edge_top(hd, orig):
    """clamp_edges() for the top edge: every pixel of hd's top rows kept within the colours of the original texels
    the hardware blends for it (the darkest and lightest of each channel), so a halo or highlight the model drew
    past what the original has goes, and an edge it sharpened stays sharp. A texel deep in full, fading out over
    the next, so the change has no seam of its own."""
    big = hd.width
    band = max(1, round(hd.height / orig.height))
    rows = min(hd.height, 2 * band)
    weight = Image.new("F", (1, rows))
    weight.putdata([1.0 if y < band else (2 * band - y) / band for y in range(rows)])
    weight = weight.resize((big, rows), Image.NEAREST)
    top = hd.crop((0, 0, big, rows))
    planes, changed = [], False
    for h, o in zip(top.split(), orig.split()):
        lo, hi = _texel_range(o, hd.size, rows)
        kept = ImageChops.darker(ImageChops.lighter(h, lo), hi)
        if ImageChops.difference(kept, h).getextrema()[1]:
            changed = True
        planes.append(ImageMath.eval("convert(float(h) + (float(c) - float(h)) * k + 0.5, 'L')", h=h, c=kept, k=weight))
    if not changed:
        return hd
    out = hd.copy()
    out.paste(Image.merge("RGBA", planes), (0, 0))
    return out


def clamp_edges(hd, orig, wrap):
    """hd's edges on the axes the game clamps (wrap, the manifest's column) kept to orig's colours there. Past a clamped
    edge the hardware draws the edge texels stretched as far as the model's texture coordinates go, so whatever the
    upscaler put in an image's outermost pixels is drawn out into a band or a line across the model. The model rings
    a dark shape with a light halo and lifts faint light patches to white: Wooper's eyes, which touch the left edge
    of their 64x256 texture, drew pale lines over its forehead from the halo (the disc's edge texels are a shade off
    its skin, the HD image's 18 lighter), and Lapras's horn tip, a faint light patch on the top edge of its texture,
    drew a white cap. What the model sharpened within the original's colours stays as it drew it (_edge_top())."""
    hd = hd.convert("RGBA")
    orig = orig.convert("RGBA")
    flips = {"T": [], "B": [Image.FLIP_TOP_BOTTOM], "L": [Image.TRANSPOSE],
             "R": [Image.TRANSPOSE, Image.FLIP_TOP_BOTTOM]}
    for side in ("L", "R") * (wrap[0] == "C") + ("T", "B") * (wrap[1] == "C"):
        h, o = hd, orig
        for f in flips[side]:
            h, o = h.transpose(f), o.transpose(f)
        h = _edge_top(h, o)
        for f in reversed(flips[side]):
            h = h.transpose(f)
        hd = h
    return hd


def _post(args):
    work, tmp, pack, key, pad, opaque, world, names, kind, wrap = args
    orig = load_orig(work, key)
    w, h = orig.size
    kw, kh = key_size(key)
    s = scale_for(kw, kh, key)
    size = (kw * s, kh * s)   # the pack's image: SCALE times the texture, however big its original
    m = method_of(key)

    def layer(d, f=4):
        """RGBA at 4x the padded size from directory d, whose images are f times it."""
        rgb = Image.open(os.path.join(tmp, d, key + ".png")).convert("RGB")
        a = None if opaque else Image.open(os.path.join(tmp, d, key + ".alpha.png")).getchannel("R")
        if f != 4:
            size = (rgb.width * 4 // f, rgb.height * 4 // f)
            rgb = rgb.resize(size, Image.LANCZOS)
            if a is not None:
                a = a.resize(size, Image.LANCZOS)
        big = rgb.convert("RGBA")
        big.putalpha(255 if a is None else a)
        return big

    if pad is None:   # _prep: the original is big enough already
        big = None
    elif m == "smooth":
        big = layer("smooth", 1)
    elif m == "pre2x":
        big = layer("x4b", 8)
        seeds = KEEP_MODEL.get(key.split("_", 2)[2])
        if seeds:
            big = Image.composite(layer("x4"), big, _padded_mask(orig, pad, seeds, big.size))
    else:
        big = layer("x4v" if world else "x4")
    hd = orig if big is None else big.crop((pad * 4, pad * 4, pad * 4 + w * 4, pad * 4 + h * 4))
    if MAX_DRIFT is not None and big is not None and m == "model" and not world and not intensity(key) and strays(hd, orig):
        hd = Image.merge("RGBA", (*orig.convert("RGB").resize(hd.size, Image.LANCZOS).split(),
                                  orig.getchannel("A").resize(hd.size, Image.LANCZOS)))
    elif KEEP_COLOUR and big is not None and m == "model" and not world and not intensity(key):
        hd = keep_colour(hd, orig)
    if hd.size != size:  # colour and transparency apart: PIL scales RGBA premultiplied, which leaves the
        # colour of nearly and fully transparent pixels black or noise, and some materials show it
        hd = Image.merge("RGBA", (*hd.convert("RGB").resize(size, Image.LANCZOS).split(),
                                  hd.getchannel("A").resize(size, Image.LANCZOS)))
    if kind == "model" and m == "model" and big is not None and not intensity(key) and "C" in wrap:
        hd = clamp_edges(hd, orig, wrap)
    if world and m == "model" and not intensity(key):
        masks = world_masks(orig)
        src = orig
        if masks:  # the grain of what the model saw: the empty space filled, as in _prep
            src = orig.copy()
            src.putalpha(ImageChops.darker(src.getchannel("A"), ImageChops.invert(masks[0])))
        a = hd.getchannel("A")
        hd = restore_grain(hd.convert("RGB"), mt.bleed(src)).convert("RGBA")
        if masks:  # the wide empty space black again, through a smooth mask so its edges stay soft
            soft = masks[1].resize(hd.size, Image.BICUBIC)
            hd = Image.composite(Image.new("RGBA", hd.size, (0, 0, 0, 255)), hd, soft)
        hd.putalpha(a)
    fix = POST_FIXES.get(key.split("_", 2)[2])
    if fix:
        hd = fix(hd, pack)
    if intensity(key):
        v = hd.convert("L")
        hd = Image.merge("RGBA", (v, v, v, v))
    elif not opaque:
        hd = mt.keep_hidden(hd, orig)
    _save(hd, pack, names)
    return key


def _save(hd, pack, names):
    """hd as the pack's image for every one of its names."""
    first = os.path.join(pack, names[0] + ".png")
    # the strongest PNG compression: the pack is one release file, which GitHub caps at 2 GiB; an opaque image without
    # its alpha channel, a tenth smaller (the game reads every image as RGBA)
    if hd.mode == "RGBA" and hd.getchannel("A").getextrema() == (255, 255):
        hd = hd.convert("RGB")
    hd.save(first + ".tmp.png", compress_level=9)
    os.replace(first + ".tmp.png", first)
    for n in names[1:]:  # the mipmapped name of the same image
        dst = os.path.join(pack, n + ".png")
        if os.path.exists(dst) and not os.path.samefile(first, dst):
            os.remove(dst)
        if not os.path.exists(dst):
            os.link(first, dst)


def _edges(args):
    """edges(): one image. Returns its key when it changed."""
    work, pack, key, names, wrap = args
    path = os.path.join(pack, names[0] + ".png")
    orig = load_orig(work, key)
    before = Image.open(path).convert("RGBA")
    hd = clamp_edges(before, orig, wrap)
    if not max(hi for lo, hi in ImageChops.difference(hd, before).getextrema()):
        return None
    if orig.getchannel("A").getextrema()[0] != 255:
        hd = mt.keep_hidden(hd, orig)
    _save(hd, pack, names)
    return key


def edges(work, pack):
    """clamp_edges() on the model textures of a finished pack in place, for a pack upscaled before it: no upscaler
    needed, and only the images it changes are written (their names, one a line, in PACK/../edges-changed.txt)."""
    jobs = []
    for line in open(os.path.join(work, "manifest.tsv")):
        key, kind, names, wrap = (line.rstrip("\n").split("\t") + ["??"])[:4]
        names = names.split(",")
        wrap = SAMPLED.get(key.split("_", 2)[2]) or wrap
        if kind != "model" or "C" not in wrap or method_of(key) != "model" or intensity(key):
            continue
        if key.split("_", 2)[2] in LEAVE_OUT or key.split("_", 2)[2] in POST_FIXES:
            continue
        w, h = key_size(key)
        if min(w, h) < MIN_SIDE or not os.path.exists(os.path.join(pack, names[0] + ".png")):
            continue
        if Image.open(os.path.join(work, "orig", key + ".png")).width >= w * scale_for(w, h, key):
            continue   # _prep: only resized, never upscaled
        jobs.append((work, pack, key, names, wrap))
    with Pool(os.cpu_count()) as pool:
        changed = sorted(k for k in pool.imap_unordered(_edges, jobs, chunksize=8) if k)
    with open(os.path.join(os.path.dirname(os.path.abspath(pack)), "edges-changed.txt"), "w") as f:
        f.writelines(k + "\n" for k in changed)
    print("%d clamped model textures, %d changed" % (len(jobs), len(changed)))


def upscale(work, pack, redo=None):
    """redo: kinds (ui, model) or texture keys to make again even where their pack files exist."""
    if redo and redo.startswith("@"):  # @FILE: the keys or kinds in a file, one a line (a long list outgrows argv)
        redo = ",".join(l.strip() for l in open(redo[1:]) if l.strip())
    redo = set(redo.split(",")) if redo else set()
    os.makedirs(pack, exist_ok=True)
    jobs = []
    for line in open(os.path.join(work, "manifest.tsv")):
        key, kind, names, wrap = (line.rstrip("\n").split("\t") + ["??"])[:4]
        names = names.split(",")
        w, h = (int(v) for v in key.split("_")[1].split("x"))
        if min(w, h) < MIN_SIDE:
            continue  # gradient and lookup strips (shading ramps): nothing an upscaler can improve
        if key.split("_", 2)[2] in LEAVE_OUT:
            continue
        if redo & {kind, key} or not all(os.path.exists(os.path.join(pack, n + ".png")) for n in names):
            jobs.append((key, kind, names, wrap))
    print("%d textures to upscale" % len(jobs), flush=True)
    later = [j for j in jobs if j[0].split("_", 2)[2] in POST_FIXES]
    jobs = [j for j in jobs if j not in later]
    batches = [jobs[i:i + BATCH] for i in range(0, len(jobs), BATCH)] + ([later] if later else [])
    tmproot = os.path.join(work, "tmp")
    shutil.rmtree(tmproot, ignore_errors=True)
    t0 = time.time()
    done = 0
    with Pool(os.cpu_count()) as pool:
        def prep(i):
            tmp = os.path.join(tmproot, "b%d" % i)
            for d in ("in", "inv", "in2", "smooth"):
                os.makedirs(os.path.join(tmp, d), exist_ok=True)
            res = pool.map_async(_prep, [(work, tmp, k, kind, wrap) for k, kind, _, wrap in batches[i]], chunksize=8)
            return tmp, res

        pending_prep = prep(0) if batches else None
        pending_post = None
        for i in range(len(batches)):
            tmp, res = pending_prep
            info = {k: rest for k, *rest in res.get()}
            if i + 1 < len(batches):
                pending_prep = prep(i + 1)  # the next batch's preparation runs beside the GPU
            # x4v: world textures (WORLD_MODEL); x4b: the pre2x textures, at 8x
            for src, dst, model in (("in", "x4", MODEL), ("inv", "x4v", WORLD_MODEL), ("in2", "x4b", MODEL)):
                os.makedirs(os.path.join(tmp, dst), exist_ok=True)
                if not os.listdir(os.path.join(tmp, src)):
                    continue
                r = subprocess.run([EXE, "-i", os.path.join(tmp, src), "-o", os.path.join(tmp, dst), "-n", model,
                                    "-s", "4", "-m", MODELS, "-f", "png", "-j", "2:1:2", "-t", os.environ.get("COLO_TEX_TILE", "256")],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors='backslashreplace')
                if r.returncode != 0:
                    sys.exit("realesrgan failed on batch %d:\n%s" % (i, r.stderr[-2000:]))
            if pending_post:
                pending_post[1].get()
                shutil.rmtree(pending_post[0], ignore_errors=True)
                done += len(batches[i - 1])
            post_args = [(work, tmp, pack, k, *info[k], names, kind, SAMPLED.get(k.split("_", 2)[2]) or wrap)
                         for k, kind, names, wrap in batches[i]]
            pending_post = (tmp, pool.map_async(_post, post_args, chunksize=4))
            el = time.time() - t0
            print("batch %d/%d upscaled; %d textures saved, %.1f min elapsed" % (i + 1, len(batches), done, el / 60), flush=True)
        if pending_post:
            pending_post[1].get()
            shutil.rmtree(pending_post[0], ignore_errors=True)
            done += len(batches[-1])
    shutil.rmtree(tmproot, ignore_errors=True)
    print("done: %d textures in %.1f min" % (done, (time.time() - t0) / 60))


if __name__ == "__main__":
    if sys.argv[1] == "extract":
        extract(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == "pbr":
        pbr_sources(sys.argv[2], sys.argv[3], sys.argv[4])
    elif sys.argv[1] == "pbr-sprites":
        pbr_sprites(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == "3ds":
        usum_sources(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    elif sys.argv[1] == "edges":
        edges(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == "upscale":
        redo = sys.argv[sys.argv.index("--redo") + 1] if "--redo" in sys.argv else None
        if "--max-side" in sys.argv:   # a pack's own limit on its images' longer side (the PBR pack's 1024)
            MAX_SIDE = int(sys.argv[sys.argv.index("--max-side") + 1])
        SMOOTH_INTENSITY = "--smooth-intensity" in sys.argv
        KEEP_COLOUR = "--keep-colour" in sys.argv
        if "--max-drift" in sys.argv:   # how far an upscaled image may stray from its original (strays())
            MAX_DRIFT = float(sys.argv[sys.argv.index("--max-drift") + 1])
        upscale(sys.argv[2], sys.argv[3], redo)
    else:
        sys.exit(__doc__)
