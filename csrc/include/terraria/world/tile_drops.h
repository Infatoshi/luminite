#ifndef TERRARIA_WORLD_TILE_DROPS_H
#define TERRARIA_WORLD_TILE_DROPS_H

#include "terraria/tick_sim.h"

/*
 * WorldGen.KillTile_GetItemDrops WorldGen.cs 46605-48643 and
 * WorldGen.KillWall_GetItemDrops WorldGen.cs 43730-44388.
 * Side-effect arms that spawn NPCs, tile entities, or liquids stay
 * fail-closed. includeLargeObjectDrops is false on the KillTile drop path.
 */

int tr_world_kill_tile_get_item_drops(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                      int32_t type, int32_t frame_x,
                                      int32_t frame_y, int32_t *drop_item,
                                      int32_t *drop_stack,
                                      int32_t *secondary_item,
                                      int32_t *secondary_stack);

/* Returns the item type, or 0 if the wall drops nothing. */
int32_t tr_world_kill_wall_get_item_drops(int32_t wall);

#endif
