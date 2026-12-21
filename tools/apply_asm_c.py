#!/usr/bin/env python3
"""Put tools/asm_c/<name>.c in place of the colo_asm_missing stub for <name> in build/mirror (incremental prep)."""
import glob, os, re, sys
P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
impls = {os.path.basename(f)[:-2]: open(f).read().rstrip() for f in glob.glob(P + '/tools/asm_c/*.c')}
n = 0
for root, dirs, files in os.walk(os.environ.get('COLO_MIRROR', P + '/build/mirror') + '/src'):
    for fn in files:
        if not fn.endswith(('.c', '.cpp')): continue
        p = os.path.join(root, fn)
        s = open(p, encoding='utf-8', errors='surrogateescape').read()
        if 'colo_asm_missing("' not in s: continue
        def rep(m):
            global n
            name = m.group(1)
            if name not in impls: return m.group(0)
            n += 1
            return '/* port: %s in C (tools/asm_c/%s.c) */ ' % (name, name) + impls[name].replace('\n', ' ')
        t = re.sub(r'^[^\n]*\b[A-Za-z_][A-Za-z0-9_]*\s*\([^\n]*\)\s*\{\s*colo_asm_missing\("([A-Za-z0-9_]+)"\);[^\n]*\}\s*$', rep, s, flags=re.M)
        if t != s: open(p, 'w', encoding='utf-8', errors='surrogateescape').write(t)
print('replaced', n)
