/* MiningExplosivesBiome.cs. Used by pass 102. */

#include "terraria/worldgen_micro_biomes.h"

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"

enum { SITE_P102_MINE_ORE = 10250, SITE_P102_MINE_DIR = 10251, SITE_P102_MINE_N = 10252 };

int tr_p102_mining_explosives_place(tr_worldgen_sim_t *sim, int32_t ox,
                                    int32_t oy, int *placed)
{
    const tr_world_t *w;
    size_t id;
    uint16_t ores[4];
    int32_t pick;
    uint16_t type;
    double num;
    tr_gen_search_t search;
    int found;
    int32_t origin_x;
    int32_t origin_y;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    int32_t scan_all;
    int32_t scan_solid;
    uint8_t valid[TR_TILE_SETS_COUNT];
    tr_rect_i32_t area;
    int can;
    int32_t result_x;
    int32_t result_y;
    int32_t result2_x;
    int32_t result2_y;
    int num2;
    int32_t num3;
    int i;
    int sloped;
    int rc;
    int placed_tile;

    *placed = 0;
    w = sim->world;
    if (tr_worldgen_solid_tile(sim, ox, oy, 0))
        return TR_WG_OK;
    if (!tr_worldgen_tile_in_array(w, ox, oy))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, ox, oy);
    if (w->wall_type[id] == 216 || w->wall_type[id] == 187)
        return TR_WG_OK;
    ores[0] = (uint16_t)((sim->gold_bar == 19) ? 8 : 169);
    ores[1] = (uint16_t)((sim->silver_bar == 21) ? 9 : 168);
    ores[2] = (uint16_t)((sim->iron_bar == 22) ? 6 : 167);
    ores[3] = (uint16_t)((sim->copper_bar == 20) ? 7 : 166);
    pick = tr_rng_next_max(&sim->gen_rand, 4, SITE_P102_MINE_ORE);
    type = ores[pick];
    num = tr_rng_next_double(&sim->gen_rand, SITE_P102_MINE_DIR) * 2.0 - 1.0;
    origin_x = ox;
    origin_y = oy;
    tr_gen_search_init(&search);
    search.dir = (num > 0.0) ? TR_GEN_SEARCH_RIGHT : TR_GEN_SEARCH_LEFT;
    search.max_distance = 40;
    search.cond = TR_GEN_COND_IS_SOLID;
    rc = tr_world_utils_find(sim, origin_x, origin_y, &search, &origin_x,
                             &origin_y, &found);
    if (rc != TR_WG_OK)
        return rc;
    if (!found)
        return TR_WG_OK;
    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_DOWN;
    search.max_distance = 80;
    search.cond = TR_GEN_COND_IS_SOLID;
    rc = tr_world_utils_find(sim, origin_x, origin_y, &search, &origin_x,
                             &origin_y, &found);
    if (rc != TR_WG_OK)
        return rc;
    if (!found)
        return TR_WG_OK;

    rc = tr_shape_data_reset(sim, 0);
    if (rc != TR_WG_OK)
        return rc;
    scan_all = 0;
    scan_solid = 0;
    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_runner(&shape, 10.0, 20, num, 1.0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_shape_output(&shape, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_blotches_default(&action);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_scanner(&action, &scan_all);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_is_solid(&action);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_scanner(&action, &scan_solid);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, origin_x, origin_y, &shape, &action);
    if (rc < 0)
        return rc;
    if (scan_solid < scan_all / 2)
        return TR_WG_OK;
    area.x = origin_x - 15;
    area.y = origin_y - 10;
    area.width = 30;
    area.height = 20;
    tr_p102_fill_general(valid, TR_TILE_SETS_COUNT);
    rc = tr_worldgen_structure_can_place(sim, area, valid, TR_TILE_SETS_COUNT, 0,
                                         &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_mod_all(&shape, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_set_tile(&action, type, 1, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, origin_x, origin_y, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_circle(&shape, 5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_blotches_default(&action);
    if (rc < 0)
        return rc;
    rc = tr_gen_action_clear_tile(&action, 1);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, origin_x - tr_f64_to_i32(num * -5.0),
                            origin_y - 5, &shape, &action);
    if (rc < 0)
        return rc;

    tr_gen_search_init(&search);
    search.dir = TR_GEN_SEARCH_DOWN;
    search.max_distance = 10;
    search.cond = TR_GEN_COND_IS_SOLID;
    rc = tr_world_utils_find(sim, origin_x - ((num > 0.0) ? 3 : -3),
                             origin_y - 3, &search, &result_x, &result_y,
                             &found);
    if (rc != TR_WG_OK)
        return rc;
    num2 = 1 & (found ? 1 : 0);
    num3 = (tr_rng_next_max(&sim->gen_rand, 4, SITE_P102_MINE_N) == 0) ? 3 : 7;
    rc = tr_world_utils_find(sim,
                             origin_x - ((num > 0.0) ? (-num3) : num3),
                             origin_y - 3, &search, &result2_x, &result2_y,
                             &found);
    if (rc != TR_WG_OK)
        return rc;
    if ((((uint32_t)num2) & (found ? 1u : 0u)) == 0)
        return TR_WG_OK;
    result_y--;
    result2_y--;
    if (!tr_worldgen_tile_in_array(w, result_x, result_y + 1))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, result_x, result_y + 1);
    sim->world->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    sim->world->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    for (i = -1; i <= 1; i++) {
        rc = tr_world_utils_clear_tile(sim, result2_x + i, result2_y, 0);
        if (rc != TR_WG_OK)
            return rc;
        if (!tr_worldgen_tile_in_array(w, result2_x + i, result2_y + 1))
            return TR_WG_ERR_RANGE;
        sloped = tr_worldgen_solid_or_sloped_tile(sim, result2_x + i,
                                                  result2_y + 1);
        if (sloped < 0)
            return sloped;
        if (!sloped) {
            rc = tr_worldgen_reset_to_type(sim, result2_x + i, result2_y + 1, 1);
            if (rc != TR_WG_OK)
                return rc;
        }
        id = tr_tile_id(w, result2_x + i, result2_y + 1);
        sim->world->state[id].bits &= ~TR_STATE_SLOPE_MASK;
        sim->world->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        rc = tr_world_utils_tile_frame(sim, result2_x + i, result2_y + 1, 1);
        if (rc < 0)
            return rc;
    }
    placed_tile = tr_worldgen_place_tile(sim, result_x, result_y, 141, false,
                                         false, -1, 0);
    if (placed_tile < 0)
        return placed_tile;
    placed_tile = tr_worldgen_place_tile(sim, result2_x, result2_y, 411, true,
                                         true, -1, 0);
    if (placed_tile < 0)
        return placed_tile;
    rc = tr_world_utils_wire_line(sim, result_x, result_y, result2_x, result2_y);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_add_protected_structure(sim, area, 5);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
