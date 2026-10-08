#ifndef TERRARIA_NPC_SPAWN_H
#define TERRARIA_NPC_SPAWN_H

#include "terraria/tick_sim.h"

/*
 * NPC.SpawnNPC type tables owned by lane npc-spawn-underground.
 * Oracle: NPC.cs 64080 (night surface), 64299 (underground / dirt layer),
 * 64336 (cavern). spawn_npc.c owns rate math and the spawn-tile search.
 */

int tr_npc_spawn_night_surface(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t k,
                               int32_t num, int32_t num2, int32_t num3, int32_t num49,
                               int too_windy, int32_t *new_npc);

int tr_npc_spawn_underground(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t num, int32_t num2, int32_t num49,
                             int flag5, int32_t *new_npc);

int tr_npc_spawn_cavern(tr_tick_sim_t *sim, tr_tick_player_t *p,
                        int32_t num, int32_t num2, int32_t num3, int32_t num49,
                        int flag5, int flag9, int flag10, int32_t *new_npc);

/* WorldGen.SolidTile (WorldGen.cs 51917) for the spawn tables. */
int tr_npc_spawn_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y);

#endif
