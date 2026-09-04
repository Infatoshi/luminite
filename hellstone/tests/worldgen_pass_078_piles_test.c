#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_078_piles.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B078     "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b078"
#define B079     "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b079"
#define SIDECAR  "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p078.json"

enum {
    SMALL_W = 100,
    SMALL_H = 100,
    SURF_Y = 20,
    ROCK_Y = 50,
    SEED = 12345,
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_POT = 28,
    SIDECAR_DRAWS = 451025,
    P078_BLOCK_CAP = 128
};

static char *read_all(const char *path);

static int parse_sidecar_blocks(uint64_t *out, size_t cap, size_t *n)
{
    char *text;
    const char *mainp;
    const char *q;
    size_t count = 0;

    text = read_all(SIDECAR);
    if (text == NULL)
        return -1;
    mainp = strstr(text, "\"main\":");
    q = strstr(text, "\"blocks\":[");
    if (q == NULL || mainp == NULL || q > mainp) {
        free(text);
        return -1;
    }
    q += 10;
    while (q < mainp && count < cap) {
        unsigned long long d = 0;

        q = strstr(q, "\"digest\":\"");
        if (q == NULL || q >= mainp)
            break;
        q += 10;
        if (sscanf(q, "%16llx", &d) != 1)
            break;
        out[count++] = (uint64_t)d;
        q += 16;
    }
    free(text);
    *n = count;
    return 0;
}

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
        "include/terraria/worldgen_pass_078_piles.h",
        "hellstone/include/terraria/worldgen_pass_078_piles.h");
    const char *c_pass = first_existing(
        "src/worldgen/pass_078_piles.c",
        "hellstone/src/worldgen/pass_078_piles.c");

    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_078_piles(NULL), TR_WG_ERR_INVAL, "null sim");
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.world = NULL;
        check_i32(tr_worldgen_pass_078_piles(&sim), TR_WG_ERR_INVAL, "null world");
        sim.world = &world;
        sim.tile_solid = NULL;
        check_i32(tr_worldgen_pass_078_piles(&sim), TR_WG_ERR_INVAL, "null tile_solid");
        teardown(&sim, &world);
    }
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.identity.remix = 1;
        check_i32(tr_worldgen_pass_078_piles(&sim), TR_WG_ERR_UNIMPLEMENTED, "remix closed");
        sim.identity.remix = 0;
        sim.identity.no_traps = 1;
        check_i32(tr_worldgen_pass_078_piles(&sim), TR_WG_ERR_UNIMPLEMENTED, "no_traps closed");
        teardown(&sim, &world);
    }
}

static void test_place_pile_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    size_t id;
    int32_t k;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    /* (20..22, 21) as solid floor */
    for (k = 19; k <= 23; k++) {
        id = tr_tile_id(&world, k, 21);
        world.tile_type[id] = (uint16_t)TR_TILE_STONE;
        world.state[id].bits = TR_STATE_ACTIVE;
    }

    /* Place small pile at (20, 20) */
    rc = tr_worldgen_place_small_pile(&sim, 20, 20, 12, 0, 185);
    check_i32(rc, 1, "place small pile on flat floor");
    check((world.state[tr_tile_id(&world, 20, 20)].bits & TR_STATE_ACTIVE) != 0, "small pile active");
    check_i32((int32_t)world.tile_type[tr_tile_id(&world, 20, 20)], 185, "small pile type");

    /* (30..32, 21) floor for 3x2 pile */
    for (k = 29; k <= 33; k++) {
        id = tr_tile_id(&world, k, 21);
        world.tile_type[id] = (uint16_t)TR_TILE_STONE;
        world.state[id].bits = TR_STATE_ACTIVE;
    }
    rc = tr_worldgen_place_tile(&sim, 31, 20, 186, true, false, -1, 0);
    check_i32(rc, 1, "place 3x2 186 pile on flat floor");
    check((world.state[tr_tile_id(&world, 31, 20)].bits & TR_STATE_ACTIVE) != 0, "186 pile active");
    check_i32((int32_t)world.tile_type[tr_tile_id(&world, 31, 20)], 186, "186 pile type");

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
    uint64_t want_blocks[P078_BLOCK_CAP];
    tr_rng_block_t blocks[P078_BLOCK_CAP];
    size_t want_n = 0;
    size_t bi;

    *gen_draws = 0;
    *gen_state = 0;
    if (parse_sidecar_blocks(want_blocks, P078_BLOCK_CAP, &want_n) != 0) {
        fprintf(stderr, "FAIL sidecar parse\n");
        return 0;
    }
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B078);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b078 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    memset(blocks, 0, sizeof(blocks));
    (void)tr_rng_stream_set_verify(&sim.gen_rand, NULL, 0);
    (void)tr_rng_stream_set_blocks(&sim.gen_rand, blocks, P078_BLOCK_CAP, 4096);
    seed_pass_streams(&sim);
    sim.last_pass_id = 78;
    rc = tr_worldgen_pass_078_piles(&sim);
    for (bi = 0; bi < sim.gen_rand.block_count && bi < want_n; bi++) {
        if (blocks[bi].digest != want_blocks[bi]) {
            fprintf(stderr,
                    "first_block_mismatch i=%zu native=%016llx oracle=%016llx "
                    "draw_lo=%llu\n",
                    bi, (unsigned long long)blocks[bi].digest,
                    (unsigned long long)want_blocks[bi],
                    (unsigned long long)bi * 4096ull);
            break;
        }
    }
    if (bi == sim.gen_rand.block_count || bi == want_n)
        fprintf(stderr, "block_prefix_match n=%zu native_blocks=%zu want=%zu\n",
                bi, sim.gen_rand.block_count, want_n);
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
    if (*gen_state != 0x57476a9177bf166dull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=57476a9177bf166d\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != 0x939559d22ccc5258ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=939559d22ccc5258\n",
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
    rc = tr_worldgen_match_boundary(&sim, B079, diagf != NULL ? diagf : stderr);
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
    test_place_pile_unit();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit piles pass 78\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
