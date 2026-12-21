"""A Pokémon pack (the launcher's mods/pokemon/<pack>/<pokemon>/ folders) from Battle Revolution's files.

usage: make_pack.py [--by-number] [--keep] FILES OUT_DIR PACK_NAME NUMBER...

FILES is the extracted disc's files/ folder. Each National Pokédex NUMBER becomes a folder (named after the Pokémon, or
with --by-number its number, as the launcher keeps them) with:
  pokemon.json      PBR's stats, types, abilities, level-up moves, TM moves and level evolutions, for the moves and
                    abilities Colosseum has (they're numbered alike in both games); a Colosseum Pokémon of the same
                    first type and stage is its base, for what PBR doesn't say (its held items and the rest)
  model.pkx         its battle model, converted (convert.py)
  model-shiny.pkx   its shiny one
  model-form1.pkx, model-form1-shiny.pkx   the models of the form it changes into in battle, for the Pokémon of FORMS
                    (Cherrim's Sunshine Form)
  model-form1.pkx, model-form1-shiny.pkx, face-form1.png, face-form1-shiny.png   for Shellos and Gastrodon (SEA), the
                    East Sea's models and face: model.pkx and face.png are the West Sea's
  model-female.pkx, model-female-shiny.pkx   a female one's models, for the Pokémon of FEMALE (Pikachu's tail, Shinx's
                    mane, Hippowdon's colours: Battle Revolution's own, which the launcher gives a female one)
  face.png, face-shiny.png, body.png, body-shiny.png   its menu icons (each sheet has the normal one above the shiny)
  cry.wav           its cry (cries.py), when FILES has its stream: cries/N.brstm, or a whole extraction's sound/sound
  models-version.txt  the converter version that made its models: with --keep, models a newer version changed
                    (remade.json) are made again

PBR2PKX_GAMECUBE_DISC, where set, is the player's own Colosseum or XD disc (a plain ISO). Until version 18 the models'
fire, gas and sparkles came from it; now they are Battle Revolution's own (pbrfx.py), and it is passed on unused.
"""
import json
import os
import struct
import sys
import zlib


import convert
import cries
import pbrdata
from fsys import entries
from shared.gx_texture import decode_texture

# Shown with every Pokémon of the pack in the launcher's Pokédex (pack.json's credits)
CREDITS = ('StarsMmd: the models are written by his Blender-Addon-Gamecube-Models, and Battle Revolution\'s data is read '
           'with the layouts his GoD Tool documents. bgsamm: the .sdr model format, from his pbr-models-import-export.')
COLOSSEUM_MOVES = 354          # moves 1..354 are Ruby and Sapphire's, which Colosseum has
COLOSSEUM_ABILITIES = 76   # 77 is Cacophony in Ruby and Sapphire, Tangled Feet from Diamond and Pearl on
# A Colosseum Pokémon to start from, by first type and evolution stage (1, 2, 3).
BASES = {'Grass': ['Treecko', 'Grovyle', 'Sceptile'], 'Fire': ['Torchic', 'Combusken', 'Blaziken'],
         'Water': ['Mudkip', 'Marshtomp', 'Swampert'], 'Normal': ['Zigzagoon', 'Linoone', 'Linoone'],
         'Electric': ['Electrike', 'Manectric', 'Manectric'], 'Bug': ['Wurmple', 'Silcoon', 'Beautifly'],
         'Flying': ['Taillow', 'Swellow', 'Swellow'], 'Psychic': ['Ralts', 'Kirlia', 'Gardevoir'],
         'Rock': ['Aron', 'Lairon', 'Aggron'], 'Ground': ['Trapinch', 'Vibrava', 'Flygon'],
         'Ghost': ['Shuppet', 'Banette', 'Banette'], 'Ice': ['Snorunt', 'Glalie', 'Glalie'],
         'Dragon': ['Bagon', 'Shelgon', 'Salamence'], 'Dark': ['Poochyena', 'Mightyena', 'Mightyena'],
         'Steel': ['Beldum', 'Metang', 'Metagross'], 'Poison': ['Gulpin', 'Swalot', 'Swalot'],
         'Fighting': ['Makuhita', 'Hariyama', 'Hariyama']}
EVOLUTION_KINDS = {1: {'friendship': True}, 2: {'friendship': 'day'}, 3: {'friendship': 'night'}, 5: {'trade': True}}
# Pokémon whose battle form changes (the game swaps the model: host/gen4.c), and how many forms after the first the game
# uses: a pkx_N.fsys holds each form's model then its shiny one, the first form first. Cherrim: Overcast, then Sunshine.
FORMS = {421: 1}
# Shellos and Gastrodon: Battle Revolution's archive holds the East Sea's models first (the blue Shellos, the green
# Gastrodon) and the West Sea's after, but the species' icons (its row of face_rows) are the West Sea's, and the row after
# it the East Sea's. The West Sea is form 0 in the DS and 3DS games, so the plain model is the West Sea's (the archive's
# second pair), as its icons are, and the East Sea's is form 1 (model-form1, with face-form1.png), which the game gives a
# Pokémon by its personality (host/pokemonlook.c). Until version 28 the plain model was the East Sea's beside the West
# Sea's face.
SEA = frozenset((422, 423))
# Pokémon a female one of which has a model of its own (the Diamond and Pearl gender differences): its archive holds the
# male's model and its shiny one, then the female's and her shiny one.
FEMALE = frozenset((3, 12, 19, 20, 25, 26, 41, 42, 44, 45, 64, 65, 84, 85, 97, 111, 112, 118, 119, 123, 129, 130, 154,
                    165, 166, 178, 185, 186, 190, 194, 195, 198, 202, 203, 207, 208, 212, 214, 215, 217, 221, 224, 229,
                    232, 255, 256, 257, 267, 269, 272, 274, 275, 307, 308, 315, 316, 317, 322, 323, 332, 350, 369, 396,
                    397, 398, 399, 400, 401, 402, 403, 404, 405, 407, 415, 417, 418, 419, 424, 443, 444, 445, 449, 450,
                    453, 454, 456, 457, 459, 460, 461, 464, 465, 473))


def png(width, height, rgba):
    def chunk(kind, body):
        return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    rows = b''.join(b'\0' + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def icon_pngs(data):
    """A menu icon sheet (a texture as the .sdr's: palette and all) as two PNGs, the normal icon above the shiny."""
    width, height = struct.unpack_from('>HH', data, 0)
    fmt, pal_fmt = struct.unpack_from('>II', data, 8)
    import sdr
    gx = sdr.FORMATS[fmt]
    palette = None
    if gx in (8, 9, 10):
        pal_at = struct.unpack_from('>I', data, 0x48)[0]
        palette = type('Palette', (), {'raw_data': data[pal_at:], 'format': sdr.PALETTES[pal_fmt]})()
    image_at = struct.unpack_from('>I', data, 0x28)[0]
    rgba = decode_texture(data[image_at:], width, height, gx, palette)
    data, stride = bytes(rgba), width * 4
    rows = [data[y * stride:(y + 1) * stride] for y in range(height)][::-1]   # decode_texture's rows run bottom to top
    half = height // 2
    return [png(width, half, b''.join(part)) for part in (rows[:half], rows[half:half * 2])]


def stage_of(game, number):
    """1 for a Pokémon nothing evolves into, 2 for what one evolves into, 3 for the next."""
    parents = getattr(game, '_evo_parents', None)
    if parents is None:
        parents = {}
        for n in range(1, len(game.tables['evolutions'])):
            for i in range(7):
                method, _, into = struct.unpack_from('>HHH', game.tables['evolutions'][n], i * 6)
                if method and into:
                    parents[into] = n
        game._evo_parents = parents
    stage = 1
    while number in parents and stage < 3:
        number = parents[number]
        stage += 1
    return stage


def pokemon_json(game, number, folders):
    s = game.species(number)
    types = [t for t in s['types'] if t != '???']
    types = types[:1] if len(types) == 2 and types[0] == types[1] else types
    base = BASES.get(types[0], BASES['Normal'])[stage_of(game, number) - 1]
    gender = s['gender']
    spec = {
        'base': base,
        'name': s['name'][:10],
        'description': 'From Pokémon Battle Revolution, National Pokédex #%d.' % number,
        'types': types,
        'stats': {k: s['stats'][k] for k in ('hp', 'attack', 'defense', 'spAttack', 'spDefense', 'speed')},
        'evYield': s['evYield'],
        'catchRate': s['catchRate'],
        'baseExp': s['baseExp'],
        'baseFriendship': s['baseFriendship'],
        'growthRate': s['growthRate'],
        'gender': 'genderless' if gender == 255 else 100 if gender == 254 else 0 if gender == 0 else round((gender + 1) / 2.56, 1),
        'height': s['height'],
        'weight': s['weight'],
        'moves': [[level, move] for level, move, _ in s['moves'] if move <= COLOSSEUM_MOVES][:20],
        'tmMoves': sorted({move for _, move, _ in s['tms'] if move <= COLOSSEUM_MOVES}),
    }
    abilities = [a for a in struct.unpack_from('BB', game.tables['stats'][number], 0x30) if 0 < a <= COLOSSEUM_ABILITIES]
    if abilities:
        spec['abilities'] = list(dict.fromkeys(abilities))
    evolutions = []
    for method, condition, into in s['evolutions']:
        target = folders.get(into, into if into <= 386 else None)
        if target is None:
            continue
        if method == 4:
            evolutions.append({'into': target, 'level': condition})
        elif method in EVOLUTION_KINDS:
            evolutions.append({'into': target, **EVOLUTION_KINDS[method]})
    if evolutions:
        spec['evolutions'] = evolutions[:5]
    dropped = [name for _, move, name in s['moves'] if move > COLOSSEUM_MOVES]
    return spec, len(dropped)


def main():
    args = sys.argv[1:]
    by_number, keep = '--by-number' in args, '--keep' in args or bool(os.environ.get('KEEP_MODELS'))
    args = [a for a in args if a not in ('--by-number', '--keep')]
    files, out, pack_name, numbers = args[0], args[1], args[2], [int(n) for n in args[3:]]
    os.makedirs(os.path.join(out), exist_ok=True)
    with open(os.path.join(out, 'pack.json'), 'w') as f:
        json.dump({'name': pack_name, 'author': 'pbr2pkx, from Pokémon Battle Revolution',
                   'credits': CREDITS}, f, indent=2, ensure_ascii=False)
    # Each Pokémon on a core of its own (PBR2PKX_JOBS overrides the worker count)
    count = int(os.environ.get('PBR2PKX_JOBS') or 0) or min(16, os.cpu_count() or 1)
    count = max(1, min(count, len(numbers)))
    setup = (files, out, by_number, keep, numbers)
    failed = []
    if count == 1:
        start(setup)
        for i, n in enumerate(numbers, 1):
            n_, ok, lines = make_or_say(n)
            if not ok:
                failed.append(n_)
            print('\n'.join(lines + ['Made %d of %d Pokémon' % (i, len(numbers))]), flush=True)   # the launcher's progress
    else:
        from concurrent.futures import ProcessPoolExecutor, as_completed
        # Start multi-model Pokémon (forms, Sea, gender differences) first so workers finish evenly
        work_order = sorted(numbers, key=lambda n: -(1 + FORMS.get(n, 0) + (1 if n in SEA else 0) + (1 if n in FEMALE else 0)))
        with ProcessPoolExecutor(count, initializer=start, initargs=(setup,)) as pool:
            futures = [pool.submit(make_or_say, n) for n in work_order]
            for i, fut in enumerate(as_completed(futures), 1):
                n_, ok, lines = fut.result()
                if not ok:
                    failed.append(n_)
                print('\n'.join(lines + ['Made %d of %d Pokémon' % (i, len(numbers))]), flush=True)   # the launcher's progress
    if failed:
        raise SystemExit('%d Pokémon couldn\'t be made (%s); the others were. Please report it.'
                         % (len(failed), ', '.join('#%d' % n for n in failed)))


here = {}   # what start() reads once in each process, for make_one

# The converter's version and what each version changed (remade.json). A folder's models-version.txt says which version
# made its models, 1 where it's missing (the first converter wrote none).
REMADE = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'remade.json'), encoding='utf-8'))
STAMP = 'models-version.txt'


def outdated(folder, n):
    """Whether a newer converter changed this Pokémon's models since they were made."""
    try:
        made_by = int(open(os.path.join(folder, STAMP)).read().strip())
    except (OSError, ValueError):
        made_by = 1
    return any(int(version) > made_by and n in numbers for version, numbers in REMADE['remade'].items())


def start(setup):
    files, out, by_number, keep, numbers = setup
    game = pbrdata.Game(files)
    common = entries(open(os.path.join(files, 'common.fsys'), 'rb').read())
    faces = pbrdata.table(common, 'faces')
    here.update(files=files, out=out, keep=keep, game=game, icons=pbrdata.table(common, 'icons'),
                face_rows={struct.unpack_from('>I', r)[0]: struct.unpack_from('>H', r, 4)[0] for r in faces},
                face_files={e.id: e for e in entries(open(os.path.join(files, 'menu_face.fsys'), 'rb').read())},
                body_files={e.id: e for e in entries(open(os.path.join(files, 'menu_pokemon.fsys'), 'rb').read())},
                folders={n: str(n) if by_number else game.species(n)['name'].lower().replace(' ', '-') for n in numbers},
                gamecube=os.environ.get('PBR2PKX_GAMECUBE_DISC') or None)


def make_or_say(n):
    """make_one, or where this Pokémon can't be made, a line that says why: the others are still made (a run of all
    the game's own Pokémon is hundreds of them)."""
    try:
        return n, True, make_one(n)
    except Exception as error:   # noqa: BLE001 (any converter error is one Pokémon's)
        return n, False, ['#%d: couldn\'t be made: %s: %s' % (n, type(error).__name__, error)]


def make_one(n):
    """A Pokémon's folder: its pokemon.json, its icons, and its models (the shiny one taking most of its work from the
    other's, convert_pair). Returns the lines to print about it."""
    files, folders = here['files'], here['folders']
    folder = os.path.join(here['out'], folders[n])
    os.makedirs(folder, exist_ok=True)
    spec, dropped = pokemon_json(here['game'], n, folders)
    with open(os.path.join(folder, 'pokemon.json'), 'w') as f:
        json.dump(spec, f, indent=2, ensure_ascii=False)
    lines = ['#%d %s: base %s, %d level-up moves (%d newer than Colosseum left out), %d TM moves' % (
        n, spec['name'], spec['base'], len(spec['moves']), dropped, len(spec['tmMoves']))]
    # its menu icons, where the disc's tables name them: without, the Pokémon is still made, and shows its base's
    # (a modded disc's tables can lack a species' row: then every Pokémon failed for its icons, player report Dec 6)
    row = here['face_rows'].get(n)
    icons = []
    if row is not None and row < len(here['icons']):
        face_id, body_id = struct.unpack_from('>II', here['icons'][row])
        icons = [(here['face_files'], face_id, 'face'), (here['body_files'], body_id, 'body')]
        if n in SEA and row + 1 < len(here['icons']):   # (the East Sea's face, its form 1's: the row after the species' own)
            icons.append((here['face_files'], struct.unpack_from('>I', here['icons'][row + 1])[0], 'face-form1'))
    else:
        lines.append('  icons: none named on this disc, so its base\'s show')
    for files_, file_id, stem in icons:
        entry = files_.get(file_id)
        if entry:
            try:
                normal, shiny = icon_pngs(entry.data())
            except Exception as error:   # noqa: BLE001 (an icon that can't be read leaves its base's)
                lines.append('  %s.png: couldn\'t be read (%s: %s), so its base\'s shows' % (stem, type(error).__name__, error))
                continue
            open(os.path.join(folder, stem + '.png'), 'wb').write(normal)
            open(os.path.join(folder, stem + '-shiny.png'), 'wb').write(shiny)
    cry, stream = os.path.join(folder, 'cry.wav'), cries.stream_path(files, n)
    if stream and not (here['keep'] and os.path.exists(cry)):
        made_cry, seconds = cries.cry_wav(open(stream, 'rb').read())
        with open(cry + '.part', 'wb') as f:
            f.write(made_cry)
        os.replace(cry + '.part', cry)
        lines.append('  cry.wav: %.2f s' % seconds)
    # its models (normal, shiny, then any form's or a female one's): entries of type 4, as Spinda's archive has its spot textures first
    models = [e for e in entries(open(os.path.join(files, 'pkx_%03d.fsys' % n), 'rb').read()) if e.id >> 8 & 0xFF == 4]
    stale = outdated(folder, n)
    quiet = lambda *a: None
    made = []
    # (each set: its file names' stem, what its models are named, and its place among the archive's pairs)
    sets = [('model' if not form else 'model-form%d' % form, '_form%d' % form if form else '', form)
            for form in range(1 + FORMS.get(n, 0))]
    if n in SEA and len(models) >= 4:   # the West Sea's (the archive's second pair), then the East Sea's (its first)
        sets = [('model', '', 1), ('model-form1', '_form1', 0)]
    if n in FEMALE and len(models) >= 4:
        sets.append(('model-female', '_female', 1))
    for stem, suffix, pair in sets:
        wanted = [(entry, '%s%s%s' % (folders[n], suffix, '_rare' if 'shiny' in file else ''),
                   os.path.join(folder, file))
                  for file, entry in zip([stem + '.pkx', stem + '-shiny.pkx'], models[pair * 2:pair * 2 + 2])
                  if not (here['keep'] and os.path.exists(os.path.join(folder, file)) and not stale)]   # else made before
        if len(wanted) == 2:
            (normal, name, path), (shiny, shiny_name, shiny_path) = wanted
            first, second, _same = convert.convert_pair(normal.data(), shiny.data(), name, shiny_name, log=quiet,
                                                        effects=(here['gamecube'], n))
            made += [(path, first), (shiny_path, second)]
        else:
            made += [(path, convert.convert(entry.data(), name, log=quiet, effects=(here['gamecube'], n), shiny='shiny' in path))
                     for entry, name, path in wanted]
    for path, pkx in made:
        with open(path + '.part', 'wb') as f:
            f.write(pkx)
        os.replace(path + '.part', path)   # a model stopped half way isn't taken for one made
        lines.append('  %s: %d bytes' % (os.path.basename(path), len(pkx)))
    with open(os.path.join(folder, STAMP), 'w') as f:   # what's there now is this version's
        f.write('%d\n' % REMADE['version'])
    return lines

if __name__ == '__main__':
    main()
