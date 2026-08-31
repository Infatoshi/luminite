#ifndef TERRARIA_WORLD_UTILS_H
#define TERRARIA_WORLD_UTILS_H

#include "terraria/gen_action.h"
#include "terraria/gen_shape.h"
#include "terraria/worldgen_sim.h"

/* WorldUtils.Gen. 1 oracle true, 0 oracle false, negative native error. */
int tr_world_utils_gen(tr_worldgen_sim_t *sim, int32_t origin_x, int32_t origin_y,
                       const tr_gen_shape_t *shape, const tr_gen_action_t *action);

/* WorldUtils.TileFrame. resetFrame is true on every call. */
int tr_world_utils_tile_frame(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int frame_neighbors);

#endif
