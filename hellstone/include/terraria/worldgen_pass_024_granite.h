/* Registered pass 24: WorldGen "Granite" lambda, WorldGen.cs 7360-7394,
 * plus Terraria.GameContent.Biomes.GraniteBiome.
 * Remix, drunk, and other secret seeds are unsupported. The driver
 * wrapper uses sim->granite. Tests may pass an explicit workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_024_GRANITE_H
#define TERRARIA_WORLDGEN_PASS_024_GRANITE_H

#include "terraria/worldgen_granite_biome.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_024_granite(tr_worldgen_sim_t *sim,
                                 tr_worldgen_granite_workspace_t *workspace);

#endif
