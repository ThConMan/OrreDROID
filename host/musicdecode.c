/* The player's music files for host/music.c: Ogg Vorbis, MP3, FLAC and WAV, read as 16-bit stereo at the file's own
 * rate, with the loop the file asks for.
 *
 * The decoders are ext/audio_decoders' single-file libraries (stb_vorbis, dr_mp3, dr_flac, dr_wav; public domain),
 * built here and nowhere else. A loop comes from the file: Ogg and FLAC comments LOOPSTART with LOOPLENGTH or LOOPEND
 * (in samples, as RPG Maker and vgmstream write them), or a WAV's smpl chunk (its first loop; the chunk counts in
 * samples, as loop editors write it). Mono plays on both sides; past two channels, the first two play. An MP3 is trimmed to
 * the samples its encoder was given, as its Xing or Info frame's LAME tag says (mp3_gapless), so that it loops without a gap.
 * A file's ReplayGain (REPLAYGAIN_TRACK_GAIN, an Ogg or FLAC comment or an MP3's ID3v2 TXXX frame) sets its gain, so a
 * loud modern master plays nearer the game's own music. */
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wunused-value"
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "../ext/stb/stb_vorbis.c"
#define DR_MP3_IMPLEMENTATION
#include "../ext/audio_decoders/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "../ext/audio_decoders/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "../ext/audio_decoders/dr_wav.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
/* (stb_vorbis leaves its one-letter macros defined for the code after it) */
#undef L
#undef C
#undef R

#include "musicdecode.h"

enum { OGG = 1, MP3, FLAC, WAV };

static int has_ext(const char* path, const char* ext)
{
    size_t n = strlen(path), e = strlen(ext);
    if (n < e) return 0;
    for (size_t i = 0; i < e; i++)
        if (tolower((unsigned char)path[n - e + i]) != ext[i]) return 0;
    return 1;
}

int colo_dec_supported(const char* name)
{
    return has_ext(name, ".ogg") || has_ext(name, ".mp3") || has_ext(name, ".flac") || has_ext(name, ".wav");
}

typedef struct { uint64_t start, length, end; double gain; int has_gain; } Tags;   /* (UINT64_MAX: not said) */
#define NO_TAGS {UINT64_MAX, UINT64_MAX, UINT64_MAX, 0, 0}

/* n bytes at c start with name (lower case), any case */
static int starts(const char* c, size_t n, const char* name)
{
    size_t m = strlen(name);
    if (n < m) return 0;
    for (size_t i = 0; i < m; i++) if (tolower((unsigned char)c[i]) != name[i]) return 0;
    return 1;
}

/* a ReplayGain value, "-7.23 dB", into t */
static void read_gain(const char* c, size_t n, Tags* t)
{
    char v[32];
    if (n >= sizeof v) n = sizeof v - 1;
    memcpy(v, c, n);
    v[n] = 0;
    char* e;
    const double g = strtod(v, &e);
    if (e != v && g > -60 && g < 30) { t->gain = g; t->has_gain = 1; }
}

/* one comment, "NAME=value": LOOPSTART, LOOPLENGTH, LOOPEND and REPLAYGAIN_TRACK_GAIN, any case */
static void read_comment(const char* c, size_t n, Tags* t)
{
    static const char* const names[3] = {"loopstart=", "looplength=", "loopend="};
    uint64_t* into[3] = {&t->start, &t->length, &t->end};
    if (starts(c, n, "replaygain_track_gain=")) { read_gain(c + 22, n - 22, t); return; }
    for (int k = 0; k < 3; k++) {
        size_t m = strlen(names[k]);
        if (n <= m || !starts(c, n, names[k]) || !isdigit((unsigned char)c[m])) continue;
        uint64_t v = 0;
        for (size_t i = m; i < n && isdigit((unsigned char)c[i]); i++) v = v * 10 + (uint64_t)(c[i] - '0');
        *into[k] = v;
    }
}

/* the loop the comments asked for, into d: from LOOPSTART to LOOPSTART + LOOPLENGTH or to LOOPEND (else the file's end) */
static void comment_loop(ColoDec* d, uint64_t start, uint64_t length, uint64_t end)
{
    if (start == UINT64_MAX) return;
    uint64_t stop = length != UINT64_MAX ? start + length : end != UINT64_MAX ? end : d->total;
    if (d->total && stop > d->total) stop = d->total;
    if (stop > start) { d->loop_start = start; d->loop_end = stop; }
}

/* An MP3's ReplayGain, in its ID3v2 tag (the n bytes at b): a TXXX frame REPLAYGAIN_TRACK_GAIN, in Latin-1 or UTF-8 */
static void mp3_gain(const unsigned char* b, size_t n, Tags* t)
{
    static const char name[] = "replaygain_track_gain";
    const size_t m = sizeof name - 1;
    for (size_t i = 0; i + m + 2 < n; i++) {
        if (!starts((const char*)b + i, n - i, name) || b[i + m] != 0) continue;
        size_t v = i + m + 1, e = v;
        while (e < n && b[e]) e++;
        read_gain((const char*)b + v, e - v, t);
        return;
    }
}

/* An MP3's gapless trim, from its LAME tag (in the Info or Xing frame, the first): the encoder's delay and padding, and the
 * frames the file has. dr_mp3 (0.6) decodes that first frame as 1152 samples of silence, and every MP3 decoder lags 529
 * samples behind (the MDCT's overlap), so the file's own first sample is decoded frame 1152 + delay + 529, and it has
 * frames * 1152 - delay - padding of them. 1 and the trim, or 0 for a file without the tag (played whole, its length
 * not known: the file isn't read through to count it). Its ReplayGain too, into t. */
static int mp3_gapless(const char* path, uint64_t* first, uint64_t* count, Tags* t)
{
    unsigned char b[8192];
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(b, 1, sizeof b, f), at = 0;
    if (n >= 10 && !memcmp(b, "ID3", 3)) {   /* an ID3v2 tag first: its size is four 7-bit bytes */
        at = 10 + ((size_t)(b[6] & 127) << 21 | (size_t)(b[7] & 127) << 14 | (size_t)(b[8] & 127) << 7 | (b[9] & 127));
        mp3_gain(b, at < n ? at : n, t);
        if (b[5] & 0x10) at += 10;   /* (and a footer) */
        if (at + 4096 > n) {
            fseek(f, (long)at, SEEK_SET);
            n = fread(b, 1, sizeof b, f);
            at = 0;
        }
    }
    fclose(f);
    while (at + 4 < n && !(b[at] == 0xFF && (b[at + 1] & 0xE0) == 0xE0)) at++;   /* the first frame's sync */
    size_t tag = 0;
    for (size_t i = at + 4; i + 12 < n && i < at + 64 && !tag; i++)
        if (!memcmp(b + i, "Xing", 4) || !memcmp(b + i, "Info", 4)) tag = i;
    if (!tag) return 0;
    const uint32_t flags = (uint32_t)b[tag + 4] << 24 | (uint32_t)b[tag + 5] << 16 | (uint32_t)b[tag + 6] << 8 | b[tag + 7];
    if (!(flags & 1)) return 0;   /* (no frame count) */
    const uint64_t frames = (uint64_t)b[tag + 8] << 24 | (uint64_t)b[tag + 9] << 16 | (uint64_t)b[tag + 10] << 8 | b[tag + 11];
    size_t lame = 0;
    for (size_t i = tag + 8; i + 24 < n && i < tag + 200 && !lame; i++)
        if (!memcmp(b + i, "LAME", 4) || !memcmp(b + i, "Lavc", 4) || !memcmp(b + i, "Lavf", 4)) lame = i;
    if (!lame) return 0;
    const uint64_t delay = (uint64_t)b[lame + 21] << 4 | b[lame + 22] >> 4, padding = (uint64_t)(b[lame + 22] & 15) << 8 | b[lame + 23];
    if (frames * 1152 <= delay + padding) return 0;
    *first = 1152 + delay + 529;
    *count = frames * 1152 - delay - padding;
    return 1;
}

static void flac_meta(void* user, drflac_metadata* m)
{
    Tags* l = user;
    if (m->type != DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) return;
    drflac_vorbis_comment_iterator it;
    drflac_init_vorbis_comment_iterator(&it, m->data.vorbis_comment.commentCount, m->data.vorbis_comment.pComments);
    const char* c;
    drflac_uint32 n;
    while ((c = drflac_next_vorbis_comment(&it, &n)) != NULL) read_comment(c, n, l);
}

int colo_dec_open(ColoDec* d, const char* path)
{
    memset(d, 0, sizeof *d);
    Tags t = NO_TAGS;
    if (has_ext(path, ".ogg")) {
        int err = 0;
        stb_vorbis* v = stb_vorbis_open_filename(path, &err, NULL);
        if (!v) return 0;
        stb_vorbis_info info = stb_vorbis_get_info(v);
        d->kind = OGG; d->h = v; d->rate = info.sample_rate; d->channels = (unsigned)info.channels;
        d->total = stb_vorbis_stream_length_in_samples(v);
        stb_vorbis_comment c = stb_vorbis_get_comment(v);
        for (int i = 0; i < c.comment_list_length; i++) read_comment(c.comment_list[i], strlen(c.comment_list[i]), &t);
    } else if (has_ext(path, ".mp3")) {
        drmp3* m = malloc(sizeof *m);
        if (!m || !drmp3_init_file(m, path, NULL)) { free(m); return 0; }
        d->kind = MP3; d->h = m; d->rate = m->sampleRate; d->channels = m->channels;
        uint64_t first, count;
        if (mp3_gapless(path, &first, &count, &t) && drmp3_seek_to_pcm_frame(m, first)) { d->first = first; d->total = count; }
    } else if (has_ext(path, ".flac")) {
        drflac* f = drflac_open_file_with_metadata(path, flac_meta, &t, NULL);
        if (!f) return 0;
        d->kind = FLAC; d->h = f; d->rate = f->sampleRate; d->channels = f->channels; d->total = f->totalPCMFrameCount;
    } else if (has_ext(path, ".wav")) {
        drwav* w = malloc(sizeof *w);
        if (!w || !drwav_init_file_with_metadata(w, path, 0, NULL)) { free(w); return 0; }
        d->kind = WAV; d->h = w; d->rate = w->sampleRate; d->channels = w->channels; d->total = w->totalPCMFrameCount;
        for (drwav_uint32 i = 0; i < w->metadataCount; i++) {
            const drwav_metadata* m = &w->pMetadata[i];
            if (m->type != drwav_metadata_type_smpl || !m->data.smpl.sampleLoopCount) continue;
            t.start = m->data.smpl.pLoops[0].firstSampleByteOffset;
            t.end = (uint64_t)m->data.smpl.pLoops[0].lastSampleByteOffset + 1;   /* (the chunk's end is its last sample) */
            break;
        }
    } else return 0;
    if (!d->rate || !d->channels) { colo_dec_close(d); return 0; }
    comment_loop(d, t.start, t.length, t.end);
    d->gain = t.has_gain ? (float)pow(10.0, t.gain / 20) : 1;
    return 1;
}

/* up to n frames as interleaved stereo; fewer at the end */
uint64_t colo_dec_read(ColoDec* d, int16_t* out, uint64_t n)
{
    enum { CHUNK = 1024, MOST_CH = 8 };
    int16_t tmp[CHUNK * MOST_CH];
    const unsigned ch = d->channels;
    uint64_t done = 0;
    if (ch > MOST_CH) return 0;
    while (done < n) {
        uint64_t want = n - done < CHUNK ? n - done : CHUNK, got = 0;
        if (d->first && want > d->total - d->pos) want = d->total - d->pos;   /* (a trimmed MP3's end) */
        if (!want) break;
        int16_t* into = ch == 2 ? out + done * 2 : tmp;
        switch (d->kind) {
        case OGG: { int r = stb_vorbis_get_samples_short_interleaved(d->h, (int)ch, into, (int)(want * ch)); got = r > 0 ? (uint64_t)r : 0; break; }
        case MP3: got = drmp3_read_pcm_frames_s16(d->h, want, into); break;
        case FLAC: got = drflac_read_pcm_frames_s16(d->h, want, into); break;
        case WAV: got = drwav_read_pcm_frames_s16(d->h, want, into); break;
        }
        if (ch != 2)
            for (uint64_t i = 0; i < got; i++) {
                out[(done + i) * 2] = tmp[i * ch];
                out[(done + i) * 2 + 1] = tmp[i * ch + (ch > 1)];
            }
        done += got;
        d->pos += got;
        if (got < want) break;
    }
    return done;
}

int colo_dec_seek(ColoDec* d, uint64_t frame)
{
    int ok = 0;
    switch (d->kind) {
    case OGG: ok = stb_vorbis_seek(d->h, (unsigned)frame); break;
    case MP3: ok = drmp3_seek_to_pcm_frame(d->h, d->first + frame); break;
    case FLAC: ok = drflac_seek_to_pcm_frame(d->h, frame); break;
    case WAV: ok = drwav_seek_to_pcm_frame(d->h, frame); break;
    }
    if (ok) d->pos = frame;
    return ok;
}

void colo_dec_close(ColoDec* d)
{
    switch (d->kind) {
    case OGG: stb_vorbis_close(d->h); break;
    case MP3: drmp3_uninit(d->h); free(d->h); break;
    case FLAC: drflac_close(d->h); break;
    case WAV: drwav_uninit(d->h); free(d->h); break;
    }
    memset(d, 0, sizeof *d);
}
