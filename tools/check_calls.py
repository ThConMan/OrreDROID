#!/usr/bin/env python3
"""Check every call in the game against every definition, across units, and fail the build on one that disagrees.

C can't: each unit has its own declarations, the decomp's are often K&R, and the original compiler only needed the
registers to line up. A call that leaves out an argument still links here, with whatever the register holds. So this
reads what the units compiled to, and asks of each call of a game function:

  args     does it pass as many arguments as the definition takes? (for a function of the host, as the fullest
           declaration of it in any unit)
  float    does it pass a float where the definition takes one? (a call through a K&R declaration passes a double)
  order    are its arguments in the definition's order? Integers and floats go in separate registers on the console and in
           System V, so another order works there, but not with the Microsoft convention, where position is everything
  value    does it use a result from a function that gives none?
  narrow   does it read fewer bits of a result than the definition gives, and then widen them?
  variadic is a function defined with `...` called from another unit, and missing from tools/befix.py's VARIADIC? On
           Windows that unit calls it with the Microsoft convention, while the function reads its arguments the System V
           way (clang wrote its va_arg code for that): the arguments land in the wrong registers
  widen    does it read more bits of a result than the definition gives? A u8, s8, u16 or s16 result fills only the low
           bits of the register here: on x86 (Linux and Windows) the callee leaves the rest as they were, whatever its
           definition's zeroext or signext says, so a unit that declares it s32, u32 or a pointer reads garbage above
           them. (The console's callee extends it, and so does arm64's.) A bool fills its whole byte. A use that keeps
           only the bits the definition gives (a trunc, or an and with a mask that fits) is not a read of the rest

An error is fixed in the source: docs/DEVELOPMENT.md says where. tools/check_calls_allow.txt lists what has been
looked at and left: CALLER CALLEE KIND, with a comment saying why. Nothing here changes what is built.
  check_calls.py [--list]   --list shows everything allowed that still happens, and counts the rest
"""
import ast, collections, json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
OBJ = game.B + '/obj'
ALLOW = P + '/tools/check_calls_allow.txt'

DEFINE = re.compile(r'^define ((?:[\w()"]+ )*?)((?:(?:noundef|zeroext|signext|noalias|nonnull) )*)(void|i\d+|ptr|float|double|\{[^}]*\}|<[^>]*>|%[\w.]+) @([-\w.$"]+)\((.*)\)[^(]*\{$')
DECLARE = re.compile(r'^declare (?:[\w()"]+ )*?(void|i\d+|ptr|float|double) @([-\w.$"]+)\((.*)\)')
CALL = re.compile(r'^\s*(?:(%[-\w.$]+) = )?(?:tail |notail )?call (?:win64cc )?(.*?)@([-\w.$]+)\((.*)$')
FLOATS = ('float', 'double')


def split_top(text):
    parts, depth, cur = [], 0, ''
    for ch in text:
        if ch in '([{<': depth += 1
        elif ch in ')]}>': depth -= 1
        if ch == ',' and depth == 0: parts.append(cur); cur = ''
        else: cur += ch
    if cur.strip(): parts.append(cur)
    return [p.strip() for p in parts]


def base(name): return re.sub(r'__c\d+$', '', name)


def units():
    """In link order. With duplicate definitions the first object wins, so the first definition read is the one that runs;
    in the order of the file system, the same source could pass on one machine and fail on another."""
    seen = set()
    for obj in json.load(open(game.B + '/game_objs.json')):
        path = obj[:-2] + '.be.ll'
        if os.path.exists(path):
            seen.add(path.replace(os.sep, '/'))
            yield path
    rest = []
    for folder, _, names in os.walk(OBJ):
        rest += [os.path.join(folder, name) for name in names if name.endswith('.be.ll')]
    for path in sorted(rest):
        if path.replace(os.sep, '/') not in seen: yield path


def variadic():
    """tools/befix.py's VARIADIC: the functions defined with `...` whose callers in other units keep System V on Windows"""
    for node in ast.parse(open(P + '/tools/befix.py').read()).body:
        if isinstance(node, ast.Assign) and [getattr(t, 'id', None) for t in node.targets] == ['VARIADIC']:
            return set(ast.literal_eval(node.value))
    raise SystemExit('check_calls.py: no VARIADIC in tools/befix.py')


def read():
    defs, decls, calls, where = {}, {}, [], {}
    for path in units():
        with open(path, errors='replace') as f: lines = f.read().split('\n')
        caller, start = None, 0
        for i, l in enumerate(lines):
            if l.startswith('define '):
                m = DEFINE.match(l)
                if m:
                    caller, start = m.group(4), i
                    if 'internal' not in m.group(1) and 'private' not in m.group(1):
                        params = [p.split()[0] for p in split_top(m.group(5))]
                        defs.setdefault(m.group(4), (m.group(3), params))
                        where.setdefault(m.group(4), path)
            elif l.startswith('declare '):
                m = DECLARE.match(l)
                if m and not m.group(2).startswith(('llvm.', 'colo_')):
                    ps = [p.split()[0] for p in split_top(m.group(3)) if p.strip() != '...']
                    n = base(m.group(2))
                    if len(ps) > len(decls.get(n, ())): decls[n] = ps
            elif ' call ' in l:
                m = CALL.match(l)
                if not m or m.group(3).startswith('llvm.'): continue
                rest, depth, k = m.group(4), 1, 0
                while k < len(rest) and depth:
                    depth += {'(': 1, ')': -1}.get(rest[k], 0); k += 1
                args = [a.split()[0] for a in split_top(rest[:k - 1])]
                pre = re.sub(r'\([^()]*\)\s*$', '', m.group(2).strip()).split()
                used, bits = False, 0
                if m.group(1):
                    # (arm64: befix.py moves every pointer a call returns into the game's window, %colo.aN;
                    # that is not a use, what is done with the moved pointer is)
                    use = re.compile(r'(?:' + re.escape(m.group(1)) + r')(?![-\w.$])')
                    j = i + 1
                    while j < len(lines) and not lines[j].startswith('}'):
                        if use.search(lines[j]):
                            moved = re.match(r'\s*(%colo\.a\d+) = ', lines[j])
                            if not moved:
                                used = True
                                bits = max(bits, reads(lines[j], m.group(1)))
                            else:
                                use = re.compile(use.pattern[:-len(r')(?![-\w.$])')] + '|' + re.escape(moved.group(1)) + r')(?![-\w.$])')
                        j += 1
                calls.append((caller, base(m.group(3)), args, pre[-1] if pre else 'void', used, bits, path))
    return defs, decls, calls, where


def kind(t): return 'f' if t in FLOATS else 'i'


WIDTH = {'i1': 8, 'i8': 8, 'i16': 16, 'i32': 32, 'i64': 64, 'ptr': 64}


def reads(line, value):
    """how many low bits of a call's result a line that uses it reads: a trunc reads as many as it keeps, an and with a
    constant as many as the mask holds, anything else all of them"""
    v = re.escape(value) + r'(?![-\w.$])'
    t = re.match(r'\s*%[-\w.$]+ = trunc (?:nuw |nsw )*i\d+ ' + v + r' to i(\d+)', line)
    if t: return int(t.group(1))
    a = re.match(r'\s*%[-\w.$]+ = and i\d+ (?:' + v + r', (\d+)|(\d+), ' + v + r')\s*$', line)
    if a: return int(a.group(1) or a.group(2)).bit_length()
    return 64


def check():
    defs, decls, calls, where = read()
    va = variadic()
    allow, why = set(), {}
    if os.path.exists(ALLOW):
        for l in open(ALLOW):
            w = l.split('#')[0].split()
            if len(w) == 3: allow.add(tuple(w))
    found = collections.Counter()
    for caller, callee, args, ret, used, bits, path in calls:
        d = defs.get(callee)
        if d is None:
            want = decls.get(callee)
            if want and len(args) < len(want): found[(caller, callee, 'args')] += 1
            if want and [kind(a) for a in args[:len(want)]] != [kind(p) for p in want[:len(args)]]: found[(caller, callee, 'order')] += 1
            for a, p in zip(args, want or ()):
                if a in FLOATS and p in FLOATS and a != p: found[(caller, callee, 'float')] += 1
            continue
        dret, params = d
        if '...' in params:
            if callee not in va and where.get(callee) != path: found[(caller, callee, 'variadic')] += 1
            continue
        if len(args) < len(params): found[(caller, callee, 'args')] += 1
        for a, p in zip(args, params):
            if a in FLOATS and p in FLOATS and a != p: found[(caller, callee, 'float')] += 1
        if [kind(a) for a in args[:len(params)]] != [kind(p) for p in params[:len(args)]]: found[(caller, callee, 'order')] += 1
        if used and ret != 'void' and dret == 'void': found[(caller, callee, 'value')] += 1
        if ret in ('i8', 'i16') and dret in ('i32', 'ptr'): found[(caller, callee, 'narrow')] += 1
        if dret in ('i1', 'i8', 'i16') and ret in WIDTH and WIDTH[ret] > WIDTH[dret] and bits > WIDTH[dret]:
            found[(caller, callee, 'widen')] += 1
    return found, allow


def main():
    found, allow = check()
    bad = sorted(k for k in found if k not in allow)
    if '--list' in sys.argv:
        print(collections.Counter(k[2] for k in found))
        for k in sorted(found):
            if k in allow: print('allowed: %s %s %s' % k)
        for k in sorted(allow - set(found)): print('no longer happens here: %s %s %s' % k)
    for k in bad[:60]: print('%s calls %s: %s (%d)' % (k[0], k[1], k[2], found[k]))
    if bad:
        print('check_calls.py: %d calls disagree with the definition. docs/DEVELOPMENT.md says where the fix goes.' % len(bad))
        return 1
    print('check_calls.py: every call agrees with its definition (%d allowed)' % len(allow))
    return 0


if __name__ == '__main__':
    sys.exit(main())
