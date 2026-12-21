#!/usr/bin/env python3
"""Retype R_X86_64_32S relocations as R_X86_64_32 in a game object.

Game code is x32: it addresses memory with 32-bit registers (addr32), so a
displacement wraps at 4 GiB whether the linker treats it as signed or not. The
retail addresses above 2 GiB (0x80000000..) then link without overflow errors."""
import struct, sys
p = sys.argv[1]
b = bytearray(open(p, 'rb').read())
assert b[:4] == b'\x7fELF' and b[4] == 2, 'ELF64 expected'
shoff, = struct.unpack_from('<Q', b, 0x28); shentsize, shnum = struct.unpack_from('<HH', b, 0x3A)
n = 0
for i in range(shnum):
    o = shoff + i * shentsize
    typ, = struct.unpack_from('<I', b, o + 4)
    if typ != 4: continue  # SHT_RELA
    off, size, entsize = struct.unpack_from('<Q', b, o + 0x18)[0], struct.unpack_from('<Q', b, o + 0x20)[0], struct.unpack_from('<Q', b, o + 0x38)[0]
    for r in range(off, off + size, entsize):
        info, = struct.unpack_from('<Q', b, r + 8)
        if info & 0xFFFFFFFF == 11:
            struct.pack_into('<Q', b, r + 8, (info & ~0xFFFFFFFF) | 10); n += 1
open(p, 'wb').write(b)
