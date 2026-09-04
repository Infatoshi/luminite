/* Registered pass 80: WorldGen "Grass Wall" lambda.
 * Oracle:
 *   WorldGen.cs:12021-12115 (AddGenerationPass "Grass Wall")
 *   WorldGen.cs:5021-5075   (countDirtTiles, nextDirtCount)
 *   WorldGen.cs:142-230     (Spread.Wall2)
 *   WorldGen.cs:55453-55520 (SpreadGrass)
 */

#include "terraria/worldgen_pass_080_grass_wall.h"

#include <stdint.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_spread_grass.h"

static inline int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static inline int32_t cs_sub(int32_t a, int32_t b)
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static inline uint32_t point_hash(int32_t x, int32_t y)
{
    return (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
}

static void count_clear(tr_worldgen_grass_wall_workspace_t *ws)
{
    ws->gen = (uint32_t)(ws->gen + 1u);
    if (ws->gen == 0u) {
        memset(ws->stamp, 0, sizeof(ws->stamp));
        ws->gen = 1u;
    }
}

static int count_contains(const tr_worldgen_grass_wall_workspace_t *ws,
                          int32_t x, int32_t y)
{
    uint32_t cap = (uint32_t)TR_P80_HASH_CAP;
    uint32_t mask = cap - 1u;
    uint32_t h = point_hash(x, y) & mask;
    uint32_t i;

    for (i = 0; i < cap; i++) {
        uint32_t s = (h + i) & mask;
        if (ws->stamp[s] != ws->gen)
            return 0;
        if (ws->key_x[s] == x && ws->key_y[s] == y)
            return 1;
    }
    return 0;
}

static void count_add(tr_worldgen_grass_wall_workspace_t *ws,
                      int32_t x, int32_t y)
{
    uint32_t cap = (uint32_t)TR_P80_HASH_CAP;
    uint32_t mask = cap - 1u;
    uint32_t h = point_hash(x, y) & mask;
    uint32_t i;

    for (i = 0; i < cap; i++) {
        uint32_t s = (h + i) & mask;
        if (ws->stamp[s] != ws->gen) {
            ws->stamp[s] = ws->gen;
            ws->key_x[s] = x;
            ws->key_y[s] = y;
            return;
        }
        if (ws->key_x[s] == x && ws->key_y[s] == y)
            return;
    }
}

/* WorldGen.nextDirtCount. WorldGen.cs:5030-5060. */
static void next_dirt_count(tr_worldgen_sim_t *sim,
                            tr_worldgen_grass_wall_workspace_t *ws,
                            int32_t x, int32_t y)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    size_t id;
    uint16_t wall;
    int solid;

    /* WorldGen.cs 5032: if (numTileCount >= maxTileCount) return; */
    if (sim->num_tile_count >= sim->max_tile_count)
        return;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;

    /* WorldGen.cs 5034-5036:
     * if (x <= 1 || x >= Main.maxTilesX - 1 || y <= 1 || y >= Main.maxTilesY - 1) {
     *     numTileCount = maxTileCount;
     * } */
    if (x <= 1 || x >= cs_sub(max_x, 1) || y <= 1 || y >= cs_sub(max_y, 1)) {
        sim->num_tile_count = sim->max_tile_count;
        return;
    }

    /* WorldGen.cs 5037: else if (!CountedTiles.ContainsKey(new Point(x, y))) */
    if (count_contains(ws, x, y))
        return;

    w = sim->world;
    id = tr_tile_id(w, x, y);

    /* WorldGen.cs 5038-5040:
     * if (Main.tile[x, y].active() && (Main.tile[x, y].type == 147 || Main.tile[x, y].type == 161))
     *     numTileCount = maxTileCount; */
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
        uint16_t type = w->tile_type[id];
        if (type == 147 || type == 161) {
            sim->num_tile_count = sim->max_tile_count;
            return;
        }
    }

    /* WorldGen.cs 5041-5043:
     * else if (Main.tile[x, y].wall == 244 || Main.tile[x, y].wall == 83 || Main.tile[x, y].wall == 3 || Main.tile[x, y].wall == 187 || Main.tile[x, y].wall == 216)
     *     numTileCount = maxTileCount; */
    wall = w->wall_type[id];
    if (wall == 244 || wall == 83 || wall == 3 || wall == 187 || wall == 216) {
        sim->num_tile_count = sim->max_tile_count;
        return;
    }

    /* WorldGen.cs 5044-5058:
     * else if (!SolidTile(x, y) && (Main.tile[x, y].wall == 2 || Main.tile[x, y].wall == 59)) */
    solid = tr_worldgen_solid_tile(sim, x, y, 0);
    if (solid < 0)
        return;
    if (!solid && (wall == TR_P80_WALL_DIRT || wall == TR_P80_WALL_DIRT_UNSAFE2)) {
        count_add(ws, x, y);
        if (sim->counted_tiles.count < TR_WG_COUNTED_TILES_CAP) {
            int32_t n = sim->counted_tiles.count;
            sim->counted_tiles.x[n] = x;
            sim->counted_tiles.y[n] = y;
            sim->counted_tiles.val[n] = 1;
            sim->counted_tiles.count = cs_add(n, 1);
        }
        sim->num_tile_count = cs_add(sim->num_tile_count, 1);

        next_dirt_count(sim, ws, cs_sub(x, 1), y);
        next_dirt_count(sim, ws, cs_add(x, 1), y);
        next_dirt_count(sim, ws, x, cs_sub(y, 1));
        next_dirt_count(sim, ws, x, cs_add(y, 1));
        next_dirt_count(sim, ws, cs_sub(x, 1), cs_sub(y, 1));
        next_dirt_count(sim, ws, cs_sub(x, 1), cs_add(y, 1));
        next_dirt_count(sim, ws, cs_add(x, 1), cs_sub(y, 1));
        next_dirt_count(sim, ws, cs_add(x, 1), cs_add(y, 1));
        next_dirt_count(sim, ws, cs_sub(x, 2), y);
        next_dirt_count(sim, ws, cs_add(x, 2), y);
    }
}

/* WorldGen.countDirtTiles. WorldGen.cs:5021-5028. */
int32_t tr_worldgen_count_dirt_tiles(tr_worldgen_sim_t *sim,
                                     tr_worldgen_grass_wall_workspace_t *ws,
                                     int32_t x, int32_t y)
{
    if (sim == NULL || ws == NULL || sim->world == NULL)
        return -1;
    sim->num_tile_count = 0;
    sim->counted_tiles.count = 0;
    count_clear(ws);
    next_dirt_count(sim, ws, x, y);
    return sim->num_tile_count;
}

/* Registered pass 80: WorldGen "Grass Wall" lambda. WorldGen.cs:12021-12115. */
int tr_worldgen_pass_080_grass_wall(
    tr_worldgen_sim_t *sim, tr_worldgen_grass_wall_workspace_t *workspace)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num298;
    int32_t num306;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs:12022: maxTileCount = 3500; */
    sim->max_tile_count = TR_P80_MAX_TILE_COUNT;

    /* WorldGen.cs:12024: for (int num298 = 50; num298 < Main.maxTilesX - 50; num298++) */
    for (num298 = 50; num298 < cs_sub(max_x, 50); num298 = cs_add(num298, 1)) {
        int32_t num299;

        /* WorldGen.cs:12025: for (int num299 = 0; (double)num299 < Main.worldSurface - 10.0; num299++) */
        for (num299 = 0; (double)num299 < sim->main_world_surface - 10.0; num299 = cs_add(num299, 1)) {
            int32_t draw;

            /* WorldGen.cs:12026: if (genRand.Next(4) == 0) */
            rc = next_max_or_throw(&sim->gen_rand, 4, 12026, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                int flag8 = 0;
                int32_t num300 = -1;
                int32_t num301 = -1;
                size_t id;

                if (num299 < 0 || num299 >= max_y)
                    continue;
                id = tr_tile_id(w, num298, num299);

                /* WorldGen.cs:12030:
                 * if (Main.tile[num298, num299].active() && Main.tile[num298, num299].type == 2 && (Main.tile[num298, num299].wall == 2 || Main.tile[num298, num299].wall == 63)) */
                if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                    && w->tile_type[id] == (uint16_t)TR_P80_TILE_GRASS
                    && (w->wall_type[id] == (uint16_t)TR_P80_WALL_DIRT || w->wall_type[id] == (uint16_t)TR_P80_WALL_GRASS_UNSAFE)) {
                    int32_t num302;

                    /* WorldGen.cs:12031-12038:
                     * for (int num302 = num298 - 1; num302 <= num298 + 1; num302++)
                     *     for (int num303 = num299 - 1; num303 <= num299 + 1; num303++)
                     *         if (Main.tile[num302, num303].wall == 0 && !SolidTile(num302, num303))
                     *             flag8 = true; */
                    for (num302 = cs_sub(num298, 1); num302 <= cs_add(num298, 1); num302 = cs_add(num302, 1)) {
                        int32_t num303;

                        for (num303 = cs_sub(num299, 1); num303 <= cs_add(num299, 1); num303 = cs_add(num303, 1)) {
                            size_t nid;
                            int solid;

                            if (num302 < 0 || num302 >= max_x || num303 < 0 || num303 >= max_y)
                                continue;
                            nid = tr_tile_id(w, num302, num303);
                            solid = tr_worldgen_solid_tile(sim, num302, num303, 0);
                            if (solid < 0)
                                return solid;
                            if (w->wall_type[nid] == 0 && !solid)
                                flag8 = 1;
                        }
                    }

                    /* WorldGen.cs:12040-12048:
                     * if (flag8) {
                     *     for (int num304 = num298 - 1; num304 <= num298 + 1; num304++)
                     *         for (int num305 = num299 - 1; num305 <= num299 + 1; num305++)
                     *             if ((Main.tile[num304, num305].wall == 2 || Main.tile[num304, num305].wall == 15) && !SolidTile(num304, num305)) {
                     *                 num300 = num304;
                     *                 num301 = num305;
                     *             }
                     * } */
                    if (flag8) {
                        int32_t num304;

                        for (num304 = cs_sub(num298, 1); num304 <= cs_add(num298, 1); num304 = cs_add(num304, 1)) {
                            int32_t num305;

                            for (num305 = cs_sub(num299, 1); num305 <= cs_add(num299, 1); num305 = cs_add(num305, 1)) {
                                size_t nid;
                                uint16_t nwall;
                                int solid;

                                if (num304 < 0 || num304 >= max_x || num305 < 0 || num305 >= max_y)
                                    continue;
                                nid = tr_tile_id(w, num304, num305);
                                nwall = w->wall_type[nid];
                                solid = tr_worldgen_solid_tile(sim, num304, num305, 0);
                                if (solid < 0)
                                    return solid;
                                if ((nwall == (uint16_t)TR_P80_WALL_DIRT || nwall == (uint16_t)TR_P80_WALL_MUD) && !solid) {
                                    num300 = num304;
                                    num301 = num305;
                                }
                            }
                        }
                    }
                }

                /* WorldGen.cs:12050-12061:
                 * if (flag8 && num300 > -1 && num301 > -1 && countDirtTiles(num300, num301) < maxTileCount) {
                 *     ushort wallType = 63;
                 *     if (dontStarveWorldGen && genRand.Next(3) != 0)
                 *         wallType = 62;
                 *     Spread.Wall2(num300, num301, wallType);
                 * } */
                if (flag8 && num300 > -1 && num301 > -1) {
                    int32_t count = tr_worldgen_count_dirt_tiles(sim, workspace, num300, num301);
                    if (count >= 0 && count < sim->max_tile_count) {
                        int32_t wall_type = TR_P80_WALL_GRASS_UNSAFE;

                        if (sim->identity.dont_starve) {
                            int32_t ds_draw;
                            rc = next_max_or_throw(&sim->gen_rand, 3, 12053, &ds_draw);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (ds_draw != 0)
                                wall_type = TR_P80_WALL_SPIDER;
                        }

                        rc = tr_worldgen_spread_wall2(sim, &workspace->wall_ws, num300, num301, wall_type);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
        }
    }

    /* WorldGen.cs:12066: for (int num306 = 5; num306 < Main.maxTilesX - 5; num306++) */
    for (num306 = 5; num306 < cs_sub(max_x, 5); num306 = cs_add(num306, 1)) {
        int32_t num307;

        /* WorldGen.cs:12067: for (int num307 = 10; (double)num307 < Main.worldSurface - 1.0; num307++) */
        for (num307 = 10; (double)num307 < sim->main_world_surface - 1.0; num307 = cs_add(num307, 1)) {
            size_t id;

            if (num307 < 0 || num307 >= max_y)
                continue;
            id = tr_tile_id(w, num306, num307);

            /* WorldGen.cs:12068-12069:
             * if (Main.tile[num306, num307].wall == 63 && genRand.Next(10) == 0)
             *     Main.tile[num306, num307].wall = 65; */
            if (w->wall_type[id] == (uint16_t)TR_P80_WALL_GRASS_UNSAFE) {
                int32_t draw;

                rc = next_max_or_throw(&sim->gen_rand, 10, 12068, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0)
                    w->wall_type[id] = (uint16_t)TR_P80_WALL_FLOWER_UNSAFE;
            }

            /* WorldGen.cs:12071: if (Main.tile[num306, num307].active() && Main.tile[num306, num307].type == 0) */
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                && w->tile_type[id] == (uint16_t)TR_P80_TILE_DIRT) {
                int flag9 = 0;
                int32_t num308;

                /* WorldGen.cs:12073-12080:
                 * for (int num308 = num306 - 1; num308 <= num306 + 1; num308++)
                 *     for (int num309 = num307 - 1; num309 <= num307 + 1; num309++)
                 *         if (Main.tile[num308, num309].wall == 63 || Main.tile[num308, num309].wall == 65) {
                 *             flag9 = true;
                 *             break;
                 *         } */
                for (num308 = cs_sub(num306, 1); num308 <= cs_add(num306, 1); num308 = cs_add(num308, 1)) {
                    int32_t num309;

                    for (num309 = cs_sub(num307, 1); num309 <= cs_add(num307, 1); num309 = cs_add(num309, 1)) {
                        size_t nid;
                        uint16_t nwall;

                        if (num308 < 0 || num308 >= max_x || num309 < 0 || num309 >= max_y)
                            continue;
                        nid = tr_tile_id(w, num308, num309);
                        nwall = w->wall_type[nid];
                        if (nwall == (uint16_t)TR_P80_WALL_GRASS_UNSAFE || nwall == (uint16_t)TR_P80_WALL_FLOWER_UNSAFE) {
                            flag9 = 1;
                            break;
                        }
                    }
                    if (flag9)
                        break;
                }

                /* WorldGen.cs:12082:
                 * if (flag9)
                 *     SpreadGrass(num306, num307); */
                if (flag9) {
                    int32_t grass_spread = 0;
                    rc = tr_worldgen_spread_grass(sim, num306, num307, 0, 2, 1,
                                                  (tr_tile_color_cache_t){0, 0, 0},
                                                  &grass_spread);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    return TR_WG_OK;
}
