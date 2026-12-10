#include <string.h>
#include "terraria/unified_random.h"

void tr_urand_init(tr_unified_random_t *u, int32_t seed) {
    tr_random_init(&u->r, seed);
}

void tr_urand_set_seed(tr_unified_random_t *u, int32_t seed) {
    tr_random_init(&u->r, seed);
}

int32_t tr_urand_next(tr_unified_random_t *u) {
    return tr_random_next(&u->r);
}

int32_t tr_urand_next_max(tr_unified_random_t *u, int32_t max_exclusive) {
    return tr_random_next_max(&u->r, max_exclusive);
}

int32_t tr_urand_next_range(tr_unified_random_t *u, int32_t min_inclusive, int32_t max_exclusive) {
    return tr_random_next_range(&u->r, min_inclusive, max_exclusive);
}

double tr_urand_next_double(tr_unified_random_t *u) {
    return tr_random_next_double(&u->r);
}

void tr_urand_next_bytes(tr_unified_random_t *u, uint8_t *buf, size_t len) {
    // System.Random.NextBytes fills each byte with the low 8 bits of an
    // independent InternalSample() call.
    for (size_t i = 0; i < len; i++) {
        buf[i] = (uint8_t)(tr_random_next(&u->r) % 256);
    }
}

int32_t tr_urand_peek(tr_unified_random_t *u) {
    // Save state, sample once, restore. UnifiedRandom.Peek() shape.
    tr_random_t saved;
    memcpy(&saved, &u->r, sizeof(saved));
    int32_t v = tr_random_next(&u->r);
    memcpy(&u->r, &saved, sizeof(saved));
    return v;
}
