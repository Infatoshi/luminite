/* Collision.SwitchTiles pressure-plate arm. Isolated type-B phase
 * player.SwitchTiles. Phase player still returns at UpdateBiomes
 * (Player.cs:14188). Wiring.HitSwitch / TripWire live in wiring.c. */

#ifndef TERRARIA_WORLD_PRESSURE_PLATE_H
#define TERRARIA_WORLD_PRESSURE_PLATE_H

#include "terraria/tick_sim.h"

int tr_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_switch_tiles(tr_tick_sim_t *sim, int32_t slot);

#endif
