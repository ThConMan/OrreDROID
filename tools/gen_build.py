#!/usr/bin/env python3
"""Write build/build.ninja: every game unit of the DOL through tools/cc_unit.py into libgame objects."""
import json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
B = game.B
P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
PY = sys.executable.replace(os.sep, '/')
units = json.load(open(B + '/units.json'))
# keep the decomp's link order (with duplicate definitions, the first object wins, as with mwld)
_man = json.load(open(P + '/manifest.json')) if not game.XD else {}
_order = []
for _o in _man.get('build/GC6E01/main.elf', []):
    if _o['src'] and _o['src'] not in _order: _order.append(_o['src'])
if game.XD: _order = list(units)   # units.py kept configure.py's order
_rank = {s: i for i, s in enumerate(_order)}
# the unit's own -D flags in the decomp's build (several units select their code with them)
_defs = {}
for _objs in _man.values():
    for _o in _objs:
        if _o['src']:
            d = [x for x in re.findall(r'-D\s*(\w+(?:=\S+)?)', _o['cflags']) if not x.startswith(('BUILD_VERSION', 'VERSION_GC6E01', 'NDEBUG'))]
            if d: _defs.setdefault(_o['src'], ['-D' + x for x in d])
if game.XD:
    # the language is the decomp's (-lang), not the file name's: after cc_unit.py's own choice, so it wins
    _info = json.load(open(B + '/unit_info.json'))
    for _s, _i in _info.items():
        _defs[_s] = _i['defs'] + (['-x', 'c++', '-std=gnu++20', '-fno-exceptions', '-fno-rtti', '-fpermissive', '-Wno-c++11-narrowing', '-Wno-register']
                                  if _i['lang'] == 'c++' else ['-x', 'c', '-std=gnu99', '-fgnu89-inline'])
        if _s.startswith(('src/musyx/', 'extern/musyx/')): _defs[_s] += ['-I%s/mirror/extern/musyx/include' % B]
        _defs[_s] += ['-I%s/mirror/%s' % (B, _d) for _d in _i['inc']]
units = sorted(units, key=lambda u: _rank.get(u, 1 << 30))
flags = json.load(open(B + '/unit_flags.json')) if os.path.exists(B + '/unit_flags.json') else {}
skip = set(json.load(open(B + '/skip_units.json'))) if os.path.exists(B + '/skip_units.json') else set()
def n(path): return path.replace('$', '$$').replace(' ', '$ ')   # a path in a build line
# a flag in a command (cc_unit.py's argv): one with a space (an -I under a folder like 'Game Files') goes in quotes, which
# the shell and Windows' command-line parsing both take off; and $ is ninja's
def q(flag): flag = flag.replace('$', '$$'); return '"%s"' % flag if ' ' in flag else flag
E = n(P)
L = ['ninja_required_version = 1.3', 'builddir = %s' % B,
     'rule ir', '  command = "%s" -X utf8 -I "%s/tools/cc_unit.py" ir $in $out $unit $srcpath "$syms" $uflags' % (PY, P),
     '  description = IR $in', '  depfile = $out.d', '  deps = gcc', '  restat = 1', '',
     'rule obj', '  command = "%s" -X utf8 -I "%s/tools/cc_unit.py" obj $in $out' % (PY, P), '  description = OBJ $out', '']
DEPS = '%s/tools/befix.py %s/tools/cc_unit.py %s/tools/cflags.py %s/tools/coffasm.py' % (E, E, E, E)
def unit_rules(o, src, syms=None):
    ll = o[:-2] + '.be.ll'
    # a REL module's unit names its symbols' addresses, which move with tools/rels.py's layout (written only on a change)
    L.append('build %s: ir %s | %s%s' % (n(ll), n(src), DEPS, ' ' + n(syms) if syms else ''))
    return ll
objs = []
for u in units:
    if u in skip: continue
    if u.startswith('extern/musyx/src/'): sp = u[len('extern/musyx/src/'):]   # as symbols.txt's splits name it
    elif u.startswith('src/'): sp = u[4:]
    else: continue
    o = B + '/obj/' + re.sub(r'\.(c|cpp)$', '.o', sp)
    unit = re.sub(r'[^A-Za-z0-9_]', '_', sp.rsplit('.', 1)[0])
    syms = B + '/syms_main.json'
    if u.startswith('src/rel/'):
        syms = B + '/syms_rel_%s.json' % u.split('/')[2]
    ll = unit_rules(o, '%s/mirror/%s' % (B, u), syms if u.startswith('src/rel/') else None)
    L.append('  syms = %s' % syms)
    L.append('  unit = %s' % unit); L.append('  srcpath = %s' % sp)
    L.append('  uflags = %s' % ' '.join(q(f) for f in flags.get(u, []) + _defs.get(u, [])))
    L.append('build %s: obj %s | %s/tools/cc_unit.py %s/tools/coffasm.py' % (n(o), n(ll), E, E))
    objs.append(o)
# port-owned units compiled like game code; srcpath names the decomp unit whose statics they share
import glob
for src in sorted(glob.glob(P + ('/port_src/xd/*.c' if game.XD else '/port_src/*.c'))):
    base = os.path.basename(src)[:-2]
    o = B + '/obj/port/' + base + '.o'
    first = open(src).read()
    m = re.search(r'#include "src/([^"]+)"', first)
    sp = m.group(1) if m else 'port/' + base + '.c'
    ll = unit_rules(o, src)
    L.append('  unit = port_%s' % base); L.append('  srcpath = %s' % sp); L.append('  syms = %s/syms_main.json' % B)
    L.append('  uflags = ' + (q('-I%s/mirror/extern/musyx/include' % B) if game.XD else ''))
    L.append('build %s: obj %s | %s/tools/cc_unit.py %s/tools/coffasm.py' % (n(o), n(ll), E, E))
    objs.append(o)
L.append('build game: phony ' + ' '.join(n(o) for o in objs))
L.append('build game-ir: phony ' + ' '.join(n(o[:-2] + '.be.ll') for o in objs))
# ninja reads a drive letter's colon (C:/...) as the end of the outputs: escape it
L = [re.sub(r'(?<![\w$])([A-Za-z]):/', r'\1$:/', l) if l.startswith('build ') else l for l in L]
open(B + '/build.ninja', 'w').write('\n'.join(L) + '\n')
json.dump(objs, open(B + '/game_objs.json', 'w'))
print(len(objs), 'units')
