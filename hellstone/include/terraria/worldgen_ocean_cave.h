/* WorldGen.oceanCave and WorldGen.badOceanCaveTiles.
 * Oracle: WorldGen.cs 56474-56480 (badOceanCaveTiles) and 56482-56691
 * (oceanCave). The walk uses ReLogic.Utilities.Vector2D; double arithmetic
 * and (int) casts go through src/numeric. SolidTile is
 * tr_worldgen_solid_tile. Remix, drunk, and other secret seeds are
 * unsupported at the pass wrapper. */

#ifndef TERRARIA_WORLDGEN_OCEAN_CAVE_H
#define TERRARIA_WORLDGEN_OCEAN_CAVE_H

#include "terraria/worldgen_sim.h"

/* WorldGen.badOceanCaveTiles. *bad is 1/0. OOB tile or table index is RANGE. */
int tr_worldgen_bad_ocean_cave_tiles(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int *bad);

/* WorldGen.oceanCave. Writes GenVars.oceanCaveTreasure[num] while flag4,
 * then increments GenVars.numOceanCaveTreasure. */
int tr_worldgen_ocean_cave(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
