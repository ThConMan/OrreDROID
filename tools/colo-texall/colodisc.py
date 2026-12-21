"""Pokemon Colosseum (GC6E01) and Pokemon XD (GXXE01) disc reading for texture work: the disc's
files, FSYS archives (LZSS-compressed entries) and the textures inside HSD .dat files, named as
the PC port and Dolphin look them up (tex1_<w>x<h>[_m]_<hash>[_<tlut hash>]_<fmt>)."""
import ctypes
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_lz = ctypes.CDLL(os.path.join(HERE, "lzss.so"))
_lz.lzss.restype = ctypes.c_size_t
_lz.lzss.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t]

sys.path.insert(0, os.path.expanduser("~/sms-hd-texture-extras/tools"))
import gcdisc  # noqa: E402  (texture_name, level_bytes, palette_range; XXH64 in C)

FORMATS = {0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 14}


def disc_files(iso):
    """{name: (offset, size)} of the files on the disc (flat: both games keep them in the root)."""
    f = open(iso, "rb")
    h = f.read(0x440)
    fo, fs = struct.unpack(">II", h[0x424:0x42C])
    f.seek(fo)
    fst = f.read(fs)
    n = struct.unpack(">I", fst[8:12])[0]
    st = n * 12
    out = {}
    for i in range(1, n):
        w0, a, b = struct.unpack(">III", fst[i * 12:i * 12 + 12])
        o = st + (w0 & 0xFFFFFF)
        name = fst[o:fst.index(b"\0", o)].decode("shift_jis")
        if not w0 >> 24:
            out[name] = (a, b)
    return out


def lzss(buf):
    if buf[:4] != b"LZSS":
        return buf
    size = struct.unpack(">I", buf[4:8])[0]
    out = ctypes.create_string_buffer(size)
    n = _lz.lzss(buf[16:], len(buf) - 16, out, size)
    return out.raw[:n]


def fsys_entries(d):
    """(name, type, data) of every entry of an FSYS archive, decompressed."""
    if d[:4] != b"FSYS":
        return
    be = lambda o: struct.unpack(">I", d[o:o + 4])[0]
    count = be(0x0C)
    table = be(0x18)
    lst = be(table)
    for k in range(count):
        e = be(lst + 4 * k)
        off, usize, flags, csize, typ, nameoff = be(e + 4), be(e + 8), be(e + 12), be(e + 20), be(e + 32), be(e + 36)
        name = d[nameoff:d.index(b"\0", nameoff)].decode("shift_jis", "replace") if nameoff < len(d) else ""
        raw = d[off:off + (csize if flags & 0x80000000 else usize)]
        yield name, typ, (lzss(raw) if flags & 0x80000000 else raw)


def hsd_textures(d, wrap_out=None):
    """(fmt, w, h, mipmapped, image bytes (level 0), tlut bytes, tlut fmt) of the textures of an
    HSD .dat file, found through its relocation table: every image descriptor is a relocated
    pointer to image data followed by a plausible size and format. With wrap_out set, each
    tuple ends with the set of (wrap_s, wrap_t) the file's texture objects sample it with."""
    if len(d) < 0x20:
        return []
    fsize, dsize, nreloc = struct.unpack(">III", d[:12])
    if fsize != len(d) or dsize + 0x20 > fsize or 0x20 + dsize + nreloc * 4 > fsize:
        return []
    data = d[0x20:0x20 + dsize]
    relocs = struct.unpack(">%dI" % nreloc, d[0x20 + dsize:0x20 + dsize + nreloc * 4])
    slots = set(relocs)
    be32 = lambda o: struct.unpack(">I", data[o:o + 4])[0]
    found = {}
    for p in relocs:
        if p + 0x18 > dsize:
            continue
        img = be32(p)
        w, h = struct.unpack(">HH", data[p + 4:p + 8])
        fmt, mip = be32(p + 8), be32(p + 12)
        if fmt not in FORMATS or not (1 <= w <= 1024 and 1 <= h <= 1024) or mip > 11:
            continue
        size = gcdisc.level_bytes(fmt, w, h)
        if img + size > dsize:
            continue
        found[p] = (fmt, w, h, bool(mip), data[img:img + size])
    # palettes: a texture object points at its image descriptor and, in the next word, at its
    # palette descriptor (table pointer, format, name, entry count)
    tluts = {}
    for q in relocs:
        if q + 8 > dsize or (q + 4) not in slots:
            continue
        p = be32(q)
        if p not in found or found[p][0] not in (8, 9, 10):
            continue
        t = be32(q + 4)
        if t + 0x10 > dsize or t not in slots:
            continue
        tab, tfmt = be32(t), be32(t + 4)
        n = struct.unpack(">H", data[t + 12:t + 14])[0]
        if tfmt <= 2 and 1 <= n <= 16384 and tab + 2 * n <= dsize:
            tluts[p] = (data[tab:tab + 2 * n], tfmt)
    # how each image is sampled: the wrap modes (0 clamp, 1 repeat, 2 mirror) of the texture
    # objects that point at it (HSD_TObjDesc: id 0x08, source 0x0C, wrap_s 0x34, wrap_t 0x38,
    # image descriptor 0x4C). An image only a texture animation names has none here.
    wraps = {}
    for q in relocs:
        t0 = q - 0x4C
        if t0 < 0 or q + 4 > dsize:
            continue
        p = be32(q)
        if p not in found:
            continue
        ws, wt, tid, src = be32(t0 + 0x34), be32(t0 + 0x38), be32(t0 + 0x08), be32(t0 + 0x0C)
        if ws <= 2 and wt <= 2 and tid <= 7 and src <= 20:
            wraps.setdefault(p, set()).add((ws, wt))
    # texture animations (HSD_TexAnim: id 0x04, image table 0x0C, palette table 0x10, image
    # count 0x14) swap their frames into a texture object: the frames are sampled as it is. A
    # table whose frames no texture object names takes the wraps of the file's texture objects
    # with that id whose image has the frames' size and format.
    by_id = {}
    for q in relocs:
        t0 = q - 0x4C
        if t0 >= 0 and q + 4 <= dsize and be32(q) in wraps:
            tid = be32(t0 + 0x08)
            if tid <= 7:
                f = found[be32(q)]
                by_id.setdefault((tid, f[0], f[1], f[2]), set()).update(wraps[be32(q)])
    for q in relocs:
        x = q - 0x0C
        if x < 0 or x + 0x18 > dsize or q + 4 > dsize:
            continue
        tid, table, n = be32(x + 0x04), be32(q), struct.unpack(">H", data[x + 0x14:x + 0x16])[0]
        if tid > 7 or not 0 < n <= 256 or table + 4 * n > dsize:
            continue
        frames = [be32(table + 4 * i) for i in range(n) if (table + 4 * i) in slots]
        if len(frames) != n or not all(f in found for f in frames):
            continue
        known = set().union(*(wraps.get(f, set()) for f in frames))
        if not known:
            f0 = found[frames[0]]
            known = by_id.get((tid, f0[0], f0[1], f0[2]), set())
        for f in frames:
            if f not in wraps and known:
                wraps[f] = set(known)
    out = []
    for p, (fmt, w, h, mip, img) in found.items():
        pal, tfmt = tluts.get(p, (b"", 0))
        if fmt in (8, 9, 10) and not pal:
            continue  # a palette texture whose palette was not found: cannot be named or decoded
        out.append((fmt, w, h, mip, img, pal, tfmt) if wrap_out is None else
                   (fmt, w, h, mip, img, pal, tfmt, frozenset(wraps.get(p, ()))))
    return out


GTX_FORMAT = {0x90: 5, 0x45: 6, 0xB0: 14}   # byte 0x0B of a type-9 texture's 0x80-byte header
GTX_BY_BPP = {32: 6, 16: 5, 4: 14}
# Codes only XD's discs use, as its GStexture reads them (_textureGetGXFormat): I4, IA4, I8, IA8
# and the colour-indexed C4, C8 and C14X2, whose palette (RGB5A3 and so on, by the word at 0x0C)
# the header's word at 0x48 points at
GTX_XD_FORMAT = {0x40: 0, 0x41: 2, 0x42: 1, 0x43: 3}
GTX_CI = {0x00: (8, 16), 0x01: (9, 256), 0x30: (10, 1024)}   # code: (GX format, palette entries)
GTX_TLUT = {1: 0, 2: 1, 3: 2}   # palette format word: GX_TL_IA8, GX_TL_RGB565, GX_TL_RGB5A3


def gtx_texture(d):
    """A standalone texture (FSYS type 9): 0x80-byte header (width, height, bits per pixel at 4,
    mip levels at 5, format code at 0x0B, palette format at 0x0C, the image's offset at 0x28 and
    the palette's at 0x48), then the image. Colosseum's are all direct colour; XD adds the codes
    in GTX_XD_FORMAT and GTX_CI (the trainers' faces and most battle and PDA panels are C8)."""
    if len(d) < 0x80:
        return []
    w, h = struct.unpack(">HH", d[:4])
    if not (1 <= w <= 1024 and 1 <= h <= 1024):
        return []
    code, tlut_fmt, img_at, tlut_at = d[0x0B], *struct.unpack(">I", d[0x0C:0x10]), \
        *struct.unpack(">I", d[0x28:0x2C]), *struct.unpack(">I", d[0x48:0x4C])
    pal, tf = b"", 0
    if code in GTX_CI and tlut_at and code not in GTX_FORMAT:
        fmt, entries = GTX_CI[code]
        if tlut_fmt not in GTX_TLUT or tlut_at + 2 * entries > len(d):
            return []
        pal, tf = d[tlut_at:tlut_at + 2 * entries], GTX_TLUT[tlut_fmt]
    else:
        fmt = GTX_FORMAT.get(code, GTX_XD_FORMAT.get(code, GTX_BY_BPP.get(d[4])))
        if fmt is None:
            return []
    at = img_at if code in GTX_CI or code in GTX_XD_FORMAT else 0x80
    if not 0x80 <= at < len(d):
        at = 0x80
    n = gcdisc.level_bytes(fmt, w, h)
    if at + n > len(d):
        return []
    return [(fmt, w, h, d[5] > 1, d[at:at + n], pal, tf)]


def gtx_embedded(d):
    """The standalone-texture headers (as gtx_texture reads them) inside XD's 2D animations (FSYS
    type 24: the title screen's pieces, battle disc and PDA panels), its Pokemon menu icons (type
    25, poke_dance.fsys) and its lens flares (type 17), found by their shape: a plausible size,
    bits per pixel and mip count, a known format code and the image at 0x80."""
    codes = set(GTX_FORMAT) | set(GTX_XD_FORMAT) | set(GTX_CI)
    out = []
    for p in range(0, len(d) - 0x80, 4):
        w, h = struct.unpack(">HH", d[p:p + 4])
        if not (1 <= w <= 1024 and 1 <= h <= 1024) or d[p + 4] not in (4, 8, 16, 32) or not 1 <= d[p + 5] <= 8:
            continue
        if d[p + 8:p + 0x0B] != b"\0\0\0" or d[p + 0x0B] not in codes or d[p + 0x28:p + 0x2C] != b"\0\0\0\x80":
            continue
        out += gtx_texture(d[p:])
    return out


def pkx_model(d):
    """(model, particle bank) of a Pokemon or trainer model file (FSYS type 15): Colosseum's HSD
    file follows a 0x40-byte header. XD's (ModelSequence::Load: type 0xC at 0x1A) follows a 0x84-
    byte header, 0xD0 bytes for each of its animations (count at 0x10) and, when the word at 8
    gives its size, a particle bank (GPT1), each part starting on 32 bytes; the model's size is
    the word at 0."""
    be = lambda o: struct.unpack(">I", d[o:o + 4])[0]
    if len(d) > 0x84 and struct.unpack(">H", d[0x1A:0x1C])[0] == 0xC and be(0):
        at = (0x84 + be(0x10) * 0xD0 + 0x1F) & ~0x1F
        gpt = b""
        if be(8):
            gpt = d[at:at + be(8)]
            at += (be(8) + 0x1F) & ~0x1F
        if at + be(0) <= len(d) and be(at) == be(0):
            return d[at:at + be(0)], gpt
    if len(d) > 0x60:
        return d[0x40:0x40 + be(0x40)], b""
    return b"", b""


def gpt1_textures(d, base=0):
    """The textures of a particle bank (GPT1) at d[base:]: the table at base + word 2 is a count
    and table-relative offsets of entries (frames, format, 0, width, height, 0, frame offsets)."""
    be = lambda o: struct.unpack(">I", d[o:o + 4])[0]
    if d[base:base + 4] != b"GPT1" or base + 16 > len(d):
        return []
    t = base + be(base + 8)
    if t + 4 > len(d):
        return []
    n = be(t)
    if not 0 < n < 4096 or t + 4 + 4 * n > len(d):
        return []
    out = []
    for i in range(n):
        e = t + be(t + 4 + 4 * i)
        if e + 0x18 > len(d):
            continue
        frames, fmt, _, w, h = be(e), be(e + 4), be(e + 8), be(e + 12), be(e + 16)
        if fmt not in FORMATS or fmt in (8, 9, 10) or not (1 <= w <= 1024 and 1 <= h <= 1024) or not 0 < frames < 256:
            continue
        size = gcdisc.level_bytes(fmt, w, h)
        for k in range(frames):
            if e + 0x18 + 4 * k + 4 > len(d):
                break
            o = t + be(e + 0x18 + 4 * k)
            if o + size <= len(d):
                out.append((fmt, w, h, False, d[o:o + size], b"", 0))
    return out


def embedded_hsd(d, start=0, wrap_out=None):
    """HSD files inside d (Pokemon models after a 0x40-byte header, move effects' models)."""
    out = []
    for k in range(start, len(d) - 0x20, 4):
        fs, ds, nr, nroot = struct.unpack(">IIII", d[k:k + 16])
        if 0x40 <= fs <= len(d) - k and 0 < ds and ds + 0x20 + nr * 4 <= fs and 0 < nroot < 256 and nr < 1000000:
            out += hsd_textures(d[k:k + fs], wrap_out)
    return out


def textures_in(typ, d):
    """Every texture of an FSYS entry of the given type, each with how to pad it for upscaling:
    "world" (a room's own map model: walls, floors, ground, its signs), "model" (any other 3D
    texture: people, Pokemon, props), both padded as they wrap (see textures_with_wrap), or "ui"
    (a clear border: menus, particles)."""
    tag = lambda ts, kind: [t + (kind,) for t in ts]
    if typ in (1, 2):
        return tag(hsd_textures(d), "world" if typ == 1 else "model")
    if typ == 9:
        return tag(gtx_texture(d), "ui")
    if typ in (17, 24, 25):
        return tag(gtx_embedded(d), "ui")
    if typ == 15:
        model, gpt = pkx_model(d)
        return tag(hsd_textures(model), "model") + tag(gpt1_textures(gpt), "ui")
    if typ in (10, 18):
        return tag(gpt1_textures(d), "ui")
    out = []
    pos = d.find(b"GPT1")
    while pos >= 0:
        if pos % 4 == 0:
            out += tag(gpt1_textures(d, pos), "ui")
        pos = d.find(b"GPT1", pos + 4)
    if typ == 16:
        out += tag(embedded_hsd(d), "model")
    return out


def textures_with_wrap(typ, d):
    """textures_in, each texture with the set of (wrap_s, wrap_t) its HSD texture objects use
    (empty for an image no texture object names, and for every non-HSD texture)."""
    tag = lambda ts, kind: [t[:7] + (kind, t[7]) for t in ts]
    if typ in (1, 2):
        return tag(hsd_textures(d, True), "world" if typ == 1 else "model")
    if typ == 15:
        model, gpt = pkx_model(d)
        return tag(hsd_textures(model, True), "model") + [t + ("ui", frozenset()) for t in gpt1_textures(gpt)]
    out = [t + (frozenset(),) for t in textures_in(typ, d) if t[7] == "ui"]
    if typ == 16:
        out += tag(embedded_hsd(d, 0, True), "model")
    return out


_lz.gxdecode.restype = ctypes.c_int


def decode(fmt, w, h, img, pal=b"", tf=0):
    """The texture as a PIL RGBA image."""
    from PIL import Image
    if fmt in (8, 9, 10):
        pal = pal + b"\0" * max(0, 2 * 16384 - len(pal))
    out = ctypes.create_string_buffer(w * h * 4)
    if not _lz.gxdecode(fmt, w, h, img, pal or None, tf, out):
        return None
    return Image.frombuffer("RGBA", (w, h), out.raw, "raw", "RGBA", 0, 1)


def name(fmt, w, h, img, pal=b"", mip=False):
    return gcdisc.texture_name(fmt, w, h, img, pal, mip)
