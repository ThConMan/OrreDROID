"""Battle Revolution's Pokémon data, read from its common.fsys and mes_common.fsys.

Table numbers and record layouts follow StarsMmd's GoD Tool (PBR engine, US/PAL layout). A common table is a 0x30-byte
header (+0 row count, +4 row size, +8 offset of the rows) and its rows."""
import os
import struct

from fsys import entries

TABLES = {'stats': 8, 'evolutions': 9, 'abilities': 23, 'tms': 29, 'moves': 30, 'level_up': 32}
# Each table's archive entry id in common.fsys, which is the file the game asks for. A table is found by its id, and
# by its place in the archive only where no entry has the id: a disc rebuilt by a mod tool keeps the ids but can put
# the entries in another order (a European disc patched for Rotom's forms: every Pokémon of Generation 4 failed with
# "KeyError", the icon table read from another table's place, player report Dec 6). 'faces' (+0 the species, +4 its
# row of 'icons') and 'icons' (+0 the face's menu_face.fsys id, +4 the body's in menu_pokemon.fsys) are make_pack.py's.
IDS = {'stats': 0x00810200, 'evolutions': 0x00820200, 'abilities': 0x00830200, 'tms': 0x1DAF0200, 'moves': 0x00840200,
       'level_up': 0x12A90200, 'faces': 0x007D0200, 'icons': 0x1D9D0200}
PLACES = dict(TABLES, faces=22, icons=0)
GROWTH = ['mediumFast', 'erratic', 'fluctuating', 'mediumSlow', 'fast', 'slow']
TYPES = ['Normal', 'Fighting', 'Flying', 'Poison', 'Ground', 'Rock', 'Bug', 'Ghost', 'Steel', '???', 'Fire', 'Water',
         'Grass', 'Electric', 'Psychic', 'Ice', 'Dragon', 'Dark']
STATS = ['hp', 'attack', 'defense', 'speed', 'spAttack', 'spDefense']   # PBR's order
EV_ORDER = ['hp', 'attack', 'defense', 'speed', 'spAttack', 'spDefense']


def rows(table):
    count, size, at = struct.unpack_from('>III', table, 0)
    return [table[at + i * size:at + (i + 1) * size] for i in range(count)]


def table(common, name):
    """A common.fsys table's rows (`common` its entries), by its entry id (IDS), else by its place (PLACES)."""
    entry = next((e for e in common if e.id == IDS[name]), None) or common[PLACES[name]]
    return rows(entry.data())


class Strings:
    """The game's text (a MESG table): string n is entry n, from 1."""
    def __init__(self, data):
        if data[:4] != b'MESG':
            raise ValueError('not a MESG table')
        self.data, self.count = data, struct.unpack_from('>H', data, 6)[0]

    def __getitem__(self, n):
        if not 1 <= n <= self.count:
            return ''
        at, text = struct.unpack_from('>I', self.data, 0x10 + (n - 1) * 4)[0], []
        while at + 2 <= len(self.data):
            unit = struct.unpack_from('>H', self.data, at)[0]
            if unit == 0xFFFF:
                if struct.unpack_from('>I', self.data, at)[0] == 0xFFFFFFFF:
                    break
                at += 4   # a control word: none appear in names
                continue
            text.append(chr(unit))
            at += 2
        return ''.join(text)


class Game:
    def __init__(self, files):
        common = entries(open(os.path.join(files, 'common.fsys'), 'rb').read())
        self.tables = {name: table(common, name) for name in TABLES}
        messages = entries(open(os.path.join(files, 'mes_common.fsys'), 'rb').read())
        self.text = Strings(next(e.data() for e in messages if e.data()[:4] == b'MESG'))

    def move_name(self, move):
        row = self.tables['moves'][move]
        return self.text[struct.unpack_from('>H', row, 0x08)[0]]

    def ability_name(self, ability):
        return self.text[struct.unpack_from('>H', self.tables['abilities'][ability], 0)[0]]

    def species(self, number):
        """One species' data, by National Pokédex number (the tables' row)."""
        s = self.tables['stats'][number]
        name = self.text[struct.unpack_from('>H', s, 0x18)[0]]
        height, weight = struct.unpack_from('>HH', s, 0x14)
        base = dict(zip(STATS, s[0x1E:0x24]))
        evs = struct.unpack_from('>H', s, 0x28)[0]
        ev_yield = {stat: (evs >> (14 - 2 * i)) & 3 for i, stat in enumerate(EV_ORDER)}
        types = [TYPES[s[0x24]], TYPES[s[0x25]]]
        abilities = [self.ability_name(a) for a in (s[0x30], s[0x31]) if a]
        moves = []
        for i in range(20):
            move, level = struct.unpack_from('>HB', self.tables['level_up'][number], i * 4)
            if move:
                moves.append((level, move, self.move_name(move)))
        tms = []
        flags = s[0:16]
        # Four big-endian words, each bit from the lowest (checked against Turtwig's TMs and HMs)
        for i, row in enumerate(self.tables['tms']):
            if i < 128 and struct.unpack_from('>I', flags, (i // 32) * 4)[0] >> (i % 32) & 1:
                move = struct.unpack_from('>H', row, 0)[0]
                tms.append((i, move, self.move_name(move)))
        evolutions = []
        for i in range(7):
            method, condition, into = struct.unpack_from('>HHH', self.tables['evolutions'][number], i * 6)
            if method:
                evolutions.append((method, condition, into))
        return {'number': number, 'name': name, 'height': height / 10, 'weight': weight / 10, 'stats': base, 'evYield': ev_yield,
                'types': types, 'catchRate': s[0x26], 'baseExp': s[0x27], 'gender': s[0x2A], 'baseFriendship': s[0x2C],
                'growthRate': GROWTH[s[0x2D]] if s[0x2D] < len(GROWTH) else s[0x2D], 'abilities': abilities, 'moves': moves,
                'tms': tms, 'evolutions': evolutions, 'tmFlags': flags.hex()}


def dump(game, out):
    """Every species' data as JSON, for the launcher's generation data to be checked against and filled from
    (scripts/generation-data/make.js): what Showdown's data doesn't have (catch rate, experience, EV yield, growth,
    friendship), and the rest to compare."""
    import json
    species = {}
    for n in range(1, 494):
        s = game.species(n)
        row = game.tables['stats'][n]
        species[n] = {'name': s['name'], 'types': s['types'], 'stats': s['stats'], 'evYield': s['evYield'],
                      'catchRate': s['catchRate'], 'baseExp': s['baseExp'], 'gender': s['gender'],
                      'baseFriendship': s['baseFriendship'], 'growthRate': s['growthRate'], 'height': s['height'],
                      'weight': s['weight'], 'abilities': [a for a in row[0x30:0x32] if a],
                      'levelUp': [[level, move] for level, move, _ in s['moves']],
                      'tms': sorted({move for _, move, _ in s['tms']}), 'evolutions': s['evolutions']}
    with open(out, 'w') as f:
        json.dump({'source': 'Pokemon Battle Revolution (USA)', 'species': species}, f, ensure_ascii=False)


if __name__ == '__main__':
    import json, sys
    game = Game(sys.argv[1])
    if sys.argv[2] == '--dump':
        dump(game, sys.argv[3])
    else:
        for n in [int(x) for x in sys.argv[2:]]:
            print(json.dumps(game.species(n), ensure_ascii=False))
