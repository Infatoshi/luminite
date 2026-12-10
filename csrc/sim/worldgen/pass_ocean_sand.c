#include "terraria/worldgen_ocean_sand.h"

#include "terraria/numeric.h"
#include "terraria/worldgen_passes.h"

enum {
    SITE_O_ORIGIN = 300,
    SITE_O_WIDTH = 301,
    SITE_O_WIDTH_SCALE = 302,
    SITE_O_DOUBLE = 303,
    SITE_O_DEPTH = 304,
    SITE_O_DEPTH_JITTER = 305,
    SITE_O_PYRAMID = 306,
    SITE_O_DEPTH_EXTRA = 307,
    SITE_O_EDGE = 308
};

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    if (world == NULL || x < 0 || y < 0 || x >= world->width || y >= world->height)
        return 0;
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void record_pyramid(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    if (sim->pyr_x == NULL || sim->pyr_y == NULL || sim->num_pyr < 0
        || sim->num_pyr >= sim->pyr_cap) {
        sim->num_pyr++;
        return;
    }
    sim->pyr_x[sim->num_pyr] = x;
    sim->pyr_y[sim->num_pyr] = y;
    sim->num_pyr++;
}

int tr_worldgen_ocean_sand(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t width;
    int32_t n;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL)
        return -1;

    world = sim->world;
    rng = &sim->gen_rand;
    width = world->width;

    for (n = 0; n < 3; n++) {
        int32_t origin = tr_rng_next_max(rng, width, SITE_O_ORIGIN);
        int32_t span;
        int32_t left;
        int32_t right;
        int32_t depth;
        int32_t x;
        double reject_lo = (double)width * 0.4;
        double reject_hi = (double)width * 0.6;

        while ((double)origin > reject_lo && (double)origin < reject_hi)
            origin = tr_rng_next_max(rng, width, SITE_O_ORIGIN);

        span = tr_rng_next_range(rng, 35, 90, SITE_O_WIDTH);
        if (n == 1) {
            double scale = (double)width / 4200.0;
            int32_t extra = tr_rng_next_range(rng, 20, 40, SITE_O_WIDTH_SCALE);
            span += tr_f64_to_i32((double)extra * scale);
        }
        if (tr_rng_next_max(rng, 3, SITE_O_DOUBLE) == 0)
            span *= 2;
        if (n == 1)
            span *= 2;

        left = origin - span;

        span = tr_rng_next_range(rng, 35, 90, SITE_O_WIDTH);
        if (tr_rng_next_max(rng, 3, SITE_O_DOUBLE) == 0)
            span *= 2;
        if (n == 1)
            span *= 2;

        right = origin + span;
        if (left < 0)
            left = 0;
        if (right > width)
            right = width;

        if (n == 0) {
            left = 0;
            right = sim->left_beach_end;
        } else if (n == 2) {
            left = sim->right_beach_start;
            right = width;
        } else if (n == 1) {
            continue;
        }

        depth = tr_rng_next_range(rng, 50, 100, SITE_O_DEPTH);
        for (x = left; x < right; x++) {
            int32_t y;
            double y_lim = (sim->main_world_surface + sim->main_rock_layer) / 2.0;

            if (tr_rng_next_max(rng, 2, SITE_O_DEPTH_JITTER) == 0) {
                depth += tr_rng_next_range(rng, -1, 2, SITE_O_DEPTH_JITTER);
                if (depth < 50)
                    depth = 50;
                if (depth > 200)
                    depth = 200;
            }

            for (y = 0; (double)y < y_lim; y++) {
                int32_t sand_depth;
                int32_t y2;

                if (!tile_active(world, x, y))
                    continue;

                if (x == (left + right) / 2
                    && tr_rng_next_max(rng, 6, SITE_O_PYRAMID) == 0)
                    record_pyramid(sim, x, y);

                sand_depth = depth;
                if (x - left < sand_depth)
                    sand_depth = x - left;
                if (right - x < sand_depth)
                    sand_depth = right - x;
                sand_depth += tr_rng_next_max(rng, 5, SITE_O_DEPTH_EXTRA);

                for (y2 = y; y2 < y + sand_depth; y2++) {
                    int32_t edge_l = tr_rng_next_max(rng, 5, SITE_O_EDGE);
                    if (x > left + edge_l) {
                        int32_t edge_r = tr_rng_next_max(rng, 5, SITE_O_EDGE);
                        if (x < right - edge_r
                            && y2 >= 0 && y2 < world->height
                            && x >= 0 && x < world->width) {
                            world->tile_type[tr_tile_id(world, x, y2)] =
                                (uint16_t)TR_TILE_SAND;
                        }
                    }
                }
                break;
            }
        }
    }
    return 0;
}
