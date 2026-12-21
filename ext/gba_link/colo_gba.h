/* The port's GBA core: one mGBA core per Game Boy Advance on a controller socket (host/gba.c).
 *
 * Built with mGBA (ext/mgba) into one object whose only global names are these colo_mgba_*
 * functions (tools/link.py), since mGBA's own names (GBAReset, ...) are also the game's.
 * Every call on a core comes from one thread, the one that runs it. */
#ifndef COLO_MGBA_H
#define COLO_MGBA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ColoGBA ColoGBA;

#define COLO_GBA_WIDTH 240
#define COLO_GBA_HEIGHT 160

/* GBA buttons (KEYINPUT's bits) */
enum {
    COLO_GBA_A = 0x001, COLO_GBA_B = 0x002, COLO_GBA_SELECT = 0x004, COLO_GBA_START = 0x008,
    COLO_GBA_RIGHT = 0x010, COLO_GBA_LEFT = 0x020, COLO_GBA_UP = 0x040, COLO_GBA_DOWN = 0x080,
    COLO_GBA_R = 0x100, COLO_GBA_L = 0x200,
};

/* A powered-off GBA with the BIOS in `bios` (a dump of the console's, 16 KiB; NULL: mGBA's own,
 * for tests, which can't take a program from the GameCube) and the Game Pak
 * `rom` (NULL: none), its save in `save` (made when missing; NULL: none). On failure NULL, with
 * the reason in err. */
ColoGBA* colo_mgba_new(const char* bios, const char* rom, const char* save, char* err, size_t errlen);
void colo_mgba_free(ColoGBA* g);   /* writes the save first */

/* Power on (or off and on again): the BIOS starts. */
void colo_mgba_reset(ColoGBA* g);

/* Run `cycles` of the GBA's clock (colo_mgba_frequency a second); returns how many it ran, which
 * can be a few more. */
int64_t colo_mgba_run(ColoGBA* g, int32_t cycles);
uint32_t colo_mgba_frequency(const ColoGBA* g);

/* A JOY Bus command as the GameCube sends it: data[0] the command (0x00 status, 0xFF reset,
 * 0x14 read, 0x15 write), data[1..4] a write's word. The reply goes into data and its length is
 * returned (3, 5 or 1), or 0 when the GBA isn't in JOY Bus mode (the cable gets no answer). */
int colo_mgba_joybus(ColoGBA* g, uint8_t data[5]);

void colo_mgba_set_keys(ColoGBA* g, uint16_t keys);

/* Whether the GBA's serial port is in JOY Bus mode, so it answers the cable: a GBA that isn't (a
 * program that has turned it off, a game that never turned it on) gives the GameCube no answer, and
 * so isn't there for it. Read from another thread too (a flag). */
int colo_mgba_listening(const ColoGBA* g);

/* Called at the end of each frame the GBA draws, with the picture (RGBA8, row 0 at the top). */
typedef void (*ColoGBAFrame)(void* ctx, const uint8_t* rgba, unsigned width, unsigned height);
void colo_mgba_on_frame(ColoGBA* g, ColoGBAFrame cb, void* ctx);

/* The sound made so far: up to `frames` stereo frames (left, right) into out; the count read.
 * The rate is colo_mgba_audio_rate's. */
size_t colo_mgba_audio(ColoGBA* g, int16_t* out, size_t frames);
unsigned colo_mgba_audio_rate(const ColoGBA* g);

/* Write the save now if the game changed it (it is also written a moment after each change). */
void colo_mgba_flush_save(ColoGBA* g);

/* The Game Pak's title from its header ("" without one), and whether it is an e-Reader. */
const char* colo_mgba_title(const ColoGBA* g);
int colo_mgba_has_ereader(const ColoGBA* g);
/* An e-Reader card's dot code (a .raw/.bin scan) for the e-Reader to read next. */
int colo_mgba_ereader_card(ColoGBA* g, const void* data, size_t size);

/* mGBA's warnings and errors go here (level: 1 fatal, 2 error, 4 warning); default: dropped. */
void colo_mgba_set_log(void (*fn)(int level, const char* message));

#ifdef __cplusplus
}
#endif

#endif
