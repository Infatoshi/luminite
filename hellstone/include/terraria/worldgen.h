// Seeded world-generation checkpoints.
//
// Seeded pass order for ordinary numeric seeds:
//   0: Terrain
//   1: DunesAndPyramidLocations

#ifndef TERRARIA_WORLDGEN_H
#define TERRARIA_WORLDGEN_H

#include <stdint.h>
#include "terraria/world.h"

void tr_worldgen_terrain_pass(tr_world_t *world, int32_t seed);
void tr_worldgen_run_passes(tr_world_t *world, int32_t seed, int32_t last_pass_index);

#endif
