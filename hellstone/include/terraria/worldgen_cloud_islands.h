#ifndef TERRARIA_WORLDGEN_CLOUD_ISLANDS_H
#define TERRARIA_WORLDGEN_CLOUD_ISLANDS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * Pass-21 cloud helpers. Oracle: WorldGen.WillWaterPlacedHereStayPut,
 * CloudIsland, and CloudLake. Standard scope only: tile types 0, 189, and
 * 196. SnowCloudIsland and DesertCloudIsland stay unimplemented.
 *
 * CloudIsland frames enclosed wall 73 with SquareWallFrame. CloudLake
 * writes wall 73 and does not frame those walls.
 *
 * 1 / 0 are the oracle bool. Negative is fail-closed before further
 * mutation. Placement and pass registration are not in this owner.
 */
int tr_worldgen_will_water_placed_here_stay_put(tr_worldgen_sim_t *sim,
                                                int32_t x, int32_t y);

int tr_worldgen_cloud_island(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

int tr_worldgen_cloud_lake(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
