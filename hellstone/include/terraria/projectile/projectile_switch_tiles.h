#ifndef TERRARIA_PROJECTILE_PROJECTILE_SWITCH_TILES_H
#define TERRARIA_PROJECTILE_PROJECTILE_SWITCH_TILES_H

#include "terraria/tick_sim.h"

/*
 * Collision.SwitchTiles for the projectile rectangle (objType 4).
 * Oracle: Collision.cs:2250-2373, call sites Projectile.cs:14038 / 15143 / 13370.
 *
 * Wiring.HitSwitch / TripWire live in wiring.c (tr_wiring_hit_switch).
 * Overlap with wave 45 world-pressure-plates pressure_plate.c: same
 * SwitchTiles scan and HitSwitch type-135 arm; integrator should unify.
 */

int tr_projectile_switch_tiles(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                               int32_t width, int32_t height,
                               tr_tick_vec2_t old_pos, int32_t obj_type);

#endif
