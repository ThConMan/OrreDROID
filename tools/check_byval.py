#!/usr/bin/env python3
"""Find calls that pass a small struct by value where the function's definition takes a pointer, and the reverse.

The console's compiler (PowerPC EABI) passes a struct argument as a pointer to a copy, whatever its size, so on the
console a prototype `f(GXColor)` and a definition `f(GXColor*)` agree. clang passes a small struct in registers
(x32: up to 16 bytes, coerced to integers), so the two no longer meet: the callee reads the struct's bytes as a
pointer. tools/check_calls.py can't see it (an i32 and a pointer are both 32 bits here). This reads what the units
compiled to (clang keeps value names: a struct passed by value is a `.coerce` value) and lists each disagreement.
It also lists each struct passed through a function's "..." (a byval pointer, an aggregate, or an integer of a size no
scalar has): there the callee reads a pointer with va_arg on the console, the struct's bytes here.

  check_byval.py             (in the environment of a build: source tools/env.sh)
"""
import collections, glob, json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game

DEF = re.compile(r'^define [^@]*@("?[-\w.$]+"?)\((.*)\)[^(]*\{$')
CALL = re.compile(r'call [^@]*@("?[-\w.$]+"?)\((.*)\)')
VCALL = re.compile(r'call \w+ \(([^()]*), \.\.\.\) @("?[-\w.$]+"?)\((.*)\)')
ODD = re.compile(r'^i(\d+)$')


def split_top(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch in '([{<': depth += 1
        elif ch in ')]}>': depth -= 1
        if ch == ',' and depth == 0: out.append(cur.strip()); cur = ''
        else: cur += ch
    if cur.strip(): out.append(cur.strip())
    return out


def main():
    defs = {}        # name -> [param classes]: 'p' pointer, 's' a struct by value (coerced), 'i' other
    calls = []       # (caller unit, callee, [arg classes])
    varstructs = collections.defaultdict(set)   # (callee, argument index) -> units passing a struct through "..."
    for path in glob.glob(os.path.join(game.B, 'obj', '**', '*.ll'), recursive=True):
        if path.endswith('.be.ll'): continue
        unit = os.path.relpath(path, os.path.join(game.B, 'obj'))
        coerce = set(); structvars = set()
        for line in open(path, errors='replace'):
            m = DEF.match(line)
            if m:
                ps = []
                for p in split_top(m.group(2)):
                    if not p: continue
                    t = p.split()[0]
                    ps.append('p' if t == 'ptr' and 'byval' not in p else 's' if '.coerce' in p or 'byval' in p else 'i')
                defs[m.group(1).strip('"')] = ps
                coerce = set(); structvars = set()
                continue
            m = re.match(r'^\s*(%[-\w.$]+) = load (i\d+|\[[^\]]*\]|\{[^}]*\}), ptr (%[-\w.$]*coerce[-\w.$]*)', line)
            if m: coerce.add(m.group(1))
            m = re.match(r'^\s*(%[-\w.$]+) = load (i\d+), ptr (%[-\w.$]+), align', line)
            if m and m.group(3) in structvars: coerce.add(m.group(1))   # a small struct loaded whole: passed by value
            m = re.match(r'^\s*(%[-\w.$]+) = alloca (%(?:struct|class|union)\.[-\w.$]+|%"(?:struct|class)\.[^"]+"), align', line)
            if m: structvars.add(m.group(1))
            m = re.match(r'^\s*(%[-\w.$]*coerce[-\w.$]*) = ', line)
            if m: coerce.add(m.group(1))
            m = CALL.search(line)
            if m and not line.lstrip().startswith('declare'):
                args = []
                for a in split_top(m.group(2)):
                    toks = a.split()
                    if not toks: continue
                    val = toks[-1]
                    args.append('s' if (val in coerce or 'byval' in a) else 'p' if toks[0] == 'ptr' else 'i')
                calls.append((unit, m.group(1).strip('"'), args))
            m = VCALL.search(line)
            if m:
                fixed = len(split_top(m.group(1)))
                for i, a in enumerate(split_top(m.group(3))[fixed:]):
                    toks = a.split(); t = toks[0] if toks else ''
                    o = ODD.match(t)
                    if 'byval' in a or t[:1] in '{[' or (o and int(o.group(1)) not in (1, 8, 16, 32, 64)) or (toks and toks[-1] in coerce):
                        varstructs[(m.group(2).strip('"'), fixed + i)].add(unit)
    found = collections.defaultdict(set)
    for unit, callee, args in calls:
        ps = defs.get(callee)
        if not ps: continue
        for i, (a, p) in enumerate(zip(args, ps)):
            if (a == 's' and p == 'p') or (a == 'p' and p == 's'):
                found[(callee, i, 'struct passed, pointer taken' if a == 's' else 'pointer passed, struct taken')].add(unit)
    for (callee, i, kind), units in sorted(found.items()):
        print('%s argument %d: %s, in %s' % (callee, i + 1, kind, ', '.join(sorted(units))))
    for (callee, i), units in sorted(varstructs.items()):
        print('%s argument %d: struct passed through "...", in %s' % (callee, i + 1, ', '.join(sorted(units))))
    print(len(found) + len(varstructs), 'disagreements')


if __name__ == '__main__':
    main()
