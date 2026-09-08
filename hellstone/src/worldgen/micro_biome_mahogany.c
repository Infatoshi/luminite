/* MahoganyTreeBiome.cs. Used by pass 102. */

#include "terraria/worldgen_micro_biomes.h"

#include <math.h>

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_pass_062_jungle_chests_placement.h"
#include "terraria/worldgen_structure_map.h"

enum {
    SITE_P102_MAH_D = 10260,
    SITE_P102_MAH_SIGN = 10261,
    SITE_P102_MAH_BR = 10262,
    SITE_P102_MAH_DRUNK = 10263
};

static const uint16_t k_skip_t[4] = { 21, 467, 226, 237 };
static const uint16_t k_skip_w[1] = { 87 };
static const uint16_t k_skip_leaf_t[5] = { 383, 21, 467, 226, 237 };
static const uint16_t k_skip_leaf_w[2] = { 78, 87 };
static const uint16_t k_scan_m[5] = { 0, 59, 60, 147, 1 };

int tr_p102_mahogany_place(tr_worldgen_sim_t *sim,
                           tr_worldgen_pass_102_workspace_t *ws, int32_t ox,
                           int32_t oy, int *placed)
{
    tr_gen_search_t search;
    int32_t result_x;
    int32_t result_y;
    int32_t result2_x;
    int32_t result2_y;
    int found;
    uint8_t valid[TR_TILE_SETS_COUNT];
    tr_rect_i32_t area;
    int can;
    int32_t counts[5];
    int32_t n_dirt;
    int32_t n_jungle;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    double num6;
    double num7;
    int32_t i;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t j;
    double num11;
    int32_t num12;
    double num13;
    int32_t num14;
    int32_t k;
    double angle;
    int32_t contain;
    int chest_item;
    int placed_chest;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    int rc;

    *placed = 0;
    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_DOWN;
    search.max_distance = 200;
    search.cond = TR_GEN_COND_IS_SOLID;
    search.area = TR_GEN_AREA_AND;
    search.area_w = 6;
    search.area_h = 1;
    rc = tr_world_utils_find(sim, ox - 3, oy, &search, &result_x, &result_y,
                             &found);
    if (rc != TR_WG_OK)
        return rc;
    if (!found)
        return TR_WG_OK;
    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_UP;
    search.max_distance = 120;
    search.cond = TR_GEN_COND_IS_SOLID;
    search.area = TR_GEN_AREA_OR;
    search.area_w = 6;
    search.area_h = 1;
    rc = tr_world_utils_find(sim, result_x, result_y - 5, &search, &result2_x,
                             &result2_y, &found);
    if (rc != TR_WG_OK)
        return rc;
    if (!found || result_y - 5 - result2_y > 60)
        return TR_WG_OK;
    if (result_y - result2_y < 30)
        return TR_WG_OK;
    tr_p102_fill_general(valid, TR_TILE_SETS_COUNT);
    area.x = result_x - 30;
    area.y = result_y - 60;
    area.width = 60;
    area.height = 90;
    rc = tr_worldgen_structure_can_place(sim, area, valid, TR_TILE_SETS_COUNT, 0,
                                         &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;
    /* MahoganyTreeBiome.cs 25-32: drunkWorldGen draws Next(50) and skips the
     * jungle/dirt scanner on 0 so trees can spawn outside jungle. */
    if (!sim->identity.drunk
        || tr_rng_next_max(&sim->gen_rand, 50, SITE_P102_MAH_DRUNK) > 0) {
        counts[0] = counts[1] = counts[2] = counts[3] = counts[4] = 0;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_rectangle(&shape, 50, 50);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_tile_scanner(&action, k_scan_m, 5, counts);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, result_x - 25, result_y - 25, &shape,
                                &action);
        if (rc < 0)
            return rc;
        n_dirt = counts[0] + counts[4];
        n_jungle = counts[1] + counts[2];
        if (counts[3] > n_jungle || n_dirt > n_jungle || n_jungle < 50)
            return TR_WG_OK;
    }

    num3 = (result_y - result2_y - 9) / 5;
    num4 = num3 * 5;
    num5 = 0;
    num6 = tr_rng_next_double(&sim->gen_rand, SITE_P102_MAH_D) + 1.0;
    num7 = tr_rng_next_double(&sim->gen_rand, SITE_P102_MAH_D) + 2.0;
    if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P102_MAH_SIGN) == 0)
        num7 = 0.0 - num7;
    for (i = 0; i < num3; i++) {
        num8 = tr_f64_to_i32(sin((double)(i + 1) / 12.0 * num6
                                 * 3.1415927410125732)
                             * num7);
        num9 = (num8 < num5) ? (num8 - num5) : 0;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_rectangle(&shape, 6 + ((num8 - num5) < 0
                                                     ? -(num8 - num5)
                                                     : (num8 - num5)),
                                    7);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_remove_wall(&action);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 383, 0, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_frames(&action, 0);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, result_x + num5 + num9,
                                result_y - (i + 1) * 5, &shape, &action);
        if (rc < 0)
            return rc;

        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_rectangle(&shape, 2 + ((num8 - num5) < 0
                                                     ? -(num8 - num5)
                                                     : (num8 - num5)),
                                    5);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_clear_tile(&action, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_place_wall(&action, 78, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, result_x + num5 + num9 + 2,
                                result_y - (i + 1) * 5, &shape, &action);
        if (rc < 0)
            return rc;

        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_rectangle(&shape, 2, 2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_clear_tile(&action, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_place_wall(&action, 78, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, result_x + num5 + 2, result_y - i * 5,
                                &shape, &action);
        if (rc < 0)
            return rc;
        num5 = num8;
    }

    num10 = 6;
    if (num7 < 0.0)
        num10 = 0;
    ws->ep_n = 0;
    for (j = 0; j < 2; j++) {
        num11 = ((double)j + 1.0) / 3.0;
        num12 = num10
            + tr_f64_to_i32(sin((double)num3 * num11 / 12.0 * num6
                                * 3.1415927410125732)
                            * num7);
        num13 = tr_rng_next_double(&sim->gen_rand, SITE_P102_MAH_D)
                * 0.7853981852531433
            - 0.7853981852531433 - 0.2;
        if (num10 == 0)
            num13 -= 1.5707963705062866;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_branch(&shape, num13,
                                 (double)tr_rng_next_range(&sim->gen_rand, 12,
                                                           16, SITE_P102_MAH_BR));
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_shape_branch_endpoints(&shape, ws->ep_x, ws->ep_y, &ws->ep_n,
                                           TR_P102_EP_CAP);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 383, 0, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_frames(&action, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, result_x + num12,
                                result_y - tr_f64_to_i32((double)(num3 * 5)
                                                         * num11),
                                &shape, &action);
        if (rc < 0)
            return rc;
        num10 = 6 - num10;
    }

    num14 = tr_f64_to_i32(sin((double)num3 / 12.0 * num6 * 3.1415927410125732)
                          * num7);
    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_branch(&shape, -0.6853981852531433,
                             (double)tr_rng_next_range(&sim->gen_rand, 16, 22,
                                                       SITE_P102_MAH_BR));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_shape_branch_endpoints(&shape, ws->ep_x, ws->ep_y, &ws->ep_n,
                                       TR_P102_EP_CAP);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_tile(&action, 383, 0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_frames(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, result_x + 6 + num14, result_y - num4, &shape,
                            &action);
    if (rc < 0)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_branch(&shape, -2.45619455575943,
                             (double)tr_rng_next_range(&sim->gen_rand, 16, 22,
                                                       SITE_P102_MAH_BR));
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_shape_branch_endpoints(&shape, ws->ep_x, ws->ep_y, &ws->ep_n,
                                       TR_P102_EP_CAP);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_tile(&action, 383, 0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_frames(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, result_x + num14, result_y - num4, &shape,
                            &action);
    if (rc < 0)
        return rc;

    for (k = 0; k < ws->ep_n; k++) {
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_circle(&shape, 4);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_blotches_xy(&action, 4, 2, 0.3);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip_leaf_t, 5);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_walls(&action, k_skip_leaf_w, 2);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 384, 0, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_frames(&action, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, ws->ep_x[k], ws->ep_y[k], &shape, &action);
        if (rc < 0)
            return rc;
    }

    for (k = 0; k < 4; k++) {
        angle = (double)k / 3.0 * 2.0 + 0.57075;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_root(&shape, angle,
                               (double)tr_rng_next_range(&sim->gen_rand, 40, 60,
                                                         SITE_P102_MAH_BR));
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip_t, 4);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_walls(&action, k_skip_w, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 383, 1, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, result_x, result_y, &shape, &action);
        if (rc < 0)
            return rc;
    }

    if (tr_rng_next_max(&sim->gen_rand, 4, SITE_P102_MAH_SIGN) != 0) {
        rc = tr_worldgen_get_next_jungle_chest_item(sim, &chest_item);
        if (rc != TR_WG_OK)
            return rc;
        contain = chest_item;
    } else {
        contain = 0;
    }
    rc = tr_worldgen_add_buried_chest(sim, sim->chests, result_x + 3,
                                      result_y - 1, contain, 0, 10, 0, 0,
                                      &placed_chest);
    if (rc != TR_WG_OK)
        return rc;
    area.x = result_x - 30;
    area.y = result_y - 30;
    area.width = 60;
    area.height = 60;
    rc = tr_worldgen_add_protected_structure(sim, area, 0);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
