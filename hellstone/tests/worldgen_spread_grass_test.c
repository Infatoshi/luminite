#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/world.h"
#include "terraria/worldgen_spread_grass.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    W = 32,
    H = 32,
    CX = 15,
    CY = 15,
    SOLID_LEN = 699
};

static uint8_t g_solid[SOLID_LEN];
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

static void check_u16(uint16_t got, uint16_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%u want=%u\n", name, (unsigned)got,
                (unsigned)want);
        g_fails++;
    }
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type, int active)
{
    size_t id;

    id = tid(w, x, y);
    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static int active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    memset(sim, 0, sizeof(*sim));
    if (tr_world_alloc(w, W, H) != 0)
        return -1;
    sim->world = w;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    sim->gen = 1;
    sim->main_world_surface = 100.0;
    memset(g_solid, 0, sizeof(g_solid));
    g_solid[0] = 1;
    g_solid[1] = 1;
    g_solid[2] = 1;
    g_solid[23] = 1;
    g_solid[59] = 1;
    g_solid[60] = 1;
    g_solid[199] = 1;
    g_solid[396] = 1;
    sim->tile_solid = g_solid;
    sim->tile_solid_len = SOLID_LEN;
    return 0;
}

static int spread59(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int repeat,
                    tr_tile_color_cache_t color, int32_t *gs)
{
    return tr_worldgen_spread_grass(sim, x, y, TR_TILE_MUD, TR_TILE_JUNGLE_GRASS,
                                    repeat, color, gs);
}

static void test_native_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    gs = 0;
    check_i32(tr_worldgen_spread_grass(NULL, CX, CY, 59, 60, 1, c, &gs),
              TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 60, 1, c, &gs),
              TR_WG_ERR_INVAL, "null world");
    check(setup(&sim, &w) == 0, "inval setup");
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 60, 1, c, NULL),
              TR_WG_ERR_INVAL, "null grassSpread");
    sim.tile_solid = NULL;
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 60, 1, c, &gs),
              TR_WG_ERR_INVAL, "null tileSolid");
    check_u16(type_at(&w, CX, CY), TR_TILE_MUD, "inval no mutation");
    sim.identity.max_tiles_x = 0;
    sim.tile_solid = g_solid;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 60, 1, c, &gs),
              TR_WG_ERR_INVAL, "zero identity");
    tr_world_free(&w);
}

static void test_inworld_fluff(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "fluff setup");
    set_tile(&w, 5, CY, TR_TILE_MUD, 1);
    set_tile(&w, 9, CY, TR_TILE_MUD, 1);
    set_tile(&w, 10, CY, TR_TILE_MUD, 1);
    set_tile(&w, 21, CY, TR_TILE_MUD, 1);
    set_tile(&w, 22, CY, TR_TILE_MUD, 1);
    gs = 0;
    check_i32(spread59(&sim, 5, CY, 1, c, &gs), TR_WG_OK, "x5 ok");
    check_u16(type_at(&w, 5, CY), TR_TILE_MUD, "x5 not converted");
    gs = 0;
    check_i32(spread59(&sim, 9, CY, 1, c, &gs), TR_WG_OK, "x9 ok");
    check_u16(type_at(&w, 9, CY), TR_TILE_MUD, "x9 not converted");
    gs = 0;
    check_i32(spread59(&sim, 10, CY, 1, c, &gs), TR_WG_OK, "x10 ok");
    check_u16(type_at(&w, 10, CY), TR_TILE_JUNGLE_GRASS, "x10 converted");
    gs = 0;
    check_i32(spread59(&sim, 21, CY, 1, c, &gs), TR_WG_OK, "x21 ok");
    check_u16(type_at(&w, 21, CY), TR_TILE_JUNGLE_GRASS, "x21 converted");
    gs = 0;
    check_i32(spread59(&sim, 22, CY, 1, c, &gs), TR_WG_OK, "x22 ok");
    check_u16(type_at(&w, 22, CY), TR_TILE_MUD, "x22 not converted");
    tr_world_free(&w);
}

static void test_active_and_type(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "active setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 0);
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "inactive ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_MUD, "inactive kept");
    check(!active_at(&w, CX, CY), "stays inactive");
    set_tile(&w, CX, CY, 1, 1);
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "stone ok");
    check_u16(type_at(&w, CX, CY), 1, "stone not mud");
    tr_world_free(&w);
}

static void test_enclosed_no_spread(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    int32_t x;
    int32_t y;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "enclosed setup");
    for (x = 14; x < 17; x++) {
        for (y = 14; y < 17; y++)
            set_tile(&w, x, y, TR_TILE_MUD, 1);
    }
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "enclosed ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_MUD, "enclosed center mud");
    check_i32(gs, 0, "enclosed grassSpread 0");
    tr_world_free(&w);
}

static void test_pass19_convert_and_color(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    size_t id;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "convert setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    id = tid(&w, CX, CY);
    w.state[id].bits |= (31u << TR_STATE_TILE_COLOR_SHIFT);
    w.state[id].bits |= UINT32_C(0x00001f00);
    w.visibility[id] = (uint8_t)(TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE
                                 | TR_VIS_WALL_INVISIBLE);
    w.liquid[id].amount = 40;
    w.wall_type[id] = 15;
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "convert ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "center jungle grass");
    check((w.state[id].bits & TR_STATE_TILE_COLOR_MASK) == 0, "default cleared paint");
    check((w.visibility[id] & TR_VIS_TILE_FULLBRIGHT) == 0, "cleared fullbright");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) == 0, "cleared invisible");
    check((w.visibility[id] & TR_VIS_WALL_INVISIBLE) != 0, "wall invisible kept");
    check((w.state[id].bits & UINT32_C(0x00001f00)) == UINT32_C(0x00001f00),
          "wall color kept");
    check(w.liquid[id].amount == 40, "liquid kept");
    check_u16(w.wall_type[id], 15, "wall type kept");
    check(active_at(&w, CX, CY), "stays active");
    check_i32(gs, 0, "grassSpread restored");
    tr_world_free(&w);
}

static void test_color_not_forwarded(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c;
    size_t id_c;
    size_t id_r;

    check(setup(&sim, &w) == 0, "color fwd setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    set_tile(&w, 16, CY, TR_TILE_MUD, 1);
    c.color = 5;
    c.fullbright = 1;
    c.invisible = 0;
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "color fwd ok");
    id_c = tid(&w, CX, CY);
    id_r = tid(&w, 16, CY);
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "center grass");
    check_u16(type_at(&w, 16, CY), TR_TILE_JUNGLE_GRASS, "right grass");
    check((w.state[id_c].bits & TR_STATE_TILE_COLOR_MASK) == (5u << 3),
          "parent color 5");
    check((w.visibility[id_c] & TR_VIS_TILE_FULLBRIGHT) != 0, "parent fullbright");
    check((w.state[id_r].bits & TR_STATE_TILE_COLOR_MASK) == 0,
          "recursive default color");
    check((w.visibility[id_r] & TR_VIS_TILE_FULLBRIGHT) == 0,
          "recursive no fullbright");
    tr_world_free(&w);
}

static void test_recursion_order_limit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "limit setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    set_tile(&w, 16, CY, TR_TILE_MUD, 1);
    set_tile(&w, 17, CY, TR_TILE_MUD, 1);
    gs = 999;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "limit ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "origin converted");
    check_u16(type_at(&w, 16, CY), TR_TILE_JUNGLE_GRASS, "first recurse");
    check_u16(type_at(&w, 17, CY), TR_TILE_MUD, "limit blocks second recurse");
    check_i32(gs, 999, "limit restored 999");
    tr_world_free(&w);
}

static void test_repeat_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "repeat setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    set_tile(&w, 16, CY, TR_TILE_MUD, 1);
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 0, c, &gs), TR_WG_OK, "repeat false ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "center only");
    check_u16(type_at(&w, 16, CY), TR_TILE_MUD, "neighbor not recursed");
    tr_world_free(&w);
}

static void test_scan_order_left_before_right(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "order setup");
    set_tile(&w, 14, CY, TR_TILE_MUD, 1);
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    set_tile(&w, 16, CY, TR_TILE_MUD, 1);
    gs = 999;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "order ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "center");
    check_u16(type_at(&w, 14, CY), TR_TILE_JUNGLE_GRASS, "left first in 3x3");
    check_u16(type_at(&w, 16, CY), TR_TILE_JUNGLE_GRASS, "right also top-level");
    tr_world_free(&w);
}

static void test_lava_last_blocks(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    size_t lava_id;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "lava last setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    lava_id = tid(&w, 16, 16);
    w.liquid[lava_id].flags = (uint8_t)TR_LIQUID_LAVA;
    w.liquid[lava_id].amount = 50;
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "lava last ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_MUD, "lava last blocks");
    tr_world_free(&w);
}

static void test_lava_early_then_air(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    size_t lava_id;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "lava early setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    lava_id = tid(&w, 14, 14);
    w.liquid[lava_id].flags = (uint8_t)TR_LIQUID_LAVA;
    w.liquid[lava_id].amount = 80;
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "lava early ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS,
              "later air clears lava flag");
    tr_world_free(&w);
}

static void test_lava_zero_amount(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    size_t lava_id;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "lava0 setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    lava_id = tid(&w, 16, 16);
    w.liquid[lava_id].flags = (uint8_t)TR_LIQUID_LAVA;
    w.liquid[lava_id].amount = 0;
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "lava0 ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "amount 0 does not block");
    tr_world_free(&w);
}

static void test_can_clear(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "clear setup");
    check(!tr_tile_can_be_cleared_during_generation(396), "396 blocked");
    check(tr_tile_can_be_cleared_during_generation(59), "59 clearable");
    set_tile(&w, CX, CY, 396, 1);
    gs = 0;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 396, 60, 1, c, &gs),
              TR_WG_OK, "396 ok");
    check_u16(type_at(&w, CX, CY), 396, "cannot clear 396");
    tr_world_free(&w);
}

static void test_tile_solid_throw_swallowed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "solid throw setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    set_tile(&w, 14, 15, 800, 1);
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "solid throw ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_MUD, "OOB tileSolid swallowed");
    check_u16(type_at(&w, 14, 15), 800, "OOB neighbor kept");
    tr_world_free(&w);
}

static void test_array_oob_swallowed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "oob setup");
    sim.identity.max_tiles_x = 100;
    sim.identity.max_tiles_y = 100;
    gs = 0;
    check_i32(spread59(&sim, 50, 50, 1, c, &gs), TR_WG_OK, "inworld oob array");
    tr_world_free(&w);
}

static void test_sunflower_blocks_corrupt(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "sun setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    set_tile(&w, CX, 14, 27, 1);
    gs = 0;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 23, 1, c, &gs),
              TR_WG_OK, "sun 23 ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_MUD, "sunflower blocks 23");
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "sun 60 ok");
    check_u16(type_at(&w, CX, CY), TR_TILE_JUNGLE_GRASS, "60 ignores sunflower");
    tr_world_free(&w);
}

static void test_dirt0_surface(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "dirt0 setup");
    sim.main_world_surface = 10.0;
    set_tile(&w, CX, CY, 0, 1);
    gs = 0;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 0, 2, 1, c, &gs),
              TR_WG_OK, "dirt0 blocked ok");
    check_u16(type_at(&w, CX, CY), 0, "underground dirt0 blocked");
    sim.grow_grass_underground = 1;
    gs = 0;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 0, 2, 1, c, &gs),
              TR_WG_OK, "dirt0 grow ok");
    check_u16(type_at(&w, CX, CY), 2, "growGrassUnderground allows dirt0");
    tr_world_free(&w);
}

static void test_pass19_zero_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t c = {0, 0, 0};

    check(setup(&sim, &w) == 0, "rng setup");
    set_tile(&w, CX, CY, TR_TILE_MUD, 1);
    gs = 0;
    check_i32(spread59(&sim, CX, CY, 1, c, &gs), TR_WG_OK, "rng ok");
    check_i32((int32_t)sim.gen_rand.call_count, 0, "gen calls 0");
    check_i32((int32_t)sim.main_rand.call_count, 0, "main calls 0");
    tr_world_free(&w);
}

int main(void)
{
    test_native_inval();
    test_inworld_fluff();
    test_active_and_type();
    test_enclosed_no_spread();
    test_pass19_convert_and_color();
    test_color_not_forwarded();
    test_recursion_order_limit();
    test_repeat_false();
    test_scan_order_left_before_right();
    test_lava_last_blocks();
    test_lava_early_then_air();
    test_lava_zero_amount();
    test_can_clear();
    test_tile_solid_throw_swallowed();
    test_array_oob_swallowed();
    test_sunflower_blocks_corrupt();
    test_dirt0_surface();
    test_pass19_zero_rng();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_spread_grass %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_spread_grass\n");
    return 0;
}
