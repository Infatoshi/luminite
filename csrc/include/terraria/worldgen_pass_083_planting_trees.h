/* Pass 83: Planting Trees
 *
 * Oracle: Terraria/WorldGen.cs 12226-12242.
 *
 * Grows epic trees on grass, then AddTrees for regular, vanity, and palm
 * trees. GrowTree / GrowEpicTree / GrowPalmTree live in worldgen_grow_tree.h.
 *
 * No heap during execution. Pass execution does not allocate.
 */

#ifndef TERRARIA_WORLDGEN_PASS_083_PLANTING_TREES_H
#define TERRARIA_WORLDGEN_PASS_083_PLANTING_TREES_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_083_planting_trees(tr_worldgen_sim_t *sim);

#endif
