#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_terrain_runners.h"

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

static void check_u64(uint64_t got, uint64_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%llu want=%llu\n", name,
                (unsigned long long)got, (unsigned long long)want);
        g_fails++;
    }
}

static void check_hash(const char *got, const char *want, const char *name)
{
    if (memcmp(got, want, 16) != 0) {
        fprintf(stderr, "FAIL %s got=%s want=%s\n", name, got, want);
        g_fails++;
    }
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int is_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t ttype(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static uint16_t twall(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tid(w, x, y)];
}

static uint8_t lamount(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tid(w, x, y)].amount;
}

static uint8_t ltype(const tr_world_t *w, int32_t x, int32_t y)
{
    return (uint8_t)(w->liquid[tid(w, x, y)].flags & TR_LIQUID_TYPE_MASK);
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active, uint16_t wall)
{
    size_t id = tid(w, x, y);
    w->tile_type[id] = type;
    w->wall_type[id] = wall;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill(tr_world_t *w, uint16_t type, int active, uint16_t wall)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            set_tile(w, x, y, type, active, wall);
    }
}

static void setup(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                  int32_t height, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 20.0;
    sim->main_rock_layer = 30.0;
    sim->water_line = 25;
    sim->lava_line = 35;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    sim->gen_rand.verify = 1;
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 1;
}

static int run_early(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                     double strength, int32_t steps, int32_t type, int add_tile,
                     double sx, double sy, int no_y, int over, int32_t ignore)
{
    return tr_worldgen_tile_runner_early(sim, i, j, strength, steps, type,
                                         add_tile != 0, sx, sy, no_y != 0,
                                         over != 0, ignore);
}

static void test_null_early_exit(void)
{
    check_i32(tr_worldgen_tile_runner_early(NULL, 0, 0, 4.0, 1, 53, false, 0.0,
                                           0.0, false, true, -1),
              -1, "null sim fail closed");
    tr_worldgen_mountinater(NULL, 0, 0);
}

static void test_fail_closed_before_mutation(void)
{
    static const int32_t k_blocked[] = {-2, -1, 1, 7, 40, 57, 59, 63, 367, 368};
    size_t n;
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char before[17];
    char after[17];
    uint64_t draws;
    uint64_t state;

    for (n = 0; n < sizeof(k_blocked) / sizeof(k_blocked[0]); n++) {
        setup(&sim, &w, 16, 16, 9);
        fill(&w, 1, 1, 11);
        w.liquid[tid(&w, 8, 8)].amount = 40;
        w.liquid[tid(&w, 8, 8)].flags = 1;
        tr_world_hash(&w, before);
        draws = sim.gen_rand.draw_count;
        state = tr_rng_state_digest(&sim.gen_rand);
        check_i32(run_early(&sim, 8, 8, 8.0, 4, k_blocked[n], 1, -2.0, -0.3, 1,
                            1, -1),
                  -1, "unsupported type fail closed");
        tr_world_hash(&w, after);
        check(memcmp(before, after, 16) == 0, "unsupported type no tile writes");
        check_u64(sim.gen_rand.draw_count, draws, "unsupported type no RNG");
        check_u64(tr_rng_state_digest(&sim.gen_rand), state,
                  "unsupported type RNG state");
        check_i32((int32_t)ttype(&w, 8, 8), 1, "sentinel type kept");
        check_i32((int32_t)twall(&w, 8, 8), 11, "sentinel wall kept");
        check_i32((int32_t)lamount(&w, 8, 8), 40, "sentinel liquid kept");
        tr_world_free(&w);
    }

    setup(&sim, &w, 16, 16, 9);
    sim.mud_wall = true;
    fill(&w, 0, 1, 4);
    tr_world_hash(&w, before);
    draws = sim.gen_rand.draw_count;
    check_i32(run_early(&sim, 8, 8, 8.0, 4, 0, 1, 0.0, 0.0, 0, 1, -1), -1,
              "mudWall type 0 fail closed");
    tr_world_hash(&w, after);
    check(memcmp(before, after, 16) == 0, "mudWall type 0 no writes");
    check_u64(sim.gen_rand.draw_count, draws, "mudWall type 0 no RNG");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    sim.mud_wall = true;
    fill(&w, 0, 1, 4);
    tr_world_hash(&w, before);
    check_i32(run_early(&sim, 8, 8, 8.0, 4, 53, 0, 0.0, 0.0, 0, 1, -1), -1,
              "mudWall type 53 fail closed");
    tr_world_hash(&w, after);
    check(memcmp(before, after, 16) == 0, "mudWall type 53 no writes");
    check_u64(sim.gen_rand.draw_count, 0, "mudWall type 53 no RNG");
    tr_world_free(&w);
}

static void test_sand_override_keeps_inactive(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int rc;

    setup(&sim, &w, 32, 32, 12345);
    fill(&w, 0, 1, 7);
    set_tile(&w, 16, 16, 0, 0, 9);
    rc = run_early(&sim, 16, 16, 6.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32(rc, 0, "type 53 early slice ran");
    check(ttype(&w, 16, 16) == 53, "overRide writes type on inactive");
    check(!is_active(&w, 16, 16), "addTile false leaves inactive");
    check(twall(&w, 16, 16) == 9, "inactive wall kept");
    check(is_active(&w, 15, 16) && ttype(&w, 15, 16) == 53,
          "nearby dirt became sand");
    check(twall(&w, 15, 16) == 7, "converted cell keeps wall");
    check_u64(sim.main_rand.draw_count, 0, "sand patch uses genRand only");
    tr_world_free(&w);
}

static void test_add_tile_tunnels_style(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t draws_with_speed;
    int rc;

    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    w.liquid[tid(&w, 10, 10)].amount = 90;
    w.liquid[tid(&w, 10, 10)].flags = 1;
    rc = run_early(&sim, 10, 10, 5.0, 2, 0, 1, -2.0, -0.3, 0, 1, -1);
    check_i32(rc, 0, "type 0 early slice ran");
    check(is_active(&w, 10, 10), "addTile activates origin");
    check_i32((int32_t)ttype(&w, 10, 10), 0, "addTile type dirt");
    check_i32((int32_t)lamount(&w, 10, 10), 0, "addTile liquid 0");
    check_i32((int32_t)ltype(&w, 10, 10), 0, "addTile lava false");
    tr_world_free(&w);

    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    rc = run_early(&sim, 10, 10, 5.0, 0, 0, 1, -2.0, -0.3, 0, 1, -1);
    check_i32(rc, 0, "steps 0 still enters early slice");
    draws_with_speed = sim.gen_rand.draw_count;
    tr_world_free(&w);
    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    run_early(&sim, 10, 10, 5.0, 0, 0, 1, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, draws_with_speed,
              "speedX/Y still draw initial velocity");
    tr_world_free(&w);
}

static void test_ignore_exact_draws(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 20, 20, 21);
    fill(&w, 1, 1, 0);
    check_i32(run_early(&sim, 10, 10, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1), 0,
              "ignore path ran");
    check_u64(sim.gen_rand.draw_count, 4,
              "ignore path: two vel init + two post vel");
    check_i32((int32_t)ttype(&w, 10, 10), 1, "ignored active type kept");
    tr_world_free(&w);
}

static void test_mode_preludes(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 16, 16, 5);
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 2, "classic steps 0: velocity only");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.remix = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 3, "remix prelude one Next(-50,51)");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.drunk = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 4, "drunk prelude two draws");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 5, "getGood type 0: strength, steps, lava");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 5, "getGood type 53: strength, steps, lava");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.remix = true;
    sim.identity.drunk = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 4, "drunk else-if wins over remix prelude");
    tr_world_free(&w);
}

static void test_flag3_type0_and_53(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 396, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 396, "type 0 keeps uncleared 396");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 396, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 396, "type 53 keeps uncleared 396");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 189, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 189, "cloud type blocked");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 53, "surface sand blocked for type 0");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 1, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 0, "below-surface sand becomes dirt");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 1, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 53, "type 53 overwrites stone");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 367, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 367, "granite uncleared for type 0");
    tr_world_free(&w);
}

static void test_override_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 20, 20, 6);
    fill(&w, 1, 1, 0);
    set_tile(&w, 10, 10, 1, 0, 0);
    run_early(&sim, 10, 10, 4.0, 1, 53, 0, 0.0, 0.0, 0, 0, -1);
    check_i32((int32_t)ttype(&w, 10, 10), 53, "overRide false writes inactive");
    check(ttype(&w, 9, 10) == 1, "overRide false keeps active");
    tr_world_free(&w);
}

static void test_noychange_wall_type0(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 20, 20, 2);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    run_early(&sim, 10, 10, 4.0, 1, 0, 0, 0.0, 0.0, 1, 1, -1);
    check_i32((int32_t)twall(&w, 10, 10), 2, "noYChange type 0 writes wall 2");
    tr_world_free(&w);
}

static void test_steps_zero_and_strength_zero(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char hash0[17];
    char hash1[17];

    setup(&sim, &w, 12, 12, 1);
    fill(&w, 0, 1, 0);
    tr_world_hash(&w, hash0);
    run_early(&sim, 6, 6, 8.0, 0, 53, 0, 0.0, 0.0, 0, 1, -1);
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "steps 0 writes no tiles");
    check_u64(sim.gen_rand.draw_count, 2, "steps 0 still draws velocity");
    tr_world_free(&w);

    setup(&sim, &w, 12, 12, 1);
    fill(&w, 0, 1, 0);
    tr_world_hash(&w, hash0);
    run_early(&sim, 6, 6, 0.0, 3, 53, 0, 0.0, 0.0, 0, 1, -1);
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "strength 0 writes no tiles");
    check_u64(sim.gen_rand.draw_count, 2, "strength 0 still draws velocity");
    tr_world_free(&w);
}

static void test_edge_clamp_keeps_x0(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 8, 8, 17);
    fill(&w, 0, 1, 5);
    run_early(&sim, 0, 0, 40.0, 2, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 0, 0), 0, "x0 clamp leaves column 0 type");
    check_i32((int32_t)twall(&w, 0, 0), 5, "x0 clamp leaves column 0 wall");
    check(is_active(&w, 0, 0), "x0 clamp leaves column 0 active");
    tr_world_free(&w);
}

static void test_mountinater_pins(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char hash[17];

    setup(&sim, &w, 64, 64, 42);
    fill(&w, 1, 0, 0);
    tr_worldgen_mountinater(&sim, 32, 40);
    tr_world_hash(&w, hash);
    check_hash(hash, "49c6ac1fa857fd95", "mountinater 64x64 seed 42 pin");
    check_u64(sim.gen_rand.draw_count, 172, "mountinater 64 classic draws pin");
    check_u64(tr_rng_state_digest(&sim.gen_rand), 0xb6c324c5dfd15108ull,
              "mountinater 64 classic state pin");
    check_u64(sim.gen_rand.digest, 0x062ea1e807e8f66eull,
              "mountinater 64 classic transcript pin");
    check_u64(sim.main_rand.draw_count, 0, "mountinater genRand only");
    tr_world_free(&w);

    setup(&sim, &w, 64, 64, 42);
    sim.identity.remix = true;
    fill(&w, 1, 0, 0);
    tr_worldgen_mountinater(&sim, 32, 40);
    tr_world_hash(&w, hash);
    check_hash(hash, "87b0b787e3908acc", "mountinater remix 64x64 pin");
    check_u64(sim.gen_rand.draw_count, 256, "mountinater remix draws pin");
    check_u64(tr_rng_state_digest(&sim.gen_rand), 0x055bd2993b3cca03ull,
              "mountinater remix state pin");
    check_u64(sim.gen_rand.digest, 0x00120ba1426dcb0bull,
              "mountinater remix transcript pin");
    tr_world_free(&w);

    setup(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 0, 3);
    set_tile(&w, 40, 40, 1, 1, 3);
    tr_worldgen_mountinater(&sim, 40, 50);
    tr_world_hash(&w, hash);
    check_hash(hash, "38a58a75cac95a6d", "mountinater 80x80 seed 12345 pin");
    check_u64(sim.gen_rand.draw_count, 168, "mountinater 80 draws pin");
    check_u64(tr_rng_state_digest(&sim.gen_rand), 0x274324acf5e7195eull,
              "mountinater 80 state pin");
    check_u64(sim.gen_rand.digest, 0x5451e51a0fd52a6bull,
              "mountinater 80 transcript pin");
    check(is_active(&w, 40, 40) && ttype(&w, 40, 40) == 1,
          "Mountinater does not overwrite active");
    check_i32((int32_t)twall(&w, 40, 40), 3, "active wall kept");
    tr_world_free(&w);
}

static void test_f64_bound_casts(void)
{
    check_i32(tr_f64_to_i32(8.9 - 4.0 * 0.5), 6, "bound trunc toward zero");
    check_i32(tr_f64_to_i32(-1.9), -1, "neg trunc toward zero");
}

int main(void)
{
    test_null_early_exit();
    test_f64_bound_casts();
    test_fail_closed_before_mutation();
    test_sand_override_keeps_inactive();
    test_add_tile_tunnels_style();
    test_ignore_exact_draws();
    test_mode_preludes();
    test_flag3_type0_and_53();
    test_override_false();
    test_noychange_wall_type0();
    test_steps_zero_and_strength_zero();
    test_edge_clamp_keeps_x0();
    test_mountinater_pins();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL terrain_runners %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_terrain_runners\n");
    return 0;
}
