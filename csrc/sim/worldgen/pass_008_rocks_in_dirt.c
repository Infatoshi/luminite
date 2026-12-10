#include "terraria/worldgen_pass_008_rocks_in_dirt.h"

#include <math.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_STONE = 1,
    SITE_P8_X = 8000,
    SITE_P8_Y_LOW = 8001,
    SITE_P8_STR_LOW = 8002,
    SITE_P8_STEPS_LOW = 8003,
    SITE_P8_Y_MID = 8004,
    SITE_P8_STR_MID = 8005,
    SITE_P8_STEPS_MID = 8006,
    SITE_P8_Y_HIGH = 8007,
    SITE_P8_STR_HIGH = 8008,
    SITE_P8_STEPS_HIGH = 8009
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int range_throws(int32_t lo, int32_t hi)
{
    return lo > hi;
}

static int y_minus_10_ok(int32_t y, int32_t max_y)
{
    int32_t a = cs_add(y, -10);
    return a >= 0 && a < max_y;
}

static int mid_probe_ok(int32_t lo, int32_t hi, int32_t max_y)
{
    int32_t y_min;
    int32_t y_max;

    if (range_throws(lo, hi))
        return 0;
    if (lo < hi) {
        y_min = lo;
        y_max = cs_add(hi, -1);
    } else {
        y_min = lo;
        y_max = lo;
    }
    return y_minus_10_ok(y_min, max_y) && y_minus_10_ok(y_max, max_y);
}

static int count_finite(double n)
{
    return isfinite(n) && n <= (double)INT32_MAX;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int run_stone(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t strength,
                     int32_t steps)
{
    return tr_worldgen_tile_runner(sim, x, y, (double)strength, steps,
                                   TR_TILE_STONE, false, 0.0, 0.0, false, true,
                                   -1);
}

int tr_worldgen_pass_rocks_in_dirt(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t y1_hi;
    int32_t y2_lo;
    int32_t y2_hi;
    int32_t y3_lo;
    int32_t y3_hi;
    double num1;
    double num2;
    double num3;
    int32_t i;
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

    area = cs_mul(max_x, max_y);
    y1_hi = cs_add(tr_f64_to_i32(sim->gen_world_surface_low), 1);
    y2_lo = tr_f64_to_i32(sim->gen_world_surface_low);
    y2_hi = cs_add(tr_f64_to_i32(sim->gen_world_surface_high), 1);
    y3_lo = tr_f64_to_i32(sim->gen_world_surface_high);
    y3_hi = cs_add(tr_f64_to_i32(sim->gen_rock_layer_high), 1);

    num1 = (double)area * 0.00015;
    num2 = (double)area * 0.0002;
    num3 = (double)area * 0.0045;
    if (!count_finite(num1) || !count_finite(num2) || !count_finite(num3))
        return TR_WG_ERR_RANGE;

    if (num1 > 0.0 && range_throws(0, y1_hi))
        return TR_WG_ERR_RANGE;
    if (num2 > 0.0) {
        if (range_throws(y2_lo, y2_hi))
            return TR_WG_ERR_RANGE;
        if (!mid_probe_ok(y2_lo, y2_hi, max_y))
            return TR_WG_ERR_RANGE;
    }
    if (num3 > 0.0 && range_throws(y3_lo, y3_hi))
        return TR_WG_ERR_RANGE;

    rng = &sim->gen_rand;

    for (i = 0; (double)i < num1; i++) {
        int32_t x = tr_rng_next_range(rng, 0, max_x, SITE_P8_X);
        int32_t y = tr_rng_next_range(rng, 0, y1_hi, SITE_P8_Y_LOW);
        int32_t strength = tr_rng_next_range(rng, 4, 15, SITE_P8_STR_LOW);
        int32_t steps = tr_rng_next_range(rng, 5, 40, SITE_P8_STEPS_LOW);
        rc = run_stone(sim, x, y, strength, steps);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (i = 0; (double)i < num2; i++) {
        int32_t x = tr_rng_next_range(rng, 0, max_x, SITE_P8_X);
        int32_t y = tr_rng_next_range(rng, y2_lo, y2_hi, SITE_P8_Y_MID);
        int32_t y10;
        int32_t strength;
        int32_t steps;

        y10 = cs_add(y, -10);
        if (y10 < 0 || y10 >= max_y || x < 0 || x >= max_x)
            return TR_WG_ERR_RANGE;
        if (!tile_active(world, x, y10))
            y = tr_rng_next_range(rng, y2_lo, y2_hi, SITE_P8_Y_MID);

        strength = tr_rng_next_range(rng, 4, 10, SITE_P8_STR_MID);
        steps = tr_rng_next_range(rng, 5, 30, SITE_P8_STEPS_MID);
        rc = run_stone(sim, x, y, strength, steps);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (i = 0; (double)i < num3; i++) {
        int32_t x = tr_rng_next_range(rng, 0, max_x, SITE_P8_X);
        int32_t y = tr_rng_next_range(rng, y3_lo, y3_hi, SITE_P8_Y_HIGH);
        int32_t strength = tr_rng_next_range(rng, 2, 7, SITE_P8_STR_HIGH);
        int32_t steps = tr_rng_next_range(rng, 2, 23, SITE_P8_STEPS_HIGH);
        rc = run_stone(sim, x, y, strength, steps);
        if (rc != TR_WG_OK)
            return rc;
    }

    return TR_WG_OK;
}
