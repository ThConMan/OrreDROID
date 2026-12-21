#!/usr/bin/env python3
"""XD: rewrite a mirror of the decomp (build/xd-game/mirror) by rules, for patches/series-xd. Not run by a build:
its result is saved as a series patch (tools/decomp_patch.py save), and the patch is what builds use.

XD is compiled with __MWERKS__ defined (tools/cflags.py), so the code is the code that matches the retail bytes.
Where that code is PowerPC assembly or a CodeWarrior-only construct, the decomp has nearly always written the same
thing for other compilers in the #else branch; COLO_XD (also defined) picks that branch instead:

  asm      a block whose CodeWarrior side holds inline assembly (asm { }, asm functions, nofralloc)
  bound    the declarations of variables at fixed addresses that have no other version: each becomes a macro for
           what is at that address (tools/befix.py turns a hardware register's into a host call)
  psq      the decomp's C versions of the paired-single loads and stores (game/psq.h), for the asm rule
  va       variadic arguments: CodeWarrior's va_list (a PowerPC register save area) becomes the host compiler's, as
           Colosseum's port does (port_include/crt/stdarg.h)

Run bound first: a block it leaves holding only macros is not one the asm rule changes.

  xd_prep.py MIRROR RULE...      prints each block it changes
"""
import os, re, sys

ASM = re.compile(r'^\s*(asm\s*\{|(static\s+|inline\s+)*asm\s+[^;]*\)\s*\{?\s*$|nofralloc\b|asm\s*\(|\s*(lis|lwz|stw|psq_[ls]t?|mtspr|mfspr|blr)\b)', re.M)   # (not an asm prototype: `asm void f(...);`)


def blocks(lines):
    st = []
    for i, l in enumerate(lines):
        s = l.strip()
        if re.match(r'#\s*if', s): st.append(dict(start=i, els=None, cond=s, elif_=False))
        elif re.match(r'#\s*elif', s) and st:
            st[-1]['elif_'] = True
            if st[-1]['els'] is None: st[-1]['els'] = i
        elif re.match(r'#\s*else', s) and st:
            if st[-1]['els'] is None: st[-1]['els'] = i
        elif re.match(r'#\s*endif', s) and st:
            b = st.pop(); b['end'] = i
            yield b


BOUND = re.compile(r'^(\s*)(?:extern\s+|static\s+)*([A-Za-z_][\w\s\*]*?)\s*\b([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*'
                   r'(?:AT_ADDRESS\s*\((.+)\)|:\s*(0x[0-9A-Fa-f]+))\s*;\s*(//.*)?$')


def bound(line):
    m = BOUND.match(line)
    if not m: return None
    ind, typ, name, dims, a1, a2, _ = m.groups()
    if re.search(r'\b(return|case|goto)\b', typ) or typ.strip() in ('', 'else'): return None
    addr = a1 or a2
    if dims: return '%s#define %s ((%s*)(%s))' % (ind, name, typ.strip(), addr)
    return '%s#define %s (*(%s*)(%s))' % (ind, name, typ.strip(), addr)


def main():
    root, rules = sys.argv[1], set(sys.argv[2:])
    n = 0
    for top in ('src', 'include', 'extern'):
        for d, _, names in os.walk(os.path.join(root, top)):
            for name in sorted(names):
                if not name.endswith(('.c', '.cpp', '.h', '.hpp', '.inc')): continue
                p = os.path.join(d, name)
                L = open(p, encoding='utf-8', errors='surrogateescape').read().split('\n')
                changed = False
                if 'bound' in rules:
                    for i, l in enumerate(L):
                        if 'define AT_ADDRESS' in l: continue
                        r = bound(l)
                        if r:
                            L[i] = r; changed = True; n += 1
                            print('%s:%d  bound' % (os.path.relpath(p, root), i + 1))
                if 'va' in rules:
                    text = '\n'.join(L)
                    new = re.sub(r'typedef struct \{\s*char gpr;.*?\} __va_list\[1\];\s*typedef __va_list va_list;', 'typedef __builtin_va_list va_list;', text, flags=re.S)
                    new = re.sub(r'#define va_start\(ap, fmt\) \(\(void\)fmt, __builtin_va_info\(&ap\)\)', '#define va_start(ap, fmt) __builtin_va_start(ap, fmt)', new)
                    new = re.sub(r'#define va_arg\(ap, t\) \(\*\(\(t\*\)__va_arg\(ap, _var_arg_typeof\(t\)\)\)\)', '#define va_arg(ap, t) __builtin_va_arg(ap, t)', new)
                    new = re.sub(r'#define va_end\(ap\) \(void\)0', '#define va_end(ap) __builtin_va_end(ap)', new)
                    new = re.sub(r'(?m)^extern void __builtin_va_info\(va_list\*\);\n', '', new)
                    if new != text:
                        L = new.split('\n'); changed = True; n += 1
                        print('%s  va' % os.path.relpath(p, root))
                if 'psq' in rules:
                    for i, l in enumerate(L):
                        if re.fullmatch(r'#\s*ifndef\s+__MWERKS__', l.strip()) and (name == 'psq.h' or '<game/psq.h>' in L[i + 1]):
                            L[i] = '#if !defined(__MWERKS__) || defined(COLO_XD)'; changed = True; n += 1
                            print('%s:%d  psq' % (os.path.relpath(p, root), i + 1))
                for b in list(blocks(L)):
                    c = b['cond']
                    if b['elif_']: continue
                    if re.fullmatch(r'#\s*ifdef\s+__MWERKS__', c) or re.fullmatch(r'#\s*if\s+__MWERKS__', c) or re.fullmatch(r'#\s*if\s+defined\s*\(\s*__MWERKS__\s*\)', c):
                        neg = False
                    elif re.fullmatch(r'#\s*ifndef\s+__MWERKS__', c) or re.fullmatch(r'#\s*if\s+!\s*defined\s*\(\s*__MWERKS__\s*\)', c):
                        neg = True
                    else:
                        continue
                    first = L[b['start'] + 1:(b['els'] if b['els'] is not None else b['end'])]
                    second = L[b['els'] + 1:b['end']] if b['els'] is not None else []
                    cw = '\n'.join(second if neg else first)
                    why = [r for r, rx in (('asm', ASM),) if r in rules and rx.search(cw)]
                    if not why: continue
                    L[b['start']] = '#if !defined(__MWERKS__) || defined(COLO_XD)' if neg else '#if defined(__MWERKS__) && !defined(COLO_XD)'
                    changed = True; n += 1
                    print('%s:%d  %s' % (os.path.relpath(p, root), b['start'] + 1, ' '.join(why)))
                if changed: open(p, 'w', encoding='utf-8', errors='surrogateescape').write('\n'.join(L))
    print(n, 'blocks', file=sys.stderr)


if __name__ == '__main__':
    main()
