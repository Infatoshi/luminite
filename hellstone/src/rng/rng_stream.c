#include "terraria/rng_stream.h"

#include <string.h>

#define TR_RNG_FNV_OFFSET UINT64_C(14695981039346656037)
#define TR_RNG_FNV_PRIME  UINT64_C(1099511628211)

static void fnv_u8(uint64_t *h, uint8_t v)
{
    *h ^= (uint64_t)v;
    *h *= TR_RNG_FNV_PRIME;
}

static void fnv_u32(uint64_t *h, uint32_t v)
{
    fnv_u8(h, (uint8_t)(v & 0xffu));
    fnv_u8(h, (uint8_t)((v >> 8) & 0xffu));
    fnv_u8(h, (uint8_t)((v >> 16) & 0xffu));
    fnv_u8(h, (uint8_t)((v >> 24) & 0xffu));
}

static void fnv_u64(uint64_t *h, uint64_t v)
{
    fnv_u32(h, (uint32_t)(v & 0xffffffffu));
    fnv_u32(h, (uint32_t)(v >> 32));
}

static uint64_t f64_bits(double x)
{
    uint64_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static void record_call(tr_rng_stream_t *s, uint32_t site, uint8_t op,
                        int32_t arg0, int32_t arg1, int32_t result_i32,
                        uint64_t result_bits)
{
    if (!s->verify)
        return;

    fnv_u32(&s->digest, site);
    fnv_u8(&s->digest, op);
    fnv_u8(&s->digest, s->stream_id);
    fnv_u32(&s->digest, (uint32_t)arg0);
    fnv_u32(&s->digest, (uint32_t)arg1);
    fnv_u32(&s->digest, (uint32_t)result_i32);
    fnv_u64(&s->digest, result_bits);

    fnv_u8(&s->oracle_digest, op);
    fnv_u8(&s->oracle_digest, s->stream_id);
    fnv_u32(&s->oracle_digest, (uint32_t)arg0);
    fnv_u32(&s->oracle_digest, (uint32_t)arg1);
    fnv_u32(&s->oracle_digest, (uint32_t)result_i32);
    fnv_u64(&s->oracle_digest, result_bits);

    if (s->block_calls != 0) {
        fnv_u8(&s->block_digest, op);
        fnv_u8(&s->block_digest, s->stream_id);
        fnv_u32(&s->block_digest, (uint32_t)arg0);
        fnv_u32(&s->block_digest, (uint32_t)arg1);
        fnv_u32(&s->block_digest, (uint32_t)result_i32);
        fnv_u64(&s->block_digest, result_bits);
        s->current_block_calls++;
        if (s->current_block_calls == s->block_calls) {
            if (s->blocks != NULL && s->block_count < s->block_cap) {
                s->blocks[s->block_count].digest = s->block_digest;
                s->blocks[s->block_count].calls = s->current_block_calls;
                s->block_count++;
            } else if (s->blocks != NULL) {
                s->block_overflow = 1;
            }
            s->block_digest = TR_RNG_FNV_OFFSET;
            s->current_block_calls = 0;
        }
    }

    if (s->calls != NULL && s->call_count < s->call_cap) {
        tr_rng_call_t *c = &s->calls[s->call_count];
        c->site = site;
        c->op = op;
        c->stream_id = s->stream_id;
        c->pad[0] = 0;
        c->pad[1] = 0;
        c->arg0 = arg0;
        c->arg1 = arg1;
        c->result_i32 = result_i32;
        c->result_bits = result_bits;
    } else if (s->calls != NULL) {
        s->overflow = 1;
    }
    s->call_count++;
}

void tr_rng_stream_init(tr_rng_stream_t *s, uint8_t stream_id)
{
    memset(s, 0, sizeof(*s));
    s->stream_id = stream_id;
    s->digest = TR_RNG_FNV_OFFSET;
    s->oracle_digest = TR_RNG_FNV_OFFSET;
    s->block_digest = TR_RNG_FNV_OFFSET;
}

void tr_rng_stream_seed(tr_rng_stream_t *s, int32_t seed)
{
    uint8_t stream_id = s->stream_id;
    uint8_t verify = s->verify;
    tr_rng_call_t *calls = s->calls;
    size_t cap = s->call_cap;
    tr_rng_block_t *blocks = s->blocks;
    size_t block_cap = s->block_cap;
    uint64_t block_calls = s->block_calls;

    tr_urand_init(&s->u, seed);
    s->stream_id = stream_id;
    s->verify = verify;
    s->draw_count = 0;
    s->call_count = 0;
    s->digest = TR_RNG_FNV_OFFSET;
    s->oracle_digest = TR_RNG_FNV_OFFSET;
    s->calls = calls;
    s->call_cap = cap;
    s->overflow = 0;
    s->blocks = blocks;
    s->block_cap = block_cap;
    s->block_count = 0;
    s->block_digest = TR_RNG_FNV_OFFSET;
    s->block_calls = block_calls;
    s->current_block_calls = 0;
    s->block_overflow = 0;
}

int tr_rng_stream_set_verify(tr_rng_stream_t *s, tr_rng_call_t *buf, size_t cap)
{
    if (s == NULL)
        return -1;
    s->verify = 1;
    s->calls = buf;
    s->call_cap = cap;
    s->call_count = 0;
    s->digest = TR_RNG_FNV_OFFSET;
    s->oracle_digest = TR_RNG_FNV_OFFSET;
    s->overflow = 0;
    return 0;
}

int tr_rng_stream_set_blocks(tr_rng_stream_t *s, tr_rng_block_t *buf, size_t cap,
                             uint64_t block_calls)
{
    if (s == NULL || block_calls == 0)
        return -1;
    s->blocks = buf;
    s->block_cap = cap;
    s->block_count = 0;
    s->block_digest = TR_RNG_FNV_OFFSET;
    s->block_calls = block_calls;
    s->current_block_calls = 0;
    s->block_overflow = 0;
    return 0;
}

int32_t tr_rng_next(tr_rng_stream_t *s, uint32_t site)
{
    int32_t r = tr_urand_next(&s->u);
    s->draw_count++;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT, 0, 0, r, (uint64_t)(uint32_t)r);
    return r;
}

int32_t tr_rng_next_max(tr_rng_stream_t *s, int32_t max_exclusive, uint32_t site)
{
    int32_t r = tr_urand_next_max(&s->u, max_exclusive);
    s->draw_count++;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_MAX, max_exclusive, 0, r,
                (uint64_t)(uint32_t)r);
    return r;
}

int32_t tr_rng_next_range(tr_rng_stream_t *s, int32_t min_inclusive,
                          int32_t max_exclusive, uint32_t site)
{
    int32_t r = tr_urand_next_range(&s->u, min_inclusive, max_exclusive);
    s->draw_count += ((int64_t)max_exclusive - (int64_t)min_inclusive > INT32_MAX) ? 2u : 1u;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_RANGE, min_inclusive,
                max_exclusive, r, (uint64_t)(uint32_t)r);
    return r;
}

double tr_rng_next_double(tr_rng_stream_t *s, uint32_t site)
{
    double r = tr_urand_next_double(&s->u);
    s->draw_count++;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_DOUBLE, 0, 0, 0, f64_bits(r));
    return r;
}

void tr_rng_next_bytes(tr_rng_stream_t *s, uint8_t *buf, size_t len, uint32_t site)
{
    tr_urand_next_bytes(&s->u, buf, len);
    s->draw_count += (uint64_t)len;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_BYTES, (int32_t)len, 0, 0, 0);
}

int32_t tr_rng_peek(tr_rng_stream_t *s, uint32_t site)
{
    int32_t r = tr_urand_peek(&s->u);
    record_call(s, site, (uint8_t)TR_RNG_OP_PEEK, 0, 0, r, (uint64_t)(uint32_t)r);
    return r;
}

uint64_t tr_rng_state_digest(const tr_rng_stream_t *s)
{
    uint64_t h = TR_RNG_FNV_OFFSET;
    fnv_u32(&h, (uint32_t)s->u.r.inext);
    fnv_u32(&h, (uint32_t)s->u.r.inextp);
    for (int i = 0; i < 56; i++)
        fnv_u32(&h, (uint32_t)s->u.r.seed_array[i]);
    fnv_u64(&h, s->draw_count);
    return h;
}

int tr_rng_state_equal(const tr_rng_stream_t *a, const tr_rng_stream_t *b)
{
    if (a == NULL || b == NULL)
        return 0;
    if (a->u.r.inext != b->u.r.inext || a->u.r.inextp != b->u.r.inextp)
        return 0;
    if (a->draw_count != b->draw_count)
        return 0;
    return memcmp(a->u.r.seed_array, b->u.r.seed_array,
                  sizeof(a->u.r.seed_array)) == 0;
}
