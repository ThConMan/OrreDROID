/* Offline picker tests. From the port root, repeat with -DCOLO_XD=1 for XD:
 * cc -O2 -ffunction-sections -fdata-sections tools/test_randomizer.c -Wl,--gc-sections -o /tmp/test_randomizer && /tmp/test_randomizer
 * Stand in for the disc's six stats with a single total in the first field. */
#include <assert.h>
#include "../host/colo.h"
static u16 stat_at(gptr at);
#define rd32(at) ((gptr)0)
#define rd16(at) stat_at(at)
#include "../host/randomizer.c"

static u16 totals[MAX_SPECIES];
static u16 stat_at(gptr at)
{
    assert(at / SPECIES_SIZE < MAX_SPECIES);
    return at % SPECIES_SIZE == SP_STATS ? totals[at / SPECIES_SIZE] : 0;
}

int main(void)
{
    Run run = { .options = OPT_SHADOW | OPT_SIMILAR | OPT_SPREAD | OPT_FULL_BAND };
    Run old = run;
    old.options &= ~OPT_FULL_BAND;
    u16 ids[MAX_SPECIES], near[MAX_SPECIES], original = 244;
    u8 taken[MAX_SPECIES] = {0};
    for (u32 i = 1; i < MAX_SPECIES; i++) {
        ids[i - 1] = i;
        totals[i] = 580;
    }
    /* Exactly +/-10% is in range, even beyond the closest 24. */
    totals[1] = 521;
    totals[2] = 522;
    totals[260] = 638;
    totals[261] = 639;
    assert(band(&old, ids, 261, 580, near) == 24);
    old.seed = 1;
    assert(pick(&old, ids, 261, TAG_SHADOW, 21, original, NULL) == 13);
    assert(band(&run, ids, 261, 580, near) == 259);
    weigh(&run, LOAD_SHADOWS, ids, 261, &original, 1);
    weights = loads[LOAD_SHADOWS];
    assert(!weights[1] && weights[2] && weights[260] && !weights[261]);
    take(&run, taken, 243);
    u32 hits[262] = {0};
    for (run.seed = 1; run.seed <= 100000; run.seed++) {
        u16 id = pick(&run, ids, 261, TAG_SHADOW, 21, original, taken);
        assert(id >= 2 && id <= 260 && id != original && id != 243);
        hits[id]++;
    }
    for (u32 id = 2; id <= 260; id++)
        if (id != original && id != 243) assert(hits[id] > 250 && hits[id] < 550);

    /* No retries needed when the only match is the original, or every match is taken. */
    weights = NULL;
    assert(pick(&run, &original, 1, TAG_SHADOW, 21, original, NULL) == original);
    for (u32 id = 2; id <= 260; id++) take(&run, taken, id);
    assert(pick(&run, ids, 260, TAG_SHADOW, 21, original, taken) == 1);
    take(&run, taken, 1);
    assert(pick(&run, ids, 260, TAG_SHADOW, 21, original, taken) != original);

    /* A family can repeat only when no other family is left. */
    Run families = run;
    families.options |= OPT_NO_REPEATS;
    family[20] = family[21] = 20;
    family[22] = 22;
    same_number[20] = 20;
    same_number[21] = 21;
    same_number[22] = 22;
    memset(taken, 0, sizeof taken);
    take(&families, taken, 20);
    assert(pick(&families, ids + 19, 3, TAG_SHADOW, 21, original, taken) == 22);
    take(&families, taken, 22);
    assert(pick(&families, ids + 19, 3, TAG_SHADOW, 21, original, taken) == 21);

    /* A large pack can push the sum of weights above UINT32_MAX. */
    for (u32 i = 1; i < MAX_SPECIES; i++) totals[i] = 580;
    weigh(&run, LOAD_SHADOWS, ids, MAX_SPECIES - 1, &original, 1);
    weights = loads[LOAD_SHADOWS];
    int reached_end = 0;
    for (run.seed = 1; run.seed <= 100; run.seed++) {
        u16 id = pick(&run, ids, MAX_SPECIES - 1, TAG_SHADOW, 21, original, NULL);
        assert(id && id != original);
        if (id > 3000) reached_end = 1;
    }
    assert(reached_end);
    puts("Randomizer checks passed.");
}
