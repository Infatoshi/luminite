/* Registered pass 52: WorldGen "Oasis" lambda, WorldGen.cs 9759-9776,
 * plus WorldGen.PlaceOasis (WorldGen.cs 5919-6107). There is no OasisBiome
 * class under GameContent/Biomes. Remix, drunk, notTheBees, and other
 * secret seeds are unsupported. Tests may pass an explicit workspace. The
 * driver wrapper uses a caller-owned stack workspace. */

#ifndef TERRARIA_WORLDGEN_PASS_052_OASIS_H
#define TERRARIA_WORLDGEN_PASS_052_OASIS_H

#include "terraria/worldgen_oasis_helpers.h"
#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_052_oasis(tr_worldgen_sim_t *sim,
                               tr_worldgen_oasis_workspace_t *workspace);

#endif
