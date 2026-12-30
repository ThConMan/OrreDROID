/* Audio: the AI DMA engine and the DSP, for MusyX.
 *
 * AI: the game hands a 5 ms block (160 stereo s16 frames, big-endian) to AIInitDMA and
 * gets the AI interrupt when the block starts playing, at which point it queues the next.
 * A host thread plays the latched block through SDL and raises the interrupt, keeping about
 * 30 ms queued; with no device (headless, COLO_AUDIO=0) it keeps the same clock from the host
 * timer. COLO_AUDIO_WAV=file.wav records the output (at 32 kHz). The device plays at its own
 * rate (the default device's, asked for by name), which resample.c converts to (SDL2's converter
 * clicks at 44.1 kHz, and Windows' is not the port's to vouch for); COLO_AUDIO_RATE asks for
 * another rate (a test aid: SDL's disk driver writes what it is asked for).
 *
 * DSP: MusyX's task is acknowledged at once (init callback), and each command list it
 * mails is mixed on the spot by colo_musyx_mix (port_src/musyx_dsp.c) into the block
 * salAiGetDest names, then the resume callback is raised as the DSP's interrupt.
 *
 * Both interrupts are counted as they are raised, and each delivery takes one: while Windows holds the game's thread
 * in the window's event pump (the window dragged, resized or held by its title bar), colo_audio_window_held takes
 * them there, so the sound plays on (see there), and none is queued for later meanwhile. The same goes for the game's
 * thread waiting for the GL thread (colo_audio_gl_wait: a shader compiled at a draw).
 *
 * A game late with its next block (its thread held up elsewhere: an area loading) costs a gap, faded out and in
 * (ai_main), never the last block played again. */
#define _GNU_SOURCE
#include "colo.h"
#include "settings.h"
#include <SDL2/SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#define BLOCK_FRAMES 160
#define RATE 32000

static gptr ai_cb, ai_addr;
static u32 ai_len;
static volatile int ai_running, ai_ended, cb_pending;
static int ai_owed, dsp_owed;         /* AI and DSP resume interrupts raised and not yet taken */
static int ai_queued, dsp_queued;     /* their deliveries queued (colo_defer) and not yet run */
static u64 held_at;                   /* when colo_audio_window_held last ran, in ns; 0 never */
static int irq_depth;                 /* the game's thread is in one of their handlers */
void colo_audio_window_held(void);
void colo_audio_gl_wait(int ended);
static pthread_t ai_thread;
static SDL_AudioDeviceID dev;
static int dev_rate = RATE;           /* the device's rate */
static u32 dev_queue_max;             /* bytes queued at most: 30 ms at dev_rate */
static unsigned gaps;                 /* since the last asked (os.c's speed line) */
unsigned colo_audio_gaps(void) { return __atomic_exchange_n(&gaps, 0, __ATOMIC_RELAXED); }
static u64 short_gap_at, started_at;  /* the last gap under 100 ms, and when the sound started */
static u32 dev_queue_more, dev_queue_most;   /* how it grows on a device that keeps running dry (ai_block) */
static u32 dev_low;                   /* bytes: less queued than the device takes at a time, so its next read runs dry */
static int gap;                       /* the game was late: a fade out was queued, and the next block fades in */
static u64 gap_at;                    /* when that fade out was queued */
static s16 last_block[BLOCK_FRAMES * 2];   /* the last block the device got */
static s16 fade[BLOCK_FRAMES];        /* a block's fade in, 0 to 32767 (raised cosine) */
typedef struct ColoResampler ColoResampler;   /* resample.c */
ColoResampler* colo_resampler_new(int in_rate, int out_rate);
void colo_resampler_free(ColoResampler* r);
int colo_resample(ColoResampler* r, const s16* in, int frames, s16* out, int max_out);
static ColoResampler* resampler;      /* RATE to dev_rate, when they differ */
#define MAX_DEV_RATE 384000
static s16 dev_buf[(BLOCK_FRAMES * (MAX_DEV_RATE / RATE) + 8) * 2];   /* a block at dev_rate */
static FILE* wav;
static u32 wav_bytes;

/* one interrupt raised and not yet taken, if there is one */
static int take(int* owed)
{
    int n = __atomic_load_n(owed, __ATOMIC_SEQ_CST);
    while (n > 0 && !__atomic_compare_exchange_n(owed, &n, n - 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {}
    return n > 0;
}

/* the AI interrupt: the game queues its next block and mixes the one after (in its handler) */
static void det_ai_next(void);
static void ai_run(void* p)
{
    (void)p;
    if (!take(&ai_owed)) return;   /* taken already, while the window was held */
    irq_depth++;
    if (ai_cb) colo_call(ai_cb, 0, 0, 0, 0);
    irq_depth--;
    cb_pending = 0;
    if (colo_det) det_ai_next();
}
static void ai_fire(void* p) { ai_run(p); __atomic_sub_fetch(&ai_queued, 1, __ATOMIC_SEQ_CST); }

static void wav_header(void)
{
    u8 h[44] = "RIFF....WAVEfmt ";
    u32 v;
    v = 36 + wav_bytes; memcpy(h + 4, &v, 4);
    v = 16; memcpy(h + 16, &v, 4);
    u16 w = 1; memcpy(h + 20, &w, 2); w = 2; memcpy(h + 22, &w, 2);
    v = RATE; memcpy(h + 24, &v, 4); v = RATE * 4; memcpy(h + 28, &v, 4);
    w = 4; memcpy(h + 32, &w, 2); w = 16; memcpy(h + 34, &w, 2);
    memcpy(h + 36, "data", 4); v = wav_bytes; memcpy(h + 40, &v, 4);
    fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fseek(wav, 0, SEEK_END);
}

static u64 now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec; }

/* The window is held: colo_audio_window_held ran in the last 30 ms (it runs every 10 ms while it is). */
static int held_now(void)
{
    const u64 h = __atomic_load_n(&held_at, __ATOMIC_SEQ_CST);
    return h && now_ns() - h < 30000000ull;
}
/* An interrupt raised: counted, and its delivery queued, as ever. Not while the window is held, where
 * colo_audio_window_held takes them: each delivery would wait in the game's queue until the button is let go, 400 a
 * second of them, and fill it (3 seconds lost XD the breakpoint interrupt that ends its frame). Those it leaves are
 * queued once it is let go (queue_owed). */
static void raise_irq(int* owed, int* queued, void (*fire)(void*))
{
    if (held_now()) { __atomic_add_fetch(owed, 1, __ATOMIC_SEQ_CST); return; }
    __atomic_add_fetch(queued, 1, __ATOMIC_SEQ_CST);
    __atomic_add_fetch(owed, 1, __ATOMIC_SEQ_CST);
    colo_defer(fire, NULL);
}
static void queue_owed(int* owed, int* queued, void (*fire)(void*))
{
    while (__atomic_load_n(queued, __ATOMIC_SEQ_CST) < __atomic_load_n(owed, __ATOMIC_SEQ_CST)) {
        __atomic_add_fetch(queued, 1, __ATOMIC_SEQ_CST);
        colo_defer(fire, NULL);
    }
}
static void res_fire(void* p);

void colo_gba_mix(s16* buf, int frames, int rate);   /* gba.c */
/* a block (at 32 kHz) to the device, at its rate, and to COLO_AUDIO_WAV */
static void dev_block(const s16* buf)
{
    if (dev && resampler) {
        const int n = colo_resample(resampler, buf, BLOCK_FRAMES, dev_buf, (int)(sizeof dev_buf / 4));
        if (n) SDL_QueueAudio(dev, dev_buf, (Uint32)n * 4);
    } else if (dev) SDL_QueueAudio(dev, buf, BLOCK_FRAMES * 4);
    if (dev) memcpy(last_block, buf, sizeof last_block);
    if (wav) { fwrite(buf, 1, BLOCK_FRAMES * 4, wav); wav_bytes += BLOCK_FRAMES * 4; if ((wav_bytes & 0xFFFF) < BLOCK_FRAMES * 4) wav_header(); }
}
/* the latched block plays; it has started, so the game queues the next one */
static void ai_block(s16* buf)
{
    u32 n = ai_len / 4 < BLOCK_FRAMES ? ai_len / 4 : BLOCK_FRAMES;
    memset(buf, 0, BLOCK_FRAMES * 4);
    if (ai_addr) for (u32 i = 0; i < n * 2; i++) buf[i] = (s16)rd16(ai_addr + i * 2);
    colo_gba_mix(buf, BLOCK_FRAMES, RATE);   /* a GBA's sound (gba.c) */
    const int volume = colo_volume_master();   /* the Settings screen's (settings.c) */
    if (volume != 256) for (u32 i = 0; i < BLOCK_FRAMES * 2; i++) buf[i] = (s16)(buf[i] * volume >> 8);
    if (gap) {   /* after a gap: fades in */
        for (u32 i = 0; i < BLOCK_FRAMES * 2; i++) buf[i] = (s16)(buf[i] * fade[i / 2] >> 15);
        /* behind as much silence as the device takes at a time: the device is playing silence anyway, and a block
         * alone in its queue would be cut off at its next read, or the next block late for it fade out again */
        if (dev) {
            static const s16 zeros[4096];
            for (u32 left = dev_low; left;) {
                const u32 n = left < sizeof zeros ? left : (u32)sizeof zeros;
                SDL_QueueAudio(dev, zeros, n);
                left -= n;
            }
        }
        gap = 0;
        const u64 ms = (now_ns() - gap_at) / 1000000ull;
        if (ms >= 100) colo_log("audio: a %u ms gap: the game's thread was held up\n", (unsigned)ms);
        else if (gap_at - started_at < 2000000000ull) {}   /* (as the sound starts, the first blocks are late) */
        else if (gap_at - short_gap_at > 5000000000ull) short_gap_at = gap_at;   /* one now and then is a room loading */
        else if (dev_queue_max < dev_queue_most) {
            /* short ones, one after another: this device's frames, or a movie's, take longer than the sound kept ready
             * for them, and it crackles. 10 ms more from here on, up to 100: other devices keep the short wait */
            short_gap_at = gap_at;
            dev_queue_max += dev_queue_more;
            colo_log("audio: a %u ms gap: %u ms of sound kept ready now\n", (unsigned)ms,
                     (unsigned)((u64)dev_queue_max * 1000 / 4 / (u64)dev_rate));
        }
    }
    dev_block(buf);
    cb_pending = 1;
    raise_irq(&ai_owed, &ai_queued, ai_fire);
}

/* The game is late with its next block (its thread held up: an area loading, a long wait for the driver) and the
 * device is about to run dry. The device would cut the sound off where it stopped, a click; the last block played
 * backwards takes it on from the very sample it stopped at and fades out over 5 ms. The next block fades in. */
static void fade_out(void)
{
    s16 t[BLOCK_FRAMES * 2];
    for (u32 i = 0; i < BLOCK_FRAMES; i++) {
        const s16* f = last_block + (BLOCK_FRAMES - 1 - i) * 2;
        const int g = fade[BLOCK_FRAMES - 1 - i];
        t[i * 2] = (s16)(f[0] * g >> 15);
        t[i * 2 + 1] = (s16)(f[1] * g >> 15);
    }
    dev_block(t);
    gap = 1;
    __atomic_add_fetch(&gaps, 1, __ATOMIC_RELAXED);
    gap_at = now_ns();
}

static void* ai_main(void* arg)
{
    (void)arg;
    u64 next = now_ns();
    const u64 period = 5000000ull;   /* 160 frames at 32 kHz */
    s16 buf[BLOCK_FRAMES * 2];
    while (ai_running) {
        if (dev) {
            while (ai_running && SDL_GetQueuedAudioSize(dev) > dev_queue_max) usleep(1000);
        } else {
            u64 t = now_ns();
            if (t < next) { struct timespec d = {0, (long)(next - t)}; nanosleep(&d, NULL); }
            next += period;
            if (now_ns() > next + 20 * period) next = now_ns();
        }
        /* wait for the game to have handled the last interrupt, which latched this block and
         * mixed the one after it: running ahead replays a stale block. With a device, for as long
         * as it takes: the device about to run dry, the sound fades out (fade_out), and the block
         * fades in when it comes. (This played the stale block again after 60 ms, and again each
         * 60 ms after that, raising another interrupt each time: through a stall of the game's
         * thread, a buzz of the same 5 ms over and over between gaps, and a burst of interrupts
         * after it whose blocks the game mixed over each other.) Without one, up to 60 ms */
        /* (by the clock: a sleep under a millisecond is no sleep at all on Windows) */
        const u64 since = now_ns();
        u64 asked = since;
        for (;;) {
            /* the window let go: the interrupts left over are delivered as usual */
            if (__atomic_load_n(&held_at, __ATOMIC_SEQ_CST) && !held_now()) {
                queue_owed(&dsp_owed, &dsp_queued, res_fire);
                queue_owed(&ai_owed, &ai_queued, ai_fire);
            }
            if (!cb_pending || !ai_running) break;
            if (!dev) {
                if (now_ns() - since >= 60000000ull) break;
            } else {
                if (!gap && SDL_GetQueuedAudioSize(dev) <= dev_low) fade_out();
                /* the interrupt's delivery asked for again each second, in case the game's queue lost it (it holds
                 * 1024); raised once, it is taken once */
                if (now_ns() - asked >= 1000000000ull) {
                    asked = now_ns();
                    if (!held_now() && __atomic_load_n(&ai_owed, __ATOMIC_SEQ_CST) > 0) {
                        __atomic_add_fetch(&ai_queued, 1, __ATOMIC_SEQ_CST);
                        colo_defer(ai_fire, NULL);
                    }
                }
            }
            usleep(200);
        }
        if (!ai_running) break;
        ai_block(buf);
    }
    ai_ended = 1;
    return NULL;
}

/* COLO_DETERMINISTIC: the blocks a retrace's time holds, one interrupt after another */
static u64 det_owed;      /* frames, in 1/60000ths */
static u32 det_blocks;
static void det_ai_next(void)
{
    if (!det_blocks || cb_pending) return;
    s16 buf[BLOCK_FRAMES * 2];
    det_blocks--;
    ai_block(buf);
}
void colo_audio_retrace(void)
{
    if (!colo_det || !ai_running) return;
    det_owed += (u64)RATE * 1001;
    while (det_owed >= BLOCK_FRAMES * 60000ull) { det_owed -= BLOCK_FRAMES * 60000ull; det_blocks++; }
    det_ai_next();
}

void AIInit(gptr stack) { (void)stack; }
gptr AIRegisterDMACallback(gptr cb) { gptr old = ai_cb; ai_cb = cb; return old; }
void AIInitDMA(gptr a, u32 n) { ai_addr = a ? (a | 0x80000000u) : 0; ai_len = n; }
void AIStartDMA(void)
{
    if (ai_running) return;
    const char* e = getenv("COLO_AUDIO");
    if (!(e && !strcmp(e, "0")) && !getenv("SMS_HEADLESS") && !colo_det) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
            SDL_AudioSpec want = {0}, have, own;
            const char* r = getenv("COLO_AUDIO_RATE");
            want.freq = r && atoi(r) >= 8000 && atoi(r) <= MAX_DEV_RATE ? atoi(r) : RATE;
            /* the default device's own rate, asked for outright: asked for 32 kHz, SDL's WASAPI (Windows) takes it and
             * has Windows convert (AUTOCONVERTPCM), whatever SDL_AUDIO_ALLOW_FREQUENCY_CHANGE says, so resample.c
             * never ran there */
            if (!r && SDL_GetDefaultAudioInfo(NULL, &own, 0) == 0 && own.freq >= 8000 && own.freq <= MAX_DEV_RATE) want.freq = own.freq;
            want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
            /* at the device's own rate: the port converts to it, not SDL */
            dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
            if (dev && have.freq != RATE && (have.freq < 8000 || have.freq > MAX_DEV_RATE || !(resampler = colo_resampler_new(RATE, have.freq)))) {
                /* a rate the converter won't take: SDL's conversion, from 32 kHz */
                SDL_CloseAudioDevice(dev);
                want.freq = RATE;
                dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
                have.freq = RATE;
            }
            if (dev) {
                extern void sms_gx_set_held_callback(void (*cb)(void));   /* ext/sms_gx gx_platform.cpp */
                extern void sms_gx_set_wait_callback(void (*cb)(int ended));   /* ext/sms_gx gx_glthread.cpp */
                sms_gx_set_held_callback(colo_audio_window_held);
                sms_gx_set_wait_callback(colo_audio_gl_wait);
                dev_rate = resampler ? have.freq : RATE;
                dev_low = (u32)have.samples * 4;
                colo_log("audio: output at %d Hz%s\n", have.freq, resampler ? ", converted from 32000 Hz" : "");
                SDL_PauseAudioDevice(dev, 0);
            } else colo_log("audio: no output device (%s)\n", SDL_GetError());
        }
    }
    dev_queue_max = (u32)((u64)6 * BLOCK_FRAMES * (u64)dev_rate / RATE) * 4;   /* 6 blocks: 30 ms */
    /* a device that takes more at a time (512 frames: a low rate, as a headset's 16 kHz) ran dry at every read */
    const u32 block_bytes = (u32)((u64)BLOCK_FRAMES * (u64)dev_rate / RATE) * 4;
    if (dev_queue_max < dev_low + 2 * block_bytes) dev_queue_max = dev_low + 2 * block_bytes;
    started_at = now_ns();
    dev_queue_more = 2 * block_bytes;
    dev_queue_most = getenv("COLO_AUDIO_STEADY") ? 0 : 20 * block_bytes;   /* (COLO_AUDIO_STEADY: it never grows) */
    for (u32 i = 0; i < BLOCK_FRAMES; i++) fade[i] = (s16)lrint(32767.0 * (0.5 - 0.5 * cos(3.14159265358979323846 * (i + 0.5) / BLOCK_FRAMES)));
    const char* w = getenv("COLO_AUDIO_WAV");
    if (w && (wav = fopen(w, "wb"))) wav_header();
    ai_running = 1;
    if (!colo_det) pthread_create(&ai_thread, NULL, ai_main, NULL);
}
void AIStopDMA(void) {}
u32 AIGetDMABytesLeft(void) { return 0; }
u32 AIGetDMAStartAddr(void) { return ai_addr & 0x01FFFFFFu; }
u32 AIGetDMALength(void) { return ai_len; }
void AISetDSPSampleRate(u32 r) { (void)r; }
u32 AIGetDSPSampleRate(void) { return 1; }
void AISetStreamVolLeft(u8 v) { (void)v; }
void AISetStreamVolRight(u8 v) { (void)v; }
void AISetStreamPlayState(u32 s) { (void)s; }
u32 AIGetStreamPlayState(void) { return 0; }
void AIResetStreamSampleCount(void) {}
int AICheckInit(void) { return 1; }

/* Before exit on Android: exit ends the system's sound library under its own thread, which then stops the app with an
 * abort as it closes (Redmi Note 13 Pro 5G). Not a join: this may be on a thread the sound's waits for */
void colo_audio_end(void)
{
    if (!ai_running || colo_det) return;
    ai_running = 0;
    for (int i = 0; i < 200 && !ai_ended; i++) usleep(1000);
    if (ai_ended && dev) SDL_CloseAudioDevice(dev);
}
void colo_audio_shutdown(void)
{
    if (!ai_running) return;
    ai_running = 0;
    if (!colo_det) pthread_join(ai_thread, NULL);
    if (wav) { wav_header(); fclose(wav); wav = NULL; }
    if (dev) SDL_CloseAudioDevice(dev);
    if (resampler) { colo_resampler_free(resampler); resampler = NULL; }
}

/* COLO_FAST_FORWARD_SOUND=1: sound effects keep pace with fast-forward. The game's sound runs on this file's clock,
 * real time, not on the retrace clock fast-forward speeds up, so at 4x a move's sound or a cry went on for seconds
 * after its move or scene was over, and a battle's sounds piled up over each other. With this on, while fast-forward
 * is on, port_src/musyx_dsp.c plays each sound effect's sample this many tenths as fast, which also raises its pitch,
 * as a tape played faster does, and their macros' waits are as much shorter (patches 626); songs and streamed sound
 * (the music) play as they do. Off (unset or 0), sound plays as before. A deterministic run has no fast-forward. */
int colo_effects_tenths(void)
{
    extern volatile int colo_fast_forward, colo_fast_forward_tenths;   /* pad.cpp */
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("COLO_FAST_FORWARD_SOUND");
        on = e && *e && strcmp(e, "0");
        if (on) colo_log("audio: sound effects keep pace with fast-forward\n");
    }
    return on && colo_fast_forward && !colo_det && colo_fast_forward_tenths > 10 ? colo_fast_forward_tenths : 10;
}

/* COLO_SFX_LOG=1 (a test aid): each sound effect voice as it ends (port_src/musyx_dsp.c), with how long it played in
 * output time (5 ms frames) and where it started */
int colo_sfx_log_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_SFX_LOG"); on = e && *e && strcmp(e, "0"); }
    return on;
}
void colo_sfx_log_voice(u32 voice, u32 frames, u32 start, int effects)
{
    colo_log("sfx: voice %u played %.3f s, from %.3f s, at %d.%dx\n", (unsigned)voice, (frames - start) * 0.005, start * 0.005,
             effects / 10, effects % 10);
}

/* ---------------------------------------------------------------- DSP */
static gptr task;
static int want_list;
extern void colo_musyx_mix(gptr dest);   /* port_src/musyx_dsp.c */
extern gptr salAiGetDest(void);

static void task_cb(void* p) { gptr cb = (gptr)(uintptr_t)p; if (cb) colo_call(cb, task, 0, 0, 0); }
static gptr res_cb;
static void res_run(void* p)
{
    (void)p;
    if (!take(&dsp_owed)) return;
    irq_depth++;
    task_cb((void*)(uintptr_t)res_cb);
    irq_depth--;
}
static void res_fire(void* p) { res_run(p); __atomic_sub_fetch(&dsp_queued, 1, __ATOMIC_SEQ_CST); }

void DSPInit(void) {}
int DSPCheckInit(void) { return 1; }
int DSPCheckMailToDSP(void) { return 0; }
u32 fn_800AE794(void) { return 0; }    /* DSPCheckMailToDSP, unnamed in the decomp */
int DSPCheckMailFromDSP(void) { return 0; }
u32 DSPReadMailFromDSP(void) { return 0; }
void DSPAssertInt(void) {}
gptr DSPAddTask(gptr t)
{
    task = t;
    colo_defer(task_cb, (void*)(uintptr_t)rd32(t + 0x28));   /* init_cb */
    return t;
}
/* XD's MusyX ends its sound with this (sndQuit -> salExitDsp: the B+X+START reset) and sleeps until the task's done_cb
 * wakes it, as the console's DSP calls it once the task stops. It was a stub that never did, and the reset hung on a
 * black screen. The task mixes no more. */
void DSPCancelTask(gptr t)
{
    if (t == task) { task = 0; want_list = 0; }
    colo_defer(task_cb, (void*)(uintptr_t)rd32(t + 0x30));   /* done_cb */
}
void DSPSendMailToDSP(u32 m)
{
    if ((m >> 16) == 0xBABE) { want_list = 1; return; }
    if (!want_list || !task) return;
    want_list = 0;
    colo_musyx_mix(salAiGetDest());
    res_cb = rd32(task + 0x2C);
    raise_irq(&dsp_owed, &dsp_queued, res_fire);
}

/* Windows holds the game's thread in the window's event pump while the player drags or resizes the window or holds
 * its title bar (DefWindowProc's modal loop: SDL_PumpEvents returns when the mouse button is let go), and sms_gx calls
 * this there about every 10 ms (sms_gx_set_held_callback), in PADRead's pump only (pad.cpp: the games read their
 * controllers in the retrace interrupt, taken where interrupts are on, and the pad sampling shares nothing with the
 * sound; a press waiting at the renderer's pumps, in the middle of a frame, is left for it). The game stands still
 * meanwhile, and so did its sound: the
 * AI thread waits up to 60 ms for the game to take each block's interrupt and then played the block again, 5 ms of
 * sound and a gap, over and over, a stutter for as long as the window was held. Here the sound's own interrupts (AI,
 * and the DSP's resume) are taken in the pump instead, as a console takes them beside a game that is busy: MusyX's
 * handlers mix on, and the AI thread queues a new block for each, until 30 ms are queued again. Its music and the
 * sounds already playing go on; the picture and the rest of the game wait for the button to be let go, as before.
 * Nothing is taken where the console could take no interrupt (colo_run_held_interrupt), or inside the sound's own
 * handlers. Never from anywhere else: elsewhere, and on Linux and macOS, every interrupt is taken as before. */
void colo_audio_pause(int on) { if (dev) SDL_PauseAudioDevice(dev, on); }   /* the launcher is over the game (touch.c) */

void colo_audio_window_held(void)
{
    if (!dev || colo_det || !ai_running || irq_depth) return;
    __atomic_store_n(&held_at, now_ns(), __ATOMIC_SEQ_CST);
    const u64 until = now_ns() + 8000000ull;
    int refused = 0;
    for (;;) {
        /* in the order raised: a resume comes from the mail an AI handler sent, and is never left over */
        if (__atomic_load_n(&dsp_owed, __ATOMIC_SEQ_CST) > 0) {
            if (!(refused = !colo_run_held_interrupt(res_run, NULL))) continue;
            break;
        }
        if (!ai_running || now_ns() >= until) break;
        if (__atomic_load_n(&ai_owed, __ATOMIC_SEQ_CST) > 0) {
            if (!(refused = !colo_run_held_interrupt(ai_run, NULL))) continue;
            break;
        }
        if (SDL_GetQueuedAudioSize(dev) > dev_queue_max) break;   /* 30 ms queued: the AI thread waits for room */
        usleep(200);   /* the AI thread queues the next block and raises its interrupt */
    }
    /* (refused, where the console could take no interrupt: they are queued for later, as before) */
    __atomic_store_n(&held_at, refused ? 1 : now_ns(), __ATOMIC_SEQ_CST);
}

/* The game's thread waits for the GL thread, which runs the driver's calls: at a draw that needs a shader compiled, and
 * at the frame's swap after it (sms_gx's glt mainWait). On a Mac with nothing cached a compile takes 100 ms or more,
 * each new area or battle has some, and all that time the game's thread delivered no interrupt, so the sound stopped
 * too: it played its last 5 ms again every 60 ms between gaps (now a faded gap, ai_main). sms_gx calls this there once
 * the wait has gone on 5 ms, about every 2 ms, and takes the sound's own interrupts here as the window held does
 * (colo_audio_window_held: only where the console could take an interrupt), so the music and sounds play on through
 * it; ended, once it is over, has the AI thread queue those left over at once (not 30 ms later). */
void colo_audio_gl_wait(int ended)
{
    if (!ended) { colo_audio_window_held(); return; }
    u64 h = __atomic_load_n(&held_at, __ATOMIC_SEQ_CST);
    if (h > 1) __atomic_compare_exchange_n(&held_at, &h, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}
