#ifndef TERRARIA_WORLD_COIN_REVENGE_H
#define TERRARIA_WORLD_COIN_REVENGE_H

#include "terraria/tick_sim.h"

/* NPC.RevengeManager (GameContent/CoinLossRevengeSystem.cs). */
int tr_world_revenge_cache_enemy(tr_tick_sim_t *sim, const tr_tick_npc_t *npc);
int tr_world_revenge_check_respawns(tr_tick_sim_t *sim);
int32_t tr_world_revenge_pending(tr_tick_sim_t *sim);
void tr_world_revenge_sim_reset(tr_tick_sim_t *sim);

/* NPC.GetNPCInvasionGroup NPC.cs 59625 (npc/loot.c). */
int32_t tr_npc_invasion_group(int32_t type);
/* NPC.moneyPing NPC.cs 73515-73530 (item/item_update.c). */
int tr_npc_money_ping(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float px, float py);

#endif
