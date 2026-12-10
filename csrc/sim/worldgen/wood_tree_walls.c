#include "terraria/worldgen_wood_tree_walls.h"

enum {
    TR_TILE_LIVING_WOOD = 191,
    TR_WALL_LIVING_WOOD_UNSAFE = 244
};

static uint16_t tile_type(const tr_world_t *world, int32_t x, int32_t y)
{
    return world->tile_type[tr_tile_id(world, x, y)];
}

static uint16_t wall_type(const tr_world_t *world, int32_t x, int32_t y)
{
    return world->wall_type[tr_tile_id(world, x, y)];
}

int tr_worldgen_wood_tree_walls(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    int32_t x;
    double surface;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    if (world->width <= 0 || world->height <= 0)
        return TR_WG_ERR_INVAL;

    surface = sim->main_world_surface;
    for (x = 25; x < world->width - 25; x++) {
        int32_t y;
        for (y = 25; (double)y < surface; y++) {
            int flag40;
            int32_t nx;
            int32_t ny;

            if (y + 1 >= world->height || x + 1 >= world->width)
                return TR_WG_ERR_RANGE;
            if (tile_type(world, x, y) != (uint16_t)TR_TILE_LIVING_WOOD
                && tile_type(world, x, y - 1) != (uint16_t)TR_TILE_LIVING_WOOD
                && tile_type(world, x - 1, y) != (uint16_t)TR_TILE_LIVING_WOOD
                && tile_type(world, x + 1, y) != (uint16_t)TR_TILE_LIVING_WOOD
                && tile_type(world, x, y + 1) != (uint16_t)TR_TILE_LIVING_WOOD)
                continue;

            /* Oracle uses nx != x && ny != y: only the four diagonal cells. */
            flag40 = 1;
            for (nx = x - 1; nx <= x + 1; nx++) {
                for (ny = y - 1; ny <= y + 1; ny++) {
                    if (nx != x && ny != y
                        && tile_type(world, nx, ny)
                            != (uint16_t)TR_TILE_LIVING_WOOD
                        && wall_type(world, nx, ny)
                            != (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE)
                        flag40 = 0;
                }
            }
            if (flag40)
                world->wall_type[tr_tile_id(world, x, y)] =
                    (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE;
        }
    }
    return TR_WG_OK;
}
