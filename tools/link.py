#!/usr/bin/env python3
"""Link build/colosseum (Windows: build/colosseum.exe): the game objects, the host runtime and sms_gx.

Generates, in build/link/:
* syms.ld    -- every data symbol the game names, at its retail address;
* stubs.c    -- a logging stub for each function nothing provides yet;
* fntab.c    -- retail code address -> host function, for colo_fn (indirect calls);
* wlibc.c    -- (Windows) colo_w_<name>: the C library functions game code calls by name
                (tools/befix.py --win64 renames them, apart from the backend's own calls).

The renderer, the THP decoders and the SDK headers they build with are in ext/.

macOS (native arm64 on Apple silicon, x86_64 on Intel or for Rosetta 2, see host/macos.c): Mach-O
has no absolute relocations for what the game holds, so the game objects are linked with ld.lld
into an ELF image at 0x20000000 in the game's addresses (build/link/game.elf) that the executable
carries and maps at startup. Also generated:
* imports.s       -- (ELF) a jump through a slot for each function game code calls that the host or
                     the C library provides; host/macos.c fills the slots;
* host_imports.s  -- (Mach-O) the host's addresses for those slots, in the same order;
* game_exports.s  -- (Mach-O) the game's functions and data the host names, as absolute symbols.
"""
import glob, json, os, re, shutil, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game
from concurrent.futures import ThreadPoolExecutor

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
B = game.B          # this game's build files
S = game.SHARED     # the renderer, the GBA core, downloaded tools, the executables
WIN = (os.environ.get('COLO_TARGET') or ('windows' if sys.platform in ('win32', 'cygwin', 'msys') else 'linux')) == 'windows'
MAC = not WIN and sys.platform == 'darwin'
EXE = S + '/' + game.EXE + ('.exe' if WIN else '')
# macOS: the LLVM tools for the game's ELF objects (Homebrew's llvm and lld), Apple's clang for the host
def _tool(env, name):
    e = os.environ.get(env)
    if e: return e
    for d in ('/opt/homebrew/opt/llvm/bin', '/usr/local/opt/llvm/bin', '/opt/homebrew/bin', '/usr/local/bin'):
        if os.path.exists(d + '/' + name): return d + '/' + name
    return shutil.which(name) or name
if MAC:
    OBJCOPY, NM, LLD = _tool('COLO_OBJCOPY', 'llvm-objcopy'), _tool('COLO_NM', 'llvm-nm'), _tool('COLO_LLD', 'ld.lld')
    MACOS_MIN = os.environ.get('MACOSX_DEPLOYMENT_TARGET', '11.0')
    ARCH = os.environ.get('COLO_ARCH') or os.uname().machine
    ARM64 = ARCH == 'arm64'
    HOSTCC = ['clang', '-arch', ARCH, '-mmacosx-version-min=' + MACOS_MIN]
    HOSTCXX = ['clang++', '-arch', ARCH, '-mmacosx-version-min=' + MACOS_MIN]
    SDL_FW = (os.environ.get('SMS_SDL2_FRAMEWORK') or S + '/deps/SDL2.framework').replace(os.sep, '/')
    import shlex
    # the image's own objects
    CLANG_ELF = shlex.split(os.environ.get('COLO_CLANG', 'clang')) + ['--target=arm64-apple-macos11.0-elf' if ARM64 else '--target=x86_64-linux-gnu']
else:
    OBJCOPY, NM = 'objcopy', 'nm'
    HOSTCC, HOSTCXX = ['gcc'], ['g++']
L = B + '/link'
os.makedirs(L, exist_ok=True)
os.makedirs(B + '/host', exist_ok=True)
sy = json.load(open(B + '/syms_main.json'))
for _f in glob.glob(B + '/syms_rel_*.json'):
    _r = json.load(open(_f))
    for _k in ('data', 'funcs'):
        for _n, _a in _r[_k].items():
            if _a >= 0x81C00000: sy[_k][_n] = _a   # host/colo.h COLO_REL_BASE
objs = [o for o in json.load(open(B + '/game_objs.json')) if os.path.exists(o)]

def sh(cmd, **kw):
    r = subprocess.run(cmd, shell=isinstance(cmd, str), capture_output=True, text=True, errors='backslashreplace', **kw)
    if r.returncode: sys.stderr.write(r.stdout + r.stderr); raise SystemExit('failed: %s' % (cmd if isinstance(cmd, str) else ' '.join(cmd))[:300])
    return r.stdout

# a response file's arguments, quoted: a path can hold a space
def rsp(args): return '\n'.join('"%s"' % a.replace('\\', '\\\\').replace('"', '\\"') for a in args)

def cache_report():
    if os.path.exists(B + '/unit-cache.log'):
        log = open(B + '/unit-cache.log', 'rb').read()
        print('unit cache: %d of %d steps reused' % (log.count(b'h'), len(log)))
        os.remove(B + '/unit-cache.log')

# ---- host objects
HOST_C = sorted(glob.glob(P + '/host/*.c'))
HOST_CXX = sorted(glob.glob(P + '/host/*.cpp'))
if game.XD:
    HOST_C = [f for f in HOST_C if os.path.basename(f) not in game.COLOSSEUM_ONLY] + sorted(glob.glob(P + '/host/xd/*.c'))
    HOST_CXX = [f for f in HOST_CXX if os.path.basename(f) not in game.COLOSSEUM_ONLY] + sorted(glob.glob(P + '/host/xd/*.cpp'))
SMSGX = P + '/ext/sms_gx'
SDK_INC = P + '/ext/dolphin_sdk/include'
PORT_HEADERS = P + '/ext/port_headers'
SDL_INC = (os.path.dirname(os.path.dirname(shutil.which('gcc'))) + '/include/SDL2').replace(os.sep, '/') if WIN else SDL_FW + '/Headers' if MAC else os.environ.get('COLO_SDL_INC') or '/usr/include/SDL2'
INC = ['-I' + P + '/host', '-I' + SMSGX + '/include', '-I' + SMSGX + '/src', '-I' + SMSGX + '/port_include',
       '-I' + PORT_HEADERS + '/port_include', '-I' + SDK_INC, '-I' + PORT_HEADERS, '-I' + SDL_INC,
       '-Wa,-I' + P + '/ext/inter']   # .incbin of the font host/hdfont.c builds in
# Windows: localtime_r and friends, 64-bit file offsets
HOST_FLAGS = ['-D_POSIX_THREAD_SAFE_FUNCTIONS=200112L', '-D_FILE_OFFSET_BITS=64'] if WIN else \
    ['-F' + os.path.dirname(SDL_FW), '-Wno-deprecated-declarations'] + (['-ffp-contract=off'] if ARM64 else []) if MAC else ['-fno-pie']
HEADERS = [P + '/host/colo.h', P + '/host/win32.h', P + '/host/macos.h', P + '/host/game.h']
if game.XD: HOST_FLAGS = HOST_FLAGS + ['-DCOLO_XD=1']
# what a host file includes besides HEADERS: the shader warm-up's lists (tools/gx/shader_keys.py), the trainer sets' table,
# the custom soundtrack's decoder
INCLUDES = {'gx_glue.cpp': [P + '/host/shader_keys.inc', P + '/host/xd/shader_keys.inc'],
            'gen4.c': [P + '/host/trainer_ai.inc', P + '/host/gen6_moves.inc', P + '/host/gen6_mega.inc'],
            'online.c': [P + '/host/battleversion.h'],
            'starters.c': [P + '/host/partymoves.h'],
            'partymoves.c': [P + '/host/partymoves.h'],
            'follower.c': [P + '/host/partymoves.h'],
            'evolutions.c': [P + '/host/partymoves.h'],
            'quickmoves.c': [P + '/host/partymoves.h'],
            'randomizer.c': [P + '/host/trainer_sets.h'],   # (Difficulty's Showdown sets: tools/sets/make_trainer_sets.js)
            # the custom soundtrack's decoder, whose struct both share
            'music.c': [P + '/host/musicdecode.h'], 'musicdecode.c': [P + '/host/musicdecode.h']}
INCLUDES['gamecorner.c'] = glob.glob(P + '/host/gamecorner*.h') + [P + '/host/' + name for name in
    ('gamecorner_tms.inc', 'tm_items.inc', 'tmbag.h', 'gametex.h', 'panelkit.h')]
INCLUDES['gen4.c'] += [P + '/host/tm_items.inc', P + '/host/tm_docs.h', P + '/host/tmbag.h']
INCLUDES['tmnames.c'] = [P + '/host/tmbag.h']
INCLUDES['gametex.c'] = [P + '/host/gametex.h']
def cc(src):
    o = B + '/host/' + ('xd_' if os.path.basename(os.path.dirname(src)) == 'xd' else '') + os.path.basename(src) + '.o'
    deps = HEADERS + INCLUDES.get(os.path.basename(src), [])
    if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src) and all(os.path.getmtime(o) > os.path.getmtime(h) for h in deps if os.path.exists(h)):
        return o
    comp = HOSTCXX if src.endswith('.cpp') else HOSTCC
    std = ['-std=gnu++17'] if src.endswith('.cpp') else ['-std=gnu11']
    sh(comp + ['-c', '-O2', '-g', '-fno-strict-aliasing', '-Wall', '-Wno-unused-function', '-Wno-unused-variable'] + HOST_FLAGS + std + INC + [src, '-o', o])
    return o
_stage_from = [time.time()]
def stage(name):
    """how long each part took: a slow runner's log says where the time went"""
    now = time.time()
    print('link: %s %.1f s' % (name, now - _stage_from[0]), flush=True)
    _stage_from[0] = now
host_objs = list(ThreadPoolExecutor(os.cpu_count() or 4).map(cc, HOST_C + HOST_CXX))
stage('host code')
host_objs = [o for o in host_objs if not o.endswith(('stubs.c.o', 'fntab.c.o', 'rels.c.o'))]
# the SDK's THP decoders (ext/sms_thp),
# with only their entry points kept global, renamed sms_THP* for host/thp.c to wrap
def thp_obj(src):
    o = B + '/host/sms_' + os.path.basename(src) + '.o'
    if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src): return o
    keep = [n for n in ('THPInit', 'THPVideoDecode', 'THPAudioDecode')]
    # macOS: renamed by the preprocessor, and everything else made private by ld -r
    ren = ['-D%s=sms_%s' % (n, n) for n in keep] if MAC else []
    sh(HOSTCC + ['-c', '-O2', '-g', '-w', '-std=gnu99', '-fcommon', '-fno-strict-aliasing', '-fwrapv', '-fno-stack-protector'] + ren + (HOST_FLAGS if WIN or MAC else ['-fno-pie']) +
       ['-DTARGET_PC', '-DGEKKO', '-DNDEBUG=1', '-DVERSION_GMSE01', '-I' + SMSGX + '/port_include', '-I' + SMSGX + '/include',
        '-I' + PORT_HEADERS + '/port_include', '-I' + SDK_INC, '-include', PORT_HEADERS + '/port_compat.h',
        src, '-o', o + ('.full.o' if MAC else '')])
    if MAC:
        defs = set(sh(['nm', '-gUj', o + '.full.o']).split())
        sh(['ld', '-r', '-arch', ARCH] + [x for n in keep if '_sms_' + n in defs for x in ('-exported_symbol', '_sms_' + n)] + [o + '.full.o', '-o', o])
        return o
    sh(['objcopy'] + ['--redefine-sym=%s=sms_%s' % (n, n) for n in keep] + ['--keep-global-symbol=sms_%s' % n for n in keep]
       + ['--keep-global-symbol=' + n for n in ('DCFlushRange', 'DCZeroRange', 'memcpy', 'lrintf')] + [o])
    return o
host_objs += [thp_obj(P + '/ext/sms_thp/THPDec.c'), thp_obj(P + '/ext/sms_thp/THPAudio.c')]

# the GBA core (ext/gba_link on mGBA, built by build.sh): one object with only the wrapper's
# colo_mgba_* functions global, since mGBA's own names (GBAReset, GBARead, ...) are the game's too
def gba_obj():
    lib, mgba = S + '/gba_link/libcolo_gba.a', S + '/gba_link/mgba/libmgba.a'
    o = B + '/host/gba_core.o'
    if os.path.exists(o) and all(os.path.getmtime(o) > os.path.getmtime(x) for x in (lib, mgba)): return o
    keep = sorted(set(re.findall(r'\b(colo_mgba_[a-z_]+)\(', open(P + '/ext/gba_link/colo_gba.h').read())))
    if MAC:
        # through clang, which gives Apple's linker the -platform_version that Xcode 26's insists on
        sh(HOSTCC + ['-r', '-nostdlib', '-Wl,-force_load,' + lib, mgba] + ['-Wl,-exported_symbol,_' + n for n in keep] + ['-o', o])
        return o
    # the wrapper's own member pulls in what it uses of mGBA
    sh(HOSTCC + ['-r', '-nostdlib', '-o', o, '-Wl,--whole-archive', lib, '-Wl,--no-whole-archive', mgba])
    sh([OBJCOPY] + ['--keep-global-symbol=' + n for n in keep] + [o])
    return o
host_objs.append(gba_obj())

# ---- rename in game objects: main and the v*printf family (x32 va_list)
redef = L + '/redefine.txt'
WRAPPED = ['GXLoadPosMtxImm', 'GXLoadNrmMtxImm', 'GXLoadTexMtxImm', 'GXSetProjection', 'GXSetIndTexMtx', 'GXGetProjectionv',
           'GXGetViewportv', 'GXInitFogAdjTable', 'GXProject', 'GXInitLightColor', 'GXSetChanAmbColor', 'GXSetChanMatColor',
           'GXSetCopyClear', 'GXSetTevColor', 'GXSetTevKColor', 'GXSetTevColorS10', 'GXSetFog', 'GXSetDrawDoneCallback', 'GXSetDrawSyncCallback', 'GSlogWrite']
# (XD) the game's own global operator new and delete (GSmem) are for game code: the host's C++ (the renderer, glslang)
# keeps the C++ library's. So are its local-static guards (host/xd/sdk.c), which take a game address: the executable
# exports what it defines (-rdynamic), so under their own names a shared library's C++ (a Vulkan driver, an overlay)
# called them with its 64-bit guards and crashed
# (XD) the GPU FIFO functions: host/xd/gxfifo.c keeps the FIFOs the way XD's GS engine drives them
if game.XD:
    WRAPPED = WRAPPED + ['GXInit', 'GXInitFifoBase', 'GXInitFifoPtrs', 'GXInitFifoLimits', 'GXGetFifoPtrs', 'GXGetFifoBase',
                         'GXGetFifoSize', 'GXGetFifoLimits', 'GXGetCPUFifo', 'GXGetGPFifo', 'GXSaveCPUFifo', 'GXSaveGPFifo',
                         'GXFlush', 'GXSetCPUFifo', 'GXSetGPFifo', 'GXEnableBreakPt', 'GXDisableBreakPt',
                         'GXSetBreakPtCallback', 'GXGetGPStatus', 'GXGetFifoStatus', 'GXAbortFrame',
                         # and texture and palette objects in the SDK's layout (host/xd/gxtex.c)
                         'GXInitTexObj', 'GXInitTexObjCI', 'GXInitTexObjLOD', 'GXInitTexObjWrapMode', 'GXInitTexObjTlut',
                         'GXInitTlutObj', 'GXLoadTexObj', 'GXLoadTlut', 'GXSetDrawSync', 'GXReadDrawSync']
GAME_OWN = ['_Znwj', '_Znaj', '_ZdlPv', '_ZdaPv', '_ZdlPvj', '_ZdaPvj', '_ZnwjPv', '_ZnajPv',
            '__cxa_guard_acquire', '__cxa_guard_release', '__cxa_guard_abort',   # and its own math functions
            '__assert', '__fpclassifyf', 'acosf', 'atan2f', 'cosf', 'fabs', 'fabsf', 'fmodf', 'sinf', 'sqrtf', 'tanf'] if game.XD else []
# C library functions that take a function pointer: game code hands them a retail code address, which only colo_fn
# turns into a host function (host/fn.c), so the C library's own would jump to it (#214: qsort). The check after the
# symbols are read stops the link on any other such function a game unit calls.
WRAPPED = WRAPPED + ['qsort']
LIBC_CALLBACK = ('bsearch', 'qsort_r', 'qsort_s', 'bsearch_s', 'lfind', 'lsearch', 'tsearch', 'tfind', 'tdelete', 'twalk',
                 'atexit', 'at_quick_exit', 'on_exit', 'signal', 'sigaction', 'ftw', 'nftw', 'scandir', 'pthread_create',
                 'pthread_once', '_beginthread', '_beginthreadex', 'CreateThread', '_onexit')
open(redef, 'w').write('vsprintf colo_vsprintf\nvsnprintf colo_vsnprintf\nvprintf colo_vprintf\n' + ''.join('%s colo_%s\n' % (n, n) for n in WRAPPED)
                       + ''.join('%s colo_game%s\n' % (n, n) for n in GAME_OWN))
# (XD) the battle's units draw their random numbers through host/xd/fightrand.c (a stream of the battle's own when
# online), the rest of the game from HSD_Rand as before
fight_redef = L + '/redefine_fight.txt'
if game.XD:
    want = open(redef).read() + 'HSD_Rand colo_fight_HSD_Rand\n'
    if not os.path.exists(fight_redef) or open(fight_redef).read() != want: open(fight_redef, 'w').write(want)
# (and kaisuu: how many turns a status lasts, which the battle rolls through kaisuuGetKaisuu, as Colosseum's does through GSrand)
def is_fight(o): return game.XD and any((os.sep + 'pxdvs' + os.sep + 'app' + os.sep + u + os.sep) in o for u in ('fight', 'kaisuu'))
def objcopy(o):
    stamp = o + '.rd'
    newest = max(os.path.getmtime(o), os.path.getmtime(redef + '.ver'), os.path.getmtime(fight_redef) if is_fight(o) else 0)
    if os.path.exists(stamp) and os.path.getmtime(stamp) >= newest: return
    subprocess.run([OBJCOPY, '--redefine-syms=' + (fight_redef if is_fight(o) else redef), o], check=True)
    open(stamp, 'w').close()
ver = redef + '.ver'
if not os.path.exists(ver) or open(ver).read() != open(redef).read(): open(ver, 'w').write(open(redef).read())
list(ThreadPoolExecutor(os.cpu_count() or 4).map(objcopy, objs))
stage('renaming in game objects')

# ---- symbols
# as many paths as a command line holds: Windows' limit is 32767 characters
def batches(paths, limit=24000):
    batch, size = [], 0
    for p in paths:
        if batch and size + len(p) + 3 > limit:
            yield batch
            batch, size = [], 0
        batch.append(p); size += len(p) + 3
    if batch: yield batch

# the file of a line of `nm -A` (FILE: ADDRESS TYPE NAME, or FILE:ADDRESS TYPE NAME): FILE can hold a space
def nm_file(line): return re.sub(r':\s*[0-9a-fA-F]*\s*$', '', line.rsplit(None, 2)[0])

def nm(paths, macho=False, where=None):
    """defined (name -> type) and undefined names; Mach-O's leading underscore dropped.
    where: name -> the objects defining it (globally)"""
    d, u = {}, set()
    def name(n): return n[1:] if macho and n.startswith('_') else n
    for batch in batches(paths):
        out = subprocess.run([NM, '-A'] + batch, capture_output=True, text=True, errors='backslashreplace').stdout
        for l in out.splitlines():
            parts = l.split()
            if len(parts) >= 3 and len(parts[-2]) == 1:
                t, n = parts[-2], name(parts[-1])
                if t == 'U': u.add(n)
                elif t in 'TWDBRCVGS' or (macho and t == 'I') or (t in 'tdbr' and n.startswith('colo.')):
                    d.setdefault(n, t)
                    if where is not None and t.isupper() and t not in 'WV': where.setdefault(n, []).append(nm_file(l))
            elif len(parts) == 2 and parts[0] == 'U': u.add(name(parts[1]))
            elif len(parts) >= 2 and parts[-2] == 'U': u.add(name(parts[-1]))
    return d, u

gwhere = {}
gd, gu = nm(objs, where=gwhere)
stage('reading symbols')
if WIN:
    # colo_w_<name>: game code's own calls of C library functions the x86 backend may also call
    # (System V, colo_sysv_<name> in host/win32.c); these are ordinary Microsoft x64 calls
    # (XD: not those the game defines itself, MSL's sqrtf and fmodf: they are GAME_OWN's, the game's own on Linux too)
    wl = sorted(n for n in gu if n.startswith('colo_w_') and not (game.XD and n in gd))
    src = '/* generated by tools/link.py: game code\'s calls of these C library functions (tools/befix.py --win64) */\n'
    src += ''.join('__asm__(".text\\n.globl %s\\n%s: jmp %s\\n");\n' % (n, n, n[len('colo_w_'):]) for n in wl)
    if not os.path.exists(L + '/wlibc.c') or open(L + '/wlibc.c').read() != src: open(L + '/wlibc.c', 'w').write(src)
    host_objs.append(cc(L + '/wlibc.c'))
hwhere = {}
hd, hu = nm(host_objs + [S + '/sms_gx/libsms_gx.a'], macho=MAC, where=hwhere)
# reports: unit-local statics renamed to colo.<unit>.<name>, and local functions
extern_map, localfn, funcaddr = {}, {}, {}
for o in objs:
    j = o[:-2] + '.json'
    if os.path.exists(j):
        r = json.load(open(j))
        funcaddr.update(r.get('funcaddr', {}))
        extern_map.update(r.get('extern', {}))
        localfn.update(r.get('localfn', {}))
        localfn.update(r.get('cxxfn', {}))   # (XD) C++ functions by their Itanium names (befix.py)

libc = set()
if WIN:
    libs = [subprocess.run(['gcc', '-print-file-name=' + n], capture_output=True, text=True, errors='backslashreplace').stdout.strip()
            for n in ('libmsvcrt.a', 'libmingwex.a', 'libmingw32.a', 'libmoldname.a', 'libm.a')]
    for l in subprocess.run(['nm', '-g', '--defined-only'] + [x for x in libs if os.path.isabs(x)], capture_output=True, text=True, errors='backslashreplace').stdout.splitlines():
        p = l.split()
        if len(p) >= 3: libc.add(p[2])
elif MAC:
    # libSystem's exports, from the SDK's text stubs
    sdk = subprocess.run(['xcrun', '--show-sdk-path'], capture_output=True, text=True, errors='backslashreplace').stdout.strip()
    for tbd in glob.glob(sdk + '/usr/lib/system/*.tbd') + [sdk + '/usr/lib/libSystem.B.tbd']:
        t = open(tbd, errors='replace').read()
        for blk in re.findall(r'symbols:\s*\[([^\]]*)\]', t):
            for s in re.findall(r"'?_([A-Za-z0-9_$.]+)'?", blk): libc.add(s)
else:
    # gcc knows where this distribution keeps them (Debian's multiarch directory, Arch's /usr/lib, ...)
    for n in ('libc.so.6', 'libm.so.6'):
        lib = subprocess.run(['gcc', '-print-file-name=' + n], capture_output=True, text=True, errors='backslashreplace').stdout.strip()
        if not os.path.isabs(lib): lib = '/lib/x86_64-linux-gnu/' + n
        for l in subprocess.run(['nm', '-D', '--defined-only', lib], capture_output=True, text=True, errors='backslashreplace').stdout.splitlines():
            p = l.split()
            if len(p) >= 3: libc.add(p[2].split('@')[0])
    # without these names every libc function gets a stub below, and the stubs, exported from the
    # executable, also take the calls of the system's own libraries
    if not {'memcmp', 'sqrt'} <= libc: raise SystemExit('link: no C library symbols found (gcc -print-file-name, nm -D)')

bad = sorted(n for n in gu if n in LIBC_CALLBACK and n not in gd)
if bad: raise SystemExit('link: game code calls %s from the C library, which would call its function pointer (a retail '
                         'address) directly: give it a host version that calls through colo_call and rename it (WRAPPED)' % ', '.join(bad))

data_syms, stub_funcs, aliases = {}, [], {}
# (XD) a unit's file-local variable another unit declares extern: the one local of that name, if only one unit has it
local_data = {}
if game.XD:
    seen = {}
    for u, names in sy['locals'].items():
        for k, a in names.items(): seen.setdefault(k, set()).add(a)
    local_data = {k: next(iter(v)) for k, v in seen.items() if len(v) == 1}
for n in sorted(gu):
    if n in gd or n in hd: continue
    if n in extern_map: data_syms[n] = extern_map[n]; continue
    if n in sy['data']: data_syms[n] = sy['data'][n]; continue
    if n in local_data and n not in sy['funcs']: data_syms[n] = local_data[n]; continue
    m = re.match(r'^lbl_(8[0-9A-F]{7})$', n)
    if m: data_syms[n] = int(m.group(1), 16); continue
    if n in libc or n.startswith('llvm.') or n.startswith('__stack_chk'): continue
    m = re.match(r'^(.*)__c\d+$', n)
    if m:
        base = m.group(1)
        if base in sy['data'] or re.match(r'^lbl_8[0-9A-F]{7}$', base) or base in extern_map:
            data_syms[n] = sy['data'].get(base) or extern_map.get(base) or int(base[4:], 16); continue
        aliases[n] = base; continue
    # CodeWarrior's C++ mangling (`name__F<args>`) of a function the host compiler built as C
    # (`#pragma cplusplus on` units)
    m = re.match(r'^(\w+?)__F\w*$', n)
    if m and (m.group(1) in gd or m.group(1) in hd): aliases[n] = m.group(1); continue
    # a C++ unit's Itanium-mangled reference (`_Z15_toolentryAllocm`) to a function the
    # decomp names by its CodeWarrior mangling or as plain C
    m = re.match(r'^_Z(\d+)(\w+)$', n)
    if m and len(m.group(2)) >= int(m.group(1)):
        base = m.group(2)[:int(m.group(1))]
        cands = [base] if (base in gd or base in hd) else sorted(x for x in gd if x.startswith(base + '__F'))
        if len(cands) == 1: aliases[n] = cands[0]; continue
    stub_funcs.append(n)

# (XD) a function one unit names the CodeWarrior way and another defines the Itanium way, or by another of
# Itanium's names for the same constructor or destructor: the same function, found by its demangled name
if game.XD and stub_funcs:
    import cxxnames
    def loose(t):   # x32: int and long are both 32 bits, so operator new(unsigned int) is the console's (unsigned long)
        return re.sub(r'\bunsigned int\b', 'unsigned long', t) if t else t
    defined = [d for d, t in gd.items() if t in 'TtWw']
    def itanium(d): return d[len('colo_game'):] if d.startswith('colo_game_Z') else d   # (GAME_OWN's renames)
    itext = cxxnames.itanium_demangle([itanium(d) for d in defined] + [n for n in stub_funcs])
    bytext = {}
    for d in defined:
        t = itext.get(itanium(d)) if itanium(d).startswith('_Z') else cxxnames.cw_demangle(d)
        if t: bytext.setdefault(loose(t), []).append(d)
    left = []
    for n in stub_funcs:
        t = loose(itext.get(n) if n.startswith('_Z') else cxxnames.cw_demangle(n))
        c = bytext.get(t, [])
        # a constructor's or destructor's variants: the base object's (C2, D2) is the complete one's here (no virtual
        # bases); never the deleting destructor (D0)
        c = [d for d in c if not re.search(r'D0E', d)] or ([] if c and all(re.search(r'D0E', d) for d in c) else c)
        if len(c) > 1: c = sorted(c, key=lambda d: (not re.search(r'[CD]2E', d), d))[:1]
        if c: aliases[n] = c[0]
        else: left.append(n)
    stub_funcs = left

with open(L + '/syms.ld', 'w') as f:
    for n, a in sorted(data_syms.items()):
        f.write('"%s" = 0x%08X;\n' % (n, a) if not re.match(r'^[A-Za-z_][A-Za-z0-9_.$]*$', n) else '%s = 0x%08X;\n' % (n, a))

# block-scope declarations fixconf.py gave their own name: the same function
for a, b in aliases.items():
    if b not in gd and b not in hd and b not in libc: stub_funcs.append(b)
# a wrapped function a unit calls through such a name: the wrap (--wrap only renames references by the function's own name)
WRAPPED_ALIASES = {'fightMenuYesNo'}   # online co-op's battle questions (host/netcoop.c): Colosseum's wsCmd5A asks under an alias
WRAPPED_ALIASES |= {'itemUse2Pokemon'} if game.XD else {'fn_80144574'}   # online co-op: the bag's item use (host/netcoop.c)
with open(L + '/syms.ld', 'a') as f:
    for a, b in sorted(aliases.items()): f.write('%s = %s;\n' % (a, '__wrap_' + b if b in WRAPPED_ALIASES else b))

# (XD) a function the game only takes the address of (a callback it hands to the SDK): with nothing defining it, the
# indirect call would find no host function at that retail address, so it gets a logging stub there too
if game.XD:
    stub_funcs += [n for n in funcaddr if n not in gd and n not in hd and n not in libc and n not in aliases]
stub_funcs = sorted(set(stub_funcs))
SYMP = '_' if MAC else ''   # Mach-O's C symbol prefix (asm labels name the symbol itself)
def cname(n): return re.sub(r'[^A-Za-z0-9_]', '_', n)
with open(L + '/stubs.c', 'w') as f:
    f.write('/* generated by tools/link.py: functions nothing provides yet */\n#include "colo.h"\n')
    f.write('static void hit(const char* n) { static int c; if (c++ < 400) colo_log("stub: %s\\n", n); }\n')
    for n in stub_funcs:
        f.write('unsigned int stub_%s(void) __asm__("%s%s");\nunsigned int stub_%s(void) { hit("%s"); return 0; }\n' % (cname(n), SYMP, n, cname(n), n))

# ---- function table
funcs = {}
alld = dict(gd); alld.update(hd)
for n in list(alld) + stub_funcs:
    if alld.get(n, 'T') not in 'TWt': continue
    a = None
    if n in localfn: a = localfn[n]
    elif n in sy['funcs']: a = sy['funcs'][n]
    elif n in local_data: a = local_data[n]   # (XD) defined globally by the decomp, file-local in retail
    if a is not None and n != 'main': funcs.setdefault(a, n)
with open(L + '/fntab.c', 'w') as f:
    f.write('/* generated by tools/link.py: retail code address -> host function */\n#include "colo.h"\n')
    items = sorted(funcs.items())
    for a, n in items: f.write('extern void F_%08X(void) __asm__("%s%s");\n' % (a, SYMP, n))
    f.write('struct { u32 addr; void (*fn)(void); const char* name; } colo_fntab[] = {\n')
    for a, n in items: f.write('  {0x%08X, F_%08X, "%s"},\n' % (a, a, n.replace('"', '')))
    f.write('};\nconst u32 colo_fntab_n = %d;\n' % len(items))
    # each function's parameter classes, for a function that takes floating-point ones: 'i'
    # integer or pointer, 'f' float, 'd' double (the script VM's native calls, colo_fn_sig)
    params = {}   # as the units define them
    for ir in glob.glob(B + '/obj/**/*.be.ll', recursive=True):
        with open(ir, errors='replace') as units_ir:
            for l in units_ir:
                if l.startswith('define '):
                    m = re.match(r'^define [^@]*@([-\w.$"]+)\((.*)\)[^(]*\{$', l.rstrip('\n'))
                    if m and 'float' in m.group(2) or m and 'double' in m.group(2):
                        params.setdefault(m.group(1), [q.split()[0] for q in re.split(r',(?![^()]*\))', m.group(2)) if q.strip()])
    def fnsig(n):
        ps = params.get(n)
        if not ps or '...' in ps or not any(p in ('float', 'double') for p in ps): return 'NULL'
        return '"%s"' % ''.join({'float': 'f', 'double': 'd'}.get(p, 'i') for p in ps)
    f.write('const char* const colo_fnsig[] = {\n')
    for a, n in items: f.write('  %s,\n' % fnsig(n))
    f.write('};\n')
if game.XD:   # XD has no REL modules (tools/rels.py writes Colosseum's)
    src = '/* generated by tools/link.py: XD has no REL modules */\n'
    if not os.path.exists(L + '/rels.c') or open(L + '/rels.c').read() != src: open(L + '/rels.c', 'w').write(src)
gen_objs = [cc(L + '/stubs.c'), cc(L + '/fntab.c'), cc(L + '/rels.c')]
if WIN:
    # the executable's icon: the game's memory card icon, from the decomp's main.dol (make_icon.py)
    D = (os.environ.get('DECOMP') or os.path.dirname(P) + '/pkmn-colosseum').replace(os.sep, '/')
    # (only there when the decomp was set up from the disc; a build without it has no icon)
    ico, rc, res, dol = L + '/colosseum.ico', L + '/colosseum.rc', L + '/colosseum.res.o', D + '/orig/GC6E01/sys/main.dol'
    if os.path.exists(dol) and subprocess.run([sys.executable, P + '/tools/make_icon.py', dol, ico]).returncode == 0:
        open(rc, 'w').write('1 ICON "colosseum.ico"\n')
        sh(['windres', '--input-format=rc', '--output-format=coff', rc, '-o', res], cwd=L)
        gen_objs.append(res)

out = EXE
WRAP = '-Wl,--wrap=GSmoviePlayCheck,--wrap=GSmoviePlay,--wrap=HSD_ShadowSetSize,--wrap=GScameraLoadCameraMatrix,--wrap=GScameraLoadActiveCameraMatrix,--wrap=GScameraLoadProjection,--wrap=GSmsgFontOpen,--wrap=GSmsgFontClose,--wrap=THPGXYuv2RgbDraw,--wrap=heroMoveMain,--wrap=pokemonEvolutionCheck,--wrap=GSgfxRender,--wrap=pokemonCreate,--wrap=pokemonWazaCreate,--wrap=pokemonSetDarkPokemonStatus,--wrap=gbaPokemonToGC,' \
       '--wrap=WazaSequence_Start,--wrap=wazaSequenceSysUpdate,--wrap=GSsndGetStatus,--wrap=GSsndClose,--wrap=winMsgOpenFight,--wrap=winMsgOpenFight2,--wrap=winMsgOpenFightNoWait,--wrap=winMsgCloseFight,' \
       '--wrap=menuDaemon,--wrap=windowGetKeyInfo,--wrap=menuFightDrawWaza,--wrap=menuFightDrawCmdMsg,--wrap=menuFightDrawType,--wrap=menuFightDrawSecretWazaDoc,--wrap=winSpriteDraw,--wrap=pokemonCreateRndFit,--wrap=pokemonCreateRnd,--wrap=savedataCreate,--wrap=menuOffScreenDraw,' \
       '--wrap=GSflagGet,--wrap=deckRegister,--wrap=deckUnRegister,--wrap=_ZN11DeckPokemon17getDeckPokemonObjEm,--wrap=scriptCatchPokemon,--wrap=_ZN4Hero10pokemonGetEP19HeroPokemonGetParamb,--wrap=_ZNK11DarkPokemon12getPokemonIDEv,--wrap=openMenuGBA,' \
       '--wrap=pokemon_SetPokemonWazaPp,--wrap=pokemonDB_GetGiveExp,--wrap=fightTrainer_GetOkaneBai,--wrap=pokemonAddDpFormPokemonDpFilterId,--wrap=pokemonAddDp,--wrap=peopleMoveForward,--wrap=peopleMoveAlongAngle,' \
       '--wrap=_ZN4Hero13setRestertPosEv,--wrap=floorReturnSavePoint,--wrap=heroMoveInit,--wrap=winMsgOpenField,--wrap=winMsgOpenFieldWithSE,--wrap=winMsgOpen,--wrap=winMsgOpenWithSE,--wrap=menuOpen,--wrap=menuFieldMain,--wrap=menuItemBiosGetPtr,--wrap=menuFieldDrawItem2,--wrap=floorRegisterScriptModule,--wrap=memcardTaskCall,--wrap=GSmsgOpen,--wrap=GSboundIsInViewFast,--wrap=peopleTalkCheck,--wrap=fightMenuFightTrainerGcHeroOpenMenu,--wrap=fightFloorSetMenuFightAction,--wrap=fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon,--wrap=fightOutPokemonCheckFightActionSelect,--wrap=fightEncount,--wrap=fightTrainerCreateFightTrainerDataIdToHero,--wrap=fightFloorIsGcHeroWin,--wrap=fightOutPokemonCreateFightActionUseItem,--wrap=GSfloorChange,--wrap=floorChange,--wrap=floorEventCtrlDoor,--wrap=darkPokemonGetReliveNum,--wrap=floorSound_playSound,--wrap=fightTrainerBackFightPokemonToTemotiPokemon,--wrap=fightOutPokemonIsNokoriHpFollowing' if game.XD else '-Wl,--wrap=fn_801D0748,--wrap=fightTrainerBackFightPokemonToTemotiPokemon,--wrap=fightOutPokemonIsNokoriHpFollowing,--wrap=winMsgOpenFieldWithSE,--wrap=darkPokemonCheckFlag16,--wrap=darkPokemonCheckFlag12,--wrap=darkPokemonCheckFlag14,--wrap=darkPokemonCheckFlag0C,--wrap=darkPokemonSetFlag14,--wrap=darkPokemonSetFlag0C,--wrap=fn_801EE398,--wrap=std081_flagCheckTrue,--wrap=std078_flagSetFalse,--wrap=_flagSet,--wrap=heroMoveTermEvent,--wrap=fn_801EE958,--wrap=fn_801EEB34,--wrap=fn_801EE470,--wrap=darkPokemonSaveSetDp,--wrap=darkPokemonSaveGet4A6,--wrap=darkPokemonSaveSet4A6,--wrap=darkPokemonSaveGet8,--wrap=darkPokemonSaveSet8,--wrap=darkPokemonSaveGetC,--wrap=pokemonEvolutionCheck,--wrap=floorLink,--wrap=floorRequestChange,--wrap=windowGetValue,--wrap=fn_800F7BC4,--wrap=menuModelInit,--wrap=menuModelTerm,--wrap=GSinputGetLeftStickXData,--wrap=THPPlayerOpen,--wrap=THPGXYuv2RgbDraw,--wrap=THPPlayerGetState,--wrap=msgctrlSetValue,--wrap=pokemonBiosSetPokemonWazaPp,--wrap=windowOpen,--wrap=fn_800060F0,--wrap=HSD_ShadowSetSize,--wrap=winSpriteDraw,--wrap=gfxWorldToScreen,--wrap=gfxProjectPoint,--wrap=_distortionEffectUpdateMatrices,' \
       '--wrap=savedataCreate,--wrap=heroMoveRunEvent,--wrap=fn_8011418C,--wrap=floorReturnToSavedRoom,--wrap=menuItemBiosGetPtr,--wrap=fn_8000D3AC,--wrap=GSmsgPrintColor,--wrap=GSmsgGetRect,--wrap=heroPokemonGetBlacky,--wrap=heroPokemonGetEifie,--wrap=heroPokemonGetPrasle,--wrap=heroPokemonGetHouou,--wrap=pokemonCreate,--wrap=pokemonWazaCreate,--wrap=pokemonSetDarkPokemonStatus,--wrap=pokeconvPokemonFromGBA,--wrap=darkPokemonSaveGet4A0,--wrap=pokemonCheckRare,--wrap=pokemonCreateSequence,--wrap=fn_801DE190,--wrap=pokemonCreateRndFit,--wrap=GSmsgOpen,--wrap=winMsgOpenFight,--wrap=winMsgOpenFightNoWait,' \
       '--wrap=wsCmd03,--wrap=GSsndGetStatus,--wrap=soundKill,--wrap=wazaSequenceEntryUpdate,--wrap=pokemonBiosSetHp,--wrap=fightTrainerKindDataBiosGetSyoukinBairitu,--wrap=pokemonAddDpFormPokemonDpFilterId,--wrap=heroMoveMain,' \
       '--wrap=menuDaemon,--wrap=menuFightDrawWaza,--wrap=menuFightDrawCmdMsg,--wrap=menuFightDrawType,--wrap=fn_8001501C,--wrap=fn_8002B088,--wrap=GSinputGetRightStickXData,--wrap=GSinputGetRightStickYData,--wrap=windowGetKeyInfo,--wrap=wazaSequenceSysStartWaza,--wrap=pcboxGetNbPokemonBox,--wrap=pcboxGetPokemonBoxNbEmptySlot,--wrap=getPokemonBoxNbUsedSlot__5PCBOXFSc,--wrap=pcboxSetPokemonBoxName,--wrap=pcboxGetPokemonBoxName,--wrap=delPokemon__5PCBOXFScSc,--wrap=setPokemon__5PCBOXFP7PokemonScSc,--wrap=getPokemon__5PCBOXFScSc,--wrap=pcboxAddPokemon,--wrap=pcboxInit,--wrap=menuOffScreenDraw'
# Play as (host/player.c): the battle model of a trainer who'd be Wes, and a menu's model of Wes
if not game.XD: WRAP += ',--wrap=wazaSequenceTrainerCreate,--wrap=menuPokemonModelRequestById,--wrap=heroMoveInit,--wrap=GSgfxDrawScene,--wrap=fn_80191118,--wrap=GSmodelDrawAll,--wrap=gsParticleDraw,--wrap=peopleFindTalkTarget,--wrap=fightMenuFightTrainerGcHeroOpenMenu,--wrap=fightFloorSetMenuFightAction,--wrap=fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon,--wrap=fightOutPokemonCheckFightActionSelect,--wrap=fightStartEncount,--wrap=fightFloorIsGcHeroWin,--wrap=fightOutPokemonCreateFightActionUseItem,--wrap=peopleSetSpeedFromAmount,--wrap=floorEventCtrlDoor'
# a Pokemon's size on the summary's ribbons page (host/pokemonsize.c)
if not game.XD: WRAP += ',--wrap=fn_80096C48,--wrap=fn_80093B4C'
# (Colosseum) a menu's Pokemon framed by the box of the meshes it shows: host/menumodelbound.c
if not game.XD: WRAP += ',--wrap=_menuPokemonModelSetupView,--wrap=_modelBoundPObj__FP9_HSD_PObjP5GSmtxP5GSmtxP5GSmtxPv'
# both players' trainers in a co-op battle (host/coopbattle.c)
# XD play as (host/xd/player.c): story scenes' cameras for a taller hero
if game.XD: WRAP += ',--wrap=cameraUpdate'
if game.XD: WRAP += ',--wrap=battleGridUpdate,--wrap=fightTrainerCreate,--wrap=wazaSequenceSysRelease,--wrap=wazaSequenceSysInit,--wrap=fightTrainerBallThrowEffect'
if not game.XD: WRAP += ',--wrap=battleGridUpdate,--wrap=GSmodelSetPosition,--wrap=GSmodelSetRotation,--wrap=wazaSequenceOwnerSetVisibility,--wrap=wazaSequenceSysRelease,--wrap=wazaSequenceSysInit,--wrap=fightTrainerBallThrowEffect'
# a battle sequence's camera animation forgotten once the sequence releases it, so its number isn't looked up in
# other groups (host/cameraanime.c)
if not game.XD: WRAP += ',--wrap=fn_800F9210,--wrap=fn_800F915C'
# online co-op: the battle's questions (learn the move? which to forget?) are the host's to answer (host/netcoop.c)
WRAP += ',--wrap=fightMenuYesNo,--wrap=fightMenuWazaWasure'
# online co-op: an item the bag uses on a Pokemon is used in the other game too (host/netcoop.c)
WRAP += ',--wrap=itemUse2Pokemon' if game.XD else ',--wrap=fn_80144574'
# the P*DA's Snag List with More Shadow Pokemon's extras (host/snaglist.c)
if not game.XD: WRAP += ',--wrap=fn_801EEFAC,--wrap=darkPokemonSaveGet49C,--wrap=darkPokemonSaveGetName,--wrap=pdaSnagListDrawDetail,--wrap=pdaSnagListGetTrainerName'
# e-Reader cards from dumps (host/ecard.c): the scan answered without a GBA, the card save's wcscpy the game's own, and
# Phenac Stadium's left door to the reception
if not game.XD: WRAP += ',--wrap=gbaBootPrepare,--wrap=gbaBootRun,--wrap=gbaBootWaitThread,--wrap=cardeDecode,--wrap=wcscpy,--wrap=winMsgOpenField,--wrap=winMsgOpen'
# the Shadow Pokemon Lab's alarm at volume 0 (host/labalarm.c)
if not game.XD: WRAP += ',--wrap=soundStart,--wrap=soundSetVolume'
# Prize money and Poke Coupons (host/rewards.c): the scripts' coupon adds, Battle Mode's coupons, the scripts' coupon messages
WRAP += ',--wrap=scriptAddPoint,--wrap=msgctrlSetValue' if game.XD else ',--wrap=scriptAddPokecoupon,--wrap=couponCalcEarned,--wrap=cms_RegisterScript'
# Mt. Battle's "Advance to the next ZONE?" answered Yes without its menu (host/mtbattle.c)
if not game.XD: WRAP += ',--wrap=std011_dialogDisplayYesNoMenu'
# a trade's arrival opening the PC straight into its boxes (host/shadowtrade.c, host/xd/shadowtrade.c open_pc)
WRAP += ',--wrap=menuOpen' if not game.XD else ',--wrap=windowCheckCursor,--wrap=windowGetValue'
# the Pokemon that follows the player (host/follower.c): a floor's files go; its joints' ease from clip to clip
WRAP += ',--wrap=psRemoveParticle' + (',--wrap=_Z19modelApplyAnimationP8_GSmodel' if game.XD else ',--wrap=GSmodelApplyAll')
# sms_gx's Vulkan backend needs glslang, which CMake builds only when it could download it (else the game
# draws with OpenGL): SMS_GX_VULKAN_BUILT in its cache says which it built, as CMake's own link would know.
def vulkan_built():
    try: cache = open(S + '/sms_gx/CMakeCache.txt', encoding='utf-8', errors='replace').read()
    except OSError: cache = ''
    m = re.search(r'^SMS_GX_VULKAN_BUILT:\w+=(\w+)', cache, re.M)
    if m: return m.group(1).upper() in ('ON', 'TRUE', '1', 'YES')
    return os.path.exists(GLSLANG_LIBS[0])
GLSLANG_LIBS = [S + '/sms_gx/_vkdeps/glslang-build/SPIRV/libSPIRV.a', S + '/sms_gx/_vkdeps/glslang-build/glslang/libglslang.a', S + '/sms_gx/_vkdeps/glslang-build/glslang/libglslang-default-resource-limits.a']
VULKAN = vulkan_built()
GX_LIBS = [S + '/sms_gx/libsms_gx.a'] + (GLSLANG_LIBS if VULKAN else [])
if not VULKAN: print('sms_gx was built without its Vulkan backend (its downloads failed): the game draws with OpenGL')
if MAC:
    sys.path.insert(0, P + '/tools')
    import link_macos
    link_macos.link(globals())
    raise SystemExit(0)
if WIN:
    # Game code holds addresses of its code and data in 32 bits (x32): the image stays at a
    # fixed address below 4 GiB, as the Linux build's -Ttext-segment does. Everything is linked
    # in (SDL2, the C and C++ runtimes): the executable needs only Windows' own DLLs.
    cmd = ['g++', '-o', out, '-Wl,--image-base=0x20000000', '-Wl,--disable-dynamicbase', '-Wl,--disable-high-entropy-va',
           '-Wl,--allow-multiple-definition', '-Wl,--stack,8388608', WRAP, '-static'] + host_objs + gen_objs + objs + GX_LIBS + \
          [L + '/syms.ld', '-lSDL2', '-ld3d11', '-ldxgi', '-lopengl32', '-lwinmm', '-lws2_32', '-limm32', '-lversion', '-lsetupapi', '-ldinput8',
           '-lkernel32', '-luser32', '-lgdi32', '-lshell32', '-lole32', '-loleaut32', '-luuid', '-ladvapi32', '-lshlwapi', '-lm']
else:
    cmd = ['g++', '-no-pie', '-o', out, '-Wl,-Ttext-segment=0x20000000', '-Wl,--no-warn-rwx-segments', '-Wl,--allow-multiple-definition', '-rdynamic', WRAP] + host_objs + gen_objs + objs + \
          GX_LIBS + [L + '/syms.ld', '-lSDL2', '-lEGL', '-ldl', '-lpthread', '-lm']
link_cwd = None
if WIN:
    # g++ hands the response file on to ld, which reads it in Windows' ANSI code page, while this writes UTF-8: a
    # folder named with a letter outside ASCII (E:/Games/Pokémon Colosseum) made every file in it missing to ld.
    # From this folder the build's files are named relative to it, in ASCII; what g++ adds itself (its libraries
    # and start files) it passes on the command line, which Windows converts for ld.
    link_cwd = P
    def here(a):
        if not os.path.isabs(a): return a
        try: rel = os.path.relpath(a, P).replace(os.sep, '/')
        except ValueError: return a   # another drive
        return rel if rel.isascii() else a
    cmd = [cmd[0]] + [here(a) for a in cmd[1:]]
open(L + '/cmd.rsp', 'w').write(rsp(cmd[1:]))
r = subprocess.run(['g++', '@' + L + '/cmd.rsp'], capture_output=True, text=True, errors='backslashreplace', cwd=link_cwd)
errs = r.stderr
open(L + '/link.log', 'w').write(errs)
print('game objs', len(objs), 'data syms', len(data_syms), 'stubs', len(stub_funcs), 'fntab', len(funcs))
if r.returncode:
    lines = [l for l in errs.splitlines() if 'error' in l or 'undefined' in l or 'multiple' in l]
    # ld's own reasons ("cannot find", "cannot open output file", "No space left on device") say neither: when
    # only collect2's closing line matched, the end of link.log is what says why
    if not [l for l in lines if 'ld returned' not in l]: lines = [l for l in errs.splitlines() if l.strip()][-20:]
    print('\n'.join(lines[:40]))
    raise SystemExit(1)
print('linked', out)
cache_report()
