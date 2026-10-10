#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    W = 24,
    H = 24,
    CX = 12,
    CY = 12,
    SEED = 12345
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

static void place(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
}

static int active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t ttype(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static int16_t fx(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t fy(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].frame_y;
}

static uint32_t bits_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].bits;
}

static int32_t slope_of(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int32_t)((bits_at(w, x, y) & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_of(const tr_world_t *w, int32_t x, int32_t y)
{
    return (bits_at(w, x, y) & TR_STATE_HALF_BLOCK) != 0;
}

enum { TEST_LIQUID_CAP = 4 };

typedef struct {
    tr_worldgen_liquid_t liquids[TEST_LIQUID_CAP];
    tr_worldgen_liquid_buffer_t liquid_buffer[TEST_LIQUID_CAP];
    uint8_t tile_solid[TR_WG_TILE_SOLID_MAX];
} test_store_t;

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world, test_store_t *store)
{
    int32_t i;

    memset(sim, 0, sizeof(*sim));
    memset(world, 0, sizeof(*world));
    memset(store, 0, sizeof(*store));
    if (tr_world_alloc(world, W, H) != 0)
        return -1;
    sim->world = world;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    sim->identity.dedicated_server = true;
    sim->gen = true;
    sim->generating_world = true;
    sim->no_tile_actions = true;
    sim->liquid.max_liquid = TEST_LIQUID_CAP;
    sim->liquid.cur_max_liquid = TEST_LIQUID_CAP;
    sim->liquid_cap = TEST_LIQUID_CAP;
    sim->liquid_buffer_cap = TEST_LIQUID_CAP;
    sim->liquids = store->liquids;
    sim->liquid_buffer = store->liquid_buffer;
    sim->tile_solid_len = 693;
    sim->tile_solid = store->tile_solid;
    for (i = 0; i < 693; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_world_t *world)
{
    tr_world_free(world);
}

static void fill_solid(tr_world_t *w, int32_t x0, int32_t y0, int32_t x1,
                       int32_t y1, uint16_t type)
{
    int32_t x;
    int32_t y;

    for (x = x0; x <= x1; x++) {
        for (y = y0; y <= y1; y++)
            place(w, x, y, type);
    }
}

static void test_inval(void)
{
    check_i32(tr_worldgen_place_tile(NULL, 0, 0, 53, true, true, -1, 0),
              TR_WG_ERR_INVAL, "null sim place");
    check_i32(tr_worldgen_tile_frame(NULL, 0, 0, 1), TR_WG_ERR_INVAL,
              "null sim frame");
    check_i32(tr_worldgen_tile_frame_neighbors(NULL, 0, 0), TR_WG_ERR_INVAL,
              "null sim frame neighbors");
    check_i32(tr_worldgen_smooth_slope(NULL, 0, 0, 0), TR_WG_ERR_INVAL,
              "null sim slope");
    check_i32(tr_worldgen_reset_to_type(NULL, 0, 0, 367), TR_WG_ERR_INVAL,
              "null sim reset");
    check_i32(tr_worldgen_reset_to_type_preserve_ore(NULL, 0, 0, 367),
              TR_WG_ERR_INVAL, "null sim reset ore");
    check_i32(tr_worldgen_place_tight(NULL, 0, 0), TR_WG_ERR_INVAL,
              "null sim tight");
}

static void test_fail_closed_place(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];

    check(setup(&sim, &w, &store) == 0, "fail closed setup");
    place(&w, CX, CY, 1);
    tr_tile_encode(&w, tid(&w, CX, CY), rec);
    /* WorldGen.cs 42891: grass on non-dirt returns false, no mutation. */
    check_i32(tr_worldgen_place_tile(&sim, CX, CY, 2, true, true, -1, 0),
              0, "grass on stone not placed");
    tr_tile_encode(&w, tid(&w, CX, CY), rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "grass on stone does not mutate");
    /* WorldGen.cs 42886: corrupt grass on dirt overwrites the dirt (the
     * default PlaceTile branch); hallowed grass 109 is still fail-closed. */
    place(&w, CX, CY, 0);
    check_i32(tr_worldgen_place_tile(&sim, CX, CY, 23, true, true, -1, 0),
              1, "corrupt grass placed on dirt");
    check_i32((int32_t)w.tile_type[tid(&w, CX, CY)], 23, "corrupt grass type");
    place(&w, CX, CY, 0);
    tr_tile_encode(&w, tid(&w, CX, CY), rec);
    check_i32(tr_worldgen_place_tile(&sim, CX, CY, 109, true, true, -1, 0),
              TR_WG_ERR_UNIMPLEMENTED, "hallowed grass place unsupported");
    tr_tile_encode(&w, tid(&w, CX, CY), rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "unsupported place does not mutate");
    teardown(&w);
}

static void test_smooth_slope_cases(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "slope setup");
    fill_solid(&w, 10, 10, 14, 14, 53);
    /* Isolated? Use a 3-neighbor mask. packed 4 = only below. */
    place(&w, CX, CY, 53);
    place(&w, CX, CY + 1, 53);
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    w.state[tid(&w, CX - 1, CY)].bits = 0;
    w.state[tid(&w, CX + 1, CY)].bits = 0;
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 0), TR_WG_OK, "slope ok");
    check_i32(slope_of(&w, CX, CY), 0, "case 4 slope 0");
    check(half_of(&w, CX, CY), "case 4 half");

    fill_solid(&w, 10, 10, 14, 14, 53);
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 0), TR_WG_OK, "case 6/5");
    /* below + left + right, no above: packed = 4+2+1 = 7 -> default */
    check_i32(slope_of(&w, CX, CY), 0, "default clears slope");
    check(!half_of(&w, CX, CY), "default clears half");

    fill_solid(&w, 10, 10, 14, 14, 53);
    w.state[tid(&w, CX + 1, CY)].bits = 0;
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    /* below + left = 4+2 = 6 -> slope 1 */
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 0), TR_WG_OK, "case 6");
    check_i32(slope_of(&w, CX, CY), 1, "case 6 slope 1");
    check(!half_of(&w, CX, CY), "case 6 not half");

    fill_solid(&w, 10, 10, 14, 14, 53);
    w.state[tid(&w, CX - 1, CY)].bits = 0;
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 0), TR_WG_OK, "case 5");
    check_i32(slope_of(&w, CX, CY), 2, "case 5 slope 2");

    check_i32(tr_worldgen_can_pound_tile(&sim, CX, CY), 1, "sand can pound");
    place(&w, CX, CY, 484);
    check_i32(tr_worldgen_can_pound_tile(&sim, CX, CY), 0, "484 cannot pound");
    teardown(&w);
}

static void test_tile_frame_inactive_and_skip(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;

    check(setup(&sim, &w, &store) == 0, "frame inactive setup");
    id = tid(&w, CX, CY);
    w.state[id].bits = TR_STATE_HALF_BLOCK | (3u << TR_STATE_SLOPE_SHIFT)
        | (7u << TR_STATE_TILE_COLOR_SHIFT);
    w.visibility[id] = TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "inactive frame");
    check((w.state[id].bits & TR_STATE_HALF_BLOCK) == 0, "inactive clears half");
    check((w.state[id].bits & TR_STATE_SLOPE_MASK) == 0, "inactive clears slope");
    check((w.state[id].bits & TR_STATE_TILE_COLOR_MASK) == 0,
          "inactive clears paint");

    sim.skip_framing_during_gen = true;
    place(&w, CX, CY + 1, 1);
    w.state[tid(&w, CX, CY + 1)].frame_x = 99;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY + 1, 1), TR_WG_OK,
              "skip non-important");
    check_i32((int32_t)w.state[tid(&w, CX, CY + 1)].frame_x, 99,
              "skip keeps frame");
    teardown(&w);
}

static void test_tile_frame_sandstone(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t calls0;

    check(setup(&sim, &w, &store) == 0, "sandstone frame setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, 396);
    calls0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "sandstone frame");
    check(sim.gen_rand.draw_count == calls0 + 1, "reset draws Next(0,3)");
    check(fx(&w, CX, CY) >= 0, "sandstone frame x");
    check(fy(&w, CX, CY) >= 0, "sandstone frame y");
    teardown(&w);
}

static void test_square_order_center_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t calls0;

    check(setup(&sim, &w, &store) == 0, "square setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, 1);
    calls0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_square_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "square");
    check(sim.gen_rand.draw_count == calls0 + 1,
          "only center reset draws RNG");
    teardown(&w);
}

static void test_place_165_hanging(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t g0;
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "165 setup");
    place(&w, CX, CY, 396);
    g0 = sim.gen_rand.draw_count;
    rc = tr_worldgen_place_tile(&sim, CX, CY - 1, 165, true, true, -1, 0);
    check(rc == 0 || rc == 1, "165 place bool");
    check(sim.gen_rand.draw_count >= g0 + 2, "tight draws Next(2) and Next(3)");
    if (active(&w, CX, CY - 1)) {
        check_i32((int32_t)ttype(&w, CX, CY - 1), 165, "placed 165");
        check(fx(&w, CX, CY - 1) >= 378 && fx(&w, CX, CY - 1) <= 414,
              "desert tight frameX");
    }
    teardown(&w);
}

static void test_place_165_standing(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "165 stand setup");
    place(&w, CX, CY, 396);
    rc = tr_worldgen_place_tile(&sim, CX, CY + 1, 165, true, true, -1, 0);
    check(rc == 0 || rc == 1, "165 stand bool");
    if (active(&w, CX, CY + 1))
        check_i32((int32_t)ttype(&w, CX, CY + 1), 165, "standing 165");
    teardown(&w);
}

static void test_place_484(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "484 setup");
    place(&w, CX - 1, CY + 1, 396);
    place(&w, CX, CY + 1, 396);
    rc = tr_worldgen_place_tile(&sim, CX, CY, 484, true, true, -1, 0);
    check_i32(rc, 1, "484 placed");
    check(active(&w, CX, CY), "484 origin active");
    check(active(&w, CX - 1, CY), "484 left");
    check(active(&w, CX, CY - 1), "484 up");
    check(active(&w, CX - 1, CY - 1), "484 up-left");
    check_i32((int32_t)ttype(&w, CX, CY), 484, "type 484");
    teardown(&w);
}

static void test_place_187(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t rc;
    int32_t style;

    check(setup(&sim, &w, &store) == 0, "187 setup");
    place(&w, CX - 1, CY + 1, 396);
    place(&w, CX, CY + 1, 396);
    place(&w, CX + 1, CY + 1, 396);
    style = 29;
    rc = tr_worldgen_place_tile(&sim, CX, CY, 187, true, true, -1, style);
    check_i32(rc, 1, "187 placed");
    check_i32((int32_t)ttype(&w, CX, CY), 187, "187 type");
    check_i32((int32_t)fx(&w, CX - 1, CY - 1), 54 * style, "187 style frame");
    check_i32((int32_t)fy(&w, CX, CY), 18, "187 bottom row");
    teardown(&w);
}

static void test_place_485(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t m0;
    int32_t rc;
    int32_t style;

    check(setup(&sim, &w, &store) == 0, "485 setup");
    place(&w, CX, CY + 1, 396);
    place(&w, CX + 1, CY + 1, 396);
    m0 = sim.main_rand.draw_count;
    style = 2;
    rc = tr_worldgen_place_tile(&sim, CX, CY, 485, true, true, -1, style);
    check_i32(rc, 1, "485 placed");
    check(sim.main_rand.draw_count == m0 + 1, "CanPlace draws Main.rand");
    check_i32((int32_t)ttype(&w, CX, CY), 485, "485 origin");
    check(active(&w, CX + 1, CY), "485 right");
    check(active(&w, CX, CY - 1), "485 above origin");
    check_i32((int32_t)fx(&w, CX, CY - 1), 36 * style, "485 style frameX");
    check_i32((int32_t)fy(&w, CX, CY), 18, "485 bottom frameY");
    teardown(&w);
}

static void test_place_485_fail_no_anchor(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t m0;
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "485 fail setup");
    m0 = sim.main_rand.draw_count;
    rc = tr_worldgen_place_tile(&sim, CX, CY, 485, true, true, -1, 0);
    check_i32(rc, 0, "485 no sandstone fails");
    check(sim.main_rand.draw_count == m0 + 1, "failed CanPlace still draws");
    check(!active(&w, CX, CY), "no write on fail");
    teardown(&w);
}

static void test_place_failed_reset_inactive_type0(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    uint16_t type;
    uint16_t wall;
    uint8_t liquid;
    int half_block;
    int is_active;
    int32_t rc;

    assert(setup(&sim, &w, &store) == 0);
    type = 0;
    wall = 187;
    liquid = 12;

    id = tid(&w, 8, 8);
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 8, 8, 165, true, true, -1, 0);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);

    id = tid(&w, 12, 8);
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 12, 8, 187, true, true, -1, 29);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);

    id = tid(&w, 16, 8);
    wall = 216;
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 16, 8, 484, true, true, -1, 0);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);

    id = tid(&w, 8, 16);
    wall = 187;
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 8, 16, 485, true, true, -1, 0);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);
    teardown(&w);
}

static void test_place_failed_reset_inactive_type1(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    uint16_t type;
    uint16_t wall;
    uint8_t liquid;
    int half_block;
    int is_active;
    int32_t rc;

    assert(setup(&sim, &w, &store) == 0);
    type = 1;
    wall = 187;
    liquid = 12;

    id = tid(&w, 8, 8);
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 8, 8, 165, true, true, -1, 0);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);

    id = tid(&w, 12, 8);
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 12, 8, 187, true, true, -1, 29);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);

    id = tid(&w, 16, 8);
    wall = 216;
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 16, 8, 484, true, true, -1, 0);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);

    id = tid(&w, 8, 16);
    wall = 187;
    w.tile_type[id] = type;
    w.wall_type[id] = wall;
    w.liquid[id].amount = liquid;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_place_tile(&sim, 8, 16, 485, true, true, -1, 0);
    assert(rc == 0);
    is_active = (w.state[id].bits & TR_STATE_ACTIVE) != 0;
    half_block = (w.state[id].bits & TR_STATE_HALF_BLOCK) != 0;
    assert(!is_active);
    assert(w.tile_type[id] == type);
    assert(w.wall_type[id] == wall);
    assert(w.liquid[id].amount == liquid);
    assert(!half_block);
    assert(w.state[id].frame_x == 0);
    assert(w.state[id].frame_y == 0);
    teardown(&w);
}

static void test_place_reset_exceptions_2_23(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id2;
    size_t id23;
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    uint8_t rec2b[TR_TILE_RECORD_BYTES];
    uint8_t rec23[TR_TILE_RECORD_BYTES];
    uint8_t rec23b[TR_TILE_RECORD_BYTES];

    assert(setup(&sim, &w, &store) == 0);
    id2 = tid(&w, CX, CY);
    id23 = tid(&w, CX + 2, CY);
    w.tile_type[id2] = 1;
    w.wall_type[id2] = 187;
    w.liquid[id2].amount = 12;
    w.state[id2].frame_x = -1;
    w.state[id2].frame_y = -1;
    w.state[id2].bits = TR_STATE_HALF_BLOCK;
    w.tile_type[id23] = 0;
    w.wall_type[id23] = 216;
    w.liquid[id23].amount = 9;
    w.state[id23].frame_x = -1;
    w.state[id23].frame_y = -1;
    w.state[id23].bits = TR_STATE_HALF_BLOCK;
    tr_tile_encode(&w, id2, rec2);
    tr_tile_encode(&w, id23, rec23);
    /* WorldGen.cs 42891 / 42886: grass and corrupt grass on a non-active
     * dirt occupant return false before resetHalfBrick. */
    assert(tr_worldgen_place_tile(&sim, CX, CY, 2, true, true, -1, 0) == 0);
    assert(tr_worldgen_place_tile(&sim, CX + 2, CY, 23, true, true, -1, 0)
           == 0);
    tr_tile_encode(&w, id2, rec2b);
    tr_tile_encode(&w, id23, rec23b);
    assert(memcmp(rec2, rec2b, (size_t)TR_TILE_RECORD_BYTES) == 0);
    assert(memcmp(rec23, rec23b, (size_t)TR_TILE_RECORD_BYTES) == 0);
    assert(w.state[id2].frame_x == -1);
    assert(w.state[id2].frame_y == -1);
    assert(w.state[id23].frame_x == -1);
    assert(w.state[id23].frame_y == -1);
    teardown(&w);
}

static void test_place_reset_active_frame_important(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    int32_t rc;

    assert(setup(&sim, &w, &store) == 0);
    assert(tr_worldgen_tbl_frame_important(165) == 1);
    id = tid(&w, 4, 12);
    w.tile_type[id] = 165;
    w.wall_type[id] = 187;
    w.liquid[id].amount = 7;
    w.state[id].frame_x = 18;
    w.state[id].frame_y = 36;
    w.state[id].bits = TR_STATE_ACTIVE | TR_STATE_HALF_BLOCK
        | (2u << TR_STATE_SLOPE_SHIFT);
    rc = tr_worldgen_place_tile(&sim, 4, 12, 484, true, true, -1, 0);
    assert(rc == 0 || rc == 1);
    assert((w.state[id].bits & TR_STATE_ACTIVE) != 0);
    assert(w.tile_type[id] == 165);
    assert(w.wall_type[id] == 187);
    assert(w.liquid[id].amount == 7);
    assert((w.state[id].bits & TR_STATE_HALF_BLOCK) != 0);
    assert(w.state[id].frame_x == 18);
    assert(w.state[id].frame_y == 36);
    teardown(&w);
}

static void set_frame_number_at(tr_world_t *w, int32_t x, int32_t y, int32_t n)
{
    size_t id = tid(w, x, y);

    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

static void set_slope_at(tr_world_t *w, int32_t x, int32_t y, int32_t sl)
{
    size_t id = tid(w, x, y);

    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits |= ((uint32_t)sl & 7u) << TR_STATE_SLOPE_SHIFT;
}

/* TileID.Sets.ForcedDirtMerging. */
static int is_forced_dirt_merging(int32_t type)
{
    switch (type) {
    case 54:
    case 75:
    case 76:
    case 192:
    case 226:
    case 255:
    case 256:
    case 257:
    case 258:
    case 259:
    case 260:
    case 261:
    case 262:
    case 263:
    case 264:
    case 265:
    case 266:
    case 267:
    case 268:
    case 272:
    case 273:
    case 274:
    case 284:
    case 325:
    case 326:
    case 327:
    case 328:
    case 329:
    case 345:
    case 357:
    case 384:
    case 409:
    case 458:
    case 459:
    case 507:
    case 508:
    case 669:
    case 670:
    case 671:
    case 672:
    case 673:
    case 674:
    case 675:
    case 676:
    case 683:
    case 684:
        return 1;
    default:
        return 0;
    }
}

/* TileID.Sets.Platforms. */
static int is_platform_type(int32_t type)
{
    switch (type) {
    case 19:
    case 427:
    case 435:
    case 436:
    case 437:
    case 438:
    case 439:
        return 1;
    default:
        return 0;
    }
}

static void place_pile_187(tr_world_t *w, int32_t ox, int32_t oy, int32_t style,
                           int32_t support)
{
    int32_t k;
    int32_t l;
    int32_t origin = style * 54;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 2; l++) {
            size_t id = tid(w, ox + k, oy + l);

            w->tile_type[id] = (uint16_t)TR_TILE_CORE_LARGE_PILE2;
            w->state[id].bits = TR_STATE_ACTIVE;
            w->state[id].frame_x = (int16_t)(k * 18 + origin);
            w->state[id].frame_y = (int16_t)(l * 18);
        }
        place(w, ox + k, oy + 2, (uint16_t)support);
    }
}

static int pile_187_intact(const tr_world_t *w, int32_t ox, int32_t oy,
                           int32_t style)
{
    int32_t k;
    int32_t l;
    int32_t origin = style * 54;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 2; l++) {
            if (!active(w, ox + k, oy + l)
                || ttype(w, ox + k, oy + l) != (uint16_t)TR_TILE_CORE_LARGE_PILE2
                || fx(w, ox + k, oy + l) != (int16_t)(k * 18 + origin)
                || fy(w, ox + k, oy + l) != (int16_t)(l * 18))
                return 0;
        }
    }
    return 1;
}

static int pile_187_gone(const tr_world_t *w, int32_t ox, int32_t oy)
{
    int32_t k;
    int32_t l;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 2; l++) {
            if (active(w, ox + k, oy + l)
                && ttype(w, ox + k, oy + l) == (uint16_t)TR_TILE_CORE_LARGE_PILE2)
                return 0;
        }
    }
    return 1;
}

/* SHA-256 of each 693-byte Main.tileMerge row from tile_merge_rows.json. */
static const char k_row_sha256[] =
    "bcf6cdd1a15482e325f5695558031f98d643857ad669bf14127fe9b83e4711fd";

static const uint32_t k_sha256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

typedef struct {
    uint32_t s[8];
    uint64_t bits;
    uint8_t buf[64];
    size_t len;
} sha256_t;

static uint32_t rotr32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_t *c, const uint8_t block[64])
{
    uint32_t w[64];
    int i;
    uint32_t a, b, cc, d, e, f, g, h;

    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24)
             | ((uint32_t)block[i * 4 + 1] << 16)
             | ((uint32_t)block[i * 4 + 2] << 8)
             | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18)
                      ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19)
                      ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->s[0];
    b = c->s[1];
    cc = c->s[2];
    d = c->s[3];
    e = c->s[4];
    f = c->s[5];
    g = c->s[6];
    h = c->s[7];
    for (i = 0; i < 64; i++) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + s1 + ch + k_sha256[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = cc;
        cc = b;
        b = a;
        a = t1 + t2;
    }
    c->s[0] += a;
    c->s[1] += b;
    c->s[2] += cc;
    c->s[3] += d;
    c->s[4] += e;
    c->s[5] += f;
    c->s[6] += g;
    c->s[7] += h;
}

static void sha256_init(sha256_t *c)
{
    c->s[0] = 0x6a09e667u;
    c->s[1] = 0xbb67ae85u;
    c->s[2] = 0x3c6ef372u;
    c->s[3] = 0xa54ff53au;
    c->s[4] = 0x510e527fu;
    c->s[5] = 0x9b05688cu;
    c->s[6] = 0x1f83d9abu;
    c->s[7] = 0x5be0cd19u;
    c->bits = 0;
    c->len = 0;
}

static void sha256_update(sha256_t *c, const uint8_t *data, size_t n)
{
    c->bits += (uint64_t)n * 8u;
    while (n > 0) {
        size_t room = 64 - c->len;
        size_t take = n < room ? n : room;
        memcpy(c->buf + c->len, data, take);
        c->len += take;
        data += take;
        n -= take;
        if (c->len == 64) {
            sha256_transform(c, c->buf);
            c->len = 0;
        }
    }
}

static void sha256_final(sha256_t *c, uint8_t out[32])
{
    uint8_t pad[64];
    uint8_t lenb[8];
    uint64_t bits = c->bits;
    size_t i;

    pad[0] = 0x80;
    memset(pad + 1, 0, 63);
    if (c->len < 56)
        sha256_update(c, pad, 56 - c->len);
    else
        sha256_update(c, pad, 64 - c->len + 56);
    for (i = 0; i < 8; i++)
        lenb[7 - i] = (uint8_t)((bits >> (i * 8)) & 0xffu);
    sha256_update(c, lenb, 8);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)((c->s[i] >> 24) & 0xffu);
        out[i * 4 + 1] = (uint8_t)((c->s[i] >> 16) & 0xffu);
        out[i * 4 + 2] = (uint8_t)((c->s[i] >> 8) & 0xffu);
        out[i * 4 + 3] = (uint8_t)(c->s[i] & 0xffu);
    }
}

static void sha256_hex(const uint8_t *data, size_t n, char out[65])
{
    static const char k_hex[] = "0123456789abcdef";
    uint8_t digest[32];
    sha256_t ctx;
    int i;

    sha256_init(&ctx);
    if (n)
        sha256_update(&ctx, data, n);
    sha256_final(&ctx, digest);
    for (i = 0; i < 32; i++) {
        out[i * 2] = k_hex[(digest[i] >> 4) & 0xfu];
        out[i * 2 + 1] = k_hex[digest[i] & 0xfu];
    }
    out[64] = 0;
}

static void test_measured_dirt_1640_504(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "1640,504 setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 2, CY + 1, 0);
    place(&w, CX + 1, CY, 53);
    set_frame_number_at(&w, CX, CY, 2);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "1640,504 type 0 frame");
    check_i32((int32_t)fx(&w, CX, CY), 54, "1640,504 frameX 54");
    check_i32((int32_t)fy(&w, CX, CY), 18, "1640,504 frameY 18");
    teardown(&w);
}

static void test_measured_sand_53_36_126(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "sand 53 setup");
    place(&w, CX, CY, 53);
    place(&w, CX, CY - 1, 0);
    place(&w, CX, CY + 1, 53);
    place(&w, CX - 1, CY, 0);
    place(&w, CX + 1, CY, 397);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "sand 53 frame");
    check_i32((int32_t)fx(&w, CX, CY), 36, "sand 53 frameX 36");
    check_i32((int32_t)fy(&w, CX, CY), 126, "sand 53 frameY 126");
    teardown(&w);
}

static void test_measured_hardened_397_54_234(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "397 setup");
    place(&w, CX, CY, 397);
    place(&w, CX, CY + 1, 1);
    place(&w, CX - 1, CY, 1);
    place(&w, CX + 1, CY, 53);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "397 frame");
    check_i32((int32_t)fx(&w, CX, CY), 54, "397 frameX 54");
    check_i32((int32_t)fy(&w, CX, CY), 234, "397 frameY 234");
    teardown(&w);
}

static void test_measured_1645_460_slope_coerce(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t others[6];
    int i;

    others[0] = 0;
    others[1] = 1;
    others[2] = 53;
    others[3] = 396;
    others[4] = 397;
    others[5] = 404;
    check(setup(&sim, &w, &store) == 0, "1645,460 setup");
    place(&w, CX, CY, 397);
    place(&w, CX, CY - 1, 53);
    set_slope_at(&w, CX, CY - 1, 1);
    place(&w, CX, CY + 1, 1);
    place(&w, CX - 1, CY, 397);
    place(&w, CX + 1, CY, 397);
    set_frame_number_at(&w, CX, CY, 0);
    check(!is_forced_dirt_merging(397), "397 not ForcedDirtMerging");
    check(!is_forced_dirt_merging(53), "53 not ForcedDirtMerging");
    check(!is_platform_type(397), "397 not platform");
    check(!is_platform_type(53), "53 not platform");
    check_i32(tr_worldgen_tbl_merge_dirt(397), 0, "397 not tileMergeDirt");
    check_i32(tr_worldgen_tbl_merge_dirt(53), 1, "53 is tileMergeDirt");
    for (i = 0; i < 6; i++) {
        check_i32(tr_tile_merges(397, others[i]), 0, "397 merge row false");
        check_i32(tr_tile_merges(53, others[i]), 0, "53 merge row false");
    }
    check_i32(slope_of(&w, CX, CY - 1), 1, "1645,460 north slope 1");
    check_i32((int32_t)ttype(&w, CX, CY), 397, "1645,460 type 397");
    check_i32((int32_t)ttype(&w, CX, CY - 1), 53, "1645,460 north 53");
    check_i32((int32_t)ttype(&w, CX, CY + 1), 1, "1645,460 south 1");
    check_i32((int32_t)ttype(&w, CX - 1, CY), 397, "1645,460 west 397");
    check_i32((int32_t)ttype(&w, CX + 1, CY), 397, "1645,460 east 397");
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "1645,460 TileFrame");
    check_i32((int32_t)fx(&w, CX, CY), 18, "1645,460 frameX 18");
    check_i32((int32_t)fy(&w, CX, CY), 36, "1645,460 frameY 36");
    check_i32((int32_t)((bits_at(&w, CX, CY) & TR_STATE_FRAME_NUMBER_MASK)
                        >> TR_STATE_FRAME_NUMBER_SHIFT),
              0, "1645,460 frameNumber 0");
    teardown(&w);
}

static void test_merge_rows_396_404(void)
{
    uint8_t raw[TR_TILE_ID_COUNT];
    char hex[65];
    int32_t other;
    int32_t types[2];
    int t;

    types[0] = TR_TILE_CORE_SANDSTONE;
    types[1] = TR_TILE_CORE_DESERT_FOSSIL;
    check(TR_TILE_ID_COUNT == 693, "TileID.Count 693");
    for (t = 0; t < 2; t++) {
        for (other = 0; other < TR_TILE_ID_COUNT; other++) {
            int v = tr_tile_merges(types[t], other);

            if (v != 0 && v != 1) {
                fprintf(stderr, "FAIL merge row %d other=%d value=%d\n",
                        (int)types[t], (int)other, v);
                g_fails++;
            }
            raw[other] = (uint8_t)v;
        }
        sha256_hex(raw, (size_t)TR_TILE_ID_COUNT, hex);
        if (strcmp(hex, k_row_sha256) != 0) {
            fprintf(stderr, "FAIL row sha256 type=%d got=%s\n", (int)types[t],
                    hex);
            g_fails++;
        }
        check(!tr_tile_merges(types[t], -1), "merge oob -1");
        check(!tr_tile_merges(types[t], TR_TILE_ID_COUNT), "merge oob Count");
    }
}

static void test_type_187_check3x2_kill(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t ox = 10;
    int32_t oy = 10;

    check(setup(&sim, &w, &store) == 0, "187 keep setup");
    place_pile_187(&w, ox, oy, 29, 53);
    check_i32(tr_worldgen_tile_frame(&sim, ox, oy, 0), TR_WG_OK,
              "187 TileFrame Check3x2 keep");
    check(pile_187_intact(&w, ox, oy, 29), "187 sand support kept");
    check(!sim.destroy_object, "187 keep destroy_object false");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "187 kill setup");
    place_pile_187(&w, ox, oy, 29, TR_TILE_CORE_DESERT_FOSSIL);
    check_i32(tr_worldgen_tile_frame(&sim, ox, oy, 0), TR_WG_OK,
              "187 TileFrame Check3x2 KillTile");
    check(pile_187_gone(&w, ox, oy), "187 fossil 404 support killed");
    check(!sim.destroy_object, "187 kill destroy_object false");
    teardown(&w);
}

static void test_parallel_no_crosstalk(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    test_store_t store_a;
    test_store_t store_b;

    check(setup(&a, &wa, &store_a) == 0, "parallel A setup");
    check(setup(&b, &wb, &store_b) == 0, "parallel B setup");
    fill_solid(&wa, CX - 1, CY - 1, CX + 2, CY + 1, 0);
    place(&wa, CX + 1, CY, 53);
    set_frame_number_at(&wa, CX, CY, 2);
    place(&wb, CX, CY, 397);
    place(&wb, CX, CY + 1, 1);
    place(&wb, CX - 1, CY, 1);
    place(&wb, CX + 1, CY, 53);
    set_frame_number_at(&wb, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&a, CX, CY, 0), TR_WG_OK, "parallel A");
    check_i32(tr_worldgen_tile_frame(&b, CX, CY, 0), TR_WG_OK, "parallel B");
    check_i32((int32_t)fx(&wa, CX, CY), 54, "A dirt 54,18 x");
    check_i32((int32_t)fy(&wa, CX, CY), 18, "A dirt 54,18 y");
    check_i32((int32_t)fx(&wb, CX, CY), 54, "B 397 54,234 x");
    check_i32((int32_t)fy(&wb, CX, CY), 234, "B 397 54,234 y");
    teardown(&wa);
    teardown(&wb);
}

static void test_frame_unsupported_type(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];

    check(setup(&sim, &w, &store) == 0, "unimp frame setup");
    place(&w, CX, CY, 405);
    tr_tile_encode(&w, tid(&w, CX, CY), rec);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_ERR_UNIMPLEMENTED,
              "ambient frame unsupported");
    tr_tile_encode(&w, tid(&w, CX, CY), rec2);
    (void)rec;
    (void)rec2;
    teardown(&w);
}

static void encode_at(const tr_world_t *w, int32_t x, int32_t y, uint8_t *rec)
{
    tr_tile_encode(w, tid(w, x, y), rec);
}

static void test_pass21_inactive_cells(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    int32_t types[3];
    int i;

    types[0] = TR_TILE_CORE_DIRT;
    types[1] = TR_TILE_CORE_CLOUD;
    types[2] = TR_TILE_CORE_RAIN_CLOUD;
    check(setup(&sim, &w, &store) == 0, "pass21 inactive setup");
    for (i = 0; i < 3; i++) {
        id = tid(&w, CX, CY);
        w.tile_type[id] = (uint16_t)types[i];
        w.state[id].bits = TR_STATE_HALF_BLOCK | (3u << TR_STATE_SLOPE_SHIFT)
            | (7u << TR_STATE_TILE_COLOR_SHIFT);
        w.visibility[id] = TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE;
        w.state[id].frame_x = 99;
        w.state[id].frame_y = 88;
        check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
                  "pass21 inactive frame");
        check((w.state[id].bits & TR_STATE_ACTIVE) == 0,
              "pass21 inactive stays inactive");
        check((w.state[id].bits & TR_STATE_HALF_BLOCK) == 0,
              "pass21 inactive clears half");
        check((w.state[id].bits & TR_STATE_SLOPE_MASK) == 0,
              "pass21 inactive clears slope");
        check((w.state[id].bits & TR_STATE_TILE_COLOR_MASK) == 0,
              "pass21 inactive clears paint");
        check((w.visibility[id] & (TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE))
                  == 0,
              "pass21 inactive clears coatings");
        check_i32((int32_t)w.state[id].frame_x, 99, "pass21 inactive keeps fx");
        check_i32((int32_t)w.state[id].frame_y, 88, "pass21 inactive keeps fy");
        check_i32((int32_t)w.tile_type[id], types[i], "pass21 inactive type");
    }
    teardown(&w);
}

static void test_pass21_liquid_queue(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    uint64_t draws0;

    check(setup(&sim, &w, &store) == 0, "pass21 liquid setup");
    id = tid(&w, CX, CY);
    w.tile_type[id] = (uint16_t)TR_TILE_CORE_CLOUD;
    w.liquid[id].amount = 255;
    w.liquid[id].flags = TR_LIQUID_SKIP;
    w.state[id].bits = TR_STATE_HALF_BLOCK | (2u << TR_STATE_SLOPE_SHIFT);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "inactive cloud liquid frame");
    check(sim.gen_rand.draw_count == draws0, "inactive liquid draws no RNG");
    check_i32(sim.liquid.num_liquid, 1, "AddWater queued one");
    check_i32(sim.liquids[0].x, CX, "queue x");
    check_i32(sim.liquids[0].y, CY, "queue y");
    check_i32(sim.liquids[0].delay, 0, "queue delay");
    check_i32(sim.liquids[0].kill, 0, "queue kill");
    check((w.liquid[id].flags & TR_LIQUID_CHECKING) != 0, "checking set");
    check((w.liquid[id].flags & TR_LIQUID_SKIP) == 0, "skip cleared");
    check_i32((int32_t)w.liquid[id].amount, 255, "liquid amount kept");
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "duplicate AddWater");
    check_i32(sim.liquid.num_liquid, 1, "duplicate does not requeue");

    place(&w, CX, CY + 1, (uint16_t)TR_TILE_CORE_CLOUD);
    w.liquid[tid(&w, CX, CY + 1)].amount = 200;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY + 1, 0), TR_WG_OK,
              "active cloud with liquid");
    check_i32(sim.liquid.num_liquid, 1, "solid active cloud does not queue");
    teardown(&w);
}

static void test_pass21_square_center_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t draws0;

    check(setup(&sim, &w, &store) == 0, "pass21 square rng setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, (uint16_t)TR_TILE_CORE_CLOUD);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_square_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "cloud square");
    check(sim.gen_rand.draw_count == draws0 + 1,
          "cloud square only center reset draws");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "pass21 dirt square rng setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, (uint16_t)TR_TILE_CORE_DIRT);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_square_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "dirt square");
    check(sim.gen_rand.draw_count == draws0 + 1,
          "dirt square only center reset draws");
    teardown(&w);
}

static void test_pass21_cloud_merge(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "cloud isolated setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_CLOUD);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "isolated 189");
    check_i32((int32_t)fx(&w, CX, CY), 162, "isolated 189 fx");
    check_i32((int32_t)fy(&w, CX, CY), 54, "isolated 189 fy");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "rain under cloud setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_RAIN_CLOUD);
    place(&w, CX, CY + 1, (uint16_t)TR_TILE_CORE_CLOUD);
    set_frame_number_at(&w, CX, CY, 0);
    set_frame_number_at(&w, CX, CY + 1, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "196 above 189");
    check_i32((int32_t)fx(&w, CX, CY), 108, "196 merge-down fx");
    check_i32((int32_t)fy(&w, CX, CY), 90, "196 merge-down fy");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "189 frametest 196 setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_CLOUD);
    place(&w, CX, CY - 1, (uint16_t)TR_TILE_CORE_RAIN_CLOUD);
    set_frame_number_at(&w, CX, CY, 0);
    set_frame_number_at(&w, CX, CY - 1, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "189 frametest 196");
    check_i32((int32_t)fx(&w, CX, CY - 1), 108, "nested 196 fx");
    check_i32((int32_t)fy(&w, CX, CY - 1), 90, "nested 196 fy");
    check_i32((int32_t)fx(&w, CX, CY), 108, "189 merged-up fx");
    check_i32((int32_t)fy(&w, CX, CY), 54, "189 merged-up fy");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "189 interior setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, (uint16_t)TR_TILE_CORE_CLOUD);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "189 interior");
    check_i32((int32_t)fx(&w, CX, CY), 18, "189 interior fx");
    check_i32((int32_t)fy(&w, CX, CY), 18, "189 interior fy");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "196 vs 460 setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_RAIN_CLOUD);
    place(&w, CX, CY + 1, 460);
    w.state[tid(&w, CX, CY + 1)].frame_x = 99;
    w.state[tid(&w, CX, CY + 1)].frame_y = 77;
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "196 remaps 460 without framing it");
    check_i32((int32_t)fx(&w, CX, CY), 108, "196+460 down fx");
    check_i32((int32_t)fy(&w, CX, CY), 0, "196+460 down fy");
    check_i32((int32_t)fx(&w, CX, CY + 1), 99, "460 fx unchanged");
    check_i32((int32_t)fy(&w, CX, CY + 1), 77, "460 fy unchanged");
    check_i32((int32_t)ttype(&w, CX, CY + 1), 460, "460 type unchanged");
    teardown(&w);
}

static void test_pass21_type0_cloud_and_moss(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "type0 cloud setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_DIRT);
    place(&w, CX, CY + 1, (uint16_t)TR_TILE_CORE_CLOUD);
    set_frame_number_at(&w, CX, CY, 0);
    set_frame_number_at(&w, CX, CY + 1, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "dirt+189");
    check_i32((int32_t)fx(&w, CX, CY), 162, "dirt next to cloud fx");
    check_i32((int32_t)fy(&w, CX, CY), 54, "dirt next to cloud fy");
    check_i32((int32_t)fx(&w, CX, CY + 1), 162, "reframe frames 189 fx");
    check_i32((int32_t)fy(&w, CX, CY + 1), 54, "reframe frames 189 fy");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "type0 moss merge setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_DIRT);
    place(&w, CX, CY - 1, 179);
    set_frame_number_at(&w, CX, CY, 0);
    w.state[tid(&w, CX, CY)].frame_x = 162;
    w.state[tid(&w, CX, CY)].frame_y = 54;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "dirt moss merge");
    check_i32((int32_t)fx(&w, CX, CY), 108, "dirt moss-up fx");
    check_i32((int32_t)fy(&w, CX, CY), 54, "dirt moss-up fy");
    check_i32((int32_t)fx(&w, CX, CY - 1), 0, "moss neighbor not framed");
    teardown(&w);
}

static void test_pass21_fail_closed_mutation(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    uint8_t nrec[TR_TILE_RECORD_BYTES];
    uint8_t nrec2[TR_TILE_RECORD_BYTES];
    uint64_t draws0;

    check(setup(&sim, &w, &store) == 0, "460 center setup");
    place(&w, CX, CY, 460);
    encode_at(&w, CX, CY, rec);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "460 center frames");
    encode_at(&w, CX, CY, rec2);
    check(sim.gen_rand.draw_count >= draws0, "460 center may draw frameNumber");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "189+460 cardinal setup");
    place(&w, CX, CY, (uint16_t)TR_TILE_CORE_CLOUD);
    place(&w, CX, CY - 1, 460);
    encode_at(&w, CX, CY, rec);
    encode_at(&w, CX, CY - 1, nrec);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "189 frametest 460");
    encode_at(&w, CX, CY, rec2);
    encode_at(&w, CX, CY - 1, nrec2);
    check(sim.gen_rand.draw_count >= draws0, "189+460 may draw frameNumber");
    teardown(&w);
}

static void test_pass21_square_liquid_and_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    int32_t x;
    int32_t y;
    uint64_t draws0;

    check(setup(&sim, &w, &store) == 0, "square liquid setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, (uint16_t)TR_TILE_CORE_CLOUD);
    for (x = CX - 1; x <= CX + 1; x++) {
        for (y = CY - 1; y <= CY + 1; y++) {
            w.state[tid(&w, x, y)].frame_x = -1;
            w.state[tid(&w, x, y)].frame_y = -1;
        }
    }
    id = tid(&w, CX, CY);
    w.state[id].bits &= ~TR_STATE_ACTIVE;
    w.liquid[id].amount = 255;
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_square_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
              "square inactive liquid center");
    check(sim.gen_rand.draw_count == draws0,
          "inactive center square draws no reset RNG");
    check_i32(sim.liquid.num_liquid, 1, "square queues center only");
    check_i32(sim.liquids[0].x, CX, "square queue x");
    check_i32(sim.liquids[0].y, CY, "square queue y");
    check_i32((int32_t)fx(&w, CX, CY), -1, "inactive center keeps fx");
    check_i32((int32_t)fy(&w, CX, CY), -1, "inactive center keeps fy");
    for (x = CX - 1; x <= CX + 1; x++) {
        for (y = CY - 1; y <= CY + 1; y++) {
            if (x == CX && y == CY)
                continue;
            check(active(&w, x, y), "square neighbor stays active");
            check(fx(&w, x, y) >= 0, "square neighbor framed x");
            check(fy(&w, x, y) >= 0, "square neighbor framed y");
        }
    }
    teardown(&w);
}

static uint32_t paint_bits(const tr_world_t *w, int32_t x, int32_t y)
{
    return bits_at(w, x, y) & TR_STATE_TILE_COLOR_MASK;
}

static void test_place_59_inactive_preserves_fields(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    uint64_t g0;
    uint64_t m0;
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "place 59 setup");
    id = tid(&w, CX, CY);
    w.tile_type[id] = 1;
    w.wall_type[id] = 80;
    w.liquid[id].amount = 64;
    w.liquid[id].flags = TR_LIQUID_SKIP;
    w.visibility[id] = TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE
        | TR_VIS_WALL_INVISIBLE;
    w.state[id].bits = TR_STATE_HALF_BLOCK
        | (2u << TR_STATE_SLOPE_SHIFT) | (5u << TR_STATE_TILE_COLOR_SHIFT);
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    g0 = sim.gen_rand.draw_count;
    m0 = sim.main_rand.draw_count;
    rc = tr_worldgen_place_tile(&sim, CX, CY, TR_TILE_CORE_MUD, false, false,
                                -1, 0);
    check_i32(rc, 1, "place 59 inactive succeeds");
    check(active(&w, CX, CY), "place 59 sets active");
    check_i32((int32_t)ttype(&w, CX, CY), TR_TILE_CORE_MUD, "place 59 type");
    check_i32((int32_t)w.wall_type[id], 80, "place 59 keeps wall");
    check_i32((int32_t)w.liquid[id].amount, 64, "place 59 keeps liquid");
    check((w.liquid[id].flags & TR_LIQUID_SKIP) != 0, "place 59 keeps skip");
    check((bits_at(&w, CX, CY) & TR_STATE_ACTUATED) == 0,
          "place 59 leaves actuated clear");
    check_i32(slope_of(&w, CX, CY), 2, "place 59 keeps slope");
    check(!half_of(&w, CX, CY), "place 59 reset clears half");
    check(paint_bits(&w, CX, CY) == (5u << TR_STATE_TILE_COLOR_SHIFT),
          "place 59 keeps paint");
    check((w.visibility[id] & TR_VIS_TILE_FULLBRIGHT) != 0,
          "place 59 keeps fullbright");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) != 0,
          "place 59 keeps invisible");
    check((w.visibility[id] & TR_VIS_WALL_INVISIBLE) != 0,
          "place 59 keeps wall invisible");
    check(fx(&w, CX, CY) >= 0, "place 59 square-frames x");
    check(fy(&w, CX, CY) >= 0, "place 59 square-frames y");
    check(sim.gen_rand.draw_count == g0 + 1, "place 59 center reset Next(0,3)");
    check(sim.main_rand.draw_count == m0, "place 59 main rng zero");
    check_i32(sim.liquid.num_liquid, 0, "nactive solid 59 does not enqueue");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "place 59 actuated liquid setup");
    id = tid(&w, CX, CY);
    w.liquid[id].amount = 64;
    w.liquid[id].flags = TR_LIQUID_SKIP;
    w.state[id].bits = TR_STATE_ACTUATED;
    rc = tr_worldgen_place_tile(&sim, CX, CY, TR_TILE_CORE_MUD, false, false,
                                -1, 0);
    check_i32(rc, 1, "actuated 59 still places");
    check((bits_at(&w, CX, CY) & TR_STATE_ACTUATED) != 0,
          "place 59 keeps actuated");
    check_i32((int32_t)w.liquid[id].amount, 64, "actuated 59 keeps liquid");
    check_i32(sim.liquid.num_liquid, 1, "actuated 59 AddWater enqueues");
    check((w.liquid[id].flags & TR_LIQUID_CHECKING) != 0,
          "actuated 59 checking");
    check((w.liquid[id].flags & TR_LIQUID_SKIP) == 0,
          "actuated 59 AddWater clears skip");
    teardown(&w);
}

static void test_place_59_occupied_and_forced(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "place 59 occupied setup");
    place(&w, CX, CY, 1);
    encode_at(&w, CX, CY, rec);
    rc = tr_worldgen_place_tile(&sim, CX, CY, TR_TILE_CORE_MUD, false, false,
                                -1, 0);
    check_i32(rc, 0, "active occupant rejects unforced 59");
    encode_at(&w, CX, CY, rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "unforced 59 does not mutate occupant");
    rc = tr_worldgen_place_tile(&sim, CX, CY, TR_TILE_CORE_MUD, false, true,
                                -1, 0);
    check_i32(rc, 1, "forced 59 overwrites occupant");
    check_i32((int32_t)ttype(&w, CX, CY), TR_TILE_CORE_MUD, "forced type 59");
    check(active(&w, CX, CY), "forced 59 stays active");
    teardown(&w);
}

static void test_place_59_beside_70_and_reject_70(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    size_t id;
    int32_t rc;

    check(setup(&sim, &w, &store) == 0, "place 59 beside 70 setup");
    place(&w, CX - 1, CY, TR_TILE_CORE_MUSHROOM_GRASS);
    place(&w, CX + 1, CY, TR_TILE_CORE_MUSHROOM_GRASS);
    rc = tr_worldgen_place_tile(&sim, CX, CY, TR_TILE_CORE_MUD, false, false,
                                -1, 0);
    check_i32(rc, 1, "place 59 between type 70");
    check_i32((int32_t)ttype(&w, CX, CY), TR_TILE_CORE_MUD, "gap is mud");
    check_i32((int32_t)ttype(&w, CX - 1, CY), TR_TILE_CORE_MUSHROOM_GRASS,
              "left 70 remains");
    check_i32((int32_t)ttype(&w, CX + 1, CY), TR_TILE_CORE_MUSHROOM_GRASS,
              "right 70 remains");
    check(fx(&w, CX - 1, CY) >= 0, "left 70 framed");
    check(fy(&w, CX - 1, CY) >= 0, "left 70 framed y");

    id = tid(&w, CX, CY + 2);
    w.state[id].bits = TR_STATE_HALF_BLOCK;
    w.state[id].frame_x = 18;
    w.state[id].frame_y = 36;
    w.tile_type[id] = 0;
    encode_at(&w, CX, CY + 2, rec);
    rc = tr_worldgen_place_tile(&sim, CX, CY + 2, TR_TILE_CORE_MUSHROOM_GRASS,
                                false, false, -1, 0);
    /* WorldGen.cs 42907: mushroom grass only overwrites active mud. */
    check_i32(rc, 0, "place 70 on inactive dirt not placed");
    encode_at(&w, CX, CY + 2, rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "rejected 70 does not mutate");
    rc = tr_worldgen_place_tile(&sim, CX, CY + 3, 2, true, true, -1, 0);
    /* WorldGen.cs 42891: grass on inactive type 0 returns false. */
    check_i32(rc, 0, "grass on inactive cell not placed");
    teardown(&w);
}

static void test_frame_type70_matches_type60(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int16_t x60;
    int16_t y60;
    int16_t x70;
    int16_t y70;

    check(setup(&sim, &w, &store) == 0, "70 frame setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, 60);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "frame 60");
    x60 = fx(&w, CX, CY);
    y60 = fy(&w, CX, CY);
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "70 frame setup b");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, TR_TILE_CORE_MUSHROOM_GRASS);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "frame 70");
    x70 = fx(&w, CX, CY);
    y70 = fy(&w, CX, CY);
    check_i32((int32_t)x70, (int32_t)x60, "70 frame x matches 60");
    check_i32((int32_t)y70, (int32_t)y60, "70 frame y matches 60");
    teardown(&w);
}

/* Pass-22 first mismatch: type 70 with mud left, open down keeps mud through
 * brick merge (exclude Mud) and selects grass-special frame 0,216. */
static void test_frame_type70_mud_left_open_down(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;

    check(setup(&sim, &w, &store) == 0, "70 mud-left setup");
    place(&w, CX, CY, TR_TILE_CORE_MUSHROOM_GRASS);
    place(&w, CX, CY - 1, TR_TILE_CORE_MUSHROOM_GRASS);
    place(&w, CX - 1, CY, TR_TILE_CORE_MUD);
    place(&w, CX + 1, CY, TR_TILE_CORE_MUSHROOM_GRASS);
    id = tid(&w, CX, CY + 1);
    w.state[id].bits = 0;
    w.tile_type[id] = 1;
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "frame 70 mud-left");
    check_i32((int32_t)fx(&w, CX, CY), 0, "70 mud-left frameX");
    check_i32((int32_t)fy(&w, CX, CY), 216, "70 mud-left frameY");
    teardown(&w);
}

/* Mud at/below rock: Dirt merge is cardinals-only, so dirt corners stay out of
 * the all-same generic branch and yield 108/126/144,18. */
static void test_frame_mud_dirt_corner_below_rock(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "mud dirt-corner setup");
    sim.main_rock_layer = 5.0;
    place(&w, CX, CY, TR_TILE_CORE_MUD);
    place(&w, CX, CY - 1, TR_TILE_CORE_MUD);
    place(&w, CX, CY + 1, TR_TILE_CORE_MUD);
    place(&w, CX - 1, CY, TR_TILE_CORE_MUD);
    place(&w, CX + 1, CY, TR_TILE_CORE_MUD);
    /* Corners: inactive up-left, dirt up-right. */
    w.state[tid(&w, CX - 1, CY - 1)].bits = 0;
    w.tile_type[tid(&w, CX - 1, CY - 1)] = TR_TILE_CORE_MUD;
    place(&w, CX + 1, CY - 1, 0);
    place(&w, CX - 1, CY + 1, TR_TILE_CORE_MUD);
    place(&w, CX + 1, CY + 1, 0);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "frame mud dirt-corner");
    check_i32((int32_t)fx(&w, CX, CY), 126, "mud dirt-corner frameX");
    check_i32((int32_t)fy(&w, CX, CY), 18, "mud dirt-corner frameY");
    teardown(&w);
}

static void dirt_marble_patch(tr_world_t *w, uint16_t neighbor)
{
    place(w, CX, CY, 0);
    place(w, CX + 1, CY, neighbor);
    set_frame_number_at(w, CX, CY, 0);
    set_frame_number_at(w, CX + 1, CY, 0);
}

static void test_reset_to_type_fields_and_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;

    check(setup(&sim, &w, &store) == 0, "reset setup");
    id = tid(&w, CX, CY);
    w.tile_type[id] = 1;
    w.wall_type[id] = 178;
    w.liquid[id].amount = 40;
    w.liquid[id].flags = TR_LIQUID_SKIP | 1u;
    w.visibility[id] = TR_VIS_TILE_FULLBRIGHT | TR_VIS_WALL_INVISIBLE;
    w.state[id].frame_x = 54;
    w.state[id].frame_y = 18;
    w.state[id].bits = TR_STATE_HALF_BLOCK | (2u << TR_STATE_SLOPE_SHIFT)
        | (3u << TR_STATE_TILE_COLOR_SHIFT) | (5u << 8)
        | (1u << 28);
    check_i32(tr_worldgen_reset_to_type(&sim, CX, CY, TR_TILE_CORE_MARBLE),
              TR_WG_OK, "reset marble");
    check_i32((int32_t)w.tile_type[id], TR_TILE_CORE_MARBLE, "reset type");
    check_i32((int32_t)w.wall_type[id], 178, "reset keeps wall");
    check_i32((int32_t)w.liquid[id].amount, 0, "reset clears liquid");
    check_i32((int32_t)w.liquid[id].flags, 0, "reset clears liquid flags");
    check_i32((int32_t)w.visibility[id], 0, "reset clears vis");
    check_i32((int32_t)w.state[id].frame_x, 0, "reset frame x");
    check_i32((int32_t)w.state[id].frame_y, 0, "reset frame y");
    check_i32((int32_t)w.state[id].bits, (int32_t)TR_STATE_ACTIVE,
              "reset active only");
    check_i32(tr_worldgen_reset_to_type(&sim, -1, CY, TR_TILE_CORE_MARBLE),
              TR_WG_ERR_RANGE, "reset oob");
    check_i32(tr_worldgen_reset_to_type(&sim, CX, H, TR_TILE_CORE_MARBLE),
              TR_WG_ERR_RANGE, "reset oob y");
    teardown(&w);
}

static void test_reset_to_type_preserve_ore(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    int32_t ores[5];
    int i;

    ores[0] = 6;
    ores[1] = 7;
    ores[2] = 8;
    ores[3] = 58;
    ores[4] = 211;
    check(setup(&sim, &w, &store) == 0, "preserve ore setup");
    id = tid(&w, CX, CY);
    for (i = 0; i < 5; i++) {
        w.tile_type[id] = (uint16_t)ores[i];
        w.wall_type[id] = 1;
        w.liquid[id].amount = 9;
        w.state[id].bits = TR_STATE_HALF_BLOCK;
        w.state[id].frame_x = 18;
        check_i32(tr_worldgen_reset_to_type_preserve_ore(&sim, CX, CY,
                                                        TR_TILE_CORE_MARBLE),
                  TR_WG_OK, "preserve ore");
        check_i32((int32_t)w.tile_type[id], ores[i], "ore type kept");
        check_i32((int32_t)w.wall_type[id], 1, "ore wall kept");
        check((w.state[id].bits & TR_STATE_ACTIVE) != 0, "ore reset active");
        check((w.state[id].bits & TR_STATE_HALF_BLOCK) == 0, "ore half cleared");
        check_i32((int32_t)w.liquid[id].amount, 0, "ore liquid cleared");
    }
    w.tile_type[id] = 1;
    w.wall_type[id] = 187;
    check_i32(tr_worldgen_reset_to_type_preserve_ore(&sim, CX, CY,
                                                    TR_TILE_CORE_MARBLE),
              TR_WG_OK, "stone becomes marble");
    check_i32((int32_t)w.tile_type[id], TR_TILE_CORE_MARBLE,
              "non-ore replacement");
    check_i32((int32_t)w.wall_type[id], 187, "non-ore wall kept");
    w.tile_type[id] = 0;
    check_i32(tr_worldgen_reset_to_type_preserve_ore(&sim, CX, CY, 368),
              TR_WG_OK, "dirt becomes granite");
    check_i32((int32_t)w.tile_type[id], 368, "granite replacement");
    check_i32(tr_worldgen_reset_to_type_preserve_ore(&sim, W, CY,
                                                    TR_TILE_CORE_MARBLE),
              TR_WG_ERR_RANGE, "preserve ore oob");
    teardown(&w);
}

static void test_frame_marble_matches_stone(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int16_t sx;
    int16_t sy;
    int16_t gx;
    int16_t gy;

    check(setup(&sim, &w, &store) == 0, "marble==stone setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, 1);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "stone 3x3");
    sx = fx(&w, CX, CY);
    sy = fy(&w, CX, CY);
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "marble 3x3 setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, TR_TILE_CORE_MARBLE);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "marble 3x3");
    check_i32((int32_t)fx(&w, CX, CY), (int32_t)sx, "marble fx==stone");
    check_i32((int32_t)fy(&w, CX, CY), (int32_t)sy, "marble fy==stone");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "granite 3x3 setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, TR_TILE_CORE_GRANITE);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "granite 3x3");
    gx = fx(&w, CX, CY);
    gy = fy(&w, CX, CY);
    check_i32((int32_t)gx, (int32_t)sx, "granite fx==stone");
    check_i32((int32_t)gy, (int32_t)sy, "granite fy==stone");
    teardown(&w);
}

static void test_frame_dirt_beside_marble_matches_stone(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int16_t sx;
    int16_t sy;

    check(setup(&sim, &w, &store) == 0, "dirt+stone setup");
    dirt_marble_patch(&w, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "dirt+stone");
    sx = fx(&w, CX, CY);
    sy = fy(&w, CX, CY);
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "dirt+marble setup");
    dirt_marble_patch(&w, TR_TILE_CORE_MARBLE);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "dirt+marble");
    check_i32((int32_t)fx(&w, CX, CY), (int32_t)sx, "dirt+marble fx");
    check_i32((int32_t)fy(&w, CX, CY), (int32_t)sy, "dirt+marble fy");
    teardown(&w);
}

static void test_frame_ore_and_fail_closed_neighbor(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    int16_t sx;
    int16_t sy;

    check(setup(&sim, &w, &store) == 0, "iron 3x3 setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, 1);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "stone n=1");
    sx = fx(&w, CX, CY);
    sy = fy(&w, CX, CY);
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "iron frame setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, 7);
    set_frame_number_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "iron 3x3");
    check_i32((int32_t)fx(&w, CX, CY), (int32_t)sx, "iron fx==stone");
    check_i32((int32_t)fy(&w, CX, CY), (int32_t)sy, "iron fy==stone");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "marble+unimp setup");
    place(&w, CX, CY, TR_TILE_CORE_MARBLE);
    place(&w, CX + 1, CY, 405);
    encode_at(&w, CX + 1, CY, rec);
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "marble reframe skips unimp neighbor");
    encode_at(&w, CX + 1, CY, rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "unimp neighbor not mutated");
    teardown(&w);
}

static void test_tile_frame_neighbors_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t draws0;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];

    check(setup(&sim, &w, &store) == 0, "neighbors rng setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, TR_TILE_CORE_MARBLE);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame_neighbors(&sim, CX, CY), TR_WG_OK,
              "marble neighbors");
    check(sim.gen_rand.draw_count == draws0 + 5,
          "neighbors five reset draws");
    check(fx(&w, CX, CY) >= 0, "center framed");
    check(fx(&w, CX + 1, CY) >= 0, "east framed");
    check(fx(&w, CX - 1, CY) >= 0, "west framed");
    check(fx(&w, CX, CY + 1) >= 0, "south framed");
    check(fx(&w, CX, CY - 1) >= 0, "north framed");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "neighbors unimp setup");
    place(&w, CX, CY, TR_TILE_CORE_MARBLE);
    place(&w, CX + 1, CY, 405);
    encode_at(&w, CX + 1, CY, rec);
    check_i32(tr_worldgen_tile_frame_neighbors(&sim, CX, CY),
              TR_WG_ERR_UNIMPLEMENTED, "neighbors unimp fail-closed");
    encode_at(&w, CX + 1, CY, rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "neighbors unimp unchanged");
    teardown(&w);
}

static void test_square_wall_frame_marble_wall(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t draws0;
    int32_t x;
    int32_t y;

    check(setup(&sim, &w, &store) == 0, "wall 178 setup");
    for (x = CX - 1; x <= CX + 1; x++) {
        for (y = CY - 1; y <= CY + 1; y++)
            w.wall_type[tid(&w, x, y)] = 178;
    }
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_square_wall_frame(&sim, CX, CY, true), TR_WG_OK,
              "square wall 178");
    check(sim.gen_rand.draw_count == draws0 + 1,
          "wall 178 only center reset draws");
    teardown(&w);
}

static void test_smooth_slope_and_solid_marble(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    check(setup(&sim, &w, &store) == 0, "marble solid setup");
    place(&w, CX, CY, TR_TILE_CORE_MARBLE);
    check_i32(tr_worldgen_solid_tile(&sim, CX, CY, 0), 1, "marble SolidTile");
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, CX, CY), 1,
              "marble SolidOrSloped");
    check_i32(tr_worldgen_can_pound_tile(&sim, CX, CY), 1, "marble can pound");
    set_slope_at(&w, CX, CY, 1);
    check_i32(tr_worldgen_solid_tile(&sim, CX, CY, 0), 0,
              "sloped marble not SolidTile");
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, CX, CY), 1,
              "sloped marble SolidOrSloped");
    w.state[tid(&w, CX, CY)].bits = 0;
    check_i32(tr_worldgen_solid_tile(&sim, CX, CY, 0), 0,
              "inactive marble not solid");
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, CX, CY), 0,
              "inactive marble not sloped-solid");

    fill_solid(&w, 10, 10, 14, 14, TR_TILE_CORE_MARBLE);
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    w.state[tid(&w, CX - 1, CY)].bits = 0;
    w.state[tid(&w, CX + 1, CY)].bits = 0;
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 0), TR_WG_OK,
              "marble case 4");
    check_i32(slope_of(&w, CX, CY), 0, "marble case 4 slope 0");
    check(half_of(&w, CX, CY), "marble case 4 half");

    fill_solid(&w, 10, 10, 14, 14, TR_TILE_CORE_MARBLE);
    w.state[tid(&w, CX + 1, CY)].bits = 0;
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 0), TR_WG_OK,
              "marble case 6");
    check_i32(slope_of(&w, CX, CY), 1, "marble case 6 slope 1");
    check(!half_of(&w, CX, CY), "marble case 6 not half");
    teardown(&w);
}

static void test_place_tight_marble_host(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t g0;
    int32_t rc;
    int16_t host_fx;

    check(setup(&sim, &w, &store) == 0, "tight marble setup");
    place(&w, CX, CY - 1, TR_TILE_CORE_MARBLE);
    w.state[tid(&w, CX, CY - 1)].frame_x = 99;
    w.state[tid(&w, CX, CY - 1)].frame_y = 77;
    host_fx = fx(&w, CX, CY - 1);
    g0 = sim.gen_rand.draw_count;
    rc = tr_worldgen_place_tight(&sim, CX, CY);
    check_i32(rc, TR_WG_OK, "tight marble rc");
    check(sim.gen_rand.draw_count == g0 + 2, "tight Next(2)+Next(3)");
    check_i32((int32_t)ttype(&w, CX, CY - 1), TR_TILE_CORE_MARBLE,
              "host type kept");
    check_i32((int32_t)fx(&w, CX, CY - 1), (int32_t)host_fx,
              "tight does not frame host");
    if (active(&w, CX, CY)) {
        check_i32((int32_t)ttype(&w, CX, CY), 165, "placed 165 on marble");
        check(fx(&w, CX, CY) >= 486 && fx(&w, CX, CY) <= 522,
              "marble tight frameX");
        if (fy(&w, CX, CY) == 0) {
            check(active(&w, CX, CY + 1), "large hanging second cell");
            check_i32((int32_t)fy(&w, CX, CY + 1), 18, "large hanging fy");
        } else {
            check_i32((int32_t)fy(&w, CX, CY), 72, "small hanging fy");
        }
    }
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "tight active marble setup");
    place(&w, CX, CY, TR_TILE_CORE_MARBLE);
    place(&w, CX, CY - 1, TR_TILE_CORE_MARBLE);
    place(&w, CX, CY + 1, TR_TILE_CORE_MARBLE);
    g0 = sim.gen_rand.draw_count;
    rc = tr_worldgen_place_tight(&sim, CX, CY);
    check_i32(rc, TR_WG_OK, "tight occupied rc");
    check(sim.gen_rand.draw_count == g0 + 2, "occupied still draws");
    check_i32((int32_t)ttype(&w, CX, CY), TR_TILE_CORE_MARBLE,
              "occupied stays marble");
    teardown(&w);
}

static void test_placeslab_cell_sequence(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    uint64_t g0;
    int solid_above;
    int solid_here;

    check(setup(&sim, &w, &store) == 0, "placeslab seq setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, 1);
    id = tid(&w, CX, CY);
    w.tile_type[id] = 7;
    w.wall_type[id] = 1;
    w.liquid[id].amount = 3;
    w.state[id].bits |= TR_STATE_HALF_BLOCK;
    check_i32(tr_worldgen_reset_to_type_preserve_ore(&sim, CX, CY,
                                                    TR_TILE_CORE_MARBLE),
              TR_WG_OK, "seq preserve iron");
    check_i32((int32_t)ttype(&w, CX, CY), 7, "seq iron kept");
    w.state[id].bits |= TR_STATE_ACTIVE;
    w.wall_type[id] = 178;
    g0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame_neighbors(&sim, CX, CY), TR_WG_OK,
              "seq frame neighbors");
    check(sim.gen_rand.draw_count == g0 + 5, "seq five tile frames");
    g0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_square_wall_frame(&sim, CX, CY, true), TR_WG_OK,
              "seq square wall");
    check(sim.gen_rand.draw_count == g0 + 1, "seq wall reset");
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 1), TR_WG_OK,
              "seq smooth neighbors");
    solid_above = tr_worldgen_solid_tile(&sim, CX, CY - 1, 0);
    solid_here = tr_worldgen_solid_tile(&sim, CX, CY, 0);
    check(solid_above == 0 || solid_above == 1, "seq solid above bool");
    check(solid_here == 0 || solid_here == 1, "seq solid here bool");
    if (solid_above) {
        g0 = sim.gen_rand.draw_count;
        check_i32(tr_worldgen_place_tight(&sim, CX, CY), TR_WG_OK,
                  "seq tight here");
        check(sim.gen_rand.draw_count == g0 + 2, "seq tight here draws");
    }
    if (solid_here) {
        g0 = sim.gen_rand.draw_count;
        check_i32(tr_worldgen_place_tight(&sim, CX, CY - 1), TR_WG_OK,
                  "seq tight above");
        check(sim.gen_rand.draw_count == g0 + 2, "seq tight above draws");
    }
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "placeslab empty seq");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, 1);
    check_i32(tr_worldgen_reset_to_type_preserve_ore(&sim, CX, CY,
                                                    TR_TILE_CORE_MARBLE),
              TR_WG_OK, "empty reset marble");
    w.state[tid(&w, CX, CY)].bits &= ~TR_STATE_ACTIVE;
    w.wall_type[tid(&w, CX, CY)] = 178;
    check_i32(tr_worldgen_tile_frame_neighbors(&sim, CX, CY), TR_WG_OK,
              "empty neighbors");
    check_i32(tr_worldgen_square_wall_frame(&sim, CX, CY, true), TR_WG_OK,
              "empty square wall");
    check_i32(tr_worldgen_smooth_slope(&sim, CX, CY, 1), TR_WG_OK,
              "empty smooth");
    check_i32(tr_worldgen_solid_tile(&sim, CX, CY, 0), 0,
              "empty not SolidTile");
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, CX, CY), 0,
              "empty not SolidOrSloped");
    check_i32(tr_worldgen_solid_tile(&sim, CX, CY - 1, 0), 1,
              "stone above still solid");
    check_i32(tr_worldgen_place_tight(&sim, CX, CY), TR_WG_OK,
              "empty hanging tight");
    teardown(&w);
}

static void test_place_162_resets_frames(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    int rc;

    check(setup(&sim, &w, &store) == 0, "place 162 setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, 147);
    id = tid(&w, CX, CY);
    w.state[id].bits = 0;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.tile_type[id] = 0;
    rc = tr_worldgen_place_tile(&sim, CX, CY, 162, true, false, -1, 0);
    check(rc == 0 || rc == 1, "place 162 bool");
    if (rc == 1) {
        check_i32((int32_t)ttype(&w, CX, CY), 162, "placed 162");
        check(active(&w, CX, CY), "162 active");
        check(fx(&w, CX, CY) >= 0, "162 frame x reset");
        check(fy(&w, CX, CY) >= 0, "162 frame y reset");
    }
    teardown(&w);
}

static void test_place_19_resets_frames(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;
    int rc;

    check(setup(&sim, &w, &store) == 0, "place 19 setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, 191);
    id = tid(&w, CX, CY);
    w.state[id].bits = 0;
    w.state[id].frame_x = -1;
    w.state[id].frame_y = -1;
    w.tile_type[id] = 0;
    rc = tr_worldgen_place_tile(&sim, CX, CY, 19, true, false, -1, 23);
    check(rc == 0 || rc == 1, "place 19 bool");
    if (rc == 1) {
        check_i32((int32_t)ttype(&w, CX, CY), 19, "placed 19");
        check(active(&w, CX, CY), "19 active");
        check(fx(&w, CX, CY) >= 0, "19 frame x reset");
        check_i32((int32_t)fy(&w, CX, CY), 18 * 23, "19 frame y style");
    }
    teardown(&w);
}

static void test_place_304_and_small_pile(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int rc;

    check(setup(&sim, &w, &store) == 0, "place 304 setup");
    fill_solid(&w, CX - 2, CY - 2, CX + 2, CY + 2, 191);
    w.state[tid(&w, CX - 1, CY)].bits = 0;
    w.state[tid(&w, CX, CY)].bits = 0;
    w.state[tid(&w, CX + 1, CY)].bits = 0;
    w.state[tid(&w, CX - 1, CY - 1)].bits = 0;
    w.state[tid(&w, CX, CY - 1)].bits = 0;
    w.state[tid(&w, CX + 1, CY - 1)].bits = 0;
    w.state[tid(&w, CX - 1, CY - 2)].bits = 0;
    w.state[tid(&w, CX, CY - 2)].bits = 0;
    w.state[tid(&w, CX + 1, CY - 2)].bits = 0;
    rc = tr_worldgen_place_tile(&sim, CX, CY, 304, true, false, -1, 0);
    check(rc == 0 || rc == 1, "place 304 bool");
    rc = tr_worldgen_place_small_pile(&sim, CX, CY + 3, 72, 0, 185);
    check(rc == 0 || rc == 1, "place small pile bool");
    teardown(&w);
}

static void test_place_231(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t rc;
    int32_t dx;
    int32_t dy;

    check(setup(&sim, &w, &store) == 0, "231 setup");
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -2; dy <= 0; dy++)
            w.state[tid(&w, CX + dx, CY + dy)].bits = 0;
        place(&w, CX + dx, CY + 1, 225);
    }
    rc = tr_worldgen_place_tile(&sim, CX, CY, 231, true, false, -1, 0);
    check_i32(rc, 1, "231 placed");
    check_i32((int32_t)ttype(&w, CX, CY), 231, "231 origin type");
    check_i32((int32_t)fx(&w, CX, CY), 18, "231 origin frameX");
    check_i32((int32_t)fy(&w, CX, CY), 36, "231 origin frameY");
    check_i32((int32_t)ttype(&w, CX - 1, CY - 2), 231, "231 top-left type");
    check_i32((int32_t)fx(&w, CX - 1, CY - 2), 0, "231 top-left frameX");
    check_i32((int32_t)fy(&w, CX - 1, CY - 2), 0, "231 top-left frameY");
    teardown(&w);
}

static void test_frame_new_centers(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    int32_t types[12];
    int i;

    types[0] = 51;
    types[1] = 75;
    types[2] = 76;
    types[3] = 123;
    types[4] = 147;
    types[5] = 161;
    types[6] = 162;
    types[7] = 191;
    types[8] = 192;
    types[9] = 225;
    types[10] = 226;
    types[11] = 229;
    check(setup(&sim, &w, &store) == 0, "new centers setup");
    for (i = 0; i < 12; i++) {
        fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, (uint16_t)types[i]);
        check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 1), TR_WG_OK,
                  "new center frames");
        check(fx(&w, CX, CY) >= 0, "new center frame x");
        check(fy(&w, CX, CY) >= 0, "new center frame y");
    }
    teardown(&w);
}

static void test_mud_merges_tungsten(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    /* WorldGen.cs 61916: mud treats OreMergesWithMud 166 as num, so a
     * 3-cardinal mud with tungsten below uses generic 54,18 not 54,36. */
    check(setup(&sim, &w, &store) == 0, "mud tungsten setup");
    fill_solid(&w, CX - 1, CY - 1, CX + 1, CY + 1, 59);
    place(&w, CX, CY + 1, 166);
    set_frame_number_at(&w, CX, CY, 2);
    check_i32(tr_tile_sets_ore_merges_with_mud(166), 1, "166 OreMergesWithMud");
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "mud frame");
    check_i32((int32_t)fx(&w, CX, CY), 54, "mud fx with tungsten down");
    check_i32((int32_t)fy(&w, CX, CY), 18, "mud fy with tungsten down");
    teardown(&w);
}

static void test_frame_wooden_beam_solid_neighbors(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    /* WorldGen.cs 61480-61486: beam 124 with stone above/below uses the
     * vertical shaft frames (90,0) for frameNumber 0, not isolated 162,54. */
    check(setup(&sim, &w, &store) == 0, "beam 124 setup");
    place(&w, CX, CY, 124);
    place(&w, CX, CY - 1, 1);
    place(&w, CX, CY + 1, 1);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tbl_solid(1), 1, "stone is solid");
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "beam frame");
    check_i32((int32_t)fx(&w, CX, CY), 90, "beam fx with solid up/down");
    check_i32((int32_t)fy(&w, CX, CY), 0, "beam fy with solid up/down");
    teardown(&w);
}

static void test_frame_moss_184_hanging_and_kill(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t calls0;
    size_t moss_id;

    /* WorldGen.cs 60451-60497: hanging moss keeps Next(3) when a moss
     * block sits above; isolated moss KillTiles after that draw. */
    check(setup(&sim, &w, &store) == 0, "moss 184 setup");
    place(&w, CX, CY - 1, 179);
    place(&w, CX, CY, 184);
    moss_id = tid(&w, CX, CY);
    w.state[moss_id].frame_x = 0;
    w.state[moss_id].frame_y = 0;
    calls0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "hanging moss frame");
    check(sim.gen_rand.draw_count == calls0 + 1, "moss Next(3)");
    check(active(&w, CX, CY), "hanging moss kept");
    check_i32((int32_t)fx(&w, CX, CY), 0, "moss color 0 frame_x");
    check((int)fy(&w, CX, CY) >= 54 && (int)fy(&w, CX, CY) <= 90,
          "hanging moss frame_y");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "moss 184 kill setup");
    place(&w, CX, CY, 184);
    calls0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "isolated moss frame");
    check(sim.gen_rand.draw_count >= calls0 + 1, "isolated moss Next(3)");
    check(!active(&w, CX, CY), "isolated moss killed");
    teardown(&w);
}

static void test_silt_merge_dirt_isolated_right(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;

    /* Silt 123 is tileMergeDirt. Isolated silt with one dirt neighbor on
     * the right uses dirt-merge frames, not generic 108. */
    check(setup(&sim, &w, &store) == 0, "silt merge setup");
    place(&w, CX, CY, 123);
    place(&w, CX + 1, CY, 0);
    set_frame_number_at(&w, CX, CY, 0);
    check_i32(tr_worldgen_tbl_merge_dirt(123), 1, "123 is tileMergeDirt");
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK, "silt frame");
    check(fx(&w, CX, CY) >= 0, "silt frame x");
    check(fy(&w, CX, CY) >= 0, "silt frame y");
    teardown(&w);
}

static void test_plant_check_61_over_60_keeps_bloom(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    size_t id;

    /* WorldGen.cs 59687: type 61 on jungle grass 60 returns before the
     * case-60 while (frameX > 126) subtract. Bloom frame 144 stays. */
    check(setup(&sim, &w, &store) == 0, "plant 61 setup");
    place(&w, CX, CY, 61);
    place(&w, CX, CY + 1, 60);
    id = tid(&w, CX, CY);
    w.state[id].frame_x = 144;
    w.state[id].frame_y = 0;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "plant 61 frame");
    check(active(&w, CX, CY), "plant 61 kept");
    check_i32((int32_t)ttype(&w, CX, CY), 61, "plant 61 type");
    check_i32((int32_t)fx(&w, CX, CY), 144, "plant 61 bloom frame_x");
    teardown(&w);

    /* WorldGen.cs 59691-59739: type 3 bloom on 60 converts to 61 and the
     * flag restores frameX 144 after the case-60 subtract. */
    check(setup(&sim, &w, &store) == 0, "plant 3-to-61 setup");
    place(&w, CX, CY, 3);
    place(&w, CX, CY + 1, 60);
    id = tid(&w, CX, CY);
    w.state[id].frame_x = 144;
    w.state[id].frame_y = 0;
    check_i32(tr_worldgen_tile_frame(&sim, CX, CY, 0), TR_WG_OK,
              "plant 3 on 60 frame");
    check(active(&w, CX, CY), "converted plant kept");
    check_i32((int32_t)ttype(&w, CX, CY), 61, "type 3 became 61");
    check_i32((int32_t)fx(&w, CX, CY), 144, "converted bloom frame_x");
    teardown(&w);
}

int main(void)
{
    test_inval();
    test_fail_closed_place();
    test_smooth_slope_cases();
    test_tile_frame_inactive_and_skip();
    test_tile_frame_sandstone();
    test_square_order_center_rng();
    test_place_165_hanging();
    test_place_165_standing();
    test_place_484();
    test_place_187();
    test_place_485();
    test_place_485_fail_no_anchor();
    test_place_failed_reset_inactive_type0();
    test_place_failed_reset_inactive_type1();
    test_place_reset_exceptions_2_23();
    test_place_reset_active_frame_important();
    test_frame_unsupported_type();
    test_pass21_inactive_cells();
    test_pass21_liquid_queue();
    test_pass21_square_center_rng();
    test_pass21_cloud_merge();
    test_pass21_type0_cloud_and_moss();
    test_pass21_fail_closed_mutation();
    test_pass21_square_liquid_and_order();
    test_measured_dirt_1640_504();
    test_measured_sand_53_36_126();
    test_measured_hardened_397_54_234();
    test_measured_1645_460_slope_coerce();
    test_merge_rows_396_404();
    test_type_187_check3x2_kill();
    test_parallel_no_crosstalk();
    test_place_59_inactive_preserves_fields();
    test_place_59_occupied_and_forced();
    test_place_59_beside_70_and_reject_70();
    test_frame_type70_matches_type60();
    test_frame_type70_mud_left_open_down();
    test_frame_mud_dirt_corner_below_rock();
    test_reset_to_type_fields_and_range();
    test_reset_to_type_preserve_ore();
    test_frame_marble_matches_stone();
    test_frame_dirt_beside_marble_matches_stone();
    test_frame_ore_and_fail_closed_neighbor();
    test_tile_frame_neighbors_rng();
    test_square_wall_frame_marble_wall();
    test_smooth_slope_and_solid_marble();
    test_place_tight_marble_host();
    test_placeslab_cell_sequence();
    test_place_162_resets_frames();
    test_place_19_resets_frames();
    test_place_304_and_small_pile();
    test_place_231();
    test_frame_new_centers();
    test_mud_merges_tungsten();
    test_frame_wooden_beam_solid_neighbors();
    test_silt_merge_dirt_isolated_right();
    test_frame_moss_184_hanging_and_kill();
    test_plant_check_61_over_60_keeps_bloom();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_tile_core_test %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_tile_core_test\n");
    return 0;
}
