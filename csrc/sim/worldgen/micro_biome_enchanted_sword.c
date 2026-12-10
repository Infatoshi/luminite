/* EnchantedSwordBiome.cs. Used by pass 102. */

#include "terraria/worldgen_micro_biomes.h"

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"

enum { SITE_P102_SWORD_SCALE = 10230, SITE_P102_SWORD_CHANCE = 10231 };

int tr_p102_enchanted_sword_place(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                                  double chance_entrance,
                                  double chance_real_sword, int *placed)
{
    static const uint16_t k_scan[2] = { 0, 1 };
    static const uint16_t k_skip[2] = { 191, 192 };
    static const uint16_t k_sand[1] = { 53 };
    int32_t counts[2];
    int32_t result_x;
    int32_t result_y;
    int found;
    int found_sand;
    int32_t dummy_x;
    int32_t dummy_y;
    tr_gen_search_t search;
    uint8_t valid[TR_TILE_SETS_COUNT];
    double num;
    int32_t point_x;
    int32_t point_y;
    int32_t point2_x;
    int32_t point2_y;
    tr_rect_i32_t area;
    int can;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    int rc;
    int placed_tile;

    *placed = 0;
    counts[0] = counts[1] = 0;
    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_rectangle(&shape, 50, 50);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_tile_scanner(&action, k_scan, 2, counts);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, ox - 25, oy - 25, &shape, &action);
    if (rc < 0)
        return rc;
    if (counts[0] + counts[1] < 1250)
        return TR_WG_OK;

    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_UP;
    search.max_distance = 1000;
    search.cond = TR_GEN_COND_IS_SOLID;
    search.area = TR_GEN_AREA_OR;
    search.area_w = 1;
    search.area_h = 50;
    search.invert = 1;
    rc = tr_world_utils_find(sim, ox, oy, &search, &result_x, &result_y, &found);
    if (rc != TR_WG_OK)
        return rc;

    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_UP;
    search.max_distance = oy - result_y;
    search.cond = TR_GEN_COND_IS_TILE;
    search.tile_types[0] = 53;
    search.ntypes = 1;
    rc = tr_world_utils_find(sim, ox, oy, &search, &dummy_x, &dummy_y,
                             &found_sand);
    if (rc != TR_WG_OK)
        return rc;
    if (found_sand)
        return TR_WG_OK;
    if (!found)
        return TR_WG_OK;

    result_y += 50;
    rc = tr_shape_data_reset(sim, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_shape_data_reset(sim, 1);
    if (rc != TR_WG_OK)
        return rc;
    point_x = ox;
    point_y = oy + 20;
    point2_x = ox;
    point2_y = oy + 30;
    tr_p102_fill_general(valid, TR_TILE_SETS_COUNT);
    valid[21] = 0;
    valid[467] = 0;
    num = 0.8 + tr_rng_next_double(&sim->gen_rand, SITE_P102_SWORD_SCALE) * 0.5;
    area.x = point_x - tr_f64_to_i32(20.0 * num);
    area.y = point_y - 20;
    area.width = tr_f64_to_i32(40.0 * num);
    area.height = 40;
    rc = tr_worldgen_structure_can_place(sim, area, valid, TR_TILE_SETS_COUNT, 0,
                                         &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;
    area.x = ox;
    area.y = result_y + 10;
    area.width = 1;
    area.height = oy - result_y - 9;
    rc = tr_worldgen_structure_can_place(sim, area, valid, TR_TILE_SETS_COUNT, 2,
                                         &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_slime_scaled(&shape, 20, num, 1.0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_blotches(&action, 2, 0.4);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_clear_tile(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_output_last(&action, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_world_utils_gen(sim, point_x, point_y, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mound(&shape, 14, 14);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_blotches_xy(&action, 2, 1, 0.8);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_tile(&action, 0, 0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_frames(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_output_last(&action, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_world_utils_gen(sim, point2_x, point2_y, &shape, &action);
    if (rc < 0)
        return rc;

    rc = tr_shape_data_subtract(sim, 0, 1, point_x, point_y, point2_x, point2_y);
    if (rc != TR_WG_OK)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mod_inner_outline(&shape, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_set_tile(&action, 2, 0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_frames(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, point_x, point_y, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mod_all(&shape, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_rectangle_mask(&action, -40, 40, 0, 40);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_is_empty(&action);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_liquid(&action, 0, 255);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, point_x, point_y, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mod_all(&shape, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_place_wall(&action, 68, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_only_tile(&action, 2);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_offset(&action, 0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_vines(&action, 3, 5, 382);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, point_x, point_y, &shape, &action);
    if (rc < 0)
        return rc;

    if (tr_rng_next_double(&sim->gen_rand, SITE_P102_SWORD_CHANCE)
            <= chance_entrance
        || sim->identity.tenth_anniversary) {
        rc = tr_shape_data_reset(sim, 2);
        if (rc != TR_WG_OK)
            return rc;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_rectangle(&shape, 1, oy - result_y - 9);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_blotches(&action, 2, 0.2);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip, 2);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_clear_tile(&action, 0);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_output_last(&action, 2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_expand(&action, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_only_tiles(&action, k_sand, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 397, 0, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_output_last(&action, 2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_world_utils_gen(sim, ox, result_y + 10, &shape, &action);
        if (rc < 0)
            return rc;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_mod_all(&shape, 2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_set_frames(&action, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, ox, result_y + 10, &shape, &action);
        if (rc < 0)
            return rc;
    }

    if (tr_rng_next_double(&sim->gen_rand, SITE_P102_SWORD_CHANCE)
        <= chance_real_sword)
        placed_tile = tr_worldgen_place_tile(sim, point2_x, point2_y - 15, 187,
                                             true, false, -1, 17);
    else
        placed_tile = tr_worldgen_place_tile(sim, point2_x, point2_y - 15, 186,
                                             true, false, -1, 15);
    if (placed_tile < 0)
        return placed_tile;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mod_all(&shape, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_offset(&action, 0, -1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_only_tile(&action, 2);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_offset(&action, 0, -1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_grass(&action);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, point2_x, point2_y, &shape, &action);
    if (rc < 0)
        return rc;

    area.x = point_x - tr_f64_to_i32(20.0 * num);
    area.y = point_y - 20;
    area.width = tr_f64_to_i32(40.0 * num);
    area.height = 40;
    rc = tr_worldgen_add_protected_structure(sim, area, 10);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
