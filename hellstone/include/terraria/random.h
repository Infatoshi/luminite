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

void    tr_random_init(tr_random_t *r, int32_t seed);
int32_t tr_random_next(tr_random_t *r);
int32_t tr_random_next_max(tr_random_t *r, int32_t max_exclusive);
int32_t tr_random_next_range(tr_random_t *r, int32_t min_inclusive, int32_t max_exclusive);
double  tr_random_next_double(tr_random_t *r);

#endif
