#!/usr/bin/env python3
"""For functions whose callers disagree with their prototype on the argument count
(fixconf.json), make every declaration of them a non-prototype one: T f();
Declarations with floating-point parameters are left alone (promotion would change them)."""
import json, os, re, sys
P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/'); M = os.environ.get('COLO_MIRROR', P + '/build/mirror')
bad = json.load(open(P + '/build/fixconf.json'))
names = set()
import subprocess
for unit, errs in bad.items():
    for e in errs:
        if 'arguments to function call' in e:
            loc = e.split(' @ ')[1]; f, ln = loc.rsplit(':', 1)
            f = f if os.path.isabs(f) else os.path.join(M, f)
            line = open(f, encoding='utf-8', errors='surrogateescape').read().split('\n')[int(ln) - 1]
            for m in re.finditer(r'([A-Za-z_][A-Za-z0-9_]*)\s*\(', line):
                names.add(m.group(1))
names -= {'if', 'while', 'for', 'switch', 'return', 'sizeof'}
print(sorted(names))
pat = re.compile(r'^(\s*(?:extern\s+|static\s+)*(?:const\s+|unsigned\s+|signed\s+|struct\s+)*[A-Za-z_]\w*[\s\*]+\**\s*)(' + '|'.join(map(re.escape, names)) + r')\s*\(([^()]*)\)(\s*;)', re.M)
n = 0
for root, dirs, files in os.walk(M):
    for fn in files:
        if not fn.endswith(('.c', '.h')): continue
        p = os.path.join(root, fn)
        s = open(p, encoding='utf-8', errors='surrogateescape').read()
        def rep(m):
            global n
            pre, name, args, end = m.groups()
            if re.search(r'\b(return|goto|case|else)\b', pre) or '=' in pre: return m.group(0)
            if re.search(r'\b(f32|f64|float|double)\b', args): return m.group(0)
            n += 1
            return pre + name + '()' + end
        t = pat.sub(rep, s)
        if t != s: open(p, 'w', encoding='utf-8', errors='surrogateescape').write(t)
print('relaxed', n)
