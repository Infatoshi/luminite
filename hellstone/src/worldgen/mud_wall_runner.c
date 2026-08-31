#include "terraria/worldgen_mud_wall_runner.h"

#include <math.h>

#include "terraria/numeric.h"

enum {
    SITE_MWR_STRENGTH = 1850,
    SITE_MWR_STEPS = 1851,
    SITE_MWR_VEL_X = 1852,
    SITE_MWR_VEL_Y = 1853,
    SITE_MWR_CELL = 1854,
    SITE_MWR_ACCEL_X = 1855,
    SITE_MWR_ACCEL_Y = 1856
};

int tr_worldgen_mud_wall_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    double strength;
    double steps;
    double remain;
    double pos_x;
    double pos_y;
    double vel_x;
    double vel_y;

    if (sim == NULL || sim->world == NULL || sim->world->wall_type == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    if (world->width <= 0 || world->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;

    rng = &sim->gen_rand;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;

    strength = (double)tr_rng_next_range(rng, 8, 21, SITE_MWR_STRENGTH);
    steps = (double)tr_rng_next_range(rng, 8, 33, SITE_MWR_STEPS);
    remain = steps;
    pos_x = (double)i;
    pos_y = (double)j;
    vel_x = (double)tr_rng_next_range(rng, -10, 11, SITE_MWR_VEL_X) * 0.1;
    vel_y = (double)tr_rng_next_range(rng, -10, 11, SITE_MWR_VEL_Y) * 0.1;

    while (strength > 0.0 && remain > 0.0) {
        double radius;
        int32_t x0;
        int32_t x1;
        int32_t y0;
        int32_t y1;
        int32_t k;

        radius = strength * (remain / steps);
        remain -= 1.0;
        x0 = tr_f64_to_i32(pos_x - radius * 0.5);
        x1 = tr_f64_to_i32(pos_x + radius * 0.5);
        y0 = tr_f64_to_i32(pos_y - radius * 0.5);
        y1 = tr_f64_to_i32(pos_y + radius * 0.5);
        if (x0 < 0)
            x0 = 0;
        if (x1 > max_x)
            x1 = max_x;
        if (y0 < 0)
            y0 = 0;
        if (y1 > max_y)
            y1 = max_y;

        for (k = x0; k < x1; k++) {
            int32_t l;
            for (l = y0; l < y1; l++) {
                double manhattan;
                int32_t jitter;
                double thresh;

                manhattan = fabs((double)k - pos_x) + fabs((double)l - pos_y);
                jitter = tr_rng_next_range(rng, -10, 11, SITE_MWR_CELL);
                thresh = strength * 0.5 * (1.0 + (double)jitter * 0.015);
                if (manhattan < thresh
                    && (double)l > sim->main_world_surface) {
                    if (k < 0 || l < 0 || k >= world->width
                        || l >= world->height)
                        return TR_WG_ERR_RANGE;
                    world->wall_type[tr_tile_id(world, k, l)] = (uint16_t)0;
                }
            }
        }

        pos_x += vel_x;
        pos_y += vel_y;
        vel_x += (double)tr_rng_next_range(rng, -10, 11, SITE_MWR_ACCEL_X) * 0.05;
        if (vel_x > 1.0)
            vel_x = 1.0;
        if (vel_x < -1.0)
            vel_x = -1.0;
        vel_y += (double)tr_rng_next_range(rng, -10, 11, SITE_MWR_ACCEL_Y) * 0.05;
        if (vel_y > 1.0)
            vel_y = 1.0;
        if (vel_y < -1.0)
            vel_y = -1.0;
    }

    return TR_WG_OK;
}
