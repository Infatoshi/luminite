#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_086_webs_and_honey.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B086 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b086"
#define B087 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b087"

enum {
    SMALL_W = 220,
    SMALL_H = 150,
    SURF_Y = 20,
    ROCK_Y = 80,
    SEED = 12345,
    TR_TILE_STONE = 1,
    TR_TILE_COBWEB = 51,
    TR_WALL_SPIDER = 62,
    TR_WALL_HIVE = 86,
    TR_LIQUID_HONEY = 2,
    SIDECAR_DRAWS = 87604
};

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

static void test_allocators(void)
{
    const char *h_pass = first_existing(
        "include/terraria/worldgen_pass_086_webs_and_honey.h",
        "hellstone/include/terraria/worldgen_pass_086_webs_and_honey.h");
    const char *c_pass = first_existing(
        "src/worldgen/pass_086_webs_and_honey.c",
        "hellstone/src/worldgen/pass_086_webs_and_honey.c");
    char *body;

    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    body = read_all(c_pass);
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "12266") != NULL, "cites pass lambda");
        check(strstr(body, "tr_worldgen_place_tight") != NULL, "PlaceTight");
        check(strstr(body, "tr_worldgen_place_tile") != NULL, "PlaceTile");
        check(strstr(body, "tr_worldgen_tile_frame") != NULL, "TileFrame");
        check(strstr(body, "tile_honey") != NULL, "honey write");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_086_webs_and_honey(NULL), TR_WG_ERR_INVAL,
              "null sim");
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.world = NULL;
        check_i32(tr_worldgen_pass_086_webs_and_honey(&sim), TR_WG_ERR_INVAL,
                  "null world");
        sim.world = &world;
        sim.tile_solid = NULL;
        check_i32(tr_worldgen_pass_086_webs_and_honey(&sim), TR_WG_ERR_INVAL,
                  "null tile_solid");
        teardown(&sim, &world);
    }
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.identity.remix = 1;
        check_i32(tr_worldgen_pass_086_webs_and_honey(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "remix closed");
        sim.identity.remix = 0;
        sim.identity.dont_starve = 1;
        check_i32(tr_worldgen_pass_086_webs_and_honey(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "dontStarve closed");
        teardown(&sim, &world);
    }
}

static void test_honey_and_webs(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id_hive;
    size_t id_web;
    size_t id_solid;
    int rc;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    id_hive = tr_tile_id(&world, 110, 30);
    world.wall_type[id_hive] = (uint16_t)TR_WALL_HIVE;
    world.liquid[id_hive].amount = 255;
    world.liquid[id_hive].flags = 0;

    id_web = tr_tile_id(&world, 111, 30);
    world.wall_type[id_web] = (uint16_t)TR_WALL_SPIDER;
    world.liquid[id_web].amount = 200;
    world.liquid[id_web].flags = (uint8_t)TR_LIQUID_LAVA;
    world.state[id_web].bits = 0;

    id_solid = tr_tile_id(&world, 111, 31);
    world.tile_type[id_solid] = (uint16_t)TR_TILE_STONE;
    world.state[id_solid].bits = TR_STATE_ACTIVE;

    rc = tr_worldgen_pass_086_webs_and_honey(&sim);
    check_i32(rc, TR_WG_OK, "range run");
    check_i32((int32_t)(world.liquid[id_hive].flags & TR_LIQUID_TYPE_MASK),
              TR_LIQUID_HONEY, "hive liquid becomes honey");
    check_i32((int32_t)world.liquid[id_web].amount, 0, "spider liquid cleared");
    check_i32((int32_t)(world.liquid[id_web].flags & TR_LIQUID_TYPE_MASK), 0,
              "spider lava cleared");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "Main unused");
    (void)id_web;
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
    rc = tr_worldgen_load_boundary(&sim, B086);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b086 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 86;
    rc = tr_worldgen_pass_086_webs_and_honey(&sim);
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
    if (*gen_state != 0xd432e22c1721fe6dull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=d432e22c1721fe6d\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != 0xbba71ee1c7ce61a4ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=bba71ee1c7ce61a4\n",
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
    rc = tr_worldgen_match_boundary(&sim, B087, diagf != NULL ? diagf : stderr);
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
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;

    test_allocators();
    test_inval();
    test_secret();
    test_honey_and_webs();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit webs_and_honey pass 86\n");
    exact = run_exact(&gen_draws, &gen_state);
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
