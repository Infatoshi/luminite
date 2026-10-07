/* Remaining Main.UpdateWeather arms and UpdateTime hooks owned by
 * hellstone/src/tick/phase_weather.c. */
#ifndef TERRARIA_TICK_WEATHER_H
#define TERRARIA_TICK_WEATHER_H

#include "terraria/tick_sim.h"

int tr_tick_weather_on_thunder_zero(tr_tick_sim_t *sim);
int tr_tick_weather_lightning_speed(tr_tick_sim_t *sim);
int tr_tick_weather_lightning_decay(tr_tick_sim_t *sim);
int tr_tick_weather_storming(tr_tick_sim_t *sim);
int tr_tick_weather_graveyard(tr_tick_sim_t *sim);
int tr_tick_weather_reset_wind_extreme(tr_tick_sim_t *sim);
int tr_tick_weather_num_clouds_catchup(tr_tick_sim_t *sim);
int tr_tick_time_unspawn_travel_npc(tr_tick_sim_t *sim);
int tr_tick_time_spawn_travel_npc(tr_tick_sim_t *sim);
int tr_tick_time_tax_collector(tr_tick_sim_t *sim);
int tr_tick_time_birthday_celebrating_prune(tr_tick_sim_t *sim);

/* Main.ResetWindCounter Main.cs:50971 (FastRandom from the 0083 wind
 * stream when client_world_frame, else counters pinned 0). */
void tr_tick_reset_wind_counter(tr_tick_sim_t *sim, int reset_extreme);
void tr_tick_update_windy_day_state(tr_tick_sim_t *sim);
int tr_tick_update_weather(tr_tick_sim_t *sim, int iter);
/* 0083 client frame, world part (src/tick/client_world.c). */
void tr_tick_client_world_start(tr_tick_sim_t *sim);
int tr_tick_client_world_frame(tr_tick_sim_t *sim);

#endif

