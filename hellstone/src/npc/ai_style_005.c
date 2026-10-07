/* Exact port of NPC.AI_005_EaterOfSouls for census style-5 types.
 * Oracle: NPC.cs 37702-38257. Census ai_styles.json style=5.
 * Fixtures reach type 6 (Eater of Souls) and type 23 (Meteor Head).
 * Other registered types fail closed at the first unreached branch. */

#include "terraria/npc/npc_ai.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/collision_query.h"

#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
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
    /* Main.expertMode. Main.cs 2661-2673. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54530. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static float snap8(float v)
{
    /* (int)(v / 8f) * 8. NPC.cs 37846-37849. */
    return (float)(tr_f32_to_i32(v / 8.0f) * 8);
}

int tr_npc_ai_style_005(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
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

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_005 has no sim");

    type = npc->type;

    /* NPC.cs 37704-37706. target <= 255 is the decompiled predicate and
     * always retargets a player-slot target. */
    if (type == 210 || type == 211) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TargetClosestNonBees NPC.cs 37705");
    }
    if (npc->target < 0 || npc->target <= 255) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 NPC target NPC.cs 37705");
    }

    if (type == 619) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 619 NPC.cs 37708");
    }

    /* GetTargetData. NPC.cs 37745-37748 / 983-991. */
    ti = npc->target;
    if (ti < 0 || ti >= 255 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    flag = 0;
    if (!pl->active || pl->dead || pl->ghost) {
        num4 = 0.0f;
        num5 = 0.0f;
    } else {
        /* NPCTargetType.Player. NPCAimedTarget(Player). */
        flag = pl->dead ? 1 : 0;
        num4 = pl->position.x + (float)(pl->width / 2);
        num5 = pl->position.y + (float)(pl->height / 2);
    }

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
        if (type == 173) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_005 type 173 NPC.cs 37752");
        }
    } else if (type == 94) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 94 NPC.cs 37763");
    } else if (type == 252) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 252 NPC.cs 37771");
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 205 NPC.cs 37799");
    } else if (type == 176) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 176 NPC.cs 37803");
    } else if (type == 23) {
        num = 1.0f;
        num2 = 0.03f;
    } else if (type == 5) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 5 NPC.cs 37811");
    } else if (type == 210 || type == 211) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 bee NPC.cs 37815");
    } else if (type == 139 && sim->world.zenith_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 139 zenith NPC.cs 37839");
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
    }

    if (type == 139 && npc->ai[3] != 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 139 ai[3] NPC.cs 37902");
    }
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

    if (type == 23) {
        if (num4 > 0.0f) {
            npc->sprite_direction = 1;
            npc->rotation = (float)atan2((double)num5, (double)num4);
        } else if (num4 < 0.0f) {
            npc->sprite_direction = -1;
            npc->rotation = (float)atan2((double)num5, (double)num4) + 3.14f;
        }
    } else if (type == 139) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 139 rotation NPC.cs 37983");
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
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_005 type 619 dust NPC.cs 38070");
        }
        if (type != 42 && type != 139 && type != 176 && type != 205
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 205 wet NPC.cs 38101");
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
            /* targetData.Type == Player for any target below 255. */
            if (tp->stealth == 0.0f && tp->item_animation == 0)
                npc->ai[1] = 0.0f;
            if (npc->ai[1] >= 130.0f) {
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
    if (type == 139) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_005 type 139 probe NPC.cs 38175");
    }

    if (sim->world.net_mode != 1) {
        if (sim->world.get_good_world && type == 6) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_005 getGoodWorld type 6 NPC.cs 38198");
        }
        if (type == 94 && !flag) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_005 type 94 spawn NPC.cs 38211");
        }
        if (type == 619 && !flag) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_005 type 619 spit NPC.cs 38224");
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
