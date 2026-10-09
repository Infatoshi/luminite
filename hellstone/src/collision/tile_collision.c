/* Projectile.Update tile/liquid collision shell.
 * Routes Collision.TileCollision, SlopeCollision, WetCollision, and
 * LavaCollision through the existing exact helpers and writes the Collision
 * statics the tick schema binds. Collision.cs 1137-1706, Projectile.cs
 * 13102-15269.
 */

#include "terraria/tile_collision.h"

#include <string.h>

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
    /* Collision.cs reads the live Main.tileSolid / tileSolidTop. */
    ctx->tile_solid = sim->world.tile_solid;
    ctx->tile_solid_top = sim->world.tile_solid_top;
}

static void store_up_down(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    /* Collision.TileCollision. Collision.cs 1595-1596 / 1653 / 1695. */
    sim->world.collision_up = ctx->up ? 1u : 0u;
    sim->world.collision_down = ctx->down ? 1u : 0u;
}

static void store_slope_statics(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    /* SlopeCollision resets stair/stairFall/sloping then may set them, and
     * its inner TileCollision overwrites up/down. Collision.cs 1324-1491. */
    store_up_down(sim, ctx);
    sim->world.collision_stair = ctx->stair ? 1u : 0u;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1u : 0u;
    sim->world.collision_sloping = ctx->sloping ? 1u : 0u;
}

static void store_wet_statics(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    /* WetCollision. Collision.cs 1139-1140 / 1174-1178. */
    sim->world.collision_honey = ctx->honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx->shimmer ? 1u : 0u;
}

tr_vec2_t tr_tick_tile_collision(tr_tick_sim_t *sim, tr_vec2_t pos, tr_vec2_t vel,
                                 int32_t width, int32_t height, int fall_through,
                                 int fall2, int32_t grav_dir)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t clipped;

    fill_ctx(sim, &ctx);
    clipped = tr_collision_tile_collision(&ctx, pos, vel, width, height,
                                          fall_through, fall2, grav_dir);
    store_up_down(sim, &ctx);
    return clipped;
}

tr_vec4_t tr_tick_slope_collision(tr_tick_sim_t *sim, tr_vec2_t pos, tr_vec2_t vel,
                                  int32_t width, int32_t height, float gravity,
                                  int fall)
{
    tr_collision_ctx_t ctx;
    tr_vec4_t outv;

    fill_ctx(sim, &ctx);
    outv = tr_collision_slope_collision(&ctx, pos, vel, width, height, gravity,
                                        fall);
    store_slope_statics(sim, &ctx);
    return outv;
}

int tr_tick_wet_collision(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t width,
                          int32_t height)
{
    tr_collision_ctx_t ctx;
    int hit;

    fill_ctx(sim, &ctx);
    hit = tr_collision_wet_collision(&ctx, pos, width, height);
    store_wet_statics(sim, &ctx);
    return hit;
}

int tr_tick_lava_collision(tr_tick_sim_t *sim, tr_vec2_t pos, int32_t width,
                           int32_t height)
{
    tr_collision_ctx_t ctx;

    fill_ctx(sim, &ctx);
    return tr_collision_lava_collision(&ctx, pos, width, height);
}
