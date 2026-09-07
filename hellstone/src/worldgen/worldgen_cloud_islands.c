#include "terraria/worldgen_cloud_islands.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_CLOUD_KIND_NORMAL = 0,
    TR_CLOUD_KIND_SNOW = 1,
    TR_CLOUD_KIND_DESERT = 2,
    TR_TILE_SNOW = 147,
    TR_TILE_SAND = 53,
    TR_TILE_SNOW_CLOUD = 460,
    TR_WALL_CLOUD = 73,
    TR_LIQUID_HONEY = 2,
    TR_LIQUID_FULL = 255,
    SITE_CLOUD_NUM = 2100,
    SITE_CLOUD_NUM3 = 2101,
    SITE_CLOUD_VEL_X = 2102,
    SITE_CLOUD_VEL_Y = 2103,
    SITE_CLOUD_SHRINK = 2104,
    SITE_CLOUD_NUM2 = 2105,
    SITE_CLOUD_RIDGE = 2106,
    SITE_CLOUD_RIDGE_DELTA = 2107,
    SITE_CLOUD_ACCEL_X = 2108,
    SITE_CLOUD_BUMP_START = 2109,
    SITE_CLOUD_BUMP_STEP = 2110,
    SITE_CLOUD_BUMP_Y = 2111,
    SITE_CLOUD_BUMP_R = 2112,
    SITE_CLOUD_BUMP_TYPE = 2113,
    SITE_CLOUD_BUMP_FIT = 2114,
    SITE_CLOUD_DIRT_NUM = 2115,
    SITE_CLOUD_DIRT_NUM3 = 2116,
    SITE_CLOUD_DIRT_START = 2117,
    SITE_CLOUD_DIRT_SHIFT = 2118,
    SITE_CLOUD_DIRT_Y = 2119,
    SITE_CLOUD_DIRT_R = 2120,
    SITE_CLOUD_DIRT_STEP = 2121,
    SITE_CLOUD_WATER10 = 2122,
    SITE_CLOUD_WATER_R = 2123,
    SITE_CLOUD_WATER5 = 2124,
    SITE_CLOUD_PUFF_N = 2125,
    SITE_CLOUD_PUFF_X = 2126,
    SITE_CLOUD_PUFF_Y = 2127,
    SITE_CLOUD_PUFF_R = 2128,
    SITE_CLOUD_PUFF_TYPE = 2129,
    SITE_CLOUD_PUFF_FIT = 2130
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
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

static int abs_i32(int32_t x, int32_t *out)
{
    if (x == INT32_MIN)
        return TR_WG_ERR_RANGE;
    if (x < 0)
        *out = (int32_t)(0u - (uint32_t)x);
    else
        *out = x;
    return TR_WG_OK;
}

static int require_cloud(const tr_worldgen_sim_t *sim)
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
    if (sim->identity.max_tiles_x > w->width
        || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* Drunk without remix is SnowCloudIsland / DesertCloudIsland. Remix,
     * celebration, worthy, and the other secret flags are out of standard
     * scope. Reject before any gen draw or tile write. */
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_is_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void tile_set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_is_liquid_type(tr_liquid_t *liq, uint8_t liquid_id, int on)
{
    uint8_t cur;
    uint8_t rest;

    cur = (uint8_t)(liq->flags & TR_LIQUID_TYPE_MASK);
    rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    if (on)
        liq->flags = (uint8_t)(rest | (uint8_t)(liquid_id & TR_LIQUID_TYPE_MASK));
    else if (cur == liquid_id)
        liq->flags = rest;
}

static int lookup_solid(const tr_worldgen_sim_t *sim, int32_t type, int *out)
{
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (type < 0 || type >= sim->tile_solid_len)
        return TR_WG_ERR_RANGE;
    *out = sim->tile_solid[type] != 0;
    return TR_WG_OK;
}

static int lookup_solid_top(const tr_worldgen_sim_t *sim, int32_t type, int *out)
{
    if (sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (type < 0 || type >= sim->tile_solid_top_len)
        return TR_WG_ERR_RANGE;
    *out = sim->tile_solid_top[type] != 0;
    return TR_WG_OK;
}

static int sealed_neighbor(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int *out_ok)
{
    const tr_world_t *w;
    size_t id;
    int rc;
    int solid;
    int solid_top;

    rc = tile_id_at(sim->world, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (tile_is_active(w, id)) {
        rc = lookup_solid(sim, (int32_t)w->tile_type[id], &solid);
        if (rc != TR_WG_OK)
            return rc;
        if (solid) {
            rc = lookup_solid_top(sim, (int32_t)w->tile_type[id], &solid_top);
            if (rc != TR_WG_OK)
                return rc;
            if (!solid_top) {
                *out_ok = 1;
                return TR_WG_OK;
            }
        }
    }
    *out_ok = w->liquid[id].amount == (uint8_t)TR_LIQUID_FULL;
    return TR_WG_OK;
}

int tr_worldgen_will_water_placed_here_stay_put(tr_worldgen_sim_t *sim,
                                                int32_t x, int32_t y)
{
    int rc;
    int below;
    int left;
    int right;

    rc = require_cloud(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = sealed_neighbor(sim, x, cs_add(y, 1), &below);
    if (rc != TR_WG_OK)
        return rc;
    rc = sealed_neighbor(sim, cs_sub(x, 1), y, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = sealed_neighbor(sim, cs_add(x, 1), y, &right);
    if (rc != TR_WG_OK)
        return rc;
    if (below && left && right)
        return 1;
    return 0;
}

static int init_vel_x(tr_rng_stream_t *rng, double *out)
{
    int32_t draw;
    int rc;
    double x;

    rc = next_range_or_throw(rng, -20, 21, SITE_CLOUD_VEL_X, &draw);
    if (rc != TR_WG_OK)
        return rc;
    x = (double)draw * 0.2;
    while (x > -2.0 && x < 2.0) {
        rc = next_range_or_throw(rng, -20, 21, SITE_CLOUD_VEL_X, &draw);
        if (rc != TR_WG_OK)
            return rc;
        x = (double)draw * 0.2;
    }
    *out = x;
    return TR_WG_OK;
}

static int init_vel_y(tr_rng_stream_t *rng, double *out)
{
    int32_t draw;
    int rc;

    rc = next_range_or_throw(rng, -20, -10, SITE_CLOUD_VEL_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    *out = (double)draw * 0.02;
    return TR_WG_OK;
}

static void steer_vel(tr_vec2d_t *vel, double y_floor)
{
    if (vel->x > 1.0)
        vel->x = 1.0;
    if (vel->x < -1.0)
        vel->x = -1.0;
    if (vel->y > 0.2)
        vel->y = -0.2;
    if (vel->y < y_floor)
        vel->y = y_floor;
}

static int accel_x(tr_rng_stream_t *rng, tr_vec2d_t *vel)
{
    int32_t draw;
    int rc;

    rc = next_range_or_throw(rng, -20, 21, SITE_CLOUD_ACCEL_X, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vel->x += (double)draw * 0.05;
    return TR_WG_OK;
}

static int clip_box(const tr_worldgen_sim_t *sim, int32_t *x0, int32_t *x1,
                    int32_t *y0, int32_t *y1)
{
    int32_t max_x;
    int32_t max_y;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (*x0 < 0)
        *x0 = 0;
    if (*x1 > max_x)
        *x1 = max_x;
    if (*y0 < 0)
        *y0 = 0;
    if (*y1 > max_y)
        *y1 = max_y;
    return TR_WG_OK;
}

static int square_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    return tr_worldgen_square_tile_frame(sim, x, y, 1);
}

static int place_primary_cloud(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int32_t *num4, int32_t *num5, int32_t *num6,
                        int32_t *num7)
{
    tr_rng_stream_t *rng;
    tr_world_t *w;
    tr_vec2d_t pos;
    tr_vec2d_t vel;
    double num;
    double num2;
    double num3;
    int32_t draw;
    int rc;

    rng = &sim->gen_rand;
    w = sim->world;
    *num4 = i;
    *num5 = i;
    *num6 = i;
    *num7 = j;
    rc = next_range_or_throw(rng, 100, 150, SITE_CLOUD_NUM, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)draw;
    num2 = num;
    rc = next_range_or_throw(rng, 20, 30, SITE_CLOUD_NUM3, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num3 = (double)draw;
    pos.x = (double)i;
    pos.y = (double)j;
    rc = init_vel_x(rng, &vel.x);
    if (rc != TR_WG_OK)
        return rc;
    rc = init_vel_y(rng, &vel.y);
    if (rc != TR_WG_OK)
        return rc;
    while (num > 0.0 && num3 > 0.0) {
        int32_t num8;
        int32_t num9;
        int32_t num10;
        int32_t num11;
        int32_t k;
        double num12;

        rc = next_max_or_throw(rng, 4, SITE_CLOUD_SHRINK, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num -= (double)draw;
        num3 -= 1.0;
        rc = conv_i32(pos.x - num * 0.5, &num8);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.x + num * 0.5, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.y - num * 0.5, &num10);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.y + num * 0.5, &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = clip_box(sim, &num8, &num9, &num10, &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 80, 120, SITE_CLOUD_NUM2, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num2 = num * (double)draw * 0.01;
        num12 = pos.y + 1.0;
        for (k = num8; k < num9; k = cs_add(k, 1)) {
            int32_t l;

            rc = next_max_or_throw(rng, 2, SITE_CLOUD_RIDGE, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = next_range_or_throw(rng, -1, 2, SITE_CLOUD_RIDGE_DELTA,
                                         &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num12 += (double)draw;
            }
            if (num12 < pos.y)
                num12 = pos.y;
            if (num12 > pos.y + 2.0)
                num12 = pos.y + 2.0;
            for (l = num10; l < num11; l = cs_add(l, 1)) {
                double num13;
                double num14;
                size_t id;

                if (!((double)l > num12))
                    continue;
                num13 = fabs((double)k - pos.x);
                num14 = fabs((double)l - pos.y) * 3.0;
                if (sqrt(num13 * num13 + num14 * num14) < num2 * 0.4) {
                    if (k < *num4)
                        *num4 = k;
                    if (k > *num5)
                        *num5 = k;
                    if (l < *num6)
                        *num6 = l;
                    if (l > *num7)
                        *num7 = l;
                    rc = tile_id_at(w, k, l, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    tile_set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)TR_TILE_CORE_CLOUD;
                    rc = square_tile(sim, k, l);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        pos.x += vel.x;
        pos.y += vel.y;
        rc = accel_x(rng, &vel);
        if (rc != TR_WG_OK)
            return rc;
        steer_vel(&vel, -0.2);
    }
    return TR_WG_OK;
}

static uint16_t cloud_rain_tile(int kind)
{
    /* WorldGen.cs 57234 snow uses 460; 57550 desert and 57866 cloud use 196. */
    if (kind == TR_CLOUD_KIND_SNOW)
        return (uint16_t)TR_TILE_SNOW_CLOUD;
    return (uint16_t)TR_TILE_CORE_RAIN_CLOUD;
}

static uint16_t cloud_fill_tile(int kind)
{
    /* WorldGen.cs 57297 snow 147, 57613 desert 53, 57929 cloud 0. */
    if (kind == TR_CLOUD_KIND_SNOW)
        return (uint16_t)TR_TILE_SNOW;
    if (kind == TR_CLOUD_KIND_DESERT)
        return (uint16_t)TR_TILE_SAND;
    return (uint16_t)TR_TILE_CORE_DIRT;
}

static int rain_bumps(tr_worldgen_sim_t *sim, int32_t num4, int32_t num5,
                      int32_t num6, int32_t num7, uint16_t rain)
{
    tr_rng_stream_t *rng;
    tr_world_t *w;
    int32_t num15;
    int32_t num17;
    int32_t draw;
    int rc;

    rng = &sim->gen_rand;
    w = sim->world;
    num15 = num4;
    rc = next_max_or_throw(rng, 5, SITE_CLOUD_BUMP_START, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num15 = cs_add(num15, draw);
    num17 = 0;
    while (num15 < num5) {
        int32_t num16;
        int32_t num18;
        int32_t m;
        int32_t step;
        int32_t hi;

        num16 = num7;
        for (;;) {
            size_t id;

            rc = tile_id_at(w, num15, num16, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tile_is_active(w, id))
                break;
            num16 = cs_sub(num16, 1);
        }
        rc = next_range_or_throw(rng, -3, 4, SITE_CLOUD_BUMP_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num16 = cs_add(num16, draw);
        rc = next_range_or_throw(rng, 4, 8, SITE_CLOUD_BUMP_R, &num17);
        if (rc != TR_WG_OK)
            return rc;
        num18 = TR_TILE_CORE_CLOUD;
        rc = next_max_or_throw(rng, 4, SITE_CLOUD_BUMP_TYPE, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            num18 = (int32_t)rain;
        for (m = cs_sub(num15, num17); m <= cs_add(num15, num17);
             m = cs_add(m, 1)) {
            int32_t n;

            for (n = cs_sub(num16, num17); n <= cs_add(num16, num17);
                 n = cs_add(n, 1)) {
                double num19;
                double num20;
                int32_t adx;
                int32_t ady;
                int32_t fit;
                size_t id;

                if (n <= num6)
                    continue;
                rc = abs_i32(cs_sub(m, num15), &adx);
                if (rc != TR_WG_OK)
                    return rc;
                rc = abs_i32(cs_sub(n, num16), &ady);
                if (rc != TR_WG_OK)
                    return rc;
                num19 = (double)adx;
                num20 = (double)cs_add(ady, ady);
                rc = next_max_or_throw(rng, 2, SITE_CLOUD_BUMP_FIT, &fit);
                if (rc != TR_WG_OK)
                    return rc;
                if (sqrt(num19 * num19 + num20 * num20)
                    < (double)cs_add(num17, fit)) {
                    rc = tile_id_at(w, m, n, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    tile_set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)num18;
                    rc = square_tile(sim, m, n);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        rc = conv_i32((double)num17 * 1.5, &hi);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, num17, hi, SITE_CLOUD_BUMP_STEP, &step);
        if (rc != TR_WG_OK)
            return rc;
        num15 = cs_add(num15, step);
    }
    return TR_WG_OK;
}

static int hollow_or_dirt(tr_worldgen_sim_t *sim, int32_t i, int32_t num6,
                          int lake, uint16_t fill)
{
    tr_rng_stream_t *rng;
    tr_world_t *w;
    tr_vec2d_t pos;
    tr_vec2d_t vel;
    double num;
    double num2;
    double num3;
    int32_t draw;
    int rc;

    rng = &sim->gen_rand;
    w = sim->world;
    rc = next_range_or_throw(rng, 80, 95, SITE_CLOUD_DIRT_NUM, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)draw;
    num2 = num;
    rc = next_range_or_throw(rng, 10, 15, SITE_CLOUD_DIRT_NUM3, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num3 = (double)draw;
    pos.x = (double)i;
    pos.y = (double)num6;
    rc = init_vel_x(rng, &vel.x);
    if (rc != TR_WG_OK)
        return rc;
    rc = init_vel_y(rng, &vel.y);
    if (rc != TR_WG_OK)
        return rc;
    while (num > 0.0 && num3 > 0.0) {
        int32_t num8;
        int32_t num9;
        int32_t num10;
        int32_t num11;
        int32_t num22;
        double num21;

        rc = next_max_or_throw(rng, 4, SITE_CLOUD_SHRINK, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num -= (double)draw;
        num3 -= 1.0;
        rc = conv_i32(pos.x - num * 0.5, &num8);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.x + num * 0.5, &num9);
        if (rc != TR_WG_OK)
            return rc;
        num10 = cs_sub(num6, 1);
        rc = conv_i32(pos.y + num * 0.5, &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = clip_box(sim, &num8, &num9, &num10, &num11);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 80, 120, SITE_CLOUD_NUM2, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num2 = num * (double)draw * 0.01;
        num21 = pos.y + 1.0;
        for (num22 = num8; num22 < num9; num22 = cs_add(num22, 1)) {
            int32_t num23;

            rc = next_max_or_throw(rng, 2, SITE_CLOUD_RIDGE, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                rc = next_range_or_throw(rng, -1, 2, SITE_CLOUD_RIDGE_DELTA,
                                         &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num21 += (double)draw;
            }
            if (num21 < pos.y)
                num21 = pos.y;
            if (num21 > pos.y + 2.0)
                num21 = pos.y + 2.0;
            for (num23 = num10; num23 < num11; num23 = cs_add(num23, 1)) {
                double num24;
                double num25;
                size_t id;
                int stay;

                if (lake) {
                    if (!((double)num23 > num21 - 2.0))
                        continue;
                } else if (!((double)num23 > num21)) {
                    continue;
                }
                num24 = fabs((double)num22 - pos.x);
                num25 = fabs((double)num23 - pos.y) * 3.0;
                rc = tile_id_at(w, num22, num23, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (!(sqrt(num24 * num24 + num25 * num25) < num2 * 0.4)
                    || w->tile_type[id] != (uint16_t)TR_TILE_CORE_CLOUD)
                    continue;
                if (lake) {
                    tile_set_active(w, id, 0);
                    if ((double)num23 > num21 + 1.0) {
                        stay = tr_worldgen_will_water_placed_here_stay_put(
                            sim, num22, num23);
                        if (stay < 0)
                            return stay;
                        if (stay)
                            w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                        set_is_liquid_type(&w->liquid[id],
                                           (uint8_t)TR_LIQUID_HONEY, 0);
                        set_is_liquid_type(&w->liquid[id],
                                           (uint8_t)TR_LIQUID_LAVA, 0);
                    }
                } else {
                    w->tile_type[id] = fill;
                    rc = square_tile(sim, num22, num23);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        pos.x += vel.x;
        pos.y += vel.y;
        rc = accel_x(rng, &vel);
        if (rc != TR_WG_OK)
            return rc;
        if (lake)
            steer_vel(&vel, 0.0);
        else
            steer_vel(&vel, -0.2);
    }
    return TR_WG_OK;
}

static int dirt_fill(tr_worldgen_sim_t *sim, int32_t num4, int32_t num5,
                     int32_t num6, int32_t num7)
{
    tr_rng_stream_t *rng;
    tr_world_t *w;
    int32_t num26;
    int32_t draw;
    int rc;

    rng = &sim->gen_rand;
    w = sim->world;
    num26 = num4;
    rc = next_max_or_throw(rng, 5, SITE_CLOUD_DIRT_START, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num26 = cs_add(num26, draw);
    while (num26 < num5) {
        int32_t num27;
        int32_t num28;
        int32_t num29;
        int32_t num30;
        int32_t hi;
        int32_t step;

        num27 = num7;
        for (;;) {
            size_t id;
            int keep_scan;

            rc = tile_id_at(w, num26, num27, &id);
            if (rc != TR_WG_OK)
                return rc;
            /* WorldGen.cs 57324 / 57640 / 57956: all three island
             * variants hunt type 0, even when hollow_or_dirt wrote
             * snow 147 or sand 53. */ 
            keep_scan = (!tile_is_active(w, id)
                         || w->tile_type[id] != (uint16_t)TR_TILE_CORE_DIRT)
                && num26 < num5;
            if (!keep_scan)
                break;
            num27 = cs_sub(num27, 1);
            if (num27 < num6) {
                num27 = num7;
                rc = next_range_or_throw(rng, 1, 4, SITE_CLOUD_DIRT_SHIFT,
                                         &draw);
                if (rc != TR_WG_OK)
                    return rc;
                num26 = cs_add(num26, draw);
            }
        }
        if (num26 >= num5)
            continue;
        rc = next_range_or_throw(rng, 0, 4, SITE_CLOUD_DIRT_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num27 = cs_add(num27, draw);
        rc = next_range_or_throw(rng, 2, 5, SITE_CLOUD_DIRT_R, &num28);
        if (rc != TR_WG_OK)
            return rc;
        num29 = TR_TILE_CORE_CLOUD;
        for (num30 = cs_sub(num26, num28); num30 <= cs_add(num26, num28);
             num30 = cs_add(num30, 1)) {
            int32_t num31;

            for (num31 = cs_sub(num27, num28); num31 <= cs_add(num27, num28);
                 num31 = cs_add(num31, 1)) {
                double num32;
                double num33;
                int32_t adx;
                int32_t ady;
                size_t id;

                if (num31 <= num6)
                    continue;
                rc = abs_i32(cs_sub(num30, num26), &adx);
                if (rc != TR_WG_OK)
                    return rc;
                rc = abs_i32(cs_sub(num31, num27), &ady);
                if (rc != TR_WG_OK)
                    return rc;
                num32 = (double)adx;
                num33 = (double)cs_add(ady, ady);
                if (sqrt(num32 * num32 + num33 * num33) < (double)num28) {
                    rc = tile_id_at(w, num30, num31, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->tile_type[id] = (uint16_t)num29;
                    rc = square_tile(sim, num30, num31);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        rc = conv_i32((double)num28 * 1.5, &hi);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, num28, hi, SITE_CLOUD_DIRT_STEP, &step);
        if (rc != TR_WG_OK)
            return rc;
        num26 = cs_add(num26, step);
    }
    return TR_WG_OK;
}

static int enclose_walls(tr_worldgen_sim_t *sim, int32_t num4, int32_t num5,
                         int32_t num6, int32_t num7, int frame)
{
    tr_world_t *w;
    int32_t num34;
    int rc;

    w = sim->world;
    for (num34 = cs_sub(num4, 20); num34 <= cs_add(num5, 20);
         num34 = cs_add(num34, 1)) {
        int32_t num35;

        for (num35 = cs_sub(num6, 20); num35 <= cs_add(num7, 20);
             num35 = cs_add(num35, 1)) {
            int flag;
            int32_t num36;
            size_t id;

            flag = 1;
            for (num36 = cs_sub(num34, 1); num36 <= cs_add(num34, 1);
                 num36 = cs_add(num36, 1)) {
                int32_t num37;

                for (num37 = cs_sub(num35, 1); num37 <= cs_add(num35, 1);
                     num37 = cs_add(num37, 1)) {
                    size_t nid;

                    rc = tile_id_at(w, num36, num37, &nid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!tile_is_active(w, nid))
                        flag = 0;
                }
            }
            if (flag) {
                rc = tile_id_at(w, num34, num35, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->wall_type[id] = (uint16_t)TR_WALL_CLOUD;
                if (frame) {
                    rc = tr_worldgen_square_wall_frame(sim, num34, num35, true);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    return TR_WG_OK;
}

static int surface_water(tr_worldgen_sim_t *sim, int32_t num4, int32_t num5,
                         int32_t num6, int32_t num7)
{
    tr_rng_stream_t *rng;
    tr_world_t *w;
    int32_t num38;
    int rc;

    rng = &sim->gen_rand;
    w = sim->world;
    for (num38 = num4; num38 <= num5; num38 = cs_add(num38, 1)) {
        int32_t num39;
        int32_t draw;
        int stay;

        num39 = cs_sub(num6, 10);
        for (;;) {
            size_t below;

            rc = tile_id_at(w, num38, cs_add(num39, 1), &below);
            if (rc != TR_WG_OK)
                return rc;
            if (tile_is_active(w, below))
                break;
            num39 = cs_add(num39, 1);
        }
        if (num39 < num7) {
            size_t below;
            size_t id;

            rc = tile_id_at(w, num38, cs_add(num39, 1), &below);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[below] == (uint16_t)TR_TILE_CORE_CLOUD) {
                rc = next_max_or_throw(rng, 10, SITE_CLOUD_WATER10, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    int32_t num40;
                    int32_t num41;

                    rc = next_range_or_throw(rng, 1, 3, SITE_CLOUD_WATER_R,
                                             &num40);
                    if (rc != TR_WG_OK)
                        return rc;
                    for (num41 = cs_sub(num38, num40);
                         num41 <= cs_add(num38, num40);
                         num41 = cs_add(num41, 1)) {
                        rc = tile_id_at(w, num41, num39, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        stay = 0;
                        if (w->tile_type[id] == (uint16_t)TR_TILE_CORE_CLOUD) {
                            stay = tr_worldgen_will_water_placed_here_stay_put(
                                sim, num41, num39);
                            if (stay < 0)
                                return stay;
                        }
                        if (w->tile_type[id] == (uint16_t)TR_TILE_CORE_CLOUD
                            && stay) {
                            tile_set_active(w, id, 0);
                            w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                            set_is_liquid_type(&w->liquid[id],
                                               (uint8_t)TR_LIQUID_LAVA, 0);
                            rc = square_tile(sim, num38, num39);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                        rc = tile_id_at(w, num41, cs_add(num39, 1), &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        stay = 0;
                        if (w->tile_type[id] == (uint16_t)TR_TILE_CORE_CLOUD) {
                            stay = tr_worldgen_will_water_placed_here_stay_put(
                                sim, num41, cs_add(num39, 1));
                            if (stay < 0)
                                return stay;
                        }
                        if (w->tile_type[id] == (uint16_t)TR_TILE_CORE_CLOUD
                            && stay) {
                            tile_set_active(w, id, 0);
                            w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                            set_is_liquid_type(&w->liquid[id],
                                               (uint8_t)TR_LIQUID_LAVA, 0);
                            rc = square_tile(sim, num38, cs_add(num39, 1));
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                        if (num41 > cs_sub(num38, num40)
                            && num41 < cs_add(num38, 2)) {
                            rc = tile_id_at(w, num41, cs_add(num39, 2), &id);
                            if (rc != TR_WG_OK)
                                return rc;
                            stay = 0;
                            if (w->tile_type[id]
                                == (uint16_t)TR_TILE_CORE_CLOUD) {
                                stay =
                                    tr_worldgen_will_water_placed_here_stay_put(
                                        sim, num41, cs_add(num39, 2));
                                if (stay < 0)
                                    return stay;
                            }
                            if (w->tile_type[id]
                                    == (uint16_t)TR_TILE_CORE_CLOUD
                                && stay) {
                                tile_set_active(w, id, 0);
                                w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                                set_is_liquid_type(&w->liquid[id],
                                                   (uint8_t)TR_LIQUID_LAVA, 0);
                                rc = square_tile(sim, num38, cs_add(num39, 2));
                                if (rc != TR_WG_OK)
                                    return rc;
                            }
                        }
                    }
                }
                rc = tile_id_at(w, num38, num39, &id);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_max_or_throw(rng, 5, SITE_CLOUD_WATER5, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    stay = tr_worldgen_will_water_placed_here_stay_put(
                        sim, num38, num39);
                    if (stay < 0)
                        return stay;
                    if (stay)
                        w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                }
                set_is_liquid_type(&w->liquid[id], (uint8_t)TR_LIQUID_LAVA, 0);
                rc = square_tile(sim, num38, num39);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int extra_puffs(tr_worldgen_sim_t *sim, int32_t num4, int32_t num5,
                       int32_t num6, int lake, uint16_t rain)
{
    tr_rng_stream_t *rng;
    tr_world_t *w;
    int32_t count;
    int32_t num43;
    int32_t draw;
    int rc;

    rng = &sim->gen_rand;
    w = sim->world;
    if (lake)
        rc = next_range_or_throw(rng, 1, 4, SITE_CLOUD_PUFF_N, &count);
    else
        rc = next_max_or_throw(rng, 4, SITE_CLOUD_PUFF_N, &count);
    if (rc != TR_WG_OK)
        return rc;
    for (num43 = 0; num43 <= count; num43 = cs_add(num43, 1)) {
        int32_t num44;
        int32_t num45;
        int32_t num46;
        int32_t num47;
        int32_t num48;
        int32_t num52;

        rc = next_range_or_throw(rng, cs_sub(num4, 5), cs_add(num5, 5),
                                 SITE_CLOUD_PUFF_X, &num44);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 20, 40, SITE_CLOUD_PUFF_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num45 = cs_sub(num6, draw);
        rc = next_range_or_throw(rng, 4, 8, SITE_CLOUD_PUFF_R, &num46);
        if (rc != TR_WG_OK)
            return rc;
        num47 = TR_TILE_CORE_CLOUD;
        rc = next_max_or_throw(rng, lake ? (int32_t)4 : (int32_t)2,
                               SITE_CLOUD_PUFF_TYPE, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (lake) {
            if (draw != 0)
                num47 = (int32_t)rain;
        } else if (draw == 0) {
            num47 = (int32_t)rain;
        }
        for (num48 = cs_sub(num44, num46); num48 <= cs_add(num44, num46);
             num48 = cs_add(num48, 1)) {
            int32_t num49;

            for (num49 = cs_sub(num45, num46); num49 <= cs_add(num45, num46);
                 num49 = cs_add(num49, 1)) {
                double num50;
                double num51;
                int32_t adx;
                int32_t ady;
                int32_t fit;
                size_t id;

                rc = abs_i32(cs_sub(num48, num44), &adx);
                if (rc != TR_WG_OK)
                    return rc;
                rc = abs_i32(cs_sub(num49, num45), &ady);
                if (rc != TR_WG_OK)
                    return rc;
                num50 = (double)adx;
                num51 = (double)cs_add(ady, ady);
                rc = next_range_or_throw(rng, -1, 2, SITE_CLOUD_PUFF_FIT, &fit);
                if (rc != TR_WG_OK)
                    return rc;
                if (sqrt(num50 * num50 + num51 * num51)
                    < (double)cs_add(num46, fit)) {
                    rc = tile_id_at(w, num48, num49, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    tile_set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)num47;
                    rc = square_tile(sim, num48, num49);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        for (num52 = cs_add(cs_sub(num44, num46), 2);
             num52 <= cs_sub(cs_add(num44, num46), 2);
             num52 = cs_add(num52, 1)) {
            int32_t num53;
            int stay;
            size_t id;

            num53 = cs_sub(num45, num46);
            for (;;) {
                rc = tile_id_at(w, num52, num53, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tile_is_active(w, id))
                    break;
                num53 = cs_add(num53, 1);
            }
            stay = tr_worldgen_will_water_placed_here_stay_put(sim, num52,
                                                               num53);
            if (stay < 0)
                return stay;
            if (stay) {
                tile_set_active(w, id, 0);
                w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                rc = square_tile(sim, num52, num53);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int run_cloud(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int lake,
                     int kind)
{
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    uint16_t rain;
    uint16_t fill;
    int rc;

    rc = require_cloud(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rain = cloud_rain_tile(kind);
    fill = cloud_fill_tile(kind);
    rc = place_primary_cloud(sim, i, j, &num4, &num5, &num6, &num7);
    if (rc != TR_WG_OK)
        return rc;
    rc = rain_bumps(sim, num4, num5, num6, num7, rain);
    if (rc != TR_WG_OK)
        return rc;
    rc = hollow_or_dirt(sim, i, num6, lake, fill);
    if (rc != TR_WG_OK)
        return rc;
    if (!lake) {
        rc = dirt_fill(sim, num4, num5, num6, num7);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = enclose_walls(sim, num4, num5, num6, num7, lake ? 0 : 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = surface_water(sim, num4, num5, num6, num7);
    if (rc != TR_WG_OK)
        return rc;
    return extra_puffs(sim, num4, num5, num6, lake, rain);
}

int tr_worldgen_cloud_island(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    return run_cloud(sim, i, j, 0, TR_CLOUD_KIND_NORMAL);
}

int tr_worldgen_snow_cloud_island(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    return run_cloud(sim, i, j, 0, TR_CLOUD_KIND_SNOW);
}

int tr_worldgen_desert_cloud_island(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    return run_cloud(sim, i, j, 0, TR_CLOUD_KIND_DESERT);
}

int tr_worldgen_cloud_lake(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    return run_cloud(sim, i, j, 1, TR_CLOUD_KIND_NORMAL);
}
