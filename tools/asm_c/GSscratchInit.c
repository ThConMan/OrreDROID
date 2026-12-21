/* Scratch blocks in the locked cache at 0xE0000000. Retail also moves the stack into
 * the locked cache when blocks are reserved; the port keeps its own stack. */
BOOL GSscratchInit(u8 reservedBlocks)
{
    int i;
    u32 bit = 0x80000000u, n;
    lbl_8047ABE4 = 0;
    lbl_8047ABEC = 0;
    for (i = 0; i < 32; i++) lbl_804018F0[i * 8] = 0xFF;
    LCEnable();
    lbl_8047ABD8 = (u32)reservedBlocks << 9;
    lbl_8047ABE0 = (u8*)0xE0000000u;
    if (reservedBlocks) {
        for (n = reservedBlocks; n; n--) { lbl_8047ABEC |= bit; bit >>= 1; }
        lbl_804018F0[0] = 0;
        lbl_804018F0[1] = reservedBlocks;
    }
    lbl_8047ABE8 = 0;
    return 1;
}
