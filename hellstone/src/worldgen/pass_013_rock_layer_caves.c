#include "terraria/worldgen_pass_013_rock_layer_caves.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_RL_TYPE = 1300,
    SITE_RL_STR = 1301,
    SITE_RL_STEPS = 1302,
    SITE_RL_X = 1303,
    SITE_RL_Y = 1304,
    SITE_RL_TYPE2 = 1305,
    SITE_RL_STR2 = 1306,
    SITE_RL_STEPS2 = 1307,
    SITE_RL_SPEED = 1308,
    SITE_RL_ANGLE = 1309,
    SITE_RL_X2 = 1310,
    SITE_RL_Y2 = 1311
};

static int require_world(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->state == NULL || w->visibility == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (out == NULL || !isfinite(x))
        return 0;
    if (x >= 2147483648.0 || x < -2147483648.0)
        return 0;
    *out = tr_f64_to_i32(x);
    return 1;
}

static int range_ok(int32_t min_inclusive, int32_t max_exclusive)
{
    int64_t span;

    if (min_inclusive > max_exclusive)
        return 0;
    span = (int64_t)max_exclusive - (int64_t)min_inclusive;
    if (span > (int64_t)INT32_MAX)
        return 0;
    return 1;
}

static int32_t i32_mul_wrap(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

int tr_worldgen_pass_rock_layer_caves(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t extra;
    int32_t n;
    int32_t y_lo = 0;
    int32_t area;
    int remix;
    int body;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    remix = sim->identity.remix ? 1 : 0;

    area = i32_mul_wrap(max_x, max_y);
    count = tr_f64_to_i32((double)area * 0.00013);
    if (remix)
        count = tr_f64_to_i32((double)count * 1.1);

    extra = 0;
    if (remix)
        extra = tr_f64_to_i32((double)area * 0.00013 * 0.4);

    body = sim->gen_rock_layer_high <= (double)max_y;
    if ((count > 0 || extra > 0) && body) {
        if (!conv_i32(sim->gen_rock_layer_high, &y_lo))
            return TR_WG_ERR_RANGE;
        if (!range_ok(0, max_x) || !range_ok(y_lo, max_y))
            return TR_WG_ERR_RANGE;
    }

    for (n = 0; n < count; n++) {
        int32_t type11;
        int32_t str;
        int32_t steps;
        int32_t x;
        int32_t y;
        int rc;

        if (!(sim->gen_rock_layer_high <= (double)max_y))
            continue;

        type11 = -1;
        if (tr_rng_next_max(rng, 10, SITE_RL_TYPE) == 0)
            type11 = -2;

        str = tr_rng_next_range(rng, 6, 20, SITE_RL_STR);
        steps = tr_rng_next_range(rng, 50, 300, SITE_RL_STEPS);
        if (remix) {
            str = tr_f64_to_i32((double)str * 0.7);
            steps = tr_f64_to_i32((double)steps * 0.7);
        }
        x = tr_rng_next_range(rng, 0, max_x, SITE_RL_X);
        y = tr_rng_next_range(rng, y_lo, max_y, SITE_RL_Y);
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, type11,
                                     false, 0.0, 0.0, false, true, -1);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (remix) {
        for (n = 0; n < extra; n++) {
            int32_t type12;
            int32_t str;
            int32_t steps;
            double speed_x;
            double speed_y;
            int32_t x;
            int32_t y;
            int rc;

            if (!(sim->gen_rock_layer_high <= (double)max_y))
                continue;

            type12 = -1;
            if (tr_rng_next_max(rng, 10, SITE_RL_TYPE2) == 0)
                type12 = -2;

            str = tr_rng_next_range(rng, 7, 26, SITE_RL_STR2);
            steps = tr_rng_next_range(rng, 50, 200, SITE_RL_STEPS2);
            speed_x = (double)tr_rng_next_range(rng, 100, 221, SITE_RL_SPEED)
                * 0.1;
            speed_y = (double)tr_rng_next_range(rng, -10, 11, SITE_RL_ANGLE)
                * 0.02;
            x = tr_rng_next_range(rng, 0, max_x, SITE_RL_X2);
            y = tr_rng_next_range(rng, y_lo, max_y, SITE_RL_Y2);
            rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, type12,
                                         false, speed_x, speed_y, true, true,
                                         -1);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, type12,
                                         false, 0.0 - speed_x, 0.0 - speed_y,
                                         true, true, -1);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
