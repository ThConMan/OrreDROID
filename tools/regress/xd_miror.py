"""Check missed extra Shadows on a copy of an early, unrandomized XD lab save.

From the port root: python3 tools/regress/xd_miror.py path/to/lab-save
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from trainer_ai import environment


def check(card, progress, existing=''):
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        dest = root / 'colo-port' / 'xd' / 'card-a'
        dest.mkdir(parents=True)
        for name in ('PokemonXD.dat', 'PokemonXD.stat'):
            shutil.copyfile(card / name, dest / name)
        env = environment(root, 3000)
        presses = [f'{n}:0100' for n in range(300, 1471, 90)] + ['1700:0008', '1780:0100']
        env.update(COLO_INPUT_ONLY='1', COLO_INPUT_HOLD='8', COLO_INPUT=','.join(presses),
                   COLO_RANDOMIZER='EB9:7:7', COLO_RANDOMIZER_STAMP='1', COLO_RANDOMIZER_TRACE='1',
                   COLO_DIFFICULTY='30:0:5:44', COLO_XD_TEST_FLAGS=f'3c4={progress:x}',
                   COLO_XD_TEST_SHADOWS=existing, COLO_XD_TEST_BATTLE='70:423')
        result = subprocess.run(['build/xd', 'rom/GXXE01.iso'], env=env, timeout=150,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        log = result.stdout.decode(errors='replace')
        if result.returncode or 'test battle: encounter 423' not in log or 'would like to battle!' not in log:
            raise RuntimeError(f'XD: exit {result.returncode}\n{log[-1800:]}')
    field = log.split('test battle: encounter 423')[0]
    given = re.findall(r'extra Shadow id (\d+): on trainer (\d+): Miror B. has it', field)
    print(hex(progress), 'given to Miror B. before battle', given)
    if progress < 0x35c:
        assert not given and 'after Gorigan:' not in log
        return
    assert field.count('after Gorigan:') == 1 and 'radar: he has some' in field
    # Seed EB9 places extras on Miror B., Aferd, Yellosix and Biden.
    recovered = {int(t) for _, t in given}
    assert len(given) == len(recovered)
    assert recovered == ({38, 35, 69, 112, 122} if existing else {38, 35, 69, 112, 122, 2, 8, 42, 148})
    for id_, _ in given:
        gauge = re.search(rf'extra Shadow id {id_}: row made again .*status 2, gauge (\d+) of (\d+)', field)
        assert gauge and int(gauge[1]) > 0 and gauge[1] == gauge[2], id_


if __name__ == '__main__':
    lab = Path(sys.argv[1])
    check(lab, 0x35b)
    check(lab, 0x35c)
    # Already on the radar, snagged and purified entries stay as they are.
    check(lab, 0x3e8, '112.2.244@547,111.3.207,106.4.338,91.3.325')
