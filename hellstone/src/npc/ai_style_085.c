/* Exact port of the inline aiStyle 85 body (star cells and similar).
 * Oracle: NPC.cs 28523-28759. Census ai_styles.json style=85.
 * Fixtures reach types 405 (Star Cell), 421 (Nebula Floater), and 467
 * (Deadly Sphere). Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"

#include <math.h>
#include <string.h>

static const int32_t k_style85_types[] = {
    405, 421, 467
};

int tr_npc_style85_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style85_types) / sizeof(k_style85_types[0]); i++) {
        if (k_style85_types[i] == type)
            return 1;
    }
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
    return (float)sqrt((double)(x * x + y * y));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize: num = 1f / Length(); X *= num; Y *= num. */
    float inv = 1.0f / vec2_len(x, y);
    *out_x = x * inv;
    *out_y = y * inv;
}

static int style85_can_hit(tr_tick_sim_t *sim,
                           float x1, float y1, int32_t w1, int32_t h1,
                           float x2, float y2, int32_t w2, int32_t h2)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq, x1, y1, w1, h1, x2, y2, w2, h2);
}

static int style85_solid(tr_tick_sim_t *sim, float x, float y,
                         int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_solid(sim, &ctx);
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

/* NPC.cs 28725-28736 and 28745-28756. */
static void style85_separate_same_type(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t i;
    int32_t cap;

    cap = 200;
    if (cap > TR_TICK_SIM_NPC_CAP)
        cap = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < cap; i++) {
        tr_tick_npc_t *other;
        if (i == npc->who_am_i)
            continue;
        if (i >= sim->npc_count)
            continue;
        other = &sim->npcs[i];
        if (!other->active || other->type != npc->type)
            continue;
        if (fabsf(npc->position.x - other->position.x)
            + fabsf(npc->position.y - other->position.y) < (float)npc->width) {
            if (npc->position.x < other->position.x)
                npc->velocity.x -= 0.05f;
            else
                npc->velocity.x += 0.05f;
            if (npc->position.y < other->position.y)
                npc->velocity.y -= 0.05f;
            else
                npc->velocity.y += 0.05f;
        }
    }
}

int tr_npc_ai_style_085(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_085 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_085 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style85_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=85 NPC.cs 28523",
                                (int)type);

    /* NPC.cs 28525. */
    npc->no_tile_collide = 0;
    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    if (npc->ai[0] == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_085 target NPC.cs 28528");
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        if (style85_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1)) {
            npc->ai[0] = 1.0f;
        } else {
            float vx = pl_cx - npc_cx;
            float vy = pl_cy - npc_cy;
            float num1353;
            /* NPC.cs 28533. height / 4 is integer division. */
            vy -= (float)(pl->height / 4);
            num1353 = vec2_len(vx, vy);
            if (num1353 > 800.0f) {
                npc->ai[0] = 2.0f;
            } else {
                float center31_x = pl_cx;
                float center31_y = npc_cy;
                float v246x = center31_x - npc_cx;
                float v246y = center31_y - npc_cy;
                float len246 = vec2_len(v246x, v246y);
                if (len246 > 8.0f
                    && style85_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                       center31_x, center31_y, 1, 1)) {
                    npc->ai[0] = 3.0f;
                    npc->ai[1] = center31_x;
                    npc->ai[2] = center31_y;
                    {
                        float center32_x = npc_cx;
                        float center32_y = pl_cy;
                        if (len246 > 8.0f
                            && style85_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                               center32_x, center32_y, 1, 1)
                            && style85_can_hit(sim, center32_x, center32_y, 1, 1,
                                               pl->position.x, pl->position.y,
                                               1, 1)) {
                            npc->ai[0] = 3.0f;
                            npc->ai[1] = center32_x;
                            npc->ai[2] = center32_y;
                        }
                    }
                } else {
                    center31_x = npc_cx;
                    center31_y = pl_cy;
                    if (vec2_len(center31_x - npc_cx, center31_y - npc_cy) > 8.0f
                        && style85_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                           center31_x, center31_y, 1, 1)) {
                        npc->ai[0] = 3.0f;
                        npc->ai[1] = center31_x;
                        npc->ai[2] = center31_y;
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
        }
    } else if (npc->ai[0] == 1.0f) {
        float vx;
        float vy;
        float num1354;
        float num1355;
        int32_t num1356;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_085 target NPC.cs 28577");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc->rotation += (float)npc->direction * 0.3f;
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        if (type == 421) {
            /* Main.player[target].Top. NPC.cs 28579. */
            vx = pl_cx - npc_cx;
            vy = pl->position.y - npc_cy;
        }
        num1354 = vec2_len(vx, vy);
        num1355 = 5.5f;
        if (type == 405)
            num1355 = 8.0f;
        num1355 += num1354 / 100.0f;
        num1356 = 50;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1355;
        vy *= num1355;
        /* Vector2 / float is *= (1f / divider). FNA Vector2.op_Division. */
        {
            float inv = 1.0f / (float)num1356;
            npc->velocity.x = (npc->velocity.x * (float)(num1356 - 1) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (float)(num1356 - 1) + vy) * inv;
        }
        if (!style85_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1)) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
        }
        if (type == 421 && num1354 < 40.0f && pl->active && !pl->dead) {
            int flag83 = 1;
            int32_t i;
            int32_t cap = 200;
            if (cap > TR_TICK_SIM_NPC_CAP)
                cap = TR_TICK_SIM_NPC_CAP;
            for (i = 0; i < cap; i++) {
                tr_tick_npc_t *other;
                if (i >= sim->npc_count)
                    continue;
                other = &sim->npcs[i];
                if (other->active && other->type == type
                    && other->ai[0] == 5.0f && other->target == npc->target) {
                    flag83 = 0;
                    break;
                }
            }
            if (flag83) {
                /* base.Center = player.Top. NPC.cs 28607. */
                npc->position.x = pl_cx - (float)npc->width * 0.5f;
                npc->position.y = pl->position.y - (float)npc->height * 0.5f;
                npc->velocity.x = 0.0f;
                npc->velocity.y = 0.0f;
                npc->ai[0] = 5.0f;
                npc->ai[1] = 0.0f;
                npc->net_update = 1;
            }
        }
    } else if (npc->ai[0] == 2.0f) {
        float vx;
        float vy;
        float num1358;
        float num1359;
        int32_t num1360;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_085 target NPC.cs 28618");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc->rotation = npc->velocity.x * 0.1f;
        npc->no_tile_collide = 1;
        vx = pl_cx - npc_cx;
        vy = pl_cy - npc_cy;
        num1358 = vec2_len(vx, vy);
        num1359 = 3.0f;
        if (type == 405)
            num1359 = 6.0f;
        num1360 = 3;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1359;
        vy *= num1359;
        {
            float inv = 1.0f / (float)num1360;
            npc->velocity.x = (npc->velocity.x * (float)(num1360 - 1) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (float)(num1360 - 1) + vy) * inv;
        }
        if (num1358 < 600.0f
            && !style85_solid(sim, npc->position.x, npc->position.y,
                              npc->width, npc->height))
            npc->ai[0] = 0.0f;
    } else if (npc->ai[0] == 3.0f) {
        float vx;
        float vy;
        float num1361;
        float num1362;
        float num1363;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_085 target NPC.cs 28649");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc->rotation = npc->velocity.x * 0.1f;
        vx = npc->ai[1] - npc_cx;
        vy = npc->ai[2] - npc_cy;
        num1361 = vec2_len(vx, vy);
        num1362 = 2.0f;
        if (type == 405)
            num1362 = 3.0f;
        num1363 = 3.0f;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1362;
        vy *= num1362;
        {
            float inv = 1.0f / num1363;
            npc->velocity.x = (npc->velocity.x * (num1363 - 1.0f) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (num1363 - 1.0f) + vy) * inv;
        }
        if (npc->collide_x || npc->collide_y) {
            npc->ai[0] = 4.0f;
            npc->ai[1] = 0.0f;
        }
        if (num1361 < num1362 || num1361 > 800.0f
            || style85_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1))
            npc->ai[0] = 0.0f;
    } else if (npc->ai[0] == 4.0f) {
        float vx;
        float vy;
        float num1364;
        float num1365;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_085 target NPC.cs 28662");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc->rotation = npc->velocity.x * 0.1f;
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
        num1364 = 2.0f;
        if (type == 405)
            num1364 = 3.0f;
        num1365 = 20.0f;
        vx = npc->velocity.x;
        vy = npc->velocity.y;
        vec2_normalize(vx, vy, &vx, &vy);
        vx *= num1364;
        vy *= num1364;
        {
            float inv = 1.0f / num1365;
            npc->velocity.x = (npc->velocity.x * (num1365 - 1.0f) + vx) * inv;
            npc->velocity.y = (npc->velocity.y * (num1365 - 1.0f) + vy) * inv;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] > 180.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
        }
        if (style85_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1))
            npc->ai[0] = 0.0f;
        npc->local_ai[0] += 1.0f;
        if (npc->local_ai[0] >= 5.0f
            && !style85_solid(sim, npc->position.x - 10.0f,
                              npc->position.y - 10.0f,
                              npc->width + 20, npc->height + 20)) {
            float center33_x;
            float center33_y;
            npc->local_ai[0] = 0.0f;
            center33_x = pl_cx;
            center33_y = npc_cy;
            if (style85_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                center33_x, center33_y, 1, 1)
                && style85_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                   center33_x, center33_y, 1, 1)
                && style85_can_hit(sim, pl_cx, pl_cy, 1, 1,
                                   center33_x, center33_y, 1, 1)) {
                npc->ai[0] = 3.0f;
                npc->ai[1] = center33_x;
                npc->ai[2] = center33_y;
            } else {
                center33_x = npc_cx;
                center33_y = pl_cy;
                if (style85_can_hit(sim, npc_cx, npc_cy, 1, 1,
                                    center33_x, center33_y, 1, 1)
                    && style85_can_hit(sim, pl_cx, pl_cy, 1, 1,
                                       center33_x, center33_y, 1, 1)) {
                    npc->ai[0] = 3.0f;
                    npc->ai[1] = center33_x;
                    npc->ai[2] = center33_y;
                }
            }
        }
    } else if (npc->ai[0] == 5.0f) {
        float ax;
        float ay;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_085 target NPC.cs 28708");
        if (!pl->active || pl->dead) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        } else {
            if (pl->grav_dir == 1.0f) {
                ax = entity_center_x(pl->position.x, pl->width);
                ay = pl->position.y;
            } else {
                ax = entity_center_x(pl->position.x, pl->width);
                ay = pl->position.y + (float)pl->height;
            }
            ax += (float)(pl->direction * 4);
            npc->position.x = ax - (float)npc->width * 0.5f;
            npc->position.y = ay - (float)npc->height * 0.5f;
            npc->gfx_off_y = pl->gfx_off_y;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            /* Obstructed. NPC.cs 28718-28719 (critters lane). */
            if (!pl->creative_god_mode) {
                int brc = tr_player_add_buff(sim, pl, 163, 59, 1);
                if (brc != TR_TICK_OK)
                    return brc;
            }
        }
    }

    if (type == 405) {
        npc->rotation = 0.0f;
        style85_separate_same_type(sim, npc);
    } else {
        if (type != 421)
            return TR_TICK_OK;
        npc->hide = (npc->ai[0] == 5.0f) ? 1 : 0;
        npc->rotation = npc->velocity.x * 0.1f;
        style85_separate_same_type(sim, npc);
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style85(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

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
    type = npc->type;
    if (type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 53752");
    }
    count = sim->world.npc_frame_count[type];
    if (type == 405 || type == 406) {
        /* VanillaFindFrame star cells. NPC.cs 53752-53760. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= count)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 421) {
        /* VanillaFindFrame nebula floater. NPC.cs 53634-53643. */
        if (npc->ai[0] == 5.0f)
            npc->frame_counter += 1.0;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 5.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->frame.y / num >= count)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 467) {
        /* VanillaFindFrame deadly sphere. NPC.cs 56910-56937. */
        if (npc->ai[0] == 1.0f || npc->is_a_bestiary_icon_dummy) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                if (npc->frame.y < num * 6) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                } else if (npc->is_a_bestiary_icon_dummy) {
                    npc->frame.y = 0;
                }
            }
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame_counter = 0.0;
            if (npc->frame.y > num * 3)
                npc->frame.y = num * 3;
            if (npc->frame.y > 0) {
                npc->frame.y -= num;
                npc->frame_counter = 0.0;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-85 type NPC.cs 53752");
}
