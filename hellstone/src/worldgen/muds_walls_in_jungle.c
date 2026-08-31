#include "terraria/worldgen_muds_walls.h"

enum {
    TR_TILE_JUNGLE_GRASS = 60,
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_MUD_UNSAFE = 15,
    TR_WALL_DIRT_UNSAFE1 = 59,
    SITE_MW_NEXT2 = 9600,
    SITE_MW_NEXT3 = 9601
};

static int tile_is_jungle_grass(const tr_world_t *world, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(world, x, y);
    return (world->state[id].bits & TR_STATE_ACTIVE) != 0
        && world->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_GRASS;
}

int tr_worldgen_muds_walls_in_jungle(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    double y_limit;
    int32_t min_x;
    int32_t max_x;
    int32_t x;
    int32_t y;
    int found;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    if (world->width <= 0 || world->height <= 0)
        return TR_WG_ERR_INVAL;

    rng = &sim->gen_rand;
    y_limit = sim->main_world_surface + 20.0;
    min_x = 0;
    max_x = 0;
    found = 0;
    for (x = 5; x < world->width - 5; x++) {
        for (y = 0; (double)y < y_limit; y++) {
            if (y >= world->height)
                return TR_WG_ERR_RANGE;
            if (tile_is_jungle_grass(world, x, y)) {
                min_x = x;
                found = 1;
                break;
            }
        }
        if (found)
            break;
    }

    found = 0;
    for (x = world->width - 5; x > 5; x--) {
        for (y = 0; (double)y < y_limit; y++) {
            if (y >= world->height)
                return TR_WG_ERR_RANGE;
            if (tile_is_jungle_grass(world, x, y)) {
                max_x = x;
                found = 1;
                break;
            }
        }
        if (found)
            break;
    }

    sim->jungle_min_x = min_x;
    sim->jungle_max_x = max_x;
    for (x = min_x; x <= max_x; x++) {
        int interior2 = (x >= min_x + 2 && x <= max_x - 2);
        int interior3 = (x >= min_x + 3 && x <= max_x - 3);

        for (y = 0; (double)y < y_limit; y++) {
            size_t id;
            uint16_t wall;

            if (x < 0 || x >= world->width || y >= world->height)
                return TR_WG_ERR_RANGE;
            /* Interior x skips both draws. Next(2)==0 skips Next(3). */
            if (!interior2 && tr_rng_next_max(rng, 2, SITE_MW_NEXT2) == 0)
                continue;
            if (!interior3 && tr_rng_next_max(rng, 3, SITE_MW_NEXT3) == 0)
                continue;
            id = tr_tile_id(world, x, y);
            wall = world->wall_type[id];
            if (wall == (uint16_t)TR_WALL_DIRT_UNSAFE
                || wall == (uint16_t)TR_WALL_DIRT_UNSAFE1)
                world->wall_type[id] = (uint16_t)TR_WALL_MUD_UNSAFE;
        }
    }
    return TR_WG_OK;
}
