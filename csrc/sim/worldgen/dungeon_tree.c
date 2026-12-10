#include "terraria/worldgen_dungeon_tree.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_DT_SPIKE = 48,
    TR_DT_PAINT = 28,
    SITE_DT_TRUNK_L = 16768,
    SITE_DT_TRUNK_R = 16769,
    SITE_DT_WIDE = 16770,
    SITE_DT_WIDE_DIR = 16771,
    SITE_DT_LEAN = 16782,
    SITE_DT_LEAN_DIR = 16783,
    SITE_DT_LEAN_H = 16785,
    SITE_DT_LEAN_RESET = 16790,
    SITE_DT_LEAN_Y = 16792,
    SITE_DT_LEAN_FLIP = 16793,
    SITE_DT_LEAN_IN = 16800,
    SITE_DT_ARM_LEN = 16837,
    SITE_DT_ARM_TWIG = 16842,
    SITE_DT_ARM_KINK = 16850,
    SITE_DT_ARM_KINK_DIR = 16851,
    SITE_DT_ARM_TWIG2 = 16858,
    SITE_DT_ARM_TWIG_H = 16859,
    SITE_DT_ARM_TWIG_DIR = 16860,
    SITE_DT_CROWN_LEN = 16901,
    SITE_DT_CROWN_SIDE = 16915,
    SITE_DT_CROWN_SIDE_LEN = 16920,
    SITE_DT_CROWN_COOL = 16922,
    SITE_DT_CROWN_DIP = 16942,
    SITE_DT_CROWN_DIP_DIR = 16943,
    SITE_DT_CROWN_TWIG = 16953,
    SITE_DT_CROWN_TWIG_H = 16954,
    SITE_DT_CROWN_TWIG_DIR = 16957,
    SITE_DT_CROWN_TWIG_JX = 16966,
    SITE_DT_CROWN_TWIG_JY = 16967,
    SITE_DT_CROWN_WOBBLE = 16977,
    SITE_DT_CROWN_WOBBLE_DIR = 16978,
    SITE_DT_ROOT_H = 16990,
    SITE_DT_ROOT_N = 17004,
    SITE_DT_ROOT_LEN = 17016,
    SITE_DT_ROOT_TURN = 17040,
    SITE_DT_ROOT_DX = 17041,
    SITE_DT_ROOT_DY = 17043,
    SITE_DT_BLOB_R = 17051,
    SITE_DT_BLOB_LEAF = 17054,
    SITE_DT_BLOB_OVAL = 17060,
    SITE_DT_PASS_TURN_H = 17280,
    SITE_DT_PASS_TURN = 17342
};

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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_slope0(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
}

static void set_paint28(tr_world_t *w, size_t id)
{
    w->state[id].bits = (w->state[id].bits & ~TR_STATE_TILE_COLOR_MASK)
        | ((uint32_t)TR_DT_PAINT << TR_STATE_TILE_COLOR_SHIFT);
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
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

static int wall_dungeon(uint16_t wall)
{
    return tr_wall_sets_main_wall_dungeon((int32_t)wall);
}

/* WorldGen.cs 16823-16829 / 16845-16849: type 191, active, half false,
 * optional slope(0) and color(28). */
static int set_wood(tr_world_t *w, int32_t x, int32_t y, int slope0,
                    int paint)
{
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
    set_active(w, id, 1);
    set_half(w, id, 0);
    if (slope0)
        set_slope0(w, id);
    if (paint)
        set_paint28(w, id);
    return TR_WG_OK;
}

static int set_leaf(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    w->tile_type[id] = (uint16_t)TR_TILE_LEAF_BLOCK;
    set_active(w, id, 1);
    set_half(w, id, 0);
    set_paint28(w, id);
    return TR_WG_OK;
}

static int place_tile_call(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type, int32_t style)
{
    int rc;

    rc = tr_worldgen_place_tile(sim, i, j, type, true, false, -1, style);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 17294 / 17426: current 19/15/304/21/10, above 15/304/21/10,
 * below 10 only. */
static int skip_carve_furniture(uint16_t cur, uint16_t above, uint16_t below)
{
    if (cur == 19u || cur == 15u || cur == 304u || cur == 21u || cur == 10u)
        return 1;
    if (above == 15u || above == 304u || above == 21u || above == 10u)
        return 1;
    if (below == 10u)
        return 1;
    return 0;
}

static int blob_push(tr_worldgen_living_tree_workspace_t *ws, int32_t x,
                     int32_t y, int leaf, int32_t *num2)
{
    if (*num2 >= TR_WG_LIVING_TREE_BLOB_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->blob_x[*num2] = x;
    ws->blob_y[*num2] = y;
    ws->blob_leaf[*num2] = leaf ? 1u : 0u;
    *num2 = cs_add(*num2, 1);
    return TR_WG_OK;
}

/* WorldGen.cs 17271-17388 GrowDungeonTree_MakePassage. */
int tr_worldgen_dungeon_tree_make_passage(tr_worldgen_sim_t *sim, int32_t j,
                                          int32_t width, int32_t *minl,
                                          int32_t *minr, int no_secret_room)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3 = 5;
    int32_t num4;
    int32_t num5 = 0;
    int flag = 1;
    int32_t discard;
    int rc;

    (void)no_secret_room;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (minl == NULL || minr == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    num = *minl;
    num2 = *minr;
    num4 = cs_sub(j, 6);
    rc = next_range_or_throw(&sim->gen_rand, 5, 16, SITE_DT_PASS_TURN_H,
                             &discard);
    if (rc != TR_WG_OK)
        return rc;
    while (1) {
        int32_t num6;
        int32_t num7 = 1;
        int32_t i;

        num4 = cs_add(num4, 1);
        if (num4 > cs_sub(sim->dungeon_y, 5))
            break;
        num6 = (*minl + *minr) / 2;
        if (num4 > j && width <= 4)
            num7 = cs_add(num7, 1);
        for (i = cs_sub(*minl, num7); i <= cs_add(*minr, num7);
             i = cs_add(i, 1)) {
            size_t id;

            if (!in_array(w, i, num4) || !in_array(w, cs_sub(i, 1), num4)
                || !in_array(w, cs_add(i, 1), num4)
                || !in_array(w, i, cs_sub(num4, 1))
                || !in_array(w, i, cs_add(num4, 1)))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, i, num4);
            if (i > cs_sub(num6, 2) && i <= cs_add(num6, 1)) {
                if (num4 > cs_sub(j, 4)) {
                    if (!skip_carve_furniture(
                            w->tile_type[id],
                            w->tile_type[tr_tile_id(w, i, cs_sub(num4, 1))],
                            w->tile_type[tr_tile_id(w, i, cs_add(num4, 1))]))
                        set_active(w, id, 0);
                    if (!wall_dungeon(w->wall_type[id]))
                        w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
                    if (!wall_dungeon(
                            w->wall_type[tr_tile_id(w, cs_sub(i, 1), num4)])
                        && (w->wall_type[tr_tile_id(w, cs_sub(i, 1), num4)] > 0
                            || (double)num4 >= sim->main_world_surface))
                        w->wall_type[tr_tile_id(w, cs_sub(i, 1), num4)]
                            = (uint16_t)TR_WALL_LIVING_WOOD;
                    if (!wall_dungeon(
                            w->wall_type[tr_tile_id(w, cs_add(i, 1), num4)])
                        && (w->wall_type[tr_tile_id(w, cs_add(i, 1), num4)] > 0
                            || (double)num4 >= sim->main_world_surface))
                        w->wall_type[tr_tile_id(w, cs_add(i, 1), num4)]
                            = (uint16_t)TR_WALL_LIVING_WOOD;
                    if (num4 == j && i > cs_sub(num6, 2)
                        && i <= cs_add(num6, 1)) {
                        set_active(w, tr_tile_id(w, i, cs_add(num4, 1)), 0);
                        rc = place_tile_call(sim, i, cs_add(num4, 1), 19, 23);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            } else {
                if (w->tile_type[id] != 15u && w->tile_type[id] != 304u
                    && w->tile_type[id] != 21u && w->tile_type[id] != 10u
                    && w->tile_type[tr_tile_id(w, cs_sub(i, 1), num4)] != 10u
                    && w->tile_type[tr_tile_id(w, cs_add(i, 1), num4)] != 10u) {
                    if (!wall_dungeon(w->wall_type[id])) {
                        w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
                        set_active(w, id, 1);
                        set_half(w, id, 0);
                    }
                    if (w->tile_type[tr_tile_id(w, cs_sub(i, 1), num4)] == 40u)
                        w->tile_type[tr_tile_id(w, cs_sub(i, 1), num4)] = 0;
                    if (w->tile_type[tr_tile_id(w, cs_add(i, 1), num4)] == 40u)
                        w->tile_type[tr_tile_id(w, cs_add(i, 1), num4)] = 0;
                }
                if (num4 <= j && num4 > cs_sub(j, 4) && i > cs_sub(*minl, num7)
                    && i <= cs_sub(cs_add(*minr, num7), 1))
                    w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
            }
            if (!sim->gen) {
                rc = tr_worldgen_square_tile_frame(sim, i, num4, 1);
                if (rc < 0)
                    return rc;
                rc = tr_worldgen_square_wall_frame(sim, i, num4, true);
                if (rc < 0)
                    return rc;
            }
        }
        num5 = cs_add(num5, 1);
        if (num5 < 6)
            continue;
        num5 = 0;
        {
            int32_t num8;
            int32_t num9 = 23;
            int32_t k;
            int solid_l;
            int solid_r;

            num8 = tr_rng_next_max(&sim->gen_rand, 3, SITE_DT_PASS_TURN);
            if (num8 == 0)
                num8 = -1;
            if (flag)
                num8 = 2;
            if (!in_array(w, cs_sub(*minl, num3), num4)
                || !in_array(w, cs_add(*minr, num3), num4))
                return TR_WG_CS_EXCEPTION;
            if (num8 == -1
                && w->wall_type[tr_tile_id(w, cs_sub(*minl, num3), num4)]
                    == (uint16_t)TR_WALL_LIVING_WOOD)
                num8 = 1;
            else if (num8 == 1
                     && w->wall_type[tr_tile_id(w, cs_add(*minr, num3), num4)]
                         == (uint16_t)TR_WALL_LIVING_WOOD)
                num8 = -1;
            if (num8 == 2) {
                flag = 0;
                if (!in_array(w, *minl, cs_add(num4, 1))
                    || !in_array(w, cs_add(*minl, 1), cs_add(num4, 1))
                    || !in_array(w, cs_add(*minl, 2), cs_add(num4, 1))
                    || !in_array(w, cs_add(*minr, 1), cs_add(num4, 1)))
                    return TR_WG_CS_EXCEPTION;
                if (wall_dungeon(
                        w->wall_type[tr_tile_id(w, *minl, cs_add(num4, 1))])
                    || wall_dungeon(w->wall_type[tr_tile_id(
                        w, cs_add(*minl, 1), cs_add(num4, 1))])
                    || wall_dungeon(w->wall_type[tr_tile_id(
                        w, cs_add(*minl, 2), cs_add(num4, 1))]))
                    num9 = 12;
                solid_l = tr_worldgen_solid_tile(sim, cs_sub(*minl, 1),
                                                 cs_add(num4, 1), 0);
                if (solid_l < 0)
                    return TR_WG_ERR_INVAL;
                solid_r = tr_worldgen_solid_tile(sim, cs_add(*minr, 1),
                                                 cs_add(num4, 1), 0);
                if (solid_r < 0)
                    return TR_WG_ERR_INVAL;
                if (!solid_l && !solid_r && num9 == 12)
                    continue;
                for (k = *minl; k <= *minr; k = cs_add(k, 1)) {
                    if (k > cs_sub(num6, 2) && k <= cs_add(num6, 1)) {
                        size_t pid;

                        if (!in_array(w, k, cs_add(num4, 1)))
                            return TR_WG_CS_EXCEPTION;
                        pid = tr_tile_id(w, k, cs_add(num4, 1));
                        set_active(w, pid, 0);
                        set_half(w, pid, 0);
                        set_slope0(w, pid);
                        rc = place_tile_call(sim, k, cs_add(num4, 1), 19, num9);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            } else {
                *minl = cs_add(*minl, num8);
                *minr = cs_add(*minr, num8);
            }
        }
    }
    *minl = num;
    *minr = num2;
    {
        int32_t l;
        int32_t m;

        for (l = *minl; l <= *minr; l = cs_add(l, 1)) {
            for (m = cs_sub(j, 3); m <= j; m = cs_add(m, 1)) {
                size_t id;

                if (!in_array(w, l, m))
                    return TR_WG_CS_EXCEPTION;
                id = tr_tile_id(w, l, m);
                set_active(w, id, 0);
                if (!wall_dungeon(w->wall_type[id]))
                    w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 16756-17088 GrowDungeonTree. */
int tr_worldgen_dungeon_tree(tr_worldgen_sim_t *sim,
                             tr_worldgen_living_tree_workspace_t *ws,
                             int32_t i, int32_t j, int patch)
{
    tr_world_t *w;
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t minl;
    int32_t minr;
    int flag = 1;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t k;
    int32_t l;
    int32_t num16;
    int32_t num17;
    int32_t num18;
    int32_t num19 = 0;
    int32_t num20 = 0;
    int32_t num30;
    int32_t num37;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    memset(ws, 0, sizeof(*ws));
    rc = next_range_or_throw(&sim->gen_rand, 2, 3, SITE_DT_TRUNK_L, &num3);
    if (rc != TR_WG_OK)
        return rc;
    num3 = cs_sub(i, num3);
    rc = next_range_or_throw(&sim->gen_rand, 2, 3, SITE_DT_TRUNK_R, &num4);
    if (rc != TR_WG_OK)
        return rc;
    num4 = cs_add(i, num4);
    if (tr_rng_next_max(&sim->gen_rand, 5, SITE_DT_WIDE) == 0) {
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_WIDE_DIR) == 0)
            num3 = cs_sub(num3, 1);
        else
            num4 = cs_add(num4, 1);
    }
    num5 = cs_sub(num4, num3);
    num6 = num3;
    num7 = num4;
    minl = num3;
    minr = num4;
    rc = next_range_or_throw(&sim->gen_rand, -8, -4, SITE_DT_LEAN, &num8);
    if (rc != TR_WG_OK)
        return rc;
    num9 = tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_LEAN_DIR);
    num10 = j;
    rc = next_range_or_throw(&sim->gen_rand, 5, 15, SITE_DT_LEAN_H, &num11);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL || sim->tile_solid_len <= TR_DT_SPIKE)
        return TR_WG_ERR_INVAL;
    sim->tile_solid[TR_DT_SPIKE] = 0;
    while (flag) {
        num8 = cs_add(num8, 1);
        if (num8 > num11) {
            rc = next_range_or_throw(&sim->gen_rand, 5, 15, SITE_DT_LEAN_RESET,
                                     &num11);
            if (rc != TR_WG_OK)
                return rc;
            num8 = 0;
            if (num >= TR_WG_LIVING_TREE_BRANCH_CAP)
                return TR_WG_ERR_OVERFLOW;
            ws->branch_y[num] = cs_add(
                num10, tr_rng_next_max(&sim->gen_rand, 5, SITE_DT_LEAN_Y));
            if (tr_rng_next_max(&sim->gen_rand, 5, SITE_DT_LEAN_FLIP) == 0)
                num9 = (num9 == 0) ? 1 : 0;
            if (num9 == 0) {
                ws->branch_dir[num] = -1;
                ws->branch_x[num] = num3;
                ws->branch_w[num] = cs_sub(num4, num3);
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_LEAN_IN) == 0)
                    num3 = cs_add(num3, 1);
                num6 = cs_add(num6, 1);
                num9 = 1;
            } else {
                ws->branch_dir[num] = 1;
                ws->branch_x[num] = num4;
                ws->branch_w[num] = cs_sub(num4, num3);
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_LEAN_IN) == 0)
                    num4 = cs_sub(num4, 1);
                num7 = cs_sub(num7, 1);
                num9 = 0;
            }
            if (num6 == num7)
                flag = 0;
            num = cs_add(num, 1);
        }
        for (k = num3; k <= num4; k = cs_add(k, 1)) {
            rc = set_wood(w, k, num10, 1, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
        num10 = cs_sub(num10, 1);
    }
    for (l = 0; l < cs_sub(num, 1); l = cs_add(l, 1)) {
        int32_t num12 = cs_add(ws->branch_x[l], ws->branch_dir[l]);
        int32_t num13 = ws->branch_y[l];
        int32_t num14;
        int32_t num15;
        int32_t scale;

        rc = next_range_or_throw(&sim->gen_rand, 20, 30, SITE_DT_ARM_LEN,
                                 &scale);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32((double)ws->branch_w[l] * (1.0 + (double)scale * 0.1),
                      &num14);
        if (rc != TR_WG_OK)
            return rc;
        rc = set_wood(w, num12, cs_add(num13, 1), 0, 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, 3, 5, SITE_DT_ARM_TWIG, &num15);
        if (rc != TR_WG_OK)
            return rc;
        while (num14 > 0) {
            num14 = cs_sub(num14, 1);
            rc = set_wood(w, num12, num13, 1, 1);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_rng_next_max(&sim->gen_rand, 10, SITE_DT_ARM_KINK) == 0)
                num13 = (tr_rng_next_max(&sim->gen_rand, 2,
                                         SITE_DT_ARM_KINK_DIR)
                         != 0)
                    ? cs_add(num13, 1)
                    : cs_sub(num13, 1);
            else
                num12 = cs_add(num12, ws->branch_dir[l]);
            if (num15 > 0) {
                num15 = cs_sub(num15, 1);
            } else if (tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_ARM_TWIG2)
                       == 0) {
                rc = next_range_or_throw(&sim->gen_rand, 2, 5,
                                         SITE_DT_ARM_TWIG_H, &num15);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_ARM_TWIG_DIR)
                    == 0) {
                    rc = set_wood(w, num12, num13, 1, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = set_wood(w, num12, cs_sub(num13, 1), 0, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, num12, num13, 0, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    rc = set_wood(w, num12, num13, 1, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = set_wood(w, num12, cs_add(num13, 1), 0, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, num12, num13, 0, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            if (num14 == 0) {
                rc = blob_push(ws, num12, num13, 0, &num2);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    num16 = (num3 + num4) / 2;
    num17 = num10;
    rc = next_range_or_throw(&sim->gen_rand, cs_mul(num5, 3), cs_mul(num5, 5),
                             SITE_DT_CROWN_LEN, &num18);
    if (rc != TR_WG_OK)
        return rc;
    while (num18 > 0) {
        int32_t m;

        rc = set_wood(w, num16, num17, 0, 1);
        if (rc != TR_WG_OK)
            return rc;
        if (num19 > 0)
            num19 = cs_sub(num19, 1);
        if (num20 > 0)
            num20 = cs_sub(num20, 1);
        for (m = -1; m < 2; m = cs_add(m, 1)) {
            int32_t num21;
            int32_t num22;
            int32_t num23;
            int32_t num24;

            if (m == 0
                || ((m >= 0 || num19 != 0) && (m <= 0 || num20 != 0))
                || tr_rng_next_max(&sim->gen_rand, 2, SITE_DT_CROWN_SIDE) != 0)
                continue;
            num21 = num16;
            num22 = num17;
            rc = next_range_or_throw(&sim->gen_rand, num5, cs_mul(num5, 3),
                                     SITE_DT_CROWN_SIDE_LEN, &num23);
            if (rc != TR_WG_OK)
                return rc;
            if (m < 0) {
                rc = next_range_or_throw(&sim->gen_rand, 3, 5,
                                         SITE_DT_CROWN_COOL, &num19);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (m > 0) {
                rc = next_range_or_throw(&sim->gen_rand, 3, 5,
                                         SITE_DT_CROWN_COOL, &num20);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num24 = 0;
            while (num23 > 0) {
                num23 = cs_sub(num23, 1);
                num21 = cs_add(num21, m);
                rc = set_wood(w, num21, num22, 0, 1);
                if (rc != TR_WG_OK)
                    return rc;
                if (num23 == 0) {
                    rc = blob_push(ws, num21, num22, 1, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->gen_rand, 5, SITE_DT_CROWN_DIP)
                    == 0) {
                    num22 = (tr_rng_next_max(&sim->gen_rand, 2,
                                             SITE_DT_CROWN_DIP_DIR)
                             != 0)
                        ? cs_add(num22, 1)
                        : cs_sub(num22, 1);
                    rc = set_wood(w, num21, num22, 0, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (num24 > 0) {
                    num24 = cs_sub(num24, 1);
                } else if (tr_rng_next_max(&sim->gen_rand, 3,
                                           SITE_DT_CROWN_TWIG)
                           == 0) {
                    int32_t num25;
                    int32_t num26;
                    int32_t jx;
                    int32_t jy;

                    rc = next_range_or_throw(&sim->gen_rand, 2, 4,
                                             SITE_DT_CROWN_TWIG_H, &num24);
                    if (rc != TR_WG_OK)
                        return rc;
                    num25 = num21;
                    num26 = num22;
                    num26 = (tr_rng_next_max(&sim->gen_rand, 2,
                                              SITE_DT_CROWN_TWIG_DIR)
                             != 0)
                        ? cs_add(num26, 1)
                        : cs_sub(num26, 1);
                    rc = set_wood(w, num25, num26, 0, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, num25, num26, 1, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, -5, 6,
                                             SITE_DT_CROWN_TWIG_JX, &jx);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, -5, 6,
                                             SITE_DT_CROWN_TWIG_JY, &jy);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, cs_add(num25, jx), cs_add(num26, jy), 1,
                                   &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        rc = blob_push(ws, num16, num17, 0, &num2);
        if (rc != TR_WG_OK)
            return rc;
        if (tr_rng_next_max(&sim->gen_rand, 4, SITE_DT_CROWN_WOBBLE) == 0) {
            num16 = (tr_rng_next_max(&sim->gen_rand, 2,
                                     SITE_DT_CROWN_WOBBLE_DIR)
                     != 0)
                ? cs_add(num16, 1)
                : cs_sub(num16, 1);
            rc = set_wood(w, num16, num17, 0, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
        num17 = cs_sub(num17, 1);
        num18 = cs_sub(num18, 1);
    }
    for (num30 = minl; num30 <= minr; num30 = cs_add(num30, 1)) {
        int32_t num27;
        int32_t num28;
        int32_t num29;
        int32_t num31;
        int32_t num32;
        int solid;

        rc = next_range_or_throw(&sim->gen_rand, 1, 6, SITE_DT_ROOT_H, &num27);
        if (rc != TR_WG_OK)
            return rc;
        num28 = cs_add(j, 1);
        while (num27 > 0) {
            solid = tr_worldgen_solid_tile(sim, num30, num28, 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            if (solid)
                num27 = cs_sub(num27, 1);
            rc = set_wood(w, num30, num28, 1, 0);
            if (rc != TR_WG_OK)
                return rc;
            num28 = cs_add(num28, 1);
        }
        num29 = num28;
        rc = next_range_or_throw(&sim->gen_rand, 2, cs_add(num5, 1),
                                 SITE_DT_ROOT_N, &num31);
        if (rc != TR_WG_OK)
            return rc;
        for (num32 = 0; num32 < num31; num32 = cs_add(num32, 1)) {
            int32_t num33;
            int32_t num34 = 1;
            int32_t num35;
            int32_t num36;
            int32_t orig;
            int32_t lo;
            double span;

            num28 = num29;
            num33 = (minl + minr) / 2;
            num35 = (num30 >= num33) ? 1 : -1;
            if (num30 == num33
                || (num5 > 6
                    && (num30 == cs_sub(num33, 1)
                        || num30 == cs_add(num33, 1))))
                num35 = 0;
            orig = num35;
            num36 = num30;
            span = (double)num5 * 3.5;
            rc = conv_i32(span, &lo);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, lo, cs_mul(num5, 6),
                                     SITE_DT_ROOT_LEN, &num27);
            if (rc != TR_WG_OK)
                return rc;
            while (num27 > 0) {
                num27 = cs_sub(num27, 1);
                num36 = cs_add(num36, num35);
                if (!in_array(w, num36, num28)
                    || !in_array(w, num36, cs_add(num28, 1)))
                    return TR_WG_CS_EXCEPTION;
                if (w->wall_type[tr_tile_id(w, num36, num28)]
                    != (uint16_t)TR_WALL_LIVING_WOOD) {
                    rc = set_wood(w, num36, num28, 1, 0);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                num28 = cs_add(num28, num34);
                if (w->wall_type[tr_tile_id(w, num36, num28)]
                    != (uint16_t)TR_WALL_LIVING_WOOD) {
                    rc = set_wood(w, num36, num28, 1, 0);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (!active_at(w, tr_tile_id(w, num36, cs_add(num28, 1)))) {
                    num35 = 0;
                    num34 = 1;
                }
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_DT_ROOT_TURN)
                    == 0) {
                    if (orig < 0)
                        num35 = (num35 == 0) ? -1 : 0;
                    else if (orig <= 0)
                        rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                                 SITE_DT_ROOT_DX, &num35);
                    else
                        num35 = (num35 == 0) ? 1 : 0;
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_DT_ROOT_DY) == 0)
                    num34 = (num34 == 0) ? 1 : 0;
            }
        }
    }
    if (!sim->identity.remix) {
        for (num37 = 0; num37 < num2; num37 = cs_add(num37, 1)) {
            int32_t num38;
            int32_t num39;
            int32_t num40;
            int32_t num41;
            int32_t num42;
            int32_t num44;
            double num43;

            rc = next_range_or_throw(&sim->gen_rand, 5, 8, SITE_DT_BLOB_R,
                                     &num38);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32((double)num38 * (1.0 + (double)num5 * 0.05),
                          &num38);
            if (rc != TR_WG_OK)
                return rc;
            if (ws->blob_leaf[num37]) {
                int32_t extra;

                rc = next_range_or_throw(&sim->gen_rand, 6, 12,
                                         SITE_DT_BLOB_LEAF, &extra);
                if (rc != TR_WG_OK)
                    return rc;
                num38 = cs_add(extra, num5);
            }
            num39 = cs_sub(ws->blob_x[num37], cs_mul(num38, 2));
            num40 = cs_add(ws->blob_x[num37], cs_mul(num38, 2));
            num41 = cs_sub(ws->blob_y[num37], cs_mul(num38, 2));
            num42 = cs_add(ws->blob_y[num37], cs_mul(num38, 2));
            num43 = 2.0
                - (double)tr_rng_next_max(&sim->gen_rand, 5, SITE_DT_BLOB_OVAL)
                    * 0.1;
            for (num44 = num39; num44 <= num40; num44 = cs_add(num44, 1)) {
                int32_t num45;

                for (num45 = num41; num45 <= num42;
                     num45 = cs_add(num45, 1)) {
                    double dx;
                    double dy;
                    int32_t ax;
                    int32_t ay;

                    if (!in_array(w, num44, num45))
                        return TR_WG_CS_EXCEPTION;
                    if (w->tile_type[tr_tile_id(w, num44, num45)]
                        == (uint16_t)TR_TILE_LIVING_WOOD)
                        continue;
                    if (ws->blob_leaf[num37]) {
                        dx = (double)ws->blob_x[num37] - (double)num44;
                        dy = (double)ws->blob_y[num37] - (double)num45;
                        if (sqrt(dx * dx + dy * dy) < (double)num38 * 0.9) {
                            rc = set_leaf(w, num44, num45);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    } else {
                        ax = ws->blob_x[num37] - num44;
                        if (ax < 0)
                            ax = -ax;
                        ay = ws->blob_y[num37] - num45;
                        if (ay < 0)
                            ay = -ay;
                        if ((double)ax + (double)ay * num43
                            < (double)num38) {
                            rc = set_leaf(w, num44, num45);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                }
            }
        }
    }
    rc = tr_worldgen_dungeon_tree_make_passage(sim, j, num5, &minl, &minr,
                                               patch);
    if (rc != TR_WG_OK)
        return rc;
    sim->tile_solid[TR_DT_SPIKE] = 1;
    return TR_WG_OK;
}
