#!/usr/bin/env python3
"""Extract a GameCube disc image (GCM/ISO): sys/main.dol, sys/boot.bin, sys/bi2.bin, sys/apploader.img, sys/fst.bin and files/."""
import os, struct, sys
iso, out = sys.argv[1], sys.argv[2]
f = open(iso, 'rb')
def rd(off, n): f.seek(off); return f.read(n)
hdr = rd(0, 0x440)
dol_off, fst_off, fst_size = struct.unpack('>III', hdr[0x420:0x42C])
os.makedirs(f'{out}/sys', exist_ok=True)
open(f'{out}/sys/boot.bin', 'wb').write(hdr)
open(f'{out}/sys/bi2.bin', 'wb').write(rd(0x440, 0x2000))
al = rd(0x2440, 0x20); al_size = struct.unpack('>I', al[0x14:0x18])[0] + struct.unpack('>I', al[0x18:0x1C])[0]
open(f'{out}/sys/apploader.img', 'wb').write(rd(0x2440, 0x20 + al_size))
d = rd(dol_off, 0x100)
offs = struct.unpack('>18I', d[:72]); sizes = struct.unpack('>18I', d[0x90:0xD8])
open(f'{out}/sys/main.dol', 'wb').write(rd(dol_off, max(o + s for o, s in zip(offs, sizes) if s)))
fst = rd(fst_off, fst_size); open(f'{out}/sys/fst.bin', 'wb').write(fst)
n = struct.unpack('>I', fst[8:12])[0]; strtab = n * 12
def name(i):
    o = strtab + (struct.unpack('>I', fst[i*12:i*12+4])[0] & 0xFFFFFF)
    return fst[o:fst.index(b'\0', o)].decode('shift_jis')
def walk(i, end, path):
    while i < end:
        w0, a, b = struct.unpack('>III', fst[i*12:i*12+12])
        p = os.path.join(path, name(i))
        if w0 >> 24:
            os.makedirs(p, exist_ok=True); walk(i + 1, b, p); i = b
        else:
            with open(p, 'wb') as o:
                f.seek(a); left = b
                while left: c = f.read(min(left, 1 << 22)); o.write(c); left -= len(c)
            i += 1
os.makedirs(f'{out}/files', exist_ok=True); walk(1, n, f'{out}/files')
print('entries', n)
