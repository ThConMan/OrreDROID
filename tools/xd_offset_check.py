#!/usr/bin/env python3
"""XD: check the decomp's field reads by offset against the layout the port's compiler gives.

XD compiles the decomp's CodeWarrior branch, where THIS_F(T, off, member) and M2C_NAMED(expr, T, off, path) read
a field at its retail offset, while other code reaches the same field by name. The two agree only where clang
lays the struct out as CodeWarrior did. This compiles each unit that uses them with both macros turned into a
static_assert that offsetof(the object's type, member) == off, and lists every one that fails. A use whose
object's type can't be known (a void pointer, say) is skipped.

  xd_offset_check.py [UNIT...]        (in the XD environment: source xd-port-work/env.sh)
"""
import os, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
from cflags import M, CLANG, GAME_CFLAGS

PROBE = r'''
#include <game/gcfield.h>
#include <game/gcdata.h>
#undef THIS_F
#undef THIS_FP
#undef M2C_NAMED
template <unsigned long Have, unsigned long Want> struct colo_offset_check { static_assert(Have == Want, "offset"); static const int ok = 1; };
#define THIS_F(Tp, off, m) (*(colo_offset_check<__builtin_offsetof(__typeof__(*this), m), (off)>::ok ? (Tp)((char*)this + (off)) : (Tp)0))
#define THIS_FP(Tp, off, m) THIS_F(Tp, off, m)
#define M2C_NAMED(expr, type_ptr, offset, path) (*(colo_offset_check<__builtin_offsetof(__typeof__(*(expr)), path), (offset)>::ok ? (type_ptr)((char*)(expr) + (offset)) : (type_ptr)0))
'''


def unit_flags():
    out, cur = {}, None
    for line in open(os.path.join(game.B, 'build.ninja')):
        m = re.match(r'build \S+\.be\.ll: ir (\S+)', line)
        if m: cur = m.group(1); continue
        m = re.match(r'\s+uflags = (.*)', line)
        if m and cur: out[cur] = m.group(1).split(); cur = None
    return out


def main():
    want = set(sys.argv[1:])
    flags_of = unit_flags()
    bad = []
    checked = 0
    with tempfile.TemporaryDirectory() as tmp:
        probe = os.path.join(tmp, 'colo_offset_probe.h')
        open(probe, 'w').write(PROBE)
        for path, uflags in sorted(flags_of.items()):
            if want and not any(w in path for w in want): continue
            if not path.endswith('.cpp') or not os.path.exists(path): continue
            text = open(path, errors='replace').read()
            if 'THIS_F' not in text and 'M2C_NAMED' not in text: continue
            checked += 1
            fl = [x for x in GAME_CFLAGS if x != '-fgnu89-inline']
            r = subprocess.run(CLANG + fl + uflags + ['-include', probe, '-Wno-everything', '-ferror-limit=0', '-fsyntax-only', path],
                               capture_output=True, text=True, errors='replace', cwd=M)
            lines = r.stderr.splitlines()
            for i, l in enumerate(lines):
                m = re.match(r'(.+?):(\d+):\d+: error: static assertion failed due to requirement \'(\d+)U?L? == (\d+)U?L?\'', l)
                if not m:
                    m2 = re.search(r"colo_offset_check<(\d+)U?L?, (\d+)U?L?>", l)
                    if 'static assertion failed' in l and m2: pass
                    continue
                # the use: the "in instantiation" note points at the line in the unit
                where = None
                for k in range(i + 1, min(i + 8, len(lines))):
                    n = re.match(r'(.+?\.cpp):(\d+):\d+: note: in instantiation', lines[k])
                    if n: where = (n.group(1), int(n.group(2))); break
                if where:
                    src = open(os.path.join(M, where[0]) if not os.path.isabs(where[0]) else where[0], errors='replace').read().splitlines()
                    use = src[where[1] - 1].strip()[:160]
                    bad.append('%s:%d  here %s, the console %s:  %s' % (os.path.relpath(os.path.join(M, where[0]), M), where[1], m.group(3), m.group(4), use))
    seen = set()
    for b in bad:
        if b in seen: continue
        seen.add(b); print(b)
    print('%d units checked, %d field reads differ' % (checked, len(seen)))


if __name__ == '__main__':
    main()
