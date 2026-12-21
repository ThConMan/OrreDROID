"""Genius Sonority FSYS archives (Colosseum, XD and Battle Revolution): their entries, unpacked."""
import struct

COMPRESSED = 0x80000000


def lzss(data):
    """The game's LZSS: a 4096-byte window starting at 0xFEE, flag bits lowest first (1 a literal byte, 0 a
    12-bit offset and 4-bit length plus 3). `data` starts with its 16-byte LZSS header."""
    if data[:4] != b'LZSS':
        return bytes(data)
    size = struct.unpack_from('>I', data, 4)[0]
    out = bytearray(size)
    ring = bytearray(4096)
    src, dst, r = 16, 0, 0xFEE
    n = len(data)
    while src < n and dst < size:
        flags = data[src]
        src += 1
        if flags == 0xFF and src + 8 <= n and dst + 8 <= size:
            chunk = data[src:src + 8]
            out[dst:dst + 8] = chunk
            if r <= 4088:
                ring[r:r + 8] = chunk
                r = (r + 8) & 0xFFF
            else:
                first = 4096 - r
                ring[r:4096] = chunk[:first]
                ring[0:8 - first] = chunk[first:]
                r = 8 - first
            src += 8
            dst += 8
            continue
        bit = 1
        while bit < 256 and src < n and dst < size:
            if flags & bit:
                c = data[src]
                src += 1
                out[dst] = c
                dst += 1
                ring[r] = c
                r = (r + 1) & 0xFFF
            else:
                if src + 1 >= n:
                    src = n
                    break
                lo = data[src]
                hi = data[src + 1]
                src += 2
                off = lo | ((hi & 0xF0) << 4)
                length = (hi & 0x0F) + 3
                if dst + length <= size and off + length <= 4096 and r + length <= 4096 and ((r - off) & 0xFFF) >= length:
                    chunk = ring[off:off + length]
                    out[dst:dst + length] = chunk
                    ring[r:r + length] = chunk
                    dst += length
                    r = (r + length) & 0xFFF
                else:
                    if dst + length > size:
                        length = size - dst
                    for _ in range(length):
                        c = ring[off]
                        off = (off + 1) & 0xFFF
                        out[dst] = c
                        dst += 1
                        ring[r] = c
                        r = (r + 1) & 0xFFF
            bit <<= 1
    return bytes(out[:dst])


class Entry:
    def __init__(self, archive, record):
        self.id, self.offset, self.size, self.flags = struct.unpack_from('>IIII', archive, record)
        self.stored_size = struct.unpack_from('>I', archive, record + 0x14)[0]
        self.type = struct.unpack_from('>I', archive, record + 0x20)[0]
        self._archive = archive

    def data(self):
        if self.flags & COMPRESSED:
            return lzss(self._archive[self.offset:self.offset + self.stored_size])
        return bytes(self._archive[self.offset:self.offset + self.size])


def entries(archive):
    """Every entry of an archive, in its order."""
    if archive[:4] != b'FSYS':
        raise ValueError('not an FSYS archive')
    count = struct.unpack_from('>I', archive, 0x0C)[0]
    table = struct.unpack_from('>I', archive, 0x18)[0]
    listed = struct.unpack_from('>I', archive, table)[0]
    return [Entry(archive, struct.unpack_from('>I', archive, listed + i * 4)[0]) for i in range(count)]
