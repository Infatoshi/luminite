/* Exact port of AI_045_Golem.
 * Oracle: NPC.cs 12711-12920, dispatched at VanillaAI_Inner 22070-22073.
 * Census type 245 Golem body. Head (246, style 46) and fists (247/248,
 * style 47) are other lanes. Unknown types fail closed.
 * Fixtures reach the first-tick NewNPC of head and fists, the grounded
 * wait, the jump (ai[1] == -1), airborne ticks, landing gore/dust, the
 * missing-fist smoke (NPC.cs 12771-12801) and the 3000-pixel despawn. */

#include "terraria/npc/npc_ai.h"

#include "terraria/checkpoint.h"
#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style45_types[] = {
    245
};

int tr_npc_style45_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style45_types) / sizeof(k_style45_types[0]); i++) {
        if (k_style45_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static void fill_query(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Collision.CanHit(position, width, height, player.Center, 1, 1). NPC.cs 12809. */
static int style45_can_hit_player_center(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                         const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_query(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                entity_center_x(pl->position.x, pl->width),
                                entity_center_y(pl->position.y, pl->height),
                                1, 1);
}

/* Collision.SolidTiles(position, width, height). NPC.cs 12809 / Collision.cs 2470. */
static int style45_solid_tiles(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int *out)
{
    tr_collision_query_t cq;
    int32_t sx;
    int32_t ex;
    int32_t sy;
    int32_t ey;

    fill_query(sim, &cq);
    sx = tr_f32_to_i32(npc->position.x / 16.0f);
    ex = tr_f32_to_i32((npc->position.x + (float)npc->width) / 16.0f);
    sy = tr_f32_to_i32(npc->position.y / 16.0f);
    ey = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    return tr_collision_solid_tiles(&cq, sx, ex, sy, ey, out);
}

/* NPC.GetMyBalance. NPC.cs 11791-11797. Classic / 1-player returns 1. */
static int style45_get_my_balance(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  float *out)
{
    if (npc->stats_are_scaled_for_this_many_players <= 1) {
        *out = 1.0f;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented GetMyBalance scaled NPC.cs 11795");
}

static int spawn_parts(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t cx;
    int32_t cy;
    int32_t slot;
    int rc;

    /* NPC.cs 12721-12726. (int)Center then the pixel offsets. */
    cx = tr_f32_to_i32(entity_center_x(npc->position.x, npc->width));
    cy = tr_f32_to_i32(entity_center_y(npc->position.y, npc->height));
    rc = tr_npc_new(sim, cx - 84, cy - 9, 247, 0,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_new(sim, cx + 78, cy - 9, 248, 0,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_new(sim, cx - 3, cy - 57, 246, 0,
                    0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

/* Golem body smoke where a fist is missing. NPC.cs 12771-12785 (left,
 * dx -80) and 12787-12801 (right, dx +62). */
static int missing_fist_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float dx, uint32_t site)
{
    float x = npc->position.x + (float)(npc->width / 2) + dx * npc->scale;
    float y = npc->position.y + (float)(npc->height / 2) - 9.0f;
    int32_t ds = 6000, add;
    float vx = 0.0f, vy = 0.0f;
    tr_ck_value_t *obj, *f;
    int rc;

    rc = tr_npc_dust_new(sim, x, y, 8, 8, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    add = tr_rng_next_max(&sim->main_rand, 100, site);
    obj = tr_npc_dust_obj(sim, ds);
    f = obj ? tr_ck_obj_field_fast(obj, "alpha") : NULL;
    if (!f || f->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d].alpha NPC.cs 12773",
                                (int)ds);
    f->u.i32 += add;
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    vy -= 0.5f + (float)tr_rng_next_max(&sim->main_rand, 10, site + 2u) * 0.1f;
    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                 0.5f + (float)tr_rng_next_max(&sim->main_rand, 10, site + 3u) * 0.1f);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_rng_next_max(&sim->main_rand, 10, site + 4u) == 0) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, x, y, 8, 8, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 20, site + 6u) != 0) {
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_mul(sim, ds,
                                           1.0f + (float)tr_rng_next_max(&sim->main_rand, 10,
                                                                         site + 8u) * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_045(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num;
    int flag;
    int flag2;
    int flag3;
    int32_t i;
    int32_t n;
    int32_t ti;
    tr_tick_player_t *pl;
    int rc;
    int solid;
    int32_t num8;
    float dist;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_045 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_045 has no checkpoint");
    if (!tr_npc_style45_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_045 type=%d NPC.cs 12711",
                                (int)npc->type);
    /* NPC.cs 12713. */
    sim->world.npc_golem_boss = npc->who_am_i;

    rc = style45_get_my_balance(sim, npc, &num);
    if (rc != TR_TICK_OK)
        return rc;
    /* NPC.cs 12714-12715. */
    if (sim->world.get_good_world)
        num += 2.0f;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_045 target %d NPC.cs 12718", (int)ti);

    /* NPC.cs 12718-12719. */
    if (((pl->zone4.value & (uint8_t)(1u << 5)) == 0
         && (pl->zone1.value & (uint8_t)(1u << 4)) == 0)
        || (double)entity_center_y(pl->position.y, pl->height)
            < sim->world.world_surface * 16.0)
        num *= 2.0f;

    /* NPC.cs 12721-12726. */
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        rc = spawn_parts(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 12728-12732. */
    if (npc->target >= 0) {
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_045 dead-check target NPC.cs 12728");
        if (pl->dead) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "AI_045 retarget NPC.cs 12730");
            if (pl->dead)
                npc->no_tile_collide = 1;
        }
    }

    /* NPC.cs 12734-12740. */
    if (npc->alpha > 0) {
        npc->alpha -= 10;
        if (npc->alpha < 0)
            npc->alpha = 0;
        npc->ai[1] = 0.0f;
    }

    /* NPC.cs 12742-12757. */
    flag = 0;
    flag2 = 0;
    flag3 = 0;
    npc->dont_take_damage = 0;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < 200; i++) {
        tr_tick_npc_t *other;
        if (i >= n)
            continue;
        other = &sim->npcs[i];
        if (other->active && other->type == 246)
            flag = 1;
        if (other->active && other->type == 247)
            flag2 = 1;
        if (other->active && other->type == 248)
            flag3 = 1;
    }
    npc->dont_take_damage = flag ? 1 : 0;

    /* NPC.cs 12757-12765. getGoodWorld: Golem burns torches it passes over
     * (netMode != 1; SendTileSquare is netMode 2 only). Inner bound uses
     * width for Y in the C#, kept bug-compatible. */
    if (sim->world.net_mode != 1 && sim->world.get_good_world
        && npc->velocity.y > 0.0f) {
        int32_t j, k;
        for (j = (int32_t)(npc->position.x / 16.0f);
             (float)j < (npc->position.x + (float)npc->width) / 16.0f; j++) {
            for (k = (int32_t)(npc->position.y / 16.0f);
                 (float)k < (npc->position.y + (float)npc->width) / 16.0f; k++) {
                size_t id;
                if (j < 0 || k < 0 || j >= sim->world.max_tiles_x
                    || k >= sim->world.max_tiles_y)
                    continue;
                id = tr_tile_id(&sim->ck->world, j, k);
                if (sim->ck->world.tile_type[id] == 4)
                    sim->ck->world.state[id].bits &= ~TR_STATE_ACTIVE;
            }
        }
    }

    /* NPC.cs 12770-12805. netOffset add/subtract cancels. Dust.NewDust
     * still draws Main.rand when a fist is missing; fixtures spawn both. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.get_good_world) {
        if (!flag2) {
            rc = missing_fist_dust(sim, npc, -80.0f, 12772u);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
        if (!flag3) {
            rc = missing_fist_dust(sim, npc, 62.0f, 12788u);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;

    /* NPC.cs 12806-12811. */
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_045 noTileCollide target NPC.cs 12806");
    if (npc->no_tile_collide && !pl->dead) {
        if (npc->velocity.y > 0.0f
            && npc->position.y + (float)npc->height > pl->position.y) {
            npc->no_tile_collide = 0;
        } else {
            int hit = style45_can_hit_player_center(sim, npc, pl);
            if (hit) {
                rc = style45_solid_tiles(sim, npc, &solid);
                if (rc != TR_CQ_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SolidTiles AI_045 NPC.cs 12809");
                if (!solid)
                    npc->no_tile_collide = 0;
            }
        }
    }

    /* NPC.cs 12813-12909. */
    if (npc->ai[0] == 0.0f) {
        if (npc->velocity.y == 0.0f) {
            float num4;

            npc->velocity.x *= 0.8f;
            num4 = 1.0f;
            if (npc->ai[1] > 0.0f) {
                if (!flag2)
                    num4 += 2.0f;
                if (!flag3)
                    num4 += 2.0f;
                if (!flag)
                    num4 += 2.0f;
                if (npc->life < npc->life_max)
                    num4 += 1.0f;
                if (npc->life < npc->life_max / 2)
                    num4 += 4.0f;
                if (npc->life < npc->life_max / 3)
                    num4 += 8.0f;
                num4 *= num;
            }
            npc->ai[1] += num4;
            if (npc->ai[1] >= 300.0f) {
                npc->ai[1] = -20.0f;
                npc->frame_counter = 0.0;
            } else if (npc->ai[1] == -1.0f) {
                npc->no_tile_collide = 1;
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->velocity.x = (float)(4 * npc->direction);
                if (npc->life < npc->life_max) {
                    npc->velocity.y = -12.1f * (num + 9.0f) / 10.0f;
                    if ((double)npc->velocity.y < -19.1)
                        npc->velocity.y = -19.1f;
                } else {
                    npc->velocity.y = -12.1f;
                }
                npc->ai[0] = 1.0f;
                npc->ai[1] = 0.0f;
            }
        }
    } else if (npc->ai[0] == 1.0f) {
        if (npc->velocity.y == 0.0f) {
            /* Landing. NPC.cs 12866-12877 (critters lane). Sound skipped. */
            int32_t l;
            int32_t x0 = tr_f32_to_i32(npc->position.x);
            npc->ai[0] = 0.0f;
            for (l = x0 - 20; l < x0 + npc->width + 40; l += 20) {
                int m;
                int32_t g;
                for (m = 0; m < 4; m++) {
                    int32_t ds = 6000;
                    rc = tr_npc_dust_new(sim, npc->position.x - 20.0f,
                                         npc->position.y + (float)npc->height, npc->width + 20, 4,
                                         31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                g = tr_rng_next_range(&sim->main_rand, 61, 64, 12875u);
                rc = tr_npc_gore_new_scaled_vel(sim, (float)(l - 20),
                                                npc->position.y + (float)npc->height - 8.0f,
                                                0.0f, 0.0f, g, 1.0f, 0.4f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_045 airborne target NPC.cs 12880");
        if (npc->position.x < pl->position.x
            && npc->position.x + (float)npc->width
                > pl->position.x + (float)pl->width) {
            npc->velocity.x *= 0.9f;
            if (npc->position.y + (float)npc->height < pl->position.y)
                npc->velocity.y += 0.2f * (num + 1.0f) / 2.0f;
        } else {
            float num7;

            if (npc->direction < 0)
                npc->velocity.x -= 0.2f;
            else if (npc->direction > 0)
                npc->velocity.x += 0.2f;
            num7 = 3.0f;
            if (npc->life < npc->life_max)
                num7 += 1.0f;
            if (npc->life < npc->life_max / 2)
                num7 += 1.0f;
            if (npc->life < npc->life_max / 4)
                num7 += 1.0f;
            num7 *= (num + 1.0f) / 2.0f;
            if (npc->velocity.x < 0.0f - num7)
                npc->velocity.x = 0.0f - num7;
            if (npc->velocity.x > num7)
                npc->velocity.x = num7;
        }
        }
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_045 ai[0] NPC.cs 12813");
    }

    /* NPC.cs 12911-12919. */
    pl = player_at(sim, npc->target);
    if (npc->target <= 0 || npc->target == 255 || (pl && pl->dead)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
    }
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_045 despawn target NPC.cs 12915");
    num8 = 3000;
    dist = fabsf(entity_center_x(npc->position.x, npc->width)
                 - entity_center_x(pl->position.x, pl->width))
        + fabsf(entity_center_y(npc->position.y, npc->height)
                - entity_center_y(pl->position.y, pl->height));
    if (dist > (float)num8) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_045 despawn retarget NPC.cs 12917");
        dist = fabsf(entity_center_x(npc->position.x, npc->width)
                     - entity_center_x(pl->position.x, pl->width))
            + fabsf(entity_center_y(npc->position.y, npc->height)
                    - entity_center_y(pl->position.y, pl->height));
        if (dist > (float)num8)
            npc->active = 0; /* NPC.cs 12918 (critters lane). */
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style45(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 245. NPC.cs 55401-55418. */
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
    if (!tr_npc_style45_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-45 type NPC.cs 55401");
    }
    if (npc->ai[0] == 0.0f) {
        if (npc->ai[1] < -16.0f)
            npc->frame.y = 0;
        else if (npc->ai[1] < -12.0f)
            npc->frame.y = num;
        else if (npc->ai[1] < -8.0f)
            npc->frame.y = num * 2;
        else if (npc->ai[1] < -4.0f)
            npc->frame.y = num * 3;
        else if (npc->ai[1] < 0.0f)
            npc->frame.y = num * 4;
        else
            npc->frame.y = 0;
    } else if (npc->ai[0] == 1.0f) {
        npc->frame.y = 1;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
