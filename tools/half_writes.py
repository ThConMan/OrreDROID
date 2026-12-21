#!/usr/bin/env python3
"""Read a COLO_HALF_WRITES report (host/vi.c, 120 fps): the words of game memory that frames between retraces change.

  tools/half_writes.py REPORT [MIN] [--all] [--xd]   (build/syms_main.json names the game's statics; --xd: XD's,
                                                       build/xd-game/syms_main.json)

Each word has how often, and by how much, it changed on frames on a retrace with half a step (short), between
retraces (half) and held a tick longer, a whole retrace's step (long). Listed by default: integers that change by the
same amount on all three (a counter or timer stepped every frame, which at 120 fps runs twice as fast as at 60) and
floats whose change on a long frame is about the same as on a short one, where motion that goes by the step changes
twice as much. MIN: changes between retraces to be listed (default 20). Known noise is left out: profiling counters,
the allocator's counts, file and draw buffers, MusyX's state and GS thread tokens. Means count a reset as a change,
so read a float's ratio with care; frame dumps with COLO_STEP_LOG=1 settle what shows."""
import bisect, json, os, re, struct, sys

args = [a for a in sys.argv[1:] if not a.startswith('--')]
if not args: raise SystemExit(__doc__)
rep = args[0]
least = int(args[1]) if len(args) > 1 else 20
show_all = '--all' in sys.argv
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
syms = json.load(open(os.path.join(root, 'build', *(['xd-game'] if '--xd' in sys.argv else []), 'syms_main.json')))['data']
pairs = sorted((a, n) for n, a in syms.items())
addrs = [a for a, _ in pairs]
NOISE = ('lbl_804001F0', 'lbl_80400248', 'lbl_8047AB4', 'lbl_8047AB5', 'lbl_8047AB6', 'lbl_80452500', 'lbl_80452FC8',
         'lbl_80466BC0', 'lbl_80478DCC', 'lbl_804024E8', 'lbl_80478C30', 'lbl_8036CC40', 'lbl_8047AC4', 'lbl_8047AC5',
         'lbl_80454038', 'lbl_804285D0')
MUSYX = (0x8047AF00, 0x8047B100)   # MusyX's small data: sound runs on its own clock


def name(a):
    i = bisect.bisect_right(addrs, a) - 1
    off = a - addrs[i] if i >= 0 else 1 << 30
    return '%s+0x%x' % (pairs[i][1], off) if off < 0x4000 else 'heap'


def s32(x): return x - (1 << 32) if x & 0x80000000 else x


head = open(rep).readline().strip()
print(head)
rows = []
for line in open(rep):
    if line.startswith('#'): continue
    p = line.split()
    a = int(p[0], 16)
    ns, nh, nl = map(int, p[1:4])
    ds, dh, dl = (s32(int(x, 16)) for x in p[4:7])
    ms, mh, ml = map(float, p[7:10])
    last = int(p[11], 16)
    if nh < least or not ns or not nl or name(a).startswith(NOISE) or (last >> 16) == 0xC0DE: continue
    if MUSYX[0] <= a < MUSYX[1] and '--xd' not in sys.argv: continue
    if abs(dh) <= 64 and dh != 0 and abs(s32(last)) < 1 << 20:
        what, bad = 'int %d/%d/%d' % (ds, dh, dl), ds == dh == dl
    else:
        ratio = (ml / nl) / (ms / ns) if ms else 0.0
        what, bad = 'float ratio %.2f (mean change %.4g/%.4g/%.4g)' % (ratio, ms / ns, mh / nh, ml / nl), 0.7 < ratio < 1.3
    if bad or show_all:
        rows.append((-nh, '%08x %-30s %5d/%5d/%5d  %s%s' % (a, name(a), ns, nh, nl, what, '  <- every frame alike' if bad else '')))
for _, r in sorted(rows): print(r)
