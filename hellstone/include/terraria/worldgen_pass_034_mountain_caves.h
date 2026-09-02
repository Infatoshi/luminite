/* Registered pass 34: WorldGen "Mountain Caves" lambda, WorldGen.cs 8828-8836.
 * Calls CaveOpenater then Cavinator at each GenVars.mCaveX/Y from pass 6.
 * Remix, drunk, and other secret seeds are unsupported. */

#ifndef TERRARIA_WORLDGEN_PASS_034_MOUNTAIN_CAVES_H
#define TERRARIA_WORLDGEN_PASS_034_MOUNTAIN_CAVES_H

#include "terraria/worldgen_cavinator.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_034_mountain_caves(tr_worldgen_sim_t *sim);

#endif
