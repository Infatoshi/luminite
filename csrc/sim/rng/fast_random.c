#include "terraria/fast_random.h"

#define FR_MUL  UINT64_C(25214903917)
#define FR_ADD  UINT64_C(11)
#define FR_MASK UINT64_C(0xFFFFFFFFFFFF)

static uint64_t fr_lcg(uint64_t seed)
{
    return (seed * FR_MUL + FR_ADD) & FR_MASK;
}

void tr_fast_random_init_i32(tr_fast_random_t *rng, int32_t seed)
{
    /* C# (ulong)(int seed) sign-extends through int64. */
    rng->seed = (uint64_t)(int64_t)seed;
}

void tr_fast_random_init_u64(tr_fast_random_t *rng, uint64_t seed)
{
    rng->seed = seed;
}

void tr_fast_random_next_seed(tr_fast_random_t *rng)
{
    rng->seed = fr_lcg(rng->seed);
}

int32_t tr_fast_random_next_bits(tr_fast_random_t *rng, int32_t bits)
{
    uint32_t shift;

    rng->seed = fr_lcg(rng->seed);
    /* C#: (int)(Seed >> 48 - bits). '-' binds tighter than '>>'. */
    shift = (uint32_t)(48 - bits);
    return (int32_t)(uint32_t)(rng->seed >> shift);
}

tr_fast_random_t tr_fast_random_with_modifier_u64(const tr_fast_random_t *rng,
                                                 uint64_t modifier)
{
    tr_fast_random_t out;

    out.seed = fr_lcg(modifier) ^ rng->seed;
    return out;
}

tr_fast_random_t tr_fast_random_with_modifier_xy(const tr_fast_random_t *rng,
                                                int32_t x, int32_t y)
{
    int64_t inner;
    uint64_t modifier;

    /* C#: (ulong)(x + 2654435769u + ((long)y << 6)) + ((ulong)y >> 2).
     * Shift the two's-complement bits in unsigned to avoid C signed-shift UB. */
    inner = (int64_t)x + INT64_C(2654435769) +
            (int64_t)((uint64_t)(int64_t)y << 6);
    modifier = (uint64_t)inner + ((uint64_t)(int64_t)y >> 2);
    return tr_fast_random_with_modifier_u64(rng, modifier);
}

int32_t tr_fast_random_next(tr_fast_random_t *rng, int32_t max_exclusive)
{
    int32_t bits;
    int32_t num;
    int32_t num2;
    int32_t acc;
    int64_t prod;

    /* C#: (max & -max) == max, including 0 and INT32_MIN. */
    if ((max_exclusive & (int32_t)(0u - (uint32_t)max_exclusive)) == max_exclusive) {
        bits = tr_fast_random_next_bits(rng, 31);
        prod = (int64_t)max_exclusive * (int64_t)bits;
        return (int32_t)(prod >> 31);
    }

    do {
        num = tr_fast_random_next_bits(rng, 31);
        /* C# towards-zero remainder. num is in [0, INT32_MAX]. */
        num2 = (int32_t)(num - (num / max_exclusive) * max_exclusive);
        /* C# unchecked: num - num2 + (max - 1). Overflow rejects. */
        acc = (int32_t)(((uint32_t)num - (uint32_t)num2) +
                        ((uint32_t)max_exclusive - 1u));
    } while (acc < 0);

    return num2;
}

int32_t tr_fast_random_next_range(tr_fast_random_t *rng, int32_t min_inclusive,
                                  int32_t max_exclusive)
{
    int32_t span;

    /* C#: Next(max - min) + min, both wraps unchecked. */
    span = (int32_t)((uint32_t)max_exclusive - (uint32_t)min_inclusive);
    return (int32_t)((uint32_t)tr_fast_random_next(rng, span) +
                     (uint32_t)min_inclusive);
}

float tr_fast_random_next_float(tr_fast_random_t *rng)
{
    return (float)tr_fast_random_next_bits(rng, 24) * 5.9604645E-08f;
}

double tr_fast_random_next_double(tr_fast_random_t *rng)
{
    /* C#: (float)NextBits(32) * 4.656613E-10f, then widen to double. */
    return (double)((float)tr_fast_random_next_bits(rng, 32) * 4.656613E-10f);
}
