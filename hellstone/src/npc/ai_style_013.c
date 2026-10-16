/* Exact port of the inline aiStyle 13 body (anchored plants).
 * Oracle: NPC.cs 14973-15203. Census ai_styles.json style=13.
 * Types: 43 Man Eater, 56 Snatcher, 101 Fungi Bulb, 175 Angry Trapper,
 * 259 Fungi Bulb (plantera tentacle), 260 Plantera's Tentacle.
 * Fixtures reach type 56. Other registered types fail closed at the first
 * unreached branch. */

#include "terraria/collision_tile.h"
#include "terraria/collision_query.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style13_types[] = {
    43, 56, 101, 175, 259, 260
};

int tr_npc_style13_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style13_types) / sizeof(k_style13_types[0]); i++) {
        if (k_style13_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int player_dead_or_ghost(const tr_tick_player_t *pl)
{
    /* Player.DeadOrGhost. Player.cs 2731-2736. */
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    return pl->ghost ? 1 : 0;
}

/* Dust.NewDust screen-cull. Dust.cs 144-165. Returns 1 if the call is a
 * no-op with no RNG. */
/* Gore.NewGore for type 72/227/228. Gore.cs 1092-1260. Main.gore is a skipped
 * other_section array; write through the collections tree when present. */
/* VanillaHitEffect death branch for types 43/56/175. NPC.cs 73208-73238.
 * Dust is screen-culled with no RNG. Gore.NewGore still draws Main.rand. */
int tr_npc_ai_style_013(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t tx;
    int32_t ty;
    int rc;
    int32_t ti;
    const tr_tick_player_t *pl;
    float num190;
    float num191;
    float max_tiles_x;
    float vector25_x;
    float vector25_y;
    float num192;
    float num193;
    float num194;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_013 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_013 has no checkpoint");

    type = npc->type;

    /* NPC.cs 14975-14976. Vanilla compares ai[1] against maxTilesX. */
    max_tiles_x = (float)sim->world.max_tiles_x;
    if (npc->ai[0] < 0.0f || npc->ai[0] >= max_tiles_x
        || npc->ai[1] < 0.0f || npc->ai[1] >= max_tiles_x)
        return TR_TICK_OK;

    tx = tr_f32_to_i32(npc->ai[0]);
    ty = tr_f32_to_i32(npc->ai[1]);
    /* Main.tile is never null in the packed checkpoint. NPC.cs 14977-14978. */
    if (!tile_in_world(&sim->ck->world, tx, ty)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_013 tile indexer NPC.cs 14981");
    }
    if (!tile_active_at(&sim->ck->world, tx, ty)) {
        /* NPC.cs 14981-14985. */
        npc->life = -1;
        /* HitEffect(): real dust for 43/56/175 (NPC.cs 73208-73245). */
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK) return rc;
        npc->active = 0;
        return TR_TICK_OK;
    }

    /* FixExploitManEaters.ProtectSpot. NPC.cs 14988.
     * IndexesProtected is not in the tick schema; it is cleared each tick
     * in Main.DoUpdateInWorld (Main.cs 15301) and does not change captured
     * state. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK) return rc;

    num190 = 0.035f;
    num191 = 150.0f;
    if (type == 43)
        num191 = sim->world.get_good_world ? 350.0f : 250.0f;
    if (type == 101)
        num191 = 175.0f;
    if (type == 259)
        num191 = 100.0f;
    if (type == 175) {
        num191 = 500.0f;
        num190 = 0.05f;
    }
    if (type == 260) {
        num191 = 350.0f;
        num190 = 0.15f;
    }

    npc->ai[2] += 1.0f;
    if (npc->ai[2] > 300.0f) {
        num191 = (float)tr_f64_to_i32((double)num191 * 1.3);
        if (npc->ai[2] > 450.0f)
            npc->ai[2] = 0.0f;
    }

    vector25_x = npc->ai[0] * 16.0f + 8.0f;
    vector25_y = npc->ai[1] * 16.0f + 8.0f;
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    num192 = pl->position.x + (float)(pl->width / 2) - (float)(npc->width / 2)
        - vector25_x;
    num193 = pl->position.y + (float)(pl->height / 2) - (float)(npc->height / 2)
        - vector25_y;
    num194 = (float)sqrt((double)(num192 * num192 + num193 * num193));
    if (num194 > num191) {
        num194 = num191 / num194;
        num192 *= num194;
        num193 *= num194;
    }

    if (npc->position.x < npc->ai[0] * 16.0f + 8.0f + num192) {
        npc->velocity.x += num190;
        if (npc->velocity.x < 0.0f && num192 > 0.0f)
            npc->velocity.x += num190 * 1.5f;
    } else if (npc->position.x > npc->ai[0] * 16.0f + 8.0f + num192) {
        npc->velocity.x -= num190;
        if (npc->velocity.x > 0.0f && num192 < 0.0f)
            npc->velocity.x -= num190 * 1.5f;
    }

    if (npc->position.y < npc->ai[1] * 16.0f + 8.0f + num193) {
        npc->velocity.y += num190;
        if (npc->velocity.y < 0.0f && num193 > 0.0f)
            npc->velocity.y += num190 * 1.5f;
    } else if (npc->position.y > npc->ai[1] * 16.0f + 8.0f + num193) {
        npc->velocity.y -= num190;
        if (npc->velocity.y > 0.0f && num193 < 0.0f)
            npc->velocity.y -= num190 * 1.5f;
    }

    if (type == 43) {
        if (sim->world.get_good_world) {
            if ((double)npc->velocity.x > 3.5)
                npc->velocity.x = 3.5f;
            if ((double)npc->velocity.x < -3.5)
                npc->velocity.x = -3.5f;
            if ((double)npc->velocity.y > 3.5)
                npc->velocity.y = 3.5f;
            if ((double)npc->velocity.y < -3.5)
                npc->velocity.y = -3.5f;
        } else {
            if (npc->velocity.x > 3.0f)
                npc->velocity.x = 3.0f;
            if (npc->velocity.x < -3.0f)
                npc->velocity.x = -3.0f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
            if (npc->velocity.y < -3.0f)
                npc->velocity.y = -3.0f;
        }
    } else if (type == 175) {
        if (npc->velocity.x > 4.0f)
            npc->velocity.x = 4.0f;
        if (npc->velocity.x < -4.0f)
            npc->velocity.x = -4.0f;
        if (npc->velocity.y > 4.0f)
            npc->velocity.y = 4.0f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    } else {
        if (npc->velocity.x > 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->velocity.x < -2.0f)
            npc->velocity.x = -2.0f;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < -2.0f)
            npc->velocity.y = -2.0f;
    }

    if (type == 259 || type == 260) {
        npc->rotation = (float)atan2((double)num193, (double)num192) + 1.57f;
    } else {
        if (num192 > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)num193, (double)num192);
        }
        if (num192 < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)num193, (double)num192) + 3.14f;
        }
    }

    if (npc->collide_x) {
        npc->net_update = 1;
        npc->velocity.x = npc->old_velocity.x * -0.7f;
        if (npc->velocity.x > 0.0f && npc->velocity.x < 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->velocity.x < 0.0f && npc->velocity.x > -2.0f)
            npc->velocity.x = -2.0f;
    }
    if (npc->collide_y) {
        npc->net_update = 1;
        npc->velocity.y = npc->old_velocity.y * -0.7f;
        if (npc->velocity.y > 0.0f && npc->velocity.y < 2.0f)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < 0.0f && npc->velocity.y > -2.0f)
            npc->velocity.y = -2.0f;
    }

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    if (type == 101 && !player_dead_or_ghost(pl)) {
        /* Clinger cursed flame. NPC.cs 15143-15167 (critters lane). */
        if (npc->just_hit)
            npc->local_ai[0] = 0.0f;
        npc->local_ai[0] += 1.0f;
        if (npc->local_ai[0] >= 120.0f) {
            tr_collision_ctx_t ctx;
            tr_collision_query_t cq;
            int hit;
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            hit = !tr_collision_solid_collision(&ctx, (tr_vec2_t){ npc->position.x, npc->position.y },
                                                npc->width, npc->height)
                && tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                        npc->height, pl->position.x, pl->position.y,
                                        pl->width, pl->height);
            if (hit) {
                float cx = npc->position.x + (float)npc->width * 0.5f;
                float cy = npc->position.y + (float)npc->height * 0.5f;
                float dx = pl->position.x + (float)pl->width * 0.5f - cx
                    + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 15150u);
                float dy = pl->position.y + (float)pl->height * 0.5f - cy
                    + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 15151u);
                float len = (float)sqrt((double)(dx * dx + dy * dy));
                /* GetAttackDamage_ForProjectiles(22, 17.6). NPC.cs 1188. */
                int32_t dmg = tr_f32_to_i32(tr_npc_expert_mode(sim) ? 17.6f : 22.0f);
                int32_t slot = -1;
                int rc2;
                len = 10.0f / len;
                dx *= len;
                dy *= len;
                rc2 = tr_projectile_new(sim, cx, cy, dx, dy, 96, dmg, 0.0f,
                                        sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                rc2 = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                    sim->projectiles[slot].time_left = 300;
                npc->local_ai[0] = 0.0f;
            } else {
                npc->local_ai[0] = 100.0f;
            }
        }
    }

    if (type != 260 || player_dead_or_ghost(pl))
        return TR_TICK_OK;

    /* Fungi Bulb spore. NPC.cs 15173-15200 (critters lane). num193 is the
     * function's earlier value when the 99-arm test reads it. */
    if (npc->just_hit)
        npc->local_ai[0] = 0.0f;
    npc->local_ai[0] += 1.0f;
    if (!(npc->local_ai[0] >= 150.0f))
        return TR_TICK_OK;
    {
        tr_collision_ctx_t ctx;
        tr_collision_query_t cq;
        int hit;
        memset(&ctx, 0, sizeof(ctx));
        ctx.world = &sim->ck->world;
        ctx.max_tiles_x = sim->world.max_tiles_x;
        ctx.max_tiles_y = sim->world.max_tiles_y;
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        hit = !tr_collision_solid_collision(&ctx, (tr_vec2_t){ npc->position.x, npc->position.y },
                                            npc->width, npc->height)
            && tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                    npc->height, pl->position.x, pl->position.y, pl->width,
                                    pl->height);
        if (hit) {
            float cx = npc->position.x + (float)npc->width * 0.5f;
            float cy = npc->position.y + (float)npc->height * 0.5f;
            float n192 = pl->position.x + (float)pl->width * 0.5f - cx
                + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 15183u);
            float n199 = fabsf(n192 * 0.1f);
            float n193, n194;
            int32_t slot = 200;
            int rc2;
            if (num193 > 0.0f)
                n199 = 0.0f;
            n193 = pl->position.y + (float)pl->height * 0.5f - cy
                + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 15188u) - n199;
            n194 = (float)sqrt((double)(n192 * n192 + n193 * n193));
            n194 = 14.0f / n194;
            n192 *= n194;
            n193 *= n194;
            rc2 = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                             tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)), 261, 0,
                             0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
            if (rc2 != TR_TICK_OK)
                return rc2;
            if (slot >= 0 && slot < 200 && slot < TR_TICK_SIM_NPC_CAP) {
                sim->npcs[slot].velocity.x = n192;
                sim->npcs[slot].velocity.y = n193;
                sim->npcs[slot].net_update = 1;
            }
            npc->local_ai[0] = 0.0f;
        } else {
            npc->local_ai[0] = 250.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style13(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame always subtracts netOffset. NPC.cs 58685. */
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
    switch (type) {
    case 43:
    case 56:
    case 175:
        /* VanillaFindFrame. NPC.cs 56845-56858. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter < 6.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 24.0)
            npc->frame.y = num;
        if (npc->frame_counter == 23.0)
            npc->frame_counter = 0.0;
        break;
    case 101:
        /* VanillaFindFrame. NPC.cs 56873-56880. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 6.0) {
            npc->frame.y += num * 2;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 2)
            npc->frame.y = 0;
        break;
    case 259:
    case 260:
        /* No VanillaFindFrame case. NPC.cs 50557 switch falls through. */
        break;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-13 type NPC.cs 56845");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
