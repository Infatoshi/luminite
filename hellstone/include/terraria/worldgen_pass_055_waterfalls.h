/* Registered pass 55: WorldGen "Waterfalls" lambda, WorldGen.cs 10012-10054.
 * Helpers: WorldGen.SolidTile (WorldGen.cs 51917), WorldGen.PoundTile
 * (WorldGen.cs 59835), WorldGen.CanPoundTile (WorldGen.cs 59749),
 * Tile.halfBrick (Tile.cs 575-583). Remix, drunk, and other secret seeds
 * are unsupported. Not wired into the pass table here; the integrator
 * registers it. */

#ifndef TERRARIA_WORLDGEN_PASS_055_WATERFALLS_H
#define TERRARIA_WORLDGEN_PASS_055_WATERFALLS_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_055_waterfalls(tr_worldgen_sim_t *sim);

#endif
