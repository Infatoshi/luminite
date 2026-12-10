/* Registered pass 43: WorldGen "Living Trees" lambda, WorldGen.cs 9241-9367,
 * plus GrowLivingTree / GrowLivingTree_MakePassage /
 * GrowLivingTree_HorizontalTunnel / GrowLivingTreePassageRoom.
 * Remix, drunk, and other secret seeds are unsupported. Tests pass an
 * explicit workspace. The integrator binds sim->living_tree. */

#ifndef TERRARIA_WORLDGEN_PASS_043_LIVING_TREES_H
#define TERRARIA_WORLDGEN_PASS_043_LIVING_TREES_H

#include "terraria/worldgen_living_tree.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_043_living_trees(
    tr_worldgen_sim_t *sim, tr_worldgen_living_tree_workspace_t *workspace);

#endif
