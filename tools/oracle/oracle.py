#!/usr/bin/env python3
"""The retail game against the port: the same route played into both, game memory compared at checkpoints.

usage: tools/oracle/oracle.py RUN [--every N] [--from N] [--to N] [--section S ...] [--top N] [--keep DIR]

The port keeps the console's memory: its sections at their retail addresses, in the console's byte order. So retail's
memory can be compared with the port's word for word, which nothing else here can do: tools/regress only says
what changed. RUN is a run of tools/regress/routes.py. Its pad reads become a Dolphin movie for the retail disc.

Needs a Dolphin built for this, with its scripts: DOLPHIN_ORACLE (default ~/dolphin-oracle; see its README), the disc
in rom/, and a decomp beside this checkout for the names of things. Retail and the port keep different time, so a
checkpoint is the same field on both only roughly, and the game's random numbers differ: read a difference, don't
assume it. What it leaves out:

* words holding an address of the executable or of a host stack: the port's own;
* the two instructions Dolphin itself patches in this game (its GameSettings/GC6E01.ini);
* thread stacks and the heap arena, with --static.
"""
import argparse, bisect, collections, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'regress'))
import routes  # noqa: E402
ORACLE = os.environ.get('DOLPHIN_ORACLE') or os.path.expanduser('~/dolphin-oracle')
DECOMP = os.environ.get('DECOMP') or os.path.join(os.path.dirname(ROOT), 'pkmn-colosseum')
DISC = os.path.join(ROOT, 'rom', 'GC6E01.iso')
BUTTONS = {0x1000: 'START', 0x0100: 'A', 0x0200: 'B', 0x0008: 'UP', 0x0004: 'DOWN', 0x0002: 'RIGHT', 0x0001: 'LEFT', 0x0800: 'Y', 0x0400: 'X'}
POLLS_PER_READ, FIRST_POLL = 2, -114     # measured: the game polls twice a field, and starts late
DOLPHIN_PATCHES = {0x801CFC2C, 0x801CFC7C}


def movie_script(spec, path):
    hold = int(spec.get('env', {}).get('COLO_INPUT_HOLD', 6))
    lines = []
    for entry in filter(None, spec.get('env', {}).get('COLO_INPUT', '').split(',')):
        part = entry.split(':')
        first, last = map(int, part[0].split('-')) if '-' in part[0] else (int(part[0]), int(part[0]) + hold)
        tokens = [name for bit, name in BUTTONS.items() if int(part[1], 16) & bit]
        if len(part) >= 4: tokens.append('stick=%d,%d' % (128 + int(part[2]), 128 + int(part[3])))
        if tokens: lines.append('%d-%d %s' % (first * POLLS_PER_READ + FIRST_POLL, last * POLLS_PER_READ + FIRST_POLL, ' '.join(tokens)))
    open(path, 'w').write('\n'.join(lines) + '\n')


def retail(spec, work, start, every, last):
    script, movie, ranges = work + '/route.txt', work + '/route.dtm', work + '/mem1.txt'
    movie_script(spec, script)
    subprocess.run([sys.executable, ORACLE + '/scripts/make_dtm.py', '-o', movie, '--polls', str(last * 3), '--script', script, '--game', 'GC6E01'],
                   check=True, stdout=subprocess.DEVNULL)
    open(ranges, 'w').write('0x80000000 0x1800000 mem1\n')
    out = ORACLE + '/runs/colo-oracle'
    subprocess.run([sys.executable, ORACLE + '/scripts/run_oracle.py', '--game', DISC, '--movie', movie, '--ranges', ranges, '--start', str(start),
                    '--every', str(every), '--frames', str(last + 2), '--out', out, '--timeout', '900'], check=True, stdout=subprocess.DEVNULL)
    dumps = {}
    field = None
    for line in open(out + '/trace.txt'):
        if line.startswith('F '): field = int(line.split()[1])
        elif line.startswith('D mem1 '):
            dumps[field] = bytes.fromhex(line.split()[3])
    shutil.rmtree(out, ignore_errors=True)
    return dumps


def port(spec, work, fields):
    dump = work + '/port'
    os.makedirs(dump, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(('SMS_', 'COLO_'))}
    env.update({'COLO_DETERMINISTIC': '1', 'COLO_INPUT_ONLY': '1', 'COLO_AUDIO': '0', 'SMS_HEADLESS': '1', 'SMS_TEXTURE_PACKS': '0',
                'SMS_GX_SHADER_CACHE': dump + '/gx.bin', 'XDG_DATA_HOME': dump, 'XDG_STATE_HOME': dump, 'XDG_CACHE_HOME': dump,
                'COLO_STATE_HASH': ','.join(map(str, fields)), 'COLO_EXIT_AT': str(max(fields) + 2), 'COLO_STATE_DUMP': dump})
    env.update(spec.get('env', {}))
    subprocess.run(['setarch', 'x86_64', '-R', ROOT + '/build/colosseum', DISC], cwd=ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    return {n: open('%s/mem1-%d.bin' % (dump, n), 'rb').read() for n in fields}


def symbols():
    syms = []
    for l in open(DECOMP + '/config/GC6E01/symbols.txt'):
        m = re.match(r'^(\S+) = (\.\w+):0x([0-9A-F]+);.*?size:0x([0-9A-F]+)', l)
        if m and int(m.group(3), 16) >= 0x80000000: syms.append((int(m.group(3), 16), int(m.group(4), 16), m.group(1), m.group(2)))
    syms.sort()
    return syms


def own_address(v):
    """the port's: an address of the executable, or of a stack, in either byte order"""
    return v[0] in (0x20, 0x70, 0x71, 0x7F) or v[3] in (0x20, 0x70, 0x71, 0x7F)


def compare(a, b, syms, keys, sections, top):
    bounds = collections.OrderedDict()
    for s in syms:
        x = bounds.setdefault(s[3], [s[0], s[0] + s[1]])
        x[0] = min(x[0], s[0]); x[1] = max(x[1], s[0] + s[1])
    def name(addr):
        i = bisect.bisect_right(keys, addr) - 1
        return syms[i][2] if i >= 0 and syms[i][0] <= addr < syms[i][0] + max(syms[i][1], 1) else None
    counts, named = {}, {}
    for sec, (lo, hi) in bounds.items():
        diff = [o for o in range(lo - 0x80000000, hi - 0x80000000, 4)
                if a[o:o + 4] != b[o:o + 4] and not own_address(b[o:o + 4]) and o + 0x80000000 not in DOLPHIN_PATCHES]
        counts[sec] = len(diff)
        named[sec] = collections.Counter(name(o + 0x80000000) for o in diff)
    print('  ' + ', '.join('%s %d' % (s, n) for s, n in counts.items()))
    for sec in sections:
        for n, k in named.get(sec, collections.Counter()).most_common(top): print('    %6d %s' % (k, n))
    return counts


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('run', choices=list(routes.RUNS))
    ap.add_argument('--every', type=int, default=600)
    ap.add_argument('--from', dest='start', type=int, default=2500)
    ap.add_argument('--to', type=int, default=None)
    ap.add_argument('--section', action='append', default=[])
    ap.add_argument('--top', type=int, default=12)
    a = ap.parse_args()
    spec = routes.RUNS[a.run]
    last = a.to or spec['exit_at']
    fields = list(range(a.start, last, a.every))
    work = tempfile.mkdtemp(prefix='colo-oracle.')
    try:
        r = retail(spec, work, a.start, a.every, fields[-1])
        p = port(spec, work, fields)
        syms = symbols(); keys = [s[0] for s in syms]
        for n in fields:
            if n in r and n in p:
                print('field %d' % n)
                compare(r[n], p[n], syms, keys, a.section, a.top)
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == '__main__':
    main()
