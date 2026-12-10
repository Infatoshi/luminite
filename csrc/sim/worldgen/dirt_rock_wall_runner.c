#include "terraria/worldgen_dirt_rock_wall.h"

#include "terraria/numeric.h"
#include "terraria/worldgen_dirty_rock.h"

enum {
    TR_WALL_DIRT_UNSAFE = 2,
    SITE_DRW_X = 4200,
    SITE_DRW_Y = 4201
};

int tr_worldgen_dirt_rock_wall_runner(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t n;
    int32_t surface_i;

    if (sim == NULL || sim->world == NULL || sim->world->wall_type == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    if (max_x < 21 || world->height < 11)
        return TR_WG_ERR_INVAL;

    surface_i = tr_f64_to_i32(sim->main_world_surface);
    if (surface_i <= 10)
        return TR_WG_ERR_RANGE;

    for (n = 0; n < max_x; n++) {
        int32_t x = tr_rng_next_range(rng, 10, max_x - 10, SITE_DRW_X);
        int32_t y = tr_rng_next_range(rng, 10, surface_i, SITE_DRW_Y);
        if (x < 0 || y < 0 || x >= world->width || y >= world->height)
            return TR_WG_ERR_RANGE;
        if (world->wall_type[tr_tile_id(world, x, y)] == (uint16_t)TR_WALL_DIRT_UNSAFE)
            tr_worldgen_dirty_rock_runner(sim, x, y);
    }
    return TR_WG_OK;
}
