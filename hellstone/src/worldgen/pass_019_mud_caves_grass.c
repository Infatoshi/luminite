#include "terraria/worldgen_pass_019_mud_caves_grass.h"

#include "terraria/tile_query.h"
#include "terraria/worldgen_spread_grass.h"
#include "terraria/worldgen_tile_clumps.h"

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

int tr_worldgen_pass_mud_caves_to_grass(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    int32_t max_x;
    int32_t max_y;
    int32_t x;
    int32_t x_hi;
    int32_t grass_spread;
    int32_t area;
    tr_tile_color_cache_t color;
    double num968;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    /* NotTheBees: int num = Main.maxTilesX / 7; then return if !notTheBees. */
    (void)(max_x / 7);
    rc = tr_worldgen_require_not_the_bees_false(sim);
    if (rc != TR_WG_OK)
        return rc;

    world = sim->world;
    grass_spread = 0;
    color.color = 0;
    color.fullbright = 0;
    color.invisible = 0;
    area = cs_mul(max_x, max_y);
    for (x = 0; x < max_x; x = cs_add(x, 1)) {
        int32_t y;

        for (y = 0; y < max_y; y = cs_add(y, 1)) {
            size_t id;
            double progress;
            int32_t idx;

            if (!tr_worldgen_tile_in_array(world, x, y))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(world, x, y);
            if ((world->state[id].bits & TR_STATE_ACTIVE) != 0) {
                grass_spread = 0;
                rc = tr_worldgen_spread_grass(sim, x, y, TR_TILE_MUD,
                                              TR_TILE_JUNGLE_GRASS, 1, color,
                                              &grass_spread);
                if (rc != TR_WG_OK)
                    return rc;
            }
            /* progress.Set(0.2 * ((double)(x * maxY + y) / (double)(maxX * maxY))) */
            idx = cs_add(cs_mul(x, max_y), y);
            progress = 0.2 * ((double)idx / (double)area);
            (void)progress;
        }
    }

    sim->small_consecutives_found = 0;
    sim->small_consecutives_eliminated = 0;
    num968 = (double)cs_sub(max_x, 20);
    x_hi = cs_sub(max_x, 10);
    for (x = 10; x < x_hi; x = cs_add(x, 1)) {
        double num970;
        double progress;

        rc = tr_worldgen_scan_tile_column_and_remove_clumps(sim, x);
        if (rc != TR_WG_OK)
            return rc;
        num970 = (double)cs_sub(x, 10) / num968;
        progress = 0.2 + num970 * 0.8;
        (void)progress;
    }
    return TR_WG_OK;
}
