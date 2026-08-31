#include "terraria/worldgen_pass_026_silt.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_SILT = 123,
    TR_WALL_SANDSTONE = 187,
    TR_WALL_HARDENED_SAND = 216,
    SITE_P26_X = 2600,
    SITE_P26_Y_CLASSIC = 2601,
    SITE_P26_Y_REMIX = 2602,
    SITE_P26_STR1 = 2603,
    SITE_P26_STEPS1 = 2604,
    SITE_P26_STR2 = 2605,
    SITE_P26_STEPS2 = 2606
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

static int silt_place(tr_worldgen_sim_t *sim, int remix, int32_t y_classic_lo,
                      int32_t y_remix_lo, int32_t y_remix_hi, int32_t str_lo,
                      int32_t str_hi, uint32_t site_str, int32_t steps_lo,
                      int32_t steps_hi, uint32_t site_steps)
{
    tr_world_t *world = sim->world;
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t max_x = world->width;
    int32_t max_y = world->height;
    int32_t x;
    int32_t y;
    uint16_t wall;
    int32_t str;
    int32_t steps;
    int rc;

    x = tr_rng_next_range(rng, 0, max_x, SITE_P26_X);
    y = tr_rng_next_range(rng, y_classic_lo, max_y, SITE_P26_Y_CLASSIC);
    if (remix)
        y = tr_rng_next_range(rng, y_remix_lo, y_remix_hi, SITE_P26_Y_REMIX);
    if (x < 0 || y < 0 || x >= max_x || y >= max_y)
        return TR_WG_ERR_RANGE;
    wall = world->wall_type[tr_tile_id(world, x, y)];
    if (wall != (uint16_t)TR_WALL_SANDSTONE
        && wall != (uint16_t)TR_WALL_HARDENED_SAND) {
        str = tr_rng_next_range(rng, str_lo, str_hi, site_str);
        steps = tr_rng_next_range(rng, steps_lo, steps_hi, site_steps);
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, TR_TILE_SILT,
                                     false, 0.0, 0.0, false, true, -1);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_silt(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t n1;
    int32_t n2;
    int32_t i;
    int32_t y_classic_lo = 0;
    int32_t y_remix_lo = 0;
    int32_t y_remix_hi = 0;
    double d1;
    double d2;
    int remix;
    int rc;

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
    d1 = (double)area * 0.0001;
    d2 = (double)area * 0.0005;
    if (!count_finite(d1) || !count_finite(d2))
        return TR_WG_ERR_RANGE;
    n1 = tr_f64_to_i32(d1);
    n2 = tr_f64_to_i32(d2);

    remix = sim->identity.remix ? 1 : 0;
    if (n1 > 0 || n2 > 0) {
        if (!conv_i32(sim->gen_rock_layer_high, &y_classic_lo))
            return TR_WG_ERR_RANGE;
        if (range_throws(0, max_x) || range_throws(y_classic_lo, max_y))
            return TR_WG_ERR_RANGE;
        if (remix) {
            if (!conv_i32(sim->main_world_surface, &y_remix_lo))
                return TR_WG_ERR_RANGE;
            if (!conv_i32(sim->main_rock_layer, &y_remix_hi))
                return TR_WG_ERR_RANGE;
            if (range_throws(y_remix_lo, y_remix_hi))
                return TR_WG_ERR_RANGE;
        }
    }

    for (i = 0; i < n1; i++) {
        rc = silt_place(sim, remix, y_classic_lo, y_remix_lo, y_remix_hi, 5, 12,
                        SITE_P26_STR1, 15, 50, SITE_P26_STEPS1);
        if (rc != TR_WG_OK)
            return rc;
    }
    for (i = 0; i < n2; i++) {
        rc = silt_place(sim, remix, y_classic_lo, y_remix_lo, y_remix_hi, 2, 5,
                        SITE_P26_STR2, 2, 5, SITE_P26_STEPS2);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
