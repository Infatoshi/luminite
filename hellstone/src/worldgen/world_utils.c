#include "terraria/world_utils.h"

#include "terraria/worldgen_tile_core.h"

int tr_world_utils_gen(tr_worldgen_sim_t *sim, int32_t origin_x, int32_t origin_y,
                       const tr_gen_shape_t *shape, const tr_gen_action_t *action)
{
    return tr_gen_shape_perform(sim, shape, action, origin_x, origin_y);
}

int tr_world_utils_tile_frame(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int frame_neighbors)
{
    int rc;

    rc = tr_worldgen_tile_frame(sim, x, y, 1);
    if (rc < 0)
        return rc;
    if (!frame_neighbors)
        return TR_WG_OK;
    rc = tr_worldgen_tile_frame(sim, (int32_t)((uint32_t)x + 1u), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, (int32_t)((uint32_t)x - 1u), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, (int32_t)((uint32_t)y + 1u), 1);
    if (rc < 0)
        return rc;
    return tr_worldgen_tile_frame(sim, x, (int32_t)((uint32_t)y - 1u), 1);
}
