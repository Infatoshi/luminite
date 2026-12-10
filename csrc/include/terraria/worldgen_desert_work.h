/* Pass-20 Full Desert scratch. Heap storage lives on tr_worldgen_sim_t and
 * is allocated only by tr_worldgen_sim_init / released by tr_worldgen_sim_free.
 * These helpers do not allocate. Size and scratch overflow fail closed before
 * mutating the bound workspace. */

#ifndef TERRARIA_WORLDGEN_DESERT_WORK_H
#define TERRARIA_WORLDGEN_DESERT_WORK_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_desert_work_reset(tr_worldgen_sim_t *sim);

int tr_worldgen_desert_surface_begin(tr_worldgen_sim_t *sim, int32_t x, int32_t width);
int tr_worldgen_desert_surface_put(tr_worldgen_sim_t *sim, int32_t absolute_x,
                                   int16_t height);
int tr_worldgen_desert_surface_at(const tr_worldgen_sim_t *sim, int32_t absolute_x,
                                  int16_t *out);

int tr_worldgen_desert_hive_maps_begin(tr_worldgen_sim_t *sim, int32_t width,
                                       int32_t height);
int tr_worldgen_desert_hive_block_set(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                      uint8_t value);
int tr_worldgen_desert_hive_block_at(const tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, uint8_t *out);
int tr_worldgen_desert_hive_cluster_set(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                        int32_t value);
int tr_worldgen_desert_hive_cluster_at(const tr_worldgen_sim_t *sim, int32_t x,
                                       int32_t y, int32_t *out);

int tr_worldgen_desert_post_begin(tr_worldgen_sim_t *sim, int32_t width,
                                  int32_t height);
int tr_worldgen_desert_post_set(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                uint8_t value);
int tr_worldgen_desert_post_at(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               uint8_t *out);

int tr_worldgen_desert_shape_reset(tr_worldgen_sim_t *sim, int32_t slot);
int tr_worldgen_desert_shape_add(tr_worldgen_sim_t *sim, int32_t slot, int16_t x,
                                 int16_t y);
int tr_worldgen_desert_shape_contains(const tr_worldgen_sim_t *sim, int32_t slot,
                                      int16_t x, int16_t y, int *out);
int tr_worldgen_desert_shape_view(const tr_worldgen_sim_t *sim, int32_t slot,
                                  const tr_point16_t **points, int32_t *count);
int tr_worldgen_desert_shape_remove(tr_worldgen_sim_t *sim, int32_t slot,
                                    int16_t x, int16_t y);

#endif
