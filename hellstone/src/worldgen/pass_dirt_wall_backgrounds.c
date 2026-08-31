#include "terraria/worldgen_dirt_wall_backgrounds.h"

enum {
    SITE_DW_WANDER = 700,
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_SNOW_UNSAFE = 40,
    TR_WALL_JUNGLE_UNSAFE = 64,
    TR_TILE_SNOW = 147
};

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(world, x, y);
    return (world->state[id].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_dirt_wall_backgrounds(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    int32_t x;
    int32_t wander;
    double surface;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    if (world->width < 2 || world->height < 2)
        return TR_WG_ERR_INVAL;

    wander = 0;
    surface = sim->main_world_surface;
    for (x = 1; x < world->width - 1; x++) {
        uint16_t wall = (uint16_t)TR_WALL_DIRT_UNSAFE;
        int buried = 0;
        int32_t y;

        wander += tr_rng_next_range(&sim->gen_rand, -1, 2, SITE_DW_WANDER);
        if (wander < 0)
            wander = 0;
        if (wander > 10)
            wander = 10;

        /* Oracle uses double compares, not (int)worldSurface. */
        for (y = 0;
             (double)y < surface + 10.0
                 && !((double)y > surface + (double)wander);
             y++) {
            size_t id;
            if (y + 1 >= world->height)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(world, x, y);
            if (tile_active(world, x, y)) {
                wall = (world->tile_type[id] != (uint16_t)TR_TILE_SNOW)
                    ? (uint16_t)TR_WALL_DIRT_UNSAFE
                    : (uint16_t)TR_WALL_SNOW_UNSAFE;
            }
            if (buried && world->wall_type[id] != (uint16_t)TR_WALL_JUNGLE_UNSAFE)
                world->wall_type[id] = wall;
            if (tile_active(world, x, y)
                && tile_active(world, x - 1, y)
                && tile_active(world, x + 1, y)
                && tile_active(world, x, y + 1)
                && tile_active(world, x - 1, y + 1)
                && tile_active(world, x + 1, y + 1)) {
                buried = 1;
            }
        }
    }
    return TR_WG_OK;
}
