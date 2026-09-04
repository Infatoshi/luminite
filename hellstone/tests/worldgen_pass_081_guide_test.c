#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_081_guide.h"
#include "terraria/worldgen_sim.h"

#define B081 "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b081"
#define B082 "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b082"

enum {
    SMALL_W = 100,
    SMALL_H = 100,
    SPAWN_X = 50,
    SPAWN_Y = 30,
    SEED = 12345,
    SIDECAR_DRAWS = 2,
    TR_NPC_GUIDE = 22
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

static int make_dummy_world(tr_world_t *w, int32_t width, int32_t height)
{
    size_t n;

    memset(w, 0, sizeof(*w));
    w->width = width;
    w->height = height;
    n = (size_t)width * (size_t)height;
    w->tile_type = calloc(n, sizeof(uint16_t));
    w->wall_type = calloc(n, sizeof(uint16_t));
    w->liquid = calloc(n, sizeof(uint8_t));
    w->visibility = calloc(n, sizeof(uint8_t));
    w->state = calloc(n, sizeof(uint8_t));
    if (!w->tile_type || !w->wall_type || !w->liquid || !w->visibility || !w->state)
        return -1;
    return 0;
}

static void free_dummy_world(tr_world_t *w)
{
    free(w->tile_type);
    free(w->wall_type);
    free(w->liquid);
    free(w->visibility);
    free(w->state);
    memset(w, 0, sizeof(*w));
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;

    check_i32(tr_worldgen_pass_081_guide(NULL), TR_WG_ERR_INVAL, "null sim");

    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_INVAL, "null world");

    rc = make_dummy_world(&world, SMALL_W, SMALL_H);
    check(rc == 0, "make_dummy_world");
    sim.world = &world;
    sim.identity.max_tiles_x = SMALL_W;
    sim.identity.max_tiles_y = SMALL_H;
    sim.spawn_tile_x = -1;
    sim.spawn_tile_y = SPAWN_Y;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_RANGE, "spawn x negative");

    sim.spawn_tile_x = SMALL_W;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_RANGE, "spawn x oob");

    sim.spawn_tile_x = SPAWN_X;
    sim.spawn_tile_y = -1;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_RANGE, "spawn y negative");

    sim.spawn_tile_y = SMALL_H;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_RANGE, "spawn y oob");

    free_dummy_world(&world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;

    rc = make_dummy_world(&world, SMALL_W, SMALL_H);
    check(rc == 0, "make_dummy_world");
    memset(&sim, 0, sizeof(sim));
    sim.world = &world;
    sim.identity.max_tiles_x = SMALL_W;
    sim.identity.max_tiles_y = SMALL_H;
    sim.spawn_tile_x = SPAWN_X;
    sim.spawn_tile_y = SPAWN_Y;

    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;

    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;

    sim.identity.dont_starve = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "dont_starve");
    sim.identity.dont_starve = false;

    sim.identity.tenth_anniversary = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "tenth_anniversary");
    sim.identity.tenth_anniversary = false;

    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "not_the_bees");
    sim.identity.not_the_bees = false;

    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "for_the_worthy");
    sim.identity.for_the_worthy = false;

    sim.identity.no_traps = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "no_traps");
    sim.identity.no_traps = false;

    sim.identity.zenith = true;
    check_i32(tr_worldgen_pass_081_guide(&sim), TR_WG_ERR_UNIMPLEMENTED, "zenith");
    sim.identity.zenith = false;

    free_dummy_world(&world);
}

static void test_slot_selection_and_spawn(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    int32_t i;

    rc = make_dummy_world(&world, SMALL_W, SMALL_H);
    check(rc == 0, "make_dummy_world");
    memset(&sim, 0, sizeof(sim));
    sim.world = &world;
    sim.identity.max_tiles_x = SMALL_W;
    sim.identity.max_tiles_y = SMALL_H;
    sim.spawn_tile_x = SPAWN_X;
    sim.spawn_tile_y = SPAWN_Y;
    tr_rng_stream_init(&sim.gen_rand, TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&sim.gen_rand, SEED);

    /* Test normal placement into slot 0 */
    rc = tr_worldgen_pass_081_guide(&sim);
    check_i32(rc, TR_WG_OK, "pass run slot 0");
    check(sim.npcs[0].active == 1, "slot 0 active");
    check_i32(sim.npcs[0].type, TR_NPC_GUIDE, "slot 0 type");
    check_i32(sim.npcs[0].who_am_i, 0, "slot 0 whoAmI");
    check_i32(sim.npcs[0].home_tile_x, SPAWN_X, "slot 0 homeTileX");
    check_i32(sim.npcs[0].home_tile_y, SPAWN_Y, "slot 0 homeTileY");
    check_i32(sim.npcs[0].time_left, 937, "slot 0 timeLeft");
    check(sim.npcs[0].homeless == 1, "slot 0 homeless");
    check_i32(sim.npcs[0].target, 255, "slot 0 target");
    check_i32((int32_t)sim.gen_rand.draw_count, 2, "draw count 2");

    /* Test placement when slot 0 is occupied (Old Man) */
    memset(&sim.npcs, 0, sizeof(sim.npcs));
    sim.npcs[0].active = 1;
    sim.npcs[0].type = 37;
    rc = tr_worldgen_pass_081_guide(&sim);
    check_i32(rc, TR_WG_OK, "pass run slot 1");
    check(sim.npcs[0].type == 37, "slot 0 preserved");
    check(sim.npcs[1].active == 1, "slot 1 active");
    check_i32(sim.npcs[1].type, TR_NPC_GUIDE, "slot 1 type");
    check_i32(sim.npcs[1].who_am_i, 1, "slot 1 whoAmI");

    /* Test overflow when all 200 slots are active */
    for (i = 0; i < 200; i++)
        sim.npcs[i].active = 1;
    rc = tr_worldgen_pass_081_guide(&sim);
    check_i32(rc, TR_WG_ERR_OVERFLOW, "pass run overflow");

    free_dummy_world(&world);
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

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;

    *gen_draws = 0;
    *gen_state = 0;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B081);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b081 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 81;
    rc = tr_worldgen_pass_081_guide(&sim);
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
    if (*gen_state != 0x6794a1b308748437ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=6794a1b308748437\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != 0x43000e432fa91aa5ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=43000e432fa91aa5\n",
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
    rc = tr_worldgen_match_boundary(&sim, B082, diagf != NULL ? diagf : stderr);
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

static int run_exact_driver(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B081);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b081 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 81, 82);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B082, diagf != NULL ? diagf : stderr);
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
        fprintf(stderr, "FAIL driver match rc=%d first=%s\n", rc,
                diag[0] != '\0' ? diag : "(empty)");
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

    test_inval();
    test_secret();
    test_slot_selection_and_spawn();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit guide pass 81\n");
    exact = run_exact(&gen_draws, &gen_state);
    if (!exact)
        return 1;
    if (!run_exact_driver())
        return 1;
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return 0;
}
