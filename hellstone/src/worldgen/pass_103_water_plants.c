/* Registered pass 103: WorldGen "Water Plants" lambda, WorldGen.cs 13719-13765.
 * Helpers: PlaceLilyPad 42644, PlaceCatTail 42271, GrowCatTail 42551,
 * PlaceBamboo 42081, GrowCheckSeaweed 42508, SquareTileFrame 59379. */

#include "terraria/worldgen_pass_103_water_plants.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_JUNGLE_PLANT = 61,
    TR_TILE_JUNGLE_SPORES = 74,
    TR_TILE_SAND = 53,
    TR_TILE_SEAWEED = 549,
    TR_P103_X_PAD = 20,
    TR_P103_UNDERWORLD = 200,
    SITE_P103_CHANCE = 10300,
    SITE_P103_KIND = 10301,
    SITE_P103_GROW = 10302,
    SITE_P103_BAMBOO_N = 10303,
    SITE_P103_SEAWEED = 10304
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

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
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
    /* WorldGen.cs 13722 remixWorldGen retargets the surface scan to
     * maxTilesY - 200. Secret seeds are fail-closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

int tr_worldgen_pass_103_water_plants(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t num28;
    int32_t num29;
    int32_t underworld;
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

    /* WorldGen.cs 13721: int num28 = (int)Main.worldSurface. remix is
     * fail-closed, so the 13722-13723 retarget is not taken. */
    rc = conv_i32(sim->main_world_surface, &num28);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 13725: for (num29 = 20; num29 < Main.maxTilesX - 20). */
    x_hi = cs_sub(max_x, TR_P103_X_PAD);
    /* Main.UnderworldLayer => maxTilesY - 200, Main.cs:2751. */
    underworld = cs_sub(max_y, TR_P103_UNDERWORLD);

    for (num29 = TR_P103_X_PAD; num29 < x_hi; num29 = cs_add(num29, 1)) {
        int32_t num30;
        int32_t num35;

        for (num30 = 1; num30 < num28; num30 = cs_add(num30, 1)) {
            size_t id;
            int placed;

            if (num29 < 0 || num30 < 0 || num29 >= w->width
                || num30 >= w->height)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num29, num30);
            /* WorldGen.cs 13728: Next(5) == 0 && liquid > 0. */
            if (tr_rng_next_max(&sim->gen_rand, 5, SITE_P103_CHANCE) != 0)
                continue;
            if (w->liquid[id].amount == 0)
                continue;

            if (!active_at(w, id)) {
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P103_KIND) == 0) {
                    /* WorldGen.cs 13731 PlaceLilyPad. */
                    placed = tr_worldgen_place_lily_pad(sim, num29, num30);
                    if (placed < 0)
                        return placed;
                } else {
                    int32_t px;
                    int32_t py;
                    int32_t num31;
                    int32_t num32;

                    /* WorldGen.cs 13734 PlaceCatTail. */
                    placed = tr_worldgen_place_cat_tail(sim, num29, num30,
                                                        &px, &py);
                    if (placed < 0)
                        return placed;
                    /* WorldGen.cs 13735 InWorld(point.X, point.Y) fluff 0. */
                    if (tr_worldgen_in_world_sim(sim, px, py, 0)) {
                        num31 = tr_rng_next_max(&sim->gen_rand, 14,
                                                SITE_P103_GROW);
                        for (num32 = 0; num32 < num31;
                             num32 = cs_add(num32, 1)) {
                            rc = tr_worldgen_grow_cat_tail(sim, px, py);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                        rc = tr_worldgen_square_tile_frame(sim, px, py, 1);
                        if (rc < 0)
                            return rc;
                    }
                }
            }

            /* WorldGen.cs 13746-13749: bamboo after the lily/cattail attempt.
             * Re-read the cell; PlaceLilyPad/PlaceCatTail may have written a
             * different Y. */
            id = tr_tile_id(w, num29, num30);
            if (!active_at(w, id)
                || w->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_PLANT
                || w->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_SPORES) {
                placed = tr_worldgen_place_bamboo(sim, num29, num30);
                if (placed < 0)
                    return placed;
                if (placed) {
                    int32_t num33;
                    int32_t num34;

                    num33 = tr_rng_next_range(&sim->gen_rand, 10, 20,
                                              SITE_P103_BAMBOO_N);
                    for (num34 = 0; num34 < num33; num34 = cs_add(num34, 1)) {
                        int32_t by;

                        by = cs_sub(num30, num34);
                        placed = tr_worldgen_place_bamboo(sim, num29, by);
                        if (placed < 0)
                            return placed;
                        if (!placed)
                            break;
                    }
                }
            }
        }

        /* WorldGen.cs 13754-13762: seaweed from UnderworldLayer down while
         * (double)num35 > Main.worldSurface. */
        num35 = underworld;
        while ((double)num35 > sim->main_world_surface) {
            size_t id;
            uint16_t t;

            if (num29 < 0 || num35 < 0 || num29 >= w->width
                || num35 >= w->height)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num29, num35);
            t = w->tile_type[id];
            if (t == (uint16_t)TR_TILE_SAND) {
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_P103_SEAWEED)
                    != 0) {
                    rc = tr_worldgen_grow_check_seaweed(sim, num29, num35);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            } else if (t == (uint16_t)TR_TILE_SEAWEED) {
                rc = tr_worldgen_grow_check_seaweed(sim, num29, num35);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num35 = cs_sub(num35, 1);
        }
    }
    return TR_WG_OK;
}
