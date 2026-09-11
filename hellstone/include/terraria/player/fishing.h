/* Projectile.FishingCheck and the bobber AI / ItemCheck reel-in that drive it.
 * This lane owns hellstone/src/player/fishing.c. Overlap: projectile aiStyle 61
 * (bobber float physics) and player-item-swing item_check.c.
 */

#ifndef TERRARIA_PLAYER_FISHING_H
#define TERRARIA_PLAYER_FISHING_H

#include "terraria/tick_sim.h"

int tr_player_fishing_bobber_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_player_fishing_bobber_on_tile_collide(tr_tick_sim_t *sim,
                                             tr_tick_projectile_t *proj,
                                             tr_tick_vec2_t last_velocity);
int tr_player_fishing_bobber_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_player_fishing_check(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);
int tr_player_fishing_item_check_bobbers(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                         int can_use, int *out);
int tr_player_fishing_hack_hold_styles(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       tr_tick_item_t *sitem);
int tr_player_fishing_cursor_icon(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  const tr_tick_item_t *item);
int tr_player_fishing_apply_hold_style(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *sitem,
                                       float mount_offset);

#endif
