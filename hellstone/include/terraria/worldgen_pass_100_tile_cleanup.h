/* Registered pass 100: WorldGen "Tile Cleanup" lambda, WorldGen.cs 13132-13489.
 * Whole-world walk that kills water-logged plants, places hanging drips,
 * and repairs orphaned furniture frames. Secret seeds fail closed. */

#ifndef TERRARIA_WORLDGEN_PASS_100_TILE_CLEANUP_H
#define TERRARIA_WORLDGEN_PASS_100_TILE_CLEANUP_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_100_tile_cleanup(tr_worldgen_sim_t *sim);

#endif
