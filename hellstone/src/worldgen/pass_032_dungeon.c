#include "terraria/worldgen_pass_032_dungeon.h"

#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

/*
 * Oracle:
 *   pass 32 lambda          WorldGen.cs:8771-8794
 *   MakeDungeon             WorldGen.cs:22348-23282
 *   placeTrap               WorldGen.cs:4525  (furniture MakeDungeon_Traps)
 *   AddBuriedChest          WorldGen.cs:25904 (buried_chest.c)
 *
 * Geometry (dungeon.c) runs through wall paint. This file owns the lambda,
 * platforms, special/room chests, books, dMin/dMax expand, and furniture
 * tail. TileFrame type 19 is a stand-in: tile-core rejects platforms.
 */

enum {
    TR_P32_PLATFORM = 19,
    TR_P32_BOOK = 50,
    TR_P32_BOTTLE = 13,
    TR_P32_CANDLE = 49,
    SITE_P32_Y = 8774u,
    SITE_P32_CHEST_X = 23025u,
    SITE_P32_CHEST_Y = 23026u,
    SITE_P32_BOOK_A0 = 23077u,
    SITE_P32_BOOK_A1 = 23078u,
    SITE_P32_BOOK_A2 = 23086u,
    SITE_P32_BOOK_X = 23097u,
    SITE_P32_BOOK_Y = 23098u,
    SITE_P32_BOOK_DIR = 23102u,
    SITE_P32_BOOK_FLAG = 23132u,
    SITE_P32_BOOK_LEN = 23136u,
    SITE_P32_BOOK_RARE = 23150u,
    SITE_P32_BOOK_ALT = 23159u,
    SITE_P32_BOOK_KIND = 23163u,
    SITE_P32_BOOK_FX = 23177u,
    SITE_P32_ROOM_X = 23200u,
    SITE_P32_ROOM_Y = 23201u,
    SITE_P32_ROOM_SKIP = 23242u,
    SITE_P32_TF_PLAT = 60625u,
    SITE_P32_BOOK_STYLE = 30818u
};

/* worldgen-only: pass 32 tileReframeCount depth (not linked in the tick build). */
static int g_reframe_count;
/* Worldgen pass 32 only (not linked into the tick build): tileReframeCount
 * depth for one dungeon pass run. */

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int32_t cs_abs_i32(int32_t x)
{
    if (x >= 0)
        return x;
    return (int32_t)(0u - (uint32_t)x);
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    uint32_t bits;

    bits = w->state[id].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void clear_slope(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK);
}

static int tile_solid_tbl(const tr_worldgen_sim_t *sim, int32_t type)
{
    int v;

    v = tr_worldgen_tile_solid(sim, type);
    if (v < 0)
        v = tr_worldgen_tbl_solid(type);
    return v;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int brick_wall_from_cracked(uint16_t cracked, uint16_t *brick,
                                   int32_t *wall)
{
    if (cracked == (uint16_t)TR_DUNGEON_CRACKED_BLUE) {
        *brick = (uint16_t)TR_DUNGEON_TILE_BLUE;
        *wall = TR_DUNGEON_WALL_BLUE;
        return TR_WG_OK;
    }
    if (cracked == (uint16_t)TR_DUNGEON_CRACKED_GREEN) {
        *brick = (uint16_t)TR_DUNGEON_TILE_GREEN;
        *wall = TR_DUNGEON_WALL_GREEN;
        return TR_WG_OK;
    }
    if (cracked == (uint16_t)TR_DUNGEON_CRACKED_PINK) {
        *brick = (uint16_t)TR_DUNGEON_TILE_PINK;
        *wall = TR_DUNGEON_WALL_PINK;
        return TR_WG_OK;
    }
    return TR_WG_ERR_UNIMPLEMENTED;
}

static void room_walls_from_wall(int32_t wall, int32_t out[3])
{
    switch (wall) {
    case TR_DUNGEON_WALL_BLUE:
        out[0] = 7;
        out[1] = 94;
        out[2] = 95;
        break;
    case TR_DUNGEON_WALL_PINK:
        out[0] = 9;
        out[1] = 96;
        out[2] = 97;
        break;
    default:
        out[0] = 8;
        out[1] = 98;
        out[2] = 99;
        break;
    }
}

static void fill_furniture(tr_worldgen_sim_t *sim,
                           tr_worldgen_dungeon_furniture_workspace_t *ws,
                           uint16_t brick, int32_t wall, const int32_t room[3])
{
    memset(ws, 0, sizeof(*ws));
    ws->d_min_x = sim->d_min_x;
    ws->d_max_x = sim->d_max_x;
    ws->d_min_y = sim->d_min_y;
    ws->d_max_y = sim->d_max_y;
    ws->dungeon_x = sim->dungeon_x;
    ws->dungeon_y = sim->dungeon_y;
    ws->main_dungeon_x = sim->main_dungeon_x;
    ws->main_dungeon_y = sim->main_dungeon_y;
    ws->brick_type = brick;
    ws->wall_type = wall;
    ws->room_wall[0] = room[0];
    ws->room_wall[1] = room[1];
    ws->room_wall[2] = room[2];
    ws->cracked_type = sim->cracked_type;
    ws->shimmer_x = sim->shimmer_position.x;
    ws->shimmer_y = sim->shimmer_position.y;
    ws->chest_cap = TR_DF_CHEST_CAP;
}

/*
 * INTEGRATE: replace with tr_worldgen_tile_frame once is_supported_frame_center
 * includes type 19. WorldGen.TileFrame 60625-60767. resetFrame default false,
 * so this branch does not draw genRand.
 */
static int tile_frame_platform(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    size_t l;
    size_t r;
    size_t ld;
    size_t rd;
    size_t lu;
    size_t ru;
    int32_t num;
    int32_t num4;
    int32_t num5;
    int32_t rect_x;
    int rc;

    w = sim->world;
    if (i <= 5 || j <= 5 || i >= cs_sub(max_x(sim), 5)
        || j >= cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    num = (int32_t)w->tile_type[id];
    if (!tr_tile_sets_platforms(num))
        return TR_WG_OK;
    if (!in_array(w, cs_sub(i, 1), j) || !in_array(w, cs_add(i, 1), j)
        || !in_array(w, cs_sub(i, 1), cs_add(j, 1))
        || !in_array(w, cs_add(i, 1), cs_add(j, 1))
        || !in_array(w, cs_sub(i, 1), cs_sub(j, 1))
        || !in_array(w, cs_add(i, 1), cs_sub(j, 1)))
        return TR_WG_OK;
    l = tr_tile_id(w, cs_sub(i, 1), j);
    r = tr_tile_id(w, cs_add(i, 1), j);
    ld = tr_tile_id(w, cs_sub(i, 1), cs_add(j, 1));
    rd = tr_tile_id(w, cs_add(i, 1), cs_add(j, 1));
    lu = tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1));
    ru = tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1));
    num4 = -1;
    num5 = -1;
    if (active_at(w, l)) {
        int32_t t;

        t = (int32_t)w->tile_type[l];
        num5 = tr_tile_is_stone(t) ? 1
                                   : (tr_tile_sets_platforms(t) ? num : t);
    }
    if (active_at(w, r)) {
        int32_t t;

        t = (int32_t)w->tile_type[r];
        num4 = tr_tile_is_stone(t) ? 1
                                   : (tr_tile_sets_platforms(t) ? num : t);
    }
    if (num4 >= 0 && !tile_solid_tbl(sim, num4))
        num4 = -1;
    if (num5 >= 0 && !tile_solid_tbl(sim, num5))
        num5 = -1;
    if (num5 == num && half_at(w, l) != half_at(w, id))
        num5 = -1;
    if (num4 == num && half_at(w, r) != half_at(w, id))
        num4 = -1;
    if (num5 != -1 && num5 != num && half_at(w, id))
        num5 = -1;
    if (num4 != -1 && num4 != num && half_at(w, id))
        num4 = -1;
    if (num5 == -1 && active_at(w, lu) && (int32_t)w->tile_type[lu] == num
        && slope_at(w, lu) == 1)
        num5 = num;
    if (num4 == -1 && active_at(w, ru) && (int32_t)w->tile_type[ru] == num
        && slope_at(w, ru) == 2)
        num4 = num;
    if (num5 == num && slope_at(w, l) == 2 && num4 != num)
        num4 = -1;
    if (num4 == num && slope_at(w, r) == 1 && num5 != num)
        num5 = -1;
    if (slope_at(w, id) == 1) {
        if (tr_tile_sets_platforms((int32_t)w->tile_type[r])
            && slope_at(w, r) == 0 && !half_at(w, r))
            rect_x = 468;
        else if (!active_at(w, rd)
                 && (!tr_tile_sets_platforms((int32_t)w->tile_type[rd])
                     || slope_at(w, rd) == 2)) {
            if (!active_at(w, l)
                && (!tr_tile_sets_platforms((int32_t)w->tile_type[lu])
                    || slope_at(w, lu) != 1))
                rect_x = 432;
            else
                rect_x = 360;
        } else if (!active_at(w, l)
                   && (!tr_tile_sets_platforms((int32_t)w->tile_type[lu])
                       || slope_at(w, lu) != 1))
            rect_x = 396;
        else
            rect_x = 180;
    } else if (slope_at(w, id) == 2) {
        if (tr_tile_sets_platforms((int32_t)w->tile_type[l])
            && slope_at(w, l) == 0 && !half_at(w, l))
            rect_x = 450;
        else if (!active_at(w, ld)
                 && (!tr_tile_sets_platforms((int32_t)w->tile_type[ld])
                     || slope_at(w, ld) == 1)) {
            if (!active_at(w, r)
                && (!tr_tile_sets_platforms((int32_t)w->tile_type[ru])
                    || slope_at(w, ru) != 2))
                rect_x = 414;
            else
                rect_x = 342;
        } else if (!active_at(w, r)
                   && (!tr_tile_sets_platforms((int32_t)w->tile_type[ru])
                       || slope_at(w, ru) != 2))
            rect_x = 378;
        else
            rect_x = 144;
    } else if (num5 == num && num4 == num) {
        if (slope_at(w, l) == 2 && slope_at(w, r) == 1)
            rect_x = 252;
        else if (slope_at(w, l) == 2)
            rect_x = 216;
        else if (slope_at(w, r) == 1)
            rect_x = 234;
        else
            rect_x = 0;
    } else if (num5 == num && num4 == -1) {
        if (slope_at(w, l) == 2)
            rect_x = 270;
        else
            rect_x = 18;
    } else if (num5 == -1 && num4 == num) {
        if (slope_at(w, r) == 1)
            rect_x = 288;
        else
            rect_x = 36;
    } else if (num5 != num && num4 == num)
        rect_x = 54;
    else if (num5 == num && num4 != num)
        rect_x = 72;
    else if (num5 != num && num5 != -1 && num4 == -1)
        rect_x = 108;
    else if (num5 == -1 && num4 != num && num4 != -1)
        rect_x = 126;
    else
        rect_x = 90;
    w->state[id].frame_x = tr_i32_to_i16(rect_x);
    (void)SITE_P32_TF_PLAT;
    return TR_WG_OK;
}

static int is_dungeon_brick_type(int32_t type)
{
    return type == TR_DUNGEON_TILE_BLUE || type == TR_DUNGEON_TILE_GREEN
        || type == TR_DUNGEON_TILE_PINK || type == TR_DUNGEON_CRACKED_BLUE
        || type == TR_DUNGEON_CRACKED_GREEN || type == TR_DUNGEON_CRACKED_PINK;
}

static void var3(int32_t n, int32_t *rx, int32_t *ry, int32_t x0, int32_t y0,
                 int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (n == 0) {
        *rx = x0;
        *ry = y0;
    } else if (n == 1) {
        *rx = x1;
        *ry = y1;
    } else {
        *rx = x2;
        *ry = y2;
    }
}

static int32_t neighbor_type(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return -1;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return -1;
    type = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(type))
        type = 1;
    return type;
}

static void generic_frames(int32_t num, int32_t n, int32_t up, int32_t down,
                           int32_t left, int32_t right, int32_t up_left,
                           int32_t up_right, int32_t down_left,
                           int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num)
            var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
        else if (down_left != num && down_right != num)
            var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
        else if (up_left != num && down_left != num)
            var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
        else if (up_right != num && down_right != num)
            var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
        else
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    } else if (up != num && down == num && left == num && right == num)
        var3(n, rx, ry, 18, 0, 36, 0, 54, 0);
    else if (up == num && down != num && left == num && right == num)
        var3(n, rx, ry, 18, 36, 36, 36, 54, 36);
    else if (up == num && down == num && left != num && right == num)
        var3(n, rx, ry, 0, 0, 0, 18, 0, 36);
    else if (up == num && down == num && left == num && right != num)
        var3(n, rx, ry, 72, 0, 72, 18, 72, 36);
    else if (up != num && down == num && left != num && right == num)
        var3(n, rx, ry, 0, 54, 36, 54, 72, 54);
    else if (up != num && down == num && left == num && right != num)
        var3(n, rx, ry, 18, 54, 54, 54, 90, 54);
    else if (up == num && down != num && left != num && right == num)
        var3(n, rx, ry, 0, 72, 36, 72, 72, 72);
    else if (up == num && down != num && left == num && right != num)
        var3(n, rx, ry, 18, 72, 54, 72, 90, 72);
    else if (up == num && down == num && left != num && right != num)
        var3(n, rx, ry, 90, 0, 90, 18, 90, 36);
    else if (up != num && down != num && left == num && right == num)
        var3(n, rx, ry, 108, 72, 126, 72, 144, 72);
    else if (up != num && down == num && left != num && right != num)
        var3(n, rx, ry, 108, 0, 126, 0, 144, 0);
    else if (up == num && down != num && left != num && right != num)
        var3(n, rx, ry, 108, 54, 126, 54, 144, 54);
    else if (up != num && down != num && left != num && right == num)
        var3(n, rx, ry, 162, 0, 162, 18, 162, 36);
    else if (up != num && down != num && left == num && right != num)
        var3(n, rx, ry, 216, 0, 216, 18, 216, 36);
    else if (up != num && down != num && left != num && right != num)
        var3(n, rx, ry, 162, 54, 180, 54, 198, 54);
}

static int tile_frame_merge_solid(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  int reset_frame, int brick_merge)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t up;
    int32_t down;
    int32_t left;
    int32_t right;
    int32_t up_left;
    int32_t up_right;
    int32_t down_left;
    int32_t down_right;
    int32_t sl;
    int32_t n;
    int32_t rx = -1;
    int32_t ry = -1;
    int16_t old_x;
    int16_t old_y;
    int rc;

    if (i <= 5 || j <= 5 || i >= cs_sub(max_x(sim), 5)
        || j >= cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, id)) {
        w->state[id].bits &= ~(TR_STATE_HALF_BLOCK | TR_STATE_SLOPE_MASK);
        return TR_WG_OK;
    }
    num = (int32_t)w->tile_type[id];
    old_x = w->state[id].frame_x;
    old_y = w->state[id].frame_y;
    left = neighbor_type(w, cs_sub(i, 1), j);
    right = neighbor_type(w, cs_add(i, 1), j);
    up = neighbor_type(w, i, cs_sub(j, 1));
    down = neighbor_type(w, i, cs_add(j, 1));
    up_left = neighbor_type(w, cs_sub(i, 1), cs_sub(j, 1));
    up_right = neighbor_type(w, cs_add(i, 1), cs_sub(j, 1));
    down_left = neighbor_type(w, cs_sub(i, 1), cs_add(j, 1));
    down_right = neighbor_type(w, cs_add(i, 1), cs_add(j, 1));
    if (left > -1) {
        sl = slope_at(w, tr_tile_id(w, cs_sub(i, 1), j));
        if (sl == 1 || sl == 3)
            left = -1;
    }
    if (right > -1) {
        sl = slope_at(w, tr_tile_id(w, cs_add(i, 1), j));
        if (sl == 2 || sl == 4)
            right = -1;
    }
    if (up > -1) {
        sl = slope_at(w, tr_tile_id(w, i, cs_sub(j, 1)));
        if (sl == 3 || sl == 4)
            up = -1;
    }
    if (down > -1) {
        sl = slope_at(w, tr_tile_id(w, i, cs_add(j, 1)));
        if (sl == 1 || sl == 2)
            down = -1;
    }
    sl = slope_at(w, id);
    if (sl == 2) {
        up = -1;
        left = -1;
    }
    if (sl == 1) {
        up = -1;
        right = -1;
    }
    if (sl == 4) {
        down = -1;
        left = -1;
    }
    if (sl == 3) {
        down = -1;
        right = -1;
    }
    if (brick_merge) {
        if (up > -1 && tr_worldgen_tbl_brick(up))
            up = num;
        if (down > -1 && tr_worldgen_tbl_brick(down))
            down = num;
        if (left > -1 && tr_worldgen_tbl_brick(left))
            left = num;
        if (right > -1 && tr_worldgen_tbl_brick(right))
            right = num;
        if (up_left > -1 && tr_worldgen_tbl_brick(up_left))
            up_left = num;
        if (up_right > -1 && tr_worldgen_tbl_brick(up_right))
            up_right = num;
        if (down_left > -1 && tr_worldgen_tbl_brick(down_left))
            down_left = num;
        if (down_right > -1 && tr_worldgen_tbl_brick(down_right))
            down_right = num;
    }
    if (reset_frame) {
        rc = next_range_or_throw(&sim->gen_rand, 0, 3, 61424u, &n);
        if (rc != TR_WG_OK)
            return rc;
        w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
        w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
    } else {
        n = (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                      >> TR_STATE_FRAME_NUMBER_SHIFT);
    }
    generic_frames(num, n, up, down, left, right, up_left, up_right, down_left,
                   down_right, &rx, &ry);
    if (rx <= -1 || ry <= -1) {
        if (n <= 0) {
            rx = 18;
            ry = 18;
        } else if (n == 1) {
            rx = 36;
            ry = 18;
        } else {
            rx = 54;
            ry = 18;
        }
    }
    w->state[id].frame_x = tr_i32_to_i16(rx);
    w->state[id].frame_y = tr_i32_to_i16(ry);
    if (rx != (int32_t)old_x && ry != (int32_t)old_y && old_x >= 0 && old_y >= 0) {
        g_reframe_count = cs_add(g_reframe_count, 1);
        if (g_reframe_count < 25) {
            rc = tr_worldgen_pass_032_tile_frame(sim, cs_sub(i, 1), j, 0);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_pass_032_tile_frame(sim, cs_add(i, 1), j, 0);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_pass_032_tile_frame(sim, i, cs_sub(j, 1), 0);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_pass_032_tile_frame(sim, i, cs_add(j, 1), 0);
            if (rc != TR_WG_OK)
                return rc;
        }
        g_reframe_count = cs_sub(g_reframe_count, 1);
    }
    return TR_WG_OK;
}

/* WorldGen.TileFrame case 136, 60310. Uses nactive. */
static int tile_frame_switch_136(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t down;
    size_t left;
    size_t right;
    int32_t num20 = -1;
    int32_t num21 = -1;
    int32_t num22 = -1;
    int32_t sl;
    int rc;

    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (in_array(w, i, cs_add(j, 1))) {
        down = tr_tile_id(w, i, cs_add(j, 1));
        sl = slope_at(w, down);
        if (nactive_at(w, down) && !half_at(w, down) && sl != 1 && sl != 2)
            num20 = (int32_t)w->tile_type[down];
    }
    if (in_array(w, cs_sub(i, 1), j)) {
        left = tr_tile_id(w, cs_sub(i, 1), j);
        if (nactive_at(w, left))
            num21 = (int32_t)w->tile_type[left];
    }
    if (in_array(w, cs_add(i, 1), j)) {
        right = tr_tile_id(w, cs_add(i, 1), j);
        if (nactive_at(w, right))
            num22 = (int32_t)w->tile_type[right];
    }
    if (num20 >= 0 && tile_solid_tbl(sim, num20)
        && !tr_tile_sets_main_tile_no_attach(num20) && in_array(w, i, cs_add(j, 1))
        && !half_at(w, tr_tile_id(w, i, cs_add(j, 1)))
        && (slope_at(w, tr_tile_id(w, i, cs_add(j, 1))) == 0
            || slope_at(w, tr_tile_id(w, i, cs_add(j, 1))) == 3
            || slope_at(w, tr_tile_id(w, i, cs_add(j, 1))) == 4))
        w->state[id].frame_x = 0;
    else if ((num21 >= 0 && tile_solid_tbl(sim, num21)
              && !tr_tile_sets_main_tile_no_attach(num21)
              && in_array(w, cs_sub(i, 1), j)
              && (slope_at(w, tr_tile_id(w, cs_sub(i, 1), j)) == 2
                  || slope_at(w, tr_tile_id(w, cs_sub(i, 1), j)) == 4
                  || slope_at(w, tr_tile_id(w, cs_sub(i, 1), j)) == 0)
              && !half_at(w, tr_tile_id(w, cs_sub(i, 1), j)))
             || (num21 >= 0 && tr_tile_sets_is_beam(num21)))
        w->state[id].frame_x = 18;
    else if ((num22 >= 0 && tile_solid_tbl(sim, num22)
              && !tr_tile_sets_main_tile_no_attach(num22)
              && in_array(w, cs_add(i, 1), j)
              && (slope_at(w, tr_tile_id(w, cs_add(i, 1), j)) == 1
                  || slope_at(w, tr_tile_id(w, cs_add(i, 1), j)) == 3
                  || slope_at(w, tr_tile_id(w, cs_add(i, 1), j)) == 0)
              && !half_at(w, tr_tile_id(w, cs_add(i, 1), j)))
             || (num22 >= 0 && tr_tile_sets_is_beam(num22)))
        w->state[id].frame_x = 36;
    else if (w->wall_type[id] > 0)
        w->state[id].frame_x = 54;
    return TR_WG_OK;
}

int tr_worldgen_pass_032_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame)
{
    tr_world_t *w;
    size_t id;
    int32_t type;
    int rc;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (i <= 5 || j <= 5 || i >= cs_sub(max_x(sim), 5)
        || j >= cs_sub(max_y(sim), 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        w->state[id].bits &= ~(TR_STATE_HALF_BLOCK | TR_STATE_SLOPE_MASK);
    if (w->liquid[id].amount > 0) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    if (!active_at(w, id))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    if (tr_tile_sets_platforms(type))
        return tile_frame_platform(sim, i, j);
    /* WorldGen.cs 60252 TileFrame. tile-core frames dungeon brick 41/43/44. */
    if (is_dungeon_brick_type(type))
        return tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (type == 48)
        return tile_frame_merge_solid(sim, i, j, reset_frame, 0);
    if (type == 136)
        return tile_frame_switch_136(sim, i, j);
    if (tr_worldgen_tbl_frame_important(type))
        return TR_WG_OK;
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED)
        return TR_WG_OK;
    return rc;
}

int tr_worldgen_pass_032_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i,
                                           int32_t j, int reset_frame)
{
    int rc;

    rc = tr_worldgen_pass_032_tile_frame(sim, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, cs_sub(i, 1), j, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, i, cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, i, j, reset_frame);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, i, cs_add(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_pass_032_tile_frame(sim, cs_add(i, 1), j, 0);
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_pass_032_tile_frame(sim, cs_add(i, 1), cs_add(j, 1), 0);
}

static int16_t platform_frame_y(int32_t wall)
{
    switch (wall) {
    case TR_DUNGEON_WALL_BLUE:
        return 108;
    case TR_DUNGEON_WALL_GREEN:
        return 144;
    default:
        return 126;
    }
}

static int place_platform_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               int32_t wall)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_active(w, id, 1);
    w->tile_type[id] = (uint16_t)TR_P32_PLATFORM;
    clear_slope(w, id);
    w->state[id].frame_y = platform_frame_y(wall);
    return tile_frame_platform(sim, x, y);
}

/* MakeDungeon 22908-23015. */
static int make_dungeon_platforms(tr_worldgen_sim_t *sim, int32_t wall)
{
    tr_world_t *w = sim->world;
    int32_t num61;
    int rc;

    for (num61 = 0; num61 < sim->num_dungeon_platforms;
         num61 = cs_add(num61, 1)) {
        int32_t num62 = sim->dungeon_platform_x[num61];
        int32_t num63 = sim->dungeon_platform_y[num61];
        int32_t num64 = max_x(sim);
        int32_t num65 = 10;
        int32_t num66;

        if ((double)num63 < sim->main_world_surface + 50.0)
            num65 = 20;
        for (num66 = cs_sub(num63, 5); num66 <= cs_add(num63, 5);
             num66 = cs_add(num66, 1)) {
            int32_t num67 = num62;
            int32_t num68 = num62;
            int flag3 = 0;
            size_t id;

            rc = tile_id_at(w, num67, num66, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id))
                flag3 = 1;
            else {
                while (!active_at(w, id)) {
                    num67 = cs_sub(num67, 1);
                    rc = tile_id_at(w, num67, num66, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!tr_tile_sets_main_tile_dungeon(
                            (int32_t)w->tile_type[id])
                        || num67 == 0) {
                        flag3 = 1;
                        break;
                    }
                }
                rc = tile_id_at(w, num68, num66, &id);
                if (rc != TR_WG_OK)
                    return rc;
                while (!active_at(w, id)) {
                    num68 = cs_add(num68, 1);
                    rc = tile_id_at(w, num68, num66, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!tr_tile_sets_main_tile_dungeon(
                            (int32_t)w->tile_type[id])
                        || num68 == cs_sub(max_x(sim), 1)) {
                        flag3 = 1;
                        break;
                    }
                }
            }
            if (flag3 || cs_sub(num68, num67) > num65)
                continue;
            {
                int flag4 = 1;
                int32_t num69 = cs_sub(num62, cs_add(num65 / 2, 2));
                int32_t num70 = cs_add(num62, cs_add(num65 / 2, 2));
                int32_t num71 = cs_sub(num66, 5);
                int32_t num72 = cs_add(num66, 5);
                int32_t num73;
                int32_t num75;

                for (num73 = num69; num73 <= num70; num73 = cs_add(num73, 1)) {
                    int32_t num74;

                    for (num74 = num71; num74 <= num72;
                         num74 = cs_add(num74, 1)) {
                        rc = tile_id_at(w, num73, num74, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (active_at(w, id)
                            && w->tile_type[id] == (uint16_t)TR_P32_PLATFORM) {
                            flag4 = 0;
                            break;
                        }
                    }
                    if (!flag4)
                        break;
                }
                for (num75 = cs_add(num66, 3); num75 >= cs_sub(num66, 5);
                     num75 = cs_sub(num75, 1)) {
                    rc = tile_id_at(w, num62, num75, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, id)) {
                        flag4 = 0;
                        break;
                    }
                }
                if (flag4) {
                    num64 = num66;
                    break;
                }
            }
        }
        if (num64 <= cs_sub(num63, 10) || num64 >= cs_add(num63, 10))
            continue;
        {
            int32_t num76 = num62;
            int32_t num77 = num64;
            int32_t num78 = cs_add(num62, 1);
            size_t id;

            for (;;) {
                rc = tile_id_at(w, num76, num77, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id))
                    break;
                rc = place_platform_tile(sim, num76, num77, wall);
                if (rc != TR_WG_OK)
                    return rc;
                num76 = cs_sub(num76, 1);
            }
            for (;;) {
                rc = tile_id_at(w, num78, num77, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id))
                    break;
                rc = place_platform_tile(sim, num78, num77, wall);
                if (rc != TR_WG_OK)
                    return rc;
                num78 = cs_add(num78, 1);
            }
        }
    }
    return TR_WG_OK;
}

/* MakeDungeon 23017-23073. */
static int make_dungeon_special_chests(tr_worldgen_sim_t *sim)
{
    int32_t num79;
    int32_t num80;
    int32_t count;
    int rc;

    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_dungeon_special_chest_count(sim, &count);
    if (rc != TR_WG_OK)
        return rc;
    num79 = count;
    for (num80 = 0; num80 < num79; num80 = cs_add(num80, 1)) {
        int flag5 = 0;
        int32_t spins = 0;

        while (!flag5) {
            int32_t num81;
            int32_t num82;
            int32_t surf;
            tr_worldgen_dungeon_chest_spec_t spec;
            size_t id;
            int placed = 0;

            spins = cs_add(spins, 1);
            if (spins > cs_mul(max_x(sim), 2000))
                return TR_WG_ERR_OVERFLOW;
            rc = next_range_or_throw(&sim->gen_rand, sim->d_min_x, sim->d_max_x,
                                     SITE_P32_CHEST_X, &num81);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32(sim->main_world_surface, &surf);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, surf, sim->d_max_y,
                                     SITE_P32_CHEST_Y, &num82);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(sim->world, num81, num82, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_wall_sets_main_wall_dungeon(
                    (int32_t)sim->world->wall_type[id])
                || active_at(sim->world, id))
                continue;
            rc = tr_worldgen_dungeon_special_chest_spec(sim, num80, &spec);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_add_buried_chest(
                sim, sim->chests, num81, num82, spec.contain, 0, spec.style, 0,
                spec.chest_tile_type, &placed);
            if (rc != TR_WG_OK)
                return rc;
            flag5 = placed;
        }
    }
    return TR_WG_OK;
}

/* INTEGRATE: replace with furniture place_tile_furniture types 13/49/50. */
static int place_on_table_1x1(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int32_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    size_t below;
    int flag = 0;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 1), &below);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, id) && nactive_at(w, below)
        && tr_tile_sets_main_tile_table((int32_t)w->tile_type[below]))
        flag = 1;
    if (flag) {
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)type;
        w->state[id].frame_x = tr_i32_to_i16(cs_mul(style, 18));
        w->state[id].frame_y = 0;
        if (type == TR_P32_BOOK) {
            int32_t n;

            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P32_BOOK_STYLE, &n);
            if (rc != TR_WG_OK)
                return rc;
            w->state[id].frame_x = tr_i32_to_i16(cs_mul(18, n));
        }
    }
    return tr_worldgen_pass_032_square_tile_frame(sim, x, y, 1);
}

static int place_table_item(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int32_t type, int32_t style)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (sim->gen && in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return TR_WG_OK;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (tr_tile_sets_resets_half_brick_placement_attempt(type)
        && (!active_at(w, id)
            || !tr_tile_sets_main_tile_frame_important(
                   (int32_t)w->tile_type[id]))) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    return place_on_table_1x1(sim, i, j, type, style);
}

static int unique_three_range(tr_rng_stream_t *rng, int32_t min_inclusive,
                              int32_t max_exclusive, uint32_t site0,
                              uint32_t site1, uint32_t site2, int32_t out[3])
{
    int rc;

    rc = next_range_or_throw(rng, min_inclusive, max_exclusive, site0, &out[0]);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(rng, min_inclusive, max_exclusive, site1, &out[1]);
    if (rc != TR_WG_OK)
        return rc;
    while (out[1] == out[0]) {
        rc = next_range_or_throw(rng, min_inclusive, max_exclusive, site1,
                                 &out[1]);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = next_range_or_throw(rng, min_inclusive, max_exclusive, site2, &out[2]);
    if (rc != TR_WG_OK)
        return rc;
    while (out[2] == out[0] || out[2] == out[1]) {
        rc = next_range_or_throw(rng, min_inclusive, max_exclusive, site2,
                                 &out[2]);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* MakeDungeon 23076-23192. */
static int make_dungeon_books(tr_worldgen_sim_t *sim, const int32_t room_wall[3])
{
    tr_world_t *w = sim->world;
    int32_t array2[3];
    int32_t num13;
    int32_t num14;
    int32_t num15;
    int32_t limit;
    int rc;

    rc = unique_three_range(&sim->gen_rand, 9, 13, SITE_P32_BOOK_A0,
                            SITE_P32_BOOK_A1, SITE_P32_BOOK_A2, array2);
    if (rc != TR_WG_OK)
        return rc;
    num13 = 0;
    num14 = 1000;
    num15 = 0;
    limit = max_x(sim) / 20;
    while (num15 < limit) {
        int32_t num83;
        int32_t num84;
        int flag6 = 1;
        size_t id;

        num13 = cs_add(num13, 1);
        rc = next_range_or_throw(&sim->gen_rand, sim->d_min_x, sim->d_max_x,
                                 SITE_P32_BOOK_X, &num83);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, sim->d_min_y, sim->d_max_y,
                                 SITE_P32_BOOK_Y, &num84);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num83, num84, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id])
            && !active_at(w, id)) {
            int32_t num85 = 1;
            int32_t dir;

            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P32_BOOK_DIR, &dir);
            if (rc != TR_WG_OK)
                return rc;
            if (dir == 0)
                num85 = -1;
            while (flag6 && !active_at(w, id)) {
                num83 = cs_sub(num83, num85);
                if (num83 < 5 || num83 > cs_sub(max_x(sim), 5))
                    flag6 = 0;
                else {
                    rc = tile_id_at(w, num83, num84, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (active_at(w, id)
                        && !tr_tile_sets_main_tile_dungeon(
                               (int32_t)w->tile_type[id]))
                        flag6 = 0;
                }
            }
            rc = tile_id_at(w, num83, num84, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (flag6 && active_at(w, id)
                && tr_tile_sets_main_tile_dungeon((int32_t)w->tile_type[id])) {
                size_t up;
                size_t dn;

                rc = tile_id_at(w, num83, cs_sub(num84, 1), &up);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num83, cs_add(num84, 1), &dn);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, up)
                    && tr_tile_sets_main_tile_dungeon((int32_t)w->tile_type[up])
                    && active_at(w, dn)
                    && tr_tile_sets_main_tile_dungeon(
                           (int32_t)w->tile_type[dn])) {
                    int32_t num86;

                    num83 = cs_add(num83, num85);
                    for (num86 = cs_sub(num83, 3); num86 <= cs_add(num83, 3);
                         num86 = cs_add(num86, 1)) {
                        int32_t num87;

                        for (num87 = cs_sub(num84, 3); num87 <= cs_add(num84, 3);
                             num87 = cs_add(num87, 1)) {
                            rc = tile_id_at(w, num86, num87, &id);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (active_at(w, id)
                                && w->tile_type[id]
                                       == (uint16_t)TR_P32_PLATFORM) {
                                flag6 = 0;
                                break;
                            }
                        }
                        if (!flag6)
                            break;
                    }
                    {
                        size_t a;
                        size_t b;
                        size_t c;
                        int empty3;

                        rc = tile_id_at(w, num83, cs_sub(num84, 1), &a);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, num83, cs_sub(num84, 2), &b);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tile_id_at(w, num83, cs_sub(num84, 3), &c);
                        if (rc != TR_WG_OK)
                            return rc;
                        empty3 = (!active_at(w, a)) & (!active_at(w, b))
                                 & (!active_at(w, c));
                        if (flag6 && empty3) {
                            int32_t num88 = num83;
                            int32_t num89 = num83;
                            int32_t fl;
                            int flag7 = 0;

                            for (;;) {
                                if (!(num88 > sim->d_min_x && num88 < sim->d_max_x))
                                    break;
                                rc = tile_id_at(w, num88, num84, &id);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = tile_id_at(w, num88, cs_sub(num84, 1), &a);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = tile_id_at(w, num88, cs_add(num84, 1), &b);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (active_at(w, id) || active_at(w, a)
                                    || active_at(w, b))
                                    break;
                                num88 = cs_add(num88, num85);
                            }
                            num88 = cs_abs_i32(cs_sub(num83, num88));
                            rc = next_max_or_throw(&sim->gen_rand, 2,
                                                   SITE_P32_BOOK_FLAG, &fl);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (fl == 0)
                                flag7 = 1;
                            if (num88 > 5) {
                                int32_t num90;

                                rc = next_range_or_throw(&sim->gen_rand, 1, 4,
                                                         SITE_P32_BOOK_LEN,
                                                         &num90);
                                if (rc != TR_WG_OK)
                                    return rc;
                                for (; num90 > 0; num90 = cs_sub(num90, 1)) {
                                    int32_t fy;

                                    rc = tile_id_at(w, num83, num84, &id);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    set_active(w, id, 1);
                                    clear_slope(w, id);
                                    w->tile_type[id] = (uint16_t)TR_P32_PLATFORM;
                                    if ((int32_t)w->wall_type[id] == room_wall[0])
                                        fy = cs_mul(18, array2[0]);
                                    else if ((int32_t)w->wall_type[id]
                                             == room_wall[1])
                                        fy = cs_mul(18, array2[1]);
                                    else
                                        fy = cs_mul(18, array2[2]);
                                    w->state[id].frame_y = tr_i32_to_i16(fy);
                                    rc = tile_frame_platform(sim, num83, num84);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    if (flag7) {
                                        int32_t rare;

                                        rc = place_table_item(sim, num83,
                                                              cs_sub(num84, 1),
                                                              TR_P32_BOOK, 0);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        rc = next_max_or_throw(
                                            &sim->gen_rand, 50,
                                            SITE_P32_BOOK_RARE, &rare);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        rc = tile_id_at(w, num83,
                                                        cs_sub(num84, 1), &a);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        if (rare == 0
                                            && (double)num84
                                                   > (sim->main_world_surface
                                                      + sim->main_rock_layer)
                                                         / 2.0
                                            && w->tile_type[a]
                                                   == (uint16_t)TR_P32_BOOK)
                                            w->state[a].frame_x = 90;
                                    }
                                    num83 = cs_add(num83, num85);
                                }
                                num13 = 0;
                                num15 = cs_add(num15, 1);
                                if (!flag7) {
                                    int32_t alt;

                                    rc = next_max_or_throw(&sim->gen_rand, 2,
                                                           SITE_P32_BOOK_ALT,
                                                           &alt);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    if (alt == 0) {
                                        int32_t num91 = 0;
                                        int32_t kind;
                                        int32_t fx;

                                        num83 = num89;
                                        num84 = cs_sub(num84, 1);
                                        rc = next_max_or_throw(
                                            &sim->gen_rand, 4,
                                            SITE_P32_BOOK_KIND, &kind);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        if (kind == 0)
                                            num91 = 1;
                                        switch (num91) {
                                        case 0:
                                            num91 = TR_P32_BOTTLE;
                                            break;
                                        case 1:
                                            num91 = TR_P32_CANDLE;
                                            break;
                                        default:
                                            break;
                                        }
                                        rc = place_table_item(sim, num83, num84,
                                                              num91, 0);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        rc = tile_id_at(w, num83, num84, &id);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        if (w->tile_type[id]
                                            == (uint16_t)TR_P32_BOTTLE) {
                                            rc = next_max_or_throw(
                                                &sim->gen_rand, 2,
                                                SITE_P32_BOOK_FX, &fx);
                                            if (rc != TR_WG_OK)
                                                return rc;
                                            if (fx == 0)
                                                w->state[id].frame_x = 18;
                                            else
                                                w->state[id].frame_x = 36;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        if (num13 > num14) {
            num13 = 0;
            num15 = cs_add(num15, 1);
        }
    }
    return TR_WG_OK;
}

/* MakeDungeon 23194-23253. */
static int make_dungeon_room_chests(tr_worldgen_sim_t *sim)
{
    int32_t num92 = 1;
    int32_t num93;
    int rc;

    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    for (num93 = 0; num93 < sim->num_d_rooms; num93 = cs_add(num93, 1)) {
        int32_t num94 = 0;

        while (num94 < 1000) {
            int32_t num95;
            int32_t i3;
            int32_t num96;
            int32_t contain = 0;
            int32_t style3 = 2;
            int32_t dx;
            int32_t dy;
            int placed = 0;
            double scaled;

            scaled = (double)sim->d_room_size[num93] * 0.4;
            rc = conv_i32(scaled, &num95);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, cs_sub(0, num95),
                                     cs_add(num95, 1), SITE_P32_ROOM_X, &dx);
            if (rc != TR_WG_OK)
                return rc;
            i3 = cs_add(sim->d_room_x[num93], dx);
            rc = next_range_or_throw(&sim->gen_rand, cs_sub(0, num95),
                                     cs_add(num95, 1), SITE_P32_ROOM_Y, &dy);
            if (rc != TR_WG_OK)
                return rc;
            num96 = cs_add(sim->d_room_y[num93], dy);
            rc = tr_worldgen_dungeon_room_chest_spec(
                sim, &num92, (double)num96, &contain, &style3);
            if (rc != TR_WG_OK)
                return rc;
            if (contain == 0) {
                int32_t skip;

                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P32_ROOM_SKIP,
                                       &skip);
                if (rc != TR_WG_OK)
                    return rc;
                if (skip == 0) {
                    num94 = 1000;
                    continue;
                }
            }
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, i3, num96,
                                              contain, 0, style3, 0, 0,
                                              &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (placed) {
                num94 = cs_add(num94, 1000);
                num92 = cs_add(num92, 1);
            }
            num94 = cs_add(num94, 1);
        }
    }
    return TR_WG_OK;
}

static void expand_dungeon_bounds(tr_worldgen_sim_t *sim)
{
    sim->d_min_x = cs_sub(sim->d_min_x, 25);
    sim->d_max_x = cs_add(sim->d_max_x, 25);
    sim->d_min_y = cs_sub(sim->d_min_y, 25);
    sim->d_max_y = cs_add(sim->d_max_y, 25);
    if (sim->d_min_x < 0)
        sim->d_min_x = 0;
    if (sim->d_max_x > max_x(sim))
        sim->d_max_x = max_x(sim);
    if (sim->d_min_y < 0)
        sim->d_min_y = 0;
    if (sim->d_max_y > max_y(sim))
        sim->d_max_y = max_y(sim);
}

static int pass_032_body(tr_worldgen_sim_t *sim,
                         tr_worldgen_dungeon_workspace_t *workspace,
                         tr_worldgen_dungeon_furniture_workspace_t *furniture)
{
    int32_t dungeon_location;
    int32_t num755;
    int32_t num756;
    int32_t num757;
    int32_t draw;
    int32_t mid;
    int flag47;
    int32_t num758;
    int solid;
    uint16_t brick;
    int32_t wall;
    int32_t room_wall[3];
    int rc;

    g_reframe_count = 0;
    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL || furniture == NULL)
        return TR_WG_ERR_INVAL;
    dungeon_location = sim->dungeon_location;
    rc = conv_i32((sim->main_world_surface + sim->main_rock_layer) / 2.0, &mid);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, -200, 200, SITE_P32_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num755 = cs_add(mid, draw);
    num756 = cs_add(mid, 200);
    num757 = num755;
    flag47 = 0;
    for (num758 = 0; num758 < 10; num758 = cs_add(num758, 1)) {
        solid = tr_worldgen_solid_tile(sim, dungeon_location,
                                       cs_add(num757, num758), 0);
        if (solid < 0)
            return solid;
        if (solid) {
            flag47 = 1;
            break;
        }
    }
    if (!flag47) {
        for (;;) {
            if (num757 >= num756)
                break;
            solid = tr_worldgen_solid_tile(sim, dungeon_location,
                                           cs_add(num757, 10), 0);
            if (solid < 0)
                return solid;
            if (solid)
                break;
            num757 = cs_add(num757, 1);
        }
    }
    /* WorldGen.cs 8790: drunk pins the entrance y to worldSurface+70. */
    if (sim->identity.drunk) {
        rc = conv_i32(sim->main_world_surface, &num757);
        if (rc != TR_WG_OK)
            return rc;
        num757 = cs_add(num757, 70);
    }
    rc = tr_worldgen_make_dungeon(sim, dungeon_location, num757, workspace);
    if (rc != TR_WG_OK)
        return rc;
    /* Old Man spawn already happened inside tr_worldgen_dungeon_ent
     * (dungeon.c, WorldGen.cs 25774): NewNPC runs once per DungeonEnt, and a
     * second place_old_man here drew Main.rand.Next(3) twice under
     * for_the_worthy (NPC.cs 65245). */
    rc = brick_wall_from_cracked(sim->cracked_type, &brick, &wall);
    if (rc != TR_WG_OK)
        return rc;
    room_walls_from_wall(wall, room_wall);
    fill_furniture(sim, furniture, brick, wall, room_wall);
    rc = make_dungeon_platforms(sim, wall);
    if (rc != TR_WG_OK)
        return rc;
    rc = make_dungeon_special_chests(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = make_dungeon_books(sim, room_wall);
    if (rc != TR_WG_OK)
        return rc;
    rc = make_dungeon_room_chests(sim);
    if (rc != TR_WG_OK)
        return rc;
    expand_dungeon_bounds(sim);
    {
        tr_worldgen_dungeon_old_man_t old_man = furniture->old_man;

        fill_furniture(sim, furniture, brick, wall, room_wall);
        furniture->old_man = old_man;
    }
    return tr_worldgen_dungeon_furniture_tail(sim, furniture);
}

int tr_worldgen_pass_032_dungeon_run(
    tr_worldgen_sim_t *sim, tr_worldgen_pass_032_workspace_t *workspace)
{
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    return pass_032_body(sim, &workspace->geometry, &workspace->furniture);
}

int tr_worldgen_pass_032_dungeon(tr_worldgen_sim_t *sim,
                                 tr_worldgen_dungeon_workspace_t *workspace)
{
    tr_worldgen_dungeon_furniture_workspace_t furniture;

    return pass_032_body(sim, workspace, &furniture);
}
