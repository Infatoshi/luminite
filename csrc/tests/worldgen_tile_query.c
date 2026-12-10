#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"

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

static void test_in_world_fluff0(void)
{
    check_i32(tr_worldgen_in_world(0, 0, 0, 32, 24), 1, "origin fluff0");
    check_i32(tr_worldgen_in_world(-1, 0, 0, 32, 24), 0, "x -1");
    check_i32(tr_worldgen_in_world(0, -1, 0, 32, 24), 0, "y -1");
    check_i32(tr_worldgen_in_world(31, 23, 0, 32, 24), 1, "last inside");
    check_i32(tr_worldgen_in_world(32, 23, 0, 32, 24), 0, "x == max");
    check_i32(tr_worldgen_in_world(31, 24, 0, 32, 24), 0, "y == max");
    check_i32(tr_worldgen_in_world(16, 12, 0, 32, 24), 1, "center fluff0");
}

static void test_in_world_fluff10(void)
{
    /* SpreadGrass uses fluff 10. Inclusive low, exclusive high = max-fluff. */
    check_i32(tr_worldgen_in_world(9, 15, 10, 32, 32), 0, "x 9 < 10");
    check_i32(tr_worldgen_in_world(10, 15, 10, 32, 32), 1, "x 10");
    check_i32(tr_worldgen_in_world(15, 9, 10, 32, 32), 0, "y 9 < 10");
    check_i32(tr_worldgen_in_world(15, 10, 10, 32, 32), 1, "y 10");
    check_i32(tr_worldgen_in_world(21, 15, 10, 32, 32), 1, "x 21 < 22");
    check_i32(tr_worldgen_in_world(22, 15, 10, 32, 32), 0, "x 22 == 32-10");
    check_i32(tr_worldgen_in_world(15, 21, 10, 32, 32), 1, "y 21");
    check_i32(tr_worldgen_in_world(15, 22, 10, 32, 32), 0, "y 22 == 32-10");
    check(TR_WORLDGEN_SPREAD_GRASS_FLUFF == 10, "SpreadGrass fluff 10");
}

static void test_in_world_negative_fluff(void)
{
    check_i32(tr_worldgen_in_world(-4, 0, -3, 32, 24), 0, "neg fluff x < fluff");
    check_i32(tr_worldgen_in_world(-3, 0, -3, 32, 24), 1, "neg fluff x == fluff");
    check_i32(tr_worldgen_in_world(-2, 0, -3, 32, 24), 1, "neg fluff x -2");
    check_i32(tr_worldgen_in_world(34, 0, -3, 32, 24), 1, "neg fluff x 34 < 35");
    check_i32(tr_worldgen_in_world(35, 0, -3, 32, 24), 0, "neg fluff x == 32-(-3)");
}

static void test_in_world_unchecked_sub(void)
{
    int32_t hi;

    /* max_tiles_x=5, fluff=10 => 5-10 wraps to -5. x >= -5 is true for x=0. */
    hi = (int32_t)((uint32_t)5 - (uint32_t)10);
    check_i32(hi, -5, "unchecked 5-10");
    check_i32(tr_worldgen_in_world(0, 0, 10, 5, 5), 0, "x < fluff still false");
    check_i32(tr_worldgen_in_world(10, 10, 10, 5, 5), 0, "x < fluff and x >= -5");
}

static void test_in_world_sim(void)
{
    tr_worldgen_sim_t sim;

    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_in_world_sim(NULL, 10, 10, 10), 0, "null sim");
    check_i32(tr_worldgen_in_world_sim(&sim, 10, 10, 10), 0, "zero identity");
    sim.identity.max_tiles_x = 32;
    sim.identity.max_tiles_y = 32;
    check_i32(tr_worldgen_in_world_sim(&sim, 10, 10, 10), 1, "sim 10,10");
    check_i32(tr_worldgen_in_world_sim(&sim, 9, 10, 10), 0, "sim 9,10");
}

static void test_tile_in_array(void)
{
    tr_world_t w;

    memset(&w, 0, sizeof(w));
    check_i32(tr_worldgen_tile_in_array(NULL, 0, 0), 0, "null world");
    check(tr_world_alloc(&w, 8, 6) == 0, "alloc 8x6");
    check_i32(tr_worldgen_tile_in_array(&w, 0, 0), 1, "0,0 in");
    check_i32(tr_worldgen_tile_in_array(&w, 7, 5), 1, "last in");
    check_i32(tr_worldgen_tile_in_array(&w, 8, 5), 0, "x == width");
    check_i32(tr_worldgen_tile_in_array(&w, 7, 6), 0, "y == height");
    check_i32(tr_worldgen_tile_in_array(&w, -1, 0), 0, "x -1");
    tr_world_free(&w);
}

static void test_lava(void)
{
    tr_world_t w;
    size_t id;

    check(tr_world_alloc(&w, 4, 4) == 0, "alloc lava");
    id = tr_tile_id(&w, 1, 2);
    check_i32(tr_worldgen_tile_lava(&w, id), 0, "default not lava");
    check_i32(tr_worldgen_tile_lava_with_amount(&w, id), 0, "default no lava liq");
    w.liquid[id].flags = (uint8_t)TR_LIQUID_LAVA;
    w.liquid[id].amount = 0;
    check_i32(tr_worldgen_tile_lava(&w, id), 1, "type lava amount 0");
    check_i32(tr_worldgen_tile_lava_with_amount(&w, id), 0, "amount 0 blocks");
    w.liquid[id].amount = 1;
    check_i32(tr_worldgen_tile_lava_with_amount(&w, id), 1, "lava amount 1");
    w.liquid[id].flags = 0;
    w.liquid[id].amount = 255;
    check_i32(tr_worldgen_tile_lava(&w, id), 0, "water not lava");
    check_i32(tr_worldgen_tile_lava_with_amount(&w, id), 0, "water amount ignored");
    w.liquid[id].flags = (uint8_t)(2u | TR_LIQUID_SKIP);
    w.liquid[id].amount = 40;
    check_i32(tr_worldgen_tile_lava(&w, id), 0, "honey not lava");
    check(TR_LIQUID_LAVA == 1, "LiquidID.Lava 1");
    tr_world_free(&w);
}

static void test_use_block_colors(void)
{
    tr_world_t w;
    size_t id;
    tr_tile_color_cache_t c;
    uint32_t keep;

    check(tr_world_alloc(&w, 3, 3) == 0, "alloc color");
    id = tr_tile_id(&w, 1, 1);
    keep = TR_STATE_ACTIVE | UINT32_C(0x00001f00) | UINT32_C(0x10000000);
    w.state[id].bits = keep | (31u << TR_STATE_TILE_COLOR_SHIFT);
    w.visibility[id] = (uint8_t)(TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE
                                 | TR_VIS_WALL_FULLBRIGHT);
    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(&w, id, c);
    check((w.state[id].bits & TR_STATE_TILE_COLOR_MASK) == 0, "default clears color");
    check((w.state[id].bits & TR_STATE_ACTIVE) != 0, "active kept");
    check((w.state[id].bits & UINT32_C(0x00001f00)) == UINT32_C(0x00001f00),
          "wall color kept");
    check((w.visibility[id] & TR_VIS_TILE_FULLBRIGHT) == 0, "fullbright cleared");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) == 0, "invisible cleared");
    check((w.visibility[id] & TR_VIS_WALL_FULLBRIGHT) != 0, "wall fullbright kept");
    c.color = 7;
    c.fullbright = 1;
    c.invisible = 1;
    tr_worldgen_use_block_colors(&w, id, c);
    check((w.state[id].bits & TR_STATE_TILE_COLOR_MASK) == (7u << 3),
          "color 7 packed");
    check((w.visibility[id] & TR_VIS_TILE_FULLBRIGHT) != 0, "fullbright set");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) != 0, "invisible set");
    c.color = 32;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(&w, id, c);
    check((w.state[id].bits & TR_STATE_TILE_COLOR_MASK) == 0,
          "color 32 masks to 5 bits");
    tr_world_free(&w);
}

static void test_tile_solid(void)
{
    tr_worldgen_sim_t sim;
    uint8_t table[8];

    memset(&sim, 0, sizeof(sim));
    memset(table, 0, sizeof(table));
    table[1] = 1;
    table[7] = 1;
    check_i32(tr_worldgen_tile_solid(NULL, 1), -1, "null sim throws");
    check_i32(tr_worldgen_tile_solid(&sim, 1), -1, "null table throws");
    sim.tile_solid = table;
    sim.tile_solid_len = 8;
    check_i32(tr_worldgen_tile_solid(&sim, 0), 0, "type 0 not solid");
    check_i32(tr_worldgen_tile_solid(&sim, 1), 1, "type 1 solid");
    check_i32(tr_worldgen_tile_solid(&sim, 7), 1, "type 7 last solid");
    check_i32(tr_worldgen_tile_solid(&sim, 8), -1, "type == len throws");
    check_i32(tr_worldgen_tile_solid(&sim, 800), -1, "type 800 throws");
    check_i32(tr_worldgen_tile_solid(&sim, -1), -1, "type -1 throws");
}

static void set_active(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
}

static void test_solid_tile_coord(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t table[700];
    size_t id;

    memset(&sim, 0, sizeof(sim));
    memset(table, 0, sizeof(table));
    table[1] = 1;
    table[53] = 1;
    table[14] = 1;
    table[10] = 1;
    check(tr_world_alloc(&w, 8, 8) == 0, "alloc solid coord");
    sim.world = &w;
    sim.tile_solid = table;
    sim.tile_solid_len = 700;
    set_active(&w, 2, 3, 1);
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 0), 1, "stone solid");
    id = tr_tile_id(&w, 2, 3);
    w.state[id].bits |= TR_STATE_ACTUATED;
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 0), 0, "actuated not solid");
    w.state[id].bits = TR_STATE_ACTIVE | TR_STATE_HALF_BLOCK;
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 0), 0, "half not solid");
    w.state[id].bits = TR_STATE_ACTIVE | (1u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 0), 0, "slope not solid");
    w.state[id].bits = TR_STATE_ACTIVE;
    set_active(&w, 2, 3, 14);
    check_i32(tr_worldgen_tbl_solid_top(14), 1, "table 14 is solid top");
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 0), 0, "solid top rejected");
    check_i32(tr_worldgen_solid_tile2(&sim, 2, 3), 1, "solid2 allows top");
    table[19] = 1;
    set_active(&w, 2, 3, 19);
    w.state[id].bits = TR_STATE_ACTIVE | (1u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_worldgen_solid_tile2(&sim, 2, 3), 1,
              "solid2 platform topSlope");
    w.state[id].bits = TR_STATE_ACTIVE | (3u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_worldgen_solid_tile2(&sim, 2, 3), 0,
              "solid2 platform bottomSlope");
    w.state[id].bits = TR_STATE_ACTIVE | TR_STATE_HALF_BLOCK
        | (1u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_worldgen_solid_tile2(&sim, 2, 3), 0,
              "solid2 platform halfBrick");
    set_active(&w, 2, 3, 10);
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 0), 1, "door solid");
    check_i32(tr_worldgen_solid_tile(&sim, 2, 3, 1), 0, "noDoors rejects 10");
    check_i32(tr_worldgen_solid_tile(&sim, -1, 0, 0), 0, "OOB catch false");
    check_i32(tr_worldgen_solid_tile(&sim, 8, 0, 0), 0, "x==width catch false");
    check_i32(tr_worldgen_solid_tile(NULL, 0, 0, 0), -1, "null sim");
    tr_world_free(&w);
}

static void test_solid_or_sloped(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t table[700];
    size_t id;

    memset(&sim, 0, sizeof(sim));
    memset(table, 0, sizeof(table));
    table[1] = 1;
    table[53] = 1;
    table[396] = 1;
    check(tr_world_alloc(&w, 8, 8) == 0, "alloc sloped");
    sim.world = &w;
    sim.tile_solid = table;
    sim.tile_solid_len = 700;
    set_active(&w, 3, 3, 53);
    id = tr_tile_id(&w, 3, 3);
    w.state[id].bits |= (2u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, 3, 3), 1,
              "sloped sand still sloped-solid");
    check_i32(tr_worldgen_solid_tile(&sim, 3, 3, 0), 0, "sloped not SolidTile");
    w.state[id].bits = TR_STATE_ACTIVE | TR_STATE_HALF_BLOCK;
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, 3, 3), 1,
              "half still sloped-solid");
    w.state[id].bits = TR_STATE_ACTIVE | TR_STATE_ACTUATED;
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, 3, 3), 0,
              "actuated rejected");
    check_i32(tr_worldgen_solid_or_sloped_tile(&sim, -1, 3), -1,
              "OOB uncaught");
    check_i32(tr_worldgen_tile_empty(&sim, 4, 4), 1, "inactive empty");
    set_active(&w, 4, 4, 1);
    check_i32(tr_worldgen_tile_empty(&sim, 4, 4), 0, "active not empty");
    w.state[tr_tile_id(&w, 4, 4)].bits |= TR_STATE_ACTUATED;
    check_i32(tr_worldgen_tile_empty(&sim, 4, 4), 1, "actuated empty");
    check_i32(tr_worldgen_tbl_solid(396), 1, "sandstone solid snapshot");
    check_i32(tr_worldgen_tbl_solid(485), 0, "eggs not solid");
    check_i32(tr_worldgen_tbl_frame_important(165), 1, "165 frame important");
    check_i32(tr_worldgen_tbl_frame_important(396), 0, "396 not frame important");
    tr_world_free(&w);
}

int main(void)
{
    test_in_world_fluff0();
    test_in_world_fluff10();
    test_in_world_negative_fluff();
    test_in_world_unchecked_sub();
    test_in_world_sim();
    test_tile_in_array();
    test_lava();
    test_use_block_colors();
    test_tile_solid();
    test_solid_tile_coord();
    test_solid_or_sloped();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_tile_query %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_tile_query\n");
    return 0;
}
