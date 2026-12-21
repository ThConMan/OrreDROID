#!/usr/bin/env python3
"""A cache of what game units compile to, for builds in another folder or of another version.

COLO_UNIT_CACHE names its folder; without it nothing here does anything. An entry's key is a hash of everything
its result depends on, never of a timestamp or a path:
* a unit's IR: the unit as preprocessed (so every header it reads counts), its flags, the symbols befix.py reads,
  and the tool id;
* an object: its rewritten IR and the tool id;
The tool id is the compiler's version, the system targeted and the scripts that write that kind of result, so a
change to one kind keeps the others. cc_unit.py only runs those scripts: the flags it gives them are in the keys.
Compiled results name no path of the build (cflags.py maps them away), so they hold in any folder. Anything that
goes wrong here counts as a miss: the build then compiles as it would have.
  unit_cache.py id                 write build/tool-id
"""
import hashlib, os, shlex, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game

P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
DIR = os.environ.get('COLO_UNIT_CACHE')
ID_FILE = game.B + '/tool-id'
STATS = game.B + '/unit-cache.log'
TOOLS = {'ir': ('befix', 'cflags'), 'obj': ('coffasm', 'fix32s')}
FORMAT = 2   # how entries are kept: raise it when that changes


def digest(*parts):
    h = hashlib.sha256()
    for part in parts:
        b = part if isinstance(part, bytes) else str(part).encode()
        h.update(len(b).to_bytes(8, 'little'))
        h.update(b)
    return h.hexdigest()


def read(path):
    try:
        with open(path, 'rb') as f: return f.read()
    except OSError:
        return b''


def tool_id(stage):
    return digest(FORMAT, stage, read(ID_FILE), *[read('%s/tools/%s.py' % (P, name)) for name in TOOLS[stage]])


def entry(key, suffix): return os.path.join(DIR, key[:2], key + suffix)


def count(hit):
    try:
        with open(STATS, 'ab') as f: f.write(b'h' if hit else b'm')
    except OSError:
        pass


def fetch(key, pairs):
    """pairs: (suffix, destination), all or none. True when the files are in place."""
    try:
        for suffix, _ in pairs:
            if not os.path.isfile(entry(key, suffix)): return False
        for suffix, dest in pairs:
            data = read(entry(key, suffix))
            with open(dest + '.fetch', 'wb') as f: f.write(data)
            os.replace(dest + '.fetch', dest)
            os.utime(entry(key, suffix))   # the launcher removes what was used longest ago
        return True
    except OSError:
        return False


def store(key, pairs):
    """written beside its place and renamed in, so a reader never sees half a file"""
    try:
        os.makedirs(os.path.dirname(entry(key, '')), exist_ok=True)
        for suffix, source in pairs:
            temporary = '%s.%d.tmp' % (entry(key, suffix), os.getpid())
            with open(temporary, 'wb') as f: f.write(read(source))
            os.replace(temporary, entry(key, suffix))
    except OSError:
        pass


def write_id():
    clang = shlex.split(os.environ.get('COLO_CLANG', 'clang'), posix=True)
    version = subprocess.run(clang + ['--version'], capture_output=True).stdout
    # the first line names the compiler: the rest is where this copy of it is
    text = digest(version.split(b'\n')[0], os.environ.get('COLO_TARGET') or sys.platform).encode()
    if read(ID_FILE) != text:
        with open(ID_FILE, 'wb') as f: f.write(text)


if __name__ == '__main__':
    command = sys.argv[1]
    if command == 'id': write_id()
