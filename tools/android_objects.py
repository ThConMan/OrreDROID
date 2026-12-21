#!/usr/bin/env python3
"""Build Android arm64 AOT objects from a game's befix --arm64 IR and link metadata.

COLO_GAME selects colosseum/xd; COLO_CLANG selects clang 19+ (with ld.lld and
llvm-nm alongside it). No Android SDK is needed for these freestanding objects.
For fresh IR use COLO_TARGET=android and ninja -f build/build.ninja game-ir.
Input build and link directories are read-only; output defaults to build/android
(build/xd-game/android for XD). Include game-objects.cmake from native CMake,
compile ORRE_GAME_SOURCES with host headers and link ORRE_GAME_OBJECTS directly.
Do not apply --wrap again. The native link must hide game symbols and retain the
colo_fixups section. Embed data.elf separately in the Android runtime.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import sys


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--input-build', required=True)
    p.add_argument('--link-dir', required=True)
    p.add_argument('--libc', required=True)
    p.add_argument('--host', required=True)
    p.add_argument('--syms')
    p.add_argument('--redefine')
    p.add_argument('--output')
    p.add_argument('--jobs', type=int, default=8)
    args = p.parse_args()
    import ios_objects as aot
    source, link = Path(args.input_build).resolve(), Path(args.link_dir).resolve()
    out = Path(args.output or (aot.game.B + '/android')).resolve()
    if out == source or source in out.parents:
        p.error('Output must be outside the read-only input build directory')
    if args.jobs < 1: p.error('--jobs must be positive')
    syms = Path(args.syms) if args.syms else link / 'syms.ld'
    redefine = Path(args.redefine) if args.redefine else link / 'redefine.txt'
    for path in [syms, redefine, Path(args.libc), Path(args.host), source / 'game_objs.json', source / 'syms_main.json'] + [link / f for f in ('fntab.c', 'stubs.c', 'rels.c')]:
        if not path.is_file(): p.error('Missing input: ' + str(path))
    out.mkdir(parents=True, exist_ok=True)
    # Never leave a successful manifest after a failed rebuild.
    manifest = out / 'game-objects.cmake'
    manifest.unlink(missing_ok=True)
    aot.ANDROID, aot.PREFIX = True, ''
    aot.TRIPLE = aot.DATA_TRIPLE = 'aarch64-linux-android26'
    aot.LAYOUT = 'e-m:e-i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128-Fn32'
    aot.game.B, aot.OBJ, aot.OUT = source.as_posix(), (source / 'obj').as_posix(), out.as_posix()
    host_names = set(Path(args.host).read_text().split())
    # XD's retail halt setup copies a PowerPC exception handler into a guest
    # vector. The Android host uses the OS's signal handlers.
    if aot.game.XD:
        host_names.add('_Z13GSgfxHaltInitv')
    host_file = out / 'android-host.txt'
    host_file.write_text('\n'.join(sorted(host_names)) + '\n')
    sys.argv = [sys.argv[0], str(syms), str(redefine), args.libc, str(host_file), str(args.jobs)]
    if aot.main(): return 1
    report = json.loads((out / 'report.json').read_text())
    host = host_names
    renamed = {n[len('colo_game_'):]: n for n in report['libc_renamed']}
    gen = out / 'gen'
    gen.mkdir(exist_ok=True)
    table = (link / 'fntab.c').read_text()
    table = re.sub(r'__asm__\("([^"]+)"\)', lambda m: '__asm__("%s")' % renamed.get(m[1], m[1]), table)
    (gen / 'fntab.c').write_text(table, newline='\n')
    for name in ('stubs.c', 'rels.c'): shutil.copyfile(link / name, gen / name)
    shutil.copyfile(out / 'fns.c', gen / 'fns.c')
    wrapped = set(report['wrapped'])
    # A newly added host wrapper may be absent from the symbol list captured
    # by the desktop launcher. Wrapped game calls already identify that need.
    available_wrappers = host | set(report['needed'])
    jumps = {n: '__wrap_' + n for n in wrapped if n not in host and '__wrap_' + n in available_wrappers}
    jumps.update({'__real_' + n: n for n in wrapped if n in host and '__real_' + n not in report['defined']})
    (gen / 'wraps.S').write_text('.text\n.p2align 2\n' + ''.join(
        '.global "{0}"\n.hidden "{0}"\n.type "{0}", %function\n"{0}":\n  b "{1}"\n.size "{0}", .-"{0}"\n'.format(n, target)
        for n, target in sorted(jumps.items())) + '.section .note.GNU-stack,"",%progbits\n', newline='\n')
    objects = [(out / 'obj' / f.relative_to(source / 'obj')).as_posix()[:-len('.be.ll')] + '.o' for f in sorted((source / 'obj').rglob('*.be.ll'))]
    sources = [(gen / n).as_posix() for n in ('fntab.c', 'stubs.c', 'rels.c', 'fns.c', 'wraps.S')]
    (out / 'objects.rsp').write_text('\n'.join('"%s"' % f for f in objects) + '\n', newline='\n')
    manifest.write_text(''.join('set(%s\n%s\n)\n' % (name, '\n'.join('  "%s"' % f for f in files)) for name, files in [('ORRE_GAME_OBJECTS', objects), ('ORRE_GAME_SOURCES', sources)]) +
                        'set(ORRE_GAME_DATA "%s")\nset_source_files_properties(${ORRE_GAME_OBJECTS} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)\n' % (out / 'data.elf').as_posix(), newline='\n')
    print('CMake inputs:', manifest)
    return 0


if __name__ == '__main__':
    sys.exit(main())
