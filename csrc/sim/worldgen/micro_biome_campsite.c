/* CampsiteBiome.cs. Used by pass 102. */

#include "terraria/worldgen_micro_biomes.h"

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_P102_CAMP_R = 10240,
    SITE_P102_CAMP_BLOTCH = 10241,
    SITE_P102_CAMP_WALL = 10242,
    SITE_P102_CAMP_NEXT = 10243
};

int tr_p102_campsite_place(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                           int *placed)
{
    int32_t ref_solid;
    int32_t ref_all;
    int32_t num;
    int32_t num2;
    uint16_t type;
    uint16_t wall0;
    int32_t i;
    int32_t j;
    size_t id;
    tr_world_t *w;
    uint8_t valid[TR_TILE_SETS_COUNT];
    tr_rect_i32_t area;
    int can;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    tr_gen_search_t search;
    int32_t result_x;
    int32_t result_y;
    int found;
    int32_t num3;
    int flag;
    int32_t num4;
    int32_t num5;
    int32_t k;
    int32_t num6;
    int32_t l;
    int32_t num7;
    int placed_tile;
    int rc;

    *placed = 0;
    ref_solid = 0;
    ref_all = 0;
    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_circle(&shape, 10);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_scanner(&action, &ref_all);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_is_solid(&action);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_scanner(&action, &ref_solid);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, ox, oy, &shape, &action);
    if (rc < 0)
        return rc;
    if (ref_solid < ref_all - 5)
        return TR_WG_OK;
    num = tr_rng_next_range(&sim->gen_rand, 6, 10, SITE_P102_CAMP_R);
    num2 = tr_rng_next_range(&sim->gen_rand, 1, 5, SITE_P102_CAMP_BLOTCH);
    tr_p102_fill_general(valid, TR_TILE_SETS_COUNT);
    area.x = ox - num;
    area.y = oy - num;
    area.width = num * 2;
    area.height = num * 2;
    rc = tr_worldgen_structure_can_place(sim, area, valid, TR_TILE_SETS_COUNT, 0,
                                         &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;
    type = (uint16_t)(uint8_t)(196 + tr_rng_next_max(&sim->gen_rand, 4,
                                                      SITE_P102_CAMP_WALL));
    w = sim->world;
    for (i = ox - num; i <= ox + num; i++) {
        for (j = oy - num; j <= oy + num; j++) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                uint16_t type2 = w->tile_type[id];

                if (type2 == 53 || type2 == 396 || type2 == 397 || type2 == 404)
                    type = 171;
                if (type2 == 161 || type2 == 147)
                    type = 40;
                if (type2 == 60)
                    type = (uint16_t)(uint8_t)(204
                        + tr_rng_next_max(&sim->gen_rand, 4,
                                          SITE_P102_CAMP_WALL));
                if (type2 == 367)
                    type = 178;
                if (type2 == 368)
                    type = 180;
            }
        }
    }
    rc = tr_shape_data_reset(sim, 0);
    if (rc != TR_WG_OK)
        return rc;
    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_slime(&shape, num);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_blotches_sides(&action, num2, num2, num2, 1, 1.0);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_output_last(&action, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_offset(&action, 0, -2);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_only_tile(&action, 53);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_tile(&action, 397, 1, 1);
    if (rc < 0)
        return rc;
    wall0 = 0;
    rc = tr_gen_action_only_walls(&action, &wall0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_place_wall(&action, type, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, ox, oy, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mod_all(&shape, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_clear_tile(&action, 0);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_liquid(&action, 0, 0);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_set_frames(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_only_walls(&action, &wall0, 1);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_place_wall(&action, type, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, ox, oy, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_DOWN;
    search.max_distance = 10;
    search.cond = TR_GEN_COND_IS_SOLID;
    rc = tr_world_utils_find(sim, ox, oy, &search, &result_x, &result_y, &found);
    if (rc != TR_WG_OK)
        return rc;
    if (!found)
        return TR_WG_OK;
    num3 = result_y - 1;
    flag = (tr_rng_next(&sim->gen_rand, SITE_P102_CAMP_NEXT) % 2) == 0;
    if (tr_rng_next(&sim->gen_rand, SITE_P102_CAMP_NEXT) % 10 != 0) {
        num4 = tr_rng_next_range(&sim->gen_rand, 1, 4, SITE_P102_CAMP_NEXT);
        num5 = flag ? 4 : (-(num >> 1));
        for (k = 0; k < num4; k++) {
            num6 = tr_rng_next_range(&sim->gen_rand, 1, 3, SITE_P102_CAMP_NEXT);
            for (l = 0; l < num6; l++) {
                placed_tile = tr_worldgen_place_tile(sim, ox + num5 - k,
                                                     num3 - l, 332, true, false,
                                                     -1, 0);
                if (placed_tile < 0)
                    return placed_tile;
            }
        }
    }
    num7 = (num - 3) * ((!flag) ? 1 : -1);
    if (tr_rng_next(&sim->gen_rand, SITE_P102_CAMP_NEXT) % 10 != 0) {
        placed_tile = tr_worldgen_place_tile(sim, ox + num7, num3, 186, false,
                                             false, -1, 0);
        if (placed_tile < 0)
            return placed_tile;
    }
    if (tr_rng_next(&sim->gen_rand, SITE_P102_CAMP_NEXT) % 10 != 0) {
        placed_tile = tr_worldgen_place_tile(sim, ox, num3, 215, true, false, -1,
                                             0);
        if (placed_tile < 0)
            return placed_tile;
        if (tr_worldgen_tile_in_array(w, ox, num3)
            && (w->state[tr_tile_id(w, ox, num3)].bits & TR_STATE_ACTIVE)
            && w->tile_type[tr_tile_id(w, ox, num3)] == 215) {
            w->state[tr_tile_id(w, ox, num3)].frame_y =
                (int16_t)(w->state[tr_tile_id(w, ox, num3)].frame_y + 36);
            if (tr_worldgen_tile_in_array(w, ox - 1, num3))
                w->state[tr_tile_id(w, ox - 1, num3)].frame_y =
                    (int16_t)(w->state[tr_tile_id(w, ox - 1, num3)].frame_y
                              + 36);
            if (tr_worldgen_tile_in_array(w, ox + 1, num3))
                w->state[tr_tile_id(w, ox + 1, num3)].frame_y =
                    (int16_t)(w->state[tr_tile_id(w, ox + 1, num3)].frame_y
                              + 36);
            if (tr_worldgen_tile_in_array(w, ox, num3 - 1))
                w->state[tr_tile_id(w, ox, num3 - 1)].frame_y =
                    (int16_t)(w->state[tr_tile_id(w, ox, num3 - 1)].frame_y
                              + 36);
            if (tr_worldgen_tile_in_array(w, ox - 1, num3 - 1))
                w->state[tr_tile_id(w, ox - 1, num3 - 1)].frame_y =
                    (int16_t)(w->state[tr_tile_id(w, ox - 1, num3 - 1)].frame_y
                              + 36);
            if (tr_worldgen_tile_in_array(w, ox + 1, num3 - 1))
                w->state[tr_tile_id(w, ox + 1, num3 - 1)].frame_y =
                    (int16_t)(w->state[tr_tile_id(w, ox + 1, num3 - 1)].frame_y
                              + 36);
        }
    }
    area.x = ox - num;
    area.y = oy - num;
    area.width = num * 2;
    area.height = num * 2;
    rc = tr_worldgen_add_protected_structure(sim, area, 4);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
