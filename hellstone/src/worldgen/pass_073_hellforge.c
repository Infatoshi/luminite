#include "terraria/worldgen_pass_073_hellforge.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    TR_WALL_HELLSTONE_BRICK_UNSAFE = 13,
    TR_WALL_OBSIDIAN_BRICK_UNSAFE = 14,
    TR_P73_Y_TOP_PAD = 250,
    TR_P73_Y_BOTTOM_PAD = 30,
    TR_P73_FLOOR_PAD = 20,
    TR_P73_RETRY_CAP = 10000,
    TR_P73_X_DIV = 200,
    SITE_P73_X = 7300,
    SITE_P73_Y = 7301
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
    /* WorldGen.cs 11053-11087 has no secret-seed branch. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_073_hellforge(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 11053-11087. */
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t bound;
    int32_t num436;
    int32_t y_lo;
    int32_t y_hi;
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

    /* WorldGen.cs 11055: Main.maxTilesX / 200. */
    bound = max_x / TR_P73_X_DIV;
    y_lo = cs_sub(max_y, TR_P73_Y_TOP_PAD);
    y_hi = cs_sub(max_y, TR_P73_Y_BOTTOM_PAD);
    if (bound > 0 && y_lo > y_hi)
        return TR_WG_ERR_RANGE;

    for (num436 = 0; num436 < bound; num436 = cs_add(num436, 1)) {
        int flag24 = 0;
        int32_t num437 = 0;

        /* WorldGen.cs 11057 progress.Set is presentation; skipped. */
        while (!flag24) {
            int32_t num438;
            int32_t num439;
            uint16_t wall;

            /* WorldGen.cs 11061: Next(1, maxTilesX). */
            rc = next_range_or_throw(&sim->gen_rand, 1, max_x, SITE_P73_X,
                                     &num438);
            if (rc != TR_WG_OK)
                return rc;
            /* WorldGen.cs 11062: Next(maxTilesY-250, maxTilesY-30). */
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P73_Y,
                                     &num439);
            if (rc != TR_WG_OK)
                return rc;
            /* WorldGen.cs 11063-11084 try/catch around wall, floor scan, PlaceTile. */
            if (!tr_worldgen_tile_in_array(w, num438, num439)) {
                num437 = cs_add(num437, 1);
                if (num437 >= TR_P73_RETRY_CAP)
                    flag24 = 1;
                continue;
            }
            wall = w->wall_type[tr_tile_id(w, num438, num439)];
            if (wall == (uint16_t)TR_WALL_HELLSTONE_BRICK_UNSAFE
                || wall == (uint16_t)TR_WALL_OBSIDIAN_BRICK_UNSAFE) {
                int32_t floor_lim = cs_sub(max_y, TR_P73_FLOOR_PAD);

                /* WorldGen.cs 11065: for (; !active && y < maxY-20; y++). */
                while (tr_worldgen_tile_in_array(w, num438, num439)
                       && !tile_active(w, num438, num439)
                       && num439 < floor_lim)
                    num439 = cs_add(num439, 1);
                if (!tr_worldgen_tile_in_array(w, num438, num439)) {
                    num437 = cs_add(num437, 1);
                    if (num437 >= TR_P73_RETRY_CAP)
                        flag24 = 1;
                    continue;
                }
                num439 = cs_sub(num439, 1);
                rc = tr_worldgen_place_tile_77(sim, num438, num439);
                if (rc < 0)
                    return rc;
                if (!tr_worldgen_tile_in_array(w, num438, num439)) {
                    num437 = cs_add(num437, 1);
                    if (num437 >= TR_P73_RETRY_CAP)
                        flag24 = 1;
                    continue;
                }
                /* WorldGen.cs 11070: type == 77, no active() check. */
                if (w->tile_type[tr_tile_id(w, num438, num439)]
                    == (uint16_t)TR_TILE_HELLFORGE)
                    flag24 = 1;
                else {
                    num437 = cs_add(num437, 1);
                    if (num437 >= TR_P73_RETRY_CAP)
                        flag24 = 1;
                }
            }
        }
    }
    return TR_WG_OK;
}
