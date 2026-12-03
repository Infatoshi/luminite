#include "terraria/rng_stream.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TR_RNG_FNV_OFFSET UINT64_C(14695981039346656037)
#define TR_RNG_FNV_PRIME  UINT64_C(1099511628211)

/* The order of recorded calls across a sim's streams (reset by
 * tr_rng_seq_reset): per thread, so threads stepping different sims each
 * count their own. */
static _Thread_local uint32_t g_call_seq;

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

/* Process-wide by design: RNG call-trace debug config from the
 * environment, written once under g_detail_once (detail_init_once) and
 * read only after detail_enabled() has passed through pthread_once in the
 * reading thread. The scope stack is per thread. */
static pthread_once_t g_detail_once = PTHREAD_ONCE_INIT;
static int g_detail_on;
static uint64_t g_detail_lo;
static uint64_t g_detail_hi;
static FILE *g_detail_fp;
static _Thread_local int t_detail_known;
static _Thread_local const char *g_scope_stack[32];
static _Thread_local int g_scope_n;

static void detail_init_once(void)
{
    const char *env;
    const char *comma;
    const char *comma2;
    char *end;
    unsigned long long lo;
    unsigned long long hi;

    env = getenv("TR_WG_RNG_DETAIL");
    if (env == NULL || env[0] == 0)
        return;
    comma = strchr(env, ',');
    if (comma == NULL)
        return;
    comma2 = strchr(comma + 1, ',');
    if (comma2 == NULL || comma2[1] == 0)
        return;
    lo = strtoull(env, &end, 10);
    if (end != comma)
        return;
    hi = strtoull(comma + 1, &end, 10);
    if (end != comma2)
        return;
    g_detail_fp = fopen(comma2 + 1, "w");
    if (g_detail_fp == NULL)
        return;
    g_detail_lo = (uint64_t)lo;
    g_detail_hi = (uint64_t)hi;
    g_detail_on = 1;
}

/* Whether the detail log is on; the first call in each thread synchronizes
 * with the one-time init, later calls cost one thread-local load. */
static inline int detail_enabled(void)
{
    if (!t_detail_known) {
        pthread_once(&g_detail_once, detail_init_once);
        t_detail_known = 1;
    }
    return g_detail_on;
}

static const char *op_method(uint8_t op)
{
    switch (op) {
    case TR_RNG_OP_NEXT:
        return "Next()";
    case TR_RNG_OP_NEXT_MAX:
        return "Next(max)";
    case TR_RNG_OP_NEXT_RANGE:
        return "Next(min,max)";
    case TR_RNG_OP_NEXT_DOUBLE:
        return "NextDouble";
    case TR_RNG_OP_NEXT_BYTES:
        return "NextBytes";
    default:
        return "op";
    }
}

static void write_detail(const tr_rng_stream_t *s, uint8_t op, int32_t arg0,
                         int32_t arg1, int32_t result_i32, uint64_t result_bits,
                         uint64_t draws)
{
    uint64_t draw_hi;
    uint64_t draw_lo;
    const char *scope;

    if (!detail_enabled() || s->stream_id != (uint8_t)TR_RNG_STREAM_GEN || draws == 0)
        return;
    draw_hi = s->draw_count;
    draw_lo = draw_hi >= draws ? draw_hi - draws + 1u : 0u;
    if (draw_hi < g_detail_lo || draw_lo > g_detail_hi)
        return;
    scope = g_scope_n > 0 ? g_scope_stack[g_scope_n - 1] : "";
    fprintf(g_detail_fp,
            "{\"draw\":%llu,\"draw_lo\":%llu,\"draws\":%llu,\"method\":\"%s\","
            "\"arg0\":%d,\"arg1\":%d,\"result\":%d,\"result_bits\":\"%016llx\","
            "\"scope\":\"%s\"}\n",
            (unsigned long long)draw_hi, (unsigned long long)draw_lo,
            (unsigned long long)draws, op_method(op), (int)arg0, (int)arg1,
            (int)result_i32, (unsigned long long)result_bits, scope);
    fflush(g_detail_fp);
}

void tr_wg_rng_scope_push(const char *name)
{
    if (!detail_enabled())
        return;
    if (g_scope_n < 32)
        g_scope_stack[g_scope_n++] = name != NULL ? name : "";
}

void tr_wg_rng_scope_pop(void)
{
    if (!detail_enabled())
        return;
    if (g_scope_n > 0)
        g_scope_n--;
}

static __attribute__((noinline)) void record_call_slow(
    tr_rng_stream_t *s, uint32_t site, uint8_t op, int32_t arg0, int32_t arg1,
    int32_t result_i32, uint64_t result_bits, uint64_t draws);

/* Unverified streams with no detail log record nothing; keep that check
 * inline in every draw. */
static inline void record_call(tr_rng_stream_t *s, uint32_t site, uint8_t op,
                               int32_t arg0, int32_t arg1, int32_t result_i32,
                               uint64_t result_bits, uint64_t draws)
{
    if (!s->verify && t_detail_known && !g_detail_on)
        return;
    record_call_slow(s, site, op, arg0, arg1, result_i32, result_bits, draws);
}

static void record_call_slow(tr_rng_stream_t *s, uint32_t site, uint8_t op,
                             int32_t arg0, int32_t arg1, int32_t result_i32,
                             uint64_t result_bits, uint64_t draws)
{
    write_detail(s, op, arg0, arg1, result_i32, result_bits, draws);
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
        c->seq = g_call_seq++;
        c->arg0 = arg0;
        c->arg1 = arg1;
        c->result_i32 = result_i32;
        c->result_bits = result_bits;
    } else if (s->calls != NULL) {
        s->overflow = 1;
        g_call_seq++;
    } else {
        g_call_seq++;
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

void tr_rng_seq_reset(void)
{
    g_call_seq = 0;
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
    int32_t r = tr_random_sample_fast(&s->u.r);
    s->draw_count++;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT, 0, 0, r, (uint64_t)(uint32_t)r,
                1u);
    return r;
}

int32_t tr_rng_next_max(tr_rng_stream_t *s, int32_t max_exclusive, uint32_t site)
{
    int32_t r = tr_random_next_max_fast(&s->u.r, max_exclusive);
    s->draw_count++;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_MAX, max_exclusive, 0, r,
                (uint64_t)(uint32_t)r, 1u);
    return r;
}

int32_t tr_rng_next_range(tr_rng_stream_t *s, int32_t min_inclusive,
                          int32_t max_exclusive, uint32_t site)
{
    uint64_t draws = ((int64_t)max_exclusive - (int64_t)min_inclusive > INT32_MAX)
                         ? 2u
                         : 1u;
    int32_t r = tr_random_next_range_fast(&s->u.r, min_inclusive, max_exclusive);
    s->draw_count += draws;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_RANGE, min_inclusive,
                max_exclusive, r, (uint64_t)(uint32_t)r, draws);
    return r;
}

double tr_rng_next_double(tr_rng_stream_t *s, uint32_t site)
{
    double r = tr_random_next_double_fast(&s->u.r);
    s->draw_count++;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_DOUBLE, 0, 0, 0, f64_bits(r),
                1u);
    return r;
}

void tr_rng_next_bytes(tr_rng_stream_t *s, uint8_t *buf, size_t len, uint32_t site)
{
    tr_urand_next_bytes(&s->u, buf, len);
    s->draw_count += (uint64_t)len;
    record_call(s, site, (uint8_t)TR_RNG_OP_NEXT_BYTES, (int32_t)len, 0, 0, 0,
                (uint64_t)len);
}

int32_t tr_rng_peek(tr_rng_stream_t *s, uint32_t site)
{
    int32_t r = tr_urand_peek(&s->u);
    record_call(s, site, (uint8_t)TR_RNG_OP_PEEK, 0, 0, r, (uint64_t)(uint32_t)r,
                0u);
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
