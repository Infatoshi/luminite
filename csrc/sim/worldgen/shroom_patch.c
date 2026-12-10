#include "terraria/worldgen_shroom_patch.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_MUD = 59,
    TR_WALL_MUSHROOM = 80,
    TR_SHROOM_RETRY_CAP = 65536,
    SITE_SP_NUM = 2250,
    SITE_SP_NUM2 = 2251,
    SITE_SP_VEL_X = 2252,
    SITE_SP_VEL_Y = 2253,
    SITE_SP_SHRINK = 2254,
    SITE_SP_NUM5 = 2255,
    SITE_SP_CELL = 2256,
    SITE_SP_ACCEL_X = 2257,
    SITE_SP_ACCEL_Y = 2258,
    SITE_SP_TRY_X = 2259,
    SITE_SP_TRY_Y = 2260,
    SITE_SP_TR_STR = 2261,
    SITE_SP_TR_STEPS = 2262
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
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

static int require_shroom(const tr_worldgen_sim_t *sim)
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

static int require_standard_scope(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix)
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

static int sample_runner_xy(tr_rng_stream_t *rng, double pos_x, double pos_y,
                            int32_t *out_x, int32_t *out_y)
{
    int32_t base_x;
    int32_t base_y;
    int32_t draw;
    int rc;

    rc = conv_i32(pos_x, &base_x);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(pos_y, &base_y);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(rng, -20, 20, SITE_SP_TRY_X, &draw);
    if (rc != TR_WG_OK)
        return rc;
    *out_x = cs_add(base_x, draw);
    rc = next_range_or_throw(rng, 0, 20, SITE_SP_TRY_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    *out_y = cs_add(base_y, draw);
    return TR_WG_OK;
}

static int pick_runner_origin(tr_worldgen_sim_t *sim, double pos_x,
                              double pos_y, int32_t *out_x, int32_t *out_y)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t x;
    int32_t y;
    int32_t tries;
    size_t id;
    int rc;

    w = sim->world;
    rng = &sim->gen_rand;
    rc = sample_runner_xy(rng, pos_x, pos_y, &x, &y);
    if (rc != TR_WG_OK)
        return rc;
    tries = 0;
    for (;;) {
        rc = tile_id_at(w, x, y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!(!tile_is_active(w, id)
              && w->tile_type[id] != (uint16_t)TR_TILE_MUD))
            break;
        if (tries >= TR_SHROOM_RETRY_CAP)
            return TR_WG_ERR_OVERFLOW;
        tries = cs_add(tries, 1);
        rc = sample_runner_xy(rng, pos_x, pos_y, &x, &y);
        if (rc != TR_WG_OK)
            return rc;
    }
    *out_x = x;
    *out_y = y;
    return TR_WG_OK;
}

static void steer_vel(tr_vec2d_t *vel)
{
    if (vel->x > -0.5 && vel->x < 0.5) {
        if (vel->x < 0.0)
            vel->x = -0.5;
        else
            vel->x = 0.5;
    }
    if (vel->x > 0.5)
        vel->x = 0.5;
    if (vel->x < -0.5)
        vel->x = -0.5;
    if (vel->y > 0.5)
        vel->y = 0.5;
    if (vel->y < -0.5)
        vel->y = -0.5;
}

int tr_worldgen_shroom_patch(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    tr_vec2d_t pos;
    tr_vec2d_t vel;
    double num;
    double num2;
    double num3;
    double num4;
    double num5 = 0.0;
    int32_t draw;
    int rc;

    rc = require_shroom(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_scope(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    rng = &sim->gen_rand;
    rc = next_range_or_throw(rng, 80, 100, SITE_SP_NUM, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)draw;
    rc = next_range_or_throw(rng, 20, 26, SITE_SP_NUM2, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    num3 = (double)sim->identity.max_tiles_x / 4200.0;
    /* WorldGen.cs 59146-59147: getGoodWorldGen && !remixWorld scales the patch. */
    if (sim->identity.for_the_worthy && !sim->identity.remix)
        num3 *= 1.5;
    num *= num3;
    num2 *= num3;
    num4 = num2 - 1.0;
    pos.x = (double)i;
    pos.y = (double)j - num2 * 0.3;
    rc = next_range_or_throw(rng, -100, 101, SITE_SP_VEL_X, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vel.x = (double)draw * 0.005;
    rc = next_range_or_throw(rng, -200, -100, SITE_SP_VEL_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vel.y = (double)draw * 0.005;

    while (num > 0.0 && num2 > 0.0) {
        int32_t num6;
        int32_t num7;
        int32_t num8;
        int32_t num9;
        int32_t k;
        int32_t m;

        rc = next_max_or_throw(rng, 3, SITE_SP_SHRINK, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num -= (double)draw;
        num2 -= 1.0;
        rc = conv_i32(pos.x - num * 0.5, &num6);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.x + num * 0.5, &num7);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.y - num * 0.5, &num8);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(pos.y + num * 0.5, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = clip_box(sim, &num6, &num7, &num8, &num9);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 80, 120, SITE_SP_NUM5, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num5 = num * (double)draw * 0.01;
        for (k = num6; k < num7; k = cs_add(k, 1)) {
            int32_t l;

            for (l = num8; l < num9; l = cs_add(l, 1)) {
                double num10;
                double num11;
                double num12;
                size_t id;

                rc = tile_id_at(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                num10 = fabs((double)k - pos.x);
                num11 = fabs(((double)l - pos.y) * 2.3);
                num12 = sqrt(num10 * num10 + num11 * num11);
                if (num12 < num5 * 0.8 && tr_worldgen_tile_lava(w, id))
                    w->liquid[id].amount = 0;
                if (num12 < num5 * 0.2 && (double)l < pos.y) {
                    tile_set_active(w, id, 0);
                    if (w->wall_type[id] > 0)
                        w->wall_type[id] = (uint16_t)TR_WALL_MUSHROOM;
                } else if (num12 < num5 * 0.4
                               * (0.95 + tr_rng_next_double(rng, SITE_SP_CELL)
                                   * 0.1)) {
                    w->tile_type[id] = (uint16_t)TR_TILE_MUD;
                    if (num2 == num4 && (double)l > pos.y)
                        tile_set_active(w, id, 1);
                    if (w->wall_type[id] > 0)
                        w->wall_type[id] = (uint16_t)TR_WALL_MUSHROOM;
                }
            }
        }

        pos.x += vel.x;
        pos.y += vel.y;
        pos.x += vel.x;
        rc = next_range_or_throw(rng, -100, 110, SITE_SP_ACCEL_X, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vel.x += (double)draw * 0.005;
        rc = next_max_or_throw(rng, 110, SITE_SP_ACCEL_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vel.y -= (double)draw * 0.005;
        steer_vel(&vel);

        for (m = 0; m < 2; m = cs_add(m, 1)) {
            int32_t num13;
            int32_t num14;
            int32_t num15;
            int32_t steps;

            rc = pick_runner_origin(sim, pos.x, pos.y, &num13, &num14);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 10, 20, SITE_SP_TR_STR, &num15);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 10, 20, SITE_SP_TR_STEPS, &steps);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_tile_runner(sim, num13, num14, (double)num15,
                                         steps, TR_TILE_MUD, false, 0.0, 2.0,
                                         true, true, -1);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    return TR_WG_OK;
}
