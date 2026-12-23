"""Headless trainer decisions on the real battle engines.

Run from the port with python3 tools/regress/trainer_ai.py [Generation 4 expansion file].
The optional COLO_POKEMON_PACKS file adds the later moves and changes Surf's range.
For XD, run python3 tools/regress/trainer_ai.py --xd-card path/to/story-7 instead.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def battle(player, cpu, doubles, opening=None, *, abilities=None):
    teams = [player, cpu]
    party = [str(mon[0]) for team in teams for mon in team + [(0,)] * (6 - len(team))]
    lines = ['config 0 50 6 0', 'start 4242 Alpha Beta ' + ' '.join(party), 'cpu 1']
    if doubles:
        lines.append('double')
    for side, team in enumerate(teams):
        for slot, (species, *moves) in enumerate(team):
            slots = ' '.join(f'{m} 3' for m in moves + [0] * (4 - len(moves)))
            ability = (abilities or {}).get((side, slot), 0)
            lines.append(f'member {side} {slot} {species} 0 1 4 {ability} 0 70 {slots} 31 31 31 31 31 31 0 0 0 0 0 0 -')
    if opening:
        lines.append(f'turn {opening} m1')
    return '\n'.join(lines + ['turn m1 m1'] * 6) + '\n'


def environment(root, frames):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COLO_', 'SMS_'))}
    env.update(XDG_DATA_HOME=str(root), XDG_CACHE_HOME=str(root), XDG_STATE_HOME=str(root),
               COLO_DETERMINISTIC='1', COLO_AUDIO='0', COLO_BATTLE_SPEED='skip', COLO_EXIT_AT=str(frames),
               SMS_HEADLESS='1', SMS_TEXTURE_PACKS='0', SMS_GX_BACKEND='none',
               SMS_GX_SHADER_CACHE=str(root / 'gx.bin'), COLO_TRAINER_LOG='1', COLO_BATTLE_LOG='1')
    return env


def run_cyle(root, card, frames, **settings):
    # Continue the story-7 save, confirm Yes, then battle Cyle.
    dest = root / 'colo-port' / 'xd' / 'card-a'
    dest.mkdir(parents=True)
    for name in ('PokemonXD.dat', 'PokemonXD.stat'):
        shutil.copyfile(card / name, dest / name)
    presses = [f'{i}:0100' for i in (300, 390, 480, 570, 660, 750, 840, 1020)]
    presses += ['1150:0008', '1250:0100'] + [f'{i}:0100' for i in range(1400, frames, 30)]
    env = environment(root, frames)
    env.update(COLO_XD_TEST_BATTLE='60:219',
               COLO_INPUT_ONLY='1', COLO_INPUT_HOLD='8', COLO_INPUT=','.join(presses), **settings)
    result = subprocess.run(['build/xd', 'rom/GXXE01.iso'], env=env, timeout=240,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = result.stdout.decode(errors='replace')
    if result.returncode or 'test battle: encounter 219' not in log:
        raise RuntimeError(f'XD: exit {result.returncode}\n{log[-1800:]}')
    return log


def check_xd(root, card):
    log = run_cyle(root, card, 5400, COLO_SMART_TRAINERS='1')
    picks = re.findall(r'trainer AI: species (\d+) move (\d+)', log)
    print('XD story', picks[:2])
    assert sorted(picks[:2]) == [('165', '356'), ('304', '64')]
    assert log.count(' used{00}') >= 4


def run(root, name, player, cpu, turns=1, doubles=False, expansion=None, enabled=True, opening=None):
    scenario = root / 'battle.txt'
    scenario.write_text(battle(player, cpu, doubles, opening))
    # Doubles can spend over 2000 retraces resolving a turn with spread damage.
    frames = 3300 + (turns - 1) * (3300 if doubles else 900)
    env = environment(root, frames)
    env.update(COLO_BATTLE_LAB=str(scenario), COLO_SKIP_MOVIES='1')
    if enabled:
        env['COLO_SMART_TRAINERS'] = '1'
    if expansion:
        env['COLO_POKEMON_PACKS'] = str(expansion)
    result = subprocess.run(['build/colosseum', 'rom/GC6E01.iso'], env=env, timeout=210,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = result.stdout.decode(errors='replace')
    if result.returncode or 'chose by the trainer AI' not in log:
        raise RuntimeError(f'{name}: exit {result.returncode}\n{log[-1800:]}')
    picks = [(int(m), int(t)) for m, t in re.findall(r'trainer AI: species \d+ move (\d+) slot \d+ target (\d+)', log)]
    print(name, picks[:turns * len(cpu)], flush=True)
    return picks


def check(root, pack):
    # Splash lets the same positions persist while the trainer chooses again.
    assert not run(root, 'default', [(129, 150)], [(135, 87, 85, 86)], enabled=False)
    picks = run(root, 'accurate finish', [(129, 150)], [(135, 87, 85, 86)])
    assert picks[0][0] == 85  # Thunderbolt over Thunder or paralysis
    picks = run(root, 'two knockouts', [(129, 150), (129, 150)], [(135, 85), (26, 85)], doubles=True)
    assert len(picks) >= 2 and picks[0][1] != picks[1][1]
    foes = [(25, 150), (26, 150)]
    picks = run(root, 'vulnerable partner', foes, [(112, 89, 70), (35, 1)], doubles=True)
    assert sorted(m for m, _ in picks[:2]) == [1, 70]
    picks = run(root, 'Flying partner', foes, [(112, 89, 70), (16, 1)], doubles=True)
    assert 89 in [m for m, _ in picks[:2]]
    picks = run(root, 'Protect partner', foes, [(112, 89, 70), (35, 182, 1)], doubles=True)
    assert sorted(m for m, _ in picks[:2]) == [89, 182]
    picks = run(root, 'paralysis already applied', [(143, 150)], [(25, 86, 33)], turns=2)
    assert [m for m, _ in picks[:2]] == [86, 33]
    check_repeats(root, pack)
    if pack:
        picks = run(root, 'immune opponents', [(27, 150), (28, 150)], [(135, 438, 33), (35, 1)],
                    doubles=True, expansion=pack)
        assert sorted(m for m, _ in picks[:2]) == [1, 33]
        picks = run(root, 'Surf hits both sides', [(27, 150), (28, 150)], [(134, 57, 55), (35, 1)],
                    doubles=True, expansion=pack)
        assert sorted(m for m, _ in picks[:2]) == [1, 55]
        picks = run(root, 'hazards and Defog', [(143, 150), (113, 150)], [(25, 449, 393, 435, 33)],
                    turns=4, expansion=pack)
        assert [m for m, _ in picks[:4]] == [449, 393, 393, 33]


def check_repeats(root, pack):
    picks = run(root, 'Fake Out on entry only', [(143, 150)], [(25, 252, 33)], turns=3)
    assert [m for m, _ in picks[:3]] == [252, 33, 33]
    # A failed Fake Out used to win a tie against Splash by slot order.
    picks = run(root, 'expired Fake Out', [(143, 150)], [(25, 252, 150)], turns=2)
    assert [m for m, _ in picks[:2]] == [252, 150]
    # The first Earthquake is safe. The next turn, switching from Protect to
    # Detect would still be consecutive protection, so both partners attack.
    picks = run(root, 'no repeated shield', [(9, 150), (9, 150)], [(74, 89, 70), (35, 182, 197, 1)],
                turns=2, doubles=True)
    assert sorted(m for m, _ in picks[:2]) == [89, 182]
    assert sorted(m for m, _ in picks[2:4]) == [1, 70]
    if pack:
        picks = run(root, 'renew Trick Room after expiry', [(135, 150)], [(79, 436, 33)], turns=6, expansion=pack)
        assert [m for m, _ in picks[:6]] == [436, 33, 33, 33, 33, 436]
        # Jolteon has the speed advantage. Snorlax sets Trick Room on turn one.
        picks = run(root, 'reverse opposing Trick Room', [(143, 150, 436)], [(135, 436, 33)],
                    turns=3, expansion=pack, opening='m2')
        assert [m for m, _ in picks[:3]] == [33, 436, 33]
        picks = run(root, 'coordinate two setters', [(135, 150), (26, 150)], [(79, 436, 33), (79, 436, 33)],
                    turns=2, doubles=True, expansion=pack)
        assert sorted(m for m, _ in picks[:2]) == [33, 436]
        assert [m for m, _ in picks[2:4]] == [33, 33]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    games = parser.add_mutually_exclusive_group()
    games.add_argument('pack', nargs='?', type=Path)
    games.add_argument('--xd-card', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        if args.xd_card:
            check_xd(Path(tmp), args.xd_card)
        else:
            check(Path(tmp), args.pack)
