#include <math.h>
#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_092_mushrooms.h"

#define B000 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000"
#define B003 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003"
#define B092 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b092"
#define B093 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b093"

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

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx "
           "overflow=%d\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           sim->gen_rand.overflow || sim->main_rand.overflow);
}

static int copy_first_line(FILE *src, char *buf, size_t cap)
{
    if (src == NULL || buf == NULL || cap == 0)
        return -1;
    rewind(src);
    if (fgets(buf, (int)cap, src) == NULL) {
        buf[0] = '\0';
        return 0;
    }
    rewind(src);
    return 0;
}

static void replay_diag(FILE *src, FILE *dst)
{
    char line[512];
    if (src == NULL || dst == NULL)
        return;
    rewind(src);
    while (fgets(line, (int)sizeof(line), src) != NULL)
        fputs(line, dst);
}

static int expect_classic_surface_reject(tr_worldgen_sim_t *sim, double surface,
                                         const char *tag)
{
    char tiles_before[17];
    char tiles_after[17];
    double saved;
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
    int rc;

    if (sim == NULL || sim->world == NULL) {
        fprintf(stderr, "FAIL %s null sim\n", tag);
        return 1;
    }
    if (sim->identity.remix) {
        fprintf(stderr, "FAIL %s remix fixture\n", tag);
        return 1;
    }

    saved = sim->main_world_surface;
    tr_world_hash(sim->world, tiles_before);
    gen_draws = sim->gen_rand.draw_count;
    main_draws = sim->main_rand.draw_count;
    gen_state = tr_rng_state_digest(&sim->gen_rand);
    main_state = tr_rng_state_digest(&sim->main_rand);
    gen_digest = sim->gen_rand.digest;
    main_digest = sim->main_rand.digest;

    sim->main_world_surface = surface;
    rc = tr_worldgen_pass_mushrooms(sim);
    tr_world_hash(sim->world, tiles_after);
    sim->main_world_surface = saved;

    if (rc != TR_WG_ERR_RANGE) {
        fprintf(stderr, "FAIL %s rc=%d want=%d\n", tag, rc, TR_WG_ERR_RANGE);
        return 1;
    }
    if (memcmp(tiles_before, tiles_after, 16) != 0) {
        fprintf(stderr, "FAIL %s tiles/frames changed %s -> %s\n", tag,
                tiles_before, tiles_after);
        return 1;
    }
    if (sim->gen_rand.draw_count != gen_draws
        || tr_rng_state_digest(&sim->gen_rand) != gen_state
        || sim->gen_rand.digest != gen_digest) {
        fprintf(stderr, "FAIL %s gen rng mutated\n", tag);
        print_rng(tag, sim);
        return 1;
    }
    if (sim->main_rand.draw_count != main_draws
        || tr_rng_state_digest(&sim->main_rand) != main_state
        || sim->main_rand.digest != main_digest) {
        fprintf(stderr, "FAIL %s main rng mutated\n", tag);
        print_rng(tag, sim);
        return 1;
    }

    printf("PASS %s rc=%d tiles=%s gen_draws=%llu main_draws=%llu "
           "gen_state=%016llx main_state=%016llx gen_transcript=%016llx "
           "main_transcript=%016llx\n",
           tag, rc, tiles_after,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest);
    return 0;
}

static int run_prefix(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL prefix init rc=%d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, B000);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL prefix load b000 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_run_range(&sim, 0, 3);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL prefix run_range [0,3) rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B003, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL prefix match b003 rc=%d first field above\n", rc);
        print_rng("prefix mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    printf("PASS prefix [0,3) b000->b003 ");
    print_rng("prefix", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;

    if (tr_worldgen_pass_mushrooms(NULL) != TR_WG_ERR_INVAL) {
        fprintf(stderr, "FAIL mushrooms null sim\n");
        return 1;
    }

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushrooms init rc=%d\n", rc);
        return 1;
    }

    rc = tr_worldgen_load_boundary(&sim, B092);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushrooms load b092 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL mushrooms effective_seed=%d want=12345\n",
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    rc = tr_worldgen_match_boundary(&sim, B092, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushrooms input match b092 rc=%d first field above\n",
                rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    printf("PASS mushrooms input b092\n");

    seed_pass_streams(&sim);
    sim.last_pass_id = 92;

    if (expect_classic_surface_reject(
            &sim, (double)sim.world->height + 2.0,
            "mushrooms classic surface out of world") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (expect_classic_surface_reject(&sim, NAN,
                                     "mushrooms classic surface nan") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (expect_classic_surface_reject(&sim, INFINITY,
                                     "mushrooms classic surface +inf") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (expect_classic_surface_reject(&sim, -INFINITY,
                                     "mushrooms classic surface -inf") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    rc = tr_worldgen_pass_mushrooms(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushrooms pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL mushrooms rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    print_rng("mushrooms after pass", &sim);

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL mushrooms tmpfile\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B093, diagf);
    (void)copy_first_line(diagf, diag, sizeof(diag));
    replay_diag(diagf, stderr);
    fclose(diagf);

    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushrooms b092->b093 rc=%d first_mismatch=%s\n",
                rc, diag[0] != '\0' ? diag : "(empty)");
        print_rng("mushrooms mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS mushrooms b092->b093 first_mismatch=null ");
    print_rng("mushrooms", &sim);
    printf("oracle_rng_transcript_comparison=UNAVAILABLE\n");
    printf("oracle_rng_draw_count_comparison=UNAVAILABLE\n");
    tr_worldgen_sim_free(&sim);

    if (run_prefix() != 0)
        return 1;
    return 0;
}
