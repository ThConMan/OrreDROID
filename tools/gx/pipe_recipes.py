#!/usr/bin/env python3
"""Make a game's list of pipeline recipes (GXPC_SetPipelineRecipes; ext/sms_gx/src/vk/glvk_draw.cpp, "pipeline recipes").

    python3 tools/gx/pipe_recipes.py --game colosseum|xd [RECORDING...] [--keep]

Writes host/pipe_recipes.inc (Colosseum) or host/xd/pipe_recipes.inc (XD). A RECORDING is a file the game wrote with
SMS_VK_RECIPES=file (or a device's own vk-recipes-*.bin), on Vulkan with SMS_VK_DYNAMIC_STATE=0, so that the
recipes have the cull and depth state too. --keep adds to the ones already in the output file.
"""
import argparse
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = {'colosseum': os.path.join(ROOT, 'host', 'pipe_recipes.inc'), 'xd': os.path.join(ROOT, 'host', 'xd', 'pipe_recipes.inc')}


def recipe_sum(b):
    h = 1469598103934665603
    for c in b:
        h = (h ^ c) * 1099511628211 & 0xFFFFFFFFFFFFFFFF
    return (h ^ h >> 16 ^ h >> 32 ^ h >> 48) & 0xFFFF


def canon(b):
    """The settings that do nothing left out, as glvk_draw.cpp dropIdle does (cull, front, depth test, write, compare)."""
    b = bytearray(b)
    if not b[24]:
        b[25] = 0
    if not b[26]:
        b[27] = b[28] = 0
    return bytes(b)


def read(data, got, name):
    at = 0
    while at < len(data):
        n = data[at]
        b = data[at + 1:at + 1 + n]
        if at + n + 3 > len(data) or int.from_bytes(data[at + 1 + n:at + 3 + n], 'little') != recipe_sum(b):
            print(f'{name}: stops being recipes at byte {at} of {len(data)}')
            break
        got.setdefault(canon(b), None)
        at += n + 3


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('recordings', nargs='*')
    ap.add_argument('--game', choices=sorted(OUT), required=True)
    ap.add_argument('--keep', action='store_true')
    a = ap.parse_args()
    got = {}
    if a.keep:
        text = open(OUT[a.game]).read()
        body = re.search(r'kPipeRecipes\[\] = \{(.*?)\};', text, re.S).group(1)
        read(bytes(int(x) for x in body.replace('\n', ' ').split(',') if x.strip()), got, OUT[a.game])
    for path in a.recordings:
        read(open(path, 'rb').read(), got, path)
    data = b''.join(bytes([len(b)]) + b + recipe_sum(b).to_bytes(2, 'little') for b in sorted(got))
    with open(OUT[a.game], 'w', newline='\n') as f:
        f.write(f'// The pipelines {"Pokemon XD" if a.game == "xd" else "Pokemon Colosseum"} is known to draw with, for Vulkan '
                'drivers without pipeline libraries\n// (GXPC_SetPipelineRecipes, host/gx_glue.cpp). Made by '
                f'tools/gx/pipe_recipes.py: do not edit.\n// {len(got)} pipelines of {len({b[:8] for b in got})} programs\n'
                'static const uint8_t kPipeRecipes[] = {\n')
        for i in range(0, len(data) or 1, 32):
            f.write('    ' + ','.join(map(str, data[i:i + 32] or b'\0')) + ',\n')
        f.write('};\n')
    print(f'{OUT[a.game]}: {len(got)} pipelines, {len({b[:8] for b in got})} programs, {len(data)} bytes')


if __name__ == '__main__':
    main()
