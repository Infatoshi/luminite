#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_ocean_sand.h"

#define B003 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003/manifest.json"
#define B004 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b004/manifest.json"

static void print_rng(const tr_worldgen_sim_t *sim)
{
    printf("ocean_sand gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx\n",
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest);
}

static int seed_pass_streams(tr_worldgen_sim_t *sim)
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
    return TR_WG_OK;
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
        fprintf(stderr, "FAIL ocean_sand init %d\n", rc);
        return 1;
    }

    rc = tr_worldgen_load_boundary(&sim, B003);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL ocean_sand load b003 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    (void)seed_pass_streams(&sim);
    sim.last_pass_id = 3;
    rc = tr_worldgen_ocean_sand(&sim);
    if (rc != 0) {
        fprintf(stderr, "FAIL ocean_sand pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL ocean_sand rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    print_rng(&sim);

    rc = tr_worldgen_match_boundary(&sim, B004, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL ocean_sand b003->b004 rc=%d first field above\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS ocean_sand b003->b004 ");
    print_rng(&sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}
