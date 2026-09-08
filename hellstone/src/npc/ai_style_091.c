/* Exact port of the inline aiStyle 91 body (granite elemental).
 * Oracle: NPC.cs 29942-30103. Census ai_styles.json style=91 type 483.
 * FindFrame: NPC.cs 56986-57013. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style91_types[] = {
    483
};

int tr_npc_style91_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style91_types) / sizeof(k_style91_types[0]); i++) {
        if (k_style91_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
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

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)width * 0.5f;
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)height * 0.5f;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length: Sqrt((double)X * (double)X + (double)Y * (double)Y). */
    return (float)sqrt((double)x * (double)x + (double)y * (double)y);
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize: num = 1f / Length(); X *= num; Y *= num. */
    float inv = 1.0f / vec2_len(x, y);
    *out_x = x * inv;
    *out_y = y * inv;
}

static int style91_can_hit(tr_tick_sim_t *sim,
                           float x1, float y1, int32_t w1, int32_t h1,
                           float x2, float y2, int32_t w2, int32_t h2)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq, x1, y1, w1, h1, x2, y2, w2, h2);
}

static int style91_solid(tr_tick_sim_t *sim, float x, float y,
                         int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_solid(sim, &ctx);
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

int tr_npc_ai_style_091(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_091 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_091 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style91_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=91 NPC.cs 29942",
                                (int)type);

    /* NPC.cs 29944-29946. */
    npc->no_gravity = 1;
    npc->no_tile_collide = 0;
    npc->dont_take_damage = 0;
    /* NPC.cs 29947-29951. Next(6) short-circuits behind justHit / netMode / expert. */
    if (npc->just_hit && sim->world.net_mode != 1 && expert_mode(sim)
        && tr_rng_next_max(&sim->main_rand, 6, 29947u) == 0) {
        npc->net_update = 1;
        npc->ai[0] = -1.0f;
        npc->ai[1] = 0.0f;
    }

    if (npc->ai[0] == -1.0f) {
        /* NPC.cs 29953-29959. Shield / retreat. */
        npc->dont_take_damage = 1;
        npc->no_gravity = 0;
        npc->velocity.x *= 0.98f;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 120.0f)
            npc->ai[0] = npc->ai[1] = npc->ai[2] = npc->ai[3] = 0.0f;
    } else if (npc->ai[0] == 0.0f) {
        /* NPC.cs 29961-30003. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_091 target NPC.cs 29963");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if (style91_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1)) {
            npc->ai[0] = 1.0f;
            return TR_TICK_OK;
        }

        {
            float vx = pl_cx - npc_cx;
            float vy = pl_cy - npc_cy;
            float num1437;
            float center36_x;
            float center36_y;
            float v275x;
            float v275y;
            float len275;

            /* NPC.cs 29968. height / 4 is integer division. */
            vy -= (float)(pl->height / 4);
            num1437 = vec2_len(vx, vy);
            (void)num1437;
            center36_x = pl_cx;
            center36_y = npc_cy;
            v275x = center36_x - npc_cx;
            v275y = center36_y - npc_cy;
            len275 = vec2_len(v275x, v275y);
            if (len275 > 8.0f
                && style91_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                   center36_x, center36_y, 1, 1)) {
                npc->ai[0] = 3.0f;
                npc->ai[1] = center36_x;
                npc->ai[2] = center36_y;
                {
                    float center37_x = npc_cx;
                    float center37_y = pl_cy;
                    if (len275 > 8.0f
                        && style91_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                           center37_x, center37_y, 1, 1)
                        && style91_can_hit(sim, center37_x, center37_y, 1, 1,
                                           pl->position.x, pl->position.y, 1, 1)) {
                        npc->ai[0] = 3.0f;
                        npc->ai[1] = center37_x;
                        npc->ai[2] = center37_y;
                    }
                }
            } else {
                center36_x = npc_cx;
                center36_y = pl_cy;
                if (vec2_len(center36_x - npc_cx, center36_y - npc_cy) > 8.0f
                    && style91_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                       center36_x, center36_y, 1, 1)) {
                    npc->ai[0] = 3.0f;
                    npc->ai[1] = center36_x;
                    npc->ai[2] = center36_y;
                }
            }

            if (npc->ai[0] == 0.0f) {
                float nx;
                float ny;
                npc->local_ai[0] = 0.0f;
                vec2_normalize(vx, vy, &nx, &ny);
                nx *= 0.5f;
                ny *= 0.5f;
                npc->velocity.x += nx;
                npc->velocity.y += ny;
                npc->ai[0] = 4.0f;
                npc->ai[1] = 0.0f;
            }
        }
    } else if (npc->ai[0] == 1.0f) {
        float vx;
        float vy;
        float num1438;
        float num1439;
        int32_t num1440;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_091 target NPC.cs 30006");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        num1438 = vec2_len(vx, vy);
        num1439 = 2.0f;
        num1439 += num1438 / 200.0f;
        num1440 = 50;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1439;
        vy *= num1439;
        {
            float inv = 1.0f / (float)num1440;
            npc->velocity.x = (npc->velocity.x * (float)(num1440 - 1) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (float)(num1440 - 1) + vy) * inv;
        }
        if (!style91_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
        }
    } else if (npc->ai[0] == 2.0f) {
        float vx;
        float vy;
        float num1441;
        float num1442;
        int32_t num1443;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_091 target NPC.cs 30021");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc->no_tile_collide = 1;
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        num1441 = vec2_len(vx, vy);
        num1442 = 2.0f;
        num1443 = 4;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1442;
        vy *= num1442;
        {
            float inv = 1.0f / (float)num1443;
            npc->velocity.x = (npc->velocity.x * (float)(num1443 - 1) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (float)(num1443 - 1) + vy) * inv;
        }
        if (num1441 < 600.0f
            && !style91_solid(sim, npc->position.x, npc->position.y,
                              npc->width, npc->height))
            npc->ai[0] = 0.0f;
    } else if (npc->ai[0] == 3.0f) {
        float vx;
        float vy;
        float num1444;
        float num1445;
        float num1446;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_091 target NPC.cs 30031");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        vx = npc->ai[1] - npc_cx;
        vy = npc->ai[2] - npc_cy;
        num1444 = vec2_len(vx, vy);
        num1445 = 1.0f;
        num1446 = 3.0f;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1445;
        vy *= num1445;
        {
            float inv = 1.0f / num1446;
            npc->velocity.x = (npc->velocity.x * (num1446 - 1.0f) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (num1446 - 1.0f) + vy) * inv;
        }
        if (npc->collide_x || npc->collide_y) {
            npc->ai[0] = 4.0f;
            npc->ai[1] = 0.0f;
        }
        if (num1444 < num1445 || num1444 > 800.0f
            || style91_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1))
            npc->ai[0] = 0.0f;
    } else {
        float vx;
        float vy;
        float num1447;
        float num1448;
        if (npc->ai[0] != 4.0f)
            return TR_TICK_OK;

        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_091 target NPC.cs 30060");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if (npc->collide_x)
            npc->velocity.x *= -0.8f;
        if (npc->collide_y)
            npc->velocity.y *= -0.8f;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            vx = pl_cx - npc_cx;
            vy = pl_cy - npc_cy;
            vy -= (float)(pl->height / 4);
            vec2_normalize(vx, vy, &vx, &vy);
            npc->velocity.x = vx * 0.1f;
            npc->velocity.y = vy * 0.1f;
        }
        num1447 = 1.5f;
        num1448 = 20.0f;
        vx = npc->velocity.x;
        vy = npc->velocity.y;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1447;
        vy *= num1447;
        {
            float inv = 1.0f / num1448;
            npc->velocity.x = (npc->velocity.x * (num1448 - 1.0f) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (num1448 - 1.0f) + vy) * inv;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] > 180.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
        }
        if (style91_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1))
            npc->ai[0] = 0.0f;
        npc->local_ai[0] += 1.0f;
        if (!(npc->local_ai[0] >= 5.0f)
            || style91_solid(sim, npc->position.x - 10.0f,
                             npc->position.y - 10.0f,
                             npc->width + 20, npc->height + 20))
            return TR_TICK_OK;

        npc->local_ai[0] = 0.0f;
        {
            float center38_x = pl_cx;
            float center38_y = npc_cy;
            if (style91_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                center38_x, center38_y, 1, 1)
                && style91_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                   center38_x, center38_y, 1, 1)
                && style91_can_hit(sim, pl_cx, pl_cy, 1, 1,
                                   center38_x, center38_y, 1, 1)) {
                npc->ai[0] = 3.0f;
                npc->ai[1] = center38_x;
                npc->ai[2] = center38_y;
                return TR_TICK_OK;
            }
            center38_x = npc_cx;
            center38_y = pl_cy;
            if (style91_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                center38_x, center38_y, 1, 1)
                && style91_can_hit(sim, pl_cx, pl_cy, 1, 1,
                                   center38_x, center38_y, 1, 1)) {
                npc->ai[0] = 3.0f;
                npc->ai[1] = center38_x;
                npc->ai[2] = center38_y;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style91(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (npc->type != 483) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-91 type NPC.cs 56986");
    }
    /* VanillaFindFrame granite elemental. NPC.cs 56986-57013. */
    if (npc->ai[0] == -1.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 21)
            npc->frame.y = num * 21;
        else if (npc->frame.y < num * 13)
            npc->frame.y = num * 13;
        npc->rotation += npc->velocity.x * 0.2f;
    } else {
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 11)
            npc->frame.y = 0;
        npc->rotation = npc->velocity.x * 0.1f;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
