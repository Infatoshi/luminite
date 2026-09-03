#include "terraria/worldgen_pass_062_jungle_chests_placement.h"

#include <stdint.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_pass_015_support.h"

enum {
    SITE_P62_ITEM_50 = 62000,
    SITE_P62_ITEM_15 = 62001,
    SITE_P62_ITEM_20 = 62002,
    SITE_P62_OFFSET_X = 62003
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

    if (sim == NULL || sim->world == NULL || sim->chests == NULL)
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
    /* WorldGen.cs 10358-10383 has no secret-seed branch. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

/* WorldGen.cs 5469-5496: GetNextJungleChestItem */
int tr_worldgen_get_next_jungle_chest_item(tr_worldgen_sim_t *sim,
                                           int32_t *out_item)
{
    int32_t result = 211;
    int32_t rem;

    if (sim == NULL || out_item == NULL)
        return TR_WG_ERR_INVAL;

    rem = sim->jungle_item_count % 4;
    if (rem < 0)
        rem = cs_add(rem, 4);
    switch (rem) {
    case 0:
        result = 211;
        break;
    case 1:
        result = 212;
        break;
    case 2:
        result = 213;
        break;
    case 3:
        result = 964;
        break;
    default:
        return TR_WG_ERR_RANGE;
    }

    if (tr_rng_next_max(&sim->gen_rand, 50, SITE_P62_ITEM_50) == 0)
        result = 753;
    else if (tr_rng_next_max(&sim->gen_rand, 15, SITE_P62_ITEM_15) == 0)
        result = 2292;
    else if (tr_rng_next_max(&sim->gen_rand, 20, SITE_P62_ITEM_20) == 0)
        result = 3017;

    sim->jungle_item_count = cs_add(sim->jungle_item_count, 1);
    *out_item = result;
    return TR_WG_OK;
}

/* Registered pass 62: WorldGen.cs 10358-10383 */
int tr_worldgen_pass_062_jungle_chests_placement(tr_worldgen_sim_t *sim)
{
    int32_t num531;
    int32_t num_j_chests;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    num_j_chests = sim->num_j_chests;
    if (num_j_chests < 0 || num_j_chests > TR_WG_JCHEST_CAP)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10360-10382:
     * for (int num531 = 0; num531 < GenVars.numJChests; num531++) */
    for (num531 = 0; num531 < num_j_chests; num531 = cs_add(num531, 1)) {
        int32_t next_jungle_chest_item;
        int32_t offset_x;
        int32_t chest_x;
        int32_t chest_y;
        int placed = 0;

        /* WorldGen.cs 10361-10362 progress.Set is presentation; skipped. */
        rc = tr_worldgen_get_next_jungle_chest_item(sim,
                                                    &next_jungle_chest_item);
        if (rc != TR_WG_OK)
            return rc;

        /* WorldGen.cs 10364:
         * AddBuriedChest(GenVars.JChestX[num531] + genRand.Next(2),
         *                GenVars.JChestY[num531], nextJungleChestItem,
         *                notNearOtherChests: false, 10, trySlope: false, 0) */
        offset_x = tr_rng_next_max(&sim->gen_rand, 2, SITE_P62_OFFSET_X);
        chest_x = cs_add(sim->j_chest_x[num531], offset_x);
        chest_y = sim->j_chest_y[num531];

        rc = tr_worldgen_add_buried_chest(sim, sim->chests, chest_x, chest_y,
                                          next_jungle_chest_item, 0, 10, 0, 0,
                                          &placed);
        if (rc != TR_WG_OK)
            return rc;

        if (!placed) {
            int32_t base_x = sim->j_chest_x[num531];
            int32_t base_y = sim->j_chest_y[num531];
            int32_t num532;
            int32_t num533;
            int32_t num534;
            int32_t num535;

            /* WorldGen.cs 10365-10369:
             * for (int num532 = GenVars.JChestX[num531] - 1; num532 <= GenVars.JChestX[num531] + 1; num532++)
             *     for (int num533 = GenVars.JChestY[num531]; num533 <= GenVars.JChestY[num531] + 2; num533++)
             *         KillTile(num532, num533); */
            for (num532 = cs_sub(base_x, 1); num532 <= cs_add(base_x, 1);
                 num532 = cs_add(num532, 1)) {
                for (num533 = base_y; num533 <= cs_add(base_y, 2);
                     num533 = cs_add(num533, 1)) {
                    rc = tr_worldgen_kill_tile_basic(sim, num532, num533);
                    if (rc < 0)
                        return rc;
                }
            }

            /* WorldGen.cs 10371-10378:
             * for (int num534 = GenVars.JChestX[num531] - 1; num534 <= GenVars.JChestX[num531] + 1; num534++)
             *     for (int num535 = GenVars.JChestY[num531]; num535 <= GenVars.JChestY[num531] + 3; num535++)
             *         if (num535 < Main.maxTilesY) {
             *             Main.tile[num534, num535].slope(0);
             *             Main.tile[num534, num535].halfBrick(halfBrick: false);
             *         } */
            for (num534 = cs_sub(base_x, 1); num534 <= cs_add(base_x, 1);
                 num534 = cs_add(num534, 1)) {
                for (num535 = base_y; num535 <= cs_add(base_y, 3);
                     num535 = cs_add(num535, 1)) {
                    if (num535 < sim->identity.max_tiles_y && num535 >= 0
                        && num534 >= 0 && num534 < sim->identity.max_tiles_x) {
                        size_t id = tr_tile_id(sim->world, num534, num535);
                        sim->world->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                        sim->world->state[id].bits &= ~TR_STATE_HALF_BLOCK;
                    }
                }
            }

            /* WorldGen.cs 10380:
             * AddBuriedChest(GenVars.JChestX[num531], GenVars.JChestY[num531],
             *                nextJungleChestItem, notNearOtherChests: false, 10,
             *                trySlope: false, 0); */
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, base_x, base_y,
                                              next_jungle_chest_item, 0, 10, 0,
                                              0, &placed);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    return TR_WG_OK;
}
