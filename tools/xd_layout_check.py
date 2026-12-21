#!/usr/bin/env python3
"""XD: check the decomp's (offset, member) field pairs against the layout the port's compiler gives each struct.

Where the decomp reads a field by its retail offset (`LAYER_F(layer, f32 *, 0x1684, hw.fogNear)`), it names the
member too. The port compiles the offset (CodeWarrior's branch), while other code reaches the same field by member:
the two agree only if the struct has the retail layout under clang's x32 target. For each pair this compiles
offsetof(Struct, member) with the port's flags and lists those that differ.

  xd_layout_check.py                 (in the XD environment: source xd-port-work/env.sh)
"""
import os, re, subprocess, sys, tempfile, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
from cflags import M, CLANG, GAME_CFLAGS

# macro -> the struct its first argument is
MACROS = {'LAYER_F': 'GSgfxLayerData', 'LAYER_FI': 'GSgfxLayerData'}
USE = re.compile(r'\b(LAYER_FI?)\(\s*[^,]+,\s*[^,]+,\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(?:(0x[0-9A-Fa-f]+|\d+|[^,]+)\s*,\s*)?([\w.\[\]]+)\s*\)')


def main():
    pairs = collections.OrderedDict()
    where = {}
    for d, _, names in os.walk(os.path.join(M, 'src')):
        for n in names:
            if not n.endswith('.cpp'): continue
            p = os.path.join(d, n)
            t = open(p, errors='replace').read()
            if 'LAYER_F' not in t: continue
            for m in USE.finditer(t):
                mac, off, add, member = m.groups()
                if mac == 'LAYER_FI':   # (offset + index): the member names element 0 only when the index is 0
                    if not add or add.strip() not in ('0', '0x0'): continue
                if re.search(r'\[[^\]0-9]', member): continue
                key = (MACROS[mac], member)
                pairs.setdefault(key, set()).add(int(off, 0))
                where.setdefault(key, os.path.relpath(p, M) + ':' + str(t.count('\n', 0, m.start()) + 1))
    keys = list(pairs)
    skip = set()
    while True:   # (a member the struct does not have: left out, and listed)
        src = ['#include <stddef.h>', '#include <dolphin/types.h>', 'enum GSgfxLayerID { GSgfxLayerID_check };',
               'enum GSgfxLayerType { GSgfxLayerType_check };', '#include <game/gsgfxlayer.h>']
        for i, (st, member) in enumerate(keys):
            if i not in skip: src.append('extern "C" unsigned v%d = __builtin_offsetof(%s, %s);' % (i, st, member))
        with tempfile.TemporaryDirectory() as tmp:
            f = os.path.join(tmp, 'check.cpp')
            open(f, 'w').write('\n'.join(src) + '\n')
            flags = [x for x in GAME_CFLAGS if x != '-fgnu89-inline']
            r = subprocess.run(CLANG + flags + ['-x', 'c++', '-std=gnu++20', '-fpermissive', '-Wno-everything', '-ferror-limit=0', '-S', '-emit-llvm', f, '-o', '-'],
                               capture_output=True, text=True, errors='backslashreplace', cwd=M)
        if not r.returncode: break
        bad = {int(m.group(1)) for m in re.finditer(r'unsigned v(\d+) = __builtin_offsetof[^\n]*\n[^\n]*\n[^\n]*no member named|v(\d+) = __builtin_offsetof', r.stderr) if m.group(1)}
        lines = {int(m.group(1)) for m in re.finditer(r'check\.cpp:(\d+):\d+: error', r.stderr)}
        idx = {n: i for n, i in ((l, int(re.search(r'unsigned v(\d+)', src[l - 1]).group(1))) for l in lines if l - 1 < len(src) and 'unsigned v' in src[l - 1])}
        if not idx: sys.stderr.write(r.stderr[-3000:]); raise SystemExit(1)
        skip |= set(idx.values())
    vals = {int(m.group(1)): int(m.group(2)) for m in re.finditer(r'^@v(\d+) = (?:dso_local )?global i32 (\d+)', r.stdout, re.M)}
    bad = 0
    for i, key in enumerate(keys):
        got = vals.get(i)
        want = pairs[key]
        if got is None or got not in want or len(want) > 1:
            bad += 1
            print('%-40s retail %-18s here %s   (%s)' % (key[1], ','.join('0x%X' % w for w in sorted(want)), '0x%X' % got if got is not None else '?', where[key]))
    print('%d pairs, %d differ' % (len(keys), bad))


if __name__ == '__main__':
    main()
