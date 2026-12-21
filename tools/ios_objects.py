#!/usr/bin/env python3
"""Turn the arm64 game units (build/obj/**/*.be.ll) into what an iPhone app can link:

  build/ios/obj/**/*.o   Mach-O code, which goes into the app itself (iOS runs no code an app loads)
  build/ios/data.elf     the units' own data, linked at its place in the game's window (0x20000000)
  build/ios/fns.c        the functions whose address the game takes as a value (COLO_IOS_FN_BASE, host/fn.c)
  build/ios/report.json  the functions the units define and the ones they still need

The code names no data symbol: each one is replaced by its address, as an app's code cannot reach the window
with an ordinary reference. Function addresses in game memory are retail ones already (colo_fn), but for the few
the decompilation gives no address: those get a number in the window, as their real address does not fit 32 bits.

A host feature hooks a game function by name, through the renames, aliases and wraps of tools/link.py. Apple's
linker has none of these, so they are applied to the code here. Of a wrapped function the game's own is __real_<name>,
and the game calls __wrap_<name>; tools/ios_link.py makes <name> itself, for the host, a jump to the wrap.

  ios_objects.py SYMS.LD REDEFINE.TXT LIBC.TXT HOST.TXT [JOBS]
    SYMS.LD, REDEFINE.TXT   from build/link of any build of this commit
    LIBC.TXT                the C library's function names, one a line
    HOST.TXT                the names host/ defines, one a line: its own win over the game's
"""
import ast, collections, glob, json, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
from cflags import CLANG

TRIPLE, DATA_TRIPLE = 'arm64-apple-ios16.0', 'arm64-apple-macos11.0-elf'
LAYOUT = 'e-m:o-i64:64-i128:128-n32:64-S128-Fn32'
DATA_AT = 0x20000000
BASE = int(re.search(r'^COLO_BASE = (0x[0-9a-fA-F]+)', open(os.path.dirname(os.path.abspath(__file__)) + '/befix.py').read(), re.M)[1], 16)
FN_AT = int(re.search(r'COLO_IOS_FN_BASE (0x[0-9a-fA-F]+)u', open(os.path.dirname(os.path.abspath(__file__)) + '/../host/colo.h', encoding='utf-8').read())[1], 16)
OBJ, OUT = game.B + '/obj', game.B + '/ios'
BIN = os.path.dirname(CLANG[0])
ANDROID = False  # tools/android_objects.py selects ELF while sharing the AOT transformations
PREFIX = '_'

NAME = r'(?:"[^"\n]+"|[-\w$.]+)'
ALIAS_OF = re.compile(r'^@(%s) = .*\balias [^@]*, ptr @(%s)$' % (NAME, NAME))
FIXUP_TARGET = re.compile(r', ptr @(%s) \}, section "colo_fixups"' % NAME)   # { slot, target }: the target
SYMBOL = re.compile(r'@(%s)' % NAME)
GLOBAL = re.compile(r'^@(%s) = (.*?)\b(global|constant) (.*)$' % NAME)
CTOR = re.compile(r'^@\S+ = .* constant ptr @(%s), section "colo_ctors"' % NAME)   # a C++ unit's static constructor (XD)
ALIAS = re.compile(r'^@(%s) = .*\balias ' % NAME)
KEPT_LINKAGE = re.compile(r'\b(private|internal|unnamed_addr|local_unnamed_addr|dso_local|comdat(?:\(\$[^)]*\))?)\s*')


FUNCTION = re.compile(r'^(define|declare) [^@]*@(%s)\(' % NAME)
LOCAL = re.compile(r'^define (?:internal|private)\b')
OVERRIDABLE = re.compile(r'^define (?:internal|private|weak|weak_odr|linkonce|linkonce_odr)\b')


def wraps():
    """the functions tools/link.py wraps for this game"""
    source = open(os.path.dirname(os.path.abspath(__file__)) + '/link.py', encoding='utf-8').read()
    def sets(node): return any(isinstance(n, ast.Name) and n.id == 'WRAP' and isinstance(n.ctx, ast.Store) for n in ast.walk(node))
    scope = {'game': game}
    exec(compile(ast.Module([n for n in ast.parse(source).body if sets(n)], []), 'link.py', 'exec'), scope)
    return set(re.findall(r'--wrap=(\w+)', scope['WRAP']))


def bare(name): return name.strip('"')


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
    return r.returncode, r.stderr


class Unit:
    def __init__(self, path, index):
        self.path, self.index = path, index
        self.rel = os.path.relpath(path, OBJ).replace(os.sep, '/')[:-len('.be.ll')]
        self.lines = open(path, encoding='utf-8').read().splitlines()
        if ANDROID:
            from android_abi import lower
            if not any('target triple = "arm64-' in l or 'target triple = "aarch64-' in l for l in self.lines):
                raise ValueError('Android requires befix --arm64 IR: ' + path)
            self.lines = lower('\n'.join(self.lines)).splitlines()
        self.data, self.external, self.special = {}, set(), []
        self.functions = {bare(m[2]): (m[1], l) for l in self.lines if (m := FUNCTION.match(l))}
        self.ctors = [bare(m[1]) for l in self.lines if (m := CTOR.match(l))]
        # a destructor named by another's alias (D1 for D2), as a fixup's target is its function
        self.alias_of = {bare(m[1]): bare(m[2]) for l in self.lines if (m := ALIAS_OF.match(l)) and bare(m[2]) in self.functions}
        # a local function used as a value has to be named from fns.c, and so has a constructor
        self.shared = {n: 'colo.ios%d.%s' % (index, n) for n in set(self.fn_values()) | set(self.ctors) if LOCAL.match(self.functions[n][1])}
        for line in self.lines:
            m = GLOBAL.match(line)
            if not m or m[1].startswith('llvm.'): continue
            name = bare(m[1])
            if re.search(r'\b(external|extern_weak)\b', m[2]): self.external.add(name)
            elif CTOR.match(line): pass
            elif 'section "colo_' in line: self.special.append(line)
            else:
                local = re.search(r'\b(private|internal)\b', m[2])
                self.data[name] = ('u%d.%s' % (self.index, name) if local else name, line)

    def data_module(self, address):
        out = ['target datalayout = "e-m:e-i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128-Fn32"', 'target triple = "%s"' % DATA_TRIPLE]
        out += [l for l in self.lines if re.match(r'^%\S+ = type ', l)]
        for name, (linked, line) in self.data.items():
            m = GLOBAL.match(line)
            rest = re.sub(r', comdat(?:\(\$[^)]*\))?', '', m[4])
            if not re.search(r'\bc"', rest): rest = self.place(rest, address)
            out.append('@"%s" = %s%s %s' % (linked, KEPT_LINKAGE.sub('', m[2]), m[3], rest))
        return '\n'.join(out) + '\n'

    def place(self, text, address):
        def one(m):
            if m.start() == 0: return m[0]   # the name a line defines
            a = address(self, bare(m[1]))
            return m[0] if a is None else 'inttoptr (i64 %d to ptr)' % a
        return SYMBOL.sub(one, text)

    def fn_values(self):
        """the functions this unit uses as values rather than calls, a fixup's target among them"""
        for line in self.lines:
            if 'section "colo_fixups"' in line:
                m = FIXUP_TARGET.search(line)
                if m and self.alias_of.get(bare(m[1]), bare(m[1])) in self.functions: yield self.alias_of.get(bare(m[1]), bare(m[1]))
                continue
            if not line.startswith(' '): continue
            for m in SYMBOL.finditer(line):
                if bare(m[1]) in self.functions and line[m.end():m.end() + 1] != '(': yield bare(m[1])

    def code_module(self, address, rename, first, host, number):
        out, seen = [], set()
        defined = {n for n, (kind, _) in self.functions.items() if kind == 'define'}
        names = {n: self.shared.get(n) or rename(n, n in defined) for n in self.functions}
        # (XD) the battle's units draw their random numbers through host/xd/fightrand.c, as tools/link.py has it (redefine_fight.txt)
        if game.XD and re.search(r'(^|/)pxdvs/app/(fight|kaisuu)/', self.rel) and 'HSD_Rand' in names: names['HSD_Rand'] = 'colo_fight_HSD_Rand'
        taken = {names[n] for n in defined}
        def renamed(text):
            def one(m):
                if bare(m[1]) not in names: return m[0]
                name = names[bare(m[1])]
                if text.startswith(' ') and text[m.end():m.end() + 1] != '(': return 'inttoptr (i64 %d to ptr)' % number[name]
                return '@"%s"' % name
            return SYMBOL.sub(one, text)
        for line in self.lines:
            if line.startswith('target triple'): line = 'target triple = "%s"' % TRIPLE
            elif line.startswith('target datalayout'): line = 'target datalayout = "%s"' % LAYOUT
            elif line.startswith('$'): continue   # Mach-O has no comdat groups: weak definitions merge by name
            elif 'section "colo_fixups"' in line:
                # a function's slot gets its number, not its address: that is past 32 bits here (host/main.c
                # colo_apply_fixups keeps the low word, and host/fn.c colo_fn_host knows the numbers)
                m = FIXUP_TARGET.search(line)
                target = m and self.alias_of.get(bare(m[1]), bare(m[1]))
                if target in names: line = line[:m.start(1) - 1] + 'inttoptr (i64 %d to ptr)' % number[names[target]] + line[m.end(1):]
                line = self.place(line, address)
                if not ANDROID: line = line.replace('"colo_fixups"', '"__DATA,__colo_fixups"')
                line = '@' + line.split('@', 1)[1]
            elif CTOR.match(line): continue   # (fns.c lists them)
            elif line.startswith('@llvm.used') and self.ctors:
                kept = [v for v in re.findall(r'ptr @%s' % NAME, line) if not v.startswith('ptr @colo.ctor.')]
                if not kept: continue
                line = '@llvm.used = appending global [%d x ptr] [%s], section "llvm.metadata"' % (len(kept), ', '.join(kept))
            elif GLOBAL.match(line) and not line.startswith('@llvm.'): continue
            elif line.startswith('declare '):
                name = names[bare(FUNCTION.match(line)[2])]
                if name in taken or name in seen: continue   # two names that became one
                seen.add(name)
                line = renamed(line)
            elif line.startswith('define '):
                name = bare(FUNCTION.match(line)[2])
                # with several definitions the first unit's is used, as in the other builds
                if not OVERRIDABLE.match(line) and (first[name] != self.rel or names[name] in host): line = line.replace('define ', 'define weak ', 1)
                if name in self.shared: line = LOCAL.sub('define hidden', line)
                line = renamed(line)
                line = re.sub(r' comdat(?:\(\$[^)]*\))?', '', line).replace(' section ".text.startup"', '')
            elif line.startswith(' '): line = renamed(self.place(line, address))
            out.append(line)
        return '\n'.join(out) + '\n'


def main():
    jobs = int(sys.argv[5]) if len(sys.argv) > 5 else 8
    absolute, aliases = {}, {}
    for line in open(sys.argv[1]):
        m = re.match(r'^(\S+) = 0x([0-9A-Fa-f]+);$', line.strip())
        if m: absolute[bare(m[1])] = int(m[2], 16)
        m = re.match(r'^(\S+) = ([A-Za-z_]\w*);$', line.strip())
        if m: aliases[bare(m[1])] = m[2]
    redefine = dict(l.split() for l in open(sys.argv[2]) if l.strip())
    libc, wrapped = set(open(sys.argv[3]).read().split()), wraps()
    host = set(open(sys.argv[4]).read().split())
    # ... and those that build had no use for, found as tools/link.py finds them
    for name, a in json.load(open(game.B + '/syms_main.json'))['data'].items(): absolute.setdefault(name, a)
    for report in glob.glob(OBJ + '/**/*.json', recursive=True):
        for name, a in json.load(open(report)).get('extern', {}).items(): absolute.setdefault(name, a)
    units = [Unit(p, i) for i, p in enumerate(sorted(glob.glob(OBJ + '/**/*.be.ll', recursive=True)))]
    if not units: raise SystemExit('No game IR found under ' + OBJ)
    print(len(units), 'units,', sum(len(u.data) for u in units), 'with data of their own,', len(absolute), 'retail addresses')

    for u in units: os.makedirs(os.path.dirname('%s/obj/%s' % (OUT, u.rel)), exist_ok=True)
    placed = {}
    failures = []
    for u in units:
        for name in u.external - absolute.keys():
            m = re.match(r'^(?:lbl_(8[0-9A-F]{7})|(.+))(?:__c\d+)?$', name)
            if m[1]: absolute[name] = int(m[1], 16)

    def address(unit, name):
        if name in unit.data: return placed[unit.data[name][0]]
        if name not in unit.external: return None
        a = absolute.get(name)
        return BASE + a if a is not None else placed.get(name)

    # data first, as the code needs to know where it landed
    def build_data(u):
        src, obj = '%s/obj/%s.data.ll' % (OUT, u.rel), '%s/obj/%s.data.o' % (OUT, u.rel)
        # a reference between two pieces of data stays a symbol for the linker
        outside = lambda unit, name: BASE + absolute[name] if name in unit.external and name in absolute else None
        open(src, 'w', encoding='utf-8', newline='\n').write(u.data_module(outside))
        code, err = run(CLANG + ['--target=' + DATA_TRIPLE, '-c', '-O0', '-Wno-everything', src, '-o', obj])
        if code: failures.append((u.rel + ' (data)', err.strip().splitlines()[:2]))
        return obj
    with ThreadPoolExecutor(jobs) as pool: data_objects = list(pool.map(build_data, [u for u in units if u.data]))
    if not failures:
        rsp = OUT + '/data.rsp'
        open(rsp, 'w').write('\n'.join('"%s"' % o for o in data_objects))
        code, err = run([BIN + '/ld.lld', '-o', OUT + '/data.elf', '--image-base=0x%X' % (BASE + DATA_AT), '-z', 'max-page-size=0x4000', '-z', 'norelro',
                         '--build-id=none', '-e', '0', '--allow-multiple-definition', '@' + rsp])
        if code: failures.append(('data.elf', err.strip().splitlines()[:8]))
        else:
            symbols = subprocess.run([BIN + '/llvm-nm', '--defined-only', OUT + '/data.elf'], capture_output=True, text=True).stdout
            for line in symbols.splitlines():
                a, _, name = line.split(None, 2)
                placed[name] = int(a, 16)

    unplaced = collections.defaultdict(list)
    for u in units:
        for name in u.external:
            if name not in absolute and name not in placed: unplaced[name].append(u.rel)

    if failures:
        json.dump({'failures': failures}, open(OUT + '/report.json', 'w'), indent=1)
        for name, err in failures[:12]: print(name, *err, sep='\n')
        return True
    # Build metadata may have been copied from another checkout or operating system.
    def relative_object(path):
        path = path.replace('\\', '/')
        return path.rsplit('/obj/', 1)[-1][:-2]
    order = {relative_object(o): i for i, o in enumerate(json.load(open(game.B + '/game_objs.json')))}
    first = {}
    for u in sorted(units, key=lambda u: order.get(u.rel, len(order))):
        for name, (kind, line) in u.functions.items():
            if kind == 'define' and not OVERRIDABLE.match(line): first.setdefault(name, u.rel)
    # the game's own sinf and the like would replace the system's for the whole app
    own = {n: 'colo_game_' + n for n in first if n in libc or n.startswith('__fpclassify')}

    def rename(name, defined):
        if name.startswith('llvm.'): return name
        name = redefine.get(name, name)
        if not defined: name = aliases.get(name, name)
        if name in wrapped: return ('__real_' if defined else '__wrap_') + name
        return own.get(name, name)

    values = set()
    for u in units:
        for name in u.fn_values():
            kind, _ = u.functions[name]
            values.add(u.shared.get(name) or rename(name, kind == 'define'))
    number = {name: BASE + FN_AT + 16 * i for i, name in enumerate(sorted(values))}
    with open(OUT + '/fns.c', 'w', newline='\n') as f:
        f.write('/* generated by tools/ios_objects.py: the functions whose address the game takes */\n#include "colo.h"\n')
        for i, name in enumerate(sorted(values)): f.write('extern void fn%d(void) __asm__("%s%s");\n' % (i, PREFIX, name))
        f.write('void (*const colo_ios_fns[])(void) = {\n' + ''.join('  fn%d,\n' % i for i in range(len(values))) + '};\nconst u32 colo_ios_fns_n = %d;\n' % len(values))
        # the game's C++ static constructors, in link order (host/main.c runs them)
        ctors = [u.shared.get(n) or rename(n, True) for u in sorted(units, key=lambda u: order.get(u.rel, len(order))) for n in u.ctors]
        for i, name in enumerate(ctors): f.write('extern void ctor%d(void) __asm__("%s%s");\n' % (i, PREFIX, name))
        f.write('void (*const colo_ios_ctors[])(void) = {\n' + ''.join('  ctor%d,\n' % i for i in range(len(ctors))) + '  0\n};\nconst u32 colo_ios_ctors_n = %d;\n' % len(ctors))

    def build_code(u):
        src, obj = '%s/obj/%s.ll' % (OUT, u.rel), '%s/obj/%s.o' % (OUT, u.rel)
        open(src, 'w', encoding='utf-8', newline='\n').write(u.code_module(address, rename, first, host, number))
        code, err = run(CLANG + ['--target=' + TRIPLE, '-c', '-O2', '-ffp-contract=off', '-Wno-everything'] + (['-fPIC'] if ANDROID else []) + [src, '-o', obj])
        if code: failures.append((u.rel, err.strip().splitlines()[:2]))
    if not failures:
        with ThreadPoolExecutor(jobs) as pool: list(pool.map(build_code, units))

    defined, needed = set(), set()
    objects = ['%s/obj/%s.o' % (OUT, u.rel) for u in units]
    for i in range(0, len(objects), 100):
        have = [o for o in objects[i:i + 100] if os.path.exists(o)]
        if not have: continue
        for line in subprocess.run([BIN + '/llvm-nm', '-g'] + have, capture_output=True, text=True).stdout.splitlines():
            parts = line.split()
            if len(parts) == 2 and parts[0] == 'U': needed.add(parts[1][len(PREFIX):])
            elif len(parts) == 3: defined.add(parts[2][len(PREFIX):])
    special = {u.rel: len(u.special) for u in units if u.special}
    json.dump({'fn_values': sorted(values), 'libc_renamed': sorted(own.values()), 'wrapped': sorted(wrapped), 'defined': sorted(defined), 'needed': sorted(needed - defined), 'unplaced': unplaced, 'startup_tables': special,
               'failures': failures}, open(OUT + '/report.json', 'w'), indent=1)
    print('failed:', len(failures))
    for name, err in failures[:12]: print(' ', name, *err, sep='\n    ')
    print('functions defined:', len(defined), ' still needed:', len(needed - defined), ' data with no address:', len(unplaced))
    print('startup tables:', special)
    print('functions used as values:', len(values), ' C++ constructors:', sum(len(u.ctors) for u in units))
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
