#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_021_floating_islands.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SMALL_W = 800,
    SMALL_H = 320,
    STD_W = 4200,
    STD_H = 320,
    SURF_Y = 250,
    SEED = 12345,
    SITE_P21_X = 2150,
    SITE_P21_Y = 2151,
    SITE_CLOUD_NUM = 2100,
    CALL_CAP = 262144,
    ISLAND_CAP = 30
};

static int g_fails;
static tr_rng_call_t g_calls[CALL_CAP];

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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static char *read_all(const char *path)
{
    FILE *f;
    char *text;
    long len;

    f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len <= 0) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    text = (char *)malloc((size_t)len + 1u);
    if (text == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(text, 1, (size_t)len, f) != (size_t)len) {
        free(text);
        fclose(f);
        return NULL;
    }
    text[len] = 0;
    fclose(f);
    return text;
}

static int scan_tokens(const char *path)
{
    char *text;
    char *code;
    size_t n;
    size_t i;
    size_t code_n = 0;
    int state = 0;
    char quote = 0;
    int escape = 0;

    text = read_all(path);
    if (text == NULL) {
        fprintf(stderr, "FAIL missing %s\n", path);
        return 1;
    }
    n = strlen(text);
    code = (char *)malloc(n + 1u);
    if (code == NULL) {
        free(text);
        return 1;
    }
    for (i = 0; i < n; i++) {
        char ch = text[i];
        char nxt = (i + 1 < n) ? text[i + 1] : 0;

        if (state == 0) {
            if (ch == '/' && nxt == '/') {
                state = 1;
                i++;
                continue;
            }
            if (ch == '/' && nxt == '*') {
                state = 2;
                i++;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                state = 3;
                quote = ch;
                continue;
            }
            code[code_n++] = ch;
            continue;
        }
        if (state == 1) {
            if (ch == '\n')
                state = 0;
            continue;
        }
        if (state == 2) {
            if (ch == '*' && nxt == '/') {
                state = 0;
                i++;
            }
            continue;
        }
        if (escape) {
            escape = 0;
            continue;
        }
        if (ch == '\\') {
            escape = 1;
            continue;
        }
        if (ch == quote)
            state = 0;
    }
    code[code_n] = 0;
    free(text);
    if (strstr(code, "stdlib.h") != NULL
        || strstr(code, "malloc") != NULL
        || strstr(code, "calloc") != NULL
        || strstr(code, "realloc") != NULL
        || strstr(code, "aligned_alloc") != NULL
        || strstr(code, "posix_memalign") != NULL
        || strstr(code, "mmap") != NULL
        || strstr(code, "free") != NULL
        || strstr(code, "grow_") != NULL
        || strstr(code, "_grow") != NULL
        || strstr(code, "alloc_") != NULL
        || strstr(code, "_alloc") != NULL
        || strstr(code, "(*)(") != NULL
        || strstr(code, ")(*") != NULL) {
        fprintf(stderr, "FAIL allocator or indirect token in %s\n", path);
        free(code);
        return 1;
    }
    free(code);
    return 0;
}

static void fill_tables(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    for (i = 0; i < sim->tile_solid_top_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
}

static void fill_surface(tr_world_t *w, int32_t y0, int32_t x0, int32_t x1)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if (x >= x0 && x < x1 && y >= y0) {
                w->tile_type[id] = (uint16_t)TR_TILE_CORE_DIRT;
                w->state[id].bits = TR_STATE_ACTIVE;
            } else {
                w->tile_type[id] = 0;
                w->state[id].bits = 0;
            }
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
        }
    }
}

static void poison_islands(tr_worldgen_sim_t *sim)
{
    int32_t i;

    sim->num_island_houses = 7;
    sim->sky_island_house_count = 9;
    for (i = 0; i < ISLAND_CAP; i++) {
        sim->floating_island_house_x[i] = -1;
        sim->floating_island_house_y[i] = -1;
        sim->floating_island_style[i] = 99;
        sim->sky_lake[i] = true;
    }
}

static int setup_dim(tr_worldgen_sim_t *sim, tr_world_t *world, int32_t width,
                     int32_t height)
{
    tr_worldgen_identity_t id;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = width;
    id.max_tiles_y = height;
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, width, height) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    fill_tables(sim);
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = false;
    sim->liquid.cur_max_liquid = sim->liquid.max_liquid;
    sim->main_world_surface = 270.0;
    sim->gen_world_surface = 270.0;
    sim->gen_world_surface_low = 260.0;
    sim->gen_world_surface_high = 280.0;
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    poison_islands(sim);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static uint32_t count_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint32_t n = 0;
    uint64_t i;
    uint64_t lim;

    if (s->calls == NULL)
        return 0;
    lim = s->call_count;
    if (lim > s->call_cap)
        lim = s->call_cap;
    for (i = 0; i < lim; i++) {
        if (s->calls[i].site == site)
            n++;
    }
    return n;
}

static int count_active_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                && w->tile_type[id] == type)
                n++;
        }
    }
    return n;
}

static int count_wall(const tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->wall_type[tid(w, x, y)] == wall)
                n++;
        }
    }
    return n;
}

static int abs_i32(int32_t x)
{
    if (x < 0)
        return (int32_t)(0u - (uint32_t)x);
    return x;
}

static void test_allocators(void)
{
    check(scan_tokens("hellstone/include/terraria/worldgen_pass_021_floating_islands.h")
              == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_021_floating_islands.c") == 0,
          "body closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_021_floating_islands(NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_surface(&world, SURF_Y, 0, SMALL_W);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_INVAL,
              "max_x 0");
    check_i32(sim.num_island_houses, 7, "inval leaves house count");
    check_i32(sim.sky_island_house_count, 9, "inval leaves sky count");
    teardown(&sim, &world);
}

static void test_secret_reject(void)
{
    bool *flags[8];
    int i;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;
    uint64_t main0;
    char hash0[17];
    char hash1[17];

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_surface(&world, SURF_Y, 200, 240);
    flags[0] = &sim.identity.remix;
    flags[1] = &sim.identity.drunk;
    flags[2] = &sim.identity.dont_starve;
    flags[3] = &sim.identity.tenth_anniversary;
    flags[4] = &sim.identity.not_the_bees;
    flags[5] = &sim.identity.for_the_worthy;
    flags[6] = &sim.identity.no_traps;
    flags[7] = &sim.identity.zenith;
    tr_world_hash(&world, hash0);
    gen0 = sim.gen_rand.draw_count;
    main0 = sim.main_rand.draw_count;
    for (i = 0; i < 8; i++) {
        if (flags[i] == &sim.identity.tenth_anniversary
            || flags[i] == &sim.identity.for_the_worthy
            || flags[i] == &sim.identity.drunk)
            continue;
        *flags[i] = true;
        check_i32(tr_worldgen_pass_021_floating_islands(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "secret reject");
        check(sim.gen_rand.draw_count == gen0, "secret no gen RNG");
        check(sim.main_rand.draw_count == main0, "secret no main RNG");
        check_i32(sim.num_island_houses, 7, "secret does not reset houses");
        check_i32(sim.sky_island_house_count, 9, "secret does not reset sky");
        tr_world_hash(&world, hash1);
        check(memcmp(hash0, hash1, 17) == 0, "secret does not mutate tiles");
        *flags[i] = false;
    }
    teardown(&sim, &world);
}

static void test_capacity(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;
    char hash0[17];
    char hash1[17];

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "capacity setup");
    fill_surface(&world, SURF_Y, 200, 240);
    sim.sky_lakes = 31;
    tr_world_hash(&world, hash0);
    gen0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_OVERFLOW,
              "31 lakes overflow 30-cap");
    check(sim.gen_rand.draw_count == gen0, "capacity no RNG");
    check_i32(sim.num_island_houses, 7, "capacity does not reset houses");
    check_i32(sim.sky_island_house_count, 9, "capacity does not reset sky");
    tr_world_hash(&world, hash1);
    check(memcmp(hash0, hash1, 17) == 0, "capacity does not mutate tiles");
    teardown(&sim, &world);
}

static void test_liquid_capacity(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_liquid_t *saved;
    int32_t saved_cap;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "liquid setup");
    fill_surface(&world, SURF_Y, 200, 240);
    saved = sim.liquids;
    saved_cap = sim.liquid_cap;
    gen0 = sim.gen_rand.draw_count;
    sim.liquids = NULL;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_INVAL,
              "null liquids");
    check(sim.gen_rand.draw_count == gen0, "null liquids no RNG");
    check_i32(sim.num_island_houses, 7, "null liquids no reset");
    sim.liquids = saved;
    sim.liquid_cap = 0;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_OVERFLOW,
              "zero liquid cap");
    check(sim.gen_rand.draw_count == gen0, "zero liquid cap no RNG");
    sim.liquid_cap = saved_cap;
    teardown(&sim, &world);
}

static void test_tile_bounds(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "bounds setup");
    fill_surface(&world, SURF_Y, 200, 240);
    gen0 = sim.gen_rand.draw_count;
    sim.main_world_surface = 10000.0;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_RANGE,
              "Y scan exceeds height");
    check(sim.gen_rand.draw_count == gen0, "tile bounds no RNG");
    check_i32(sim.num_island_houses, 7, "tile bounds no reset");
    sim.main_world_surface = 270.0;
    sim.identity.max_tiles_x = SMALL_W + 50;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_RANGE,
              "identity wider than world");
    check(sim.gen_rand.draw_count == gen0, "wide identity no RNG");
    teardown(&sim, &world);
}

static void test_invalid_next_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "next-range setup");
    fill_surface(&world, SURF_Y, 0, SMALL_W);
    gen0 = sim.gen_rand.draw_count;
    sim.identity.max_tiles_x = 200;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_RANGE,
              "center band covers X Next");
    check(sim.gen_rand.draw_count == gen0, "invalid Next no RNG");
    check_i32(sim.num_island_houses, 7, "invalid Next no reset");
    teardown(&sim, &world);
}

static void test_surface_low_nan(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "surface-low setup");
    fill_surface(&world, SURF_Y, 200, 240);
    gen0 = sim.gen_rand.draw_count;
    sim.gen_world_surface_low = NAN;
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_ERR_RANGE,
              "NaN worldSurfaceLow");
    check(sim.gen_rand.draw_count == gen0, "NaN surface low no RNG");
    check_i32(sim.num_island_houses, 7, "NaN surface low no reset");
    teardown(&sim, &world);
}

static void test_retry(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint32_t xs;
    uint32_t ys;
    int32_t i;
    char hash0[17];
    char hash1[17];

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "retry setup");
    fill_surface(&world, SURF_Y, 0, 0);
    tr_world_hash(&world, hash0);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "retry verify");
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_OK,
              "retry exhausts");
    check_i32(sim.num_island_houses, 0, "retry places none");
    check_i32(sim.sky_island_house_count, 0, "retry resets sky count");
    xs = count_site(&sim.gen_rand, (uint32_t)SITE_P21_X);
    ys = count_site(&sim.gen_rand, (uint32_t)SITE_P21_Y);
    check(xs >= (uint32_t)(SMALL_W - 1), "retry draws X each attempt");
    check_u64((uint64_t)ys, 0, "retry never reaches Y Next");
    check(count_site(&sim.gen_rand, (uint32_t)SITE_CLOUD_NUM) == 0,
          "retry never reaches CloudIsland");
    check(sim.main_rand.draw_count == 0, "retry unused Main.rand");
    for (i = 0; i < ISLAND_CAP; i++) {
        check_i32(sim.floating_island_house_x[i], -1, "retry leaves X poison");
        check_i32(sim.floating_island_style[i], 99, "retry leaves style poison");
    }
    tr_world_hash(&world, hash1);
    check(memcmp(hash0, hash1, 17) == 0, "retry does not mutate empty sky");
    teardown(&sim, &world);
}

static void test_prior_x_retry(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "prior-x setup");
    sim.sky_lakes = 2;
    fill_surface(&world, SURF_Y, 210, 211);
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_OK,
              "prior-x pass");
    check_i32(sim.num_island_houses, 1, "second house excluded by prior X");
    check_i32(sim.floating_island_house_x[0], 210, "only column 210 is live");
    check(sim.sky_lake[0], "num948 is 0 so first output is a lake");
    check_i32(sim.floating_island_style[0], 0, "standard lake style 0");
    check_i32(sim.sky_island_house_count, 0, "skyIslandHouseCount stays 0");
    check_i32(sim.floating_island_house_x[1], -1, "second slot unwritten");
    teardown(&sim, &world);
}

static int houses_spaced(const tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t j;
    int32_t mid = sim->identity.max_tiles_x / 2;

    for (i = 0; i < sim->num_island_houses; i++) {
        int32_t x = sim->floating_island_house_x[i];
        int32_t y = sim->floating_island_house_y[i];
        int32_t cap;

        if (x > mid - 150 && x < mid + 150)
            return 0;
        cap = (int32_t)tr_f64_to_i32(sim->gen_world_surface_low) - 50;
        if (y > cap)
            return 0;
        for (j = 0; j < i; j++) {
            if (abs_i32(x - sim->floating_island_house_x[j]) < 180)
                return 0;
        }
    }
    return 1;
}

static void test_four_output(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t i;
    int dirt;
    int clouds;
    int walls;
    int32_t want_islands;
    uint32_t ys;

    check(setup_dim(&sim, &world, STD_W, STD_H) == 0, "four setup");
    fill_surface(&world, SURF_Y, 0, STD_W);
    want_islands = tr_f64_to_i32((double)STD_W * 0.0008);
    check_i32(want_islands, 3, "floor(4200*0.0008) is 3");
    check_i32(sim.sky_lakes, 1, "standard skyLakes is 1");
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "four verify");
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_OK,
              "four pass");
    check_i32(sim.num_island_houses, 4, "three islands plus one lake");
    check_i32(sim.sky_island_house_count, 0, "skyIslandHouseCount reset only");
    for (i = 0; i < 3; i++)
        check(!sim.sky_lake[i], "first three are CloudIsland");
    check(sim.sky_lake[3], "fourth is CloudLake");
    for (i = 0; i < 4; i++) {
        check_i32(sim.floating_island_style[i], 0, "standard style 0");
        check(sim.floating_island_house_x[i] >= 0, "X written");
        check(sim.floating_island_house_y[i] >= 90, "Y at least Next min");
    }
    check(houses_spaced(&sim), "center and prior-X exclusions");
    check_i32(sim.floating_island_house_x[4], -1, "slot 4 unwritten");
    check_i32(sim.floating_island_style[4], 99, "slot 4 style poison");
    check(sim.sky_lake[4], "slot 4 skyLake poison");
    dirt = count_active_type(&world, (uint16_t)TR_TILE_CORE_DIRT);
    clouds = count_active_type(&world, (uint16_t)TR_TILE_CORE_CLOUD);
    walls = count_wall(&world, 73);
    check(dirt > 0, "CloudIsland converts some 189 to dirt");
    check(clouds > 0, "islands and lake place cloud 189");
    check(walls > 0, "wall 73 written");
    ys = count_site(&sim.gen_rand, (uint32_t)SITE_P21_Y);
    check_u64((uint64_t)ys, 4, "one Y Next per placed house");
    check(count_site(&sim.gen_rand, (uint32_t)SITE_CLOUD_NUM) >= 4,
          "three CloudIsland then CloudLake RNG");
    check(sim.main_rand.draw_count == 0, "four-output unused Main.rand");
    teardown(&sim, &world);
}

static void test_repeat(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    char ha[17];
    char hb[17];
    int32_t i;

    check(setup_dim(&a, &wa, STD_W, STD_H) == 0, "repeat a");
    check(setup_dim(&b, &wb, STD_W, STD_H) == 0, "repeat b");
    fill_surface(&wa, SURF_Y, 0, STD_W);
    fill_surface(&wb, SURF_Y, 0, STD_W);
    check_i32(tr_worldgen_pass_021_floating_islands(&a), TR_WG_OK, "repeat a run");
    check_i32(tr_worldgen_pass_021_floating_islands(&b), TR_WG_OK, "repeat b run");
    check_i32(a.num_island_houses, b.num_island_houses, "repeat house count");
    for (i = 0; i < a.num_island_houses; i++) {
        check_i32(a.floating_island_house_x[i], b.floating_island_house_x[i],
                  "repeat X");
        check_i32(a.floating_island_house_y[i], b.floating_island_house_y[i],
                  "repeat Y");
        check_i32(a.floating_island_style[i], b.floating_island_style[i],
                  "repeat style");
        check(a.sky_lake[i] == b.sky_lake[i], "repeat skyLake");
    }
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat gen draws");
    check_u64(a.main_rand.draw_count, 0, "repeat a Main unused");
    check_u64(b.main_rand.draw_count, 0, "repeat b Main unused");
    tr_world_hash(&wa, ha);
    tr_world_hash(&wb, hb);
    check(memcmp(ha, hb, 17) == 0, "repeat same world hash");
    teardown(&a, &wa);
    teardown(&b, &wb);
}

static void test_sidecar_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    const tr_rng_call_t *first;
    uint64_t i;
    int saw_y = 0;
    int y_after_x = 1;
    int cloud_after_y = 1;
    int32_t x_lo;
    int32_t x_hi;

    check(setup_dim(&sim, &world, STD_W, STD_H) == 0, "sidecar setup");
    fill_surface(&world, SURF_Y, 0, STD_W);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "sidecar verify");
    check_i32(tr_worldgen_pass_021_floating_islands(&sim), TR_WG_OK,
              "sidecar pass");
    check(sim.gen_rand.call_count > 0, "sidecar recorded gen calls");
    check(sim.gen_rand.call_count <= CALL_CAP, "sidecar buffer held");
    first = &sim.gen_rand.calls[0];
    check(first->site == (uint32_t)SITE_P21_X, "first gen call is X Next");
    check(first->op == (uint8_t)TR_RNG_OP_NEXT_RANGE, "X is Next(min,max)");
    x_lo = tr_f64_to_i32((double)STD_W * 0.1);
    x_hi = tr_f64_to_i32((double)STD_W * 0.9);
    check_i32(first->arg0, x_lo, "X Next min is (int)(maxTilesX*0.1)");
    check_i32(first->arg1, x_hi, "X Next max is (int)(maxTilesX*0.9)");
    for (i = 0; i < sim.gen_rand.call_count && i < CALL_CAP; i++) {
        uint32_t site = sim.gen_rand.calls[i].site;

        if (site == (uint32_t)SITE_P21_Y) {
            if (i == 0)
                y_after_x = 0;
            saw_y = 1;
        }
        if (site == (uint32_t)SITE_CLOUD_NUM && !saw_y)
            cloud_after_y = 0;
    }
    check(saw_y, "Y Next is on the gen sidecar");
    check(y_after_x, "Y Next is after at least one X Next");
    check(cloud_after_y, "CloudIsland RNG follows Y Next");
    check_u64(sim.main_rand.draw_count, 0, "Main sidecar stays zero-call");
    check_u64(sim.main_rand.call_count, 0, "Main sidecar records nothing");
    teardown(&sim, &world);
}

int main(void)
{
    test_allocators();
    test_inval();
    test_secret_reject();
    test_capacity();
    test_liquid_capacity();
    test_tile_bounds();
    test_invalid_next_range();
    test_surface_low_nan();
    test_retry();
    test_prior_x_retry();
    test_four_output();
    test_repeat();
    test_sidecar_order();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_pass_021_floating_islands_test %d checks\n",
                g_fails);
        return 1;
    }
    printf("PASS worldgen_pass_021_floating_islands_test retry capacity secret four-output repeat sidecar-order\n");
    return 0;
}
