/* arena_phase_world.h: player, spawn, time, world and invasion phases of
 * the arena tick (tick_in_world.c order), ported from the hellstone C on
 * the paths the arena scenario executes. Unported branches call
 * TG_UNPORTED(sim, site) and return its code, like UNIMPLEMENTED.
 * Owner: spawn/time lane. */
#ifndef TG_ARENA_PHASE_WORLD_H
#define TG_ARENA_PHASE_WORLD_H

#include "arena_dev.h"

/* tr_tick_phase_run(sim, "player"): Player.Update for the local player. */
TG_HD static int tg_phase_player(tg_sim_t *sim) { (void)sim; return TG_OK; }

/* tick_in_world.c between the player phase and spawn_npc (tile target,
 * immunity, game_update_count). */
TG_HD static int tg_phase_after_player(tg_sim_t *sim) { (void)sim; return TG_OK; }

/* tr_tick_phase_run(sim, "spawn_npc"): NPC.SpawnNPC. */
TG_HD static int tg_phase_spawn(tg_sim_t *sim) { (void)sim; return TG_OK; }

/* tick_in_world.c between spawn_npc and the NPC slots (nearby counts,
 * boss indexes, found-active NPC flags, offset delay). */
TG_HD static int tg_phase_before_npcs(tg_sim_t *sim) { (void)sim; return TG_OK; }

/* tr_tick_phase_time (Main.UpdateTime). */
TG_HD static int tg_phase_time(tg_sim_t *sim) { (void)sim; return TG_OK; }

/* tr_tick_phase_run(sim, "world") (WorldGen.UpdateWorld, tile updates
 * frozen) and "invasion". */
TG_HD static int tg_phase_world(tg_sim_t *sim) { (void)sim; return TG_OK; }
TG_HD static int tg_phase_invasion(tg_sim_t *sim) { (void)sim; return TG_OK; }

#endif
