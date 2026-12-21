#!/usr/bin/env python3
"""Run the same scripted play on two builds and compare what they draw, play and hold in memory.

  tools/compare_builds.py A B --disc GC6E01.iso [--backend vulkan] [--seconds 90] [scenario ...]

A and B are folders holding build/colosseum: two checkouts, or one built with COLO_ARCH=x86_64 and one
native. With COLO_DETERMINISTIC=1 a run depends only on its input, so two runs of one build give the same
bytes, and what differs between two builds is a real difference. Each scenario runs in its own HOME, so
saves on this computer are not touched.

Scenarios: newgame (title, new game, the Pokemon screens), movies (none skipped), battle:N (encounter N,
through COLO_TEST_BATTLE), walk:SEED (random play in the field). The default is all of the first three.

Each reports how many captures match byte for byte, whether the audio does, and how many words of MEM1
differ at the last dump, sorted by what they are. Expect some: pointers into each build's own image
differ, and arm64 starts locals at zero where x86's hold whatever the stack did (see the README).
"""
import argparse, os, random, re, shutil, struct, subprocess, sys, tempfile
from collections import Counter

A_PRESS = 0x100
START = 0x1000


def through_title():
    return [f'{t}:{START | A_PRESS:x}' for t in range(400, 1400, 30)]


def scenario(name):
    """environment, and the retraces to dump MEM1 at"""
    env = {'COLO_SKIP_MEMCARD': '1', 'COLO_AUTO_YES': '1', 'COLO_SKIP_MOVIES': '1'}
    shots = range(100, 3100, 100)
    if name == 'newgame':
        env['COLO_INPUT'] = ','.join(f'{t}:{START | A_PRESS:x}' for t in range(400, 6000, 30))
    elif name == 'movies':
        del env['COLO_SKIP_MOVIES']
        env['COLO_INPUT'] = ','.join(f'{t}:{START | A_PRESS:x}' for t in range(4000, 6000, 40))
        shots = range(120, 5000, 160)
    elif name.startswith('battle:'):
        n = int(name[7:])
        r = random.Random(n)
        keys = [A_PRESS] * 5 + [0x4, 0x8, 0x2, 0x1, 0x200]
        presses, t = [], 1500
        while t < 30000:
            presses.append(f'{t}:{r.choice(keys):x}')
            t += r.choice([25, 35, 50])
        env['COLO_TEST_BATTLE'] = f'1450:{n}'
        env['COLO_INPUT'] = ','.join(through_title() + presses)
        shots = range(1500, 30000, 500)
    elif name.startswith('walk:'):
        r = random.Random(int(name[5:]))
        keys = [A_PRESS] * 3 + [0x200, START, 0x400, 0x800, 0x8, 0x4, 0x2, 0x1, 0x40, 0x20]
        presses, t = [], 1400
        while len(presses) < 3000:
            d = r.choice([4, 8, 12, 20, 40, 80])
            b = r.choice(keys) if r.random() < .8 else 0
            presses.append(f'{t}-{t + d}:{b:x}:{r.choice([0, 0, 127, -127, 90, -90])}:{r.choice([0, 0, 127, -127, 90, -90])}')
            t += d + r.choice([0, 2, 6, 10])
        env['COLO_INPUT'] = ','.join(through_title() + presses)
        shots = range(1500, 40000, 1500)
    else:
        sys.exit(f'no scenario {name}')
    env['SMS_WINDOW_SHOTS'] = ','.join(str(s) for s in shots)
    return env


def run(root, disc, env, out, seconds):
    """one build, one scenario, in folder out; the number of crash reports"""
    home = os.path.join(out, 'home')
    os.makedirs(home)
    log = open(os.path.join(out, 'log.txt'), 'w')
    e = dict(os.environ, HOME=home, SMS_SHOT_DIR=out, COLO_DETERMINISTIC='1', COLO_INPUT_ONLY='1', COLO_DUMP_MEM=out,
             COLO_AUDIO_WAV=os.path.join(out, 'audio.wav'), SMS_GX_SHADER_CACHE=os.path.join(home, 'gx-programs.bin'), **env)
    p = subprocess.Popen([os.path.join(root, 'build', 'colosseum'), disc], cwd=root, env=e, stdout=log, stderr=log)
    try: p.wait(seconds)
    except subprocess.TimeoutExpired:
        p.terminate()
        p.wait()
    log.close()
    crashes = os.path.join(home, '.local', 'state', 'colo-port', 'crashes')
    return len(os.listdir(crashes)) if os.path.isdir(crashes) else 0


def pixels(path):
    data = open(path, 'rb').read()
    m = re.match(rb'P6\s+(\d+)\s+(\d+)\s+(\d+)\s', data)
    return data[m.end():]


def compare_captures(a, b):
    names = sorted(n for n in set(os.listdir(a)) & set(os.listdir(b)) if n.endswith('.ppm'))
    different = [n for n in names if pixels(os.path.join(a, n)) != pixels(os.path.join(b, n))]
    return len(names), different


def compare_audio(a, b):
    """seconds compared, and the second they first differ at (None: identical)"""
    try:
        x = open(os.path.join(a, 'audio.wav'), 'rb').read()[44:]
        y = open(os.path.join(b, 'audio.wav'), 'rb').read()[44:]
    except OSError:
        return 0, None
    n = max(0, min(len(x), len(y)) - 8192)   # the last block of a stopped run may not be written
    for at in range(0, n, 4096):
        if x[at:at + 4096] != y[at:at + 4096]: return n // 128000, at / 128000
    return n // 128000, None


def compare_memory(a, b):
    names = sorted(n for n in set(os.listdir(a)) & set(os.listdir(b)) if n.endswith('.bin'))
    if not names: return None
    x, y = (open(os.path.join(d, names[-1]), 'rb').read() for d in (a, b))
    wa, wb = (struct.unpack(f'>{len(v) // 4}I', v) for v in (x, y))
    own = lambda v: 0x20000000 <= v < 0x30000000 or 0x70000000 <= v < 0x80000000
    kinds = Counter()
    for p, q in zip(wa, wb):
        if p == q: continue
        kinds['pointers into each build\'s image' if own(p) and own(q) else 'zero in one, stack contents in the other' if not p or not q else 'other'] += 1
    return len(wa), kinds


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('a'); ap.add_argument('b')
    ap.add_argument('--disc', required=True)
    ap.add_argument('--backend', default='vulkan')
    ap.add_argument('--seconds', type=int, default=90)
    ap.add_argument('--keep', help='keep the captures in this folder')
    ap.add_argument('scenarios', nargs='*', default=['newgame', 'movies', 'battle:1'])
    args = ap.parse_intermixed_args()
    work = args.keep or tempfile.mkdtemp(prefix='colo-compare-')
    base = {'SMS_GX_SCALE': '1', 'SMS_GX_BACKEND': args.backend, 'COLO_WIDESCREEN': '4:3', 'SMS_WINDOW_SIZE': '640x480'}
    failed = False
    for name in args.scenarios:
        env = {**base, **scenario(name)}
        env['COLO_DUMP_MEM_AT'] = env['SMS_WINDOW_SHOTS'].split(',')[-1]
        folders = [os.path.join(work, re.sub(r'\W', '_', name), side) for side in 'ab']
        for f in folders: shutil.rmtree(f, ignore_errors=True); os.makedirs(f)
        procs = []
        import concurrent.futures as cf
        with cf.ThreadPoolExecutor(2) as pool:
            crashes = list(pool.map(lambda r: run(r[0], os.path.abspath(args.disc), env, r[1], args.seconds), zip((args.a, args.b), folders)))
        total, different = compare_captures(*folders)
        seconds, first = compare_audio(*folders)
        memory = compare_memory(*folders)
        print(f'{name}: {total - len(different)} of {total} captures identical; '
              f'audio {seconds} s {"identical" if first is None else f"differs from {first:.1f} s"}; crashes {crashes}')
        if different: print('  different:', ' '.join(different[:12]))
        if memory: print(f'  MEM1 at the last dump: {sum(memory[1].values())} of {memory[0]} words differ:', dict(memory[1]))
        failed = failed or bool(different) or first is not None or any(crashes)
    if not args.keep: shutil.rmtree(work, ignore_errors=True)
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
