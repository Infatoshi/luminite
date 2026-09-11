/* Main.UpdateTime_StartNight natural boss rolls and the UpdateTime
 * night arm that consumes spawnEye / spawnHardBoss and rolls Deerclops.
 * Main.cs:56438-56494 and 56584-56666. This lane owns boss_night_spawn.c. */

#ifndef TERRARIA_WORLD_BOSS_NIGHT_SPAWN_H
#define TERRARIA_WORLD_BOSS_NIGHT_SPAWN_H

#include "terraria/tick_sim.h"

int tr_tick_boss_night_start_night_rolls(tr_tick_sim_t *sim);
int tr_tick_boss_night_event_spawns(tr_tick_sim_t *sim, double num4, double time);

#endif
