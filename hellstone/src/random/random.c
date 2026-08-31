#include "terraria/random.h"

#define MBIG  2147483647  // Int32.MaxValue
#define MSEED 161803398   // golden ratio scaled

static int32_t internal_sample(tr_random_t *r);

/* C# int subtraction is unchecked two's-complement wrap. */
static int32_t wrap_sub(int32_t a, int32_t b) {
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

void tr_random_init(tr_random_t *r, int32_t seed) {
    // Match .NET: Math.Abs(seed), with int.MinValue special-cased to int.MaxValue
    // (the reference impl actually throws on int.MinValue; we soft-handle it).
    int32_t subtraction = (seed == INT32_MIN) ? INT32_MAX
                        : (seed < 0 ? -seed : seed);
    int32_t mj = wrap_sub(MSEED, subtraction);
    int32_t mk = 1;

    r->seed_array[0] = 0;
    r->seed_array[55] = mj;
    for (int i = 1; i < 55; i++) {
        int ii = (21 * i) % 55;
        r->seed_array[ii] = mk;
        mk = wrap_sub(mj, mk);
        if (mk < 0) mk += MBIG;
        mj = r->seed_array[ii];
    }
    for (int k = 1; k < 5; k++) {
        for (int i = 1; i < 56; i++) {
            r->seed_array[i] = wrap_sub(r->seed_array[i],
                                       r->seed_array[1 + (i + 30) % 55]);
            if (r->seed_array[i] < 0) r->seed_array[i] += MBIG;
        }
    }
    r->inext  = 0;
    r->inextp = 21;
}

static int32_t internal_sample(tr_random_t *r) {
    int32_t loc_inext  = r->inext  + 1; if (loc_inext  >= 56) loc_inext  = 1;
    int32_t loc_inextp = r->inextp + 1; if (loc_inextp >= 56) loc_inextp = 1;

    int32_t ret = wrap_sub(r->seed_array[loc_inext], r->seed_array[loc_inextp]);
    if (ret == MBIG) ret--;
    if (ret <  0)    ret += MBIG;

    r->seed_array[loc_inext] = ret;
    r->inext  = loc_inext;
    r->inextp = loc_inextp;
    return ret;
}

int32_t tr_random_next(tr_random_t *r) {
    return internal_sample(r);
}

double tr_random_next_double(tr_random_t *r) {
    return internal_sample(r) * (1.0 / MBIG);
}

int32_t tr_random_next_max(tr_random_t *r, int32_t max_exclusive) {
    return (int32_t)(tr_random_next_double(r) * max_exclusive);
}

/* UnifiedRandom.GetSampleForLargeRange: two InternalSample draws. */
static double get_sample_for_large_range(tr_random_t *r) {
    int32_t num = internal_sample(r);
    if (internal_sample(r) % 2 == 0)
        num = -num;
    return ((double)num + 2147483646.0) / 4294967293.0;
}

/* min_inclusive <= max_exclusive. min == max still consumes one sample. */
int32_t tr_random_next_range(tr_random_t *r, int32_t min_inclusive, int32_t max_exclusive) {
    int64_t range = (int64_t)max_exclusive - (int64_t)min_inclusive;
    if (range <= (int64_t)INT32_MAX)
        return (int32_t)((int64_t)(tr_random_next_double(r) * (double)range)) + min_inclusive;
    return (int32_t)((int64_t)(get_sample_for_large_range(r) * (double)range) +
                     (int64_t)min_inclusive);
}
