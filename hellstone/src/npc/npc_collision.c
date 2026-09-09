/* NPC.UpdateCollision and Collision.WalkDownSlope for the slime path.
 * Oracle: NPC.cs 75460-76117, Collision.cs 1235-1320. */

#include "terraria/npc/npc.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y)) return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint8_t tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y)) return 0;
    bits = w->state[tid(w, x, y)].bits;
    return (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

/* Collision.WalkDownSlope. Collision.cs 1235-1320. */
static void walk_down_slope(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float gravity)
{
    tr_world_t *w;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t i;
    int32_t j;
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t width = npc->width;
    int32_t height = npc->height;

    if (npc->velocity.y != gravity)
        return;

    w = &sim->ck->world;
    value = tr_f32_to_i32(npc->position.x / 16.0f);
    value2 = tr_f32_to_i32((npc->position.x + (float)width) / 16.0f);
    value3 = tr_f32_to_i32((npc->position.y + (float)height + 4.0f) / 16.0f);
    value = clamp_i32(value, 0, sim->world.max_tiles_x - 1);
    value2 = clamp_i32(value2, 0, sim->world.max_tiles_x - 1);
    value3 = clamp_i32(value3, 0, sim->world.max_tiles_y - 3);
    num = (float)((value3 + 3) * 16);
    num2 = -1;
    num3 = -1;
    num4 = 1;
    if (npc->velocity.x < 0.0f)
        num4 = 2;

    for (i = value; i <= value2; i++) {
        for (j = value3; j <= value3 + 1; j++) {
            int32_t type;
            int32_t num5;
            if (!tile_nactive(w, i, j))
                continue;
            type = (int32_t)tile_type_at(w, i, j);
            if (!tr_worldgen_tbl_solid(type) && !tr_worldgen_tbl_solid_top(type))
                continue;
            num5 = j * 16;
            if (tile_half(w, i, j))
                num5 += 8;
            if (!rect_intersects(i * 16, j * 16 - 17, 16, 16,
                                 tr_f32_to_i32(npc->position.x),
                                 tr_f32_to_i32(npc->position.y),
                                 width, height))
                continue;
            if (!((float)num5 <= num))
                continue;
            if (num == (float)num5) {
                if (tile_slope(w, i, j) == 0)
                    continue;
                if (num2 != -1 && num3 != -1 && tile_in(w, num2, num3)
                    && tile_slope(w, num2, num3) != 0) {
                    if ((int32_t)tile_slope(w, i, j) == num4) {
                        num = (float)num5;
                        num2 = i;
                        num3 = j;
                    }
                } else {
                    num = (float)num5;
                    num2 = i;
                    num3 = j;
                }
            } else {
                num = (float)num5;
                num2 = i;
                num3 = j;
            }
        }
    }

    if (num2 != -1 && num3 != -1 && tile_in(w, num2, num3)
        && tile_slope(w, num2, num3) > 0) {
        int32_t num8 = (int32_t)tile_slope(w, num2, num3);
        float vx = (float)(num2 * 16);
        float vy = (float)(num3 * 16);
        if (num8 == 2) {
            float num9 = vx + 16.0f - (npc->position.x + (float)width);
            if (npc->position.y + (float)height >= vy + num9
                && npc->velocity.x < 0.0f)
                npc->velocity.y += fabsf(npc->velocity.x);
        } else if (num8 == 1) {
            float num9 = npc->position.x - vx;
            if (npc->position.y + (float)height >= vy + num9
                && npc->velocity.x > 0.0f)
                npc->velocity.y += fabsf(npc->velocity.x);
        }
    }
}

static int decide_fall_through(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t ti;
    const tr_tick_player_t *pl;
    /* Collision_DecideFallThroughPlatforms. NPC.cs 75790-75893.
     * Type 1 / aiStyle 1 is false. Style 2 demon eyes fall through at
     * NPC.cs 75796-75798. aiStyle 3 falls through when directionY == 1 at
     * NPC.cs 75832. */
    type = npc->type;
    if (type == 2 || type == -43 || type == 190 || type == 191 || type == 192
        || type == 193 || type == 194 || type == 317 || type == 318 || type == 133)
        return 1;
    /* Collision_DecideFallThroughPlatforms. NPC.cs 75802. */
    if (npc->ai_style == 5)
        return 1;
    if (npc->ai_style == 3 && npc->direction_y == 1)
        return 1;
    /* aiStyle 14 bats fall through platforms. NPC.cs 75823-75824. */
    if (npc->ai_style == 14)
        return 1;
    /* aiStyle 44 flying fish fall through platforms. NPC.cs 75808-75809. */
    if (npc->ai_style == 44)
        return 1;
    /* Golem body falls through when the target is below. NPC.cs 75850. */
    if (type == 245 && npc->target >= 0) {
        ti = npc->target;
        if (ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        if (pl->position.y > npc->position.y + (float)npc->height)
            return 1;
    }
    /* aiStyle 49 Angry Nimbus falls through platforms. NPC.cs 75820-75821. */
    if (npc->ai_style == 49)
        return 1;
    /* Star Cell / Mini Star Cell / Deadly Sphere. NPC.cs 75811-75812, 75865-75866. */
    if (type == 467 || type == 405 || type == 406)
        return 1;
    /* Mothron falls through platforms. NPC.cs 75814-75815. */
    if (type == 477)
        return 1;
    /* aiStyle 22 hovering fighters fall through platforms. NPC.cs 75817-75818. */
    if (npc->ai_style == 22)
        return 1;
    /* Queen Slime falls through when the target is below. NPC.cs 75841. */
    if (type == 657 && npc->target >= 0) {
        ti = npc->target;
        if (ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        if (pl->position.y > npc->position.y + (float)npc->height)
            return 1;
    }
    /* aiStyle 26 falls through when the target is below. NPC.cs 75844. */
    if (npc->ai_style == 26 && npc->target >= 0) {
        ti = npc->target;
        if (ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        if (pl->position.y + (float)pl->height - npc->velocity.y
            > npc->position.y + (float)npc->height)
            return 1;
    }
    /* aiStyle 87 biome mimics fall through when the target is below. NPC.cs 75862. */
    if (npc->ai_style == 87 && npc->target >= 0) {
        ti = npc->target;
        if (ti < TR_TICK_SIM_PLAYER_CAP) {
            pl = &sim->players[ti];
            if (pl->position.y > npc->position.y + (float)npc->height)
                return 1;
        }
    }
    /* aiStyle 40 wall-crawling spiders fall through platforms. NPC.cs 75805-75806. */
    if (npc->ai_style == 40)
        return 1;
    /* Sand sharks fall through platforms. NPC.cs 75853-75854. */
    if (type >= 542 && type <= 545)
        return 1;
    /* aiStyle 107 walkers fall through when directionY == 1. NPC.cs 75856. */
    if (npc->ai_style == 107 && npc->direction_y == 1)
        return 1;
    return 0;
}

static int water_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           tr_collision_ctx_t *ctx, int lava)
{
    int flag;
    tr_vec2_t pos;
    /* Collision_WaterCollision. NPC.cs 75896-76082. */
    if (npc->type == 72 || npc->ai_style == 21 || npc->ai_style == 67
        || npc->type == 376 || npc->type == 579 || npc->type == 541
        || (npc->ai_style == 7 && npc->ai[0] == 25.0f)) {
        npc->wet_count = 0;
        return 0;
    }
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    flag = tr_collision_wet_collision(ctx, pos, npc->width, npc->height);
    if (ctx->honey)
        npc->honey_wet = 1;
    if (ctx->shimmer) {
        npc->shimmer_wet = 1;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC.AddBuff Shimmer NPC.cs 75911");
    }
    if (npc->ai_style == 116)
        npc->wet_count = 10;
    if (flag) {
        if (npc->on_fire && !npc->lava_wet && sim->world.net_mode != 1) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented wet onFire DelBuff NPC.cs 75919");
        }
        if (!npc->wet && npc->wet_count == 0) {
            npc->wet_count = 10;
            /* Splash dust and sound are presentation. dedServ skips them
             * before RNG (GOAL.md D2). Type 1 / aiStyle 1 skips the sound. */
        }
        npc->wet = 1;
    } else if (npc->wet) {
        npc->velocity.x *= 0.5f;
        npc->wet = 0;
        if (npc->type == 620) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented type 620 leave-water NPC.cs 76004");
        }
        if (npc->wet_count == 0)
            npc->wet_count = 10;
    }
    (void)lava;
    return TR_TICK_OK;
}

static int lava_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          tr_collision_ctx_t *ctx, int *lava_out)
{
    tr_vec2_t pos;
    int flag;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    flag = tr_collision_lava_collision(ctx, pos, npc->width, npc->height);
    if (npc->type == 441)
        flag = 0;
    if (flag) {
        npc->lava_wet = 1;
        if (!npc->lava_immune && !npc->dont_take_damage && sim->world.net_mode != 1
            && npc->immune[255] == 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented lava StrikeNPC NPC.cs 76092");
        }
    }
    *lava_out = flag;
    return TR_TICK_OK;
}

static void move_while_dry(tr_tick_npc_t *npc, const tr_collision_ctx_t *ctx)
{
    /* Collision_MoveWhileDry. NPC.cs 75506-75520. */
    if (ctx->up)
        npc->velocity.y = 0.01f;
    if (npc->old_velocity.x != npc->velocity.x)
        npc->collide_x = 1;
    if (npc->old_velocity.y != npc->velocity.y)
        npc->collide_y = 1;
    npc->old_position = npc->position;
    npc->old_direction = npc->direction;
    npc->position.x += npc->velocity.x;
    npc->position.y += npc->velocity.y;
}

static void move_while_wet(tr_tick_npc_t *npc, const tr_collision_ctx_t *ctx,
                           tr_vec2_t old_dry, float slowdown)
{
    tr_vec2_t vector;
    /* Collision_MoveWhileWet. NPC.cs 75661-75680. */
    if (ctx->up)
        npc->velocity.y = 0.01f;
    vector.x = npc->velocity.x * slowdown;
    vector.y = npc->velocity.y * slowdown;
    if (npc->velocity.x != old_dry.x) {
        vector.x = npc->velocity.x;
        npc->collide_x = 1;
    }
    if (npc->velocity.y != old_dry.y) {
        vector.y = npc->velocity.y;
        npc->collide_y = 1;
    }
    npc->old_position = npc->position;
    npc->old_direction = npc->direction;
    npc->position.x += vector.x;
    npc->position.y += vector.y;
}

static int move_slopes_and_stair(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 tr_collision_ctx_t *ctx, int fall, float gravity)
{
    tr_vec2_t cpos;
    tr_vec2_t vel;
    tr_vec4_t v4;
    tr_vec2_t vector;
    int32_t cwidth;
    int32_t cheight;
    /* Collision_MoveSlopesAndStairFall. NPC.cs 75536-75589.
     * aiStyle 7 town stair logic is skipped for style 1. */
    if (fall)
        npc->stair_fall = 1;
    if (npc->ai_style == 7) {
        int32_t num;
        int32_t num2;
        int32_t num3 = 16;
        int flag = 0;
        int32_t num4;
        /* Collision_MoveSlopesAndStairFall aiStyle 7. NPC.cs 75541-75568. */
        num = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        num2 = tr_f32_to_i32(npc->position.y) / 16;
        if (tr_worldgen_in_world(num, num2, 0, sim->world.max_tiles_x,
                                 sim->world.max_tiles_y)) {
            if (tile_active(&sim->ck->world, num, num2)
                && tr_worldgen_tbl_solid((int32_t)tile_type_at(&sim->ck->world, num, num2)))
                flag = 1;
            if (!npc->town_npc)
                flag = 0;
            if (!sim->world.day_time || sim->world.eclipse) {
                flag = 1;
            } else {
                num4 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
                if (npc->home_tile_y - num4 > num3)
                    flag = 1;
            }
            if (flag) {
                if ((npc->position.y + (float)npc->height - 8.0f) / 16.0f
                    < (float)npc->home_tile_y)
                    npc->stair_fall = 1;
                else
                    npc->stair_fall = 0;
            }
        }
    }
    cpos.x = npc->position.x;
    cpos.y = npc->position.y;
    cwidth = npc->width;
    cheight = npc->height;
    vector.x = npc->position.x - cpos.x;
    vector.y = npc->position.y - cpos.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    v4 = tr_collision_slope_collision(ctx, cpos, vel, cwidth, cheight, gravity,
                                      npc->stair_fall ? 1 : 0);
    if (ctx->stair_fall)
        npc->stair_fall = 1;
    else if (!fall)
        npc->stair_fall = 0;
    if (ctx->stair && fabsf(v4.y - npc->position.y) > 8.0f) {
        npc->gfx_off_y -= v4.y - npc->position.y;
        npc->step_speed = 2.0f;
    }
    npc->position.x = v4.x;
    npc->position.y = v4.y;
    npc->velocity.x = v4.z;
    npc->velocity.y = v4.w;
    npc->position.x += vector.x;
    npc->position.y += vector.y;
    return TR_TICK_OK;
}

enum { TR_NPC_EDGE_CAP = 64 };

static tr_ck_value_t g_npc_edge_pts[TR_NPC_EDGE_CAP];

static tr_ck_value_t *conveyor_list(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name
            && strcmp(sec->fields[i].name, "Terraria.Collision._cacheForConveyorBelts") == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

/* Collision.StepConveyorBelt. Collision.cs 2823. Hitbox.Inflate copies a
 * value Rectangle. GetEntityEdgeTiles with left=false, right=false fills
 * the cache even when no belt is present. */
static int step_conveyor_belt(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num, num2, num3, num4, num5, num6, i, n;
    tr_ck_value_t *list;
    tr_world_t *w;

    num = tr_f32_to_i32(npc->position.x);
    num2 = tr_f32_to_i32(npc->position.y);
    num3 = tr_f32_to_i32(npc->position.x + (float)npc->width);
    num4 = tr_f32_to_i32(npc->position.y + (float)npc->height);
    if (num % 16 == 0)
        num--;
    if (num2 % 16 == 0)
        num2--;
    if (num3 % 16 == 0)
        num3++;
    if (num4 % 16 == 0)
        num4++;
    num5 = num3 / 16 - num / 16;
    num6 = num4 / 16 - num2 / 16;
    num /= 16;
    num2 /= 16;
    n = 0;
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_NPC_EDGE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented GetEntityEdgeTiles overflow Collision.cs 2782");
        }
        g_npc_edge_pts[n].kind = TR_CK_KIND_POINT;
        g_npc_edge_pts[n].n = 0;
        g_npc_edge_pts[n].u.point.x = i;
        g_npc_edge_pts[n].u.point.y = num2;
        n++;
        g_npc_edge_pts[n].kind = TR_CK_KIND_POINT;
        g_npc_edge_pts[n].n = 0;
        g_npc_edge_pts[n].u.point.x = i;
        g_npc_edge_pts[n].u.point.y = num2 + num6;
        n++;
    }
    list = conveyor_list(sim);
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Collision._cacheForConveyorBelts");
    }
    list->n = n;
    list->u.seq.items = g_npc_edge_pts;
    sim->world.collision_cache_for_conveyor_belts = n;

    w = &sim->ck->world;
    for (i = 0; i < n; i++) {
        int32_t tx = g_npc_edge_pts[i].u.point.x;
        int32_t ty = g_npc_edge_pts[i].u.point.y;
        size_t id;
        uint16_t type;
        if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
            continue;
        id = tr_tile_id(w, tx, ty);
        if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            continue;
        if ((w->state[id].bits & TR_STATE_ACTUATED) != 0)
            continue;
        type = w->tile_type[id];
        if (tr_tile_sets_conveyor_direction((int32_t)type) != 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented StepConveyorBelt NPC.cs 75502");
        }
    }
    return TR_TICK_OK;
}

/* Collision_MoveSnailOnSlopes. NPC.cs 75591-75607. */
static int move_snail_on_slopes(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                tr_collision_ctx_t *ctx, float gravity)
{
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec4_t vector;

    pos.x = npc->position.x;
    pos.y = npc->position.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    vector = tr_collision_slope_collision(ctx, pos, vel, npc->width, npc->height,
                                          gravity, 0);
    if (npc->position.x != vector.x || npc->position.y != vector.y) {
        if (npc->ai[2] == 0.0f && npc->velocity.y > 0.0f
            && ((npc->direction < 0 && npc->rotation == 1.57f
                 && npc->sprite_direction == 1)
                || (npc->direction > 0 && npc->rotation == 4.71f
                    && npc->sprite_direction == -1)))
            npc->direction *= -npc->direction;
        npc->ai[2] = 2.0f;
        npc->direction_y = 1;
        npc->rotation = 0.0f;
    }
    npc->position.x = vector.x;
    npc->position.y = vector.y;
    npc->velocity.x = vector.z;
    npc->velocity.y = vector.w;
    (void)sim;
    return TR_TICK_OK;
}

int tr_npc_update_collision(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float gravity)
{
    tr_collision_ctx_t ctx;
    int lava = 0;
    int fall;
    int rc;
    tr_vec2_t cpos;
    tr_vec2_t vel;
    tr_vec2_t old_dry;
    int32_t cwidth;
    int32_t cheight;

    if (!sim || !npc || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "collision has no sim");

    fill_ctx(sim, &ctx);
    walk_down_slope(sim, npc, gravity);
    rc = lava_collision(sim, npc, &ctx, &lava);
    if (rc != TR_TICK_OK) return rc;
    rc = water_collision(sim, npc, &ctx, lava);
    if (rc != TR_TICK_OK) return rc;
    if (!npc->wet) {
        npc->lava_wet = 0;
        npc->honey_wet = 0;
        npc->shimmer_wet = 0;
    }
    if (npc->wet_count > 0)
        npc->wet_count = (uint8_t)(npc->wet_count - 1u);

    fall = decide_fall_through(sim, npc);
    npc->old_velocity = npc->velocity;
    npc->collide_x = 0;
    npc->collide_y = 0;
    /* FishTransformationDuringRain. NPC.cs 75747-75788. Transform stays
     * fail-closed; the no-op paths (type 55 dry while not raining) continue. */
    if (sim->world.net_mode != 1) {
        if (npc->type == 230 && npc->wet)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FishTransformationDuringRain Transform 55 NPC.cs 75752");
        if (npc->type == 55 && !npc->wet && sim->world.raining)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FishTransformationDuringRain Transform 230 NPC.cs 75762");
        if (npc->type == 593 && npc->wet)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FishTransformationDuringRain Transform 592 NPC.cs 75770");
        if (npc->type == 592 && !npc->wet && sim->world.raining)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FishTransformationDuringRain Transform 593 NPC.cs 75780");
    }
    cpos.x = npc->position.x;
    cpos.y = npc->position.y;
    cwidth = npc->width;
    cheight = npc->height;
    old_dry.x = npc->velocity.x;
    old_dry.y = npc->velocity.y;
    vel.x = npc->velocity.x;
    vel.y = npc->velocity.y;
    if (npc->type == 72) {
        /* Collision_MoveBlazingWheel. NPC.cs 75651-75659. */
        tr_vec2_t box;
        int32_t num = 12;
        int32_t num2 = 12;
        box.x = npc->position.x + (float)(npc->width / 2);
        box.y = npc->position.y + (float)(npc->height / 2);
        box.x -= (float)(num / 2);
        box.y -= (float)(num2 / 2);
        vel = tr_collision_no_slope_collision(&ctx, box, vel, num, num2, 1, 1);
    } else if (npc->type >= 542 && npc->type <= 545) {
        /* Collision_MoveSandshark. NPC.cs 75614-75618. */
        if (!sim->world.remix_world)
            vel = tr_collision_advanced_tile_collision(&ctx, cpos, vel, cwidth,
                                                       cheight, fall, fall, 1,
                tr_tile_sets_for_advanced_collision_for_sandshark);
    } else {
        /* Collision_MoveNormal. NPC.cs 75609-75612. */
        vel = tr_collision_tile_collision(&ctx, cpos, vel, cwidth, cheight, fall, fall, 1);
    }
    npc->velocity.x = vel.x;
    npc->velocity.y = vel.y;
    /* Collision_MoveStardustCell. NPC.cs 75639-75649. */
    if (npc->type == 405 || npc->type == 406) {
        if (npc->velocity.x != npc->old_velocity.x
            || npc->velocity.y != npc->old_velocity.y) {
            if (npc->velocity.x != 0.0f && npc->velocity.x != npc->old_velocity.x)
                npc->velocity.x = (0.0f - npc->old_velocity.x) * 0.8f;
            if (npc->velocity.y != 0.0f && npc->velocity.y != npc->old_velocity.y)
                npc->velocity.y = (0.0f - npc->old_velocity.y) * 0.8f;
        }
    }
    if (npc->wet) {
        float slow;
        if (npc->shimmer_wet)
            slow = npc->shimmer_movement_speed;
        else if (npc->honey_wet)
            slow = npc->honey_movement_speed;
        else if (npc->lava_wet)
            slow = npc->lava_movement_speed;
        else
            slow = npc->water_movement_speed;
        move_while_wet(npc, &ctx, old_dry, slow);
    } else {
        move_while_dry(npc, &ctx);
    }
    if (npc->ai_style == 67) {
        rc = move_snail_on_slopes(sim, npc, &ctx, gravity);
        if (rc != TR_TICK_OK) return rc;
        return TR_TICK_OK;
    }
    if (npc->type == 72 || npc->type == 247 || npc->type == 248
        || (npc->type >= 542 && npc->type <= 545)
        || (tr_npc_sets_belongs_to_invasion_old_ones_army(npc->type) && npc->no_gravity)) {
        return TR_TICK_OK;
    }
    rc = move_slopes_and_stair(sim, npc, &ctx, fall, gravity);
    if (rc != TR_TICK_OK) return rc;
    if (npc->town_npc) {
        rc = step_conveyor_belt(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}
