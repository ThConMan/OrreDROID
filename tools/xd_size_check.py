#!/usr/bin/env python3
"""XD: check the decomp's GC_SIZE(clang's size, the console's size) notes against the sizes the port's compiler gives.

XD compiles the decomp's CodeWarrior branch, where GC_SIZE(pc, gc) is pc: an allocation of sizeof(T) bytes. That is the
console's size only if T has the console's layout under clang's x32 target. For each note of the form
GC_SIZE(sizeof(T), N) or GC_SIZE(X * sizeof(T), X * N) (also GC_SYSDOL_ALLOCATOR and GC_CLASS_SIZE), this compiles the
unit with a probe for sizeof(T) appended, and lists each type whose size differs.

  xd_size_check.py                   (in the XD environment: source xd-port-work/env.sh)
"""
import os, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
from cflags import M, CLANG, GAME_CFLAGS

NOTE = re.compile(r'\bGC_(?:SIZE|SYSDOL_ALLOCATOR|CLASS_SIZE)\(\s*(?:([\w>.\-]+(?:\([^()]*\))?)\s*\*\s*)?sizeof\(([^()]+)\)\s*,\s*(?:([\w>.\-]+(?:\([^()]*\))?)\s*\*\s*)?(0x[0-9A-Fa-f]+|\d+)\s*\)')


def unit_flags():
    """srcpath -> the unit's own flags, from build.ninja"""
    out, cur = {}, None
    for line in open(os.path.join(game.B, 'build.ninja')):
        m = re.match(r'build \S+\.be\.ll: ir (\S+)', line)
        if m: cur = m.group(1); continue
        m = re.match(r'\s+uflags = (.*)', line)
        if m and cur: out[cur] = m.group(1).split(); cur = None
    return out


def main():
    flags_of = unit_flags()
    bad = total = 0
    for path, uflags in sorted(flags_of.items()):
        if not os.path.exists(path): continue
        text = open(path, errors='replace').read()
        notes = []
        for m in NOTE.finditer(text):
            n1, t, n2, gc = m.groups()
            if bool(n1) != bool(n2): continue
            notes.append((t.strip(), int(gc, 0), text.count('\n', 0, m.start()) + 1))
        if not notes: continue
        types = sorted({t for t, _, _ in notes})
        cxx = '-x' in uflags and uflags[uflags.index('-x') + 1] == 'c++'
        with tempfile.TemporaryDirectory() as tmp:
            probe = os.path.join(tmp, 'probe' + ('.cpp' if cxx else '.c'))
            with open(probe, 'w') as f:
                f.write('#include "%s"\n' % path)
                for i, t in enumerate(types):
                    f.write('%sunsigned colo_size_probe_%d = sizeof(%s);\n' % ('extern "C" ' if cxx else '', i, t))
            fl = [x for x in GAME_CFLAGS if not (cxx and x == '-fgnu89-inline')]
            r = subprocess.run(CLANG + fl + uflags + ['-Wno-everything', '-S', '-emit-llvm', probe, '-o', '-'],
                               capture_output=True, text=True, errors='backslashreplace', cwd=M)
        if r.returncode:
            print('%s: did not compile with the probes (%s)' % (os.path.relpath(path, M), r.stderr.strip().splitlines()[-1] if r.stderr.strip() else '?'))
            continue
        got = {int(m.group(1)): int(m.group(2)) for m in re.finditer(r'^@colo_size_probe_(\d+) = (?:dso_local )?global i32 (\d+)', r.stdout, re.M)}
        for t, gc, line in notes:
            total += 1
            here = got.get(types.index(t))
            if here != gc:
                bad += 1
                print('%s:%d  sizeof(%s) is %s here, %d on the console' % (os.path.relpath(path, M), line, t, here, gc))
    print('%d notes, %d differ' % (total, bad))


if __name__ == '__main__':
    main()
