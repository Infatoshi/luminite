#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_101_lihzahrd_altars.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B101 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b101"
#define B102 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b102"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    SURF_Y = 20,
    ROCK_Y = 40,
    SEED = 12345,
    ALTAR_X = 20,
    ALTAR_Y = 20,
    TR_TILE_LIHZAHRD_BRICK = 226,
    TR_TILE_LIHZAHRD_ALTAR = 237,
    SIDECAR_DRAWS = 0
};

static const uint64_t k_sidecar_state = 0x26de7dd5e150eddaull;
static const uint64_t k_sidecar_digest = 0xcbf29ce484222325ull;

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
    sim->l_altar_x = ALTAR_X;
    sim->l_altar_y = ALTAR_Y;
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
        "include/terraria/worldgen_pass_101_lihzahrd_altars.h",
        "hellstone/include/terraria/worldgen_pass_101_lihzahrd_altars.h");
    const char *c_pass = first_existing(
        "src/worldgen/pass_101_lihzahrd_altars.c",
        "hellstone/src/worldgen/pass_101_lihzahrd_altars.c");
    char *body;

    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    body = read_all(c_pass);
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "13490") != NULL, "cites pass lambda");
        check(strstr(body, "tr_worldgen_square_tile_frame") != NULL,
              "calls SquareTileFrame");
        check(strstr(body, "l_altar_x") != NULL, "reads GenVars.lAltarX");
        check(strstr(body, "TR_TILE_LIHZAHRD_ALTAR") != NULL, "writes tile 237");
        check(strstr(body, "TR_TILE_LIHZAHRD_BRICK") != NULL, "writes tile 226");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_101_lihzahrd_altars(NULL), TR_WG_ERR_INVAL,
              "null sim");
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.world = NULL;
        check_i32(tr_worldgen_pass_101_lihzahrd_altars(&sim), TR_WG_ERR_INVAL,
                  "null world");
        sim.world = &world;
        sim.tile_solid = NULL;
        check_i32(tr_worldgen_pass_101_lihzahrd_altars(&sim), TR_WG_ERR_INVAL,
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
        check_i32(tr_worldgen_pass_101_lihzahrd_altars(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "remix closed");
        sim.identity.remix = 0;
        sim.identity.drunk = 1;
        check_i32(tr_worldgen_pass_101_lihzahrd_altars(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "drunk closed");
        sim.identity.drunk = 0;
        sim.identity.no_traps = 1;
        check_i32(tr_worldgen_pass_101_lihzahrd_altars(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "no_traps closed");
        teardown(&sim, &world);
    }
}

static void test_place_altar_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    int32_t x;
    int32_t y;
    size_t id;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    rc = tr_worldgen_pass_101_lihzahrd_altars(&sim);
    check_i32(rc, TR_WG_OK, "place altar");

    for (x = 0; x < 3; x++) {
        for (y = 0; y < 2; y++) {
            id = tr_tile_id(&world, ALTAR_X + x, ALTAR_Y + y);
            check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "altar active");
            check_i32((int32_t)world.tile_type[id], TR_TILE_LIHZAHRD_ALTAR,
                      "altar type");
            check_i32((int32_t)world.state[id].frame_x, x * 18, "altar frameX");
            check_i32((int32_t)world.state[id].frame_y, y * 18, "altar frameY");
        }
        id = tr_tile_id(&world, ALTAR_X + x, ALTAR_Y + 2);
        check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "brick active");
        check_i32((int32_t)world.tile_type[id], TR_TILE_LIHZAHRD_BRICK,
                  "brick type");
        check((world.state[id].bits & TR_STATE_SLOPE_MASK) == 0, "brick slope 0");
        check((world.state[id].bits & TR_STATE_HALF_BLOCK) == 0, "brick no half");
    }
    check_i32((int32_t)sim.gen_rand.draw_count, 0, "no gen draws");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "no main draws");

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
    rc = tr_worldgen_load_boundary(&sim, B101);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b101 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 101;
    rc = tr_worldgen_pass_101_lihzahrd_altars(&sim);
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
    if (*gen_state != k_sidecar_state) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=%016llx\n",
                (unsigned long long)*gen_state,
                (unsigned long long)k_sidecar_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != k_sidecar_digest) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=%016llx\n",
                (unsigned long long)sim.gen_rand.oracle_digest,
                (unsigned long long)k_sidecar_digest);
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
    rc = tr_worldgen_match_boundary(&sim, B102, diagf != NULL ? diagf : stderr);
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
    test_place_altar_unit();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit lihzahrd_altars pass 101\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
