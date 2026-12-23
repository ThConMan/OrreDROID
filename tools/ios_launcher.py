#!/usr/bin/env python3
"""Gather Orre Launcher for the iPhone app: what it runs (ios/launcher), its own files, and the files of the games it reads.

  ios_launcher.py LAUNCHER OUT GAME=BINARY[|SOURCE] ...
    LAUNCHER   a checkout of orre-launcher at the release below, with its `three` installed
    GAME       colosseum or xd; BINARY is its code's path below the app's folder; SOURCE the port's checkout (this one)
"""
import hashlib, json, os, re, shutil, subprocess, sys
P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAUNCHER_COMMIT = '720e5f2'   # what Orre's Beta was on 2026-12-22, after v0.7.1
# the game this port is made from, as Beta names it (online rooms tell a Beta game from a Stable one by the name)
GAME_COMMIT, GAME_DAY = '1e85cd329d779731e1721996e57f2ca36ecd7a20', '2026.12.23'
DECOMP = {'colosseum': 'pkmn-colosseum', 'xd': 'pkmn-xd'}
# every file of a game's source the launcher opens or looks for (src/port.js, src/main.js)
FILES = ['build.sh', 'run.sh', 'tools/befix.py', 'host/colo.h', 'host/language.c', 'host/saveslots.c', 'host/packcries.c', 'host/packlooks.c',
         'host/randomizer.c', 'host/xd/cries.c', 'tools/pbr2pkx/cries.py', 'tools/pbr2pkx/make_models.py', 'tools/pbr2pkx/remade.json']


# The What's new page with this app's releases on it (ios/launcher/whatsnew.js): their names, whose the first column is, and
# no opening by itself after an update (its button has a dot)
PAGE = [("entry.beta ? 'Beta' : `v${entry.release.version}`)", "entry.beta ? 'Beta' : entry.release.name || `v${entry.release.version}`)"),
        ("entry.beta ? 'Beta' : `v${release.version}`;", "entry.beta ? 'Beta' : release.name || `v${release.version}`;"),
        ("[['Launcher', launcherLines], ['Game', gameLines]]", "[[release?.from || 'Launcher', launcherLines], [release?.from ? 'Games' : 'Game', gameLines]]"),
        ("'Launcher and game updates'", "'App and game updates'"),
        ("      if (current?.active || page !== 'play' || [...document", "      return;\n      if (current?.active || page !== 'play' || [...document")]


def whats_new(out):
    now = re.search(r'"--version-name", "([^"]+)"', open(P + '/tools/android_apk.py').read())[1]
    newest = json.load(open(P + '/whats-new.json', encoding='utf-8'))['releases'][0]
    if newest['version'] != now: raise SystemExit('whats-new.json is at %s and the app is %s: write what is new first' % (newest['version'], now))
    shutil.copy(P + '/whats-new.json', out + '/phone/')
    text = open(out + '/launcher/src/renderer.js', encoding='utf-8', newline='').read()
    for old, new in PAGE:
        if old not in text: raise SystemExit("the launcher's What's new page has changed: %s" % old)
        text = text.replace(old, new)
    open(out + '/launcher/src/renderer.js', 'w', encoding='utf-8', newline='').write(text)


def main():
    launcher, out, games = sys.argv[1], sys.argv[2], sys.argv[3:]
    at = subprocess.check_output(['git', '-C', launcher, 'rev-parse', 'HEAD'], text=True).strip()
    if not at.startswith(LAUNCHER_COMMIT): raise SystemExit('the launcher is at %s, not %s' % (at[:7], LAUNCHER_COMMIT))
    if subprocess.check_output(['git', '-C', launcher, 'status', '--porcelain', '--untracked-files=no'], text=True).strip(): raise SystemExit('the launcher has changes')
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(P + '/ios/launcher', out + '/phone', ignore=shutil.ignore_patterns('package-lock.json', 'test'))
    shutil.copytree(launcher + '/src', out + '/launcher/src')
    whats_new(out)
    for name in ('package.json', 'changelog.json', 'LICENSE'): shutil.copy(launcher + '/' + name, out + '/launcher/')
    # the pages' 3D library, and the scripts' lists (the converters themselves need Python)
    three = launcher + '/node_modules/three'
    for name in ('build/three.module.js', 'build/three.core.js', 'LICENSE', 'package.json'):
        if not os.path.exists(three + '/' + name): continue
        os.makedirs(os.path.dirname('%s/launcher/node_modules/three/%s' % (out, name)), exist_ok=True)
        shutil.copy(three + '/' + name, '%s/launcher/node_modules/three/%s' % (out, name))
    os.makedirs(out + '/launcher/scripts/3ds2pkx', exist_ok=True)
    shutil.copy(launcher + '/scripts/3ds2pkx/remade.json', out + '/launcher/scripts/3ds2pkx/')
    for name in ('port-launcher.patch', 'port-launcher-libc.patch'): shutil.copy(launcher + '/scripts/' + name, out + '/launcher/scripts/')
    listed, digest = {}, hashlib.sha256()
    for each in games:
        game, _, rest = each.partition('=')
        binary, _, source = rest.partition('|')
        root = '%s/games/%s' % (out, game)
        for name in FILES:
            if not os.path.exists('%s/%s' % (source or P, name)): continue
            os.makedirs(os.path.dirname('%s/%s' % (root, name)), exist_ok=True)
            data = open('%s/%s' % (source or P, name), 'rb').read()
            open('%s/%s' % (root, name), 'wb').write(data)
            digest.update(name.encode() + data)
        os.makedirs('%s/deps/%s' % (root, DECOMP[game]), exist_ok=True)
        open('%s/deps/%s/configure.py' % (root, DECOMP[game]), 'w').write('# OrreiOS comes with the game built in\n')
        listed[game] = {'binary': binary, 'commit': GAME_COMMIT, 'version': '%s-beta.%s%s' % (GAME_DAY, GAME_COMMIT[:7], '.xd' if game == 'xd' else '')}
    digest.update((LAUNCHER_COMMIT + GAME_COMMIT).encode())
    json.dump({'stamp': digest.hexdigest()[:16], 'games': listed}, open(out + '/games/games.json', 'w'), indent=1)
    print('launcher: %d files, %.1f MB' % (sum(len(f) for _, _, f in os.walk(out)), sum(os.path.getsize(os.path.join(d, n)) for d, _, f in os.walk(out) for n in f) / 1e6))


if __name__ == '__main__': main()
