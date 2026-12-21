#!/usr/bin/env python3
"""Make each game unit in build/mirror compile with clang, by the mechanical rules of prep.py.

Reads clang's errors and edits the mirror copies:
* "conflicting types for 'X'" / "redeclaration of 'X' with a different type":
  comment out the declaration that is not a definition (the later one if both are).
* "redefinition of 'X'" where one of the two is a declaration-free duplicate body
  (shim units that include a source twice) is reported, not fixed.
Errors it cannot fix are written to build/fixconf.json.

Units share headers, so the result must not depend on which unit gets to one first. The work
goes in rounds: every pending unit compiles at once with nothing being edited, then each gets
one fix, in a fixed order. A unit whose errors name a file already edited in the round waits
for the next one, as its line numbers are out of date. The same sources always give the same
mirror.

Usage: fixconf.py UNITS.json
"""
import json, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
M = os.environ.get('COLO_MIRROR', P + '/build/mirror')
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cflags
CLANG, CFLAGS = cflags.CLANG, cflags.GAME_CFLAGS
units = json.load(open(sys.argv[1]))

def compile_unit(src):
    cpp = src.endswith('.cpp')
    flags = [f for f in CFLAGS if f != '-fgnu89-inline'] + ['-x', 'c++', '-std=gnu++11'] if cpp else CFLAGS
    r = subprocess.run(CLANG + flags + sorted(UNIT_FLAGS.get(src, ())) + DECOMP_DEFS.get(src, []) + ['-fsyntax-only', '-ferror-limit=0', src], cwd=M, capture_output=True, text=True, errors='replace')
    return src, r.returncode, r.stderr

DECL_RE = re.compile(r'^\s*(?:extern\s+|static\s+|inline\s+)*(?:(?:const|volatile|unsigned|signed|struct|union|enum)\s+)*[A-Za-z_]\w*(?:\s*\*+\s*|\s+)(?:\*\s*)*[A-Za-z_]\w*\s*(?:\(|\[|;|=|,|__asm__)', re.S)

def decl_span(lines, ln):
    """Lines [a, b] of the declaration statement containing line ln (0-based), or None if it is
    not a declaration (a definition, a statement, or anything not shaped `type name ...;`)."""
    def plain(l):
        t = l.strip()
        return t and not t.startswith(('#', '//', '/*', '*')) and '*/' not in t and not t.endswith((';', '{', '}', ':'))
    a = ln
    while a > 0 and plain(lines[a - 1]) and ln - a < 6:
        a -= 1
    b = ln
    while b < len(lines) and ';' not in lines[b] and '{' not in lines[b] and b - ln < 6:
        b += 1
    if b >= len(lines): return None
    seg = '\n'.join(lines[a:b + 1])
    if '{' in seg.split(';')[0]: return None   # a definition
    if seg.lstrip().startswith(('//', '#', 'return', 'case', 'default', 'if', 'else', 'goto')): return None
    if not DECL_RE.match(seg): return None
    return a, b

TOUCHED = set()   # the files edited in this round

def replace(src, dst):
    os.replace(src, dst)
    TOUCHED.add(os.path.normpath(dst))

def comment_out(path, ln):
    full = path if os.path.isabs(path) else os.path.join(M, path)
    lines = open(full, encoding='utf-8', errors='surrogateescape').read().split('\n')
    if ln >= len(lines): return False
    sp = decl_span(lines, ln)
    if not sp: return False
    a, b = sp
    # only the declaration itself: if the line holds more statements, cut at ';'
    for i in range(a, b + 1):
        if i == b and lines[i].count(';') > 1:
            k = lines[i].index(';')
            lines[i] = '/* port: conflicting declaration */ ' + lines[i][k + 1:]
        else:
            lines[i] = '// port: conflicting declaration // ' + lines[i]
    open(full + '.tmp', 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(lines))
    replace(full + '.tmp', full)
    return True

loc_re = re.compile(r'^(.+?):(\d+):\d+: (error|note): (.*)$')

# the unit's own -D flags in the decomp's build (tools/gen_build.py passes them too)
DECOMP_DEFS = {}
if os.path.exists(P + '/manifest.json'):
    for _objs in json.load(open(P + '/manifest.json')).values():
        for _o in _objs:
            if _o['src']:
                _d = [x for x in re.findall(r'-D\s*(\w+(?:=\S+)?)', _o['cflags']) if not x.startswith(('BUILD_VERSION', 'VERSION_GC6E01', 'NDEBUG'))]
                if _d: DECOMP_DEFS.setdefault(_o['src'], ['-D' + x for x in _d])
UNIT_FLAGS = {k: set(v) for k, v in json.load(open(P + '/build/unit_flags.json')).items()} if os.path.exists(P + '/build/unit_flags.json') and '--fresh' not in sys.argv else {}

def nparams(path, ln):
    lines = open(path, encoding='utf-8', errors='surrogateescape').read().split('\n')
    if ln >= len(lines): return -1
    seg = ' '.join(lines[ln:ln + 4])
    m = re.search(r'\(([^()]*(?:\([^()]*\)[^()]*)*)\)', seg)
    if not m: return -1
    a = m.group(1).strip()
    return 0 if a in ('', 'void') else a.count(',') + 1

def guard_header_decl(path, ln, name, src):
    """Wrap a header declaration in #ifndef COLO_NODECL_name and set that macro for this unit."""
    lines = open(path, encoding='utf-8', errors='surrogateescape').read().split('\n')
    sp = decl_span(lines, ln)
    if not sp: return False
    a, b = sp
    if not (a > 0 and lines[a - 1].startswith('#ifndef COLO_NODECL_')):
        lines[a:b + 1] = ['#ifndef COLO_NODECL_' + name] + lines[a:b + 1] + ['#endif']
        open(path + '.tmp', 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(lines))
        replace(path + '.tmp', path)
    UNIT_FLAGS.setdefault(src, set()).add('-DCOLO_NODECL_' + name)
    return True

ALIAS_N = [0]

def depth_at(lines, ln):
    d = 0
    for l in lines[:ln]:
        l = re.sub(r'//.*', '', re.sub(r'"(?:\\.|[^"\\])*"', '""', l))
        d += l.count('{') - l.count('}')
    return d

def alias_block_decl(path, ln, name):
    """Give a block-scope declaration of `name` its own identifier bound to the same symbol."""
    lines = open(path, encoding='utf-8', errors='surrogateescape').read().split('\n')
    if ln >= len(lines) or depth_at(lines, ln) <= 0: return False
    k = ln
    while k > 0 and not re.match(r'\s*(?:[A-Za-z_][\w\s\*]*\([^;]*\)\s*\{?\s*$)', lines[k]) and not lines[k].startswith('}'):
        if re.match(r'\s*#\s*(if|ifdef|ifndef|else|elif|endif)\b', lines[k]): return False
        k -= 1
    sp = decl_span(lines, ln)
    if not sp: return False
    a, b = sp
    decl = '\n'.join(lines[a:b + 1])
    if re.search(r'\(\s*[^)]*\b(0x[0-9A-Fa-f]+|\d+)\b', decl.split(name, 1)[-1]) and not re.match(r'\s*extern\b', decl): return False
    if decl.count(';') != 1 or re.search(r'__c\d+\b', decl) or not re.search(r'\b' + re.escape(name) + r'\b', decl): return False
    ALIAS_N[0] += 1
    alias = '%s__c%d' % (name, ALIAS_N[0])
    decl2 = re.sub(r'\b' + re.escape(name) + r'\b', alias, decl, count=1)
    if not re.match(r'\s*extern\b', decl2):
        decl2 = re.sub(r'^(\s*)', r'\1extern ', decl2, count=1)
    new = decl2.split('\n')
    lines[a:b + 1] = new + [''] * (b + 1 - a - len(new))
    # rename uses until the enclosing block closes
    d = 0
    for i in range(b + 1, len(lines)):
        l = lines[i]
        code = re.sub(r'//.*', '', re.sub(r'"(?:\\.|[^"\\])*"', '""', l))
        if re.match(r'\s*#\s*(if|ifdef|ifndef|else|elif|endif)\b', l): break
        lines[i] = re.sub(r'(?<![.>\w])' + re.escape(name) + r'\b', alias, l)
        d += code.count('{') - code.count('}')
        if d < 0: break
    open(path + '.tmp', 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(lines))
    replace(path + '.tmp', path)
    return True

def returns_void(path, ln):
    lines = open(path, encoding='utf-8', errors='surrogateescape').read().split('\n')
    return ln < len(lines) and re.search(r'\bvoid\s+\**\s*\w+\s*\(', lines[ln]) is not None and not re.search(r'void\s*\*', lines[ln])

def apply_fix(src, msgs, errs):
    """One fix for a unit's errors; False when none of them has one."""
    for i, (f, ln, kind, text) in errs:
        if text.startswith('conflicting types for') or text.startswith('redeclaration of') and 'different type' in text:
            note = msgs[i + 1] if i + 1 < len(msgs) and msgs[i + 1][2] == 'note' else None
            name = re.search(r"'([^']*)'", text).group(1)
            f0, ln0 = os.path.normpath(os.path.join(M, f)), int(ln) - 1
            cands = [(f0, ln0)]
            if note: cands.append((os.path.normpath(os.path.join(M, note[0])), int(note[1]) - 1))
            # a block-scope declaration keeps its own type under an alias
            if any(alias_block_decl(path, l0, name) for path, l0 in cands): return True
            # otherwise drop the one with fewer parameters (or the void one; the later one on a tie); definitions are never dropped
            if len(cands) == 2:
                k0, k1 = (nparams(*cands[0]), not returns_void(*cands[0])), (nparams(*cands[1]), not returns_void(*cands[1]))
                if k1 < k0: cands.reverse()
            for path, l0 in cands:
                if '/include/' in path:
                    if guard_header_decl(path, l0, name, src): return True
                elif comment_out(path, l0): return True
    for i, (f, ln, kind, text) in errs:
        path = os.path.normpath(os.path.join(M, f)); l0 = int(ln) - 1
        note = msgs[i + 1] if i + 1 < len(msgs) and msgs[i + 1][2] == 'note' else None
        if text.startswith('static declaration of') and 'follows non-static' in text:
            lines = open(path, encoding='utf-8', errors='surrogateescape').read().split('\n')
            new = re.sub(r'\bstatic\s+', '', lines[l0], count=1)
            if new != lines[l0]:
                lines[l0] = new
                open(path + '.tmp', 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(lines)); replace(path + '.tmp', path)
                return True
        if (text.startswith('too many arguments to function call') or text.startswith('too few arguments to function call')) and note and 'declared here' in note[3]:
            name = re.search(r"'([^']*)'", note[3]).group(1)
            npath = os.path.normpath(os.path.join(M, note[0])); nl0 = int(note[1]) - 1
            lines = open(npath, encoding='utf-8', errors='surrogateescape').read().split('\n')
            sp = decl_span(lines, nl0)
            if sp:
                a, b = sp
                seg = '\n'.join(lines[a:b + 1])
                seg2 = re.sub(r'\b' + re.escape(name) + r'\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)', name + '()', seg, count=1)
                if seg2 != seg:
                    new = seg2.split('\n'); lines[a:b + 1] = new + [''] * (b + 1 - a - len(new))
                    open(npath + '.tmp', 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(lines)); replace(npath + '.tmp', npath)
                    return True
    return False

# units.json also lists generated sources, which the mirror does not have (gen_build.py skips them too)
res, pending, fixes = {}, sorted(u for u in units if os.path.isfile(os.path.join(M, u))), {}
with ThreadPoolExecutor(os.cpu_count() or 4) as pool:
    while pending:
        compiled = list(pool.map(compile_unit, pending))
        TOUCHED.clear()
        pending = []
        for src, code, err in compiled:
            msgs = [loc_re.match(l) for l in err.splitlines()]
            msgs = [m.groups() for m in msgs if m]
            errs = [(i, m) for i, m in enumerate(msgs) if m[2] == 'error']
            if not errs:
                # no errors to read from a compiler that failed: it never looked at the unit
                if code: raise SystemExit('fixconf.py: %s: %s\n%s' % (src, cflags.compiler_problem(code), err[-1000:]))
                res[src] = []
            elif any(os.path.normpath(os.path.join(M, m[0])) in TOUCHED for m in msgs):
                pending.append(src)
            elif fixes.get(src, 0) >= 400:
                res[src] = ['gave up']
            elif apply_fix(src, msgs, errs):
                fixes[src] = fixes.get(src, 0) + 1
                pending.append(src)
            else:
                res[src] = [m[3] + ' @ %s:%s' % (m[0], m[1]) for _, m in errs][:20]
bad = {k: v for k, v in sorted(res.items()) if v}
json.dump({k: sorted(v) for k, v in UNIT_FLAGS.items()}, open(P + '/build/unit_flags.json', 'w'), indent=1)
json.dump(bad, open(P + '/build/fixconf.json', 'w'), indent=1)
print('units', len(units), 'still failing', len(bad))
from collections import Counter
c = Counter(re.sub(r"'[^']*'", "'X'", e.split(' @ ')[0]) for v in bad.values() for e in v)
for k, n in c.most_common(25): print(n, k)
