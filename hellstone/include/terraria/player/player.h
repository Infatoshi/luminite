/* Player tick phase shell. Names match LuminiteTickPhases.cs player.* keys.
 * Only the four movement sub-phases have bodies. Every other player.* name
 * reports TR_TICK_ERR_UNIMPLEMENTED.
 */

#ifndef TERRARIA_PLAYER_PLAYER_H
#define TERRARIA_PLAYER_PLAYER_H

#include "terraria/tick_sim.h"

int tr_player_phase(tr_tick_sim_t *sim, const char *name, int32_t slot);

int tr_tick_player_update_state(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_player_position(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_player_update_sitting(tr_tick_sim_t *sim, int32_t slot);

int tr_player_update_state(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_player_position(tr_tick_sim_t *sim, int32_t slot);
int tr_player_update_sitting(tr_tick_sim_t *sim, int32_t slot);

#endif
