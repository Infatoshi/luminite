/* Registered pass 38: WorldGen "Create Ocean Caves" lambda, WorldGen.cs 9054-9073,
 * plus oceanCave / badOceanCaveTiles. Remix, drunk, and other
 * secret seeds are unsupported. Not wired into the pass table here; the
 * integrator registers it. */

#ifndef TERRARIA_WORLDGEN_PASS_038_OCEAN_CAVES_H
#define TERRARIA_WORLDGEN_PASS_038_OCEAN_CAVES_H

#include "terraria/worldgen_ocean_cave.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_038_ocean_caves(tr_worldgen_sim_t *sim);

#endif
