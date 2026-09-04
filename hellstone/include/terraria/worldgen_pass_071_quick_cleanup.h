/* Registered pass 71: WorldGen "Quick Cleanup" lambda, WorldGen.cs 10870-10947.
 * Whole-world sweep to convert/clear stray sloped sand, walls, and invalid slopes.
 * Secret seeds are unsupported and fail closed. */

#ifndef TERRARIA_WORLDGEN_PASS_071_QUICK_CLEANUP_H
#define TERRARIA_WORLDGEN_PASS_071_QUICK_CLEANUP_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_071_quick_cleanup(tr_worldgen_sim_t *sim);

#endif
