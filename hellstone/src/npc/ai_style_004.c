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
    {
        /* NPC.cs 13348-13381: expert servants every num29 ticks while spinning. */
        int32_t num29 = 20;

        if (sim->world.get_good_world && npc->life < npc->life_max / 3)
            num29 = 10;
        if (expert_mode(sim) && fmodf(npc->ai[1], (float)num29) == 0.0f) {
            float num30 = 5.0f;
            float v5x = npc->position.x + (float)npc->width * 0.5f;
            float v5y = npc->position.y + (float)npc->height * 0.5f;
            float num31 = (float)tr_rng_next_range(&sim->main_rand, -200, 200, 13355u);
            float num32 = (float)tr_rng_next_range(&sim->main_rand, -200, 200, 13356u);
            float num33, v7x, v7y, v6x, v6y;
            int k;

            if (sim->world.get_good_world) {
                num31 *= 3.0f;
                num32 *= 3.0f;
            }
            num33 = (float)sqrt((double)(num31 * num31 + num32 * num32));
            num33 = num30 / num33;
            v7x = num31 * num33;
            v7y = num32 * num33;
            v6x = v5x + v7x * 10.0f;
            v6y = v5y + v7y * 10.0f;
            if (sim->world.net_mode != 1) {
                int32_t slot = -1;

                rc = tr_npc_new(sim, tr_f32_to_i32(v6x), tr_f32_to_i32(v6y), 5, 0, 0.0f, 0.0f,
                                0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
                    sim->npcs[slot].velocity.x = v7x;
                    sim->npcs[slot].velocity.y = v7y;
                }
            }
            for (k = 0; k < 10; k++) {
                ds = 6000;
                rc = tr_npc_dust_new(sim, v6x, v6y, 20, 20, 5, v7x * 0.4f, v7y * 0.4f, 0, 0, 0,
                                     0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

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
                       tr_tick_player_t *pl, float num7, float num4)
{
    /* Mouth phase. NPC.cs 13423-13772, classic and expert (states 3/4/5 are
     * the expert dash chain, flag2 / flag3 the low-life enrage). */
    float good = sim->world.get_good_world ? 1.0f : 0.0f;
    int expert = expert_mode(sim);
    int flag2 = expert && (double)npc->life < (double)npc->life_max * 0.12;
    int flag3 = expert && (double)npc->life < (double)npc->life_max * 0.04;
    int32_t num37 = 23, num38 = 18;
    int rc;

    if (npc->strength_multiplier != 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented journey GetAttackDamage NPC.cs 1182");
    npc->defense = 0;
    if (expert) {
        if (flag2)
            npc->defense = -15;
        if (flag3) {
            num38 = 20;
            npc->defense = -30;
        }
    }
    /* GetAttackDamage_LerpBetweenFinalValues then ScaledByStrength (NPC.cs 1179-1185). */
    {
        /* ScaledByStrength: (int)(dmg * GameModeInfo.EnemyDamageMultiplier
         * * strengthMultiplier), NPC.cs 1168; GameModeData.cs 9-35. */
        float amount = expert ? 1.0f : 0.0f;
        int32_t d = (int32_t)((float)num37 + ((float)num38 - (float)num37) * amount);

        npc->damage = tr_f32_to_i32((float)d * tr_npc_enemy_damage_multiplier(sim)
                                    * npc->strength_multiplier);
    }
    if (npc->ai[1] == 0.0f && flag2)
        npc->ai[1] = 5.0f;

    if (npc->ai[1] == 0.0f) {
        float num39 = 6.0f;
        float num40 = 0.07f;
        float vec_x = npc->position.x + (float)npc->width * 0.5f;
        float vec_y = npc->position.y + (float)npc->height * 0.5f;
        float num41 = pl->position.x + (float)(pl->width / 2) - vec_x;
        float num42 = pl->position.y + (float)(pl->height / 2) - 120.0f - vec_y;
        float num43 = (float)sqrt((double)(num41 * num41 + num42 * num42));

        if (num43 > 400.0f && expert) {
            num39 += 1.0f;
            num40 += 0.05f;
            if (num43 > 600.0f) {
                num39 += 1.0f;
                num40 += 0.05f;
                if (num43 > 800.0f) {
                    num39 += 1.0f;
                    num40 += 0.05f;
                }
            }
        }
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
            if (expert && (double)npc->life < (double)npc->life_max * 0.35)
                npc->ai[1] = 3.0f;
            npc->target = 255;
            npc->net_update = 1;
        }
        if (expert && flag3) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
            npc->ai[1] = 3.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] -= 1000.0f;
        }
    } else if (npc->ai[1] == 1.0f) {
        /* NPC.cs 13509-13530. */
        float num44 = 6.8f;
        float vec_x, vec_y, num45, num46, num47;

        npc->rotation = num7;
        if (expert && npc->ai[3] == 1.0f)
            num44 *= 1.15f;
        if (expert && npc->ai[3] == 2.0f)
            num44 *= 1.3f;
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
        float num48 = 40.0f;
        int32_t num49 = 130;

        npc->ai[2] += 1.0f;
        if (expert)
            num48 = 50.0f;
        if (npc->ai[2] >= num48) {
            npc->velocity.x *= 0.97f;
            npc->velocity.y *= 0.97f;
            if (expert) {
                npc->velocity.x *= 0.98f;
                npc->velocity.y *= 0.98f;
            }
            if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
                npc->velocity.y = 0.0f;
        } else {
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x) - 1.57f;
        }
        if (expert)
            num49 = 90;
        if (npc->ai[2] >= (float)num49) {
            npc->ai[3] += 1.0f;
            npc->ai[2] = 0.0f;
            npc->target = 255;
            npc->rotation = num7;
            if (npc->ai[3] >= 3.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[3] = 0.0f;
                if (expert && sim->world.net_mode != 1
                    && (double)npc->life < (double)npc->life_max * 0.5) {
                    npc->ai[1] = 3.0f;
                    npc->ai[3] += (float)tr_rng_next_range(&sim->main_rand, 1, 4, 13566u);
                }
                npc->net_update = 1;
                if (npc->net_spam > 10)
                    npc->net_spam = 10;
            } else {
                npc->ai[1] = 1.0f;
            }
        }
    } else if (npc->ai[1] == 3.0f) {
        /* NPC.cs 13581-13676. */
        float ncy = npc->position.y + (float)(npc->height / 2);
        float pcy = pl->position.y + (float)(pl->height / 2);

        if (npc->ai[3] == 4.0f && flag2 && ncy > pcy) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
            if (npc->net_spam > 10)
                npc->net_spam = 10;
        } else if (sim->world.net_mode != 1) {
            float num50 = 20.0f, num51, num52, num53, num54, num55;
            float vec_x = npc->position.x + (float)npc->width * 0.5f;
            float vec_y = npc->position.y + (float)npc->height * 0.5f;
            tr_tick_player_t *tp;

            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            tp = player_at(sim, npc->target);
            if (!tp)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_004 target NPC.cs 13594");
            num51 = tp->position.x + (float)(tp->width / 2) - vec_x;
            num52 = tp->position.y + (float)(tp->height / 2) - vec_y;
            num53 = fabsf(tp->velocity.x) + fabsf(tp->velocity.y) / 4.0f;
            num53 += 10.0f - num53;
            if (num53 < 5.0f)
                num53 = 5.0f;
            if (num53 > 15.0f)
                num53 = 15.0f;
            if (npc->ai[2] == -1.0f && !flag3) {
                num53 *= 4.0f;
                num50 *= 1.3f;
            }
            if (flag3)
                num53 *= 2.0f;
            num51 -= tp->velocity.x * num53;
            num52 -= tp->velocity.y * num53 / 4.0f;
            num51 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 13614u) * 0.01f;
            num52 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 13615u) * 0.01f;
            if (flag3) {
                num51 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 13617u) * 0.01f;
                num52 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 13618u) * 0.01f;
            }
            num54 = (float)sqrt((double)(num51 * num51 + num52 * num52));
            num55 = num54;
            num54 = num50 / num54;
            npc->velocity.x = num51 * num54;
            npc->velocity.y = num52 * num54;
            npc->velocity.x += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 13625u) * 0.1f;
            npc->velocity.y += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 13626u) * 0.1f;
            {
                float ccx = npc->position.x + (float)(npc->width / 2);
                float ccy = npc->position.y + (float)(npc->height / 2);
                float tcx = tp->position.x + (float)(tp->width / 2);
                float tcy = tp->position.y + (float)(tp->height / 2);

                if (flag3) {
                    float num56, num57, inv;

                    npc->velocity.x += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 13628u) * 0.1f;
                    npc->velocity.y += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 13629u) * 0.1f;
                    num56 = fabsf(npc->velocity.x);
                    num57 = fabsf(npc->velocity.y);
                    if (ccx > tcx)
                        num57 *= -1.0f;
                    if (ccy > tcy)
                        num56 *= -1.0f;
                    npc->velocity.x = num57 + npc->velocity.x;
                    npc->velocity.y = num56 + npc->velocity.y;
                    /* Vector2.Normalize: multiply by 1 / length. */
                    inv = 1.0f / (float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                                     + npc->velocity.y * npc->velocity.y));
                    npc->velocity.x *= inv;
                    npc->velocity.y *= inv;
                    npc->velocity.x *= num50;
                    npc->velocity.y *= num50;
                    npc->velocity.x += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 13641u) * 0.1f;
                    npc->velocity.y += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 13642u) * 0.1f;
                } else if (num55 < 100.0f) {
                    if (fabsf(npc->velocity.x) > fabsf(npc->velocity.y)) {
                        float num58 = fabsf(npc->velocity.x);
                        float num59 = fabsf(npc->velocity.y);

                        if (ccx > tcx)
                            num59 *= -1.0f;
                        if (ccy > tcy)
                            num58 *= -1.0f;
                        npc->velocity.x = num59;
                        npc->velocity.y = num58;
                    }
                } else if (fabsf(npc->velocity.x) > fabsf(npc->velocity.y)) {
                    float num60 = (fabsf(npc->velocity.x) + fabsf(npc->velocity.y)) / 2.0f;
                    float num61 = num60;

                    if (ccx > tcx)
                        num61 *= -1.0f;
                    if (ccy > tcy)
                        num60 *= -1.0f;
                    npc->velocity.x = num61;
                    npc->velocity.y = num60;
                }
            }
            npc->ai[1] = 4.0f;
            npc->net_update = 1;
            if (npc->net_spam > 10)
                npc->net_spam = 10;
        }
    } else if (npc->ai[1] == 4.0f) {
        /* NPC.cs 13678-13722. */
        float num62 = num4, num63;
        float dx = npc->position.x - pl->position.x, dy = npc->position.y - pl->position.y;

        npc->ai[2] += 1.0f;
        if (npc->ai[2] == num62 && (float)sqrt((double)(dx * dx + dy * dy)) < 200.0f)
            npc->ai[2] -= 1.0f;
        if (npc->ai[2] >= num62) {
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
            if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
                npc->velocity.y = 0.0f;
        } else {
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x) - 1.57f;
        }
        num63 = num62 + 13.0f;
        if (npc->ai[2] >= num63) {
            npc->net_update = 1;
            if (npc->net_spam > 10)
                npc->net_spam = 10;
            npc->ai[3] += 1.0f;
            npc->ai[2] = 0.0f;
            if (npc->ai[3] >= 5.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[3] = 0.0f;
                if (npc->target >= 0 && good != 0.0f)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_004 getGoodWorld retransform NPC.cs 13712");
            } else {
                npc->ai[1] = 3.0f;
            }
        }
    } else if (npc->ai[1] == 5.0f) {
        /* NPC.cs 13723-13766. */
        float num64 = 600.0f, num65 = 9.0f, num66 = 0.3f, num67, num68, num69;
        float vec_x = npc->position.x + (float)npc->width * 0.5f;
        float vec_y = npc->position.y + (float)npc->height * 0.5f;

        num67 = pl->position.x + (float)(pl->width / 2) - vec_x;
        num68 = pl->position.y + (float)(pl->height / 2) + num64 - vec_y;
        num69 = (float)sqrt((double)(num67 * num67 + num68 * num68));
        num69 = num65 / num69;
        num67 *= num69;
        num68 *= num69;
        seek_xy(npc, num67, num68, num66);
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 70.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[1] = 3.0f;
            npc->ai[2] = -1.0f;
            npc->ai[3] = (float)tr_rng_next_range(&sim->main_rand, -3, 1, 13763u);
            npc->net_update = 1;
        }
    }
    if (flag3 && npc->ai[1] == 5.0f)
        npc->ai[1] = 3.0f;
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

    /* NPC.cs 13139-13143. Next(5) always; Dust.NewDust culls off-screen to
     * the dummy slot 6000, and the velocity writes land there. */
    if (tr_rng_next_max(&sim->main_rand, 5, 13139u) == 0) {
        int32_t ds = 6000;
        int rc4;
        dust_x = npc->position.x;
        dust_y = npc->position.y + (float)npc->height * 0.25f;
        rc4 = tr_npc_dust_new(sim, dust_x, dust_y, npc->width,
                              tr_f32_to_i32((float)npc->height * 0.5f), 5,
                              npc->velocity.x, 2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc4 == TR_TICK_OK)
            rc4 = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.1f);
        if (rc4 != TR_TICK_OK)
            return rc4;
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
        return phase2_tick(sim, npc, pl, num7, num4);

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
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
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
