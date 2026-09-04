#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_oasis_helpers.h"
#include "terraria/worldgen_pass_099_cactus_palm_coral.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B099 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b099"
#define B100 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b100"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    SURF_Y = 20,
    ROCK_Y = 40,
    SEED = 12345,
    TR_TILE_SAND = 53,
    TR_TILE_CORAL = 81,
    SIDECAR_DRAWS = 1081929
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
        "include/terraria/worldgen_pass_099_cactus_palm_coral.h",
        "hellstone/include/terraria/worldgen_pass_099_cactus_palm_coral.h");
    const char *c_pass = first_existing(
        "src/worldgen/pass_099_cactus_palm_coral.c",
        "hellstone/src/worldgen/pass_099_cactus_palm_coral.c");
    char *body;

    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    body = read_all(c_pass);
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "12971") != NULL, "cites pass lambda");
        check(strstr(body, "40785") != NULL, "cites GrowCactus");
        check(strstr(body, "32883") != NULL, "cites PlaceOasisPlant");
        check(strstr(body, "tr_worldgen_grow_palm_tree") != NULL,
              "calls GrowPalmTree");
        check(strstr(body, "tr_worldgen_place_tile") != NULL, "calls PlaceTile");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_oasis_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    check_i32(tr_worldgen_pass_099_cactus_palm_coral(NULL, &ws),
              TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_099_cactus_palm_coral(&sim, &ws),
              TR_WG_ERR_INVAL, "zero sim");
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        check_i32(tr_worldgen_pass_099_cactus_palm_coral(&sim, NULL),
                  TR_WG_ERR_INVAL, "null workspace");
        sim.identity.max_tiles_x = 0;
        check_i32(tr_worldgen_pass_099_cactus_palm_coral(&sim, &ws),
                  TR_WG_ERR_INVAL, "max_x 0");
        teardown(&sim, &world);
    }
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_oasis_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_099_cactus_palm_coral(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_099_cactus_palm_coral(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_099_cactus_palm_coral(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "notTheBees");
    teardown(&sim, &world);
}

static void test_place_coral(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t sand;
    size_t cell;
    int rc;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;
    sand = tr_tile_id(&world, 40, 40);
    cell = tr_tile_id(&world, 40, 39);
    world.tile_type[sand] = (uint16_t)TR_TILE_SAND;
    world.state[sand].bits = TR_STATE_ACTIVE;
    world.tile_type[cell] = 0;
    world.state[cell].bits = 0;
    world.liquid[cell].amount = 255;
    rc = tr_worldgen_place_tile(&sim, 40, 39, TR_TILE_CORAL, true, false, -1, 0);
    check(rc >= 0, "place coral rc");
    if (rc > 0) {
        check((world.state[cell].bits & TR_STATE_ACTIVE) != 0, "coral active");
        check_i32((int32_t)world.tile_type[cell], TR_TILE_CORAL, "coral type");
    }
    world.state[cell].bits = 0;
    world.tile_type[cell] = 0;
    world.state[sand].bits = TR_STATE_ACTIVE | (2u << TR_STATE_SLOPE_SHIFT);
    rc = tr_worldgen_place_tile(&sim, 40, 39, TR_TILE_CORAL, true, false, -1, 0);
    check_i32(rc, 0, "coral skip sloped sand");
    check((world.state[cell].bits & TR_STATE_ACTIVE) == 0, "coral not placed");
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
    tr_worldgen_oasis_workspace_t ws;
    int rc;
    FILE *diagf;
    char diag[512];

    *gen_draws = 0;
    *gen_state = 0;
    memset(&ws, 0, sizeof(ws));
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B099);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b099 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 99;
    rc = tr_worldgen_pass_099_cactus_palm_coral(&sim, &ws);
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
    if (*gen_state != 0xf91a8851e6de7573ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=f91a8851e6de7573\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != 0xb6655383233445a1ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=b6655383233445a1\n",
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
    rc = tr_worldgen_match_boundary(&sim, B100, diagf != NULL ? diagf : stderr);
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
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)*gen_draws, (unsigned long long)*gen_state);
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
    test_place_coral();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit cactus palm coral pass 99\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
