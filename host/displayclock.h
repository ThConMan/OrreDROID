/* The retrace clock kept in step with the phone's or tablet's screen (host/os.c retrace_thread).
 *
 * The console's 59.94 Hz and a screen's 60 drift through each other once in about 17 seconds. While a frame is ready
 * right as the screen refreshes, a little unevenness in the timer or the drawing puts it on one side or the other, so
 * for a few seconds some frames are shown twice and others never: running people stutter, then it clears up. So where
 * the screen's rate is a whole multiple of the game's (within 1%), the clock takes the screen's rate, and moves until
 * frames are done in the middle of a refresh, as far from both sides as they can be. Any other screen (90 Hz, 144) and
 * one that says nothing for a moment (the app in the background) leave the clock as it was.
 *
 * The screen's refreshes come from a CADisplayLink (glmtl_device.mm) or Android's choreographer (host/android.c), all
 * times in nanoseconds of CLOCK_MONOTONIC. Of the game only colo_log: tools/displayclock_test.c runs it. */
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { DC_SEEN = 24 };
#define DC_STALE 250000000ll   /* a screen not heard from for this long is not followed */
#define DC_SLEW 0.01           /* the most a tick is moved, of its length: the game's speed stays within 1% */

static struct {
    pthread_mutex_t mu;
    int64_t seen[DC_SEEN];     /* the last refreshes, oldest first */
    int n;
    double period;             /* 0: not known, or uneven */
    double offset;             /* a tick's place after a refresh */
    int following;             /* the last tick followed the screen */
    int own;                   /* and each tick has a refresh of its own (not 120 fps on a 60 Hz screen) */
    int alone;                 /* COLO_SCREEN_CLOCK=0: never follow it (testing) */
    int64_t last_done;
    int frames, repeated, missed;   /* counted for the log: frames done, refreshes that had no new one where the
                                     * frame before had one of its own, frames another replaced before a refresh */
} dc = { .mu = PTHREAD_MUTEX_INITIALIZER };

/* the refreshes' period: their span over how many it holds (some go unreported), if they fall evenly */
static double dc_fit(void)
{
    double gap[DC_SEEN - 1];
    if (dc.n < DC_SEEN) return 0;
    for (int i = 0; i < DC_SEEN - 1; i++) {
        const double g = (double)(dc.seen[i + 1] - dc.seen[i]);
        int k = i;
        while (k > 0 && gap[k - 1] > g) { gap[k] = gap[k - 1]; k--; }
        gap[k] = g;
    }
    const double middle = gap[(DC_SEEN - 1) / 2], span = (double)(dc.seen[DC_SEEN - 1] - dc.seen[0]);
    if (middle < 3e6 || middle > 5e7) return 0;
    const double period = span / round(span / middle);
    for (int i = 1; i < DC_SEEN; i++)
        if (fabs(remainder((double)(dc.seen[i] - dc.seen[0]), period)) > period * 0.15) return 0;
    return period;
}

/* the screen refreshed at t */
void colo_display_refresh(int64_t t)
{
    pthread_mutex_lock(&dc.mu);
    if (dc.n && t <= dc.seen[dc.n - 1]) { pthread_mutex_unlock(&dc.mu); return; }
    if (dc.n && t - dc.seen[dc.n - 1] > DC_STALE) dc.n = 0;
    if (dc.n == DC_SEEN) { for (int i = 1; i < DC_SEEN; i++) dc.seen[i - 1] = dc.seen[i]; dc.n--; }
    dc.seen[dc.n++] = t;
    dc.period = dc_fit();
    pthread_mutex_unlock(&dc.mu);
}

/* a frame was ready for the screen at t: the ticks move, a little a frame, until that is `want` of the way from one
 * refresh to the next */
void colo_display_frame_done(int64_t t, double want)
{
    pthread_mutex_lock(&dc.mu);
    if (dc.period > 0 && dc.n) {
        const int64_t ref = dc.seen[dc.n - 1];
        const double at = floor((double)(t - ref) / dc.period), was = floor((double)(dc.last_done - ref) / dc.period);
        if (dc.last_done && t - dc.last_done < 100000000) {
            const double between = round((double)(t - dc.last_done) / dc.period);
            dc.frames++;
            if (at == was) dc.missed++;
            else if (at - was > between || (at - was == 2 && dc.period > 12e6)) dc.repeated++;
        }
    }
    dc.last_done = t;
    if (dc.following && dc.period > 0) {
        const double off = remainder((double)(t - dc.seen[dc.n - 1]) - want * dc.period, dc.period);
        dc.offset = remainder(dc.offset - off * 0.03, dc.period);
    }
    pthread_mutex_unlock(&dc.mu);
}

/* whether the clock follows the screen and each frame has a refresh of its own */
int colo_display_following(void)
{
    pthread_mutex_lock(&dc.mu);
    const int own = dc.own;
    pthread_mutex_unlock(&dc.mu);
    return own;
}

/* how long after the tick at `last` the next comes: `ticks` to a retrace of `retrace` ns, or to the screen's
 * nearest to it */
static long dc_tick(int64_t last, long retrace, int ticks)
{
    double tick = (double)retrace / ticks;
    pthread_mutex_lock(&dc.mu);
    const double p = dc.period;
    const double whole = p > 0 ? round((double)retrace / p) : 0;
    const int64_t age = dc.n ? last - dc.seen[dc.n - 1] : 0;
    dc.following = !dc.alone && whole >= 1 && ticks <= 2 && fabs(whole * p - (double)retrace) < retrace * 0.01 && age < DC_STALE && age > -DC_STALE;
    dc.own = dc.following && whole >= ticks;
    if (dc.following) {
        tick = whole * p / ticks;
        const double grid = tick < p ? tick : p, most = tick * DC_SLEW;
        const double off = remainder((double)(last - dc.seen[dc.n - 1]) + tick - dc.offset, grid);
        tick -= off > most ? most : off < -most ? -most : off;
    }
    pthread_mutex_unlock(&dc.mu);
    return (long)tick;
}

/* the log's line, once a minute (every 17 s with COLO_SCREEN_CLOCK, 1 for as it is): how evenly the frames met the screen */
static int dc_count(int64_t t, int tell)
{
    static int64_t since, every = 60000000000ll;
    if (!since) { const char* e = getenv("COLO_SCREEN_CLOCK"); since = t; dc.alone = e && !strcmp(e, "0"); if (e) every = 17000000000ll; }
    if (t - since < every) return 0;
    since = t;
    pthread_mutex_lock(&dc.mu);
    const int frames = dc.frames, repeated = dc.repeated, missed = dc.missed, following = dc.following;
    const double period = dc.period;
    dc.frames = dc.repeated = dc.missed = 0;
    pthread_mutex_unlock(&dc.mu);
    if (!tell || !frames) return 0;
    colo_log("screen: %.2f Hz, %s; %d frames: %d late, %d left out\n", period > 0 ? 1e9 / period : 0.0,
             following ? "followed" : "not followed", frames, repeated, missed);
    return 1;
}
