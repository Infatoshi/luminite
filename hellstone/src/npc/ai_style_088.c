/* Exact port of the inline aiStyle 88 body (Mothron).
 * Oracle: NPC.cs 29271-29717. Census ai_styles.json style=88 type 477.
 * Egg spawn NewNPC type 478 at NPC.cs 29690 is ported over tr_npc_new.
 * Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style88_types[] = {
    477
};

int tr_npc_style88_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style88_types) / sizeof(k_style88_types[0]); i++) {
        if (k_style88_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int target_invalid(tr_tick_sim_t *sim, int32_t target)
{
    tr_tick_player_t *pl;

    /* target < 0 || player.dead || !player.active. NPC.cs 29284. */
    if (target < 0)
        return 1;
    pl = player_at(sim, target);
    if (!pl)
        return 1;
    if (!pl->active || pl->dead)
        return 1;
    return 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-77. Integer width / 2. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. float mul then double sqrt. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float inv = 1.0f / vec2_len(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    if (x != x)
        return 1;
    if (y != y)
        return 1;
    return 0;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. Vector2.Zero default. */
    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
}

static void vec2_approach(float vx, float vy, float tx, float ty, float num,
                          float *ox, float *oy)
{
    /* (velocity * (num - 1f) + target) / num. FNA / uses 1/num. */
    float scale = num - 1.0f;
    float x = vx * scale + tx;
    float y = vy * scale + ty;
    float factor = 1.0f / num;
    *ox = x * factor;
    *oy = y * factor;
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static void fill_solid(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int style88_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height),
                                1, 1,
                                entity_center_x(pl->position.x, pl->width),
                                entity_center_y(pl->position.y, pl->height),
                                1, 1);
}

static int style88_solid(tr_tick_sim_t *sim, float x, float y,
                         int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_solid(sim, &ctx);
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. Catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return 0;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. NPC.cs 58848-58857. */
    int32_t i;
    int32_t n;
    int32_t c = 0;

    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            c++;
    }
    return c;
}

static void bounce_collide_x(tr_tick_npc_t *npc)
{
    /* NPC.cs 29320-29326 and 29442-29448. */
    npc->velocity.x *= (0.0f - npc->old_velocity.x) * 0.5f;
    if (npc->velocity.x > 4.0f)
        npc->velocity.x = 4.0f;
    if (npc->velocity.x < -4.0f)
        npc->velocity.x = -4.0f;
}

static void bounce_collide_y(tr_tick_npc_t *npc)
{
    npc->velocity.y *= (0.0f - npc->old_velocity.y) * 0.5f;
    if (npc->velocity.y > 4.0f)
        npc->velocity.y = 4.0f;
    if (npc->velocity.y < -4.0f)
        npc->velocity.y = -4.0f;
}

int tr_npc_ai_style_088(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t num1399 = 7;
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_088 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_088 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style88_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=88 NPC.cs 29271",
                                (int)type);

    /* NPC.cs 29273-29277. NormalMode KnockbackToEnemiesMultiplier is 1. */
    npc->no_tile_collide = 0;
    npc->no_gravity = 1;
    npc->knock_back_resist = 0.2f * 1.0f;
    npc->damage = npc->def_damage;

    if (!sim->world.eclipse && sim->world.net_mode != 1) {
        /* NPC.cs 29278-29282. */
        if (npc->ai[0] != -1.0f)
            npc->net_update = 1;
        npc->ai[0] = -1.0f;
    } else if (target_invalid(sim, npc->target)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29286");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if (sim->world.net_mode != 1
            && (pl->dead || vec2_len(pl_cx - npc_cx, pl_cy - npc_cy) > 3000.0f)) {
            if (npc->ai[0] != -1.0f)
                npc->net_update = 1;
            npc->ai[0] = -1.0f;
        }
    } else {
        float dx;
        float dy;

        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29295");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        dx = pl_cx - npc_cx;
        dy = pl_cy - npc_cy;
        if (sim->world.net_mode != 1 && npc->ai[0] > 1.0f
            && vec2_len(dx, dy) > 1000.0f) {
            if (npc->ai[0] != 1.0f)
                npc->net_update = 1;
            npc->ai[0] = 1.0f;
        }
    }

    if (npc->ai[0] == -1.0f) {
        /* NPC.cs 29304-29308. vector260 = (0, -8). */
        vec2_approach(npc->velocity.x, npc->velocity.y, 0.0f, -8.0f, 10.0f,
                      &npc->velocity.x, &npc->velocity.y);
        npc->no_tile_collide = 1;
        npc->dont_take_damage = 1;
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 0.0f) {
        float vx;
        float vy;
        float len;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29312");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        /* NPC.cs 29312-29318. */
        if (npc_cx < pl_cx - 2.0f)
            npc->direction = 1;
        if (npc_cx > pl_cx + 2.0f)
            npc->direction = -1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 9.0f + npc->velocity.x * 0.1f) / 10.0f;
        if (npc->collide_x)
            bounce_collide_x(npc);
        if (npc->collide_y)
            bounce_collide_y(npc);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        vy -= 200.0f;
        len = vec2_len(vx, vy);
        if (len > 800.0f) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        } else if (vec2_len(vx, vy) > 80.0f) {
            float num1400 = 6.0f;
            float num1401 = 30.0f;
            vec2_normalize(vx, vy, &vx, &vy);
            vx *= num1400;
            vy *= num1400;
            vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1401,
                          &npc->velocity.x, &npc->velocity.y);
        } else if (vec2_len(npc->velocity.x, npc->velocity.y) > 2.0f) {
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
        } else if (vec2_len(npc->velocity.x, npc->velocity.y) < 1.0f) {
            npc->velocity.x *= 1.05f;
            npc->velocity.y *= 1.05f;
        }
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        npc->ai[1] += 1.0f;
        if (npc->just_hit)
            npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 10, 30, 29366u);
        if (!(npc->ai[1] >= 180.0f))
            return TR_TICK_OK;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
        /* NPC.cs 29375-29391. Next(3) until a branch sticks. */
        while (npc->ai[0] == 0.0f) {
            int32_t num1402 = tr_rng_next_max(&sim->main_rand, 3, 29376u);
            if (num1402 == 0 && style88_can_hit_centers(sim, npc, pl)) {
                npc->ai[0] = 2.0f;
                continue;
            }
            if (num1402 == 1) {
                npc->ai[0] = 3.0f;
            } else if (num1402 == 2) {
                if (count_npcs(sim, 478) + count_npcs(sim, 479) < num1399)
                    npc->ai[0] = 4.0f;
            }
        }
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 1.0f) {
        float vx;
        float vy;
        float num1403;
        float num1404 = 25.0f;

        /* NPC.cs 29393-29421. */
        npc->collide_x = 0;
        npc->collide_y = 0;
        npc->no_tile_collide = 1;
        npc->knock_back_resist = 0.0f;
        if (target_invalid(sim, npc->target)) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 9.0f + npc->velocity.x * 0.08f) / 10.0f;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29408");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        if (sim->world.net_mode != 1 && vec2_len(vx, vy) < 300.0f
            && !style88_solid(sim, npc->position.x, npc->position.y,
                              npc->width, npc->height)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        num1403 = 7.0f + vec2_len(vx, vy) / 100.0f;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1403;
        vy *= num1403;
        vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1404,
                      &npc->velocity.x, &npc->velocity.y);
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 2.0f) {
        float vx;
        float vy;
        float num1405;
        float num1406 = 20.0f;

        /* NPC.cs 29423-29480. */
        npc->damage = (int32_t)((double)npc->def_damage * 0.5);
        npc->knock_back_resist = 0.0f;
        if (target_invalid(sim, npc->target)) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29435");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if (pl_cx - 10.0f < npc_cx)
            npc->direction = -1;
        else if (pl_cx + 10.0f > npc_cx)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 4.0f + npc->velocity.x * 0.1f) / 5.0f;
        if (npc->collide_x)
            bounce_collide_x(npc);
        if (npc->collide_y)
            bounce_collide_y(npc);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        vy -= 20.0f;
        npc->ai[2] += 1.0f / 45.0f;
        if (expert_mode(sim))
            npc->ai[2] += 1.0f / 60.0f;
        num1405 = 4.0f + npc->ai[2] + vec2_len(vx, vy) / 120.0f;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1405;
        vy *= num1405;
        vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1406,
                      &npc->velocity.x, &npc->velocity.y);
        if (sim->world.net_mode != 1) {
            npc->ai[1] += 1.0f;
            if (npc->ai[1] > 240.0f || !style88_can_hit_centers(sim, npc, pl)) {
                npc->ai[0] = 0.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
        }
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 3.0f) {
        float vx;
        float vy;
        float num1407;
        float num1408 = 4.0f;

        /* NPC.cs 29482-29510. Swoop wind-up. */
        npc->knock_back_resist = 0.0f;
        npc->no_tile_collide = 1;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 4.0f + npc->velocity.x * 0.07f) / 5.0f;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29492");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        vy -= 12.0f;
        if (npc_cx > pl_cx)
            vx += 400.0f;
        else
            vx -= 400.0f;
        if (sim->world.net_mode != 1
            && fabsf(npc_cx - pl_cx) > 350.0f
            && fabsf(npc_cy - pl_cy) < 20.0f) {
            npc->ai[0] = 3.1f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        npc->ai[1] += 1.0f / 30.0f;
        num1407 = 8.0f + npc->ai[1];
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1407;
        vy *= num1407;
        vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1408,
                      &npc->velocity.x, &npc->velocity.y);
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 3.1f) {
        float vx;
        float vy;
        float num1409 = 16.0f;
        float num1410 = 8.0f;

        /* NPC.cs 29512-29541. First swoop tick lives here when ai[1] > 10. */
        npc->knock_back_resist = 0.0f;
        npc->no_tile_collide = 1;
        npc->rotation = (npc->rotation * 4.0f + npc->velocity.x * 0.07f) / 5.0f;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29516");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        vy -= 12.0f;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1409;
        vy *= num1409;
        vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1410,
                      &npc->velocity.x, &npc->velocity.y);
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->ai[1] += 1.0f;
        if (sim->world.net_mode != 1 && npc->ai[1] > 10.0f) {
            npc->velocity.x = vx;
            npc->velocity.y = vy;
            if (npc->velocity.x < 0.0f)
                npc->direction = -1;
            else
                npc->direction = 1;
            npc->ai[0] = 3.2f;
            npc->ai[1] = 0.0f;
            npc->ai[1] = (float)npc->direction;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 3.2f) {
        /* NPC.cs 29543-29568. Dash. */
        npc->damage = (int32_t)((double)npc->def_damage * 1.3);
        npc->collide_x = 0;
        npc->collide_y = 0;
        npc->knock_back_resist = 0.0f;
        npc->no_tile_collide = 1;
        npc->ai[2] += 1.0f / 30.0f;
        npc->velocity.x = (16.0f + npc->ai[2]) * npc->ai[1];
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29551");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if ((npc->ai[1] > 0.0f && npc_cx > pl_cx + 260.0f)
            || (npc->ai[1] < 0.0f && npc_cx < pl_cx - 260.0f)) {
            if (sim->world.net_mode != 1
                && !style88_solid(sim, npc->position.x, npc->position.y,
                                  npc->width, npc->height)) {
                npc->ai[0] = 0.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            } else if (sim->world.net_mode != 1
                       && fabsf(npc_cx - pl_cx) > 800.0f) {
                npc->ai[0] = 1.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
        }
        npc->rotation = (npc->rotation * 4.0f + npc->velocity.x * 0.07f) / 5.0f;
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 4.0f) {
        int flag84;
        int32_t num1411;

        /* NPC.cs 29570-29633. Egg-site search. */
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        flag84 = ((double)(npc_cy / 16.0f) < sim->world.world_surface) ? 1 : 0;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_088 target NPC.cs 29572");
        if (sim->world.net_mode != 1) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            pl_cx = entity_center_x(pl->position.x, pl->width);
            pl_cy = entity_center_y(pl->position.y, pl->height);
            for (num1411 = 0; num1411 < 1000; num1411++) {
                int32_t num1412 = tr_f32_to_i32(pl_cx) / 16;
                int32_t num1413 = tr_f32_to_i32(pl_cy) / 16;
                int32_t num1414 = 30 + num1411 / 50;
                int32_t num1415 = 20 + num1411 / 75;
                int32_t num1416;
                int flag85;
                float sx;
                float sy;

                num1412 += tr_rng_next_range(&sim->main_rand, -num1414,
                                             num1414 + 1, 29582u);
                num1413 += tr_rng_next_range(&sim->main_rand, -num1415,
                                             num1415 + 1, 29583u);
                if (worldgen_solid_tile(sim, num1412, num1413))
                    continue;
                flag85 = 0;
                num1416 = 50;
                while (num1416 > 0) {
                    const tr_world_t *w = &sim->ck->world;
                    size_t id;

                    num1416--;
                    if (!tr_worldgen_in_world(num1412, num1413, 5,
                                              sim->world.max_tiles_x,
                                              sim->world.max_tiles_y)) {
                        flag85 = 1;
                        break;
                    }
                    if (!tile_in(w, num1412, num1413)) {
                        flag85 = 1;
                        break;
                    }
                    id = tr_tile_id(w, num1412, num1413);
                    if (tr_worldgen_tile_lava_with_amount(w, id)) {
                        flag85 = 1;
                        break;
                    }
                    if (!tile_in(w, num1412, num1413 - 1)) {
                        flag85 = 1;
                        break;
                    }
                    id = tr_tile_id(w, num1412, num1413 - 1);
                    if (tr_worldgen_tile_lava_with_amount(w, id)) {
                        flag85 = 1;
                        break;
                    }
                    if (worldgen_solid_tile(sim, num1412, num1413)
                        || (flag84 && (double)num1413 > sim->world.world_surface))
                        break;
                    num1413++;
                }
                sx = (float)(num1412 * 16 + 8);
                sy = (float)(num1413 * 16 + 8);
                if (!(num1416 <= 0 || flag85)
                    && vec2_len(sx - pl_cx, sy - pl_cy) < 600.0f) {
                    npc->ai[0] = 4.1f;
                    npc->ai[1] = (float)num1412;
                    npc->ai[2] = (float)num1413;
                    break;
                }
            }
        }
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 4.1f) {
        int32_t num1417;
        int32_t num1418;
        float vx;
        float vy;
        float num1419;
        float num1420 = 10.0f;

        /* NPC.cs 29635-29666. Fly to egg site. */
        if (npc->velocity.x < -2.0f)
            npc->direction = -1;
        else if (npc->velocity.x > 2.0f)
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        npc->rotation = (npc->rotation * 9.0f + npc->velocity.x * 0.1f) / 10.0f;
        npc->no_tile_collide = 1;
        num1417 = tr_f32_to_i32(npc->ai[1]);
        num1418 = tr_f32_to_i32(npc->ai[2]);
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        vx = (float)(num1417 * 16 + 8) - npc_cx;
        vy = (float)(num1418 * 16 - 20) - npc_cy;
        num1419 = 6.0f + vec2_len(vx, vy) / 150.0f;
        if (num1419 > 10.0f)
            num1419 = 10.0f;
        if (vec2_len(vx, vy) < 10.0f) {
            npc->ai[0] = 4.2f;
            npc->net_update = 1;
        }
        vec2_safe_normalize(vx, vy, 0.0f, 0.0f, &vx, &vy);
        vx *= num1419;
        vy *= num1419;
        vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1420,
                      &npc->velocity.x, &npc->velocity.y);
        if (vec2_len(npc->velocity.x, npc->velocity.y) > num1419) {
            vec2_normalize(npc->velocity.x, npc->velocity.y,
                           &npc->velocity.x, &npc->velocity.y);
            npc->velocity.x *= num1419;
            npc->velocity.y *= num1419;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[0] != 4.2f)
        return TR_TICK_OK;

    {
        int32_t num1421;
        int32_t num1422;
        float vx;
        float vy;
        float num1423 = 4.0f;
        float num1424 = 2.0f;

        /* NPC.cs 29668-29715. Egg-laying hover. NewNPC is fail-closed. */
        npc->rotation = (npc->rotation * 9.0f + npc->velocity.x * 0.1f) / 10.0f;
        npc->knock_back_resist = 0.0f;
        npc->no_tile_collide = 1;
        num1421 = tr_f32_to_i32(npc->ai[1]);
        num1422 = tr_f32_to_i32(npc->ai[2]);
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        vx = (float)(num1421 * 16 + 8) - npc_cx;
        vy = (float)(num1422 * 16 - 20) - npc_cy;
        if (sim->world.net_mode != 1 && vec2_len(vx, vy) < 4.0f) {
            int32_t num1425 = 70;
            if (expert_mode(sim))
                num1425 = (int32_t)((double)num1425 * 0.75);
            npc->ai[3] += 1.0f;
            if (npc->ai[3] == (float)num1425) {
                /* NPC.NewNPC(spawnSource, x, y, 478, whoAmI): Start =
                 * whoAmI, Target defaults to 255. NPC.cs 29690. */
                int32_t egg_slot = -1;
                rc = tr_npc_new(sim, num1421 * 16 + 8, num1422 * 16, 478,
                                npc->who_am_i, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                                &egg_slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (egg_slot < 0 || egg_slot >= TR_TICK_SIM_NPC_CAP)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_88 NewNPC 478 slot %d NPC.cs 29690",
                                            (int)egg_slot);
                /* Main.npc[num1426].netUpdate = true. NPC.cs 29691. */
                sim->npcs[egg_slot].net_update = 1;
            }
            if (npc->ai[3] == (float)(num1425 * 2)) {
                npc->ai[0] = 0.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
                if (count_npcs(sim, 478) + count_npcs(sim, 479) < num1399
                    && tr_rng_next_max(&sim->main_rand, 3, 29699u) != 0)
                    npc->ai[0] = 4.0f;
                else if (style88_solid(sim, npc->position.x, npc->position.y,
                                       npc->width, npc->height))
                    npc->ai[0] = 1.0f;
            }
        }
        if (vec2_len(vx, vy) > num1423) {
            vec2_normalize(vx, vy, &vx, &vy);
            vx *= num1423;
            vy *= num1423;
        }
        vec2_approach(npc->velocity.x, npc->velocity.y, vx, vy, num1424,
                      &npc->velocity.x, &npc->velocity.y);
        if (vec2_len(npc->velocity.x, npc->velocity.y) > num1423) {
            vec2_normalize(npc->velocity.x, npc->velocity.y,
                           &npc->velocity.x, &npc->velocity.y);
            npc->velocity.x *= num1423;
            npc->velocity.y *= num1423;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style88(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style88_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-88 type NPC.cs 54208");
    }
    /* VanillaFindFrame type 477. NPC.cs 54208-54217. */
    npc->frame_counter += (double)(vec2_len(npc->velocity.x, npc->velocity.y) / 4.0f);
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
    }
    if (npc->frame.y / num > 5)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
