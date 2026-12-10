/* Player.ItemCheck melee hit residues. Body lives in melee_hit.c.
 * Oracle: GetMeleeHitbox useStyle 3 Player.cs 37665, EmitUseVisuals 37312,
 * ProcessHitAgainstNPC parry 36903, StatusToNPC 4622, OnHit 4905,
 * ApplyNPCOnHitEffects 37031, addDPS 44598.
 */

#ifndef TERRARIA_PLAYER_MELEE_HIT_H
#define TERRARIA_PLAYER_MELEE_HIT_H

#include "terraria/tick_sim.h"

int tr_player_item_counts_as_melee(const tr_tick_item_t *it);

int tr_player_melee_use_style_3_hitbox(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it, int *dont_attack,
                                       int32_t *x, int32_t *y, int32_t *w,
                                       int32_t *h);

int tr_player_melee_emit_use_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     const tr_tick_item_t *it, int32_t rx,
                                     int32_t ry, int32_t rw, int32_t rh);

int tr_player_melee_apply_parry(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it, float *scaling_bonus);

int tr_player_melee_status_to_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  int32_t item_type, int32_t npc_index);

int tr_player_melee_on_hit(tr_tick_sim_t *sim, tr_tick_player_t *p, float x,
                           float y, tr_tick_npc_t *npc);

int tr_player_melee_apply_npc_on_hit_effects(tr_tick_sim_t *sim,
                                             tr_tick_player_t *p,
                                             const tr_tick_item_t *it,
                                             int32_t rx, int32_t ry, int32_t rw,
                                             int32_t rh, int32_t damage,
                                             float knock_back, int32_t npc_index,
                                             int32_t dmg_randomized,
                                             int32_t dmg_done);

int tr_player_melee_npc_to_banner(tr_tick_sim_t *sim, const tr_tick_npc_t *n,
                                  int32_t *banner_out);

int tr_player_melee_add_dps(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_npc_t *n, int32_t dmg_done);

int tr_player_melee_volcano_hit_flag(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                     const tr_tick_item_t *it, int32_t rx,
                                     int32_t ry, int32_t rw, int32_t rh,
                                     const tr_tick_npc_t *n, int *flag);

#endif
