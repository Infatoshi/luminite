#include "terraria/worldgen_hellforge_helpers.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum { SITE_TF_FRAME_NUMBER = 5720 };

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

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_HELLFORGE || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void write_tile_frame(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                             int16_t fx, int16_t fy)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
}

/* TileID.Sets.ResetsHalfBrickPlacementAttempt default true. Type 77 is not
 * in the false list. WorldGen.cs 42988-42991. */
static void reset_half_brick_placement_attempt(tr_world_t *w, size_t id)
{
    if (active_at(w, id)
        && tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].frame_y = 0;
    w->state[id].frame_x = 0;
}

/*
 * INTEGRATE: replace with tr_worldgen_place_3x2 type 77.
 * WorldGen.cs 37033-37139 default branch (type != 26, not dresser, not
 * 14/style 25). Same six-cell write as type 26 without the boulder test.
 */
static int place_3x2_77(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        int32_t style)
{
    tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t num;
    int32_t mx;
    int32_t my;
    int flag2;
    int st;
    int16_t num2;

    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    /* WorldGen.cs 37035 bounds. */
    if (x < 5 || x > cs_sub(mx, 5) || y < 5 || y > cs_sub(my, 5))
        return TR_WG_OK;

    flag2 = 1;
    num = cs_sub(y, 1);
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = num; j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag2 = 0;
        }
        if (!in_array(w, i, cs_add(y, 1)))
            return TR_WG_ERR_RANGE;
        /* WorldGen.cs 37064-37069 default: SolidTile2, no boulder test. */
        st = tr_worldgen_solid_tile2(sim, i, cs_add(y, 1));
        if (st < 0)
            return st;
        if (!st)
            flag2 = 0;
    }

    if (!flag2)
        return TR_WG_OK;

    num2 = tr_i32_to_i16(cs_mul(54, style));
    if (!in_array(w, cs_sub(x, 1), cs_sub(y, 1))
        || !in_array(w, x, cs_sub(y, 1))
        || !in_array(w, cs_add(x, 1), cs_sub(y, 1))
        || !in_array(w, cs_sub(x, 1), y)
        || !in_array(w, x, y)
        || !in_array(w, cs_add(x, 1), y))
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 37114-37137 two-row write. flag is false for type 77. */
    write_tile_frame(w, cs_sub(x, 1), cs_sub(y, 1), (uint16_t)TR_TILE_HELLFORGE,
                     num2, 0);
    write_tile_frame(w, x, cs_sub(y, 1), (uint16_t)TR_TILE_HELLFORGE,
                     tr_i32_to_i16(cs_add((int32_t)num2, 18)), 0);
    write_tile_frame(w, cs_add(x, 1), cs_sub(y, 1), (uint16_t)TR_TILE_HELLFORGE,
                     tr_i32_to_i16(cs_add((int32_t)num2, 36)), 0);
    write_tile_frame(w, cs_sub(x, 1), y, (uint16_t)TR_TILE_HELLFORGE, num2, 18);
    write_tile_frame(w, x, y, (uint16_t)TR_TILE_HELLFORGE,
                     tr_i32_to_i16(cs_add((int32_t)num2, 18)), 18);
    write_tile_frame(w, cs_add(x, 1), y, (uint16_t)TR_TILE_HELLFORGE,
                     tr_i32_to_i16(cs_add((int32_t)num2, 36)), 18);
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with tr_worldgen_check_3x2 type 77.
 * WorldGen.cs 34331-34508 default SolidTileAllowBottomSlope path. Destroy
 * (flag true) is fail-closed: a fresh Place3x2 that passed SolidTile2 should
 * not trip it. worldgen_tile_core.c Check3x2 currently owns type 187 only.
 */
static int check_3x2_77(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t num2 = 36;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6 = 0;
    int32_t num7;
    int32_t num8;
    int32_t k;
    int32_t l;
    int flag = 0;
    int allow;

    if (sim->destroy_object)
        return TR_WG_OK;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;

    id = tr_tile_id(w, i, j);
    num = j;
    num3 = (int32_t)w->state[id].frame_y / num2;
    num4 = (int32_t)w->state[id].frame_y % num2;
    num = cs_sub(num, num4 / 18);
    num5 = (int32_t)w->state[id].frame_x / 18;
    while (num5 > 2) {
        num5 = cs_sub(num5, 3);
        num6 = cs_add(num6, 1);
    }
    num5 = cs_sub(i, num5);
    num7 = cs_mul(num6, 54);
    num8 = cs_add(num, 2);

    for (k = num5; k < cs_add(num5, 3); k = cs_add(k, 1)) {
        for (l = num; l < num8; l = cs_add(l, 1)) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id)
                || (int32_t)w->tile_type[id] != TR_TILE_HELLFORGE
                || w->state[id].frame_x
                       != tr_i32_to_i16(cs_add(cs_mul(cs_sub(k, num5), 18),
                                               num7))
                || w->state[id].frame_y
                       != tr_i32_to_i16(cs_add(cs_mul(cs_sub(l, num), 18),
                                               cs_mul(num3, 36))))
                flag = 1;
        }
        /* WorldGen.cs 34469-34470: type 77 is not 187, so SolidTileAllowBottomSlope. */
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8);
        if (allow < 0)
            return TR_WG_CS_EXCEPTION;
        if (!allow)
            flag = 1;
    }

    if (!flag)
        return TR_WG_OK;
    /* INTEGRATE: Check3x2 destroyObject + KillTile 34510-35045. */
    return TR_WG_ERR_UNIMPLEMENTED;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n << TR_STATE_FRAME_NUMBER_SHIFT)
        & TR_STATE_FRAME_NUMBER_MASK;
}

static int is_platform(int32_t type)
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

static void merge_lookfor_brick(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_worldgen_tbl_brick(*v))
        *v = my_type;
}

static void merge_eight_brick(int32_t my_type, int32_t *up, int32_t *down,
                              int32_t *left, int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_lookfor_brick(my_type, up);
    merge_lookfor_brick(my_type, down);
    merge_lookfor_brick(my_type, left);
    merge_lookfor_brick(my_type, right);
    merge_lookfor_brick(my_type, up_left);
    merge_lookfor_brick(my_type, up_right);
    merge_lookfor_brick(my_type, down_left);
    merge_lookfor_brick(my_type, down_right);
}

static void merge_lookfor_tile_merge(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_tile_merges(my_type, *v))
        *v = my_type;
}

static void merge_eight_tile_merge(int32_t my_type, int32_t *up, int32_t *down,
                                   int32_t *left, int32_t *right,
                                   int32_t *up_left, int32_t *up_right,
                                   int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_tile_merge(my_type, up);
    merge_lookfor_tile_merge(my_type, down);
    merge_lookfor_tile_merge(my_type, left);
    merge_lookfor_tile_merge(my_type, right);
    merge_lookfor_tile_merge(my_type, up_left);
    merge_lookfor_tile_merge(my_type, up_right);
    merge_lookfor_tile_merge(my_type, down_left);
    merge_lookfor_tile_merge(my_type, down_right);
}

static void merge_weird_nonsolid(const tr_worldgen_sim_t *sim, int32_t my_type,
                                 int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my_type)
        return;
    solid = tr_worldgen_tile_solid(sim, *v);
    if (solid < 0) {
        if (sim->tile_solid == NULL)
            solid = tr_worldgen_tbl_solid(*v);
        else
            return;
    }
    if (!solid)
        *v = -1;
}

static void merge_weird_eight(const tr_worldgen_sim_t *sim, int32_t my_type,
                              int32_t *up, int32_t *down, int32_t *left,
                              int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird_nonsolid(sim, my_type, up);
    merge_weird_nonsolid(sim, my_type, down);
    merge_weird_nonsolid(sim, my_type, left);
    merge_weird_nonsolid(sim, my_type, right);
    merge_weird_nonsolid(sim, my_type, up_left);
    merge_weird_nonsolid(sim, my_type, up_right);
    merge_weird_nonsolid(sim, my_type, down_left);
    merge_weird_nonsolid(sim, my_type, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}

static void generic_frames(int32_t num, int32_t n, int32_t up, int32_t down,
                           int32_t left, int32_t right, int32_t *rx,
                           int32_t *ry)
{
    if (up == num && down == num && left == num && right == num)
        var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    else if (up != num && down == num && left == num && right == num)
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

static int neighbor_type(const tr_world_t *w, int32_t x, int32_t y, int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id)) {
        *out = -1;
        return TR_WG_OK;
    }
    type = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(type))
        type = 1;
    *out = type;
    return TR_WG_OK;
}

static int32_t slope_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return slope_at(w, tr_tile_id(w, x, y));
}

static int half_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return half_at(w, tr_tile_id(w, x, y));
}

static int invis_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return (w->visibility[tr_tile_id(w, x, y)] & TR_VIS_TILE_INVISIBLE) != 0;
}

static int is_platform_ok(int32_t type)
{
    return is_platform(type);
}

/*
 * INTEGRATE: add 57, 75, 76 (and other ChecksForMerge bricks this pass
 * SquareTileFrame-neighbors) to is_supported_frame_center. Mirrors
 * TileFrame generic merge: brick merge, TileMerge, weird non-solid,
 * drop-non-self, generic_frames. WorldGen.cs 60252+.
 */
static int frame_merge_brick(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int reset_frame, int32_t num)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t up, down, left, right, up_left, up_right, down_left, down_right;
    int32_t sl;
    int32_t n;
    int32_t rx = -1;
    int32_t ry = -1;
    int center_invis;
    int rc;

    id = tr_tile_id(w, i, j);
    rc = neighbor_type(w, i, cs_sub(j, 1), &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i, cs_add(j, 1), &down);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), j, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), j, &right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), cs_sub(j, 1), &up_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), cs_sub(j, 1), &up_right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), cs_add(j, 1), &down_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), cs_add(j, 1), &down_right);
    if (rc != TR_WG_OK)
        return rc;

    sl = slope_xy(w, cs_sub(i, 1), j);
    if (sl == 1 || sl == 3)
        left = -1;
    sl = slope_xy(w, cs_add(i, 1), j);
    if (sl == 2 || sl == 4)
        right = -1;
    sl = slope_xy(w, i, cs_sub(j, 1));
    if (sl == 3 || sl == 4)
        up = -1;
    sl = slope_xy(w, i, cs_add(j, 1));
    if (sl == 1 || sl == 2)
        down = -1;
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
    if ((sl == 1 || sl == 2) && down > -1 && !is_platform_ok(down))
        down = num;
    if (up > -1 && (slope_xy(w, i, cs_sub(j, 1)) == 1
                    || slope_xy(w, i, cs_sub(j, 1)) == 2)
        && !is_platform_ok(up))
        up = num;
    if ((sl == 3 || sl == 4) && up > -1 && !is_platform_ok(up))
        up = num;
    if (down > -1 && (slope_xy(w, i, cs_add(j, 1)) == 3
                      || slope_xy(w, i, cs_add(j, 1)) == 4)
        && !is_platform_ok(down))
        down = num;
    if (half_xy(w, i, cs_sub(j, 1)) && up > -1 && !is_platform_ok(up))
        up = num;
    if (half_xy(w, cs_sub(i, 1), j) && left > -1) {
        if (half_at(w, id))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] != num)
            left = -1;
    }
    if (half_xy(w, cs_add(i, 1), j) && right > -1) {
        if (half_at(w, id))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] != num)
            right = -1;
    }
    if (half_at(w, id)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (half_xy(w, i, cs_add(j, 1)))
        down = -1;

    if (tr_worldgen_tbl_brick(num) && num != 60 && num != 70 && num != 661
        && num != 662 && num != 633)
        merge_eight_brick(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);
    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);

    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_TF_FRAME_NUMBER);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }

    center_invis = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    if (up > -1 && invis_xy(w, i, cs_sub(j, 1)) != center_invis)
        up = -1;
    if (down > -1 && invis_xy(w, i, cs_add(j, 1)) != center_invis)
        down = -1;
    if (left > -1 && invis_xy(w, cs_sub(i, 1), j) != center_invis)
        left = -1;
    if (right > -1 && invis_xy(w, cs_add(i, 1), j) != center_invis)
        right = -1;
    if (up_left > -1 && invis_xy(w, cs_sub(i, 1), cs_sub(j, 1)) != center_invis)
        up_left = -1;
    if (up_right > -1 && invis_xy(w, cs_add(i, 1), cs_sub(j, 1)) != center_invis)
        up_right = -1;
    if (down_left > -1 && invis_xy(w, cs_sub(i, 1), cs_add(j, 1)) != center_invis)
        down_left = -1;
    if (down_right > -1
        && invis_xy(w, cs_add(i, 1), cs_add(j, 1)) != center_invis)
        down_right = -1;

    merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left, &up_right,
                      &down_left, &down_right);
    drop_non_num(num, &up);
    drop_non_num(num, &down);
    drop_non_num(num, &left);
    drop_non_num(num, &right);
    generic_frames(num, n, up, down, left, right, &rx, &ry);
    (void)up_left;
    (void)up_right;
    (void)down_left;
    (void)down_right;
    if (rx < 0 || ry < 0) {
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
    return TR_WG_OK;
}

static int frame_one(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                     int reset_frame)
{
    tr_world_t *w;
    int rc;
    int32_t type;

    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc != TR_WG_ERR_UNIMPLEMENTED)
        return rc;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    if (!active_at(w, tr_tile_id(w, i, j)))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[tr_tile_id(w, i, j)];
    if (type == TR_TILE_HELLFORGE) {
        rc = check_3x2_77(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            return TR_WG_OK;
        return rc;
    }
    if (tr_worldgen_tbl_frame_important(type))
        return TR_WG_OK;
    rc = frame_merge_brick(sim, i, j, reset_frame, type);
    if (rc == TR_WG_CS_EXCEPTION)
        return TR_WG_OK;
    return rc;
}

/* WorldGen.cs 59379-59390. */
static int square_tile_frame_77(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                int reset_frame)
{
    int rc;

    rc = frame_one(sim, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, cs_sub(i, 1), j, 0);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, i, cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, i, cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_one(sim, cs_add(i, 1), j, 0);
    if (rc < 0)
        return rc;
    return frame_one(sim, cs_add(i, 1), cs_add(j, 1), 0);
}

int tr_worldgen_place_tile_77(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int rc;
    int solid_num;
    int result = 0;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    num = TR_TILE_HELLFORGE;
    /* WorldGen.cs 42860-42861. */
    if (sim->gen && in_array(w, i, j)
        && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return 0;
    /* WorldGen.cs 42869. Out of bounds is false, not a throw. */
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return 0;
    if (!in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);

    /* WorldGen.cs 42884: forced false. Type 77 is not tileSolid, so
     * Collision.EmptyTile 960-977 is not required. */
    solid_num = tr_worldgen_tile_solid(sim, num);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(num);
    if (solid_num) {
        if (active_at(w, id))
            return 0;
    }

    /* WorldGen.cs 42960-42986: type 77 is not in the liquid reject list. */
    reset_half_brick_placement_attempt(w, id);

    rc = place_3x2_77(sim, i, j, 0);
    if (rc < 0)
        return rc;
    /* WorldGen.cs 43459-43460. */
    rc = square_tile_frame_77(sim, i, j, 1);
    if (rc < 0)
        return rc;

    /* WorldGen.cs 43617-43622. Type 77 is not BlocksWaterDrawingBehindSelf. */
    if (active_at(w, id)) {
        rc = square_tile_frame_77(sim, i, j, 1);
        if (rc < 0)
            return rc;
        result = 1;
    }
    return result;
}
