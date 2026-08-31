#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_017_grass.h"

#define B017 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b017"
#define B018 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b018"
#define SIDECAR \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p017.json"

#define ORACLE_BINARY \
    "7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f"
#define ORACLE_SOURCE \
    "881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95"
#define ORACLE_SCHEMA \
    "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420"

enum {
    SITE_P17_X_MID = 1700,
    SITE_P17_Y_MID = 1701,
    SITE_P17_X_LOW = 1702,
    SITE_P17_Y_LOW = 1703,
    TR_TILE_DIRT = 0,
    TR_TILE_GRASS = 2,
    TR_TILE_STONE = 1,
    UNIT_CALL_CAP = 65536,
    SIDECAR_BLOCK_CAP = 16,
    RNG_BLOCK_CAP = 16
};

/*
 * Independent C# UnifiedRandom literals for seed 12345 / 0. These are not
 * filled from tr_rng_next_range, tr_urand_next_range, or tr_random_next_range.
 * random_large_range owns the two-sample algorithm.
 *
 * seed 12345, 20-wide unit world:
 *   Next(1, 19) -> 2 (one InternalSample)
 *   Next(INT32_MIN, 16) -> -1149075016 (two InternalSamples)
 *   Next(-1, 16) after that X -> 0 (one InternalSample)
 * seed 0, 20-wide:
 *   Next(1, 19) -> 14, Next(-1, 16) -> 12
 */
static const int32_t k_cs_seed = 12345;
static const int32_t k_cs_x_mid = 2;
static const int32_t k_cs_y_mid_large = -1149075016;
static const int32_t k_cs_y_mid_neg1 = 0;
static const int32_t k_cs_seed0 = 0;
static const int32_t k_cs_seed0_x_mid = 14;
static const int32_t k_cs_seed0_y_mid = 12;
static const int32_t k_cs_pin_calls = 2;
static const int32_t k_cs_pin_draws = 3;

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

static void check_u64(uint64_t got, uint64_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%llu want=%llu\n", name,
                (unsigned long long)got, (unsigned long long)want);
        g_fails++;
    }
}

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_calls=%llu main_calls=%llu "
           "gen_state=%016llx main_state=%016llx gen_oracle=%016llx "
           "main_oracle=%016llx gen_transcript=%016llx main_transcript=%016llx "
           "overflow=%d\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)sim->gen_rand.call_count,
           (unsigned long long)sim->main_rand.call_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.oracle_digest,
           (unsigned long long)sim->main_rand.oracle_digest,
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           sim->gen_rand.overflow || sim->main_rand.overflow);
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    if (sim->verify) {
        (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls,
                                       TR_WG_RNG_CALL_CAP);
        (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls,
                                       TR_WG_RNG_CALL_CAP);
    }
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static uint32_t count_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint64_t i;
    uint32_t n = 0;
    uint64_t cap = s->call_count;

    if (s->calls == NULL)
        return 0;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site)
            n++;
    }
    return n;
}

static const tr_rng_call_t *first_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint64_t i;
    uint64_t cap = s->call_count;

    if (s->calls == NULL)
        return NULL;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site)
            return &s->calls[i];
    }
    return NULL;
}

static void fill(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = type;
            if (active)
                w->state[id].bits |= TR_STATE_ACTIVE;
            else
                w->state[id].bits &= ~TR_STATE_ACTIVE;
        }
    }
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int32_t count_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tr_tile_id(w, x, y)] == type)
                n++;
        }
    }
    return n;
}

static int grass_has_dirt_neighbor(const tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);
            if (w->tile_type[id] != (uint16_t)TR_TILE_GRASS)
                continue;
            if (x > 0
                && w->tile_type[tr_tile_id(w, x - 1, y)]
                    == (uint16_t)TR_TILE_DIRT)
                return 1;
            if (x + 1 < w->width
                && w->tile_type[tr_tile_id(w, x + 1, y)]
                    == (uint16_t)TR_TILE_DIRT)
                return 1;
            if (y > 0
                && w->tile_type[tr_tile_id(w, x, y - 1)]
                    == (uint16_t)TR_TILE_DIRT)
                return 1;
            if (y + 1 < w->height
                && w->tile_type[tr_tile_id(w, x, y + 1)]
                    == (uint16_t)TR_TILE_DIRT)
                return 1;
        }
    }
    return 0;
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                       int32_t height, int32_t seed, tr_rng_call_t *calls)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 12.0;
    sim->main_rock_layer = 24.0;
    sim->gen_world_surface = 12.0;
    sim->gen_world_surface_low = 8.0;
    sim->gen_world_surface_high = 16.0;
    sim->gen_rock_layer = 24.0;
    sim->gen_rock_layer_low = 20.0;
    sim->gen_rock_layer_high = 28.0;
    sim->water_line = 30;
    sim->lava_line = 50;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill(w, (uint16_t)TR_TILE_DIRT, 1);
    {
        int32_t x;
        for (x = 0; x < width; x++)
            set_tile(w, x, 0, (uint16_t)TR_TILE_DIRT, 0);
    }
}

typedef struct {
    char tiles[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
} snap_t;

static void take_snap(const tr_worldgen_sim_t *sim, snap_t *s)
{
    memset(s, 0, sizeof(*s));
    if (sim->world != NULL)
        tr_world_hash(sim->world, s->tiles);
    s->gen_draws = sim->gen_rand.draw_count;
    s->main_draws = sim->main_rand.draw_count;
    s->gen_state = tr_rng_state_digest(&sim->gen_rand);
    s->main_state = tr_rng_state_digest(&sim->main_rand);
    s->gen_digest = sim->gen_rand.digest;
    s->main_digest = sim->main_rand.digest;
}

static int snap_eq(const snap_t *a, const snap_t *b)
{
    return memcmp(a->tiles, b->tiles, 16) == 0
        && a->gen_draws == b->gen_draws
        && a->main_draws == b->main_draws
        && a->gen_state == b->gen_state
        && a->main_state == b->main_state
        && a->gen_digest == b->gen_digest
        && a->main_digest == b->main_digest;
}

static int32_t wrap_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static void expect_range(const tr_rng_stream_t *s, uint32_t site, uint8_t op,
                         int32_t a0, int32_t a1, const char *name)
{
    const tr_rng_call_t *c = first_site(s, site);

    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32((int32_t)c->op, (int32_t)op, name);
    check_i32(c->arg0, a0, name);
    check_i32(c->arg1, a1, name);
}

static const tr_rng_call_t *nth_call(const tr_rng_stream_t *s, uint64_t i)
{
    if (s == NULL || s->calls == NULL)
        return NULL;
    if (i >= s->call_count || i >= s->call_cap)
        return NULL;
    return &s->calls[i];
}

static void expect_nth_range(const tr_rng_stream_t *s, uint64_t i, uint32_t site,
                             int32_t a0, int32_t a1, const char *name)
{
    const tr_rng_call_t *c = nth_call(s, i);

    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32((int32_t)c->site, (int32_t)site, name);
    check_i32((int32_t)c->op, (int32_t)TR_RNG_OP_NEXT_RANGE, name);
    check_i32(c->arg0, a0, name);
    check_i32(c->arg1, a1, name);
}

static char *read_file(const char *path, size_t *out_n)
{
    FILE *f;
    char *buf;
    long n;

    f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    n = ftell(f);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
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
    buf[n] = '\0';
    if (out_n != NULL)
        *out_n = (size_t)n;
    return buf;
}

static int file_has(const char *path, const char *needle)
{
    char *buf;
    int ok;

    buf = read_file(path, NULL);
    if (buf == NULL)
        return 0;
    ok = strstr(buf, needle) != NULL;
    free(buf);
    return ok;
}

static const char *skip_ws(const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')
        s++;
    return s;
}

static int parse_u64(const char *s, const char **end, uint64_t *out)
{
    char *e = NULL;
    unsigned long long v;

    s = skip_ws(s);
    if (*s < '0' || *s > '9')
        return 0;
    v = strtoull(s, &e, 10);
    if (e == s)
        return 0;
    *out = (uint64_t)v;
    *end = e;
    return 1;
}

static int parse_hex16(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    s = skip_ws(s);
    if (*s == '"')
        s++;
    for (i = 0; i < 16; i++) {
        char c = s[i];
        uint64_t nibble;

        if (c >= '0' && c <= '9')
            nibble = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nibble = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            nibble = (uint64_t)(c - 'A' + 10);
        else
            return 0;
        v = (v << 4) | nibble;
    }
    *out = v;
    return 1;
}

static const char *find_key(const char *s, const char *key)
{
    char pat[64];
    int n;

    n = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (n < 0 || n >= (int)sizeof(pat))
        return NULL;
    s = strstr(s, pat);
    if (s == NULL)
        return NULL;
    s += (size_t)n;
    s = skip_ws(s);
    if (*s != ':')
        return NULL;
    return skip_ws(s + 1);
}

typedef struct {
    int schema_version;
    int32_t pass_id;
    uint64_t block_calls;
    uint64_t gen_calls;
    uint64_t gen_draws;
    uint64_t gen_digest;
    uint64_t gen_state;
    uint64_t main_calls;
    uint64_t main_draws;
    uint64_t main_digest;
    uint64_t main_state;
    size_t gen_block_n;
    uint64_t gen_block_calls[SIDECAR_BLOCK_CAP];
    uint64_t gen_block_digest[SIDECAR_BLOCK_CAP];
    size_t main_block_n;
} sidecar_t;

static int parse_blocks(const char *s, uint64_t *calls, uint64_t *digests,
                        size_t cap, size_t *n_out)
{
    size_t n = 0;

    s = skip_ws(s);
    if (*s != '[')
        return 0;
    s++;
    s = skip_ws(s);
    if (*s == ']') {
        *n_out = 0;
        return 1;
    }
    while (*s != '\0') {
        const char *p;
        uint64_t c = 0;
        uint64_t d = 0;

        s = skip_ws(s);
        if (*s != '{')
            return 0;
        p = find_key(s, "calls");
        if (p == NULL || !parse_u64(p, &p, &c))
            return 0;
        p = find_key(s, "digest");
        if (p == NULL || !parse_hex16(p, &d))
            return 0;
        if (n >= cap)
            return 0;
        calls[n] = c;
        digests[n] = d;
        n++;
        s = strchr(s, '}');
        if (s == NULL)
            return 0;
        s++;
        s = skip_ws(s);
        if (*s == ',') {
            s++;
            continue;
        }
        if (*s == ']') {
            *n_out = n;
            return 1;
        }
        return 0;
    }
    return 0;
}

static int load_sidecar(const char *path, sidecar_t *out)
{
    char *buf;
    const char *s;
    const char *gen;
    const char *main;
    const char *p;
    uint64_t u = 0;

    memset(out, 0, sizeof(*out));
    buf = read_file(path, NULL);
    if (buf == NULL)
        return 0;
    s = buf;
    p = find_key(s, "schema_version");
    if (p == NULL || !parse_u64(p, &p, &u) || u != 1u) {
        free(buf);
        return 0;
    }
    out->schema_version = 1;
    p = find_key(s, "pass_id");
    if (p == NULL || !parse_u64(p, &p, &u)) {
        free(buf);
        return 0;
    }
    out->pass_id = (int32_t)u;
    p = find_key(s, "block_calls");
    if (p == NULL || !parse_u64(p, &p, &out->block_calls)) {
        free(buf);
        return 0;
    }
    gen = find_key(s, "gen");
    main = find_key(s, "main");
    if (gen == NULL || main == NULL) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "calls");
    if (p == NULL || !parse_u64(p, &p, &out->gen_calls)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "draws");
    if (p == NULL || !parse_u64(p, &p, &out->gen_draws)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "digest");
    if (p == NULL || !parse_hex16(p, &out->gen_digest)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "state");
    if (p == NULL || !parse_hex16(p, &out->gen_state)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "blocks");
    if (p == NULL
        || !parse_blocks(p, out->gen_block_calls, out->gen_block_digest,
                         SIDECAR_BLOCK_CAP, &out->gen_block_n)) {
        free(buf);
        return 0;
    }
    p = find_key(main, "calls");
    if (p == NULL || !parse_u64(p, &p, &out->main_calls)) {
        free(buf);
        return 0;
    }
    p = find_key(main, "draws");
    if (p == NULL || !parse_u64(p, &p, &out->main_draws)) {
        free(buf);
        return 0;
    }
    p = find_key(main, "digest");
    if (p == NULL || !parse_hex16(p, &out->main_digest)) {
        free(buf);
        return 0;
    }
    p = find_key(main, "state");
    if (p == NULL || !parse_hex16(p, &out->main_state)) {
        free(buf);
        return 0;
    }
    p = find_key(main, "blocks");
    if (p != NULL) {
        uint64_t dummy_c[SIDECAR_BLOCK_CAP];
        uint64_t dummy_d[SIDECAR_BLOCK_CAP];

        if (!parse_blocks(p, dummy_c, dummy_d, SIDECAR_BLOCK_CAP,
                          &out->main_block_n)) {
            free(buf);
            return 0;
        }
    }
    free(buf);
    return 1;
}

static int compare_stream_blocks(const tr_rng_stream_t *s, const uint64_t *calls,
                                 const uint64_t *digests, size_t n,
                                 const char *tag)
{
    size_t native_n = s->block_count;
    size_t i;

    if (s->current_block_calls != 0)
        native_n++;
    if (native_n != n) {
        fprintf(stderr, "FAIL %s block count got=%zu want=%zu\n", tag, native_n,
                n);
        return 0;
    }
    for (i = 0; i < s->block_count; i++) {
        if (s->blocks[i].calls != calls[i] || s->blocks[i].digest != digests[i]) {
            fprintf(stderr,
                    "FAIL %s block %zu got=%llu:%016llx want=%llu:%016llx\n",
                    tag, i, (unsigned long long)s->blocks[i].calls,
                    (unsigned long long)s->blocks[i].digest,
                    (unsigned long long)calls[i],
                    (unsigned long long)digests[i]);
            return 0;
        }
    }
    if (s->current_block_calls != 0) {
        if (s->current_block_calls != calls[n - 1]
            || s->block_digest != digests[n - 1]) {
            fprintf(stderr,
                    "FAIL %s partial block got=%llu:%016llx want=%llu:%016llx\n",
                    tag, (unsigned long long)s->current_block_calls,
                    (unsigned long long)s->block_digest,
                    (unsigned long long)calls[n - 1],
                    (unsigned long long)digests[n - 1]);
            return 0;
        }
    }
    return 1;
}

static void test_counts(void)
{
    int32_t area = wrap_mul(4200, 1200);
    double classic = (double)area * 0.002;
    double unit = (double)wrap_mul(20, 20) * 0.002;
    double frac = (double)wrap_mul(51, 31) * 0.002;

    check_i32(area, 5040000, "classic area 4200*1200");
    check(classic > 10079.5 && classic < 10080.5,
          "classic (maxX*maxY)*0.002 near 10080");
    check(unit > 0.0 && unit < 1.0, "20x20 count in (0,1) so one iteration");
    check(frac > 3.0 && frac < 4.0, "51x31 count in (3,4)");
    check_i32(tr_f64_to_i32(12.9), 12, "worldSurfaceLow trunc");
    check_i32(tr_f64_to_i32(16.7), 16, "worldSurfaceHigh trunc");
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    check(tr_worldgen_pass_grass(NULL) == TR_WG_ERR_INVAL, "grass null");

    setup_unit(&sim, &w, 20, 20, 12345, calls);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_INVAL, "grass null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws,
              "grass null liquid no rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "grass null liquid atomic");
    tr_world_free(&w);

    /* Next(1, maxX-1) throws with no prior draws when maxX-1 < 1. */
    setup_unit(&sim, &w, 1, 20, 12345, calls);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE,
          "grass Next(1, 0) throws");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "grass Next(1, 0) no draws or writes");
    check_u64(sim.gen_rand.call_count, 0, "grass Next(1, 0) call_count");
    tr_world_free(&w);
}

static void expect_call_result(const tr_rng_stream_t *s, uint64_t i,
                               int32_t want, const char *name)
{
    const tr_rng_call_t *c = nth_call(s, i);

    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32(c->result_i32, want, name);
}

static void test_range_throw_points(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    size_t id;

    /*
     * Invalid mid-Y: Next(worldSurfaceLow, worldSurfaceHigh) throws after
     * the first X draw. No Y_MID, no X_LOW, no writes.
     * seed 12345 Next(1, 19) result is the independent C# literal 2.
     */
    setup_unit(&sim, &w, 20, 20, k_cs_seed, calls);
    sim.gen_world_surface_low = 16.0;
    sim.gen_world_surface_high = 8.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE,
          "grass mid y min > max");
    take_snap(&sim, &after);
    check(memcmp(before.tiles, after.tiles, 16) == 0,
          "grass mid y throw: no prior writes");
    check_u64(sim.gen_rand.call_count, 1, "grass mid y throw call_count");
    check_u64(sim.gen_rand.draw_count, 1, "grass mid y throw draw_count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 1,
              "grass mid y throw X_MID");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 0,
              "grass mid y throw no Y_MID");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 0,
              "grass mid y throw no X_LOW");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 0,
              "grass mid y throw no Y_LOW");
    expect_nth_range(&sim.gen_rand, 0, SITE_P17_X_MID, 1, 19,
                     "grass mid y throw call 0 is Next(1, maxX-1)");
    expect_call_result(&sim.gen_rand, 0, k_cs_x_mid,
                       "grass mid y throw X_MID result");
    check_u64(sim.main_rand.draw_count, 0, "grass mid y throw main unused");
    tr_world_free(&w);

    /*
     * Invalid low-Y: Next(0, worldSurfaceLow) throws. Oracle consumes
     * X_MID, Y_MID, places the mid candidate, then X_LOW, then throws.
     * Independent literals: seed 0 / 20-wide X_MID=14, Y_MID=12.
     */
    setup_unit(&sim, &w, 20, 20, k_cs_seed0, calls);
    sim.gen_world_surface_low = -1.0;
    sim.gen_world_surface_high = 16.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE,
          "grass Next(0, negative low) throws");
    take_snap(&sim, &after);
    check_u64(sim.gen_rand.call_count, 3, "grass low y throw call_count");
    check_u64(sim.gen_rand.draw_count, 3, "grass low y throw draw_count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 1,
              "grass low y throw X_MID");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 1,
              "grass low y throw Y_MID");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 1,
              "grass low y throw X_LOW");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 0,
              "grass low y throw no Y_LOW");
    expect_nth_range(&sim.gen_rand, 0, SITE_P17_X_MID, 1, 19,
                     "grass low y throw call 0 X_MID");
    expect_nth_range(&sim.gen_rand, 1, SITE_P17_Y_MID, -1, 16,
                     "grass low y throw call 1 Y_MID");
    expect_nth_range(&sim.gen_rand, 2, SITE_P17_X_LOW, 1, 19,
                     "grass low y throw call 2 X_LOW");
    expect_call_result(&sim.gen_rand, 0, k_cs_seed0_x_mid,
                       "grass low y throw X_MID result");
    expect_call_result(&sim.gen_rand, 1, k_cs_seed0_y_mid,
                       "grass low y throw Y_MID result");
    check_i32(count_type(&w, (uint16_t)TR_TILE_GRASS), 1,
              "grass low y throw: one mid-site write");
    id = tr_tile_id(&w, k_cs_seed0_x_mid, k_cs_seed0_y_mid);
    check_i32((int32_t)w.tile_type[id], TR_TILE_GRASS,
              "grass low y throw: mid candidate is grass");
    check((w.state[id].bits & TR_STATE_ACTIVE) != 0,
          "grass low y throw: mid grass is active");
    check_u64(sim.main_rand.draw_count, 0, "grass low y throw main unused");
    check(memcmp(before.tiles, after.tiles, 16) != 0,
          "grass low y throw: mid write changed tiles");
    tr_world_free(&w);

    /* Same throw with seed 12345: Y_MID=0, inactive L/R skips the write. */
    setup_unit(&sim, &w, 20, 20, k_cs_seed, calls);
    sim.gen_world_surface_low = -1.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE,
          "grass Next(0, negative low) skip-write throws");
    take_snap(&sim, &after);
    check(memcmp(before.tiles, after.tiles, 16) == 0,
          "grass low y skip: inactive neighbors, no write");
    check_u64(sim.gen_rand.call_count, 3,
              "grass low y skip still consumes X_MID Y_MID X_LOW");
    check_u64(sim.gen_rand.draw_count, 3,
              "grass low y skip: three prior small-span draws");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 1,
              "grass low y skip X_LOW before bad Y_LOW");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 0,
              "grass low y skip no Y_LOW");
    expect_call_result(&sim.gen_rand, 0, k_cs_x_mid,
                       "grass low y skip X_MID result");
    expect_call_result(&sim.gen_rand, 1, k_cs_y_mid_neg1,
                       "grass low y skip Y_MID result");
    check_i32(count_type(&w, (uint16_t)TR_TILE_GRASS), 0,
              "grass low y skip no grass");
    tr_world_free(&w);
}

static void expect_bad_mid_y_after_x(double high, const char *tag)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    char name[96];

    setup_unit(&sim, &w, 20, 20, k_cs_seed, calls);
    sim.gen_world_surface_low = 8.0;
    sim.gen_world_surface_high = high;
    take_snap(&sim, &before);
    snprintf(name, sizeof(name), "grass %s high: RANGE after first X", tag);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE, name);
    take_snap(&sim, &after);
    snprintf(name, sizeof(name), "grass %s high: no writes", tag);
    check(memcmp(before.tiles, after.tiles, 16) == 0, name);
    snprintf(name, sizeof(name), "grass %s high: one X_MID call", tag);
    check_u64(sim.gen_rand.call_count, 1, name);
    snprintf(name, sizeof(name), "grass %s high: one draw", tag);
    check_u64(sim.gen_rand.draw_count, 1, name);
    snprintf(name, sizeof(name), "grass %s high: no Y_MID", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 0, name);
    snprintf(name, sizeof(name), "grass %s high: no X_LOW", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 0, name);
    snprintf(name, sizeof(name), "grass %s high: no Y_LOW", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 0, name);
    snprintf(name, sizeof(name), "grass %s high call 0 is Next(1, maxX-1)", tag);
    expect_nth_range(&sim.gen_rand, 0, SITE_P17_X_MID, 1, 19, name);
    snprintf(name, sizeof(name), "grass %s high X_MID result", tag);
    expect_call_result(&sim.gen_rand, 0, k_cs_x_mid, name);
    check_u64(sim.main_rand.draw_count, 0, "grass bad high main unused");
    check_i32(tr_f64_to_i32(high), INT32_MIN, tag);
    check(8 > tr_f64_to_i32(high), "cast high is below surf_lo so Next throws");
    tr_world_free(&w);
}

static void expect_large_span_low(double low, const char *tag)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    char name[96];

    /* conv.i4 of these inputs is INT32_MIN. That is not a Next rejection. */
    check_i32(tr_f64_to_i32(low), INT32_MIN, tag);
    check((int64_t)16 - (int64_t)INT32_MIN > (int64_t)INT32_MAX,
          "large-span: Y_MID span exceeds INT32_MAX");
    check(!(INT32_MIN > 16), "large-span: Next(INT32_MIN, 16) is not min > max");

    setup_unit(&sim, &w, 20, 20, k_cs_seed, calls);
    sim.gen_world_surface_low = low;
    sim.gen_world_surface_high = 16.0;
    take_snap(&sim, &before);
    snprintf(name, sizeof(name), "grass %s low: RANGE after Y_MID tile OOB", tag);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE, name);
    take_snap(&sim, &after);

    snprintf(name, sizeof(name), "grass %s low: exactly 2 API calls", tag);
    check_u64(sim.gen_rand.call_count, (uint64_t)k_cs_pin_calls, name);
    snprintf(name, sizeof(name), "grass %s low: exactly 3 internal draws", tag);
    check_u64(sim.gen_rand.draw_count, (uint64_t)k_cs_pin_draws, name);
    snprintf(name, sizeof(name), "grass %s low X_MID", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 1, name);
    snprintf(name, sizeof(name), "grass %s low Y_MID", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 1, name);
    snprintf(name, sizeof(name), "grass %s low no X_LOW", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 0, name);
    snprintf(name, sizeof(name), "grass %s low no Y_LOW", tag);
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 0, name);
    snprintf(name, sizeof(name), "grass %s low call 0 X_MID", tag);
    expect_nth_range(&sim.gen_rand, 0, SITE_P17_X_MID, 1, 19, name);
    snprintf(name, sizeof(name), "grass %s low call 1 Y_MID large span", tag);
    expect_nth_range(&sim.gen_rand, 1, SITE_P17_Y_MID, INT32_MIN, 16, name);
    snprintf(name, sizeof(name), "grass %s low X_MID result", tag);
    expect_call_result(&sim.gen_rand, 0, k_cs_x_mid, name);
    snprintf(name, sizeof(name), "grass %s low Y_MID result", tag);
    expect_call_result(&sim.gen_rand, 1, k_cs_y_mid_large, name);
    snprintf(name, sizeof(name), "grass %s low: no tile writes", tag);
    check(memcmp(before.tiles, after.tiles, 16) == 0, name);
    snprintf(name, sizeof(name), "grass %s low no grass", tag);
    check_i32(count_type(&w, (uint16_t)TR_TILE_GRASS), 0, name);
    check_u64(sim.main_rand.draw_count, 0, "grass large-span main unused");
    tr_world_free(&w);
}

static void test_pinned_csharp_large_span(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;

    /*
     * Independent C# case, seed 12345:
     *   X_MID Next(1, 19) result 2 (1 InternalSample)
     *   Y_MID Next(INT32_MIN, 16) result -1149075016 (2 InternalSamples)
     * Tile access then fails. Exactly 2 API calls and 3 internal draws.
     * X_LOW is not called. No tile writes.
     */
    setup_unit(&sim, &w, 20, 20, k_cs_seed, calls);
    sim.gen_world_surface_low = NAN;
    sim.gen_world_surface_high = 16.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE,
          "pin: tile OOB after Next(INT32_MIN, 16)");
    take_snap(&sim, &after);
    check_u64(sim.gen_rand.call_count, (uint64_t)k_cs_pin_calls,
              "pin: exactly 2 API calls");
    check_u64(sim.gen_rand.draw_count, (uint64_t)k_cs_pin_draws,
              "pin: exactly 3 internal draws");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 1,
              "pin: one X_MID");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 1,
              "pin: one Y_MID");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 0,
              "pin: X_LOW not called");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 0,
              "pin: Y_LOW not called");
    expect_nth_range(&sim.gen_rand, 0, SITE_P17_X_MID, 1, 19,
                     "pin call 0 Next(1, 19)");
    expect_nth_range(&sim.gen_rand, 1, SITE_P17_Y_MID, INT32_MIN, 16,
                     "pin call 1 Next(INT32_MIN, 16)");
    expect_call_result(&sim.gen_rand, 0, k_cs_x_mid, "pin X_MID result 2");
    expect_call_result(&sim.gen_rand, 1, k_cs_y_mid_large,
                       "pin Y_MID result -1149075016");
    check(memcmp(before.tiles, after.tiles, 16) == 0, "pin: no tile writes");
    check_i32(count_type(&w, (uint16_t)TR_TILE_GRASS), 0, "pin: no grass");
    check_u64(sim.main_rand.draw_count, 0, "pin: main unused");
    tr_world_free(&w);
}

static void test_unchecked_casts_and_large_span(void)
{
    check_i32(tr_f64_to_i32(NAN), INT32_MIN, "NaN conv.i4");
    check_i32(tr_f64_to_i32(-NAN), INT32_MIN, "-NaN conv.i4");
    check_i32(tr_f64_to_i32(INFINITY), INT32_MIN, "+inf conv.i4");
    check_i32(tr_f64_to_i32(-INFINITY), INT32_MIN, "-inf conv.i4");
    check_i32(tr_f64_to_i32(2147483648.0), INT32_MIN, "2^31 conv.i4");
    check_i32(tr_f64_to_i32(1.0e300), INT32_MIN, "1e300 conv.i4");
    check_i32(tr_f64_to_i32(-1.0e300), INT32_MIN, "-1e300 conv.i4");

    /* Casts happen at Y_MID args after the first X draw. Next(8, INT32_MIN)
     * throws because min > max. Tiles are unchanged. */
    expect_bad_mid_y_after_x(NAN, "nan");
    expect_bad_mid_y_after_x(-NAN, "-nan");
    expect_bad_mid_y_after_x(INFINITY, "+inf");
    expect_bad_mid_y_after_x(-INFINITY, "-inf");
    expect_bad_mid_y_after_x(2147483648.0, "2^31");
    expect_bad_mid_y_after_x(1.0e300, "1e300");
    expect_bad_mid_y_after_x(-1.0e300, "-1e300");

    /* Casts happen at Y_MID args after the first X draw. Next(INT32_MIN, 16)
     * is a valid large span: two internal draws, then tile access fails. */
    expect_large_span_low(NAN, "nan");
    expect_large_span_low(-NAN, "-nan");
    expect_large_span_low(INFINITY, "+inf");
    expect_large_span_low(-INFINITY, "-inf");
    expect_large_span_low(2147483648.0, "2^31");
    expect_large_span_low(1.0e300, "1e300");
    expect_large_span_low(-1.0e300, "-1e300");

    test_pinned_csharp_large_span();
}

static void test_loop_and_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    uint64_t i;
    int order_ok = 0;

    setup_unit(&sim, &w, 20, 20, 12345, calls);
    sim.gen_world_surface_low = 8.0;
    sim.gen_world_surface_high = 16.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass 20x20 rc");
    check_u64(sim.main_rand.draw_count, 0, "grass main unused");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 1,
              "20x20 count 0.8 one mid x");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 1,
              "20x20 one mid y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_LOW), 1,
              "20x20 one low x");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 1,
              "20x20 one low y");
    expect_range(&sim.gen_rand, SITE_P17_X_MID, (uint8_t)TR_RNG_OP_NEXT_RANGE, 1,
                 19, "Next(1, maxX-1) mid");
    expect_range(&sim.gen_rand, SITE_P17_Y_MID, (uint8_t)TR_RNG_OP_NEXT_RANGE, 8,
                 16, "Next((int)worldSurfaceLow, (int)worldSurfaceHigh)");
    expect_range(&sim.gen_rand, SITE_P17_X_LOW, (uint8_t)TR_RNG_OP_NEXT_RANGE, 1,
                 19, "Next(1, maxX-1) low");
    expect_range(&sim.gen_rand, SITE_P17_Y_LOW, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 8, "Next(0, (int)worldSurfaceLow)");
    for (i = 0; i + 3 < sim.gen_rand.call_count && i + 3 < UNIT_CALL_CAP; i++) {
        if (sim.gen_rand.calls[i].site == (uint32_t)SITE_P17_X_MID
            && sim.gen_rand.calls[i + 1].site == (uint32_t)SITE_P17_Y_MID
            && sim.gen_rand.calls[i + 2].site == (uint32_t)SITE_P17_X_LOW
            && sim.gen_rand.calls[i + 3].site == (uint32_t)SITE_P17_Y_LOW) {
            order_ok = 1;
            break;
        }
    }
    check(order_ok, "grass draws mid x,y then low x,y");
    tr_world_free(&w);

    setup_unit(&sim, &w, 51, 31, 7, calls);
    sim.gen_world_surface_low = 10.0;
    sim.gen_world_surface_high = 20.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass 51x31 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 4,
              "51x31 (double)i < 3.162 is four, not three");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 4,
              "51x31 four low y draws");
    expect_range(&sim.gen_rand, SITE_P17_X_MID, (uint8_t)TR_RNG_OP_NEXT_RANGE, 1,
                 50, "51-wide Next(1, maxX-1)");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 20, 3, calls);
    sim.gen_world_surface_low = 12.9;
    sim.gen_world_surface_high = 16.7;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass trunc rc");
    expect_range(&sim.gen_rand, SITE_P17_Y_MID, (uint8_t)TR_RNG_OP_NEXT_RANGE, 12,
                 16, "casts truncate toward zero");
    expect_range(&sim.gen_rand, SITE_P17_Y_LOW, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 12, "low band uses truncated surface low");
    tr_world_free(&w);
}

static void test_predicate_and_writes(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t grass;
    int32_t x;
    int32_t y;
    int frames_clear = 1;

    setup_unit(&sim, &w, 20, 20, 12345, calls);
    sim.gen_world_surface_low = 5.0;
    sim.gen_world_surface_high = 6.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass plus rc");
    grass = count_type(&w, (uint16_t)TR_TILE_GRASS);
    check(grass >= 1, "dirt plus places at least one grass");
    check(grass_has_dirt_neighbor(&w),
          "neighbors stay dirt: pass does not call SpreadGrass");
    for (x = 0; x < w.width; x++) {
        for (y = 0; y < w.height; y++) {
            size_t id = tr_tile_id(&w, x, y);
            if (w.tile_type[id] != (uint16_t)TR_TILE_GRASS)
                continue;
            check((w.state[id].bits & TR_STATE_ACTIVE) != 0,
                  "placed grass is active");
            if (w.state[id].frame_x != 0 || w.state[id].frame_y != 0)
                frames_clear = 0;
        }
    }
    check(frames_clear, "type/active writes leave frames untouched");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 20, 12345, calls);
    sim.gen_world_surface_low = 5.0;
    sim.gen_world_surface_high = 6.0;
    fill(&w, (uint16_t)TR_TILE_STONE, 1);
    for (x = 0; x < w.width; x++)
        set_tile(&w, x, 0, (uint16_t)TR_TILE_STONE, 0);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass stone rc");
    check_i32(count_type(&w, (uint16_t)TR_TILE_GRASS), 0,
              "non-dirt neighbors skip writes");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_X_MID), 1,
              "stone world still draws");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 20, 12345, calls);
    sim.gen_world_surface_low = 5.0;
    sim.gen_world_surface_high = 6.0;
    fill(&w, (uint16_t)TR_TILE_DIRT, 0);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass inactive rc");
    check_i32(count_type(&w, (uint16_t)TR_TILE_GRASS), 0,
              "inactive neighbors skip writes");
    tr_world_free(&w);

    /* width 3 => Next(1, 2) is always x=1. Keep the four neighbors dirt. */
    setup_unit(&sim, &w, 3, 20, 11, calls);
    sim.gen_world_surface_low = 5.0;
    sim.gen_world_surface_high = 6.0;
    set_tile(&w, 1, 5, (uint16_t)TR_TILE_STONE, 0);
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "grass inactive center rc");
    {
        size_t id = tr_tile_id(&w, 1, 5);
        check_i32((int32_t)w.tile_type[id], TR_TILE_GRASS,
                  "center need not be dirt");
        check((w.state[id].bits & TR_STATE_ACTIVE) != 0,
              "inactive center becomes active grass");
    }
    tr_world_free(&w);
}

static void test_bounds(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];

    /* y=0 with dirt L/R: C# Tilemap throws on y-1 after the mid site may write. */
    setup_unit(&sim, &w, 20, 20, 12345, calls);
    fill(&w, (uint16_t)TR_TILE_DIRT, 1);
    sim.gen_world_surface_low = 1.0;
    sim.gen_world_surface_high = 5.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_ERR_RANGE,
          "y=0 dirt L/R is IndexOutOfRange");
    {
        int32_t gx;
        int y0_grass = 0;
        for (gx = 0; gx < w.width; gx++) {
            if (w.tile_type[tr_tile_id(&w, gx, 0)] == (uint16_t)TR_TILE_GRASS)
                y0_grass = 1;
        }
        check(!y0_grass, "OOB y-1 throws before the low-site write");
    }
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 1,
              "OOB happens after the low y draw");
    tr_world_free(&w);

    /* y=0 with inactive L/R: short-circuit before y-1. */
    setup_unit(&sim, &w, 20, 20, 12345, calls);
    sim.gen_world_surface_low = 1.0;
    sim.gen_world_surface_high = 5.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK,
          "y=0 inactive L/R short-circuits");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_LOW), 1,
              "low y still drawn when y-1 is skipped");
    tr_world_free(&w);

    /* Clamp y >= maxY to maxY-2 so y+1 stays in-world. */
    setup_unit(&sim, &w, 20, 8, 99, calls);
    sim.gen_world_surface_low = 1.0;
    sim.gen_world_surface_high = 40.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "y clamp rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P17_Y_MID), 1,
              "clamp world still one mid y");
    tr_world_free(&w);

    /* x stays in [1, maxX-2], so x-1 and x+1 are in-world. */
    setup_unit(&sim, &w, 8, 20, 5, calls);
    sim.gen_world_surface_low = 5.0;
    sim.gen_world_surface_high = 8.0;
    check(tr_worldgen_pass_grass(&sim) == TR_WG_OK, "narrow x rc");
    expect_range(&sim.gen_rand, SITE_P17_X_MID, (uint8_t)TR_RNG_OP_NEXT_RANGE, 1,
                 7, "narrow Next(1, maxX-1)");
    tr_world_free(&w);
}

static void test_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_rng_call_t ca[UNIT_CALL_CAP];
    tr_rng_call_t cb[UNIT_CALL_CAP];
    snap_t sa;
    snap_t sb;

    setup_unit(&a, &wa, 24, 24, 99, ca);
    setup_unit(&b, &wb, 24, 24, 99, cb);
    a.gen_world_surface_low = 8.0;
    b.gen_world_surface_low = 8.0;
    a.gen_world_surface_high = 16.0;
    b.gen_world_surface_high = 16.0;
    check(tr_worldgen_pass_grass(&a) == TR_WG_OK, "grass det a");
    check(tr_worldgen_pass_grass(&b) == TR_WG_OK, "grass det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "grass repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);
}

static int copy_first_line(FILE *src, char *buf, size_t cap)
{
    if (src == NULL || buf == NULL || cap == 0)
        return -1;
    rewind(src);
    if (fgets(buf, (int)cap, src) == NULL) {
        buf[0] = '\0';
        return 0;
    }
    rewind(src);
    return 0;
}

static void replay_diag(FILE *src, FILE *dst)
{
    char line[512];

    if (src == NULL || dst == NULL)
        return;
    rewind(src);
    while (fgets(line, (int)sizeof(line), src) != NULL)
        fputs(line, dst);
}

static int check_identity_files(void)
{
    static const char *const paths[] = {
        B017 "/sections/identity.json",
        B018 "/sections/identity.json",
        B017 "/manifest.json",
        B018 "/manifest.json"
    };
    size_t i;

    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        if (!file_has(paths[i], ORACLE_BINARY)) {
            fprintf(stderr, "FAIL identity binary hash missing in %s\n",
                    paths[i]);
            return 1;
        }
        if (!file_has(paths[i], ORACLE_SOURCE)) {
            fprintf(stderr, "FAIL identity source hash missing in %s\n",
                    paths[i]);
            return 1;
        }
        if (!file_has(paths[i], ORACLE_SCHEMA)) {
            fprintf(stderr, "FAIL identity schema hash missing in %s\n",
                    paths[i]);
            return 1;
        }
    }
    if (!file_has(B017 "/sections/identity.json", "\"game_mode\":0")) {
        fprintf(stderr, "FAIL b017 is not classic game_mode 0\n");
        return 1;
    }
    if (!file_has(B017 "/sections/identity.json", "\"remix\":false")) {
        fprintf(stderr, "FAIL b017 remix is not false\n");
        return 1;
    }
    return 0;
}

static int compare_sidecar(const tr_worldgen_sim_t *sim, const sidecar_t *sc)
{
    int ok = 1;

    if (sc->pass_id != 17) {
        fprintf(stderr, "FAIL sidecar pass_id=%d\n", (int)sc->pass_id);
        ok = 0;
    }
    if (sc->block_calls != 4096u) {
        fprintf(stderr, "FAIL sidecar block_calls=%llu\n",
                (unsigned long long)sc->block_calls);
        ok = 0;
    }
    if (sim->gen_rand.call_count != sc->gen_calls) {
        fprintf(stderr, "FAIL gen calls got=%llu want=%llu\n",
                (unsigned long long)sim->gen_rand.call_count,
                (unsigned long long)sc->gen_calls);
        ok = 0;
    }
    if (sim->gen_rand.draw_count != sc->gen_draws) {
        fprintf(stderr, "FAIL gen draws got=%llu want=%llu\n",
                (unsigned long long)sim->gen_rand.draw_count,
                (unsigned long long)sc->gen_draws);
        ok = 0;
    }
    if (sim->gen_rand.oracle_digest != sc->gen_digest) {
        fprintf(stderr, "FAIL gen oracle_digest got=%016llx want=%016llx\n",
                (unsigned long long)sim->gen_rand.oracle_digest,
                (unsigned long long)sc->gen_digest);
        ok = 0;
    }
    if (tr_rng_state_digest(&sim->gen_rand) != sc->gen_state) {
        fprintf(stderr, "FAIL gen state got=%016llx want=%016llx\n",
                (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
                (unsigned long long)sc->gen_state);
        ok = 0;
    }
    if (sim->main_rand.call_count != sc->main_calls
        || sim->main_rand.draw_count != sc->main_draws) {
        fprintf(stderr, "FAIL main calls/draws got=%llu/%llu want=%llu/%llu\n",
                (unsigned long long)sim->main_rand.call_count,
                (unsigned long long)sim->main_rand.draw_count,
                (unsigned long long)sc->main_calls,
                (unsigned long long)sc->main_draws);
        ok = 0;
    }
    if (sim->main_rand.oracle_digest != sc->main_digest) {
        fprintf(stderr, "FAIL main oracle_digest got=%016llx want=%016llx\n",
                (unsigned long long)sim->main_rand.oracle_digest,
                (unsigned long long)sc->main_digest);
        ok = 0;
    }
    if (tr_rng_state_digest(&sim->main_rand) != sc->main_state) {
        fprintf(stderr, "FAIL main state got=%016llx want=%016llx\n",
                (unsigned long long)tr_rng_state_digest(&sim->main_rand),
                (unsigned long long)sc->main_state);
        ok = 0;
    }
    if (!compare_stream_blocks(&sim->gen_rand, sc->gen_block_calls,
                               sc->gen_block_digest, sc->gen_block_n,
                               "gen sidecar blocks"))
        ok = 0;
    if (sim->main_rand.block_count != 0 || sim->main_rand.current_block_calls != 0
        || sc->main_block_n != 0) {
        fprintf(stderr, "FAIL main blocks not empty native=%zu sidecar=%zu\n",
                sim->main_rand.block_count, sc->main_block_n);
        ok = 0;
    }
    if (sim->gen_rand.overflow || sim->main_rand.overflow
        || sim->gen_rand.block_overflow || sim->main_rand.block_overflow) {
        fprintf(stderr, "FAIL rng overflow\n");
        ok = 0;
    }
    return ok;
}

static int run_boundary(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    sidecar_t sc;
    tr_rng_block_t gen_blocks[RNG_BLOCK_CAP];
    tr_rng_block_t main_blocks[RNG_BLOCK_CAP];
    int rc;
    char diag[512];
    FILE *diagf;

    if (check_identity_files() != 0)
        return 1;
    if (!load_sidecar(SIDECAR, &sc)) {
        fprintf(stderr, "FAIL load sidecar %s\n", SIDECAR);
        return 1;
    }

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL grass boundary init %d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, B017);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL grass load %s rc=%d\n", B017, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL grass effective_seed=%d\n",
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.remix || sim.identity.drunk || sim.identity.for_the_worthy
        || sim.identity.zenith) {
        fprintf(stderr, "FAIL grass fixture is not classic\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.game_mode != 0) {
        fprintf(stderr, "FAIL grass game_mode=%d\n", (int)sim.identity.game_mode);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(gen_blocks, 0, sizeof(gen_blocks));
    memset(main_blocks, 0, sizeof(main_blocks));
    seed_pass_streams(&sim);
    (void)tr_rng_stream_set_blocks(&sim.gen_rand, gen_blocks, RNG_BLOCK_CAP,
                                   sc.block_calls);
    (void)tr_rng_stream_set_blocks(&sim.main_rand, main_blocks, RNG_BLOCK_CAP,
                                   sc.block_calls);
    sim.last_pass_id = 17;
    rc = tr_worldgen_pass_grass(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL grass pass rc=%d\n", rc);
        print_rng("grass b017->b018", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL grass rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL grass tmpfile\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B018, diagf);
    (void)copy_first_line(diagf, diag, sizeof(diag));
    replay_diag(diagf, stderr);
    fclose(diagf);

    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL grass match rc=%d first=%s\n", rc,
                diag[0] != '\0' ? diag : "(empty)");
        print_rng("grass b017->b018", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (!compare_sidecar(&sim, &sc)) {
        print_rng("grass b017->b018 sidecar", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS grass b017->b018 first_mismatch=null ");
    print_rng("grass b017->b018", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_counts();
    test_fail_closed();
    test_range_throw_points();
    test_unchecked_casts_and_large_span();
    test_loop_and_rng();
    test_predicate_and_writes();
    test_bounds();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit grass\n");

    if (run_boundary() != 0)
        return 1;
    return 0;
}
