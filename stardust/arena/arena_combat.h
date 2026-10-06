/* arena_combat.h: the player's item check (Copper Shortsword use spawns
 * projectile 938), projectile slots (AI 161, Projectile.Damage,
 * NPC.StrikeNPC, death and loot), item slots (dropped gel) and
 * GrabItems, on the arena scenario's paths. Owner: combat lane. */
#ifndef TG_ARENA_COMBAT_H
#define TG_ARENA_COMBAT_H

#include "arena_dev.h"

TG_HD static int tg_item_check(tg_sim_t *sim, int32_t slot) { (void)sim; (void)slot; return TG_OK; }
TG_HD static int tg_phase_projectile(tg_sim_t *sim, int32_t slot) { (void)sim; (void)slot; return TG_OK; }
/* tick_in_world.c: item_number_of_new_items = 0 before the item slots. */
TG_HD static int tg_phase_before_items(tg_sim_t *sim) { (void)sim; return TG_OK; }
TG_HD static int tg_phase_item(tg_sim_t *sim, int32_t slot) { (void)sim; (void)slot; return TG_OK; }
TG_HD static int tg_grab_items(tg_sim_t *sim, int32_t slot) { (void)sim; (void)slot; return TG_OK; }

#endif
