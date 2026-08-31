#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_dirt_rock_wall.h"
#include "terraria/worldgen_sim.h"

static const char k_in[] =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b042/manifest.json";
static const char k_out[] =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b043/manifest.json";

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

static void print_rng(const tr_worldgen_sim_t *sim)
{
    printf("PASS dirt_rock_wall_runner b42->b43 "
           "gen_draws=%llu main_draws=%llu gen_state=%016llx main_state=%016llx "
           "gen_transcript=%016llx main_transcript=%016llx\n",
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest);
}

int main(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL init rc=%d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, k_in);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b042 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 42;
    rc = tr_worldgen_dirt_rock_wall_runner(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL pass 42 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.main_rand.draw_count != 0) {
        fprintf(stderr, "FAIL main_draw_count=%llu want=0\n",
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, k_out, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL match b043 rc=%d first field above\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    print_rng(&sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}
