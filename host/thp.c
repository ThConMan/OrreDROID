/* THP movies. The game's THPPlayer (the decomp's src/dolphin/thp, with its read, video and
 * audio threads and the MusyX streams it plays the sound through) runs as game code; this
 * is the SDK decoder it calls: ext/sms_thp's host decoders, which work on game memory in
 * place (its addresses are host addresses). The audio decoder writes host-order samples:
 * they are swapped to the game's byte order. Pressing A skips a movie; COLO_SKIP_MOVIES=1 skips
 * every movie. On a wider screen the two logo movies fill it with their background colour. */
#include <stdlib.h>
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "colo.h"
#include <stdlib.h>

extern int sms_THPInit(void);
extern s32 sms_THPVideoDecode(void* file, void* tileY, void* tileU, void* tileV, void* work);
extern u32 sms_THPAudioDecode(s16* audioBuffer, u8* audioFrame, s32 flag);

int THPInit(void) { return sms_THPInit(); }

/* A picture is decoded on a thread of its own while the game's waits for it. A console takes the sound's interrupts in
 * the middle of the decoder; the port's game thread takes none there, and on a phone that needs 20 ms or more for a
 * picture the sound ran dry between two of them, a crackle all through the movie. The wait takes them, as the one for the
 * GL thread does (colo_audio_gl_wait). */
static struct { gptr file, y, u, v, work; s32 result; int asked, done; } job;
static pthread_mutex_t job_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t job_asked = PTHREAD_COND_INITIALIZER, job_done = PTHREAD_COND_INITIALIZER;

static s32 decode_here(gptr file, gptr y, gptr u, gptr v, gptr work)
{
    s32 r = sms_THPVideoDecode(G(file), G(y), G(u), G(v), G(work));
    static int slow = -1;   /* COLO_MOVIE_SLOW_MS: a movie's pictures as slow as on a slow phone, to try its sound */
    if (slow < 0) slow = getenv("COLO_MOVIE_SLOW_MS") ? atoi(getenv("COLO_MOVIE_SLOW_MS")) : 0;
    if (slow > 0) usleep((useconds_t)slow * 1000);
    return r;
}

static void* decoder(void* p)
{
    (void)p;
    pthread_mutex_lock(&job_lock);
    for (;;) {
        while (!job.asked) pthread_cond_wait(&job_asked, &job_lock);
        job.asked = 0;
        pthread_mutex_unlock(&job_lock);
        const s32 r = decode_here(job.file, job.y, job.u, job.v, job.work);
        pthread_mutex_lock(&job_lock);
        job.result = r;
        job.done = 1;
        pthread_cond_signal(&job_done);
    }
    return NULL;
}

static s32 decode(gptr file, gptr y, gptr u, gptr v, gptr work)
{
    extern void colo_audio_gl_wait(int ended);   /* audio.c */
    static int threaded = -1;   /* (COLO_MOVIE_THREAD=0: on the game's own thread, as before) */
    if (threaded < 0) {
        const char* e = getenv("COLO_MOVIE_THREAD");
        pthread_t t;
        threaded = !colo_det && !(e && !strcmp(e, "0")) && !pthread_create(&t, NULL, decoder, NULL);
        if (threaded) pthread_detach(t);
    }
    if (!threaded) return decode_here(file, y, u, v, work);
    pthread_mutex_lock(&job_lock);
    job.file = file; job.y = y; job.u = u; job.v = v; job.work = work;
    job.done = 0;
    job.asked = 1;
    pthread_cond_signal(&job_asked);
    int long_wait = 0;
    for (int ms = 5; !job.done; ms = 2) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += ms * 1000000L;
        if (until.tv_nsec >= 1000000000L) { until.tv_nsec -= 1000000000L; until.tv_sec++; }
        if (pthread_cond_timedwait(&job_done, &job_lock, &until) != ETIMEDOUT || job.done) continue;
        pthread_mutex_unlock(&job_lock);
        colo_audio_gl_wait(0);
        long_wait = 1;
        pthread_mutex_lock(&job_lock);
    }
    const s32 r = job.result;
    pthread_mutex_unlock(&job_lock);
    if (long_wait) colo_audio_gl_wait(1);
    return r;
}

s32 THPVideoDecode(gptr file, gptr tileY, gptr tileU, gptr tileV, gptr work)
{
    s32 r = decode(file, tileY, tileU, tileV, work);
    if (r) {
        static int n;
        if (n++ < 20) {
            const u8* b = G(file - 12);
            colo_log("movie: THPVideoDecode error %d (frame data at %08x; from its read buffer:", r, file);
            for (int i = 0; i < 28; i++) colo_log(" %02x", b[i]);
            colo_log(")\n");
        }
    }
    return r;
}

u32 THPAudioDecode(gptr buf, gptr frame, s32 flag)
{
    u32 n = sms_THPAudioDecode(G(buf), G(frame), flag);
    u16* p = G(buf);
    for (u32 i = 0; i < n * 2; i++) p[i] = __builtin_bswap16(p[i]);
    return n;
}

/* The logo movies (gs_logo, tpc) are a logo on a plain background, so a wider screen is filled
 * with that background instead of side bars. Each frame is first drawn from three tiny textures
 * of its edge colour: through the same YUV conversion as the movie, so the colours match, and a
 * texture that small is one the renderer stretches across the frame, where it keeps a movie in
 * the 4:3 middle. The middle of the edge columns is the background, also while the logos' rings
 * cross them. XD's logo movies are filled the same way (host/xd/movie.c). */
u8 colo_thp_edge_colour(gptr tex, u32 w, u32 h)
{
    const u8* t = G(tex);
    u32 count[256] = { 0 }, seen = 0, v = 0;
    for (u32 y = 0; y < h; y++) {
        const u8* row = t + (y / 4 * (w / 8)) * 32 + y % 4 * 8;   /* I8: tiles of 8x4 */
        count[row[0]]++;
        count[row[(w / 8 - 1) * 32 + 7]]++;
    }
    while (v < 255 && (seen += count[v]) < h) v++;
    return (u8)v;
}

#if !COLO_XD   /* Colosseum's movie player (XD plays movies with GSmovie) */
/* COLO_SKIP_MOVIES: the movie player reports each movie as played to its end */
extern int __real_THPPlayerOpen(gptr path, int onMemory);
extern u32 __real_THPPlayerGetState(void);
static int skipping;
static int fill_sides;
int __wrap_THPPlayerOpen(gptr path, int onMemory)
{
    skipping = getenv("COLO_SKIP_MOVIES") != NULL;
    fill_sides = path && (strstr(G(path), "gs_logo") || strstr(G(path), "tpc"));
    colo_log("movie: %s%s\n", path ? (const char*)G(path) : "?", skipping ? " (skipped)" : "");
    /* the player (lbl_8046AC60): open at +0xA0, state +0xA4; THPPlayerInit's flag lbl_8047B468 */
    u32 inited = rd32(0x8047B468), was_open = rd32(0x8046AC60 + 0xA0); u8 st = rd8(0x8046AC60 + 0xA4);
    int r = __real_THPPlayerOpen(path, onMemory);
    if (!r)
        colo_log("movie: cannot open %s: %s (player initialized %u, open %u, state %u)\n", path ? (const char*)G(path) : "?",
                 !inited ? "the player is not initialized" : was_open ? "the previous movie is still open" : "file or header",
                 inited, was_open, st);
    return r;
}
/* A (newly pressed) or fast-forward's buttons held (pad.cpp) skip the movie playing: the player
 * then reports it played to its end. Fast-forward left on with a press (COLO_FAST_FORWARD=toggle)
 * does not, so a movie that starts meanwhile plays. */
u32 __wrap_THPPlayerGetState(void)
{
    extern volatile u16 colo_pad_now;
    extern volatile int colo_fast_forward_held;
    static u16 last;
    u16 now = colo_pad_now;
    if ((now & ~last & 0x0100) && !skipping) { skipping = 1; colo_log("movie skipped (A)\n"); }
    if (colo_fast_forward_held && !skipping) { skipping = 1; colo_log("movie skipped (fast-forward)\n"); }
    last = now;
    return skipping ? 3 : __real_THPPlayerGetState();
}

extern void __real_THPGXYuv2RgbDraw(gptr yTex, gptr uTex, gptr vTex, s16 x, s16 y, s16 textureW, s16 textureH,
                                    s16 polygonW, s16 polygonH);
void __wrap_THPGXYuv2RgbDraw(gptr yTex, gptr uTex, gptr vTex, s16 x, s16 y, s16 textureW, s16 textureH,
                             s16 polygonW, s16 polygonH)
{
    static gptr fill;   /* in memory the game can reach: it draws from these */
    extern void colo_presence_movie_frame(void);
    colo_presence_movie_frame();
    if (fill_sides) {
        if (!fill) fill = colo_low_alloc(3 * 64);
        memset(G(fill), colo_thp_edge_colour(yTex, textureW, textureH), 64);
        memset(G(fill + 64), colo_thp_edge_colour(uTex, textureW / 2, textureH / 2), 64);
        memset(G(fill + 128), colo_thp_edge_colour(vTex, textureW / 2, textureH / 2), 64);
        __real_THPGXYuv2RgbDraw(fill, fill + 64, fill + 128, x, y, 8, 8, polygonW, polygonH);
    }
    __real_THPGXYuv2RgbDraw(yTex, uTex, vTex, x, y, textureW, textureH, polygonW, polygonH);
}
#endif
