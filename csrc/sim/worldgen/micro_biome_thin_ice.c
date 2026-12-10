/* ThinIceBiome.cs. Used by pass 102. */

#include "terraria/worldgen_micro_biomes.h"

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/rng_stream.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_structure_map.h"

enum { SITE_P102_ICE_R = 10220, SITE_P102_ICE_X = 10221 };

int tr_p102_thin_ice_place(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                           int *placed)
{
    static const uint16_t k_scan[5] = { 0, 59, 147, 1, 225 };
    static const uint16_t k_only[5] = { 147, 161, 224, 0, 1 };
    static const uint16_t k_skip[4] = { 21, 467, 226, 237 };
    int32_t counts[5];
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    tr_gen_shape_t shape;
    tr_gen_action_t action;
    tr_rect_i32_t area;
    int rc;

    *placed = 0;
    counts[0] = counts[1] = counts[2] = counts[3] = counts[4] = 0;
    tr_gen_shape_init(&shape);
    tr_gen_action_init(&action);
    rc = tr_gen_shape_rectangle(&shape, 50, 50);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_gen_action_tile_scanner(&action, k_scan, 5, counts);
    if (rc < 0)
        return rc;
    rc = tr_world_utils_gen(sim, ox - 25, oy - 25, &shape, &action);
    if (rc < 0)
        return rc;
    num = counts[0] + counts[3];
    num2 = counts[1];
    num3 = counts[2];
    if (counts[4] > 0)
        return TR_WG_OK;
    if (num3 <= num2 || num3 <= num)
        return TR_WG_OK;
    num4 = 0;
    for (num5 = tr_rng_next_range(&sim->gen_rand, 10, 15, SITE_P102_ICE_R);
         num5 > 5; num5--) {
        num6 = tr_rng_next_range(&sim->gen_rand, -5, 5, SITE_P102_ICE_X);
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_circle(&shape, num5);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_blotches(&action, 4, 0.3);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_only_tiles(&action, k_only, 5);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 162, 1, 1);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, ox + num6, oy + num4, &shape, &action);
        if (rc < 0)
            return rc;
        tr_gen_shape_init(&shape);
        tr_gen_action_init(&action);
        rc = tr_gen_shape_circle(&shape, num5);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_gen_action_blotches(&action, 4, 0.3);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_has_liquid(&action, -1, -1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_skip_tiles(&action, k_skip, 4);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_tile(&action, 162, 1, 1);
        if (rc < 0)
            return rc;
        rc = tr_gen_action_set_liquid(&action, 0, 0);
        if (rc < 0)
            return rc;
        rc = tr_world_utils_gen(sim, ox + num6, oy + num4, &shape, &action);
        if (rc < 0)
            return rc;
        num4 += num5 - 2;
    }
    area.x = ox - 25;
    area.y = oy - 25;
    area.width = 50;
    area.height = 50;
    rc = tr_worldgen_add_structure(sim, area, 8);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
