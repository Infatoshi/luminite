#include "terraria/worldgen_pass_011_small_holes.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_SH_TYPE = 1100,
    SITE_SH_X = 1101,
    SITE_SH_Y = 1102,
    SITE_SH_STR = 1103,
    SITE_SH_STEPS = 1104,
    SITE_SH_STR2 = 1105,
    SITE_SH_STEPS2 = 1106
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

static int tenth_reject(int32_t x, int32_t y, int32_t max_x,
                        double gen_world_surface)
{
    /* Oracle keeps this predicate even though x cannot satisfy both. */
    return (double)x < (double)max_x * 0.2
        && (double)x > (double)max_x * 0.8
        && (double)y < gen_world_surface;
}

static int classic_reject(int32_t x, int32_t y, int32_t max_x, int32_t avoid,
                          double world_surface_high2, double gen_world_surface)
{
    int32_t right = i32_sub_wrap(max_x, avoid);
    int beach = (x < avoid || x > right) && (double)y < world_surface_high2;
    int mid = (double)x > (double)max_x * 0.45
        && (double)x < (double)max_x * 0.55
        && (double)y < gen_world_surface;

    return beach || mid;
}

static int call_runner(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                       int32_t strength, int32_t steps, int32_t type)
{
    return tr_worldgen_tile_runner(sim, x, y, (double)strength, steps, type,
                                   false, 0.0, 0.0, false, true, -1);
}

int tr_worldgen_pass_small_holes(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t n;
    int32_t y_lo = 0;
    int32_t cap;
    int32_t area;
    double world_surface_high2;
    int remix;
    int tenth;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    remix = sim->identity.remix ? 1 : 0;
    tenth = sim->identity.tenth_anniversary ? 1 : 0;
    world_surface_high2 = sim->gen_world_surface_high;

    area = i32_mul_wrap(max_x, max_y);
    count = tr_f64_to_i32((double)area * 0.0015);

    if (count > 0) {
        if (!conv_i32(world_surface_high2, &y_lo))
            return TR_WG_ERR_RANGE;
        if (!range_ok(0, max_x) || !range_ok(y_lo, max_y))
            return TR_WG_ERR_RANGE;
    }

    cap = reject_cap(max_x);
    for (n = 0; n < count; n++) {
        int32_t type14 = -1;
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;
        int32_t retries;
        int rc;

        if (tr_rng_next_max(rng, 5, SITE_SH_TYPE) == 0)
            type14 = -2;

        x = tr_rng_next_range(rng, 0, max_x, SITE_SH_X);
        y = tr_rng_next_range(rng, y_lo, max_y, SITE_SH_Y);
        retries = 0;
        if (!remix && tenth) {
            while (tenth_reject(x, y, max_x, sim->gen_world_surface)) {
                retries++;
                if (retries > cap)
                    return TR_WG_ERR_RANGE;
                x = tr_rng_next_range(rng, 0, max_x, SITE_SH_X);
                y = tr_rng_next_range(rng, y_lo, max_y, SITE_SH_Y);
            }
        } else {
            while (classic_reject(x, y, max_x, sim->small_holes_beach_avoidance,
                                  world_surface_high2,
                                  sim->gen_world_surface)) {
                retries++;
                if (retries > cap)
                    return TR_WG_ERR_RANGE;
                x = tr_rng_next_range(rng, 0, max_x, SITE_SH_X);
                y = tr_rng_next_range(rng, y_lo, max_y, SITE_SH_Y);
            }
        }

        str = tr_rng_next_range(rng, 2, 5, SITE_SH_STR);
        steps = tr_rng_next_range(rng, 2, 20, SITE_SH_STEPS);
        if (remix && (double)y > sim->main_rock_layer) {
            str = tr_f64_to_i32((double)str * 0.8);
            steps = tr_f64_to_i32((double)steps * 0.9);
        }
        rc = call_runner(sim, x, y, str, steps, type14);
        if (rc != TR_WG_OK)
            return rc;

        x = tr_rng_next_range(rng, 0, max_x, SITE_SH_X);
        y = tr_rng_next_range(rng, y_lo, max_y, SITE_SH_Y);
        retries = 0;
        while (classic_reject(x, y, max_x, sim->small_holes_beach_avoidance,
                              world_surface_high2, sim->gen_world_surface)) {
            retries++;
            if (retries > cap)
                return TR_WG_ERR_RANGE;
            x = tr_rng_next_range(rng, 0, max_x, SITE_SH_X);
            y = tr_rng_next_range(rng, y_lo, max_y, SITE_SH_Y);
        }

        str = tr_rng_next_range(rng, 8, 15, SITE_SH_STR2);
        steps = tr_rng_next_range(rng, 7, 30, SITE_SH_STEPS2);
        if (remix && (double)y > sim->main_rock_layer) {
            str = tr_f64_to_i32((double)str * 0.7);
            steps = tr_f64_to_i32((double)steps * 0.9);
        }
        rc = call_runner(sim, x, y, str, steps, type14);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
