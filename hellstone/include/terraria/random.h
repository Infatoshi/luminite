// Bit-exact port of legacy .NET System.Random (the seeded constructor path).
//
// Algorithm: Knuth subtractive generator (TAOCP Vol 2, Section 3.6, "ran3").
// .NET Framework's System.Random has used this since v1.0 and .NET 6+ keeps
// it as the seeded fallback for backwards-compatible determinism. Terraria
// (net40 target, runs on Mono / .NET Core) seeds and consumes it directly,
// so a bit-exact port is the foundation of every parity test in this repo.
//
// Validated against the C# oracle in cs/runner/ via parity/compare/random_parity.py.

#ifndef TERRARIA_RANDOM_H
#define TERRARIA_RANDOM_H

#include <stdint.h>

typedef struct {
    int32_t seed_array[56];
    int32_t inext;
    int32_t inextp;
} tr_random_t;

#define TR_RANDOM_MBIG 2147483647 /* Int32.MaxValue */

/* Inline sampling for hot callers (rng_stream.c). The out-of-line
 * tr_random_* functions below call these, so there is one definition. */
static inline int32_t tr_random_sample_fast(tr_random_t *r)
{
    int32_t loc_inext  = r->inext  + 1; if (loc_inext  >= 56) loc_inext  = 1;
    int32_t loc_inextp = r->inextp + 1; if (loc_inextp >= 56) loc_inextp = 1;

    /* C# int subtraction is unchecked two's-complement wrap. */
    int32_t ret = (int32_t)((uint32_t)r->seed_array[loc_inext]
                            - (uint32_t)r->seed_array[loc_inextp]);
    if (ret == TR_RANDOM_MBIG) ret--;
    if (ret <  0)    ret += TR_RANDOM_MBIG;

    r->seed_array[loc_inext] = ret;
    r->inext  = loc_inext;
    r->inextp = loc_inextp;
    return ret;
}

static inline double tr_random_next_double_fast(tr_random_t *r)
{
    return tr_random_sample_fast(r) * (1.0 / TR_RANDOM_MBIG);
}

static inline int32_t tr_random_next_max_fast(tr_random_t *r, int32_t max_exclusive)
{
    return (int32_t)(tr_random_next_double_fast(r) * max_exclusive);
}

/* min_inclusive <= max_exclusive. min == max still consumes one sample.
 * Large ranges use UnifiedRandom.GetSampleForLargeRange (two draws). */
static inline int32_t tr_random_next_range_fast(tr_random_t *r, int32_t min_inclusive,
                                                int32_t max_exclusive)
{
    int64_t range = (int64_t)max_exclusive - (int64_t)min_inclusive;
    if (range <= (int64_t)INT32_MAX)
        return (int32_t)((int64_t)(tr_random_next_double_fast(r) * (double)range)) + min_inclusive;
    {
        int32_t num = tr_random_sample_fast(r);
        double sample;
        if (tr_random_sample_fast(r) % 2 == 0)
            num = -num;
        sample = ((double)num + 2147483646.0) / 4294967293.0;
        return (int32_t)((int64_t)(sample * (double)range) + (int64_t)min_inclusive);
    }
}

void    tr_random_init(tr_random_t *r, int32_t seed);
int32_t tr_random_next(tr_random_t *r);
int32_t tr_random_next_max(tr_random_t *r, int32_t max_exclusive);
int32_t tr_random_next_range(tr_random_t *r, int32_t min_inclusive, int32_t max_exclusive);
double  tr_random_next_double(tr_random_t *r);

#endif
