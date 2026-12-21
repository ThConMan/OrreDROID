#!/usr/bin/env python3
"""Move patches/series onto a new decomp commit, when a change to the decomp touches lines a series patch has as context.

  rebase_series.py OLD NEW [SUBS]    OLD, NEW: commits of the decomp (DECOMP), which must be a git clone

For every file that differs between them, each series patch's change to it is carried over with a three-way merge, and
that file's part of the patch is rewritten. Nothing else in the patch changes. Where the decomp and a patch change the same
line, the patch's side is taken with the replacements of SUBS made in it (lines of old TAB new). Any other conflict stops
it, and nothing is written.
The frozen patches/pkmn-colosseum-port.patch must already apply to NEW, as it is generated and isn't touched here."""
import glob, os, re, subprocess, sys, tempfile

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
D = os.environ['DECOMP']
PATCH = P + '/patches/pkmn-colosseum-port.patch'


def order(path):
    """as decomp_patch.py applies them: by number, then name"""
    name = os.path.basename(path)
    digits = name[:len(name) - len(name.lstrip('0123456789'))]
    return (int(digits) if digits else -1, name)


def run(*cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)


def tree(commit, dest):
    os.makedirs(dest)
    a = subprocess.Popen(['git', '-C', D, 'archive', commit, 'src', 'include'], stdout=subprocess.PIPE)
    subprocess.check_call(['tar', '-x', '-C', dest], stdin=a.stdout)
    a.wait()
    apply_patch(dest, PATCH)


def apply_patch(dest, patch):
    r = run('patch', '-p1', '-s', '-F0', '--binary', '--no-backup-if-mismatch', '-d', dest, '-i', patch)
    if r.returncode: raise SystemExit('%s does not apply:\n%s' % (os.path.basename(patch), r.stdout.decode(errors='replace')[-800:]))


def read(path):
    if not os.path.exists(path): return None
    with open(path, 'rb') as f: return f.read()


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f: f.write(data)


def sections(text):
    """the top of a patch, and each file's part as (name, text)"""
    at = [m.start() for m in re.finditer(rb'^diff --git ', text, re.M)]
    parts = []
    for i, s in enumerate(at):
        part = text[s:at[i + 1] if i + 1 < len(at) else len(text)]
        parts.append((re.match(rb'diff --git a/(\S+)', part).group(1).decode(), part))
    return text[:at[0]] if at else text, parts


def merge(mine, base, theirs, work):
    """theirs' change from base, made to mine"""
    names = [work + '/m', work + '/b', work + '/t']
    for n, d in zip(names, (mine, base, theirs)): write(n, d)
    r = run('git', 'merge-file', '-q', *names)
    return read(names[0]), r.returncode


def resolve(text, subs):
    def theirs(m):
        side = m.group(1)
        for old, new in subs: side = side.replace(old, new)
        return side
    return re.sub(rb'^<<<<<<< [^\n]*\n.*?^=======\n(.*?)^>>>>>>> [^\n]*\n', theirs, text, flags=re.M | re.S)


def part_for(name, before, after, work):
    write(work + '/x', before); write(work + '/y', after)
    d = run('diff', '-a', '-u', '--label', 'a/' + name, '--label', 'b/' + name, work + '/x', work + '/y').stdout
    return b'diff --git a/%s b/%s\n' % (name.encode(), name.encode()) + d if d else b''


def main():
    old, new = sys.argv[1:3]
    subs = [tuple(l.encode().split(b'\t')) for l in open(sys.argv[3]).read().splitlines() if l.strip()] if len(sys.argv) > 3 else []
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as t:
        a, b, w = t + '/a', t + '/b', t + '/w'
        os.makedirs(w)
        tree(old, a); tree(new, b)
        changed = run('diff', '-rq', a, b).stdout.decode(errors='replace')
        files = sorted(re.findall(r'^Files \S+?/a/(\S+) and', changed, re.M))
        print('files that differ:', len(files))
        out, bad = {}, 0
        for path in sorted(glob.glob(P + '/patches/series/*.patch'), key=order):
            text = read(path)
            top, parts = sections(text)
            touched = [n for n, _ in parts if n in files]
            prev = {n: read(a + '/' + n) for n in touched}
            apply_patch(a, path)
            if not touched: continue
            new_parts = dict(parts)
            for n in touched:
                merged, conflicts = merge(read(b + '/' + n), prev[n], read(a + '/' + n), w)
                if conflicts and subs:
                    merged = resolve(merged, subs)
                    conflicts = merged.count(b'<<<<<<< ')
                if conflicts:
                    print('conflict: %s in %s (%d)' % (n, os.path.basename(path), conflicts))
                    print(read(w + '/m').decode('latin-1').split('<<<<<<<')[1][:600])
                    bad += 1
                    continue
                new_parts[n] = part_for(n, read(b + '/' + n), merged, w)
                write(b + '/' + n, merged)
            out[path] = top + b''.join(new_parts[n] for n, _ in parts)
            print('%s: %d files' % (os.path.basename(path), len(touched)))
        if bad: raise SystemExit('%d conflicts: nothing written' % bad)
        for path, text in out.items(): write(path, text)


if __name__ == '__main__':
    main()
