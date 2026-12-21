#!/usr/bin/env python3
"""Make a stand-in disc image with no game data at all, for trying the app where the real one must not go:
blank_disc.py OUT.iso [GAME_ID]. The launcher takes it for a disc; the game starts, and stops at its first missing file."""
import struct, sys
out, game = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else 'GC6E01').encode()
DOL, FST = 0x1000, 0x2000
names = b'blank.bin\0'
fst = struct.pack('>III', 0x01000000, 0, 2) + struct.pack('>III', 0, 0x8000, 32) + names
with open(out, 'wb') as f:
    f.write(game + b'\0\0'); f.seek(0x1C); f.write(struct.pack('>I', 0xC2339F3D)); f.write(b'STAND-IN DISC')
    f.seek(0x420); f.write(struct.pack('>IIII', DOL, FST, len(fst), len(fst)))
    f.seek(DOL); f.write(bytes(0xD8) + struct.pack('>III', 0x80400000, 0x100000, 0x80003100) + bytes(0x1C))   # (a program with nothing but the size of its memory)
    f.seek(FST); f.write(fst)
    f.seek(1459978240 - 1); f.write(b'\0')
