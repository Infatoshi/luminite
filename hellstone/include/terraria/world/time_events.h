/* Main.UpdateTime event arms: StartDay, StartNight, slime rain.
 * Census: Main.cs 56211-56788. Owned by the world-time-events lane. */

#ifndef TERRARIA_WORLD_TIME_EVENTS_H
#define TERRARIA_WORLD_TIME_EVENTS_H

#include "terraria/tick_sim.h"

/* Main.StartSlimeRain / StopSlimeRain.
 * HARNESS MIRROR, not game behaviour: the sky_threw path below copies a
 * headless-oracle artifact and should come out once the harness installs the
 * placeholder skies in abort mode (or confirms a dedicated server throws too)
 * and the abort runs are re-recorded. In an abort-mode tape the oracle has
 * no "Slime" sky (only full mode installs SkyManager placeholders,
 * LuminiteClientFrame.Install), so SkyManager.Activate/Deactivate("Slime")
 * throws ("Unable to find effect named: Slime"): *sky_threw is set where the
 * C# throws, after the fields it writes before that call. The caller must
 * unwind as the C# does (UpdateTime under ignoreErrors: Main.cs 15445-15452
 * sets checkForSpawns = 0 and skips the rest of UpdateTime). */
int tr_tick_time_start_slime_rain(tr_tick_sim_t *sim, int *sky_threw);
int tr_tick_time_stop_slime_rain(tr_tick_sim_t *sim, int *sky_threw);
int tr_tick_time_start_night(tr_tick_sim_t *sim, int *stop_events);
int tr_tick_time_start_day(tr_tick_sim_t *sim, int *stop_events);
int tr_tick_time_night_event_spawns(tr_tick_sim_t *sim, double num4, double time);
int tr_tick_time_handle_meteor_fall(tr_tick_sim_t *sim);
/* MysticLogFairiesEvent.UpdateTime. MysticLogFairiesEvent.cs 38-116. */
int tr_tick_time_mystic_update(tr_tick_sim_t *sim);

#endif
