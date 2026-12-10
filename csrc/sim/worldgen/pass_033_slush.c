#include "terraria/worldgen_pass_033_slush.h"

#include <stdint.h>

enum {
    TR_TILE_STONE = 1,
    TR_TILE_MUD = 59,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_MUSHROOM_GRASS = 70,
    TR_TILE_MUSHROOMS = 71,
    TR_TILE_MUSHROOM_TREES = 72,
    TR_TILE_SILT = 123,
    TR_TILE_ICE = 161,
    TR_TILE_SLUSH = 224,
    SLUSH_NEIGHBOR_RAD = 3
};

/* Same length-then-index order as pass 16 snow_read. Null or OOB is RANGE. */
static int snow_read(const int32_t *arr, int32_t len, int32_t idx, int32_t *out)
{
    if (arr == NULL || out == NULL || idx < 0 || idx >= len)
        return TR_WG_ERR_RANGE;
    *out = arr[idx];
    return TR_WG_OK;
}

static int in_world(const tr_world_t *world, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < world->width && y < world->height;
}

/*
 * WorldGen.cs 8806-8813: scan 7x7, inner-y break only. Tilemap throws on the
 * first OOB indexer. *oob is set at that access; the mud cell is not written.
 */
static int mud_has_biome_neighbor(const tr_world_t *world, int32_t x, int32_t y,
                                  int *oob)
{
    int32_t nx;
    int32_t rad = SLUSH_NEIGHBOR_RAD;
    int found = 0;

    for (nx = x - rad; nx <= x + rad; nx++) {
        int32_t ny;
        for (ny = y - rad; ny <= y + rad; ny++) {
            uint16_t ntype;
            if (!in_world(world, nx, ny)) {
                *oob = 1;
                return found;
            }
            ntype = world->tile_type[tr_tile_id(world, nx, ny)];
            if (ntype == (uint16_t)TR_TILE_JUNGLE_GRASS
                || ntype == (uint16_t)TR_TILE_MUSHROOM_GRASS
                || ntype == (uint16_t)TR_TILE_MUSHROOMS
                || ntype == (uint16_t)TR_TILE_MUSHROOM_TREES) {
                found = 1;
                break;
            }
        }
    }
    return found;
}

int tr_worldgen_pass_slush(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    int32_t max_x;
    int32_t max_y;
    int32_t y0;
    int32_t y1;
    int32_t y;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->liquid == NULL
        || sim->world->visibility == NULL || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;

    y0 = sim->snow_top;
    y1 = sim->snow_bottom;
    /* C# never indexes snowMinX/snowMaxX when snowTop >= snowBottom. */
    if (y0 >= y1)
        return TR_WG_OK;

    /* WorldGen.cs 8797-8798: snowMinX[y] first, then snowMaxX[y], then tiles. */
    for (y = y0; y < y1; y++) {
        int32_t x0;
        int32_t x1;
        int32_t x;
        int rc;

        rc = snow_read(sim->snow_min_x, sim->snow_min_x_len, y, &x0);
        if (rc != TR_WG_OK)
            return rc;
        rc = snow_read(sim->snow_max_x, sim->snow_max_x_len, y, &x1);
        if (rc != TR_WG_OK)
            return rc;
        for (x = x0; x < x1; x++) {
            size_t id;
            uint16_t type;

            if (!in_world(world, x, y))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(world, x, y);
            type = world->tile_type[id];
            switch (type) {
            case (uint16_t)TR_TILE_SILT:
                world->tile_type[id] = (uint16_t)TR_TILE_SLUSH;
                break;
            case (uint16_t)TR_TILE_MUD: {
                int oob = 0;
                if (!mud_has_biome_neighbor(world, x, y, &oob) && !oob)
                    world->tile_type[id] = (uint16_t)TR_TILE_SLUSH;
                if (oob)
                    return TR_WG_ERR_RANGE;
                break;
            }
            case (uint16_t)TR_TILE_STONE:
                world->tile_type[id] = (uint16_t)TR_TILE_ICE;
                break;
            default:
                break;
            }
        }
    }
    return TR_WG_OK;
}
