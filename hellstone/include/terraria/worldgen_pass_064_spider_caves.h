/* Registered pass 64: WorldGen "Spider Caves" lambda, WorldGen.cs 10474-10515.
 * Places wall 62 through Spread.Spider after countTiles site search.
 * Remix, drunk, notTheBees, getGoodWorldGen, and other secret seeds are
 * unsupported. The integrator registers this body on g_table[64]. Tests may
 * wrap run_range. Caller owns the workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_064_SPIDER_CAVES_H
#define TERRARIA_WORLDGEN_PASS_064_SPIDER_CAVES_H

#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_spider_caves_helpers.h"

int tr_worldgen_pass_064_spider_caves(
    tr_worldgen_sim_t *sim, tr_worldgen_spider_caves_workspace_t *workspace);

#endif
