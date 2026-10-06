#ifndef TERRARIA_NPC_COMBAT_H
#define TERRARIA_NPC_COMBAT_H

#include "terraria/tick_sim.h"

/*
 * NPC combat lifecycle, hit side (GOAL.md N5).
 * Projectile.Damage NPC loop, StrikeNPC, HitEffect, knockback, immunity.
 * Death / checkDead when life <= 0 stays fail-closed (npc-death-loot lane).
 */

int tr_npc_combat_projectile_damage_npcs(tr_tick_sim_t *sim,
                                         tr_tick_projectile_t *proj);

/* Shared with loot.c so StrikeNPC / HitEffect / PlayerInteraction exist once. */
int tr_npc_combat_player_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                     int32_t player);
int tr_npc_combat_hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

/* Main.DoUpdateInWorld gore loop (Main.cs 15354). slot < 0 runs all 600. */
int tr_npc_gore_update(tr_tick_sim_t *sim, int32_t slot);

#endif
