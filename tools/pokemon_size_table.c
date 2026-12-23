/* host/pokemonsize.c's START: where each hundredth's places begin within its size's ODDS[size] * 1000 places, along
 * CURVE (the bell curve host/pokemonsize.c describes), worked out in floats as the port first drew sizes, so a Pokemon
 * keeps the size it had then. Run it when ODDS or CURVE change and paste its table into host/pokemonsize.c (and the
 * launcher's src/pokemon-size.js). It checks that every hundredth has places and that they run in order.
 *   gcc -O2 -ffp-contract=off tools/pokemon_size_table.c -o table && ./table */
#include <stdio.h>
#include <math.h>
#include <stdint.h>
typedef float f32; typedef uint32_t u32; typedef uint8_t u8; typedef uint16_t u16;
enum { SIZE_COUNT = 7, LOWEST = 30, HIGHEST = 200, END_ODDS = 1 };
static const u8 FIRST[SIZE_COUNT + 1] = {LOWEST, 49, 67, 85, 116, 144, 172, HIGHEST + 1};
static const u16 ODDS[SIZE_COUNT] = {10, 30, 110, 700, 110, 30, 10};
static const f32 Z_AT_BOUND[SIZE_COUNT - 1] = {-2.3263479f, -1.7506861f, -1.0364334f, 1.0364334f, 1.7506861f, 2.3263479f};
static f32 bound(int i) { return (FIRST[i] - 0.5f) / 100; }
static f32 z_slope(int i)
{
    if (i == 1) return (Z_AT_BOUND[1] - Z_AT_BOUND[0]) / (bound(2) - bound(1));
    if (i == SIZE_COUNT - 1) return (Z_AT_BOUND[i - 1] - Z_AT_BOUND[i - 2]) / (bound(i) - bound(i - 1));
    f32 left = (Z_AT_BOUND[i - 1] - Z_AT_BOUND[i - 2]) / (bound(i) - bound(i - 1));
    f32 right = (Z_AT_BOUND[i] - Z_AT_BOUND[i - 1]) / (bound(i + 1) - bound(i));
    f32 wl = bound(i + 1) - bound(i), wr = bound(i) - bound(i - 1);
    return (left * wl + right * wr) / (wl + wr);
}
static f32 z_at(f32 scale)
{
    if (scale <= bound(1)) return Z_AT_BOUND[0] + z_slope(1) * (scale - bound(1));
    if (scale >= bound(SIZE_COUNT - 1)) return Z_AT_BOUND[SIZE_COUNT - 2] + z_slope(SIZE_COUNT - 1) * (scale - bound(SIZE_COUNT - 1));
    int i = 1;
    while (scale > bound(i + 1)) i++;
    f32 w = bound(i + 1) - bound(i), t = (scale - bound(i)) / w;
    return (2 * t * t * t - 3 * t * t + 1) * Z_AT_BOUND[i - 1] + (t * t * t - 2 * t * t + t) * w * z_slope(i)
         + (-2 * t * t * t + 3 * t * t) * Z_AT_BOUND[i] + (t * t * t - t * t) * w * z_slope(i + 1);
}
static f32 curve(f32 scale) { return 0.5f * (1.0f + erff(z_at(scale) * 0.70710678f)); }
static f32 below_hundredth(int v)
{
    static f32 edge[HIGHEST - LOWEST + 2]; static int made;
    if (!made) { for (int e = 0; e <= HIGHEST - LOWEST + 1; e++) edge[e] = curve((LOWEST + e - 0.5f) / 100); made = 1; }
    return edge[v - LOWEST];
}
/* the hundredth place k (roll * 1000 + the finer bits) of size `size` has, as the port first worked it out */
static int float_hundredths(u32 size, u32 k)
{
    volatile f32 within = ((f32)(k / 1000) + (f32)(k % 1000) / 1000.0f) / (f32)ODDS[size];
    int first = FIRST[size], last = FIRST[size + 1] - 1;
    const f32 end = (f32)END_ODDS / ODDS[size];
    f32 w = within;
    if (first == LOWEST) { if (w < end) return LOWEST; first++, w = (w - end) / (1 - end); }
    if (last == HIGHEST) { if (w >= 1 - end) return HIGHEST; last--, w /= 1 - end; }
    const f32 from = below_hundredth(first), to = below_hundredth(last + 1);
    const f32 at = from + w * (to - from);
    int v = first;
    while (v < last && at >= below_hundredth(v + 1)) v++;
    return v;
}
int main(void)
{
    /* START[v - LOWEST]: the first k (within its size's ODDS[size]*1000) with hundredth v */
    int monotone = 1;
    printf("static const u32 START[HIGHEST - LOWEST + 1] = {");
    int printed = 0;
    for (u32 s = 0; s < SIZE_COUNT; s++) {
        int last = -1;
        for (u32 k = 0; k < ODDS[s] * 1000u; k++) {
            int v = float_hundredths(s, k);
            if (v < FIRST[s] || v >= FIRST[s + 1]) { fprintf(stderr, "out of size %u %u %d\n", s, k, v); return 1; }
            if (v < last) monotone = 0;
            while (last < v) {   /* every hundredth must start somewhere */
                last = last < 0 ? FIRST[s] : last + 1;
                if (last != v) { fprintf(stderr, "skipped hundredth %d in size %u\n", last, s); return 1; }
                printf("%s%s%u", printed ? "," : "", printed % 12 ? " " : "\n    ", k); printed++;
            }
        }
        if (last != FIRST[s + 1] - 1) { fprintf(stderr, "size %u ends at %d\n", s, last); return 1; }
    }
    printf("\n};\n");
    if (!monotone || printed != HIGHEST - LOWEST + 1) { fprintf(stderr, "out of order (%d hundredths)\n", printed); return 1; }
    return 0;
}
