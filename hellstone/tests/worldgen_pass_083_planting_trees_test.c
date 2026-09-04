#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_083_planting_trees.h"
#include "terraria/worldgen_sim.h"

#define B083 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b083"
#define B084 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b084"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    SURF_Y = 20,
    SEED = 12345,
    WANT_DRAWS = 159589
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

static int setup_small(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_worldgen_identity_t id;
    int rc;

    tr_worldgen_identity_default(&id);
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    id.max_tiles_x = SMALL_W;
    id.max_tiles_y = SMALL_H;
    rc = tr_worldgen_sim_init(sim, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (tr_world_alloc(world, SMALL_W, SMALL_H) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = false;
    sim->main_world_surface = (double)SURF_Y;
    return TR_WG_OK;
}

static void teardown_small(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;

    check_i32(tr_worldgen_pass_083_planting_trees(NULL), TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_083_planting_trees(&sim), TR_WG_ERR_INVAL, "empty sim");

    rc = setup_small(&sim, &world);
    check(rc == TR_WG_OK, "setup inval");

    sim.world = NULL;
    check_i32(tr_worldgen_pass_083_planting_trees(&sim), TR_WG_ERR_INVAL, "null world");
    sim.world = &world;

    teardown_small(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;

    rc = setup_small(&sim, &world);
    check(rc == TR_WG_OK, "setup secret");

    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_083_planting_trees(&sim), TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;

    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_083_planting_trees(&sim), TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;

    sim.identity.tenth_anniversary = true;
    check_i32(tr_worldgen_pass_083_planting_trees(&sim), TR_WG_ERR_UNIMPLEMENTED, "tenth");
    sim.identity.tenth_anniversary = false;

    teardown_small(&sim, &world);
}

static void test_ground_tests(void)
{
    check_i32(tr_worldgen_regular_tree_ground_test(2), 1, "ground grass");
    check_i32(tr_worldgen_regular_tree_ground_test(23), 1, "ground corrupt");
    check_i32(tr_worldgen_regular_tree_ground_test(60), 1, "ground jungle");
    check_i32(tr_worldgen_regular_tree_ground_test(70), 1, "ground mushroom");
    check_i32(tr_worldgen_regular_tree_ground_test(109), 1, "ground hallow");
    check_i32(tr_worldgen_regular_tree_ground_test(147), 1, "ground snow");
    check_i32(tr_worldgen_regular_tree_ground_test(199), 1, "ground crimson");
    check_i32(tr_worldgen_regular_tree_ground_test(477), 1, "ground mowed");
    check_i32(tr_worldgen_regular_tree_ground_test(492), 1, "ground mowed hallow");
    check_i32(tr_worldgen_regular_tree_ground_test(661), 1, "ground corrupt jungle");
    check_i32(tr_worldgen_regular_tree_ground_test(662), 1, "ground crimson jungle");
    check_i32(tr_worldgen_regular_tree_ground_test(0), 0, "ground dirt not tree");
    check_i32(tr_worldgen_regular_tree_ground_test(1), 0, "ground stone not tree");
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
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
    rc = tr_worldgen_load_boundary(&sim, B083);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b083 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    tr_rng_stream_seed(&sim.gen_rand, sim.identity.effective_seed);
    tr_rng_stream_seed(&sim.main_rand, sim.identity.effective_seed);

    tr_rng_block_t blocks[64];
    memset(blocks, 0, sizeof(blocks));
    tr_rng_stream_set_blocks(&sim.gen_rand, blocks, 64, 4096);

    rc = tr_worldgen_pass_083_planting_trees(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact pass_083 rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    *gen_draws = sim.gen_rand.draw_count;
    *gen_state = tr_rng_state_digest(&sim.gen_rand);

    if (*gen_draws != (uint64_t)WANT_DRAWS) {
        fprintf(stderr, "exact_parity=0 sidecar draws got=%llu want=%d\n",
                (unsigned long long)*gen_draws, WANT_DRAWS);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_state != 0x646e4d91e60bbe07ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=646e4d91e60bbe07\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.main_rand.draw_count != 0) {
        fprintf(stderr, "exact_parity=0 main draws=%llu\n",
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B084, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];
        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d gen_draws=%llu gen_state=%016llx\n",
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

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B083);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b083 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 83, 84);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B084, diagf != NULL ? diagf : stderr);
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
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;
    int driver_ok;

    test_inval();
    test_secret();
    test_ground_tests();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit planting trees pass 83\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    if (!exact)
        return 1;
    driver_ok = run_exact_driver();
    printf("driver_exact=%d\n", driver_ok);
    return driver_ok ? 0 : 1;
}
