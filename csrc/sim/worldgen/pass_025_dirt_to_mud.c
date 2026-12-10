#include "terraria/worldgen_pass_025_dirt_to_mud.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_SAND = 53,
    TR_TILE_MUD = 59,
    SITE_P25_X = 2500,
    SITE_P25_Y_CLASSIC = 2501,
    SITE_P25_Y_REMIX = 2502,
    SITE_P25_STR = 2503,
    SITE_P25_STEPS = 2504
};

static int32_t i32_mul_wrap(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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

static int range_throws(int32_t lo, int32_t hi)
{
    int64_t span;

    if (lo > hi)
        return 1;
    span = (int64_t)hi - (int64_t)lo;
    if (span > (int64_t)INT32_MAX)
        return 1;
    return 0;
}

static int count_finite(double n)
{
    return isfinite(n) && n <= (double)INT32_MAX;
}

int tr_worldgen_pass_dirt_to_mud(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t y_lo = 0;
    int32_t y_hi = 0;
    int32_t i;
    double count;
    int remix;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->liquid == NULL
        || sim->world->visibility == NULL || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;

    area = i32_mul_wrap(max_x, max_y);
    count = (double)area * 0.001;
    if (!count_finite(count))
        return TR_WG_ERR_RANGE;

    remix = sim->identity.remix ? 1 : 0;
    if (count > 0.0) {
        if (remix) {
            if (!conv_i32(sim->main_world_surface, &y_lo))
                return TR_WG_ERR_RANGE;
            if (!conv_i32(sim->gen_rock_layer_low, &y_hi))
                return TR_WG_ERR_RANGE;
        } else {
            if (!conv_i32(sim->gen_rock_layer_low, &y_lo))
                return TR_WG_ERR_RANGE;
            y_hi = max_y;
        }
        if (range_throws(0, max_x) || range_throws(y_lo, y_hi))
            return TR_WG_ERR_RANGE;
    }

    rng = &sim->gen_rand;
    for (i = 0; (double)i < count; i++) {
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;
        int rc;

        x = tr_rng_next_range(rng, 0, max_x, SITE_P25_X);
        if (remix)
            y = tr_rng_next_range(rng, y_lo, y_hi, SITE_P25_Y_REMIX);
        else
            y = tr_rng_next_range(rng, y_lo, y_hi, SITE_P25_Y_CLASSIC);
        str = tr_rng_next_range(rng, 2, 6, SITE_P25_STR);
        steps = tr_rng_next_range(rng, 2, 40, SITE_P25_STEPS);
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, TR_TILE_MUD,
                                     false, 0.0, 0.0, false, true, TR_TILE_SAND);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
