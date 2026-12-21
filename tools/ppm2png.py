#!/usr/bin/env python3
"""ppm2png.py IN.ppm... : write IN.png next to each (sms_gx frame dumps)."""
import re, struct, sys, zlib
def load(src):
    d = open(src, 'rb').read()
    m = re.match(rb'P6\s+(\d+)\s+(\d+)\s+(\d+)\s', d)
    w, h = int(m.group(1)), int(m.group(2))
    return w, h, d[m.end():m.end() + w * h * 3]
if __name__ == '__main__':
    for src in sys.argv[1:]:
        w, h, pix = load(src)
        raw = b''.join(b'\0' + pix[y * w * 3:(y + 1) * w * 3] for y in range(h))
        def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
        open(src[:-4] + '.png', 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
