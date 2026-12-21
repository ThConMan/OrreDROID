#!/usr/bin/env python3
"""List what the game objects leave undefined: retail data (mapped by address), functions the host must provide."""
import os
import json, subprocess, sys, collections, re
P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
objs = json.load(open(P + '/build/game_objs.json'))
sy = json.load(open(P + '/build/syms_main.json'))
defined, undef = set(), collections.Counter()
for i in range(0, len(objs), 200):
    out = subprocess.run(['nm', '-A'] + objs[i:i + 200], capture_output=True, text=True, errors='backslashreplace').stdout
    for l in out.splitlines():
        parts = l.split()
        if len(parts) == 3 and parts[1] in 'TtDdBbRrCVWw': defined.add(parts[2])
        elif len(parts) == 2 and parts[0].endswith(':') is False and parts[-2] == 'U': undef[parts[-1]] += 1
        elif len(parts) >= 2 and parts[-2] == 'U': undef[parts[-1]] += 1
missing = {s: n for s, n in undef.items() if s not in defined}
data = {s for s in missing if s in sy['data'] or re.match(r'^lbl_8[0-9A-F]{7}$', s)}
funcs = {s: n for s, n in missing.items() if s not in data}
json.dump(dict(data=sorted(data), funcs=funcs, defined=sorted(defined)), open(P + '/build/linkinfo.json', 'w'))
print('defined', len(defined), 'undefined data', len(data), 'undefined other', len(funcs))
