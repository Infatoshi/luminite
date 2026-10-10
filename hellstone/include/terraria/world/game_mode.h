/* Main.expertMode / Main.masterMode (Main.cs 2645-2673) for the tick sim.
 * _currentGameModeInfo is not in the checkpoint; the world's game mode is
 * the checkpoint identity's game_mode (Main.GameMode: 0 normal, 1 expert,
 * 2 master, 3 journey), which the oracle's tape restore uses since strip
 * 0111. _overrideForExpertMode / _overrideForMasterMode are bool? fields:
 * a value wins, null falls through. */

#ifndef TERRARIA_WORLD_GAME_MODE_H
#define TERRARIA_WORLD_GAME_MODE_H

#include "terraria/tick_sim.h"

/* Main.GameMode from the identity (0 when absent). */
int32_t tr_main_game_mode(const tr_tick_sim_t *sim);
int tr_main_expert_mode(const tr_tick_sim_t *sim);
int tr_main_master_mode(const tr_tick_sim_t *sim);
/* Called after tr_tick_sim_load: where _overrideForExpertMode /
 * _overrideForMasterMode are null in the checkpoint, set the bound bools to
 * the world's Main.expertMode / masterMode, so code that reads the override
 * fields sees the game mode. A null field is never written back
 * (tick_sim.c scalar_out_real), so the checkpoint keeps its null. */
void tr_main_bind_game_mode(tr_tick_sim_t *sim);

#endif
