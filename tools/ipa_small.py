#!/usr/bin/env python3
"""Pack a built app tighter, for a chat that takes files up to 30 MiB: ipa_small.py IN.ipa OUT.ipa
7-Zip makes each file's deflate stream; names, order and Unix modes stay as the Mac wrote them. What is in the app doesn't change."""
import os, struct, subprocess, sys, tempfile, zipfile
src, out = sys.argv[1:3]
SEVEN = r'C:\Program Files\7-Zip\7z.exe' if os.name == 'nt' else '7z'
z = zipfile.ZipFile(src)
with tempfile.TemporaryDirectory() as tmp:
    files = [i for i in z.infolist() if not i.is_dir()]
    for n, i in enumerate(files): open('%s/%d' % (tmp, n), 'wb').write(z.read(i))   # (numbers: no path is too long, no name differs only in case)
    subprocess.run([SEVEN, 'a', '-tzip', '-mx=9', '-mfb=258', '-mpass=15', '-bso0', '-bsp0', 'small.zip'] + ['.'], cwd=tmp, check=True)
    small = zipfile.ZipFile(tmp + '/small.zip')
    number = {i.filename: n for n, i in enumerate(files)}
    with open(out, 'wb') as f, open(tmp + '/small.zip', 'rb') as s:
        central = b''
        for i in z.infolist():
            data, method = b'', 0
            if i.filename in number:
                j = small.getinfo(str(number[i.filename]))
                assert (j.CRC, j.file_size) == (i.CRC, i.file_size)
                s.seek(j.header_offset + 26); skip = sum(struct.unpack('<HH', s.read(4)))
                s.seek(skip, 1); data, method = s.read(j.compress_size), j.compress_type
            name = i.filename.encode(); flags = 0x800 if not i.filename.isascii() else 0
            d = i.date_time; when = (d[3] << 11 | d[4] << 5 | d[5] // 2, (d[0] - 1980) << 9 | d[1] << 5 | d[2])
            common = struct.pack('<HHHHHIIIHH', 20, flags, method, *when, i.CRC, len(data), i.file_size, len(name), 0)
            central += b'PK\1\2' + struct.pack('<H', i.create_system << 8 | 30) + common + struct.pack('<HHHII', 0, 0, 0, i.external_attr, f.tell()) + name
            f.write(b'PK\3\4' + common + name + data)
        at = f.tell()
        f.write(central + b'PK\5\6' + struct.pack('<HHHHIIH', 0, 0, len(z.infolist()), len(z.infolist()), len(central), at, 0))
    small.close()
a, b = z.infolist(), zipfile.ZipFile(out)
assert [(i.filename, i.external_attr, i.create_system, i.CRC, i.file_size) for i in a] == [(i.filename, i.external_attr, i.create_system, i.CRC, i.file_size) for i in b.infolist()]
assert all(z.read(i) == b.read(i.filename) for i in a)
print('%s: %.2f MiB, was %.2f, %d files the same' % (out, os.path.getsize(out) / 2**20, os.path.getsize(src) / 2**20, len(a)))
