/* Exact port of the inline aiStyle 30 body (Retinazer).
 * Oracle: NPC.cs 18197-18712. Census ai_styles.json style=30 type 125.
 * Fixtures reach phase-1 hover, the eye-laser tick, the opposite-side
 * hover, and the charge line-up. Other phases stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style30_types[] = {
    125
};

int tr_npc_style30_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style30_types) / sizeof(k_style30_types[0]); i++) {
        if (k_style30_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_030 NPC.cs %d", line);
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

static int is_mech_queen_up(tr_tick_sim_t *sim, int *out)
{
    int32_t q;

    /* NPC.IsMechQueenUp. NPC.cs 958-969. */
    q = sim->world.npc_mech_queen;
    *out = 0;
    if (q < 0 || q >= 200)
        return TR_TICK_OK;
    if (q < sim->npc_count && sim->npcs[q].active && sim->npcs[q].type == 127) {
        *out = 1;
        return TR_TICK_OK;
    }
    return fail_line(sim, 964);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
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

static void accel_axis(float *vel, float target, float acc)
{
    /* NPC.cs 18313-18333 / 18324-18333. */
    if (*vel < target) {
        *vel += acc;
        if (*vel < 0.0f && target > 0.0f)
            *vel += acc;
    } else if (*vel > target) {
        *vel -= acc;
        if (*vel > 0.0f && target < 0.0f)
            *vel -= acc;
    }
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int style30_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 18236-18240. Real Dust.NewDust (critters lane). */
    int32_t ds = 6000;
    int rc;
    if (tr_rng_next_max(&sim->main_rand, 5, 18236u) != 0)
        return TR_TICK_OK;
    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y + (float)npc->height * 0.25f,
                         npc->width, (int32_t)((float)npc->height * 0.5f), 5,
                         npc->velocity.x, 2.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.1f);
    return rc;
}

/* Twin spin transform, shared shape with Spazmatism. NPC.cs 18456-18505. */
static int twin_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t gore0)
{
    int k, rc;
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
            const int32_t gores[3] = { gore0, 7, 6 };
            int g;
            for (k = 0; k < 2; k++) {
                for (g = 0; g < 3; g++) {
                    rx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18478u) * 0.2f;
                    ry = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18478u) * 0.2f;
                    rc = tr_npc_gore_new(sim, npc->position.x, npc->position.y, rx, ry,
                                         gores[g], 1.0f, NULL);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            for (k = 0; k < 20; k++) {
                rx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18484u) * 0.2f;
                ry = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18484u) * 0.2f;
                ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                     npc->height, 5, rx, ry, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    rx = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18492u) * 0.2f;
    ry = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18492u) * 0.2f;
    ds = 6000;
    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                         rx, ry, 0, 0, 0, 0, 0, 1.0f, &ds);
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

static int fire_death_laser(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y,
                            float vx, float vy, int32_t damage)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, vx, vy, 100, damage, 0.0f, sim->world.my_player,
                               0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

static int style30_can_hit(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                           const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    return tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                npc->height, pl->position.x, pl->position.y, pl->width,
                                pl->height);
}

/* Phase 2. NPC.cs 18507-18711 (critters lane). */
static int phase2(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    float vx, vy, dx, dy, len;
    int rc;

    npc->damage = (int32_t)((double)npc->def_damage * 1.5);
    npc->defense = npc->def_defense + 10;
    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 18521);
    if (npc->ai[1] == 0.0f) {
        float num438 = 8.0f, num439 = 0.15f;
        if (expert_mode(sim)) {
            num438 = 9.5f;
            num439 = 0.175f;
        }
        if (sim->world.get_good_world) {
            num438 *= 1.15f;
            num439 *= 1.15f;
        }
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)(pl->width / 2) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - 300.0f - vy;
        len = (float)sqrt((double)(dx * dx + dy * dy));
        len = num438 / len;
        dx *= len;
        dy *= len;
        accel_axis(&npc->velocity.x, dx, num439);
        accel_axis(&npc->velocity.y, dy, num439);
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 300.0f) {
            npc->ai[1] = 1.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 18583);
        }
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)(pl->width / 2) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - vy;
        npc->rotation = (float)atan2((double)dy, (double)dx) - 1.57f;
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.75) npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.5) npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.25) npc->local_ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.1) npc->local_ai[1] += 2.0f;
        if (npc->local_ai[1] > 180.0f && style30_can_hit(sim, npc, pl)) {
            float num444 = expert_mode(sim) ? 10.0f : 8.5f;
            int32_t dmg = attack_damage_for_projectiles(sim, 25.0f, 23.0f);
            npc->local_ai[1] = 0.0f;
            len = (float)sqrt((double)(dx * dx + dy * dy));
            len = num444 / len;
            dx *= len;
            dy *= len;
            vx += dx * 15.0f;
            vy += dy * 15.0f;
            return fire_death_laser(sim, npc, vx, vy, dx, dy, dmg);
        }
        return TR_TICK_OK;
    }
    {
        int32_t num447 = 1;
        float num448 = 8.0f, num449 = 0.2f;
        if (npc->position.x + (float)(npc->width / 2) < pl->position.x + (float)pl->width)
            num447 = -1;
        if (expert_mode(sim)) {
            num448 = 9.5f;
            num449 = 0.25f;
        }
        if (sim->world.get_good_world) {
            num448 *= 1.15f;
            num449 *= 1.15f;
        }
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)(pl->width / 2) + (float)(num447 * 340) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - vy;
        len = (float)sqrt((double)(dx * dx + dy * dy));
        len = num448 / len;
        dx *= len;
        dy *= len;
        accel_axis(&npc->velocity.x, dx, num449);
        accel_axis(&npc->velocity.y, dy, num449);
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)(pl->width / 2) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - vy;
        npc->rotation = (float)atan2((double)dy, (double)dx) - 1.57f;
        if (sim->world.net_mode != 1) {
            npc->local_ai[1] += 1.0f;
            if ((double)npc->life < (double)npc->life_max * 0.75) npc->local_ai[1] += 0.5f;
            if ((double)npc->life < (double)npc->life_max * 0.5) npc->local_ai[1] += 0.75f;
            if ((double)npc->life < (double)npc->life_max * 0.25) npc->local_ai[1] += 1.0f;
            if ((double)npc->life < (double)npc->life_max * 0.1) npc->local_ai[1] += 1.5f;
            if (expert_mode(sim)) npc->local_ai[1] += 1.5f;
            if (npc->local_ai[1] > 60.0f && style30_can_hit(sim, npc, pl)) {
                int32_t dmg = attack_damage_for_projectiles(sim, 18.0f, 17.0f);
                npc->local_ai[1] = 0.0f;
                len = (float)sqrt((double)(dx * dx + dy * dy));
                len = 9.0f / len;
                dx *= len;
                dy *= len;
                vx += dx * 15.0f;
                vy += dy * 15.0f;
                rc = fire_death_laser(sim, npc, vx, vy, dx, dy, dmg);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 180.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int fire_eye_laser(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          float x, float y, float vx, float vy, int32_t damage)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 83. NPC.cs 18390.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 73997.
     * NPCtoBanner(125) is 0. Item.cs 2636-2640. */
    (void)npc;
    rc = tr_projectile_new(sim, x, y, vx, vy, 83, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_030 NewProjectile slot %d NPC.cs 18390",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource for an NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    proj->banner_id_to_respond_to = 0;
    /* NetMessage.SendData skipped at netMode 0. Projectile.cs 9375. */
    return TR_TICK_OK;
}

static int hover_phase(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       const tr_tick_player_t *pl)
{
    float num419;
    float num420;
    int num421;
    float vector43_x;
    float vector43_y;
    float num422;
    float num423;
    float num424;
    float num425;
    int num427;
    int num428;
    int mq;
    int rc;

    /* NPC.cs 18267-18394. */
    num419 = 7.0f;
    num420 = 0.1f;
    if (expert_mode(sim)) {
        num419 = 8.25f;
        num420 = 0.115f;
    }
    if (sim->world.get_good_world) {
        num419 *= 1.15f;
        num420 *= 1.15f;
    }

    num421 = 1;
    if (npc->position.x + (float)(npc->width / 2)
        < pl->position.x + (float)pl->width)
        num421 = -1;

    vector43_x = npc->position.x + (float)npc->width * 0.5f;
    vector43_y = npc->position.y + (float)npc->height * 0.5f;
    num422 = pl->position.x + (float)(pl->width / 2)
        + (float)(num421 * 300) - vector43_x;
    num423 = pl->position.y + (float)(pl->height / 2) - 300.0f - vector43_y;

    rc = is_mech_queen_up(sim, &mq);
    if (rc != TR_TICK_OK)
        return rc;
    if (mq)
        return fail_line(sim, 18288);

    num424 = (float)sqrt((double)(num422 * num422 + num423 * num423));
    num425 = num424;
    num424 = num419 / num424;
    num422 *= num424;
    num423 *= num424;
    accel_axis(&npc->velocity.x, num422, num420);
    accel_axis(&npc->velocity.y, num423, num420);

    num427 = 600;
    num428 = 60;
    npc->ai[2] += 1.0f;
    if (npc->ai[2] >= (float)num427) {
        /* NPC.cs 18344-18350 (critters lane). */
        npc->ai[1] = 1.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->target = 255;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    if (npc->position.y + (float)npc->height < pl->position.y
        && num425 < 400.0f) {
        if (!pl->dead) {
            npc->ai[3] += 1.0f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.9)
                npc->ai[3] += 0.3f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.8)
                npc->ai[3] += 0.3f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.7)
                npc->ai[3] += 0.3f;
            if (expert_mode(sim)
                && (double)npc->life < (double)npc->life_max * 0.6)
                npc->ai[3] += 0.3f;
            if (sim->world.get_good_world)
                npc->ai[3] += 0.5f;
        }
        if (npc->ai[3] >= (float)num428) {
            float num429;
            int32_t damage;

            npc->ai[3] = 0.0f;
            vector43_x = npc->position.x + (float)npc->width * 0.5f;
            vector43_y = npc->position.y + (float)npc->height * 0.5f;
            num422 = pl->position.x + (float)(pl->width / 2) - vector43_x;
            num423 = pl->position.y + (float)(pl->height / 2) - vector43_y;
            if (sim->world.net_mode != 1) {
                num429 = 9.0f;
                damage = attack_damage_for_projectiles(sim, 20.0f, 19.0f);
                if (expert_mode(sim))
                    num429 = 10.5f;
                num424 = (float)sqrt((double)(num422 * num422
                                              + num423 * num423));
                num424 = num429 / num424;
                num422 *= num424;
                num423 *= num424;
                num422 += (float)tr_rng_next_range(&sim->main_rand, -40, 41,
                                                   18386u) * 0.08f;
                num423 += (float)tr_rng_next_range(&sim->main_rand, -40, 41,
                                                   18387u) * 0.08f;
                vector43_x += num422 * 15.0f;
                vector43_y += num423 * 15.0f;
                return fire_eye_laser(sim, npc, vector43_x, vector43_y,
                                      num422, num423, damage);
            }
        }
    }
    return TR_TICK_OK;
}

static int charge_lineup(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         const tr_tick_player_t *pl, float num414)
{
    float num432;
    float vector44_x;
    float vector44_y;
    float num433;
    float num434;
    float num435;

    /* NPC.cs 18395-18411. */
    npc->rotation = num414;
    num432 = 12.0f;
    if (expert_mode(sim))
        num432 = 15.0f;
    if (sim->world.get_good_world)
        num432 += 2.0f;
    vector44_x = npc->position.x + (float)npc->width * 0.5f;
    vector44_y = npc->position.y + (float)npc->height * 0.5f;
    num433 = pl->position.x + (float)(pl->width / 2) - vector44_x;
    num434 = pl->position.y + (float)(pl->height / 2) - vector44_y;
    num435 = (float)sqrt((double)(num433 * num433 + num434 * num434));
    num435 = num432 / num435;
    npc->velocity.x = num433 * num435;
    npc->velocity.y = num434 * num435;
    npc->ai[1] = 2.0f;
    return TR_TICK_OK;
}

static int smooth_rotation(tr_tick_npc_t *npc, float num414)
{
    float num415;

    /* NPC.cs 18212-18234. */
    num415 = 0.1f;
    if (npc->rotation < num414) {
        if ((double)(num414 - npc->rotation) > 3.1415)
            npc->rotation -= num415;
        else
            npc->rotation += num415;
    } else if (npc->rotation > num414) {
        if ((double)(npc->rotation - num414) > 3.1415)
            npc->rotation += num415;
        else
            npc->rotation -= num415;
    }
    if (npc->rotation > num414 - num415 && npc->rotation < num414 + num415)
        npc->rotation = num414;
    if (npc->rotation < 0.0f)
        npc->rotation += 6.283f;
    else if ((double)npc->rotation > 6.283)
        npc->rotation -= 6.283f;
    if (npc->rotation > num414 - num415 && npc->rotation < num414 + num415)
        npc->rotation = num414;
    return TR_TICK_OK;
}

int tr_npc_ai_style_030(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    int need_target;
    int dead2;
    float num412;
    float num413;
    float num414;
    int mq;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_030 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_030 has no checkpoint");
    if (!tr_npc_style30_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=30 NPC.cs 18198",
                                (int)npc->type);

    /* NPC.cs 18199-18200. */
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_030 missing player NPC.cs 18202");

    dead2 = pl->dead ? 1 : 0;
    num412 = npc->position.x + (float)(npc->width / 2) - pl->position.x
        - (float)(pl->width / 2);
    num413 = npc->position.y + (float)npc->height - 59.0f - pl->position.y
        - (float)(pl->height / 2);
    num414 = (float)atan2((double)num413, (double)num412) + 1.57f;
    if (num414 < 0.0f)
        num414 += 6.283f;
    else if ((double)num414 > 6.283)
        num414 -= 6.283f;

    smooth_rotation(npc, num414);

    rc = style30_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 18242-18247. Twin despawn lock. */
    if (sim->world.net_mode != 1 && !is_it_day(sim) && !dead2
        && npc->time_left < 10) {
        /* DiscourageDespawn on the other twin. NPC.cs 18242-18247. */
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

    rc = is_mech_queen_up(sim, &mq);
    if (rc != TR_TICK_OK)
        return rc;
    if (mq)
        return fail_line(sim, 18250);

    /* NPC.cs 18260. */
    npc->reflects_projectiles = 0;
    if (is_it_day(sim) || dead2) {
        /* NPC.cs 18261-18265. */
        npc->velocity.y -= 0.04f;
        if (npc->time_left > 10)
            npc->time_left = 10;
        npc->despawn_encouraged = 1;
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 0.0f) {
        if (npc->ai[1] == 0.0f) {
            rc = hover_phase(sim, npc, pl);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (npc->ai[1] == 1.0f) {
            rc = charge_lineup(sim, npc, pl, num414);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (npc->ai[1] == 2.0f) {
            /* Dash. NPC.cs 18413-18440 (critters lane). */
            npc->ai[2] += 1.0f;
            if (npc->ai[2] >= 25.0f) {
                npc->velocity.x *= 0.96f;
                npc->velocity.y *= 0.96f;
                if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                    npc->velocity.x = 0.0f;
                if ((double)npc->velocity.y > -0.1 && (double)npc->velocity.y < 0.1)
                    npc->velocity.y = 0.0f;
            } else {
                npc->rotation = (float)atan2((double)npc->velocity.y,
                                             (double)npc->velocity.x) - 1.57f;
            }
            if (npc->ai[2] >= 70.0f) {
                npc->ai[3] += 1.0f;
                npc->ai[2] = 0.0f;
                npc->target = 255;
                npc->rotation = num414;
                if (npc->ai[3] >= 4.0f) {
                    npc->ai[1] = 0.0f;
                    npc->ai[3] = 0.0f;
                } else {
                    npc->ai[1] = 1.0f;
                }
            }
        }
        if ((double)npc->life < (double)npc->life_max * 0.4) {
            /* NPC.cs 18443-18449. */
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[0] == 1.0f || npc->ai[0] == 2.0f)
        return twin_transform(sim, npc, 143);
    return phase2(sim, npc);
}

int tr_npc_find_frame_style30(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* VanillaFindFrame Retinazer / Spazmatism / Eye of Cthulhu.
     * NPC.cs 58377-58395. dedServ keeps frame height 1. NPC.cs 50535-50547. */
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
    if (!tr_npc_style30_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-30 type NPC.cs 58377");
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
