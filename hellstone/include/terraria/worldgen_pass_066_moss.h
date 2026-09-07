/* Registered pass 66: WorldGen "Moss" lambda, WorldGen.cs 10554-10733.
 * Places moss variants through neonMossBiome, countTiles, Spread.Moss, and SpreadGrass.
 * Remix, drunk, notTheBees, and other secret seeds except for_the_worthy
 * are unsupported. getGoodWorldGen uses a tighter X reroll. Registered
 * on g_table[66] through pass_driver.c. Caller owns the workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_066_MOSS_H
#define TERRARIA_WORLDGEN_PASS_066_MOSS_H

#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_spider_caves_helpers.h"

typedef tr_worldgen_spider_caves_workspace_t tr_worldgen_moss_workspace_t;

int tr_worldgen_pass_066_moss(tr_worldgen_sim_t *sim,
                              tr_worldgen_moss_workspace_t *workspace);

#endif
