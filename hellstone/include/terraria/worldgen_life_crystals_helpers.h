/* WorldGen.AddLifeCrystal. Oracle: WorldGen.cs 19917-19973.
 * Places a 2x2 Heart (tile 12) on the first solid active tile at or below j.
 * Remix, drunk, and other secret seeds are unsupported. */

#ifndef TERRARIA_WORLDGEN_LIFE_CRYSTALS_HELPERS_H
#define TERRARIA_WORLDGEN_LIFE_CRYSTALS_HELPERS_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

enum { TR_TILE_LIFE_CRYSTAL = 12 };

/*
 * WorldGen.AddLifeCrystal(i, j). *placed is 1 if the oracle returned true.
 * placed may not be NULL.
 */
int tr_worldgen_add_life_crystal(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 int *placed);

#endif
