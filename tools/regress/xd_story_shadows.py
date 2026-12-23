"""Run python3 tools/regress/xd_story_shadows.py path/to/story-7 PACK from the port.
Use a launcher expansion file with Generation 7 rules and Hidden abilities on.
"""
import argparse
from pathlib import Path
import struct
import tempfile

from trainer_ai import run_cyle


# Story editor output for Cyle. Give the added Growlithe Intimidate with a random
# nature. Replace the native Shadow with a male Jolly Totodile with Sheer Force.
EDITS = """storyedits 1
dark 83 17 356 369 0 0
shadow 83 165 158
row 1 19 003a1100006d01000000000000000000000000000040002d0000000000000080
row 1 20 009e110000d1010012191212121f010203040506003c011f014c003000006840
addshadow 1 12 0 17 356 368 0 0
"""


def check(mem):
    # Find the adjacent party slots by species and held item, independent of heap addresses.
    first = struct.pack('>HH', 58, 109)
    second = struct.pack('>HH', 158, 209)
    at = mem.find(first)
    while at >= 0 and not mem.startswith(second, at + 0xc4):
        at = mem.find(first, at + 1)
    assert at >= 0, 'missing edited team'
    growlithe = mem[at:at + 0xc4]
    totodile = mem[at + 0xc4:at + 2 * 0xc4]
    assert growlithe[0xba:0xbc] == bytes([0, 84])
    assert growlithe[0x1d] & 0x50 == 0, 'expected Intimidate'
    assert totodile[0xba:0xbc] == bytes([0, 83])
    assert totodile[0x1d] & 0x10, 'expected Sheer Force'
    pid = int.from_bytes(totodile[0x28:0x2c], 'big')
    assert pid % 25 == 13 and pid & 255 >= 31, 'expected Jolly male'
    assert list(totodile[0xa8:0xae]) == [18, 25, 18, 18, 18, 31]
    assert struct.unpack_from('>6H', totodile, 0x9c) == (1, 2, 3, 4, 5, 6)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('card', type=Path)
    parser.add_argument('pack', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        edits = root / 'story.txt'
        edits.write_text(EDITS)
        run_cyle(root, args.card, 2110, COLO_POKEMON_PACKS=str(args.pack), COLO_STORY_EDITS=str(edits),
                 COLO_STATE_DUMP=tmp, COLO_STATE_HASH='2100')
        check((root / 'mem1-2100.bin').read_bytes())
    print('XD: edited Shadow abilities, nature, gender, IVs and EVs passed')
