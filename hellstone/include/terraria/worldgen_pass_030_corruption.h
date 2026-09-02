/* Registered pass 30: WorldGen "Corruption" lambda, WorldGen.cs 8221-8658.
 * Corruption branch: ChasmRunner, ebonstone/wall writes, shadow-orb halo.
 * ChasmRunner (WorldGen.cs 56005) is native in chasm_runner.c and calls
 * ChasmRunnerSideways (55523), AddShadowOrb (19975), and Place3x2 style 0.
 * Crimson branch: CrimStart / CrimPlaceHearts in crim_biome.c, Place3x2
 * style 1, IsTileNearby. Remix, drunk, tenth, and other secret seeds are
 * unsupported. The standard fixture is a Corruption world; only the
 * corruption branch is proven by [30,31). CrimStart scratch is a stack
 * tr_worldgen_crim_workspace_t inside the pass (no heap). */

#ifndef TERRARIA_WORLDGEN_PASS_030_CORRUPTION_H
#define TERRARIA_WORLDGEN_PASS_030_CORRUPTION_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_030_corruption(tr_worldgen_sim_t *sim);

#endif
