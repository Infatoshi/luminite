#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_ice_helpers.h"
#include "terraria/worldgen_pass_056_ice.h"
#include "terraria/worldgen_sim.h"

#define B056 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b056"
#define B057 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b057"

enum {
    SMALL_W = 80,
    SMALL_H = 150,
    SURF_Y = 20,
    ROCK_Y = 80,
    SEED = 12345,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_THIN_ICE = 162,
    TR_TILE_EBONSANDSTONE = 226
};

static int g_fails;
static int g_exact_parity;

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
        if (state == 3) {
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
    }
    code[code_n] = 0;
    free(text);
    if (strstr(code, "malloc") != NULL || strstr(code, "calloc") != NULL
        || strstr(code, "realloc") != NULL
        || strstr(code, "aligned_alloc") != NULL
        || strstr(code, "posix_memalign") != NULL
        || strstr(code, "mmap") != NULL || strstr(code, "free") != NULL
        || strstr(code, "grow_") != NULL || strstr(code, "_grow") != NULL
        || strstr(code, "alloc_") != NULL || strstr(code, "_alloc") != NULL
        || strstr(code, "(*)(") != NULL || strstr(code, ")(*") != NULL) {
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

static void fill_all(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = type;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            w->state[id].bits = active ? TR_STATE_ACTIVE : 0;
        }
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
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    sim->gen_rock_layer = (double)ROCK_Y;
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int active_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void put_water(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = 0;
    w->liquid[id].amount = 255;
    w->liquid[id].flags = 0;
    w->state[id].bits = 0;
}

static void put_snow(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = (uint16_t)TR_TILE_SNOW;
    w->liquid[id].amount = 0;
    w->liquid[id].flags = 0;
    w->state[id].bits = TR_STATE_ACTIVE;
}

static void test_allocators(void)
{
    char *body;

    check(scan_tokens("hellstone/include/terraria/worldgen_pass_056_ice.h")
              == 0,
          "pass header closed tokens");
    check(scan_tokens("hellstone/include/terraria/worldgen_ice_helpers.h")
              == 0,
          "helper header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_056_ice.c") == 0,
          "pass body closed tokens");
    check(scan_tokens("hellstone/src/worldgen/ice_helpers.c") == 0,
          "helper body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_056_ice.c");
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "10056") != NULL, "cites pass lambda");
        check(strstr(body, "tr_f64_to_i32") != NULL, "casts Main.worldSurface");
        check(strstr(body, "TR_P56_Y_BOTTOM_PAD") != NULL,
              "maxTilesY-100 pad");
        check(strstr(body, "tr_worldgen_make_watery_ice_thing") != NULL,
              "calls MakeWateryIceThing");
        check(strstr(body, "tile_solid[TR_TILE_THIN_ICE]") != NULL,
              "clears tileSolid 162");
        check(strstr(body, "tile_solid[TR_TILE_EBONSANDSTONE]") != NULL,
              "clears tileSolid 226");
        free(body);
    }
    body = read_all("hellstone/src/worldgen/ice_helpers.c");
    check(body != NULL, "read helper body");
    if (body != NULL) {
        check(strstr(body, "58897") != NULL, "cites MakeWateryIceThing");
        check(strstr(body, "INTEGRATE") != NULL, "marks PlaceTile stand-in");
        check(strstr(body, "61818") != NULL, "cites IcesSnow merge");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_056_ice(NULL), TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_056_ice(&sim), TR_WG_ERR_INVAL, "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_056_ice(&sim), TR_WG_ERR_INVAL, "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_056_ice(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_056_ice(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "notTheBees");
    sim.identity.not_the_bees = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_056_ice(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    teardown(&sim, &world);
}

static void test_tile_solid_and_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t y_lo;
    size_t id20;
    size_t id19;
    size_t id50;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "range setup");
    fill_all(&world, 0, 0);
    sim.main_world_surface = 20.7;
    y_lo = tr_f64_to_i32(sim.main_world_surface);
    check_i32(y_lo, 20, "worldSurface truncates toward zero");
    check_i32((int32_t)((uint32_t)SMALL_H - 100u), 50, "maxTilesY-100");

    put_water(&world, 15, 19);
    put_snow(&world, 15, 20);
    put_water(&world, 16, 20);
    put_snow(&world, 16, 21);
    put_water(&world, 17, 49);
    put_snow(&world, 17, 50);
    put_water(&world, 18, 50);
    put_snow(&world, 18, 51);

    check_i32(tr_worldgen_pass_056_ice(&sim), TR_WG_OK, "range run");
    check_i32((int32_t)sim.tile_solid[TR_TILE_THIN_ICE], 0, "tileSolid 162");
    check_i32((int32_t)sim.tile_solid[TR_TILE_EBONSANDSTONE], 0,
              "tileSolid 226");
    check_u64(sim.main_rand.draw_count, 0, "Main unused");

    id19 = tr_tile_id(&world, 15, 19);
    id20 = tr_tile_id(&world, 16, 20);
    id50 = tr_tile_id(&world, 18, 50);
    check(world.liquid[id19].amount == 255
              && !active_xy(&world, 15, 19),
          "y below worldSurface is not visited");
    check(type_at(&world, 16, 20) == (uint16_t)TR_TILE_THIN_ICE
              || active_xy(&world, 16, 20),
          "y at (int)worldSurface can freeze");
    check(world.liquid[id50].amount == 255
              && type_at(&world, 18, 50) != (uint16_t)TR_TILE_THIN_ICE,
          "y at maxTilesY-100 is excluded");
    (void)id20;
    teardown(&sim, &world);
}

static void test_helper_floor_types(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "helper setup");
    fill_all(&world, 0, 0);
    put_water(&world, 20, 30);
    put_snow(&world, 20, 31);
    check_i32(tr_worldgen_make_watery_ice_thing(&sim, 20, 30), TR_WG_OK,
              "snow floor");
    check(type_at(&world, 20, 30) == (uint16_t)TR_TILE_THIN_ICE,
          "snow floor places 162");

    fill_all(&world, 0, 0);
    put_water(&world, 20, 30);
    {
        size_t id = tr_tile_id(&world, 20, 31);

        world.tile_type[id] = (uint16_t)TR_TILE_ICE;
        world.state[id].bits = TR_STATE_ACTIVE;
    }
    check_i32(tr_worldgen_make_watery_ice_thing(&sim, 20, 30), TR_WG_OK,
              "ice floor");
    check(type_at(&world, 20, 30) == (uint16_t)TR_TILE_THIN_ICE,
          "ice floor places 162");

    fill_all(&world, 0, 0);
    put_water(&world, 20, 30);
    {
        size_t id = tr_tile_id(&world, 20, 31);

        world.tile_type[id] = 1;
        world.state[id].bits = TR_STATE_ACTIVE;
    }
    check_i32(tr_worldgen_make_watery_ice_thing(&sim, 20, 30), TR_WG_OK,
              "stone floor");
    check(type_at(&world, 20, 30) != (uint16_t)TR_TILE_THIN_ICE,
          "stone floor does not freeze");
    teardown(&sim, &world);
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

static int pass_056_entry(tr_worldgen_sim_t *sim)
{
    return tr_worldgen_pass_056_ice(sim);
}

static void register_pass_056(void)
{
    size_t count = 0;
    tr_worldgen_pass_info_t *table;

    table = (tr_worldgen_pass_info_t *)tr_worldgen_pass_table(&count);
    if (table != NULL && count > 56)
        table[56].fn = pass_056_entry;
}

static int run_exact(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B056);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b056 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 56;
    rc = tr_worldgen_pass_056_ice(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B057, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d gen_draws=%llu "
                        "gen_state=%016llx\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
    tr_worldgen_sim_free(&sim);
    return 1;
}

static int run_exact_driver(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;

    register_pass_056();
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B056);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b056 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 56, 57);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B057, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver match rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("driver_exact=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    int driver_ok;

    test_allocators();
    test_inval();
    test_secret();
    test_tile_solid_and_range();
    test_helper_floor_types();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit ice pass 56\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    if (!g_exact_parity)
        return 1;
    driver_ok = run_exact_driver();
    printf("driver_exact=%d\n", driver_ok);
    return driver_ok ? 0 : 1;
}
