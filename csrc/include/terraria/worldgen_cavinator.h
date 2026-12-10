/* WorldGen.Cavinator and WorldGen.CaveOpenater.
 * Oracle: WorldGen.cs 59241-59302 (Cavinator) and 59304-59369 (CaveOpenater).
 * Pass 34 Mountain Caves is the only registered caller. */

#ifndef TERRARIA_WORLDGEN_CAVINATOR_H
#define TERRARIA_WORLDGEN_CAVINATOR_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_cavinator(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t steps);

int tr_worldgen_cave_openater(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
