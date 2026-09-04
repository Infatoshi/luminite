#include "terraria/worldgen_pass_076_place_fallen_log.h"

#include <stdbool.h>
#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P76_BEACH_DISTANCE = 380,
    TR_P76_RETRY_CAP = 50000,
    TR_P76_RETRY_THRESHOLD = 5000,
    TR_P76_SCAN_RADIUS = 50,
    TR_P76_CLEAR_RADIUS = 10,
    SITE_P76_COUNT = 7600,
    SITE_P76_X = 7601,
    SITE_P76_Y = 7602,
    SITE_P76_X_RETRY = 7603,
    SITE_P76_LOG_PICK = 7604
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int runtime_tile_solid(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        s = tr_worldgen_tbl_solid(type);
    return s;
}

int tr_worldgen_pass_076_place_fallen_log(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 11294-11394 Place Fallen Log. */
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num391;
    int32_t num392;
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

    /* WorldGen.cs 11296: int num391 = Main.maxTilesX / 2100; */
    num391 = max_x / 2100;

    /* WorldGen.cs 11297:
     * num391 = ((!remixWorldGen) ? (num391 + genRand.Next(-1, 2)) : (num391 + genRand.Next(0, 2))); */
    if (!sim->identity.remix) {
        num391 = cs_add(num391, tr_rng_next_range(&sim->gen_rand, -1, 2, SITE_P76_COUNT));
    } else {
        num391 = cs_add(num391, tr_rng_next_range(&sim->gen_rand, 0, 2, SITE_P76_COUNT));
    }

    /* WorldGen.cs 11298: for (int num392 = 0; num392 < num391; num392++) */
    for (num392 = 0; num392 < num391; num392 = cs_add(num392, 1)) {
        /* WorldGen.cs 11299: progress.Set((double)num392 / (double)num391); presentation skipped */
        /* WorldGen.cs 11300: int num393 = beachDistance + 20; */
        int32_t num393 = TR_P76_BEACH_DISTANCE + 20;
        /* WorldGen.cs 11301: int num394 = 50000; */
        int32_t num394 = TR_P76_RETRY_CAP;
        /* WorldGen.cs 11302: int num395 = 5000; */
        int32_t num395 = TR_P76_RETRY_THRESHOLD;

        /* WorldGen.cs 11303: while (num394 > 0) */
        while (num394 > 0) {
            int32_t num396;
            int32_t num397;
            bool flag18;
            size_t id;

            /* WorldGen.cs 11304: num394--; */
            num394 = cs_sub(num394, 1);

            /* WorldGen.cs 11305: int num396 = genRand.Next(num393, Main.maxTilesX - num393); */
            num396 = tr_rng_next_range(&sim->gen_rand, num393, cs_sub(max_x, num393), SITE_P76_X);

            /* WorldGen.cs 11306-11308:
             * int num397 = genRand.Next(10, (int)Main.worldSurface);
             * if (remixWorldGen)
             *     num397 = genRand.Next((int)GenVars.rockLayerLow, Main.maxTilesY - 350); */
            if (sim->identity.remix) {
                num397 = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->gen_rock_layer_low,
                                           cs_sub(max_y, 350), SITE_P76_Y);
            } else {
                num397 = tr_rng_next_range(&sim->gen_rand, 10,
                                           (int32_t)sim->main_world_surface, SITE_P76_Y);
            }

            /* WorldGen.cs 11310-11312:
             * bool flag18 = false;
             * if (num394 < num395)
             *     flag18 = true; */
            flag18 = (num394 < num395);

            /* WorldGen.cs 11314-11318:
             * if (num394 > num395 / 2) {
             *     while ((double)num396 > (double)Main.maxTilesX * 0.4 && (double)num396 < (double)Main.maxTilesX * 0.6) {
             *         num396 = genRand.Next(num393, Main.maxTilesX - num393);
             *     }
             * } */
            if (num394 > num395 / 2) {
                while ((double)num396 > (double)max_x * 0.4 && (double)num396 < (double)max_x * 0.6) {
                    num396 = tr_rng_next_range(&sim->gen_rand, num393, cs_sub(max_x, num393), SITE_P76_X_RETRY);
                }
            }

            if (!tr_worldgen_tile_in_array(w, num396, num397))
                continue;
            id = tr_tile_id(w, num396, num397);

            /* WorldGen.cs 11320: if (!Main.tile[num396, num397].active() && Main.tile[num396, num397].wall == 0) */
            if (!(w->state[id].bits & TR_STATE_ACTIVE) && w->wall_type[id] == 0) {
                bool flag19 = true;

                /* WorldGen.cs 11322-11329:
                 * if (remixWorldGen) {
                 *     for (; !Main.tile[num396, num397].active() && Main.tile[num396, num397].wall == 0 && num397 <= Main.maxTilesY - 350; num397++) {}
                 * } else {
                 *     for (; !Main.tile[num396, num397].active() && Main.tile[num396, num397].wall == 0 && (double)num397 <= Main.worldSurface; num397++) {}
                 * } */
                if (sim->identity.remix) {
                    while (num397 <= cs_sub(max_y, 350) && tr_worldgen_tile_in_array(w, num396, num397)) {
                        id = tr_tile_id(w, num396, num397);
                        if ((w->state[id].bits & TR_STATE_ACTIVE) || w->wall_type[id] != 0)
                            break;
                        num397 = cs_add(num397, 1);
                    }
                } else {
                    while ((double)num397 <= sim->main_world_surface && tr_worldgen_tile_in_array(w, num396, num397)) {
                        id = tr_tile_id(w, num396, num397);
                        if ((w->state[id].bits & TR_STATE_ACTIVE) || w->wall_type[id] != 0)
                            break;
                        num397 = cs_add(num397, 1);
                    }
                }

                /* WorldGen.cs 11331: if ((double)num397 > Main.worldSurface - 10.0 && !remixWorldGen) */
                if ((double)num397 > sim->main_world_surface - 10.0 && !sim->identity.remix) {
                    flag19 = false;
                } else if (!flag18) {
                    /* WorldGen.cs 11334-11361: 50-radius neighborhood check */
                    int32_t num398 = TR_P76_SCAN_RADIUS;
                    int32_t num399;
                    int32_t num400;

                    for (num399 = cs_sub(num396, num398); num399 < cs_add(num396, num398); num399 = cs_add(num399, 1)) {
                        if (num399 > 10 && num399 < cs_sub(max_x, 10)) {
                            for (num400 = cs_sub(num397, num398); num400 < cs_add(num397, num398); num400 = cs_add(num400, 1)) {
                                if (num400 > 10 && num400 < cs_sub(max_y, 10)) {
                                    int32_t type4 = (int32_t)w->tile_type[tr_tile_id(w, num399, num400)];
                                    switch (type4) {
                                    case 189:
                                        flag19 = false;
                                        break;
                                    case 53:
                                        flag19 = false;
                                        break;
                                    default:
                                        if (tr_tile_sets_main_tile_dungeon(type4))
                                            flag19 = false;
                                        else if (tr_tile_sets_crimson(type4))
                                            flag19 = false;
                                        else if (tr_tile_sets_corrupt(type4))
                                            flag19 = false;
                                        break;
                                    }
                                }
                            }
                        }
                    }

                    /* WorldGen.cs 11363-11375: 10-radius clearance check */
                    if (flag19) {
                        int32_t num401 = TR_P76_CLEAR_RADIUS;
                        int32_t num402 = TR_P76_CLEAR_RADIUS;
                        int32_t num403;
                        int32_t num404;

                        for (num403 = cs_sub(num396, num401); num403 < cs_add(num396, num401); num403 = cs_add(num403, 1)) {
                            for (num404 = cs_sub(num397, num402); num404 < cs_sub(num397, 1); num404 = cs_add(num404, 1)) {
                                if (tr_worldgen_tile_in_array(w, num403, num404)) {
                                    size_t chk_id = tr_tile_id(w, num403, num404);
                                    if ((w->state[chk_id].bits & TR_STATE_ACTIVE)
                                        && runtime_tile_solid(sim, (int32_t)w->tile_type[chk_id]))
                                        flag19 = false;
                                    if (w->wall_type[chk_id] != 0)
                                        flag19 = false;
                                }
                            }
                        }
                    }
                }

                /* WorldGen.cs 11377:
                 * if (flag19 && (Main.tile[num396, num397 - 1].liquid == 0 || num394 < num395 / 5)
                 *     && (Main.tile[num396, num397].type == 2 || (notTheBees && Main.tile[num396, num397].type == 60))
                 *     && (Main.tile[num396 - 1, num397].type == 2 || (notTheBees && Main.tile[num396 - 1, num397].type == 60))
                 *     && (Main.tile[num396 + 1, num397].type == 2 || (notTheBees && Main.tile[num396 + 1, num397].type == 60))) */
                if (flag19 && tr_worldgen_tile_in_array(w, num396, cs_sub(num397, 1))
                    && tr_worldgen_tile_in_array(w, cs_sub(num396, 1), num397)
                    && tr_worldgen_tile_in_array(w, cs_add(num396, 1), num397)) {
                    bool liquid_ok = (w->liquid[tr_tile_id(w, num396, cs_sub(num397, 1))].amount == 0
                                      || num394 < num395 / 5);
                    uint16_t t_center = w->tile_type[tr_tile_id(w, num396, num397)];
                    uint16_t t_left = w->tile_type[tr_tile_id(w, cs_sub(num396, 1), num397)];
                    uint16_t t_right = w->tile_type[tr_tile_id(w, cs_add(num396, 1), num397)];
                    bool center_ok = (t_center == 2 || (sim->identity.not_the_bees && t_center == 60));
                    bool left_ok = (t_left == 2 || (sim->identity.not_the_bees && t_left == 60));
                    bool right_ok = (t_right == 2 || (sim->identity.not_the_bees && t_right == 60));

                    if (liquid_ok && center_ok && left_ok && right_ok) {
                        /* WorldGen.cs 11378: num397--; */
                        num397 = cs_sub(num397, 1);

                        /* WorldGen.cs 11379: PlaceTile(num396, num397, 488); */
                        rc = tr_worldgen_place_tile(sim, num396, num397, 488, false, false, -1, 0);
                        if (rc < 0)
                            return rc;

                        /* WorldGen.cs 11380: if (Main.tile[num396, num397].active() && Main.tile[num396, num397].type == 488) */
                        id = tr_tile_id(w, num396, num397);
                        if ((w->state[id].bits & TR_STATE_ACTIVE) && w->tile_type[id] == 488) {
                            /* WorldGen.cs 11381: if (genRand.Next(2) == 0) */
                            if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P76_LOG_PICK) == 0) {
                                sim->log_x = num396;
                                sim->log_y = num397;
                            }
                            /* WorldGen.cs 11386: num394 = -1; */
                            num394 = -1;
                        }
                    }
                }
            }
        }
    }

    return TR_WG_OK;
}
