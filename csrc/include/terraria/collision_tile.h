#ifndef TERRARIA_COLLISION_TILE_H
#define TERRARIA_COLLISION_TILE_H

#include <stdint.h>

#include "terraria/world.h"

/*
 * Collision.TileCollision, SolidCollision, SlopeCollision, WetCollision,
 * LavaCollision, SwitchTiles, AnyCollision, IsClearSpotTest.
 * Oracle: Terraria.Collision plus LuminiteFuzzOracle.EvalCollisionTile.
 * Static Collision.up/down/stair/stairFall/sloping/honey/shimmer live on ctx.
 */

typedef struct {
    float x;
    float y;
} tr_vec2_t;

typedef struct {
    float x;
    float y;
    float z;
    float w;
} tr_vec4_t;

typedef struct tr_collision_ctx {
    tr_world_t *world;
    int32_t max_tiles_x;
    int32_t max_tiles_y;
    int up;
    int down;
    int stair;
    int stair_fall;
    int sloping;
    int honey;
    int shimmer;
    /* Optional live Main.tileSolid / tileSolidTop (699 entries). NULL uses
     * the worldgen dump tables. */
    const uint8_t *tile_solid;
    const uint8_t *tile_solid_top;
} tr_collision_ctx_t;

/* Live Main.tileSolid / tileSolidTop (699 each) for contexts that do not
 * bind their own; tr_tick_sim_load sets them. NULL clears. */
void tr_collision_set_live_tables(const uint8_t *solid, const uint8_t *solid_top);

tr_vec2_t tr_collision_tile_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                      tr_vec2_t vel, int32_t width, int32_t height,
                                      int fall_through, int fall2, int32_t grav_dir);

/* Collision.noSlopeCollision. Collision.cs 1509-1591. Ignores slopes and
 * still collides with actuated tiles (active, not nactive). */
tr_vec2_t tr_collision_no_slope_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                          tr_vec2_t vel, int32_t width, int32_t height,
                                          int fall_through, int fall2);

/* Collision.AdvancedTileCollision. Collision.cs 2986-3099.
 * forced_ignored is TileID.Sets.ForAdvancedCollision.ForSandshark: a true
 * entry skips that tile type. NULL means no ignored types. */
tr_vec2_t tr_collision_advanced_tile_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                               tr_vec2_t vel, int32_t width, int32_t height,
                                               int fall_through, int fall2, int32_t grav_dir,
                                               int (*forced_ignored)(int32_t type));

int tr_collision_solid_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                 int32_t width, int32_t height);

/* Collision.SolidCollision(Position, Width, Height, acceptTopSurfaces).
 * Collision.cs 1871-1908. Platforms with frameY == 0 count when accept_top. */
int tr_collision_solid_collision_top(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                     int32_t width, int32_t height, int accept_top);

tr_vec4_t tr_collision_slope_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                       tr_vec2_t vel, int32_t width, int32_t height,
                                       float gravity, int fall);

int tr_collision_wet_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                               int32_t width, int32_t height);

int tr_collision_lava_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                int32_t width, int32_t height);

int tr_collision_switch_tiles(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                              int32_t width, int32_t height, tr_vec2_t old_pos,
                              int32_t obj_type);

tr_vec2_t tr_collision_any_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                     tr_vec2_t vel, int32_t width, int32_t height,
                                     int even_actuated);

int tr_collision_is_clear_spot_test(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                    float test_magnitude, int32_t width,
                                    int32_t height, int fall_through, int fall2,
                                    int32_t grav_dir, int check_cardinals,
                                    int check_slopes);

int tr_collision_tbl_platform(int32_t type);
int tr_collision_tbl_pressure_plate(int32_t type);

#endif
