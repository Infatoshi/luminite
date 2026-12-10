#include "terraria/shape_data.h"

#include "terraria/numeric.h"

int tr_shape_data_reset(tr_worldgen_sim_t *sim, int32_t slot)
{
    return tr_worldgen_desert_shape_reset(sim, slot);
}

int tr_shape_data_add(tr_worldgen_sim_t *sim, int32_t slot, int32_t x, int32_t y)
{
    return tr_worldgen_desert_shape_add(sim, slot, tr_i32_to_i16(x),
                                        tr_i32_to_i16(y));
}

int tr_shape_data_contains(const tr_worldgen_sim_t *sim, int32_t slot, int32_t x,
                           int32_t y, int *out)
{
    return tr_worldgen_desert_shape_contains(sim, slot, tr_i32_to_i16(x),
                                             tr_i32_to_i16(y), out);
}

int tr_shape_data_view(const tr_worldgen_sim_t *sim, int32_t slot,
                       const tr_point16_t **points, int32_t *count)
{
    return tr_worldgen_desert_shape_view(sim, slot, points, count);
}

int tr_shape_data_remove(tr_worldgen_sim_t *sim, int32_t slot, int32_t x,
                         int32_t y)
{
    return tr_worldgen_desert_shape_remove(sim, slot, tr_i32_to_i16(x),
                                           tr_i32_to_i16(y));
}

int tr_shape_data_subtract(tr_worldgen_sim_t *sim, int32_t dst_slot,
                           int32_t src_slot, int32_t local_x, int32_t local_y,
                           int32_t remote_x, int32_t remote_y)
{
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    int32_t dx;
    int32_t dy;
    int rc;

    rc = tr_shape_data_view(sim, src_slot, &pts, &n);
    if (rc != TR_WG_OK)
        return rc;
    dx = (int32_t)((uint32_t)remote_x - (uint32_t)local_x);
    dy = (int32_t)((uint32_t)remote_y - (uint32_t)local_y);
    for (i = 0; i < n; i++) {
        rc = tr_shape_data_remove(sim, dst_slot,
                                  (int32_t)pts[i].x + dx,
                                  (int32_t)pts[i].y + dy);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
