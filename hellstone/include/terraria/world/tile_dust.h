/* WorldGen.KillTile_MakeTileDust (WorldGen.cs 49144-51089). */

#ifndef TERRARIA_WORLD_TILE_DUST_H
#define TERRARIA_WORLD_TILE_DUST_H

#include "terraria/tick_sim.h"

/* One dust for tile (i, j) whose cached type/frame/liquid are given. */
int tr_world_make_tile_dust(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type,
                            int32_t frame_x, int32_t frame_y, int32_t liquid);

#endif
