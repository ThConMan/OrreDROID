#!/usr/bin/env python3
"""Make the port's copy of the decomp sources (build/mirror) that clang can compile for the host.

The decomp is never modified. Each rule here is mechanical and keeps the code's meaning:

* `T name : ADDR;` (CodeWarrior's address-bound variables) becomes a macro that
  dereferences ADDR.
* CodeWarrior `asm` functions and `asm { }` blocks become calls to colo_asm_missing
  (host), unless tools/asm_c/<name>.c provides the function in C (then it is used).
* MSL's PowerPC va_list is replaced with the host's.
* When a unit declares a function or variable with conflicting types (CodeWarrior
  accepts this), the extra declaration is commented out: the definition, or the
  first declaration, wins. Done by compiling and reading clang's errors (--fix).

Usage: prep.py DECOMP MIRROR [--fix] [--only path...]
"""
import json, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D, M = sys.argv[1], sys.argv[2]
FIX = '--fix' in sys.argv
ONLY = sys.argv[sys.argv.index('--only') + 1:] if '--only' in sys.argv else None
ASM_C = os.path.join(P, 'tools', 'asm_c')

def copytree():
    for top in ('src', 'include'):
        for root, dirs, files in os.walk(os.path.join(D, top)):
            rel = os.path.relpath(root, D)
            os.makedirs(os.path.join(M, rel), exist_ok=True)
            for f in files:
                if f.endswith(('.c', '.h', '.cpp', '.hpp', '.inc')):
                    s, d = os.path.join(root, f), os.path.join(M, rel, f)
                    if not os.path.exists(d) or os.path.getmtime(d) < os.path.getmtime(s):
                        shutil.copy2(s, d)
    gi = os.path.join(D, 'build', 'GC6E01', 'include')
    if os.path.isdir(gi):
        for root, dirs, files in os.walk(gi):
            rel = os.path.relpath(root, gi)
            os.makedirs(os.path.join(M, 'geninclude', rel), exist_ok=True)
            for f in files:
                shutil.copy2(os.path.join(root, f), os.path.join(M, 'geninclude', rel, f))

ADDR_DECL = re.compile(r'^(\s*)(?:extern\s+)?((?:volatile\s+)?[A-Za-z_][A-Za-z0-9_ ]*?)\s*(\*?)\s*([A-Za-z_][A-Za-z0-9_]*)\s*(\[[^\]]*\])?\s*:\s*([^;:{}]+);\s*$')

asm_missing = []

def convert_asm_functions(text, path):
    """Replace `asm T f(args) { ... }` with a C stub (or tools/asm_c/f.c)."""
    out, i = [], 0
    lines = text.split('\n')
    n = len(lines)
    while i < n:
        l = lines[i]
        m = re.match(r'^(\s*)((?:static\s+|extern\s+|inline\s+)*)asm\s+(.*?)\b([A-Za-z_][A-Za-z0-9_]*)\s*\((.*)$', l)
        if m and not l.rstrip().endswith(';'):
            ind, quals, ret, name, rest = m.groups()
            # collect the full signature up to the opening brace
            sig = rest; j = i
            while '{' not in sig and j + 1 < n:
                j += 1; sig += ' ' + lines[j]
            params = sig[:sig.index('{')].strip()
            assert params.endswith(')'), (path, i, params)
            params = params[:-1]
            # find the end: a line that is exactly "}" (asm bodies are not nested)
            k = j
            depth = sig.count('{') - sig.count('}')
            while depth > 0 and k + 1 < n:
                k += 1
                depth += lines[k].count('{') - lines[k].count('}')
            params_c = re.sub(r'\bregister\s+', '', params)
            ret_c = re.sub(r'\bregister\s+', '', ret).strip() or 'void'
            impl = os.path.join(ASM_C, name + '.c')
            if os.path.exists(impl):
                out.append('/* port: %s in C (tools/asm_c/%s.c) */' % (name, name))
                out.append(open(impl).read().rstrip())
            else:
                asm_missing.append((path, name))
                body = 'colo_asm_missing("%s");' % name
                if ret_c != 'void':
                    body += ' return (%s)0;' % ret_c if '*' in ret_c or re.match(r'^(const\s+)?(unsigned\s+|signed\s+)?(u8|s8|u16|s16|u32|s32|u64|s64|f32|f64|int|long|short|char|float|double|BOOL|bool|size_t|uintptr_t)$', ret_c) else ' { static %s z; return z; }' % ret_c
                if params_c.strip() in ('', 'void'): params_c = ''
                out.append('%s%s%s %s(%s) { %s }' % (ind, quals.replace('inline', ''), ret_c, name, params_c, body))
            out += [''] * (k - i)  # keep line numbers
            i = k + 1
            continue
        out.append(l)
        i += 1
    return '\n'.join(out)

def convert_asm_blocks(text, path):
    """Replace statement-level `asm { ... }` / `asm("...")` blocks inside functions."""
    def blk(m):
        body = m.group(0)
        return 'colo_asm_missing("%s:block");' % os.path.basename(path) + '\n' * body.count('\n')
    text = re.sub(r'\b(?:__asm|asm)\s*\{[^{}]*\}', blk, text)
    text = re.sub(r'\b(?:__asm__|__asm|asm)\s*(?:volatile\s*|__volatile__\s*)?\(\s*"[^;]*?\)\s*;', lambda m: '/* port: inline asm */;' + '\n' * m.group(0).count('\n'), text)
    return text

# an offset comment may lead the field (`/* 0x00 */ u8 kind : 3;`): it moves after the ';'
BF = re.compile(r'^(\s*)((?:/\*.*?\*/\s*)*)((?:const\s+|volatile\s+)*(?:signed\s+|unsigned\s+)?(?:u8|s8|u16|s16|u32|s32|int|BOOL|bool|char|short|long|unsigned|signed|uint|vu8|vu16|vu32))\s+(\w*)\s*:\s*(\d+)\s*;(.*)$')
BF_BITS = {'u8': 8, 's8': 8, 'char': 8, 'vu8': 8, 'bool': 8, 'u16': 16, 's16': 16, 'short': 16, 'vu16': 16}

def bf_bits(ty):
    t = ty.split()[-1]
    return BF_BITS.get(t, 32)

def reverse_bitfields(text):
    """PowerPC allocates bit-fields from the most significant bit, the host from the least.
    Within each storage unit, declare the fields in reverse with the unused bits first, so the
    host puts each field where the console does (memory is big-endian, so the unit's value matches)."""
    lines = text.split('\n')
    out, i = [], 0
    while i < len(lines):
        m = BF.match(lines[i])
        if not m:
            out.append(lines[i]); i += 1; continue
        run = []
        while i < len(lines):
            m = BF.match(lines[i])
            if not m: break
            ind, cmt, ty, name, w, rest = m.groups()
            run.append((ind, ty, name, w, (' ' + cmt.strip() if cmt else '') + rest)); i += 1
        # split the run into storage units
        units, cur, used, ubits = [], [], 0, None
        for ind, ty, name, w, rest in run:
            w = int(w); b = bf_bits(ty)
            if cur and (b != ubits or used + w > ubits or w == 0):
                units.append((ubits, used, cur)); cur, used = [], 0
            if w == 0:
                continue
            ubits = b; cur.append((ind, ty, name, w, rest)); used += w
        if cur: units.append((ubits, used, cur))
        for ubits, used, fields in units:
            ind, ty = fields[0][0], fields[0][1]
            if used < ubits: out.append('%s%s : %d; /* port: bit-field order */' % (ind, ty, ubits - used))
            # a zero-width field ends clang's access unit after each unit: otherwise it reads a
            # run of u8 units as one i16/i32, which befix's byte swap would scramble
            for f in reversed(fields):
                bar = (' %s : 0;' % ty) if f is fields[0] else ''
                out.append('%s%s %s : %d;%s%s' % (f[0], f[1], f[2], f[3], bar, f[4]))
        # keep the line count: pad with empty lines
        added = sum(len(f[2]) + (1 if f[0] < f[1] else 0) for f in units)
        out += [''] * max(0, len(run) - added)
    return '\n'.join(out)

def transform(text, path):
    if re.search(r':\s*\d+\s*;', text):
        text = reverse_bitfields(text)
    lines = text.split('\n')
    for i, l in enumerate(lines):
        if ':' in l and ';' in l and '?' not in l and 'case ' not in l and '::' not in l:
            m = ADDR_DECL.match(l)
            if m and not re.search(r'\b(struct|union|enum|typedef|return|goto)\b', l) and re.search(r'0x|[A-Z_]{3,}', m.group(6)):
                ind, ty, star, name, arr, addr = m.groups()
                if '(' in ty: continue
                if arr:
                    lines[i] = '%s#define %s ((%s%s*)(%s))' % (ind, name, ty, star, addr.strip())
                else:
                    lines[i] = '%s#define %s (*(%s%s*)(%s))' % (ind, name, ty, star, addr.strip())
    text = '\n'.join(lines)
    if re.search(r'\basm\b', text):
        text = convert_asm_functions(text, path)
        text = convert_asm_blocks(text, path)
    return text

def port_overrides():
    # MSL's va_list -> the host's
    std = open(os.path.join(P, 'port_include', 'crt', 'stdarg.h')).read()
    open(os.path.join(M, 'include', 'crt', 'stdarg.h'), 'w').write(std)
    p = os.path.join(M, 'include', 'game', 'gs_log_format.h')
    if os.path.exists(p):
        s = open(p).read()
        s = re.sub(r'typedef struct \{\s*char gpr;.*?\} __va_list\[1\];\s*typedef __va_list va_list;', '#include "crt/stdarg.h"', s, flags=re.S)
        s = re.sub(r'#define va_start.*\n', '', s); s = re.sub(r'#define va_arg.*\n', '', s)
        open(p, 'w').write(s)

def all_files():
    for top in ('src', 'include'):
        for root, dirs, files in os.walk(os.path.join(M, top)):
            for f in files:
                if f.endswith(('.c', '.h', '.cpp', '.hpp', '.inc')):
                    yield os.path.join(root, f)

if __name__ == '__main__':
    os.makedirs(M, exist_ok=True)
    copytree()
    stamp = os.path.join(M, '.transformed')
    if not os.path.exists(stamp):
        for f in all_files():
            s = open(f, encoding='utf-8', errors='surrogateescape').read()
            t = transform(s, os.path.relpath(f, M))
            if t != s:
                open(f, 'w', encoding='utf-8', errors='surrogateescape').write(t)
        port_overrides()
        open(stamp, 'w').write('1')
        json.dump(asm_missing, open(os.path.join(M, 'asm_missing.json'), 'w'), indent=0)
        print('asm functions stubbed:', len(asm_missing))
