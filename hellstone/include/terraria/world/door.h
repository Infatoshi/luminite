/* WorldGen.OpenDoor / CloseDoor and Player.LookForTileInteractions door arm.
 * Style-7 town NPC door arms stay fail-closed; they can call these later. */

#ifndef TERRARIA_WORLD_DOOR_H
#define TERRARIA_WORLD_DOOR_H

#include "terraria/tick_sim.h"

/* WorldGen.OpenDoor. WorldGen.cs:27207. *opened is the oracle bool. */
int tr_world_open_door(tr_tick_sim_t *sim, int32_t i, int32_t j,
                       int32_t direction, int *opened);

/* WorldGen.CloseDoor. WorldGen.cs:19824. *closed is the oracle bool. */
int tr_world_close_door(tr_tick_sim_t *sim, int32_t i, int32_t j, int forced,
                        int *closed);

/* WorldGen.ShiftTallGate. WorldGen.cs:36746. *shifted is the oracle bool. */
int tr_world_shift_tall_gate(tr_tick_sim_t *sim, int32_t x, int32_t y,
                             int closing, int forced, int *shifted);

/* Player.LookForTileInteractions. Player.cs:25773. Isolated type-B phase
 * because phase player still aborts in UpdateBiomes (Player.cs:14188). */
int tr_tick_player_look_for_tile_interactions(tr_tick_sim_t *sim, int32_t slot);

#endif
