#!/usr/bin/env python3
"""Read the decomp's build.ninja and write the list of objects each link uses, with their sources and flags.

    manifest.py DECOMP OUT [--save]

The decomp's configure.py writes its link steps only once dtk has split the game's main.dol
(build/GC6E01/config.json), so a decomp without the game's files (as in CI) has none. The lists
are then taken from tools/decomp_manifest.json.gz, saved from a decomp that has them (--save;
names, sources and flags only, for the decomp commit tools/ci/linux-build.sh fetches)."""
import gzip, json, os, re, sys
decomp, out = sys.argv[1], sys.argv[2]
SAVED = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'decomp_manifest.json.gz')
txt = open(f'{decomp}/build.ninja').read().replace('$\n', '')
builds = {}
for m in re.finditer(r'^build\s+(\S+):\s+(\S+)\s*([^|\n]*)(?:\|[^\n]*)?\n((?:  .*\n)*)', txt, re.M):
    o, rule, ins, vs = m.groups()
    v = dict(re.findall(r'^  (\w+) = (.*)$', vs, re.M))
    builds[o] = dict(rule=rule, ins=ins.split(), vars=v)
res = {}
for link, b in builds.items():
    if b['rule'] not in ('link', 'gnu_ld_r'): continue
    objs = []
    for o in b['ins']:
        ob = builds.get(o)
        if not ob or not o.endswith('.o'): continue
        objs.append(dict(obj=o, rule=ob['rule'], src=(ob['ins'] or [None])[0], cflags=ob['vars'].get('cflags', ''), vars=ob['vars']))
    res[link] = objs
if not any(link.endswith('/main.elf') for link in res):
    if not os.path.exists(SAVED): raise SystemExit("manifest.py: the decomp's build.ninja has no link steps (not split: no orig/) and there is no " + SAVED)
    print('manifest.py: the decomp is not split; link lists from ' + os.path.basename(SAVED))
    res = json.load(gzip.open(SAVED, 'rt'))
elif '--save' in sys.argv:
    with gzip.GzipFile(SAVED, 'wb', mtime=0) as g: g.write(json.dumps(res, indent=0, sort_keys=True).encode())
    print('saved', SAVED)
json.dump(res, open(out, 'w'), indent=1)
from collections import Counter
for link, objs in res.items():
    c = Counter(o['rule'] for o in objs); e = Counter((o['src'] or '').rsplit('.', 1)[-1] for o in objs)
    if link.endswith('main.elf') or 'common_rel' in link or 'M1_out/' in link: print(link, dict(c), dict(e))
