/* Main.StartInvasion and the StartDay / UpdateInvasion arms this lane owns.
 * Main.cs:55962 StartInvasion, 56775-56786 StartDay rolls,
 * 55867-55886 UpdateInvasion size-zero frost/pirate/martian flags. */

#ifndef TERRARIA_WORLD_INVASION_START_H
#define TERRARIA_WORLD_INVASION_START_H

#include "terraria/tick_sim.h"

int tr_tick_start_invasion(tr_tick_sim_t *sim, int32_t type);
int tr_tick_update_time_start_day_invasions(tr_tick_sim_t *sim);
int tr_tick_invasion_apply_size_zero_flag(tr_tick_sim_t *sim);

#endif
