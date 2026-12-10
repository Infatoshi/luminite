/* Collision.SwitchTiles for projectiles. Oracle: Collision.cs:2250-2373.
 * Call sites: Projectile.cs:14038, 15143, 13370.
 * Scan lives in pressure_plate.c (player SwitchTiles owner). HitSwitch
 * lives in wiring.c. */

#include "terraria/projectile/projectile_switch_tiles.h"

#include "terraria/world/pressure_plate.h"

int tr_projectile_switch_tiles(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                               int32_t width, int32_t height,
                               tr_tick_vec2_t old_pos, int32_t obj_type)
{
    return tr_world_switch_tiles(sim, pos, width, height, old_pos, obj_type);
}
