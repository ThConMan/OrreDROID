"""Shared settings for compiling game units (imported by cc_unit.py, fixconf.py, prep.py).

Environment:
  COLO_PORT       the port's checkout (default: this file's parent directory)
  COLO_MIRROR     the compilable copy of the decomp (default: $COLO_PORT/build/mirror)
  COLO_CLANG      the clang command, may be several words ("zig clang") (default: clang)
  COLO_CLANG_INC  clang's own headers (stddef.h, stdarg.h ...) (default: asked from clang)
  COLO_TARGET     linux, windows, ios or android: the object format and calling convention of the host
                  (default: the system this runs on)
  COLO_ARCH       macOS: arm64 for native Apple silicon, x86_64 otherwise (tools/env.sh sets it)

Run as a script, it checks that the compiler works and stops with the reason if it does not.
"""
import os, shlex, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
M = os.environ.get('COLO_MIRROR', game.B + '/mirror')
CLANG = shlex.split(os.environ.get('COLO_CLANG', 'clang'), posix=True)
TARGET = os.environ.get('COLO_TARGET') or ('windows' if sys.platform in ('win32', 'cygwin', 'msys') else 'linux')
WINDOWS = TARGET == 'windows'
IOS = TARGET == 'ios'   # a static library of iPhone objects, which any system can compile
ANDROID = TARGET == 'android'
ARM64 = IOS or ANDROID or sys.platform == 'darwin' and os.environ.get('COLO_ARCH') == 'arm64'


def compiler_problem(code):
    """why the compiler exited with this code, in words"""
    code &= 0xffffffff
    if code == 0xc0000139: why = 'it needs a newer Windows than this one (0xC0000139: entry point not found)'
    elif code == 0xc0000135: why = 'a DLL it needs is missing (0xC0000135)'
    else: why = 'it exited with code %d' % code
    return 'the compiler (%s) failed: %s. Set COLO_CLANG and COLO_CLANG_INC to a clang 19 or newer that runs here.' % (' '.join(CLANG), why)


def run_compiler(args, **kw):
    try:
        return subprocess.run(CLANG + args, capture_output=True, text=True, errors='replace', **kw)
    except OSError as e:
        raise SystemExit('the compiler (%s) could not start: %s. Set COLO_CLANG to a clang 19 or newer.' % (' '.join(CLANG), e))


def _clang_inc():
    e = os.environ.get('COLO_CLANG_INC')
    if e: return e
    r = run_compiler(['-print-resource-dir'])
    if r.returncode or not r.stdout.strip(): raise SystemExit(compiler_problem(r.returncode) + '\n' + r.stderr[-1000:])
    return r.stdout.strip().replace(os.sep, '/') + '/include'


CLANG_INC = _clang_inc()
# split first and fill the paths in after, so that a path with a space stays one argument
if game.XD:
    # XD is compiled as the console's compiler saw it (__MWERKS__): those are the branches that match the retail
    # bytes, so structures have the console's layout and the DOL's own data is used where it lies, as for
    # Colosseum. (The decomp's other branches are for a native 64-bit port that converts data as it loads it.)
    _GAME = ('-include @P@/port_include/colo_compat.h -include @P@/port_include/xd_compat.h -I@M@/include -I@M@/include/libc -I@M@/geninclude -I@M@ '
             '-D__MWERKS__=0x2407 -DCOLO_XD=1 -DBUILD_VERSION=0 -DVERSION_GXXE01 -DNDEBUG=1 -fms-extensions -fshort-wchar ')
else:
    _GAME = '-include @P@/port_include/colo_compat.h -include @P@/port_include/colo_protos.h -I@M@/include -I@M@/geninclude -I@M@ -DBUILD_VERSION=0 -DVERSION_GC6E01 -DNDEBUG=1 -DTARGET_PC=1 '
GAME_CFLAGS = [f.replace('@INC@', CLANG_INC).replace('@P@', P).replace('@M@', M) for f in
               ('--target=x86_64-linux-gnux32 -fno-pic -fsigned-char -fno-builtin -ffreestanding -nostdinc -isystem @INC@ '
                + _GAME +
                '-std=gnu99 -Wno-everything -Wno-error=implicit-function-declaration -Wno-error=implicit-int -Wno-error=int-conversion '
                '-Wno-error=incompatible-pointer-types -Wno-error=return-type -Wno-error=incompatible-function-pointer-types '
                '-fmacro-prefix-map=@M@/= -fmacro-prefix-map=@P@/= -fno-discard-value-names -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fgnu89-inline -O0 -Xclang -disable-O0-optnone -g0'
                ).split()] + shlex.split(os.environ.get('COLO_EXTRA_CFLAGS', ''))
if WINDOWS:
    GAME_CFLAGS.append('-DCOLO_WIN64=1')
# (x86 has no fused multiply-add to contract to; arm64 would round differently from the console)
# Some of the decomp reads locals it never set: `Vec vel` with only the fields a particle script
# names filled in. What such a read gives is whatever the stack held: 0 in the x86 builds, where
# it matters, and arm64's frames hold other things, so they start as zero (in either byte order).
if ARM64:
    GAME_CFLAGS += ['-ffp-contract=off', '-ftrivial-auto-var-init=zero']


# the target, the headers and the version the game needs, on a file that uses all three
CHECK = '#include <stddef.h>\n#if __clang_major__ < 19\n#error clang 19 or newer is needed\n#endif\nsize_t colo_check;\n'

if __name__ == '__main__':
    r = run_compiler(['--target=x86_64-linux-gnux32', '-ffreestanding', '-nostdinc', '-isystem', CLANG_INC, '-S', '-emit-llvm', '-x', 'c', '-', '-o', '-'], input=CHECK)
    if r.returncode: raise SystemExit(compiler_problem(r.returncode) + '\n' + r.stderr[-1000:])
