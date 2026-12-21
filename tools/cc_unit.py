#!/usr/bin/env python3
"""Compile one game unit in two steps, so that a change to befix.py only re-runs the backend
for the units whose rewritten IR actually changed (ninja restat):
  cc_unit.py ir  SRC OUT.be.ll UNIT SRCPATH SYMS.json [UFLAGS...]   clang -> IR -> befix
  cc_unit.py obj IN.be.ll OUT.o                                       IR -> x86-64 object

The object is ELF for a Linux host. For Windows (COLO_TARGET=windows) the x32 assembly is
rewritten for COFF (tools/coffasm.py) and assembled as a Windows object. For native Apple
silicon (COLO_ARCH=arm64) the IR is arm64's (befix.py --arm64): ELF, with Apple's convention."""
import os, re, runpy, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cflags import P, M, CLANG, CLANG_INC, GAME_CFLAGS, WINDOWS, ARM64
import unit_cache


# (in the object's key: this file itself is not, so a change to how it runs them keeps what they made)
LOWER = ['--target=x86_64-linux-gnux32', '-fno-pic', '-O2', '-Wno-everything', '-S']
ASSEMBLE = ['--target=x86_64-w64-windows-gnu', '-Wno-everything', '-c'] if WINDOWS else ['--target=x86_64-linux-gnu', '-c']
if ARM64:
    LOWER = ['--target=arm64-apple-macos11.0-elf', '-fno-pic', '-O2', '-ffp-contract=off', '-Wno-everything', '-S']
    ASSEMBLE = ['--target=arm64-apple-macos11.0-elf', '-c']


# Windows' status for a program it could not start (STATUS_DLL_INIT_FAILED: a DLL failed to start in it, often one
# another program loads into every program). It comes and goes, so such a run is tried again; the compiler's own
# errors never end with it.
DLL_INIT_FAILED = 0xC0000142


def run(cmd, **kw):
    for tries in (1, 2, 3):
        r = subprocess.run(cmd, **kw)
        if r.returncode != DLL_INIT_FAILED: break
    if r.returncode == DLL_INIT_FAILED:
        sys.stderr.write('cc_unit: %s exited with code %d (0x%08X: Windows could not start it) on %d tries\n'
                         % (os.path.basename(cmd[0]), r.returncode, r.returncode, tries))
        sys.exit(1)
    if r.returncode: sys.exit(r.returncode)


def script(name, argv):
    """run a tool in this process (a Python start per unit is slow on Windows)"""
    old = sys.argv
    sys.argv = [name] + argv
    try:
        runpy.run_path(os.path.join(P, 'tools', name), run_name='__main__')
    finally:
        sys.argv = old


mode = sys.argv[1]
if mode == 'obj':
    inp, out = sys.argv[2], sys.argv[3]
    b = out[:-2]
    key = unit_cache.digest('obj', unit_cache.tool_id('obj'), *LOWER, *ASSEMBLE, unit_cache.read(inp)) if unit_cache.DIR else None
    if key and unit_cache.fetch(key, [('.o', out)]):
        unit_cache.count(True)
        sys.exit(0)
    run(CLANG + LOWER + [inp, '-o', b + '.s'])
    if WINDOWS:
        script('coffasm.py', [b + '.s', b + '.coff.s'])
        run(CLANG + ASSEMBLE + [b + '.coff.s', '-o', out])
    else:
        run(CLANG + ASSEMBLE + [b + '.s', '-o', out])
        if not ARM64: script('fix32s.py', [out])
    if key:
        unit_cache.store(key, [('.o', out)])
        unit_cache.count(False)
    sys.exit(0)

src, out, unit, sp, syms = sys.argv[2:7]
uflags = sys.argv[7:]
b = out[:-len('.be.ll')]
os.makedirs(os.path.dirname(out), exist_ok=True)
flags = list(GAME_CFLAGS)
extra = []
if src.endswith('.cpp'):
    extra = ['-x', 'c++', '-std=gnu++11']
    flags = [f for f in flags if f != '-fgnu89-inline']
# a path relative to the mirror, so that the IR names no folder of this build
rel = os.path.relpath(src, M).replace(os.sep, '/')
cmd = CLANG + flags + extra + uflags + ['-MD', '-MF', out + '.d', '-MQ', out]
report = b + '.json'


def absolute_deps():
    """clang ran in the mirror and names what it found there relative to it, but ninja reads this from
    build/: a name it can't find there would make the unit rebuild every time"""
    mirror = re.sub(rb'([ #])', rb'\\\1', M.encode()).replace(b'$', b'$$') + b'/'
    with open(out + '.d', 'rb') as f: target, colon, deps = f.read().partition(b': ')
    # a name, with its escaped spaces; a line's closing backslash is not one
    deps = re.sub(rb'(?:\\[^\n]|[^\s\\])+', lambda m: m[0] if re.match(rb'/|[A-Za-z]:', m[0]) else mirror + m[0], deps)
    with open(out + '.d', 'wb') as f: f.write(target + colon + deps)


def install(new):
    """keep the old file (and its timestamp) when nothing changed: the backend step is skipped"""
    absolute_deps()
    if os.path.exists(out) and open(out, 'rb').read() == open(new, 'rb').read():
        os.remove(new)
    else:
        os.replace(new, out)


key = None
if unit_cache.DIR:
    # preprocessed, every header the unit reads counts; the line markers would name this folder
    pre = subprocess.run(cmd + ['-E', '-P', rel], cwd=M, capture_output=True)
    if pre.returncode == 0:
        same = [f.replace(P, '').replace(M, '').replace(CLANG_INC, '') for f in flags + extra + uflags]
        key = unit_cache.digest('ir', unit_cache.tool_id('ir'), pre.stdout, *same, unit, sp, unit_cache.read(syms))
        if unit_cache.fetch(key, [('.json', report), ('.be.ll', out + '.tmp')]):
            unit_cache.count(True)
            install(out + '.tmp')
            sys.exit(0)
run(cmd + ['-S', '-emit-llvm', rel, '-o', b + '.ll'], cwd=M)
argv = [b + '.ll', out + '.tmp', '--unit', unit, '--syms', syms, '--srcpath', sp, '--report', report]
if WINDOWS: argv.append('--win64')
if ARM64: argv.append('--arm64')
script('befix.py', argv)
if key:
    unit_cache.store(key, [('.json', report), ('.be.ll', out + '.tmp')])
    unit_cache.count(False)
install(out + '.tmp')
