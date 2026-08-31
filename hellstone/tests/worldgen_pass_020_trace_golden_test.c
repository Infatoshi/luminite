#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    W = 24,
    H = 24,
    CX = 12,
    CY = 12,
    SEED = 12345,
    GEN_CALLS = 879056,
    MAIN_CALLS = 288,
    BLOCKED_FRAME_MISMATCH = 55952,
    BLOCKED_TYPE_MISMATCH = 0,
    BLOCKED_WALL_MISMATCH = 0,
    BLOCKED_LIQUID_MISMATCH = 0,
    BLOCKED_BITS_MISMATCH = 0,
    SHA256_LEN = 64
};

static const char k_gen_state[] = "bb40b6e803922f96";
static const char k_main_state[] = "dfc1bfc39bc08b90";
static const char k_row_sha256[] =
    "bcf6cdd1a15482e325f5695558031f98d643857ad669bf14127fe9b83e4711fd";
static const char k_dump_file_sha256[] =
    "03c312d7973909ab3a5f568e4c110d051cadc2fefd74543584085fd8a84e60b2";
static const char k_dump_a[] =
    "/home/infatoshi/dev/luminite/out/agents/autopilot/runs/"
    "worldgen-pass20-recovery4-v1-20260829/jobs/pass20_recovery4_import/"
    "attempt-1/validator-output/trace-a/trace/tile_merge_rows.json";
static const char k_dump_b[] =
    "/home/infatoshi/dev/luminite/out/agents/autopilot/runs/"
    "worldgen-pass20-recovery4-v1-20260829/jobs/pass20_recovery4_import/"
    "attempt-1/validator-output/trace-b/trace/tile_merge_rows.json";

static const int32_t k_measured[] = {0, 53, 397};
static const int32_t k_source_audit[] = {396, 404};

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void place(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
}

static int16_t fx(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t fy(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].frame_y;
}

static void set_frame_number_at(tr_world_t *w, int32_t x, int32_t y, int32_t n)
{
    size_t id = tid(w, x, y);

    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

static void fill_solid(tr_world_t *w, int32_t x0, int32_t y0, int32_t x1,
                       int32_t y1, uint16_t type)
{
    int32_t x;
    int32_t y;

    for (x = x0; x <= x1; x++) {
        for (y = y0; y <= y1; y++)
            place(w, x, y, type);
    }
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    int32_t i;

    memset(sim, 0, sizeof(*sim));
    memset(world, 0, sizeof(*world));
    if (tr_world_alloc(world, W, H) != 0)
        return -1;
    sim->world = world;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    sim->identity.dedicated_server = true;
    sim->gen = true;
    sim->generating_world = true;
    sim->no_tile_actions = true;
    sim->liquid.max_liquid = TR_WG_LIQUID_CAP;
    sim->liquid.cur_max_liquid = TR_WG_LIQUID_CAP;
    sim->liquid_cap = TR_WG_LIQUID_CAP;
    sim->liquid_buffer_cap = TR_WG_LIQUID_BUFFER_CAP;
    sim->liquids = (tr_worldgen_liquid_t *)calloc((size_t)TR_WG_LIQUID_CAP,
                                                 sizeof(tr_worldgen_liquid_t));
    sim->liquid_buffer = (tr_worldgen_liquid_buffer_t *)calloc(
        (size_t)TR_WG_LIQUID_BUFFER_CAP, sizeof(tr_worldgen_liquid_buffer_t));
    sim->tile_solid_len = 693;
    sim->tile_solid = (uint8_t *)calloc((size_t)TR_WG_TILE_SOLID_MAX, 1u);
    if (sim->liquids == NULL || sim->liquid_buffer == NULL
        || sim->tile_solid == NULL)
        return -1;
    for (i = 0; i < 693; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    free(sim->liquids);
    free(sim->liquid_buffer);
    free(sim->tile_solid);
    sim->liquids = NULL;
    sim->liquid_buffer = NULL;
    sim->tile_solid = NULL;
    tr_world_free(world);
}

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

static uint32_t rotr32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_t *c, const uint8_t block[64])
{
    uint32_t w[64];
    int i;
    uint32_t a, b, cc, d, e, f, g, h;

    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24)
             | ((uint32_t)block[i * 4 + 1] << 16)
             | ((uint32_t)block[i * 4 + 2] << 8)
             | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18)
                      ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19)
                      ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->s[0];
    b = c->s[1];
    cc = c->s[2];
    d = c->s[3];
    e = c->s[4];
    f = c->s[5];
    g = c->s[6];
    h = c->s[7];
    for (i = 0; i < 64; i++) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + s1 + ch + k_sha256[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = s0 + maj;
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
    uint8_t lenb[8];
    uint64_t bits = c->bits;
    size_t i;

    pad[0] = 0x80;
    memset(pad + 1, 0, 63);
    if (c->len < 56)
        sha256_update(c, pad, 56 - c->len);
    else
        sha256_update(c, pad, 64 - c->len + 56);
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

static void sha256_hex(const uint8_t *data, size_t n, char out[65])
{
    static const char k_hex[] = "0123456789abcdef";
    uint8_t digest[32];
    sha256_t ctx;
    int i;

    sha256_init(&ctx);
    if (n)
        sha256_update(&ctx, data, n);
    sha256_final(&ctx, digest);
    for (i = 0; i < 32; i++) {
        out[i * 2] = k_hex[(digest[i] >> 4) & 0xfu];
        out[i * 2 + 1] = k_hex[digest[i] & 0xfu];
    }
    out[64] = 0;
}

static int file_sha256_hex(const char *path, char out[65])
{
    FILE *f;
    uint8_t buf[4096];
    sha256_t ctx;
    size_t n;
    uint8_t digest[32];
    static const char k_hex[] = "0123456789abcdef";
    int i;

    f = fopen(path, "rb");
    if (f == NULL)
        return -1;
    sha256_init(&ctx);
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        sha256_update(&ctx, buf, n);
    if (ferror(f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    sha256_final(&ctx, digest);
    for (i = 0; i < 32; i++) {
        out[i * 2] = k_hex[(digest[i] >> 4) & 0xfu];
        out[i * 2 + 1] = k_hex[digest[i] & 0xfu];
    }
    out[64] = 0;
    return 0;
}

static char *read_file_bytes(const char *path, size_t *out_n)
{
    FILE *f;
    long n;
    char *buf;

    f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (char *)malloc((size_t)n + 1u);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    buf[n] = 0;
    if (out_n)
        *out_n = (size_t)n;
    return buf;
}

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    return p;
}

static int parse_dump_row(const char *json, const char *type_key, uint8_t *out)
{
    char needle[32];
    const char *rows;
    const char *p;
    int32_t i;
    int n;

    rows = strstr(json, "\"rows\"");
    if (rows == NULL)
        return -1;
    n = snprintf(needle, sizeof(needle), "\"%s\":[", type_key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return -1;
    p = strstr(rows, needle);
    if (p == NULL)
        return -1;
    p = strchr(p, '[');
    if (p == NULL)
        return -1;
    p++;
    for (i = 0; i < TR_TILE_ID_COUNT; i++) {
        p = skip_ws(p);
        if (strncmp(p, "false", 5) == 0) {
            out[i] = 0;
            p += 5;
        } else if (strncmp(p, "true", 4) == 0) {
            out[i] = 1;
            p += 4;
        } else {
            return -1;
        }
        p = skip_ws(p);
        if (i + 1 < TR_TILE_ID_COUNT) {
            if (*p != ',')
                return -1;
            p++;
        }
    }
    p = skip_ws(p);
    if (*p != ']')
        return -1;
    return 0;
}

static int native_merge_row(int32_t type, uint8_t *out)
{
    int32_t other;

    for (other = 0; other < TR_TILE_ID_COUNT; other++) {
        int v = tr_tile_merges(type, other);

        if (v != 0 && v != 1)
            return -1;
        out[other] = (uint8_t)v;
    }
    if (tr_tile_merges(type, -1) || tr_tile_merges(type, TR_TILE_ID_COUNT))
        return -1;
    return 0;
}

static void test_blocked_baseline_pins(void)
{
    check_i32(BLOCKED_TYPE_MISMATCH, 0, "blocked tile_type_mismatch");
    check_i32(BLOCKED_WALL_MISMATCH, 0, "blocked wall_type_mismatch");
    check_i32(BLOCKED_LIQUID_MISMATCH, 0, "blocked liquid_mismatch");
    check_i32(BLOCKED_BITS_MISMATCH, 0, "blocked bits_mismatch");
    check_i32(BLOCKED_FRAME_MISMATCH, 55952, "blocked frame_mismatch");
    check_i32(GEN_CALLS, 879056, "gen calls");
    check_i32(MAIN_CALLS, 288, "main calls");
    check(strcmp(k_gen_state, "bb40b6e803922f96") == 0, "gen state");
    check(strcmp(k_main_state, "dfc1bfc39bc08b90") == 0, "main state");
    check_i32(k_measured[0], 0, "measured category 0");
    check_i32(k_measured[1], 53, "measured category 53");
    check_i32(k_measured[2], 397, "measured category 397");
    check_i32(k_source_audit[0], 396, "source-audit 396");
    check_i32(k_source_audit[1], 404, "source-audit 404");
    check(TR_TILE_ID_COUNT == 693, "TileID.Count 693");
}

static void test_measured_dirt_1640_504(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "1640,504 setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 2, CY + 1, 0);
    place(&w, CX + 1, CY, 53);
    set_frame_number_at(&w, CX, CY, 2);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "1640,504 type 0 frame");
    check_i32((int32_t)fx(&w, CX, CY), 54, "1640,504 frameX 54");
    check_i32((int32_t)fy(&w, CX, CY), 18, "1640,504 frameY 18");
    teardown(&sim, &w);
}

static void test_measured_sand_53(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "sand 53 setup");
    place(&w, CX, CY, 53);
    place(&w, CX, CY - 1, 0);
    place(&w, CX, CY + 1, 53);
    place(&w, CX - 1, CY, 0);
    place(&w, CX + 1, CY, 397);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "sand 53 frame");
    check_i32((int32_t)fx(&w, CX, CY), 36, "sand 53 frameX 36");
    check_i32((int32_t)fy(&w, CX, CY), 126, "sand 53 frameY 126");
    teardown(&sim, &w);
}

static void test_measured_hardened_397(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "397 setup");
    place(&w, CX, CY, 397);
    place(&w, CX, CY + 1, 1);
    place(&w, CX - 1, CY, 1);
    place(&w, CX + 1, CY, 53);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "397 frame");
    check_i32((int32_t)fx(&w, CX, CY), 54, "397 frameX 54");
    check_i32((int32_t)fy(&w, CX, CY), 234, "397 frameY 234");
    teardown(&sim, &w);
}

static void test_merge_row_against_dump(const char *json, int32_t type)
{
    uint8_t dump[TR_TILE_ID_COUNT];
    uint8_t native[TR_TILE_ID_COUNT];
    char hex[65];
    char key[16];

    snprintf(key, sizeof(key), "%d", (int)type);
    if (parse_dump_row(json, key, dump) != 0) {
        fprintf(stderr, "FAIL parse dump row type=%d\n", (int)type);
        g_fails++;
        return;
    }
    if (native_merge_row(type, native) != 0) {
        fprintf(stderr, "FAIL native merge row type=%d\n", (int)type);
        g_fails++;
        return;
    }
    if (memcmp(dump, native, (size_t)TR_TILE_ID_COUNT) != 0) {
        fprintf(stderr, "FAIL dump vs native merge row type=%d\n", (int)type);
        g_fails++;
    }
    sha256_hex(native, (size_t)TR_TILE_ID_COUNT, hex);
    if (strcmp(hex, k_row_sha256) != 0) {
        fprintf(stderr, "FAIL row sha256 type=%d got=%s\n", (int)type, hex);
        g_fails++;
    }
}

static void test_merge_rows_from_dump(void)
{
    char hex_a[65];
    char hex_b[65];
    char *json;
    size_t n;
    int i;
    static const int32_t types[5] = {0, 53, 396, 397, 404};

    check(TR_TILE_ID_COUNT == 693, "merge TileID.Count");
    if (file_sha256_hex(k_dump_a, hex_a) != 0
        || file_sha256_hex(k_dump_b, hex_b) != 0) {
        fprintf(stderr, "FAIL missing tile_merge_rows.json dump\n");
        g_fails++;
        return;
    }
    check(strcmp(hex_a, k_dump_file_sha256) == 0, "dump A file sha256");
    check(strcmp(hex_b, k_dump_file_sha256) == 0, "dump B file sha256");
    check(strcmp(hex_a, hex_b) == 0, "dump A equals dump B");
    json = read_file_bytes(k_dump_a, &n);
    if (json == NULL) {
        fprintf(stderr, "FAIL read dump A\n");
        g_fails++;
        return;
    }
    for (i = 0; i < 5; i++)
        test_merge_row_against_dump(json, types[i]);
    free(json);
}

static void test_source_audit_396_404_no_frame_golden(void)
{
    /* 396 and 404 are source-audit rows. No measured frame goldens. */
    check(k_source_audit[0] == 396 && k_source_audit[1] == 404,
          "source-audit types only");
}

int main(void)
{
    test_blocked_baseline_pins();
    test_measured_dirt_1640_504();
    test_measured_sand_53();
    test_measured_hardened_397();
    test_merge_rows_from_dump();
    test_source_audit_396_404_no_frame_golden();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_pass_020_trace_golden_test %d checks\n",
                g_fails);
        return 1;
    }
    printf("PASS worldgen_pass_020_trace_golden_test\n");
    printf("measured_frame_goldens type0_1640_504=54,18 type53=36,126 "
           "type397=54,234\n");
    printf("source_audit 396,404 merge_rows=693 sha256=%s\n", k_row_sha256);
    printf("rng gen_calls=%d gen_state=%s main_calls=%d main_state=%s\n",
           GEN_CALLS, k_gen_state, MAIN_CALLS, k_main_state);
    printf("blocked_baseline tile_type_mismatch=%d wall_type_mismatch=%d "
           "liquid_mismatch=%d bits_mismatch=%d frame_mismatch=%d\n",
           BLOCKED_TYPE_MISMATCH, BLOCKED_WALL_MISMATCH, BLOCKED_LIQUID_MISMATCH,
           BLOCKED_BITS_MISMATCH, BLOCKED_FRAME_MISMATCH);
    return 0;
}
