#!/usr/bin/env python3
"""The port's changes to the decomp: build/mirror is what clang compiles, the decomp's sources at the commit in
patches/pkmn-colosseum-base.txt with patches/pkmn-colosseum-port.patch on them, then each patch of patches/series/ in
name order. The decomp is never modified.

pkmn-colosseum-port.patch is generated and frozen: new changes go in the series, where each has one purpose, a name
that says it, and a comment at its top saying why it exists (docs/DEVELOPMENT.md). To make one, edit the files in
build/mirror and save.
  decomp_patch.py apply       write build/mirror and the unit lists; only what changed, so the rest doesn't rebuild
  decomp_patch.py save NAME   keep what build/mirror changes as patches/series/NAME.patch, after the others (or in place
                              of NAME, if it is the last), with its reason from stdin or the patch's own top
  decomp_patch.py lists       keep build/'s unit lists beside the patch

tools/remirror.sh makes a mirror from the decomp alone, a starting point for moving the decomp's pin: it knows
nothing of the changes saved since, so bring those over before saving."""
import filecmp, glob, hashlib, json, os, shutil, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
D = os.environ.get('DECOMP', '')
B = game.B
M = B + '/mirror'
BASE = P + '/patches/%s-base.txt' % game.PATCHES
PATCH = P + '/patches/%s-port.patch' % game.PATCHES
LISTS = P + '/patches/%s-port.json' % game.PATCHES
SERIES = P + '/patches/' + game.SERIES
NAMES = ('unit_flags', 'skip_units')
STAMP = M + '/.patch'
SOURCES = ('.c', '.h', '.cpp', '.hpp', '.inc')


def read(path):
    with open(path, 'rb') as f: return f.read()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f: f.write(data)


def order(path):
    """by number, then name: 140-x comes after 90-y (a plain sort of the names would put it before 20-z)"""
    name = os.path.basename(path)
    digits = name[:len(name) - len(name.lstrip('0123456789'))]
    return (int(digits) if digits else -1, name)


def series(): return sorted(glob.glob(SERIES + '/*.patch'), key=order)


def stamp(): return hashlib.sha256(read(BASE) + read(PATCH) + read(LISTS) + b''.join(read(p) for p in series())).hexdigest().encode()


def sources(root):
    """the files the patch covers, relative to root"""
    for top in ('src', 'include') + (('extern/musyx/src', 'extern/musyx/include') if game.XD else ()):
        for folder, _, names in os.walk(os.path.join(root, top)):
            for name in names:
                if name.endswith(SOURCES): yield os.path.relpath(os.path.join(folder, name), root).replace(os.sep, '/')


def copy_sources(root, dest):
    """with Unix line ends, which a Windows checkout of git may not have: the patch is made against those"""
    for rel in sources(root): write(dest + '/' + rel, read(root + '/' + rel).replace(b'\r\n', b'\n'))


def check_decomp():
    commit = subprocess.run(['git', '-C', D, 'rev-parse', 'HEAD'], capture_output=True, text=True, errors='backslashreplace').stdout.strip()
    base = read(BASE).decode().strip()
    if commit and commit != base:
        raise SystemExit('decomp_patch.py: the decomp is at %s, and the patch is for %s' % (commit, base))


def old_fixes():
    """what remirror.sh makes the mirror with: a change to it after this reaches no build, so it must not pass unseen"""
    if game.XD: return ''   # (Colosseum's first mirror was made by scripts; XD's patches are all in its series)
    files = [P + '/tools/manual_fixes.py'] + sorted(glob.glob(P + '/tools/asm_c/*.c'))
    return hashlib.sha256(b''.join(read(f).replace(b'\r\n', b'\n') for f in files)).hexdigest()


def check_old_fixes():
    if not game.XD and json.loads(read(LISTS)).get('old_fixes') != old_fixes():
        raise SystemExit('decomp_patch.py: tools/manual_fixes.py or tools/asm_c changed, and no build reads them: '
                         'make the change in build/mirror and run decomp_patch.py save instead')


XD_GENERATED = ['pokecolo/resident_fnt.inc', 'pokecolo/common_fnt.inc', 'pokecolo/common_tbl.inc',
                'pokecolo/system_error_fnt.inc', 'pokecolo/system_error_tbl.inc', 'pokecolo/debug_menu_tbl.inc',
                'pokecolo/debug_menu_fnt.inc', 'memcard/banner.inc', 'memcard/icon.inc']


def make(dest, patches):
    copy_sources(D, dest)
    # headers the decomp's own build generates, in a decomp with the game's files
    generated = D + '/build/%s/include' % game.ID
    if os.path.isdir(generated): shutil.copytree(generated, dest + '/geninclude')
    elif game.XD:
        # XD's code includes data its own build extracts from main.dol (fonts, tables, the card icon), as the
        # initial contents of statics that befix.py maps to their addresses in the DOL, which the host loads from
        # the disc: what they hold here is never used, so a byte each, and no game files are needed to build
        for name in XD_GENERATED:
            os.makedirs(os.path.dirname(os.path.join(dest, 'geninclude', name)), exist_ok=True)
            with open(os.path.join(dest, 'geninclude', name), 'w') as f: f.write('0\n')
    for patch in patches:
        if not os.path.getsize(patch): continue   # (XD has no generated first patch)
        try:
            r = subprocess.run(['patch', '-p1', '-s', '-F0', '--binary', '--no-backup-if-mismatch', '-d', dest, '-i', patch],
                               capture_output=True, text=True, errors='replace')
        except OSError as e:
            raise SystemExit('decomp_patch.py: could not run patch: %s' % e)
        if r.returncode:
            raise SystemExit('decomp_patch.py: %s does not apply:\n%s' % (os.path.basename(patch), (r.stdout + r.stderr)[-2000:]))


def move_changes(new):
    """files whose contents are the same keep their timestamps, so only they rebuild"""
    wanted = set()
    for folder, _, names in os.walk(new):
        for name in names:
            rel = os.path.relpath(os.path.join(folder, name), new)
            wanted.add(rel)
            target = os.path.join(M, rel)
            if not os.path.exists(target) or not filecmp.cmp(os.path.join(folder, name), target, shallow=False):
                os.makedirs(os.path.dirname(target), exist_ok=True)
                os.replace(os.path.join(folder, name), target)
    for folder, _, names in os.walk(M):
        for name in names:
            rel = os.path.relpath(os.path.join(folder, name), M)
            if rel not in wanted: os.remove(os.path.join(M, rel))


def apply():
    check_old_fixes()
    if os.path.exists(STAMP) and read(STAMP) == stamp(): return
    check_decomp()
    new = M + '.new'
    shutil.rmtree(new, ignore_errors=True)
    os.makedirs(new)
    make(new, [PATCH] + series())
    if os.path.isdir(M): move_changes(new)
    else: os.replace(new, M)
    shutil.rmtree(new, ignore_errors=True)
    lists = json.loads(read(LISTS))
    for name in NAMES: write('%s/%s.json' % (B, name), json.dumps(lists[name], indent=1).encode())
    write(STAMP, stamp())


def save(name):
    """what build/mirror changes over the patches before NAME: NAME's patch"""
    check_decomp()
    path = '%s/%s.patch' % (SERIES, name)
    existing = series()
    if path in existing and path != existing[-1]: raise SystemExit('decomp_patch.py: %s is not the last patch' % name)
    before = [PATCH] + [p for p in existing if p != path]
    header = sys.stdin.read() if not sys.stdin.isatty() else ''
    if not header.strip() and os.path.exists(path):
        header = read(path).decode().split('diff --git')[0]
    if not header.strip(): raise SystemExit('decomp_patch.py: say why this patch exists, on stdin')
    with tempfile.TemporaryDirectory(dir=B) as temporary:
        make(temporary + '/a', before)
        shutil.rmtree(temporary + '/a/geninclude', ignore_errors=True)
        copy_sources(M, temporary + '/b')
        r = subprocess.run(['git', '-c', 'core.autocrlf=false', '-c', 'core.safecrlf=false', 'diff', '--no-index', '--text', '--no-renames',
                            '--no-color', '--src-prefix=', '--dst-prefix=', 'a', 'b'], cwd=temporary, capture_output=True)
    if r.returncode > 1: raise SystemExit('decomp_patch.py: ' + r.stderr.decode(errors='replace'))
    write(path, ''.join('# ' + l.lstrip('# ') + '\n' for l in header.strip().splitlines()).encode() + r.stdout)
    write(STAMP, stamp())
    print('%d lines in %s' % (r.stdout.count(b'\n'), os.path.relpath(path, P)))


def lists():
    write(LISTS, (json.dumps({**{name: json.loads(read('%s/%s.json' % (B, name))) for name in NAMES}, 'old_fixes': old_fixes()},
                             indent=1, sort_keys=True) + '\n').encode())


if __name__ == '__main__':
    {'apply': apply, 'save': lambda: save(sys.argv[2]), 'lists': lists}[sys.argv[1]]()
