#include "terraria/worldgen_pass_012_dirt_layer_caves.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_DL_TYPE = 1200,
    SITE_DL_X = 1201,
    SITE_DL_Y = 1202,
    SITE_DL_STR = 1203,
    SITE_DL_STEPS = 1204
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

static int32_t reject_cap(int32_t max_x)
{
    int64_t cap = (int64_t)max_x * 8 + 16;

    if (cap < 16)
        cap = 16;
    if (cap > (int64_t)TR_WG_RNG_CALL_CAP)
        cap = (int64_t)TR_WG_RNG_CALL_CAP;
    return (int32_t)cap;
}

static int32_t i32_mul_wrap(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int32_t i32_sub_wrap(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int dirt_reject(int32_t x, int32_t y, int32_t max_x, int32_t avoid,
                       double world_surface_high, double main_world_surface)
{
    int32_t right = i32_sub_wrap(max_x, avoid);
    int beach = (x < avoid || x > right) && (double)y < world_surface_high;
    int mid = (double)x >= (double)max_x * 0.45
        && (double)x <= (double)max_x * 0.55
        && (double)y < main_world_surface;

    return beach || mid;
}

int tr_worldgen_pass_dirt_layer_caves(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t n;
    int32_t y_lo = 0;
    int32_t y_hi = 0;
    int32_t rock_high_i = 0;
    int32_t cap;
    int32_t area;
    double world_surface_high;
    int remix;
    int body;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    remix = sim->identity.remix ? 1 : 0;
    world_surface_high = sim->gen_world_surface_high;

    area = i32_mul_wrap(max_x, max_y);
    count = tr_f64_to_i32((double)area * 3e-05);
    if (remix)
        count = (int32_t)((uint32_t)count * 2u);

    body = sim->gen_rock_layer_high <= (double)max_y;
    if (count > 0 && body) {
        if (!conv_i32(sim->gen_world_surface_low, &y_lo))
            return TR_WG_ERR_RANGE;
        if (!conv_i32(sim->gen_rock_layer_high, &rock_high_i))
            return TR_WG_ERR_RANGE;
        if (rock_high_i == INT32_MAX)
            return TR_WG_ERR_RANGE;
        y_hi = rock_high_i + 1;
        if (!range_ok(0, max_x) || !range_ok(y_lo, y_hi))
            return TR_WG_ERR_RANGE;
    }

    cap = reject_cap(max_x);
    for (n = 0; n < count; n++) {
        int32_t type13;
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;
        int32_t retries;
        int rc;

        if (!(sim->gen_rock_layer_high <= (double)max_y))
            continue;

        type13 = -1;
        if (tr_rng_next_max(rng, 6, SITE_DL_TYPE) == 0)
            type13 = -2;

        x = tr_rng_next_range(rng, 0, max_x, SITE_DL_X);
        y = tr_rng_next_range(rng, y_lo, y_hi, SITE_DL_Y);
        retries = 0;
        while (dirt_reject(x, y, max_x, sim->small_holes_beach_avoidance,
                           world_surface_high, sim->main_world_surface)) {
            retries++;
            if (retries > cap)
                return TR_WG_ERR_RANGE;
            x = tr_rng_next_range(rng, 0, max_x, SITE_DL_X);
            y = tr_rng_next_range(rng, y_lo, y_hi, SITE_DL_Y);
        }

        str = tr_rng_next_range(rng, 5, 15, SITE_DL_STR);
        steps = tr_rng_next_range(rng, 30, 200, SITE_DL_STEPS);
        if (remix) {
            str = tr_f64_to_i32((double)str * 1.1);
            steps = tr_f64_to_i32((double)steps * 1.9);
        }
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, type13,
                                     false, 0.0, 0.0, false, true, -1);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
