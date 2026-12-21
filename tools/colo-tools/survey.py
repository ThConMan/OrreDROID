#!/usr/bin/env python3
"""Syntax-check every linked C source with clang's PowerPC front end and tally the error kinds."""
import json, os, re, subprocess, sys, collections
from concurrent.futures import ThreadPoolExecutor
D = '/mnt/10tbhdd/colosseum-port/pkmn-colosseum'
C = '/mnt/10tbhdd/colosseum-port/colo-tools/clang'
ZL = '/mnt/10tbhdd/colosseum-port/colo-tools/venv/lib/python3.12/site-packages/ziglang'
man = json.load(open('/mnt/10tbhdd/colosseum-port/colo-port/manifest.json'))
srcs = sorted({o['src'] for objs in man.values() for o in objs if o['src'] and o['src'].endswith('.c')})
def run(s):
    r = subprocess.run([C, '--target=powerpc-unknown-eabi', '-fsigned-char', '-fno-builtin', '-nostdinc', '-isystem', f'{ZL}/lib/include',
        '-Iinclude', '-Ibuild/GC6E01/include', '-I.', '-DBUILD_VERSION=0', '-DVERSION_GC6E01', '-DNDEBUG=1', '-fms-extensions',
        '-Wno-everything', '-ferror-limit=0', '-fsyntax-only', s], cwd=D, capture_output=True, text=True, errors='replace')
    return s, [l for l in r.stderr.splitlines() if ': error:' in l]
res = dict(ThreadPoolExecutor(4).map(run, srcs))
json.dump(res, open('/tmp/colo-x32/survey.json', 'w'), indent=0)
kinds = collections.Counter(); files_with = collections.Counter()
for s, errs in res.items():
    ks = set()
    for e in errs:
        k = re.sub(r"'[^']*'", "'X'", e.split(': error: ', 1)[1]); kinds[k] += 1; ks.add(k)
    for k in ks: files_with[k] += 1
print('sources', len(srcs), 'clean', sum(1 for e in res.values() if not e))
for k, n in kinds.most_common(40): print(f'{n:6d} {files_with[k]:5d}  {k}')
