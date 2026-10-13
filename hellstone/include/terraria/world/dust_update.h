/* Dust.UpdateDust (Dust.cs 406-2016). Body in src/tick/dust_update.c. */

#ifndef TERRARIA_WORLD_DUST_UPDATE_H
#define TERRARIA_WORLD_DUST_UPDATE_H

#include "terraria/tick_sim.h"
#include "terraria/tick_checkpoint.h"

int tr_world_update_dust(tr_tick_sim_t *sim);
/* Typed Main.dust (tick_sim.h): sim->dust[] from the tree's collections
 * pool; tr_tick_sim_load calls it, the store path writes the pool back. */
int tr_world_dust_typed_load(tr_tick_sim_t *sim);
/* Refresh sim->dust[slot] from the tree pool after a tick-time writer
 * touched the slot there; a no-op without a checkpoint pool. */
int tr_world_dust_typed_sync_slot(tr_tick_sim_t *sim, int32_t slot);
/* Publish sim->dust[slot] into the tree pool after a tick-time writer
 * changed the typed slot (transitional dual-write); a no-op without a
 * checkpoint pool. */
int tr_world_dust_typed_mirror_slot(tr_tick_sim_t *sim, int32_t slot);
/* Typed Main.dust (tick_sim.h): sim->dust[] into the tree's collections
 * pool before the collections repack (tr_tick_sim_store calls it). */
int tr_world_dust_typed_store(tr_tick_sim_t *sim);
/* Main.DrawDust's deactivations (Main.cs 32484-32632, strip 0125), behind
 * sim->draw_dust_kill. */
int tr_world_draw_dust_kill(tr_tick_sim_t *sim);
/* Main.dust[slot].customData kind, which the state schema skips. Int 0/1
 * drive Dust.cs 544-560; OTHER makes the arms that read it fail closed. */
enum {
    TR_DUST_CUSTOM_NULL = 0,
    TR_DUST_CUSTOM_INT0 = 1,
    TR_DUST_CUSTOM_INT1 = 2,
    TR_DUST_CUSTOM_OTHER = 3,
    /* customData = an NPC (Main.npc slots are fixed objects): Dust.cs 1158-1170
     * for type 31 (critters lane). */
    TR_DUST_CUSTOM_NPC = 4,
    TR_DUST_CUSTOM_PLAYER = 5, /* customData = Main.player[n]; n via _set_player */
    TR_DUST_CUSTOM_FLOAT = 6, /* customData = a float; value via _set_float */
    TR_DUST_CUSTOM_VEC2 = 7, /* customData = a Vector2; value via _set_vec2 */
    /* customData = a Projectile (Main.projectile[n], n via _set_proj; -1 when
     * the setter did not name one). Dust.cs 528-533, 540-544 and 574-577 move
     * the dust with a named projectile; other CUSTOM() sites fail closed. */
    TR_DUST_CUSTOM_PROJ = 8,
    /* customData = a VoidLensHelper (Projectile.cs AI_154): neither Player,
     * Projectile nor NPC, so the `is Player / is Projectile` arms of
     * Dust.cs 524-533 skip it. Other CUSTOM() sites fail closed. */
    TR_DUST_CUSTOM_LENS = 9
};
void tr_world_dust_custom_set(tr_tick_sim_t *sim, int32_t slot, int kind);
void tr_world_dust_custom_set_npc(tr_tick_sim_t *sim, int32_t slot, int32_t npc_index);
void tr_world_dust_custom_set_player(tr_tick_sim_t *sim, int32_t slot, int32_t who);
void tr_world_dust_custom_set_proj(tr_tick_sim_t *sim, int32_t slot, int32_t proj_index);
void tr_world_dust_custom_set_float(tr_tick_sim_t *sim, int32_t slot, float value);
void tr_world_dust_custom_set_vec2(tr_tick_sim_t *sim, int32_t slot, float x, float y);
int tr_world_dust_custom_get(const tr_tick_sim_t *sim, int32_t slot);
void tr_world_dust_custom_set_obj(tr_tick_sim_t *sim, const tr_ck_value_t *obj, int kind);

#endif
