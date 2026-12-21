"""Particles in a .pkx: the animation keys that start a model's effects, and the effects' place after its DAT.

A Battle Revolution model's own effects (pbrfx.py) take the place a GameCube model's GPT1 has: after the DAT, header
+0x04 their size. Its animations start, stop, hide and show them with particle keys, as a GameCube model's start its
particles: a FObj of type 0x28 on a joint's animation, whose keys' values the game passes to its particle hook
(gsParticlePtclHook; the port's player takes those of a Battle Revolution model's effects, port_src/pbrfx_core.inc).
Until version 18 the converter gave PBR models the GameCube games' own effects from the player's disc and Charmander's
GameCube flame where those had none; from version 19 they have Battle Revolution's own, and need no disc.
"""
import struct

PTCL = 0x28   # a FObj's type for particle keys


def _u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def _align(n):
    return (n + 31) & ~31


def encode(keys):
    """(start frame, the FObj's bytes) for keys (frame, value) in frame order, as the GameCube models write them."""
    out = bytearray()
    frames = [round(f) for f, _ in keys]
    n = len(keys) - 1
    out.append(0x06 | (n & 7) << 4 | (0x80 if n > 7 else 0))
    n >>= 3
    while n:
        out.append((n & 0x7F) | (0x80 if n > 0x7F else 0))
        n >>= 7
    for i, (_, value) in enumerate(keys):
        out += struct.pack('<I', value)
        wait = frames[i + 1] - frames[i] if i + 1 < len(keys) else 0
        while True:
            out.append((wait & 0x7F) | (0x80 if wait > 0x7F else 0))
            wait >>= 7
            if not wait:
                break
    return float(-frames[0]), bytes(out)


def with_gpt1(pkx, gpt1):
    """A Colosseum .pkx with a GPT1, or a Battle Revolution model's effects (pbrfx.blob), put in after its DAT (header
    +0x04 its size)."""
    if not gpt1:
        return pkx
    dat = _u32(pkx, 0)
    at = 0x40 + _align(dat)
    padded = gpt1 + b'\0' * (_align(len(gpt1)) - len(gpt1))
    out = bytearray(pkx[:at]) + padded + pkx[at:]
    struct.pack_into('>I', out, 4, len(gpt1))
    return bytes(out)
