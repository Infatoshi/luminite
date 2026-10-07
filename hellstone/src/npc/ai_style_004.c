/* Exact port of the inline aiStyle 4 body (Eye of Cthulhu).
 * Oracle: NPC.cs 13064-13775. Census ai_styles.json style=4 type 4.
 * Fixtures reach phase-1 hover (ai[0]==0, ai[1]==0), charge wind-up
 * (ai[1]==1), the first charge tick, and mid-charge (ai[1]==2).
 * Classic transform (ai[0]==1/2), phase 2 (ai[0]==3) and day/dead despawn
 * are ported (critters lane); expert dash states stay fail-closed. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <stddef.h>

static const int32_t k_style4_types[] = {
    4
};

int tr_npc_style4_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style4_types) / sizeof(k_style4_types[0]); i++) {
        if (k_style4_types[i] == type)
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

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54530. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_newdust_culled(const tr_tick_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen)
        return 1;
    if (sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
}

static void seek_xy(tr_tick_npc_t *npc, float want_x, float want_y, float acc)
{
    /* NPC.cs 13174-13194 / 13469-13489. X then Y, extra step when reversing. */
    if (npc->velocity.x < want_x) {
        npc->velocity.x += acc;
        if (npc->velocity.x < 0.0f && want_x > 0.0f)
            npc->velocity.x += acc;
    } else if (npc->velocity.x > want_x) {
        npc->velocity.x -= acc;
        if (npc->velocity.x > 0.0f && want_x < 0.0f)
            npc->velocity.x -= acc;
    }
    if (npc->velocity.y < want_y) {
        npc->velocity.y += acc;
        if (npc->velocity.y < 0.0f && want_y > 0.0f)
            npc->velocity.y += acc;
    } else if (npc->velocity.y > want_y) {
        npc->velocity.y -= acc;
        if (npc->velocity.y > 0.0f && want_y < 0.0f)
            npc->velocity.y -= acc;
    }
}

static float rand_spread(tr_tick_sim_t *sim, uint32_t site)
{
    /* (float)Main.rand.Next(-30, 31) * 0.2f */
    return (float)tr_rng_next_range(&sim->main_rand, -30, 31, site) * 0.2f;
}

static int transform_tick(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Spin up, shed the eye, spin down. NPC.cs 13331-13421. */
    int rc;
    int32_t ds;
    float vx;
    float vy;

    if (npc->ai[0] == 1.0f || npc->ai[3] == 1.0f) {
        npc->ai[2] += 0.005f;
        if ((double)npc->ai[2] > 0.5)
            npc->ai[2] = 0.5f;
    } else {
        npc->ai[2] -= 0.005f;
        if (npc->ai[2] < 0.0f)
            npc->ai[2] = 0.0f;
    }
    npc->rotation += npc->ai[2];
    npc->ai[1] += 1.0f;
    if (sim->world.get_good_world)
        npc->reflects_projectiles = 1;
    if (expert_mode(sim))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_004 expert transform servants NPC.cs 13355");

    if (npc->ai[1] >= 100.0f) {
        if (npc->ai[3] == 1.0f) {
            npc->ai[3] = 0.0f;
            npc->ai[1] = 0.0f;
        } else {
            npc->ai[0] += 1.0f;
            npc->ai[1] = 0.0f;
            if (npc->ai[0] == 3.0f) {
                npc->ai[2] = 0.0f;
            } else {
                /* NPC.cs 13396-13405. Gores 8, 7, 6 twice; X roll then Y roll. */
                int k;
                static const int32_t gores[3] = {8, 7, 6};
                for (k = 0; k < 2; k++) {
                    int g;
                    for (g = 0; g < 3; g++) {
                        vx = rand_spread(sim, 13399u);
                        vy = rand_spread(sim, 13399u);
                        rc = tr_npc_gore_new(sim, npc->position.x, npc->position.y, vx, vy,
                                             gores[g], 1.0f, NULL);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                for (k = 0; k < 20; k++) {
                    vx = rand_spread(sim, 13403u);
                    vy = rand_spread(sim, 13403u);
                    ds = 6000;
                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 5, vx, vy, 0, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    /* NPC.cs 13412. */
    vx = rand_spread(sim, 13411u);
    vy = rand_spread(sim, 13411u);
    ds = 6000;
    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                         5, vx, vy, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    npc->velocity.x *= 0.98f;
    npc->velocity.y *= 0.98f;
    if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
        npc->velocity.x = 0.0f;
    if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
        npc->velocity.y = 0.0f;
    return TR_TICK_OK;
}

static int phase2_tick(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       tr_tick_player_t *pl, float num7)
{
    /* Mouth phase, classic only. NPC.cs 13423-13772. Expert-only states
     * 3/4/5 (dash chains, flag2/flag3) stay fail-closed. */
    float good = sim->world.get_good_world ? 1.0f : 0.0f;

    if (expert_mode(sim))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_004 expert phase 2 NPC.cs 13425");
    if (npc->strength_multiplier != 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented journey GetAttackDamage NPC.cs 1182");
    npc->defense = 0;
    /* NPC.cs 13436-13437. Classic Lerp(23, 18, 0) = 23, then ScaledByStrength. */
    npc->damage = tr_f32_to_i32((float)23 * 1.0f * npc->strength_multiplier);

    if (npc->ai[1] == 0.0f) {
        float num39 = 6.0f;
        float num40 = 0.07f;
        float vec_x = npc->position.x + (float)npc->width * 0.5f;
        float vec_y = npc->position.y + (float)npc->height * 0.5f;
        float num41 = pl->position.x + (float)(pl->width / 2) - vec_x;
        float num42 = pl->position.y + (float)(pl->height / 2) - 120.0f - vec_y;
        float num43 = (float)sqrt((double)(num41 * num41 + num42 * num42));
        if (good != 0.0f) {
            num39 += 1.0f;
            num40 += 0.1f;
        }
        num43 = num39 / num43;
        num41 *= num43;
        num42 *= num43;
        seek_xy(npc, num41, num42, num40);
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 200.0f) {
            npc->ai[1] = 1.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->target = 255;
            npc->net_update = 1;
        }
    } else if (npc->ai[1] == 1.0f) {
        /* NPC.cs 13509-13530. */
        float num44 = 6.8f;
        float vec_x;
        float vec_y;
        float num45;
        float num46;
        float num47;
        npc->rotation = num7;
        if (good != 0.0f)
            num44 *= 1.2f;
        vec_x = npc->position.x + (float)npc->width * 0.5f;
        vec_y = npc->position.y + (float)npc->height * 0.5f;
        num45 = pl->position.x + (float)(pl->width / 2) - vec_x;
        num46 = pl->position.y + (float)(pl->height / 2) - vec_y;
        num47 = (float)sqrt((double)(num45 * num45 + num46 * num46));
        num47 = num44 / num47;
        npc->velocity.x = num45 * num47;
        npc->velocity.y = num46 * num47;
        npc->ai[1] = 2.0f;
        npc->net_update = 1;
        if (npc->net_spam > 10)
            npc->net_spam = 10;
    } else if (npc->ai[1] == 2.0f) {
        /* NPC.cs 13532-13580. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 40.0f) {
            npc->velocity.x *= 0.97f;
            npc->velocity.y *= 0.97f;
            if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
                npc->velocity.y = 0.0f;
        } else {
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x) - 1.57f;
        }
        if (npc->ai[2] >= 130.0f) {
            npc->ai[3] += 1.0f;
            npc->ai[2] = 0.0f;
            npc->target = 255;
            npc->rotation = num7;
            if (npc->ai[3] >= 3.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
                if (npc->net_spam > 10)
                    npc->net_spam = 10;
            } else {
                npc->ai[1] = 1.0f;
            }
        }
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_004 expert dash state NPC.cs 13581");
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_004(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;
    int need_target;
    int dead;
    int expert;
    int good;
    float num4;
    float num5;
    float num6;
    float num7;
    float num8;
    float dust_x;
    float dust_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_004 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_004 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style4_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=4 NPC.cs 13064",
                                (int)type);

    expert = expert_mode(sim);
    good = sim->world.get_good_world ? 1 : 0;

    /* NPC.cs 13066-13076. flag2/flag3 enrage is phase 2 only; still computed. */
    num4 = 20.0f;
    if (expert && (double)npc->life < (double)npc->life_max * 0.04)
        num4 = 10.0f;
    (void)num4;

    /* NPC.cs 13078-13079. */
    need_target = 0;
    ti = npc->target;
    if (ti < 0 || ti == 255)
        need_target = 1;
    else {
        pl = player_at(sim, ti);
        if (!pl || pl->dead || !pl->active)
            need_target = 1;
    }
    if (need_target) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_004 missing player NPC.cs 13081");

    dead = pl->dead ? 1 : 0;
    /* NPC.cs 13082-13088. */
    num5 = npc->position.x + (float)(npc->width / 2)
        - pl->position.x - (float)(pl->width / 2);
    num6 = npc->position.y + (float)npc->height - 59.0f
        - pl->position.y - (float)(pl->height / 2);
    num7 = (float)atan2((double)num6, (double)num5) + 1.57f;
    if (num7 < 0.0f)
        num7 += 6.283f;
    else if ((double)num7 > 6.283)
        num7 -= 6.283f;

    /* NPC.cs 13090-13113. */
    num8 = 0.0f;
    if (npc->ai[0] == 0.0f && npc->ai[1] == 0.0f)
        num8 = 0.02f;
    if (npc->ai[0] == 0.0f && npc->ai[1] == 2.0f && npc->ai[2] > 40.0f)
        num8 = 0.05f;
    if (npc->ai[0] == 3.0f && npc->ai[1] == 0.0f)
        num8 = 0.05f;
    if (npc->ai[0] == 3.0f && npc->ai[1] == 2.0f && npc->ai[2] > 40.0f)
        num8 = 0.08f;
    if (npc->ai[0] == 3.0f && npc->ai[1] == 4.0f && npc->ai[2] > num4)
        num8 = 0.15f;
    if (npc->ai[0] == 3.0f && npc->ai[1] == 5.0f)
        num8 = 0.05f;
    if (expert)
        num8 *= 1.5f;
    if (expert && (double)npc->life < (double)npc->life_max * 0.04)
        num8 = 0.0f;

    /* NPC.cs 13115-13137. Rotation toward the player. */
    if (npc->rotation < num7) {
        if ((double)(num7 - npc->rotation) > 3.1415)
            npc->rotation -= num8;
        else
            npc->rotation += num8;
    } else if (npc->rotation > num7) {
        if ((double)(npc->rotation - num7) > 3.1415)
            npc->rotation += num8;
        else
            npc->rotation -= num8;
    }
    if (npc->rotation > num7 - num8 && npc->rotation < num7 + num8)
        npc->rotation = num7;
    if (npc->rotation < 0.0f)
        npc->rotation += 6.283f;
    else if ((double)npc->rotation > 6.283)
        npc->rotation -= 6.283f;
    if (npc->rotation > num7 - num8 && npc->rotation < num7 + num8)
        npc->rotation = num7;

    /* NPC.cs 13139-13143. Next(5) always. Dust.NewDust is culled under
     * netMode 2 / off-screen with no further RNG. Dummy dust[6000] writes
     * are presentation. */
    if (tr_rng_next_max(&sim->main_rand, 5, 13139u) == 0) {
        dust_x = npc->position.x;
        dust_y = npc->position.y + (float)npc->height * 0.25f;
        if (!dust_newdust_culled(sim, dust_x, dust_y))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen NPC.cs 13140");
        /* The velocity writes land on the culled dummy slot (critters lane). */
        {
            int rc4 = tr_npc_dust_scale_velocity(sim, 6000, 0.5f, 0.1f);
            if (rc4 != TR_TICK_OK)
                return rc4;
        }
    }

    npc->reflects_projectiles = 0;
    /* NPC.cs 13146-13150. Day / dead despawn. */
    if (is_it_day(sim) || dead) {
        npc->velocity.y -= 0.04f;
        tr_npc_encourage_despawn(npc, 10);
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 1.0f || npc->ai[0] == 2.0f)
        return transform_tick(sim, npc);
    if (npc->ai[0] != 0.0f)
        return phase2_tick(sim, npc, pl, num7);

    /* Phase 1. NPC.cs 13152-13328. */
    if (npc->ai[1] == 0.0f) {
        float num10 = 5.0f;
        float num11 = 0.04f;
        float vec_x;
        float vec_y;
        float num12;
        float num13;
        float num14;
        float num15;
        float num16;

        if (expert) {
            num11 = 0.15f;
            num10 = 7.0f;
        }
        if (good) {
            num11 += 0.05f;
            num10 += 1.0f;
        }
        /* NPC.cs 13166-13173. Hover point is 200px above the player. */
        vec_x = npc->position.x + (float)npc->width * 0.5f;
        vec_y = npc->position.y + (float)npc->height * 0.5f;
        num12 = pl->position.x + (float)(pl->width / 2) - vec_x;
        num13 = pl->position.y + (float)(pl->height / 2) - 200.0f - vec_y;
        num14 = (float)sqrt((double)(num12 * num12 + num13 * num13));
        num15 = num14;
        num14 = num10 / num14;
        num12 *= num14;
        num13 *= num14;
        seek_xy(npc, num12, num13, num11);

        npc->ai[2] += 1.0f;
        num16 = 600.0f;
        if (expert)
            num16 *= 0.35f;
        if (npc->ai[2] >= num16) {
            npc->ai[1] = 1.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->target = 255;
            npc->net_update = 1;
        } else if ((npc->position.y + (float)npc->height < pl->position.y
                    && num15 < 500.0f)
                   || (expert && num15 < 500.0f)) {
            if (!pl->dead)
                npc->ai[3] += 1.0f;
            {
                float num17 = 110.0f;
                if (expert)
                    num17 *= 0.4f;
                if (good)
                    num17 *= 0.8f;
                if (npc->ai[3] >= num17) {
                    /* Servant of Cthulhu. NPC.cs 13219-13247 (critters lane).
                     * Sound and the ten culled dusts draw no Main.rand. */
                    float num18 = expert ? 6.0f : 5.0f;
                    float num19 = pl->position.x + (float)(pl->width / 2) - vec_x;
                    float num20 = pl->position.y + (float)(pl->height / 2) - vec_y;
                    float num21 = (float)sqrt((double)(num19 * num19 + num20 * num20));
                    float v3x;
                    float v3y;
                    float v2x;
                    float v2y;
                    npc->ai[3] = 0.0f;
                    npc->rotation = num7;
                    num21 = num18 / num21;
                    v3x = num19 * num21;
                    v3y = num20 * num21;
                    v2x = vec_x + v3x * 10.0f;
                    v2y = vec_y + v3y * 10.0f;
                    if (sim->world.net_mode != 1) {
                        int32_t slot = -1;
                        int rc2 = tr_npc_new(sim, tr_f32_to_i32(v2x), tr_f32_to_i32(v2y), 5, 0,
                                             0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                        if (rc2 != TR_TICK_OK)
                            return rc2;
                        if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                            sim->npcs[slot].velocity.x = v3x;
                            sim->npcs[slot].velocity.y = v3y;
                        }
                    }
                    {
                        int k;
                        for (k = 0; k < 10; k++) {
                            int32_t ds = 6000;
                            int rc3 = tr_npc_dust_new(sim, v2x, v2y, 20, 20, 5, v3x * 0.4f,
                                                      v3y * 0.4f, 0, 0, 0, 0, 0, 1.0f, &ds);
                            if (rc3 != TR_TICK_OK)
                                return rc3;
                        }
                    }
                }
            }
        }
    } else if (npc->ai[1] == 1.0f) {
        float num23 = 6.0f;
        float vec_x;
        float vec_y;
        float num24;
        float num25;
        float num26;

        /* NPC.cs 13251-13270. Charge wind-up: snap rotation, write velocity. */
        npc->rotation = num7;
        if (expert)
            num23 = 7.0f;
        if (good)
            num23 += 1.0f;
        vec_x = npc->position.x + (float)npc->width * 0.5f;
        vec_y = npc->position.y + (float)npc->height * 0.5f;
        num24 = pl->position.x + (float)(pl->width / 2) - vec_x;
        num25 = pl->position.y + (float)(pl->height / 2) - vec_y;
        num26 = (float)sqrt((double)(num24 * num24 + num25 * num25));
        num26 = num23 / num26;
        npc->velocity.x = num24 * num26;
        npc->velocity.y = num25 * num26;
        npc->ai[1] = 2.0f;
        npc->net_update = 1;
        if (npc->net_spam > 10)
            npc->net_spam = 10;
    } else if (npc->ai[1] == 2.0f) {
        int num27;

        /* NPC.cs 13272-13311. Charge. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 40.0f) {
            npc->velocity.x *= 0.98f;
            npc->velocity.y *= 0.98f;
            if (expert) {
                npc->velocity.x *= 0.985f;
                npc->velocity.y *= 0.985f;
            }
            if (good) {
                npc->velocity.x *= 0.99f;
                npc->velocity.y *= 0.99f;
            }
            if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
                npc->velocity.y = 0.0f;
        } else {
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x)
                - 1.57f;
        }
        num27 = 150;
        if (expert)
            num27 = 100;
        if (good)
            num27 -= 15;
        if (npc->ai[2] >= (float)num27) {
            npc->ai[3] += 1.0f;
            npc->ai[2] = 0.0f;
            npc->target = 255;
            npc->rotation = num7;
            if (npc->ai[3] >= 3.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[3] = 0.0f;
            } else {
                npc->ai[1] = 1.0f;
            }
        }
    }

    /* NPC.cs 13314-13326. Half-life transform. Full-life fixtures skip it. */
    {
        float num28 = 0.5f;
        if (expert)
            num28 = 0.65f;
        if ((float)npc->life < (float)npc->life_max * num28) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
            if (npc->net_spam > 10)
                npc->net_spam = 10;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style4(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* VanillaFindFrame Eye of Cthulhu. NPC.cs 58376-58395.
     * dedServ keeps frame height 1. NPC.cs 50535-50547. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style4_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-4 type NPC.cs 58376");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter < 7.0) {
        npc->frame.y = 0;
    } else if (npc->frame_counter < 14.0) {
        npc->frame.y = num;
    } else if (npc->frame_counter < 21.0) {
        npc->frame.y = num * 2;
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
    }
    if (npc->ai[0] > 1.0f)
        npc->frame.y += num * 3;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
