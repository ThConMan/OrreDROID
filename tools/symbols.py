#!/usr/bin/env python3
"""Turn the decomp's symbols.txt and splits.txt into the tables befix.py and the link use.

Writes JSON: data (global data name -> retail address), funcs (global function
name -> address), locals (unit path below src/ -> {name: address} for the
file-local symbols inside that unit's address ranges)."""
import json, os, re, sys
cfg, out = sys.argv[1], sys.argv[2]
# --cxx: also the CodeWarrior C++ names demangled (tools/cxxnames.py), for a decomp of C++ (XD)
CXX = '--cxx' in sys.argv[3:]
syms = []
for l in open(f'{cfg}/symbols.txt'):
    m = re.match(r'^(\S+) = (\.\w+):0x([0-9A-Fa-f]+); // (.*)$', l.strip())
    if not m: continue
    name, sec, addr, attrs = m.groups()
    a = dict(re.findall(r'(\w+):(\S+)', attrs))
    syms.append((name, sec, int(addr, 16), a.get('type', 'object'), a.get('scope', 'global'), int(a.get('size', '0'), 16)))
ranges = {}; cur = None
for l in open(f'{cfg}/splits.txt'):
    if re.match(r'^\S.*:$', l) and not l.startswith('Sections'):
        cur = l.strip()[:-1]; ranges[cur] = []; continue
    m = re.match(r'^\s+(\.\w+)\s+start:0x([0-9A-Fa-f]+) end:0x([0-9A-Fa-f]+)', l)
    if m and cur: ranges[cur].append((int(m.group(2), 16), int(m.group(3), 16)))
data, funcs, locs = {}, {}, {}
spans = sorted((s, e, u) for u, rs in ranges.items() for s, e in rs)
import bisect
starts = [s for s, e, u in spans]
def unit_of(a):
    i = bisect.bisect_right(starts, a) - 1
    if i >= 0 and spans[i][0] <= a < spans[i][1]: return spans[i][2]
    return None
for name, sec, addr, typ, scope, size in syms:
    if scope == 'local':
        u = unit_of(addr)
        if u: locs.setdefault(u, {}).setdefault(name, addr)
        continue
    if typ == 'function': funcs.setdefault(name, addr)
    else: data.setdefault(name, addr)
sections = {}
res = dict(data=data, funcs=funcs, locals=locs, ranges=ranges)
if CXX:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import cxxnames
    res['cxx'] = cxxnames.table({**funcs, **data})
    res['cxx_locals'] = {u: t for u, t in ((u, cxxnames.unit_table(v)) for u, v in locs.items()) if t}
json.dump(res, open(out, 'w'))
print('data', len(data), 'funcs', len(funcs), 'units with locals', len(locs))
