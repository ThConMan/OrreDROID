/* Game Boy Advances on the controller sockets, linked to the game with the GCN-GBA cable, as
 * Dolphin's Integrated GBA does it: each is mGBA (ext/gba_link, colo_gba.h) running the
 * player's Game Pak (with mGBA's BIOS or a dump of theirs) on a thread of its own, or, with a save
 * and no Game Pak, a virtual GBA that answers from the save (gba_virtual.c).
 *
 * The cable: the game's GBA library (its GBARead, GBAWrite, GBAGetStatus, GBAReset) sends
 * JOY Bus commands with SITransfer and asks a socket's type with SIGetTypeAsync (pad.cpp).
 * The GBA's serial hardware answers a command from its registers; its program sees the command
 * as the registers change and the interrupt it raises. So the GBA runs in step with the game's
 * clock (OSGetTime): before a command it runs up to the moment the game sent it, then for as
 * long as the transfer takes on the real cable (200 kbit/s out, 250 kbit/s back), and the game
 * gets the reply no sooner than it would on a console.
 *
 * Power: the GBA starts switched off, and a socket with a GBA that is off answers nothing, as
 * on a console. The game tells the player when to turn it on ("Connect a Game Boy Advance
 * system ... and turn on the power"), and waits to see it come on: then the Game Pak's copyright
 * screen sees the GameCube and takes the program the game sends. COLO_GBA_POWER=auto (the default) does what the
 * player would. The game looks for a GBA when it wants one switched on, and when it wants one
 * switched off ("Please turn off the Game Boy Advance"), and either way waits for a change. So
 * when it looks for a GBA that is off, the GBA comes on; when it keeps looking for 2 seconds at one
 * that is on and that it isn't talking to, the GBA goes off, and comes on again only if the game
 * goes on looking (the off and on it waited to see). The player can switch it either way too
 * (pad.cpp's GBA control).
 *
 * Settings (environment):
 *   COLO_GBA2_SAVE=path       a Gen 3 save on controller socket 2 (COLO_GBA1..4_SAVE: any socket): with
 *                             no Game Pak, a virtual GBA answers the game from it (gba_virtual.c),
 *                             for registering, trades and prizes, with no GBA emulated
 *   COLO_GBA2=path            a Game Pak to run in a GBA on socket 2 (mGBA), the save then its own (default:
 *                             the game's file with .sav, as other emulators); "bios" for no Game Pak
 *   COLO_GBA_BIOS=path        a console's GBA BIOS (16 KiB); default mGBA's own, which starts a Game Pak and
 *                             is enough for the Pokémon games (they take the game's program themselves)
 *   COLO_GBA_POWER=manual     the player switches the GBA on and off; =on: auto, but on from the start
 *   COLO_GBA_VOLUME=percent   the GBA's sound (default 100)
 *   COLO_GBA_BACKUPS=dir      where a copy of each save goes before the GBA first starts in a
 *                             session (default: the data folder's gba-backups; "0": none)
 *   COLO_DEBUG_GBA=1          log every command and reply; COLO_GBA_SHOTS=dir: the screen once a second (tests) */
#include "colo.h"
#include "../ext/gba_link/colo_gba.h"
#include "gba_virtual.h"
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir_one(p) _mkdir(p)
#else
#define mkdir_one(p) mkdir(p, 0755)
#endif

void GXPC_GBAScreen(int socket, const u8* rgba, int width, int height);   /* sms_gx: gx_gba_overlay.cpp */
void GXPC_GBAState(int socket, int state, const char* caption);

#define TIMER_CLOCK (162000000u / 4u)   /* os.c's: OSGetTime's ticks a second */
#define NSOCK 4
/* the cable's speed (Dolphin's measurements of the console's): bits a second, and each way's stop bit */
#define GC_BPS 200000ull
#define GBA_BPS 250000ull
#define STOP_NS (6500ull + 14000ull)

typedef struct {
    int on;                 /* a GBA is in this socket */
    int n;                  /* the socket, 0-3 */
    char rom[1024], save[1024];
    int save_existed;       /* the save was there before the game started (mGBA makes a missing one) */
    ColoGBA* core;
    VGba* virt;             /* a virtual GBA (gba_virtual.c): the save alone, no core */
    char desc[64];
    pthread_t thread;
    pthread_mutex_t m;
    pthread_cond_t cv;
    /* power: what the GBA is, and what was asked for (the thread switches it); `hold_off`: auto power
     * switched it off, and the game sees no GBA, nor turns it on again, until the thread has;
     * `auto_powered`: auto power turned it on (so an idle virtual GBA turns off again once the link ends) */
    volatile int powered, want_power, hold_off, auto_powered;
    u64 look_start;         /* auto power: since when the game has looked at a GBA that is on and silent */
    volatile u64 powered_at;   /* when power(g, 1) last turned it on */
#if COLO_XD
    u64 look_began, off_until;   /* XD: when this look began; auto power switched it off until then */
#endif
    /* the command in flight: from SITransfer to its callback */
    int busy;
    u8 cmd[5];
    gptr in; u32 in_len;
    gptr cb;
    u64 start;              /* when it reaches the GBA (game clock) */
    u64 done;               /* when the last one's reply came */
    int reply_len;
    u8 reply[5];
    /* the GBA's own clock, in game ticks: how far it has run */
    u64 at, rem;
    u16 keys;
    /* auto power: when the game last asked for this socket, and when it last sent a command */
    volatile u64 last_probe, last_cmd;
    u8 card[0x10000];       /* an e-Reader card waiting for the GBA's thread */
    size_t card_len;
    /* sound: the GBA's stereo frames, at its rate, for the mixer */
    s16 ring[8192 * 2];
    unsigned ring_w, ring_r;
    unsigned rate;
    double phase;
} Gba;

static Gba gbas[NSOCK];
static char bios[1024];
static int inited, any, auto_power = 1, debug;
static volatile int stopping;   /* colo_gba_shutdown: the threads end */
void colo_gba_shutdown(void);
static int volume = 256;   /* of 256 */
static pthread_mutex_t init_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---------------------------------------------------------------- files */
static void default_save(const char* rom, char* out, size_t n)
{
    snprintf(out, n, "%s", rom);
    char* dot = strrchr(out, '.');
    char* slash = strrchr(out, '/');
    char* bslash = strrchr(out, '\\');
    if (bslash > slash) slash = bslash;
    if (dot && (!slash || dot > slash)) *dot = 0;
    if (strlen(out) + 5 < n) strcat(out, ".sav");
}
static void data_dir(char* out, size_t n)
{
#ifdef _WIN32
    const char* ad = getenv("APPDATA");
    snprintf(out, n, "%s/colo-port", ad && *ad ? ad : ".");
#else
    const char* x = getenv("XDG_DATA_HOME"); const char* h = getenv("HOME");
    if (x && *x) snprintf(out, n, "%s/colo-port", x); else snprintf(out, n, "%s/.local/share/colo-port", h ? h : ".");
#endif
}
static void mkdirs(const char* path)
{
    char b[1024]; snprintf(b, sizeof b, "%s", path);
    for (char* p = b + 1; *p; p++) if (*p == '/' || *p == '\\') { char c = *p; *p = 0; mkdir_one(b); *p = c; }
    mkdir_one(b);
}
/* A copy of the save before the GBA first runs in this session, so a trade that goes wrong can
 * be undone: <backups>/<save's name>-<date and time>.sav, the newest 20 of each kept. */
static void backup_save(const Gba* g)
{
    const char* e = getenv("COLO_GBA_BACKUPS");
    if (e && !strcmp(e, "0")) return;
    if (!g->save_existed) return;   /* a new one: nothing to keep */
    FILE* in = fopen(g->save, "rb");
    if (!in) return;
    char dir[1024];
    if (e && *e) snprintf(dir, sizeof dir, "%s", e);
    else { data_dir(dir, sizeof dir); strncat(dir, "/gba-backups", sizeof dir - strlen(dir) - 1); }
    mkdirs(dir);
    const char* base = g->save;
    for (const char* p = g->save; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    char name[256]; snprintf(name, sizeof name, "%s", base);
    char* dot = strrchr(name, '.'); if (dot) *dot = 0;
    time_t t = time(NULL); struct tm lt;
    localtime_r(&t, &lt);   /* Windows: from _POSIX_THREAD_SAFE_FUNCTIONS (tools/link.py), as sdk.c has it */
    char path[1400];
    snprintf(path, sizeof path, "%s/%s-%04d%02d%02d-%02d%02d%02d.sav", dir, name, lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
             lt.tm_hour, lt.tm_min, lt.tm_sec);
    FILE* out = fopen(path, "wb");
    if (!out) { fclose(in); colo_log("[gba] %d: can't back up the save to %s: %s\n", g->n + 1, path, strerror(errno)); return; }
    char buf[65536]; size_t k;
    while ((k = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, k, out);
    fclose(in); fclose(out);
    colo_log("[gba] %d: the save is backed up to %s\n", g->n + 1, path);
    /* the oldest of this save's copies past 20 go (their names sort by date) */
    DIR* d = opendir(dir);
    if (!d) return;
    static char names[256][300];
    int count = 0;
    const size_t len = strlen(name);
    for (struct dirent* de; (de = readdir(d)) && count < 256;) {
        const char* f = de->d_name;
        const size_t fl = strlen(f);
        /* <name>-YYYYMMDD-HHMMSS.sav */
        if (fl == len + 20 && !strncmp(f, name, len) && f[len] == '-' && !strcmp(f + fl - 4, ".sav")) snprintf(names[count++], sizeof names[0], "%s", f);
    }
    closedir(d);
    qsort(names, (size_t)count, sizeof names[0], (int (*)(const void*, const void*))strcmp);
    for (int i = 0; i + 20 < count; i++) {
        char old[1400]; snprintf(old, sizeof old, "%s/%s", dir, names[i]);
        remove(old);
    }
}

/* ---------------------------------------------------------------- the GBA's thread */
static void on_frame(void* ctx, const u8* rgba, unsigned w, unsigned h)
{
    Gba* g = ctx;
    GXPC_GBAScreen(g->n, rgba, (int)w, (int)h);
    /* COLO_GBA_SHOTS=dir (tests): the GBA's screen once a second, as gba<socket>-<frame>.ppm */
    static const char* shots; static int checked; static u32 frames[NSOCK];
    if (!checked) { shots = getenv("COLO_GBA_SHOTS"); checked = 1; }
    if (shots && frames[g->n]++ % 60 == 0) {
        char path[1100]; snprintf(path, sizeof path, "%s/gba%d-%06u.ppm", shots, g->n + 1, frames[g->n] - 1);
        FILE* f = fopen(path, "wb");
        if (f) {
            fprintf(f, "P6\n%u %u\n255\n", w, h);
            for (unsigned i = 0; i < w * h; i++) fwrite(rgba + i * 4, 1, 3, f);
            fclose(f);
        }
    }
}

/* the cable's time for a command, in game ticks */
static u64 transfer_ticks(u8 cmd)
{
    u64 out = 1, back = 1;
    switch (cmd) {
    case 0x00: case 0xFF: back = 3; break;   /* status, reset */
    case 0x14: back = 5; break;              /* read */
    case 0x15: out = 5; break;               /* write */
    default: back = 0; break;
    }
    return back * 8 * TIMER_CLOCK / GBA_BPS + out * 8 * TIMER_CLOCK / GC_BPS + STOP_NS * TIMER_CLOCK / 1000000000ull;
}

/* Run the GBA up to game time t. `at` follows the cycles it really ran (a run can go a little past
 * its stop), with the fraction of a game tick kept in `rem` (cycles x TIMER_CLOCK), as Dolphin does. */
static void run_until(Gba* g, u64 t)
{
    if (!g->core) { g->at = t; return; }   /* a virtual GBA answers at once */
    if (t <= g->at) return;
    u64 dt = t - g->at;
    /* far behind (the game was paused in a debugger, the machine slept): don't race to catch up */
    if (dt > TIMER_CLOCK * 2) { g->at = t - TIMER_CLOCK / 60; g->rem = 0; dt = TIMER_CLOCK / 60; }
    const u64 f = colo_mgba_frequency(g->core);
    const u64 want = (dt * f > g->rem ? dt * f - g->rem : 0) / TIMER_CLOCK + 1;
    colo_mgba_set_keys(g->core, g->keys);
    const u64 ran = (u64)colo_mgba_run(g->core, want > 0x10000000ull ? 0x10000000 : (int32_t)want);
    const u64 d = ran * TIMER_CLOCK + g->rem;
    g->at += d / f;
    g->rem = d % f;
}

static void take_audio(Gba* g)
{
    if (!g->core) return;
    s16 tmp[2048 * 2];
    size_t got;
    while ((got = colo_mgba_audio(g->core, tmp, 2048)) > 0) {
        pthread_mutex_lock(&g->m);
        for (size_t i = 0; i < got; i++) {
            unsigned w = g->ring_w & 8191;
            g->ring[w * 2] = tmp[i * 2]; g->ring[w * 2 + 1] = tmp[i * 2 + 1];
            g->ring_w++;
            if (g->ring_w - g->ring_r > 8191) g->ring_r = g->ring_w - 8191;   /* the mixer fell behind: drop the oldest */
        }
        pthread_mutex_unlock(&g->m);
    }
}

static void transfer_done(void* p)
{
    Gba* g = p;
    pthread_mutex_lock(&g->m);
    gptr cb = g->cb;
    int len = g->reply_len;
    g->busy = 0;
    pthread_mutex_unlock(&g->m);
    /* SI's status bits for the channel: no response (0x8) when the GBA didn't answer */
    if (cb) colo_call(cb, (u32)g->n, len ? 0 : 0x8, rd32(0x800000D4), 0);
}

static void sleep_until_game(u64 t)
{
    for (;;) {
        u64 now = colo_time_ticks();
        if (now >= t || colo_det) return;
        u64 ns = (t - now) * 1000ull / (TIMER_CLOCK / 1000000);
        if (ns > 2000000) ns = 2000000;
        struct timespec ts = { 0, (long)ns };
        nanosleep(&ts, NULL);
    }
}

static void power(Gba* g, int on)
{
    if (on == g->powered) {
        pthread_mutex_lock(&g->m); if (!on) g->hold_off = 0; pthread_mutex_unlock(&g->m);
        return;
    }
    if (on) {
        static int backed_up[NSOCK];
        if (!backed_up[g->n] && g->save[0]) { backed_up[g->n] = 1; backup_save(g); }
        if (g->core) colo_mgba_reset(g->core);
        else vgba_reset(g->virt);
        g->at = colo_time_ticks(); g->rem = 0;
        g->look_start = 0;
        g->powered_at = g->at ? g->at : 1;
        colo_log("[gba] %d: on\n", g->n + 1);
    } else {
        if (g->core) colo_mgba_flush_save(g->core);
        GXPC_GBAScreen(g->n, NULL, 0, 0);
        colo_log("[gba] %d: off\n", g->n + 1);
    }
    pthread_mutex_lock(&g->m);
    g->powered = on;
    if (!on) { g->hold_off = 0; g->auto_powered = 0; }
    g->ring_r = g->ring_w;
    pthread_mutex_unlock(&g->m);
}

static void* gba_main(void* arg)
{
    Gba* g = arg;
    if (g->core) colo_mgba_on_frame(g->core, on_frame, g);
    for (;;) {
        pthread_mutex_lock(&g->m);
        if (!g->busy || g->reply_len >= 0) {
            /* nothing to send: sleep a little (2 ms of the GBA's time at most), or until a command */
            struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += g->powered ? 2000000 : 20000000;
            if (ts.tv_nsec >= 1000000000) { ts.tv_nsec -= 1000000000; ts.tv_sec++; }
            if (!(g->busy && g->reply_len < 0) && g->want_power == g->powered && !stopping) pthread_cond_timedwait(&g->cv, &g->m, &ts);
        }
        const int want = g->want_power, cmd_waiting = g->busy && g->reply_len < 0;
        pthread_mutex_unlock(&g->m);
        if (stopping) break;
        if (want != g->powered || g->hold_off) power(g, want);
        if (!g->powered) {
            if (cmd_waiting) {   /* nothing on the other end of the cable */
                pthread_mutex_lock(&g->m); g->reply_len = 0; pthread_mutex_unlock(&g->m);
                colo_defer_async(transfer_done, g);
            }
            continue;
        }
        if (g->card_len && g->core) {
            pthread_mutex_lock(&g->m);
            if (!colo_mgba_ereader_card(g->core, g->card, g->card_len)) colo_log("[gba] %d: no e-Reader in this GBA: the card is left\n", g->n + 1);
            g->card_len = 0;
            pthread_mutex_unlock(&g->m);
        }
        if (cmd_waiting) {
            u8 buf[5]; memcpy(buf, g->cmd, 5);
            run_until(g, g->start);
            int n = g->core ? colo_mgba_joybus(g->core, buf) : vgba_joybus(g->virt, buf, g->start);
            /* the GBA takes in the command while the reply goes back; a virtual GBA (no core) has
             * nothing to run, and answers at once rather than as slowly as the cable */
            const u64 end = g->core ? g->start + transfer_ticks(g->cmd[0]) : g->start;
            run_until(g, end);
            if (debug) colo_log("[gba] %d: %02x %02x%02x%02x%02x -> %d: %02x %02x %02x %02x %02x @%.3f\n", g->n + 1, g->cmd[0], g->cmd[1],
                                g->cmd[2], g->cmd[3], g->cmd[4], n, buf[0], buf[1], buf[2], buf[3], buf[4], (double)g->start / TIMER_CLOCK);
            for (u32 i = 0; i < (u32)n && i < g->in_len; i++) wr8(g->in + i, buf[i]);
            if (g->core) sleep_until_game(end);   /* not before the reply could be back */
            pthread_mutex_lock(&g->m);
            memcpy(g->reply, buf, 5);
            g->reply_len = n;
            g->done = end;
            pthread_mutex_unlock(&g->m);
            colo_defer_async(transfer_done, g);
        } else {
            run_until(g, colo_time_ticks());
            /* a virtual GBA has no screen of its own: once the game stops talking to or looking for it
             * after a link, turn it back off so a controller on the same socket works again */
            if (!g->core && auto_power && g->auto_powered && g->powered && g->want_power) {
                const u64 now = colo_time_ticks();
                u64 last = g->powered_at;
                if (g->last_probe > last) last = g->last_probe;
                if (g->last_cmd > last) last = g->last_cmd;
                if (now > last && now - last > TIMER_CLOCK * 3) {
                    pthread_mutex_lock(&g->m);
                    if (g->auto_powered && g->want_power && !g->busy) {
                        u64 cur = g->powered_at;
                        if (g->last_probe > cur) cur = g->last_probe;
                        if (g->last_cmd > cur) cur = g->last_cmd;
                        if (now > cur && now - cur > TIMER_CLOCK * 3) {
                            g->want_power = 0;
                            g->auto_powered = 0;
                        }
                    }
                    pthread_mutex_unlock(&g->m);
                }
            }
        }
        if (debug && g->core) {   /* when the GBA takes to the cable or leaves it */
            static int was[NSOCK] = {-1, -1, -1, -1};
            const int now = colo_mgba_listening(g->core);
            if (now != was[g->n]) colo_log("[gba] %d: %s the cable @%.3f\n", g->n + 1, now ? "on" : "off", (double)g->at / TIMER_CLOCK);
            was[g->n] = now;
        }
        take_audio(g);
    }
    if (g->core) colo_mgba_flush_save(g->core);
    return NULL;
}

/* ---------------------------------------------------------------- setup */
static void log_mgba(int level, const char* msg) { colo_log("[gba] mGBA %s: %s\n", level <= 2 ? "error" : "warning", msg); }

static void start(void)
{
    pthread_mutex_lock(&init_lock);
    if (inited) { pthread_mutex_unlock(&init_lock); return; }
    debug = getenv("COLO_DEBUG_GBA") != NULL;
    const char* b = getenv("COLO_GBA_BIOS");
    const char* p = getenv("COLO_GBA_POWER");
    if (p && !strcmp(p, "manual")) auto_power = 0;
    const int start_on = p && !strcmp(p, "on");
    if (getenv("COLO_GBA_VOLUME")) { int v = atoi(getenv("COLO_GBA_VOLUME")); volume = (v < 0 ? 0 : v > 200 ? 200 : v) * 256 / 100; }
    colo_mgba_set_log(log_mgba);
    for (int i = 0; i < NSOCK; i++) {
        Gba* g = &gbas[i];
        g->n = i;
        char k[32]; snprintf(k, sizeof k, "COLO_GBA%d", i + 1);
        const char* rom = getenv(k);
        snprintf(k, sizeof k, "COLO_GBA%d_SAVE", i + 1);
        const char* save = getenv(k);
        /* a save and no Game Pak: a virtual GBA, answering from the save (gba_virtual.c) */
        const int virt = (!rom || !*rom) && save && *save;
        if (!virt && (!rom || !*rom)) continue;
        /* the BIOS is optional: mGBA's own starts a Game Pak, and the Pokémon games take the game's
         * program themselves (only a GBA with no Game Pak needs a console's BIOS to take one) */
        snprintf(bios, sizeof bios, "%s", b && *b ? b : "builtin");
        if (!virt && strcmp(rom, "bios")) snprintf(g->rom, sizeof g->rom, "%s", rom);
        if (save && *save) snprintf(g->save, sizeof g->save, "%s", save);
        else if (g->rom[0]) default_save(g->rom, g->save, sizeof g->save);
        struct stat st;
        g->save_existed = g->save[0] && stat(g->save, &st) == 0 && st.st_size > 0;
        char err[1200];
        if (virt) {
            g->virt = vgba_new(g->save, err, sizeof err);
            if (!g->virt) { colo_log("[gba] %d: %s\n", i + 1, err); continue; }
            vgba_describe(g->virt, g->desc, sizeof g->desc);
        } else {
            /* "builtin": mGBA's own BIOS */
            g->core = colo_mgba_new(strcmp(bios, "builtin") ? bios : NULL, g->rom[0] ? g->rom : NULL, g->save[0] ? g->save : NULL, err, sizeof err);
            if (!g->core) { colo_log("[gba] %d: %s\n", i + 1, err); continue; }
            snprintf(g->desc, sizeof g->desc, "%s", colo_mgba_title(g->core));
        }
        pthread_mutex_init(&g->m, NULL);
        pthread_cond_init(&g->cv, NULL);
        g->on = 1; any = 1;
        g->reply_len = 0;
        g->want_power = start_on;
        if (g->virt) colo_log("[gba] %d: virtual, from the save: %s\n", i + 1, g->desc);
        else colo_log("[gba] %d: %s%s%s%s%s\n", i + 1, g->rom[0] ? "Game Pak " : "no Game Pak", g->rom,
                      g->desc[0] ? " (" : "", g->desc, g->desc[0] ? ")" : "");
        if (g->save[0]) colo_log("[gba] %d: save %s%s\n", i + 1, g->save, g->save_existed ? "" : " (new)");
        if (pthread_create(&g->thread, NULL, gba_main, g) != 0) { colo_log("[gba] %d: no thread\n", i + 1); g->on = 0; continue; }
        GXPC_GBAState(i, 1, NULL);
    }
    inited = 1;
    if (any) atexit(colo_gba_shutdown);   /* the saves written when the game closes */
    pthread_mutex_unlock(&init_lock);
}

/* the GBA answers the cable: in JOY Bus mode */
static int listening(const Gba* g) { return g->core ? colo_mgba_listening(g->core) : vgba_listening(g->virt, colo_time_ticks()); }

/* ---------------------------------------------------------------- what pad.cpp and the SDK see */
int colo_gba_socket(int chan)
{
    if (!inited) start();
    return chan >= 0 && chan < NSOCK && gbas[chan].on;
}
int colo_gba_any(void) { if (!inited) start(); return any; }
/* the game has asked for this socket in the last 2 seconds (it is looking for a GBA) */
int colo_gba_looked_for(int chan)
{
    if (!colo_gba_socket(chan)) return 0;
    const u64 last = gbas[chan].last_probe;
    if (!last) return 0;
    const u64 now = colo_time_ticks();
    return now >= last && now - last < TIMER_CLOCK * 2;
}
int colo_gba_powered(int chan) { return colo_gba_socket(chan) && gbas[chan].powered; }
/* a GBA is currently using its socket (on, turning on, or being looked for by the game);
 * while inactive a controller can share the same port (host/pad.cpp) */
int colo_gba_active(int chan)
{
    if (!colo_gba_socket(chan)) return 0;
    return gbas[chan].powered || gbas[chan].want_power || colo_gba_looked_for(chan);
}
/* a GBA with a screen and buttons to use (not a virtual one), and what it is */
int colo_gba_playable(int chan) { return colo_gba_socket(chan) && gbas[chan].core != NULL; }
const char* colo_gba_desc(int chan) { return colo_gba_socket(chan) ? gbas[chan].desc : ""; }

/* SIGetType's answer for a socket with a GBA: a GBA when it is on, else nothing (no response).
 * `link`: the game is looking for a GBA (a GBA screen's SIProbe, the GBA library's SIGetTypeAsync
 * before each command), not looking at its controllers, as it does every frame (colo_pad_probe). */
u32 colo_gba_type(int chan, int link)
{
    Gba* g = &gbas[chan];
    if (debug) {
        static u64 last_log[NSOCK]; static u32 since[NSOCK][2];
        since[chan][link != 0]++;
        if (colo_time_ticks() - last_log[chan] > TIMER_CLOCK) {
            colo_log("[gba] %d: asked for in the last second: %u looking for a GBA, %u by the controller check%s\n", chan + 1, since[chan][1], since[chan][0], g->powered ? "" : " (off)");
            last_log[chan] = colo_time_ticks(); since[chan][0] = since[chan][1] = 0;
        }
    }
    /* A GBA answers the cable only in JOY Bus mode. One that has left it (as the program the game sends
     * does once it starts, which the game waits to see) or never used it isn't there for the game. */
    const int there = g->powered && !g->hold_off && listening(g);
    if (!link) return there ? 0x00040000u : 0x8u;
    const u64 now = colo_time_ticks();
    pthread_mutex_lock(&g->m);
    if (!g->last_probe || now - g->last_probe > TIMER_CLOCK / 2) {   /* a new look */
        g->look_start = 0;
#if COLO_XD
        g->look_began = now;
#endif
    }
    g->last_probe = now ? now : 1;
#if COLO_XD
    /* XD's link screen waits to see the GBA come on (or go off and on, when it was on as it opened), and sees it
     * through a probe each frame that must find the change three times running (gbaCommandKeyRead): so the GBA comes
     * on half a second into the look, as a player would when asked, and an auto power off lasts half a second */
    const int may_switch_on = now - g->look_began > TIMER_CLOCK / 2 && now >= g->off_until;
#else
    const int may_switch_on = 1;
#endif
    if (auto_power && !g->hold_off) {
        if (!g->want_power && may_switch_on) {
            /* the game is looking for a GBA: switch it on (as the player does when the game asks) */
            g->want_power = 1; g->auto_powered = 1; g->look_start = 0;
            pthread_cond_signal(&g->cv);
        } else if (g->powered && now - g->last_cmd > TIMER_CLOCK * 2) {
            /* on, and the game looks at it without a word: it waits to see it switched */
            if (!g->look_start) g->look_start = now;
            else if (now - g->look_start > TIMER_CLOCK * 2) {
                g->want_power = 0; g->auto_powered = 0; g->hold_off = 1; g->look_start = 0;
#if COLO_XD
                g->off_until = now + TIMER_CLOCK / 2;
#endif
                colo_log("[gba] %d: the game is waiting for the GBA to be switched: off\n", chan + 1);
                pthread_cond_signal(&g->cv);
            }
        }
    }
    /* decided here, so the game sees the GBA off before it comes on again */
    const u32 t = g->powered && !g->hold_off && listening(g) ? 0x00040000u : 0x8u;
    pthread_mutex_unlock(&g->m);
    return t;
}

void colo_gba_set_power(int chan, int on)
{
    if (!colo_gba_socket(chan)) return;
    Gba* g = &gbas[chan];
    pthread_mutex_lock(&g->m); g->want_power = on; g->auto_powered = 0; pthread_cond_signal(&g->cv); pthread_mutex_unlock(&g->m);
}
int colo_gba_wants_power(int chan) { return colo_gba_socket(chan) && gbas[chan].want_power; }

void colo_gba_set_keys(int chan, u16 keys) { if (colo_gba_socket(chan)) gbas[chan].keys = keys; }

/* XD (pad.cpp's SIGetTypeAsync): the GBA library is about to send a command, which it doesn't when the GBA isn't
 * on the cable. XD's library keeps trying while the program it sent starts (agbCommunication.cpp's _upload_16s: an
 * Emerald Game Pak stays on the cable 0.4 s after the boot key, then is off it 1.3 s): that is the game talking to the
 * GBA, not waiting to see it switched */
void colo_gba_attempt(int chan, u32 type)
{
    if (!colo_gba_socket(chan)) return;
    Gba* g = &gbas[chan];
    const u64 now = colo_time_ticks();
    pthread_mutex_lock(&g->m);
    g->last_cmd = now ? now : 1; g->look_start = 0;
    pthread_mutex_unlock(&g->m);
    if (debug && type != 0x00040000u) colo_log("[gba] %d: a command, with no GBA on the cable @%.3f\n", chan + 1, (double)now / TIMER_CLOCK);
}

/* SITransfer: a command to the GBA on `chan`; the reply goes to `in` and then `cb(chan, status,
 * context)` runs as SI's interrupt would. FALSE when the channel is busy or has no GBA. */
int colo_gba_transfer(s32 chan, gptr out, u32 out_len, gptr in, u32 in_len, gptr cb, s64 delay)
{
    if (!colo_gba_socket(chan)) return 0;
    Gba* g = &gbas[chan];
    pthread_mutex_lock(&g->m);
    if (g->busy) { pthread_mutex_unlock(&g->m); return 0; }
    memset(g->cmd, 0, sizeof g->cmd);
    for (u32 i = 0; i < out_len && i < 5; i++) g->cmd[i] = rd8(out + i);
    g->in = in; g->in_len = in_len; g->cb = cb;
    u64 now = colo_time_ticks();
    /* SI waits `delay` after the channel's last transfer */
    g->start = delay > 0 && g->done + (u64)delay > now ? g->done + (u64)delay : now;
    g->last_cmd = now ? now : 1; g->look_start = 0;
    g->busy = 1; g->reply_len = -1;
    pthread_cond_signal(&g->cv);
    pthread_mutex_unlock(&g->m);
    return 1;
}

/* audio.c: the GBAs' sound into a block of the game's (32 kHz stereo) */
void colo_gba_mix(s16* buf, int frames, int rate)
{
    if (!any) return;
    for (int i = 0; i < NSOCK; i++) {
        Gba* g = &gbas[i];
        if (!g->on || !g->powered) continue;
        pthread_mutex_lock(&g->m);
        if (!g->core) { pthread_mutex_unlock(&g->m); continue; }
        if (!g->rate) g->rate = colo_mgba_audio_rate(g->core);
        /* about 40 ms queued: a little faster when more has built up, slower when less, by no more
         * than half a percent (no one hears that); past 200 ms, the excess is dropped at once */
        const double target = g->rate * 0.04;
        if (g->ring_w - g->ring_r > (unsigned)(g->rate / 5)) g->ring_r = g->ring_w - (unsigned)target;
        const double have = (double)(g->ring_w - g->ring_r);
        double adjust = (have - target) / target * 0.005;
        if (adjust < -0.005) adjust = -0.005;
        if (adjust > 0.005) adjust = 0.005;
        const double step = (double)g->rate / rate * (1.0 + adjust);
        for (int f = 0; f < frames && g->ring_w - g->ring_r >= 2; f++) {
            unsigned a = g->ring_r & 8191, b = (g->ring_r + 1) & 8191;
            const double t = g->phase;
            int l = (int)(g->ring[a * 2] + (g->ring[b * 2] - g->ring[a * 2]) * t);
            int r = (int)(g->ring[a * 2 + 1] + (g->ring[b * 2 + 1] - g->ring[a * 2 + 1]) * t);
            l = buf[f * 2] + l * volume / 256; r = buf[f * 2 + 1] + r * volume / 256;
            buf[f * 2] = (s16)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            buf[f * 2 + 1] = (s16)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
            g->phase += step;
            while (g->phase >= 1.0) { g->phase -= 1.0; g->ring_r++; }
        }
        pthread_mutex_unlock(&g->m);
    }
}

/* An e-Reader card's dot code, dropped on the window (.raw, as e-Reader card dumps are kept): the
 * first GBA that is on with an e-Reader in it reads it next, as Dolphin's Integrated GBA does.
 * (Whether the Game Pak is an e-Reader is set when it is loaded, so another thread may read it.) */
void colo_gba_card(const char* path)
{
    if (!any) return;
    FILE* f = fopen(path, "rb");
    if (!f) { colo_log("[gba] can't open the card %s\n", path); return; }
    static u8 buf[0x10000];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    for (int i = 0; i < NSOCK; i++) {
        Gba* g = &gbas[i];
        if (!g->on || !g->powered || !g->core || !colo_mgba_has_ereader(g->core)) continue;
        pthread_mutex_lock(&g->m);
        if (n) { memcpy(g->card, buf, n); g->card_len = n; }
        pthread_cond_signal(&g->cv);
        pthread_mutex_unlock(&g->m);
        colo_log("[gba] %d: card %s (%zu bytes) for the e-Reader\n", i + 1, path, n);
        return;
    }
    colo_log("[gba] no GBA with an e-Reader is on to read the card %s\n", path);
}

/* at exit: the saves written */
void colo_gba_shutdown(void)
{
    if (!any) return;
    stopping = 1;
    for (int i = 0; i < NSOCK; i++) {
        Gba* g = &gbas[i];
        if (!g->on) continue;
        pthread_mutex_lock(&g->m); pthread_cond_signal(&g->cv); pthread_mutex_unlock(&g->m);
        pthread_join(g->thread, NULL);
        if (g->core) colo_mgba_free(g->core);
        vgba_free(g->virt);
        g->core = NULL; g->virt = NULL; g->on = 0;
    }
    any = 0;
}
