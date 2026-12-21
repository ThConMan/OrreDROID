/* The game's 32 kHz output to the output device's own rate, for host/audio.c.
 *
 * SDL converts the rate itself when the device runs at another one, but SDL2's converter (the Windows build's
 * SDL2 2.32; sdl2-compat on Linux and macOS is not affected) puts a jump in the wave each time its device thread
 * hands it a buffer when the rates are not a simple ratio: at 44.1 kHz (and 22.05, 24, 88.2 kHz) that is a click
 * every 16 ms, heard as a crackle on clear, high sounds. And to a slower device (16 kHz: a Bluetooth headset while
 * its microphone is on) SDL, sdl2-compat too, folds everything above 8 kHz back down as harsh noise. So audio.c takes
 * the device's rate and converts here: a windowed-sinc filter (Kaiser window, TAPS input samples long, its phase
 * interpolated between PHASES steps), its cutoff below the lower rate's half, so a slower device gets no aliases.
 * Plain C with no game headers: the stream state carries over from one 5 ms block to the next. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define TAPS 64           /* input samples under the filter (even) */
#define HALF (TAPS / 2)
#define PHASES 128        /* table steps between two input samples */
#define MAX_IN 4096       /* input frames one call takes */
#define PI 3.14159265358979323846

typedef struct ColoResampler {
    double step;                      /* input samples per output sample */
    double pos;                       /* the next output's position, in input samples from buf[0] */
    int have;                         /* frames in buf */
    float table[PHASES + 1][TAPS];    /* the filter at each phase */
    float buf[(TAPS + MAX_IN) * 2];   /* the input still needed (stereo) */
} ColoResampler;

static double bessel_i0(double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 40; k++) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
    return sum;
}

ColoResampler* colo_resampler_new(int in_rate, int out_rate)
{
    if (in_rate <= 0 || out_rate <= 0) return NULL;
    ColoResampler* r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->step = (double)in_rate / out_rate;
    /* the cutoff, as a fraction of the input's half rate: just under the lower half rate */
    const double cut = (out_rate < in_rate ? (double)out_rate / in_rate : 1.0) * 0.90;
    const double beta = 8.0, norm = bessel_i0(beta);
    for (int p = 0; p <= PHASES; p++) {
        double sum = 0;
        for (int k = 0; k < TAPS; k++) {
            /* the distance from the output to input sample k, when the output lies p/PHASES past sample HALF-1 */
            const double t = (double)(HALF - 1 - k) + (double)p / PHASES;
            const double x = PI * cut * t;
            const double sinc = t == 0 ? 1.0 : sin(x) / x;
            const double u = t / HALF;
            const double w = fabs(u) >= 1 ? 0 : bessel_i0(beta * sqrt(1 - u * u)) / norm;
            r->table[p][k] = (float)(cut * sinc * w);
            sum += cut * sinc * w;
        }
        for (int k = 0; k < TAPS; k++) r->table[p][k] = (float)(r->table[p][k] / sum);   /* unity gain at DC */
    }
    /* start as if silence came before, with the first output on the first input sample */
    r->have = HALF - 1;
    r->pos = HALF - 1;
    return r;
}

void colo_resampler_free(ColoResampler* r) { free(r); }

/* frames (stereo s16) in, up to max_out frames out; returns the frames written */
int colo_resample(ColoResampler* r, const int16_t* in, int frames, int16_t* out, int max_out)
{
    if (frames > TAPS + MAX_IN - r->have) frames = TAPS + MAX_IN - r->have;
    if (frames < 0) frames = 0;
    for (int i = 0; i < frames * 2; i++) r->buf[r->have * 2 + i] = in[i];
    r->have += frames;
    int n = 0;
    /* an output at pos needs input up to floor(pos) + HALF */
    while (n < max_out && (int)r->pos + HALF < r->have) {
        const int i = (int)r->pos;
        const double f = (r->pos - i) * PHASES;
        const int p = (int)f;
        const float a = (float)(f - p);
        const float* c0 = r->table[p];
        const float* c1 = r->table[p + 1];
        const float* s = &r->buf[(i - HALF + 1) * 2];
        float l = 0, rr = 0;
        for (int k = 0; k < TAPS; k++) {
            const float c = c0[k] + (c1[k] - c0[k]) * a;
            l += s[k * 2] * c;
            rr += s[k * 2 + 1] * c;
        }
        out[n * 2] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : lrintf(l));
        out[n * 2 + 1] = (int16_t)(rr > 32767 ? 32767 : rr < -32768 ? -32768 : lrintf(rr));
        n++;
        r->pos += r->step;
    }
    /* keep what the next outputs still need: from floor(pos) - HALF + 1 on */
    int drop = (int)r->pos - HALF + 1;
    if (drop > r->have) drop = r->have;
    if (drop > 0) {
        memmove(r->buf, &r->buf[drop * 2], (size_t)(r->have - drop) * 2 * sizeof(float));
        r->have -= drop;
        r->pos -= drop;
    }
    return n;
}

/* The DSP's polyphase filters, for port_src/musyx_dsp.c's sample rate conversion (srcSelect 0, MusyX's default):
 * entry i of 3 sets (coefSelect) of 128 phases of 4 taps, oldest input sample first, 1.0 = 32768. The console keeps
 * them in the DSP's coefficient ROM; these are rebuilt the way Dolphin's free DSP ROM rebuilds them (windowed sincs:
 * Hamming at half band, Kaiser at three quarters, Hamming at full band, each set's largest sum 32767), which is
 * within 0.07% of the console's default set (1) where its values are known. */
int colo_dsp_polyphase(int i)
{
    static int16_t table[3 * 128 * 4];
    static int built;
    if (!built) {
        static const double band[3] = {0.5, 0.75, 1.0};
        const double beta = PI * 9 / 4;
        for (int set = 0; set < 3; set++) {
            double c[512], most = 0;
            for (int n = 0; n < 512; n++) {
                const double x = PI * band[set] * (-2.0 + 4.0 * n / 511.0), r = 2.0 * n / 511.0 - 1.0;
                const double w = set == 1 ? bessel_i0(beta * sqrt(fmax(0.0, 1 - r * r))) / bessel_i0(beta)
                                          : 0.54 - 0.46 * cos(2 * PI * n / 511.0);
                c[n] = (x == 0 ? 1.0 : sin(x) / x) * w;
            }
            /* phase p's tap k is the window's point 128 k + 127 - p */
            for (int p = 0; p < 128; p++) {
                double sum = 0;
                for (int k = 0; k < 4; k++) sum += c[128 * k + 127 - p];
                if (sum > most) most = sum;
            }
            for (int p = 0; p < 128; p++)
                for (int k = 0; k < 4; k++) table[(set * 128 + p) * 4 + k] = (int16_t)nearbyint(c[128 * k + 127 - p] / most * 32767);
        }
        built = 1;
    }
    return i >= 0 && i < 3 * 128 * 4 ? table[i] : 0;
}
