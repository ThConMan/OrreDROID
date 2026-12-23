"""Compare the two built games on the same first-turn trainer decisions.

Run python3 tools/regress/trainer_parity.py from the port. Use --support PACK
with a Generation 6 expansion file to run the Helping Hand and absorption cases.
These are deterministic tactical checks, not a measure of battle win rate.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from trainer_ai import battle, environment


# Player team, trainer team, expected moves in slot order. Splash keeps the
# opponent passive. Both games use the same member and move IDs on lab input.
CASES = {
    'ko': ([(129, 150)], [(135, 87, 85, 86)], [85]),  # accurate KO
    'split': ([(129, 150), (129, 150)], [(135, 85), (26, 85)], [85, 85]),
    'guard': ([(25, 150), (26, 150)], [(112, 89, 70), (35, 182, 1)], [89, 182]),
    'ally': ([(25, 150), (26, 150)], [(112, 89, 70), (35, 1)], [70, 1]),
    'smart': ([(27, 150), (28, 150)], [(135, 87, 33), (35, 1)], [33, 1]),  # Ground immunity
    'boost': ([(143, 150)], [(27, 14, 33)], [14]),  # Swords Dance before a weak hit
    'rain': ([(143, 150), (143, 150)], [(101, 240, 1), (25, 87, 85)], [240, 87]),
    'slowrain': ([(143, 150), (143, 150)], [(79, 240, 1), (25, 87, 85)], [240, 85]),
    'sun': ([(9, 150), (9, 150)], [(101, 241, 1), (1, 76, 33)], [241, 76]),
    'swap': ([(9, 150), (9, 150)], [(65, 285, 1), (366, 33, 70)], [285, 70]),
    # Gengar loses Levitate to Slaking. Don't hit it with Earthquake.
    'swapspread': ([(9, 150), (9, 150)], [(94, 285, 1), (366, 89, 70)], [285, 70]),
}


# Expected (move, relative target) pairs by trainer slot. XD translates the
# later move IDs on input and logging, so the expectations match both games.
SUPPORT = {
    # Moonlight can heal after a faster hit. Helping Hand cannot boost Trick Room.
    'room': ([(94, 150), (94, 150)], [(35, 270, 236), (79, 436, 33)], [(236, 15), (436, 16)]),
    'room reversed': ([(94, 150), (94, 150)], [(79, 436, 33), (35, 270, 236)], [(436, 15), (236, 16)]),
    'room after hit': ([(94, 94), (94, 150)], [(35, 270, 236), (79, 436, 33)], [(236, 15), (436, 16)]),
    'boost Strength': ([(143, 150), (143, 150)], [(35, 270, 1), (143, 70)], [(270, 15), (70, 12)]),
    'fixed damage': ([(143, 150), (143, 150)], [(35, 270, 1), (143, 69)], [(1, 12), (69, 12)]),
    'Fly charging': ([(143, 150), (143, 150)], [(35, 270, 1), (18, 19)], [(1, 12), (19, 12)]),
    # Scald first in the moveset used to win a tie with recovery at full HP.
    'Water Absorb': ([(134, 150)], [(9, 506, 105)], [(105, 15)]),
    'heal after hit': ([(134, 33)], [(79, 506, 303)], [(303, 15)]),
    'only legal move': ([(134, 150)], [(9, 506)], [(506, 12)]),
    'safe Scald': ([(134, 150), (27, 150)], [(9, 506, 58, 33), (35, 1)], [(506, 13), (1, 12)]),
    # If Jolteon finishes Magikarp, the slower Scald redirects to Vaporeon.
    'retarget': ([(134, 150), (129, 150)], [(9, 506, 105), (135, 85)], [(506, 13), (85, 12)]),
    'retarget reversed': ([(129, 150), (134, 150)], [(135, 85), (9, 506, 105)], [(85, 13), (506, 12)]),
}


def first_turn(log, count):
    before, marker, _ = log.partition('battle lab: side 1 chose by the trainer AI')
    choices = {int(s): (int(m), int(t)) for s, m, t in
               re.findall(r'battle lab: CPU slot (\d+) move (\d+) target (\d+)', before)}
    if not marker or len(choices) != count:
        raise RuntimeError(f'Incomplete first turn: {choices}\n{log[-1200:]}')
    return [choices[i] for i in range(count)]


def success(name, picks):
    if [m for m, _ in picks] != CASES[name][2]:
        return False
    if name == 'split':
        return {t for _, t in picks} == {12, 13}
    if name in ('swap', 'swapspread'):
        return picks[0][1] == 16  # the other friendly slot
    return True


def play(root, game, name, enabled, pack=None):
    player, cpu, _ = (SUPPORT if pack else CASES)[name]
    frames = 5300 if game == 'xd' else 4300
    log = simulate(root, game, battle(player, cpu, len(cpu) == 2), frames, enabled, pack)
    return first_turn(log, len(cpu))


def simulate(root, game, script, frames, enabled, pack=None, *, mechanics_log=False):
    scenario = root / 'battle.txt'
    scenario.write_text(script)
    env = environment(root, frames)
    env.update(COLO_BATTLE_LAB=str(scenario), COLO_SKIP_MOVIES='1', COLO_INPUT_ONLY='1',
               COLO_INPUT=','.join(f'{n}:0100' for n in range(300, frames, 42)))
    if mechanics_log:
        env['COLO_MECHANICS_LOG'] = '1'
    if pack:
        env['COLO_POKEMON_PACKS'] = str(pack)
    if enabled:
        env['COLO_SMART_TRAINERS'] = '1'
    iso = 'rom/GXXE01.iso' if game == 'xd' else 'rom/GC6E01.iso'
    result = subprocess.run(['build/' + game, iso], env=env, timeout=210, check=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = result.stdout.decode(errors='replace')
    assert ('trainer AI: species' in log) == enabled
    return log


def check_support(root, pack):
    for name, (_, _, expected) in SUPPORT.items():
        for game in ('colosseum', 'xd'):
            picks = play(root, game, name, True, pack)
            print(game, name, picks, flush=True)
            assert picks == expected, (game, name, picks, expected)


def check(root):
    expected = {}
    scores = {}
    for game in ('colosseum', 'xd'):
        for enabled in (False, True):
            score = 0
            for name in CASES:
                picks = play(root, game, name, enabled)
                print(game, 'smart' if enabled else 'original', name, picks, flush=True)
                score += success(name, picks)
                if enabled:
                    assert success(name, picks), (game, name, picks)
                    if game == 'colosseum':
                        expected[name] = picks
                    else:
                        assert picks == expected[name], (name, picks, expected[name])
            scores[game, enabled] = score
        print(game, 'original', scores[game, False], 'smart', scores[game, True], 'of', len(CASES))
        assert scores[game, True] > scores[game, False]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--support', type=Path, metavar='PACK')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        if args.support:
            check_support(Path(tmp), args.support.resolve(strict=True))
        else:
            check(Path(tmp))
