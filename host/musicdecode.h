/* host/musicdecode.c: a player's music file, read as 16-bit stereo at its own rate (host/music.c) */
#ifndef COLO_MUSICDECODE_H
#define COLO_MUSICDECODE_H
#include <stdint.h>

typedef struct {
    int kind;
    void* h;
    unsigned rate, channels;
    uint64_t total;                 /* frames, 0 when the file doesn't say */
    uint64_t loop_start, loop_end;  /* the file's own loop, in frames (loop_end past its last frame), or both 0 */
    uint64_t pos;                   /* the next frame read */
    uint64_t first;                 /* the decoder's frame that is the file's first (an MP3's encoder delay, trimmed) */
    float gain;                     /* its ReplayGain, as a factor (1 without one) */
} ColoDec;

int colo_dec_supported(const char* name);   /* .ogg, .mp3, .flac or .wav */
int colo_dec_open(ColoDec* d, const char* path);
uint64_t colo_dec_read(ColoDec* d, int16_t* out, uint64_t frames);
int colo_dec_seek(ColoDec* d, uint64_t frame);
void colo_dec_close(ColoDec* d);
#endif
