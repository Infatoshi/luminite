/* Collision.SwitchTiles pressure-plate arm. Isolated type-B phase
 * player.SwitchTiles. Phase player still returns at UpdateBiomes
 * (Player.cs:14188). Wiring.HitSwitch / TripWire live in wiring.c. */

#ifndef TERRARIA_WORLD_PRESSURE_PLATE_H
#define TERRARIA_WORLD_PRESSURE_PLATE_H

#include "terraria/tick_sim.h"

int tr_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot);

/* Collision.SwitchTiles Collision.cs:2250. objType 1 player, 2 NPC,
 * 3 boulder, 4 projectile. HitSwitch lives in wiring.c. */
int tr_world_switch_tiles(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                          int32_t width, int32_t height,
                          tr_tick_vec2_t old_pos, int32_t obj_type);

#endif
