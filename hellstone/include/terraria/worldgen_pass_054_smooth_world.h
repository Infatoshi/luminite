/* Registered pass 54: WorldGen "Smooth World" lambda, WorldGen.cs 9887-10010.
 * Helpers: WorldGen.SolidTile (WorldGen.cs 51917), WorldGen.SlopeTile
 * (WorldGen.cs 59808), WorldGen.PoundTile (WorldGen.cs 59835),
 * WorldGen.CanPoundTile (WorldGen.cs 59749), WorldGen.KillTile
 * (WorldGen.cs 46207), WorldGen.PlaceTile (WorldGen.cs 42857),
 * Tile.SmoothSlope (Tile.cs 669), Tile.slope (Tile.cs 595-599),
 * Tile.halfBrick (Tile.cs 575-583), TileID.Sets.CanBeClearedDuringGeneration
 * (TileID.cs 329), TileID.Sets.Conversion.Sand (TileID.cs 23),
 * GenVars.crackedType. Remix, drunk, and other secret seeds are
 * unsupported. Not wired into the pass table here; the integrator
 * registers it. Tests may bind the driver slot. */

#ifndef TERRARIA_WORLDGEN_PASS_054_SMOOTH_WORLD_H
#define TERRARIA_WORLDGEN_PASS_054_SMOOTH_WORLD_H

#include "terraria/worldgen_sim.h"

int tr_worldgen_pass_054_smooth_world(tr_worldgen_sim_t *sim);

/* Snapshot-only driver bind. Integrator writes g_table[54] for real. */
void tr_worldgen_pass_054_bind_driver(void);

#endif
