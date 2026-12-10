/* Dungeon room, hall, and stair walkers.
 * Oracle: WorldGen.DungeonRoom 25261-25379, DungeonHalls 24862-25259,
 * DungeonStairs 24425-24543. */

#ifndef TERRARIA_WORLDGEN_DUNGEON_ROOMS_H
#define TERRARIA_WORLDGEN_DUNGEON_ROOMS_H

#include <stdint.h>

#include "terraria/worldgen_dungeon.h"

/* WorldGen.DungeonRoom:25261. */
int tr_worldgen_dungeon_room(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             uint16_t tile_type, int32_t wall_type);

/* WorldGen.DungeonHalls:24862. force_x is the C# forceX default false. */
int tr_worldgen_dungeon_halls(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              uint16_t tile_type, int32_t wall_type,
                              int force_x);

/* WorldGen.DungeonStairs:24425. */
int tr_worldgen_dungeon_stairs(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                               uint16_t tile_type, int32_t wall_type);

#endif
