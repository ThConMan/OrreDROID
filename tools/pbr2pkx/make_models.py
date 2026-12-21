"""Battle Revolution models for the launcher: everything from the player's disc to a folder for each Pokémon.

usage: make_models.py DISC WORK NUMBER...

DISC is the player's own Pokémon Battle Revolution disc image (RVZ, ISO, WBFS: whatever nodtool reads). WORK is the
launcher's folder for it, where this keeps:
  tools/     nodtool, downloaded (downloads.json pins it and its SHA-256 for each system)
  addon/     StarsMmd's Blender-Addon-Gamecube-Models at the commit downloads.json pins, downloaded and checked
  files/     the disc's files these need (its species data and text, menu icons, each Pokémon's models, and in
             cries/ each one's cry stream), taken from a whole extraction that is then let go
  models/N/  each Pokémon's pokemon.json, model.pkx, model-shiny.pkx, icons and cry.wav (make_pack.py --by-number)
PBR2PKX_GAMECUBE_DISC (the player's Colosseum or XD disc) is passed on to make_pack.py, which no longer needs it.
Each step is skipped when what it makes is there already, so running it again only makes what's missing. It prints a
few lines for each Pokémon it finishes ("#387 TURTWIG: ...", then "Made 1 of 107 Pokémon"): the launcher's progress bar
reads these, and its "Downloading the model tools", "Preparing the model tools", "Reading your Battle Revolution disc"
and "Making models for N Pokémon" lines.
"""
import hashlib
import json
import os
import platform
import shutil
import stat
import subprocess
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cries as cries_lib   # noqa: E402
KEEP = ('common.fsys', 'mes_common.fsys', 'menu_face.fsys', 'menu_pokemon.fsys')


def say(text):
    print(text, flush=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def download(url, digest, out):
    if os.path.exists(out) and sha256(out) == digest:
        return
    say('Downloading the model tools: %s' % url)
    part = out + '.part'
    with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'colosseum-launcher-pbr2pkx'}), timeout=60) as response, open(part, 'wb') as f:
        shutil.copyfileobj(response, f)
    if sha256(part) != digest:
        os.remove(part)
        raise SystemExit('%s isn\'t the file it should be (its SHA-256 differs). Try again later, or report it.' % url)
    os.replace(part, out)


def system_key():
    machine = platform.machine().lower()
    arch = 'arm64' if machine in ('arm64', 'aarch64') else 'x64'
    system = 'win32' if sys.platform.startswith(('win', 'msys', 'cygwin')) else 'darwin' if sys.platform == 'darwin' else 'linux'
    return '%s-%s' % (system, arch)


def nodtool(pins, work):
    entry = pins['nodtool'].get(system_key())
    if not entry:
        raise SystemExit('nodtool has no build for this system (%s).' % system_key())
    tools = os.path.join(work, 'tools')
    os.makedirs(tools, exist_ok=True)
    path = os.path.join(tools, 'nodtool.exe' if system_key().startswith('win32') else 'nodtool')
    download(entry['url'], entry['sha256'], path)
    os.chmod(path, os.stat(path).st_mode | stat.S_IXUSR)
    return path


def addon(pins, work):
    pin = pins['addon']
    target = os.path.join(work, 'addon')
    stamp = os.path.join(target, '.commit')
    if os.path.exists(stamp) and open(stamp).read().strip() == pin['commit']:
        return target
    archive = os.path.join(work, 'addon.tar.gz')
    download(pin['url'], pin['sha256'], archive)
    say('Preparing the model tools: StarsMmd\'s Blender-Addon-Gamecube-Models')
    if os.path.exists(target):
        shutil.rmtree(target)
    unpack = target + '.part'
    if os.path.exists(unpack):
        shutil.rmtree(unpack)
    with tarfile.open(archive) as tar:
        members = [m for m in tar.getmembers() if m.isfile() or m.isdir()]
        for m in members:
            parts = m.name.split('/', 1)
            if len(parts) < 2 or not parts[1] or parts[1].startswith('/') or '..' in parts[1].split('/'):
                continue
            m.name = parts[1]
            tar.extract(m, unpack)
    os.replace(unpack, target)
    with open(stamp, 'w') as f:
        f.write(pin['commit'])
    os.remove(archive)
    return target


def files(tool, disc, work, numbers):
    folder = os.path.join(work, 'files')
    wanted = list(KEEP) + ['pkx_%03d.fsys' % n for n in numbers]
    cries = os.path.join(folder, 'cries')
    taken = os.path.join(cries, 'taken.txt')   # the numbers whose cries were looked for (one the disc hasn't is left out)
    try:
        looked = {int(n) for n in open(taken).read().split()}
    except (OSError, ValueError):
        looked = set()
    if all(os.path.exists(os.path.join(folder, name)) for name in wanted) and set(numbers) <= looked:
        return folder
    whole = os.path.join(work, 'extracting')
    if os.path.exists(whole):
        shutil.rmtree(whole)
    say('Reading your Battle Revolution disc')
    subprocess.run([tool, 'extract', '-q', disc, whole], check=True)
    source = os.path.join(whole, 'files')
    if not os.path.exists(os.path.join(source, 'common.fsys')) or not os.path.exists(os.path.join(source, 'mes_common.fsys')):
        shutil.rmtree(whole)
        raise SystemExit('That disc isn\'t Pokémon Battle Revolution.')
    os.makedirs(folder, exist_ok=True)
    for name in wanted:
        src = os.path.join(source, name)
        if os.path.exists(src):
            os.replace(src, os.path.join(folder, name))
    os.makedirs(cries, exist_ok=True)
    for n in numbers:
        stream = cries_lib.stream_path(source, n)
        if stream:
            os.replace(stream, os.path.join(cries, '%d.brstm' % n))
    with open(taken, 'w') as f:
        f.write(' '.join(str(n) for n in sorted(set(numbers) | looked)) + '\n')
    shutil.rmtree(whole)
    return folder


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    disc, work, numbers = sys.argv[1], sys.argv[2], [int(n) for n in sys.argv[3:]]
    os.makedirs(work, exist_ok=True)
    pins = json.load(open(os.path.join(HERE, 'downloads.json')))
    tool = nodtool(pins, work)
    os.environ['GAMECUBE_ADDON'] = addon(pins, work)
    source = files(tool, disc, work, numbers)
    say('Making models for %d Pokémon' % len(numbers))
    sys.argv = [sys.argv[0], '--by-number', '--keep', source, os.path.join(work, 'models'), 'Battle Revolution'] + [str(n) for n in numbers]
    sys.path.insert(0, HERE)
    import make_pack
    make_pack.main()
    say('Done')


if __name__ == '__main__':
    main()
