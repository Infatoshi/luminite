#include "terraria/worldgen_pass_028_webs.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_COBWEB = 51,
    SITE_P28_X = 28000,
    SITE_P28_Y = 28001,
    SITE_P28_DIR = 28002,
    SITE_P28_STR = 28003,
    SITE_P28_STEPS = 28004
};

static int32_t i32_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t i32_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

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

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_wall(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int wall_or_below_surface(const tr_world_t *w, int32_t x, int32_t y,
                                 double world_surface)
{
    if ((double)y > world_surface)
        return 1;
    if (!in_world(w, x, y))
        return -1;
    return tile_wall(w, x, y) != 0;
}

int tr_worldgen_pass_webs(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t count;
    int32_t n;
    int32_t x_hi;
    int32_t y_lo = 0;
    int32_t y_hi;
    int32_t surf_lo = 0;
    int32_t x_edge;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    area = i32_mul(max_x, max_y);
    count = tr_f64_to_i32((double)area * 0.0006);
    x_hi = i32_add(max_x, -20);
    y_hi = i32_add(max_y, -20);
    x_edge = i32_add(max_x, -10);

    if (count > 0) {
        if (!conv_i32(sim->gen_world_surface_high, &y_lo))
            return TR_WG_ERR_RANGE;
        if (!conv_i32(sim->gen_world_surface_low, &surf_lo))
            return TR_WG_ERR_RANGE;
        if (!range_ok(20, x_hi) || !range_ok(y_lo, y_hi))
            return TR_WG_ERR_RANGE;
    }

    for (n = 0; n < count; n++) {
        int32_t x = tr_rng_next_range(rng, 20, x_hi, SITE_P28_X);
        int32_t y = tr_rng_next_range(rng, y_lo, y_hi, SITE_P28_Y);
        int32_t dir;
        int32_t str;
        int32_t steps;
        int gate;
        int rc;

        if (n < sim->num_mcaves) {
            if (sim->m_cave_x == NULL || sim->m_cave_y == NULL)
                return TR_WG_ERR_INVAL;
            if (n >= sim->m_cave_cap)
                return TR_WG_ERR_RANGE;
            x = sim->m_cave_x[n];
            y = sim->m_cave_y[n];
        }

        if (!in_world(world, x, y))
            return TR_WG_ERR_RANGE;
        if (tile_active(world, x, y))
            continue;
        gate = wall_or_below_surface(world, x, y, sim->main_world_surface);
        if (gate < 0)
            return TR_WG_ERR_RANGE;
        if (!gate)
            continue;

        for (;;) {
            if (!in_world(world, x, y))
                return TR_WG_ERR_RANGE;
            if (tile_active(world, x, y))
                break;
            if (!(y > surf_lo))
                break;
            y = i32_add(y, -1);
        }
        y = i32_add(y, 1);

        dir = 1;
        if (tr_rng_next_max(rng, 2, SITE_P28_DIR) == 0)
            dir = -1;

        for (;;) {
            if (!in_world(world, x, y))
                return TR_WG_ERR_RANGE;
            if (tile_active(world, x, y))
                break;
            if (!(x > 10 && x < x_edge))
                break;
            x = i32_add(x, dir);
        }
        x = i32_add(x, -dir);

        gate = wall_or_below_surface(world, x, y, sim->main_world_surface);
        if (gate < 0)
            return TR_WG_ERR_RANGE;
        if (!gate)
            continue;

        str = tr_rng_next_range(rng, 4, 11, SITE_P28_STR);
        steps = tr_rng_next_range(rng, 2, 4, SITE_P28_STEPS);
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps,
                                     TR_TILE_COBWEB, true, (double)dir, -1.0,
                                     false, false, -1);
        if (rc != TR_WG_OK)
            return rc;
    }

    return TR_WG_OK;
}
