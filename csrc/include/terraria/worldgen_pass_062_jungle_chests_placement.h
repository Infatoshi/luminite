/* Registered pass 62: WorldGen "Jungle Chests Placement" lambda, WorldGen.cs 10358-10383.
 * Remix, drunk, notTheBees, and other secret seeds are unsupported. */

#ifndef TERRARIA_WORLDGEN_PASS_062_JUNGLE_CHESTS_PLACEMENT_H
#define TERRARIA_WORLDGEN_PASS_062_JUNGLE_CHESTS_PLACEMENT_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_get_next_jungle_chest_item(tr_worldgen_sim_t *sim,
                                           int32_t *out_item);

int tr_worldgen_pass_062_jungle_chests_placement(tr_worldgen_sim_t *sim);

#endif
