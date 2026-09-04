#include "terraria/worldgen_pass_074_spreading_grass.h"

#include <stdint.h>

#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_spread_grass.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_GRASS = 2,
    TR_TILE_CORRUPT_GRASS = 23,
    TR_TILE_CLAY = 40,
    TR_TILE_SAND = 53,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_CRIMSON_GRASS = 199,
    TR_P74_EDGE_PAD_X = 50,
    TR_P74_EDGE_PAD_Y = 50,
    TR_P74_ORE_SCAN_RADIUS = 3,
    TR_P74_GRASS_PAD_X = 10
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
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

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 11090-11235 secret-seed branches fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

int tr_worldgen_pass_074_spreading_grass(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 11089-11210. */
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num414;
    int32_t num415;
    int32_t num422;
    int32_t num423;
    int32_t grass_spread;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /*
     * WorldGen.cs 11092-11151:
     * for (int num414 = 50; num414 < Main.maxTilesX - 50; num414++) {
     *     for (int num415 = 50; (double)num415 <= Main.worldSurface; num415++) {
     */
    for (num414 = TR_P74_EDGE_PAD_X; num414 < cs_sub(max_x, TR_P74_EDGE_PAD_X); num414 = cs_add(num414, 1)) {
        for (num415 = TR_P74_EDGE_PAD_Y; (double)num415 <= sim->main_world_surface; num415 = cs_add(num415, 1)) {
            size_t id;
            int32_t type5;

            if (num415 >= max_y)
                break;
            id = tr_tile_id(w, num414, num415);
            if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
                continue;

            type5 = (int32_t)w->tile_type[id];

            /*
             * WorldGen.cs 11096-11107:
             * if (Main.tile[num414, num415].active() && type5 == 60)
             */
            if (type5 == TR_TILE_JUNGLE_GRASS) {
                int32_t num416;
                int32_t num417;

                for (num416 = cs_sub(num414, 1); num416 <= cs_add(num414, 1); num416 = cs_add(num416, 1)) {
                    for (num417 = cs_sub(num415, 1); num417 <= cs_add(num415, 1); num417 = cs_add(num417, 1)) {
                        size_t nid;

                        if (num416 < 0 || num416 >= max_x || num417 < 0 || num417 >= max_y)
                            continue;
                        nid = tr_tile_id(w, num416, num417);
                        if ((w->state[nid].bits & TR_STATE_ACTIVE) != 0
                            && w->tile_type[nid] == TR_TILE_DIRT) {
                            int32_t above_y = cs_sub(num417, 1);
                            if (above_y < 0)
                                continue;
                            size_t above_id = tr_tile_id(w, num416, above_y);
                            if ((w->state[above_id].bits & TR_STATE_ACTIVE) == 0)
                                w->tile_type[nid] = (uint16_t)TR_TILE_JUNGLE_GRASS;
                            else
                                w->tile_type[nid] = (uint16_t)TR_TILE_MUD;
                        }
                    }
                }
            } else if (type5 == TR_TILE_STONE || type5 == TR_TILE_CLAY
                       || tr_tile_sets_ore(type5)) {
                /*
                 * WorldGen.cs 11108-11149:
                 * else if (type5 == 1 || type5 == 40 || TileID.Sets.Ore[type5])
                 */
                int32_t num418 = TR_P74_ORE_SCAN_RADIUS;
                int flag22 = 0;
                uint16_t num419 = 0;
                int32_t num420;
                int32_t num421;

                for (num420 = cs_sub(num414, num418); num420 <= cs_add(num414, num418); num420 = cs_add(num420, 1)) {
                    for (num421 = cs_sub(num415, num418); num421 <= cs_add(num415, num418); num421 = cs_add(num421, 1)) {
                        size_t nid;

                        if (num420 < 0 || num420 >= max_x || num421 < 0 || num421 >= max_y)
                            continue;
                        nid = tr_tile_id(w, num420, num421);
                        if ((w->state[nid].bits & TR_STATE_ACTIVE) != 0) {
                            uint16_t t = w->tile_type[nid];
                            if (t == TR_TILE_SAND || num419 == TR_TILE_SAND) {
                                num419 = (uint16_t)TR_TILE_SAND;
                            } else if (t == TR_TILE_MUD || t == TR_TILE_JUNGLE_GRASS
                                       || t == TR_TILE_SNOW || t == TR_TILE_ICE
                                       || t == TR_TILE_CRIMSON_GRASS
                                       || t == TR_TILE_CORRUPT_GRASS) {
                                num419 = t;
                            }
                        } else if (num421 < num415 && w->wall_type[nid] == 0) {
                            flag22 = 1;
                        }
                    }
                }

                if (flag22) {
                    switch (num419) {
                    case TR_TILE_CORRUPT_GRASS:
                    case TR_TILE_CRIMSON_GRASS: {
                        int32_t above_y = cs_sub(num415, 1);
                        if (above_y >= 0) {
                            size_t above_id = tr_tile_id(w, num414, above_y);
                            if ((w->state[above_id].bits & TR_STATE_ACTIVE) != 0)
                                num419 = (uint16_t)TR_TILE_DIRT;
                        }
                        break;
                    }
                    case TR_TILE_MUD:
                    case TR_TILE_JUNGLE_GRASS:
                        if (num414 >= sim->jungle_min_x && num414 <= sim->jungle_max_x) {
                            int32_t above_y = cs_sub(num415, 1);
                            if (above_y >= 0) {
                                size_t above_id = tr_tile_id(w, num414, above_y);
                                num419 = (uint16_t)(((w->state[above_id].bits & TR_STATE_ACTIVE) != 0)
                                                    ? TR_TILE_MUD : TR_TILE_JUNGLE_GRASS);
                            }
                        }
                        break;
                    default:
                        break;
                    }

                    w->tile_type[id] = num419;
                }
            }
        }
    }

    /*
     * WorldGen.cs 11153-11175:
     * for (int num422 = 10; num422 < Main.maxTilesX - 10; num422++) {
     *     bool flag23 = true;
     *     for (int num423 = 0; (double)num423 < Main.worldSurface - 1.0; num423++) {
     */
    for (num422 = TR_P74_GRASS_PAD_X; num422 < cs_sub(max_x, TR_P74_GRASS_PAD_X); num422 = cs_add(num422, 1)) {
        int flag23 = 1;
        for (num423 = 0; (double)num423 < sim->main_world_surface - 1.0; num423 = cs_add(num423, 1)) {
            size_t id;

            if (num423 >= max_y)
                break;
            id = tr_tile_id(w, num422, num423);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                if (flag23 && w->tile_type[id] == TR_TILE_DIRT) {
                    /*
                     * WorldGen.cs 11158-11165:
                     * try {
                     *     grassSpread = 0;
                     *     SpreadGrass(num422, num423);
                     * }
                     * catch {
                     *     grassSpread = 0;
                     *     SpreadGrass(num422, num423, 0, 2, repeat: false);
                     * }
                     */
                    grass_spread = 0;
                    rc = tr_worldgen_spread_grass(sim, num422, num423,
                                                 TR_TILE_DIRT, TR_TILE_GRASS, 1,
                                                 (tr_tile_color_cache_t){0, 0, 0},
                                                 &grass_spread);
                    if (rc != TR_WG_OK) {
                        grass_spread = 0;
                        (void)tr_worldgen_spread_grass(sim, num422, num423,
                                                       TR_TILE_DIRT, TR_TILE_GRASS, 0,
                                                       (tr_tile_color_cache_t){0, 0, 0},
                                                       &grass_spread);
                    }
                }

                if ((double)num423 > sim->gen_world_surface_high)
                    break;

                flag23 = 0;
            } else if (w->wall_type[id] == 0) {
                flag23 = 1;
            }
        }
    }

    return TR_WG_OK;
}
