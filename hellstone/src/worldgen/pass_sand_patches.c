#include "terraria/worldgen_sand_patches.h"

#include <stdbool.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_SAND = 53,
    SITE_SP_X = 400,
    SITE_SP_Y = 401,
    SITE_SP_Y_REMIX = 402,
    SITE_SP_STRENGTH = 403,
    SITE_SP_STEPS = 404
};

int tr_worldgen_sand_patches(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t n;
    int32_t y_lo;
    int32_t y_hi;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;

    count = tr_f64_to_i32((double)max_x * 0.013);
    if (sim->identity.remix)
        count /= 4;

    y_lo = tr_f64_to_i32(sim->main_world_surface);
    y_hi = tr_f64_to_i32(sim->main_rock_layer);

    for (n = 0; n < count; n++) {
        int32_t x = tr_rng_next_range(rng, 0, max_x, SITE_SP_X);
        int32_t y = tr_rng_next_range(rng, y_lo, y_hi, SITE_SP_Y);
        int32_t strength;
        int32_t steps;

        if (sim->identity.remix)
            y = tr_rng_next_range(rng, y_hi - 100, max_y - 350, SITE_SP_Y_REMIX);

        /* Remix Y is sampled once. The reject loop always resamples classic Y. */
        while ((double)x > (double)max_x * 0.46
               && (double)x < (double)max_x * 0.54
               && (double)y < sim->main_world_surface + 150.0) {
            x = tr_rng_next_range(rng, 0, max_x, SITE_SP_X);
            y = tr_rng_next_range(rng, y_lo, y_hi, SITE_SP_Y);
        }

        strength = tr_rng_next_range(rng, 15, 70, SITE_SP_STRENGTH);
        steps = tr_rng_next_range(rng, 20, 130, SITE_SP_STEPS);
        if (tr_worldgen_tile_runner_early(sim, x, y, (double)strength, steps,
                                          TR_TILE_SAND, false, 0.0, 0.0,
                                          false, true, -1) != 0)
            return TR_WG_ERR_UNIMPLEMENTED;
    }
    return TR_WG_OK;
}
