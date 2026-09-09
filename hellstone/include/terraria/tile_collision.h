#ifndef TERRARIA_TILE_COLLISION_H
#define TERRARIA_TILE_COLLISION_H

#include "terraria/collision_tile.h"
#include "terraria/tick_sim.h"

/*
 * Projectile.Update collision shell. This lane owns the tick-facing wrappers
 * so Collision statics land in the typed sim after each oracle call.
 *
 * Exact (collision_tile.c, Collision.cs):
 *   TileCollision 1593-1706: scan bounds, tileSolid/tileSolidTop, half-brick
 *   AABB, slope skip flags, fallThrough/fall2 platform arm, gravDir, up/down.
 *   SlopeCollision 1322-1507: platform fall, slope 1/2 down arms, slope 3/4
 *   up arms, inner TileCollision, stair/stairFall/sloping.
 *   WetCollision 1137-1203: honey/shimmer statics. LavaCollision 1205-1232.
 *
 * There is no Collision.HoneyCollision / Collision.ShimmerCollision.
 * Projectile.Update 13102-13115 reads Collision.honey / Collision.shimmer
 * after WetCollision. Player.HoneyCollision / Player.ShimmerCollision are
 * a different path.
 *
 * Fail-closed in projectile_update.c, not here: shimmer splash 13150/13224,
 * Projectile.Shimmer 13299, wet type-2 13126, on-screen Dust.NewDust.
 */

tr_vec2_t tr_tick_tile_collision(tr_tick_sim_t *sim, tr_vec2_t pos, tr_vec2_t vel,
                                 int32_t width, int32_t height, int fall_through,
                                 int fall2, int32_t grav_dir);

tr_vec4_t tr_tick_slope_collision(tr_tick_sim_t *sim, tr_vec2_t pos, tr_vec2_t vel,
                                  int32_t width, int32_t height, float gravity,
                                  int fall);

int tr_tick_wet_collision(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t width,
                          int32_t height);

int tr_tick_lava_collision(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t width,
                           int32_t height);

#endif
