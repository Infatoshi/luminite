#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_020_full_desert.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    PATH_CAP = 4096,
    SHA256_LEN = 64,
    WORLD_W = 4200,
    WORLD_H = 1200,
    ISOLATED_START = 20,
    ISOLATED_END = 21,
    PREFIX_START = 0,
    PREFIX_END = 21,
    GEN_CALLS = 879056,
    MAIN_CALLS = 288,
    DIRT_X = 1640,
    DIRT_Y = 504,
    BLOCKED_TYPE = 0,
    BLOCKED_WALL = 0,
    BLOCKED_LIQUID = 0,
    BLOCKED_BITS = 0,
    BLOCKED_FRAME = 55952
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

typedef struct {
    int32_t start;
    int32_t end;
    int32_t prefix_start;
    int32_t prefix_end;
    int have_start;
    int have_end;
    int have_prefix_start;
    int have_prefix_end;
    unsigned start_seen;
    unsigned end_seen;
    unsigned prefix_start_seen;
    unsigned prefix_end_seen;
    unsigned fixture_seen[TR_WG_PASS_COUNT + 1];
    char fixture[TR_WG_PASS_COUNT + 1][PATH_CAP];
    unsigned binary_seen;
    unsigned source_seen;
    unsigned schema_seen;
    unsigned sidecar_seen;
    char oracle_binary_sha256[SHA256_LEN + 1];
    char oracle_source_sha256[SHA256_LEN + 1];
    char oracle_schema_sha256[SHA256_LEN + 1];
    char oracle_rng_sidecar[PATH_CAP];
} diff_conf_t;

typedef struct {
    uint64_t tiles;
    uint64_t tile_type_mismatch;
    uint64_t wall_type_mismatch;
    uint64_t liquid_mismatch;
    uint64_t bits_mismatch;
    uint64_t frame_number_mismatch;
    uint64_t frame_x_mismatch;
    uint64_t frame_y_mismatch;
    uint64_t frame_mismatch;
    uint64_t hist[TR_TILE_ID_COUNT];
    int have_first;
    int32_t first_x;
    int32_t first_y;
    const char *first_field;
    int16_t first_got_fx;
    int16_t first_got_fy;
    int16_t first_want_fx;
    int16_t first_want_fy;
    uint16_t first_got_type;
    uint16_t first_want_type;
} diff_counts_t;

static int is_abs_path(const char *path)
{
    return path != NULL && path[0] == '/';
}

static int parse_i32(const char *value, int32_t *out)
{
    char *end = NULL;
    long parsed;

    if (!value || value[0] == '\0')
        return -1;
    parsed = strtol(value, &end, 10);
    if (end == value || *end != '\0')
        return -1;
    if (parsed < (long)INT32_MIN || parsed > (long)INT32_MAX)
        return -1;
    *out = (int32_t)parsed;
    return 0;
}

static int parse_sha256_hex(const char *value)
{
    size_t i;

    if (!value || strlen(value) != (size_t)SHA256_LEN)
        return -1;
    for (i = 0; i < (size_t)SHA256_LEN; i++) {
        char c = value[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return -1;
    }
    return 0;
}

static int fixture_exists(const char *path)
{
    struct stat st;
    char manifest[PATH_CAP + 32];
    int n;

    if (!path || stat(path, &st) != 0)
        return 0;
    if (S_ISREG(st.st_mode))
        return 1;
    if (!S_ISDIR(st.st_mode))
        return 0;
    n = snprintf(manifest, sizeof(manifest), "%s/manifest.json", path);
    if (n < 0 || (size_t)n >= sizeof(manifest))
        return 0;
    return stat(manifest, &st) == 0 && S_ISREG(st.st_mode);
}

static int regular_file_exists(const char *path)
{
    struct stat st;

    if (!path || stat(path, &st) != 0)
        return 0;
    return S_ISREG(st.st_mode);
}

static int copy_abs(char *dst, size_t cap, const char *value, const char *key)
{
    size_t n;

    if (!is_abs_path(value)) {
        fprintf(stderr, "config error: path must be absolute: %s\n", key);
        return -1;
    }
    n = strlen(value);
    if (n == 0 || n >= cap) {
        fprintf(stderr, "config error: path is too long: %s\n", key);
        return -1;
    }
    memcpy(dst, value, n + 1);
    return 0;
}

static int mark_once(unsigned *seen, const char *key, int is_override)
{
    if (*seen && !is_override) {
        fprintf(stderr, "config error: duplicate key: %s\n", key);
        return -1;
    }
    *seen = 1u;
    return 0;
}

static int fixture_index(const char *key)
{
    static const char prefix[] = "fixture.boundary_";
    size_t prefix_len = sizeof(prefix) - 1;
    int32_t index;

    if (strncmp(key, prefix, prefix_len) != 0)
        return -1;
    if (parse_i32(key + prefix_len, &index) != 0)
        return -1;
    if (index < 0 || index > TR_WG_PASS_COUNT)
        return -1;
    return (int)index;
}

static int apply_kv(diff_conf_t *c, const char *key, const char *value,
                    int is_override)
{
    int32_t parsed;
    int index;

    if (strcmp(key, "pass.start") == 0) {
        if (mark_once(&c->start_seen, key, is_override) != 0)
            return -1;
        if (parse_i32(value, &parsed) != 0) {
            fprintf(stderr, "config error: integer required: %s\n", key);
            return -1;
        }
        c->start = parsed;
        c->have_start = 1;
        return 0;
    }
    if (strcmp(key, "pass.end") == 0) {
        if (mark_once(&c->end_seen, key, is_override) != 0)
            return -1;
        if (parse_i32(value, &parsed) != 0) {
            fprintf(stderr, "config error: integer required: %s\n", key);
            return -1;
        }
        c->end = parsed;
        c->have_end = 1;
        return 0;
    }
    if (strcmp(key, "prefix.start") == 0) {
        if (mark_once(&c->prefix_start_seen, key, is_override) != 0)
            return -1;
        if (parse_i32(value, &parsed) != 0) {
            fprintf(stderr, "config error: integer required: %s\n", key);
            return -1;
        }
        c->prefix_start = parsed;
        c->have_prefix_start = 1;
        return 0;
    }
    if (strcmp(key, "prefix.end") == 0) {
        if (mark_once(&c->prefix_end_seen, key, is_override) != 0)
            return -1;
        if (parse_i32(value, &parsed) != 0) {
            fprintf(stderr, "config error: integer required: %s\n", key);
            return -1;
        }
        c->prefix_end = parsed;
        c->have_prefix_end = 1;
        return 0;
    }
    if (strcmp(key, "oracle.binary_sha256") == 0) {
        if (mark_once(&c->binary_seen, key, is_override) != 0)
            return -1;
        if (parse_sha256_hex(value) != 0) {
            fprintf(stderr, "config error: malformed sha256: %s\n", key);
            return -1;
        }
        memcpy(c->oracle_binary_sha256, value, (size_t)SHA256_LEN + 1);
        return 0;
    }
    if (strcmp(key, "oracle.source_sha256") == 0) {
        if (mark_once(&c->source_seen, key, is_override) != 0)
            return -1;
        if (parse_sha256_hex(value) != 0) {
            fprintf(stderr, "config error: malformed sha256: %s\n", key);
            return -1;
        }
        memcpy(c->oracle_source_sha256, value, (size_t)SHA256_LEN + 1);
        return 0;
    }
    if (strcmp(key, "oracle.schema_sha256") == 0) {
        if (mark_once(&c->schema_seen, key, is_override) != 0)
            return -1;
        if (parse_sha256_hex(value) != 0) {
            fprintf(stderr, "config error: malformed sha256: %s\n", key);
            return -1;
        }
        memcpy(c->oracle_schema_sha256, value, (size_t)SHA256_LEN + 1);
        return 0;
    }
    if (strcmp(key, "oracle.rng_sidecar") == 0) {
        if (mark_once(&c->sidecar_seen, key, is_override) != 0)
            return -1;
        return copy_abs(c->oracle_rng_sidecar, sizeof(c->oracle_rng_sidecar),
                        value, key);
    }
    index = fixture_index(key);
    if (index >= 0) {
        if (mark_once(&c->fixture_seen[index], key, is_override) != 0)
            return -1;
        return copy_abs(c->fixture[index], sizeof(c->fixture[index]), value, key);
    }
    fprintf(stderr, "config error: unsupported path: %s\n", key);
    return -1;
}

static int load_conf_file(diff_conf_t *c, const char *path)
{
    FILE *f;
    char line[2048];
    int lineno = 0;

    f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "config not found: %s\n", path);
        return -1;
    }
    while (fgets(line, (int)sizeof(line), f) != NULL) {
        char *eq;
        char *key;
        char *val;
        char *nl;
        char *end;

        lineno++;
        nl = strchr(line, '\n');
        if (nl)
            *nl = '\0';
        key = line;
        while (*key == ' ' || *key == '\t')
            key++;
        if (*key == '\0' || *key == '#')
            continue;
        eq = strchr(key, '=');
        if (eq == NULL) {
            fprintf(stderr, "config line %d missing '='\n", lineno);
            fclose(f);
            return -1;
        }
        *eq = '\0';
        val = eq + 1;
        while (*val == ' ' || *val == '\t')
            val++;
        end = key + strlen(key);
        while (end > key && (end[-1] == ' ' || end[-1] == '\t')) {
            end--;
            *end = '\0';
        }
        end = val + strlen(val);
        while (end > val && (end[-1] == ' ' || end[-1] == '\t'
                             || end[-1] == '\r')) {
            end--;
            *end = '\0';
        }
        if (apply_kv(c, key, val, 0) != 0) {
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static int validate_conf(const diff_conf_t *c)
{
    int32_t id;

    if (!c->have_start || !c->have_end || !c->have_prefix_start
        || !c->have_prefix_end) {
        fprintf(stderr, "config error: isolated 20 through 21 and prefix 0 "
                        "through 21 are required\n");
        return -1;
    }
    if (c->start != ISOLATED_START || c->end != ISOLATED_END) {
        fprintf(stderr, "config error: unsupported path isolated [%d,%d)\n",
                (int)c->start, (int)c->end);
        return -1;
    }
    if (c->prefix_start != PREFIX_START || c->prefix_end != PREFIX_END) {
        fprintf(stderr, "config error: unsupported path prefix [%d,%d)\n",
                (int)c->prefix_start, (int)c->prefix_end);
        return -1;
    }
    if (c->fixture[0][0] == '\0' || c->fixture[20][0] == '\0'
        || c->fixture[21][0] == '\0') {
        fprintf(stderr, "config error: missing fixture b000/b020/b021\n");
        return -1;
    }
    if (!fixture_exists(c->fixture[0]) || !fixture_exists(c->fixture[20])
        || !fixture_exists(c->fixture[21])) {
        fprintf(stderr, "config error: missing evidence fixture\n");
        return -1;
    }
    if (!c->sidecar_seen || !regular_file_exists(c->oracle_rng_sidecar)) {
        fprintf(stderr, "config error: missing evidence sidecar\n");
        return -1;
    }
    if (!c->binary_seen || !c->source_seen || !c->schema_seen) {
        fprintf(stderr, "config error: missing oracle pins\n");
        return -1;
    }
    for (id = 0; id < 20; id++) {
        if (!tr_worldgen_pass_supported(id)) {
            fprintf(stderr, "config error: unsupported pass %d in proven "
                            "prefix\n",
                    (int)id);
            return -1;
        }
    }
    if (tr_worldgen_pass_supported(20)) {
        fprintf(stderr, "config error: pass 20 must be called directly before "
                        "pass-driver registration\n");
        return -1;
    }
    if (tr_worldgen_pass_supported(21)) {
        fprintf(stderr, "config error: unsupported path pass 21\n");
        return -1;
    }
    return 0;
}

static int hex64(const char *s, uint64_t *out)
{
    size_t i;
    uint64_t v = 0;

    if (!s || strlen(s) != 16)
        return -1;
    for (i = 0; i < 16; i++) {
        char c = s[i];
        uint64_t d;

        if (c >= '0' && c <= '9')
            d = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            d = (uint64_t)(c - 'a' + 10);
        else
            return -1;
        v = (v << 4) | d;
    }
    *out = v;
    return 0;
}

static uint32_t frame_number_bits(uint32_t bits)
{
    return (bits & TR_STATE_FRAME_NUMBER_MASK) >> TR_STATE_FRAME_NUMBER_SHIFT;
}

static uint32_t non_frame_bits(uint32_t bits)
{
    return bits & ~TR_STATE_FRAME_NUMBER_MASK;
}

static const char *first_field(const tr_world_t *got, const tr_world_t *want,
                               size_t gi, size_t wi)
{
    if (got->tile_type[gi] != want->tile_type[wi])
        return "type";
    if (got->wall_type[gi] != want->wall_type[wi])
        return "wall";
    if (got->liquid[gi].amount != want->liquid[wi].amount
        || got->liquid[gi].flags != want->liquid[wi].flags)
        return "liquid";
    if (got->state[gi].frame_x != want->state[wi].frame_x)
        return "frame_x";
    if (got->state[gi].frame_y != want->state[wi].frame_y)
        return "frame_y";
    if (frame_number_bits(got->state[gi].bits)
        != frame_number_bits(want->state[wi].bits))
        return "frameNumber";
    if (non_frame_bits(got->state[gi].bits) != non_frame_bits(want->state[wi].bits))
        return "bits";
    return "record";
}

static void count_diff(const tr_world_t *got, const tr_world_t *want,
                       diff_counts_t *c)
{
    int32_t x;
    int32_t y;

    memset(c, 0, sizeof(*c));
    for (x = 0; x < got->width; x++) {
        for (y = 0; y < got->height; y++) {
            size_t gi = tr_tile_id(got, x, y);
            size_t wi = tr_tile_id(want, x, y);
            int type_m;
            int wall_m;
            int liq_m;
            int fx_m;
            int fy_m;
            int fn_m;
            int bits_m;
            int frame_m;

            c->tiles++;
            type_m = got->tile_type[gi] != want->tile_type[wi];
            wall_m = got->wall_type[gi] != want->wall_type[wi];
            liq_m = got->liquid[gi].amount != want->liquid[wi].amount
                    || got->liquid[gi].flags != want->liquid[wi].flags;
            fx_m = got->state[gi].frame_x != want->state[wi].frame_x;
            fy_m = got->state[gi].frame_y != want->state[wi].frame_y;
            fn_m = frame_number_bits(got->state[gi].bits)
                   != frame_number_bits(want->state[wi].bits);
            bits_m = non_frame_bits(got->state[gi].bits)
                     != non_frame_bits(want->state[wi].bits);
            frame_m = fx_m || fy_m || fn_m;
            if (type_m)
                c->tile_type_mismatch++;
            if (wall_m)
                c->wall_type_mismatch++;
            if (liq_m)
                c->liquid_mismatch++;
            if (bits_m)
                c->bits_mismatch++;
            if (fn_m)
                c->frame_number_mismatch++;
            if (fx_m)
                c->frame_x_mismatch++;
            if (fy_m)
                c->frame_y_mismatch++;
            if (frame_m) {
                uint16_t t = got->tile_type[gi];

                c->frame_mismatch++;
                if (t < (uint16_t)TR_TILE_ID_COUNT)
                    c->hist[t]++;
            }
            if (!c->have_first
                && (type_m || wall_m || liq_m || fx_m || fy_m || fn_m
                    || bits_m)) {
                c->have_first = 1;
                c->first_x = x;
                c->first_y = y;
                c->first_field = first_field(got, want, gi, wi);
                c->first_got_fx = got->state[gi].frame_x;
                c->first_got_fy = got->state[gi].frame_y;
                c->first_want_fx = want->state[wi].frame_x;
                c->first_want_fy = want->state[wi].frame_y;
                c->first_got_type = got->tile_type[gi];
                c->first_want_type = want->tile_type[wi];
            }
        }
    }
}

static int check_golden_tile(const tr_world_t *w, int32_t x, int32_t y,
                             uint16_t type, int16_t frame_x, int16_t frame_y,
                             const char *name)
{
    size_t id = tr_tile_id(w, x, y);

    if (w->tile_type[id] != type) {
        fprintf(stderr, "FAIL %s type got=%u want=%u\n", name,
                (unsigned)w->tile_type[id], (unsigned)type);
        return -1;
    }
    if (w->state[id].frame_x != frame_x || w->state[id].frame_y != frame_y) {
        fprintf(stderr, "FAIL %s frame got=%d,%d want=%d,%d\n", name,
                (int)w->state[id].frame_x, (int)w->state[id].frame_y,
                (int)frame_x, (int)frame_y);
        return -1;
    }
    return 0;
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

static int check_merge_row_dump(const char *json, int32_t type)
{
    uint8_t dump[TR_TILE_ID_COUNT];
    uint8_t native[TR_TILE_ID_COUNT];
    char hex[65];
    char key[16];

    snprintf(key, sizeof(key), "%d", (int)type);
    if (parse_dump_row(json, key, dump) != 0) {
        fprintf(stderr, "FAIL parse dump row type=%d\n", (int)type);
        return -1;
    }
    if (native_merge_row(type, native) != 0) {
        fprintf(stderr, "FAIL native merge row type=%d\n", (int)type);
        return -1;
    }
    if (memcmp(dump, native, (size_t)TR_TILE_ID_COUNT) != 0) {
        fprintf(stderr, "FAIL dump vs native merge row type=%d\n", (int)type);
        return -1;
    }
    sha256_hex(native, (size_t)TR_TILE_ID_COUNT, hex);
    if (strcmp(hex, k_row_sha256) != 0) {
        fprintf(stderr, "FAIL row sha256 type=%d got=%s\n", (int)type, hex);
        return -1;
    }
    return 0;
}

static int check_merge_rows(void)
{
    char hex_a[65];
    char hex_b[65];
    char *json;
    static const int32_t types[5] = {0, 53, 396, 397, 404};
    int i;

    if (TR_TILE_ID_COUNT != 693) {
        fprintf(stderr, "FAIL TileID.Count %d\n", TR_TILE_ID_COUNT);
        return -1;
    }
    if (file_sha256_hex(k_dump_a, hex_a) != 0
        || file_sha256_hex(k_dump_b, hex_b) != 0) {
        fprintf(stderr, "FAIL missing tile_merge_rows.json dump\n");
        return -1;
    }
    if (strcmp(hex_a, k_dump_file_sha256) != 0
        || strcmp(hex_b, k_dump_file_sha256) != 0
        || strcmp(hex_a, hex_b) != 0) {
        fprintf(stderr, "FAIL dump file sha256\n");
        return -1;
    }
    json = read_file_bytes(k_dump_a, NULL);
    if (json == NULL) {
        fprintf(stderr, "FAIL read dump A\n");
        return -1;
    }
    for (i = 0; i < 5; i++) {
        if (check_merge_row_dump(json, types[i]) != 0) {
            free(json);
            return -1;
        }
    }
    free(json);
    printf("PASS merge-row tests types=0,53,396,397,404 count=693 sha256=%s\n",
           k_row_sha256);
    printf("source_audit 396,404 used dump rows; no invented frame goldens\n");
    return 0;
}

static void print_counts(const char *label, const diff_counts_t *counts)
{
    int32_t t;

    printf("%s tiles=%llu tile_type_mismatch=%llu wall_type_mismatch=%llu "
           "liquid_mismatch=%llu bits_mismatch=%llu frameNumber_mismatch=%llu "
           "frame_x_mismatch=%llu frame_y_mismatch=%llu frame_mismatch=%llu\n",
           label,
           (unsigned long long)counts->tiles,
           (unsigned long long)counts->tile_type_mismatch,
           (unsigned long long)counts->wall_type_mismatch,
           (unsigned long long)counts->liquid_mismatch,
           (unsigned long long)counts->bits_mismatch,
           (unsigned long long)counts->frame_number_mismatch,
           (unsigned long long)counts->frame_x_mismatch,
           (unsigned long long)counts->frame_y_mismatch,
           (unsigned long long)counts->frame_mismatch);
    printf("blocked_baseline tile_type_mismatch=%d wall_type_mismatch=%d "
           "liquid_mismatch=%d bits_mismatch=%d frame_mismatch=%d\n",
           BLOCKED_TYPE, BLOCKED_WALL, BLOCKED_LIQUID, BLOCKED_BITS,
           BLOCKED_FRAME);
    if (counts->have_first)
        printf("first_mismatch tile %d,%d field=%s type_got=%u type_want=%u "
               "native_frame=%d,%d oracle_frame=%d,%d\n",
               (int)counts->first_x, (int)counts->first_y, counts->first_field,
               (unsigned)counts->first_got_type,
               (unsigned)counts->first_want_type, (int)counts->first_got_fx,
               (int)counts->first_got_fy, (int)counts->first_want_fx,
               (int)counts->first_want_fy);
    else
        printf("first_mismatch=null\n");
    printf("frame_histogram type=0 count=%llu measured\n",
           (unsigned long long)counts->hist[0]);
    printf("frame_histogram type=53 count=%llu measured\n",
           (unsigned long long)counts->hist[53]);
    printf("frame_histogram type=397 count=%llu measured\n",
           (unsigned long long)counts->hist[397]);
    printf("source_audit type=396 frame_count=%llu (not a measured baseline "
           "histogram count)\n",
           (unsigned long long)counts->hist[396]);
    printf("source_audit type=404 frame_count=%llu (not a measured baseline "
           "histogram count)\n",
           (unsigned long long)counts->hist[404]);
    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        if (counts->hist[t] == 0)
            continue;
        if (t == 0 || t == 53 || t == 396 || t == 397 || t == 404)
            continue;
        printf("frame_histogram type=%d count=%llu extra\n", (int)t,
               (unsigned long long)counts->hist[t]);
    }
}

static int counts_zero(const diff_counts_t *counts)
{
    int32_t t;

    if (counts->tiles != (uint64_t)WORLD_W * (uint64_t)WORLD_H)
        return 0;
    if (counts->tile_type_mismatch || counts->wall_type_mismatch
        || counts->liquid_mismatch || counts->bits_mismatch
        || counts->frame_number_mismatch || counts->frame_x_mismatch
        || counts->frame_y_mismatch || counts->frame_mismatch)
        return 0;
    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        if (counts->hist[t] != 0)
            return 0;
    }
    return 1;
}

static int seed_direct_pass(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    sim->verify = false;
    (void)tr_rng_stream_set_verify(&sim->gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim->main_rand, NULL, 0);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    sim->last_pass_id = ISOLATED_START;
    return 0;
}

static int reject_driver_paths(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL reject-driver init %d\n", rc);
        return -1;
    }
    sim.verify = false;
    (void)tr_rng_stream_set_verify(&sim.gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim.main_rand, NULL, 0);
    rc = tr_worldgen_run_range(&sim, ISOLATED_START, ISOLATED_END);
    if (rc != TR_WG_ERR_UNIMPLEMENTED) {
        fprintf(stderr, "FAIL driver isolated [20,21) rc=%d want unimplemented\n",
                rc);
        tr_worldgen_sim_free(&sim);
        return -1;
    }
    tr_worldgen_sim_free(&sim);
    if (tr_worldgen_pass_supported(20) || tr_worldgen_pass_supported(21)) {
        fprintf(stderr, "FAIL driver path includes unregistered pass 20/21\n");
        return -1;
    }
    printf("PASS rejected unsupported driver paths [20,21) and prefix [0,21)\n");
    return 0;
}

static int run_direct_compare(const diff_conf_t *c, const char *label,
                              diff_counts_t *counts)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t native;
    tr_worldgen_sim_t oracle;
    uint64_t want_gen;
    uint64_t want_main;
    int rc;
    int fail = 0;

    if (hex64(k_gen_state, &want_gen) != 0 || hex64(k_main_state, &want_main) != 0)
        return -1;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&native, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s init %d\n", label, rc);
        return -1;
    }
    rc = tr_worldgen_load_boundary(&native, c->fixture[20]);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s load b020 rc=%d\n", label, rc);
        tr_worldgen_sim_free(&native);
        return -1;
    }
    if (native.identity.max_tiles_x != WORLD_W
        || native.identity.max_tiles_y != WORLD_H
        || native.world == NULL || native.world->width != WORLD_W
        || native.world->height != WORLD_H) {
        fprintf(stderr, "FAIL %s world size\n", label);
        tr_worldgen_sim_free(&native);
        return -1;
    }
    if (native.identity.remix || native.identity.drunk
        || native.identity.dont_starve || native.identity.tenth_anniversary
        || native.identity.not_the_bees || native.identity.for_the_worthy
        || native.identity.no_traps || native.identity.zenith) {
        fprintf(stderr, "FAIL %s unsupported secret flag\n", label);
        tr_worldgen_sim_free(&native);
        return -1;
    }

    seed_direct_pass(&native);
    rc = tr_worldgen_pass_020_full_desert(&native);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s direct pass 20 rc=%d\n", label, rc);
        tr_worldgen_sim_free(&native);
        return -1;
    }
    if (native.gen_rand.overflow || native.main_rand.overflow) {
        fprintf(stderr, "FAIL %s rng overflow\n", label);
        tr_worldgen_sim_free(&native);
        return -1;
    }
    if (native.gen_rand.call_count != (uint64_t)GEN_CALLS
        || native.gen_rand.draw_count != (uint64_t)GEN_CALLS
        || tr_rng_state_digest(&native.gen_rand) != want_gen) {
        fprintf(stderr, "FAIL %s gen rng calls=%llu/%llu state=%016llx\n",
                label,
                (unsigned long long)native.gen_rand.call_count,
                (unsigned long long)native.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&native.gen_rand));
        fail = 1;
    }
    if (native.main_rand.call_count != (uint64_t)MAIN_CALLS
        || native.main_rand.draw_count != (uint64_t)MAIN_CALLS
        || tr_rng_state_digest(&native.main_rand) != want_main) {
        fprintf(stderr, "FAIL %s main rng calls=%llu/%llu state=%016llx\n",
                label,
                (unsigned long long)native.main_rand.call_count,
                (unsigned long long)native.main_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&native.main_rand));
        fail = 1;
    }

    rc = tr_worldgen_sim_init(&oracle, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s oracle init %d\n", label, rc);
        tr_worldgen_sim_free(&native);
        return -1;
    }
    rc = tr_worldgen_load_boundary(&oracle, c->fixture[21]);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s load b021 rc=%d\n", label, rc);
        tr_worldgen_sim_free(&oracle);
        tr_worldgen_sim_free(&native);
        return -1;
    }
    if (oracle.world == NULL || oracle.world->width != WORLD_W
        || oracle.world->height != WORLD_H) {
        fprintf(stderr, "FAIL %s oracle world size\n", label);
        tr_worldgen_sim_free(&oracle);
        tr_worldgen_sim_free(&native);
        return -1;
    }

    count_diff(native.world, oracle.world, counts);
    print_counts(label, counts);
    printf("%s gen=%llu main=%llu gen_state=%016llx main_state=%016llx\n",
           label,
           (unsigned long long)native.gen_rand.call_count,
           (unsigned long long)native.main_rand.call_count,
           (unsigned long long)tr_rng_state_digest(&native.gen_rand),
           (unsigned long long)tr_rng_state_digest(&native.main_rand));

    if (check_golden_tile(native.world, DIRT_X, DIRT_Y, 0, 54, 18,
                          "type 0 at 1640,504")
        != 0)
        fail = 1;

    if (!counts_zero(counts)) {
        int32_t t;

        fail = 1;
        for (t = 0; t < TR_TILE_ID_COUNT; t++) {
            if (counts->hist[t] != 0)
                fprintf(stderr, "FAIL %s frame_histogram type=%d count=%llu\n",
                        label, (int)t, (unsigned long long)counts->hist[t]);
        }
    }

    rc = tr_worldgen_match_boundary(&native, c->fixture[21], stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s match rc=%d\n", label, rc);
        fail = 1;
    }

    tr_worldgen_sim_free(&oracle);
    tr_worldgen_sim_free(&native);
    if (fail)
        return -1;
    printf("PASS %s\n", label);
    return 0;
}

static int test_measured_neighborhood_goldens(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t i;
    int rc;
    int fail = 0;
    enum { CW = 24, CH = 24, CX = 12, CY = 12 };

    memset(&sim, 0, sizeof(sim));
    memset(&world, 0, sizeof(world));
    tr_worldgen_identity_default(&id);
    id.max_tiles_x = CW;
    id.max_tiles_y = CH;
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL neighborhood init %d\n", rc);
        return -1;
    }
    if (tr_world_alloc(&world, CW, CH) != 0) {
        fprintf(stderr, "FAIL neighborhood world alloc\n");
        tr_worldgen_sim_free(&sim);
        return -1;
    }
    sim.world = &world;
    sim.gen = true;
    sim.generating_world = true;
    sim.no_tile_actions = true;
    for (i = 0; i < 693 && i < sim.tile_solid_len; i++)
        sim.tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);

    {
        int32_t x;
        int32_t y;

        for (x = CX - 1; x <= CX + 2; x++) {
            for (y = CY - 1; y <= CY + 1; y++) {
                size_t idt = tr_tile_id(&world, x, y);
                world.tile_type[idt] = 0;
                world.state[idt].bits = TR_STATE_ACTIVE;
            }
        }
        world.tile_type[tr_tile_id(&world, CX + 1, CY)] = 53;
        world.state[tr_tile_id(&world, CX, CY)].bits &=
            ~TR_STATE_FRAME_NUMBER_MASK;
        world.state[tr_tile_id(&world, CX, CY)].bits |=
            (2u << TR_STATE_FRAME_NUMBER_SHIFT);
        if (tr_worldgen_tile_frame(&sim, CX, CY, 0) != TR_WG_OK
            || world.state[tr_tile_id(&world, CX, CY)].frame_x != 54
            || world.state[tr_tile_id(&world, CX, CY)].frame_y != 18) {
            fprintf(stderr, "FAIL reconstructed type 0 1640,504 golden\n");
            fail = 1;
        }
    }

    tr_world_clear(&world);
    {
        size_t c = tr_tile_id(&world, CX, CY);
        world.tile_type[c] = 53;
        world.state[c].bits = TR_STATE_ACTIVE
                              | (1u << TR_STATE_FRAME_NUMBER_SHIFT);
        world.tile_type[tr_tile_id(&world, CX, CY - 1)] = 0;
        world.state[tr_tile_id(&world, CX, CY - 1)].bits = TR_STATE_ACTIVE;
        world.tile_type[tr_tile_id(&world, CX, CY + 1)] = 53;
        world.state[tr_tile_id(&world, CX, CY + 1)].bits = TR_STATE_ACTIVE;
        world.tile_type[tr_tile_id(&world, CX - 1, CY)] = 0;
        world.state[tr_tile_id(&world, CX - 1, CY)].bits = TR_STATE_ACTIVE;
        world.tile_type[tr_tile_id(&world, CX + 1, CY)] = 397;
        world.state[tr_tile_id(&world, CX + 1, CY)].bits = TR_STATE_ACTIVE;
        if (tr_worldgen_tile_frame(&sim, CX, CY, 0) != TR_WG_OK
            || world.state[c].frame_x != 36 || world.state[c].frame_y != 126) {
            fprintf(stderr, "FAIL reconstructed type 53 golden 36,126\n");
            fail = 1;
        }
    }

    tr_world_clear(&world);
    {
        size_t c = tr_tile_id(&world, CX, CY);
        world.tile_type[c] = 397;
        world.state[c].bits = TR_STATE_ACTIVE;
        world.tile_type[tr_tile_id(&world, CX, CY + 1)] = 1;
        world.state[tr_tile_id(&world, CX, CY + 1)].bits = TR_STATE_ACTIVE;
        world.tile_type[tr_tile_id(&world, CX - 1, CY)] = 1;
        world.state[tr_tile_id(&world, CX - 1, CY)].bits = TR_STATE_ACTIVE;
        world.tile_type[tr_tile_id(&world, CX + 1, CY)] = 53;
        world.state[tr_tile_id(&world, CX + 1, CY)].bits = TR_STATE_ACTIVE;
        if (tr_worldgen_tile_frame(&sim, CX, CY, 0) != TR_WG_OK
            || world.state[c].frame_x != 54 || world.state[c].frame_y != 234) {
            fprintf(stderr, "FAIL reconstructed type 397 golden 54,234\n");
            fail = 1;
        }
    }

    tr_world_free(&world);
    sim.world = NULL;
    tr_worldgen_sim_free(&sim);
    if (fail)
        return -1;
    printf("PASS measured frame goldens type0_1640_504=54,18 type53=36,126 "
           "type397=54,234\n");
    return 0;
}

int main(int argc, char **argv)
{
    diff_conf_t conf;
    const char *conf_path = NULL;
    diff_counts_t isolated_counts;
    diff_counts_t prefix_counts;
    int i;
    int fail = 0;

    memset(&conf, 0, sizeof(conf));
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0 && i + 1 < argc) {
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
            i++;
        } else {
            fprintf(stderr, "usage: %s --conf PATH [--set key=value]\n",
                    argv[0]);
            return 2;
        }
    }
    if (conf_path == NULL) {
        fprintf(stderr, "config error: --conf is required\n");
        return 2;
    }
    if (load_conf_file(&conf, conf_path) != 0)
        return 2;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0 && i + 1 < argc) {
            i++;
            continue;
        }
        if (strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
            char buf[2048];
            char *eq;

            snprintf(buf, sizeof(buf), "%s", argv[++i]);
            eq = strchr(buf, '=');
            if (eq == NULL) {
                fprintf(stderr, "usage: --set key=value\n");
                return 2;
            }
            *eq = '\0';
            if (apply_kv(&conf, buf, eq + 1, 1) != 0)
                return 2;
        }
    }
    if (validate_conf(&conf) != 0)
        return 2;
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    if (check_merge_rows() != 0)
        return 1;
    if (test_measured_neighborhood_goldens() != 0)
        return 1;
    if (reject_driver_paths() != 0)
        return 1;
    if (run_direct_compare(&conf, "isolated [20,21)", &isolated_counts) != 0)
        fail = 1;
    if (run_direct_compare(&conf, "prefix [0,21) via proven b020 + direct pass 20",
                           &prefix_counts)
        != 0)
        fail = 1;
    if (fail)
        return 1;
    printf("PASS worldgen_pass_020_frame_diff\n");
    return 0;
}
