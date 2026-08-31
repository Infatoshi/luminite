// Bit-exact port of Terraria.Utilities.FastRandom.
//
// 48-bit LCG (mul 25214903917, add 11, mask 2^48-1). Independent of
// UnifiedRandom gen and Main streams. DesertHive seeds it from
// Main.ActiveWorldFileData.Seed via tr_fast_random_init_i32.

#ifndef TERRARIA_FAST_RANDOM_H
#define TERRARIA_FAST_RANDOM_H

#include <stdint.h>

typedef struct {
    uint64_t seed;
} tr_fast_random_t;

void tr_fast_random_init_i32(tr_fast_random_t *rng, int32_t seed);
void tr_fast_random_init_u64(tr_fast_random_t *rng, uint64_t seed);

void tr_fast_random_next_seed(tr_fast_random_t *rng);
int32_t tr_fast_random_next_bits(tr_fast_random_t *rng, int32_t bits);

tr_fast_random_t tr_fast_random_with_modifier_u64(const tr_fast_random_t *rng,
                                                 uint64_t modifier);
tr_fast_random_t tr_fast_random_with_modifier_xy(const tr_fast_random_t *rng,
                                                int32_t x, int32_t y);

int32_t tr_fast_random_next(tr_fast_random_t *rng, int32_t max_exclusive);
int32_t tr_fast_random_next_range(tr_fast_random_t *rng, int32_t min_inclusive,
                                  int32_t max_exclusive);
float tr_fast_random_next_float(tr_fast_random_t *rng);
double tr_fast_random_next_double(tr_fast_random_t *rng);

#endif
