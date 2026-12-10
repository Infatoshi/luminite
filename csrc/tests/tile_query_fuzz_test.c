#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/tile_query.h"
#include "terraria/tile_query_fuzz.h"
#include "terraria/world.h"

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

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     uint32_t bits)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits = bits;
}

static void test_platforms_from_dump(void)
{
    check_i32(tr_tile_query_fuzz_is_platform(19), 1, "wood platform");
    check_i32(tr_tile_query_fuzz_is_platform(427), 1, "team platform");
    check_i32(tr_tile_query_fuzz_is_platform(435), 1, "platform 435");
    check_i32(tr_tile_query_fuzz_is_platform(439), 1, "platform 439");
    check_i32(tr_tile_query_fuzz_is_platform(1), 0, "stone not platform");
    check_i32(tr_tile_query_fuzz_is_platform(-1), 0, "type -1");
    check_i32(tr_tile_query_fuzz_is_platform(693), 0, "type == Count");
}

static void test_solid_tile2_platforms(void)
{
    tr_world_t w;
    size_t id;

    check(tr_world_alloc(&w, 8, 8) == 0, "alloc solid2");
    set_tile(&w, 2, 3, 1, TR_STATE_ACTIVE);
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 1, "stone solid2");
    set_tile(&w, 2, 3, 19, TR_STATE_ACTIVE);
    check(tr_worldgen_tbl_solid(19) == 1, "platform is tileSolid");
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 1, "flat platform solid2");
    id = tr_tile_id(&w, 2, 3);
    w.state[id].bits = TR_STATE_ACTIVE | (1u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 1,
              "top-slope platform solid2");
    w.state[id].bits = TR_STATE_ACTIVE | (2u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 1,
              "top-slope-2 platform solid2");
    w.state[id].bits = TR_STATE_ACTIVE | (3u << TR_STATE_SLOPE_SHIFT);
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 0,
              "bottom-slope platform not solid2");
    w.state[id].bits = TR_STATE_ACTIVE | TR_STATE_HALF_BLOCK;
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 0,
              "half platform not solid2");
    set_tile(&w, 2, 3, 1, TR_STATE_ACTIVE | (1u << TR_STATE_SLOPE_SHIFT));
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, 2, 3), 0,
              "top-slope stone not solid2");
    check_i32(tr_tile_query_fuzz_solid_tile2(&w, -1, 0), 0, "OOB catch");
    check_i32(tr_tile_query_fuzz_solid_tile2(NULL, 0, 0), 0, "null world");
    tr_world_free(&w);
}

static void test_player_los_inactive(void)
{
    check_i32(tr_tile_query_fuzz_player_los(0, 0), 0, "origin");
    check_i32(tr_tile_query_fuzz_player_los(2100, 300), 0, "mid world");
}

static void test_get_tile_safely(void)
{
    tr_world_t w;
    uint8_t has;
    uint16_t type;
    uint16_t wall;

    check(tr_world_alloc(&w, 8, 6) == 0, "alloc safely");
    set_tile(&w, 0, 0, 53, TR_STATE_ACTIVE);
    w.wall_type[tr_tile_id(&w, 0, 0)] = 1;
    set_tile(&w, 3, 4, 1, TR_STATE_ACTIVE);
    w.wall_type[tr_tile_id(&w, 3, 4)] = 7;
    tr_tile_query_fuzz_get_tile_safely(&w, 3, 4, 8, 6, &has, &type, &wall);
    check_i32((int32_t)has, 1, "in-world has");
    check_i32((int32_t)type, 1, "in-world type");
    check_i32((int32_t)wall, 7, "in-world wall");
    tr_tile_query_fuzz_get_tile_safely(&w, -1, -1, 8, 6, &has, &type, &wall);
    check_i32((int32_t)has, 1, "OOB new Tile is origin");
    check_i32((int32_t)type, 53, "OOB type is origin");
    check_i32((int32_t)wall, 1, "OOB wall is origin");
    tr_world_free(&w);
}

int main(void)
{
    test_platforms_from_dump();
    test_solid_tile2_platforms();
    test_player_los_inactive();
    test_get_tile_safely();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL tile_query_fuzz_test %d checks\n", g_fails);
        return 1;
    }
    printf("PASS tile_query_fuzz_test\n");
    return 0;
}
