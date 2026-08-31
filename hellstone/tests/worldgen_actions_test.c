#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_sim.h"

enum {
    W = 64,
    H = 64,
    SEED = 12345,
    TR_TILE_SAND = 53,
    TR_TILE_HARD_SAND = 397,
    TR_TILE_SANDSTONE = 396,
    TR_WALL_SANDSTONE = 187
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_worldgen_identity_t id;
    int32_t i;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = W;
    id.max_tiles_y = H;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, W, H) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    sim->generating_world = true;
    sim->skip_framing_during_gen = true;
    sim->no_tile_actions = true;
    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    tr_worldgen_sim_free(sim);
}

static void place_solid(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
}

static void test_set_tile_keep_wires_and_clear(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    size_t id;
    uint32_t wires;

    check(setup(&sim, &world) == 0, "set setup");
    id = tid(&world, 20, 20);
    wires = UINT32_C(0xf0000000) | TR_STATE_ACTUATOR | TR_STATE_ACTUATED;
    world.tile_type[id] = 1;
    world.wall_type[id] = 2;
    world.liquid[id].amount = 40;
    world.state[id].bits = TR_STATE_ACTIVE | wires | TR_STATE_HALF_BLOCK;
    world.state[id].frame_x = 18;
    world.visibility[id] = TR_VIS_TILE_INVISIBLE;
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "1x1");
    tr_gen_action_init(&action);
    check(tr_gen_action_set_tile(&action, (uint16_t)TR_TILE_SAND, 0, 1) >= 0,
          "set tile");
    check_i32(tr_world_utils_gen(&sim, 20, 20, &shape, &action), 1, "set gen");
    check_i32((int32_t)world.tile_type[id], TR_TILE_SAND, "set type");
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "set active");
    check((world.state[id].bits & UINT32_C(0xf0000000)) == UINT32_C(0xf0000000),
          "wires kept");
    check((world.state[id].bits & TR_STATE_ACTUATOR) != 0, "actuator kept");
    check((world.state[id].bits & TR_STATE_ACTUATED) != 0, "actuated kept");
    check(world.wall_type[id] == 0, "wall cleared");
    check(world.liquid[id].amount == 0, "liquid cleared");
    check(world.state[id].frame_x == 0, "frame cleared");
    check((world.state[id].bits & TR_STATE_HALF_BLOCK) == 0, "half cleared");

    tr_gen_action_init(&action);
    check(tr_gen_action_clear(&action) >= 0, "clear");
    check_i32(tr_world_utils_gen(&sim, 20, 20, &shape, &action), 1, "clear gen");
    check(world.tile_type[id] == 0, "clear type");
    check(world.wall_type[id] == 0, "clear wall");
    check(world.state[id].bits == 0, "clear state");
    teardown(&sim, &world);
}

static void test_clear_tile_keeps_type(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    size_t id;

    check(setup(&sim, &world) == 0, "clear tile setup");
    id = tid(&world, 21, 21);
    world.tile_type[id] = (uint16_t)TR_TILE_SAND;
    world.wall_type[id] = (uint16_t)TR_WALL_SANDSTONE;
    world.state[id].bits = TR_STATE_ACTIVE | TR_STATE_HALF_BLOCK
        | TR_STATE_ACTUATED | (3u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "ct rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_clear_tile(&action, 0) >= 0, "clear tile");
    check_i32(tr_world_utils_gen(&sim, 21, 21, &shape, &action), 1, "ct gen");
    check_i32((int32_t)world.tile_type[id], TR_TILE_SAND, "type kept");
    check_i32((int32_t)world.wall_type[id], TR_WALL_SANDSTONE, "wall kept");
    check((world.state[id].bits & TR_STATE_ACTIVE) == 0, "active cleared");
    check((world.state[id].bits & TR_STATE_HALF_BLOCK) == 0, "half cleared");
    check((world.state[id].bits & TR_STATE_ACTUATED) == 0, "actuated cleared");
    check((world.state[id].bits & TR_STATE_SLOPE_MASK) == 0, "slope cleared");
    teardown(&sim, &world);
}

static void test_chain_fail_skips_next(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    size_t id;

    check(setup(&sim, &world) == 0, "chain setup");
    id = tid(&world, 16, 16);
    world.tile_type[id] = 1;
    world.state[id].bits = 0;
    world.wall_type[id] = 5;
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "chain rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_is_solid(&action) >= 0, "chain is solid");
    check(tr_gen_action_clear(&action) >= 0, "chain clear");
    check(tr_gen_action_place_wall(&action, (uint16_t)TR_WALL_SANDSTONE, 0) >= 0,
          "chain wall");
    check_i32(tr_world_utils_gen(&sim, 16, 16, &shape, &action), 1, "chain gen");
    check(world.wall_type[id] == 5, "fail skipped placewall");
    check(world.tile_type[id] == 1, "fail skipped clear");

    world.state[id].bits = TR_STATE_ACTIVE;
    tr_gen_action_init(&action);
    check(tr_gen_action_is_solid(&action) >= 0, "chain2 solid");
    check(tr_gen_action_clear(&action) >= 0, "chain2 clear");
    check(tr_gen_action_place_wall(&action, (uint16_t)TR_WALL_SANDSTONE, 0) >= 0,
          "chain2 wall");
    check_i32(tr_world_utils_gen(&sim, 16, 16, &shape, &action), 1, "chain2 gen");
    check(world.tile_type[id] == 0, "solid cleared");
    check_i32((int32_t)world.wall_type[id], TR_WALL_SANDSTONE, "wall placed");
    teardown(&sim, &world);
}

static void test_expand_offset_only_not_in_shape(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    const tr_point16_t *pts;
    int32_t n;
    static const int16_t want_expand[][2] = {
        {-1, -1}, {-1, 0}, {-1, 1},
        {0, -1}, {0, 0}, {0, 1},
        {1, -1}, {1, 0}, {1, 1}
    };
    int32_t i;

    check(setup(&sim, &world) == 0, "expand setup");
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "expand rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_expand(&action, 1) >= 0, "expand 1");
    check(tr_gen_action_clear(&action) >= 0, "expand clear");
    check_i32(tr_gen_action_output_last(&action, 0), TR_WG_OK, "expand out");
    check_i32(tr_shape_data_reset(&sim, 0), TR_WG_OK, "expand reset");
    check_i32(tr_world_utils_gen(&sim, 25, 25, &shape, &action), 1, "expand gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "expand view");
    check_i32(n, 9, "expand 3x3");
    if (n == 9 && pts != NULL) {
        for (i = 0; i < 9; i++)
            check(pts[i].x == want_expand[i][0] && pts[i].y == want_expand[i][1],
                  "expand order");
    }

    tr_gen_action_init(&action);
    check(tr_gen_action_offset(&action, 2, -1) >= 0, "offset");
    check(tr_gen_action_set_tile(&action, (uint16_t)TR_TILE_HARD_SAND, 0, 1) >= 0,
          "offset set");
    check_i32(tr_world_utils_gen(&sim, 25, 25, &shape, &action), 1, "offset gen");
    check_i32((int32_t)world.tile_type[tid(&world, 27, 24)], TR_TILE_HARD_SAND,
              "offset dest");
    check(world.tile_type[tid(&world, 25, 25)] != (uint16_t)TR_TILE_HARD_SAND
          || (world.state[tid(&world, 25, 25)].bits & TR_STATE_ACTIVE) == 0,
          "offset source not set");

    check_i32(tr_shape_data_reset(&sim, 1), TR_WG_OK, "mask reset");
    check_i32(tr_shape_data_add(&sim, 1, 0, 0), TR_WG_OK, "mask origin");
    tr_gen_action_init(&action);
    check(tr_gen_action_not_in_shape(&action, 1) >= 0, "not in");
    check(tr_gen_action_set_tile(&action, 1, 0, 1) >= 0, "not in set");
    check_i32(tr_gen_action_output_last(&action, 2), TR_WG_OK, "not in out");
    check_i32(tr_shape_data_reset(&sim, 2), TR_WG_OK, "not in slot2");
    check_i32(tr_gen_shape_rectangle(&shape, 2, 1), TR_WG_OK, "mask rect");
    check_i32(tr_world_utils_gen(&sim, 40, 40, &shape, &action), 1, "not in gen");
    check_i32(tr_shape_data_view(&sim, 2, &pts, &n), TR_WG_OK, "not in view");
    check_i32(n, 1, "not in one cell");
    if (n == 1 && pts != NULL)
        check(pts[0].x == 1 && pts[0].y == 0, "not in kept (1,0)");
    check(world.tile_type[tid(&world, 40, 40)] != 1
          || (world.state[tid(&world, 40, 40)].bits & TR_STATE_ACTIVE) == 0,
          "origin skipped");
    check_i32((int32_t)world.tile_type[tid(&world, 41, 40)], 1, "neighbor set");
    teardown(&sim, &world);
}

static void test_only_tiles_skip_walls(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;

    check(setup(&sim, &world) == 0, "filter setup");
    place_solid(&world, 18, 18, (uint16_t)TR_TILE_SAND);
    place_solid(&world, 19, 18, 1);
    world.wall_type[tid(&world, 18, 18)] = (uint16_t)TR_WALL_SANDSTONE;
    world.wall_type[tid(&world, 19, 18)] = 0;
    check_i32(tr_gen_shape_rectangle(&shape, 2, 1), TR_WG_OK, "filter rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_only_tile(&action, (uint16_t)TR_TILE_SAND) >= 0,
          "only sand");
    check(tr_gen_action_set_tile(&action, (uint16_t)TR_TILE_HARD_SAND, 0, 1) >= 0,
          "set hard");
    check_i32(tr_world_utils_gen(&sim, 18, 18, &shape, &action), 1, "only gen");
    check_i32((int32_t)world.tile_type[tid(&world, 18, 18)], TR_TILE_HARD_SAND,
              "sand converted");
    check_i32((int32_t)world.tile_type[tid(&world, 19, 18)], 1, "stone skipped");
    world.wall_type[tid(&world, 18, 18)] = (uint16_t)TR_WALL_SANDSTONE;
    world.wall_type[tid(&world, 19, 18)] = 0;

    tr_gen_action_init(&action);
    check(tr_gen_action_skip_wall(&action, (uint16_t)TR_WALL_SANDSTONE) >= 0,
          "skip 187");
    check(tr_gen_action_set_tile(&action, (uint16_t)TR_TILE_SAND, 0, 1) >= 0,
          "skip set");
    check_i32(tr_world_utils_gen(&sim, 18, 18, &shape, &action), 1, "skip gen");
    check_i32((int32_t)world.tile_type[tid(&world, 18, 18)], TR_TILE_HARD_SAND,
              "walled skipped");
    check_i32((int32_t)world.tile_type[tid(&world, 19, 18)], TR_TILE_SAND,
              "unwalled set");
    teardown(&sim, &world);
}

static void test_blotches_draw_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    tr_rng_stream_t expect;
    uint64_t draws0;
    uint64_t want_draws;
    double d0;
    double d1;

    check(setup(&sim, &world) == 0, "blotch setup");
    tr_rng_stream_init(&expect, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&expect, SEED);
    d0 = tr_rng_next_double(&expect, 2010);
    d1 = tr_rng_next_double(&expect, 2011);
    want_draws = 2;
    if (d1 < 0.3) {
        (void)tr_rng_next_range(&expect, 1 - 2, 1, 2012);
        (void)tr_rng_next_range(&expect, 0, 2, 2013);
        (void)tr_rng_next_range(&expect, 1 - 2, 1, 2014);
        (void)tr_rng_next_range(&expect, 0, 2, 2015);
        want_draws = 6;
    }
    (void)d0;
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "blotch rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_blotches_default(&action) >= 0, "blotches default");
    check(tr_gen_action_clear(&action) >= 0, "blotch clear");
    check_i32(tr_world_utils_gen(&sim, 22, 22, &shape, &action), 1, "blotch gen");
    check(sim.gen_rand.draw_count == draws0 + want_draws, "blotch draw count");
    check(tr_rng_state_equal(&sim.gen_rand, &expect), "blotch rng state");
    teardown(&sim, &world);
}

static void test_smooth_and_place_wall(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    int32_t x;
    int32_t y;
    uint64_t draws0;

    check(setup(&sim, &world) == 0, "smooth setup");
    for (x = 19; x <= 21; x++) {
        for (y = 19; y <= 21; y++)
            place_solid(&world, x, y, (uint16_t)TR_TILE_SAND);
    }
    world.state[tid(&world, 20, 19)].bits = 0;
    world.state[tid(&world, 19, 20)].bits = 0;
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "smooth rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_smooth(&action, 0) >= 0, "smooth");
    check_i32(tr_world_utils_gen(&sim, 20, 20, &shape, &action), 1, "smooth gen");
    check_i32((int32_t)((world.state[tid(&world, 20, 20)].bits & TR_STATE_SLOPE_MASK)
                        >> TR_STATE_SLOPE_SHIFT),
              2, "smooth slope 2");

    draws0 = sim.gen_rand.draw_count;
    tr_gen_action_init(&action);
    check(tr_gen_action_place_wall(&action, (uint16_t)TR_WALL_SANDSTONE, 1) >= 0,
          "place wall");
    check_i32(tr_world_utils_gen(&sim, 20, 20, &shape, &action), 1, "wall gen");
    check_i32((int32_t)world.wall_type[tid(&world, 20, 20)], TR_WALL_SANDSTONE,
              "wall type");
    check(sim.gen_rand.draw_count == draws0, "skip framing no wall rng");
    teardown(&sim, &world);
}

static void test_tile_frame_neighbor_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t draws0;
    int32_t x;
    int32_t y;

    check(setup(&sim, &world) == 0, "frame setup");
    sim.skip_framing_during_gen = false;
    for (x = 18; x <= 22; x++) {
        for (y = 18; y <= 22; y++)
            place_solid(&world, x, y, (uint16_t)TR_TILE_SANDSTONE);
    }
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_world_utils_tile_frame(&sim, 20, 20, 1), TR_WG_OK,
              "tile frame neighbors");
    check(sim.gen_rand.draw_count == draws0 + 5, "five reset frames");
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_world_utils_tile_frame(&sim, 20, 20, 0), TR_WG_OK,
              "tile frame self");
    check(sim.gen_rand.draw_count == draws0 + 1, "one reset frame");
    teardown(&sim, &world);
}

static void test_output_on_fail_not_added(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    const tr_point16_t *pts;
    int32_t n;

    check(setup(&sim, &world) == 0, "fail out setup");
    check_i32(tr_gen_shape_rectangle(&shape, 1, 1), TR_WG_OK, "fail rect");
    tr_gen_action_init(&action);
    check(tr_gen_action_is_solid(&action) >= 0, "fail solid");
    check(tr_gen_action_output_last(&action, 0) >= 0, "fail output");
    check_i32(tr_shape_data_reset(&sim, 0), TR_WG_OK, "fail reset");
    check_i32(tr_world_utils_gen(&sim, 12, 12, &shape, &action), 1, "fail gen");
    check_i32(tr_shape_data_view(&sim, 0, &pts, &n), TR_WG_OK, "fail view");
    check_i32(n, 0, "fail does not output");
    teardown(&sim, &world);
}

int main(void)
{
    test_set_tile_keep_wires_and_clear();
    test_clear_tile_keeps_type();
    test_chain_fail_skips_next();
    test_expand_offset_only_not_in_shape();
    test_only_tiles_skip_walls();
    test_blotches_draw_order();
    test_smooth_and_place_wall();
    test_tile_frame_neighbor_order();
    test_output_on_fail_not_added();
    if (g_fails != 0) {
        fprintf(stderr, "%d failures\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_actions_test\n");
    return 0;
}
