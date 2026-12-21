@ A minimal Game Pak: the header's branch, then a stack and main (mGBA's built-in BIOS starts it).
.section .text.start, "ax"
.arm
.global _start
_start:
    b real_start
    .fill 188, 1, 0
real_start:
    ldr sp, =0x03007F00
    bl main
1:  b 1b
