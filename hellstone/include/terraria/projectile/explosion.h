#ifndef TERRARIA_PROJECTILE_EXPLOSION_H
#define TERRARIA_PROJECTILE_EXPLOSION_H

#include "terraria/tick_sim.h"

/*
 * Projectile.Kill explode-tile arm for bombs, dynamite, grenades, sticky
 * bombs, and explosives. Oracle: Projectile.cs 57066-57138 and
 * 57490-57623. WorldGen.KillTile / KillWall / CanKillTile live in the
 * helpers this calls.
 */

int tr_projectile_can_explode_tile(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_projectile_can_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_projectile_kill_explode_tiles(tr_tick_sim_t *sim,
                                     tr_tick_projectile_t *proj);

/* Scarab Bomb dig along the snapped direction. Projectile.cs 56719-56741. */
int tr_projectile_scarab_explode(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t sx,
                                 int32_t sy);
#endif
