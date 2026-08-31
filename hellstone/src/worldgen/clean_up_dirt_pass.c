#include "terraria/worldgen_clean_up_dirt.h"

enum {
    TR_TILE_SAND = 53,
    TR_TILE_EBONSAND = 112,
    TR_TILE_CRIMSAND = 234,
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_SNOW_UNSAFE = 40,
    TR_WALL_JUNGLE_UNSAFE = 64,
    TR_WALL_FLOWER_UNSAFE = 86,
    SITE_CUD_NEXT2 = 4000
};

static uint16_t type_at(const tr_world_t *world, int32_t x, int32_t y)
{
    return world->tile_type[tr_tile_id(world, x, y)];
}

static uint16_t wall_at(const tr_world_t *world, int32_t x, int32_t y)
{
    return world->wall_type[tr_tile_id(world, x, y)];
}

static void set_wall(tr_world_t *world, int32_t x, int32_t y, uint16_t wall)
{
    world->wall_type[tr_tile_id(world, x, y)] = wall;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

/* Oracle neighbor tests are wall==2 || wall==40 || wall==40. */
static int wall_dirt_or_snow(uint16_t wall)
{
    return wall == (uint16_t)TR_WALL_DIRT_UNSAFE
        || wall == (uint16_t)TR_WALL_SNOW_UNSAFE
        || wall == (uint16_t)TR_WALL_SNOW_UNSAFE;
}

static int column_open(const tr_world_t *world, int32_t x, int32_t y)
{
    return wall_at(world, x, y) == 0
        && wall_at(world, x, y + 1) == 0
        && wall_at(world, x, y + 2) == 0
        && wall_at(world, x, y + 3) == 0
        && wall_at(world, x, y + 4) == 0
        && wall_at(world, x - 1, y) == 0
        && wall_at(world, x + 1, y) == 0
        && wall_at(world, x - 2, y) == 0
        && wall_at(world, x + 2, y) == 0
        && !tile_active(world, x, y)
        && !tile_active(world, x, y + 1)
        && !tile_active(world, x, y + 2)
        && !tile_active(world, x, y + 3);
}

static void clear_neighbor_dirt_snow(tr_world_t *world, tr_rng_stream_t *rng,
                                     int32_t x, int32_t y)
{
    uint16_t w;

    w = wall_at(world, x - 1, y);
    if (wall_dirt_or_snow(w))
        set_wall(world, x - 1, y, 0);

    w = wall_at(world, x - 2, y);
    if (wall_dirt_or_snow(w) && tr_rng_next_max(rng, 2, SITE_CUD_NEXT2) == 0)
        set_wall(world, x - 2, y, 0);

    w = wall_at(world, x - 3, y);
    if (wall_dirt_or_snow(w) && tr_rng_next_max(rng, 2, SITE_CUD_NEXT2) == 0)
        set_wall(world, x - 3, y, 0);

    w = wall_at(world, x + 1, y);
    if (wall_dirt_or_snow(w))
        set_wall(world, x + 1, y, 0);

    w = wall_at(world, x + 2, y);
    if (wall_dirt_or_snow(w) && tr_rng_next_max(rng, 2, SITE_CUD_NEXT2) == 0)
        set_wall(world, x + 2, y, 0);

    w = wall_at(world, x + 3, y);
    if (wall_dirt_or_snow(w) && tr_rng_next_max(rng, 2, SITE_CUD_NEXT2) == 0)
        set_wall(world, x + 3, y, 0);
}

int tr_worldgen_pass_clean_up_dirt(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    double surface;
    int32_t x;
    int32_t y;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    if (world->width <= 0 || world->height <= 0)
        return TR_WG_ERR_INVAL;

    surface = sim->main_world_surface;
    if (surface > 0.0) {
        if (world->height < 5)
            return TR_WG_ERR_RANGE;
        if (surface + 4.0 > (double)world->height)
            return TR_WG_ERR_RANGE;
    }

    rng = &sim->gen_rand;

    for (x = 3; x < world->width - 3; x++) {
        int flag43 = 1;
        for (y = 0; (double)y < surface; y++) {
            uint16_t wall;
            uint16_t type;

            if (flag43) {
                wall = wall_at(world, x, y);
                if (wall == (uint16_t)TR_WALL_DIRT_UNSAFE
                    || wall == (uint16_t)TR_WALL_SNOW_UNSAFE
                    || wall == (uint16_t)TR_WALL_JUNGLE_UNSAFE
                    || wall == (uint16_t)TR_WALL_FLOWER_UNSAFE)
                    set_wall(world, x, y, 0);

                type = type_at(world, x, y);
                if (type != (uint16_t)TR_TILE_SAND
                    && type != (uint16_t)TR_TILE_EBONSAND
                    && type != (uint16_t)TR_TILE_CRIMSAND) {
                    clear_neighbor_dirt_snow(world, rng, x, y);
                    if (tile_active(world, x, y))
                        flag43 = 0;
                }
            } else if (column_open(world, x, y)) {
                flag43 = 1;
            }
        }
    }

    for (x = world->width - 5; x >= 5; x--) {
        int flag44 = 1;
        for (y = 0; (double)y < surface; y++) {
            uint16_t wall;
            uint16_t type;

            if (flag44) {
                wall = wall_at(world, x, y);
                if (wall == (uint16_t)TR_WALL_DIRT_UNSAFE
                    || wall == (uint16_t)TR_WALL_SNOW_UNSAFE
                    || wall == (uint16_t)TR_WALL_JUNGLE_UNSAFE)
                    set_wall(world, x, y, 0);

                type = type_at(world, x, y);
                if (type != (uint16_t)TR_TILE_SAND) {
                    clear_neighbor_dirt_snow(world, rng, x, y);
                    if (tile_active(world, x, y))
                        flag44 = 0;
                }
            } else if (column_open(world, x, y)) {
                flag44 = 1;
            }
        }
    }

    return TR_WG_OK;
}
