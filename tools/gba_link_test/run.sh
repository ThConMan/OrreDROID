#!/bin/sh
# The GBA link's own test, with no Nintendo files: a small Game Pak (main.c, crt0.s) that answers the
# GameCube's JOY Bus writes, booted by mGBA's own BIOS, and joytest.c sending it commands through the
# port's GBA core (build/host/gba_core.o, which tools/link.py makes). Run after ./build.sh:
#   tools/gba_link_test/run.sh
# The Game Pak works with the game too: COLO_GBA_BIOS=builtin COLO_GBA2=build/gba_link_test/joyecho.gba
# COLO_GBA_POWER=on puts it on socket 2 (its screen, a tone, its buttons, a save that counts boots).
set -e
P=$(cd "$(dirname "$0")/../.." && pwd)
. "$P/tools/env.sh"
O=$P/build/gba_link_test
mkdir -p "$O"
CC=${COLO_CLANG:-clang}
# the linker for the GBA's ARM code: LLVM's (COLO_LLD="zig ld.lld" with zig's clang)
LLD=${COLO_LLD:-ld.lld}
ARM="--target=arm-none-eabi -mcpu=arm7tdmi -marm -O2"
$CC $ARM -c "$P/tools/gba_link_test/crt0.s" -o "$O/crt0.o"
$CC $ARM -ffreestanding -fno-builtin -c "$P/tools/gba_link_test/main.c" -o "$O/main.o"
$LLD -T "$P/tools/gba_link_test/link.ld" "$O/crt0.o" "$O/main.o" -o "$O/joyecho.elf"
$PY -I - "$O/joyecho.elf" "$O/joyecho.gba" <<'PY'
# the ELF's loaded segments as a flat image from 0x08000000, the Game Pak's address
import struct, sys
d = open(sys.argv[1], 'rb').read()
phoff = struct.unpack_from('<I', d, 0x1C)[0]; size, count = struct.unpack_from('<HH', d, 0x2A)
img = bytearray()
for i in range(count):
    kind, off, va, _, filesz, _, _, _ = struct.unpack_from('<8I', d, phoff + i * size)
    if kind != 1 or not filesz: continue
    at = va - 0x08000000
    img += bytes(max(0, at + filesz - len(img)))
    img[at:at + filesz] = d[off:off + filesz]
open(sys.argv[2], 'wb').write(bytes(img))
PY
gcc -O1 -o "$O/joytest" "$P/tools/gba_link_test/joytest.c" "$P/build/host/gba_core.o" -lpthread -lm
"$O/joytest" "$O/joyecho.gba"
