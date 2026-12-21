"""Battle Revolution's own fire, gas and sparkles for its models, as the game's port plays them (port_src/pbrfx_core.inc,
in Colosseum through port_src/pbrfx.c and in XD through port_src/xd/pbrfx.c).

PBR draws these from emitter nodes in the model (node kind 7): each has a particle file at +0x34 (magic 0x01F056DA,
version 0x30009), a tree of emitters and particle quads that PBR's "pe" engine plays from the node. Neither GameCube
game reads that format, so the port has a player of its own for it, and the model takes the files as they are:

    'PBRX', u32 version (1), u32 how many files, then for each: u32 the joint (the model's bone index, the JObj
    tree's depth-first order), u32 the file's offset from 'PBRX', u32 its size; the files follow, each at a
    multiple of 32 bytes.

That goes in the .pkx where a GameCube model's particles (a GPT1) go, after its DAT (header +0x04 its size). Each
file is copied from the model with what it refers to (its entries, their curves, its textures): the offsets in it
are from its own start, so it reads the same. A texture whose image doesn't fall on 32 bytes from the file's
start (GX reads textures from 32-byte boundaries) gets a copy of its image at the end of the file.
The format, and how PBR plays it, is in the port's docs/pbr-particles.md.
"""
import struct

MAGIC = 0x01F056DA
VERSION = 0x00030009
EMITTER_CURVES = [0x14, 0xBC, 0xC0, 0xC4, 0xD4, 0xD8, 0xDC, 0xEC, 0xF0, 0xF4, 0x110, 0x114, 0x118, 0x128, 0x12C,
                  0x130, 0x138, 0x144, 0x148, 0x14C, 0x150, 0x154]
PARTICLE_CURVES = [0x14, 0x18, 0x3C, 0x48]
EMITTER_COLOURS = [0x134]
PARTICLE_COLOURS = [0x40, 0x44]
SIZES = {0: 0x158, 1: 0x5C}    # an emitter's definition, a particle's


def _u32(d, o):
    return struct.unpack_from('>I', d, o)[0]


def _u16(d, o):
    return struct.unpack_from('>H', d, o)[0]


# GS format -> (bits a texel, tile width, tile height): I4, IA4, I8, IA8, RGB565, RGBA8, RGB5A3, CMPR, C4, C8
TILES = {0x40: (4, 8, 8), 0x41: (8, 8, 4), 0x42: (8, 8, 4), 0x43: (16, 4, 4), 0x44: (16, 4, 4), 0x45: (32, 4, 4),
         0x90: (16, 4, 4), 0xB0: (4, 8, 8), 0x00: (4, 8, 8), 0x01: (8, 8, 4)}


def image_size(d, t):
    """The bytes of a texture's image (all its mip levels: +0x05 how many), from its size and format: its header's
    own size field (+0x4C) is 0 in the particle files."""
    w, h, mips, fmt = _u16(d, t), _u16(d, t + 2), max(d[t + 5], 1), _u32(d, t + 8)
    bits, tw, th = TILES.get(fmt, (32, 4, 4))
    size = 0
    for _ in range(mips):
        size += ((w + tw - 1) // tw * tw) * ((h + th - 1) // th * th) * bits // 8
        w, h = max(w // 2, 1), max(h // 2, 1)
    return max(size, _u32(d, t + 0x4C))


def extent(d, at):
    """How many bytes of d from at the particle file there takes, and its textures' headers (offsets in it)."""
    if _u32(d, at) != MAGIC or _u32(d, at + 4) != VERSION:
        return 0, []
    count, resources = _u16(d, at + 8), _u16(d, at + 0x0A)
    end = 0x10 + 12 * resources + 16 * count
    textures = []

    def scalar(o):
        nonlocal end
        if o:
            n = d[at + o + 1]
            m = max(n - 1, 0)
            end = max(end, o + 0x0C + 4 * (n + 4 * m))

    def colour(o):
        nonlocal end
        if o:
            n = d[at + o]
            end = max(end, o + 0x0C + 8 * n + 4 * max(n - 1, 0))

    def texture(o):
        nonlocal end
        textures.append(o)
        end = max(end, o + 0x50, o + _u32(d, at + o + 0x28) + image_size(d, at + o))

    for i in range(resources):
        q = at + 0x10 + 12 * i
        kind, o = _u32(d, q + 4), _u32(d, q + 8)
        if kind == 0:
            texture(o)
        elif kind == 2:
            n = _u32(d, at + o)
            end = max(end, o + 4 + 4 * n)
            for k in range(n):
                texture(_u32(d, at + o + 4 + 4 * k))
    base = at + 0x10 + 12 * resources
    for i in range(count):
        kind, o = struct.unpack_from('>iI', d, base + 16 * i + 4)
        end = max(end, o + SIZES.get(kind, 0))
        for c in (EMITTER_CURVES if kind == 0 else PARTICLE_CURVES if kind == 1 else []):
            scalar(_u32(d, at + o + c))
        # (a particle's second colour only with two_colours, flag 0x02000000: without it +0x44 holds anything)
        colours = EMITTER_COLOURS if kind == 0 else [] if kind != 1 else \
            PARTICLE_COLOURS if _u32(d, at + o) & 0x02000000 else PARTICLE_COLOURS[:1]
        for c in colours:
            colour(_u32(d, at + o + c))
    return end, textures


def copy(d, at):
    """The particle file at d[at:] as bytes of its own, its textures' images on 32 bytes from its start."""
    size, textures = extent(d, at)
    if not size:
        return None
    out = bytearray(d[at:at + size])
    for t in textures:
        image, n = _u32(out, t + 0x28), image_size(d, at + t)
        if (t + image) % 32:
            out += b'\0' * (-len(out) % 32)
            moved = len(out)
            out += d[at + t + image:at + t + image + n]
            struct.pack_into('>I', out, t + 0x28, moved - t)
    return bytes(out + b'\0' * (-len(out) % 32))


def blob(files):
    """The model's 'PBRX' section from [(joint, particle file bytes)], or None for none."""
    files = [(j, f) for j, f in files if f]
    if not files:
        return None
    head = 12 + 12 * len(files)
    head += -head % 32
    out = bytearray(struct.pack('>4sII', b'PBRX', 1, len(files)))
    body, at = bytearray(), head
    for joint, f in files:
        out += struct.pack('>III', joint, at + len(body), len(f))
        body += f + b'\0' * (-len(f) % 32)
    return bytes(out + b'\0' * (head - len(out)) + body)


START, STOP, HIDE, SHOW = 1, 2, 4, 8


def keys(action, emitters, visible, frames, fps):
    """{bone: [(frame, value)]}: particle keys (FObj type 0x28, the value what << 6) on each emitter's bone for one PBR
    action, which the port plays (port_src/pbrfx_core.inc, colo_pbrfx_key): what PBR does with its effects as the action
    starts (main.dol 0x801F997C), at each list entry's delay: START (a looping effect that is going goes on), STOP
    (ends a looping one's emission, a one-shot one at once); and HIDE and SHOW where the node's visibility channel
    changes, and at the action's start (its particles go on unseen while it's hidden, 0x801F8868). Fires start in every
    action at 0 and never stop; Koffing's gas holes puff and hide at their delays; Torkoal smokes when hit.
    action: sdr's action ('starts', 'stops'); emitters: {node index: bone}; visible: {node index: [0/1 a frame]} for
    the nodes with a visibility channel in this action."""
    last = frames - 1
    out = {}
    for node, bone in emitters.items():
        events = {}
        for delay, n in action['starts']:
            if n == node:
                f = min(last, max(0, int(round(delay * fps))))
                events[f] = events.get(f, 0) | START
        for delay, n in action['stops']:
            if n == node:
                f = min(last, max(0, int(round(delay * fps))))
                events[f] = events.get(f, 0) | STOP
        shown = visible.get(node)
        if shown:
            for f, v in enumerate(shown):
                if f == 0 or v != shown[f - 1]:
                    events[f] = events.get(f, 0) | (SHOW if v else HIDE)
        if events:
            out[bone] = sorted((float(f), what << 6) for f, what in events.items())
    return out
