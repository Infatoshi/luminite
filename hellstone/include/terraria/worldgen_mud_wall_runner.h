#ifndef TERRARIA_WORLDGEN_MUD_WALL_RUNNER_H
#define TERRARIA_WORLDGEN_MUD_WALL_RUNNER_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * WorldGen.MudWallRunner. Walls-only. Not TileRunner.
 *
 * Clamp uses identity.max_tiles_x/y (Main.maxTilesX/Y). Tile stores use
 * world width/height. A write C# would index outside the native arrays
 * returns TR_WG_ERR_RANGE after earlier RNG and wall writes.
 */
int tr_worldgen_mud_wall_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
