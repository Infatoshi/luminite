#include "terraria/worldgen_pass_009_dirt_in_rocks.h"

#include <math.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    SITE_P9_X = 9000,
    SITE_P9_Y = 9001,
    SITE_P9_STR = 9002,
    SITE_P9_STEPS = 9003,
    SITE_P9_REMIX_JITTER = 9004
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

static int count_finite(double n)
{
    return isfinite(n) && n <= (double)INT32_MAX;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_dirt_in_rocks(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t y_lo;
    double num;
    int32_t i;
    int32_t x;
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
    y_lo = tr_f64_to_i32(sim->gen_rock_layer_low);
    num = (double)area * 0.005;
    if (!count_finite(num))
        return TR_WG_ERR_RANGE;

    if (num > 0.0 && range_throws(y_lo, max_y))
        return TR_WG_ERR_RANGE;

    if (sim->identity.remix) {
        int32_t surface_i = tr_f64_to_i32(sim->main_world_surface);
        int32_t jitter;
        for (jitter = -1; jitter < 3; jitter++) {
            int32_t y0 = cs_add(surface_i, jitter);
            if (y0 < 0)
                return TR_WG_ERR_RANGE;
        }
    }

    rng = &sim->gen_rand;

    for (i = 0; (double)i < num; i++) {
        int32_t rx = tr_rng_next_range(rng, 0, max_x, SITE_P9_X);
        int32_t ry = tr_rng_next_range(rng, y_lo, max_y, SITE_P9_Y);
        int32_t strength = tr_rng_next_range(rng, 2, 6, SITE_P9_STR);
        int32_t steps = tr_rng_next_range(rng, 2, 40, SITE_P9_STEPS);
        rc = tr_worldgen_tile_runner(sim, rx, ry, (double)strength, steps,
                                     TR_TILE_DIRT, false, 0.0, 0.0, false, true,
                                     -1);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (!sim->identity.remix)
        return TR_WG_OK;

    for (x = 0; x < max_x; x++) {
        int32_t jitter = tr_rng_next_range(rng, -1, 3, SITE_P9_REMIX_JITTER);
        int32_t y = cs_add(tr_f64_to_i32(sim->main_world_surface), jitter);
        for (; y < max_y; y++) {
            size_t id;
            uint16_t type;
            if (y < 0 || x < 0 || x >= max_x)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(world, x, y);
            if (!tile_active(world, x, y))
                continue;
            type = world->tile_type[id];
            if (type == (uint16_t)TR_TILE_DIRT)
                world->tile_type[id] = (uint16_t)TR_TILE_STONE;
            else if (type == (uint16_t)TR_TILE_STONE)
                world->tile_type[id] = (uint16_t)TR_TILE_DIRT;
        }
    }

    return TR_WG_OK;
}
