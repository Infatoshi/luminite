/* Player.UpdateTouchingTiles, Collision.HurtTiles / GetHurtTile /
 * ApplyTouchDamage, and StickyMovement for type-B player tile-touch.
 *
 * Oracle: Player.cs 47540-47563, 23617-23665, 22956-22959, 19049-19120
 * and Collision.cs 1708-1807, 2140-2229, 2397-2456.
 *
 * Player.Hurt lives in hurt.c. This lane calls tr_player_hurt. This
 * file keeps a local copy so the integrator can replace it with one.
 */

#include "terraria/player/player.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

enum {
    TR_PLAYER_TOUCHED_CAP = 64,
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_HURT_COOLDOWNS = 5,
    TR_PLAYER_DAMAGE_VAR_PERCENT = 15,
    TR_PLAYER_EYE_JUST_TOOK_DAMAGE = 3,
    TR_TILE_CACTUS = 80,
    TR_TILE_CRIMSAND_CACTUS = 230,
    TR_TILE_COBWEB = 51,
    TR_TILE_HONEY_BLOCK = 229
};

enum {
    TR_PLAYER_HURT_DAMAGEVAR_SITE = 23657u,
    TR_PLAYER_HURT_BLEED_SITE = 23653u,
    TR_PLAYER_HURT_COMBAT_X_SITE = 31767u,
    TR_PLAYER_HURT_COMBAT_Y_SITE = 31768u,
    TR_PLAYER_HURT_DUST_SITE = 31951u,
    TR_PLAYER_STICKY_DUST_SITE = 2427u,
    TR_PLAYER_STICKY_BREAK_SITE = 19068u,
    TR_PLAYER_HONEY_DUST_SITE = 19119u,
    TR_PLAYER_HONEY_DUST_SCALE_SITE = 19124u
};

typedef struct {
    int32_t x;
    int32_t y;
} tr_player_point_t;

typedef struct {
    int32_t type;
    int32_t x;
    int32_t y;
} tr_player_hurt_tile_t;

static tr_ck_value_t g_touched_items[TR_PLAYER_TOUCHED_CAP];

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
    ctx->up = sim->world.collision_up ? 1 : 0;
    ctx->down = sim->world.collision_down ? 1 : 0;
    ctx->stair = sim->world.collision_stair ? 1 : 0;
    ctx->stair_fall = sim->world.collision_stair_fall ? 1 : 0;
    ctx->sloping = sim->world.collision_sloping ? 1 : 0;
    ctx->honey = sim->world.collision_honey ? 1 : 0;
    ctx->shimmer = sim->world.collision_shimmer ? 1 : 0;
}

static void store_ctx(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    sim->world.collision_up = ctx->up ? 1 : 0;
    sim->world.collision_down = ctx->down ? 1 : 0;
    sim->world.collision_stair = ctx->stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx->sloping ? 1 : 0;
    sim->world.collision_honey = ctx->honey ? 1 : 0;
    sim->world.collision_shimmer = ctx->shimmer ? 1 : 0;
}

static int vec2_ne(tr_vec2_t a, tr_vec2_t b)
{
    return (a.x != b.x) || (a.y != b.y);
}

static int yzw_ne(tr_vec4_t a, float y, float z, float w)
{
    return (a.y != y) || (a.z != z) || (a.w != w);
}

static int xzw_ne(tr_vec4_t a, float x, float z, float w)
{
    return (a.x != x) || (a.z != z) || (a.w != w);
}

static int32_t cs_sign_f32(float v)
{
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static float cs_fmod(float a, float b)
{
    return a - b * truncf(a / b);
}

static float cs_fmin(float a, float b)
{
    return (a < b) ? a : b;
}

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. Main.cs:57341. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int point_in(const tr_player_point_t *pts, int32_t n, tr_player_point_t p)
{
    int32_t i;

    for (i = 0; i < n; i++) {
        if (pts[i].x == p.x && pts[i].y == p.y)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint32_t tile_bits(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;

    return w->state[tr_tile_id(w, x, y)].bits;
}

static uint16_t tile_type_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;

    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (tile_bits(sim, x, y) & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (tile_bits(sim, x, y) & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint32_t bits = tile_bits(sim, x, y);

    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static int tile_half_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (tile_bits(sim, x, y) & TR_STATE_HALF_BLOCK) != 0;
}

static uint8_t tile_slope_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return (uint8_t)((tile_bits(sim, x, y) & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int slope_top(uint8_t s)
{
    return s == 1 || s == 2;
}

static int slope_bottom(uint8_t s)
{
    return s == 3 || s == 4;
}

static int slope_left(uint8_t s)
{
    return s == 2 || s == 4;
}

static int slope_right(uint8_t s)
{
    return s == 1 || s == 3;
}

static tr_ck_value_t *obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;

    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int store_touched_tiles(tr_tick_sim_t *sim, int32_t slot,
                               const tr_player_point_t *pts, int32_t n)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *v;
    int32_t i;

    if (!sim->ck || !sim->ck->players.objects)
        return TR_TICK_OK;
    if (slot < 0 || slot >= sim->ck->players.count)
        return TR_TICK_OK;
    obj = &sim->ck->players.objects[slot];
    v = obj_field(obj, "TouchedTiles");
    if (!v)
        return TR_TICK_OK;
    if (v->kind == TR_CK_KIND_NULL) {
        if (n == 0)
            return TR_TICK_OK;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TouchedTiles null list Player.cs:47542");
    }
    if (v->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "TouchedTiles is not a list");
    if (n > TR_PLAYER_TOUCHED_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TouchedTiles overflow Player.cs:47562");
    for (i = 0; i < n; i++) {
        memset(&g_touched_items[i], 0, sizeof(g_touched_items[i]));
        g_touched_items[i].kind = TR_CK_KIND_POINT;
        g_touched_items[i].u.point.x = pts[i].x;
        g_touched_items[i].u.point.y = pts[i].y;
    }
    v->n = n;
    v->u.seq.items = (n > 0) ? g_touched_items : v->u.seq.items;
    return TR_TICK_OK;
}

/* Collision.FindCollisionTile Collision.cs:1753. Stack-bounded. */
static int find_collision_tile(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx,
                               int32_t direction, tr_vec2_t position,
                               float test_magnitude, int32_t width, int32_t height,
                               int fall_through, int fall2, int32_t grav_dir,
                               int check_cardinals, int check_slopes,
                               tr_player_point_t *out, int32_t cap, int32_t *n_out)
{
    tr_vec2_t vector;
    tr_vec2_t from;
    tr_vec2_t got;
    tr_vec4_t slope;
    float g = (float)grav_dir;
    int32_t n = 0;

    *n_out = 0;
    if ((uint32_t)direction > 1u) {
        if ((uint32_t)(direction - 2) > 1u)
            return TR_TICK_OK;
        vector.x = 0.0f;
        vector.y = (direction == 2) ? test_magnitude : -test_magnitude;
        {
            int32_t y;
            float num;
            float num2;
            int32_t w0;
            int32_t w1;

            y = tr_f32_to_i32(position.y + (float)((direction == 2) ? height : 0)) / 16;
            num = cs_fmin(16.0f - cs_fmod(position.x, 16.0f), (float)width);
            num2 = num;
            w0 = tr_f32_to_i32(num);
            from.x = position.x - vector.x;
            from.y = position.y - vector.y;
            if (check_cardinals) {
                got = tr_collision_tile_collision(ctx, from, vector, w0, height,
                                                  fall_through, fall2, grav_dir);
                if (vec2_ne(got, vector)) {
                    if (n >= cap)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1764");
                    out[n].x = tr_f32_to_i32(position.x) / 16;
                    out[n].y = y;
                    n++;
                } else if (check_slopes) {
                    slope = tr_collision_slope_collision(ctx, position, vector, w0,
                                                         height, g, fall_through);
                    if (yzw_ne(slope, position.y, vector.x, vector.y)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1766");
                        out[n].x = tr_f32_to_i32(position.x) / 16;
                        out[n].y = y;
                        n++;
                    }
                }
            } else if (check_slopes) {
                slope = tr_collision_slope_collision(ctx, position, vector, w0,
                                                     height, g, fall_through);
                if (yzw_ne(slope, position.y, vector.x, vector.y)) {
                    if (n >= cap)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1766");
                    out[n].x = tr_f32_to_i32(position.x) / 16;
                    out[n].y = y;
                    n++;
                }
            }
            for (; num2 + 16.0f <= (float)(width - 16); num2 += 16.0f) {
                tr_vec2_t pos2;

                pos2.x = position.x + num2;
                pos2.y = position.y;
                from.x = pos2.x - vector.x;
                from.y = pos2.y - vector.y;
                if (check_cardinals) {
                    got = tr_collision_tile_collision(ctx, from, vector, 16, height,
                                                      fall_through, fall2, grav_dir);
                    if (vec2_ne(got, vector)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1770");
                        out[n].x = tr_f32_to_i32(position.x + num2) / 16;
                        out[n].y = y;
                        n++;
                    } else if (check_slopes) {
                        slope = tr_collision_slope_collision(ctx, pos2, vector, 16,
                                                             height, g, fall_through);
                        if (yzw_ne(slope, position.y, vector.x, vector.y)) {
                            if (n >= cap)
                                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                        "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1771");
                            out[n].x = tr_f32_to_i32(position.x + num2) / 16;
                            out[n].y = y;
                            n++;
                        }
                    }
                } else if (check_slopes) {
                    slope = tr_collision_slope_collision(ctx, pos2, vector, 16,
                                                         height, g, fall_through);
                    if (yzw_ne(slope, position.y, vector.x, vector.y)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1771");
                        out[n].x = tr_f32_to_i32(position.x + num2) / 16;
                        out[n].y = y;
                        n++;
                    }
                }
            }
            w1 = width - tr_f32_to_i32(num2);
            {
                tr_vec2_t pos2;

                pos2.x = position.x + num2;
                pos2.y = position.y;
                from.x = pos2.x - vector.x;
                from.y = pos2.y - vector.y;
                if (check_cardinals) {
                    got = tr_collision_tile_collision(ctx, from, vector, w1, height,
                                                      fall_through, fall2, grav_dir);
                    if (vec2_ne(got, vector)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1777");
                        out[n].x = tr_f32_to_i32(position.x + num2) / 16;
                        out[n].y = y;
                        n++;
                    } else if (check_slopes) {
                        slope = tr_collision_slope_collision(ctx, pos2, vector, w1,
                                                             height, g, fall_through);
                        if (yzw_ne(slope, position.y, vector.x, vector.y)) {
                            if (n >= cap)
                                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                        "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1778");
                            out[n].x = tr_f32_to_i32(position.x + num2) / 16;
                            out[n].y = y;
                            n++;
                        }
                    }
                } else if (check_slopes) {
                    slope = tr_collision_slope_collision(ctx, pos2, vector, w1,
                                                         height, g, fall_through);
                    if (yzw_ne(slope, position.y, vector.x, vector.y)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1778");
                        out[n].x = tr_f32_to_i32(position.x + num2) / 16;
                        out[n].y = y;
                        n++;
                    }
                }
            }
        }
    } else {
        vector.x = (direction == 0) ? test_magnitude : -test_magnitude;
        vector.y = 0.0f;
        {
            int32_t y;
            float num3;
            float num4;
            int32_t h0;
            int32_t h1;

            y = tr_f32_to_i32(position.x + (float)((direction == 0) ? width : 0)) / 16;
            num3 = cs_fmin(16.0f - cs_fmod(position.y, 16.0f), (float)height);
            num4 = num3;
            h0 = tr_f32_to_i32(num3);
            from.x = position.x - vector.x;
            from.y = position.y - vector.y;
            if (check_cardinals) {
                got = tr_collision_tile_collision(ctx, from, vector, width, h0,
                                                  fall_through, fall2, grav_dir);
                if (vec2_ne(got, vector)) {
                    if (n >= cap)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1789");
                    out[n].x = y;
                    out[n].y = tr_f32_to_i32(position.y) / 16;
                    n++;
                } else if (check_slopes) {
                    slope = tr_collision_slope_collision(ctx, position, vector, width,
                                                         h0, g, fall_through);
                    if (xzw_ne(slope, position.x, vector.x, vector.y)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1791");
                        out[n].x = y;
                        out[n].y = tr_f32_to_i32(position.y) / 16;
                        n++;
                    }
                }
            }
            for (; num4 + 16.0f <= (float)(height - 16); num4 += 16.0f) {
                tr_vec2_t pos2;

                pos2.x = position.x;
                pos2.y = position.y + num4;
                from.x = pos2.x - vector.x;
                from.y = pos2.y - vector.y;
                if (check_cardinals) {
                    got = tr_collision_tile_collision(ctx, from, vector, width, 16,
                                                      fall_through, fall2, grav_dir);
                    if (vec2_ne(got, vector)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1795");
                        out[n].x = y;
                        out[n].y = tr_f32_to_i32(position.y + num4) / 16;
                        n++;
                    } else if (check_slopes) {
                        slope = tr_collision_slope_collision(ctx, pos2, vector, width,
                                                             16, g, fall_through);
                        if (xzw_ne(slope, position.x, vector.x, vector.y)) {
                            if (n >= cap)
                                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                        "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1796");
                            out[n].x = y;
                            out[n].y = tr_f32_to_i32(position.y + num4) / 16;
                            n++;
                        }
                    }
                }
            }
            h1 = height - tr_f32_to_i32(num4);
            {
                tr_vec2_t pos2;

                pos2.x = position.x;
                pos2.y = position.y + num4;
                from.x = pos2.x - vector.x;
                from.y = pos2.y - vector.y;
                if (check_cardinals) {
                    got = tr_collision_tile_collision(ctx, from, vector, width, h1,
                                                      fall_through, fall2, grav_dir);
                    if (vec2_ne(got, vector)) {
                        if (n >= cap)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1802");
                        out[n].x = y;
                        out[n].y = tr_f32_to_i32(position.y + num4) / 16;
                        n++;
                    } else if (check_slopes) {
                        slope = tr_collision_slope_collision(ctx, pos2, vector, width,
                                                             h1, g, fall_through);
                        if (xzw_ne(slope, position.x, vector.x, vector.y)) {
                            if (n >= cap)
                                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                        "UNIMPLEMENTED FindCollisionTile overflow Collision.cs:1803");
                            out[n].x = y;
                            out[n].y = tr_f32_to_i32(position.y + num4) / 16;
                            n++;
                        }
                    }
                }
            }
        }
    }
    *n_out = n;
    return TR_TICK_OK;
}

int tr_tick_player_update_touching_tiles(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t pos_vel;
    int32_t grav;
    int32_t dir;
    int rc;
    int have1 = 0;
    int have2 = 0;
    tr_player_point_t list1[TR_PLAYER_TOUCHED_CAP];
    tr_player_point_t list2[TR_PLAYER_TOUCHED_CAP];
    int32_t n1 = 0;
    int32_t n2 = 0;
    int32_t i;

    /* Player.UpdateTouchingTiles Player.cs:47540. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "world tiles missing");

    fill_ctx(sim, &ctx);
    pos.x = p->position.x;
    pos.y = p->position.y;
    pos_vel.x = p->position.x + p->velocity.x;
    pos_vel.y = p->position.y + p->velocity.y;
    grav = tr_f32_to_i32(p->grav_dir);
    dir = (cs_sign_f32(p->velocity.y) == 1) ? 2 : 3;

    if (!tr_collision_is_clear_spot_test(&ctx, pos_vel, 16.0f, p->width, p->height,
                                         0, 0, grav, 1, 1)) {
        rc = find_collision_tile(sim, &ctx, dir, pos_vel, 16.0f, p->width, p->height,
                                 0, 0, grav, 1, 0, list1, TR_PLAYER_TOUCHED_CAP, &n1);
        if (rc != TR_TICK_OK)
            return rc;
        have1 = 1;
    }
    if (!tr_collision_is_clear_spot_test(&ctx, pos, fabsf(p->velocity.y), p->width,
                                         p->height, 0, 0, grav, 1, 1)) {
        rc = find_collision_tile(sim, &ctx, dir, pos, fabsf(p->velocity.y), p->width,
                                 p->height, 0, 0, grav, 1, 1, list2,
                                 TR_PLAYER_TOUCHED_CAP, &n2);
        if (rc != TR_TICK_OK)
            return rc;
        have2 = 1;
    }
    if (have1 && have2) {
        for (i = 0; i < n2; i++) {
            if (point_in(list1, n1, list2[i]))
                continue;
            if (n1 >= TR_PLAYER_TOUCHED_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED TouchedTiles merge overflow Player.cs:47554");
            list1[n1] = list2[i];
            n1++;
        }
    }
    if (!have1 && have2) {
        have1 = 1;
        n1 = n2;
        memcpy(list1, list2, (size_t)n2 * sizeof(list2[0]));
    }
    store_ctx(sim, &ctx);
    if (have1) {
        p->touched_tiles = n1;
        return store_touched_tiles(sim, slot, list1, n1);
    }
    p->touched_tiles = 0;
    return store_touched_tiles(sim, slot, list1, 0);
}

static int can_tile_hurt(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         uint16_t type)
{
    /* Collision.CanTileHurt Collision.cs:2215. */
    if (type == TR_TILE_CRIMSAND_CACTUS && !sim->world.get_good_world)
        return 0;
    if (type == TR_TILE_CACTUS && !sim->world.dont_starve_world)
        return 0;
    if (tr_tile_sets_touch_damage_bleeding((int32_t)type)
        || tr_tile_sets_suffocate((int32_t)type)
        || tr_tile_sets_touch_damage_immediate((int32_t)type) > 0)
        return 1;
    if (tr_tile_sets_touch_damage_hot((int32_t)type) && !p->fire_walk)
        return 1;
    return 0;
}

static int hurt_tiles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                      tr_vec2_t position, int32_t width, int32_t height,
                      tr_player_hurt_tile_t *out)
{
    /* Collision.HurtTiles Collision.cs:2140. */
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    out->type = -1;
    out->x = 0;
    out->y = 0;
    num = tr_f32_to_i32(position.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((position.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(position.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((position.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            float vx;
            float vy;
            int32_t num5;
            int32_t num6;
            uint16_t type;
            uint8_t sl;

            if (!tile_in_world(sim, i, j))
                continue;
            if (tile_actuated_at(sim, i, j) || !tile_active_at(sim, i, j))
                continue;
            type = tile_type_at(sim, i, j);
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num5 = 16;
            if (tile_half_at(sim, i, j)) {
                vy += 8.0f;
                num5 -= 8;
            }
            num6 = 0;
            if (tr_tile_sets_suffocate((int32_t)type))
                num6 = 2;
            if (position.x + fw - (float)num6 < vx
                || position.x + (float)num6 > vx + 16.0f
                || position.y + fh - (float)num6 < vy - 0.5f
                || position.y + (float)num6 > vy + (float)num5 + 0.5f
                || !can_tile_hurt(sim, p, type))
                continue;
            sl = tile_slope_at(sim, i, j);
            if (sl > 0) {
                int32_t num7 = 0;

                if (num6 > 0)
                    continue;
                if (slope_right(sl) && position.x > vx)
                    num7++;
                if (slope_left(sl) && position.x + fw < vx + 16.0f)
                    num7++;
                if (slope_bottom(sl) && position.y > vy)
                    num7++;
                if (slope_top(sl) && position.y + fh < vy + (float)num5)
                    num7++;
                if (num7 == 2)
                    continue;
            }
            out->type = (int32_t)type;
            out->x = i;
            out->y = j;
            return 1;
        }
    }
    return 0;
}

static int get_hurt_tile(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         tr_player_hurt_tile_t *out)
{
    /* Player.GetHurtTile Player.cs:23617. */
    int32_t height;
    tr_vec2_t pos;
    tr_ck_value_t *obj;
    tr_ck_value_t *list;
    int32_t i;

    height = p->height;
    if (p->mount.active) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GetHurtTile mount.Cart Player.cs:23619");
    }
    pos.x = p->position.x;
    pos.y = p->position.y;
    if (hurt_tiles(sim, p, pos, p->width, height, out))
        return TR_TICK_OK;
    out->type = -1;
    if (!sim->ck || !sim->ck->players.objects)
        return TR_TICK_OK;
    if (p->who_am_i < 0 || p->who_am_i >= sim->ck->players.count)
        return TR_TICK_OK;
    obj = &sim->ck->players.objects[p->who_am_i];
    list = obj_field(obj, "TouchedTiles");
    if (!list || list->kind != TR_CK_KIND_LIST)
        return TR_TICK_OK;
    for (i = 0; i < list->n; i++) {
        int32_t x;
        int32_t y;
        uint16_t type;

        if (list->u.seq.items[i].kind != TR_CK_KIND_POINT)
            continue;
        x = list->u.seq.items[i].u.point.x;
        y = list->u.seq.items[i].u.point.y;
        if (!tile_in_world(sim, x, y))
            continue;
        if (!tile_active_at(sim, x, y) || !tile_nactive_at(sim, x, y))
            continue;
        type = tile_type_at(sim, x, y);
        if (tr_tile_sets_suffocate((int32_t)type))
            continue;
        if (!can_tile_hurt(sim, p, type))
            continue;
        out->type = (int32_t)type;
        out->x = x;
        out->y = y;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    const tr_ck_json_t *id;
    int32_t i;

    /* identity.game_mode is the live Main.GameMode the oracle captured.
     * GameModeData is an empty schema layout, so restore leaves
     * GameModeInfo unbound; the identity integer is the stand-in. */
    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++) {
        if (!id->keys[i] || strcmp(id->keys[i], "game_mode") != 0)
            continue;
        if (id->items[i].kind == TR_CK_JSON_I64)
            return (int)id->items[i].i64;
        return 0;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    if (identity_game_mode(sim) >= 1)
        return 1;
    return 0;
}

int tr_player_del_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t b)
{
    int32_t num;
    int32_t i;

    /* Player.DelBuff Player.cs:3850. */
    (void)sim;
    if (!p || b < 0 || b >= TR_PLAYER_MAX_BUFFS)
        return TR_TICK_ERR_ARG;
    p->buff_time[b] = 0;
    p->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS - 1; i++) {
        if (p->buff_time[i] != 0 && p->buff_type[i] != 0) {
            if (num < i) {
                p->buff_time[num] = p->buff_time[i];
                p->buff_type[num] = p->buff_type[i];
                p->buff_time[i] = 0;
                p->buff_type[i] = 0;
            }
            num++;
        }
    }
    return TR_TICK_OK;
}

static int determine_buff_time_to_add(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                      int32_t type, int32_t time1, int32_t row,
                                      int32_t *out)
{
    int32_t num = time1;
    int gm;
    float mul;

    /* AddBuff_DetermineBuffTimeToAdd Player.cs:3825. */
    (void)type;
    if (expert_mode(sim) && p->who_am_i == sim->world.my_player
        && tr_buff_sets_longer_expert_debuff(row)) {
        gm = identity_game_mode(sim);
        if (gm == 3)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff LongerExpertDebuff journey Player.cs:3833");
        if (gm == 2)
            mul = 2.5f;
        else if (gm == 1)
            mul = 2.0f;
        else
            mul = 1.0f;
        num = (int32_t)(mul * (float)num);
    }
    *out = num;
    return TR_TICK_OK;
}

static int try_updating_existing_buff_time(tr_tick_player_t *p, int32_t type,
                                           int32_t time, int32_t mana_sick_time_max,
                                           int *updated)
{
    int32_t i;

    /* AddBuff_TryUpdatingExistingBuffTime Player.cs:3801.
     * BuffLoader.ReApply is a no-op without ModBuff. */
    *updated = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == 94) {
            p->buff_time[i] += time;
            if (p->buff_time[i] > mana_sick_time_max)
                p->buff_time[i] = mana_sick_time_max;
        } else if (p->buff_time[i] < time) {
            p->buff_time[i] = time;
        }
        *updated = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int remove_old_pet_buffs(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t row)
{
    int32_t i;
    int32_t erow;
    int rc;

    /* AddBuff_RemoveOldPetBuffsOfMatchingType Player.cs:3783. */
    if (tr_buff_main_light_pet(row)) {
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] <= 0)
                continue;
            erow = tr_buff_find(p->buff_type[i]);
            if (erow < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AddBuff pet existing type %d Player.cs:3787",
                                        (int)p->buff_type[i]);
            if (tr_buff_main_light_pet(erow)) {
                rc = tr_player_del_buff(sim, p, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (!tr_buff_main_vanity_pet(row))
        return TR_TICK_OK;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] <= 0)
            continue;
        erow = tr_buff_find(p->buff_type[i]);
        if (erow < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff vanity existing type %d Player.cs:3796",
                                    (int)p->buff_type[i]);
        if (tr_buff_main_vanity_pet(erow)) {
            rc = tr_player_del_buff(sim, p, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int remove_old_melee_buffs(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  int32_t type, int32_t row)
{
    int32_t i;
    int32_t erow;
    int rc;

    /* AddBuff_RemoveOldMeleeBuffsOfMatchingType Player.cs:3770. */
    if (!tr_buff_main_melee_buff(row))
        return TR_TICK_OK;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == type || p->buff_type[i] <= 0)
            continue;
        erow = tr_buff_find(p->buff_type[i]);
        if (erow < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AddBuff melee existing type %d Player.cs:3776",
                                    (int)p->buff_type[i]);
        if (tr_buff_main_melee_buff(erow)) {
            rc = tr_player_del_buff(sim, p, i);
            if (rc != TR_TICK_OK)
                return rc;
            i--;
        }
    }
    return TR_TICK_OK;
}

static int actually_try_to_add_the_buff(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        int32_t type, int32_t time)
{
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t erow;
    int rc;

    /* AddBuff_ActuallyTryToAddTheBuff Player.cs:3739. */
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] > 0) {
                erow = tr_buff_find(p->buff_type[i]);
                if (erow < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED AddBuff existing type %d Player.cs:3745",
                                            (int)p->buff_type[i]);
                if (tr_buff_main_debuff(erow))
                    continue;
            }
            num2 = i;
            break;
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (i = num2; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] == 0) {
                num = i;
                break;
            }
        }
        if (num == -1) {
            rc = tr_player_del_buff(sim, p, num2);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    p->buff_type[num] = type;
    p->buff_time[num] = time;
    return TR_TICK_OK;
}

int tr_player_add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                       int32_t time_to_add)
{
    int32_t row;
    int32_t i;
    int32_t erow;
    int32_t num = 0;
    int updated;
    int rc;

    /* Player.AddBuff Player.cs:3711. quiet defaults true; netMode 0. */
    if (!sim || !p)
        return TR_TICK_ERR_ARG;
    if (type < 0 || type >= 355)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff type %d Player.cs:3713", (int)type);
    if (p->buff_immune[type])
        return TR_TICK_OK;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff unknown type %d Player.cs:3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row)) {
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] <= 0)
                continue;
            erow = tr_buff_find(p->buff_type[i]);
            if (erow < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED AddBuff IsFedState existing %d Player.cs:3719",
                                        (int)p->buff_type[i]);
            if (tr_buff_sets_is_fed_state(erow)) {
                rc = tr_player_del_buff(sim, p, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    rc = determine_buff_time_to_add(sim, p, type, time_to_add, row, &num);
    if (rc != TR_TICK_OK)
        return rc;
    rc = try_updating_existing_buff_time(p, type, num,
                                         sim->world.player_mana_sick_time_max,
                                         &updated);
    if (rc != TR_TICK_OK)
        return rc;
    if (updated)
        return TR_TICK_OK;
    rc = remove_old_pet_buffs(sim, p, row);
    if (rc != TR_TICK_OK)
        return rc;
    rc = remove_old_melee_buffs(sim, p, type, row);
    if (rc != TR_TICK_OK)
        return rc;
    return actually_try_to_add_the_buff(sim, p, type, num);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs:161-165. Screen cull before NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int player_hurt(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t damage,
                       int32_t hit_direction, int32_t cooldown_counter)
{
    /* Player.Hurt. Owner is hurt.c. Tile damage is not dodgeable. */
    return tr_player_hurt(sim, p, damage, hit_direction, cooldown_counter, 0, NULL);
}

static int apply_touch_damage(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              int32_t tile_id, int32_t x, int32_t y)
{
    /* Player.ApplyTouchDamage Player.cs:23637. */
    int32_t num;
    int rc;

    if (tr_tile_sets_touch_damage_hot(tile_id)) {
        rc = tr_player_add_buff(sim, p, 67, 20);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_tile_sets_suffocate(tile_id)) {
        /* Player.cs:23642. */
        if (p->suffocate_delay < 5)
            p->suffocate_delay++;
        else {
            rc = tr_player_add_buff(sim, p, 68, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        p->suffocate_delay = 0;
    }

    if (tr_tile_sets_touch_damage_bleeding(tile_id)) {
        int32_t t;

        t = tr_rng_next_range(&sim->main_rand, 240, 600, TR_PLAYER_HURT_BLEED_SITE);
        rc = tr_player_add_buff(sim, p, 30, t);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num = tr_tile_sets_touch_damage_immediate(tile_id);
    if (num > 0) {
        int32_t roll;
        float varied;

        if (p->luck != 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED DamageVar luck Player.cs:23657");
        roll = tr_rng_next_range(&sim->main_rand, -TR_PLAYER_DAMAGE_VAR_PERCENT,
                                 TR_PLAYER_DAMAGE_VAR_PERCENT + 1,
                                 TR_PLAYER_HURT_DAMAGEVAR_SITE);
        varied = (float)num * (1.0f + (float)roll * 0.01f);
        num = cs_math_round((double)varied);
        rc = player_hurt(sim, p, num, 0, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_tile_sets_touch_damage_destroy_tile(tile_id)) {
        /* WorldGen.KillTile Player.cs:23662. netMode 0 skips SendData. */
        rc = tr_tick_kill_tile(sim, x, y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_tick_player_apply_touch_damage(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_player_hurt_tile_t hurt;
    int rc;

    /* Player.Update Player.cs:22956. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->shimmering)
        return TR_TICK_OK;
    rc = get_hurt_tile(sim, p, &hurt);
    if (rc != TR_TICK_OK)
        return rc;
    if (hurt.type < 0)
        return TR_TICK_OK;
    return apply_touch_damage(sim, p, hurt.type, hurt.x, hurt.y);
}

static int sticky_tiles(tr_tick_sim_t *sim, tr_vec2_t position, tr_vec2_t velocity,
                        int32_t width, int32_t height, tr_vec2_t *out)
{
    /* Collision.StickyTiles Collision.cs:2397. */
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    out->x = -1.0f;
    out->y = -1.0f;
    num = tr_f32_to_i32(position.x / 16.0f) - 1;
    num2 = tr_f32_to_i32((position.x + fw) / 16.0f) + 2;
    num3 = tr_f32_to_i32(position.y / 16.0f) - 1;
    num4 = tr_f32_to_i32((position.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > sim->world.max_tiles_x)
        num2 = sim->world.max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > sim->world.max_tiles_y)
        num4 = sim->world.max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            uint16_t type;
            float vx;
            float vy;

            if (!tile_in_world(sim, i, j))
                continue;
            if (!tile_active_at(sim, i, j) || tile_actuated_at(sim, i, j))
                continue;
            type = tile_type_at(sim, i, j);
            if (type == TR_TILE_COBWEB) {
                int32_t num5 = 0;

                vx = (float)(i * 16);
                vy = (float)(j * 16);
                if (position.x + fw > vx - (float)num5
                    && position.x < vx + 16.0f + (float)num5
                    && position.y + fh > vy
                    && (double)position.y < (double)vy + 16.01) {
                    if ((double)(fabsf(velocity.x) + fabsf(velocity.y)) > 0.7) {
                        int32_t roll;

                        roll = tr_rng_next_max(&sim->main_rand, 30,
                                              TR_PLAYER_STICKY_DUST_SITE);
                        if (roll == 0) {
                            tr_tick_vec2_t dpos;

                            dpos.x = (float)(i * 16);
                            dpos.y = (float)(j * 16);
                            if (sim->world.net_mode != 2 && dust_on_screen(sim, dpos))
                                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                        "UNIMPLEMENTED StickyTiles Dust.NewDust Collision.cs:2428");
                        }
                    }
                    out->x = (float)i;
                    out->y = (float)j;
                    return TR_TICK_OK;
                }
            } else {
                int32_t num6;
                float num7;

                if (type != TR_TILE_HONEY_BLOCK || tile_slope_at(sim, i, j) != 0)
                    continue;
                /* Collision.StickyTiles honey Collision.cs:2434. The
                 * copied type==51 dust arm is dead for honey. */
                num6 = 1;
                vx = (float)(i * 16);
                vy = (float)(j * 16);
                num7 = 16.01f;
                if (tile_half_at(sim, i, j)) {
                    vy += 8.0f;
                    num7 -= 8.0f;
                }
                if (position.x + fw > vx - (float)num6
                    && position.x < vx + 16.0f + (float)num6
                    && position.y + fh > vy
                    && position.y < vy + num7) {
                    out->x = (float)i;
                    out->y = (float)j;
                    return TR_TICK_OK;
                }
            }
        }
    }
    return TR_TICK_OK;
}

int tr_tick_player_sticky_movement(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t hit;
    int32_t type;
    int rc;

    /* Player.StickyMovement Player.cs:19049. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->shimmering)
        return TR_TICK_OK;
    if (p->mount.type > 0 && p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StickyMovement mount.Cart Player.cs:19055");

    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    hit.x = -1.0f;
    hit.y = -1.0f;
    rc = sticky_tiles(sim, pos, vel, p->width, p->height, &hit);
    if (rc != TR_TICK_OK)
        return rc;
    if (hit.x == -1.0f && hit.y == -1.0f)
        return TR_TICK_OK;

    type = tile_type_at(sim, tr_f32_to_i32(hit.x), tr_f32_to_i32(hit.y));
    if (p->who_am_i == sim->world.my_player && type == TR_TILE_COBWEB
        && (p->velocity.x != 0.0f || p->velocity.y != 0.0f)) {
        int32_t lim;

        p->sticky_break++;
        lim = tr_rng_next_range(&sim->main_rand, 20, 100, TR_PLAYER_STICKY_BREAK_SITE);
        if (p->sticky_break > lim) {
            int32_t tx;
            int32_t ty;

            p->sticky_break = 0;
            tx = tr_f32_to_i32(hit.x);
            ty = tr_f32_to_i32(hit.y);
            /* WorldGen.KillTile Player.cs:19070. netMode 0 skips SendData. */
            rc = tr_tick_kill_tile(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    if (type != TR_TILE_HONEY_BLOCK)
        p->jump = 0;

    if (p->velocity.x > 1.0f)
        p->velocity.x = 1.0f;
    if (p->velocity.x < -1.0f)
        p->velocity.x = -1.0f;
    if ((double)p->velocity.x > 0.75 || (double)p->velocity.x < -0.75)
        p->velocity.x *= 0.85f;
    else
        p->velocity.x *= 0.6f;

    if (p->grav_dir == -1.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StickyMovement gravDir -1 Player.cs:19094");
    }
    if (p->velocity.y > 1.0f)
        p->velocity.y = 1.0f;
    if (p->velocity.y < -5.0f)
        p->velocity.y = -5.0f;
    if (p->velocity.y < 0.0f)
        p->velocity.y *= 0.96f;
    else
        p->velocity.y *= 0.3f;

    if (type != TR_TILE_HONEY_BLOCK
        || tr_rng_next_max(&sim->main_rand, 5, TR_PLAYER_HONEY_DUST_SITE) != 0
        || (!((double)p->velocity.y > 0.15) && !(p->velocity.y < 0.0f)))
        return TR_TICK_OK;
    {
        tr_tick_vec2_t dpos;
        int32_t num3 = tr_f32_to_i32(hit.x);
        int32_t num4 = tr_f32_to_i32(hit.y);

        if ((float)(num3 * 16) < p->position.x + (float)(p->width / 2)) {
            dpos.x = p->position.x - 4.0f;
            dpos.y = (float)(num4 * 16);
        } else {
            dpos.x = p->position.x + (float)p->width - 2.0f;
            dpos.y = (float)(num4 * 16);
        }
        /* Dust.NewDust Dust.cs:161-165. Screen cull before NewDust RNG.
         * Main.dust is 6001 slots so a culled index 6000 is in range;
         * Next(0,6) still runs. Player.cs:19124. */
        if (sim->world.net_mode != 2 && dust_on_screen(sim, dpos))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED StickyMovement honey dust Player.cs:19119");
        (void)tr_rng_next_range(&sim->main_rand, 0, 6, TR_PLAYER_HONEY_DUST_SCALE_SITE);
    }
    return TR_TICK_OK;
}
