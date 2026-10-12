/* Exact port of NPC.AI_005_EaterOfSouls for census style-5 types.
 * Oracle: NPC.cs 37702-38257. Census ai_styles.json style=5.
 * Fixtures reach type 6 (Eater of Souls) and type 23 (Meteor Head).
 * Other registered types fail closed at the first unreached branch. */

#include "terraria/dust_cull.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/collision_query.h"

#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style5_types[] = {
    5, 6, 23, 42, 94, 139, 173, 176, 205, 210, 211, 231, 232, 233, 234, 235,
    252, 619
};

int tr_npc_style5_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style5_types) / sizeof(k_style5_types[0]); i++) {
        if (k_style5_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54530. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.AnyNPCs NPC.cs 73327. */
    int32_t i;
    int32_t n = sim->npc_count;

    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static int mech_queen_up(tr_tick_sim_t *sim)
{
    /* NPC.IsMechQueenUp. NPC.cs 958-969. */
    int32_t mq = sim->world.npc_mech_queen;
    if (mq >= 0 && mq < 200 && mq < TR_TICK_SIM_NPC_CAP) {
        if (sim->npcs[mq].active && sim->npcs[mq].type == 127)
            return 1;
        sim->world.npc_mech_queen = -1;
    }
    return 0;
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(int, int). WorldGen.cs 51917. */
    const tr_world_t *w = &sim->ck->world;
    size_t id = tr_tile_id(w, x, y);
    uint32_t bits = w->state[id].bits;
    uint16_t t = w->tile_type[id];
    return (bits & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_solid[t]
        && !sim->world.tile_solid_top[t] && !(bits & TR_STATE_HALF_BLOCK)
        && !(bits & TR_STATE_SLOPE_MASK) && !(bits & TR_STATE_ACTUATED);
}

static float snap8(float v)
{
    /* (int)(v / 8f) * 8. NPC.cs 37846-37849. */
    return (float)(tr_f32_to_i32(v / 8.0f) * 8);
}

static int npc_chaseable(const tr_tick_npc_t *n)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
    return n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
        && !n->friendly && !n->immortal;
}

static int target_closest_non_bees(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPCUtils.TargetClosestNonBees -> SearchForTarget(All, null,
     * NonBeeNPCs). NPCUtils.cs 167-220, 235-244 (critters lane). */
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    float num = 3.402823466e+38f;
    int32_t nearest_npc = -1;
    float num2 = 3.402823466e+38f;
    float tank_dist = 3.402823466e+38f;
    int32_t tank = -1;
    int32_t i;
    int32_t n = sim->npc_count;
    int32_t pc = sim->player_count;
    int face;
    tr_tick_rect_t rect;

    if (n > 200) n = 200;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *o = &sim->npcs[i];
        float dx, dy, d2;
        if (!o->active || o->who_am_i == npc->who_am_i)
            continue;
        if (o->type == 211 || o->type == 210 || o->type == 222 || !npc_chaseable(o))
            continue;
        dx = cx - (o->position.x + (float)(o->width / 2));
        dy = cy - (o->position.y + (float)(o->height / 2));
        d2 = dx * dx + dy * dy;
        if (d2 < num) {
            nearest_npc = i;
            num = d2;
        }
    }
    if (pc > 255) pc = 255;
    if (pc > TR_TICK_SIM_PLAYER_CAP) pc = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < pc; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        float dx, dy, num4, num5;
        int no_aggro;
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        dx = cx - (pl->position.x + (float)pl->width * 0.5f);
        dy = cy - (pl->position.y + (float)pl->height * 0.5f);
        num4 = (float)sqrt((double)(dx * dx + dy * dy));
        num5 = num4 - (float)pl->aggro;
        no_aggro = (npc->type >= 0 && npc->type < 688) ? pl->npc_type_no_aggro[npc->type] : 0;
        if (no_aggro && npc->direction == 0)
            num5 += 1000.0f;
        if (num5 < num2) {
            tank = i;
            num2 = num5;
            tank_dist = num4;
        }
        if (pl->tank_pet >= 0 && !no_aggro)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tankPet SearchForTarget NPCUtils.cs 207");
    }

    /* TargetSearchResults ctor. NPCUtils.cs 90-114. NPC distance is sqrt(num). */
    if (nearest_npc != -1 && (tank == -1 || (float)sqrt((double)num) < num2)) {
        const tr_tick_npc_t *o = &sim->npcs[nearest_npc];
        npc->target = o->who_am_i + 300; /* WhoAmIToTargettingIndex */
        rect.x = tr_f32_to_i32(o->position.x);
        rect.y = tr_f32_to_i32(o->position.y);
        rect.w = o->width;
        rect.h = o->height;
        face = 1;
    } else if (tank != -1) {
        const tr_tick_player_t *pl = &sim->players[tank];
        float lim;
        npc->target = tank;
        rect.x = tr_f32_to_i32(pl->position.x);
        rect.y = tr_f32_to_i32(pl->position.y);
        rect.w = pl->width;
        rect.h = pl->height;
        /* NPC.ShouldFaceTarget Player arm. NPC.cs 58894-58911. */
        face = 1;
        if (pl->dead || (npc->type >= 0 && npc->type < 688
                         && pl->npc_type_no_aggro[npc->type] && npc->direction != 0)) {
            face = 0;
        } else {
            lim = (float)(pl->width + pl->height + npc->width + npc->height) / 4.0f + 800.0f;
            if (pl->item_animation == 0 && pl->aggro < 0 && tank_dist > lim)
                face = npc->old_target >= 0 ? (npc->old_target >= 255) : 1;
        }
    } else {
        return TR_TICK_OK;
    }
    npc->target_rect = rect;
    if (face) {
        /* NPC.FaceTarget. NPC.cs 58918-58922. */
        npc->direction = ((float)(rect.x + rect.w / 2) < cx) ? -1 : 1;
        npc->direction_y = ((float)(rect.y + rect.h / 2) < cy) ? -1 : 1;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_005(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float tgt619_y = 0.0f;
    int32_t type;
    int rc;
    int flag;
    int num8;
    int flag3;
    int flag4;
    float num;
    float num2;
    float num4;
    float num5;
    float num6;
    float num7;
    float vec_x;
    float vec_y;
    int32_t ti;
    const tr_tick_player_t *pl;
    int td_type; /* NPCTargetType: 0 None, 1 Player, 2 NPC */
    float td_x = 0.0f, td_y = 0.0f;
    int32_t td_w = 0, td_h = 0;
    int flag2;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_005 has no sim");

    type = npc->type;

    /* NPC.cs 37704-37706. target <= 255 is the decompiled predicate and
     * always retargets a player-slot target. */
    if (type == 210 || type == 211) {
        rc = target_closest_non_bees(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    } else if (npc->target < 0 || npc->target <= 255) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 NPC target NPC.cs 37705");
    }

    if (type == 619) {
        /* Blood Squid. NPC.cs 37709-37742. */
        int32_t k;

        if (sim->world.day_time) {
            npc->velocity.y -= 0.3f;
            tr_npc_encourage_despawn(npc, 60);
        }
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        if (npc->alpha == 255) {
            npc->sprite_direction = npc->direction;
            npc->velocity.y = -6.0f;
        }
        for (k = 0; k < (npc->alpha == 255 ? 35 : 0); k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.0f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          37720u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         1.5f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          37721u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.5f,
                                              npc->velocity.y * 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->alpha -= 15;
        if (npc->alpha < 0)
            npc->alpha = 0;
        for (k = 0; k < (npc->alpha != 0 ? 2 : 0); k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         1.0f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          37733u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         1.5f + (float)tr_rng_next_double(&sim->main_rand,
                                                                          37734u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                              npc->velocity.y * 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }

    /* GetTargetData. NPC.cs 37745-37748 / 983-991. */
    ti = npc->target;
    td_type = 0;
    if (ti < 0 || ti >= 255 || ti >= TR_TICK_SIM_PLAYER_CAP)
        pl = &sim->players[0];
    else
        pl = &sim->players[ti];
    flag = 0;
    if (ti >= 0 && ti < 255 && ti < TR_TICK_SIM_PLAYER_CAP
        && pl->active && !pl->dead && !pl->ghost) {
        /* NPCTargetType.Player. NPCAimedTarget(Player). */
        td_type = 1;
        flag = pl->dead ? 1 : 0;
        td_x = pl->position.x;
        td_y = pl->position.y;
        td_w = pl->width;
        td_h = pl->height;
    } else if (tr_npc_sets_uses_new_targetting(type) && ti >= 300 && ti < 500
               && ti - 300 < TR_TICK_SIM_NPC_CAP && sim->npcs[ti - 300].active) {
        /* NPCAimedTarget(NPC). NPC.cs 798-799, 988-989; NPCAimedTarget.cs 21-29. */
        const tr_tick_npc_t *o = &sim->npcs[ti - 300];
        td_type = 2;
        td_x = o->position.x;
        td_y = o->position.y;
        td_w = o->width;
        td_h = o->height;
    }
    /* NPC.cs 37843-37844: Position + Width / 2 (int division). */
    num4 = td_x + (float)(td_w / 2);
    num5 = td_y + (float)(td_h / 2);
    tgt619_y = td_y + (float)td_h / 2.0f; /* NPCAimedTarget.Center */

    num = 6.0f;
    num2 = 0.05f;
    if (type == 6 || type == 173) {
        num = 4.0f;
        num2 = 0.02f;
        if (type == 6 && expert_mode(sim))
            num2 = 0.035f;
        if (sim->world.remix_world) {
            num2 = 0.06f;
            num = 5.0f;
        }
    } else if (type == 94) {
        /* Corruptor. NPC.cs 37763-37766 (critters lane). */
        num = 4.2f;
        num2 = 0.022f;
    } else if (type == 619) {
        /* NPC.cs 37767-37770. */
        num = 6.0f;
        num2 = 0.1f;
    } else if (type == 252) {
        /* Parrot. NPC.cs 37771-37779: fast only with line of sight. */
        int valid = pl->active && !pl->dead && !pl->ghost;
        int hit = 0;

        if (valid) {
            tr_collision_query_t cq;

            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            hit = tr_collision_can_hit(&cq, npc->position.x, npc->position.y,
                                       npc->width, npc->height, pl->position.x,
                                       pl->position.y, pl->width, pl->height);
        }
        if (hit) {
            num = 6.0f;
            num2 = 0.1f;
        } else {
            num2 = 0.01f;
            num = 2.0f;
        }
    } else if (type == 42 || (type >= 231 && type <= 235)) {
        /* Hornets. NPC.cs 37781-37797 (critters lane, sh-hornet). */
        num = 3.5f;
        num2 = 0.021f;
        if (type == 231) {
            num = 3.0f;
            num2 = 0.017f;
        }
        num *= 1.0f - npc->scale;
        num2 *= 1.0f - npc->scale;
        if ((double)(npc->position.y / 16.0f) < sim->world.world_surface) {
            if (pl->position.y - npc->position.y > 300.0f && npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.97f;
            if (pl->position.y - npc->position.y < 80.0f && npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.97f;
        }
    } else if (type == 205) {
        /* Moth. NPC.cs 37799-37802. */
        num = 3.25f;
        num2 = 0.018f;
    } else if (type == 176) {
        /* Moss Hornet. NPC.cs 37803-37806. */
        num = 4.0f;
        num2 = 0.017f;
    } else if (type == 23) {
        num = 1.0f;
        num2 = 0.03f;
    } else if (type == 5) {
        /* Servant of Cthulhu. NPC.cs 37811-37814 (critters lane). */
        num = 5.0f;
        num2 = 0.03f;
    } else if (type == 210 || type == 211) {
        /* Bees ramp up over 60 ticks. NPC.cs 37815-37836 (critters lane). */
        float num3;
        npc->ai[1] += 1.0f;
        num3 = (npc->ai[1] - 60.0f) / 60.0f;
        if (num3 > 1.0f) {
            num3 = 1.0f;
        } else {
            if (npc->velocity.x > 6.0f) npc->velocity.x = 6.0f;
            if (npc->velocity.x < -6.0f) npc->velocity.x = -6.0f;
            if (npc->velocity.y > 6.0f) npc->velocity.y = 6.0f;
            if (npc->velocity.y < -6.0f) npc->velocity.y = -6.0f;
        }
        num = 5.0f;
        num2 = 0.1f;
        num2 *= num3;
    } else if (type == 139 && sim->world.zenith_world) {
        num = 3.0f; /* NPC.cs 37839-37841 */
    } else if (type == 139) {
        /* Probe: the default num 6, num2 0.05 (NPC.cs 37747-37748). */
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type=%d NPC.cs 37750",
                                (int)type);
    }

    vec_x = npc->position.x + (float)npc->width * 0.5f;
    vec_y = npc->position.y + (float)npc->height * 0.5f;
    num4 = snap8(num4);
    num5 = snap8(num5);
    vec_x = snap8(vec_x);
    vec_y = snap8(vec_y);
    num4 -= vec_x;
    num5 -= vec_y;
    num6 = (float)sqrt((double)(num4 * num4 + num5 * num5));
    num7 = num6;
    flag2 = num6 > 600.0f; /* NPC.cs 37854-37856 */
    if (num6 == 0.0f) {
        num4 = npc->velocity.x;
        num5 = npc->velocity.y;
    } else {
        num6 = num / num6;
        num4 *= num6;
        num5 *= num6;
    }

    num8 = (type == 6 || type == 139 || type == 173 || type == 205) ? 1 : 0;
    flag3 = (type == 42 || type == 94 || type == 619 || type == 176
             || type == 210 || type == 211
             || (type >= 231 && type <= 235)) ? 1 : 0;
    flag4 = (type != 173 && type != 6 && type != 42
             && (type < 231 || type > 235) && type != 94 && type != 139
             && type != 619) ? 1 : 0;

    if (num8 || flag3) {
        if (num7 > 100.0f || flag3) {
            npc->ai[0] += 1.0f;
            if (npc->ai[0] > 0.0f)
                npc->velocity.y += 0.023f;
            else
                npc->velocity.y -= 0.023f;
            if (npc->ai[0] < -100.0f || npc->ai[0] > 100.0f)
                npc->velocity.x += 0.023f;
            else
                npc->velocity.x -= 0.023f;
            if (npc->ai[0] > 200.0f)
                npc->ai[0] = -200.0f;
        }
        if (num7 < 150.0f
            && (type == 6 || type == 94 || type == 173 || type == 619)) {
            npc->velocity.x += num4 * 0.007f;
            npc->velocity.y += num5 * 0.007f;
        }
    }

    if (flag) {
        num4 = (float)npc->direction * num / 2.0f;
        num5 = (0.0f - num) / 2.0f;
    } else if (type == 619 && npc->position.y + (float)(npc->height / 2) > tgt619_y - 200.0f) {
        /* NPC.cs 37898-37900. targetData.Center.Y (0 without a target). */
        npc->velocity.y -= 0.3f;
    }

    if (type == 139 && npc->ai[3] != 0.0f) {
        /* NPC.cs 37902-37945. Orbiting the mech queen is zenith-only. */
        if (mech_queen_up(sim)) {
            /* NPC.cs 37904-37927. */
            float spin_x = 26.0f * npc->ai[3];
            float spin_y = 0.0f;
            int32_t num9 = tr_f32_to_i32(npc->ai[2]);
            if (num9 < 0 || num9 >= 200) {
                /* NPC.FindFirstNPC(134). NPC.cs 73352-73360. */
                int32_t i;
                num9 = -1;
                for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
                    if (sim->npcs[i].active && sim->npcs[i].type == 134) {
                        num9 = i;
                        break;
                    }
                }
                npc->ai[2] = (float)num9;
                npc->net_update = 1;
            }
            if (num9 > -1) {
                const tr_tick_npc_t *q = &sim->npcs[num9];
                if (!q->active || q->type != 134) {
                    /* NPC.cs 37914-37918. */
                    npc->dont_take_damage = 0;
                    if (npc->ai[3] > 0.0f)
                        npc->net_update = 1;
                    npc->ai[3] = 0.0f;
                } else {
                    /* spinningpoint.RotatedBy(queen.rotation, queen.Center).
                     * Utils.cs 966-974. */
                    float qx = q->position.x + (float)(q->width / 2);
                    float qy = q->position.y + (float)(q->height / 2);
                    float cr = (float)cos((double)q->rotation);
                    float sr = (float)sin((double)q->rotation);
                    float vc = spin_x * cr - spin_y * sr;
                    float vs = spin_x * sr + spin_y * cr;
                    /* Entity.Center setter: position = value - (w/2, h/2). */
                    npc->position.x = qx + vc - (float)(npc->width / 2);
                    npc->position.y = qy + vs - (float)(npc->height / 2);
                    npc->velocity.x = q->velocity.x;
                    npc->velocity.y = q->velocity.y;
                    npc->dont_take_damage = 1;
                }
            } else {
                /* NPC.cs 37930-37936. */
                npc->dont_take_damage = 0;
                if (npc->ai[3] > 0.0f)
                    npc->net_update = 1;
                npc->ai[3] = 0.0f;
            }
        } else {
            /* NPC.cs 37929-37937. */
            npc->dont_take_damage = 0;
            if (npc->ai[3] > 0.0f)
                npc->net_update = 1;
            npc->ai[3] = 0.0f;
        }
    } else {
    if (type == 139)
        npc->dont_take_damage = 0;

    if (npc->velocity.x < num4) {
        npc->velocity.x += num2;
        if (flag4 && npc->velocity.x < 0.0f && num4 > 0.0f)
            npc->velocity.x += num2;
    } else if (npc->velocity.x > num4) {
        npc->velocity.x -= num2;
        if (flag4 && npc->velocity.x > 0.0f && num4 < 0.0f)
            npc->velocity.x -= num2;
    }
    if (npc->velocity.y < num5) {
        npc->velocity.y += num2;
        if (flag4 && npc->velocity.y < 0.0f && num5 > 0.0f)
            npc->velocity.y += num2;
    } else if (npc->velocity.y > num5) {
        npc->velocity.y -= num2;
        if (flag4 && npc->velocity.y > 0.0f && num5 < 0.0f)
            npc->velocity.y -= num2;
    }
    } /* NPC.cs 37946-37971 */

    if (type == 23) {
        if (num4 > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)num5, (double)num4);
        } else if (num4 < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)num5, (double)num4) + 3.14f;
        }
    } else if (type == 139) {
        /* Probe laser, light and facing. NPC.cs 37983-38028. */
        float num10 = 120.0f;
        int32_t num13, num14;
        npc->local_ai[0] += 1.0f;
        if (npc->ai[3] != 0.0f)
            npc->local_ai[0] += 2.0f;
        if (npc->just_hit)
            npc->local_ai[0] = 0.0f;
        if (mech_queen_up(sim)) {
            num10 = 360.0f; /* NPC.cs 37993-37994. */
        }
        if (sim->world.net_mode != 1 && npc->local_ai[0] >= num10) {
            npc->local_ai[0] = 0.0f;
            if (td_type != 0) {
                tr_collision_query_t cq;
                tr_collision_query_init(&cq, &sim->ck->world);
                cq.max_tiles_x = sim->world.max_tiles_x;
                cq.max_tiles_y = sim->world.max_tiles_y;
                cq.tile_solid = sim->world.tile_solid;
                cq.tile_solid_len = 699;
                cq.tile_solid_top = sim->world.tile_solid_top;
                cq.tile_solid_top_len = 699;
                if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                         npc->height, td_x, td_y, td_w, td_h)) {
                    /* GetAttackDamage_ForProjectiles(25, 22). NPC.cs 1188-1195. */
                    float amount = expert_mode(sim) ? 1.0f : 0.0f;
                    int32_t dmg = tr_f32_to_i32(25.0f + (22.0f - 25.0f) * amount);
                    int32_t slot = -1;
                    rc = tr_projectile_new(sim, vec_x, vec_y, num4, num5, 84, dmg, 0.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        num13 = (tr_f32_to_i32(npc->position.x) + npc->width / 2) / 16;
        num14 = (tr_f32_to_i32(npc->position.y) + npc->height / 2) / 16;
        if (tr_worldgen_in_world(num13, num14, 0, sim->world.max_tiles_x,
                                 sim->world.max_tiles_y)
            && !solid_tile(sim, num13, num14)) {
            /* NPC.cs 38016. */
            rc = tr_light_add(sim,
                              (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                              (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f),
                              0.3f, 0.1f, 0.05f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (num4 > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)num5, (double)num4);
        }
        if (num4 < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)num5, (double)num4) + 3.14f;
        }
    } else if (type == 6 || type == 94 || type == 173 || type == 619) {
        npc->rotation = (float)atan2((double)num5, (double)num4) - 1.57f;
    } else if (type == 42 || type == 176 || type == 205
               || (type >= 231 && type <= 235)) {
        /* NPC.cs 38031-38039. */
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
    } else {
        npc->rotation = (float)atan2((double)npc->velocity.y,
                                     (double)npc->velocity.x)
            - 1.57f;
    }

    if (type == 6 || type == 619 || type == 23 || type == 42 || type == 94
        || type == 139 || type == 173 || type == 176 || type == 205
        || type == 210 || type == 211 || (type >= 231 && type <= 235)) {
        float num15 = 0.7f;
        if (type == 6 || type == 173)
            num15 = 0.4f;
        if (npc->collide_x) {
            npc->net_update = 1;
            npc->velocity.x = npc->old_velocity.x * (0.0f - num15);
            if (npc->direction == -1 && npc->velocity.x > 0.0f
                && npc->velocity.x < 2.0f)
                npc->velocity.x = 2.0f;
            if (npc->direction == 1 && npc->velocity.x < 0.0f
                && npc->velocity.x > -2.0f)
                npc->velocity.x = -2.0f;
        }
        if (npc->collide_y) {
            npc->net_update = 1;
            npc->velocity.y = npc->old_velocity.y * (0.0f - num15);
            if (npc->velocity.y > 0.0f && (double)npc->velocity.y < 1.5)
                npc->velocity.y = 2.0f;
            if (npc->velocity.y < 0.0f && (double)npc->velocity.y > -1.5)
                npc->velocity.y = -2.0f;
        }
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        /* Dust.NewDust is presentation. dedServ / off-screen cull returns
         * before RNG (Dust.cs 158-165, GOAL.md D2). Next(20) still runs. */
        if (type == 619) {
            /* NPC.cs 38070-38073. */
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, npc->velocity.x * 0.2f, npc->velocity.y * 0.2f, 100, 0, 0, 0,
                                 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (type != 42 && type != 139 && type != 176 && type != 205
            && type != 210 && type != 211 && type != 252
            && (type < 231 || type > 235)
            && tr_rng_next_max(&sim->main_rand, 20, 38074u) == 0) {
            /* NPC.cs 38075-38081. Culled NewDust returns the shared dummy
             * slot, which still takes the velocity scale. */
            int32_t ds = 6000;
            int drc = tr_npc_dust_new(sim, npc->position.x,
                                      npc->position.y + (float)npc->height * 0.25f,
                                      npc->width,
                                      (int32_t)((float)npc->height * 0.5f),
                                      type == 173 ? 5 : 18, npc->velocity.x, 2.0f,
                                      75, npc->color.r, npc->color.g,
                                      npc->color.b, npc->color.a, npc->scale, &ds);

            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.1f);
            if (drc != TR_TICK_OK)
                return drc;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    } else if (type != 252 && tr_rng_next_max(&sim->main_rand, 40, 38086u) == 0) {
        /* NPC.cs 38086-38090. Culled dust; the dummy slot takes the scale. */
        int32_t ds = 6000;
        int drc = tr_npc_dust_new(sim, npc->position.x,
                                  npc->position.y + (float)npc->height * 0.25f,
                                  npc->width, (int32_t)((float)npc->height * 0.5f),
                                  5, npc->velocity.x, 2.0f, 0, 0, 0, 0, 0, 1.0f,
                                  &ds);

        if (drc == TR_TICK_OK)
            drc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.1f);
        if (drc != TR_TICK_OK)
            return drc;
    }

    if ((type == 6 || type == 94 || type == 173 || type == 619) && npc->wet) {
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.3f;
        if (npc->velocity.y < -2.0f)
            npc->velocity.y = -2.0f;
    }

    if (type == 205 && npc->wet) {
        /* NPC.cs 38101-38110. */
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 42 || type == 176 || (type >= 231 && type <= 235)) {
        /* Hornet stinger. NPC.cs 38112-38172 (critters lane). */
        if (npc->wet) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.95f;
            npc->velocity.y -= 0.5f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] == 101.0f)
            npc->ai[1] = 0.0f;
        if (sim->world.net_mode != 1) {
            const tr_tick_player_t *tp;
            int32_t tgt = npc->target;
            int valid;
            npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 5, 20, 38124u)
                * 0.1f * npc->scale;
            if (type == 176)
                npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 5, 20, 38126u)
                    * 0.1f * npc->scale;
            if (sim->world.get_good_world)
                npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 5, 20, 38129u)
                    * 0.1f * npc->scale;
            if (tgt < 0 || tgt >= 255 || tgt >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_005 hornet non-player target NPC.cs 38131");
            tp = &sim->players[tgt];
            /* targetData is GetTargetData(): None unless the target is an
             * active, living, non-ghost player (NPC.cs 795-800, 983-992;
             * critters lane). */
            valid = tp->active && !tp->dead && !tp->ghost;
            if (valid && tp->stealth == 0.0f && tp->item_animation == 0)
                npc->ai[1] = 0.0f;
            if (npc->ai[1] >= 130.0f && !valid) {
                npc->ai[1] = 0.0f;
            } else if (npc->ai[1] >= 130.0f) {
                tr_collision_query_t cq;
                int hit;
                tr_collision_query_init(&cq, &sim->ck->world);
                cq.max_tiles_x = sim->world.max_tiles_x;
                cq.max_tiles_y = sim->world.max_tiles_y;
                cq.tile_solid = sim->world.tile_solid;
                cq.tile_solid_len = 699;
                cq.tile_solid_top = sim->world.tile_solid_top;
                cq.tile_solid_top_len = 699;
                hit = tr_collision_can_hit(&cq, npc->position.x, npc->position.y,
                                            npc->width, npc->height, tp->position.x,
                                            tp->position.y, tp->width, tp->height);
                if (hit) {
                    float num20 = 8.0f;
                    float vx = npc->position.x + (float)npc->width * 0.5f;
                    float vy = npc->position.y + (float)(npc->height / 2);
                    float num21 = tp->position.x + (float)(tp->width / 2) - vx
                        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 38139u);
                    float num22 = tp->position.y + (float)(tp->height / 2) - vy
                        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 38140u);
                    if ((num21 < 0.0f && npc->velocity.x < 0.0f)
                        || (num21 > 0.0f && npc->velocity.x > 0.0f)) {
                        float num23 = (float)sqrt((double)(num21 * num21 + num22 * num22));
                        int32_t num24 = (int32_t)(10.0f * npc->scale);
                        int32_t slot = -1;
                        num23 = num20 / num23;
                        num21 *= num23;
                        num22 *= num23;
                        if (type == 176)
                            num24 = (int32_t)(30.0f * npc->scale);
                        rc = tr_projectile_new(sim, vx, vy, num21, num22, 55, num24, 0.0f,
                                               sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                               &slot);
                        if (rc != TR_TICK_OK)
                            return rc;
                        rc = tr_npc_projectile_from_npc(sim, npc, slot);
                        if (rc != TR_TICK_OK)
                            return rc;
                        if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                            sim->projectiles[slot].time_left = 300;
                        npc->ai[1] = 101.0f;
                        npc->net_update = 1;
                    } else {
                        npc->ai[1] = 0.0f;
                    }
                } else {
                    npc->ai[1] = 0.0f;
                }
            }
        }
    }
    if (type == 139 && flag2) {
        /* NPC.cs 38175-38187. num27 is 5 only with the mech queen up. */
        if ((npc->velocity.x > 0.0f && num4 > 0.0f) || (npc->velocity.x < 0.0f && num4 < 0.0f)) {
            if (fabsf(npc->velocity.x) < 12.0f)
                npc->velocity.x *= 1.05f;
        } else {
            npc->velocity.x *= 0.9f;
        }
    }
    if (type == 139 && npc->ai[2] == 0.0f && mech_queen_up(sim)) {
        /* NPC.cs 38189-38196. Fresh GetTargetData().Center (num4/num5 are
         * the aim vectors by this point). */
        float tcx = td_x + (float)td_w / 2.0f;
        float tcy = td_y + (float)td_h / 2.0f;
        float v2x = tcx - (npc->position.x + (float)(npc->width / 2));
        float v2y = tcy - (npc->position.y + (float)(npc->height / 2));
        float len = (float)sqrt((double)(v2x * v2x + v2y * v2y));
        if (len < 120.0f) {
            /* SafeNormalize(UnitY): zero/NaN falls back to (0, 1).
             * Utils.cs 1046-1052. */
            float nx = 0.0f;
            float ny = 1.0f;
            if (len > 0.0f) {
                nx = v2x / len;
                ny = v2y / len;
            }
            /* Entity.Center setter: position = value - (w/2, h/2). */
            npc->position.x = tcx - nx * 120.0f - (float)(npc->width / 2);
            npc->position.y = tcy - ny * 120.0f - (float)(npc->height / 2);
        }
    }

    if (sim->world.net_mode != 1) {
        if (sim->world.get_good_world && type == 6 && any_npcs(sim, 13)) {
            /* FTW: an Eater of Worlds in flight spawns Servants of the
             * Tail from its eaters. NPC.cs 38198-38209. */
            if (npc->just_hit)
                npc->local_ai[0] = 0.0f;
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] == 60.0f) {
                int32_t vt = npc->target;
                if (vt >= 0 && vt < 255 && vt < TR_TICK_SIM_PLAYER_CAP
                    && sim->players[vt].active && !sim->players[vt].dead) {
                    tr_collision_query_t cq;
                    const tr_tick_player_t *tp = &sim->players[vt];
                    tr_collision_query_init(&cq, &sim->ck->world);
                    cq.max_tiles_x = sim->world.max_tiles_x;
                    cq.max_tiles_y = sim->world.max_tiles_y;
                    cq.tile_solid = sim->world.tile_solid;
                    cq.tile_solid_len = 699;
                    cq.tile_solid_top = sim->world.tile_solid_top;
                    cq.tile_solid_top_len = 699;
                    if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                             npc->height, tp->position.x, tp->position.y,
                                             tp->width, tp->height)) {
                        int32_t sl = -1;
                        int rc5 = tr_npc_new(sim,
                                             tr_f32_to_i32(npc->position.x
                                                           + (float)(npc->width / 2)
                                                           + npc->velocity.x),
                                             tr_f32_to_i32(npc->position.y
                                                           + (float)(npc->height / 2)
                                                           + npc->velocity.y),
                                             666, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &sl);
                        if (rc5 != TR_TICK_OK)
                            return rc5;
                    }
                } else if (vt >= 300) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_005 type 6 NPC target NPC.cs 38204");
                }
                npc->local_ai[0] = 0.0f;
            }
        }
        if (type == 94 && !flag) {
            /* Vile Spit. NPC.cs 38211-38221 (critters lane). */
            if (npc->just_hit)
                npc->local_ai[0] = 0.0f;
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] == 180.0f) {
                int32_t vt = npc->target;
                if (vt >= 0 && vt < 255 && vt < TR_TICK_SIM_PLAYER_CAP
                    && sim->players[vt].active && !sim->players[vt].dead) {
                    tr_collision_query_t cq;
                    const tr_tick_player_t *tp = &sim->players[vt];
                    tr_collision_query_init(&cq, &sim->ck->world);
                    cq.max_tiles_x = sim->world.max_tiles_x;
                    cq.max_tiles_y = sim->world.max_tiles_y;
                    cq.tile_solid = sim->world.tile_solid;
                    cq.tile_solid_len = 699;
                    cq.tile_solid_top = sim->world.tile_solid_top;
                    cq.tile_solid_top_len = 699;
                    if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                             npc->height, tp->position.x, tp->position.y,
                                             tp->width, tp->height)) {
                        int32_t sl = -1;
                        int rc5 = tr_npc_new(sim,
                                             tr_f32_to_i32(npc->position.x
                                                           + (float)(npc->width / 2)
                                                           + npc->velocity.x),
                                             tr_f32_to_i32(npc->position.y
                                                           + (float)(npc->height / 2)
                                                           + npc->velocity.y),
                                             112, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &sl);
                        if (rc5 != TR_TICK_OK)
                            return rc5;
                    }
                } else if (vt >= 300) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_005 Corruptor NPC target NPC.cs 38216");
                }
                npc->local_ai[0] = 0.0f;
            }
        }
        if (type == 619 && !flag) {
            /* Blood Squid spit. NPC.cs 38224-38248. */
            int32_t vt = npc->target;

            if (npc->just_hit)
                npc->local_ai[0] += 10.0f;
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] >= 120.0f) {
                const tr_tick_player_t *tp = (vt >= 0 && vt < 255 && vt < TR_TICK_SIM_PLAYER_CAP)
                    ? &sim->players[vt] : NULL;
                int hit = 0;

                if (vt >= 300)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_005 Blood Squid NPC target NPC.cs 38229");
                if (tp && tp->active && !tp->dead && !tp->ghost) {
                    tr_collision_query_t cq;

                    tr_collision_query_init(&cq, &sim->ck->world);
                    cq.max_tiles_x = sim->world.max_tiles_x;
                    cq.max_tiles_y = sim->world.max_tiles_y;
                    cq.tile_solid = sim->world.tile_solid;
                    cq.tile_solid_len = 699;
                    cq.tile_solid_top = sim->world.tile_solid_top;
                    cq.tile_solid_top_len = 699;
                    hit = tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                               npc->height, tp->position.x, tp->position.y,
                                               tp->width, tp->height);
                }
                if (hit) {
                    float ncx = npc->position.x + (float)(npc->width / 2);
                    float ncy = npc->position.y + (float)(npc->height / 2);
                    float tcx = tp->position.x + (float)(tp->width / 2);
                    float tcy = tp->position.y + (float)(tp->height / 2);
                    float dx = ncx - tcx, dy = ncy - tcy;

                    if ((float)sqrt((double)(dx * dx + dy * dy)) < 400.0f) {
                        float vx = tcx - ncx, vy = tp->position.y - ncy, inv;
                        int32_t ps = 1000, rx, ry;
                        int rc6;

                        /* DirectionTo(target.Center.X, target.Position.Y). */
                        inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                        npc->velocity.x = -(vx * inv) * 5.0f;
                        npc->velocity.y = -(vy * inv) * 5.0f;
                        npc->net_update = 1;
                        npc->local_ai[0] = 0.0f;
                        rx = tr_rng_next_range(&sim->main_rand, -100, 101, 38240u);
                        ry = tr_rng_next_range(&sim->main_rand, -100, 101, 38240u);
                        vx = tcx + (float)rx - ncx;
                        vy = tp->position.y + (float)ry - ncy;
                        inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                        rc6 = tr_projectile_new(sim, ncx, ncy, vx * inv * 15.0f, vy * inv * 15.0f,
                                                811, 35, 1.0f, sim->world.my_player, 0.0f, 0.0f,
                                                0.0f, &ps);
                        if (rc6 == TR_TICK_OK)
                            rc6 = tr_npc_projectile_from_npc(sim, npc, ps);
                        if (rc6 != TR_TICK_OK)
                            return rc6;
                    } else {
                        npc->local_ai[0] = 50.0f;
                    }
                } else {
                    npc->local_ai[0] = 50.0f;
                }
            }
        }
    }

    if ((is_it_day(sim) && type != 173 && type != 619 && type != 6
         && type != 23 && type != 42 && type != 94 && type != 176
         && type != 205 && type != 210 && type != 211 && type != 252
         && (type < 231 || type > 235))
        || flag) {
        npc->velocity.y -= num2 * 2.0f;
        encourage_despawn(npc, 10);
    }

    if (((npc->velocity.x > 0.0f && npc->old_velocity.x < 0.0f)
         || (npc->velocity.x < 0.0f && npc->old_velocity.x > 0.0f)
         || (npc->velocity.y > 0.0f && npc->old_velocity.y < 0.0f)
         || (npc->velocity.y < 0.0f && npc->old_velocity.y > 0.0f))
        && !npc->just_hit)
        npc->net_update = 1;

    return TR_TICK_OK;
}
