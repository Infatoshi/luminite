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

#endif
