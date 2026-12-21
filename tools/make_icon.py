#!/usr/bin/env python3
"""Make the Windows executable's icon from the game's own memory card icon (Espeon and Umbreon):
the first frame of the animated 32x32 icon the game writes with its save file, which main.dol
keeps (at 0x802758E8, after the 96x32 banner). Nothing of the game is in the repository: the
icon is read from your main.dol when the port is linked.

usage: make_icon.py MAIN.DOL OUT.ico      (exit status 1, and no file, if the DOL is not GC6E01's)
"""
import struct, sys, zlib

ICON_BLOCK = 0x802758E8          # banner (RGB5A3 96x32), 8 icons (CI8 32x32), their shared TLUT
BLOCK_SIZE = 96 * 32 * 2 + 8 * 32 * 32 + 512
BLOCK_CRC = 0xF20A5227


def rgb5a3(v):
    if v & 0x8000:
        r, g, b = (v >> 10) & 31, (v >> 5) & 31, v & 31
        return (r * 255 // 31, g * 255 // 31, b * 255 // 31, 255)
    a, r, g, b = (v >> 12) & 7, (v >> 8) & 15, (v >> 4) & 15, v & 15
    return (r * 17, g * 17, b * 17, a * 255 // 7)


def icon_rgba(block):
    """the first icon frame, 32x32 RGBA rows"""
    icons = 96 * 32 * 2
    tlut = icons + 8 * 1024
    pal = [rgb5a3(struct.unpack_from('>H', block, tlut + 2 * k)[0]) for k in range(256)]
    px = [[None] * 32 for _ in range(32)]
    i = icons
    for ty in range(0, 32, 4):           # CI8: 8x4 tiles
        for tx in range(0, 32, 8):
            for y in range(4):
                for x in range(8):
                    px[ty + y][tx + x] = pal[block[i]]; i += 1
    return px


def scaled(px, n):
    """n x n: nearest pixel when growing (pixel art stays sharp), the average when shrinking"""
    s = len(px)
    if n >= s:
        return [[px[y * s // n][x * s // n] for x in range(n)] for y in range(n)]
    f = s // n
    out = []
    for y in range(n):
        row = []
        for x in range(n):
            cells = [px[y * f + j][x * f + i] for j in range(f) for i in range(f)]
            a = sum(c[3] for c in cells)
            rgb = tuple(sum(c[k] * c[3] for c in cells) // a if a else 0 for k in range(3))
            row.append(rgb + (a // len(cells),))
        out.append(row)
    return out


def png(px):
    h, w = len(px), len(px[0])
    raw = b''.join(b'\0' + bytes(c for p in row for c in p) for row in px)
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b'')


def read_block(dol_path):
    dol = open(dol_path, 'rb').read()
    offs = struct.unpack('>18I', dol[:72]); addrs = struct.unpack('>18I', dol[0x48:0x90]); sizes = struct.unpack('>18I', dol[0x90:0xD8])
    for o, a, s in zip(offs, addrs, sizes):
        if s and a <= ICON_BLOCK < a + s:
            block = dol[o + ICON_BLOCK - a:o + ICON_BLOCK - a + BLOCK_SIZE]
            if len(block) == BLOCK_SIZE and zlib.crc32(block) == BLOCK_CRC:
                return block
    return None


def main():
    if len(sys.argv) != 3: sys.exit(__doc__)
    block = read_block(sys.argv[1])
    if block is None:
        sys.stderr.write('make_icon: %s is not GC6E01\'s main.dol: no icon\n' % sys.argv[1]); sys.exit(1)
    px = icon_rgba(block)
    images = [png(scaled(px, n)) for n in (16, 32, 48, 64, 128, 256)]
    sizes = (16, 32, 48, 64, 128, 256)
    head = struct.pack('<HHH', 0, 1, len(images))
    off = 6 + 16 * len(images)
    dirs, data = b'', b''
    for n, im in zip(sizes, images):     # PNG-compressed entries (Windows Vista and later)
        dirs += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(im), off + len(data))
        data += im
    open(sys.argv[2], 'wb').write(head + dirs + data)


if __name__ == '__main__':
    main()
