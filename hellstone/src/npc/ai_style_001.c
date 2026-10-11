/* Exact port of NPC.AI_001_Slimes for every census style-1 type.
 * Oracle: NPC.cs 45835-46424. Census ai_styles.json style=1. */

#include "terraria/npc/npc_ai.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/light.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static float vec_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)(x * x + y * y));
}

static int fail_proj(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_001 projectile spawn NPC.cs %d", line);
}

static int32_t slime_body_item(tr_tick_sim_t *sim, int ballooned)
{
    /* AI_001_Slimes_GenerateItemInsideBody. NPC.cs 46435-46510. Ores come
     * from ItemID.Sets.OreDropsFromSlime keys in insertion order
     * (ItemID.TML.cs 199-208). netMode is 0, so 2997 is never picked. */
    static const int32_t k_balloon[13] = { 4367, 4368, 4369, 4370, 4371, 4612,
                                           4674, 4343, 4343, 4343, 4344, 4344,
                                           4344 };
    static const int32_t k_ore[8] = { 12, 699, 11, 700, 14, 701, 13, 702 };
    int32_t num = tr_rng_next_max(&sim->main_rand, 4, 46437u);

    if (ballooned)
        return k_balloon[tr_rng_next_max(&sim->main_rand, 13, 46439u)];
    switch (num) {
    case 0:
        switch (tr_rng_next_max(&sim->main_rand, 7, 46467u)) {
        case 0: return 290;
        case 1: return 292;
        case 2: return 296;
        case 3: return 2322;
        default: return 2350;
        }
    case 1:
        switch (tr_rng_next_max(&sim->main_rand, 4, 46482u)) {
        case 0: return 8;
        case 1: return 166;
        case 2: return 965;
        default: return 58;
        }
    case 2:
        return k_ore[tr_rng_next_max(&sim->main_rand, 8, 46493u)];
    default:
        switch (tr_rng_next_max(&sim->main_rand, 3, 46500u)) {
        case 0: return 71;
        case 1: return 72;
        default: return 73;
        }
    }
}

static int spiked_ice_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Spiked Ice Slime. NPC.cs 45963-46015 (expertMode arm fails closed). */
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    float cx;
    float cy;
    float num13;
    float num14;
    float num15;
    int ti;

    if (tr_rng_next_max(&sim->main_rand, 8, 45965u) == 0) {
        int32_t ds = 6000;
        int rc;

        rc = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x - npc->velocity.x,
                             npc->position.y + npc->net_offset.y - npc->velocity.y,
                             npc->width, npc->height, 76, 0.0f, 0.0f, 0, 0, 0, 0,
                             0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.15f, 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->local_ai[0] > 0.0f)
        npc->local_ai[0] -= 1.0f;
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Spiked Ice Slime target NPC.cs 45975");
    pl = &sim->players[ti];
    if (npc->wet || pl->npc_type_no_aggro[npc->type])
        return TR_TICK_OK;
    cx = npc->position.x + (float)npc->width * 0.5f;
    cy = npc->position.y + (float)npc->height * 0.5f;
    num13 = pl->position.x + (float)pl->width * 0.5f - cx;
    num14 = pl->position.y - cy;
    num15 = (float)sqrt((double)(num13 * num13 + num14 * num14));
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (tr_npc_expert_mode(sim) && num15 < 120.0f
        && tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                npc->height, pl->position.x, pl->position.y, pl->width,
                                pl->height)
        && npc->velocity.y == 0.0f) {
        /* Expert fan of five 174 shots. NPC.cs 45979-45995.
         * GetAttackDamage_ForProjectiles(9f, 9f) is 9. */
        npc->ai[0] = -40.0f;
        if (npc->velocity.y == 0.0f)
            npc->velocity.x *= 0.9f;
        if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
            int i;

            for (i = 0; i < 5; i++) {
                float v3x = (float)(i - 2);
                float v3y = -4.0f;
                float inv;
                int32_t r;
                int32_t slot = -1;
                int rc;

                r = tr_rng_next_range(&sim->main_rand, -50, 51, 45985u);
                v3x *= 1.0f + (float)r * 0.005f;
                r = tr_rng_next_range(&sim->main_rand, -50, 51, 45986u);
                v3y *= 1.0f + (float)r * 0.005f;
                /* FNA Vector2.Normalize: multiply by 1 / Length. */
                inv = 1.0f / (float)sqrt((double)(v3x * v3x + v3y * v3y));
                v3x *= inv;
                v3y *= inv;
                r = tr_rng_next_range(&sim->main_rand, -50, 51, 45988u);
                {
                    float mag = 4.0f + (float)r * 0.01f;

                    v3x *= mag;
                    v3y *= mag;
                }
                rc = tr_projectile_new(sim, cx, cy, v3x, v3y, 174, 9, 0.0f,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->local_ai[0] = 30.0f;
            }
        }
        return TR_TICK_OK;
    }
    if (!(num15 < 200.0f))
        return TR_TICK_OK;
    if (!tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                              npc->height, pl->position.x, pl->position.y,
                              pl->width, pl->height)
        || npc->velocity.y != 0.0f)
        return TR_TICK_OK;
    npc->ai[0] = -40.0f;
    if (npc->velocity.y == 0.0f)
        npc->velocity.x *= 0.9f;
    if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
        int32_t slot = -1;

        num14 = pl->position.y - cy
            - (float)tr_rng_next_range(&sim->main_rand, 0, 200, 46006u);
        num15 = (float)sqrt((double)(num13 * num13 + num14 * num14));
        num15 = 4.5f / num15;
        num13 *= num15;
        num14 *= num15;
        npc->local_ai[0] = 50.0f;
        {
            int rc = tr_projectile_new(sim, cx, cy, num13, num14, 174, 9, 0.0f,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                       &slot);

            if (rc != TR_TICK_OK)
                return rc;
            return tr_npc_projectile_from_npc(sim, npc, slot);
        }
    }
    return TR_TICK_OK;
}

static int slime_spike_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y,
                            float vx, float vy)
{
    int32_t slot = -1;
    int rc = tr_projectile_new(sim, x, y, vx, vy, 605, 9, 0.0f, sim->world.my_player, 0.0f,
                               0.0f, 0.0f, &slot);

    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_projectile_from_npc(sim, npc, slot);
}

static int spiked_slime_535(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC 535 spike shots. NPC.cs 46017-46062. GetAttackDamage_ForProjectiles
     * (9f, 9f) is 9 in every mode. */
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    float cx, cy, num16, num17, num18;
    int ti, can;

    if (npc->local_ai[0] > 0.0f)
        npc->local_ai[0] -= 1.0f;
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPC 535 target NPC.cs 46022");
    pl = &sim->players[ti];
    if (npc->wet || pl->npc_type_no_aggro[npc->type])
        return TR_TICK_OK;
    cx = npc->position.x + (float)npc->width * 0.5f;
    cy = npc->position.y + (float)npc->height * 0.5f;
    num16 = pl->position.x + (float)pl->width * 0.5f - cx;
    num17 = pl->position.y - cy;
    num18 = (float)sqrt((double)(num16 * num16 + num17 * num17));
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (tr_npc_expert_mode(sim) && num18 < 120.0f) {
        can = tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                   npc->height, pl->position.x, pl->position.y, pl->width,
                                   pl->height);
        if (can && npc->velocity.y == 0.0f) {
            /* NPC.cs 46029-46043. */
            int32_t j;

            npc->ai[0] = -40.0f;
            if (npc->velocity.y == 0.0f)
                npc->velocity.x *= 0.9f;
            if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
                for (j = 0; j < 5; j++) {
                    float vx = (float)(j - 2), vy = -4.0f, inv;
                    int rc;

                    vx *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51, 46036u)
                        * 0.005f;
                    vy *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51, 46037u)
                        * 0.005f;
                    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                    vx *= inv;
                    vy *= inv;
                    {
                        float m = 4.0f + (float)tr_rng_next_range(&sim->main_rand, -50, 51,
                                                                   46039u) * 0.01f;

                        vx *= m;
                        vy *= m;
                    }
                    rc = slime_spike_shot(sim, npc, cx, cy, vx, vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    npc->local_ai[0] = 30.0f;
                }
            }
            return TR_TICK_OK;
        }
    }
    if (!(num18 < 200.0f))
        return TR_TICK_OK;
    can = tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width, npc->height,
                               pl->position.x, pl->position.y, pl->width, pl->height);
    if (!can || npc->velocity.y != 0.0f)
        return TR_TICK_OK;
    /* NPC.cs 46045-46059. */
    npc->ai[0] = -40.0f;
    if (npc->velocity.y == 0.0f)
        npc->velocity.x *= 0.9f;
    if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
        num17 = pl->position.y - cy - (float)tr_rng_next_range(&sim->main_rand, 0, 200, 46052u);
        num18 = (float)sqrt((double)(num16 * num16 + num17 * num17));
        num18 = 4.5f / num18;
        num16 *= num18;
        num17 *= num18;
        npc->local_ai[0] = 50.0f;
        return slime_spike_shot(sim, npc, cx, cy, num16, num17);
    }
    return TR_TICK_OK;
}

static int multilerp_15_17_20(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t *out)
{
    /* GetAttackDamage_ForProjectiles_MultiLerp(15, 17, 20). NPC.cs 1197-1206,
     * Utils.MultiLerp (Utils.cs 176-187): 15 classic, 17 expert, 20 master. */
    if (npc->strength_multiplier != 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented journey GetAttackDamage NPC.cs 1197");
    *out = tr_npc_master_mode(sim) ? 20 : tr_npc_expert_mode(sim) ? 17 : 15;
    return TR_TICK_OK;
}

static int count_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. NPC.cs 73301-73310. */
    int i;
    int n = 0;

    for (i = 0; i < 200 && i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    }
    return n;
}

static int qs_minion_shot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Crystal and Bouncy Slimes (658, 659). NPC.cs 46064-46160 (critters
     * lane; expert arms npc-combat lane). */
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    float cx, cy, dx, dy, dist;
    int ti;
    int is658 = npc->type == 658;
    int32_t dmg = 15;
    int num22 = 0;
    int rc;

    if (npc->local_ai[0] > 0.0f)
        npc->local_ai[0] -= 1.0f;
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        return fail_proj(sim, is658 ? 46069 : 46132);
    pl = &sim->players[ti];
    if (npc->wet || !pl->active || pl->dead || pl->npc_type_no_aggro[npc->type])
        return TR_TICK_OK;
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    dx = pl->position.x + (float)(pl->width / 2) - cx;
    dy = pl->position.y + (float)(pl->height / 2) - cy;
    dist = (float)sqrt((double)(dx * dx + dy * dy));
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (is658)
        num22 = count_npcs(sim, 658);
    if (is658 && tr_npc_expert_mode(sim) && num22 < 5 && fabsf(dx) < 500.0f
        && fabsf(dy) < 550.0f
        && tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                npc->height, pl->position.x, pl->position.y, pl->width,
                                pl->height)
        && npc->velocity.y == 0.0f) {
        /* Expert fan of three 920 shots. NPC.cs 46076-46100. */
        npc->ai[0] = -40.0f;
        if (npc->velocity.y == 0.0f)
            npc->velocity.x *= 0.9f;
        if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
            int k;

            for (k = 0; k < 3; k++) {
                float vx = (float)(k - 1);
                float vy = -4.0f;
                float inv;
                float mag;
                int32_t r;
                int32_t slot = -1;

                r = tr_rng_next_range(&sim->main_rand, -50, 51, 46083u);
                vx *= 1.0f + (float)r * 0.005f;
                r = tr_rng_next_range(&sim->main_rand, -50, 51, 46084u);
                vy *= 1.0f + (float)r * 0.005f;
                /* FNA Vector2.Normalize: multiply by 1 / Length. */
                inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                vx *= inv;
                vy *= inv;
                r = tr_rng_next_range(&sim->main_rand, -50, 51, 46086u);
                mag = 6.0f + (float)r * 0.01f;
                vx *= mag;
                vy *= mag;
                if (dist > 350.0f) {
                    vx *= 2.0f;
                    vy *= 2.0f;
                } else if (dist > 250.0f) {
                    vx *= 1.5f;
                    vy *= 1.5f;
                }
                rc = multilerp_15_17_20(sim, npc, &dmg);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_projectile_new(sim, cx, cy, vx, vy, 920, dmg, 0.0f,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->local_ai[0] = 25.0f;
                if (num22 > 4)
                    break;
            }
        }
        return TR_TICK_OK;
    }
    if (!(fabsf(dx) < 500.0f && fabsf(dy) < 550.0f))
        return TR_TICK_OK;
    if (!tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                              npc->height, pl->position.x, pl->position.y,
                              pl->width, pl->height)
        || npc->velocity.y != 0.0f)
        return TR_TICK_OK;
    npc->ai[0] = -40.0f;
    if (npc->velocity.y == 0.0f)
        npc->velocity.x *= 0.9f;
    if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
        float d0 = dist, k;
        int32_t slot = -1;

        dy = pl->position.y - cy
            - (float)tr_rng_next_range(&sim->main_rand, 0, 200, is658 ? 46105u : 46143u);
        k = (float)sqrt((double)(dx * dx + dy * dy));
        k = 4.5f / k;
        k *= 2.0f;
        if (d0 > 350.0f)
            k *= is658 ? 2.0f : 1.75f;
        else if (d0 > 250.0f)
            k *= is658 ? 1.5f : 1.25f;
        dx *= k;
        dy *= k;
        npc->local_ai[0] = is658 ? 50.0f : 40.0f;
        if (!is658 && tr_npc_expert_mode(sim))
            npc->local_ai[0] = 30.0f;
        rc = multilerp_15_17_20(sim, npc, &dmg);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_projectile_new(sim, cx, cy, dx, dy, is658 ? 920 : 921, dmg, 0.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_npc_projectile_from_npc(sim, npc, slot);
    }
    return TR_TICK_OK;
}

static int spiked_jungle_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Spiked Jungle Slime. NPC.cs 46167-46213 (expertMode arm fails closed). */
    const tr_tick_player_t *pl;
    tr_collision_query_t cq;
    float cx, cy, num28, num29, num30;
    int ti;

    if (npc->local_ai[0] > 0.0f)
        npc->local_ai[0] -= 1.0f;
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Spiked Jungle Slime target NPC.cs 46172");
    pl = &sim->players[ti];
    if (npc->wet || pl->npc_type_no_aggro[npc->type])
        return TR_TICK_OK;
    cx = npc->position.x + (float)npc->width * 0.5f;
    cy = npc->position.y + (float)npc->height * 0.5f;
    num28 = pl->position.x + (float)pl->width * 0.5f - cx;
    num29 = pl->position.y - cy;
    num30 = (float)sqrt((double)(num28 * num28 + num29 * num29));
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    if (tr_npc_expert_mode(sim) && num30 < 200.0f
        && tr_collision_can_hit(&cq, npc->position.x, npc->position.y - 20.0f, npc->width,
                                npc->height + 20, pl->position.x, pl->position.y, pl->width,
                                pl->height)
        && npc->velocity.y == 0.0f) {
        /* Expert fan of five 176 shots. NPC.cs 46177-46193. The classic
         * block below is a separate if and also runs this tick.
         * GetAttackDamage_ForProjectiles(13f, 13f) is 13. */
        npc->ai[0] = -40.0f;
        if (npc->velocity.y == 0.0f)
            npc->velocity.x *= 0.9f;
        if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
            int l;

            if (npc->strength_multiplier != 1.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented journey GetAttackDamage NPC.cs 1188");
            for (l = 0; l < 5; l++) {
                float vx = (float)(l - 2);
                float vy = -2.0f;
                float inv;
                float mag;
                int32_t r;
                int32_t slot = -1;
                int rc;

                r = tr_rng_next_range(&sim->main_rand, -50, 51, 46184u);
                vx *= 1.0f + (float)r * 0.02f;
                r = tr_rng_next_range(&sim->main_rand, -50, 51, 46185u);
                vy *= 1.0f + (float)r * 0.02f;
                /* FNA Vector2.Normalize: multiply by 1 / Length. */
                inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
                vx *= inv;
                vy *= inv;
                r = tr_rng_next_range(&sim->main_rand, -50, 51, 46187u);
                mag = 3.0f + (float)r * 0.01f;
                vx *= mag;
                vy *= mag;
                rc = tr_projectile_new(sim, cx, cy, vx, vy, 176, 13, 0.0f,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->local_ai[0] = 80.0f;
            }
        }
    }
    if (!(num30 < 400.0f))
        return TR_TICK_OK;
    if (!tr_collision_can_hit(&cq, npc->position.x, npc->position.y - 20.0f,
                              npc->width, npc->height + 20, pl->position.x,
                              pl->position.y, pl->width, pl->height)
        || npc->velocity.y != 0.0f)
        return TR_TICK_OK;
    npc->ai[0] = -80.0f;
    if (npc->velocity.y == 0.0f)
        npc->velocity.x *= 0.9f;
    if (sim->world.net_mode != 1 && npc->local_ai[0] == 0.0f) {
        int32_t slot = -1;
        int rc;

        num29 = pl->position.y - cy
            - (float)tr_rng_next_range(&sim->main_rand, -30, 20, 46202u);
        num29 -= num30 * 0.05f;
        num28 = pl->position.x - cx
            - (float)tr_rng_next_range(&sim->main_rand, -20, 20, 46204u);
        num30 = (float)sqrt((double)(num28 * num28 + num29 * num29));
        num30 = 7.0f / num30;
        num28 *= num30;
        num29 *= num30;
        npc->local_ai[0] = 65.0f;
        rc = tr_projectile_new(sim, cx, cy, num28, num29, 176, 13, 0.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_npc_projectile_from_npc(sim, npc, slot);
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_001(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    int32_t type;
    tr_collision_ctx_t ctx;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_001 has no sim");

    type = npc->type;

    /* NPC.cs 45837-45838 */
    if (type == 1 && (npc->ai[1] == 1.0f || npc->ai[1] == 2.0f || npc->ai[1] == 3.0f))
        npc->ai[1] = -1.0f;

    if (type == 1 && npc->ai[1] == 75.0f) {
        /* NPC.cs 45841-45842. Dust.NewDust is skipped under dedServ before
         * RNG (GOAL.md D2), so Next(12) is not consumed. */
        float num = 0.3f;
        int lrc = tr_light_add(sim, (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f), (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f), 0.8f * num, 0.7f * num, 0.1f * num);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    /* NPC.cs 45852-45863 */
    if (type == 1 && npc->ai[1] == 0.0f && sim->world.net_mode != 1 && npc->value > 0.0f) {
        npc->ai[1] = -1.0f;
        if (sim->world.remix_world && npc->ai[0] != -999.0f) {
            if (tr_rng_next_max(&sim->main_rand, 3, 45854u) == 0) {
                npc->ai[1] = 75.0f;
                npc->net_update = 1;
            } else if (tr_rng_next_max(&sim->main_rand, 20, 45858u) == 0) {
                npc->ai[1] = (float)slime_body_item(sim, npc->ai[0] == -999.0f);
                npc->net_update = 1;
            }
        } else if (tr_rng_next_max(&sim->main_rand, 20, 45858u) == 0) {
            npc->ai[1] = (float)slime_body_item(sim, npc->ai[0] == -999.0f);
            npc->net_update = 1;
        }
    }

    if (type == 1 && npc->ai[0] == -999.0f) {
        npc->frame.y = 0;
        npc->frame_counter = 0.0;
        npc->rotation = 0.0f;
        return TR_TICK_OK;
    }

    if (type == 244) {
        /* Rainbow Slime light and colour. NPC.cs 45872-45881, 46426-46433. */
        float r3 = (float)sim->world.disco_r / 255.0f;
        float g3 = (float)sim->world.disco_g / 255.0f;
        float b3 = (float)sim->world.disco_b / 255.0f;
        int lrc = tr_light_add(sim,
                               (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                               (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f),
                               r3, g3, b3);
        if (lrc != TR_TICK_OK)
            return lrc;
        npc->color.r = (uint8_t)sim->world.disco_r;
        npc->color.g = (uint8_t)sim->world.disco_g;
        npc->color.b = (uint8_t)sim->world.disco_b;
        npc->color.a = 100;
        npc->alpha = 175;
    }

    flag = 0;
    if (!sim->world.day_time || npc->life != npc->life_max
        || (double)npc->position.y > sim->world.world_surface * 16.0
        || sim->world.slime_rain)
        flag = 1;

    if (sim->world.remix_world && type == 59 && npc->life == npc->life_max)
        flag = 0;

    if (type == 81) {
        flag = 1;
        if (tr_rng_next_max(&sim->main_rand, 30, 45892u) == 0) {
            /* NPC.cs 45893-45896: dust 14 at position + netOffset,
             * velocity *= 0.3 (critters lane). */
            int32_t ds = 6000;
            int rc0 = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x,
                                      npc->position.y + npc->net_offset.y, npc->width,
                                      npc->height, 14, 0.0f, 0.0f, npc->alpha,
                                      npc->color.r, npc->color.g, npc->color.b,
                                      npc->color.a, 1.0f, &ds);
            if (rc0 == TR_TICK_OK)
                rc0 = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc0 != TR_TICK_OK)
                return rc0;
        }
    }

    if ((type == 377 || type == 446) && npc->target != 255) {
        /* NPC.cs 45900: frog / toad slime aggro within 200 px, dry only. */
        const tr_tick_player_t *tp;
        float dx, dy;

        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented critter slime aggro target NPC.cs 45900");
        tp = &sim->players[npc->target];
        if (!tp->dead) {
            dx = npc->position.x + (float)(npc->width / 2)
                - (tp->position.x + (float)(tp->width / 2));
            dy = npc->position.y + (float)(npc->height / 2)
                - (tp->position.y + (float)(tp->height / 2));
            if ((float)sqrt((double)(dx * dx + dy * dy)) <= 200.0f && !npc->wet)
                flag = 1;
        }
    }

    if (type == 183 || type == 304 || type == 667)
        flag = 1;
    if (type == 244) { /* NPC.cs 45912-45915 */
        flag = 1;
        npc->ai[0] += 2.0f;
    }

    if (type == 147 && tr_rng_next_max(&sim->main_rand, 10, 45917u) == 0) {
        /* NPC.cs 45917-45923. Culled dust; the dummy slot takes noGravity
         * and the velocity scale. */
        int32_t ds = 6000;
        int drc = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x,
                                  npc->position.y + npc->net_offset.y,
                                  npc->width, npc->height, 76, 0.0f, 0.0f, 0, 0,
                                  0, 0, 0, 1.0f, &ds);

        if (drc == TR_TICK_OK)
            drc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (drc == TR_TICK_OK)
            drc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (drc != TR_TICK_OK)
            return drc;
    }

    if (type == 667) {
        /* Golden Slime sparkle. NPC.cs 45925-45941. Velocity.Length()
         * short-circuits the roll. Light: Color(204, 181, 72) * 1.1, the B
         * channel / 255 * 1.1 too (NPC.cs 45927). */
        int lrc = tr_light_add(sim, (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f), (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f), 204.0f / 255.0f * 1.1f, 181.0f / 255.0f * 1.1f, 72.0f / 255.0f * 1.1f);
        if (lrc != TR_TICK_OK)
            return lrc;
        float vlen = (float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                          + npc->velocity.y * npc->velocity.y));

        if (vlen > 1.0f || tr_rng_next_max(&sim->main_rand, 4, 45928u) != 0) {
            int32_t ds = 6000;
            int drc = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x - 8.0f,
                                      npc->position.y + npc->net_offset.y - 8.0f,
                                      npc->width + 16, npc->height + 16, 246,
                                      0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
            if (drc != TR_TICK_OK)
                return drc;
        }
    }

    if (type == 676) {
        /* Shimmer Slime sparkle. NPC.cs 45943-45964 (critters lane).
         * Lighting.AddLight(Center, 23): TorchColor(23) at ((int)X / 16,
         * (int)Y / 16) through AddLight(int, int, float, float, float).
         * NPC.cs 45944, Lighting.cs 161-165. */
        float tr, tg, tb;
        int lrc;
        tr_light_torch_color(sim, 23, &tr, &tg, &tb);
        lrc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16,
                           (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16, tr, tg, tb);
        if (lrc != TR_TICK_OK)
            return lrc;
        int go = vec_len(npc->velocity.x, npc->velocity.y) > 1.0f
            && tr_rng_next_max(&sim->main_rand, 3, 45945u) == 0;
        if (!go)
            go = tr_rng_next_max(&sim->main_rand, 5, 45945u) == 0;
        if (go) {
            /* NextVector2FromRectangle(Hitbox). Utils.cs 761. */
            float px = (float)(int32_t)npc->position.x
                + (float)tr_rng_next_double(&sim->main_rand, 45946u) * (float)npc->width;
            float py = (float)(int32_t)npc->position.y
                + (float)tr_rng_next_double(&sim->main_rand, 45946u) * (float)npc->height;
            float hue, vx, vy;
            uint8_t cr, cg, cb;
            int32_t ds = 6000;
            int drc = tr_npc_dust_new(sim, px, py, 0, 0, 306, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_i32(sim, ds, "alpha", 127);
            hue = fmodf((float)sim->world.time_for_visual_effects / 300.0f
                            + (float)tr_rng_next_double(&sim->main_rand, 45951u) * 0.1f,
                        1.0f);
            tr_projectile_hsl_to_rgb(hue, 1.0f, 0.65f, &cr, &cg, &cb);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_color(sim, ds, "color", cr, cg, cb, 0);
            vx = (px - (npc->position.x + (float)(npc->width / 2))) * 0.1f;
            vy = (py - (npc->position.y + (float)(npc->height / 2))) * 0.1f;
            vx *= 0.25f;
            if (vy > 0.0f)
                vy *= -1.0f;
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "scale",
                                          (float)tr_rng_next_double(&sim->main_rand, 45959u) * 0.3f
                                              + 0.5f);
            if (drc == TR_TICK_OK)
                drc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f);
            if (drc != TR_TICK_OK)
                return drc;
        }
    }

    if (type == 184) {
        int src = spiked_ice_slime(sim, npc);

        if (src != TR_TICK_OK)
            return src;
        flag = 1;
    }
    if (type == 535) {
        int src = spiked_slime_535(sim, npc);

        if (src != TR_TICK_OK)
            return src;
        flag = 1;
    }
    if (type == 658 || type == 659) {
        int src = qs_minion_shot(sim, npc);

        if (src != TR_TICK_OK)
            return src;
        flag = 1;
    }
    if (type == 204) {
        int src = spiked_jungle_slime(sim, npc);

        if (src != TR_TICK_OK)
            return src;
        flag = 1;
    }

    if (type == 377 || type == 446) {
        if (npc->local_ai[2] < 90.0f)
            npc->local_ai[2] += 1.0f;
        else
            npc->friendly = 0;
    }

    if (type == 59) {
        /* NPC.cs 46223-46229. Lighting.AddLight (46225) at the netOffset
         * position; Dust.NewDust (type 6, alpha 100, scale 1.7) then noGravity
         * on the returned slot, which is the dummy 6000 when culled (critters
         * lane, sh-lavaslime). */
        int32_t ds = 6000;
        int rc;
        rc = tr_light_add(sim, (int32_t)((npc->position.x + npc->net_offset.x + (float)(npc->width / 2)) / 16.0f),
                          (int32_t)((npc->position.y + npc->net_offset.y + (float)(npc->height / 2)) / 16.0f),
                          1.0f, 0.3f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x,
                             npc->position.y + npc->net_offset.y,
                             npc->width, npc->height, 6, npc->velocity.x * 0.2f,
                             npc->velocity.y * 0.2f, 100, 0, 0, 0, 0, 1.7f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->ai[2] > 1.0f)
        npc->ai[2] -= 1.0f;

    if (npc->wet) {
        if (npc->collide_y)
            npc->velocity.y = -2.0f;
        if (npc->velocity.y < 0.0f && npc->ai[3] == npc->position.x) {
            npc->direction *= -1;
            npc->ai[2] = 200.0f;
        }
        if (npc->velocity.y > 0.0f)
            npc->ai[3] = npc->position.x;
        if (type == 59 && !sim->world.remix_world) {
            if (npc->velocity.y > 2.0f)
                npc->velocity.y *= 0.9f;
            else if (npc->direction_y < 0)
                npc->velocity.y -= 0.8f;
            npc->velocity.y -= 0.5f;
            if (npc->velocity.y < -10.0f)
                npc->velocity.y = -10.0f;
        } else {
            if (npc->velocity.y > 2.0f)
                npc->velocity.y *= 0.9f;
            npc->velocity.y -= 0.5f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
        }
        if (npc->ai[2] == 1.0f && flag) {
            int rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        }
    }

    npc->ai_action = 0;
    if (npc->ai[2] == 0.0f) {
        npc->ai[0] = -100.0f;
        npc->ai[2] = 1.0f;
        {
            int rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        }
    }

    if (npc->velocity.y == 0.0f) {
        if (npc->collide_y && npc->old_velocity.y != 0.0f) {
            tr_vec2_t pos;
            pos.x = npc->position.x;
            pos.y = npc->position.y;
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            if (tr_collision_solid_collision(&ctx, pos, npc->width, npc->height))
                npc->position.x -= npc->velocity.x + (float)npc->direction;
        }
        if (npc->ai[3] == npc->position.x) {
            npc->direction *= -1;
            npc->ai[2] = 200.0f;
        }
        npc->ai[3] = 0.0f;
        npc->velocity.x *= 0.8f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
        if (flag)
            npc->ai[0] += 1.0f;
        npc->ai[0] += 1.0f;
        if (type == 59 && !sim->world.remix_world)
            npc->ai[0] += 2.0f;
        if (type == 71)
            npc->ai[0] += 3.0f;
        if (type == 667)
            npc->ai[0] += 3.0f;
        if (type == 138)
            npc->ai[0] += 2.0f;
        if (type == 183)
            npc->ai[0] += 1.0f;
        if (type == 658)
            npc->ai[0] += 5.0f;
        if (type == 659)
            npc->ai[0] += 3.0f;
        if (type == 304) {
            float num32 = (float)(1 - npc->life / npc->life_max) * 10.0f;
            npc->ai[0] += num32;
        }
        if (type == 377 || type == 446)
            npc->ai[0] += 3.0f;
        if (type == 81) {
            if (npc->scale >= 0.0f)
                npc->ai[0] += 4.0f;
            else
                npc->ai[0] += 1.0f;
        }
        {
            float num33 = -1000.0f;
            int num34 = 0;
            if (type == 659)
                num33 = -500.0f;
            if (type == 667)
                num33 = -400.0f;
            if (npc->ai[0] >= 0.0f)
                num34 = 1;
            if (npc->ai[0] >= num33 && npc->ai[0] <= num33 * 0.5f)
                num34 = 2;
            if (npc->ai[0] >= num33 * 2.0f && npc->ai[0] <= num33 * 1.5f)
                num34 = 3;
            if (num34 > 0) {
                npc->net_update = 1;
                if (flag && npc->ai[2] == 1.0f) {
                    int rc = tr_npc_target_closest(sim, npc, 1);
                    if (rc != TR_TICK_OK) return rc;
                }
                if (num34 == 3) {
                    npc->velocity.y = -8.0f;
                    if (type == 59 && !sim->world.remix_world)
                        npc->velocity.y -= 2.0f;
                    npc->velocity.x += (float)(3 * npc->direction);
                    if (type == 59 && !sim->world.remix_world)
                        npc->velocity.x += 0.5f * (float)npc->direction;
                    npc->ai[0] = -200.0f;
                    npc->ai[3] = npc->position.x;
                } else {
                    npc->velocity.y = -6.0f;
                    npc->velocity.x += (float)(2 * npc->direction);
                    if (type == 59 && !sim->world.remix_world)
                        npc->velocity.x += (float)(2 * npc->direction);
                    npc->ai[0] = -120.0f;
                    if (num34 == 1)
                        npc->ai[0] += num33;
                    else
                        npc->ai[0] += num33 * 2.0f;
                }
                if (type == 659) {
                    npc->velocity.y *= 1.6f;
                    npc->velocity.x *= 1.2f;
                }
                if (type == 685) {
                    npc->velocity.y *= 0.5f;
                    npc->velocity.x *= 0.2f;
                    if (tr_rng_next_max(&sim->main_rand, 2, 46385u) == 0)
                        npc->direction *= -1;
                }
                if (type == 141) {
                    npc->velocity.y *= 1.3f;
                    npc->velocity.x *= 1.2f;
                }
                if (type == 377 || type == 446) {
                    npc->velocity.y *= 0.9f;
                    npc->velocity.x *= 0.6f;
                    if (flag) {
                        npc->direction = -npc->direction;
                        npc->velocity.x *= -1.0f;
                    }
                }
            } else if (npc->ai[0] >= -30.0f) {
                npc->ai_action = 1;
            }
        }
    } else if (npc->target < 255
               && ((npc->direction == 1 && npc->velocity.x < 3.0f)
                   || (npc->direction == -1 && npc->velocity.x > -3.0f))) {
        if (npc->collide_x && fabsf(npc->velocity.x) == 0.2f)
            npc->position.x -= 1.4f * (float)npc->direction;
        if (npc->collide_y && npc->old_velocity.y != 0.0f) {
            tr_vec2_t pos;
            pos.x = npc->position.x;
            pos.y = npc->position.y;
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            if (tr_collision_solid_collision(&ctx, pos, npc->width, npc->height))
                npc->position.x -= npc->velocity.x + (float)npc->direction;
        }
        if ((npc->direction == -1 && (double)npc->velocity.x < 0.01)
            || (npc->direction == 1 && (double)npc->velocity.x > -0.01))
            npc->velocity.x += 0.2f * (float)npc->direction;
        else
            npc->velocity.x *= 0.93f;
    }
    return TR_TICK_OK;
}
