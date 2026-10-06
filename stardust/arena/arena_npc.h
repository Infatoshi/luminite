/* arena_npc.h: one NPC slot update (tr_tick_phase_run(sim, "npc", slot):
 * NPC.UpdateNPC, AI_001_Slimes, tile collision, despawn) on the arena
 * scenario's paths. Owner: NPC lane. */
#ifndef TG_ARENA_NPC_H
#define TG_ARENA_NPC_H

#include "arena_dev.h"

TG_HD static int tg_phase_npc(tg_sim_t *sim, int32_t slot) { (void)sim; (void)slot; return TG_OK; }

#endif
