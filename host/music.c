/* Custom soundtrack, a port feature: a music file of the player's plays in place of one of the game's songs.
 *
 * The files are in one folder, COLO_SOUNDTRACK (the launcher's), else colo-port/music (Colosseum) or colo-port/xd/music (XD)
 * beside the memory card in $XDG_DATA_HOME (default ~/.local/share; on Windows %APPDATA%). Each is named for the song
 * it replaces, as the disc names it and as the launcher's Jukebox reads it, any case: Colosseum's song table path
 * (sound/battle2.song is "battle2", which is bgm_archive.fsys's battle2_song), XD's stream archive (stm_bgm_pokecen.fsys
 * is "pokecen", stm_me_me_win.fsys "me_win", stm_me_fanfare00.fsys "me_fanfare00"), or the song's sound id, the
 * number the Jukebox's tracks go by ("123"). Ogg Vorbis, MP3, FLAC or WAV (host/musicdecode.c), at any rate.
 *
 * The game still plays its own song, unheard, so everything it does with it stays as it was: when it starts, fades,
 * pauses and stops, what waits for it to end. The file plays while it does, from its start each time the game starts
 * the song, and stops with it; a song the game plays again from its start (a new play, not its loop) starts the file
 * over. The file loops where it says (host/musicdecode.c), else from its end to its start when the game's song loops
 * (XD's stream says so; for Colosseum, every song but a jingle, me_*), else plays once and then is silent. The
 * Settings screen's Music volume applies to it as to the game's music. How each game's song is followed:
 *
 * - Colosseum plays a song as a MusyX sequence: the sound table (common_rel's, 12-byte rows: flags, 0x80 an effect;
 *   the song's index at +3; the row's work at +8, the sequence's handle at the work's +8) and the song table (8-byte
 *   rows: file id, path). Each 5 ms (colo_music_frame, from port_src/musyx_dsp.c's mix) the replaced songs' rows say
 *   which sequences play them (seqGetPrivateId's two lists of SEQ_INSTANCE: state 1 playing and 2 paused, the index at
 *   +9, the handle at +0xC, the volume group at +0xEB0). Their voices (a synth voice's midiSet is its sequence's
 *   index) mix silently, and the file is mixed in at the sequence's volume: its group's fader (synthMasterFader:
 *   0x30-byte rows, the volume at 0 and the pause volume at +0x14) times the music fader's (group 21).
 * - XD streams a song (GSsnd's stream rows, 0x40 in byte 2, the file row at +6; snd_file's archive id, the stream
 *   archive whose FSYS header has it at +8). Each SndStream of GSsnd's (_sndStreaming, 0x100 bytes: state at +8, the
 *   MusyX stream id at +0xC, the sound id at +0x30, the channel at +0x3B, loop at +0x5C) that plays a replaced song is
 *   followed to its MusyX stream (streamInfo: 0x68 bytes, state at +0xC, 2 once its voice has started, the voice at +0x4C), and
 *   that voice mixes the file's channel in place of the stream's samples, through the stream's own volume, fades,
 *   panning and reverb. The game's play of a stream (_sndPlaySTREAM) tells colo_music_play
 *   (patches/series-xd/571-xd-custom-music.patch): its loop only restarts the stream, and the file plays on.
 *
 * A file plays at its ReplayGain (host/musicdecode.c), times COLO_SOUNDTRACK_GAIN (in dB, 0 as it is: -6 halves every
 * file), so a loud modern master can be brought down to the game's music and its sound effects.
 *
 * A file is read ahead on a thread of its own into two seconds of 32 kHz stereo; until its first part is read (a few
 * milliseconds) the replaced song is silent. The folder is read once, as the game starts: a file added or changed while
 * it runs plays from the next start. COLO_SOUNDTRACK_LOG=1 logs each replaced song as it starts and stops. */
#define _GNU_SOURCE
#include "colo.h"
#include "musicdecode.h"
#include <ctype.h>
#include <math.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define RATE 32000
#define FRAME 160
#define RING 65536u          /* frames read ahead, at most: two seconds */
#define MAX_FILES 1024
#define MAX_SLOTS 6          /* songs replaced at once (a song and the one it crossfades to, a jingle over a paused song) */
#define READ_CHUNK 2048      /* frames read at a time */

typedef struct ColoResampler ColoResampler;   /* resample.c */
ColoResampler* colo_resampler_new(int in_rate, int out_rate);
void colo_resampler_free(ColoResampler* r);
int colo_resample(ColoResampler* r, const s16* in, int frames, s16* out, int max_out);

/* ---------------------------------------------------------------- the files */

typedef struct { char stem[96]; char* path; volatile int bad; } File;   /* bad: it couldn't be read, the game's song plays */
static File files[MAX_FILES];
static int nfiles;
static char folder[1024];
static int logging;
static float trim = 1;               /* COLO_SOUNDTRACK_GAIN, as a factor */

static void music_folder(void)
{
    const char* e = getenv("COLO_SOUNDTRACK");
#if COLO_XD
    const char* sub = "/xd";
#else
    const char* sub = "";
#endif
    if (e && *e) { snprintf(folder, sizeof folder, "%s", e); return; }
#ifdef _WIN32
    const char* ad = getenv("APPDATA");
    snprintf(folder, sizeof folder, "%s/colo-port%s/music", ad && *ad ? ad : ".", sub);
#else
    const char* x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
    if (x && *x) snprintf(folder, sizeof folder, "%s/colo-port%s/music", x, sub);
    else snprintf(folder, sizeof folder, "%s/.local/share/colo-port%s/music", h ? h : ".", sub);
#endif
}

static int by_name(const void* a, const void* b) { return strcmp(*(char* const*)a, *(char* const*)b); }

/* name, lowered, without its extension */
static void stem_of(const char* name, char* out, size_t n)
{
    const char* dot = strrchr(name, '.');
    size_t len = dot ? (size_t)(dot - name) : strlen(name);
    if (len >= n) len = n - 1;
    for (size_t i = 0; i < len; i++) out[i] = (char)tolower((unsigned char)name[i]);
    out[len] = 0;
}

static void scan(void)
{
    music_folder();
    const char* l = getenv("COLO_SOUNDTRACK_LOG");
    logging = l && *l && strcmp(l, "0");
    const char* g = getenv("COLO_SOUNDTRACK_GAIN");
    if (g && *g) {
        const double db = strtod(g, NULL);
        if (db > -60 && db < 30) trim = (float)pow(10.0, db / 20);
    }
    DIR* dir = opendir(folder);
    if (!dir) return;
    char** names = NULL;
    size_t n = 0, cap = 0;
    for (struct dirent* e; (e = readdir(dir));) {
        if (e->d_name[0] == '.' || !colo_dec_supported(e->d_name)) continue;
        if (n == cap) { cap = cap ? cap * 2 : 64; names = realloc(names, cap * sizeof *names); }
        names[n++] = strdup(e->d_name);
    }
    closedir(dir);
    if (n) qsort(names, n, sizeof *names, by_name);
    for (size_t i = 0; i < n; i++) {
        char stem[96];
        stem_of(names[i], stem, sizeof stem);
        int dup = 0;
        for (int k = 0; k < nfiles; k++) dup |= !strcmp(files[k].stem, stem);
        if (dup || nfiles == MAX_FILES) colo_log("music: %s left out: another file is named for that song\n", names[i]);
        else {
            File* f = &files[nfiles++];
            snprintf(f->stem, sizeof f->stem, "%s", stem);
            size_t pn = strlen(folder) + strlen(names[i]) + 2;
            f->path = malloc(pn);
            snprintf(f->path, pn, "%s/%s", folder, names[i]);
        }
        free(names[i]);
    }
    free(names);
}

/* ---------------------------------------------------------------- reading a file ahead (its own thread) */

typedef struct Stream {
    struct Stream* next;
    File* file;
    volatile int loop;                 /* loop the file at its end when it has no loop of its own */
    volatile int ready, ended, failed; /* opened; read to its end (playing once); couldn't be read */
    volatile int stop;                 /* the game is done with it: the reader closes and frees it */
    u64 wr, rd;                        /* frames written and taken, by the reader and the game (atomics) */
    s16 ring[RING * 2];
    ColoDec dec;
    ColoResampler* rs;
    float gain;                        /* the file's ReplayGain and COLO_SOUNDTRACK_GAIN */
} Stream;

static Stream* streams;                /* the reader's: every stream not yet freed */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int reader_started;

static int open_stream(Stream* s)
{
    if (!colo_dec_open(&s->dec, s->file->path)) {
        colo_log("music: %s couldn't be read (not Ogg Vorbis, MP3, FLAC or WAV as its name says?): the game's own song plays\n",
                 s->file->path);
        return 0;
    }
    if (s->dec.rate != RATE && (s->dec.rate < 8000 || !(s->rs = colo_resampler_new((int)s->dec.rate, RATE)))) {
        colo_log("music: %s: its rate (%u Hz) can't be played: the game's own song plays\n", s->file->path, s->dec.rate);
        colo_dec_close(&s->dec);
        return 0;
    }
    s->gain = s->dec.gain * trim;
    return 1;
}

/* read up to n frames of the file at its own rate, through its loop; 0 at the end of a file that doesn't loop */
static u64 read_looped(Stream* s, s16* out, u64 n)
{
    ColoDec* d = &s->dec;
    u64 done = 0;
    int restarts = 0;
    while (done < n) {
        u64 want = n - done;
        if (d->loop_end && d->pos < d->loop_end && d->loop_end - d->pos < want) want = d->loop_end - d->pos;
        u64 got = d->loop_end && d->pos >= d->loop_end ? 0 : colo_dec_read(d, out + done * 2, want);
        done += got;
        if (got == want && !(d->loop_end && d->pos >= d->loop_end)) continue;
        /* the loop's end, or the file's */
        int looping = d->loop_end || s->loop;
        if (!looping || restarts++ > 2) break;   /* (a loop or file with nothing in it) */
        if (!colo_dec_seek(d, d->loop_end ? d->loop_start : 0)) break;
    }
    return done;
}

/* fill the stream's ring as far as it goes; 1 if it read anything */
static int fill(Stream* s)
{
    /* (a chunk comes to at most 4 times as many frames at 32 kHz, from 8 kHz, the lowest rate taken) */
    static s16 in[READ_CHUNK * 2], out[(READ_CHUNK * (RATE / 8000) + 64) * 2];
    const u64 room = RING - (__atomic_load_n(&s->wr, __ATOMIC_ACQUIRE) - __atomic_load_n(&s->rd, __ATOMIC_ACQUIRE));
    const u64 most = s->rs ? (u64)READ_CHUNK * RATE / s->dec.rate + 64 : READ_CHUNK, take = READ_CHUNK;
    if (s->ended || room < most) return 0;
    u64 got = read_looped(s, in, take);
    const s16* from = in;
    u64 frames = got;
    if (s->rs && got) { frames = (u64)colo_resample(s->rs, in, (int)got, out, (int)(sizeof out / 4)); from = out; }
    u64 w = __atomic_load_n(&s->wr, __ATOMIC_RELAXED);
    for (u64 i = 0; i < frames; i++) {
        u64 at = (w + i) % RING;
        if (s->gain == 1) {
            s->ring[at * 2] = from[i * 2];
            s->ring[at * 2 + 1] = from[i * 2 + 1];
        } else for (int c = 0; c < 2; c++) {
            const float v = from[i * 2 + c] * s->gain;
            s->ring[at * 2 + c] = (s16)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    __atomic_store_n(&s->wr, w + frames, __ATOMIC_RELEASE);
    if (got < take) s->ended = 1;
    return got > 0;
}

static void* reader(void* arg)
{
    (void)arg;
    pthread_mutex_lock(&lock);
    for (;;) {
        int busy = 0;
        for (Stream** p = &streams; *p;) {
            Stream* s = *p;
            if (s->stop) {
                *p = s->next;
                pthread_mutex_unlock(&lock);
                if (s->ready) colo_dec_close(&s->dec);
                if (s->rs) colo_resampler_free(s->rs);
                free(s);
                pthread_mutex_lock(&lock);
                continue;
            }
            pthread_mutex_unlock(&lock);
            if (!s->ready && !s->failed) {
                if (open_stream(s)) s->ready = 1; else s->file->bad = s->failed = 1;
            }
            if (s->ready) for (int k = 0; k < 8 && fill(s); k++) busy = 1;
            pthread_mutex_lock(&lock);
            p = &s->next;
        }
        if (!busy) {
            struct timespec t;
            clock_gettime(CLOCK_REALTIME, &t);
            t.tv_nsec += 20 * 1000000L;
            if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&wake, &lock, &t);
        }
    }
    return NULL;
}

static Stream* stream_start(File* f, int loop)
{
    Stream* s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->file = f;
    s->loop = loop;
    pthread_mutex_lock(&lock);
    if (!reader_started) {
        pthread_t t;
        reader_started = !pthread_create(&t, NULL, reader, NULL);
        if (reader_started) pthread_detach(t);
    }
    s->next = streams;
    streams = s;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return s;
}

static void stream_stop(Stream* s)
{
    pthread_mutex_lock(&lock);
    s->stop = 1;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

/* the next frame's samples into out (stereo): 1, or 0 while the file isn't read that far (then nothing is taken) */
static int stream_take(Stream* s, s16* out)
{
    u64 r = __atomic_load_n(&s->rd, __ATOMIC_RELAXED), have = __atomic_load_n(&s->wr, __ATOMIC_ACQUIRE) - r;
    /* COLO_DETERMINISTIC: the game runs as fast as it can, and its sound is the same each run, so it waits for the
     * file (up to 5 s) rather than play silence where the reader has fallen behind */
    for (int waited = 0; colo_det && have < FRAME && !s->ended && !s->failed && waited < 5000; waited++) {
        pthread_mutex_lock(&lock);
        pthread_cond_signal(&wake);
        pthread_mutex_unlock(&lock);
        usleep(1000);
        have = __atomic_load_n(&s->wr, __ATOMIC_ACQUIRE) - r;
    }
    if (have < FRAME && !(s->ended && s->ready) && !s->failed) return 0;
    u64 n = have < FRAME ? have : FRAME;
    for (u64 i = 0; i < n; i++) {
        u64 at = (r + i) % RING;
        out[i * 2] = s->ring[at * 2];
        out[i * 2 + 1] = s->ring[at * 2 + 1];
    }
    memset(out + n * 2, 0, (FRAME - n) * 4);
    __atomic_store_n(&s->rd, r + n, __ATOMIC_RELEASE);
    pthread_mutex_lock(&lock);
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return 1;
}

/* ---------------------------------------------------------------- the songs replaced */

typedef struct { u32 sound; int file, jingle; u32 plays; } Match;   /* jingle: a me_ song; plays: XD's, colo_music_play */
static Match* matches;
static int nmatches, mapped;

#if COLO_XD
/* the replaced song of that sound id, or NULL */
static Match* match_of(u32 sound)
{
    for (int i = 0; i < nmatches; i++) if (matches[i].sound == sound) return &matches[i];
    return NULL;
}
#endif

static int song_stem(u32 sound, char* out, size_t n);   /* (each game's, below) */
static u32 sound_count(void);                            /* 0 while the game hasn't its tables yet */

/* sound id -> file, once the game has its tables: by the song's name, or by the sound id */
static void map_songs(void)
{
    u32 count = sound_count();
    if (!count) return;
    mapped = 1;
    char used[MAX_FILES] = {0};
    for (u32 id = 1; id < count; id++) {
        char stem[96], number[16];
        if (!song_stem(id, stem, sizeof stem)) continue;
        snprintf(number, sizeof number, "%u", id);
        int f = -1;
        for (int k = 0; k < nfiles && f < 0; k++) if (!strcmp(files[k].stem, number)) f = k;
        for (int k = 0; k < nfiles && f < 0; k++) if (!strcmp(files[k].stem, stem)) f = k;
        if (f < 0) continue;
        matches = realloc(matches, (size_t)(nmatches + 1) * sizeof *matches);
        matches[nmatches++] = (Match){id, f, !strncmp(stem, "me_", 3), 0};
        used[f] = 1;
        colo_log("music: %s plays for %s (sound %u)\n", files[f].path, stem, id);
    }
    for (int k = 0; k < nfiles; k++)
        if (!used[k]) colo_log("music: %s: no song of the game's is called %s\n", files[k].path, files[k].stem);
}

typedef struct {
    int used, seen;
    u32 sound, key;
    int file;
    Stream* st;
    int running;          /* the game's song is playing (not paused): the file moves on */
    int seq;              /* Colosseum: the sequence's index; -1 for XD's stream */
    float gain, last;     /* Colosseum: the sequence's volume this frame and the last */
    int out;              /* the frame holds the file's samples */
    s16 frame[FRAME * 2];
} Slot;
static Slot slots[MAX_SLOTS];
static signed char voice_tag[64];   /* XD: by voice, the slot * 2 + channel it plays, or -1 */
static signed char seq_slot[8];     /* Colosseum: by sequence index, the slot that replaces it, or -1 */
static int any;                     /* a slot is in use this frame */

/* the game plays `sound` (as the play `key`); its slot, made if new */
static Slot* follow(u32 sound, u32 key, int file, int loop)
{
    Slot* free_slot = NULL;
    for (int i = 0; i < MAX_SLOTS; i++) {
        Slot* s = &slots[i];
        if (s->used && s->sound == sound && s->key == key) { s->seen = 1; return s; }
        if (!s->used && !free_slot) free_slot = s;
    }
    if (!free_slot || files[file].bad) return NULL;
    Slot* s = free_slot;
    memset(s, 0, sizeof *s);
    s->used = s->seen = 1;
    s->sound = sound; s->key = key; s->file = file; s->seq = -1;
    s->gain = s->last = -1;
    s->st = stream_start(&files[file], loop);
    if (!s->st) { s->used = 0; return NULL; }
    if (logging) colo_log("music: sound %u starts, playing %s\n", sound, files[file].path);
    return s;
}

static void poll_game(void);   /* (each game's, below): follow() each replaced song playing, tag its voices */

static pthread_once_t once = PTHREAD_ONCE_INIT;
static void init(void)
{
    scan();
    if (nfiles) colo_log("music: %d file%s in %s\n", nfiles, nfiles == 1 ? "" : "s", folder);
}

/* Each 5 ms, before the mix (port_src/musyx_dsp.c): which replaced songs play, and their next 160 samples. 1 if any. */
int colo_music_frame(void)
{
    pthread_once(&once, init);
    if (!nfiles) return 0;
    if (!mapped) map_songs();
    if (!nmatches) return 0;
    for (int i = 0; i < MAX_SLOTS; i++) slots[i].seen = slots[i].running = 0;
    memset(voice_tag, -1, sizeof voice_tag);
    memset(seq_slot, -1, sizeof seq_slot);
    poll_game();
    any = 0;
    for (int i = 0; i < MAX_SLOTS; i++) {
        Slot* s = &slots[i];
        if (!s->used) continue;
        if (!s->seen) {
            if (logging) colo_log("music: sound %u stops\n", s->sound);
            stream_stop(s->st);
            s->used = 0;
            continue;
        }
        any = 1;
        s->out = s->running && stream_take(s->st, s->frame);
        if (!s->out) memset(s->frame, 0, sizeof s->frame);
    }
    return any;
}

/* A voice, as the mix comes to it: -1 mixes it as it is; 0 mixes it silently (a replaced sequence's); n > 0 has the
 * voice play the file's samples (colo_music_sample(n, i)) in place of its own (XD's replaced stream) */
int colo_music_voice(u32 voice, u32 midiSet, u32 fxFlag)
{
    if (!any) return -1;
    /* (a file that turns out not to be readable leaves the game's song to play) */
    if (voice < 64 && voice_tag[voice] >= 0) return slots[voice_tag[voice] >> 1].st->failed ? -1 : voice_tag[voice] + 1;
    if (!fxFlag && midiSet < 8 && seq_slot[midiSet] >= 0) return slots[seq_slot[midiSet]].st->failed ? -1 : 0;
    return -1;
}

/* the file's sample i of this frame for that voice (its slot and channel) */
s32 colo_music_sample(int tag, int i)
{
    const int slot = (tag - 1) >> 1, ch = (tag - 1) & 1;
    if (slot < 0 || slot >= MAX_SLOTS || i < 0 || i >= FRAME) return 0;
    return slots[slot].frame[i * 2 + ch];
}

/* Colosseum: sample i of this frame of the files that replace sequences, at their volume, for the left (0) or right
 * (1) side; the Settings screen's Music volume too */
s32 colo_music_bus(int i, int ch)
{
    extern int colo_volume_group(int music);
    if (!any) return 0;
    float sum = 0;
    for (int k = 0; k < MAX_SLOTS; k++) {
        const Slot* s = &slots[k];
        if (!s->used || s->seq < 0 || !s->out) continue;
        const float from = s->last < 0 ? s->gain : s->last, g = from + (s->gain - from) * (float)(i + 1) / FRAME;
        sum += s->frame[i * 2 + ch] * g;
    }
    return sum == 0 ? 0 : (s32)(sum * (float)colo_volume_group(1) / 256.f);
}

#if !COLO_XD
/* ---------------------------------------------------------------- Colosseum: sequences */

#define SOUND_TABLE 0x80478FACu   /* common_rel's sound table (host/packcries.c may give it a bigger copy) */
#define SOUND_COUNT 0x80478FA8u   /* its count's address */
#define SONG_TABLE  0x80478E34u   /* common_rel's song table (snd_song_table.c) */
#define SONG_COUNT  0x80478E30u
#define SEQ_ACTIVE  0x8047AF14u   /* MusyX's playing sequences, and the paused (SEQ_INSTANCE lists) */
#define SEQ_PAUSED  0x8047AF10u
#define FADERS      0x80434E64u   /* synthMasterFader[32] */
#define MUSIC_FADER 21

static u32 sound_count(void)
{
    if (!rd32(SOUND_TABLE) || !rd32(SOUND_COUNT) || !rd32(SONG_TABLE) || !rd32(SONG_COUNT)) return 0;
    return rd32(rd32(SOUND_COUNT));
}

static int song_stem(u32 sound, char* out, size_t n)
{
    gptr row = rd32(SOUND_TABLE) + sound * 12;
    if (rd8(row) & 0x80) return 0;   /* a sound effect */
    u32 song = rd8(row + 3);
    if (song >= rd32(rd32(SONG_COUNT))) return 0;
    gptr path = rd32(rd32(SONG_TABLE) + song * 8 + 4);
    if (!path) return 0;
    const char* p = (const char*)G(path), *slash = strrchr(p, '/');
    stem_of(slash ? slash + 1 : p, out, n);   /* sound/battle2.song: battle2 */
    return out[0] != 0;
}

/* the sequence that plays `handle`: its SEQ_INSTANCE, or 0 */
static gptr sequence(u32 handle)
{
    if (handle == 0xFFFFFFFFu) return 0;
    for (int list = 0; list < 2; list++)
        for (gptr si = rd32(list ? SEQ_PAUSED : SEQ_ACTIVE), n = 0; si && n < 16; si = rd32(si), n++)
            if (rd32(si + 0xC) == (handle & 0x7FFFFFFFu)) return si;
    return 0;
}

static void poll_game(void)
{
    gptr table = rd32(SOUND_TABLE);
    if (!table) return;
    for (int i = 0; i < nmatches; i++) {
        gptr row = table + matches[i].sound * 12, work = rd32(row + 8);
        if (!work) continue;
        u32 handle = rd32(work + 8);
        gptr si = sequence(handle);
        if (!si) continue;
        Slot* s = follow(matches[i].sound, handle, matches[i].file, !matches[i].jingle);
        if (!s) continue;
        const u8 index = rd8(si + 9), group = rd8(si + 0xEB0) & 31;
        s->seq = index;
        s->running = rd8(si + 8) == 1;
        s->last = s->gain;
        s->gain = rdf32(FADERS + group * 0x30) * rdf32(FADERS + group * 0x30 + 0x14) * rdf32(FADERS + MUSIC_FADER * 0x30);
        if (index < 8) seq_slot[index] = (signed char)(s - slots);
    }
}

#else
/* ---------------------------------------------------------------- XD: streams */

#define SOUND_TABLE 0x804E8A24u   /* snd_data (host/xd/cries.c may give it a bigger copy) */
#define SOUND_COUNT 0x804E8A20u   /* snd_data_number */
#define FILE_TABLE  0x804E8844u   /* snd_file */
#define FILE_COUNT  0x804E8840u
#define STREAMS     0x804EB4E0u   /* GSsnd's _sndStreaming, and _maxStreaming */
#define STREAMS_N   0x804EB4E4u
#define STREAM_INFO 0x80457348u   /* MusyX's streamInfo[64] */

typedef struct { u32 id; char stem[96]; } Archive;
static Archive* archives;
static int narchives;

/* an archive `id` for the song stream `name` (its first `l` characters: without ".fsys"), named as the Jukebox names it
 * (xd-disc.js songFile): stm_bgm_pokecen is pokecen, stm_me_me_win me_win; once for each id */
static void add_archive(u32 id, const char* name, size_t l)
{
    if (!id) return;   /* (no archive: stm_bgm_windycity's own header) */
    for (int i = 0; i < narchives; i++)
        if (archives[i].id == id) return;
    const size_t skip = !strncmp(name, "stm_bgm_", 8) ? 8 : 4;
    const char* s = name + skip;
    const int me = l >= skip + 6 && !strncmp(s, "me_me_", 6);
    char stem[96];
    snprintf(stem, sizeof stem, "%s%.*s", me ? "me_" : "", (int)(l - skip - (me ? 6 : 0)), me ? s + 6 : s);
    for (size_t i = 0; stem[i]; i++) stem[i] = (char)tolower((unsigned char)stem[i]);
    archives = realloc(archives, (size_t)(narchives + 1) * sizeof *archives);
    Archive* a = &archives[narchives++];
    a->id = id;
    snprintf(a->stem, sizeof a->stem, "%s", stem);
}

static int song_stream(const char* name, size_t l)
{
    return l > 4 && !strncmp(name, "stm_", 4) && strncmp(name, "stm_se_", 7);
}

/* the disc's song streams (stm_*, but its cries' stm_se_*), by their FSYS id; and by the id gsfsys.toc gives one, which
 * is the one the game opens it by (GSfsys) where they differ: Agate Village's song, stm_bgm_windycity, is 0 in its own
 * header and 0x925 in the toc (sound 1069 plays it), and Realgam Tower's, stm_bgm_country, 0x90C and 0x924 (sound 1073).
 * The toc: "GLLA", the count of its 16-byte rows at +8 and where they are at +0x10; each row the id, then where its name
 * (without ".fsys") is. */
static void read_archives(void)
{
    u32 n = colo_fst_count();
    for (u32 e = 1; e < n; e++) {
        const char* name = colo_fst_name((int)e);
        u32 off, len;
        int dir;
        size_t l = strlen(name);
        if (l < 6 || strcmp(name + l - 5, ".fsys") || !song_stream(name, l - 5)) continue;
        if (!colo_fst_entry((int)e, &off, &len, &dir) || dir || len < 0x60) continue;
        u8 h[16];
        if (colo_disc_read(h, off, 16) != 16 || memcmp(h, "FSYS", 4)) continue;
        add_archive((u32)h[8] << 24 | (u32)h[9] << 16 | (u32)h[10] << 8 | h[11], name, l - 5);
    }
    u32 off, len;
    if (colo_fst_find("/gsfsys.toc", &off, &len) < 0 || len < 0x20 || len > (8u << 20)) return;
    u8* t = malloc(len);
    if (t && colo_disc_read(t, off, len) == (s64)len && !memcmp(t, "GLLA", 4)) {
        const u32 count = (u32)t[8] << 24 | (u32)t[9] << 16 | (u32)t[10] << 8 | t[11];
        const u32 rows = (u32)t[16] << 24 | (u32)t[17] << 16 | (u32)t[18] << 8 | t[19];
        for (u32 i = 0; rows < len && i < count && i < (len - rows) / 16; i++) {
            const u8* r = t + rows + i * 16;
            const u32 id = (u32)r[0] << 24 | (u32)r[1] << 16 | (u32)r[2] << 8 | r[3], at = (u32)r[4] << 24 | (u32)r[5] << 16 | (u32)r[6] << 8 | r[7];
            if (!id || at >= len) continue;
            const char* name = (const char*)t + at;
            const size_t l = strnlen(name, len - at);
            char path[128];
            snprintf(path, sizeof path, "/%.*s.fsys", (int)l, name);
            u32 o, k;
            if (song_stream(name, l) && l < 96 && colo_fst_find(path, &o, &k) >= 0) add_archive(id, name, l);
        }
    }
    free(t);
}

static u32 sound_count(void)
{
    if (!rd32(SOUND_TABLE) || !rd32(SOUND_COUNT) || !rd32(FILE_TABLE) || !rd32(FILE_COUNT)) return 0;
    if (!archives) read_archives();
    return rd32(rd32(SOUND_COUNT));
}

static int song_stem(u32 sound, char* out, size_t n)
{
    gptr row = rd32(SOUND_TABLE) + sound * 12;
    if (!(rd8(row + 2) & 0x40)) return 0;   /* not a stream */
    u32 file = rd16(row + 6);
    if (file >= rd32(rd32(FILE_COUNT))) return 0;
    u32 archive = rd32(rd32(FILE_TABLE) + file * 12);
    for (int i = 0; i < narchives; i++)
        if (archives[i].id == archive) { snprintf(out, n, "%s", archives[i].stem); return 1; }
    return 0;
}

/* GSsnd's _sndPlaySTREAM played `sound` (patches/series-xd/571-xd-custom-music.patch): a new play, from its start */
void colo_music_play(u32 sound)
{
    Match* m = mapped ? match_of(sound) : NULL;
    if (m) m->plays++;
}

static void poll_game(void)
{
    gptr base = rd32(STREAMS);
    u32 n = rd32(STREAMS_N);
    if (!base || n > 64) return;
    for (u32 i = 0; i < n; i++) {
        gptr st = base + i * 0x100;
        u32 state = rd32(st + 8);
        /* 2 to 9 while it starts and plays, 12 and 13 while it starts its loop again */
        if (state < 2 || (state > 9 && state < 12) || state > 13) continue;
        u32 sound = rd32(st + 0x30);
        const Match* m = match_of(sound);
        if (!m) continue;
        gptr master = rd32(st) ? rd32(st) : st;
        /* (a jingle plays once from the first: one shorter than the read-ahead mustn't loop before its header says so) */
        Slot* s = follow(sound, m->plays, m->file, !m->jingle);
        if (!s) continue;
        if (state >= 3) s->st->loop = rd32(master + 0x5C) == 1;   /* (once its header is read) */
        /* its voice: the MusyX stream of its id that plays */
        u32 stid = rd32(st + 0xC);
        for (int k = 0; k < 64; k++) {
            gptr si = STREAM_INFO + (u32)k * 0x68;
            if (rd32(si + 4) != stid || rd8(si + 0xC) != 2) continue;
            u32 voice = rd32(si + 0x4C);
            if (voice < 64) {
                voice_tag[voice] = (signed char)((s - slots) * 2 + (rd8(st + 0x3B) ? 1 : 0));
                s->running = 1;
            }
            break;
        }
    }
}
#endif
