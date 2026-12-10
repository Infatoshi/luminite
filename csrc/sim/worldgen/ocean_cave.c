#include "terraria/worldgen_ocean_cave.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"

enum {
    TR_OC_WALL_EBONSTONE = 3,
    TR_OC_WALL_CRIMSTONE = 83,
    TR_OC_TILE_EBONSTONE = 25,
    TR_OC_TILE_ALTAR = 26,
    TR_OC_TILE_SHADOW_ORB = 31,
    TR_OC_TILE_CRIMSTONE = 203,
    TR_OC_TILE_SAND = 53,
    TR_OC_TILE_CORALSTONE = 264,
    TR_OC_TILE_HARDENED_SAND = 397,
    TR_LIQUID_FULL = 255,
    SITE_OC_VEL_X = 3820,
    SITE_OC_VEL_Y = 3821,
    SITE_OC_RADIUS = 3822,
    SITE_OC_LIFE = 3823,
    SITE_OC_SHRINK = 3824,
    SITE_OC_COL_H1 = 3825,
    SITE_OC_COL_H2 = 3826,
    SITE_OC_COL_W = 3827,
    SITE_OC_SIDE_L = 3828,
    SITE_OC_SIDE_R = 3829,
    SITE_OC_STEER_X = 3830,
    SITE_OC_STEER_Y = 3831
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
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

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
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

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static void tile_set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

/* Terraria.Utils.Clamp via IComparable.CompareTo for double. */
static double utils_clamp(double value, double min, double max)
{
    if (value > max || (isnan(max) && !isnan(value)))
        return max;
    if (value < min || (isnan(value) && !isnan(min)))
        return min;
    return value;
}

/* Vector2D.Length: sqrt(x*x + y*y). */
static double vec_length(double x, double y)
{
    return sqrt(x * x + y * y);
}

int tr_worldgen_bad_ocean_cave_tiles(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int *bad)
{
    const tr_world_t *w;
    size_t id;
    uint16_t wall;
    uint16_t type;
    int rc;

    /* WorldGen.cs 56474-56480. */
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (bad == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    wall = w->wall_type[id];
    type = w->tile_type[id];
    if (wall == (uint16_t)TR_OC_WALL_CRIMSTONE
        || wall == (uint16_t)TR_OC_WALL_EBONSTONE) {
        *bad = 1;
        return TR_WG_OK;
    }
    if ((int32_t)wall >= TR_WALL_SETS_COUNT)
        return TR_WG_ERR_RANGE;
    if (tr_wall_sets_main_wall_dungeon((int32_t)wall)) {
        *bad = 1;
        return TR_WG_OK;
    }
    if (type == (uint16_t)TR_OC_TILE_CRIMSTONE
        || type == (uint16_t)TR_OC_TILE_EBONSTONE) {
        *bad = 1;
        return TR_WG_OK;
    }
    if ((int32_t)type >= TR_TILE_SETS_COUNT)
        return TR_WG_ERR_RANGE;
    if (tr_tile_sets_main_tile_dungeon((int32_t)type)) {
        *bad = 1;
        return TR_WG_OK;
    }
    if (type == (uint16_t)TR_OC_TILE_ALTAR
        || type == (uint16_t)TR_OC_TILE_SHADOW_ORB) {
        *bad = 1;
        return TR_WG_OK;
    }
    *bad = 0;
    return TR_WG_OK;
}

static int write_treasure(tr_worldgen_sim_t *sim, double x, double y)
{
    int32_t idx;

    idx = sim->num_ocean_cave_treasure;
    if (idx < 0 || idx >= TR_WG_OCEAN_CAVE_TREASURE_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->ocean_cave_treasure_x[idx] = tr_f64_to_i32(x);
    sim->ocean_cave_treasure_y[idx] = tr_f64_to_i32(y);
    return TR_WG_OK;
}

static int place_sand_column(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                             int32_t num12, int32_t num13, int32_t num15,
                             int32_t num16, uint16_t num2, uint16_t num3)
{
    tr_world_t *w = sim->world;
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t m;
    int rc;

    for (m = num15; m <= num16; m = cs_add(m, 1)) {
        int32_t n;
        int32_t n_lim;

        n_lim = cs_add(l, num12);
        for (n = l; n < n_lim; n = cs_add(n, 1)) {
            int bad;
            int solid;
            size_t id;
            size_t id_l;
            size_t id_r;
            int32_t draw;
            int32_t n_hard;

            rc = tr_worldgen_bad_ocean_cave_tiles(sim, m, n, &bad);
            if (rc != TR_WG_OK)
                return rc;
            if (bad)
                break;
            n_hard = cs_add(l, num13);
            rc = tile_id_at(w, m, n, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (n > n_hard) {
                solid = tr_worldgen_solid_tile(sim, m, n, 0);
                if (solid < 0)
                    return TR_WG_ERR_INVAL;
                if (solid && w->tile_type[id] != num2)
                    break;
                w->tile_type[id] = num3;
            } else {
                w->tile_type[id] = num2;
            }
            tile_set_active(w, id, 1);
            rc = next_max_or_throw(rng, 3, SITE_OC_SIDE_L, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tile_id_at(w, cs_sub(m, 1), n, &id_l);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id_l] = num2;
                tile_set_active(w, id_l, 1);
            }
            rc = next_max_or_throw(rng, 3, SITE_OC_SIDE_R, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = tile_id_at(w, cs_add(m, 1), n, &id_r);
                if (rc != TR_WG_OK)
                    return rc;
                w->tile_type[id_r] = num2;
                tile_set_active(w, id_r, 1);
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_ocean_cave(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t half;
    int32_t beach_lo;
    int32_t beach_hi;
    int32_t draw;
    uint16_t num;
    uint16_t num2;
    uint16_t num3;
    double num4;
    double num5;
    double num6;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    int flag;
    int rc;

    /* WorldGen.cs 56482-56691. */
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    rng = &sim->gen_rand;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (sim->num_ocean_cave_treasure >= TR_WG_OCEAN_CAVE_TREASURE_CAP)
        sim->num_ocean_cave_treasure = 0;
    if (sim->num_ocean_cave_treasure < 0)
        return TR_WG_ERR_RANGE;

    vector2d.x = (double)i;
    vector2d.y = (double)j;
    half = max_x / 2;
    if (i < half)
        vector2d2.x = 0.25 + tr_rng_next_double(rng, SITE_OC_VEL_X) * 0.25;
    else
        vector2d2.x = -0.35 - tr_rng_next_double(rng, SITE_OC_VEL_X) * 0.5;
    vector2d2.y = 0.4 + tr_rng_next_double(rng, SITE_OC_VEL_Y) * 0.25;
    num = (uint16_t)TR_OC_TILE_CORALSTONE;
    num2 = (uint16_t)TR_OC_TILE_SAND;
    num3 = (uint16_t)TR_OC_TILE_HARDENED_SAND;
    rc = next_range_or_throw(rng, 17, 25, SITE_OC_RADIUS, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num4 = (double)draw;
    rc = next_range_or_throw(rng, 600, 800, SITE_OC_LIFE, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num5 = (double)draw;
    num6 = 4.0;
    flag = 1;
    beach_lo = cs_sub(TR_WORLDGEN_BEACH_DISTANCE, 50);
    beach_hi = cs_add(cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE), 50);

    while (num4 > num6 && num5 > 0.0) {
        int flag2 = 1;
        int flag3 = 1;
        int flag4 = 1;
        int32_t num7;
        int32_t num8;
        int32_t num9;
        int32_t num10;
        int32_t k;
        int32_t j_pad;

        if (vector2d.x > (double)beach_lo && vector2d.x < (double)beach_hi) {
            num4 *= 0.96;
            num5 *= 0.96;
        }
        if (num4 < num6 + 2.0 || num5 < 20.0)
            flag4 = 0;
        if (flag) {
            num4 -= 0.01 + tr_rng_next_double(rng, SITE_OC_SHRINK) * 0.01;
            num5 -= 0.5;
        } else {
            num4 -= 0.02 + tr_rng_next_double(rng, SITE_OC_SHRINK) * 0.02;
            num5 -= 1.0;
        }
        if (flag4) {
            rc = write_treasure(sim, vector2d.x, vector2d.y);
            if (rc != TR_WG_OK)
                return rc;
        }
        num7 = tr_f64_to_i32(vector2d.x - num4 * 3.0);
        num8 = tr_f64_to_i32(vector2d.x + num4 * 3.0);
        num9 = tr_f64_to_i32(vector2d.y - num4 * 3.0);
        num10 = tr_f64_to_i32(vector2d.y + num4 * 3.0);
        if (num7 < 1)
            num7 = 1;
        if (num8 > cs_sub(max_x, 1))
            num8 = cs_sub(max_x, 1);
        if (num9 < 1)
            num9 = 1;
        if (num10 > cs_sub(max_y, 1))
            num10 = cs_sub(max_y, 1);
        j_pad = cs_sub(j, 10);
        for (k = num7; k < num8; k = cs_add(k, 1)) {
            int32_t l;

            for (l = num9; l < num10; l = cs_add(l, 1)) {
                int bad;
                double num11;
                size_t id;
                int32_t pos_i;

                rc = tr_worldgen_bad_ocean_cave_tiles(sim, k, l, &bad);
                if (rc != TR_WG_OK)
                    return rc;
                if (bad)
                    continue;
                num11 = vec_length(fabs((double)k - vector2d.x),
                                   fabs((double)l - vector2d.y));
                rc = tile_id_at(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (flag4 && num11 < num4 * 0.5 + 1.0) {
                    w->tile_type[id] = num;
                    tile_set_active(w, id, 0);
                } else if (num11 < num4 * 1.5 + 1.0
                           && w->tile_type[id] != num) {
                    if ((double)l < vector2d.y) {
                        if ((vector2d2.x < 0.0 && (double)k < vector2d.x)
                            || (vector2d2.x > 0.0 && (double)k > vector2d.x)) {
                            if (num11 < num4 * 1.1 + 1.0) {
                                w->tile_type[id] = num3;
                                if (w->liquid[id].amount
                                    == (uint8_t)TR_LIQUID_FULL)
                                    w->wall_type[id] = 0;
                            } else if (w->tile_type[id] != num3) {
                                w->tile_type[id] = num2;
                            }
                        }
                    } else if ((vector2d2.x < 0.0 && k < i)
                               || (vector2d2.x > 0.0 && k > i)) {
                        if (w->liquid[id].amount == (uint8_t)TR_LIQUID_FULL)
                            w->wall_type[id] = 0;
                        w->tile_type[id] = num2;
                        tile_set_active(w, id, 1);
                        pos_i = tr_f64_to_i32(vector2d.x);
                        if (k == pos_i && flag2) {
                            int32_t num12;
                            int32_t num13;
                            int32_t num14;
                            int32_t num15;
                            int32_t num16;

                            flag2 = 0;
                            rc = next_max_or_throw(rng, 3, SITE_OC_COL_H1,
                                                   &draw);
                            if (rc != TR_WG_OK)
                                return rc;
                            num12 = cs_add(50, draw);
                            rc = next_max_or_throw(rng, 3, SITE_OC_COL_H2,
                                                   &draw);
                            if (rc != TR_WG_OK)
                                return rc;
                            num13 = cs_add(43, draw);
                            rc = next_max_or_throw(rng, 3, SITE_OC_COL_W,
                                                   &draw);
                            if (rc != TR_WG_OK)
                                return rc;
                            num14 = cs_add(20, draw);
                            num15 = k;
                            num16 = cs_add(k, num14);
                            if (vector2d2.x < 0.0) {
                                num15 = cs_sub(k, num14);
                                num16 = k;
                            }
                            if (num5 < 100.0) {
                                num12 = tr_f64_to_i32((double)num12
                                                      * (num5 / 100.0));
                                num13 = tr_f64_to_i32((double)num13
                                                      * (num5 / 100.0));
                                num14 = tr_f64_to_i32((double)num14
                                                      * (num5 / 100.0));
                            }
                            if (num4 < num6 + 5.0) {
                                double num17;

                                num17 = (num4 - num6) / 5.0;
                                num12 = tr_f64_to_i32((double)num12 * num17);
                                num13 = tr_f64_to_i32((double)num13 * num17);
                                num14 = tr_f64_to_i32((double)num14 * num17);
                            }
                            rc = place_sand_column(sim, k, l, num12, num13,
                                                   num15, num16, num2, num3);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                }
                if (num11 < num4 * 1.3 + 1.0 && l > j_pad)
                    w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                pos_i = tr_f64_to_i32(vector2d.x);
                if (!flag3 || k != pos_i || !((double)l > vector2d.y))
                    continue;
                flag3 = 0;
                {
                    int32_t num18 = 100;
                    int32_t num19 = 2;
                    int32_t num20;
                    int32_t num20_hi;

                    num20_hi = cs_add(k, num19);
                    for (num20 = cs_sub(k, num19); num20 <= num20_hi;
                         num20 = cs_add(num20, 1)) {
                        int32_t num21;
                        int32_t num21_hi;

                        num21_hi = cs_add(l, num18);
                        for (num21 = l; num21 < num21_hi;
                             num21 = cs_add(num21, 1)) {
                            int bad_col;
                            size_t id_col;

                            rc = tr_worldgen_bad_ocean_cave_tiles(sim, num20,
                                                                  num21,
                                                                  &bad_col);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (!bad_col) {
                                rc = tile_id_at(w, num20, num21, &id_col);
                                if (rc != TR_WG_OK)
                                    return rc;
                                w->liquid[id_col].amount =
                                    (uint8_t)TR_LIQUID_FULL;
                            }
                        }
                    }
                }
            }
        }

        vector2d.x += vector2d2.x;
        vector2d.y += vector2d2.y;
        vector2d2.x += tr_rng_next_double(rng, SITE_OC_STEER_X) * 0.1 - 0.05;
        vector2d2.y += tr_rng_next_double(rng, SITE_OC_STEER_Y) * 0.1 - 0.05;
        if (flag) {
            if (vector2d.y
                    > (sim->main_world_surface * 2.0 + sim->main_rock_layer)
                          / 3.0
                && vector2d.y > (double)cs_add(j, 30))
                flag = 0;
            vector2d2.y = utils_clamp(vector2d2.y, 0.35, 1.0);
        } else {
            if (vector2d.x < (double)half) {
                if (vector2d2.x < 0.5)
                    vector2d2.x += 0.02;
            } else if (vector2d2.x > -0.5) {
                vector2d2.x -= 0.02;
            }
            if (!flag4) {
                if (vector2d2.y < 0.0)
                    vector2d2.y *= 0.95;
                vector2d2.y += 0.04;
            } else if (vector2d.y
                       < (sim->main_world_surface * 4.0 + sim->main_rock_layer)
                             / 5.0) {
                if (vector2d2.y < 0.0)
                    vector2d2.y *= 0.97;
                vector2d2.y += 0.02;
            } else if (vector2d2.y > -0.1) {
                vector2d2.y *= 0.99;
                vector2d2.y -= 0.01;
            }
            vector2d2.y = utils_clamp(vector2d2.y, -1.0, 1.0);
        }
        if (vector2d.x < (double)half)
            vector2d2.x = utils_clamp(vector2d2.x, 0.1, 1.0);
        else
            vector2d2.x = utils_clamp(vector2d2.x, -1.0, -0.1);
    }

    sim->num_ocean_cave_treasure = cs_add(sim->num_ocean_cave_treasure, 1);
    return TR_WG_OK;
}
