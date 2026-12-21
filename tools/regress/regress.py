#!/usr/bin/env python3
"""Regression checks: scripted headless runs, hashed and compared with a recorded baseline.

usage: tools/regress/regress.py [--check | --record] [options] CHECK...

CHECK is a group (quick, all) or one run (--list shows them). Every run uses the deterministic clock
(COLO_DETERMINISTIC, host/os.c), the real movies, no settings, no texture packs and an empty memory
card, so the same build and input do the same thing every time. A run's items are:

  frame:N  a hash of a frame drawn, by Mesa's software renderer so that the GPU doesn't matter
  audio    a hash of all the sound the game made
  log:TEXT the times a log line the run must reach appears
  state@N  a hash of the game's memory at retrace N: only for a run against itself, and not kept

--check (the default) compares each run with tools/regress/baseline.txt and fails on a difference in
what the game showed or played, on a crash, or on a run that doesn't reach its end. --record replaces
the baseline entries of the runs it made: only do that when the difference is one you can explain.
Memory hashes aren't in the baseline: stale bytes in game memory change with code size and stack
layout when nothing the game does has, so they said more about the build than the game. To see where
two builds' memory differs, use tools/regress/memdiff.py.

Each run is made twice unless --once is given, and the two must agree: a run that differs from itself
says nothing about the build. The disc isn't in CI (it stops at the disc check), so these run on a machine
that has one. Nothing is built: the executable is taken as it is from build/colosseum, or --exe.
"""
import argparse
import hashlib
import os
import platform
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.join(ROOT, 'tools', 'regress')
BASELINE = os.path.join(HERE, 'baseline.txt')
sys.path.insert(0, HERE)
from routes import RUNS, GROUPS  # noqa: E402


# stale stack bytes reach game memory (host/os.c), and with them any host pointer in them
MESA_EGL = '/usr/share/glvnd/egl_vendor.d/50_mesa.json'
NO_ASLR = ['setarch', platform.machine(), '-R'] if sys.platform.startswith('linux') and shutil.which('setarch') else []


def base_env(work, frames):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('SMS_', 'COLO_'))}
    env.update({
        'COLO_DETERMINISTIC': '1',
        'COLO_INPUT_ONLY': '1',
        'COLO_AUDIO': '0',
        'COLO_HD_MODELS': '0',   # retail's models; story-hd is the run with the HD ones
        'SMS_HEADLESS': '1',
        'SMS_TEXTURE_PACKS': '0',
        'SMS_GX_SHADER_CACHE': os.path.join(work, 'gx.bin'),
        'XDG_DATA_HOME': work,
        'XDG_STATE_HOME': work,
        'XDG_CACHE_HOME': work,
    })
    if frames:   # frame hashes depend on the renderer: every machine uses this one
        env.update({'SMS_GX_BACKEND': 'opengl', 'LIBGL_ALWAYS_SOFTWARE': '1', 'GALLIUM_DRIVER': 'llvmpipe'})
        if os.path.exists(MESA_EGL):
            env['__EGL_VENDOR_LIBRARY_FILENAMES'] = MESA_EGL   # or a GPU's driver takes EGL first
    return env


def file_hash(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()[:16]


def one(name, exe, disc, keep_dir, frames):
    """one run of a route: its items, or an error"""
    spec = RUNS[name]
    work = tempfile.mkdtemp(prefix='colo-regress-%s.' % name, dir=keep_dir)
    env = base_env(work, frames)
    env.update(spec.get('env', {}))
    env['COLO_STATE_HASH'] = ','.join(str(n) for n in spec['state'])
    env['COLO_EXIT_AT'] = str(spec['exit_at'])
    if frames and spec.get('frames'):
        dump = os.path.join(work, 'frames')
        os.makedirs(dump)
        env.update({'SMS_GX_DUMP_DIR': dump, 'SMS_GX_DUMP_EVERY': str(spec['frames'][2]),
                    'SMS_GX_DUMP_FROM': str(spec['frames'][0]), 'SMS_GX_DUMP_TO': str(spec['frames'][1])})
    wav = os.path.join(work, 'audio.wav')
    env['COLO_AUDIO_WAV'] = wav
    log_path = os.path.join(work, 'run.log')
    t0 = time.time()
    with open(log_path, 'wb') as log:
        p = subprocess.Popen(NO_ASLR + [exe, disc], cwd=os.path.dirname(os.path.dirname(exe)), env=env, stdout=log,
                             stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            code = p.wait(spec.get('timeout', 1800))
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)
            p.wait()
            code = 'timeout'
    text = open(log_path, errors='replace').read()
    items, error = {}, None
    for m in re.finditer(r'^state @(\d+) ([0-9a-f]+)$', text, re.M):
        items['state@' + m.group(1)] = m.group(2)
    for want in spec.get('log', []):
        items['log:' + want] = str(text.count(want))
    if frames and spec.get('frames'):
        for f in sorted(os.listdir(dump)):
            items['frame:' + f] = file_hash(os.path.join(dump, f))
    if os.path.exists(wav):
        items['audio'] = file_hash(wav)
    if code != 0:
        error = 'exit %s' % code
    elif 'crash report' in text:
        error = 'crash report'
    elif frames and 'renderer llvmpipe' not in text:
        error = 'frames not drawn by llvmpipe: --no-frames leaves them out'
    missing = [n for n in spec['state'] if 'state@%d' % n not in items]
    if missing and not error:
        error = 'no state at %s' % missing[:3]
    kept = None
    if error:
        kept = os.path.join(keep_dir, 'failed-%s.log' % name)
        shutil.copy(log_path, kept)
    shutil.rmtree(work, ignore_errors=True)
    return {'name': name, 'items': items, 'error': error, 'seconds': time.time() - t0, 'log': kept}


def read_baseline():
    base = {}
    if os.path.exists(BASELINE):
        for line in open(BASELINE):
            if line.strip() and not line.startswith('#'):
                run, item, value = line.rstrip('\n').split('\t')
                base.setdefault(run, {})[item] = value
    return base


def write_baseline(base):
    with open(BASELINE, 'w') as f:
        f.write('# tools/regress/regress.py --record: run, item, value\n')
        for run in sorted(base):
            for item in sorted(base[run]):
                f.write('%s\t%s\t%s\n' % (run, item, base[run][item]))


def kept(items):
    """what a baseline holds: all of a run's items but its memory hashes"""
    return {k: v for k, v in items.items() if not k.startswith('state@')}


def differences(want, got):
    out = []
    for item in sorted(set(want) | set(got)):
        if want.get(item) != got.get(item):
            out.append('%s: %s, was %s' % (item, got.get(item, 'missing'), want.get(item, 'missing')))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('checks', nargs='*')
    ap.add_argument('--record', action='store_true')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--once', action='store_true', help='make each run once, without checking it against itself')
    ap.add_argument('--no-frames', action='store_true', help="leave out drawn frames: quicker, and for a machine without Mesa's llvmpipe")
    ap.add_argument('--exe', default=os.path.join(ROOT, 'build', 'colosseum'))
    ap.add_argument('--disc', default=os.path.join(ROOT, 'rom', 'GC6E01.iso'))
    ap.add_argument('--work', default=None, help='where runs and failed logs go (default: the system temporary folder)')
    ap.add_argument('--jobs', type=int, default=2)
    a = ap.parse_args()
    if a.list:
        for name, spec in RUNS.items():
            print('%-14s %s' % (name, spec['desc']))
        return 0
    names = []
    for c in a.checks or ['quick']:
        for n in GROUPS.get(c, [c]):
            if n not in RUNS:
                raise SystemExit('no run or group named %s' % n)
            if n not in names:
                names.append(n)
    if not os.path.exists(a.disc):
        raise SystemExit('no disc image at %s (--disc)' % a.disc)
    work = a.work or tempfile.mkdtemp(prefix='colo-regress.')
    os.makedirs(work, exist_ok=True)
    jobs = [n for n in names for _ in range(1 if a.once else 2)]
    with ThreadPoolExecutor(a.jobs) as ex:
        results = list(ex.map(lambda n: one(n, a.exe, a.disc, work, not a.no_frames), jobs))
    base, failed = read_baseline(), 0
    for name in names:
        rs = [r for r in results if r['name'] == name]
        problems = [r['error'] + (' (%s)' % r['log'] if r['log'] else '') for r in rs if r['error']]
        if len(rs) == 2 and not problems:
            problems += ['differs from itself: ' + d for d in differences(rs[0]['items'], rs[1]['items'])]
        if not problems:
            if a.record:
                keep = {k: v for k, v in base.get(name, {}).items() if k.startswith('frame:')} if a.no_frames else {}
                base[name] = {**keep, **kept(rs[0]['items'])}
            elif name not in base:
                problems.append('no baseline: --record it')
            else:
                want = {k: v for k, v in base[name].items() if not (a.no_frames and k.startswith('frame:'))}
                problems += differences(want, kept(rs[0]['items']))
        print('%-4s %-14s %5.0f s' % ('FAIL' if problems else 'ok', name, max(r['seconds'] for r in rs)), flush=True)
        for p in problems[:8]:
            print('     ' + p)
        failed += bool(problems)
    if a.record and not failed:
        write_baseline(base)
    if not a.work:
        shutil.rmtree(work, ignore_errors=True) if not failed else print('logs in ' + work)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
