#!/usr/bin/env python3
"""Rewrite clang's x32 LLVM IR for one game unit so it runs natively against GameCube memory.

The game's memory keeps the console's layout and byte order: the DOL's sections sit
at their retail addresses and every multi-byte value in memory is big-endian.
This pass:

* byte-swaps every load and store of a 16/24/32/40/48/56/64-bit integer, float,
  double or pointer (the va_list bookkeeping clang emits for va_arg is left alone);
* turns the unit's data definitions that exist in the retail DOL into external
  references (the link maps each to its retail address, tools/link_syms.py), giving
  file-local ones a unit-unique name;
* re-emits the remaining definitions (string literals, compiler-made constants,
  statics with no retail counterpart) big-endian, with pointer slots fixed up at
  startup (section colo_fixups);
* replaces each use of a function's address as a value with its retail address,
  so function pointers compare equal to the ones in retail data, and routes every
  indirect call through colo_fn (host/runtime.c), which maps retail code
  addresses to host functions;
* turns volatile stores to the write-gather pipe (0xCC008000) into colo_wgpipe_*
  calls and other constant hardware-register accesses into colo_mmio_* calls.

Usage: befix.py IN.ll OUT.ll --unit ID --syms syms.json [--report FILE]
"""
import argparse, json, os, re, struct, sys

ap = argparse.ArgumentParser()
ap.add_argument('inp'); ap.add_argument('out')
ap.add_argument('--unit', required=True)
ap.add_argument('--syms', required=True, help='JSON from tools/symbols.py')
ap.add_argument('--srcpath', default='', help="the unit's path below src/, to find its file-local statics")
ap.add_argument('--report')
ap.add_argument('--win64', action='store_true', help='a Windows host: the Microsoft x64 calling convention (see the end)')
ap.add_argument('--arm64', action='store_true', help='a native Apple silicon host: game addresses in a window above 4 GiB (see the end)')
args = ap.parse_args()

SY = json.load(open(args.syms))
GLOBAL_DATA = SY['data']          # name -> address (global/weak data symbols)
FUNCS = SY['funcs']               # name -> address
LOCALS = SY['locals'].get(args.srcpath, {})   # name -> address, statics of this unit
UNIT = re.sub(r'[^A-Za-z0-9_]', '_', args.unit)

src = open(args.inp).read().split('\n')

ID = r'(?:@|%)(?:[-a-zA-Z$._][-a-zA-Z$._0-9]*|"[^"]*"|[0-9]+)'
NAMED = r'(?:[-a-zA-Z$._][-a-zA-Z$._0-9]*|"[^"]*"|[0-9]+)'

# ---------------------------------------------------------------- types
def split_top(s, sep=','):
    out, depth, cur, q = [], 0, [], False
    for ch in s:
        if q:
            cur.append(ch)
            if ch == '"': q = False
            continue
        if ch == '"': q = True; cur.append(ch); continue
        if ch in '([{<': depth += 1
        elif ch in ')]}>': depth -= 1
        if ch == sep and depth == 0:
            out.append(''.join(cur).strip()); cur = []
        else:
            cur.append(ch)
    if ''.join(cur).strip(): out.append(''.join(cur).strip())
    return out

TYPEDEFS = {}
for l in src:
    m = re.match(r'^(%' + NAMED + r') = type (.*)$', l)
    if m: TYPEDEFS[m.group(1)] = m.group(2).strip()

def parse_type(s):
    """Parse a type at the start of s; return (type, rest). Types are tuples."""
    s = s.lstrip()
    m = re.match(r'(i\d+|float|double|half|ptr|void|x86_fp80|fp128|label|metadata)\b', s)
    if m:
        t = m.group(1)
        return (('int', int(t[1:])) if t[0] == 'i' and t[1:].isdigit() else (t,)), s[m.end():]
    if s.startswith('%'):
        m = re.match(r'%' + NAMED, s)
        return ('named', m.group(0)), s[m.end():]
    if s.startswith('['):
        m = re.match(r'\[\s*(\d+)\s+x\s+', s)
        el, rest = parse_type(s[m.end():])
        rest = rest.lstrip(); assert rest[0] == ']', s
        return ('array', int(m.group(1)), el), rest[1:]
    if s.startswith('<{') or s.startswith('{'):
        packed = s.startswith('<{')
        body_start = 2 if packed else 1
        depth, i = 0, 0
        for i, ch in enumerate(s):
            if ch in '{[(<': depth += 1
            elif ch in '}])>': depth -= 1
            if depth == 0: break
        inner = s[body_start:i - (1 if packed else 0)].strip()
        fields = [parse_type(f)[0] for f in split_top(inner)] if inner else []
        return ('struct', packed, fields), s[i + 1:]
    if s.startswith('<'):
        m = re.match(r'<\s*(\d+)\s+x\s+', s)
        el, rest = parse_type(s[m.end():])
        rest = rest.lstrip(); assert rest[0] == '>', s
        return ('vector', int(m.group(1)), el), rest[1:]
    raise ValueError('type: ' + s[:60])

def resolve(t):
    while t[0] == 'named':
        t = parse_type(TYPEDEFS[t[1]])[0]
    return t

def size_align(t):
    t = resolve(t)
    k = t[0]
    if k == 'int':
        n = (t[1] + 7) // 8
        a = 1 if n <= 1 else 2 if n <= 2 else 4 if n <= 4 else 8
        return n if n in (1, 2, 4, 8) else (n + a - 1) // a * a, a
    if k == 'float': return 4, 4
    if k == 'double': return 8, 8
    if k == 'ptr': return 4, 4
    if k == 'array':
        s, a = size_align(t[2]); return s * t[1], a
    if k == 'vector':
        s, a = size_align(t[2]); n = s * t[1]; return n, n
    if k == 'struct':
        off, al = 0, 1
        for f in t[2]:
            s, a = size_align(f)
            if not t[1]: off = (off + a - 1) // a * a; al = max(al, a)
            off += s
        if not t[1]: off = (off + al - 1) // al * al
        return off, (1 if t[1] else al)
    raise ValueError('size of ' + repr(t))

def type_str(t):
    k = t[0]
    if k == 'int': return 'i%d' % t[1]
    if k == 'named': return t[1]
    if k in ('float', 'double', 'ptr', 'void'): return k
    if k == 'array': return '[%d x %s]' % (t[1], type_str(t[2]))
    if k == 'vector': return '<%d x %s>' % (t[1], type_str(t[2]))
    if k == 'struct':
        inner = ', '.join(type_str(f) for f in t[2])
        return ('<{ %s }>' if t[1] else '{ %s }') % inner
    raise ValueError(t)

# ---------------------------------------------------------------- C++ names (XD)
# clang names a C++ function or variable the Itanium way, symbols.txt the CodeWarrior way: tools/cxxnames.py finds
# which retail name each is, and from here on the Itanium name has that name's address. (Only with symbols.py --cxx.)
CXX_FUNCS = {}    # Itanium name -> address, of a function that is not file-local (for the link's function table)
if 'cxx' in SY:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import cxxnames
    zn = {m.strip('"') for m in re.findall(r'@("_Z[^"]+"|_Z[-a-zA-Z$._0-9]+)', '\n'.join(src))}
    for n, text in cxxnames.itanium_demangle(zn).items():
        a = cxxnames.resolve(text, SY, args.srcpath)
        if a is None: continue
        if n.startswith('_ZL') or n.startswith('_ZZL') or '_GLOBAL__N_' in n: LOCALS[n] = a
        elif cxxnames.is_function(text): FUNCS[n] = a; CXX_FUNCS[n] = a
        else: GLOBAL_DATA[n] = a

# ---------------------------------------------------------------- symbols in this module
func_names = set()
for l in src:
    m = re.match(r'^(?:define|declare)\b[^@]*@(' + NAMED + r')\(', l)
    if m: func_names.add(m.group(1))
# A function the decomp declares as data (XD's menuPocketTool.cpp: extern u8 winMsgDraw[]) is still a function: its
# address as a value is its retail one too. Left to the link, it was the host function's, and menuPtGetSpriteWorkByHook
# Function compared it with the retail winMsgDraw in a sprite from the menu data: no match, a NULL sprite, and opening
# Pokemon Storage crashed (CInfoWindow::initTutorialTalk wrote through it).
for l in src:
    m = re.match(r'^@(' + NAMED + r') = (?:[a-z_]+ )*external (?:[a-z_]+ )*global ', l)
    if m and m.group(1).strip('"') in FUNCS and m.group(1).strip('"') not in GLOBAL_DATA: func_names.add(m.group(1))

renames = dict(SY.get('renames', {}))      # old global name -> new name
extern_globals = {}   # name -> address (for the report / link symbols)
report = {'unit': args.unit, 'extern': {}, 'leftover': [], 'funcaddr': {}, 'mmio': 0, 'notes': []}

def fn_addr(n):
    n = n.strip('"')
    if n in LOCALS: return LOCALS[n]
    return FUNCS.get(n)

def s32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v & 0x80000000 else v

def addr_const(a):
    return 'inttoptr (i32 %d to ptr)' % s32(a)

# ---------------------------------------------------------------- constants -> bytes
class Bytes:
    def __init__(self):
        self.parts = []   # list of bytes | ('ptr', text)
        self.n = 0
    def raw(self, b):
        self.parts.append(bytes(b)); self.n += len(b)
    def ptr(self, text):
        self.parts.append(('ptr', text)); self.n += 4

def int_value(tok):
    tok = tok.strip()
    if tok in ('true',): return 1
    if tok in ('false', 'null', 'zeroinitializer', 'undef', 'poison'): return 0
    if tok.startswith('u0x') or tok.startswith('s0x'): return int(tok[3:], 16)
    return int(tok, 0)

def float_bits(tok, double):
    tok = tok.strip()
    if tok in ('zeroinitializer', 'undef', 'poison'): return 0
    if tok.startswith('0xK') or tok.startswith('0xL') or tok.startswith('0xM'):
        raise ValueError('long double constant')
    if tok.startswith('0x'):
        v = int(tok, 16)   # LLVM writes float constants as a double's bits
        d = struct.unpack('<d', struct.pack('<Q', v))[0]
    else:
        d = float(tok)
    return struct.unpack('>Q', struct.pack('>d', d))[0] if double else struct.unpack('>I', struct.pack('>f', d))[0]

def ptr_target(text):
    """A pointer constant: return ('addr', n) when it is a known retail address, else ('sym', text)."""
    t = text.strip()
    if t in ('null', 'zeroinitializer', 'undef', 'poison'): return ('addr', 0)
    m = re.match(r'^inttoptr \((?:i32|i64) (-?\d+) to ptr\)$', t)
    if m: return ('addr', int(m.group(1)) & 0xFFFFFFFF)
    m = re.match(r'^@(' + NAMED + r')$', t)
    if m:
        n = m.group(1)
        if n in func_names and fn_addr(n) is not None: return ('addr', fn_addr(n))
    return ('sym', t)

def emit_const(t, val, out):
    """Append the big-endian bytes of constant `val` of type t."""
    t = resolve(t)
    val = val.strip()
    size, _ = size_align(t)
    if val in ('zeroinitializer', 'undef', 'poison') or (val == 'null' and t[0] == 'ptr'):
        out.raw(b'\0' * size); return
    k = t[0]
    if k == 'int':
        n = size
        v = int_value(val) & ((1 << (8 * n)) - 1)
        out.raw(v.to_bytes(n, 'big')); return
    if k == 'float': out.raw(float_bits(val, False).to_bytes(4, 'big')); return
    if k == 'double': out.raw(float_bits(val, True).to_bytes(8, 'big')); return
    if k == 'ptr':
        kind, x = ptr_target(val)
        if kind == 'addr': out.raw((x & 0xFFFFFFFF).to_bytes(4, 'big'))
        else: out.ptr(x)
        return
    if k == 'array' or k == 'vector':
        el = t[2]
        if val.startswith('c"'):
            out.raw(cstring(val)); return
        body = val[1:-1].strip()
        items = split_top(body)
        for it in items:
            et, rest = parse_type(it)
            emit_const(el, rest, out)
        return
    if k == 'struct':
        packed = t[1]
        body = val.strip()
        body = body[2:-2] if body.startswith('<{') else body[1:-1]
        items = split_top(body.strip())
        off, al = 0, 1
        start = out.n
        for f, it in zip(t[2], items):
            s, a = size_align(f)
            if not packed:
                pad = (-(out.n - start)) % a
                if pad: out.raw(b'\0' * pad)
            ft, rest = parse_type(it)
            emit_const(f, rest, out)
        total, _ = size_align(t)
        pad = total - (out.n - start)
        if pad: out.raw(b'\0' * pad)
        return
    raise ValueError('constant of type %r: %s' % (t, val[:80]))

def cstring(val):
    s = val[2:-1]
    b = bytearray(); i = 0
    while i < len(s):
        if s[i] == '\\':
            b.append(int(s[i + 1:i + 3], 16)); i += 3
        else:
            b += s[i].encode('latin-1', errors='replace'); i += 1
    return bytes(b)

def bytes_lit(b):
    return 'c"' + ''.join(chr(c) if 32 <= c < 127 and c not in (34, 92) else '\\%02X' % c for c in b) + '"'

# ---------------------------------------------------------------- globals
out_lines = []
fixups = []        # (global name, offset)
gl_re = re.compile(r'^@(' + NAMED + r') = ((?:[a-z_]+ )*?)(global|constant) (.*)$')

def global_kind(linkage_words):
    return linkage_words.split()

def find_retail(name, linkage):
    internal = 'internal' in linkage or 'private' in linkage
    if not internal and name in GLOBAL_DATA: return GLOBAL_DATA[name]
    if name in LOCALS: return LOCALS[name]
    m = re.match(r'^lbl_(8[0-9A-F]{7})$', name)
    if m: return int(m.group(1), 16)
    if internal and name in GLOBAL_DATA: return GLOBAL_DATA[name]
    return None

def fix_global(line):
    m = gl_re.match(line)
    if not m: return line
    name, linkage, kind, rest = m.groups()
    if name.startswith('llvm.'): return line
    words = linkage.split()
    if 'external' in words or 'extern_weak' in words:
        return line
    # rest = TYPE INIT[, section ..][, align N] ...
    t, after = parse_type(rest)
    after = after.strip()
    # split initializer from trailing attributes
    parts = split_top(after)
    init = parts[0] if parts else 'zeroinitializer'
    attrs = parts[1:]
    align = next((a for a in attrs if a.startswith('align ')), 'align 4')
    addr = find_retail(name.strip('"'), words)
    if addr is not None:
        newname = name
        if 'internal' in words or 'private' in words:
            newname = 'colo.%s.%s' % (UNIT, name.strip('"'))
            renames[name] = newname
        extern_globals[newname] = addr
        report['extern'][newname] = addr
        return '@%s = external global %s, %s' % (q(newname), type_str(t), align)
    # leftover: re-emit big-endian
    out = Bytes()
    try:
        emit_const(t, init, out)
    except Exception as e:
        report['notes'].append('cannot convert %s: %s' % (name, e))
        return line
    report['leftover'].append(name)
    fields, ftypes = [], []
    for p in out.parts:
        if isinstance(p, bytes):
            if fields and isinstance(fields[-1], bytearray): fields[-1] += p
            else: fields.append(bytearray(p))
        else:
            fields.append(p)
    vals, off = [], 0
    for f in fields:
        if isinstance(f, bytearray):
            ftypes.append('[%d x i8]' % len(f)); vals.append('[%d x i8] %s' % (len(f), bytes_lit(f))); off += len(f)
        elif args.arm64:   # a word; a pointer is 8 bytes there, so the table holds the address (see the end)
            ftypes.append('i32'); vals.append('i32 0'); fixups.append((name, off, f[1])); off += 4
        else:
            ftypes.append('ptr'); vals.append('ptr ' + f[1]); fixups.append((name, off, None)); off += 4
    if not vals:
        ftypes, vals = ['[0 x i8]'], ['[0 x i8] zeroinitializer']
    keep = [w for w in words if w not in ('constant',)]
    newtype = '<{ %s }>' % ', '.join(ftypes)
    tail = ''.join(', ' + a for a in attrs)
    # constants with pointer fixups have to be writable at startup
    kw = 'global' if any(not isinstance(f, bytearray) for f in fields) else kind
    return '@%s = %s%s %s <{ %s }>%s' % (name, (' '.join(keep) + ' ') if keep else '', kw, newtype, ', '.join(vals), tail)

def q(n):
    return n if re.match(r'^[-a-zA-Z$._][-a-zA-Z$._0-9]*$', n) else '"%s"' % n

report['localfn'] = {}
report['cxxfn'] = CXX_FUNCS
# a C++ variable another unit defines, or only the DOL: the link gives it its retail address
for l in src:
    m = re.match(r'^@("_Z[^"]+"|_Z[-a-zA-Z$._0-9]+) = (?:[a-z_]+ )*external ', l)
    if m and m.group(1).strip('"') in GLOBAL_DATA: report['extern'][m.group(1).strip('"')] = GLOBAL_DATA[m.group(1).strip('"')]
for l in src:
    if l.startswith('@'):
        out_lines.append(fix_global(l))
    else:
        m = re.match(r'^define (?:internal|private) .*?@(' + NAMED + r')\(', l)
        if m:
            n = m.group(1).strip('"')
            a = LOCALS.get(n)
            if a is None: a = FUNCS.get(n)
            if a is not None:
                newname = 'colo.%s.%s' % (UNIT, n)
                renames[m.group(1)] = newname
                report['localfn'][newname] = a
                l = re.sub(r'^define (?:internal|private) ', 'define hidden ', l)
        if l.startswith('define ') and re.search(r'@main\(', l):
            renames['main'] = 'colo_game_main'
        out_lines.append(l)

# apply renames everywhere
if renames:
    pat = re.compile(r'@(' + '|'.join(re.escape(k) for k in sorted(renames, key=len, reverse=True)) + r')(?![-a-zA-Z$._0-9])')
    out_lines = [pat.sub(lambda m: '@' + q(renames[m.group(1)]), l) for l in out_lines]

# ---------------------------------------------------------------- function bodies
tmp = [0]
def T():
    tmp[0] += 1
    return '%%colo.%d' % tmp[0]

SWAP_INT = {16, 24, 32, 40, 48, 56, 64}

def bswap_val(ty, v, lines, ind):
    """Return a value of type ty equal to v with its bytes reversed."""
    t = resolve(parse_type(ty)[0])
    k = t[0]
    if k == 'int':
        n = t[1]
        if n == 8 or n == 1: return v
        if n in (16, 32, 64):
            r = T(); lines.append(f'{ind}{r} = call i{n} @llvm.bswap.i{n}(i{n} {v})'); used_bswap.add(n); return r
        if n in SWAP_INT:
            w = 32 if n < 32 else 64
            a, b, c, d = T(), T(), T(), T()
            lines.append(f'{ind}{a} = zext i{n} {v} to i{w}')
            lines.append(f'{ind}{b} = call i{w} @llvm.bswap.i{w}(i{w} {a})'); used_bswap.add(w)
            lines.append(f'{ind}{c} = lshr i{w} {b}, {w - n}')
            lines.append(f'{ind}{d} = trunc i{w} {c} to i{n}')
            return d
        raise ValueError('odd int width %d' % n)
    raise ValueError('bswap of ' + ty)

def int_of(ty):
    t = resolve(parse_type(ty)[0])
    if t[0] == 'float': return 'i32'
    if t[0] == 'double': return 'i64'
    if t[0] == 'ptr': return 'i32'
    return None

used_bswap = set()
used_vec_bswap = set()
need_decl = set()
WG = -872382464  # 0xCC008000

_load_head = re.compile(r'^(\s*)(%' + NAMED + r') = load (atomic )?(volatile )?(.*)$')
_store_head = re.compile(r'^(\s*)store (atomic )?(volatile )?(.*)$')

class _M:
    def __init__(self, g): self._g = g
    def group(self, i): return self._g[i - 1]
    def groups(self): return self._g

def _ops(rest):
    parts = split_top(rest)
    align = next((', ' + x for x in parts if x.startswith('align ')), '')
    return parts, align

class load_re:
    @staticmethod
    def match(l):
        m = _load_head.match(l)
        if not m: return None
        ind, res, atomic, vol, rest = m.groups()
        parts, align = _ops(rest)
        if len(parts) < 2 or not parts[1].startswith('ptr '): return None
        return _M((ind, res, atomic, vol, parts[0], parts[1][4:], align, ''))

class store_re:
    @staticmethod
    def match(l):
        m = _store_head.match(l)
        if not m: return None
        ind, atomic, vol, rest = m.groups()
        parts, align = _ops(rest)
        if len(parts) < 2 or not parts[1].startswith('ptr '): return None
        return _M((ind, atomic, vol, parts[0], parts[1][4:], align, ''))
call_ind_re = re.compile(r'^(\s*(?:%' + NAMED + r' = )?(?:tail |musttail |notail )?call )(.*?)(%' + NAMED + r')(\(.*)$')
gep_re = re.compile(r'^\s*(%' + NAMED + r') = getelementptr (?:inbounds |nuw |nusw |inrange\(\S+\) )*(.+?), ptr (%' + NAMED + r')')
phi_re = re.compile(r'^\s*(%' + NAMED + r') = phi ptr (.*)$')
sel_re = re.compile(r'^\s*(%' + NAMED + r') = select .*?, ptr (%' + NAMED + r'), ptr (%' + NAMED + r')')

def mmio_addr(p):
    m = re.match(r'^inttoptr \(i32 (-?\d+) to ptr\)$', p.strip())
    if m:
        a = int(m.group(1)) & 0xFFFFFFFF
        if 0xCC000000 <= a < 0xCD000000: return a
    m = re.match(r'^getelementptr (?:inbounds )?\(\S+, ptr inttoptr \(i32 (-?\d+) to ptr\), i32 (-?\d+)\)$', p.strip())
    if m:
        a = (int(m.group(1)) + int(m.group(2))) & 0xFFFFFFFF
        if 0xCC000000 <= a < 0xCD000000: return a
    return None

def split_value(s):
    """Split 'TYPE VALUE' (the store's value) into (type, value)."""
    t, rest = parse_type(s)
    return type_str(t), rest.strip()

def process_function(body):
    """body: list of lines between define ... { and }."""
    va_list, va_mem = set(), set()
    # taint pass (fixed point over the body, cheap: two sweeps)
    for _ in range(3):
        for l in body:
            m = gep_re.match(l)
            if m:
                res, ty, base = m.groups()
                if '%struct.__va_list_tag' in ty.split(',')[0] or base in va_list: va_list.add(res)
                elif base in va_mem: va_mem.add(res)
                continue
            m = load_re.match(l)
            if m and m.group(5).strip() == 'ptr' and m.group(6).strip() in va_list:
                va_mem.add(m.group(2)); continue
            m = phi_re.match(l)
            if m and any(v in va_mem for v in re.findall(r'\[\s*(%' + NAMED + r')', m.group(2))):
                va_mem.add(m.group(1)); continue
            m = sel_re.match(l)
            if m and (m.group(2) in va_mem or m.group(3) in va_mem): va_mem.add(m.group(1))
    exempt = va_list | va_mem
    out = []
    for l in body:
        m = load_re.match(l)
        if m:
            ind, res, atomic, vol, ty, ptr, align, md = m.groups()
            align = align or ''
            if ptr.strip() in exempt:
                out.append(l); continue
            a = mmio_addr(ptr) if vol else None
            if a is not None:
                report['mmio'] += 1
                it = int_of(ty) or ty
                r = T(); out.append(f'{ind}{r} = call {it} @colo_mmio_read{it[1:]}(i32 {s32(a)})'); need_decl.add(('read', it))
                conv(ind, res, ty, it, r, out); continue
            t = resolve(parse_type(ty)[0])
            if t[0] == 'int' and t[1] in (1, 8):
                out.append(l); continue
            if t[0] == 'int' or t[0] in ('float', 'double', 'ptr'):
                it = int_of(ty) or ty
                r = T()
                out.append(f'{ind}{r} = load {atomic or ""}{vol or ""}{it}, ptr {ptr}{align}{md}')
                s = bswap_val(it, r, out, ind)
                conv(ind, res, ty, it, s, out); continue
            if t[0] == 'vector':
                el = resolve(t[2]); n = t[1]
                if el[0] == 'int' and el[1] == 8: out.append(l); continue
                eit = {'float': 'i32', 'double': 'i64', 'ptr': 'i32'}.get(el[0]) or 'i%d' % el[1]
                vt = f'<{n} x {eit}>'
                r, s = T(), T()
                out.append(f'{ind}{r} = load {vol or ""}{vt}, ptr {ptr}{align}{md}')
                out.append(f'{ind}{s} = call {vt} @llvm.bswap.v{n}{eit}({vt} {r})'); used_vec_bswap.add((n, eit))
                if el[0] == 'ptr': out.append(f'{ind}{res} = inttoptr {vt} {s} to {ty}')
                else: out.append(f'{ind}{res} = bitcast {vt} {s} to {ty}')
                continue
            report['notes'].append('aggregate load left as is: ' + l.strip()[:120])
            out.append(l); continue
        m = store_re.match(l)
        if m:
            ind, atomic, vol, tv, ptr, align, md = m.groups()
            align = align or ''
            ty, val = split_value(tv)
            if ptr.strip() in exempt:
                out.append(l); continue
            a = mmio_addr(ptr) if vol else None
            if a is not None:
                report['mmio'] += 1
                it = int_of(ty) or ty
                v = to_int(ind, ty, it, val, out)
                if a == (WG & 0xFFFFFFFF):
                    out.append(f'{ind}call void @colo_wgpipe_{it}({it} {v})'); need_decl.add(('wg', it))
                else:
                    out.append(f'{ind}call void @colo_mmio_write{it[1:]}(i32 {s32(a)}, {it} {v})'); need_decl.add(('write', it))
                continue
            t = resolve(parse_type(ty)[0])
            if t[0] == 'int' and t[1] in (1, 8):
                out.append(l); continue
            if t[0] == 'int' or t[0] in ('float', 'double', 'ptr'):
                it = int_of(ty) or ty
                c = const_swap(ty, it, val)
                if c is not None:
                    out.append(f'{ind}store {atomic or ""}{vol or ""}{it} {c}, ptr {ptr}{align}{md}'); continue
                v = to_int(ind, ty, it, val, out)
                s = bswap_val(it, v, out, ind)
                out.append(f'{ind}store {atomic or ""}{vol or ""}{it} {s}, ptr {ptr}{align}{md}'); continue
            if t[0] == 'vector':
                el = resolve(t[2]); n = t[1]
                if el[0] == 'int' and el[1] == 8: out.append(l); continue
                eit = {'float': 'i32', 'double': 'i64', 'ptr': 'i32'}.get(el[0]) or 'i%d' % el[1]
                vt = f'<{n} x {eit}>'
                r, s = T(), T()
                if el[0] == 'ptr': out.append(f'{ind}{r} = ptrtoint {ty} {val} to {vt}')
                else: out.append(f'{ind}{r} = bitcast {ty} {val} to {vt}')
                out.append(f'{ind}{s} = call {vt} @llvm.bswap.v{n}{eit}({vt} {r})'); used_vec_bswap.add((n, eit))
                out.append(f'{ind}store {vol or ""}{vt} {s}, ptr {ptr}{align}{md}')
                continue
            report['notes'].append('aggregate store left as is: ' + l.strip()[:120])
            out.append(l); continue
        m = call_ind_re.match(l)
        if m and not l.lstrip().startswith(';'):
            pre, mid, callee, rest = m.groups()
            # callee must be the token right before the argument list
            if 'asm ' not in mid:
                r = T()
                ind = re.match(r'^\s*', l).group(0)
                out.append(f'{ind}{r} = call ptr @colo_fn(ptr {callee})')
                need_decl.add(('fn', ''))
                out.append(pre + mid + r + rest); continue
        out.append(l)
    return out

def conv(ind, res, ty, it, v, out):
    if ty == it:
        out.append(f'{ind}{res} = or {it} {v}, 0'); return
    t = resolve(parse_type(ty)[0])
    if t[0] == 'ptr': out.append(f'{ind}{res} = inttoptr i32 {v} to ptr')
    else: out.append(f'{ind}{res} = bitcast {it} {v} to {ty}')

def to_int(ind, ty, it, val, out):
    if ty == it: return val
    t = resolve(parse_type(ty)[0])
    r = T()
    if t[0] == 'ptr': out.append(f'{ind}{r} = ptrtoint ptr {val} to i32')
    else: out.append(f'{ind}{r} = bitcast {ty} {val} to {it}')
    return r

def const_swap(ty, it, val):
    v = val.strip()
    t = resolve(parse_type(ty)[0])
    try:
        if t[0] == 'int':
            if not re.match(r'^-?\d+$|^true$|^false$', v): return None
            n = t[1]; x = int_value(v) & ((1 << n) - 1)
            if n % 8: return None
            x = int.from_bytes(x.to_bytes(n // 8, 'little'), 'big')
            return str(x - (1 << n) if x >> (n - 1) else x)
        if t[0] in ('float', 'double'):
            if not re.match(r'^-?[0-9.]+(e[-+]?\d+)?$|^0x[0-9A-F]+$', v): return None
            if t[0] == 'float':
                bits = float_bits(v, False); x = int.from_bytes(bits.to_bytes(4, 'big'), 'little'); return str(s32(x))
            bits = float_bits(v, True); x = int.from_bytes(bits.to_bytes(8, 'big'), 'little')
            return str(x - (1 << 64) if x >> 63 else x)
        if t[0] == 'ptr':
            if v == 'null': return '0'
            m = re.match(r'^inttoptr \(i32 (-?\d+) to ptr\)$', v)
            if m:
                x = int(m.group(1)) & 0xFFFFFFFF
                return str(s32(int.from_bytes(x.to_bytes(4, 'little'), 'big')))
    except Exception:
        return None
    return None

# function address values -> retail addresses
fn_tok = re.compile(r'@(' + NAMED + r')(?![-a-zA-Z$._0-9])')
def fix_fn_values(l):
    if l.startswith('define') or l.startswith('declare') or l.startswith('attributes') or l.lstrip().startswith(';') or l.startswith('!'):
        return l
    def rep(m):
        n = m.group(1)
        if n not in func_names or n.startswith('llvm.') or n.startswith('colo_'): return m.group(0)
        if m.start() == 0: return m.group(0)   # the name a global line defines or declares, not a use of it
        if l[m.end():m.end() + 1] == '(':   # callee
            return m.group(0)
        a = fn_addr(n)
        if a is not None:
            report['funcaddr'][n] = a
            return addr_const(a)
        return m.group(0)
    return fn_tok.sub(rep, l)

# ---------------------------------------------------------------- calls
INTY = {'i8': 8, 'i16': 16, 'i32': 32, 'i64': 64}
_pt_n = [0]
def _pt_tmp():
    _pt_n[0] += 1
    return '%%colo.pt.%d' % _pt_n[0]
def _pt_conv(ind, v, fr, to, out, sext=False):
    """Convert value v of type fr to type to (integers and pointers), emitting into out."""
    if fr == to: return v
    if fr == 'ptr' and to in INTY:
        t = _pt_tmp(); out.append(f'{ind}{t} = ptrtoint ptr {v} to {to}'); return t
    if fr in INTY and to == 'ptr':
        if fr != 'i32': v = _pt_conv(ind, v, fr, 'i32', out, sext)
        t = _pt_tmp(); out.append(f'{ind}{t} = inttoptr i32 {v} to ptr'); return t
    if fr in INTY and to in INTY:
        t = _pt_tmp(); op = 'trunc' if INTY[fr] > INTY[to] else 'sext' if sext else 'zext'
        out.append(f'{ind}{t} = {op} {fr} {v} to {to}'); return t
    return None
def _pt_zero(ty):
    return 'null' if ty == 'ptr' else '0.0' if ty in ('float', 'double') else '0' if ty in INTY else None
_call_re = re.compile(r'^(\s*)(?:(%[-\w.$]+) = )?((?:tail |notail )?call )(.*?)@([-\w.$]+)\((.*)$')

# ---------------------------------------------------------------- division
# PowerPC's divw/divwu do not trap: dividing by zero (or INT_MIN by -1) gives a value and the
# code goes on (a remainder, a - q*b, is then a). x86 traps, so a division by a non-constant
# goes through a divisor that cannot fault, with the console's results for those cases
# (what Dolphin gives: divwu 0, divw a<0 ? -1 : 0).
_div_re = re.compile(r'^(\s*)(%[-\w.$]+) = (udiv|sdiv|urem|srem)( exact)? (i8|i16|i32|i64) ([^,]+), (.+)$')
_dn = [0]
def fix_div(body):
    out = []
    for l in body:
        m = _div_re.match(l)
        if not m or re.fullmatch(r'-?\d+', m.group(7).strip()):
            out.append(l); continue
        ind, res, op, _, ty, a, b = m.groups()
        b = b.strip(); _dn[0] += 1; t = '%%colo.dv%d.' % _dn[0]
        out.append(f'{ind}{t}z = icmp eq {ty} {b}, 0')
        bad = t + 'z'
        if op[0] == 's':
            minv = {'i8': -128, 'i16': -32768, 'i32': -2147483648, 'i64': -9223372036854775808}[ty]
            out.append(f'{ind}{t}m = icmp eq {ty} {a}, {minv}')
            out.append(f'{ind}{t}n = icmp eq {ty} {b}, -1')
            out.append(f'{ind}{t}o = and i1 {t}m, {t}n')
            out.append(f'{ind}{t}bad = or i1 {t}z, {t}o')
            bad = t + 'bad'
        out.append(f'{ind}{t}b = select i1 {bad}, {ty} 1, {ty} {b}')
        out.append(f'{ind}{t}q = {op} {ty} {a}, {t}b')
        if op == 'udiv':
            out.append(f'{ind}{res} = select i1 {bad}, {ty} 0, {ty} {t}q')
        elif op == 'sdiv':
            out.append(f'{ind}{t}neg = icmp slt {ty} {a}, 0')
            out.append(f'{ind}{t}f = select i1 {t}neg, {ty} -1, {ty} 0')
            out.append(f'{ind}{res} = select i1 {bad}, {ty} {t}f, {ty} {t}q')
        else:   # a remainder: with a zero divisor the quotient is "garbage" but a - q*0 = a
            out.append(f'{ind}{res} = select i1 {t}z, {ty} {a}, {ty} {t}q')
    return out

res, i = [], 0
while i < len(out_lines):
    l = out_lines[i]
    if l.startswith('define '):
        j = i + 1
        while out_lines[j] != '}': j += 1
        body = [fix_fn_values(x) for x in fix_div(out_lines[i + 1:j])]
        res.append(l); res += process_function(body); res.append('}')
        i = j + 1; continue
    res.append(fix_fn_values(l) if l.startswith('@') and not re.match(r'^@\S+ = (?:[a-z_]+ )*alias ', l) else l)   # (an alias names its function: C1 = C2)
    i += 1

# declarations
decls = []
for n in sorted(used_bswap):
    if f'@llvm.bswap.i{n}(' not in '\n'.join(res[:0]):
        decls.append(f'declare i{n} @llvm.bswap.i{n}(i{n})')
for n, e in sorted(used_vec_bswap):
    decls.append(f'declare <{n} x {e}> @llvm.bswap.v{n}{e}(<{n} x {e}>)')
for kind, it in sorted(need_decl):
    if kind == 'fn': decls.append('declare ptr @colo_fn(ptr)')
    elif kind == 'read': decls.append(f'declare {it} @colo_mmio_read{it[1:]}(i32)')
    elif kind == 'write': decls.append(f'declare void @colo_mmio_write{it[1:]}(i32, {it})')
    elif kind == 'wg': decls.append(f'declare void @colo_wgpipe_{it}({it})')
text = '\n'.join(res)
decls = [d for d in decls if (' ' + d.split(' ', 2)[2].split('(')[0].split()[-1] + '(') not in text.replace('declare', '\0') or d.split()[2] not in text]
existing = set(re.findall(r'^declare [^@]*@([-a-zA-Z$._0-9]+)\(', text, re.M))
decls = [d for d in decls if re.search(r'@([-a-zA-Z$._0-9]+)\(', d).group(1) not in existing]

if fixups:
    for k, (g, off, target) in enumerate(fixups):
        slot = f'getelementptr (i8, ptr @{g}, i32 {off})'
        if args.arm64:
            if renames: target = pat.sub(lambda m: '@' + q(renames[m.group(1)]), target)
            decls.append(f'@colo.fx.{UNIT}.{k} = internal constant {{ ptr, ptr }} {{ ptr {slot}, ptr {target} }}, section "colo_fixups", align 8')
        else:
            decls.append(f'@colo.fx.{UNIT}.{k} = internal constant ptr {slot}, section "colo_fixups", align 4')
    used = ', '.join(f'ptr @colo.fx.{UNIT}.{k}' for k in range(len(fixups)))
    m = re.search(r'^@llvm\.used = appending global \[(\d+) x ptr\] \[(.*)\], section "llvm.metadata"$', text, re.M)
    if m:
        n = int(m.group(1)) + len(fixups)
        text = text.replace(m.group(0), f'@llvm.used = appending global [{n} x ptr] [{m.group(2)}, {used}], section "llvm.metadata"')
    else:
        decls.append(f'@llvm.used = appending global [{len(fixups)} x ptr] [{used}], section "llvm.metadata"')
# C++ static constructors: the host runs them once the DOL is in place (host/main.c), as retail's __init_cpp does
# before main, in link order. In .init_array, where clang puts them, the C library would run them before memory is
# mapped, and read their 4-byte (x32) entries as 8-byte ones.
m = re.search(r'^@llvm\.global_ctors = appending global \[\d+ x \{ i32, ptr, ptr \}\] \[(.*)\]$', text, re.M)
if m:
    ctors = re.findall(r'\{ i32 \d+, ptr (@[-a-zA-Z$._0-9"]+), ptr [^}]*\}', m.group(1))
    text = text.replace(m.group(0), '')
    for k, fn in enumerate(ctors):
        decls.append(f'@colo.ctor.{UNIT}.{k} = internal constant ptr {fn}, section "colo_ctors", align 4')
    used = ', '.join(f'ptr @colo.ctor.{UNIT}.{k}' for k in range(len(ctors)))
    mu = re.search(r'^@llvm\.used = appending global \[(\d+) x ptr\] \[(.*)\], section "llvm.metadata"$', text, re.M)
    du = next((i for i, d in enumerate(decls) if d.startswith('@llvm.used = ')), None)
    if mu:
        text = text.replace(mu.group(0), f'@llvm.used = appending global [{int(mu.group(1)) + len(ctors)} x ptr] [{mu.group(2)}, {used}], section "llvm.metadata"')
    elif du is not None:
        mm = re.match(r'^@llvm\.used = appending global \[(\d+) x ptr\] \[(.*)\], section "llvm.metadata"$', decls[du])
        decls[du] = f'@llvm.used = appending global [{int(mm.group(1)) + len(ctors)} x ptr] [{mm.group(2)}, {used}], section "llvm.metadata"'
    elif ctors:
        decls.append(f'@llvm.used = appending global [{len(ctors)} x ptr] [{used}], section "llvm.metadata"')
# GameCube data is only guaranteed 4-byte alignment at its retail addresses: no aligned SSE
text = re.sub(r'\balign (8|16|32|64|128|256|512|1024|2048|4096)\b', 'align 4', text)
text = text + '\n' + '\n'.join(decls) + '\n'

# ---------------------------------------------------------------- Windows calling convention
# The functions the game defines with `...`, for the units that only call them.
# tools/check_calls.py fails the build when another unit calls one missing here: that call would pass its arguments
# the Microsoft way and the function read them the System V way (XD's shop crashed on selling, from menuPocket).
VARIADIC = ('GSlogVPrintf', 'GSlogWrite', 'GSlogWritef', 'GSmsgPrintf', 'GSthreadSetArgs', 'HSD_ForeachAnim', 'HSD_SetInitParameter', '_vmThreadCreate',
            'cmsRunSync', 'fn_800060F0', 'fn_80006378', 'fn_80029FAC', 'fn_8002A0B8', 'fn_8002A1C4', 'fn_8002A2CC', 'gfxRecordCommand', 'menuOpenCustom',
            # XD's
            'GSgfxHalt', 'GSprimWriteStr', 'GSprint', '_ZN18GSstreamFileOutput11writePrintfEPKcz', 'menuShopGetCouponMsgID',
            'menuShopGetMsgID', 'sndFXStartPara')
# On Windows the host (and its C library) uses the Microsoft x64 convention, so game code is
# given it too (win64cc), and calls between game and host need nothing in between. Not:
# * functions the game defines with `...`: clang has written their va_arg code for the x32
#   (System V) va_list, so they and their callers keep the System V convention;
# * functions with a struct argument passed by value (byval), or a small struct passed or
#   returned as a vector (<2 x float>): LLVM cannot lower those for win64cc on x32; they are
#   the game's own (their callers see the same types) and keep it;
# * the C library functions the x86 backend calls on its own (memcpy for a large struct copy,
#   fmod for frem): it calls them System V. Explicit uses of those names go to colo_w_<name>,
#   so that the backend's own calls are told apart (the link sends them to colo_sysv_<name>).
# An x32 argument is a 32-bit value whose register or stack slot has undefined upper bits,
# while a host function reads pointers and size_t whole: calls to functions this unit does not
# define get their pointer and i32 arguments zero-extended to 64 bits.
WIN_LIBCALL = ('memcpy', 'memmove', 'memset', 'fmod', 'fmodf', 'floor', 'floorf', 'ceil', 'ceilf', 'trunc', 'truncf',
               'round', 'roundf', 'rint', 'rintf', 'nearbyint', 'nearbyintf', 'sqrt', 'sqrtf', 'exp2', 'exp2f',
               'ldexp', 'ldexpf', 'fmin', 'fminf', 'fmax', 'fmaxf', 'fma', 'fmaf', 'lround', 'lroundf', 'llround', 'llroundf')
_w_link = r'((?: (?:private|internal|available_externally|linkonce|weak|common|appending|extern_weak|linkonce_odr|weak_odr|external|dso_preemptable|dso_local|default|hidden|protected|dllimport|dllexport|unnamed_addr|local_unnamed_addr))*) '
_w_head = re.compile(r'^(define|declare)' + _w_link + r'(.*?)@(' + NAMED + r')\((.*)$')
_w_call = re.compile(r'^(\s*(?:%' + NAMED + r' = )?(?:tail |musttail |notail )?call )(.*)$')
_w_callee = re.compile(r'(@' + NAMED + r'|%' + NAMED + r')\(')

def _w_params(rest):
    """the parameter list at the start of rest (just after its '('): (text, after)"""
    depth = 1
    for k, ch in enumerate(rest):
        if ch == '(': depth += 1
        elif ch == ')':
            depth -= 1
            if depth == 0: return rest[:k], rest[k + 1:]
    raise ValueError('unbalanced: ' + rest[:80])

_w_vec = re.compile(r'<\s*\d+\s+x\s')
def _w_sysv_sig(ret, params):
    """a signature win64cc cannot take on x32: byval arguments, vectors passed or returned"""
    return 'byval(' in params or bool(_w_vec.search(params)) or bool(_w_vec.search(ret))

# * functions only ever called through a pointer whose type orders the integer and floating-
#   point arguments differently than they do (each class in its own registers on PowerPC):
#   the fade hooks, called as (u8, f32 x4, GStexture*) and defined as (u32, GStexture*, f32..)
#   or as that type itself; they and the calls through FadeHook keep the System V convention
SYSV_FNS = {'fadeEffectHookFunction_Doku', 'fadeEffectHookFunction_carde', 'fn_801C4CB8', 'fn_801C54FC', 'fn_801C5530', 'fn_801C55D8',
            'fn_801C5898', 'fn_801C5ED0', 'fn_801C5F6C'}
SYSV_PTR_SIGS = {('i8', 'float', 'float', 'float', 'float', 'ptr')}   # FadeHook

def win64(text):
    lines = text.split('\n')
    defined, variadic, byval = set(), set(VARIADIC), set(SYSV_FNS)
    local_params = {}
    for l in lines:
        m = _w_head.match(l)
        if m and m.group(1) == 'define':
            defined.add(m.group(4))
            try:
                local_params[m.group(4)] = [type_str(parse_type(p)[0]) for p in split_top(_w_params(m.group(5))[0]) if p.strip() != '...']
            except Exception:
                pass
            if any(p.strip() == '...' for p in split_top(_w_params(m.group(5))[0])): variadic.add(m.group(4))
            if _w_sysv_sig(m.group(3), _w_params(m.group(5))[0]): byval.add(m.group(4))
    n = [0]
    def tmp():
        n[0] += 1
        return '%%colo.w.%d' % n[0]
    out = []
    for l in lines:
        m = _w_head.match(l)
        if m:
            kind, link, pre, name, rest = m.groups()
            if not name.startswith('llvm.') and re.sub(r'__c\d+$', '', name) not in variadic and name not in byval and re.sub(r'__c\d+$', '', name) not in SYSV_FNS and not _w_sysv_sig(pre, _w_params(rest)[0]):
                l = '%s%s win64cc %s@%s(%s' % (kind, link, pre, name, rest)
            out.append(l); continue
        m = _w_call.match(l)
        if not m or l.lstrip().startswith(';'):
            out.append(l); continue
        head, rest = m.groups()
        mc = _w_callee.search(rest)
        if not mc or ' asm ' in ' ' + rest[:mc.start()]:
            out.append(l); continue
        callee = mc.group(1)
        name = callee[1:].strip('"') if callee[0] == '@' else None
        if name and name.startswith('llvm.'):
            out.append(l); continue
        pre = rest[:mc.start()].rstrip()
        args, tail = _w_params(rest[mc.end():])
        nfixed = None
        if pre.endswith(')'):   # an explicit function type: RET (PARAMS)
            depth = 0
            for k in range(len(pre) - 1, -1, -1):
                depth += {')': 1, '(': -1}.get(pre[k], 0)
                if depth == 0: break
            fparams = [p.strip() for p in split_top(pre[k + 1:-1])]
            vararg = '...' in fparams
            nfixed = len([p for p in fparams if p != '...'])
            pre = pre[:k].rstrip()
        else:
            vararg = False
        alist = [a.strip() for a in split_top(args)] if args.strip() else []
        if nfixed is None: nfixed = len(alist)
        base = re.sub(r'__c\d+$', '', name) if name else None   # fixconf.py's block-scope aliases
        if not name and vararg:
            # a call through a pointer of unprototyped type, `((void (*)())fn)(a, b)`, which clang
            # writes as variadic: its targets are the game's ordinary (win64cc) functions (no game
            # pointer of a variadic type is called with one: HSD's panic callback is never set)
            vararg, nfixed = False, len(alist)
        sysv = ((base in variadic or base in SYSV_FNS) if name else vararg) or _w_sysv_sig(pre, args)
        if not name and not sysv:
            try:
                sysv = tuple(type_str(parse_type(a)[0]) for a in (split_top(args) if args.strip() else [])) in SYSV_PTR_SIGS
            except Exception:
                pass
        if not sysv and name:
            params = local_params.get(name, local_params.get(base))
            if params is None:
                # defined in another unit: its parameter may be wider than this call's declaration says, and
                # win64cc sets only the low bits of a narrow argument (37580c8: the mart's item menu). Extended, it
                # is right either way, as a narrow parameter reads no further
                try:
                    params = [{'i8': 'i32', 'i16': 'i32'}.get(t, t) for t in (type_str(parse_type(a)[0]) for a in alist)]
                except Exception:
                    params = None
            if params is not None:
                new = _w_by_class(alist, params, out)
                if new is not None:
                    report.setdefault('win64remap', []).append(name)
                    alist, nfixed, vararg = new, len(new), False
        if not sysv and not (name and name in defined):
            new = []
            for a in alist:
                w = a.split()
                if w[0] == 'ptr' and not re.search(r'\b(byval|sret|inalloca|preallocated)\b', a):
                    t = tmp(); out.append(f'  {t} = ptrtoint ptr {_w_value(a)} to i64'); new.append('i64 ' + t)
                elif w[0] == 'i32':
                    t = tmp(); out.append(f'  {t} = zext i32 {_w_value(a)} to i64'); new.append('i64 ' + t)
                else:
                    new.append(a)
            alist = new
        types = [type_str(parse_type(a)[0]) for a in alist[:nfixed]] + (['...'] if vararg else [])
        cc = '' if sysv else 'win64cc '
        out.append(f'{head}{cc}{pre} ({", ".join(types)}) {callee}({", ".join(alist)}){tail}')
    return '\n'.join(out)

# The decomp often declares a function with its integer and floating-point parameters in
# another order than its definition (`f(int, int, float)` defined as `f(int, float, int)`).
# PowerPC (and System V) pass each class in its own registers in order, so the call still
# worked; the Microsoft convention assigns registers by position. A call to a game function
# whose definition is known gets its arguments reassigned as PowerPC would: the n-th integer
# argument to the n-th integer parameter, the n-th floating-point one to the n-th FP one.
def _w_class(t):
    if t in ('float', 'double'): return 'f'
    if t == 'ptr' or t in INTY: return 'i'
    return None

def _w_by_class(alist, params, out):
    """the argument list for params, or None when alist already fits (or cannot be mapped)"""
    try:
        types = [type_str(parse_type(a)[0]) for a in alist]
    except Exception:
        return None
    pc, ac = [_w_class(t) for t in params], [_w_class(t) for t in types]
    if None in pc or None in ac or any(re.search(r'\b(byval|sret|inalloca)\b', a) for a in alist): return None
    # same order, and floats where the callee has floats (a float declared where the callee
    # takes a double, `double atan2(float, float)`, went in an FPR as a double on PowerPC: it
    # is converted); extra arguments are dropped as before. An i8/i16 argument to a wider
    # parameter is extended too: PowerPC passed it extended in a whole register, but win64cc
    # ignores signext/zeroext and sets only the low bits (`menuItemBiosGetPtr(s16)` defined
    # as taking an s32 index read garbage upper bits and returned NULL)
    def narrow(c, t, p): return c == 'i' and t in ('i8', 'i16') and (p == 'ptr' or INTY.get(p, 0) > INTY[t])
    if pc == ac[:len(pc)] and len(ac) >= len(pc) and all(c != 'f' or t == p for c, t, p in zip(pc, types, params)) \
            and not any(narrow(c, t, p) for c, t, p in zip(pc, types, params)): return None
    pools = {'i': [(t, _w_value(a), ' signext ' in ' ' + a + ' ') for t, a in zip(types, alist) if _w_class(t) == 'i'],
             'f': [(t, _w_value(a), False) for t, a in zip(types, alist) if _w_class(t) == 'f']}
    new = []
    for p, c in zip(params, pc):
        if not pools[c]:
            new.append(f'{p} {_pt_zero(p)}'); continue
        t, v, sx = pools[c].pop(0)
        if t != p:
            if c == 'f':
                r = _pt_tmp(); out.append(f'  {r} = {"fptrunc" if p == "float" else "fpext"} {t} {v} to {p}'); v = r
            else:
                v = _pt_conv('  ', v, t, p, out, sext=sx)
                if v is None: return None
        new.append(f'{p} {v}')
    return new

_w_attr = re.compile(r'^(?:noundef|zeroext|signext|inreg|noalias|nonnull|nocapture|readonly|readnone|writeonly|returned|nofree|noundef|immarg|'
                     r'(?:align|dereferenceable|dereferenceable_or_null|captures|nofpclass|range)(?:\s*\([^()]*\)|\s+\d+))\s+')
def _w_value(arg):
    """'ptr noundef nonnull align 4 %x' -> '%x' (a call argument without its type and attributes)"""
    s = arg.split(None, 1)[1]
    while True:
        m = _w_attr.match(s)
        if not m: return s.strip()
        s = s[m.end():]

# ---------------------------------------------------------------- native Apple silicon
# An arm64 process on macOS can map nothing below 4 GiB, and the x32 code above needs its memory
# there. So game address x lives at COLO_BASE + x (host/colo.h), and the IR is lowered for a 64-bit
# target with Apple's calling convention (the triple's -elf: ld.lld links the image as ever):
# * a pointer in a register is the host address, so a pointer handed to the host or the C library
#   needs nothing: every integer that becomes a pointer gets the base (null stays null), and every
#   pointer that becomes an integer loses it by truncation. In memory a pointer stays a big-endian
#   word, so aggregates keep their layout: `ptr` in a type becomes i32;
# * host code calls game functions with guest addresses in 32-bit arguments, and returns them, so
#   pointers arriving in parameters and call results are rebased from their low 32 bits too (at no
#   cost where the value only goes to memory, as at -O0 it mostly does: the optimiser drops it);
# * pointer comparisons are of the low 32 bits, which is what the console compares, and
#   arithmetic past the end of the window (a file offset added to a base in MEM1, which wraps on the
#   console) lands in MEM1's mirrors around it (host/main.c), so it needs nothing either;
# * the initialised pointers of `colo_fixups` hold the address in the table, not in the slot;
# * a variadic argument goes on the stack in 8-byte slots here. Those are the slots of x32's overflow
#   area, so clang's x32 va_arg code stays, with a va_list whose register areas are used up. It
#   also means a function called with `...` must really be variadic, and the other way round: the
#   decomp's unprototyped declarations make thousands of calls look variadic;
# * float to integer conversions out of range give x86's results (arm64 saturates).
FLT = ('float', 'double')
ARM64_TRIPLE = 'arm64-apple-macos11.0-elf'
ARM64_LAYOUT = 'e-m:e-i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128-Fn32'
COLO_BASE = 0x800000000   # an address an iPhone gives (host/colo.h has the same)
# what is truly variadic, with the number of named parameters: the game's own functions (a unit may
# see them through a declaration without `...`) and the host's that game code may see unprototyped
ARM64_VARIADIC = {'_vmThreadCreate': 6, 'cmsRunSync': 2, 'fn_800060F0': 3, 'fn_80006378': 2, 'fn_80029FAC': 4, 'fn_8002A0B8': 4,
                  'fn_8002A1C4': 3, 'fn_8002A2CC': 3, 'gfxRecordCommand': 2, 'GSlogVPrintf': 3, 'GSlogWrite': 1, 'GSlogWritef': 1,
                  'GSmsgPrintf': 4, 'GSthreadSetArgs': 2, 'HSD_ForeachAnim': 5, 'HSD_SetInitParameter': 1, 'menuOpenCustom': 6,
                  'OSReport': 1, 'OSPanic': 3, 'DBPrintf': 1, 'printf': 1, 'sprintf': 2,
                  # XD's
                  'GSgfxHalt': 2, 'GSprimWriteStr': 3, 'GSprint': 5, '_ZN18GSstreamFileOutput11writePrintfEPKcz': 2,
                  'menuShopGetCouponMsgID': 4, 'menuShopGetMsgID': 4, 'sndFXStartPara': 5}
_a_ptr = re.compile(r'(?<![-\w.$%@"])ptr(?![-\w.$"])')
_a_inttoptr_const = re.compile(r'inttoptr \(i32 (-?\d+) to ptr\)')
_a_gep = re.compile(r'getelementptr (?:(?:inbounds|nuw|nusw|inrange\([^)]*\)) )*\(?')
_a_attr_type = re.compile(r'\b(byval|sret)\(((?:[^()]|\([^()]*\))*)\)')
_a_target_attr = re.compile(r' ?"(?:target-cpu|target-features|tune-cpu)"="[^"]*"')
_a_tok = re.compile(r'%(?:[-a-zA-Z$._0-9]+|"[^"]*")')
_a_alloca = re.compile(r'^(\s*%' + NAMED + r' = alloca (?:inalloca )?)(.*)$')
_a_inttoptr = re.compile(r'^(\s*)(%' + NAMED + r') = inttoptr (i\d+) (.+) to ptr$')
_a_ptrtoint = re.compile(r'^(\s*)(%' + NAMED + r') = ptrtoint ptr (.+) to i64$')
_a_icmp = re.compile(r'^(\s*)(%' + NAMED + r') = icmp (\w+) ptr (.*)$')
_a_fpcvt = re.compile(r'^(\s*)(%' + NAMED + r') = (fptosi|fptoui) (float|double) (.+) to (i8|i16|i32|i64)$')
_a_load = re.compile(r'^(\s*)(%' + NAMED + r') = load ((?:volatile )?)ptr, (ptr .*)$')
_a_store = re.compile(r'^(\s*)store ((?:volatile )?)ptr ((?:[^,()]|\([^()]*\))+), (ptr .*)$')
_a_res = re.compile(r'^\s*(%' + NAMED + r') = ')
# what the host keeps for itself in a pointer: code, and the stack the optimiser's own intrinsics use
ARM64_RAW_RESULT = ('colo_fn',)
# host functions taking a pointer that a unit's own declaration has as an integer: argument number
ARM64_PTR_ARGS = {'GXSetArray': 1}

def _a_types(s): return _a_ptr.sub('i32', s)

def _a_fix_geps(l):
    pos, parts = 0, []
    for m in _a_gep.finditer(l):
        if m.start() < pos: continue
        rest = parse_type(l[m.end():])[1]
        end = len(l) - len(rest)
        parts += [l[pos:m.end()], _a_types(l[m.end():end])]
        pos = end
    parts.append(l[pos:])
    return ''.join(parts)

def _a_const(m):
    a = int(m.group(1)) & 0xFFFFFFFF
    return 'inttoptr (i64 %d to ptr)' % (COLO_BASE | a) if a else 'null'

def arm64(text):
    n = [0]
    def tmp():
        n[0] += 1
        return '%%colo.a%d' % n[0]
    RAW = '\0'   # marks a line whose values must not be renamed
    def rebase(ind, v, dest, out):
        z, o, c, s = tmp(), tmp(), tmp(), tmp()
        out += [f'{RAW}{ind}{z} = zext i32 {v} to i64', f'{RAW}{ind}{o} = or i64 {z}, {COLO_BASE}',
                f'{RAW}{ind}{c} = icmp eq i32 {v}, 0', f'{RAW}{ind}{s} = select i1 {c}, i64 0, i64 {o}',
                f'{RAW}{ind}{dest} = inttoptr i64 {s} to ptr']
    def normalized(ind, v, out):
        """the pointer v rebased from its low 32 bits, under a new name"""
        t, d = tmp(), tmp()
        out.append(f'{RAW}{ind}{t} = ptrtoint ptr {v} to i32')
        rebase(ind, t, d, out)
        return d
    def word(ind, v, out):
        t = tmp()
        out.append(f'{ind}{t} = ptrtoint ptr {v} to i32')
        return t

    lines = text.split('\n')
    variadic = dict(ARM64_VARIADIC)
    for l in lines:
        m = _w_head.match(l)
        if not m or m.group(4).startswith('llvm.'): continue
        ps = split_top(_w_params(m.group(5))[0])
        if not ps or ps[-1].strip() != '...': continue
        base = re.sub(r'__c\d+$', '', m.group(4))
        # (a file-local function given its retail address is renamed colo.<unit>.<name>, hidden: no other unit sees it)
        if m.group(1) == 'define' and ARM64_VARIADIC.get(base) != len(ps) - 1 and 'internal' not in m.group(2) \
                and not base.startswith('colo.'):
            raise SystemExit('befix.py: add %s to ARM64_VARIADIC: it is variadic, with %d named parameters' % (base, len(ps) - 1))
        if len(ps) > 1: variadic.setdefault(base, len(ps) - 1)

    def fix_call(l, out, renames):
        m = _w_call.match(l)
        if not m or l.lstrip().startswith(';'): return None
        head, rest = m.groups()
        mc = _w_callee.search(rest)
        if not mc: return None
        callee = mc.group(1)
        name = callee[1:].strip('"') if callee[0] == '@' else None
        ind = re.match(r'^\s*', l).group(0)
        if name in ('llvm.va_start.p0', 'llvm.va_copy.p0'):
            args = [_w_value(a) for a in split_top(_w_params(rest[mc.end():])[0])]
            if name == 'llvm.va_copy.p0':
                out.append(f'{ind}call void @llvm.memcpy.p0.p0.i32(ptr {args[0]}, ptr {args[1]}, i32 16, i1 false)')
                return True
            # the register areas used up: gp_offset 48, fp_offset 176, every argument in the overflow area
            s, v, w, a, b, c = tmp(), tmp(), tmp(), tmp(), tmp(), tmp()
            out += [f'{ind}{s} = alloca i64, align 8', f'{ind}call void @llvm.va_start.p0(ptr {s})',
                    f'{ind}{v} = load i64, ptr {s}, align 8', f'{ind}{w} = trunc i64 {v} to i32',
                    f'{ind}store i32 48, ptr {args[0]}, align 4',
                    f'{ind}{a} = getelementptr i8, ptr {args[0]}, i32 4', f'{ind}store i32 176, ptr {a}, align 4',
                    f'{ind}{b} = getelementptr i8, ptr {args[0]}, i32 8', f'{ind}store i32 {w}, ptr {b}, align 4',
                    f'{ind}{c} = getelementptr i8, ptr {args[0]}, i32 12', f'{ind}store i32 0, ptr {c}, align 4']
            return True
        if name and name.startswith('llvm.'): return None
        pre = rest[:mc.start()].rstrip()
        args, tail = _w_params(rest[mc.end():])
        had_varargs = False
        if pre.endswith(')'):   # an explicit function type: RET (PARAMS)
            depth = 0
            for k in range(len(pre) - 1, -1, -1):
                depth += {')': 1, '(': -1}.get(pre[k], 0)
                if depth == 0: break
            had_varargs = '...' in [p.strip() for p in split_top(pre[k + 1:-1])]
            ret = pre[:k].rstrip()
        else:
            ret = pre
        fixed = variadic.get(re.sub(r'__c\d+$', '', name)) if name else None
        if fixed is not None or had_varargs:
            alist = [a.strip() for a in split_top(args)] if args.strip() else []
            types = [type_str(parse_type(a)[0]) for a in alist]
            if fixed is None:
                fnty = ', '.join(types)
            else:
                # Each class has its own registers on the console, so a call may put a float before
                # a named integer (`HSD_ForeachAnim(obj, type, mask, fn, rate, kind)`, with kind the
                # fifth integer). All named parameters are integers: the first integers fill them,
                # and the rest go on the stack in their order.
                named = [k for k, t in enumerate(types) if t not in FLT][:fixed]
                rest = [k for k in range(len(alist)) if k not in named]
                pad = ['i32 0'] * (fixed - len(named)) if rest else []
                alist = [alist[k] for k in named] + pad + [alist[k] for k in rest]
                fnty = ', '.join([types[k] for k in named] + ['i32'] * len(pad) + ['...'])
                args = ', '.join(alist)
            l = f'{head}{ret} ({fnty}) {callee}({args}){tail}'
        if name in ARM64_PTR_ARGS:
            alist = [a.strip() for a in split_top(args)]
            k = ARM64_PTR_ARGS[name]
            if alist[k].split()[0] == 'i32':
                d = tmp()
                rebase(ind, _w_value(alist[k]), d, out)
                alist[k] = 'ptr ' + d
                l = l.replace(f'({args})', f'({", ".join(alist)})')
        res = _a_res.match(l)
        if res and ret.split()[-1] == 'ptr' and name not in ARM64_RAW_RESULT:
            out.append(l)
            renames[res.group(1)] = normalized(ind, res.group(1), out)
            return True
        if l is not None:
            out.append(l)
            return True
        return None

    def fix_body(define_line, body):
        out, renames = [], {}
        entry = []
        m = _w_head.match(define_line)
        for p in split_top(_w_params(m.group(5))[0]):
            w = p.split()
            if w and w[0] == 'ptr' and w[-1].startswith('%') and not re.search(r'\b(byval|sret)\(', p):
                renames[w[-1]] = normalized('  ', w[-1], entry)
        for l in body:
            if 'getelementptr' in l: l = _a_fix_geps(l)
            if 'byval(' in l or 'sret(' in l: l = _a_attr_type.sub(lambda m: f'{m.group(1)}({_a_types(m.group(2))})', l)
            c = l.lstrip()
            mm = _a_alloca.match(l)
            if mm:
                t, after = parse_type(mm.group(2))
                out.append(mm.group(1) + _a_types(type_str(t)) + after); continue
            if ' = inttoptr ' in l:
                mm = _a_inttoptr.match(l)
                if mm:
                    ind, res, ty, v = mm.groups()
                    if ty != 'i32':
                        t = tmp(); out.append(f'{ind}{t} = {"trunc" if int(ty[1:]) > 32 else "zext"} {ty} {v} to i32'); v = t
                    # this line's value is renamed like any other: its uses and its result
                    z, o, cc, s = tmp(), tmp(), tmp(), tmp()
                    out += [f'{ind}{z} = zext i32 {v} to i64', f'{ind}{o} = or i64 {z}, {COLO_BASE}',
                            f'{ind}{cc} = icmp eq i32 {v}, 0', f'{ind}{s} = select i1 {cc}, i64 0, i64 {o}',
                            f'{ind}{res} = inttoptr i64 {s} to ptr']
                    continue
            if ' = ptrtoint ptr ' in l:
                mm = _a_ptrtoint.match(l)
                if mm:
                    ind, res, v = mm.groups()
                    t = word(ind, v, out); out.append(f'{ind}{res} = zext i32 {t} to i64'); continue
            if ' = icmp ' in l:
                mm = _a_icmp.match(l)
                if mm:
                    ind, res, cond, rest = mm.groups()
                    a, b = split_top(rest)
                    out.append(f'{ind}{res} = icmp {cond} i32 {word(ind, a, out)}, {word(ind, b, out)}'); continue
            if ' = fpto' in l:
                mm = _a_fpcvt.match(l)
                if mm:
                    ind, res, op, fty, v, ity = mm.groups()
                    if op == 'fptoui' and ity == 'i64':
                        out.append(l); continue
                    w = 64 if ity == 'i64' or (op == 'fptoui' and ity == 'i32') else 32
                    lo, hi = {32: ('0xC1E0000000000000', '0x41E0000000000000'), 64: ('0xC3E0000000000000', '0x43E0000000000000')}[w]
                    t, a, b, ok, r = tmp(), tmp(), tmp(), tmp(), tmp()
                    out += [f'{ind}{t} = fptosi {fty} {v} to i{w}', f'{ind}{a} = fcmp oge {fty} {v}, {lo}', f'{ind}{b} = fcmp olt {fty} {v}, {hi}',
                            f'{ind}{ok} = and i1 {a}, {b}', f'{ind}{r} = select i1 {ok}, i{w} {t}, i{w} {-(1 << (w - 1))}']
                    out.append(f'{ind}{res} = trunc i{w} {r} to {ity}' if ity != f'i{w}' else f'{ind}{res} = or i{w} {r}, 0')
                    continue
            mm = _a_load.match(l)
            if mm:   # the va_list's own pointers, and pointers in the overflow area: little-endian words
                ind, res, vol, ptr = mm.groups()
                t = tmp()
                out.append(f'{ind}{t} = load {vol}i32, {ptr}')
                z, o, cc, s = tmp(), tmp(), tmp(), tmp()
                out += [f'{ind}{z} = zext i32 {t} to i64', f'{ind}{o} = or i64 {z}, {COLO_BASE}',
                        f'{ind}{cc} = icmp eq i32 {t}, 0', f'{ind}{s} = select i1 {cc}, i64 0, i64 {o}',
                        f'{ind}{res} = inttoptr i64 {s} to ptr']
                continue
            mm = _a_store.match(l)
            if mm:
                ind, vol, v, ptr = mm.groups()
                out.append(f'{ind}store {vol}i32 {word(ind, v, out)}, {ptr}'); continue
            if ('call ' in l) and fix_call(l, out, renames): continue
            out.append(l)
        if entry:
            at = 1 if out and re.match(r'^[-\w.$"]+:', out[0].strip()) else 0
            out[at:at] = entry
        if renames:
            def sub(s): return _a_tok.sub(lambda m: renames.get(m.group(0), m.group(0)), s)
            for k, l in enumerate(out):
                if l.startswith(RAW): continue
                r = _a_res.match(l)
                out[k] = l[:r.end()] + sub(l[r.end():]) if r else sub(l)
        return [l[1:] if l.startswith(RAW) else l for l in out]

    res, i = [], 0
    while i < len(lines):
        l = _a_inttoptr_const.sub(_a_const, lines[i]) if 'inttoptr (' in lines[i] else lines[i]
        if l.startswith('define '):
            j = i + 1
            while lines[j] != '}': j += 1
            body = [_a_inttoptr_const.sub(_a_const, x) if 'inttoptr (' in x else x for x in lines[i + 1:j]]
            if 'byval(' in l or 'sret(' in l: l = _a_attr_type.sub(lambda m: f'{m.group(1)}({_a_types(m.group(2))})', l)
            res.append(l); res += fix_body(l, body); res.append('}')
            i = j + 1; continue
        i += 1
        if l.startswith('target datalayout'): l = f'target datalayout = "{ARM64_LAYOUT}"'
        elif l.startswith('target triple'): l = f'target triple = "{ARM64_TRIPLE}"'
        elif l.startswith('attributes #'): l = _a_target_attr.sub('', l)
        elif re.match(r'^%' + NAMED + r' = type ', l): l = _a_types(l)
        elif l.startswith('@'):
            if not l.startswith('@llvm.') and 'getelementptr' in l: l = _a_fix_geps(l)
        elif l.startswith('declare ') and ('byval(' in l or 'sret(' in l):
            l = _a_attr_type.sub(lambda m: f'{m.group(1)}({_a_types(m.group(2))})', l)
        res.append(l)
    text = '\n'.join(res)
    if '@llvm.memcpy.p0.p0.i32(' in text and 'declare void @llvm.memcpy.p0.p0.i32(' not in text:
        text += '\ndeclare void @llvm.memcpy.p0.p0.i32(ptr, ptr, i32, i1)\n'
    if 'llvm.va_start.p0' in text and 'declare void @llvm.va_start.p0' not in text:
        text += '\ndeclare void @llvm.va_start.p0(ptr)\n'
    return text

if args.arm64:
    text = arm64(text)
if args.win64:
    text = re.sub(r'@(' + '|'.join(WIN_LIBCALL) + r')(?![-a-zA-Z$._0-9])', r'@colo_w_\1', text)
    # and the COMDAT of a definition of one (XD's C++ units each have MSL's inline sqrtf, linkonce_odr in its own
    # comdat: `comdat` alone names the function's, now $colo_w_sqrtf)
    text = re.sub(r'(?<![-a-zA-Z$._0-9])\$(' + '|'.join(WIN_LIBCALL) + r')(?![-a-zA-Z$._0-9])', r'$colo_w_\1', text)
    text = win64(text)
open(args.out, 'w').write(text)
if args.report:
    json.dump(report, open(args.report, 'w'), indent=0)
