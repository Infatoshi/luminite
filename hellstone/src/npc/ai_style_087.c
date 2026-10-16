/* Exact port of the inline aiStyle 87 body (biome mimics).
 * Oracle: NPC.cs 28974-29271. Census types 473, 474, 475, 476.
 * FindFrame: VanillaFindFrame cases 473-476 at NPC.cs 54080-54207.
 * Unknown types fail closed. Dust/sound/presentation is culled under
 * Main.dedServ. */

#include "terraria/npc/npc_ai.h"

#include "terraria/item/item.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style87_types[] = {
    473, 474, 475, 476
};

int tr_npc_style87_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style87_types) / sizeof(k_style87_types[0]); i++) {
        if (k_style87_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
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
    /* Entity.Center. Entity.cs 75-78. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static void vec2_scale_add_div(tr_tick_npc_t *npc, float vx, float vy,
                               float mul, float div)
{
    /* velocity = (velocity * mul + vec) / div. FNA * + / Vector2.cs. */
    float tx = npc->velocity.x * mul;
    float ty = npc->velocity.y * mul;
    float factor;
    tx += vx;
    ty += vy;
    factor = 1.0f / div;
    npc->velocity.x = tx * factor;
    npc->velocity.y = ty * factor;
}

static int style87_can_hit(tr_tick_sim_t *sim,
                           float x1, float y1, int32_t w1, int32_t h1,
                           float x2, float y2, int32_t w2, int32_t h2)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq, x1, y1, w1, h1, x2, y2, w2, h2);
}

static int style87_solid(tr_tick_sim_t *sim, float x, float y,
                         int32_t width, int32_t height)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_solid(sim, &ctx);
    pos.x = x;
    pos.y = y;
    return tr_collision_solid_collision(&ctx, pos, width, height);
}

/* ItemID.Sets.ItemsForStuffCannon. ItemID.cs 178-229. */
static const int32_t k_items_for_stuff_cannon[50] = {
    2, 3, 61, 836, 409, 593, 664, 169, 370, 1246,
    408, 3271, 3277, 3339, 3276, 3272, 3274, 3275, 3338, 176,
    172, 424, 1103, 3087, 3066, 9, 2503, 2504, 619, 911,
    621, 620, 1727, 276, 4564, 751, 1124, 1125, 824, 129,
    131, 607, 594, 883, 414, 413, 609, 4050, 192, 412
};

static int stuff_cannon_shoot_item(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                   int32_t item_id)
{
    /* AI_87_BigMimic_ShootItem. NPC.cs 33037-33070. */
    tr_tick_player_t *pl;
    tr_tick_item_t *it;
    int32_t slot = 0;
    int rc;
    float num2;
    float num3;
    float num4;
    float num5;

    /* Item.NewItem(GetItemSource_Loot(), (int)position.X, (int)position.Y,
     * width, height, itemID, 1, noBroadcast: false, -1, noGrabDelay: true).
     * NPC.cs 33038. */
    rc = tr_item_new_item(sim, tr_f32_to_i32(npc->position.x),
                          tr_f32_to_i32(npc->position.y), npc->width,
                          npc->height, item_id, 1, -1, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    num2 = (float)tr_rng_next_range(&sim->main_rand, 10, 26, 33039u);
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_87 ShootItem target NPC.cs 33041");
    /* vector is the npc centre, vector2 the player centre - (0, 120).
     * NPC.cs 33040-33043. */
    num3 = (pl->position.x + (float)(pl->width / 2))
        - (npc->position.x + (float)npc->width * 0.5f);
    num4 = (pl->position.y + (float)(pl->height / 2) - 120.0f)
        - (npc->position.y + (float)npc->height * 0.5f);
    num3 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 33044u) * 0.1f;
    num4 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 33045u) * 0.1f;
    num5 = (float)sqrt((double)(num3 * num3 + num4 * num4));
    num5 = num2 / num5;
    num3 *= num5;
    num4 *= num5;
    num3 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 33050u) * 0.1f;
    num4 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 33051u) * 0.1f;
    /* Main.item[num] is the transient slot 400 on a cache merge. */
    if (slot >= 0 && slot < TR_TICK_SIM_ITEM_CAP) {
        it = &sim->items[slot];
        it->velocity.x = num3;
        it->velocity.y = num4;
        it->no_grab_delay = 100;
    }
    return TR_TICK_OK;
}

static int stuff_cannon_burst(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* AI_87_BigMimic_FireStuffCannonBurst. NPC.cs 33027-33035.
     * NetMessage.SendData is netMode != 0 only. */
    int i;
    int rc;

    for (i = 0; i < 10; i++) {
        int32_t pick = tr_rng_next_max(&sim->main_rand, 50, 33031u);
        int32_t item_id;

        if (pick < 0)
            return (int)pick;
        item_id = k_items_for_stuff_cannon[pick];
        rc = stuff_cannon_shoot_item(sim, npc, item_id);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_087(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_087 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_087 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style87_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=87 NPC.cs 28974",
                                (int)type);

    /* NPC.cs 28976. NormalMode KnockbackToEnemiesMultiplier is 1. */
    npc->knock_back_resist = 0.2f * 1.0f;
    npc->dont_take_damage = 0;
    npc->no_tile_collide = 0;
    npc->no_gravity = 0;
    npc->reflects_projectiles = 0;

    /* NPC.cs 28981-28990. */
    if (npc->ai[0] != 7.0f) {
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_087 dead-target NPC.cs 28981");
        if (pl->dead) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_087 retarget NPC.cs 28983");
            if (pl->dead) {
                npc->ai[0] = 7.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
        }
    }

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);

    if (npc->ai[0] == 0.0f) {
        /* Disguised idle. NPC.cs 28992-28999. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_087 idle target NPC.cs 28994");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if (sim->world.net_mode != 1
            && (npc->velocity.x != 0.0f || npc->velocity.y > 100.0f
                || npc->just_hit
                || vec2_len(pl_cx - npc_cx, pl_cy - npc_cy) < 80.0f)) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        /* Wake-up. NPC.cs 29001-29007. */
        npc->ai[1] += 1.0f;
        if (sim->world.net_mode != 1 && npc->ai[1] > 36.0f) {
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 2.0f) {
        /* Hop toward the player. NPC.cs 29009-29079. */
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_087 hop target NPC.cs 29010");
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        if (sim->world.net_mode != 1
            && vec2_len(pl_cx - npc_cx, pl_cy - npc_cy) > 600.0f) {
            npc->ai[0] = 5.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }

        if (npc->velocity.y == 0.0f) {
            float num1396;
            float num1397;
            float num1398;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_087 hop retarget NPC.cs 29020");
            npc->velocity.x *= 0.85f;
            npc->ai[1] += 1.0f;
            num1396 = 15.0f + 30.0f * ((float)npc->life / (float)npc->life_max);
            num1397 = 3.0f + 4.0f * (1.0f - (float)npc->life / (float)npc->life_max);
            num1398 = 4.0f;
            npc_cx = entity_center_x(npc->position.x, npc->width);
            npc_cy = entity_center_y(npc->position.y, npc->height);
            pl_cx = entity_center_x(pl->position.x, pl->width);
            pl_cy = entity_center_y(pl->position.y, pl->height);
            if (!style87_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1))
                num1398 += 2.0f;
            if (sim->world.net_mode != 1 && npc->ai[1] > num1396) {
                npc->ai[3] += 1.0f;
                if (npc->ai[3] >= 3.0f) {
                    npc->ai[3] = 0.0f;
                    num1398 *= 2.0f;
                    num1397 /= 2.0f;
                }
                npc->ai[1] = 0.0f;
                /* NPC.cs 29038-29039. Y then X. */
                npc->velocity.y -= num1398;
                npc->velocity.x = num1397 * (float)npc->direction;
                npc->net_update = 1;
            }
        } else {
            npc->knock_back_resist = 0.0f;
            npc->velocity.x *= 0.99f;
            if (npc->direction < 0 && npc->velocity.x > -1.0f)
                npc->velocity.x = -1.0f;
            if (npc->direction > 0 && npc->velocity.x < 1.0f)
                npc->velocity.x = 1.0f;
        }

        npc->ai[2] += 1.0f;
        if ((double)npc->ai[2] > 210.0 && npc->velocity.y == 0.0f
            && sim->world.net_mode != 1) {
            int32_t roll = tr_rng_next_max(&sim->main_rand, 3, 29055u);
            switch (roll) {
            case 0:
                npc->ai[0] = 3.0f;
                break;
            case 1:
                npc->ai[0] = 4.0f;
                npc->no_tile_collide = 1;
                npc->velocity.y = -8.0f;
                break;
            case 2:
                npc->ai[0] = 6.0f;
                break;
            default:
                npc->ai[0] = 2.0f;
                break;
            }
            if (sim->world.tenth_anniversary_world && type == 476
                && npc->ai[0] == 3.0f) {
                if (tr_rng_next_max(&sim->main_rand, 2, 29072u) == 0)
                    npc->ai[0] = 8.0f;
            }
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 3.0f) {
        /* Closed chest. NPC.cs 29081-29094. */
        npc->velocity.x *= 0.85f;
        npc->dont_take_damage = 1;
        npc->ai[1] += 1.0f;
        if (sim->world.net_mode != 1 && npc->ai[1] >= 180.0f) {
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        /* NPC.cs 29091-29094. */
        if (expert_mode(sim)) {
            rc = tr_npc_reflect_projectiles(sim, npc);
            if (rc != TR_TICK_OK) return rc;
            npc->reflects_projectiles = 1;
        }
    } else if (npc->ai[0] == 4.0f) {
        /* Fly above the player. NPC.cs 29096-29135. */
        float center35_x;
        float center35_y;
        float v256x;
        float v256y;
        npc->no_tile_collide = 1;
        npc->no_gravity = 1;
        npc->knock_back_resist = 0.0f;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_087 fly target NPC.cs 29106");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        center35_x = pl_cx;
        center35_y = pl_cy - 350.0f;
        v256x = center35_x - npc_cx;
        v256y = center35_y - npc_cy;
        if (npc->ai[2] == 1.0f) {
            npc->ai[1] += 1.0f;
            v256x = pl_cx - npc_cx;
            v256y = pl_cy - npc_cy;
            vec2_normalize(v256x, v256y, &v256x, &v256y);
            v256x *= 8.0f;
            v256y *= 8.0f;
            vec2_scale_add_div(npc, v256x, v256y, 4.0f, 5.0f);
            if (sim->world.net_mode != 1 && npc->ai[1] > 6.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[0] = 4.1f;
                npc->ai[2] = 0.0f;
                npc->velocity.x = v256x;
                npc->velocity.y = v256y;
                npc->net_update = 1;
            }
        } else if (fabsf(npc_cx - pl_cx) < 40.0f
                   && npc_cy < pl_cy - 300.0f) {
            if (sim->world.net_mode != 1) {
                npc->ai[1] = 0.0f;
                npc->ai[2] = 1.0f;
                npc->net_update = 1;
            }
        } else {
            vec2_normalize(v256x, v256y, &v256x, &v256y);
            v256x *= 12.0f;
            v256y *= 12.0f;
            vec2_scale_add_div(npc, v256x, v256y, 5.0f, 6.0f);
        }
    } else if (npc->ai[0] == 4.1f) {
        /* Dive. NPC.cs 29137-29162. */
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_087 dive target NPC.cs 29139");
        npc->knock_back_resist = 0.0f;
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        if (npc->ai[2] == 0.0f
            && style87_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1)
            && !style87_solid(sim, npc->position.x, npc->position.y,
                              npc->width, npc->height))
            npc->ai[2] = 1.0f;
        if (npc->position.y + (float)npc->height >= pl->position.y
            || npc->velocity.y <= 0.0f) {
            npc->ai[1] += 1.0f;
            if (sim->world.net_mode != 1 && npc->ai[1] > 10.0f) {
                npc->ai[0] = 2.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
                if (style87_solid(sim, npc->position.x, npc->position.y,
                                  npc->width, npc->height))
                    npc->ai[0] = 5.0f;
            }
        } else if (npc->ai[2] == 0.0f) {
            npc->no_tile_collide = 1;
            npc->no_gravity = 1;
            npc->knock_back_resist = 0.0f;
        }
        npc->velocity.y += 0.2f;
        if (npc->velocity.y > 16.0f)
            npc->velocity.y = 16.0f;
    } else if (npc->ai[0] == 5.0f) {
        /* No-collide chase. NPC.cs 29164-29189. */
        float v257x;
        float v257y;
        float len257;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        else
            npc->direction = -1;
        npc->sprite_direction = npc->direction;
        npc->no_tile_collide = 1;
        npc->no_gravity = 1;
        npc->knock_back_resist = 0.0f;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_087 chase target NPC.cs 29174");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        v257x = pl_cx - npc_cx;
        v257y = pl_cy - npc_cy - 4.0f;
        len257 = vec2_len(v257x, v257y);
        if (sim->world.net_mode != 1 && len257 < 200.0f
            && !style87_solid(sim, npc->position.x, npc->position.y,
                              npc->width, npc->height)) {
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        if (len257 > 10.0f) {
            vec2_normalize(v257x, v257y, &v257x, &v257y);
            v257x *= 10.0f;
            v257y *= 10.0f;
        }
        vec2_scale_add_div(npc, v257x, v257y, 4.0f, 5.0f);
    } else if (npc->ai[0] == 6.0f) {
        /* Dash hops. NPC.cs 29191-29241. */
        npc->knock_back_resist = 0.0f;
        if (npc->velocity.y == 0.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_087 dash target NPC.cs 29194");
            npc->velocity.x *= 0.8f;
            npc->ai[1] += 1.0f;
            if (npc->ai[1] > 5.0f) {
                npc->ai[1] = 0.0f;
                npc->velocity.y -= 4.0f;
                npc_cy = entity_center_y(npc->position.y, npc->height);
                if (pl->position.y + (float)pl->height < npc_cy)
                    npc->velocity.y -= 1.25f;
                if (pl->position.y + (float)pl->height < npc_cy - 40.0f)
                    npc->velocity.y -= 1.5f;
                if (pl->position.y + (float)pl->height < npc_cy - 80.0f)
                    npc->velocity.y -= 1.75f;
                if (pl->position.y + (float)pl->height < npc_cy - 120.0f)
                    npc->velocity.y -= 2.0f;
                if (pl->position.y + (float)pl->height < npc_cy - 160.0f)
                    npc->velocity.y -= 2.25f;
                if (pl->position.y + (float)pl->height < npc_cy - 200.0f)
                    npc->velocity.y -= 2.5f;
                npc_cx = entity_center_x(npc->position.x, npc->width);
                npc_cy = entity_center_y(npc->position.y, npc->height);
                pl_cx = entity_center_x(pl->position.x, pl->width);
                pl_cy = entity_center_y(pl->position.y, pl->height);
                if (!style87_can_hit(sim, npc_cx, npc_cy, 1, 1, pl_cx, pl_cy, 1, 1))
                    npc->velocity.y -= 2.0f;
                npc->velocity.x = (float)(12 * npc->direction);
                npc->ai[2] += 1.0f;
                npc->net_update = 1;
            }
        } else {
            npc->velocity.x *= 0.98f;
            if (npc->direction < 0 && npc->velocity.x > -8.0f)
                npc->velocity.x = -8.0f;
            if (npc->direction > 0 && npc->velocity.x < 8.0f)
                npc->velocity.x = 8.0f;
        }
        if (sim->world.net_mode != 1 && npc->ai[2] >= 3.0f
            && npc->velocity.y == 0.0f) {
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 7.0f) {
        /* Player dead fade. NPC.cs 29243-29252. */
        npc->damage = 0;
        npc->life = npc->life_max;
        npc->defense = 9999;
        npc->no_tile_collide = 1;
        npc->alpha += 7;
        if (npc->alpha > 255)
            npc->alpha = 255;
        npc->velocity.x *= 0.98f;
    } else {
        if (npc->ai[0] != 8.0f)
            return TR_TICK_OK;
        /* Tenth-anniversary stuff cannon. NPC.cs 29258-29269. */
        npc->velocity.x *= 0.85f;
        npc->ai[1] += 1.0f;
        if (sim->world.net_mode != 1) {
            if (!sim->world.tenth_anniversary_world || npc->ai[1] >= 180.0f) {
                npc->ai[0] = 2.0f;
                npc->ai[1] = 0.0f;
                npc->net_update = 1;
            } else if (fmodf(npc->ai[1], 20.0f) == 0.0f) {
                /* NPC.cs 29267. */
                rc = stuff_cannon_burst(sim, npc);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style87(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame biome mimics. NPC.cs 54080-54207. */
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
    if (type != 473 && type != 474 && type != 475 && type != 476) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-87 type NPC.cs 54080");
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->ai[0] == 0.0f || npc->ai[0] == 7.0f) {
        npc->rotation = 0.0f;
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
    } else if (npc->ai[0] == 1.0f) {
        int32_t num80;
        npc->rotation = 0.0f;
        npc->frame_counter = 0.0;
        num80 = 6;
        if (npc->ai[1] < (float)num80)
            npc->frame.y = num;
        else if (npc->ai[1] < (float)(num80 * 2))
            npc->frame.y = num * 2;
        else if (npc->ai[1] < (float)(num80 * 3))
            npc->frame.y = num * 3;
        else if (npc->ai[1] < (float)(num80 * 4))
            npc->frame.y = num * 4;
        else if (npc->ai[1] < (float)(num80 * 5))
            npc->frame.y = num * 5;
        else
            npc->frame.y = num * 6;
    } else if (npc->ai[0] == 8.0f) {
        int32_t inner;
        npc->rotation = 0.0f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 24.0)
            npc->frame_counter = 0.0;
        inner = 3 + tr_f64_to_i32(npc->frame_counter) / 6;
        if (inner < 3)
            inner = 3;
        if (inner > 6)
            inner = 6;
        npc->frame.y = num * inner;
    } else if (npc->ai[0] == 2.0f || npc->ai[0] == 6.0f) {
        npc->rotation = 0.0f;
        if (npc->velocity.y == 0.0f) {
            int32_t num81 = 6;
            npc->frame_counter += 1.0;
            if (npc->frame.y < num * 7)
                npc->frame.y = num * 12;
            if (npc->frame.y < num * 10) {
                if (npc->frame_counter > 8.0) {
                    npc->frame.y += num;
                    npc->frame_counter = 0.0;
                    if (npc->frame.y == num * 10)
                        npc->frame_counter = (double)(num81 * 2);
                }
            } else if (npc->frame_counter < (double)num81) {
                npc->frame.y = num * 12;
            } else if (npc->frame_counter < (double)(num81 * 2)) {
                npc->frame.y = num * 11;
            } else if (npc->frame_counter < (double)(num81 * 3)) {
                npc->frame.y = num * 10;
            } else {
                npc->frame.y = num * 11;
                if (npc->frame_counter >= (double)(num81 * 4 - 1))
                    npc->frame_counter = 0.0;
            }
        } else {
            npc->frame.y = num * 13;
            npc->frame_counter = 0.0;
        }
    } else if (npc->ai[0] == 3.0f) {
        npc->rotation = 0.0f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame_counter = 0.0;
            if (npc->frame.y > num * 7)
                npc->frame.y -= num;
        }
    } else if (npc->ai[0] == 4.0f || npc->ai[0] == 5.0f) {
        if (npc->ai[0] == 4.0f && npc->ai[2] == 1.0f)
            npc->rotation = 0.0f;
        npc->frame.y = num * 13;
        npc->frame_counter = 0.0;
    } else if (npc->ai[0] == 4.1f) {
        int32_t num82;
        npc->rotation = 0.0f;
        if (npc->frame.y > num * 6)
            npc->frame_counter = 0.0;
        npc->frame_counter += 1.0;
        num82 = 4;
        if (npc->frame_counter < (double)num82) {
            npc->frame.y = num * 6;
        } else if (npc->frame_counter < (double)(num82 * 2)) {
            npc->frame.y = num * 5;
        } else if (npc->frame_counter < (double)(num82 * 3)) {
            npc->frame.y = num * 4;
        } else if (npc->frame_counter < (double)(num82 * 4)) {
            npc->frame.y = num * 3;
        } else if (npc->frame_counter < (double)(num82 * 5)) {
            npc->frame.y = num * 4;
        } else {
            npc->frame.y = num * 5;
            if (npc->frame_counter >= (double)(num82 * 6 - 1))
                npc->frame_counter = 0.0;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
