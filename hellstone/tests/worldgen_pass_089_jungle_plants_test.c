#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_089_jungle_plants.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B089 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b089"
#define B090 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b090"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    SURF_Y = 20,
    ROCK_Y = 50,
    SEED = 12345,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_JUNGLE_PLANTS_SHORT = 61,
    TR_TILE_JUNGLE_VINE = 62,
    TR_TILE_JUNGLE_PLANTS = 233,
    SIDECAR_DRAWS = 909891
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
                continue;
            }
            continue;
        }
        if (state == 3) {
            if (ch == '\\') {
                i++;
                continue;
            }
            if (ch == quote)
                state = 0;
            continue;
        }
    }
    code[code_n] = 0;
    free(text);

    if (strstr(code, "malloc(") != NULL || strstr(code, "calloc(") != NULL
        || strstr(code, "realloc(") != NULL || strstr(code, "free(") != NULL) {
        free(code);
        return 1;
    }
    free(code);
    return 0;
}

static void fill_tables(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    for (i = 0; i < sim->tile_solid_top_len; i++)
        sim->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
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
    sim->dungeon_side = 1;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    sim->gen_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface_high = (double)SURF_Y;
    sim->gen_world_surface_low = (double)SURF_Y;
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

static const char *first_existing(const char *a, const char *b)
{
    FILE *f;

    f = fopen(a, "rb");
    if (f != NULL) {
        fclose(f);
        return a;
    }
    return b;
}

static void test_allocators(void)
{
    const char *h_pass = first_existing(
        "include/terraria/worldgen_pass_089_jungle_plants.h",
        "hellstone/include/terraria/worldgen_pass_089_jungle_plants.h");
    const char *c_pass = first_existing(
        "src/worldgen/pass_089_jungle_plants.c",
        "hellstone/src/worldgen/pass_089_jungle_plants.c");

    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_089_jungle_plants(NULL), TR_WG_ERR_INVAL,
              "null sim");
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.world = NULL;
        check_i32(tr_worldgen_pass_089_jungle_plants(&sim), TR_WG_ERR_INVAL,
                  "null world");
        teardown(&sim, &world);
    }
}

static void place_grass_row(tr_world_t *world, int32_t x0, int32_t x1, int32_t y)
{
    int32_t x;

    for (x = x0; x <= x1; x++) {
        size_t id = tr_tile_id(world, x, y);

        world->tile_type[id] = (uint16_t)TR_TILE_JUNGLE_GRASS;
        world->state[id].bits = TR_STATE_ACTIVE;
    }
}

static void test_place_3x2(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    size_t id;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    place_grass_row(&world, 19, 21, 21);
    rc = tr_worldgen_place_jungle_plant(&sim, 20, 20, TR_TILE_JUNGLE_PLANTS, 2,
                                        0);
    check_i32(rc, TR_WG_OK, "place 3x2");
    id = tr_tile_id(&world, 20, 20);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "3x2 origin active");
    check_i32((int32_t)world.tile_type[id], TR_TILE_JUNGLE_PLANTS, "3x2 type");
    check_i32((int32_t)world.state[id].frame_x, 54 * 2 + 18, "3x2 origin fx");
    check_i32((int32_t)world.state[id].frame_y, 18, "3x2 origin fy");
    id = tr_tile_id(&world, 19, 19);
    check_i32((int32_t)world.state[id].frame_x, 54 * 2, "3x2 top-left fx");
    check_i32((int32_t)world.state[id].frame_y, 0, "3x2 top-left fy");
    id = tr_tile_id(&world, 21, 20);
    check_i32((int32_t)world.state[id].frame_x, 54 * 2 + 36, "3x2 bot-right fx");

    rc = tr_worldgen_tile_frame(&sim, 20, 20, 0);
    check_i32(rc, TR_WG_OK, "frame valid 3x2");
    id = tr_tile_id(&world, 20, 20);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "3x2 stays after frame");

    teardown(&sim, &world);
}

static void test_place_2x2(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    size_t id;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    place_grass_row(&world, 19, 20, 21);
    rc = tr_worldgen_place_jungle_plant(&sim, 20, 20, TR_TILE_JUNGLE_PLANTS, 3,
                                        1);
    check_i32(rc, TR_WG_OK, "place 2x2");
    id = tr_tile_id(&world, 20, 20);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "2x2 origin active");
    check_i32((int32_t)world.tile_type[id], TR_TILE_JUNGLE_PLANTS, "2x2 type");
    check_i32((int32_t)world.state[id].frame_x, 36 * 3 + 18, "2x2 origin fx");
    check_i32((int32_t)world.state[id].frame_y, 36 + 18, "2x2 origin fy");
    id = tr_tile_id(&world, 19, 19);
    check_i32((int32_t)world.state[id].frame_x, 36 * 3, "2x2 top-left fx");
    check_i32((int32_t)world.state[id].frame_y, 36, "2x2 top-left fy");

    rc = tr_worldgen_tile_frame(&sim, 20, 20, 0);
    check_i32(rc, TR_WG_OK, "frame valid 2x2");

    teardown(&sim, &world);
}

static void test_replace_plants(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    size_t id;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    place_grass_row(&world, 19, 21, 21);
    id = tr_tile_id(&world, 20, 20);
    world.tile_type[id] = (uint16_t)TR_TILE_JUNGLE_PLANTS_SHORT;
    world.state[id].bits = TR_STATE_ACTIVE;
    id = tr_tile_id(&world, 20, 19);
    world.tile_type[id] = (uint16_t)TR_TILE_JUNGLE_VINE;
    world.state[id].bits = TR_STATE_ACTIVE;

    rc = tr_worldgen_place_jungle_plant(&sim, 20, 20, TR_TILE_JUNGLE_PLANTS, 0,
                                        0);
    check_i32(rc, TR_WG_OK, "replace short plant and vine");
    id = tr_tile_id(&world, 20, 20);
    check_i32((int32_t)world.tile_type[id], TR_TILE_JUNGLE_PLANTS,
              "replaced with 233");

    teardown(&sim, &world);
}

static void test_blocked(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    size_t id;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    place_grass_row(&world, 19, 21, 21);
    id = tr_tile_id(&world, 20, 20);
    world.tile_type[id] = 1;
    world.state[id].bits = TR_STATE_ACTIVE;

    rc = tr_worldgen_place_jungle_plant(&sim, 20, 20, TR_TILE_JUNGLE_PLANTS, 0,
                                        0);
    check_i32(rc, TR_WG_OK, "blocked 3x2 returns ok");
    check_i32((int32_t)world.tile_type[id], 1, "stone not replaced");

    teardown(&sim, &world);
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    sim->verify = false;
    (void)tr_rng_stream_set_verify(&sim->gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim->main_rand, NULL, 0);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;
    char diag[256];

    *gen_draws = 0;
    *gen_state = 0;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B089);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b089 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 89;
    rc = tr_worldgen_pass_089_jungle_plants(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    *gen_draws = sim.gen_rand.draw_count;
    *gen_state = tr_rng_state_digest(&sim.gen_rand);
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL exact rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_draws != (uint64_t)SIDECAR_DRAWS) {
        fprintf(stderr, "exact_parity=0 sidecar draws got=%llu want=%d\n",
                (unsigned long long)*gen_draws, SIDECAR_DRAWS);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_state != 0xee9fde0ba7b9c0dcull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=ee9fde0ba7b9c0dc\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != 0x89d026f9415abfbfull) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=89d026f9415abfbf\n",
                (unsigned long long)sim.gen_rand.oracle_digest);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.main_rand.draw_count != 0) {
        fprintf(stderr, "exact_parity=0 main draws=%llu\n",
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B090, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        rewind(diagf);
        if (fgets(diag, sizeof(diag), diagf) != NULL) {
            size_t len = strlen(diag);
            if (len > 0 && diag[len - 1] == '\n')
                diag[len - 1] = '\0';
        }
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr,
                "exact_parity=0 match_rc=%d first=%s gen_draws=%llu "
                "gen_state=%016llx\n",
                rc, diag[0] != '\0' ? diag : "(empty)",
                (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)*gen_draws, (unsigned long long)*gen_state);
    tr_worldgen_sim_free(&sim);
    return 1;
}

static int run_exact_driver(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;
    char diag[256];

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B089);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b089 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 89, 90);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B090, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        rewind(diagf);
        if (fgets(diag, sizeof(diag), diagf) != NULL) {
            size_t len = strlen(diag);
            if (len > 0 && diag[len - 1] == '\n')
                diag[len - 1] = '\0';
        }
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver match b090 rc=%d diag=%s\n", rc, diag);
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
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int driver_ok;

    test_allocators();
    test_inval();
    test_place_3x2();
    test_place_2x2();
    test_replace_plants();
    test_blocked();

    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit jungle plants pass 89\n");

    g_exact_parity = run_exact(&gen_draws, &gen_state);
    printf("exact_parity=%d\n", g_exact_parity);
    if (!g_exact_parity)
        return 1;

    driver_ok = run_exact_driver();
    printf("driver_exact=%d\n", driver_ok);
    return driver_ok ? 0 : 1;
}
