// Named UnifiedRandom streams with draw counts and optional transcripts.
//
// WorldGenerator constructs WorldGen._genRand, then Main.rand, from the
// effective seed before every registered pass. Keep the streams separate.

#ifndef TERRARIA_RNG_STREAM_H
#define TERRARIA_RNG_STREAM_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/unified_random.h"

enum {
    TR_RNG_STREAM_GEN = 0,
    TR_RNG_STREAM_MAIN = 1
};

enum {
    TR_RNG_OP_NEXT = 1,
    TR_RNG_OP_NEXT_MAX = 2,
    TR_RNG_OP_NEXT_RANGE = 3,
    TR_RNG_OP_NEXT_DOUBLE = 4,
    TR_RNG_OP_NEXT_BYTES = 5,
    TR_RNG_OP_PEEK = 6
};

typedef struct {
    uint32_t site;
    uint8_t  op;
    uint8_t  stream_id;
    uint8_t  pad[2];
    uint32_t seq;
    int32_t  arg0;
    int32_t  arg1;
    int32_t  result_i32;
    uint64_t result_bits;
} tr_rng_call_t;

typedef struct {
    uint64_t digest;
    uint64_t calls;
} tr_rng_block_t;

typedef struct {
    tr_unified_random_t u;
    uint8_t stream_id;
    uint8_t verify;
    uint64_t draw_count;
    uint64_t call_count;
    uint64_t digest;
    uint64_t oracle_digest;
    tr_rng_call_t *calls;
    size_t call_cap;
    int overflow;
    tr_rng_block_t *blocks;
    size_t block_cap;
    size_t block_count;
    uint64_t block_digest;
    uint64_t block_calls;
    uint64_t current_block_calls;
    int block_overflow;
} tr_rng_stream_t;

void tr_rng_stream_init(tr_rng_stream_t *s, uint8_t stream_id);
void tr_rng_seq_reset(void);
void tr_rng_stream_seed(tr_rng_stream_t *s, int32_t seed);
int  tr_rng_stream_set_verify(tr_rng_stream_t *s, tr_rng_call_t *buf, size_t cap);
int  tr_rng_stream_set_blocks(tr_rng_stream_t *s, tr_rng_block_t *buf, size_t cap,
                              uint64_t block_calls);

int32_t tr_rng_next(tr_rng_stream_t *s, uint32_t site);
int32_t tr_rng_next_max(tr_rng_stream_t *s, int32_t max_exclusive, uint32_t site);
int32_t tr_rng_next_range(tr_rng_stream_t *s, int32_t min_inclusive,
                          int32_t max_exclusive, uint32_t site);
double  tr_rng_next_double(tr_rng_stream_t *s, uint32_t site);
void    tr_rng_next_bytes(tr_rng_stream_t *s, uint8_t *buf, size_t len, uint32_t site);
int32_t tr_rng_peek(tr_rng_stream_t *s, uint32_t site);

/* Hash inext, inextp, and seed_array[0..55] as little-endian i32. */
uint64_t tr_rng_state_digest(const tr_rng_stream_t *s);

int tr_rng_state_equal(const tr_rng_stream_t *a, const tr_rng_stream_t *b);

/* Opt-in gen-stream JSONL. Set TR_WG_RNG_DETAIL=lo,hi,path at process
 * start. No cost when unset. */
void tr_wg_rng_scope_push(const char *name);
void tr_wg_rng_scope_pop(void);

static inline void tr_wg_rng_scope_cleanup_(const char **p)
{
    (void)p;
    tr_wg_rng_scope_pop();
}

#define tr_wg_rng_scope(name)                                                  \
    const char *_tr_wg_rng_scope __attribute__((cleanup(tr_wg_rng_scope_cleanup_))) = \
        (tr_wg_rng_scope_push(name), (name))

#endif
