/* Registered pass 47: WorldGen "Jungle Temple" lambda, WorldGen.cs 9447-9520,
 * plus makeTemple / templePather / templeCleaner / outerTempled.
 * Remix, drunk, and other secret seeds are unsupported. Tests may pass an
 * explicit workspace. The driver wrapper uses a caller-owned stack workspace
 * and copies tLeft/tRight/tTop/tBottom/tRooms/lAltarX/Y onto the sim. */

#ifndef TERRARIA_WORLDGEN_PASS_047_JUNGLE_TEMPLE_H
#define TERRARIA_WORLDGEN_PASS_047_JUNGLE_TEMPLE_H

#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_temple.h"

int tr_worldgen_pass_047_jungle_temple(tr_worldgen_sim_t *sim,
                                       tr_worldgen_temple_workspace_t *workspace);

#endif
