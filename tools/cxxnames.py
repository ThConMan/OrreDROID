#!/usr/bin/env python3
"""C++ names: the console's (CodeWarrior's mangling, as the decomp's symbols.txt has them) and clang's (Itanium) side
by side, so that a C++ function or variable the port compiles finds its retail address.

Both are turned into one text, the way c++filt prints a name: `menuOrre::GetTemochiPokemonPtr(unsigned short)`,
`(anonymous namespace)::CMenuReliveHall::drawStatusPanel()`. CodeWarrior's are demangled here; clang's by c++filt.
Neither mangling holds a function's return type, and a constructor's or destructor's variants (Itanium's C1/C2,
D0/D1/D2) all print the same, which is what is wanted: each is the retail one.

  cxxnames.py demangle NAME...   CodeWarrior names, demangled (a test)
"""
import os, re, shutil, subprocess, sys

BASIC = {'v': 'void', 'b': 'bool', 'c': 'char', 's': 'short', 'i': 'int', 'l': 'long', 'x': 'long long',
         'f': 'float', 'd': 'double', 'r': 'long double', 'w': 'wchar_t', 'e': '...'}
OPS = {'ct': None, 'dt': None, 'as': 'operator=', 'nw': 'operator new', 'dl': 'operator delete', 'nwa': 'operator new[]',
       'dla': 'operator delete[]', 'eq': 'operator==', 'ne': 'operator!=', 'pl': 'operator+', 'mi': 'operator-',
       'ml': 'operator*', 'dv': 'operator/', 'md': 'operator%', 'apl': 'operator+=', 'ami': 'operator-=', 'amu': 'operator*=',
       'adv': 'operator/=', 'amd': 'operator%=', 'vc': 'operator[]', 'cl': 'operator()', 'rf': 'operator->', 'lt': 'operator<',
       'gt': 'operator>', 'le': 'operator<=', 'ge': 'operator>=', 'ls': 'operator<<', 'rs': 'operator>>', 'als': 'operator<<=',
       'ars': 'operator>>=', 'aor': 'operator|=', 'aad': 'operator&=', 'aer': 'operator^=', 'pp': 'operator++', 'mm': 'operator--',
       'nt': 'operator!', 'co': 'operator~', 'er': 'operator^', 'or': 'operator|', 'ad': 'operator&', 'aa': 'operator&&', 'oo': 'operator||',
       'cm': 'operator,', 'rm': 'operator->*'}


class Bad(Exception): pass


class P:
    def __init__(self, s): self.s, self.i = s, 0
    def peek(self, n=1): return self.s[self.i:self.i + n]
    def take(self, n=1):
        if self.i + n > len(self.s): raise Bad()
        r = self.s[self.i:self.i + n]; self.i += n; return r
    def num(self):
        m = re.match(r'\d+', self.s[self.i:])
        if not m: raise Bad()
        self.i += len(m.group(0)); return int(m.group(0))
    def done(self): return self.i >= len(self.s)


def template_name(raw):
    """`PocketVec<s>` -> `PocketVec<short>`, `CameraAnimation<5GSvec>` -> `CameraAnimation<GSvec>`"""
    m = re.match(r'^([^<]*)<(.*)>$', raw)
    if not m: return raw
    args, p = [], P(m.group(2))
    while not p.done():
        if re.match(r'-?\d', p.s[p.i:]) and not re.match(r'\d+[A-Za-z_@]', p.s[p.i:]):   # a value argument
            v = re.match(r'-?\d+', p.s[p.i:]).group(0); p.i += len(v); args.append(v)
        else:
            args.append(typ(p))
        if p.peek() == ',': p.take()
    a = ', '.join(args)
    return '%s<%s>' % (m.group(1), a + (' ' if a.endswith('>') else ''))


def name_part(raw):
    if raw.startswith('@unnamed@') and raw.endswith('@'): return '(anonymous namespace)'
    if '$' in raw or raw.startswith('@'): raise Bad()   # a class local to a function: not matched
    return template_name(raw)


def qual(p):
    """a class or namespace name: <len>Name or Q<n><len>A<len>B..."""
    if p.peek() == 'Q':
        p.take(); n = int(p.take())
        return '::'.join(name_part(p.take(p.num())) for _ in range(n))
    return name_part(p.take(p.num()))


def typ(p):
    """one type, as c++filt prints it"""
    quals = []
    while p.peek() in ('C', 'V'):
        quals.append({'C': 'const', 'V': 'volatile'}[p.take()])
    c = p.peek()
    if c == 'P' or c == 'R':
        p.take()
        inner = p.peek()
        if inner == 'F':
            fn = func_type(p)
            base = fn % ('(*)' if c == 'P' else '(&)')
        else:
            base = typ(p) + ('*' if c == 'P' else '&')
    elif c == 'U':
        p.take(); base = 'unsigned ' + {'c': 'char', 's': 'short', 'i': 'int', 'l': 'long', 'x': 'long long'}[p.take()]
    elif c == 'S':
        p.take(); k = p.take(); base = 'signed char' if k == 'c' else BASIC[k]
    elif c in BASIC:
        p.take(); base = BASIC[c]
    elif c == 'F':
        base = func_type(p) % ''
    elif c == 'A':
        p.take(); n = p.num()
        if p.take() != '_': raise Bad()
        base = '%s [%d]' % (typ(p), n)
    elif c == 'M':
        raise Bad()
    elif c.isdigit() or c == 'Q':
        base = qual(p)
    else:
        raise Bad()
    for q in quals: base = base + ' ' + q
    return base


def func_type(p):
    """F<params>_<ret>: 'ret %s(params)', with %s where (*) goes"""
    if p.take() != 'F': raise Bad()
    params = []
    while p.peek() and p.peek() != '_':
        params.append(typ(p))
    p.take()
    ret = typ(p)
    return ret + ' ' + '%s' + '(' + params_text(params) + ')'


def params_text(params):
    if params == ['void']: return ''
    return ', '.join(params)


def cw_demangle(sym):
    """c++filt's text for a CodeWarrior-mangled name, or None for a C name or one this doesn't read"""
    if sym.startswith(('lbl_', 'fn_')) or '__' not in sym.lstrip('_'): return None
    start = len(sym) - len(sym.lstrip('_'))
    pos = sym.find('__', start + 1 if start else 1)
    while pos != -1:
        base, rest = sym[:pos], sym[pos + 2:]
        r = _try(base, rest)
        if r: return r
        pos = sym.find('__', pos + 1)
    return None


def _try(base, rest):
    if not base or not rest: return None
    if not (rest[0] in 'FQC' or rest[0].isdigit()): return None
    if base.startswith('__') and base[2:] in OPS: special = base[2:]
    elif base.startswith('__op'): special = 'op'
    else: special = None
    try:
        p = P(rest); cls = None
        if p.peek().isdigit() or p.peek() == 'Q': cls = qual(p)
        const = False
        if p.peek() == 'C' and p.peek(2) == 'CF': p.take(); const = True
        elif p.peek(2) == 'CF': p.take(); const = True
        if p.done():
            if special or cls is None: return None
            return cls + '::' + base   # a static member or a variable in a namespace
        if p.take() != 'F': return None
        params = []
        while not p.done():
            if p.peek() == '_': return None   # a return type: only templates have one
            params.append(typ(p))
        if special == 'op':
            name = 'operator ' + typ(P(base[4:]))
        elif special in ('ct', 'dt'):
            if cls is None: return None
            last = re.sub(r'<.*$', '', cls.split('::')[-1])
            name = last if special == 'ct' else '~' + last
            if special == 'dt': params = []   # CodeWarrior's destructor takes the delete flag; c++filt prints none
        elif special:
            name = OPS[special]
        else:
            name = base
        text = (cls + '::' if cls else '') + name + '(' + params_text(params) + ')'
        return text + (' const' if const else '')
    except (Bad, KeyError, ValueError, IndexError):
        return None


_FILT = None


def _filt_cmd():
    for c in (os.environ.get('COLO_CXXFILT'), 'llvm-cxxfilt', 'c++filt'):
        if c and shutil.which(c): return c
    raise SystemExit('cxxnames: no c++filt (set COLO_CXXFILT, or install binutils or LLVM)')


def itanium_demangle(names):
    """{Itanium name: c++filt's text} for those that are Itanium names"""
    names = sorted(n for n in set(names) if n.startswith('_Z'))
    if not names: return {}
    # -n: macOS's c++filt (LLVM's) takes a name to have Mach-O's extra leading underscore unless told otherwise, and
    # strips it: `_ZL17...` becomes `ZL17...`, which is no Itanium name, so it printed every name as it came. Then no
    # C++ name found its retail address on a Mac, silently (only the file-local functions' names, which then kept
    # their own, showed it, in check_calls.py). GNU's c++filt and LLVM's elsewhere strip nothing by default.
    # A known name is checked first, so that a c++filt that demangles nothing stops the build here.
    probe = '_ZN4colo5probeEPKcl'
    # Windows can fail to start it now and then (0xC0000142: a DLL failed to start in it, often one that another
    # program loads into every program). It then exits with that status and prints nothing, so a failed run is tried
    # again before the build stops, and the message says how it ended.
    filt = _filt_cmd()
    for tries in (1, 2, 3):
        r = subprocess.run([filt, '-n'], input='\n'.join([probe] + names) + '\n', capture_output=True, text=True, errors='backslashreplace')
        if not r.returncode: break
    out = r.stdout.split('\n')
    if r.returncode or out[0] != 'colo::probe(char const*, long)':
        if r.returncode < 0: how = 'was stopped by signal %d' % -r.returncode
        else:
            how = 'exited with code %d' % r.returncode
            if r.returncode > 0xFFFF:   # a Windows status
                how += ' (0x%08X%s)' % (r.returncode, ': Windows could not start it' if r.returncode == 0xC0000142 else '')
        if r.returncode: how += ' on %d tries' % tries
        errs = ' '.join(r.stderr.split())
        raise SystemExit('cxxnames: %s -n %s and did not demangle %s (it printed %r)%s. Set COLO_CXXFILT to a c++filt that does'
                         % (filt, how, probe, out[0], ', and said: ' + errs[-300:] if errs else ''))
    out = out[1:]
    res = {}
    for n, d in zip(names, out):
        if d and d != n and not d.startswith(('vtable for', 'typeinfo', 'VTT for', 'construction vtable', 'guard variable', 'non-virtual thunk', 'virtual thunk')):
            # a function's local static: Itanium names it for its function, CodeWarrior differently (not matched)
            if ')::' in d: continue
            res[n] = re.sub(r'\[abi:\w+\]', '', d)
    return res


def table(names_to_addr):
    """{c++filt text: address} for the CodeWarrior C++ names of {name: address}; a text two names share is left out"""
    t, dup = {}, set()
    for n, a in names_to_addr.items():
        d = cw_demangle(n)
        if not d: continue
        if d in t and t[d] != a: dup.add(d)
        t[d] = a
    for d in dup: del t[d]
    return t


def unit_table(locals_):
    """what table() gives for a unit's file-local names"""
    return table(locals_)


def resolve(text, sy, srcpath):
    """the retail address of the C++ name c++filt prints as text, in the unit srcpath, or None. sy is
    tools/symbols.py's table made with --cxx."""
    a = sy['cxx'].get(text)
    if a is not None: return a
    locs = sy['locals'].get(srcpath, {})
    a = sy['cxx_locals'].get(srcpath, {}).get(text)
    if a is not None: return a
    if '(' not in text:
        if text in locs: return locs[text]                     # a file-local variable
        last = text.rsplit('::', 1)[-1]
        if '::' in text:                                       # a function's local static: name$N, if one only
            hits = [v for k, v in locs.items() if re.match(re.escape(last) + r'\$\d+$', k)]
            if len(hits) == 1: return hits[0]
        return None
    base = text[:text.index('(')]
    if '::' not in base and base in locs: return locs[base]   # a static function the decomp named without its types
    return None


def is_function(text): return text.endswith(')') or text.endswith(') const')


if __name__ == '__main__':
    if sys.argv[1] == 'demangle':
        for n in sys.argv[2:]: print(n, '->', cw_demangle(n))
