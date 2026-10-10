/* WorldGen.UpdateWorld type-B phase.
 * Census: out/cs/tick/census-v1/phases.json name=world, Main.cs 15467,
 * body WorldGen.UpdateWorld at WorldGen.cs 52974-53127. */

#ifndef TERRARIA_WORLD_UPDATE_WORLD_H
#define TERRARIA_WORLD_UPDATE_WORLD_H

#include "terraria/tick_sim.h"

int tr_tick_phase_world(tr_tick_sim_t *sim);
int tr_tick_phase_invasion(tr_tick_sim_t *sim);
int tr_world_update_world(tr_tick_sim_t *sim);

int tr_liquid_update_liquid(tr_tick_sim_t *sim);
int tr_liquid_update(tr_tick_sim_t *sim, int32_t slot);
int tr_liquid_add_water(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_liquid_del_water(tr_tick_sim_t *sim, int32_t slot);
int tr_liquid_liquid_check(tr_tick_sim_t *sim, int32_t x, int32_t y, int this_type);
int tr_liquid_settle_water_at(tr_tick_sim_t *sim, int32_t x, int32_t y);

int tr_world_update_overground_tile(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int check_npc_spawns, int wall_dist);
int tr_world_update_underground_tile(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                     int check_npc_spawns, int wall_dist);
int tr_world_update_grass_growth(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                 int32_t min_i, int32_t max_i, int32_t min_j,
                                 int32_t max_j, int underground);

/* WorldGen.hardUpdateWorld WorldGen.cs:51439. */
int tr_world_hard_update_world(tr_tick_sim_t *sim, int32_t i, int32_t j);
int tr_world_try_spawning_town_npc(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_world_update_time_spawn_town_npcs(tr_tick_sim_t *sim);
/* Housing decision. WorldGen.cs StartRoomCheck 2111, CheckRoom 2149,
 * RoomNeeds 1774, ScoreRoom 1945, SpawnTownNPC 1559, QuickFindHome 1816,
 * TrySpawningTownNPC 55294. Owned by world-housing-check. */
int tr_world_quick_find_home(tr_tick_sim_t *sim, int32_t npc);
/* TELogicSensor.GetState PlayerAbove (TELogicSensor.cs 193-205): *on is 1
 * when any TELogicSensor.playerBox rectangle intersects the box above
 * (x, y). Returns TR_TICK_OK or a tick error. */
/* Clears the world lane's per-call process statics (wiring queues, the
 * worldgen per-call flags, the logic sensor trip list). tr_tick_sim_load
 * calls it, so one process can run several sims. */
void tr_world_reset_process_state(void);
/* TELogicSensor.Kill (TELogicSensor.cs 323-358). */
int tr_world_logic_sensor_kill(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_world_logic_sensor_player_above(tr_tick_sim_t *sim, int32_t x, int32_t y, int *on);

#endif
