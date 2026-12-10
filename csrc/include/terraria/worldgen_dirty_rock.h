#ifndef TERRARIA_WORLDGEN_DIRTY_ROCK_H
#define TERRARIA_WORLDGEN_DIRTY_ROCK_H

#include <stdint.h>

#include "terraria/worldgen_sim.h"

/* WorldGen.DirtyRockRunner. Walls-only. Not TileRunner and not MudWallRunner. */
void tr_worldgen_dirty_rock_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

#endif
