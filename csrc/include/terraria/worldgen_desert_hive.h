/* DesertHive.Place, ClusterGroup generation, PlaceClustersArea,
 * AddTileVariance, and WorldGen.UpdateDesertHiveBounds.
 * FastRandom is seeded from identity.worldfile_seed, not effective_seed. */

#ifndef TERRARIA_WORLDGEN_DESERT_HIVE_H
#define TERRARIA_WORLDGEN_DESERT_HIVE_H

#include "terraria/worldgen_sim.h"

enum {
    TR_DESERT_HIVE_POST_NONE = 0,
    TR_DESERT_HIVE_POST_SMOOTH = 1,
    TR_DESERT_HIVE_MODIFIER = 57005
};

typedef struct {
    tr_rect_i32_t hive;
    tr_vec2d_t block_scale;
    int32_t block_column_count;
    int32_t block_row_count;
} tr_worldgen_desert_hive_description_t;

int tr_worldgen_update_desert_hive_bounds(tr_worldgen_sim_t *sim, int32_t x,
                                          int32_t y);

int tr_worldgen_desert_hive_add_tile_variance(
    tr_worldgen_sim_t *sim, const tr_worldgen_desert_hive_description_t *description);

int tr_worldgen_desert_hive_place(
    tr_worldgen_sim_t *sim, const tr_worldgen_desert_hive_description_t *description);

#endif
