#include "terraria/worldgen_pass_075_surface_ore_and_stone.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_P75_ORE_COUNT = 7500,
    SITE_P75_ORE_X = 7501,
    SITE_P75_ORE_X_REROLL = 7502,
    SITE_P75_ORE_Y = 7503,
    SITE_P75_STONE_COUNT = 7504,
    SITE_P75_STONE_X = 7505,
    SITE_P75_STONE_X_REROLL = 7506,
    SITE_P75_STONE_Y = 7507,
    SITE_P75_ORE_TIER = 7508,
    SITE_P75_ORE_DROP = 7509,
    SITE_P75_ORE_VEIN_LEN = 7510,
    SITE_P75_ORE_STEP_X = 7511,
    SITE_P75_ORE_STEP_Y = 7512,
    SITE_P75_ORE_STEP_Y_EXTRA = 7513,
    SITE_P75_ORE_BRANCH_CHANCE = 7514,
    SITE_P75_ORE_BRANCH_X = 7515,
    SITE_P75_ORE_BRANCH_Y = 7516,
    SITE_P75_ORE_VEC_X = 7517,
    SITE_P75_ORE_VEC_Y = 7518,
    SITE_P75_ORE_SIZE = 7519,
    SITE_P75_ORE_STEPS = 7520,
    SITE_P75_ORE_SIZE_BONUS_1 = 7521,
    SITE_P75_ORE_SIZE_BONUS_2 = 7522,
    SITE_P75_ORE_STEPS_BONUS_1 = 7523,
    SITE_P75_ORE_STEPS_BONUS_2 = 7524,
    SITE_P75_ORE_BLOB_R1 = 7525,
    SITE_P75_ORE_BLOB_R2 = 7526,
    SITE_P75_ORE_BLOB_MULT = 7527,
    SITE_P75_ORE_BLOB_ACTIVE = 7528,
    SITE_P75_ORE_DRIFT_X = 7529,
    SITE_P75_ORE_DRIFT_Y = 7530,
    SITE_P75_STONE_VEC_X = 7531,
    SITE_P75_STONE_VEC_Y = 7532,
    SITE_P75_STONE_SIZE = 7533,
    SITE_P75_STONE_STEPS = 7534,
    SITE_P75_STONE_SIZE_BONUS_1 = 7535,
    SITE_P75_STONE_SIZE_BONUS_2 = 7536,
    SITE_P75_STONE_STEPS_BONUS_1 = 7537,
    SITE_P75_STONE_STEPS_BONUS_2 = 7538,
    SITE_P75_STONE_BLOB_R = 7539,
    SITE_P75_STONE_BLOB_MULT = 7540,
    SITE_P75_STONE_PILE_CHANCE = 7541,
    SITE_P75_STONE_PILE_LARGE_CHANCE = 7542,
    SITE_P75_STONE_PILE_LARGE_STYLE = 7543,
    SITE_P75_STONE_PILE_SMALL1_CHANCE = 7544,
    SITE_P75_STONE_PILE_SMALL1_STYLE = 7545,
    SITE_P75_STONE_PILE_SMALL0_STYLE = 7546,
    SITE_P75_STONE_DRIFT_X = 7547,
    SITE_P75_STONE_DRIFT_Y = 7548
};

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

static inline bool in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

/* WorldGen.cs:5523-5531: OreHelper */
static void ore_helper(tr_world_t *w, int32_t x, int32_t y)
{
    for (int32_t i = x - 1; i <= x + 1; i++) {
        for (int32_t j = y - 1; j <= y + 1; j++) {
            if (in_array(w, i, j)) {
                size_t id = tr_tile_id(w, i, j);
                uint16_t tt = w->tile_type[id];
                if (tt == 1 || tt == 40) {
                    w->tile_type[id] = 0;
                }
            }
        }
    }
}

/* WorldGen.cs:5814-5936: OrePatch */
static int ore_patch(tr_worldgen_sim_t *sim, int32_t x, int32_t y, bool *success)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    tr_world_t *w = sim->world;
    int rc;

    *success = false;

    /* WorldGen.cs:5816-5818 */
    uint16_t type = (uint16_t)sim->saved_copper;
    if (tr_rng_next_max(rng, 3, SITE_P75_ORE_TIER) == 0) {
        type = (uint16_t)sim->saved_iron;
    }

    /* WorldGen.cs:5820-5825 */
    int32_t num = x;
    int32_t num2 = y;
    while (!tr_worldgen_solid_tile(sim, num, num2, 0)) {
        num2++;
        if ((double)num2 > sim->main_world_surface)
            return TR_WG_OK;
    }

    /* WorldGen.cs:5827-5828 */
    if (!in_array(w, num, num2) || !in_array(w, num - 1, num2) || !in_array(w, num + 1, num2))
        return TR_WG_OK;

    size_t id_c = tr_tile_id(w, num, num2);
    size_t id_l = tr_tile_id(w, num - 1, num2);
    size_t id_r = tr_tile_id(w, num + 1, num2);

    if (!tr_tile_sets_conversion_grass((int32_t)w->tile_type[id_c])
        || !tr_tile_sets_conversion_grass((int32_t)w->tile_type[id_l])
        || !tr_tile_sets_conversion_grass((int32_t)w->tile_type[id_r]))
        return TR_WG_OK;

    /* WorldGen.cs:5830-5831 */
    if (w->wall_type[id_c] > 0)
        return TR_WG_OK;

    /* WorldGen.cs:5833-5838 */
    for (int32_t i = num - 10; i <= num + 10; i++) {
        for (int32_t j = num2 + 7; j <= num2 + 30; j++) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            size_t id = tr_tile_id(w, i, j);
            int32_t tt = (int32_t)w->tile_type[id];
            if (!(w->state[id].bits & TR_STATE_ACTIVE)
                || tr_tile_sets_main_tile_dungeon(tt)
                || tr_tile_sets_clouds(tt)
                || tr_tile_sets_conversion_sand(tt)
                || w->wall_type[id] == 0)
                return TR_WG_OK;
        }
    }

    /* WorldGen.cs:5840-5845 */
    num2 += tr_rng_next_max(rng, 2, SITE_P75_ORE_DROP);
    if (!in_array(w, num, num2))
        return TR_WG_OK;
    size_t id_drop = tr_tile_id(w, num, num2);
    w->tile_type[id_drop] = type;
    w->state[id_drop].bits |= TR_STATE_ACTIVE;
    ore_helper(w, num, num2);
    if (!sim->gen) {
        rc = tr_worldgen_square_tile_frame(sim, num, num2, 1);
        if (rc < 0)
            return rc;
    }

    /* WorldGen.cs:5847-5874 */
    int32_t num3 = num2;
    while (num2 < num3 + tr_rng_next_range(rng, 8, 13, SITE_P75_ORE_VEIN_LEN)) {
        num += tr_rng_next_range(rng, -1, 2, SITE_P75_ORE_STEP_X);
        num2 += tr_rng_next_range(rng, 1, 3, SITE_P75_ORE_STEP_Y);
        if (tr_rng_next_max(rng, 3, SITE_P75_ORE_STEP_Y_EXTRA) == 0)
            num2++;

        if (in_array(w, num, num2)) {
            size_t id = tr_tile_id(w, num, num2);
            w->tile_type[id] = type;
            w->state[id].bits |= TR_STATE_ACTIVE;
            ore_helper(w, num, num2);
            if (!sim->gen) {
                rc = tr_worldgen_square_tile_frame(sim, num, num2, 1);
                if (rc < 0)
                    return rc;
            }
        }

        if (tr_rng_next_max(rng, 4, SITE_P75_ORE_BRANCH_CHANCE) == 0) {
            int32_t num4 = num + tr_rng_next_range(rng, -2, 3, SITE_P75_ORE_BRANCH_X);
            int32_t num5 = num2 + tr_rng_next_max(rng, 2, SITE_P75_ORE_BRANCH_Y);
            if (in_array(w, num4, num5)) {
                size_t id_b = tr_tile_id(w, num4, num5);
                w->tile_type[id_b] = type;
                w->state[id_b].bits |= TR_STATE_ACTIVE;
                ore_helper(w, num4, num5);
                if (!sim->gen) {
                    rc = tr_worldgen_square_tile_frame(sim, num4, num5, 1);
                    if (rc < 0)
                        return rc;
                }
            }
        }
    }

    /* WorldGen.cs:5876-5888 */
    double vec_x = (double)num;
    double vec_y = (double)num2;
    double vec2_x = tr_rng_next_double(rng, SITE_P75_ORE_VEC_X) * 0.6 - 0.3;
    double vec2_y = tr_rng_next_double(rng, SITE_P75_ORE_VEC_Y) * 0.5 + 0.5;
    double num6 = (double)tr_rng_next_range(rng, 5, 9, SITE_P75_ORE_SIZE);
    int32_t num7 = tr_rng_next_range(rng, 9, 14, SITE_P75_ORE_STEPS);
    if (tr_rng_next_max(rng, 3, SITE_P75_ORE_SIZE_BONUS_1) == 0)
        num6 += (double)tr_rng_next_max(rng, 2, SITE_P75_ORE_SIZE_BONUS_2);
    if (tr_rng_next_max(rng, 3, SITE_P75_ORE_STEPS_BONUS_1) == 0)
        num7 += tr_rng_next_max(rng, 2, SITE_P75_ORE_STEPS_BONUS_2);

    /* WorldGen.cs:5890-5933 */
    while (num7 > 0) {
        num7--;
        int32_t k_min = num - (int32_t)num6 * 4;
        int32_t l_min = num2 - (int32_t)num6 * 4;
        for (int32_t k = k_min; (double)k <= (double)num + num6 * 4.0; k++) {
            for (int32_t l = l_min; (double)l <= (double)num2 + num6 * 4.0; l++) {
                double r1 = tr_rng_next_double(rng, SITE_P75_ORE_BLOB_R1);
                double r2 = tr_rng_next_double(rng, SITE_P75_ORE_BLOB_R2);
                double num8 = num6 * (0.5 + r1 * 0.5) * 0.1;
                double num9 = num6 * (0.7 + r2 * 0.6) * 0.3;
                if (tr_rng_next_max(rng, 8, SITE_P75_ORE_BLOB_MULT) == 0)
                    num9 *= 2.0;

                double dx = vec_x - (double)k;
                double dy = vec_y - (double)l;
                double len = sqrt(dx * dx + dy * dy);

                if (len < num8) {
                    if (in_array(w, k, l)) {
                        size_t id = tr_tile_id(w, k, l);
                        w->state[id].bits &= ~TR_STATE_ACTIVE;
                    }
                } else if (len < num9) {
                    if (in_array(w, k, l)) {
                        size_t id = tr_tile_id(w, k, l);
                        w->tile_type[id] = type;
                        if (tr_rng_next_max(rng, 4, SITE_P75_ORE_BLOB_ACTIVE) == 0)
                            w->state[id].bits |= TR_STATE_ACTIVE;
                        ore_helper(w, k, l);
                        if (!sim->gen) {
                            rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                            if (rc < 0)
                                return rc;
                        }
                    }
                }
            }
        }
        vec_x += vec2_x;
        vec_y += vec2_y;
        vec2_x += tr_rng_next_double(rng, SITE_P75_ORE_DRIFT_X) * 0.2 - 0.1;
        vec2_y += tr_rng_next_double(rng, SITE_P75_ORE_DRIFT_Y) * 0.2 - 0.1;
        /* Utils.Clamp results discarded in C# lines 5930-5931. */
    }

    *success = true;
    return TR_WG_OK;
}

/* WorldGen.cs:5533-5623: StonePatch */
static int stone_patch(tr_worldgen_sim_t *sim, int32_t x, int32_t y, bool *success)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    tr_world_t *w = sim->world;
    int rc;

    *success = false;

    /* WorldGen.cs:5535-5540 */
    int32_t num = y;
    while (!tr_worldgen_solid_tile(sim, x, num, 0)) {
        num++;
        if ((double)num > sim->main_world_surface)
            return TR_WG_OK;
    }

    /* WorldGen.cs:5542-5543 */
    if (!in_array(w, x, num) || !in_array(w, x - 1, num) || !in_array(w, x + 1, num))
        return TR_WG_OK;

    size_t id_c = tr_tile_id(w, x, num);
    size_t id_l = tr_tile_id(w, x - 1, num);
    size_t id_r = tr_tile_id(w, x + 1, num);

    if (!tr_tile_sets_conversion_grass((int32_t)w->tile_type[id_c])
        || !tr_tile_sets_conversion_grass((int32_t)w->tile_type[id_l])
        || !tr_tile_sets_conversion_grass((int32_t)w->tile_type[id_r]))
        return TR_WG_OK;

    /* WorldGen.cs:5545-5546 */
    if (w->wall_type[id_c] > 0)
        return TR_WG_OK;

    /* WorldGen.cs:5548-5553 */
    for (int32_t i = x - 10; i <= x + 10; i++) {
        for (int32_t j = num + 7; j <= num + 30; j++) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            size_t id = tr_tile_id(w, i, j);
            int32_t tt = (int32_t)w->tile_type[id];
            if (!(w->state[id].bits & TR_STATE_ACTIVE)
                || tr_tile_sets_main_tile_dungeon(tt)
                || tr_tile_sets_clouds(tt)
                || tr_tile_sets_conversion_sand(tt)
                || w->wall_type[id] == 0
                || tt == 199 || tt == 23)
                return TR_WG_OK;
        }
    }

    /* WorldGen.cs:5555-5567 */
    double vec_x = (double)x;
    double vec_y = (double)num;
    double vec2_x = tr_rng_next_double(rng, SITE_P75_STONE_VEC_X) * 0.6 - 0.3;
    double vec2_y = tr_rng_next_double(rng, SITE_P75_STONE_VEC_Y) * 0.5 + 0.5;
    double num2 = (double)tr_rng_next_range(rng, 13, 18, SITE_P75_STONE_SIZE);
    int32_t num3 = tr_rng_next_range(rng, 13, 19, SITE_P75_STONE_STEPS);
    if (tr_rng_next_max(rng, 3, SITE_P75_STONE_SIZE_BONUS_1) == 0)
        num2 += (double)tr_rng_next_max(rng, 3, SITE_P75_STONE_SIZE_BONUS_2);
    if (tr_rng_next_max(rng, 3, SITE_P75_STONE_STEPS_BONUS_1) == 0)
        num3 += tr_rng_next_max(rng, 3, SITE_P75_STONE_STEPS_BONUS_2);

    /* WorldGen.cs:5569-5620 */
    while (num3 > 0) {
        num3--;
        int32_t k_min = x - (int32_t)num2 * 4;
        int32_t l_min = num - (int32_t)num2 * 4;
        for (int32_t k = k_min; (double)k <= (double)x + num2 * 4.0; k++) {
            for (int32_t l = l_min; (double)l <= (double)num + num2 * 4.0; l++) {
                double r = tr_rng_next_double(rng, SITE_P75_STONE_BLOB_R);
                double num4 = num2 * (0.7 + r * 0.6) * 0.3;
                if (tr_rng_next_max(rng, 8, SITE_P75_STONE_BLOB_MULT) == 0)
                    num4 *= 2.0;

                double dx = vec_x - (double)k;
                double dy = vec_y - (double)l;
                double len = sqrt(dx * dx + dy * dy);

                /* WorldGen.cs:5579-5590 */
                if (in_array(w, k, l) && in_array(w, k, l + 1)) {
                    size_t id_kl = tr_tile_id(w, k, l);
                    size_t id_kl1 = tr_tile_id(w, k, l + 1);

                    if (len < num4 * 2.0
                        && !(w->state[id_kl].bits & TR_STATE_ACTIVE)
                        && (w->state[id_kl1].bits & TR_STATE_ACTIVE)
                        && w->tile_type[id_kl1] == 1
                        && tr_rng_next_max(rng, 7, SITE_P75_STONE_PILE_CHANCE) == 0
                        && tr_worldgen_solid_tile(sim, k - 1, l + 1, 0)
                        && tr_worldgen_solid_tile(sim, k + 1, l + 1, 0)) {

                        if (tr_rng_next_max(rng, 3, SITE_P75_STONE_PILE_LARGE_CHANCE) != 0) {
                            int32_t style = tr_rng_next_range(rng, 7, 13, SITE_P75_STONE_PILE_LARGE_STYLE);
                            rc = tr_worldgen_place_tile(sim, k, l, 186, true, false, -1, style);
                            if (rc < 0)
                                return rc;
                        }

                        if (tr_rng_next_max(rng, 3, SITE_P75_STONE_PILE_SMALL1_CHANCE) != 0) {
                            int32_t px = tr_rng_next_max(rng, 6, SITE_P75_STONE_PILE_SMALL1_STYLE);
                            rc = tr_worldgen_place_small_pile(sim, k, l, px, 1, 185);
                            if (rc < 0)
                                return rc;
                        }

                        int32_t px0 = tr_rng_next_max(rng, 6, SITE_P75_STONE_PILE_SMALL0_STYLE);
                        rc = tr_worldgen_place_small_pile(sim, k, l, px0, 0, 185);
                        if (rc < 0)
                            return rc;
                    }
                }

                /* WorldGen.cs:5592-5597 */
                if (len < num4) {
                    if (in_array(w, k, l)) {
                        size_t id = tr_tile_id(w, k, l);
                        uint16_t tt = w->tile_type[id];
                        int s = tr_worldgen_tile_solid(sim, (int32_t)tt);
                        if (s < 0)
                            s = tr_worldgen_tbl_solid((int32_t)tt);
                        if (s > 0)
                            w->tile_type[id] = 1;
                        if (!sim->gen) {
                            rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                            if (rc < 0)
                                return rc;
                        }
                    }
                }
            }
        }
        vec_x += vec2_x;
        vec_y += vec2_y;
        vec2_x += tr_rng_next_double(rng, SITE_P75_STONE_DRIFT_X) * 0.2 - 0.1;
        vec2_y += tr_rng_next_double(rng, SITE_P75_STONE_DRIFT_Y) * 0.2 - 0.1;
        /* Utils.Clamp results discarded in C# lines 5612-5613. */
    }

    *success = true;
    return TR_WG_OK;
}

/* WorldGen.cs:11241-11293: "Surface Ore and Stone" */
int tr_worldgen_pass_075_surface_ore_and_stone(tr_worldgen_sim_t *sim)
{
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;

    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;

    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t max_x = sim->world->width;

    /* WorldGen.cs:11242 progress.Set(1.0); */
    /* WorldGen.cs:11243 */
    int32_t min_ore = (int32_t)((int64_t)max_x * 5 / 4200);
    int32_t max_ore = (int32_t)((int64_t)max_x * 10 / 4200);
    int32_t num405 = tr_rng_next_range(rng, min_ore, max_ore, SITE_P75_ORE_COUNT);

    /* WorldGen.cs:11244-11270 */
    for (int32_t num406 = 0; num406 < num405; num406++) {
        int32_t num407 = max_x / 420;
        while (num407 > 0) {
            num407--;
            int32_t num408 = tr_rng_next_range(rng, TR_WORLDGEN_BEACH_DISTANCE,
                                               max_x - TR_WORLDGEN_BEACH_DISTANCE,
                                               SITE_P75_ORE_X);
            while ((double)num408 >= (double)max_x * 0.48
                   && (double)num408 <= (double)max_x * 0.52) {
                num408 = tr_rng_next_range(rng, TR_WORLDGEN_BEACH_DISTANCE,
                                           max_x - TR_WORLDGEN_BEACH_DISTANCE,
                                           SITE_P75_ORE_X_REROLL);
            }

            int32_t y3 = tr_rng_next_range(rng, (int32_t)sim->gen_world_surface_low,
                                           (int32_t)sim->gen_world_surface,
                                           SITE_P75_ORE_Y);
            bool flag20 = false;
            for (int32_t num409 = 0; num409 < sim->num_ore_patch; num409++) {
                if (abs(num408 - sim->ore_patch_x[num409]) < 200)
                    flag20 = true;
            }

            if (!flag20) {
                bool placed = false;
                rc = ore_patch(sim, num408, y3, &placed);
                if (rc != TR_WG_OK)
                    return rc;
                if (placed) {
                    if (sim->num_ore_patch < TR_WG_ORE_PATCH_CAP - 1) {
                        sim->ore_patch_x[sim->num_ore_patch] = num408;
                        sim->num_ore_patch++;
                    }
                    break;
                }
            }
        }
    }

    /* WorldGen.cs:11272 */
    int32_t max_stone = (int32_t)((int64_t)max_x * 7 / 4200);
    int32_t num405_stone = tr_rng_next_range(rng, 1, max_stone, SITE_P75_STONE_COUNT);

    /* WorldGen.cs:11273-11292 */
    for (int32_t num410 = 0; num410 < num405_stone; num410++) {
        int32_t num411 = max_x / 420;
        while (num411 > 0) {
            num411--;
            int32_t num412 = tr_rng_next_range(rng, TR_WORLDGEN_BEACH_DISTANCE,
                                               max_x - TR_WORLDGEN_BEACH_DISTANCE,
                                               SITE_P75_STONE_X);
            while ((double)num412 >= (double)max_x * 0.47
                   && (double)num412 <= (double)max_x * 0.53) {
                num412 = tr_rng_next_range(rng, TR_WORLDGEN_BEACH_DISTANCE,
                                           max_x - TR_WORLDGEN_BEACH_DISTANCE,
                                           SITE_P75_STONE_X_REROLL);
            }

            int32_t y4 = tr_rng_next_range(rng, (int32_t)sim->gen_world_surface_low,
                                           (int32_t)sim->gen_world_surface,
                                           SITE_P75_STONE_Y);
            bool flag21 = false;
            for (int32_t num413 = 0; num413 < sim->num_ore_patch; num413++) {
                if (abs(num412 - sim->ore_patch_x[num413]) < 100)
                    flag21 = true;
            }

            if (!flag21) {
                bool placed = false;
                rc = stone_patch(sim, num412, y4, &placed);
                if (rc != TR_WG_OK)
                    return rc;
                if (placed)
                    break;
            }
        }
    }

    return TR_WG_OK;
}
