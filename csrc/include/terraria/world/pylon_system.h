/* TeleportPylonsSystem.Update and the tile-entity list rebuild.
 * Oracle: TeleportPylonsSystem.cs 27-86. Called from Main.UpdateTime
 * Main.cs 56372. NPC-count and biome checks live in HandleTeleportRequest
 * (TeleportPylonsSystem.cs 99-226) and stay fail-closed until a teleport
 * fixture reaches them. */

#ifndef TERRARIA_WORLD_PYLON_SYSTEM_H
#define TERRARIA_WORLD_PYLON_SYSTEM_H

#include "terraria/tick_sim.h"

int tr_pylon_system_update(tr_tick_sim_t *sim);
int tr_pylon_system_request_immediate_update(tr_tick_sim_t *sim);
int tr_pylon_system_has_type(tr_tick_sim_t *sim, int32_t pylon_type, int *has);

#endif
