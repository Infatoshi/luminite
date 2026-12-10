/* Main.UpdateTime event arms: StartDay, StartNight, slime rain.
 * Census: Main.cs 56211-56788. Owned by the world-time-events lane. */

#ifndef TERRARIA_WORLD_TIME_EVENTS_H
#define TERRARIA_WORLD_TIME_EVENTS_H

#include "terraria/tick_sim.h"

int tr_tick_time_start_slime_rain(tr_tick_sim_t *sim);
int tr_tick_time_stop_slime_rain(tr_tick_sim_t *sim);
int tr_tick_time_start_night(tr_tick_sim_t *sim, int *stop_events);
int tr_tick_time_start_day(tr_tick_sim_t *sim, int *stop_events);
int tr_tick_time_night_event_spawns(tr_tick_sim_t *sim, double num4, double time);
int tr_tick_time_handle_meteor_fall(tr_tick_sim_t *sim);
/* MysticLogFairiesEvent.UpdateTime. MysticLogFairiesEvent.cs 38-116. */
int tr_tick_time_mystic_update(tr_tick_sim_t *sim);

#endif
