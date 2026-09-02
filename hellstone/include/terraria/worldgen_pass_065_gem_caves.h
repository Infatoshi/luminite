/* Registered pass 65: WorldGen "Gem Caves" lambda, WorldGen.cs 10517-10554.
 * Places gem caves through WorldGen.gemCave (5077-5091) after countTiles
 * site selection. Remix, drunk, and other secret seeds are unsupported.
 * Tests and the driver wrapper pass a caller-owned workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_065_GEM_CAVES_H
#define TERRARIA_WORLDGEN_PASS_065_GEM_CAVES_H

#include "terraria/worldgen_gem_caves_helpers.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_065_gem_caves(tr_worldgen_sim_t *sim,
                                   tr_worldgen_gem_caves_workspace_t *workspace);

#endif
