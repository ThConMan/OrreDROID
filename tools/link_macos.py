"""The macOS link (tools/link.py hands over here): a native executable, arm64 on Apple silicon and
x86_64 on Intel (or for Rosetta 2).

Mach-O has no absolute relocations for what game objects hold (retail addresses, x32 code), and an
arm64 executable cannot choose its address, so the game objects keep their ELF form and ld.lld links
them into an image at 0x20000000 in the game's addresses (build/link/game.elf; on arm64 that is above
COLO_BASE, see host/colo.h). The executable (Apple's ld; on x86_64 at 0x10000000 with a 64 KiB
__PAGEZERO so all of it is below 4 GiB) carries that image in its __COLO,__game section and
host/macos.c maps it at startup. Between the two:

* game -> host: every symbol the image leaves undefined (a host function, a C library
  function, a stub of link.py's), and every game function the host also defines (on Linux the
  host's comes first in the link and wins: the game's is weakened here), is an import:
  imports.s gives the image a jump through a slot of that name, host_imports.s the executable's
  addresses for the slots in the same order, and host/macos.c fills them;
* host -> game: every symbol the host names that the image defines becomes an absolute symbol
  at its address (game_exports.s), as do the image's __real_<name> for --wrap and its
  constructor list. On arm64 a call cannot reach the image, so a function is a small jump to it.
"""
import os, re, shutil, subprocess, sys


def apple_ld_messages(text):
    """What Apple's ld said when the executable failed to link, without what hides it: before each address-range
    error, ld64 (Xcode 14 and older) lists the whole section layout ("final section layout:" and a line per section),
    and with many such errors those lists filled every line shown, so the error itself never showed. Also without
    clang's "linker command failed" line and the -no_pie warning."""
    said, layout = [], False
    for l in text.splitlines():
        s = l.strip()
        if s == 'final section layout:':
            layout = True
            continue
        if layout and re.match(r'^__\w+/__\w+ addr=0x', s): continue
        layout = False
        if s and '-no_pie is deprecated' not in s and not s.startswith('clang: error: linker command failed'):
            said.append(l)
    return said


def link(g):
    P, B, L, EXE, S = g['P'], g['B'], g['L'], g['EXE'], g['S']   # S: the shared build folder (deps, renderer), XD's B being build/xd-game
    objs, host_objs, gen_objs = g['objs'], g['host_objs'], g['gen_objs']
    hd, hu, hwhere, gwhere = g['hd'], g['hu'], g['hwhere'], g['gwhere']
    libc, stub_funcs = g['libc'], set(g['stub_funcs'])
    OBJCOPY, NM, LLD, sh = g['OBJCOPY'], g['NM'], g['LLD'], g['sh']
    wrapped = re.findall(r'--wrap=(\w+)', g['WRAP'])
    ARM64 = g['ARM64']
    BASE = 0x800000000 if ARM64 else 0   # COLO_BASE (host/colo.h)
    from concurrent.futures import ThreadPoolExecutor

    def write_if_changed(path, text):
        if not os.path.exists(path) or open(path).read() != text: open(path, 'w').write(text)

    def asm_name(n):   # a symbol name as the assemblers take it
        return n if re.match(r'^[A-Za-z_.$][A-Za-z0-9_.$]*$', n) else '"%s"' % n

    # ---- the host's own definitions win over the game's (as with the Linux link's order)
    host_obj_defs = {n for n, ws in hwhere.items() if any('.a:' not in w and '.a[' not in w for w in ws)}
    # (what an earlier link weakened still counts: it is in the objects, where the scan no longer finds it)
    weakened = set(open(L + '/weaken.txt').read().split()) if os.path.exists(L + '/weaken.txt') else set()
    dup = sorted(n for n in host_obj_defs if (n in gwhere or n in weakened and n in g['gd']) and n != 'main')
    write_if_changed(L + '/weaken.txt', ''.join(n + '\n' for n in dup))
    weak_objs = sorted({o for n in dup for o in gwhere.get(n, ())})
    def weaken(o):
        subprocess.run([OBJCOPY, '--weaken-symbols=' + L + '/weaken.txt', o], check=True)
    list(ThreadPoolExecutor(os.cpu_count() or 4).map(weaken, weak_objs))
    g['stage']('weakening')

    # ---- --wrap=<name>, as GNU ld does it: a game object's undefined references to <name> go to
    # __wrap_<name> (the host's), the definition stays; so do the linker script's (syms.ld)
    wset = set(wrapped)
    refs = {}
    for batch in g['batches'](objs):
        for l in subprocess.run([NM, '-A', '-u'] + batch, capture_output=True, text=True, errors='backslashreplace').stdout.splitlines():
            p = l.split()
            if len(p) >= 2 and p[-1] in wset: refs.setdefault(g['nm_file'](l), set()).add(p[-1])
    def wrap(item):
        o, names = item
        subprocess.run([OBJCOPY] + ['--redefine-sym=%s=__wrap_%s' % (n, n) for n in sorted(names)] + [o], check=True)
    list(ThreadPoolExecutor(os.cpu_count() or 4).map(wrap, sorted(refs.items())))
    g['stage']('wrapping')
    script = []
    for l in open(L + '/syms.ld'):
        m = re.match(r'^(\S+) = ([A-Za-z_]\w*);$', l.strip())
        a = re.match(r'^(\S+) = 0x([0-9A-Fa-f]+);$', l.strip())
        script.append('%s = __wrap_%s;\n' % (m.group(1), m.group(2)) if m and m.group(2) in wset
                      else '%s = 0x%X;\n' % (a.group(1), BASE + int(a.group(2), 16)) if a and BASE else l)
    write_if_changed(L + '/syms_elf.ld', ''.join(script))

    # ---- the image, first without imports: what it leaves undefined
    LLD_FLAGS = ['--image-base=0x%X' % (BASE + 0x20000000), '-z', 'max-page-size=0x4000', '-z', 'norelro', '--build-id=none',
                 '--no-demangle', '--allow-multiple-definition', '--error-limit=0', '-e', 'colo_imp_tab']
    REFS = ('# symbols the executable reads from the image: the linker defines them when they are named\n'
            '.section .data.colo_refs,"aw"\n.p2align 3\n'
            '.quad __init_array_start, __init_array_end\n'
            '.weak __start_colo_fixups\n.weak __stop_colo_fixups\n.quad __start_colo_fixups, __stop_colo_fixups\n'
            '.weak __start_colo_ctors\n.weak __stop_colo_ctors\n.quad __start_colo_ctors, __stop_colo_ctors\n')   # (XD's C++ constructors)
    def imports_s(names):
        s = ['# generated by tools/link_macos.py: the image\'s imports, a jump through a slot host/macos.c fills', '.text']
        for i, n in enumerate(names):
            s += ['.p2align 3', '.globl %s' % asm_name(n), '.type %s,@function' % asm_name(n), '%s:' % asm_name(n)]
            s += ['  adrp x16, colo_imp_tab+%d' % (8 * i), '  ldr x16, [x16, :lo12:colo_imp_tab+%d]' % (8 * i), '  br x16'] if ARM64 \
                else ['  jmp *colo_imp_tab+%d(%%rip)' % (8 * i)]
        s += ['.data', '.p2align 3', '.globl colo_imp_tab', 'colo_imp_tab:', '  .zero %d' % max(8, 8 * len(names)), REFS]
        return '\n'.join(s) + '\n'
    def elf_link(imports, out, mapfile=None):
        src = L + '/imports.s'
        write_if_changed(src, imports_s(imports))
        sh(g['CLANG_ELF'] + ['-c', src, '-o', L + '/imports.o'])
        cmd = [LLD, '-o', out] + LLD_FLAGS + (['-Map', mapfile] if mapfile else []) + objs + [L + '/imports.o', L + '/syms_elf.ld']
        open(L + '/game.rsp', 'w').write(g['rsp'](cmd[1:]))
        return subprocess.run([LLD, '@' + L + '/game.rsp'], capture_output=True, text=True, errors='backslashreplace')

    def is_lld_error(l):
        return not l.lstrip().startswith('>>>') and bool(re.search(r'(?:^|:\s)(?:fatal\s+)?error:', l, re.IGNORECASE))

    r = elf_link([], L + '/game.pass1.elf')
    undefined = sorted(set(re.findall(r'undefined symbol: (\S+)', r.stderr)) | set(re.findall(r'symbol not found: (\S+)', r.stderr)))
    other = [l for l in r.stderr.splitlines() if is_lld_error(l) and 'undefined symbol' not in l and 'symbol not found' not in l]
    if other or (r.returncode and not undefined):
        print('\n'.join((other or r.stderr.splitlines())[:40]))
        raise SystemExit('the game image failed to link')
    imports = sorted(set(undefined) | set(dup))
    missing = [n for n in imports if n not in hd and n not in libc and n not in stub_funcs]
    if missing:
        print('game code calls these, which neither the host nor the C library defines:\n  ' + '\n  '.join(missing[:60]))
        raise SystemExit(1)
    data = [n for n in imports if n in hd and hd[n] not in 'TtWI']
    if data:
        print('game code names host data, which the image cannot reach through a slot:\n  ' + '\n  '.join('%s (%s)' % (n, hd[n]) for n in data))
        raise SystemExit(1)

    g['stage']('first link')
    # ---- the image
    r = elf_link(imports, L + '/game.elf', L + '/game.map')
    open(L + '/game.log', 'w').write(r.stderr)
    if r.returncode:
        errs = [l for l in r.stderr.splitlines() if is_lld_error(l)]
        print('\n'.join((errs or r.stderr.splitlines())[:40]))
        raise SystemExit('the game image failed to link')
    if os.path.exists(L + '/game.pass1.elf'): os.remove(L + '/game.pass1.elf')
    g['stage']('second link')

    # its symbols: globals first, then locals (the colo.<unit>.<name> statics)
    esym, elocal = {}, {}
    for l in subprocess.run([NM, '--defined-only', L + '/game.elf'], capture_output=True, text=True, errors='backslashreplace').stdout.splitlines():
        p = l.split()
        if len(p) < 3: continue
        a, t, n = int(p[0], 16), p[1], p[2]
        (esym if t.isupper() else elocal).setdefault(n, a)
    def eaddr(n): return esym.get(n, elocal.get(n))
    # the image's functions (a call from the host cannot reach it on arm64, see below)
    efuncs = {p[2] for p in (l.split() for l in subprocess.run([NM, '--defined-only', L + '/game.elf'], capture_output=True, text=True, errors='backslashreplace').stdout.splitlines())
              if len(p) >= 3 and p[1] in 'tTwW'}

    # ---- host -> game: absolute symbols (for what the host objects and link.py's own name)
    gen_d, gen_u = g['nm'](gen_objs, macho=True)
    hd = dict(hd); hd.update(gen_d)
    hu = set(hu) | gen_u
    imp = set(imports)
    special = {'colo_game_init_array_start': '__init_array_start', 'colo_game_init_array_end': '__init_array_end'}
    exports, aliases, unresolved = {}, [], []
    for n in sorted(hu):
        if n in hd: continue
        if n in special: exports[n] = eaddr(special[n]); continue
        if n.startswith('__real_') and n[7:] in wset:
            if n[7:] in hd: aliases.append((n[7:], n))   # no game definition: link.py's stub
            else: exports[n] = eaddr(n[7:])
            continue
        if n in wset: aliases.append(('__wrap_' + n, n)); continue   # the host's own __wrap_<name>, as --wrap gives it on Linux
        if n in imp: continue
        a = eaddr(n)
        if a is not None: exports[n] = a
    # a table's bounds (__start_<section>, __stop_<section>) that the image doesn't have, as it has no such section:
    # both at 0, an empty table. The ELF linker defines them only for a section that exists, and Colosseum has no
    # colo_ctors (no C++ constructors), so they went unresolved and the host's link of main.c failed.
    for n in [n for n in sorted(hu) if n.startswith(('__start_colo_', '__stop_colo_')) and n not in hd and n not in exports]:
        if eaddr(n) is None: exports[n] = 0
    for n, a in list(exports.items()):
        if a is None: unresolved.append(n); del exports[n]
    if unresolved: print('warning: the image lacks', ' '.join(unresolved))
    src = ['# generated by tools/link_macos.py: the game image\'s symbols the host names, at their addresses']
    if ARM64: src += ['.text', '.p2align 2']
    for n, a in sorted(exports.items()):
        if ARM64 and n in efuncs:
            # the image is out of a call's range: an absolute jump, through a scratch register
            src += ['.globl %s' % asm_name('_' + n), '%s:' % asm_name('_' + n)]
            src += ['  movz x16, #0x%X' % (a & 0xFFFF), '  movk x16, #0x%X, lsl #16' % (a >> 16 & 0xFFFF),
                    '  movk x16, #0x%X, lsl #32' % (a >> 32 & 0xFFFF), '  br x16']
        else:
            src += ['.globl %s' % asm_name('_' + n), '%s = 0x%08X' % (asm_name('_' + n), a)]
    write_if_changed(L + '/game_exports.s', '\n'.join(src) + '\n')
    src = ['# generated by tools/link_macos.py: the host\'s addresses for the image\'s import slots (imports.s order)',
           '.section __DATA,__const', '.p2align 3', '.globl _colo_imp_addrs', '_colo_imp_addrs:']
    src += ['  .quad %s' % asm_name('_' + n) for n in imports]
    src += ['.p2align 2', '.globl _colo_imp_n', '_colo_imp_n:', '  .long %d' % len(imports)]
    write_if_changed(L + '/host_imports.s', '\n'.join(src) + '\n')
    link_objs = []
    for s in ('game_exports', 'host_imports'):
        sh(g['HOSTCC'] + ['-c', L + '/%s.s' % s, '-o', L + '/%s.o' % s])
        link_objs.append(L + '/%s.o' % s)

    # ---- the executable
    fw = g['SDL_FW']
    low = [] if ARM64 else ['-Wl,-no_pie', '-Wl,-image_base,0x10000000', '-Wl,-pagezero_size,0x10000',
                            '-Wl,-segaddr,__COLOLOW,0x400000',   # COLO_MEM1_PHYS_LO (host/macos.h)
                            '-Wl,-segprot,__COLOLOW,rw,rw']
    cmd = g['HOSTCXX'] + ['-o', EXE] + low + ['-Wl,-sectcreate,__COLO,__game,' + L + '/game.elf',
                           '-Wl,-rpath,@executable_path',
                           '-Wl,-rpath,@executable_path/../Frameworks', '-Wl,-headerpad_max_install_names'] + \
          ['-Wl,-alias,_%s,_%s' % a for a in aliases] + host_objs + gen_objs + link_objs + g['GX_LIBS'] + \
          ['-F' + os.path.dirname(fw), '-framework', 'SDL2', '-framework', 'CoreFoundation', '-framework', 'IOKit',
           '-framework', 'Cocoa'] + (['-framework', 'Metal', '-framework', 'QuartzCore'] if ARM64 else [])
    open(L + '/cmd.rsp', 'w').write(g['rsp'](cmd[len(g['HOSTCXX']):]))
    r = subprocess.run(g['HOSTCXX'] + ['@' + L + '/cmd.rsp'], capture_output=True, text=True, errors='backslashreplace')
    open(L + '/link.log', 'w').write(r.stderr)
    print('game objs', len(objs), 'data syms', len(g['data_syms']), 'stubs', len(stub_funcs), 'fntab', len(g['funcs']),
          'imports', len(imports), 'exports', len(exports))
    said = apple_ld_messages(r.stderr)
    if r.returncode:
        # the full output is in build/link/link.log; the last line says what failed, for the launcher's message
        print('\n'.join(said[:60]))
        error = next((l.strip() for l in said if l.lstrip().startswith('ld:')), said[0].strip() if said else 'no message')
        raise SystemExit('the executable failed to link: ' + error)

    # ---- what it loads at run time, beside it: SDL2 and MoltenVK (Vulkan)
    dst = os.path.dirname(EXE) + '/SDL2.framework'
    if os.path.realpath(fw) != os.path.realpath(dst):
        if os.path.exists(dst): shutil.rmtree(dst)
        shutil.copytree(fw, dst, symlinks=True)
    mvk = os.environ.get('COLO_MOLTENVK') or S + '/deps/mvk/MoltenVK/MoltenVK/dynamic/dylib/macOS/libMoltenVK.dylib'
    if os.path.exists(mvk): shutil.copy2(mvk, os.path.dirname(EXE) + '/libMoltenVK.dylib')
    else: print('warning: no libMoltenVK.dylib (%s): only the OpenGL renderer will work' % mvk)
    # an ad-hoc signature (the linker's is invalidated by nothing here, but keep it valid)
    subprocess.run(['codesign', '-s', '-', '-f', EXE], capture_output=True)
    print('linked', EXE)
    g['cache_report']()
