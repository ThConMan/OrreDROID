"""Run python3 tools/regress/move_targets.py PACK with Generation 7 rules in both games."""
import argparse
from pathlib import Path
import re
import tempfile

from trainer_ai import battle
from trainer_parity import simulate


def play(root, game, pack, player, cpu, turns, frames, *, smart=False):
    setup = battle(player, cpu, len(cpu) == 2).partition('turn ')[0]
    script = setup + ''.join(f'turn {turn} m1\n' for turn in turns)
    return simulate(root, game, script, frames, smart, pack, mechanics_log=True)


def heal_pulse(root, game, pack):
    # Belly Drum gives Heal Pulse a live target. Swift injures both opponents
    # before Memento empties the ally's slot ahead of the queued Heal Pulse.
    log = play(root, game, pack, [(101, 187, 129, 262), (213, 508, 150)], [(143, 150), (242, 150)],
               ['m1,m1@a', 'm2,m2', 'm3@0,m1@a', '-,m1', '-,m2'], 12300)
    hp = [int(n) for n in re.findall(r'\| 0 #101 HP (\d+)/135', log)]
    assert 68 in hp and 135 in hp[hp.index(68):] and 0 in hp, hp
    # The queued heal and another chosen when alone must both fail.
    after = log.split('| 0 #101 HP 0/135', 1)[1]
    assert after.count('But it failed!') >= 2
    foe = [int(n) for n in re.findall(r'\| 1 #143 HP (\d+)/235', after)]
    assert foe and max(foe) == min(foe) < 235, foe


def pursuit(root, game, pack):
    # Switch twice, then stay. Check the actual defender's Defense as well as
    # the hit count, type and power so a hit on the replacement can't pass.
    log = play(root, game, pack, [(143, 150), (242, 150)], [(197, 228)], ['s2', 's2', 'm1'], 7400)
    hits = re.findall(r'gen6: move 228 type (\d+) physical power (\d+), atk \d+ def (\d+)', log)
    assert hits[:3] == [('17', '80', '85'), ('17', '80', '30'), ('17', '40', '85')], hits
    hp = [int(n) for n in re.findall(r'\| 0 #242 HP (\d+)/330', log)]
    assert hp and min(hp) == 330, hp


def pursuit_doubles(root, game, pack):
    # Smarter trainers aim at Slowbro's Dark weakness. The hit must land on
    # Slowbro before its replacement Snorlax arrives at full HP.
    log = play(root, game, pack, [(80, 150), (197, 150), (143, 150)], [(197, 228), (35, 150)],
               ['s3,m1', 'm1,m1'], 6000, smart=True)
    before, incoming, _ = log.partition('| 0 #143 HP 235/235')
    assert incoming and 'gen6: move 228 type 17 physical power 80' in before
    assert any(0 < int(hp) < 170 for hp in re.findall(r'\| 0 #80 HP (\d+)/170', before))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pack', type=Path)
    pack = parser.parse_args().pack.resolve(strict=True)
    with tempfile.TemporaryDirectory() as tmp:
        for game in ('colosseum', 'xd'):
            for check in (pursuit, pursuit_doubles, heal_pulse):
                check(Path(tmp), game, pack)
                print(game, check.__name__, 'passed', flush=True)
