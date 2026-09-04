/* StructureMap.AddProtectedStructure, StructureMap.cs 79-86.
 * Inflate then append the same rectangle to _structures and
 * _protectedStructures. sim.protected_structures storage exists on
 * tr_worldgen_sim_t. */

#ifndef TERRARIA_WORLDGEN_STRUCTURE_MAP_H
#define TERRARIA_WORLDGEN_STRUCTURE_MAP_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_add_protected_structure(tr_worldgen_sim_t *sim,
                                        tr_rect_i32_t area, int32_t padding);

int tr_worldgen_structure_can_place(const tr_worldgen_sim_t *sim,
                                    tr_rect_i32_t area,
                                    const uint8_t *valid_tiles,
                                    size_t valid_tiles_len,
                                    int32_t padding,
                                    int *can_place);

int tr_worldgen_add_structure(tr_worldgen_sim_t *sim, tr_rect_i32_t area,
                              int32_t padding);

#endif

