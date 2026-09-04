/* Registered pass 78: WorldGen "Piles" lambda, WorldGen.cs 11486-12003.
 * Placement of decorative piles (185, 186, 187) across underground,
 * underworld, surface, and dungeon/walls. */

#include "terraria/worldgen_pass_078_piles.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_LARGE_PILE = 186,
    TR_TILE_LARGE_PILE2 = 187,
    TR_TILE_SMALL_PILES = 185,
    SITE_P78_L1_X = 7801,
    SITE_P78_L1_Y = 7802,
    SITE_P78_L1_OCEAN_X = 7803,
    SITE_P78_L1_OCEAN_Y = 7804,
    SITE_P78_L1_STYLE = 7805,
    SITE_P78_L1_STYLE_REROLL = 7806,
    SITE_P78_L1_MOSS_CHANCE = 7807,
    SITE_P78_L1_MOSS_STYLE = 7808,
    SITE_P78_L1_DEEP_STYLE = 7809,
    SITE_P78_L1_ICE_STYLE = 7810,
    SITE_P78_L1_JUNGLE_STYLE = 7811,
    SITE_P78_L1_HELL_CHANCE = 7812,
    SITE_P78_L1_HELL_STYLE = 7813,
    SITE_P78_L1_TEMPLE_STYLE = 7814,
    SITE_P78_L1_SHROOM_STYLE = 7815,
    SITE_P78_L1_DESERT_STYLE = 7816,
    SITE_P78_L1_GRANITE_STYLE = 7817,
    SITE_P78_L1_MARBLE_STYLE = 7818,
    SITE_P78_L1_SPECIAL_CHANCE = 7819,
    SITE_P78_L1_DUNGEON_CHANCE = 7820,
    SITE_P78_L1_SMALL_COUNT = 7821,
    SITE_P78_L1_SMALL_DX = 7822,
    SITE_P78_L1_SMALL_DY = 7823,
    SITE_P78_L1_SMALL_STYLE = 7824,
    SITE_P78_L2_X = 7825,
    SITE_P78_L2_Y = 7826,
    SITE_P78_L2_STYLE = 7827,
    SITE_P78_L2_STYLE_REROLL = 7828,
    SITE_P78_L2_DUNGEON_STYLE = 7829,
    SITE_P78_L2_HELL_CHANCE = 7830,
    SITE_P78_L2_HELL_STYLE = 7831,
    SITE_P78_L2_ICE_STYLE = 7832,
    SITE_P78_L2_SMALL_COUNT = 7833,
    SITE_P78_L2_SMALL_DX = 7834,
    SITE_P78_L2_SMALL_DY = 7835,
    SITE_P78_L2_SMALL_STYLE = 7836,
    SITE_P78_L3_X = 7837,
    SITE_P78_L3_Y = 7838,
    SITE_P78_L3_OCEAN_X = 7839,
    SITE_P78_L3_OCEAN_Y = 7840,
    SITE_P78_L3_STYLE = 7841,
    SITE_P78_L3_ICE_STYLE = 7842,
    SITE_P78_L3_SAND_STYLE = 7843,
    SITE_P78_L3_GRASS_STYLE = 7844,
    SITE_P78_L3_COBWEB_STYLE = 7845,
    SITE_P78_L4_X = 7846,
    SITE_P78_L4_Y = 7847,
    SITE_P78_L4_STYLE = 7848,
    SITE_P78_L4_EVIL_STYLE = 7849,
    SITE_P78_L4_ICE_STYLE = 7850,
    SITE_P78_L4_GRASS_STYLE = 7851,
    SITE_P78_L4_COBWEB_STYLE = 7852,
    SITE_P78_L4_SMALL_COUNT = 7853,
    SITE_P78_L4_SMALL_DX = 7854,
    SITE_P78_L4_SMALL_DY = 7855,
    SITE_P78_L4_SMALL_STYLE = 7856,
    SITE_P78_L5_X = 7857,
    SITE_P78_L5_Y = 7858,
    SITE_P78_L5_TEMPLE_CHANCE = 7859,
    SITE_P78_L5_TEMPLE_X = 7860,
    SITE_P78_L5_TEMPLE_Y = 7861,
    SITE_P78_L5_OCEAN_X = 7862,
    SITE_P78_L5_OCEAN_Y = 7863,
    SITE_P78_L5_STYLE_Y = 7864,
    SITE_P78_L5_STYLE_X = 7865,
    SITE_P78_L5_STYLE_X_REROLL = 7866,
    SITE_P78_L5_STYLE_X_1 = 7867,
    SITE_P78_L5_STYLE_X_1_REROLL = 7868,
    SITE_P78_L5_DEEP_X0 = 7869,
    SITE_P78_L5_DEEP_X1 = 7870,
    SITE_P78_L5_COBWEB_X0 = 7871,
    SITE_P78_L5_COBWEB_X1 = 7872,
    SITE_P78_L5_GRANITE_X0 = 7873,
    SITE_P78_L5_GRANITE_X1 = 7874,
    SITE_P78_L5_MARBLE_X0 = 7875,
    SITE_P78_L5_MARBLE_X1 = 7876,
    SITE_P78_L5_DUNGEON_CHANCE = 7877,
    SITE_P78_L5_SMALL_COUNT = 7878,
    SITE_P78_L5_SMALL_DX = 7879,
    SITE_P78_L5_SMALL_DY = 7880,
    SITE_P78_L5_SMALL_STYLE = 7881,
    SITE_P78_L6_X = 7882,
    SITE_P78_L6_Y = 7883,
    SITE_P78_L6_OCEAN_X = 7884,
    SITE_P78_L6_OCEAN_Y = 7885,
    SITE_P78_L6_STYLE_Y = 7886,
    SITE_P78_L6_STYLE_X = 7887,
    SITE_P78_L6_STYLE_X_1 = 7888,
    SITE_P78_L6_GRASS_X1 = 7889,
    SITE_P78_L6_COBWEB_X0 = 7890,
    SITE_P78_L6_COBWEB_X1 = 7891,
    SITE_P78_L7_X = 7892,
    SITE_P78_L7_Y = 7893,
    SITE_P78_L7_STYLE_Y = 7894,
    SITE_P78_L7_STYLE_X = 7895,
    SITE_P78_L7_STYLE_X_1 = 7896,
    SITE_P78_L7_GRASS_X1 = 7897,
    SITE_P78_L7_COBWEB_X0 = 7898,
    SITE_P78_L7_COBWEB_X1 = 7899
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static inline int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static inline int tile_shimmer(const tr_world_t *w, size_t id)
{
    return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_SHIMMER;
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

int tr_worldgen_pass_078_piles(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    if (sim->tile_solid == NULL || sim->tile_solid_len <= 484)
        return TR_WG_ERR_INVAL;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 11488-11496: Main.tileSolid modifications */
    sim->tile_solid[229] = 0;
    sim->tile_solid[190] = 0;
    sim->tile_solid[196] = 0;
    sim->tile_solid[189] = 0;
    sim->tile_solid[202] = 0;
    sim->tile_solid[460] = 0;
    sim->tile_solid[484] = 0;
    if (sim->identity.no_traps)
        sim->tile_solid[138] = 0;

    /* WorldGen.cs 11497-11600: Loop 1 underground large piles */
    for (int32_t num319 = 0; (double)num319 < (double)max_x * 0.06; num319 = cs_add(num319, 1)) {
        int32_t num320 = max_x / 2;
        int flag11 = 0;
        while (!flag11 && num320 > 0) {
            num320 = cs_sub(num320, 1);
            int32_t num321 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L1_X);
            int32_t num322 = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->main_world_surface, cs_sub(max_y, 300), SITE_P78_L1_Y);
            while (tr_worldgen_ocean_depths(sim, num321, num322)) {
                num321 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L1_OCEAN_X);
                num322 = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->main_world_surface, cs_sub(max_y, 300), SITE_P78_L1_OCEAN_Y);
            }

            size_t id321 = tr_tile_id(w, num321, num322);
            if ((w->state[id321].bits & TR_STATE_ACTIVE) == 0) {
                int32_t num323 = TR_TILE_LARGE_PILE;
                while (num322 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num321, cs_add(num322, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num322 = cs_add(num322, 1);
                }

                int32_t num324 = tr_rng_next_max(&sim->gen_rand, 22, SITE_P78_L1_STYLE);
                if (num324 >= 16 && num324 <= 22)
                    num324 = tr_rng_next_max(&sim->gen_rand, 22, SITE_P78_L1_STYLE_REROLL);

                size_t id_below = tr_tile_id(w, num321, cs_add(num322, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];

                if ((below_type == 0 || below_type == 1 || tr_tile_sets_main_tile_moss(below_type))
                    && tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L1_MOSS_CHANCE) == 0) {
                    num324 = tr_rng_next_range(&sim->gen_rand, 23, 29, SITE_P78_L1_MOSS_STYLE);
                    num323 = TR_TILE_LARGE_PILE2;
                }

                if (num322 > cs_sub(max_y, 300)
                    || tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[tr_tile_id(w, num321, num322)])
                    || below_type == 30 || below_type == 19 || below_type == 25 || below_type == 203) {
                    num324 = tr_rng_next_max(&sim->gen_rand, 7, SITE_P78_L1_DEEP_STYLE);
                    num323 = TR_TILE_LARGE_PILE;
                }

                if (below_type == 147 || below_type == 161 || below_type == 162) {
                    num324 = tr_rng_next_range(&sim->gen_rand, 26, 32, SITE_P78_L1_ICE_STYLE);
                    num323 = TR_TILE_LARGE_PILE;
                }

                if (below_type == 60) {
                    num323 = TR_TILE_LARGE_PILE2;
                    num324 = tr_rng_next_max(&sim->gen_rand, 6, SITE_P78_L1_JUNGLE_STYLE);
                }

                if ((below_type == 57 || below_type == 58)
                    && tr_rng_next_max(&sim->gen_rand, 3, SITE_P78_L1_HELL_CHANCE) < 2) {
                    num323 = TR_TILE_LARGE_PILE2;
                    num324 = tr_rng_next_range(&sim->gen_rand, 6, 9, SITE_P78_L1_HELL_STYLE);
                }

                if (below_type == 226) {
                    num323 = TR_TILE_LARGE_PILE2;
                    num324 = tr_rng_next_range(&sim->gen_rand, 18, 23, SITE_P78_L1_TEMPLE_STYLE);
                }

                if (below_type == 70) {
                    num324 = tr_rng_next_range(&sim->gen_rand, 32, 35, SITE_P78_L1_SHROOM_STYLE);
                    num323 = TR_TILE_LARGE_PILE;
                }

                if (below_type == 396 || below_type == 397 || below_type == 404) {
                    num324 = tr_rng_next_range(&sim->gen_rand, 29, 35, SITE_P78_L1_DESERT_STYLE);
                    num323 = TR_TILE_LARGE_PILE2;
                }

                if (below_type == 368) {
                    num324 = tr_rng_next_range(&sim->gen_rand, 35, 41, SITE_P78_L1_GRANITE_STYLE);
                    num323 = TR_TILE_LARGE_PILE2;
                }

                if (below_type == 367) {
                    num324 = tr_rng_next_range(&sim->gen_rand, 41, 47, SITE_P78_L1_MARBLE_STYLE);
                    num323 = TR_TILE_LARGE_PILE2;
                }

                if (num323 == TR_TILE_LARGE_PILE && num324 >= 7 && num324 <= 15
                    && tr_rng_next_max(&sim->gen_rand, 75, SITE_P78_L1_SPECIAL_CHANCE) == 0) {
                    num323 = TR_TILE_LARGE_PILE2;
                    num324 = 17;
                }

                if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[tr_tile_id(w, num321, num322)])
                    && tr_rng_next_max(&sim->gen_rand, 3, SITE_P78_L1_DUNGEON_CHANCE) != 0) {
                    flag11 = 1;
                } else {
                    size_t id_curr = tr_tile_id(w, num321, num322);
                    if (!tile_shimmer(w, id_curr)) {
                        rc = tr_worldgen_place_tile(sim, num321, num322, num323, true, false, -1, num324);
                        if (rc < 0)
                            return rc;
                    }

                    if (w->tile_type[id_curr] == (uint16_t)TR_TILE_LARGE_PILE
                        || w->tile_type[id_curr] == (uint16_t)TR_TILE_LARGE_PILE2) {
                        flag11 = 1;
                    }

                    if (flag11 && num323 == TR_TILE_LARGE_PILE && num324 <= 7) {
                        int32_t num325 = tr_rng_next_range(&sim->gen_rand, 1, 5, SITE_P78_L1_SMALL_COUNT);
                        for (int32_t num326 = 0; num326 < num325; num326 = cs_add(num326, 1)) {
                            int32_t num327 = cs_add(num321, tr_rng_next_range(&sim->gen_rand, -10, 11, SITE_P78_L1_SMALL_DX));
                            int32_t num328 = cs_sub(num322, tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L1_SMALL_DY));
                            if (in_array(w, num327, num328)
                                && (w->state[tr_tile_id(w, num327, num328)].bits & TR_STATE_ACTIVE) == 0) {
                                while (num328 < cs_sub(max_y, 5)) {
                                    size_t id_sub = tr_tile_id(w, num327, cs_add(num328, 1));
                                    if ((w->state[id_sub].bits & TR_STATE_ACTIVE) != 0)
                                        break;
                                    num328 = cs_add(num328, 1);
                                }
                                int32_t x3 = tr_rng_next_range(&sim->gen_rand, 12, 36, SITE_P78_L1_SMALL_STYLE);
                                rc = tr_worldgen_place_small_pile(sim, num327, num328, x3, 0, (uint16_t)TR_TILE_SMALL_PILES);
                                if (rc < 0)
                                    return rc;
                            }
                        }
                    }
                }
            }
        }
    }

    /* WorldGen.cs 11603-11653: Loop 2 underworld large piles */
    for (int32_t num329 = 0; (double)num329 < (double)max_x * 0.01; num329 = cs_add(num329, 1)) {
        int32_t num330 = max_x / 2;
        int flag12 = 0;
        while (!flag12 && num330 > 0) {
            num330 = cs_sub(num330, 1);
            int32_t num331 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L2_X);
            int32_t num332 = tr_rng_next_range(&sim->gen_rand, cs_sub(max_y, 300), cs_sub(max_y, 10), SITE_P78_L2_Y);
            size_t id331 = tr_tile_id(w, num331, num332);
            if ((w->state[id331].bits & TR_STATE_ACTIVE) == 0) {
                int32_t num333 = TR_TILE_LARGE_PILE;
                while (num332 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num331, cs_add(num332, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num332 = cs_add(num332, 1);
                }

                int32_t num334 = tr_rng_next_max(&sim->gen_rand, 22, SITE_P78_L2_STYLE);
                if (num334 >= 16 && num334 <= 22)
                    num334 = tr_rng_next_max(&sim->gen_rand, 22, SITE_P78_L2_STYLE_REROLL);

                size_t id_below = tr_tile_id(w, num331, cs_add(num332, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];

                if (num332 > cs_sub(max_y, 300)
                    || tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[tr_tile_id(w, num331, num332)])
                    || below_type == 30 || below_type == 19) {
                    num334 = tr_rng_next_max(&sim->gen_rand, 7, SITE_P78_L2_DUNGEON_STYLE);
                }

                if ((below_type == 57 || below_type == 58)
                    && tr_rng_next_max(&sim->gen_rand, 3, SITE_P78_L2_HELL_CHANCE) < 2) {
                    num333 = TR_TILE_LARGE_PILE2;
                    num334 = tr_rng_next_range(&sim->gen_rand, 6, 9, SITE_P78_L2_HELL_STYLE);
                }

                if (below_type == 147 || below_type == 161 || below_type == 162)
                    num334 = tr_rng_next_range(&sim->gen_rand, 26, 32, SITE_P78_L2_ICE_STYLE);

                rc = tr_worldgen_place_tile(sim, num331, num332, num333, true, false, -1, num334);
                if (rc < 0)
                    return rc;

                size_t id_curr = tr_tile_id(w, num331, num332);
                if (w->tile_type[id_curr] == (uint16_t)TR_TILE_LARGE_PILE
                    || w->tile_type[id_curr] == (uint16_t)TR_TILE_LARGE_PILE2) {
                    flag12 = 1;
                }

                if (flag12 && num333 == TR_TILE_LARGE_PILE && num334 <= 7) {
                    int32_t num335 = tr_rng_next_range(&sim->gen_rand, 1, 5, SITE_P78_L2_SMALL_COUNT);
                    for (int32_t num336 = 0; num336 < num335; num336 = cs_add(num336, 1)) {
                        int32_t num337 = cs_add(num331, tr_rng_next_range(&sim->gen_rand, -10, 11, SITE_P78_L2_SMALL_DX));
                        int32_t num338 = cs_sub(num332, tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L2_SMALL_DY));
                        if (in_array(w, num337, num338)
                            && (w->state[tr_tile_id(w, num337, num338)].bits & TR_STATE_ACTIVE) == 0) {
                            while (num338 < cs_sub(max_y, 5)) {
                                size_t id_sub = tr_tile_id(w, num337, cs_add(num338, 1));
                                if ((w->state[id_sub].bits & TR_STATE_ACTIVE) != 0)
                                    break;
                                num338 = cs_add(num338, 1);
                            }
                            int32_t x4 = tr_rng_next_range(&sim->gen_rand, 12, 36, SITE_P78_L2_SMALL_STYLE);
                            rc = tr_worldgen_place_small_pile(sim, num337, num338, x4, 0, (uint16_t)TR_TILE_SMALL_PILES);
                            if (rc < 0)
                                return rc;
                        }
                    }
                }
            }
        }
    }

    /* WorldGen.cs 11655-11708: Loop 3 surface large piles */
    for (int32_t num339 = 0; (double)num339 < (double)max_x * 0.003; num339 = cs_add(num339, 1)) {
        int32_t num340 = max_x / 2;
        int flag13 = 0;
        while (!flag13 && num340 > 0) {
            num340 = cs_sub(num340, 1);
            int32_t num341 = TR_TILE_LARGE_PILE;
            int32_t num342 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L3_X);
            int32_t num343 = tr_rng_next_range(&sim->gen_rand, 10, (int32_t)sim->main_world_surface, SITE_P78_L3_Y);
            while (tr_worldgen_ocean_depths(sim, num342, num343)) {
                num342 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L3_OCEAN_X);
                num343 = tr_rng_next_range(&sim->gen_rand, 10, (int32_t)sim->main_world_surface, SITE_P78_L3_OCEAN_Y);
            }

            size_t id342 = tr_tile_id(w, num342, num343);
            if ((w->state[id342].bits & TR_STATE_ACTIVE) == 0) {
                while (num343 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num342, cs_add(num343, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num343 = cs_add(num343, 1);
                }

                int32_t num344 = tr_rng_next_range(&sim->gen_rand, 7, 13, SITE_P78_L3_STYLE);
                size_t id_below = tr_tile_id(w, num342, cs_add(num343, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];

                if (num343 > cs_sub(max_y, 300)
                    || tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[tr_tile_id(w, num342, num343)])
                    || below_type == 30 || below_type == 19 || below_type == 25 || below_type == 203
                    || below_type == 234 || below_type == 112) {
                    num344 = -1;
                }

                if (below_type == 147 || below_type == 161 || below_type == 162)
                    num344 = tr_rng_next_range(&sim->gen_rand, 26, 32, SITE_P78_L3_ICE_STYLE);

                if (below_type == 53) {
                    num341 = TR_TILE_LARGE_PILE2;
                    num344 = tr_rng_next_range(&sim->gen_rand, 52, 55, SITE_P78_L3_SAND_STYLE);
                }

                if (below_type == 2
                    || (in_array(w, cs_sub(num342, 1), cs_add(num343, 1))
                        && (int32_t)w->tile_type[tr_tile_id(w, cs_sub(num342, 1), cs_add(num343, 1))] == 2)
                    || (in_array(w, cs_add(num342, 1), cs_add(num343, 1))
                        && (int32_t)w->tile_type[tr_tile_id(w, cs_add(num342, 1), cs_add(num343, 1))] == 2)) {
                    num341 = TR_TILE_LARGE_PILE2;
                    num344 = tr_rng_next_range(&sim->gen_rand, 14, 17, SITE_P78_L3_GRASS_STYLE);
                }

                if (below_type == 151 || below_type == 274) {
                    num341 = TR_TILE_LARGE_PILE;
                    num344 = tr_rng_next_max(&sim->gen_rand, 7, SITE_P78_L3_COBWEB_STYLE);
                }

                if (num344 >= 0) {
                    rc = tr_worldgen_place_tile(sim, num342, num343, num341, true, false, -1, num344);
                    if (rc < 0)
                        return rc;
                }

                size_t id_curr = tr_tile_id(w, num342, num343);
                if ((int32_t)w->tile_type[id_curr] == num341)
                    flag13 = 1;
            }
        }
    }

    /* WorldGen.cs 11710-11756: Loop 4 surface wall large piles */
    for (int32_t num345 = 0; (double)num345 < (double)max_x * 0.0035; num345 = cs_add(num345, 1)) {
        int32_t num346 = max_x / 2;
        int flag14 = 0;
        while (!flag14 && num346 > 0) {
            num346 = cs_sub(num346, 1);
            int32_t num347 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L4_X);
            int32_t num348 = tr_rng_next_range(&sim->gen_rand, 10, (int32_t)sim->main_world_surface, SITE_P78_L4_Y);
            size_t id347 = tr_tile_id(w, num347, num348);
            if ((w->state[id347].bits & TR_STATE_ACTIVE) == 0 && w->wall_type[id347] > 0) {
                int32_t num349 = TR_TILE_LARGE_PILE;
                while (num348 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num347, cs_add(num348, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num348 = cs_add(num348, 1);
                }

                int32_t num350 = tr_rng_next_range(&sim->gen_rand, 7, 13, SITE_P78_L4_STYLE);
                size_t id_below = tr_tile_id(w, num347, cs_add(num348, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];

                if (num348 > cs_sub(max_y, 300)
                    || tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[tr_tile_id(w, num347, num348)])
                    || below_type == 30 || below_type == 19) {
                    num350 = -1;
                }

                if (below_type == 25)
                    num350 = tr_rng_next_max(&sim->gen_rand, 7, SITE_P78_L4_EVIL_STYLE);

                if (below_type == 147 || below_type == 161 || below_type == 162)
                    num350 = tr_rng_next_range(&sim->gen_rand, 26, 32, SITE_P78_L4_ICE_STYLE);

                if (below_type == 2
                    || (in_array(w, cs_sub(num347, 1), cs_add(num348, 1))
                        && (int32_t)w->tile_type[tr_tile_id(w, cs_sub(num347, 1), cs_add(num348, 1))] == 2)
                    || (in_array(w, cs_add(num347, 1), cs_add(num348, 1))
                        && (int32_t)w->tile_type[tr_tile_id(w, cs_add(num347, 1), cs_add(num348, 1))] == 2)) {
                    num349 = TR_TILE_LARGE_PILE2;
                    num350 = tr_rng_next_range(&sim->gen_rand, 14, 17, SITE_P78_L4_GRASS_STYLE);
                }

                if (below_type == 151 || below_type == 274) {
                    num349 = TR_TILE_LARGE_PILE;
                    num350 = tr_rng_next_max(&sim->gen_rand, 7, SITE_P78_L4_COBWEB_STYLE);
                }

                if (num350 >= 0) {
                    rc = tr_worldgen_place_tile(sim, num347, num348, num349, true, false, -1, num350);
                    if (rc < 0)
                        return rc;
                }

                size_t id_curr = tr_tile_id(w, num347, num348);
                if ((int32_t)w->tile_type[id_curr] == num349)
                    flag14 = 1;

                if (flag14 && num350 <= 7) {
                    int32_t num351 = tr_rng_next_range(&sim->gen_rand, 1, 5, SITE_P78_L4_SMALL_COUNT);
                    for (int32_t num352 = 0; num352 < num351; num352 = cs_add(num352, 1)) {
                        int32_t num353 = cs_add(num347, tr_rng_next_range(&sim->gen_rand, -10, 11, SITE_P78_L4_SMALL_DX));
                        int32_t num354 = cs_sub(num348, tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L4_SMALL_DY));
                        if (in_array(w, num353, num354)
                            && (w->state[tr_tile_id(w, num353, num354)].bits & TR_STATE_ACTIVE) == 0) {
                            while (num354 < cs_sub(max_y, 5)) {
                                size_t id_sub = tr_tile_id(w, num353, cs_add(num354, 1));
                                if ((w->state[id_sub].bits & TR_STATE_ACTIVE) != 0)
                                    break;
                                num354 = cs_add(num354, 1);
                            }
                            int32_t x5 = tr_rng_next_range(&sim->gen_rand, 12, 36, SITE_P78_L4_SMALL_STYLE);
                            rc = tr_worldgen_place_small_pile(sim, num353, num354, x5, 0, (uint16_t)TR_TILE_SMALL_PILES);
                            if (rc < 0)
                                return rc;
                        }
                    }
                }
            }
        }
    }

    /* WorldGen.cs 11758-11867: Loop 5 underground small piles */
    for (int32_t num355 = 0; (double)num355 < (double)max_x * 0.6; num355 = cs_add(num355, 1)) {
        int32_t num356 = max_x / 2;
        int flag15 = 0;
        while (!flag15 && num356 > 0) {
            num356 = cs_sub(num356, 1);
            int32_t num357 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L5_X);
            int32_t num358 = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->main_world_surface, cs_sub(max_y, 20), SITE_P78_L5_Y);

            if ((int32_t)w->wall_type[tr_tile_id(w, num357, num358)] == 87
                && tr_rng_next_max(&sim->gen_rand, 2, SITE_P78_L5_TEMPLE_CHANCE) == 0) {
                num357 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L5_TEMPLE_X);
                num358 = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->main_world_surface, cs_sub(max_y, 20), SITE_P78_L5_TEMPLE_Y);
            }

            while (tr_worldgen_ocean_depths(sim, num357, num358)) {
                num357 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L5_OCEAN_X);
                num358 = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->main_world_surface, cs_sub(max_y, 20), SITE_P78_L5_OCEAN_Y);
            }

            size_t id357 = tr_tile_id(w, num357, num358);
            if ((w->state[id357].bits & TR_STATE_ACTIVE) == 0) {
                while (num358 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num357, cs_add(num358, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num358 = cs_add(num358, 1);
                }

                int32_t num359 = tr_rng_next_max(&sim->gen_rand, 2, SITE_P78_L5_STYLE_Y);
                int32_t num360 = tr_rng_next_max(&sim->gen_rand, 36, SITE_P78_L5_STYLE_X);
                if (num360 >= 28 && num360 <= 35)
                    num360 = tr_rng_next_max(&sim->gen_rand, 36, SITE_P78_L5_STYLE_X_REROLL);

                if (num359 == 1) {
                    num360 = tr_rng_next_max(&sim->gen_rand, 25, SITE_P78_L5_STYLE_X_1);
                    if (num360 >= 16 && num360 <= 24)
                        num360 = tr_rng_next_max(&sim->gen_rand, 25, SITE_P78_L5_STYLE_X_1_REROLL);
                }

                if (num358 > cs_sub(max_y, 300)) {
                    if (num359 == 0)
                        num360 = tr_rng_next_range(&sim->gen_rand, 12, 28, SITE_P78_L5_DEEP_X0);
                    if (num359 == 1)
                        num360 = tr_rng_next_range(&sim->gen_rand, 6, 16, SITE_P78_L5_DEEP_X1);
                }

                size_t id_below = tr_tile_id(w, num357, cs_add(num358, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];
                int32_t curr_wall = (int32_t)w->wall_type[tr_tile_id(w, num357, num358)];

                if (tr_wall_sets_main_wall_dungeon(curr_wall)
                    || below_type == 30 || below_type == 19 || below_type == 25
                    || below_type == 203 || curr_wall == 87) {
                    if (num359 == 0 && num360 < 12)
                        num360 = cs_add(num360, 12);
                    if (num359 == 1 && num360 < 6)
                        num360 = cs_add(num360, 6);
                    if (num359 == 1 && num360 >= 17)
                        num360 = cs_sub(num360, 10);
                }

                if (below_type == 147 || below_type == 161 || below_type == 162) {
                    if (num359 == 0 && num360 < 12)
                        num360 = cs_add(num360, 36);
                    if (num359 == 1 && num360 >= 20)
                        num360 = cs_add(num360, 6);
                    if (num359 == 1 && num360 < 6)
                        num360 = cs_add(num360, 25);
                }

                if (below_type == 151 || below_type == 274) {
                    if (num359 == 0)
                        num360 = tr_rng_next_range(&sim->gen_rand, 12, 28, SITE_P78_L5_COBWEB_X0);
                    if (num359 == 1)
                        num360 = tr_rng_next_range(&sim->gen_rand, 12, 19, SITE_P78_L5_COBWEB_X1);
                }

                if (below_type == 368) {
                    if (num359 == 0)
                        num360 = tr_rng_next_range(&sim->gen_rand, 60, 66, SITE_P78_L5_GRANITE_X0);
                    if (num359 == 1)
                        num360 = tr_rng_next_range(&sim->gen_rand, 47, 53, SITE_P78_L5_GRANITE_X1);
                }

                if (below_type == 367) {
                    if (num359 == 0)
                        num360 = tr_rng_next_range(&sim->gen_rand, 66, 72, SITE_P78_L5_MARBLE_X0);
                    if (num359 == 1)
                        num360 = tr_rng_next_range(&sim->gen_rand, 53, 59, SITE_P78_L5_MARBLE_X1);
                }

                size_t id_curr = tr_tile_id(w, num357, num358);
                if (tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id_curr])
                    && tr_rng_next_max(&sim->gen_rand, 3, SITE_P78_L5_DUNGEON_CHANCE) != 0) {
                    flag15 = 1;
                } else if (!tile_shimmer(w, id_curr)) {
                    rc = tr_worldgen_place_small_pile(sim, num357, num358, num360, num359, (uint16_t)TR_TILE_SMALL_PILES);
                    if (rc < 0)
                        return rc;
                    flag15 = (rc > 0);
                }

                if (flag15 && num359 == 1 && num360 >= 6 && num360 <= 15) {
                    int32_t num361 = tr_rng_next_range(&sim->gen_rand, 1, 5, SITE_P78_L5_SMALL_COUNT);
                    for (int32_t num362 = 0; num362 < num361; num362 = cs_add(num362, 1)) {
                        int32_t num363 = cs_add(num357, tr_rng_next_range(&sim->gen_rand, -10, 11, SITE_P78_L5_SMALL_DX));
                        int32_t num364 = cs_sub(num358, tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L5_SMALL_DY));
                        if (in_array(w, num363, num364)
                            && (w->state[tr_tile_id(w, num363, num364)].bits & TR_STATE_ACTIVE) == 0) {
                            while (num364 < cs_sub(max_y, 5)) {
                                size_t id_sub = tr_tile_id(w, num363, cs_add(num364, 1));
                                if ((w->state[id_sub].bits & TR_STATE_ACTIVE) != 0)
                                    break;
                                num364 = cs_add(num364, 1);
                            }
                            int32_t x6 = tr_rng_next_range(&sim->gen_rand, 12, 36, SITE_P78_L5_SMALL_STYLE);
                            rc = tr_worldgen_place_small_pile(sim, num363, num364, x6, 0, (uint16_t)TR_TILE_SMALL_PILES);
                            if (rc < 0)
                                return rc;
                        }
                    }
                }
            }
        }
    }

    /* WorldGen.cs 11869-11913: Loop 6 surface small piles */
    for (int32_t num365 = 0; (double)num365 < (double)max_x * 0.02; num365 = cs_add(num365, 1)) {
        int32_t num366 = max_x / 2;
        int flag16 = 0;
        while (!flag16 && num366 > 0) {
            num366 = cs_sub(num366, 1);
            int32_t num367 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L6_X);
            int32_t num368 = tr_rng_next_range(&sim->gen_rand, 15, (int32_t)sim->main_world_surface, SITE_P78_L6_Y);
            while (tr_worldgen_ocean_depths(sim, num367, num368)) {
                num367 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L6_OCEAN_X);
                num368 = tr_rng_next_range(&sim->gen_rand, 15, (int32_t)sim->main_world_surface, SITE_P78_L6_OCEAN_Y);
            }

            size_t id367 = tr_tile_id(w, num367, num368);
            if ((w->state[id367].bits & TR_STATE_ACTIVE) == 0) {
                while (num368 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num367, cs_add(num368, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num368 = cs_add(num368, 1);
                }

                int32_t num369 = tr_rng_next_max(&sim->gen_rand, 2, SITE_P78_L6_STYLE_Y);
                int32_t num370 = tr_rng_next_max(&sim->gen_rand, 11, SITE_P78_L6_STYLE_X);
                if (num369 == 1)
                    num370 = tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L6_STYLE_X_1);

                size_t id_below = tr_tile_id(w, num367, cs_add(num368, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];

                if (below_type == 147 || below_type == 161 || below_type == 162) {
                    if (num369 == 0 && num370 < 12)
                        num370 = cs_add(num370, 36);
                    if (num369 == 1 && num370 >= 20)
                        num370 = cs_add(num370, 6);
                    if (num369 == 1 && num370 < 6)
                        num370 = cs_add(num370, 25);
                }

                if (below_type == 2 && num369 == 1)
                    num370 = tr_rng_next_range(&sim->gen_rand, 38, 41, SITE_P78_L6_GRASS_X1);

                if (below_type == 151 || below_type == 274) {
                    if (num369 == 0)
                        num370 = tr_rng_next_range(&sim->gen_rand, 12, 28, SITE_P78_L6_COBWEB_X0);
                    if (num369 == 1)
                        num370 = tr_rng_next_range(&sim->gen_rand, 12, 19, SITE_P78_L6_COBWEB_X1);
                }

                size_t id_curr = tr_tile_id(w, num367, num368);
                if (!tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id_curr])
                    && below_type != 30 && below_type != 19
                    && below_type != 41 && below_type != 43 && below_type != 44
                    && below_type != 481 && below_type != 482 && below_type != 483
                    && below_type != 45 && below_type != 46 && below_type != 47
                    && below_type != 175 && below_type != 176 && below_type != 177
                    && below_type != 53 && below_type != 25 && below_type != 203) {
                    rc = tr_worldgen_place_small_pile(sim, num367, num368, num370, num369, (uint16_t)TR_TILE_SMALL_PILES);
                    if (rc < 0)
                        return rc;
                    flag16 = (rc > 0);
                }
            }
        }
    }

    /* WorldGen.cs 11915-11956: Loop 7 surface dirt/flower wall small piles */
    for (int32_t num371 = 0; (double)num371 < (double)max_x * 0.15; num371 = cs_add(num371, 1)) {
        int32_t num372 = max_x / 2;
        int flag17 = 0;
        while (!flag17 && num372 > 0) {
            num372 = cs_sub(num372, 1);
            int32_t num373 = tr_rng_next_range(&sim->gen_rand, 25, cs_sub(max_x, 25), SITE_P78_L7_X);
            int32_t num374 = tr_rng_next_range(&sim->gen_rand, 15, (int32_t)sim->main_world_surface, SITE_P78_L7_Y);
            size_t id373 = tr_tile_id(w, num373, num374);
            if ((w->state[id373].bits & TR_STATE_ACTIVE) == 0
                && (w->wall_type[id373] == 2 || w->wall_type[id373] == 40)) {
                while (num374 < cs_sub(max_y, 5)) {
                    size_t id_next = tr_tile_id(w, num373, cs_add(num374, 1));
                    if ((w->state[id_next].bits & TR_STATE_ACTIVE) != 0)
                        break;
                    num374 = cs_add(num374, 1);
                }

                int32_t num375 = tr_rng_next_max(&sim->gen_rand, 2, SITE_P78_L7_STYLE_Y);
                int32_t num376 = tr_rng_next_max(&sim->gen_rand, 11, SITE_P78_L7_STYLE_X);
                if (num375 == 1)
                    num376 = tr_rng_next_max(&sim->gen_rand, 5, SITE_P78_L7_STYLE_X_1);

                size_t id_below = tr_tile_id(w, num373, cs_add(num374, 1));
                int32_t below_type = (int32_t)w->tile_type[id_below];

                if (below_type == 147 || below_type == 161 || below_type == 162) {
                    if (num375 == 0 && num376 < 12)
                        num376 = cs_add(num376, 36);
                    if (num375 == 1 && num376 >= 20)
                        num376 = cs_add(num376, 6);
                    if (num375 == 1 && num376 < 6)
                        num376 = cs_add(num376, 25);
                }

                if (below_type == 2 && num375 == 1)
                    num376 = tr_rng_next_range(&sim->gen_rand, 38, 41, SITE_P78_L7_GRASS_X1);

                if (below_type == 151 || below_type == 274) {
                    if (num375 == 0)
                        num376 = tr_rng_next_range(&sim->gen_rand, 12, 28, SITE_P78_L7_COBWEB_X0);
                    if (num375 == 1)
                        num376 = tr_rng_next_range(&sim->gen_rand, 12, 19, SITE_P78_L7_COBWEB_X1);
                }

                size_t id_curr = tr_tile_id(w, num373, num374);
                if ((w->liquid[id_curr].amount != 255 || below_type != 53 || w->wall_type[id_curr] != 0)
                    && !tr_wall_sets_main_wall_dungeon((int32_t)w->wall_type[id_curr])
                    && below_type != 30 && below_type != 19
                    && below_type != 41 && below_type != 43 && below_type != 44
                    && below_type != 481 && below_type != 482 && below_type != 483
                    && below_type != 45 && below_type != 46 && below_type != 47
                    && below_type != 175 && below_type != 176 && below_type != 177
                    && below_type != 25 && below_type != 203) {
                    rc = tr_worldgen_place_small_pile(sim, num373, num374, num376, num375, (uint16_t)TR_TILE_SMALL_PILES);
                    if (rc < 0)
                        return rc;
                    flag17 = (rc > 0);
                }
            }
        }
    }

    /* WorldGen.cs 11958-11965: Main.tileSolid restorations */
    sim->tile_solid[190] = 1;
    sim->tile_solid[192] = 1;
    sim->tile_solid[196] = 1;
    sim->tile_solid[189] = 1;
    sim->tile_solid[202] = 1;
    sim->tile_solid[225] = 1;
    sim->tile_solid[460] = 1;
    sim->tile_solid[138] = 1;

    return TR_WG_OK;
}
