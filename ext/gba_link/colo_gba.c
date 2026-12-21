/* The port's GBA core on mGBA (colo_gba.h). */
#include "colo_gba.h"

#include <mgba-util/audio-buffer.h>
#include <mgba-util/vfs.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/core/timing.h>
#include <mgba/gba/interface.h>
#include <mgba/internal/arm/arm.h>
#include <mgba/internal/defines.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/savedata.h>
#include <mgba/internal/gba/sio.h>

#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The SIO driver the GBA's serial port talks to: the GameCube on the other end of the cable. It
 * answers only in JOY Bus mode, which the BIOS and the game choose by writing RCNT. */
struct ColoSIO {
    struct GBASIODriver d;
    volatile int joybus;
};

struct ColoGBA {
    struct mCore* core;
    struct ColoSIO sio;
    struct mTimingEvent stop;    /* ends colo_mgba_run's loop */
    volatile int running;
    mColor video[COLO_GBA_WIDTH * COLO_GBA_HEIGHT];
    uint8_t rgba[COLO_GBA_WIDTH * COLO_GBA_HEIGHT * 4];
    ColoGBAFrame frame_cb;
    void* frame_ctx;
    uint16_t keys;
    char title[17];
    int has_save;
};

/* ---------------------------------------------------------------- log */
static void (*log_fn)(int, const char*);
static void logger_log(struct mLogger* l, int category, enum mLogLevel level, const char* format, va_list args)
{
    (void)l;
    if (!log_fn || !(level & (mLOG_FATAL | mLOG_ERROR | mLOG_WARN))) return;
    char msg[512];
    int n = snprintf(msg, sizeof msg, "%s: ", mLogCategoryName(category));
    if (n < 0 || n >= (int)sizeof msg) n = 0;
    vsnprintf(msg + n, sizeof msg - (size_t)n, format, args);
    log_fn((int)level, msg);
}
static struct mLogger logger = { .log = logger_log };
void colo_mgba_set_log(void (*fn)(int, const char*)) { log_fn = fn; }

/* ---------------------------------------------------------------- the cable */
static bool sio_init(struct GBASIODriver* d) { (void)d; return true; }
static void sio_deinit(struct GBASIODriver* d) { ((struct ColoSIO*)d)->joybus = 0; }
static void sio_reset(struct GBASIODriver* d) { ((struct ColoSIO*)d)->joybus = 0; }
static void sio_set_mode(struct GBASIODriver* d, enum GBASIOMode mode) { ((struct ColoSIO*)d)->joybus = mode == GBA_SIO_JOYBUS; }
static bool sio_handles(struct GBASIODriver* d, enum GBASIOMode mode) { (void)d; return mode == GBA_SIO_JOYBUS; }
static int sio_devices(struct GBASIODriver* d) { (void)d; return 1; }

/* ---------------------------------------------------------------- core callbacks */
static void cb_keys(void* ctx) { ColoGBA* g = ctx; g->core->setKeys(g->core, g->keys); }
static void cb_frame(void* ctx)
{
    ColoGBA* g = ctx;
    if (!g->frame_cb) return;
    for (int i = 0; i < COLO_GBA_WIDTH * COLO_GBA_HEIGHT; i++) {
        mColor c = g->video[i];
#ifdef COLOR_16_BIT
        g->rgba[i * 4 + 0] = M_R8(c); g->rgba[i * 4 + 1] = M_G8(c); g->rgba[i * 4 + 2] = M_B8(c);
#else
        g->rgba[i * 4 + 0] = (uint8_t)c; g->rgba[i * 4 + 1] = (uint8_t)(c >> 8); g->rgba[i * 4 + 2] = (uint8_t)(c >> 16);
#endif
        g->rgba[i * 4 + 3] = 0xFF;
    }
    g->frame_cb(g->frame_ctx, g->rgba, COLO_GBA_WIDTH, COLO_GBA_HEIGHT);
}
/* The end of colo_mgba_run's time. A halted CPU (waiting for an interrupt) has mGBA skip from one event
 * to the next until something wakes it, a whole frame or more: earlyExit stops that skip here. */
static void ev_stop(struct mTiming* t, void* ctx, uint32_t late)
{
    (void)t; (void)late;
    ColoGBA* g = ctx;
    g->running = 0;
    ((struct GBA*)g->core->board)->earlyExit = true;
}

/* ---------------------------------------------------------------- life */
static void fail(char* err, size_t n, const char* fmt, const char* path)
{
    if (err && n) snprintf(err, n, fmt, path ? path : "");
}

ColoGBA* colo_mgba_new(const char* bios, const char* rom, const char* save, char* err, size_t errlen)
{
    static int log_set;
    if (!log_set) { mLogSetDefaultLogger(&logger); log_set = 1; }
    if (err && errlen) err[0] = 0;
    ColoGBA* g = calloc(1, sizeof *g);
    if (!g) { fail(err, errlen, "out of memory%s", NULL); return NULL; }
    g->core = mCoreCreate(mPLATFORM_GBA);
    if (!g->core || !g->core->init(g->core)) { fail(err, errlen, "the GBA core could not start%s", NULL); free(g); return NULL; }
    struct mCore* c = g->core;
    mCoreInitConfig(c, NULL);
    mCoreConfigSetValue(&c->config, "idleOptimization", "detect");
    mCoreConfigSetIntValue(&c->config, "useBios", 0);   /* only the BIOS given here: no search of mGBA's folders */
    mCoreConfigSetIntValue(&c->config, "skipBios", 0);  /* the BIOS starts the GBA, as the GameCube's boot needs */

    /* NULL: mGBA's own BIOS, for tests (it starts a Game Pak's program at once, but can't take
     * one from the GameCube, as the console's does) */
    struct VFile* vf = NULL;
    if (bios) {
        vf = VFileOpen(bios, O_RDONLY);
        if (!vf) { fail(err, errlen, "can't open the GBA BIOS %s", bios); colo_mgba_free(g); return NULL; }
        if (!c->loadBIOS(c, vf, 0)) { vf->close(vf); fail(err, errlen, "%s is not a GBA BIOS", bios); colo_mgba_free(g); return NULL; }
    }

    if (rom && *rom) {
        vf = VFileOpen(rom, O_RDONLY);
        if (!vf) { fail(err, errlen, "can't open the GBA game %s", rom); colo_mgba_free(g); return NULL; }
        if (!c->loadROM(c, vf)) { vf->close(vf); fail(err, errlen, "%s is not a GBA game", rom); colo_mgba_free(g); return NULL; }
        if (save && *save) {
            vf = VFileOpen(save, O_CREAT | O_RDWR);
            if (!vf) { fail(err, errlen, "can't open or make the GBA save %s", save); colo_mgba_free(g); return NULL; }
            if (!c->loadSave(c, vf)) { vf->close(vf); fail(err, errlen, "can't use the GBA save %s", save); colo_mgba_free(g); return NULL; }
            g->has_save = 1;
        }
        struct GBA* gba = c->board;
        if (gba->memory.rom && gba->pristineRomSize >= 0xB0) memcpy(g->title, (const char*)gba->memory.rom + 0xA0, 12);
    }

    g->sio.d.init = sio_init;
    g->sio.d.deinit = sio_deinit;
    g->sio.d.reset = sio_reset;
    g->sio.d.setMode = sio_set_mode;
    g->sio.d.handlesMode = sio_handles;
    g->sio.d.connectedDevices = sio_devices;
    GBASIOSetDriver(&((struct GBA*)c->board)->sio, &g->sio.d);

    c->setVideoBuffer(c, g->video, COLO_GBA_WIDTH);
    c->setAudioBufferSize(c, 4096);
    struct mCoreCallbacks cbs = {0};
    cbs.context = g;
    cbs.keysRead = cb_keys;
    cbs.videoFrameEnded = cb_frame;
    c->addCoreCallbacks(c, &cbs);
    g->stop.context = g;
    g->stop.callback = ev_stop;
    g->stop.name = "colo stop";
    g->stop.priority = 0x80;
    return g;
}

void colo_mgba_free(ColoGBA* g)
{
    if (!g) return;
    if (g->core) {
        colo_mgba_flush_save(g);
        mCoreConfigDeinit(&g->core->config);
        g->core->deinit(g->core);
    }
    free(g);
}

void colo_mgba_reset(ColoGBA* g) { g->core->reset(g->core); }

uint32_t colo_mgba_frequency(const ColoGBA* g) { return (uint32_t)g->core->frequency(g->core); }

int64_t colo_mgba_run(ColoGBA* g, int32_t cycles)
{
    if (cycles <= 0) return 0;
    /* the cycles it really ran, which can pass the stop (Dolphin counts them the same way) */
    const int32_t begin = mTimingCurrentTime(g->core->timing);
    mTimingSchedule(g->core->timing, &g->stop, cycles);
    g->running = 1;
    while (g->running) g->core->runLoop(g->core);
    /* Still halted: mGBA has already moved the clock on to the next event, though nothing ran in that
     * time. Back to the stop, as GBAHalt leaves it, so the GBA is where the game's clock is and wakes
     * there when a command raises its interrupt. */
    struct ARMCore* cpu = g->core->cpu;
    if (cpu->halted) { cpu->cycles = 0; cpu->nextEvent = 0; }
    return (int64_t)(int32_t)(mTimingCurrentTime(g->core->timing) - begin);
}

int colo_mgba_joybus(ColoGBA* g, uint8_t data[5])
{
    if (!g->sio.joybus) return 0;
    /* mGBA reads a write's word from the buffer and puts the reply there (a read's is 5 bytes) */
    uint8_t buf[5] = {data[1], data[2], data[3], data[4], 0};
    int n = GBASIOJOYSendCommand(&g->sio.d, (enum GBASIOJOYCommand)data[0], buf);
    if (n < 0 || n > 5) n = 0;
    memcpy(data, buf, (size_t)n);
    return n;
}

void colo_mgba_set_keys(ColoGBA* g, uint16_t keys) { g->keys = keys & 0x3FF; }

int colo_mgba_listening(const ColoGBA* g) { return g->sio.joybus; }

void colo_mgba_on_frame(ColoGBA* g, ColoGBAFrame cb, void* ctx) { g->frame_cb = cb; g->frame_ctx = ctx; }

size_t colo_mgba_audio(ColoGBA* g, int16_t* out, size_t frames)
{
    struct mAudioBuffer* b = g->core->getAudioBuffer(g->core);
    return b ? mAudioBufferRead(b, out, frames) : 0;
}

unsigned colo_mgba_audio_rate(const ColoGBA* g) { return g->core->audioSampleRate(g->core); }

void colo_mgba_flush_save(ColoGBA* g)
{
    if (!g->has_save) return;
    struct GBA* gba = g->core->board;
    struct GBASavedata* s = &gba->memory.savedata;
    if (!s->dirty) return;
    /* as if the change were old enough to write */
    s->dirty = mSAVEDATA_DIRT_SEEN;
    s->dirtAge = gba->video.frameCounter - mSAVEDATA_CLEANUP_THRESHOLD - 1;
    GBASavedataClean(s, gba->video.frameCounter);
}

const char* colo_mgba_title(const ColoGBA* g) { return g->title; }

int colo_mgba_has_ereader(const ColoGBA* g) { return (((struct GBA*)g->core->board)->memory.hw.devices & HW_EREADER) != 0; }

int colo_mgba_ereader_card(ColoGBA* g, const void* data, size_t size)
{
    if (!colo_mgba_has_ereader(g)) return 0;
    GBACartEReaderQueueCard(g->core->board, data, size);
    return 1;
}
