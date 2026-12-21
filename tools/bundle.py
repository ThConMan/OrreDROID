#!/usr/bin/env python3
"""Make a standalone executable: the port with the game's disc image, the HD text and the
texture packs inside it, so it runs alone (no disc image, mods folder or DLLs beside it).

usage: tools/bundle.py [--exe build/colosseum.exe] [--disc GAME.iso] [--mods mods]
                       [--out build/colosseum-standalone.exe]

The result holds your own disc's data and packs made from it: it is for your own use, not to
be uploaded or given to anyone.

Layout (host/bundle.c reads it): the executable, then each file 32-byte aligned, then an index
of {u64 offset, u64 size, u32 name length, name} entries and a 32-byte trailer {"COLOPAK1",
u64 index offset, u64 index size, u64 count}, little-endian, offsets from the file's start.
Files: disc.iso (the disc image trimmed to what its file system uses: boot.bin, bi2.bin, the
apploader, main.dol, the FST and every file back to back, offsets rewritten), and every file
under the mods folder as mods/<path> (mods/hdtext.bin, mods/textures/...).
"""
import argparse, os, shutil, struct, sys

ALIGN = 32


def align(n, a=ALIGN):
    return (n + a - 1) // a * a


def pad_to(out, n):
    pos = out.tell()
    if pos < n: out.write(b'\0' * (n - pos))


def write_disc(src, out):
    """the trimmed disc image of src, written at out's position; returns its size"""
    base = out.tell()
    f = open(src, 'rb')
    def rd(off, n):
        f.seek(off); d = f.read(n)
        if len(d) != n: sys.exit('%s: truncated at 0x%x' % (src, off))
        return d
    boot = bytearray(rd(0, 0x440))
    if boot[:6] != b'GC6E01': sys.exit('%s: not Pokemon Colosseum (USA), GC6E01 (%r)' % (src, bytes(boot[:6])))
    bi2 = rd(0x440, 0x2000)
    al = rd(0x2440, 0x20)
    apploader = rd(0x2440, 0x20 + struct.unpack('>I', al[0x14:0x18])[0] + struct.unpack('>I', al[0x18:0x1C])[0])
    dol_off, fst_off, fst_size = struct.unpack('>III', boot[0x420:0x42C])
    d = rd(dol_off, 0x100)
    offs = struct.unpack('>18I', d[:72]); sizes = struct.unpack('>18I', d[0x90:0xD8])
    dol = rd(dol_off, max(o + s for o, s in zip(offs, sizes) if s))
    fst = bytearray(rd(fst_off, fst_size))
    n = struct.unpack('>I', fst[8:12])[0]
    # new places: header and bi2, the apploader where it always is, then the DOL, the FST, the files
    new_dol = align(0x2440 + len(apploader))
    new_fst = align(new_dol + len(dol))
    pos = align(new_fst + len(fst))
    files = []
    for i in range(1, n):
        w0, a, b = struct.unpack('>III', fst[i * 12:i * 12 + 12])
        if w0 >> 24: continue   # a directory
        files.append((pos, a, b))
        struct.pack_into('>I', fst, i * 12 + 4, pos)
        pos = align(pos + b)
    struct.pack_into('>III', boot, 0x420, new_dol, new_fst, len(fst))
    struct.pack_into('>I', boot, 0x42C, len(fst))
    out.write(boot); out.write(bi2); out.write(apploader)
    pad_to(out, base + new_dol); out.write(dol)
    pad_to(out, base + new_fst); out.write(fst)
    for new, old, size in files:
        pad_to(out, base + new)
        f.seek(old)
        left = size
        while left:
            chunk = f.read(min(left, 1 << 24))
            if not chunk: sys.exit('%s: truncated' % src)
            out.write(chunk); left -= len(chunk)
    size = out.tell() - base
    print('disc: %d files, %.0f MiB (of %.0f MiB)' % (len(files), size / 2**20, os.path.getsize(src) / 2**20))
    return size


def main():
    P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--exe', default=os.path.join(P, 'build', 'colosseum.exe' if os.name == 'nt' or sys.platform == 'win32' else 'colosseum'))
    ap.add_argument('--disc', help='the GC6E01 disc image (default: COLO_DISC, rom/GC6E01.iso or a "Pokemon Colosseum (USA).iso" in the checkout)')
    ap.add_argument('--mods', default=os.path.join(P, 'mods'), help='folder with hdtext.bin and textures/ (default: mods)')
    ap.add_argument('--out')
    a = ap.parse_args()
    exe = a.exe
    out_path = a.out or (exe[:-4] + '-standalone.exe' if exe.endswith('.exe') else exe + '-standalone')
    disc = a.disc or os.environ.get('COLO_DISC')
    if not disc:
        for c in ('rom/GC6E01.iso', 'rom/Pokemon Colosseum (USA).iso', 'Pokemon Colosseum (USA).iso'):
            if os.path.exists(os.path.join(P, c)): disc = os.path.join(P, c); break
    if not disc or not os.path.exists(disc): sys.exit('a GC6E01 disc image is needed (--disc)')
    entries = []
    with open(out_path + '.part', 'wb') as out:
        with open(exe, 'rb') as e: shutil.copyfileobj(e, out, 1 << 24)
        pad_to(out, align(out.tell()))
        off = out.tell(); size = write_disc(disc, out); entries.append(('disc.iso', off, size))
        nmods = 0; mbytes = 0
        if os.path.isdir(a.mods):
            for root, dirs, names in os.walk(a.mods):
                dirs.sort()
                for name in sorted(names):
                    path = os.path.join(root, name)
                    rel = 'mods/' + os.path.relpath(path, a.mods).replace(os.sep, '/').replace('\\', '/')
                    pad_to(out, align(out.tell()))
                    off = out.tell()
                    with open(path, 'rb') as m: shutil.copyfileobj(m, out, 1 << 22)
                    entries.append((rel, off, out.tell() - off)); nmods += 1; mbytes += out.tell() - off
        print('mods: %d files, %.0f MiB' % (nmods, mbytes / 2**20))
        pad_to(out, align(out.tell()))
        ioff = out.tell()
        for name, off, size in entries:
            b = name.encode('utf-8')
            out.write(struct.pack('<QQI', off, size, len(b)) + b)
        isize = out.tell() - ioff
        out.write(b'COLOPAK1' + struct.pack('<QQQ', ioff, isize, len(entries)))
        total = out.tell()
    os.replace(out_path + '.part', out_path)
    if sys.platform != 'win32': os.chmod(out_path, 0o755)
    print('wrote %s (%.2f GiB). It holds your own game data: keep it for yourself, do not upload or share it.'
          % (out_path, total / 2**30))
    if total >= 4 << 30: print('warning: over 4 GiB; Windows may refuse to start it')


if __name__ == '__main__':
    main()
