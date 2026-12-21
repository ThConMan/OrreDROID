/* JOY Bus echo: each word the GameCube writes comes back XORed with 0xA5A5A5A5 at its next read,
 * and the screen gets a line in the word's colour. */
#define REG16(a) (*(volatile unsigned short*)(a))
#define REG32(a) (*(volatile unsigned int*)(a))
#define DISPCNT 0x04000000
#define RCNT 0x04000134
#define JOYCNT 0x04000140
#define JOY_RECV 0x04000150
#define JOY_TRANS 0x04000154
#define JOYSTAT 0x04000158
/* mGBA picks the save type from this string, as a real Game Pak's library leaves it */
__attribute__((used)) static const char save_type[] = "SRAM_V113";
int main(void)
{
    /* the save: a boot count at SRAM's first byte, and "COLO" after it */
    volatile unsigned char* sram = (volatile unsigned char*)0x0E000000;
    unsigned char boots = (sram[1] == 'C' && sram[2] == 'O') ? sram[0] : 0;
    sram[0] = (unsigned char)(boots + 1); sram[1] = 'C'; sram[2] = 'O'; sram[3] = 'L'; sram[4] = 'O';
    /* a steady tone: square channel 1 at 2048 - 131072/440 (about 440 Hz), both sides, full volume */
    REG16(0x04000084) = 0x0080;        /* SOUNDCNT_X: sound on */
    REG16(0x04000080) = 0x1177;        /* SOUNDCNT_L: channel 1 left and right, volume 7 */
    REG16(0x04000082) = 0x0002;        /* SOUNDCNT_H: PSG at 100% */
    REG16(0x04000062) = 0xF080;        /* SOUND1CNT_H: envelope 15, 50% duty */
    REG16(0x04000064) = 0x8000 | (2048 - 131072 / 440);   /* SOUND1CNT_X: start */
    volatile unsigned short* vram = (volatile unsigned short*)0x06000000;
    REG16(DISPCNT) = 0x0403;           /* mode 3, BG2 */
    REG16(RCNT) = 0xC000;              /* JOY Bus */
    REG32(JOY_TRANS) = 0x12345678;
    REG16(JOYSTAT) = 0x0010;           /* a general purpose flag the GameCube can see */
    unsigned n = 0;
    for (int y = 0; y < 160; y++)
        for (int x = 0; x < 240; x++) vram[y * 240 + x] = (unsigned short)((x * 31 / 239) | ((y * 31 / 159) << 5) | (12 << 10));
    unsigned shown = 0xFFFF;
    for (;;) {
        /* a box that shows the buttons held: each bit a colour (drawn when they change) */
        unsigned keys = ~REG16(0x04000130) & 0x3FF;
        if (keys != shown) {
            shown = keys;
            unsigned short c = (unsigned short)(keys ? ((keys & 0x1F) | ((keys >> 5) << 10) | 0x3E0) : 0);
            for (int y = 60; y < 100; y++) for (int x = 100; x < 140; x++) vram[y * 240 + x] = c;
        }
        if (REG16(JOYCNT) & 2) {
            unsigned v = REG32(JOY_RECV);
            REG16(JOYCNT) = 2;         /* seen */
            REG32(JOY_TRANS) = v ^ 0xA5A5A5A5u;
            for (int x = 0; x < 240; x++) vram[(n % 160) * 240 + x] = (unsigned short)v;
            n++;
        }
    }
}
