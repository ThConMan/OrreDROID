#!/usr/bin/env python3
"""Write build/units.json: the decomp units the port compiles (every C/C++ unit of the DOL
and the REL modules, but not the Dolphin SDK (except the THP player), MSL/runtime or
MetroTRK, which host/ replaces, nor the game's data-only units)."""
import os, re, subprocess, sys
import json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
if game.XD:
    # The decomp's link list has only the units that already match; objdiff.json has them all, in the order of
    # configure.py, with each unit's language (some .cpp files are C) and flags. The port compiles the game and MusyX:
    # host/ replaces the SDK, the C runtime and the debugger stub.
    D = (os.environ.get('DECOMP') or os.path.join(os.path.dirname(P), game.DECOMP_DIR)).replace(os.sep, '/')
    SKIP = ('src/game/pxdvs/GSAPI/GSmovie/THPDec.cpp', 'src/game/pxdvs/GSAPI/GSmovie/THPAudio.cpp',   # ext/sms_thp
            'extern/musyx/src/musyx/runtime/dsp_import.c',    # the DSP's program, as PowerPC data
            'extern/musyx/src/musyx/runtime/hw_pc.c', 'extern/musyx/src/musyx/runtime/hw_lib_dummy.c')
    # the extra include folders of a unit (-i include/hsd_ref) are only in build.ninja
    ninja = open(D + '/build.ninja').read().replace('$\n', '')
    extra = {}
    for m in re.finditer(r'^build\s+\S+:\s+mwcc\w*\s+(\S+)[^\n]*\n((?:  .*\n)*)', ninja, re.M):
        cf = re.search(r'^  cflags = (.*)$', m.group(2), re.M)
        if cf: extra[m.group(1)] = [d for d in re.findall(r'-i\s+(\S+)', cf.group(1)) if d.startswith('include/') and d != 'include/libc']
    units, info = [], {}
    # A decomp configured without the game's files (its objdiff.json comes after dtk splits main.dol) has no unit
    # list: tools/xd_units.json is that list as the decomp at its pinned commit gives it (no game data in it)
    SNAP = P + '/tools/xd_units.json'
    if not os.path.exists(D + '/objdiff.json'):
        snap = json.load(open(SNAP))
        json.dump(snap['units'], open(game.B + '/units.json', 'w'), indent=0)
        json.dump(snap['info'], open(game.B + '/unit_info.json', 'w'), indent=0)
        print(len(snap['units']), 'units (tools/xd_units.json, decomp %s)' % snap['decomp'][:7])
        raise SystemExit(0)
    for o in json.load(open(D + '/objdiff.json'))['units']:
        s = (o.get('metadata') or {}).get('source_path')
        if not s or not s.endswith(('.c', '.cpp')) or s in SKIP: continue
        if not s.startswith(('src/game/', 'src/musyx/', 'extern/musyx/', 'src/gba/')): continue   # (src/gba: the SDK's GBA library, for host/gba.c's cable)
        flags = (o.get('scratch') or {}).get('c_flags', '')
        lang = 'c++' if re.search(r'-lang[ =]c\+\+', flags) else 'c'
        defs = ['-D' + d for d in re.findall(r'-D\s*(\w+(?:=\S+)?)', flags) if not d.startswith(('BUILD_VERSION', 'VERSION_', 'NDEBUG'))]
        if s not in info: units.append(s)
        inc = extra.get(s, []) + (['src/dolphin/gba', 'src/dolphin/os'] if s.startswith('src/gba/') else [])   # (its private headers)
        info[s] = dict(lang=lang, defs=defs, inc=inc, linked=bool((o.get('metadata') or {}).get('complete')))
    json.dump(units, open(game.B + '/units.json', 'w'), indent=0)
    json.dump(info, open(game.B + '/unit_info.json', 'w'), indent=0)
    if '--snapshot' in sys.argv:   # (refreshes tools/xd_units.json from a configured decomp)
        rev = subprocess.run(['git', '-C', D, 'rev-parse', 'HEAD'], capture_output=True, text=True, errors='backslashreplace').stdout.strip()
        json.dump({'decomp': rev, 'units': units, 'info': info}, open(SNAP, 'w'), indent=0)
    print(len(units), 'units')
    raise SystemExit(0)
m = json.load(open(P + '/manifest.json'))
u = set()
for link, objs in m.items():
    for o in objs:
        s = o['src']
        if not s or not s.endswith(('.c', '.cpp')): continue
        if s.startswith(('src/game/data/', 'src/trk/', 'src/crt')): continue
        # of the SDK, only the THP player (its decoder is ext/sms_thp)
        if s.startswith('src/dolphin/') and not (s.startswith('src/dolphin/thp/') and 'THP_range' not in s and 'THPDec' not in s): continue
        u.add(s)
json.dump(sorted(u), open(game.B + '/units.json', 'w'), indent=0)
print(len(u), 'units')
