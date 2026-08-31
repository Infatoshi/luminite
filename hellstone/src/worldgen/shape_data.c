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
