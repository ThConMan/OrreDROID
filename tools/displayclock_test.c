/* cc tools/displayclock_test.c -o t -lm -lpthread && ./t : host/displayclock.h against a made-up screen. Frames begin on
 * the clock's ticks (late by the timer's unevenness) and take a while; each refresh shows the newest one done.
 * Prints how many refreshes repeated a frame and how many frames were never shown, without the clock and with it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define colo_log printf
#include "../host/displayclock.h"

static double rnd(void) { return (double)rand() / RAND_MAX; }
static int run(double hz, int ticks, double work_ms, double jitter_ms, int follow, int pause, int* skipped, double* speed)
{
    enum { SECONDS = 120 };
    const double p = 1e9 / hz;
    const long retrace = 16683350;
    static double done[60000]; int nd = 0;
    pthread_mutex_t mu = dc.mu; (void)dc_count; memset(&dc, 0, sizeof dc); dc.mu = mu; srand(5);
    int64_t next = 1000000000, vs = 0; long ticked = 0;
    const int64_t end = 1000000000ll * (SECONDS + 1);
    double busy = 0, queued = 0; int have = 0;
    while (next < end) {
        next += dc_tick(next, retrace, ticks); ticked++;
        while (vs * p < next) {
            const double t = vs++ * p;
            if (follow && !(pause && t > 40e9 && t < 43e9)) colo_display_refresh((int64_t)(t + 12345 + (rnd() - .5) * 1e5));
        }
        if (have && queued <= next) { if (follow) colo_display_frame_done((int64_t)queued, 0.45); have = 0; }
        double start = next + rnd() * jitter_ms * 1e6; if (start < busy) start = busy;
        busy = start + (work_ms + (rnd() - .5) * jitter_ms) * 1e6;
        done[nd++] = busy; queued = busy; have = 1;
    }
    *speed = (double)ticked / ticks / ((next - 1e9) / 1e9) / (1e9 / retrace);
    int repeats = 0, i = 0, last = -1; *skipped = 0;
    const double per = p > 1e9 / (59.94 * ticks) * .9 ? 1 : 1e9 / (59.94 * ticks) / p;   /* refreshes a frame should last */
    int held = 0;
    for (double t = ceil(10e9 / p) * p; t < end - 1e9; t += p) {
        while (i < nd && done[i] <= t) i++;
        const int now = i - 1;
        if (now == last) { if (++held >= (int)(per + .5)) repeats++; }
        else { if (last >= 0 && now - last > (ticks * 59.94 / hz > 1.5 ? 2 : 1)) *skipped += now - last - 1; held = 0; }
        last = now;
    }
    return repeats;
}
int main(void)
{
    static const double hz[] = { 60, 59.94, 60.1, 120, 90, 144 };
    printf("screen fps  work    repeated / skipped before -> after   speed\n");
    int bad = 0;
    for (int h = 0; h < 6; h++) for (int ticks = 1; ticks <= 2; ticks++) for (int w = 0; w < 3; w++) for (int pause = 0; pause < 2; pause++) {
        const double work[] = { 3, 6, 11 };
        if (ticks == 2 && w == 2) continue;
        int s0, s1; double v0, v1;
        const int r0 = run(hz[h], ticks, work[w], 1.5, 0, pause, &s0, &v0), r1 = run(hz[h], ticks, work[w], 1.5, 1, pause, &s1, &v1);
        printf("%6.2f %3d %4.0f ms%s  %5d /%5d -> %5d /%5d   %.4f\n", hz[h], ticks * 60, work[w], pause ? " gap" : "    ", r0, s0, r1, s1, v1);
        if (r1 + s1 > (r0 + s0) * 1.05 + 4 || v1 > 1.005 || v1 < 0.995) bad++;
    }
    printf(bad ? "%d WORSE\n" : "ok\n", bad);
    return bad != 0;
}
