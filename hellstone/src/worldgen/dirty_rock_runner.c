#include "terraria/worldgen_dirty_rock.h"

#include <math.h>

#include "terraria/numeric.h"

enum {
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_DIRT_UNSAFE1 = 59,
    SITE_DRR_STRENGTH = 4202,
    SITE_DRR_STEPS = 4203,
    SITE_DRR_VEL_X = 4204,
    SITE_DRR_VEL_Y = 4205,
    SITE_DRR_MANHATTAN = 4206,
    SITE_DRR_ACCEL_X = 4207,
    SITE_DRR_ACCEL_Y = 4208
};

void tr_worldgen_dirty_rock_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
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
        return;
    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return;

    strength = (double)tr_rng_next_range(rng, 2, 6, SITE_DRR_STRENGTH);
    steps = (double)tr_rng_next_range(rng, 5, 50, SITE_DRR_STEPS);
    remain = steps;
    pos_x = (double)i;
    pos_y = (double)j;
    vel_x = (double)tr_rng_next_range(rng, -10, 11, SITE_DRR_VEL_X) * 0.1;
    vel_y = (double)tr_rng_next_range(rng, -10, 11, SITE_DRR_VEL_Y) * 0.1;

    while (strength > 0.0 && remain > 0.0) {
        double radius;
        int32_t x0;
        int32_t x1;
        int32_t y0;
        int32_t y1;
        int32_t x;
        int32_t y;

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

        for (x = x0; x < x1; x++) {
            for (y = y0; y < y1; y++) {
                double jitter;
                size_t id;

                jitter = (double)tr_rng_next_range(rng, -10, 11, SITE_DRR_MANHATTAN)
                    * 0.015;
                /* Manhattan uses original strength, not the shrinking radius. */
                if (fabs((double)x - pos_x) + fabs((double)y - pos_y)
                    < strength * 0.5 * (1.0 + jitter)) {
                    id = tr_tile_id(world, x, y);
                    if (world->wall_type[id] == (uint16_t)TR_WALL_DIRT_UNSAFE)
                        world->wall_type[id] = (uint16_t)TR_WALL_DIRT_UNSAFE1;
                }
            }
        }

        pos_x += vel_x;
        pos_y += vel_y;
        vel_x += (double)tr_rng_next_range(rng, -10, 11, SITE_DRR_ACCEL_X) * 0.05;
        if (vel_x > 1.0)
            vel_x = 1.0;
        if (vel_x < -1.0)
            vel_x = -1.0;
        vel_y += (double)tr_rng_next_range(rng, -10, 11, SITE_DRR_ACCEL_Y) * 0.05;
        if (vel_y > 1.0)
            vel_y = 1.0;
        if (vel_y < -1.0)
            vel_y = -1.0;
    }
}
