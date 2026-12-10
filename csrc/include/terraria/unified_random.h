// Bit-exact port of Terraria's UnifiedRandom (Terraria.Utilities namespace).
//
// UnifiedRandom is a thin wrapper around legacy .NET System.Random. It adds:
//   - Peek(): returns the next sample WITHOUT advancing state (deep-copy state,
//     sample once, restore state).
//   - Convenience overloads: Next(), Next(max), Next(min, max), NextDouble(),
//     NextBytes(buf, len).
// All seeded subsystems in Terraria (worldgen, drop tables, mob AI) call
// UnifiedRandom -- bit-exact parity here is a precondition for parity in
// any of those.
//
// Validated against the C# oracle in cs/runner/ via parity/compare/unified_random_parity.py.

#ifndef TERRARIA_UNIFIED_RANDOM_H
#define TERRARIA_UNIFIED_RANDOM_H

#include <stdint.h>
#include <stddef.h>
#include "terraria/random.h"

typedef struct {
    tr_random_t r;
} tr_unified_random_t;

void    tr_urand_init(tr_unified_random_t *u, int32_t seed);
void    tr_urand_set_seed(tr_unified_random_t *u, int32_t seed);

int32_t tr_urand_peek(tr_unified_random_t *u);
int32_t tr_urand_next(tr_unified_random_t *u);
int32_t tr_urand_next_max(tr_unified_random_t *u, int32_t max_exclusive);
int32_t tr_urand_next_range(tr_unified_random_t *u, int32_t min_inclusive, int32_t max_exclusive);
double  tr_urand_next_double(tr_unified_random_t *u);
void    tr_urand_next_bytes(tr_unified_random_t *u, uint8_t *buf, size_t len);

#endif
