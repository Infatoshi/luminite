#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_033_slush.h"
#include "terraria/worldgen_pass_046_wet_jungle.h"

#define B033 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b033"
#define B034 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b034"
#define B046 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b046"
#define B047 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b047"
#define SIDECAR_033 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p033.json"
#define SIDECAR_046 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p046.json"

#define ORACLE_BINARY_SHA256 \
    "7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f"
#define ORACLE_SOURCE_SHA256 \
    "881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95"
#define SCHEMA_SHA256 \
    "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420"

enum {
    TR_TILE_STONE = 1,
    TR_TILE_MUD = 59,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_MUSHROOM_GRASS = 70,
    TR_TILE_MUSHROOMS = 71,
    TR_TILE_MUSHROOM_TREES = 72,
    TR_TILE_SILT = 123,
    TR_TILE_ICE = 161,
    TR_TILE_SLUSH = 224,
    UNIT_CALL_CAP = 1024,
    UNIT_SNOW_CAP = 256,
    UNIT_W = 32,
    UNIT_H = 24
};

static int32_t g_snow_min[UNIT_SNOW_CAP];
static int32_t g_snow_max[UNIT_SNOW_CAP];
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
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx "
           "gen_oracle=%016llx main_oracle=%016llx overflow=%d\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           (unsigned long long)sim->gen_rand.oracle_digest,
           (unsigned long long)sim->main_rand.oracle_digest,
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

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint8_t liquid_amount_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint8_t liquid_flags_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tr_tile_id(w, x, y)].flags;
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                       int32_t height, int32_t seed)
{
    int32_t y;

    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(width > 0 && height > 0 && height <= UNIT_SNOW_CAP, "unit dims");
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 12.0;
    sim->main_rock_layer = 18.0;
    sim->gen_world_surface = 12.0;
    sim->gen_world_surface_low = 6.0;
    sim->gen_world_surface_high = 14.0;
    sim->gen_rock_layer = 18.0;
    sim->gen_rock_layer_low = 16.0;
    sim->gen_rock_layer_high = 20.0;
    memset(g_snow_min, 0, sizeof(g_snow_min));
    memset(g_snow_max, 0, sizeof(g_snow_max));
    for (y = 0; y < height; y++) {
        g_snow_min[y] = 0;
        g_snow_max[y] = 0;
    }
    sim->snow_min_x = g_snow_min;
    sim->snow_min_x_len = height;
    sim->snow_max_x = g_snow_max;
    sim->snow_max_x_len = height;
    sim->snow_top = 8;
    sim->snow_bottom = 16;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill(w, 0, 1);
}

typedef struct {
    char tiles[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
    uint64_t gen_oracle;
    uint64_t main_oracle;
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
    s->gen_oracle = sim->gen_rand.oracle_digest;
    s->main_oracle = sim->main_rand.oracle_digest;
}

static int snap_eq(const snap_t *a, const snap_t *b)
{
    return memcmp(a->tiles, b->tiles, 16) == 0
        && a->gen_draws == b->gen_draws
        && a->main_draws == b->main_draws
        && a->gen_state == b->gen_state
        && a->main_state == b->main_state
        && a->gen_digest == b->gen_digest
        && a->main_digest == b->main_digest
        && a->gen_oracle == b->gen_oracle
        && a->main_oracle == b->main_oracle;
}

static int json_string_field(const char *json, const char *key, char *out,
                             size_t cap)
{
    char needle[128];
    const char *p;
    size_t n;
    int written;

    if (json == NULL || key == NULL || out == NULL || cap == 0)
        return -1;
    written = snprintf(needle, sizeof(needle), "\"%s\":\"", key);
    if (written < 0 || (size_t)written >= sizeof(needle))
        return -1;
    p = strstr(json, needle);
    if (p == NULL)
        return -1;
    p += strlen(needle);
    n = 0;
    while (p[n] != '\0' && p[n] != '"' && n + 1 < cap) {
        out[n] = p[n];
        n++;
    }
    if (p[n] != '"')
        return -1;
    out[n] = '\0';
    return 0;
}

static int read_file_all(const char *path, char *buf, size_t cap)
{
    FILE *f;
    size_t n;

    if (path == NULL || buf == NULL || cap == 0)
        return -1;
    f = fopen(path, "rb");
    if (f == NULL)
        return -1;
    n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = '\0';
    return n > 0 ? 0 : -1;
}

static int identity_matches(const char *boundary_dir)
{
    char path[512];
    char json[8192];
    char binary[80];
    char source[80];
    char schema[80];
    int n;

    n = snprintf(path, sizeof(path), "%s/sections/identity.json", boundary_dir);
    if (n < 0 || (size_t)n >= sizeof(path))
        return 0;
    if (read_file_all(path, json, sizeof(json)) != 0)
        return 0;
    if (json_string_field(json, "oracle_binary_sha256", binary, sizeof(binary))
        != 0)
        return 0;
    if (json_string_field(json, "oracle_source_sha256", source, sizeof(source))
        != 0)
        return 0;
    if (json_string_field(json, "schema_sha256", schema, sizeof(schema)) != 0)
        return 0;
    return strcmp(binary, ORACLE_BINARY_SHA256) == 0
        && strcmp(source, ORACLE_SOURCE_SHA256) == 0
        && strcmp(schema, SCHEMA_SHA256) == 0;
}

static int parse_hex64(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    if (s == NULL || out == NULL)
        return -1;
    for (i = 0; i < 16; i++) {
        unsigned char c = (unsigned char)s[i];
        uint64_t nib;
        if (c >= '0' && c <= '9')
            nib = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nib = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            nib = (uint64_t)(c - 'A' + 10);
        else
            return -1;
        v = (v << 4) | nib;
    }
    if (s[16] != '"' && s[16] != '\0')
        return -1;
    *out = v;
    return 0;
}

static const char *json_obj_key(const char *json, const char *key)
{
    char needle[64];
    int n = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return NULL;
    return strstr(json, needle);
}

static int json_u64_dec_in(const char *obj, const char *key, uint64_t *out)
{
    const char *p;
    char *end;
    unsigned long long v;

    p = json_obj_key(obj, key);
    if (p == NULL)
        return -1;
    p = strchr(p, ':');
    if (p == NULL)
        return -1;
    p++;
    v = strtoull(p, &end, 10);
    if (end == p)
        return -1;
    *out = (uint64_t)v;
    return 0;
}

static int json_hex64_in(const char *obj, const char *key, uint64_t *out)
{
    const char *p;
    char needle[64];
    int n;

    n = snprintf(needle, sizeof(needle), "\"%s\":\"", key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return -1;
    p = strstr(obj, needle);
    if (p == NULL)
        return -1;
    p += strlen(needle);
    return parse_hex64(p, out);
}

typedef struct {
    int32_t schema_version;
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
} sidecar_t;

static int load_sidecar(const char *path, sidecar_t *sc)
{
    char json[4096];
    const char *gen;
    const char *mainp;
    uint64_t schema;
    uint64_t pass_id;

    memset(sc, 0, sizeof(*sc));
    if (read_file_all(path, json, sizeof(json)) != 0)
        return -1;
    if (json_u64_dec_in(json, "schema_version", &schema) != 0)
        return -1;
    if (json_u64_dec_in(json, "pass_id", &pass_id) != 0)
        return -1;
    if (json_u64_dec_in(json, "block_calls", &sc->block_calls) != 0)
        return -1;
    sc->schema_version = (int32_t)schema;
    sc->pass_id = (int32_t)pass_id;
    gen = json_obj_key(json, "gen");
    mainp = json_obj_key(json, "main");
    if (gen == NULL || mainp == NULL || mainp < gen)
        return -1;
    if (json_u64_dec_in(gen, "calls", &sc->gen_calls) != 0)
        return -1;
    if (json_u64_dec_in(gen, "draws", &sc->gen_draws) != 0)
        return -1;
    if (json_hex64_in(gen, "digest", &sc->gen_digest) != 0)
        return -1;
    if (json_hex64_in(gen, "state", &sc->gen_state) != 0)
        return -1;
    if (json_u64_dec_in(mainp, "calls", &sc->main_calls) != 0)
        return -1;
    if (json_u64_dec_in(mainp, "draws", &sc->main_draws) != 0)
        return -1;
    if (json_hex64_in(mainp, "digest", &sc->main_digest) != 0)
        return -1;
    if (json_hex64_in(mainp, "state", &sc->main_state) != 0)
        return -1;
    return 0;
}

static int match_sidecar(const tr_worldgen_sim_t *sim, const sidecar_t *sc,
                         const char *tag)
{
    if (sc->schema_version != 1) {
        fprintf(stderr, "FAIL %s sidecar schema_version=%d\n", tag,
                (int)sc->schema_version);
        return 1;
    }
    if (sim->gen_rand.call_count != sc->gen_calls
        || sim->gen_rand.draw_count != sc->gen_draws
        || sim->gen_rand.oracle_digest != sc->gen_digest
        || tr_rng_state_digest(&sim->gen_rand) != sc->gen_state) {
        fprintf(stderr, "FAIL %s gen sidecar mismatch\n", tag);
        print_rng(tag, sim);
        return 1;
    }
    if (sim->main_rand.call_count != sc->main_calls
        || sim->main_rand.draw_count != sc->main_draws
        || sim->main_rand.oracle_digest != sc->main_digest
        || tr_rng_state_digest(&sim->main_rand) != sc->main_state) {
        fprintf(stderr, "FAIL %s main sidecar mismatch\n", tag);
        print_rng(tag, sim);
        return 1;
    }
    return 0;
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;
    int32_t y;
    uint8_t keep_flags;

    check(tr_worldgen_pass_slush(NULL) == TR_WG_ERR_INVAL, "slush null");
    check(tr_worldgen_pass_wet_jungle(NULL) == TR_WG_ERR_INVAL, "wet null");

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_INVAL, "slush null liquid");
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_ERR_INVAL,
          "wet null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws, "null liquid no rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "null liquid atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 4;
    sim.snow_bottom = 10;
    sim.snow_min_x = NULL;
    sim.snow_min_x_len = 0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE, "slush missing-min");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "missing-min no writes");
    check(sim.snow_max_x == g_snow_max, "missing-min does not read max ptr");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 4;
    sim.snow_bottom = 10;
    sim.snow_max_x = NULL;
    sim.snow_max_x_len = 0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE, "slush missing-max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "missing-max no writes");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = -1;
    sim.snow_bottom = 8;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE, "slush snowTop < 0");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "slush snowTop atomic");
    tr_world_free(&w);

    /* WorldGen.cs 8797-8825: earlier in-range rows convert before a later
     * snowBottom row past height returns RANGE. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 8;
    sim.snow_bottom = UNIT_H + 1;
    for (y = 8; y < UNIT_H; y++) {
        g_snow_min[y] = 4;
        g_snow_max[y] = 7;
    }
    set_tile(&w, 4, 8, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 6, 8, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 4, UNIT_H - 1, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 5, 7, (uint16_t)TR_TILE_STONE, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE,
          "slush snowBottom > height");
    check_i32((int32_t)tile_type_at(&w, 4, 8), TR_TILE_SLUSH,
              "slush partial row8 silt");
    check_i32((int32_t)tile_type_at(&w, 5, 8), TR_TILE_ICE,
              "slush partial row8 stone");
    check_i32((int32_t)tile_type_at(&w, 6, 8), TR_TILE_SLUSH,
              "slush partial row8 mud");
    check_i32((int32_t)tile_type_at(&w, 4, UNIT_H - 1), TR_TILE_ICE,
              "slush partial last in-range row");
    check_i32((int32_t)tile_type_at(&w, 5, 7), TR_TILE_STONE,
              "slush partial y < snowTop untouched");
    check_u64(sim.gen_rand.draw_count, 0, "slush partial no gen rng");
    check_u64(sim.main_rand.draw_count, 0, "slush partial no main rng");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 8;
    sim.snow_bottom = 12;
    g_snow_min[8] = -1;
    g_snow_max[8] = 4;
    set_tile(&w, 0, 8, (uint16_t)TR_TILE_STONE, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE,
          "slush snowMinX negative");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "slush snowMinX negative atomic");
    tr_world_free(&w);

    /* Two in-range cells convert, then x == width is RANGE (WorldGen.cs 8798). */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 8;
    sim.snow_bottom = 9;
    g_snow_min[8] = UNIT_W - 2;
    g_snow_max[8] = UNIT_W + 3;
    set_tile(&w, UNIT_W - 2, 8, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, UNIT_W - 1, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, UNIT_W - 3, 8, (uint16_t)TR_TILE_STONE, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE,
          "slush two cells then x==width RANGE");
    check_i32((int32_t)tile_type_at(&w, UNIT_W - 2, 8), TR_TILE_SLUSH,
              "same-row silt converts before x==width");
    check_i32((int32_t)tile_type_at(&w, UNIT_W - 1, 8), TR_TILE_ICE,
              "same-row stone converts before x==width");
    check_i32((int32_t)tile_type_at(&w, UNIT_W - 3, 8), TR_TILE_STONE,
              "same-row x < snowMinX untouched");
    tr_world_free(&w);

    /* Silt converts, then later mud 7x7 neighbor is OOB. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 1;
    sim.snow_bottom = 2;
    g_snow_min[1] = 4;
    g_snow_max[1] = 6;
    set_tile(&w, 4, 1, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 1, (uint16_t)TR_TILE_MUD, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE,
          "slush silt then mud neighbor RANGE");
    check_i32((int32_t)tile_type_at(&w, 4, 1), TR_TILE_SLUSH,
              "silt conversion persists before mud RANGE");
    check_i32((int32_t)tile_type_at(&w, 5, 1), TR_TILE_MUD,
              "mud not converted after neighbor RANGE");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = -1.0;
    sim.main_world_surface = 8.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_ERR_RANGE,
          "wet y start negative");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet y start negative atomic");
    tr_world_free(&w);

    /* y==1 writes liquid 255 at y==0, then y-2 is OOB (WorldGen.cs 9437-9438). */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = 1.0;
    sim.main_world_surface = 8.0;
    fill(&w, 0, 0);
    set_tile(&w, 0, 1, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    set_tile(&w, 1, 1, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    keep_flags = (uint8_t)(1u | TR_LIQUID_SKIP | TR_LIQUID_CHECKING);
    w.liquid[tr_tile_id(&w, 0, 0)].flags = keep_flags;
    w.liquid[tr_tile_id(&w, 0, 0)].amount = 17;
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_ERR_RANGE,
          "wet jungle grass y-2 OOB");
    check_i32((int32_t)liquid_amount_at(&w, 0, 0), 255,
              "wet y==1 partial write y==0 amount 255");
    check_i32((int32_t)liquid_flags_at(&w, 0, 0), (int32_t)keep_flags,
              "wet y==1 partial preserves flags at y==0");
    check_i32((int32_t)liquid_amount_at(&w, 1, 0), 0,
              "wet y==1 RANGE does not continue to next x");
    check_u64(sim.gen_rand.draw_count, 0, "wet partial no gen rng");
    check_u64(sim.main_rand.draw_count, 0, "wet partial no main rng");
    tr_world_free(&w);
}

static uint64_t f64_bits(double x)
{
    uint64_t u;
    memcpy(&u, &x, sizeof(u));
    return u;
}

static void test_slush_access_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    snap_t before;
    snap_t after;
    int32_t y;

    /* Empty y range never indexes snow arrays. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 10;
    sim.snow_bottom = 10;
    sim.snow_min_x = NULL;
    sim.snow_min_x_len = 0;
    sim.snow_max_x = NULL;
    sim.snow_max_x_len = 0;
    fill(&w, (uint16_t)TR_TILE_STONE, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_OK,
          "slush empty y range with missing arrays");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "empty y range no snow access");
    tr_world_free(&w);

    /* short-min: row 8 converts, row 9 fails min length before max. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 8;
    sim.snow_bottom = 12;
    sim.snow_min_x_len = 9;
    sim.snow_max_x_len = UNIT_H;
    for (y = 8; y < 12; y++) {
        g_snow_min[y] = 4;
        g_snow_max[y] = 7;
    }
    set_tile(&w, 4, 8, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 6, 8, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 4, 9, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 9, (uint16_t)TR_TILE_STONE, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE, "slush short-min");
    check_i32((int32_t)tile_type_at(&w, 4, 8), TR_TILE_SLUSH,
              "short-min keeps row8 silt");
    check_i32((int32_t)tile_type_at(&w, 5, 8), TR_TILE_ICE,
              "short-min keeps row8 stone");
    check_i32((int32_t)tile_type_at(&w, 6, 8), TR_TILE_SLUSH,
              "short-min keeps row8 mud");
    check_i32((int32_t)tile_type_at(&w, 4, 9), TR_TILE_SILT,
              "short-min does not convert row9");
    check_i32((int32_t)tile_type_at(&w, 5, 9), TR_TILE_STONE,
              "short-min row9 stone untouched");
    tr_world_free(&w);

    /* short-max: row 8 converts, row 9 reads min then fails max length. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 8;
    sim.snow_bottom = 12;
    sim.snow_min_x_len = UNIT_H;
    sim.snow_max_x_len = 9;
    for (y = 8; y < 12; y++) {
        g_snow_min[y] = 4;
        g_snow_max[y] = 7;
    }
    set_tile(&w, 4, 8, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 4, 9, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 9, (uint16_t)TR_TILE_STONE, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_ERR_RANGE, "slush short-max");
    check_i32((int32_t)tile_type_at(&w, 4, 8), TR_TILE_SLUSH,
              "short-max keeps row8 silt");
    check_i32((int32_t)tile_type_at(&w, 5, 8), TR_TILE_ICE,
              "short-max keeps row8 stone");
    check_i32((int32_t)tile_type_at(&w, 4, 9), TR_TILE_SILT,
              "short-max does not convert row9 after min read");
    check_i32((int32_t)tile_type_at(&w, 5, 9), TR_TILE_STONE,
              "short-max row9 stone untouched");
    tr_world_free(&w);
}

static double bits_to_f64(uint64_t bits)
{
    double x;
    memcpy(&x, &bits, sizeof(x));
    return x;
}

static void test_math_max(void)
{
    double pz = 0.0;
    double nz = -0.0;
    double nan1 = bits_to_f64(UINT64_C(0x7ff8000000000001));
    double nan2 = bits_to_f64(UINT64_C(0x7ff8000000000002));
    double got;

    check(tr_cs_math_max(3.0, 2.0) == 3.0, "math max 3,2");
    check(tr_cs_math_max(2.0, 3.0) == 3.0, "math max 2,3");
    check(tr_cs_math_max(-2.0, -3.0) == -2.0, "math max -2,-3");
    check(isnan(tr_cs_math_max(nan1, 1.0)), "math max nan val1");
    check(f64_bits(tr_cs_math_max(nan1, 1.0)) == f64_bits(nan1),
          "math max preserves val1 nan bits");
    check(isnan(tr_cs_math_max(1.0, nan2)), "math max nan val2");
    check(f64_bits(tr_cs_math_max(1.0, nan2)) == f64_bits(nan2),
          "math max returns val2 nan");
    got = tr_cs_math_max(pz, nz);
    check(got == 0.0 && !signbit(got), "math max +0,-0 yields +0");
    got = tr_cs_math_max(nz, pz);
    check(got == 0.0 && !signbit(got), "math max -0,+0 yields +0");
    got = tr_cs_math_max(nz, nz);
    check(got == 0.0 && signbit(got), "math max -0,-0 yields -0");
    got = tr_cs_math_max(pz, pz);
    check(got == 0.0 && !signbit(got), "math max +0,+0 yields +0");
    check(isinf(tr_cs_math_max(INFINITY, 1.0))
              && tr_cs_math_max(INFINITY, 1.0) > 0.0,
          "math max +inf");
    check(tr_cs_math_max(-INFINITY, 1.0) == 1.0, "math max -inf,1");
}

static void test_wet_numeric(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    snap_t before;
    snap_t after;

    /* NaN surface: (double)y < NaN is false. Inner loop never runs. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = 5.0;
    sim.main_world_surface = NAN;
    fill(&w, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet nan surface rc");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet nan surface no-op");
    tr_world_free(&w);

    /* -inf surface: (double)y < -inf is false. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = 5.0;
    sim.main_world_surface = -INFINITY;
    fill(&w, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet -inf surface rc");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet -inf surface no-op");
    tr_world_free(&w);

    /* NaN low casts to INT32_MIN. Huge negative surface skips the inner loop. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = NAN;
    sim.main_world_surface = -1.0e20;
    fill(&w, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    take_snap(&sim, &before);
    check(tr_f64_to_i32(NAN) == INT32_MIN, "NaN conv.i4 is INT32_MIN");
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK,
          "wet nan low vs -1e20 no-op");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet nan low skipped loop");
    tr_world_free(&w);

    /* NaN low with finite surface: INT32_MIN fails tile access, no writes. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = NAN;
    sim.main_world_surface = 8.0;
    fill(&w, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_ERR_RANGE,
          "wet nan low tile RANGE");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet nan low no prior writes");
    tr_world_free(&w);

    /* +inf surface: x=0 writes, x=1 scans to height and RANGE. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = 5.0;
    sim.main_world_surface = INFINITY;
    fill(&w, 0, 0);
    set_tile(&w, 0, 5, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    set_tile(&w, 1, 5, (uint16_t)TR_TILE_JUNGLE_GRASS, 0);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_ERR_RANGE,
          "wet +inf surface RANGE after writes");
    check_i32((int32_t)liquid_amount_at(&w, 0, 4), 255,
              "+inf prior write y-1");
    check_i32((int32_t)liquid_amount_at(&w, 0, 3), 255,
              "+inf prior write y-2");
    check_i32((int32_t)liquid_amount_at(&w, 1, 4), 0,
              "+inf RANGE does not write later x");
    check_i32((int32_t)liquid_amount_at(&w, 1, 3), 0,
              "+inf later x y-2 untouched");
    tr_world_free(&w);

    /* Signed-zero surface: -0.0 - 1.0 == -1.0, y=0 does not enter. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = 0.0;
    sim.main_world_surface = -0.0;
    fill(&w, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet -0 surface rc");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet -0 surface no-op");
    tr_world_free(&w);
}

static void test_slush_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    snap_t before;
    snap_t after;
    int32_t y;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 10;
    sim.snow_bottom = 10;
    fill(&w, (uint16_t)TR_TILE_STONE, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_OK, "slush no-op top==bottom");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "slush no-op top==bottom frozen");
    check_u64(sim.gen_rand.draw_count, 0, "slush no-op gen draws");
    check_u64(sim.main_rand.draw_count, 0, "slush no-op main draws");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 12;
    sim.snow_bottom = 8;
    fill(&w, (uint16_t)TR_TILE_SILT, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_OK, "slush no-op top>bottom");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "slush no-op top>bottom frozen");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.snow_top = 8;
    sim.snow_bottom = 12;
    for (y = 8; y < 12; y++) {
        g_snow_min[y] = 10;
        g_snow_max[y] = 10;
    }
    fill(&w, (uint16_t)TR_TILE_STONE, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_OK, "slush no-op minX==maxX");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "slush exclusive empty x band");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 7);
    sim.snow_top = 8;
    sim.snow_bottom = 16;
    for (y = 0; y < UNIT_H; y++) {
        g_snow_min[y] = 4;
        g_snow_max[y] = 20;
    }
    fill(&w, 0, 1);
    set_tile(&w, 4, 8, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&w, 5, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 6, 8, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 7, 8, (uint16_t)TR_TILE_SILT, 0);
    set_tile(&w, 20, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 5, 7, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 3, 8, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 16, 12, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 16, 15, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    set_tile(&w, 16, 10, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 16, 7, (uint16_t)TR_TILE_MUSHROOM_GRASS, 0);
    set_tile(&w, 10, 12, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 13, 12, (uint16_t)TR_TILE_MUSHROOMS, 1);
    set_tile(&w, 10, 14, (uint16_t)TR_TILE_MUD, 1);
    set_tile(&w, 7, 14, (uint16_t)TR_TILE_MUSHROOM_TREES, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_OK, "slush conversions rc");
    check_i32((int32_t)tile_type_at(&w, 4, 8), TR_TILE_SLUSH, "silt -> slush");
    check_i32((int32_t)tile_type_at(&w, 5, 8), TR_TILE_ICE, "stone -> ice");
    check_i32((int32_t)tile_type_at(&w, 6, 8), TR_TILE_SLUSH,
              "mud without biome -> slush");
    check_i32((int32_t)tile_type_at(&w, 7, 8), TR_TILE_SLUSH,
              "inactive silt still converts");
    check_i32((int32_t)tile_type_at(&w, 20, 8), TR_TILE_STONE,
              "x==snowMaxX exclusive");
    check_i32((int32_t)tile_type_at(&w, 5, 7), TR_TILE_STONE,
              "y < snowTop untouched");
    check_i32((int32_t)tile_type_at(&w, 3, 8), TR_TILE_STONE,
              "x < snowMinX untouched");
    check_i32((int32_t)tile_type_at(&w, 16, 12), TR_TILE_MUD,
              "mud near jungle grass 60 kept");
    check_i32((int32_t)tile_type_at(&w, 16, 10), TR_TILE_MUD,
              "mud near mushroom grass 70 kept");
    check_i32((int32_t)tile_type_at(&w, 10, 12), TR_TILE_MUD,
              "mud near mushrooms 71 kept");
    check_i32((int32_t)tile_type_at(&w, 10, 14), TR_TILE_MUD,
              "mud near mushroom trees 72 kept");
    check_u64(sim.gen_rand.draw_count, 0, "slush unit gen unused");
    check_u64(sim.main_rand.draw_count, 0, "slush unit main unused");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 3);
    sim.snow_top = 8;
    sim.snow_bottom = 10;
    for (y = 8; y < 10; y++) {
        g_snow_min[y] = (y == 8) ? 4 : 12;
        g_snow_max[y] = (y == 8) ? 7 : 15;
    }
    fill(&w, (uint16_t)TR_TILE_STONE, 1);
    check(tr_worldgen_pass_slush(&sim) == TR_WG_OK, "slush y-index rc");
    check_i32((int32_t)tile_type_at(&w, 4, 8), TR_TILE_ICE, "row8 min converts");
    check_i32((int32_t)tile_type_at(&w, 6, 8), TR_TILE_ICE, "row8 last converts");
    check_i32((int32_t)tile_type_at(&w, 7, 8), TR_TILE_STONE, "row8 max exclusive");
    check_i32((int32_t)tile_type_at(&w, 4, 9), TR_TILE_STONE,
              "row9 uses snowMinX[9] not [8]");
    check_i32((int32_t)tile_type_at(&w, 12, 9), TR_TILE_ICE, "row9 min converts");
    check_i32((int32_t)tile_type_at(&w, 14, 9), TR_TILE_ICE, "row9 last converts");
    check_i32((int32_t)tile_type_at(&w, 15, 9), TR_TILE_STONE,
              "row9 max exclusive");
    tr_world_free(&w);
}

static void test_wet_jungle_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    snap_t before;
    snap_t after;
    uint8_t keep_flags;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    sim.gen_world_surface_low = 10.0;
    sim.main_world_surface = 9.0;
    fill(&w, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK,
          "wet no-op low >= surface-1");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet no-op empty y range");
    check_u64(sim.gen_rand.draw_count, 0, "wet no-op gen draws");
    check_u64(sim.main_rand.draw_count, 0, "wet no-op main draws");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 11);
    sim.gen_world_surface_low = 5.9;
    sim.main_world_surface = 8.0;
    fill(&w, 0, 0);
    set_tile(&w, 3, 5, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    set_tile(&w, 3, 7, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    set_tile(&w, 4, 6, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&w, 5, 6, (uint16_t)TR_TILE_JUNGLE_GRASS, 0);
    set_tile(&w, 5, 6, (uint16_t)TR_TILE_JUNGLE_GRASS, 0);
    set_tile(&w, 5, 4, 0, 0);
    set_tile(&w, 6, 5, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    keep_flags = (uint8_t)(1u | TR_LIQUID_SKIP | TR_LIQUID_CHECKING);
    w.liquid[tr_tile_id(&w, 6, 4)].flags = keep_flags;
    w.liquid[tr_tile_id(&w, 6, 3)].flags = keep_flags;
    w.liquid[tr_tile_id(&w, 6, 4)].amount = 17;
    w.liquid[tr_tile_id(&w, 6, 3)].amount = 9;
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet unit rc");
    check_i32((int32_t)liquid_amount_at(&w, 3, 4), 255, "wet y-1 amount 255");
    check_i32((int32_t)liquid_amount_at(&w, 3, 3), 255, "wet y-2 amount 255");
    check_i32((int32_t)liquid_amount_at(&w, 3, 6), 0, "wet later grass unused");
    check_i32((int32_t)liquid_amount_at(&w, 4, 5), 0, "wet stone first no fill");
    check_i32((int32_t)liquid_amount_at(&w, 4, 4), 0, "wet stone first y-2");
    check_i32((int32_t)liquid_amount_at(&w, 6, 4), 255, "wet keeps writing amount");
    check_i32((int32_t)liquid_amount_at(&w, 6, 3), 255, "wet y-2 amount overwrite");
    check_i32((int32_t)liquid_flags_at(&w, 6, 4), (int32_t)keep_flags,
              "wet preserves liquid type/skip/checking y-1");
    check_i32((int32_t)liquid_flags_at(&w, 6, 3), (int32_t)keep_flags,
              "wet preserves liquid type/skip/checking y-2");
    check_i32((int32_t)tr_f64_to_i32(5.9), 5, "worldSurfaceLow trunc toward 0");
    check_u64(sim.gen_rand.draw_count, 0, "wet unit gen unused");
    check_u64(sim.main_rand.draw_count, 0, "wet unit main unused");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 11);
    sim.gen_world_surface_low = 5.0;
    sim.main_world_surface = 8.1;
    fill(&w, 0, 0);
    set_tile(&w, 2, 7, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet y<7.1 includes 7");
    check_i32((int32_t)liquid_amount_at(&w, 2, 6), 255, "wet surface-1.0 includes 7");
    check_i32((int32_t)liquid_amount_at(&w, 2, 5), 255, "wet y=7 writes y-2");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 11);
    sim.gen_world_surface_low = 5.0;
    sim.main_world_surface = 8.0;
    fill(&w, 0, 0);
    set_tile(&w, 2, 7, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet y<7.0 excludes 7");
    check_i32((int32_t)liquid_amount_at(&w, 2, 6), 0, "wet exclusive surface-1");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 11);
    sim.gen_world_surface_low = 5.0;
    sim.main_world_surface = 8.0;
    fill(&w, 0, 0);
    set_tile(&w, 1, 6, (uint16_t)TR_TILE_JUNGLE_GRASS, 0);
    set_tile(&w, 1, 6, (uint16_t)TR_TILE_JUNGLE_GRASS, 0);
    w.tile_type[tr_tile_id(&w, 1, 6)] = (uint16_t)TR_TILE_JUNGLE_GRASS;
    w.state[tr_tile_id(&w, 1, 6)].bits &= ~TR_STATE_ACTIVE;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_wet_jungle(&sim) == TR_WG_OK, "wet inactive grass skip");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "wet inactive type 60 is not first active");
    tr_world_free(&w);
}

static void test_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    snap_t sa;
    snap_t sb;
    int32_t y;

    setup_unit(&a, &wa, UNIT_W, UNIT_H, 99);
    setup_unit(&b, &wb, UNIT_W, UNIT_H, 99);
    a.snow_top = 8;
    b.snow_top = 8;
    a.snow_bottom = 14;
    b.snow_bottom = 14;
    for (y = 8; y < 14; y++) {
        g_snow_min[y] = 4;
        g_snow_max[y] = 12;
    }
    fill(&wa, (uint16_t)TR_TILE_STONE, 1);
    fill(&wb, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&wa, 5, 9, (uint16_t)TR_TILE_SILT, 1);
    set_tile(&wb, 5, 9, (uint16_t)TR_TILE_SILT, 1);
    check(tr_worldgen_pass_slush(&a) == TR_WG_OK, "slush det a");
    /* restore shared snow arrays after first pass, then rebuild b's band */
    for (y = 8; y < 14; y++) {
        g_snow_min[y] = 4;
        g_snow_max[y] = 12;
    }
    check(tr_worldgen_pass_slush(&b) == TR_WG_OK, "slush det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "slush repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, UNIT_W, UNIT_H, 99);
    setup_unit(&b, &wb, UNIT_W, UNIT_H, 99);
    a.gen_world_surface_low = 6.0;
    b.gen_world_surface_low = 6.0;
    a.main_world_surface = 12.0;
    b.main_world_surface = 12.0;
    fill(&wa, 0, 0);
    fill(&wb, 0, 0);
    set_tile(&wa, 8, 8, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    set_tile(&wb, 8, 8, (uint16_t)TR_TILE_JUNGLE_GRASS, 1);
    check(tr_worldgen_pass_wet_jungle(&a) == TR_WG_OK, "wet det a");
    check(tr_worldgen_pass_wet_jungle(&b) == TR_WG_OK, "wet det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "wet jungle repeated determinism");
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

static int run_boundary(int32_t pass_id, const char *in_path,
                        const char *out_path, const char *sidecar_path,
                        int (*fn)(tr_worldgen_sim_t *), const char *tag)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    sidecar_t sc;
    int rc;
    char diag[512];
    FILE *diagf;

    if (!identity_matches(in_path) || !identity_matches(out_path)) {
        fprintf(stderr, "FAIL %s fixture identity hash\n", tag);
        return 1;
    }
    if (load_sidecar(sidecar_path, &sc) != 0) {
        fprintf(stderr, "FAIL %s load sidecar %s\n", tag, sidecar_path);
        return 1;
    }
    if (sc.pass_id != pass_id) {
        fprintf(stderr, "FAIL %s sidecar pass_id=%d want=%d\n", tag,
                (int)sc.pass_id, (int)pass_id);
        return 1;
    }

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s init %d\n", tag, rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, in_path);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s load %s rc=%d\n", tag, in_path, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL %s effective_seed=%d\n", tag,
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.remix || sim.identity.drunk || sim.identity.zenith) {
        fprintf(stderr, "FAIL %s fixture is not classic\n", tag);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    seed_pass_streams(&sim);
    sim.last_pass_id = pass_id;
    rc = fn(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s pass rc=%d\n", tag, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL %s rng overflow\n", tag);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (match_sidecar(&sim, &sc, tag) != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL %s tmpfile\n", tag);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, out_path, diagf);
    (void)copy_first_line(diagf, diag, sizeof(diag));
    replay_diag(diagf, stderr);
    fclose(diagf);

    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s match rc=%d first=%s\n", tag, rc,
                diag[0] != '\0' ? diag : "(empty)");
        print_rng(tag, &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS %s first_mismatch=null ", tag);
    print_rng(tag, &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_fail_closed();
    test_slush_access_order();
    test_math_max();
    test_wet_numeric();
    test_slush_unit();
    test_wet_jungle_unit();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit slush wet_jungle\n");

    if (run_boundary(33, B033, B034, SIDECAR_033, tr_worldgen_pass_slush,
                     "slush b033->b034") != 0)
        return 1;
    if (run_boundary(46, B046, B047, SIDECAR_046, tr_worldgen_pass_wet_jungle,
                     "wet_jungle b046->b047") != 0)
        return 1;

    printf("classic_only=1 other_mode_parity=not_claimed\n");
    return 0;
}
