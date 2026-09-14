/* Hostile arm of Projectile.Damage: the player-hit body lives in
 * projectile_shell.c (tr_projectile_damage_hostile_player). This file
 * keeps the name projectile_update.c calls.
 *
 * Oracle: Projectile.cs 11767-11874.
 */

#include "terraria/projectile/projectile.h"

int tr_projectile_damage_hostile(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    return tr_projectile_damage_hostile_player(sim, proj);
}
