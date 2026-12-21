#!/usr/bin/env python3
"""Make a game's list of shader program keys, for sms_gx's shader warm-up (GXPC_SetShaderKeys).

    python3 tools/gx/shader_keys.py --game colosseum|xd [RECORDING...] [--cache FILE...] [--keep]

Writes host/shader_keys.inc (Colosseum) or host/xd/shader_keys.inc (XD), which host/gx_glue.cpp hands to
sms_gx. The warm-up compiles these programs before they are drawn: the ones a floor is known to draw with
as it loads, and on Vulkan and Metal all of them in the background from the first frame on.

Each RECORDING is a file the game wrote with SMS_GX_SHADER_KEYS=file: one line per program key a floor drew
with, "<floor> <word>=<hex value> ..." (65534 is what is drawn before the first floor: the logos, the title,
the menus). Run the game with it and play into the places, battles and menus to cover; recordings add up, so
several runs can go into one file or many.

--cache adds the keys of program cache files (the game's gx-programs*.bin, from any renderer) under no floor:
the warm-up compiles those in the background, and on OpenGL in the time a load leaves. Only a cache of this
game: Super Mario Sunshine's (in sms-port, not the launcher's game-cache) has its own programs.

--keep adds the keys already in the output file, so a new recording or cache adds to the list rather than
replacing it.

The keys are in the layout of gx_shader.cpp's kShaderKeyLayout and the size of its ProgramKey; when either
changes, record them again (until then the warm-up stays off, and says so in the log).
"""
import argparse
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHADER = os.path.join(ROOT, 'ext', 'sms_gx', 'src', 'gx_shader.cpp')
OUT = {'colosseum': os.path.join(ROOT, 'host', 'shader_keys.inc'), 'xd': os.path.join(ROOT, 'host', 'xd', 'shader_keys.inc')}
KEY_SIZE = 468  # sizeof(ProgramKey)
WORDS = KEY_SIZE // 4
ANY = -1        # a cache's keys: no floor
FORMAT = 3


def layout():
    m = re.search(r'kShaderKeyLayout = (\d+);', open(SHADER).read())
    if not m:
        sys.exit('kShaderKeyLayout not found in ' + SHADER)
    return int(m.group(1))


def key_valid(words):
    """as programKeyValid in gx_shader.cpp: numTexGens, numChans, numStages, numInd"""
    w = dict(words)
    return w.get(0, 0) <= 8 and w.get(1, 0) <= 3 and 1 <= w.get(24, 0) <= 16 and w.get(25, 0) <= 4


def read_recording(path, keys):
    for n, line in enumerate(open(path), 1):
        parts = line.split()
        if not parts:
            continue
        try:
            stage = int(parts[0])
            words = {}
            for p in parts[1:]:
                i, v = p.split('=')
                words[int(i)] = int(v, 16)
        except ValueError:
            sys.exit(f'{path}:{n}: not a key line')
        if not 0 <= stage <= 0xFFFF or any(not 0 <= i < WORDS for i in words):
            sys.exit(f'{path}:{n}: floor or word out of range')
        key = tuple(sorted((i, v) for i, v in words.items() if v))
        if key_valid(key):
            keys.add((stage, key))


def read_cache(path, keys):
    d = open(path, 'rb').read()
    if d[:8] != b'SMSGXPB1' or len(d) < 20:
        sys.exit(f'{path}: not a program cache')
    size = struct.unpack_from('<I', d, 16)[0]
    if size != KEY_SIZE:
        sys.exit(f'{path}: keys of {size} bytes, not {KEY_SIZE}')
    p = 20
    while p + 8 + size + 8 <= len(d):
        words = struct.unpack_from(f'<{WORDS}I', d, p + 8)
        length = struct.unpack_from('<I', d, p + 8 + size + 4)[0]
        if length > 64 << 20:
            break   # a torn record: what follows is out of step (as programCacheLoad)
        p += 8 + size + 8 + length
        key = tuple((i, v) for i, v in enumerate(words) if v)
        if not key_valid(key):
            break
        keys.add((ANY, key))


def leb(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        out.append(b | (0x80 if v else 0))
        if not v:
            return out


def read_table(path, keys):
    """the keys of a table this script wrote (--keep)"""
    text = open(path).read()
    m = re.search(r'kWarmKeys\[\] = \{(.*?)\};', text, re.S)
    if not m or f'kWarmFormat = {FORMAT}' not in text or f'kWarmKeySize = {KEY_SIZE}' not in text:
        sys.exit(f'{path}: not a table of this format: leave out --keep')
    d = bytes(int(x) for x in m.group(1).replace('\n', ' ').split(',') if x.strip())
    if len(d) < 2:
        return
    count = struct.unpack_from('<H', d)[0]
    p, programs = 2, []
    for _ in range(count):
        n = d[p]
        p += 1
        words = []
        for _ in range(n):
            i = d[p]
            p += 1
            v, shift = 0, 0
            while True:
                v |= (d[p] & 0x7F) << shift
                shift += 7
                p += 1
                if not d[p - 1] & 0x80:
                    break
            words.append((i, v))
        programs.append(tuple(words))
    staged = set()
    while p + 4 <= len(d):
        stage, n = struct.unpack_from('<HH', d, p)
        p += 4
        for _ in range(n):
            i = struct.unpack_from('<H', d, p)[0]
            p += 2
            keys.add((stage, programs[i]))
            staged.add(i)
    for i, k in enumerate(programs):
        if i not in staged:
            keys.add((ANY, k))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('recordings', nargs='*')
    ap.add_argument('--game', choices=sorted(OUT), required=True)
    ap.add_argument('--cache', nargs='*', default=[])
    ap.add_argument('--keep', action='store_true', help='add to the keys already in the output file')
    ap.add_argument('-o', '--output')
    a = ap.parse_args()
    out_path = a.output or OUT[a.game]
    keys = set()
    if a.keep and os.path.exists(out_path):
        read_table(out_path, keys)
    for r in a.recordings:
        read_recording(r, keys)
    for c in a.cache:
        read_cache(c, keys)
    staged = {k for s, k in keys if s != ANY}
    keys = {(s, k) for s, k in keys if s != ANY or k not in staged}
    # Each program once: its count of nonzero words, then each as its index and its value (LEB128); then each
    # floor: its number and its count of programs (16 bits each), then their indices (16 bits each). The rest
    # are any floor's (kept under none).
    programs = sorted({k for _, k in keys})
    if len(programs) > 0xFFFF:
        sys.exit('more than 65535 programs')
    index = {k: i for i, k in enumerate(programs)}
    out = bytearray(struct.pack('<H', len(programs)))
    for words in programs:
        out.append(len(words))
        for i, v in words:
            out.append(i)
            out += leb(v)
    stages = sorted({s for s, _ in keys if s != ANY})
    for stage in stages:
        mine = sorted(index[k] for s, k in keys if s == stage)
        out += struct.pack('<HH', stage, len(mine))
        for i in mine:
            out += struct.pack('<H', i)
    unstaged = sum(1 for k in programs if k not in staged)
    with open(out_path, 'w') as f:
        f.write(f'// The shader program keys {"Pokemon XD" if a.game == "xd" else "Pokemon Colosseum"} is known to draw with, '
                'for sms_gx\'s shader warm-up\n'
                '// (GXPC_SetShaderKeys, host/gx_glue.cpp). Made by tools/gx/shader_keys.py: do not edit.\n'
                f'// {len(programs)} programs: {len(programs) - unstaged} on {len(stages)} floors, {unstaged} from program caches\n'
                f'static const uint32_t kWarmLayout = {layout()}, kWarmKeySize = {KEY_SIZE}, kWarmFormat = {FORMAT};\n'
                'static const uint8_t kWarmKeys[] = {\n')
        for i in range(0, len(out), 32):
            f.write('    ' + ','.join(str(b) for b in out[i:i + 32]) + ',\n')
        f.write('};\n')
    print(f'{os.path.relpath(out_path, ROOT)}: {len(programs)} programs, {len(stages)} floors, {len(out)} bytes')


if __name__ == '__main__':
    main()
