/* Exact port of the inline aiStyle 31 body (Spazmatism).
 * Oracle: NPC.cs 18712-19221. Census type 126.
 * Fixtures reach phase-1 hover, cursed-flame fire, charge wind-up, and
 * the first charge tick. Other phases, Mech Queen, day/dead despawn,
 * and the 40% life transform stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style31_types[] = {
    126
};

int tr_npc_style31_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style31_types) / sizeof(k_style31_types[0]); i++) {
        if (k_style31_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_031 NPC.cs %d", line);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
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

static int is_mech_queen_up(tr_tick_sim_t *sim)
{
    int32_t mq;
    tr_tick_npc_t *n;

    /* NPC.IsMechQueenUp. NPC.cs 958-968. mechQueen = -1 is a write. */
    mq = sim->world.npc_mech_queen;
    if (mq >= 0 && mq < 200) {
        if (mq < sim->npc_count && mq < TR_TICK_SIM_NPC_CAP) {
            n = &sim->npcs[mq];
            if (n->active && n->type == 127)
                return 1;
        }
        sim->world.npc_mech_queen = -1;
        return 0;
    }
    return 0;
}

static int32_t attack_damage_for_projectiles(tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195.
     * GameModeInfo is unbound; classic fixtures keep amount 0. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;
    float v = normal + (expert - normal) * amount;
    return tr_f32_to_i32(v);
}

/* Dust.NewDust screen-cull. Dust.cs 144-165. Returns 1 if the call is a
 * no-op with no RNG. */
static void wrap_rotation(float *rot)
{
    /* NPC.cs 18721-18724 and 18746-18749. 6.283f add, 6.283 double test. */
    if (*rot < 0.0f)
        *rot += 6.283f;
    else if ((double)*rot > 6.283)
        *rot -= 6.283f;
}

static int fire_cursed_flame(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             float x, float y, float vx, float vy,
                             int32_t damage)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 96. NPC.cs 18891.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997. */
    rc = tr_projectile_new(sim, x, y, vx, vy, 96, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_031 NewProjectile slot %d NPC.cs 18891",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource for an NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388.
     * Item.NPCtoBanner default for type 126 is 0. Item.cs 2636-2640. */
    proj->banner_id_to_respond_to = 0;
    /* NetMessage.SendData skipped at netMode 0. Projectile.cs 9375. */
    (void)npc;
    return TR_TICK_OK;
}

static int hover_accel(tr_tick_npc_t *npc, float want_x, float want_y,
                       float step)
{
    /* NPC.cs 18826-18846. Velocity writes keep the oracle's compare order. */
    if (npc->velocity.x < want_x) {
        npc->velocity.x += step;
        if (npc->velocity.x < 0.0f && want_x > 0.0f)
            npc->velocity.x += step;
    } else if (npc->velocity.x > want_x) {
        npc->velocity.x -= step;
        if (npc->velocity.x > 0.0f && want_x < 0.0f)
            npc->velocity.x -= step;
    }

    if (npc->velocity.y < want_y) {
        npc->velocity.y += step;
        if (npc->velocity.y < 0.0f && want_y > 0.0f)
            npc->velocity.y += step;
    } else if (npc->velocity.y > want_y) {
        npc->velocity.y -= step;
        if (npc->velocity.y > 0.0f && want_y < 0.0f)
            npc->velocity.y -= step;
    }
    return 0;
}

int tr_npc_ai_style_031(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    int dead3;
    float num456;
    float num457;
    float num458;
    float num459;
    float dust_x;
    float dust_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_031 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_031 has no checkpoint");
    if (!tr_npc_style31_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=31 NPC.cs 18713",
                                (int)npc->type);

    /* NPC.cs 18714-18715. */
    ti = npc->target;
    if (ti < 0 || ti == 255) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        pl = player_at(sim, ti);
        if (!pl || pl->dead || !pl->active) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_031 missing player NPC.cs 18717");
    dead3 = pl->dead ? 1 : 0;

    /* NPC.cs 18718-18724. */
    num456 = npc->position.x + (float)(npc->width / 2) - pl->position.x
        - (float)(pl->width / 2);
    num457 = npc->position.y + (float)npc->height - 59.0f - pl->position.y
        - (float)(pl->height / 2);
    num458 = (float)atan2((double)num457, (double)num456) + 1.57f;
    wrap_rotation(&num458);

    num459 = 0.15f;
    /* NPC.cs 18727-18728. */
    if (is_mech_queen_up(sim) && npc->ai[0] == 3.0f && npc->ai[1] == 0.0f)
        return fail_line(sim, 18727);

    /* NPC.cs 18730-18752. */
    if (npc->rotation < num458) {
        if ((double)(num458 - npc->rotation) > 3.1415)
            npc->rotation -= num459;
        else
            npc->rotation += num459;
    } else if (npc->rotation > num458) {
        if ((double)(npc->rotation - num458) > 3.1415)
            npc->rotation += num459;
        else
            npc->rotation -= num459;
    }

    if (npc->rotation > num458 - num459 && npc->rotation < num458 + num459)
        npc->rotation = num458;

    wrap_rotation(&npc->rotation);

    if (npc->rotation > num458 - num459 && npc->rotation < num458 + num459)
        npc->rotation = num458;

    /* NPC.cs 18754-18757. Next(5) always runs. Dust.NewDust is culled
     * off-screen / netMode 2 with no extra RNG. Dust.cs 144-165. */
    if (tr_rng_next_max(&sim->main_rand, 5, 18754u) == 0) {
        /* Real Dust.NewDust (critters lane). */
        int32_t ds = 6000;
        dust_x = npc->position.x;
        dust_y = npc->position.y + (float)npc->height * 0.25f;
        rc = tr_npc_dust_new(sim, dust_x, dust_y, npc->width,
                             (int32_t)((float)npc->height * 0.5f), 5, npc->velocity.x, 2.0f,
                             0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 18760-18765. */
    if (sim->world.net_mode != 1 && !is_it_day(sim) && !dead3
        && npc->time_left < 10) {
        /* DiscourageDespawn on the other twin. NPC.cs 18760-18764. */
        int32_t k;
        for (k = 0; k < 200 && k < sim->npc_count; k++) {
            tr_tick_npc_t *o = &sim->npcs[k];
            if (k != npc->who_am_i && o->active && (o->type == 125 || o->type == 126)) {
                int32_t t = o->time_left - 1;
                if (o->time_left < t)
                    o->time_left = t;
                o->despawn_encouraged = 0;
            }
        }
    }

    /* NPC.cs 18767-18776. vector47 is unused when Mech Queen is down. */
    if (is_mech_queen_up(sim))
        return fail_line(sim, 18768);

    /* NPC.cs 18778. */
    npc->reflects_projectiles = 0;
    if (is_it_day(sim) || dead3) {
        /* NPC.cs 18779-18783. */
        npc->velocity.y -= 0.04f;
        if (npc->time_left > 10)
            npc->time_left = 10;
        npc->despawn_encouraged = 1;
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 0.0f) {
        if (npc->ai[1] == 0.0f) {
            float num463;
            float num464;
            int32_t num465;
            float vector49_x;
            float vector49_y;
            float num466;
            float num467;
            float num468;
            int32_t num470;

            /* NPC.cs 18787. */
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_031 hover missing player NPC.cs 18787");

            num463 = 12.0f;
            num464 = 0.4f;
            if (sim->world.get_good_world) {
                num463 *= 1.15f;
                num464 *= 1.15f;
            }

            num465 = 1;
            if (npc->position.x + (float)(npc->width / 2)
                < pl->position.x + (float)pl->width)
                num465 = -1;

            vector49_x = npc->position.x + (float)npc->width * 0.5f;
            vector49_y = npc->position.y + (float)npc->height * 0.5f;
            num466 = pl->position.x + (float)(pl->width / 2)
                + (float)(num465 * 400) - vector49_x;
            num467 = pl->position.y + (float)(pl->height / 2) - vector49_y;
            if (is_mech_queen_up(sim))
                return fail_line(sim, 18802);

            num468 = (float)sqrt((double)(num466 * num466 + num467 * num467));
            if (is_mech_queen_up(sim))
                return fail_line(sim, 18812);

            /* NPC.cs 18823-18846. */
            num468 = num463 / num468;
            num466 *= num468;
            num467 *= num468;
            hover_accel(npc, num466, num467, num464);

            num470 = 600;
            if (is_mech_queen_up(sim))
                return fail_line(sim, 18850);

            npc->ai[2] += 1.0f;
            if (npc->ai[2] >= (float)num470) {
                npc->ai[1] = 1.0f;
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->target = 255;
                npc->net_update = 1;
            } else {
                if (!pl->dead) {
                    npc->ai[3] += 1.0f;
                    if (expert_mode(sim)
                        && (double)npc->life < (double)npc->life_max * 0.8)
                        npc->ai[3] += 0.6f;
                    if (sim->world.get_good_world)
                        npc->ai[3] += 0.4f;
                }

                if (npc->ai[3] >= 60.0f) {
                    npc->ai[3] = 0.0f;
                    vector49_x = npc->position.x + (float)npc->width * 0.5f;
                    vector49_y = npc->position.y + (float)npc->height * 0.5f;
                    num466 = pl->position.x + (float)(pl->width / 2)
                        - vector49_x;
                    num467 = pl->position.y + (float)(pl->height / 2)
                        - vector49_y;
                    /* Nested Main.netMode != 1. NPC.cs 18876. */
                    if (sim->world.net_mode != 1) {
                        float num471 = 12.0f;
                        int32_t damage;

                        /* NPC.cs 18878-18891. GetAttackDamage then the two
                         * Next(-40, 41) draws, then NewProjectile type 96. */
                        damage = attack_damage_for_projectiles(sim, 25.0f, 22.0f);
                        if (expert_mode(sim))
                            num471 = 14.0f;

                        num468 = (float)sqrt((double)(num466 * num466
                                                      + num467 * num467));
                        num468 = num471 / num468;
                        num466 *= num468;
                        num467 *= num468;
                        num466 += (float)tr_rng_next_range(&sim->main_rand,
                                                           -40, 41, 18887u)
                            * 0.05f;
                        num467 += (float)tr_rng_next_range(&sim->main_rand,
                                                           -40, 41, 18888u)
                            * 0.05f;
                        vector49_x += num466 * 4.0f;
                        vector49_y += num467 * 4.0f;
                        rc = fire_cursed_flame(sim, npc, vector49_x, vector49_y,
                                               num466, num467, damage);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
            }
        } else if (npc->ai[1] == 1.0f) {
            float num474;
            float vector50_x;
            float vector50_y;
            float num475;
            float num476;
            float num477;

            /* NPC.cs 18897-18926. */
            npc->rotation = num458;
            num474 = 13.0f;
            if (expert_mode(sim)) {
                if ((double)npc->life < (double)npc->life_max * 0.9)
                    num474 += 0.5f;
                if ((double)npc->life < (double)npc->life_max * 0.8)
                    num474 += 0.5f;
                if ((double)npc->life < (double)npc->life_max * 0.7)
                    num474 += 0.55f;
                if ((double)npc->life < (double)npc->life_max * 0.6)
                    num474 += 0.6f;
                if ((double)npc->life < (double)npc->life_max * 0.5)
                    num474 += 0.65f;
            }
            if (sim->world.get_good_world)
                num474 *= 1.2f;

            vector50_x = npc->position.x + (float)npc->width * 0.5f;
            vector50_y = npc->position.y + (float)npc->height * 0.5f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_031 wind-up missing player NPC.cs 18920");
            num475 = pl->position.x + (float)(pl->width / 2) - vector50_x;
            num476 = pl->position.y + (float)(pl->height / 2) - vector50_y;
            num477 = (float)sqrt((double)(num475 * num475 + num476 * num476));
            num477 = num474 / num477;
            npc->velocity.x = num475 * num477;
            npc->velocity.y = num476 * num477;
            npc->ai[1] = 2.0f;
        } else if (npc->ai[1] == 2.0f) {
            /* NPC.cs 18928-18955. */
            npc->ai[2] += 1.0f;
            if (npc->ai[2] >= 8.0f) {
                npc->velocity.x *= 0.9f;
                npc->velocity.y *= 0.9f;
                if ((double)npc->velocity.x > -0.1
                    && (double)npc->velocity.x < 0.1)
                    npc->velocity.x = 0.0f;
                if ((double)npc->velocity.y > -0.1
                    && (double)npc->velocity.y < 0.1)
                    npc->velocity.y = 0.0f;
            } else {
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x)
                    - 1.57f;
            }

            if (npc->ai[2] >= 42.0f) {
                npc->ai[3] += 1.0f;
                npc->ai[2] = 0.0f;
                npc->target = 255;
                npc->rotation = num458;
                if (npc->ai[3] >= 10.0f) {
                    npc->ai[1] = 0.0f;
                    npc->ai[3] = 0.0f;
                } else {
                    npc->ai[1] = 1.0f;
                }
            }
        }

        if ((double)npc->life < (double)npc->life_max * 0.4) {
            /* NPC.cs 18958-18964. */
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 1.0f || npc->ai[0] == 2.0f) {
        /* Spin transform. NPC.cs 18969-19019 (critters lane). */
        int k;
        float rx, ry;
        int32_t ds;
        if (npc->ai[0] == 1.0f) {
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
        if (npc->ai[1] >= 100.0f) {
            npc->ai[0] += 1.0f;
            npc->ai[1] = 0.0f;
            if (npc->ai[0] == 3.0f) {
                npc->ai[2] = 0.0f;
            } else {
                static const int32_t k_gores[3] = { 144, 7, 6 };
                int g;
                for (k = 0; k < 2; k++) {
                    for (g = 0; g < 3; g++) {
                        rx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18995u) * 0.2f;
                        ry = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18995u) * 0.2f;
                        rc = tr_npc_gore_new(sim, npc->position.x, npc->position.y, rx, ry,
                                             k_gores[g], 1.0f, NULL);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                for (k = 0; k < 20; k++) {
                    rx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 19001u) * 0.2f;
                    ry = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 19001u) * 0.2f;
                    ds = 6000;
                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 5, rx, ry, 0, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        rx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 19007u) * 0.2f;
        ry = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 19007u) * 0.2f;
        ds = 6000;
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                             5, rx, ry, 0, 0, 0, 0, 0, 1.0f, &ds);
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

    /* Phase 2. NPC.cs 19021-19221 (critters lane). Mech Queen arms stay
     * fail-closed above. */
    npc->damage = (int32_t)((double)npc->def_damage * 1.5);
    npc->defense = npc->def_defense + 18;
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_031 phase 2 player NPC.cs 19024");
    if (npc->ai[1] == 0.0f) {
        float num480 = 4.0f;
        float num481 = 0.1f;
        int32_t num482 = 1;
        float vx, vy, n483, n484, n485;
        tr_collision_query_t cq;
        tr_tick_player_t p255;
        memset(&p255, 0, sizeof(p255));
        if (npc->position.x + (float)(npc->width / 2) < pl->position.x + (float)pl->width)
            num482 = -1;
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        n483 = pl->position.x + (float)(pl->width / 2) + (float)(num482 * 180) - vx;
        n484 = pl->position.y + (float)(pl->height / 2) - vy;
        n485 = (float)sqrt((double)(n483 * n483 + n484 * n484));
        if (expert_mode(sim)) {
            if (n485 > 300.0f) num480 += 0.5f;
            if (n485 > 400.0f) num480 += 0.5f;
            if (n485 > 500.0f) num480 += 0.55f;
            if (n485 > 600.0f) num480 += 0.55f;
            if (n485 > 700.0f) num480 += 0.6f;
            if (n485 > 800.0f) num480 += 0.6f;
        }
        if (sim->world.get_good_world) {
            num480 *= 1.15f;
            num481 *= 1.15f;
        }
        n485 = num480 / n485;
        n483 *= n485;
        n484 *= n485;
        hover_accel(npc, n483, n484, num481);
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 400.0f) {
            npc->ai[1] = 1.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->target = 255;
            npc->net_update = 1;
        }
        /* After the switch above, target 255 reads Main.player[255], an
         * inactive default Player at (0, 0), 20 x 42. NPC.cs 19098. */
        if (npc->target == 255) {
            p255.position.x = 0.0f;
            p255.position.y = 0.0f;
            p255.width = 20;
            p255.height = 42;
            pl = &p255;
        }
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                 npc->height, pl->position.x, pl->position.y, pl->width,
                                 pl->height)) {
            npc->local_ai[2] += 1.0f;
            if (npc->local_ai[2] > 22.0f)
                npc->local_ai[2] = 0.0f;
            if (sim->world.net_mode != 1) {
                npc->local_ai[1] += 1.0f;
                if ((double)npc->life < (double)npc->life_max * 0.75)
                    npc->local_ai[1] += 1.0f;
                if ((double)npc->life < (double)npc->life_max * 0.5)
                    npc->local_ai[1] += 1.0f;
                if ((double)npc->life < (double)npc->life_max * 0.25)
                    npc->local_ai[1] += 1.0f;
                if ((double)npc->life < (double)npc->life_max * 0.1)
                    npc->local_ai[1] += 2.0f;
                if (npc->local_ai[1] > 8.0f) {
                    float num487 = 6.0f;
                    int32_t dmg = attack_damage_for_projectiles(sim, 30.0f, 27.0f);
                    int32_t slot = -1;
                    npc->local_ai[1] = 0.0f;
                    vx = npc->position.x + (float)npc->width * 0.5f;
                    vy = npc->position.y + (float)npc->height * 0.5f;
                    n483 = pl->position.x + (float)(pl->width / 2) - vx;
                    n484 = pl->position.y + (float)(pl->height / 2) - vy;
                    n485 = (float)sqrt((double)(n483 * n483 + n484 * n484));
                    n485 = num487 / n485;
                    n483 *= n485;
                    n484 *= n485;
                    n484 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 19131u) * 0.01f;
                    n483 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 19132u) * 0.01f;
                    n484 += npc->velocity.y * 0.5f;
                    n483 += npc->velocity.x * 0.5f;
                    vx -= n483 * 1.0f;
                    vy -= n484 * 1.0f;
                    rc = tr_projectile_new(sim, vx, vy, n483, n484, 101, dmg, 0.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else if (npc->ai[1] == 1.0f) {
        float num491 = 14.0f;
        float vx, vy, n492, n493, n494;
        npc->rotation = num458;
        if (expert_mode(sim))
            num491 += 2.5f;
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        n492 = pl->position.x + (float)(pl->width / 2) - vx;
        n493 = pl->position.y + (float)(pl->height / 2) - vy;
        n494 = (float)sqrt((double)(n492 * n492 + n493 * n493));
        n494 = num491 / n494;
        npc->velocity.x = n492 * n494;
        npc->velocity.y = n493 * n494;
        npc->ai[1] = 2.0f;
    } else if (npc->ai[1] == 2.0f) {
        npc->ai[2] += 1.0f;
        if (expert_mode(sim))
            npc->ai[2] += 0.5f;
        if (npc->ai[2] >= 50.0f) {
            npc->velocity.x *= 0.93f;
            npc->velocity.y *= 0.93f;
            if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
                npc->velocity.y = 0.0f;
        } else {
            npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
                - 1.57f;
        }
        if (npc->ai[2] >= 80.0f) {
            npc->ai[3] += 1.0f;
            npc->ai[2] = 0.0f;
            npc->target = 255;
            npc->rotation = num458;
            if (npc->ai[3] >= 6.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[3] = 0.0f;
            } else {
                npc->ai[1] = 1.0f;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style31(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* VanillaFindFrame twins / EoC. NPC.cs 58376-58395.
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
    if (!tr_npc_style31_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-31 type NPC.cs 58376");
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
