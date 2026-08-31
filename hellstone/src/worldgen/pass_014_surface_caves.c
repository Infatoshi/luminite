#include "terraria/worldgen_pass_014_surface_caves.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_cave_tunnels.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_SC_X1 = 1400,
    SITE_SC_STR1 = 1401,
    SITE_SC_STEPS1 = 1402,
    SITE_SC_SPEED1 = 1403,
    SITE_SC_X2 = 1404,
    SITE_SC_STR2 = 1405,
    SITE_SC_STEPS2 = 1406,
    SITE_SC_SPEED2 = 1407,
    SITE_SC_X3 = 1408,
    SITE_SC_STR3A = 1409,
    SITE_SC_STEPS3A = 1410,
    SITE_SC_SPEED3A = 1411,
    SITE_SC_STR3B = 1412,
    SITE_SC_STEPS3B = 1413,
    SITE_SC_SPEED3B = 1414,
    SITE_SC_STR3C = 1415,
    SITE_SC_STEPS3C = 1416,
    SITE_SC_SPEED3C = 1417,
    SITE_SC_X4 = 1418,
    SITE_SC_STR4 = 1419,
    SITE_SC_STEPS4 = 1420,
    SITE_SC_CV_X = 1421,
    SITE_SC_CV_Y = 1422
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

static int surface_reject(int32_t x, int32_t max_x, int32_t left, int32_t right,
                          double lo, double hi)
{
    int mid = (double)x > (double)max_x * lo
        && (double)x < (double)max_x * hi;

    return mid || x < left || x > right;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int pick_x(tr_rng_stream_t *rng, int32_t max_x, int32_t left,
                  int32_t right, double lo, double hi, uint32_t site,
                  int32_t cap, int32_t *out)
{
    int32_t x;
    int32_t retries = 0;

    if (!range_ok(0, max_x))
        return TR_WG_ERR_RANGE;
    x = tr_rng_next_range(rng, 0, max_x, site);
    while (surface_reject(x, max_x, left, right, lo, hi)) {
        retries++;
        if (retries > cap)
            return TR_WG_ERR_RANGE;
        x = tr_rng_next_range(rng, 0, max_x, site);
    }
    *out = x;
    return TR_WG_OK;
}

static int find_surface_y(const tr_worldgen_sim_t *sim, int32_t x, int32_t *out_y)
{
    const tr_world_t *world = sim->world;
    int32_t max_y = world->height;
    int32_t y = 0;

    if (x < 0 || x >= world->width)
        return TR_WG_ERR_RANGE;
    for (; (double)y < sim->gen_world_surface_high; ) {
        if (y < 0 || y >= max_y)
            return TR_WG_ERR_RANGE;
        if (tile_active(world, x, y)) {
            *out_y = y;
            return TR_WG_OK;
        }
        if (y == INT32_MAX)
            return TR_WG_ERR_RANGE;
        y = (int32_t)((uint32_t)y + 1u);
    }
    *out_y = -1;
    return TR_WG_OK;
}

static int run_speed_runner(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int32_t str_lo, int32_t str_hi, uint32_t str_site,
                            int32_t step_lo, int32_t step_hi, uint32_t step_site,
                            uint32_t speed_site, double speed_y)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t str;
    int32_t steps;
    double speed_x;

    str = tr_rng_next_range(rng, str_lo, str_hi, str_site);
    steps = tr_rng_next_range(rng, step_lo, step_hi, step_site);
    speed_x = (double)tr_rng_next_range(rng, -10, 11, speed_site) * 0.1;
    return tr_worldgen_tile_runner(sim, x, y, (double)str, steps, -1, false,
                                   speed_x, speed_y, false, true, -1);
}

int tr_worldgen_pass_surface_caves(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t n;
    int32_t count_a;
    int32_t count_b;
    int32_t count_c;
    int32_t count_d;
    int32_t left;
    int32_t right;
    int32_t cap;
    int32_t remix;
    double scale;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    remix = sim->identity.remix ? 1 : 0;
    left = cs_add(sim->left_beach_end, 20);
    right = cs_sub(sim->right_beach_start, 20);
    cap = reject_cap(max_x);

    count_a = tr_f64_to_i32((double)max_x * 0.002);
    count_b = tr_f64_to_i32((double)max_x * 0.0007);
    count_c = tr_f64_to_i32((double)max_x * 0.0003);
    if (remix) {
        count_a = cs_mul(count_a, 3);
        count_b = cs_mul(count_b, 3);
        count_c = cs_mul(count_c, 3);
    }
    count_d = tr_f64_to_i32((double)max_x * 0.0004);

    for (n = 0; n < count_a; n++) {
        int32_t x;
        int32_t y;
        int rc;

        rc = pick_x(rng, max_x, left, right, 0.45, 0.55, SITE_SC_X1, cap, &x);
        if (rc != TR_WG_OK)
            return rc;
        rc = find_surface_y(sim, x, &y);
        if (rc != TR_WG_OK)
            return rc;
        if (y < 0)
            continue;
        rc = run_speed_runner(sim, x, y, 3, 6, SITE_SC_STR1, 5, 50,
                              SITE_SC_STEPS1, SITE_SC_SPEED1, 1.0);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (n = 0; n < count_b; n++) {
        int32_t x;
        int32_t y;
        int rc;

        rc = pick_x(rng, max_x, left, right, 0.43, 0.5700000000000001,
                    SITE_SC_X2, cap, &x);
        if (rc != TR_WG_OK)
            return rc;
        rc = find_surface_y(sim, x, &y);
        if (rc != TR_WG_OK)
            return rc;
        if (y < 0)
            continue;
        rc = run_speed_runner(sim, x, y, 10, 15, SITE_SC_STR2, 50, 130,
                              SITE_SC_STEPS2, SITE_SC_SPEED2, 2.0);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (n = 0; n < count_c; n++) {
        int32_t x;
        int32_t y;
        int rc;

        rc = pick_x(rng, max_x, left, right, 0.4, 0.6, SITE_SC_X3, cap, &x);
        if (rc != TR_WG_OK)
            return rc;
        rc = find_surface_y(sim, x, &y);
        if (rc != TR_WG_OK)
            return rc;
        if (y < 0)
            continue;
        rc = run_speed_runner(sim, x, y, 12, 25, SITE_SC_STR3A, 150, 500,
                              SITE_SC_STEPS3A, SITE_SC_SPEED3A, 4.0);
        if (rc != TR_WG_OK)
            return rc;
        rc = run_speed_runner(sim, x, y, 8, 17, SITE_SC_STR3B, 60, 200,
                              SITE_SC_STEPS3B, SITE_SC_SPEED3B, 2.0);
        if (rc != TR_WG_OK)
            return rc;
        rc = run_speed_runner(sim, x, y, 5, 13, SITE_SC_STR3C, 40, 170,
                              SITE_SC_STEPS3C, SITE_SC_SPEED3C, 2.0);
        if (rc != TR_WG_OK)
            return rc;
    }

    for (n = 0; n < count_d; n++) {
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;
        int rc;

        rc = pick_x(rng, max_x, left, right, 0.4, 0.6, SITE_SC_X4, cap, &x);
        if (rc != TR_WG_OK)
            return rc;
        rc = find_surface_y(sim, x, &y);
        if (rc != TR_WG_OK)
            return rc;
        if (y < 0)
            continue;
        str = tr_rng_next_range(rng, 7, 12, SITE_SC_STR4);
        steps = tr_rng_next_range(rng, 150, 250, SITE_SC_STEPS4);
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, -1, false,
                                     0.0, 1.0, true, true, -1);
        if (rc != TR_WG_OK)
            return rc;
    }

    scale = (double)max_x / 4200.0;
    for (n = 0; (double)n < 5.0 * scale; n++) {
        int32_t y_lo;
        int32_t y_hi;
        int32_t x_lo;
        int32_t x_hi;
        int32_t cx;
        int32_t cy;
        int rc;

        y_lo = tr_f64_to_i32(sim->main_rock_layer);
        y_hi = cs_sub(max_y, 400);
        if (y_lo >= y_hi)
            y_lo = cs_add(y_hi, -1);
        x_lo = sim->surface_caves_beach_avoidance2;
        x_hi = cs_sub(max_x, sim->surface_caves_beach_avoidance2);
        if (x_lo > x_hi)
            continue;
        cx = tr_rng_next_range(rng, x_lo, x_hi, SITE_SC_CV_X);
        if (y_lo > y_hi)
            continue;
        cy = tr_rng_next_range(rng, y_lo, y_hi, SITE_SC_CV_Y);
        rc = tr_worldgen_caverer(sim, cx, cy);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
