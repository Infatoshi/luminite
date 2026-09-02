/* WorldGen.Pyramid. Oracle: WorldGen.cs 16127-16355.
 * Remix, drunk, and other secret seeds are unsupported at the pass
 * wrapper. Pyramid itself still fail-closes those identities. Chest
 * writes use the caller-owned Main.chest workspace on the sim. */

#ifndef TERRARIA_WORLDGEN_PYRAMID_H
#define TERRARIA_WORLDGEN_PYRAMID_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum {
    TR_TILE_SANDSTONE_BRICK = 151,
    TR_WALL_SANDSTONE_BRICK = 34,
    TR_TILE_SAND_PYRAMID = 53,
    TR_TILE_BANNER = 91,
    TR_TILE_SMALL_PILE = 185,
    TR_TILE_POT = 28,
    TR_PY_MIN_SEP = 220
};

_Static_assert(TR_TILE_SANDSTONE_BRICK == 151,
               "TileID.SandstoneBrick is 151");
_Static_assert(TR_WALL_SANDSTONE_BRICK == 34,
               "WallID.SandstoneBrick is 34");

/*
 * WorldGen.Pyramid(i, j). *placed is 1 if the oracle returned true, 0
 * if it returned false. Negative is a native failure.
 */
int tr_worldgen_pyramid(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int *placed);

#endif
