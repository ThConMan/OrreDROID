#!/usr/bin/env python3
"""HD text for the PC port: every glyph of the disc's fonts upscaled 4x.

    hdfont.py ISO OUT.bin

Colosseum draws text by copying each glyph's 4-bit coverage bitmap from a font (FSYS type 6)
into a 512x512 glyph cache. The port mirrors that cache at 4x (host/hdtext.c) with the glyphs
in OUT.bin: Real-ESRGAN (realesrgan-x4plus-anime) on each glyph, white on black with a clear
border, keyed by the FNV-1a hash of the original bitmap bytes.

OUT.bin: "CHDF", version 1, count; then count entries (u64 hash, u16 w, u16 h, u32 offset of
the 4w x 4h 8-bit coverage), sorted by hash; then the coverage data. Little-endian.
"""
import os
import struct
import subprocess
import sys
import tempfile

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import colodisc as cd  # noqa: E402

EXE = os.path.expanduser("~/sms-hd-texture-extras/tools/realesrgan/realesrgan-ncnn-vulkan")
PAD = 4


def fnv1a64(b):
    h = 0xCBF29CE484222325
    for c in b:
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def font_glyphs(d):
    """(w, h, bitmap bytes) of every glyph of a font file (a chain of fonts)."""
    off, seen = 0, set()
    be16 = lambda o: struct.unpack(">H", d[o:o + 2])[0]
    be32 = lambda o: struct.unpack(">I", d[o:o + 4])[0]
    while off + 0x18 <= len(d) and off not in seen:
        seen.add(off)
        nxt = be32(off + 4)
        bank = off + 8
        count, data = be16(bank), be32(bank + 4)
        for i in range(count):
            e = bank + 16 + 8 * i
            if e + 8 > len(d):
                break
            w, h, o = d[e + 2], d[e + 3], be32(e + 4) & 0xFFFFFF
            n = ((w + 1) & ~1) // 2 * h
            src = bank + data + o
            if w and h and src + n <= len(d):
                yield w, h, d[src:src + n]
        if not nxt or nxt <= off:
            break
        off = nxt


def dol_glyphs(iso):
    """(w, h, bitmap bytes) of the fonts built into main.dol (the main text font among them): every
    glyph bank in its data sections (a count, a data offset, then entries of strictly increasing
    character codes with plausible sizes)."""
    with open(iso, "rb") as f:
        f.seek(0x420)
        dol = struct.unpack(">I", f.read(4))[0]
        f.seek(dol)
        hdr = f.read(0x100)
        offs, sizes = struct.unpack(">18I", hdr[:72]), struct.unpack(">18I", hdr[0x90:0xD8])
        for k in range(7, 18):  # the data sections
            if not sizes[k]:
                continue
            f.seek(dol + offs[k])
            d = f.read(sizes[k])
            be16 = lambda o: struct.unpack(">H", d[o:o + 2])[0]
            be32 = lambda o: struct.unpack(">I", d[o:o + 4])[0]
            o = 0
            while o + 32 <= len(d):
                n, do = be16(o), be32(o + 4)
                ok = 4 <= n <= 20000 and 16 + 8 * n <= do and o + do <= len(d) and o + 16 + 8 * n <= len(d)
                if ok:
                    ents = [d[o + 16 + 8 * i:o + 24 + 8 * i] for i in range(n)]
                    codes = [struct.unpack(">H", e[:2])[0] for e in ents]
                    ok = all(codes[i] < codes[i + 1] for i in range(n - 1)) and all(0 < e[3] <= 64 and e[2] <= 64 for e in ents)
                if not ok:
                    o += 4
                    continue
                for e in ents:
                    w, h, off = e[2], e[3], struct.unpack(">I", e[4:8])[0] & 0xFFFFFF
                    nb = ((w + 1) & ~1) // 2 * h
                    src = o + do + off
                    if w and src + nb <= len(d):
                        yield w, h, d[src:src + nb]
                o += 16 + 8 * n


def coverage(w, h, b):
    rb = ((w + 1) & ~1) // 2
    px = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            v = b[y * rb + x // 2]
            px[y * w + x] = ((v >> 4) if x % 2 == 0 else (v & 15)) * 17
    return Image.frombytes("L", (w, h), bytes(px))


def main(iso, out):
    files = cd.disc_files(iso)
    glyphs = {}
    with open(iso, "rb") as f:
        for arc, (a, b) in files.items():
            if not arc.endswith(".fsys"):
                continue
            f.seek(a)
            d = f.read(b)
            for en, typ, data in cd.fsys_entries(d):
                if typ == 6:
                    for w, h, bm in font_glyphs(data):
                        glyphs.setdefault((fnv1a64(bm), w, h), bm)
    for w, h, bm in dol_glyphs(iso):
        glyphs.setdefault((fnv1a64(bm), w, h), bm)
    print("%d unique glyphs" % len(glyphs), flush=True)
    keys = sorted(glyphs)
    with tempfile.TemporaryDirectory(prefix="colo-hdfont-") as tmp:
        src, dst = os.path.join(tmp, "in"), os.path.join(tmp, "x4")
        os.makedirs(src)
        os.makedirs(dst)
        for i, (k, w, h) in enumerate(keys):
            im = Image.new("L", (w + 2 * PAD, h + 2 * PAD), 0)
            im.paste(coverage(w, h, glyphs[(k, w, h)]), (PAD, PAD))
            im.convert("RGB").save(os.path.join(src, "%06d.png" % i), compress_level=1)
        r = subprocess.run([EXE, "-i", src, "-o", dst, "-n", "realesrgan-x4plus-anime", "-s", "4",
                            "-m", os.path.join(os.path.dirname(EXE), "models"), "-f", "png", "-t", "256"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors='backslashreplace')
        if r.returncode != 0:
            sys.exit(r.stderr[-2000:])
        entries, blob, fallback = [], bytearray(), 0
        for i, (k, w, h) in enumerate(keys):
            big = Image.open(os.path.join(dst, "%06d.png" % i)).convert("L")
            hd = big.crop((PAD * 4, PAD * 4, PAD * 4 + w * 4, PAD * 4 + h * 4))
            # the upscaler can erase small marks (a colon's dots, a full stop) as noise: where the
            # glyph's ink changes by more than a quarter, a sharpened bicubic enlargement instead
            orig = coverage(w, h, glyphs[(k, w, h)])
            ink, hd_ink = sum(orig.getdata()) * 16, sum(hd.getdata())
            if ink and not 0.75 <= hd_ink / ink <= 1.33:
                hd = orig.resize((w * 4, h * 4), Image.BICUBIC).point(
                    lambda v: int(255 * min(1.0, max(0.0, (v / 255 - 0.25) / 0.5)) ** 0.8))
                fallback += 1
            entries.append((k, w, h, len(blob)))
            blob += hd.tobytes()
    with open(out, "wb") as o:
        o.write(b"CHDF" + struct.pack("<II", 1, len(entries)))
        for k, w, h, off in entries:
            o.write(struct.pack("<QHHI", k, w, h, off))
        o.write(blob)
    print("wrote %s: %d glyphs (%d enlarged instead of upscaled), %.1f MB" % (out, len(entries), fallback, os.path.getsize(out) / 2**20))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
