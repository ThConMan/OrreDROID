"""Check Smarter trainers' move history and partner combos in both games.

Run python3 tools/regress/trainer_combos.py PACK from the port with Generation 7
battle rules and all Generation 4 through 7 species enabled in the expansion.
"""
import argparse
from pathlib import Path
import re
import tempfile

from trainer_ai import battle
from trainer_parity import first_turn, simulate


# Player, trainer, ability overrides by (side, slot), frame budget. Keep the
# recipient in the lead so both games log its HP and stat stages.
PASSIVE = [(143, 150)] * 2
WEAVILE = (487, 251, 33)
TERRAKION = (665, 70)
STARMIE = (121, 57, 58)
CASES = {
    'Gumshoos': (PASSIVE[:1], [(805, 390, 33, 98, 45)], {}, 6900),
    'Water Absorb': ([(135, 33)] * 2, [(134, 58), STARMIE], {}, 6500),
    'Storm Drain': (PASSIVE, [(449, 58), STARMIE], {(1, 0): 1}, 6200),
    'Lightning Rod': (PASSIVE, [(26, 85), (135, 438, 85)], {(1, 0): 2}, 6200),
    'Justified': (PASSIVE, [TERRAKION, WEAVILE], {}, 6400),
    'unsafe Surf': (PASSIVE, [STARMIE, (35, 1)], {}, 4300),
    'no Justified': (PASSIVE, [WEAVILE, (143, 70)], {}, 4200),
    'special attacker': (PASSIVE, [WEAVILE, (665, 85)], {}, 4200),
    'late Beat Up': (PASSIVE, [(52, 251, 33), TERRAKION], {}, 4300),
    # Justified Absol would take six hits, including the four reserves.
    'costly Beat Up': (PASSIVE, [WEAVILE, (376, 70)] + PASSIVE * 2, {(1, 1): 2}, 4200),
}


def scenario(name):
    player, cpu, abilities, _ = CASES[name]
    return battle(player, cpu, len(player) == 2, abilities=abilities)


def verify(name, log):
    picks = first_turn(log, len(CASES[name][0]))
    if name == 'Gumshoos':
        moves = [int(m) for m in re.findall(r'battle lab: CPU slot 0 move (\d+) target', log)]
        assert sorted(moves[:3]) == [33, 45, 98] and moves[3:4] == [390], moves
        assert '0 #143 HP 0/' in log  # Last Resort finished Snorlax
    elif name == 'Water Absorb':
        assert picks[1][0] == 57, picks
        hp = [int(h) for h in re.findall(r'\| 1 #134 HP (\d+)/205', log)]
        assert any(x < y == 205 for x, y in zip(hp, hp[1:])), hp
    elif name in ('Storm Drain', 'Lightning Rod'):
        assert picks[1][0] == (57 if name == 'Storm Drain' else 438), picks
        assert re.search(r'\| 1 #\d+ HP \d+/\d+ \[6 6 6 7 ', log)  # +1 Sp. Atk
    elif name == 'Justified':
        assert picks == [(70, 12), (251, 15)], picks
        assert re.search(r'\| 1 #(?:665|667) HP [1-9]\d*/166 \[8 ', log)  # +2 Attack
        targets = re.findall(r'battle lab: CPU slot 1 move \d+ target (\d+)', log)
        assert len(targets) >= 2 and targets[1] in ('12', '13'), targets
    elif name == 'unsafe Surf':
        assert picks[0][0] == 58, picks  # Ice Beam leaves Clefairy unharmed
    else:
        assert picks[0][1] in (12, 13), picks  # attack a foe
    return picks


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pack', type=Path)
    pack = parser.parse_args().pack.resolve(strict=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, (_, _, _, frames) in CASES.items():
            for game in ('colosseum', 'xd'):
                budget = frames + (900 if game == 'xd' else 0)
                log = simulate(Path(tmp), game, scenario(name), budget, True, pack)
                print(game, name, verify(name, log), flush=True)
