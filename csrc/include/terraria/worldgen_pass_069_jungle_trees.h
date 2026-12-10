#ifndef TERRARIA_WORLDGEN_PASS_069_JUNGLE_TREES_H
#define TERRARIA_WORLDGEN_PASS_069_JUNGLE_TREES_H

#include <stdint.h>
#include "terraria/worldgen_sim.h"

/* WorldGen.cs 10851-10860 pass 69 "Jungle Trees" */
int tr_worldgen_pass_069_jungle_trees(tr_worldgen_sim_t *sim);

/* WorldGen.cs 18990-19379 GrowUndergroundTree */
int tr_worldgen_grow_underground_tree(tr_worldgen_sim_t *sim, int32_t i, int32_t y);

#endif
