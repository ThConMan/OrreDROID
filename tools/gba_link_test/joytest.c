/* The GBA core (build/host/gba_core.o) driven as the GameCube drives it: status, then 200 writes each read back
 * through the test Game Pak (main.c), a reset, and a check that frames and sound came out. */
#include "../../ext/gba_link/colo_gba.h"
#include <stdio.h>
#include <string.h>
static int frames; static unsigned char last[240 * 160 * 4];
static void on_frame(void* c, const uint8_t* rgba, unsigned w, unsigned h) { (void)c; frames++; memcpy(last, rgba, w * h * 4); }
static void lg(int l, const char* m) { printf("log %d: %s\n", l, m); }
static int cmd(ColoGBA* g, unsigned char c, unsigned w, unsigned char* out)
{
    unsigned char d[5] = {c, w, w >> 8, w >> 16, w >> 24};
    int n = colo_mgba_joybus(g, d);
    memcpy(out, d, 5);
    colo_mgba_run(g, 16777216 / 1000);   /* a millisecond for the GBA's program */
    return n;
}
int main(int argc, char** argv)
{
    char err[256];
    colo_mgba_set_log(lg);
    ColoGBA* g = colo_mgba_new(NULL, argv[1], NULL, err, sizeof err);
    if (!g) { printf("new: %s\n", err); return 1; }
    colo_mgba_on_frame(g, on_frame, 0);
    colo_mgba_reset(g);
    printf("freq %u audio %u title '%s'\n", colo_mgba_frequency(g), colo_mgba_audio_rate(g), colo_mgba_title(g));
    colo_mgba_run(g, 280896 * 20);   /* twenty frames: the program draws its screen first */
    unsigned char r[5]; int n, fails = 0;
    n = cmd(g, 0x00, 0, r); printf("status: %d bytes %02x %02x %02x\n", n, r[0], r[1], r[2]);
    if (n != 3 || r[0] != 0 || r[1] != 4) fails++;
    n = cmd(g, 0x14, 0, r); printf("read before: %d bytes %02x%02x%02x%02x stat %02x\n", n, r[3], r[2], r[1], r[0], r[4]);
    if (n != 5 || r[0] != 0x78 || r[3] != 0x12) fails++;
    for (unsigned i = 0; i < 200; i++) {
        unsigned w = 0x01020304u * (i + 1) ^ (i << 13);
        n = cmd(g, 0x15, w, r); if (n != 1) { printf("write %u: %d bytes\n", i, n); fails++; }
        n = cmd(g, 0x14, 0, r);
        unsigned got = r[0] | r[1] << 8 | r[2] << 16 | (unsigned)r[3] << 24;
        if (n != 5 || got != (w ^ 0xA5A5A5A5u)) { printf("echo %u: wrote %08x read %08x (%d)\n", i, w, got, n); fails++; }
    }
    n = cmd(g, 0xFF, 0, r); printf("reset: %d bytes %02x %02x %02x\n", n, r[0], r[1], r[2]);
    colo_mgba_run(g, 280896 * 2);
    int lit = 0; for (int i = 0; i < 240 * 160; i++) lit += last[i * 4] | last[i * 4 + 1] | last[i * 4 + 2] ? 1 : 0;
    int16_t au[4096]; size_t a = colo_mgba_audio(g, au, 2048);
    printf("frames %d, lit pixels %d, audio frames %zu, failures %d\n", frames, lit, a, fails);
    colo_mgba_free(g);
    return fails != 0;
}
