/* Registered pass 48: WorldGen "Hives" lambda, WorldGen.cs 9523-9557,
 * plus Terraria.GameContent.Biomes.HiveBiome and HoneyPatchBiome.
 * Remix, drunk, and other secret seeds are unsupported. The driver
 * wrapper uses a caller-owned hive workspace. Tests may pass an explicit
 * workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_048_HIVES_H
#define TERRARIA_WORLDGEN_PASS_048_HIVES_H

#include "terraria/worldgen_hive_biome.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_048_hives(tr_worldgen_sim_t *sim,
                               tr_worldgen_hive_workspace_t *workspace);

#endif
