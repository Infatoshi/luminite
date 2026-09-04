#ifndef TERRARIA_SHAPE_DATA_H
#define TERRARIA_SHAPE_DATA_H

#include "terraria/worldgen_desert_work.h"
#include "terraria/worldgen_sim.h"

/*
 * ShapeData over A1 fixed scratch. Oracle HashSet<Point16> without
 * removals iterates insertion order. Add is idempotent.
 */

int tr_shape_data_reset(tr_worldgen_sim_t *sim, int32_t slot);
int tr_shape_data_add(tr_worldgen_sim_t *sim, int32_t slot, int32_t x, int32_t y);
int tr_shape_data_contains(const tr_worldgen_sim_t *sim, int32_t slot, int32_t x,
                           int32_t y, int *out);
int tr_shape_data_view(const tr_worldgen_sim_t *sim, int32_t slot,
                       const tr_point16_t **points, int32_t *count);
int tr_shape_data_remove(tr_worldgen_sim_t *sim, int32_t slot, int32_t x,
                         int32_t y);
int tr_shape_data_subtract(tr_worldgen_sim_t *sim, int32_t dst_slot,
                           int32_t src_slot, int32_t local_x, int32_t local_y,
                           int32_t remote_x, int32_t remote_y);

#endif
