#define _POSIX_C_SOURCE 200809L
#include "terraria/checkpoint.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <openssl/evp.h>

#include "section_fields.inc"

enum { TR_CK_MAX_DEPTH = 64 };
enum { TR_CK_MAX_ARRAY = 8 * 1024 * 1024 };

static const char *const k_section_names[TR_CK_SECTION_COUNT] = {
    "identity",
    "tiles",
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random"
};

static const char *const k_bin_names[TR_CK_BIN_SECTION_COUNT] = {
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random"
};

static const char *const k_bin_files[TR_CK_BIN_SECTION_COUNT] = {
    "world_globals.bin",
    "generation_globals.bin",
    "structures.bin",
    "collections.bin",
    "work.bin",
    "random.bin"
};

typedef struct {
    tr_ck_arena_t *arena;
    char *err;
    size_t err_cap;
    int err_code;
    size_t *value_count;
} ck_ctx;

typedef struct {
    const uint8_t *p;
    size_t n;
    size_t o;
    ck_ctx *ctx;
} bin_t;

typedef struct {
    const uint8_t *p;
    size_t n;
    size_t o;
    ck_ctx *ctx;
    int depth;
} json_in;

static const uint32_t k_sha256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

typedef struct {
    uint32_t s[8];
    uint64_t bits;
    uint8_t buf[64];
    size_t len;
} sha256_t;

const char *tr_ck_section_name(int index)
{
    if (index < 0 || index >= TR_CK_SECTION_COUNT) return NULL;
    return k_section_names[index];
}

const char *tr_ck_strerror(int err)
{
    switch (err) {
    case TR_CK_OK: return "ok";
    case TR_CK_ERR_ARG: return "invalid argument";
    case TR_CK_ERR_IO: return "io error";
    case TR_CK_ERR_TRUNCATED: return "truncated";
    case TR_CK_ERR_SCHEMA: return "schema";
    case TR_CK_ERR_HASH: return "hash";
    case TR_CK_ERR_ORDER: return "order";
    case TR_CK_ERR_NAME: return "name";
    case TR_CK_ERR_CHUNK: return "chunk";
    case TR_CK_ERR_KIND: return "kind";
    case TR_CK_ERR_UNKNOWN: return "unknown";
    case TR_CK_ERR_ARENA: return "arena";
    case TR_CK_ERR_DIMS: return "dimensions";
    case TR_CK_ERR_JSON: return "json";
    case TR_CK_ERR_WORLD: return "world";
    default: return "error";
    }
}

int tr_ck_chunk_count(int32_t size)
{
    if (size <= 0) return 0;
    return (int)(((int64_t)size + (TR_CK_CHUNK_SIZE - 1)) / TR_CK_CHUNK_SIZE);
}

int tr_ck_chunk_extent(int32_t origin, int32_t total)
{
    int32_t remaining = total - origin;
    if (remaining < TR_CK_CHUNK_SIZE) return (int)remaining;
    return TR_CK_CHUNK_SIZE;
}

static uint32_t rotr32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_t *c, const uint8_t block[64])
{
    uint32_t w[64];
    int i;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24)
             | ((uint32_t)block[i * 4 + 1] << 16)
             | ((uint32_t)block[i * 4 + 2] << 8)
             | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = c->s[0], b = c->s[1], cc = c->s[2], d = c->s[3];
    uint32_t e = c->s[4], f = c->s[5], g = c->s[6], h = c->s[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k_sha256[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = cc;
        cc = b;
        b = a;
        a = t1 + t2;
    }
    c->s[0] += a;
    c->s[1] += b;
    c->s[2] += cc;
    c->s[3] += d;
    c->s[4] += e;
    c->s[5] += f;
    c->s[6] += g;
    c->s[7] += h;
}

static void sha256_init(sha256_t *c)
{
    c->s[0] = 0x6a09e667u;
    c->s[1] = 0xbb67ae85u;
    c->s[2] = 0x3c6ef372u;
    c->s[3] = 0xa54ff53au;
    c->s[4] = 0x510e527fu;
    c->s[5] = 0x9b05688cu;
    c->s[6] = 0x1f83d9abu;
    c->s[7] = 0x5be0cd19u;
    c->bits = 0;
    c->len = 0;
}

static void sha256_update(sha256_t *c, const uint8_t *data, size_t n)
{
    c->bits += (uint64_t)n * 8u;
    while (n > 0) {
        size_t room = 64 - c->len;
        size_t take = n < room ? n : room;
        memcpy(c->buf + c->len, data, take);
        c->len += take;
        data += take;
        n -= take;
        if (c->len == 64) {
            sha256_transform(c, c->buf);
            c->len = 0;
        }
    }
}

static void sha256_final(sha256_t *c, uint8_t out[32])
{
    uint8_t pad[64];
    uint64_t bits = c->bits;
    size_t i;
    pad[0] = 0x80;
    memset(pad + 1, 0, 63);
    if (c->len < 56) {
        sha256_update(c, pad, 56 - c->len);
    } else {
        sha256_update(c, pad, 64 - c->len + 56);
    }
    uint8_t lenb[8];
    for (i = 0; i < 8; i++)
        lenb[7 - i] = (uint8_t)((bits >> (i * 8)) & 0xffu);
    sha256_update(c, lenb, 8);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)((c->s[i] >> 24) & 0xffu);
        out[i * 4 + 1] = (uint8_t)((c->s[i] >> 16) & 0xffu);
        out[i * 4 + 2] = (uint8_t)((c->s[i] >> 8) & 0xffu);
        out[i * 4 + 3] = (uint8_t)(c->s[i] & 0xffu);
    }
}

void tr_ck_sha256(const uint8_t *data, size_t len, uint8_t out[TR_CK_DIGEST_LEN])
{
    unsigned int n = (unsigned int)TR_CK_DIGEST_LEN;
    const uint8_t *p = data;
    size_t ln = len;
    if (!p || !ln) {
        p = (const uint8_t *)"";
        ln = 0;
    }
    if (EVP_Digest(p, ln, out, &n, EVP_sha256(), NULL) != 1 || n != (unsigned int)TR_CK_DIGEST_LEN) {
        sha256_t c;
        sha256_init(&c);
        if (data && len) sha256_update(&c, data, len);
        sha256_final(&c, out);
    }
}

void tr_ck_hex32(const uint8_t in[TR_CK_DIGEST_LEN], char out[65])
{
    static const char *hex = "0123456789abcdef";
    int i;
    for (i = 0; i < TR_CK_DIGEST_LEN; i++) {
        out[i * 2] = hex[(in[i] >> 4) & 0xfu];
        out[i * 2 + 1] = hex[in[i] & 0xfu];
    }
    out[64] = 0;
}

int tr_ck_parse_hex32(const char *s, size_t n, uint8_t out[TR_CK_DIGEST_LEN])
{
    size_t i;
    if (!s || n != 64) return -1;
    for (i = 0; i < 64; i++) {
        char c = s[i];
        uint8_t v;
        if (c >= '0' && c <= '9') v = (uint8_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v = (uint8_t)(c - 'a' + 10);
        else return -1;
        if ((i & 1u) == 0)
            out[i / 2] = (uint8_t)(v << 4);
        else
            out[i / 2] = (uint8_t)(out[i / 2] | v);
    }
    return 0;
}

int tr_ck_arena_init(tr_ck_arena_t *arena, void *memory, size_t bytes)
{
    if (!arena || !memory || bytes == 0) return TR_CK_ERR_ARG;
    arena->base = (uint8_t *)memory;
    arena->cap = bytes;
    arena->used = 0;
    arena->high = 0;
    return TR_CK_OK;
}

void tr_ck_arena_reset(tr_ck_arena_t *arena)
{
    if (!arena) return;
    arena->used = 0;
}

void tr_checkpoint_init(tr_checkpoint_t *ck)
{
    if (!ck) return;
    memset(ck, 0, sizeof(*ck));
}

void tr_checkpoint_release(tr_checkpoint_t *ck)
{
    if (!ck) return;
    if (ck->world_owned) {
        tr_world_free(&ck->world);
        ck->world_owned = 0;
    }
}

static int fail(ck_ctx *ctx, int code, const char *fmt, ...)
{
    if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    ctx->err_code = code;
    if (ctx->err && ctx->err_cap > 0) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(ctx->err, ctx->err_cap, fmt, ap);
        va_end(ap);
    }
    return code;
}

static void *arena_alloc(ck_ctx *ctx, size_t n, size_t align)
{
    size_t used;
    size_t mask;
    if (ctx->err_code != TR_CK_OK) return NULL;
    if (n == 0) return ctx->arena->base;
    if (align < 1) align = 1;
    mask = align - 1;
    if (ctx->arena->used > SIZE_MAX - mask) {
        fail(ctx, TR_CK_ERR_ARENA,
             "load arena alignment overflow (used %zu align %zu cap %zu)",
             ctx->arena->used, align, ctx->arena->cap);
        return NULL;
    }
    used = (ctx->arena->used + mask) & ~mask;
    if (used > ctx->arena->cap || n > ctx->arena->cap - used) {
        fail(ctx, TR_CK_ERR_ARENA, "load arena exhausted (used %zu need %zu cap %zu)",
             ctx->arena->used, n, ctx->arena->cap);
        return NULL;
    }
    ctx->arena->used = used + n;
    if (ctx->arena->used > ctx->arena->high)
        ctx->arena->high = ctx->arena->used;
    return ctx->arena->base + used;
}

#ifdef TR_CK_TESTING
int tr_ck_test_arena_alloc(tr_ck_arena_t *arena, size_t n, size_t align)
{
    ck_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    return arena_alloc(&ctx, n, align) ? TR_CK_OK : ctx.err_code;
}
#endif

static char *arena_str(ck_ctx *ctx, const uint8_t *p, int32_t n)
{
    char *s;
    if (n < 0) return NULL;
    s = (char *)arena_alloc(ctx, (size_t)n + 1u, 1);
    if (!s) return NULL;
    if (n > 0) memcpy(s, p, (size_t)n);
    s[n] = 0;
    return s;
}

/* A packed reference copy (scripts/ref-pack.sh) keeps each section as
 * PATH.zst; the plain file wins when both exist. Decompressed through the
 * zstd CLI, as the state log writer already pipes through it. */
static int read_file_zst(ck_ctx *ctx, const char *path, const uint8_t **out, size_t *len)
{
    char zpath[4096], cmd[4200];
    FILE *p;
    size_t cap = 1u << 20, n = 0, got;
    uint8_t *tmp, *buf;
    if (snprintf(zpath, sizeof(zpath), "%s.zst", path) >= (int)sizeof(zpath))
        return fail(ctx, TR_CK_ERR_IO, "path too long %s", path);
    p = fopen(zpath, "rb");
    if (!p) return fail(ctx, TR_CK_ERR_IO, "cannot open %s", path);
    fclose(p);
    if (strchr(zpath, '\'') != NULL)
        return fail(ctx, TR_CK_ERR_IO, "quote in path %s", zpath);
    snprintf(cmd, sizeof(cmd), "zstd -dcq --long=31 '%s'", zpath);
    p = popen(cmd, "r");
    if (!p) return fail(ctx, TR_CK_ERR_IO, "cannot run zstd for %s", zpath);
    tmp = (uint8_t *)malloc(cap);
    if (!tmp) {
        pclose(p);
        return fail(ctx, TR_CK_ERR_IO, "out of memory reading %s", zpath);
    }
    while ((got = fread(tmp + n, 1, cap - n, p)) > 0) {
        n += got;
        if (n == cap) {
            uint8_t *g = (uint8_t *)realloc(tmp, cap * 2u);
            if (!g) {
                free(tmp);
                pclose(p);
                return fail(ctx, TR_CK_ERR_IO, "out of memory reading %s", zpath);
            }
            tmp = g;
            cap *= 2u;
        }
    }
    if (pclose(p) != 0) {
        free(tmp);
        return fail(ctx, TR_CK_ERR_IO, "zstd failed on %s", zpath);
    }
    buf = (uint8_t *)arena_alloc(ctx, n + 1u, 1);
    if (!buf) {
        free(tmp);
        return ctx->err_code;
    }
    memcpy(buf, tmp, n);
    free(tmp);
    buf[n] = 0;
    *out = buf;
    *len = n;
    return TR_CK_OK;
}

static int read_file(ck_ctx *ctx, const char *path, const uint8_t **out, size_t *len)
{
    FILE *f;
    long sz;
    size_t n;
    uint8_t *buf;
    f = fopen(path, "rb");
    if (!f) return read_file_zst(ctx, path, out, len);
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "seek failed %s", path);
    }
    sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "size failed %s", path);
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "rewind failed %s", path);
    }
    n = (size_t)sz;
    buf = (uint8_t *)arena_alloc(ctx, n + 1u, 1);
    if (!buf) {
        fclose(f);
        return ctx->err_code;
    }
    if (n > 0 && fread(buf, 1, n, f) != n) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "read failed %s", path);
    }
    fclose(f);
    buf[n] = 0;
    *out = buf;
    *len = n;
    return TR_CK_OK;
}

static int parent_dir(const char *path, char *out, size_t cap)
{
    size_t n = strlen(path);
    while (n > 0 && path[n - 1] == '/') n--;
    while (n > 0 && path[n - 1] != '/') n--;
    if (n == 0 || n >= cap) return -1;
    memcpy(out, path, n);
    if (n > 1 && out[n - 1] == '/') n--;
    out[n] = 0;
    return 0;
}

static int join_path(char *dst, size_t cap, const char *a, const char *b)
{
    int n = snprintf(dst, cap, "%s/%s", a, b);
    if (n < 0 || (size_t)n >= cap) return -1;
    return 0;
}

static int is_abs(const char *p)
{
    return p && p[0] == '/';
}

static int digest_eq(const uint8_t a[32], const uint8_t b[32])
{
    return memcmp(a, b, 32) == 0;
}

/* ---- binary reader ---- */

static int need(bin_t *b, size_t n)
{
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n > b->n - b->o)
        return fail(b->ctx, TR_CK_ERR_TRUNCATED, "checkpoint truncated at offset %zu", b->o);
    return TR_CK_OK;
}

static uint8_t rd_u8(bin_t *b)
{
    if (need(b, 1) != TR_CK_OK) return 0;
    return b->p[b->o++];
}

static uint16_t rd_u16(bin_t *b)
{
    uint16_t v;
    if (need(b, 2) != TR_CK_OK) return 0;
    v = (uint16_t)((uint16_t)b->p[b->o] | ((uint16_t)b->p[b->o + 1] << 8));
    b->o += 2;
    return v;
}

static uint32_t rd_u32(bin_t *b)
{
    uint32_t v;
    if (need(b, 4) != TR_CK_OK) return 0;
    v = (uint32_t)b->p[b->o]
      | ((uint32_t)b->p[b->o + 1] << 8)
      | ((uint32_t)b->p[b->o + 2] << 16)
      | ((uint32_t)b->p[b->o + 3] << 24);
    b->o += 4;
    return v;
}

static int32_t rd_i32(bin_t *b)
{
    return (int32_t)rd_u32(b);
}

static uint64_t rd_u64(bin_t *b)
{
    uint32_t lo, hi;
    if (need(b, 8) != TR_CK_OK) return 0;
    lo = rd_u32(b);
    hi = rd_u32(b);
    return (uint64_t)lo | ((uint64_t)hi << 32);
}

static int64_t rd_i64(bin_t *b)
{
    return (int64_t)rd_u64(b);
}

static const uint8_t *rd_raw(bin_t *b, size_t n)
{
    const uint8_t *p;
    if (need(b, n) != TR_CK_OK) return NULL;
    p = b->p + b->o;
    b->o += n;
    return p;
}

static int rd_str(bin_t *b, const char **out, int32_t *out_len)
{
    int32_t n = rd_i32(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n < -1) return fail(b->ctx, TR_CK_ERR_SCHEMA, "invalid string length %d", (int)n);
    if (n < 0) {
        *out = NULL;
        *out_len = -1;
        return TR_CK_OK;
    }
    {
        const uint8_t *p = rd_raw(b, (size_t)n);
        if (!p && n > 0) return b->ctx->err_code;
        *out = arena_str(b->ctx, p, n);
        *out_len = n;
        if (n > 0 && !*out) return b->ctx->err_code;
        return TR_CK_OK;
    }
}

static int rd_payload(bin_t *b, const uint8_t **out, size_t *out_len)
{
    int32_t n = rd_i32(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative field payload");
    *out = rd_raw(b, (size_t)n);
    *out_len = (size_t)n;
    if (n > 0 && !*out) return b->ctx->err_code;
    return TR_CK_OK;
}

static float bits_f32(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static double bits_f64(uint64_t u)
{
    double d;
    memcpy(&d, &u, 8);
    return d;
}

static int decode_value(bin_t *b, tr_ck_value_t *v, int depth,
                        int expected_kind, const char *expected_clr);

static void count_value(ck_ctx *ctx)
{
    if (ctx->value_count) (*ctx->value_count)++;
}

static size_t clr_name_len(const char *s)
{
    size_t n = 0;
    int depth = 0;
    if (!s) return 0;
    while (s[n]) {
        if (s[n] == '[') depth++;
        else if (s[n] == ']') depth--;
        else if (s[n] == ',' && depth == 0) break;
        n++;
    }
    return n;
}

static int type_eq(const char *a, const char *b)
{
    size_t na;
    size_t nb;
    if (!a || !b) return 0;
    if (strcmp(a, b) == 0) return 1;
    na = clr_name_len(a);
    nb = clr_name_len(b);
    return na == nb && strncmp(a, b, na) == 0;
}

static int layout_index(const char *wire)
{
    int i;
    if (!wire) return -1;
    for (i = 0; i < k_object_layout_count; i++) {
        if (strcmp(wire, k_layout_wire[i]) == 0) return i;
    }
    return -1;
}

static int layout_index_clr(const char *clr)
{
    int i;
    if (!clr) return -1;
    for (i = 0; i < k_object_layout_count; i++) {
        if (type_eq(clr, k_layout_wire[i])) return i;
    }
    return -1;
}

static int assignable_to(const char *encoded_wire, const char *expected_clr)
{
    const char *cur;
    int hops;
    if (!expected_clr || !expected_clr[0]) return 1;
    if (type_eq(encoded_wire, expected_clr)) return 1;
    cur = encoded_wire;
    for (hops = 0; hops < 32; hops++) {
        int idx = layout_index(cur);
        if (idx < 0) return 0;
        if (!k_layout_base[idx] || !k_layout_base[idx][0]) return 0;
        if (type_eq(k_layout_base[idx], expected_clr)) return 1;
        if (strcmp(k_layout_base[idx], "System.Object") == 0) return 0;
        cur = k_layout_base[idx];
    }
    return 0;
}

static uint8_t kind_from_clr(const char *clr)
{
    int idx;
    size_t n;
    if (!clr || !clr[0]) return 255;
    idx = layout_index_clr(clr);
    if (idx >= 0) return TR_CK_KIND_OBJECT;
    if (strncmp(clr, "System.Collections.Generic.List`1", 33) == 0) return TR_CK_KIND_LIST;
    if (strncmp(clr, "System.Collections.Generic.Queue`1", 34) == 0) return TR_CK_KIND_QUEUE;
    if (strncmp(clr, "System.Collections.Generic.HashSet`1", 36) == 0) return TR_CK_KIND_HASHSET;
    if (strncmp(clr, "System.Collections.Generic.Dictionary`2", 39) == 0) return TR_CK_KIND_DICT;
    if (strncmp(clr, "System.Nullable`1", 17) == 0) return TR_CK_KIND_NULLABLE;
    if (strncmp(clr, "System.Tuple`2", 14) == 0) return TR_CK_KIND_TUPLE2;
    n = clr_name_len(clr);
    if (n >= 2 && clr[n - 1] == ']' && strchr(clr, '`') == NULL) return TR_CK_KIND_ARRAY;
#define CLR_IS(s) (n == sizeof(s) - 1u && strncmp(clr, s, n) == 0)
    if (CLR_IS("System.Boolean")) return TR_CK_KIND_BOOL;
    if (CLR_IS("System.SByte")) return TR_CK_KIND_I8;
    if (CLR_IS("System.Byte")) return TR_CK_KIND_U8;
    if (CLR_IS("System.Int16")) return TR_CK_KIND_I16;
    if (CLR_IS("System.UInt16") || CLR_IS("System.Char")) return TR_CK_KIND_U16;
    if (CLR_IS("System.Int32")) return TR_CK_KIND_I32;
    if (CLR_IS("System.UInt32")) return TR_CK_KIND_U32;
    if (CLR_IS("System.Int64")) return TR_CK_KIND_I64;
    if (CLR_IS("System.UInt64")) return TR_CK_KIND_U64;
    if (CLR_IS("System.Single")) return TR_CK_KIND_F32;
    if (CLR_IS("System.Double") || CLR_IS("System.Decimal")) return TR_CK_KIND_F64;
    if (CLR_IS("System.String")) return TR_CK_KIND_STRING;
    if (CLR_IS("System.Guid")) return TR_CK_KIND_GUID;
    if (CLR_IS("System.DateTime")) return TR_CK_KIND_DATETIME;
    if (CLR_IS("Microsoft.Xna.Framework.Point")) return TR_CK_KIND_POINT;
    if (CLR_IS("Terraria.DataStructures.Point16")) return TR_CK_KIND_POINT16;
    if (CLR_IS("Microsoft.Xna.Framework.Rectangle")) return TR_CK_KIND_RECT;
    if (CLR_IS("Microsoft.Xna.Framework.Vector2")) return TR_CK_KIND_VEC2;
    if (CLR_IS("ReLogic.Utilities.Vector2D")) return TR_CK_KIND_VEC2D;
    if (CLR_IS("Microsoft.Xna.Framework.Color")) return TR_CK_KIND_COLOR;
#undef CLR_IS
    return TR_CK_KIND_ENUM;
}

static int strip_array_clr(const char *clr, char *elem, size_t cap)
{
    size_t n = 0;
    size_t i;
    if (!clr) return -1;
    n = clr_name_len(clr);
    if (n < 2 || clr[n - 1] != ']') return -1;
    i = n - 1;
    while (i > 0 && clr[i] != '[') i--;
    if (clr[i] != '[' || i == 0) return -1;
    if (i >= cap) return -1;
    memcpy(elem, clr, i);
    if (clr[n] == ',') {
        size_t suffix = strlen(clr + n);
        if (i + suffix >= cap) return -1;
        memcpy(elem + i, clr + n, suffix + 1u);
    } else {
        elem[i] = 0;
    }
    return 0;
}

static int generic_arg(const char *clr, int which, char *out, size_t cap)
{
    const char *p;
    int depth, idx;
    size_t n;
    if (!clr) return -1;
    p = strstr(clr, "[[");
    if (!p) return -1;
    p += 2;
    depth = 0;
    idx = 0;
    while (*p) {
        const char *start = p;
        while (*p) {
            if (*p == '[') depth++;
            else if (*p == ']') {
                if (depth == 0) break;
                depth--;
            }
            p++;
        }
        if (*p != ']') return -1;
        if (idx == which) {
            n = (size_t)(p - start);
            if (n >= cap || n == 0) return -1;
            memcpy(out, start, n);
            out[n] = 0;
            return 0;
        }
        if (p[1] == ']') break;
        if (p[1] == ',' && p[2] == '[') {
            p += 3;
            idx++;
            continue;
        }
        break;
    }
    return -1;
}

static int null_ok(int expected_kind, const char *expected_clr)
{
    if (expected_clr
        && strncmp(expected_clr, "System.Nullable`1", 17) == 0)
        return 1;
    switch (expected_kind) {
    case TR_CK_KIND_STRING:
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
    case TR_CK_KIND_DICT:
    case TR_CK_KIND_OBJECT:
    case TR_CK_KIND_NULLABLE:
    case TR_CK_KIND_TUPLE2:
        return 1;
    default:
        return 0;
    }
}

static int packed_lookup(int sec_index, const char *name, uint8_t *kind, const char **clr)
{
    const char *const *names = NULL;
    const uint8_t *kinds = NULL;
    const char *const *clrs = NULL;
    int n = 0, i;
    switch (sec_index) {
    case 0:
        names = k_world_globals_fields; kinds = k_world_globals_fields_kinds;
        clrs = k_world_globals_fields_clr; n = k_world_globals_fields_count; break;
    case 1:
        names = k_generation_globals_fields; kinds = k_generation_globals_fields_kinds;
        clrs = k_generation_globals_fields_clr; n = k_generation_globals_fields_count; break;
    case 2:
        names = k_structures_fields; kinds = k_structures_fields_kinds;
        clrs = k_structures_fields_clr; n = k_structures_fields_count; break;
    case 3:
        names = k_collections_fields; kinds = k_collections_fields_kinds;
        clrs = k_collections_fields_clr; n = k_collections_fields_count; break;
    case 4:
        names = k_work_fields; kinds = k_work_fields_kinds;
        clrs = k_work_fields_clr; n = k_work_fields_count; break;
    case 5:
        names = k_random_fields; kinds = k_random_fields_kinds;
        clrs = k_random_fields_clr; n = k_random_fields_count; break;
    default:
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (strcmp(names[i], name) == 0) {
            *kind = kinds[i];
            *clr = clrs[i];
            return 0;
        }
    }
    return -1;
}

static int decode_seq(bin_t *b, tr_ck_value_t *v, uint8_t kind, int depth,
                      const char *expected_clr)
{
    int32_t i;
    int32_t count;
    char elem_clr[512];
    uint8_t elem_kind = 255;
    const char *elem = NULL;
    if (rd_str(b, &v->u.seq.type_name, &v->u.seq.type_len) != TR_CK_OK)
        return b->ctx->err_code;
    if (!v->u.seq.type_name)
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "null sequence wire type");
    if (expected_clr && expected_clr[0]
        && !type_eq(v->u.seq.type_name, expected_clr))
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "sequence type mismatch");
    if (expected_clr && expected_clr[0]) {
        if (kind == TR_CK_KIND_ARRAY) {
            if (strip_array_clr(expected_clr, elem_clr, sizeof(elem_clr)) != 0)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad array clr_type");
        } else if (generic_arg(expected_clr, 0, elem_clr, sizeof(elem_clr)) != 0) {
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad sequence clr_type");
        }
        elem = elem_clr;
        elem_kind = kind_from_clr(elem);
        if (elem_kind == 255)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "unknown sequence element type");
    }
    if (kind == TR_CK_KIND_ARRAY) {
        int32_t r = rd_i32(b);
        int32_t *lens;
        size_t total = 1;
        int32_t k;
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (r < 1 || r > 8)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad array rank %d", (int)r);
        lens = (int32_t *)arena_alloc(b->ctx, (size_t)r * sizeof(int32_t), 4);
        if (!lens) return b->ctx->err_code;
        for (k = 0; k < r; k++) {
            int32_t L = rd_i32(b);
            if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
            if (L < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative array length");
            lens[k] = L;
            if (L != 0 && total > (size_t)TR_CK_MAX_ARRAY / (size_t)L)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "array size overflow");
            total *= (size_t)L;
        }
        if (total > (size_t)TR_CK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "array too large");
        v->u.seq.rank = r;
        v->u.seq.lengths = lens;
        count = (int32_t)total;
    } else {
        count = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (count < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative sequence count");
        if (count > TR_CK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "sequence too large");
        v->u.seq.rank = 1;
        v->u.seq.lengths = (int32_t *)arena_alloc(b->ctx, sizeof(int32_t), 4);
        if (!v->u.seq.lengths) return b->ctx->err_code;
        v->u.seq.lengths[0] = count;
    }
    v->n = count;
    v->u.seq.items = NULL;
    if (count > 0) {
        v->u.seq.items = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
        if (!v->u.seq.items) return b->ctx->err_code;
        memset(v->u.seq.items, 0, (size_t)count * sizeof(tr_ck_value_t));
        for (i = 0; i < count; i++) {
            if (decode_value(b, &v->u.seq.items[i], depth + 1,
                             elem ? (int)elem_kind : -1, elem) != TR_CK_OK)
                return b->ctx->err_code;
        }
    }
    return TR_CK_OK;
}

static int decode_value(bin_t *b, tr_ck_value_t *v, int depth,
                        int expected_kind, const char *expected_clr)
{
    uint8_t kind;
    if (depth > TR_CK_MAX_DEPTH)
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "value nesting too deep");
    memset(v, 0, sizeof(*v));
    kind = rd_u8(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    v->kind = kind;
    count_value(b->ctx);
    if (expected_kind >= 0 && kind == TR_CK_KIND_NULL) {
        if (!null_ok(expected_kind, expected_clr))
            return fail(b->ctx, TR_CK_ERR_KIND, "null not allowed for kind %d", expected_kind);
        return TR_CK_OK;
    }
    if (expected_kind >= 0 && kind != (uint8_t)expected_kind)
        return fail(b->ctx, TR_CK_ERR_KIND, "wrong value kind %u expected %d",
                    (unsigned)kind, expected_kind);
    switch (kind) {
    case TR_CK_KIND_NULL:
        return TR_CK_OK;
    case TR_CK_KIND_BOOL: {
        uint8_t x = rd_u8(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (x > 1) return fail(b->ctx, TR_CK_ERR_SCHEMA, "invalid bool encoding");
        v->b = x;
        return TR_CK_OK;
    }
    case TR_CK_KIND_I8:
        v->i8v = (int8_t)rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U8:
        v->u8v = rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I16:
        v->u.i16 = (int16_t)rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U16:
        v->u.u16 = rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I32:
        v->u.i32 = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U32:
        v->u.u32 = rd_u32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I64:
        v->u.i64 = rd_i64(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U64:
        v->u.u64 = rd_u64(b);
        return b->ctx->err_code;
    case TR_CK_KIND_F32:
        v->u.f32 = bits_f32(rd_u32(b));
        return b->ctx->err_code;
    case TR_CK_KIND_F64:
        v->u.f64 = bits_f64(rd_u64(b));
        return b->ctx->err_code;
    case TR_CK_KIND_STRING:
        return rd_str(b, &v->u.str.ptr, &v->u.str.len);
    case TR_CK_KIND_ENUM:
        if (rd_str(b, &v->u.enumv.type_name, &v->u.enumv.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.enumv.type_name)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "null enum wire type");
        if (expected_clr && expected_clr[0]
            && !type_eq(v->u.enumv.type_name, expected_clr))
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "enum type mismatch");
        v->u.enumv.raw = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_GUID: {
        const uint8_t *p = rd_raw(b, 16);
        if (!p) return b->ctx->err_code;
        memcpy(v->u.guid, p, 16);
        return TR_CK_OK;
    }
    case TR_CK_KIND_DATETIME:
        v->u.datetime.ticks = rd_i64(b);
        v->u.datetime.kind = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_POINT:
        v->u.point.x = rd_i32(b);
        v->u.point.y = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_POINT16:
        v->u.point16.x = (int16_t)rd_u16(b);
        v->u.point16.y = (int16_t)rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_RECT:
        v->u.rect.x = rd_i32(b);
        v->u.rect.y = rd_i32(b);
        v->u.rect.w = rd_i32(b);
        v->u.rect.h = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_VEC2:
        v->u.vec2.x = bits_f32(rd_u32(b));
        v->u.vec2.y = bits_f32(rd_u32(b));
        return b->ctx->err_code;
    case TR_CK_KIND_VEC2D:
        v->u.vec2d.x = bits_f64(rd_u64(b));
        v->u.vec2d.y = bits_f64(rd_u64(b));
        return b->ctx->err_code;
    case TR_CK_KIND_COLOR:
        v->u.color.r = rd_u8(b);
        v->u.color.g = rd_u8(b);
        v->u.color.b = rd_u8(b);
        v->u.color.a = rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_NULLABLE: {
        char inner_clr[512];
        uint8_t inner_kind = 255;
        const char *inner = NULL;
        v->u.inner = (tr_ck_value_t *)arena_alloc(b->ctx, sizeof(tr_ck_value_t), 8);
        if (!v->u.inner) return b->ctx->err_code;
        if (expected_clr && generic_arg(expected_clr, 0, inner_clr, sizeof(inner_clr)) == 0) {
            inner = inner_clr;
            inner_kind = kind_from_clr(inner);
        }
        return decode_value(b, v->u.inner, depth + 1, inner ? (int)inner_kind : -1, inner);
    }
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        return decode_seq(b, v, kind, depth, expected_clr);
    case TR_CK_KIND_DICT: {
        int32_t count;
        int32_t i;
        char kclr[512], vclr[512];
        uint8_t kkind = 255, vkind = 255;
        const char *ks = NULL, *vs = NULL;
        if (rd_str(b, &v->u.dict.type_name, &v->u.dict.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.dict.type_name)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "null dict wire type");
        if (expected_clr && expected_clr[0]
            && !type_eq(v->u.dict.type_name, expected_clr))
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "dict type mismatch");
        if (expected_clr && expected_clr[0]) {
            if (generic_arg(expected_clr, 0, kclr, sizeof(kclr)) != 0
                || generic_arg(expected_clr, 1, vclr, sizeof(vclr)) != 0)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad dict clr_type");
            ks = kclr; vs = vclr;
            kkind = kind_from_clr(ks);
            vkind = kind_from_clr(vs);
        }
        count = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (count < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative dict count");
        if (count > TR_CK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "dict too large");
        v->n = count;
        if (count > 0) {
            v->u.dict.keys = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
            v->u.dict.vals = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
            if (!v->u.dict.keys || !v->u.dict.vals) return b->ctx->err_code;
            memset(v->u.dict.keys, 0, (size_t)count * sizeof(tr_ck_value_t));
            memset(v->u.dict.vals, 0, (size_t)count * sizeof(tr_ck_value_t));
            for (i = 0; i < count; i++) {
                if (decode_value(b, &v->u.dict.keys[i], depth + 1, ks ? (int)kkind : -1, ks) != TR_CK_OK)
                    return b->ctx->err_code;
                if (decode_value(b, &v->u.dict.vals[i], depth + 1, vs ? (int)vkind : -1, vs) != TR_CK_OK)
                    return b->ctx->err_code;
            }
        }
        return TR_CK_OK;
    }
    case TR_CK_KIND_TUPLE2: {
        char aclr[512], bclr[512];
        uint8_t ak = 255, bk = 255;
        const char *as = NULL, *bs = NULL;
        if (rd_str(b, &v->u.seq.type_name, &v->u.seq.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.seq.type_name)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "null tuple wire type");
        if (expected_clr && expected_clr[0]) {
            if (!type_eq(v->u.seq.type_name, expected_clr))
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "tuple type mismatch");
            if (generic_arg(expected_clr, 0, aclr, sizeof(aclr)) == 0) {
                as = aclr; ak = kind_from_clr(as);
            }
            if (generic_arg(expected_clr, 1, bclr, sizeof(bclr)) == 0) {
                bs = bclr; bk = kind_from_clr(bs);
            }
        }
        v->n = 2;
        v->u.seq.rank = 1;
        v->u.seq.items = (tr_ck_value_t *)arena_alloc(b->ctx, 2 * sizeof(tr_ck_value_t), 8);
        if (!v->u.seq.items) return b->ctx->err_code;
        memset(v->u.seq.items, 0, 2 * sizeof(tr_ck_value_t));
        if (decode_value(b, &v->u.seq.items[0], depth + 1, as ? (int)ak : -1, as) != TR_CK_OK)
            return b->ctx->err_code;
        return decode_value(b, &v->u.seq.items[1], depth + 1, bs ? (int)bk : -1, bs);
    }
    case TR_CK_KIND_OBJECT: {
        int32_t count;
        int32_t i;
        int idx;
        if (rd_str(b, &v->u.object.type_name, &v->u.object.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.object.type_name)
            return fail(b->ctx, TR_CK_ERR_UNKNOWN, "null object wire type");
        idx = layout_index(v->u.object.type_name);
        if (idx < 0)
            return fail(b->ctx, TR_CK_ERR_UNKNOWN, "unknown object wire type %s",
                        v->u.object.type_name);
        if (expected_clr && expected_clr[0]
            && !assignable_to(k_layout_wire[idx], expected_clr)
            && !assignable_to(v->u.object.type_name, expected_clr))
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "unassignable wire type %s expected %s",
                        v->u.object.type_name, expected_clr);
        count = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (count < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative object field count");
        if (count != k_layout_n[idx])
            return fail(b->ctx, TR_CK_ERR_NAME, "object field count %d want %d for %s",
                        (int)count, k_layout_n[idx], k_layout_wire[idx]);
        v->n = count;
        if (count > 0) {
            v->u.object.names = (const char **)arena_alloc(b->ctx, (size_t)count * sizeof(char *), 8);
            v->u.object.fields = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
            if (!v->u.object.names || !v->u.object.fields) return b->ctx->err_code;
            memset(v->u.object.fields, 0, (size_t)count * sizeof(tr_ck_value_t));
            for (i = 0; i < count; i++) {
                int32_t nlen = 0;
                int32_t j;
                if (rd_str(b, &v->u.object.names[i], &nlen) != TR_CK_OK)
                    return b->ctx->err_code;
                if (!v->u.object.names[i])
                    return fail(b->ctx, TR_CK_ERR_NAME, "null instance field name");
                for (j = 0; j < i; j++) {
                    if (strcmp(v->u.object.names[j], v->u.object.names[i]) == 0)
                        return fail(b->ctx, TR_CK_ERR_NAME, "duplicate nested field '%s'",
                                    v->u.object.names[i]);
                }
                if (strcmp(v->u.object.names[i], k_layout_names[idx][i]) != 0) {
                    int found = 0;
                    for (j = 0; j < k_layout_n[idx]; j++) {
                        if (strcmp(v->u.object.names[i], k_layout_names[idx][j]) == 0) {
                            found = 1;
                            break;
                        }
                    }
                    if (!found)
                        return fail(b->ctx, TR_CK_ERR_UNKNOWN, "unknown nested field '%s' on %s",
                                    v->u.object.names[i], k_layout_wire[idx]);
                    return fail(b->ctx, TR_CK_ERR_ORDER, "reordered nested field '%s' on %s",
                                v->u.object.names[i], k_layout_wire[idx]);
                }
                if (decode_value(b, &v->u.object.fields[i], depth + 1,
                                 (int)k_layout_kinds[idx][i], k_layout_clr[idx][i]) != TR_CK_OK)
                    return b->ctx->err_code;
            }
        }
        return TR_CK_OK;
    }
    default:
        return fail(b->ctx, TR_CK_ERR_KIND, "unknown value kind %u", (unsigned)kind);
    }
}

static int unpack_section(ck_ctx *ctx, const uint8_t *data, size_t n, tr_ck_section_t *sec, int sec_index)
{
    bin_t b;
    uint32_t magic;
    uint32_t ver;
    int32_t count;
    int32_t i;
    const char *prev = NULL;
    memset(sec, 0, sizeof(*sec));
    sec->bytes = data;
    sec->size = n;
    tr_ck_sha256(data, n, sec->digest);
    tr_ck_hex32(sec->digest, sec->digest_hex);
    b.p = data;
    b.n = n;
    b.o = 0;
    b.ctx = ctx;
    magic = rd_u32(&b);
    ver = rd_u32(&b);
    count = rd_i32(&b);
    if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    if (magic != TR_CK_SECTION_MAGIC)
        return fail(ctx, TR_CK_ERR_SCHEMA, "bad section magic");
    if (ver != 1)
        return fail(ctx, TR_CK_ERR_SCHEMA, "unsupported section version %u", ver);
    if (count < 0) return fail(ctx, TR_CK_ERR_SCHEMA, "negative field count");
    sec->field_count = count;
    if (count > 0) {
        sec->fields = (tr_ck_field_t *)arena_alloc(ctx, (size_t)count * sizeof(tr_ck_field_t), 8);
        if (!sec->fields) return ctx->err_code;
        memset(sec->fields, 0, (size_t)count * sizeof(tr_ck_field_t));
    }
    for (i = 0; i < count; i++) {
        tr_ck_field_t *f = &sec->fields[i];
        bin_t pb;
        if (rd_str(&b, &f->name, &f->name_len) != TR_CK_OK) return ctx->err_code;
        if (!f->name) return fail(ctx, TR_CK_ERR_NAME, "null field name");
        if (rd_payload(&b, &f->bytes, &f->size) != TR_CK_OK) return ctx->err_code;
        if (prev && strcmp(prev, f->name) >= 0)
            return fail(ctx, TR_CK_ERR_ORDER, "section fields are not strictly increasing: '%s' then '%s'",
                        prev, f->name);
        prev = f->name;
        pb.p = f->bytes;
        pb.n = f->size;
        pb.o = 0;
        pb.ctx = ctx;
        {
            uint8_t ek = 255;
            const char *clr = NULL;
            if (packed_lookup(sec_index, f->name, &ek, &clr) != 0)
                return fail(ctx, TR_CK_ERR_UNKNOWN, "packed field not in schema tables: %s", f->name);
            if (decode_value(&pb, &f->value, 0, (int)ek, clr) != TR_CK_OK) return ctx->err_code;
        }
        if (pb.o != pb.n)
            return fail(ctx, TR_CK_ERR_SCHEMA, "trailing bytes in field %s", f->name);
    }
    if (b.o != b.n)
        return fail(ctx, TR_CK_ERR_SCHEMA, "trailing section bytes");
    return TR_CK_OK;
}

#ifdef TR_CK_TESTING
int tr_ck_test_decode_value(const uint8_t *data, size_t size,
                            tr_ck_arena_t *arena, int expected_kind,
                            const char *expected_clr, char *err, size_t err_cap)
{
    ck_ctx ctx;
    bin_t b;
    tr_ck_value_t value;
    size_t value_count = 0;
    if (!data || !arena) return TR_CK_ERR_ARG;
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    ctx.err = err;
    ctx.err_cap = err_cap;
    ctx.value_count = &value_count;
    b.p = data;
    b.n = size;
    b.o = 0;
    b.ctx = &ctx;
    if (decode_value(&b, &value, 0, expected_kind, expected_clr) != TR_CK_OK)
        return ctx.err_code;
    if (b.o != b.n)
        return fail(&ctx, TR_CK_ERR_SCHEMA, "trailing test value bytes");
    return TR_CK_OK;
}
#endif

static int expect_fields(ck_ctx *ctx, const tr_ck_section_t *sec,
                         const char *const *want, int32_t nwant, const char *secname)
{
    int32_t i;
    if (sec->field_count != nwant)
        return fail(ctx, TR_CK_ERR_NAME, "%s field count %d want %d",
                    secname, (int)sec->field_count, (int)nwant);
    for (i = 0; i < nwant; i++) {
        if (strcmp(sec->fields[i].name, want[i]) != 0)
            return fail(ctx, TR_CK_ERR_NAME, "%s field %d got '%s' want '%s'",
                        secname, (int)i, sec->fields[i].name, want[i]);
    }
    return TR_CK_OK;
}

static const tr_ck_field_t *find_field(const tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0) return &sec->fields[i];
    }
    return NULL;
}

static int extract_urand(ck_ctx *ctx, const tr_ck_value_t *v, tr_unified_random_t *out, const char *path)
{
    int32_t i;
    int got_seed = 0, got_i = 0, got_p = 0;
    if (v->kind != TR_CK_KIND_OBJECT)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s is not an object", path);
    memset(out, 0, sizeof(*out));
    for (i = 0; i < v->n; i++) {
        const char *name = v->u.object.names[i];
        const tr_ck_value_t *f = &v->u.object.fields[i];
        if (strcmp(name, "SeedArray") == 0) {
            int32_t k;
            if (f->kind != TR_CK_KIND_ARRAY || f->u.seq.rank != 1 || f->n != 56)
                return fail(ctx, TR_CK_ERR_SCHEMA, "%s.SeedArray must be int[56]", path);
            for (k = 0; k < 56; k++) {
                if (f->u.seq.items[k].kind != TR_CK_KIND_I32)
                    return fail(ctx, TR_CK_ERR_SCHEMA, "%s.SeedArray[%d] is not i32", path, (int)k);
                out->r.seed_array[k] = f->u.seq.items[k].u.i32;
            }
            got_seed = 1;
        } else if (strcmp(name, "inext") == 0) {
            if (f->kind != TR_CK_KIND_I32)
                return fail(ctx, TR_CK_ERR_SCHEMA, "%s.inext is not i32", path);
            out->r.inext = f->u.i32;
            got_i = 1;
        } else if (strcmp(name, "inextp") == 0) {
            if (f->kind != TR_CK_KIND_I32)
                return fail(ctx, TR_CK_ERR_SCHEMA, "%s.inextp is not i32", path);
            out->r.inextp = f->u.i32;
            got_p = 1;
        }
    }
    if (!got_seed || !got_i || !got_p)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s missing UnifiedRandom fields", path);
    return TR_CK_OK;
}

/* ---- JSON ---- */

static void js_skip(json_in *in)
{
    while (in->o < in->n) {
        uint8_t c = in->p[in->o];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
        in->o++;
    }
}

static int js_peek(json_in *in)
{
    js_skip(in);
    if (in->o >= in->n) return -1;
    return (int)in->p[in->o];
}

static int js_get(json_in *in)
{
    if (in->o >= in->n) {
        fail(in->ctx, TR_CK_ERR_JSON, "json truncated");
        return -1;
    }
    return (int)in->p[in->o++];
}

static int js_expect(json_in *in, int c)
{
    int g = js_peek(in);
    if (g != c)
        return fail(in->ctx, TR_CK_ERR_JSON, "json expected '%c' got %d at %zu", c, g, in->o);
    in->o++;
    return TR_CK_OK;
}

static int hexv(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int js_string(json_in *in, const char **out, int32_t *out_len)
{
    size_t cap = 64;
    size_t n = 0;
    char *buf;
    if (js_expect(in, '"') != TR_CK_OK) return in->ctx->err_code;
    buf = (char *)arena_alloc(in->ctx, cap, 1);
    if (!buf) return in->ctx->err_code;
    for (;;) {
        int c = js_get(in);
        if (in->ctx->err_code != TR_CK_OK) return in->ctx->err_code;
        if (c == '"') break;
        if (c == '\\') {
            int e = js_get(in);
            if (in->ctx->err_code != TR_CK_OK) return in->ctx->err_code;
            switch (e) {
            case '"': case '\\': case '/': c = e; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'u': {
                int i;
                unsigned cp = 0;
                for (i = 0; i < 4; i++) {
                    int h = hexv(js_get(in));
                    if (h < 0) return fail(in->ctx, TR_CK_ERR_JSON, "bad unicode escape");
                    cp = (cp << 4) | (unsigned)h;
                }
                if (cp < 0x80u) c = (int)cp;
                else if (cp < 0x800u) {
                    if (n + 2 >= cap) {
                        char *nb;
                        cap *= 2;
                        nb = (char *)arena_alloc(in->ctx, cap, 1);
                        if (!nb) return in->ctx->err_code;
                        memcpy(nb, buf, n);
                        buf = nb;
                    }
                    buf[n++] = (char)(0xc0u | (cp >> 6));
                    buf[n++] = (char)(0x80u | (cp & 0x3fu));
                    continue;
                } else {
                    if (n + 3 >= cap) {
                        char *nb;
                        cap *= 2;
                        nb = (char *)arena_alloc(in->ctx, cap, 1);
                        if (!nb) return in->ctx->err_code;
                        memcpy(nb, buf, n);
                        buf = nb;
                    }
                    buf[n++] = (char)(0xe0u | (cp >> 12));
                    buf[n++] = (char)(0x80u | ((cp >> 6) & 0x3fu));
                    buf[n++] = (char)(0x80u | (cp & 0x3fu));
                    continue;
                }
                break;
            }
            default:
                return fail(in->ctx, TR_CK_ERR_JSON, "bad string escape");
            }
        }
        if (c < 0x20)
            return fail(in->ctx, TR_CK_ERR_JSON, "unescaped control in json string");
        if (n + 1 >= cap) {
            char *nb;
            cap *= 2;
            nb = (char *)arena_alloc(in->ctx, cap, 1);
            if (!nb) return in->ctx->err_code;
            memcpy(nb, buf, n);
            buf = nb;
        }
        buf[n++] = (char)c;
    }
    buf[n] = 0;
    *out = buf;
    *out_len = (int32_t)n;
    return TR_CK_OK;
}

static int parse_i64_raw(const uint8_t *s, size_t n, int64_t *out)
{
    size_t i = 0;
    int neg = 0;
    uint64_t v = 0;
    if (n == 0) return -1;
    if (s[0] == '-') {
        neg = 1;
        i++;
        if (i >= n) return -1;
    }
    if (s[i] == '0' && (n - i) > 1) return -1;
    for (; i < n; i++) {
        uint64_t d;
        if (s[i] < '0' || s[i] > '9') return -1;
        d = (uint64_t)(s[i] - '0');
        if (v > UINT64_MAX / 10u) return -1;
        v = v * 10u + d;
    }
    if (!neg) {
        if (v > (uint64_t)INT64_MAX) return -1;
        *out = (int64_t)v;
    } else {
        if (v > (uint64_t)INT64_MAX + 1u) return -1;
        if (v == (uint64_t)INT64_MAX + 1u) *out = INT64_MIN;
        else *out = -(int64_t)v;
    }
    return 0;
}

static int js_value(json_in *in, tr_ck_json_t *v);

static int js_object(json_in *in, tr_ck_json_t *v)
{
    int32_t cap = 8;
    int32_t n = 0;
    const char **keys;
    tr_ck_json_t *items;
    int32_t i;
    if (js_expect(in, '{') != TR_CK_OK) return in->ctx->err_code;
    v->kind = TR_CK_JSON_OBJECT;
    if (js_peek(in) == '}') {
        in->o++;
        v->count = 0;
        return TR_CK_OK;
    }
    keys = (const char **)arena_alloc(in->ctx, (size_t)cap * sizeof(char *), 8);
    items = (tr_ck_json_t *)arena_alloc(in->ctx, (size_t)cap * sizeof(tr_ck_json_t), 8);
    if (!keys || !items) return in->ctx->err_code;
    for (;;) {
        const char *key;
        int32_t klen;
        int c;
        if (n == cap) {
            const char **nk;
            tr_ck_json_t *ni;
            int32_t ncap = cap * 2;
            nk = (const char **)arena_alloc(in->ctx, (size_t)ncap * sizeof(char *), 8);
            ni = (tr_ck_json_t *)arena_alloc(in->ctx, (size_t)ncap * sizeof(tr_ck_json_t), 8);
            if (!nk || !ni) return in->ctx->err_code;
            memcpy(nk, keys, (size_t)n * sizeof(char *));
            memcpy(ni, items, (size_t)n * sizeof(tr_ck_json_t));
            keys = nk;
            items = ni;
            cap = ncap;
        }
        if (js_string(in, &key, &klen) != TR_CK_OK) return in->ctx->err_code;
        for (i = 0; i < n; i++) {
            if (strcmp(keys[i], key) == 0)
                return fail(in->ctx, TR_CK_ERR_JSON, "duplicate json key '%s'", key);
        }
        if (js_expect(in, ':') != TR_CK_OK) return in->ctx->err_code;
        keys[n] = key;
        memset(&items[n], 0, sizeof(items[n]));
        if (js_value(in, &items[n]) != TR_CK_OK) return in->ctx->err_code;
        n++;
        c = js_peek(in);
        if (c == ',') {
            in->o++;
            continue;
        }
        if (c == '}') {
            in->o++;
            break;
        }
        return fail(in->ctx, TR_CK_ERR_JSON, "json object separator at %zu", in->o);
    }
    v->count = n;
    v->keys = keys;
    v->items = items;
    return TR_CK_OK;
}

static int js_array(json_in *in, tr_ck_json_t *v)
{
    int32_t cap = 8;
    int32_t n = 0;
    tr_ck_json_t *items;
    if (js_expect(in, '[') != TR_CK_OK) return in->ctx->err_code;
    v->kind = TR_CK_JSON_ARRAY;
    if (js_peek(in) == ']') {
        in->o++;
        v->count = 0;
        return TR_CK_OK;
    }
    items = (tr_ck_json_t *)arena_alloc(in->ctx, (size_t)cap * sizeof(tr_ck_json_t), 8);
    if (!items) return in->ctx->err_code;
    for (;;) {
        int c;
        if (n == cap) {
            tr_ck_json_t *ni;
            int32_t ncap = cap * 2;
            ni = (tr_ck_json_t *)arena_alloc(in->ctx, (size_t)ncap * sizeof(tr_ck_json_t), 8);
            if (!ni) return in->ctx->err_code;
            memcpy(ni, items, (size_t)n * sizeof(tr_ck_json_t));
            items = ni;
            cap = ncap;
        }
        memset(&items[n], 0, sizeof(items[n]));
        if (js_value(in, &items[n]) != TR_CK_OK) return in->ctx->err_code;
        n++;
        c = js_peek(in);
        if (c == ',') {
            in->o++;
            continue;
        }
        if (c == ']') {
            in->o++;
            break;
        }
        return fail(in->ctx, TR_CK_ERR_JSON, "json array separator at %zu", in->o);
    }
    v->count = n;
    v->items = items;
    return TR_CK_OK;
}

static int js_value(json_in *in, tr_ck_json_t *v)
{
    int c;
    if (in->depth++ > TR_CK_MAX_DEPTH)
        return fail(in->ctx, TR_CK_ERR_JSON, "json nesting too deep");
    memset(v, 0, sizeof(*v));
    c = js_peek(in);
    if (c == '{') {
        int rc = js_object(in, v);
        in->depth--;
        return rc;
    }
    if (c == '[') {
        int rc = js_array(in, v);
        in->depth--;
        return rc;
    }
    if (c == '"') {
        v->kind = TR_CK_JSON_STRING;
        {
            int rc = js_string(in, &v->str, &v->str_len);
            in->depth--;
            return rc;
        }
    }
    if (c == 't') {
        if (in->o + 4 > in->n || memcmp(in->p + in->o, "true", 4) != 0)
            return fail(in->ctx, TR_CK_ERR_JSON, "bad true");
        in->o += 4;
        v->kind = TR_CK_JSON_BOOL;
        v->bool_v = 1;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == 'f') {
        if (in->o + 5 > in->n || memcmp(in->p + in->o, "false", 5) != 0)
            return fail(in->ctx, TR_CK_ERR_JSON, "bad false");
        in->o += 5;
        v->kind = TR_CK_JSON_BOOL;
        v->bool_v = 0;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == 'n') {
        if (in->o + 4 > in->n || memcmp(in->p + in->o, "null", 4) != 0)
            return fail(in->ctx, TR_CK_ERR_JSON, "bad null");
        in->o += 4;
        v->kind = TR_CK_JSON_NULL;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        size_t start = in->o;
        int is_float = 0;
        if (c == '-') in->o++;
        if (in->o >= in->n || in->p[in->o] < '0' || in->p[in->o] > '9')
            return fail(in->ctx, TR_CK_ERR_JSON, "bad number");
        if (in->p[in->o] == '0') in->o++;
        else while (in->o < in->n && in->p[in->o] >= '0' && in->p[in->o] <= '9') in->o++;
        if (in->o < in->n && in->p[in->o] == '.') {
            is_float = 1;
            in->o++;
            if (in->o >= in->n || in->p[in->o] < '0' || in->p[in->o] > '9')
                return fail(in->ctx, TR_CK_ERR_JSON, "bad fraction");
            while (in->o < in->n && in->p[in->o] >= '0' && in->p[in->o] <= '9') in->o++;
        }
        if (in->o < in->n && (in->p[in->o] == 'e' || in->p[in->o] == 'E')) {
            is_float = 1;
            in->o++;
            if (in->o < in->n && (in->p[in->o] == '+' || in->p[in->o] == '-')) in->o++;
            if (in->o >= in->n || in->p[in->o] < '0' || in->p[in->o] > '9')
                return fail(in->ctx, TR_CK_ERR_JSON, "bad exponent");
            while (in->o < in->n && in->p[in->o] >= '0' && in->p[in->o] <= '9') in->o++;
        }
        if (!is_float) {
            if (parse_i64_raw(in->p + start, in->o - start, &v->i64) != 0)
                return fail(in->ctx, TR_CK_ERR_JSON, "integer out of range");
            v->kind = TR_CK_JSON_I64;
        } else {
            char tmp[128];
            size_t ln = in->o - start;
            char *end = NULL;
            if (ln >= sizeof(tmp))
                return fail(in->ctx, TR_CK_ERR_JSON, "number too long");
            memcpy(tmp, in->p + start, ln);
            tmp[ln] = 0;
            v->f64 = strtod(tmp, &end);
            if (!end || end != tmp + ln)
                return fail(in->ctx, TR_CK_ERR_JSON, "bad float");
            v->kind = TR_CK_JSON_F64;
        }
        in->depth--;
        return TR_CK_OK;
    }
    return fail(in->ctx, TR_CK_ERR_JSON, "unexpected json at %zu", in->o);
}

static const tr_ck_json_t *json_get(const tr_ck_json_t *o, const char *key)
{
    int32_t i;
    if (!o || o->kind != TR_CK_JSON_OBJECT) return NULL;
    for (i = 0; i < o->count; i++) {
        if (strcmp(o->keys[i], key) == 0) return &o->items[i];
    }
    return NULL;
}

static int json_require_keys(ck_ctx *ctx, const tr_ck_json_t *o,
                             const char *const *keys, int nkeys, const char *where)
{
    int i;
    int32_t k;
    if (!o || o->kind != TR_CK_JSON_OBJECT)
        return fail(ctx, TR_CK_ERR_JSON, "%s is not an object", where);
    for (k = 0; k < o->count; k++) {
        int found = 0;
        for (i = 0; i < nkeys; i++) {
            if (strcmp(o->keys[k], keys[i]) == 0) {
                found = 1;
                break;
            }
        }
        if (!found)
            return fail(ctx, TR_CK_ERR_UNKNOWN, "unknown field '%s' in %s", o->keys[k], where);
    }
    for (i = 0; i < nkeys; i++) {
        if (!json_get(o, keys[i]))
            return fail(ctx, TR_CK_ERR_SCHEMA, "missing field '%s' in %s", keys[i], where);
    }
    return TR_CK_OK;
}

static int json_i32(ck_ctx *ctx, const tr_ck_json_t *v, const char *name, int32_t *out)
{
    if (!v || v->kind != TR_CK_JSON_I64)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s must be an integer", name);
    if (v->i64 < INT32_MIN || v->i64 > INT32_MAX)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s out of i32 range", name);
    *out = (int32_t)v->i64;
    return TR_CK_OK;
}

static int json_str(ck_ctx *ctx, const tr_ck_json_t *v, const char *name, const char **out)
{
    if (!v || v->kind != TR_CK_JSON_STRING)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s must be a string", name);
    *out = v->str;
    return TR_CK_OK;
}

static int json_hex(ck_ctx *ctx, const tr_ck_json_t *v, const char *name, uint8_t out[32], char hex[65])
{
    const char *s;
    if (json_str(ctx, v, name, &s) != TR_CK_OK) return ctx->err_code;
    if (tr_ck_parse_hex32(s, strlen(s), out) != 0)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s is not lowercase sha256 hex", name);
    memcpy(hex, s, 64);
    hex[64] = 0;
    return TR_CK_OK;
}

static const char *const k_manifest_keys[] = {
    "schema_version", "operation", "schema_sha256", "boundary", "chunk_store",
    "identity", "digests", "tiles"
};
static const char *const k_digest_keys[] = {
    "root", "identity", "tiles", "world_globals", "generation_globals",
    "structures", "collections", "work", "random"
};
static const char *const k_tiles_keys[] = {
    "width", "height", "chunk_size", "chunk_count_x", "chunk_count_y", "chunks"
};
static const char *const k_chunk_keys[] = { "x", "y", "width", "height", "sha256" };
static const char *const k_identity_keys[] = {
    "oracle_binary_sha256", "oracle_source_sha256", "terraria_version", "tmodloader_version",
    "tmodloader_commit", "tmodloader_purpose", "worldgen_config_sha256", "content_sha256",
    "config_sha256", "registry_sha256", "schema_sha256", "locale", "culture", "calendar_date", "xmas",
    "halloween", "dedicated_server", "net_mode", "mods", "user_mod_count", "max_tiles_x",
    "max_tiles_y", "game_mode", "evil", "requested_seed", "worldfile_seed",
    "current_world_seed", "effective_seed", "world_generator_version", "secret_flags",
    "dotnet", "os", "process_arch", "os_arch", "fp_mode"
};
static const char *const k_secret_keys[] = {
    "drunk", "not_the_bees", "for_the_worthy", "celebrationmk10",
    "dont_starve", "remix", "no_traps", "zenith"
};

static int validate_identity_json(ck_ctx *ctx, const tr_ck_json_t *id)
{
    const tr_ck_json_t *mods;
    const tr_ck_json_t *flags;
    int32_t i;
    if (json_require_keys(ctx, id, k_identity_keys, (int)(sizeof(k_identity_keys) / sizeof(k_identity_keys[0])),
                          "identity") != TR_CK_OK)
        return ctx->err_code;
    mods = json_get(id, "mods");
    if (!mods || mods->kind != TR_CK_JSON_ARRAY)
        return fail(ctx, TR_CK_ERR_SCHEMA, "identity.mods must be an array");
    for (i = 0; i < mods->count; i++) {
        if (mods->items[i].kind != TR_CK_JSON_STRING)
            return fail(ctx, TR_CK_ERR_SCHEMA, "identity.mods[%d] must be a string", (int)i);
    }
    flags = json_get(id, "secret_flags");
    if (json_require_keys(ctx, flags, k_secret_keys, (int)(sizeof(k_secret_keys) / sizeof(k_secret_keys[0])),
                          "identity.secret_flags") != TR_CK_OK)
        return ctx->err_code;
    for (i = 0; i < flags->count; i++) {
        if (flags->items[i].kind != TR_CK_JSON_BOOL)
            return fail(ctx, TR_CK_ERR_SCHEMA, "identity.secret_flags.%s must be bool", flags->keys[i]);
    }
    return TR_CK_OK;
}

static int parse_chunks(ck_ctx *ctx, const tr_ck_json_t *arr, tr_checkpoint_t *ck)
{
    int32_t expect;
    int32_t cx, cy, idx = 0;
    if (!arr || arr->kind != TR_CK_JSON_ARRAY)
        return fail(ctx, TR_CK_ERR_SCHEMA, "tiles.chunks must be an array");
    expect = ck->chunk_count_x * ck->chunk_count_y;
    if (arr->count != expect)
        return fail(ctx, TR_CK_ERR_CHUNK, "chunk count %d want %d", (int)arr->count, (int)expect);
    ck->chunk_count = arr->count;
    ck->chunks = (tr_ck_chunk_t *)arena_alloc(ctx, (size_t)arr->count * sizeof(tr_ck_chunk_t), 8);
    if (!ck->chunks) return ctx->err_code;
    memset(ck->chunks, 0, (size_t)arr->count * sizeof(tr_ck_chunk_t));
    for (cx = 0; cx < ck->chunk_count_x; cx++) {
        for (cy = 0; cy < ck->chunk_count_y; cy++) {
            const tr_ck_json_t *o = &arr->items[idx];
            tr_ck_chunk_t *ch = &ck->chunks[idx];
            int32_t ox = cx * TR_CK_CHUNK_SIZE;
            int32_t oy = cy * TR_CK_CHUNK_SIZE;
            int32_t cw = tr_ck_chunk_extent(ox, ck->width);
            int32_t chh = tr_ck_chunk_extent(oy, ck->height);
            if (json_require_keys(ctx, o, k_chunk_keys, 5, "chunk") != TR_CK_OK)
                return ctx->err_code;
            if (json_i32(ctx, json_get(o, "x"), "chunk.x", &ch->x) != TR_CK_OK) return ctx->err_code;
            if (json_i32(ctx, json_get(o, "y"), "chunk.y", &ch->y) != TR_CK_OK) return ctx->err_code;
            if (json_i32(ctx, json_get(o, "width"), "chunk.width", &ch->width) != TR_CK_OK) return ctx->err_code;
            if (json_i32(ctx, json_get(o, "height"), "chunk.height", &ch->height) != TR_CK_OK) return ctx->err_code;
            if (json_hex(ctx, json_get(o, "sha256"), "chunk.sha256", ch->digest, ch->digest_hex) != TR_CK_OK)
                return ctx->err_code;
            if (ch->x != ox || ch->y != oy || ch->width != cw || ch->height != chh)
                return fail(ctx, TR_CK_ERR_CHUNK,
                            "bad chunk extent at %d: got %d,%d %dx%d want %d,%d %dx%d",
                            (int)idx, (int)ch->x, (int)ch->y, (int)ch->width, (int)ch->height,
                            (int)ox, (int)oy, (int)cw, (int)chh);
            if (ch->width <= 0 || ch->height <= 0)
                return fail(ctx, TR_CK_ERR_CHUNK, "non-positive chunk size");
            idx++;
        }
    }
    return TR_CK_OK;
}

static int load_tiles(ck_ctx *ctx, tr_checkpoint_t *ck)
{
    int32_t i;
    sha256_t tiles_hash;
    uint8_t got[32];
    char path[4096];
    if (tr_world_alloc(&ck->world, ck->width, ck->height) != 0)
        return fail(ctx, TR_CK_ERR_WORLD, "tile array alloc failed");
    ck->world_owned = 1;
    sha256_init(&tiles_hash);
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        const uint8_t *data;
        size_t n;
        uint8_t dh[32];
        size_t want;
        int32_t x, y;
        size_t o = 0;
        if (join_path(path, sizeof(path), ck->chunk_store, ch->digest_hex) != 0)
            return fail(ctx, TR_CK_ERR_IO, "chunk path too long");
        if (read_file(ctx, path, &data, &n) != TR_CK_OK) return ctx->err_code;
        want = (size_t)ch->width * (size_t)ch->height * (size_t)TR_CK_TILE_BYTES;
        if (n != want)
            return fail(ctx, TR_CK_ERR_CHUNK, "chunk %s size %zu want %zu", ch->digest_hex, n, want);
        tr_ck_sha256(data, n, dh);
        if (!digest_eq(dh, ch->digest))
            return fail(ctx, TR_CK_ERR_HASH, "chunk content hash mismatch %s", ch->digest_hex);
        sha256_update(&tiles_hash, dh, 32);
        for (x = 0; x < ch->width; x++) {
            for (y = 0; y < ch->height; y++) {
                size_t id = tr_tile_id(&ck->world, ch->x + x, ch->y + y);
                uint8_t rec[TR_TILE_RECORD_BYTES];
                tr_tile_decode(&ck->world, id, data + o);
                tr_tile_encode(&ck->world, id, rec);
                if (memcmp(rec, data + o, (size_t)TR_TILE_RECORD_BYTES) != 0)
                    return fail(ctx, TR_CK_ERR_CHUNK, "tile encode mismatch at %d,%d",
                                (int)(ch->x + x), (int)(ch->y + y));
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        }
    }
    sha256_final(&tiles_hash, got);
    if (!digest_eq(got, ck->section_digest[1]))
        return fail(ctx, TR_CK_ERR_HASH, "tiles section digest mismatch");
    return TR_CK_OK;
}

static int copy_hex(char *dst, const char *src)
{
    memcpy(dst, src, 64);
    dst[64] = 0;
    return 0;
}

int tr_checkpoint_load(const char *path, tr_ck_arena_t *arena, tr_checkpoint_t *out,
                       char *err, size_t err_cap)
{
    ck_ctx ctx;
    char manifest_path[4096];
    char dir[4096];
    char secpath[4096];
    const uint8_t *man_bytes = NULL;
    size_t man_len = 0;
    json_in jin;
    tr_ck_json_t root;
    const tr_ck_json_t *dig;
    const tr_ck_json_t *tiles;
    const tr_ck_json_t *ident_json;
    const char *s;
    struct stat st;
    int i;
    sha256_t root_hash;
    uint8_t root_got[32];
    size_t value_count = 0;
    int32_t schema = 0;
    int32_t cx = 0, cy = 0;

    if (!path || !arena || !out)
        return TR_CK_ERR_ARG;
    tr_checkpoint_init(out);
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    ctx.err = err;
    ctx.err_cap = err_cap;
    ctx.value_count = &value_count;
    if (err && err_cap) err[0] = 0;

    if (stat(path, &st) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "checkpoint path missing: %s", path);
    if (S_ISDIR(st.st_mode)) {
        if (join_path(manifest_path, sizeof(manifest_path), path, "manifest.json") != 0)
            return fail(&ctx, TR_CK_ERR_IO, "manifest path too long");
    } else {
        if (strlen(path) >= sizeof(manifest_path))
            return fail(&ctx, TR_CK_ERR_IO, "path too long");
        memcpy(manifest_path, path, strlen(path) + 1);
    }
    if (parent_dir(manifest_path, dir, sizeof(dir)) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot take parent of %s", manifest_path);
    if (read_file(&ctx, manifest_path, &man_bytes, &man_len) != TR_CK_OK)
        return ctx.err_code;

    memset(&root, 0, sizeof(root));
    jin.p = man_bytes;
    jin.n = man_len;
    jin.o = 0;
    jin.ctx = &ctx;
    jin.depth = 0;
    if (js_value(&jin, &root) != TR_CK_OK) return ctx.err_code;
    js_skip(&jin);
    if (jin.o != jin.n)
        return fail(&ctx, TR_CK_ERR_JSON, "trailing json bytes");
    if (json_require_keys(&ctx, &root, k_manifest_keys, 8, "manifest") != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(&root, "schema_version"), "schema_version", &schema) != TR_CK_OK)
        return ctx.err_code;
    if (schema != TR_CK_SCHEMA_VERSION)
        return fail(&ctx, TR_CK_ERR_SCHEMA, "unsupported schema_version %d", (int)schema);
    out->schema_version = schema;
    {
        uint8_t schema_bytes[TR_CK_DIGEST_LEN];
        if (json_hex(&ctx, json_get(&root, "schema_sha256"), "schema_sha256",
                     schema_bytes, out->schema_sha256) != TR_CK_OK)
            return ctx.err_code;
        if (strcmp(out->schema_sha256, TR_CK_SCHEMA_SHA256_HEX) != 0)
            return fail(&ctx, TR_CK_ERR_HASH, "schema_sha256 mismatch: got %s want %s",
                        out->schema_sha256, TR_CK_SCHEMA_SHA256_HEX);
    }
    if (json_str(&ctx, json_get(&root, "operation"), "operation", &s) != TR_CK_OK)
        return ctx.err_code;
    if (strlen(s) >= sizeof(out->operation))
        return fail(&ctx, TR_CK_ERR_SCHEMA, "operation too long");
    memcpy(out->operation, s, strlen(s) + 1);
    if (json_i32(&ctx, json_get(&root, "boundary"), "boundary", &out->boundary) != TR_CK_OK)
        return ctx.err_code;
    if (out->boundary < 0 || out->boundary > TR_CK_MAX_BOUNDARY)
        return fail(&ctx, TR_CK_ERR_SCHEMA, "boundary must be 0..107");
    if (json_str(&ctx, json_get(&root, "chunk_store"), "chunk_store", &s) != TR_CK_OK)
        return ctx.err_code;
    if (!is_abs(s))
        return fail(&ctx, TR_CK_ERR_SCHEMA, "chunk_store must be an absolute path");
    if (strlen(s) >= sizeof(out->chunk_store))
        return fail(&ctx, TR_CK_ERR_SCHEMA, "chunk_store too long");
    memcpy(out->chunk_store, s, strlen(s) + 1);

    dig = json_get(&root, "digests");
    if (json_require_keys(&ctx, dig, k_digest_keys, 9, "digests") != TR_CK_OK)
        return ctx.err_code;
    if (json_hex(&ctx, json_get(dig, "root"), "digests.root", out->root, out->root_hex) != TR_CK_OK)
        return ctx.err_code;
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        char name[40];
        snprintf(name, sizeof(name), "digests.%s", k_section_names[i]);
        if (json_hex(&ctx, json_get(dig, k_section_names[i]), name,
                     out->section_digest[i], out->section_hex[i]) != TR_CK_OK)
            return ctx.err_code;
    }

    tiles = json_get(&root, "tiles");
    if (json_require_keys(&ctx, tiles, k_tiles_keys, 6, "tiles") != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "width"), "tiles.width", &out->width) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "height"), "tiles.height", &out->height) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "chunk_size"), "tiles.chunk_size", &out->chunk_size) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "chunk_count_x"), "tiles.chunk_count_x", &cx) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "chunk_count_y"), "tiles.chunk_count_y", &cy) != TR_CK_OK)
        return ctx.err_code;
    if (out->width <= 0 || out->height <= 0)
        return fail(&ctx, TR_CK_ERR_DIMS, "non-positive world size");
    if (out->chunk_size != TR_CK_CHUNK_SIZE)
        return fail(&ctx, TR_CK_ERR_CHUNK, "chunk_size must be 64");
    out->chunk_count_x = tr_ck_chunk_count(out->width);
    out->chunk_count_y = tr_ck_chunk_count(out->height);
    if (cx != out->chunk_count_x || cy != out->chunk_count_y)
        return fail(&ctx, TR_CK_ERR_CHUNK, "chunk_count mismatch");
    if (parse_chunks(&ctx, json_get(tiles, "chunks"), out) != TR_CK_OK)
        return ctx.err_code;

    ident_json = json_get(&root, "identity");
    if (join_path(secpath, sizeof(secpath), dir, "sections/identity.json") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "identity path too long");
    if (read_file(&ctx, secpath, &out->identity.bytes, &out->identity.size) != TR_CK_OK)
        return ctx.err_code;
    {
        const char *needle = "\"identity\":";
        size_t nlen = strlen(needle);
        size_t o;
        int found = 0;
        for (o = 0; o + nlen <= man_len; o++) {
            if (memcmp(man_bytes + o, needle, nlen) == 0) {
                found = 1;
                o += nlen;
                break;
            }
        }
        if (!found)
            return fail(&ctx, TR_CK_ERR_JSON, "manifest identity value missing");
        if (o + out->identity.size > man_len
            || memcmp(man_bytes + o, out->identity.bytes, out->identity.size) != 0)
            return fail(&ctx, TR_CK_ERR_HASH, "manifest identity bytes != identity.json");
    }
    tr_ck_sha256(out->identity.bytes, out->identity.size, out->identity.digest);
    tr_ck_hex32(out->identity.digest, out->identity.digest_hex);
    if (!digest_eq(out->identity.digest, out->section_digest[0]))
        return fail(&ctx, TR_CK_ERR_HASH, "identity.json digest mismatch");
    {
        json_in ijin;
        tr_ck_json_t parsed;
        memset(&parsed, 0, sizeof(parsed));
        ijin.p = out->identity.bytes;
        ijin.n = out->identity.size;
        ijin.o = 0;
        ijin.ctx = &ctx;
        ijin.depth = 0;
        if (js_value(&ijin, &parsed) != TR_CK_OK) return ctx.err_code;
        js_skip(&ijin);
        if (ijin.o != ijin.n)
            return fail(&ctx, TR_CK_ERR_JSON, "trailing identity json");
        if (validate_identity_json(&ctx, &parsed) != TR_CK_OK) return ctx.err_code;
        if (validate_identity_json(&ctx, ident_json) != TR_CK_OK) return ctx.err_code;
        {
            const char *id_sha;
            if (json_str(&ctx, json_get(&parsed, "schema_sha256"), "identity.schema_sha256", &id_sha) != TR_CK_OK)
                return ctx.err_code;
            if (strcmp(id_sha, TR_CK_SCHEMA_SHA256_HEX) != 0)
                return fail(&ctx, TR_CK_ERR_HASH, "identity schema_sha256 mismatch");
        }
        out->identity.json = (tr_ck_json_t *)arena_alloc(&ctx, sizeof(tr_ck_json_t), 8);
        if (!out->identity.json) return ctx.err_code;
        *out->identity.json = parsed;
    }

    out->field_count = 0;
    for (i = 0; i < TR_CK_BIN_SECTION_COUNT; i++) {
        const uint8_t *bytes;
        size_t n;
        tr_ck_section_t *sec = &out->bin_section[i];
        {
            int pn = snprintf(secpath, sizeof(secpath), "%s/sections/%s", dir, k_bin_files[i]);
            if (pn < 0 || (size_t)pn >= sizeof(secpath))
                return fail(&ctx, TR_CK_ERR_IO, "section path too long");
        }
        if (read_file(&ctx, secpath, &bytes, &n) != TR_CK_OK) return ctx.err_code;
        {
            uint8_t got[TR_CK_DIGEST_LEN];
            tr_ck_sha256(bytes, n, got);
            if (!digest_eq(got, out->section_digest[i + 2]))
                return fail(&ctx, TR_CK_ERR_HASH, "%s digest mismatch", k_bin_names[i]);
        }
        if (unpack_section(&ctx, bytes, n, sec, i) != TR_CK_OK) return ctx.err_code;
        sec->name = k_bin_names[i];
        out->field_count += sec->field_count;
    }
    if (expect_fields(&ctx, &out->bin_section[0], k_world_globals_fields,
                      k_world_globals_fields_count, "world_globals") != TR_CK_OK)
        return ctx.err_code;
    if (expect_fields(&ctx, &out->bin_section[1], k_generation_globals_fields,
                      k_generation_globals_fields_count, "generation_globals") != TR_CK_OK)
        return ctx.err_code;
    if (expect_fields(&ctx, &out->bin_section[2], k_structures_fields,
                      k_structures_fields_count, "structures") != TR_CK_OK)
        return ctx.err_code;
    if (expect_fields(&ctx, &out->bin_section[3], k_collections_fields,
                      k_collections_fields_count, "collections") != TR_CK_OK)
        return ctx.err_code;
    if (expect_fields(&ctx, &out->bin_section[4], k_work_fields,
                      k_work_fields_count, "work") != TR_CK_OK)
        return ctx.err_code;
    if (expect_fields(&ctx, &out->bin_section[5], k_random_fields,
                      k_random_fields_count, "random") != TR_CK_OK)
        return ctx.err_code;

    {
        const tr_ck_field_t *post = find_field(&out->bin_section[4], "WorldGen._postGenActions.Count");
        if (!post || post->value.kind != TR_CK_KIND_I32)
            return fail(&ctx, TR_CK_ERR_SCHEMA, "WorldGen._postGenActions.Count missing");
        if (post->value.u.i32 != 0)
            return fail(&ctx, TR_CK_ERR_SCHEMA, "WorldGen._postGenActions is unsupported");
    }
    {
        const tr_ck_field_t *mr = find_field(&out->bin_section[5], "Main._rand");
        const tr_ck_field_t *gr = find_field(&out->bin_section[5], "WorldGen._genRand");
        const tr_ck_field_t *gs = find_field(&out->bin_section[5], "WorldGen._genRandSeed");
        const tr_ck_field_t *ls = find_field(&out->bin_section[5], "WorldGen._lastSeed");
        if (!mr || !gr || !gs || !ls)
            return fail(&ctx, TR_CK_ERR_SCHEMA, "random fields missing after name check");
        if (extract_urand(&ctx, &mr->value, &out->main_rand, "Main._rand") != TR_CK_OK)
            return ctx.err_code;
        if (extract_urand(&ctx, &gr->value, &out->gen_rand, "WorldGen._genRand") != TR_CK_OK)
            return ctx.err_code;
        if (gs->value.kind != TR_CK_KIND_I32 || ls->value.kind != TR_CK_KIND_I32)
            return fail(&ctx, TR_CK_ERR_SCHEMA, "random seeds are not i32");
        out->gen_rand_seed = gs->value.u.i32;
        out->last_seed = ls->value.u.i32;
        out->has_rng = 1;
    }

    if (load_tiles(&ctx, out) != TR_CK_OK) {
        tr_checkpoint_release(out);
        return ctx.err_code;
    }

    sha256_init(&root_hash);
    for (i = 0; i < TR_CK_SECTION_COUNT; i++)
        sha256_update(&root_hash, out->section_digest[i], 32);
    sha256_final(&root_hash, root_got);
    if (!digest_eq(root_got, out->root)) {
        tr_checkpoint_release(out);
        return fail(&ctx, TR_CK_ERR_HASH, "semantic root mismatch");
    }
    out->value_count = value_count;
    copy_hex(out->section_hex[0], out->identity.digest_hex);
    return TR_CK_OK;
}

const char *tr_ck_schema_sha256_hex(void)
{
    return TR_CK_SCHEMA_SHA256_HEX;
}

int tr_ck_nested_layouts_ready(void)
{
    return TR_CK_SCHEMA_FORMAT == 2 && k_object_layout_count > 0;
}

const char *tr_ck_nested_layout_blocker(void)
{
    return tr_ck_nested_layouts_ready() ? NULL : "format-2 concrete object layouts are unavailable";
}

/* tr_ck_obj_field_fast: (type_name, name) -> first-match index and the
 * interned name pointer there. A hit needs the same type pointer, the index in
 * range and the very same name pointer at that index: loader objects of one
 * wire type carry the layout's interned names in layout order, so the first
 * match is the same index in all of them. Anything else (objects built with
 * other strings, a cache collision) takes the scan. */
#ifndef TR_CK_FIELD_CACHE
#define TR_CK_FIELD_CACHE 4096 /* power of two; the GPU build keeps a smaller one per world */
#endif
enum { CK_FIELD_CACHE = TR_CK_FIELD_CACHE };
typedef struct {
    const char *type;
    const void *names;
    const char *name;
    const char *interned;
    int32_t idx;
    int32_t n;
} ck_field_slot_t;
/* Process-wide by design: a name-lookup cache checked by name before use. */
static _Thread_local ck_field_slot_t g_ck_field_cache[CK_FIELD_CACHE];

tr_ck_value_t *tr_ck_obj_field_fast(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    uintptr_t h;
    ck_field_slot_t *slot;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name || obj->n <= 0)
        return NULL;
    h = ((uintptr_t)obj->u.object.type_name >> 3) * 0x9E3779B1u ^ ((uintptr_t)name >> 2) * 0x85EBCA77u;
    slot = &g_ck_field_cache[(h ^ (h >> 15)) & (CK_FIELD_CACHE - 1)];
    if (slot->name == name) {
        if (slot->idx >= 0) {
            if (slot->type == obj->u.object.type_name && slot->type
                && slot->idx < obj->n && obj->u.object.names[slot->idx] == slot->interned)
                return &obj->u.object.fields[slot->idx];
        } else if (slot->idx == -1 && slot->names == (const void *)obj->u.object.names
                   && slot->n == obj->n && obj->u.object.names[0] == slot->interned) {
            return NULL;
        }
    }
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0) {
            slot->type = obj->u.object.type_name;
            slot->names = (const void *)obj->u.object.names;
            slot->name = name;
            slot->interned = obj->u.object.names[i];
            slot->idx = i;
            slot->n = obj->n;
            return &obj->u.object.fields[i];
        }
    }
    slot->type = obj->u.object.type_name;
    slot->names = (const void *)obj->u.object.names;
    slot->name = name;
    slot->interned = obj->u.object.names[0];
    slot->idx = -1;
    slot->n = obj->n;
    return NULL;
}

typedef struct {
    const tr_ck_section_t *sec;
    const char *name;
    const char *stored;
    int32_t idx;
} ck_sec_slot_t;
/* Process-wide by design: a section-name lookup cache checked by name. */
static _Thread_local ck_sec_slot_t g_ck_sec_cache[256];

tr_ck_field_t *tr_ck_section_field_fast(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    uintptr_t h;
    ck_sec_slot_t *slot;
    if (!sec || !name)
        return NULL;
    h = ((uintptr_t)sec >> 4) * 0x9E3779B1u ^ ((uintptr_t)name >> 2) * 0x85EBCA77u;
    slot = &g_ck_sec_cache[(h ^ (h >> 13)) & 255u];
    /* A hit also needs no earlier field with that name; the stored pointer at
     * the first-match index is the arena copy, so a reload or reorder of the
     * section misses and rescans. */
    if (slot->sec == sec && slot->name == name && slot->idx < sec->field_count
        && sec->fields[slot->idx].name == slot->stored && slot->stored)
        return &sec->fields[slot->idx];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0) {
            slot->sec = sec;
            slot->name = name;
            slot->stored = sec->fields[i].name;
            slot->idx = i;
            return &sec->fields[i];
        }
    }
    return NULL;
}
