/* Exact port of NPC.AI_037_Destroyer for types 134/135/136.
 * Oracle: NPC.cs 20327-20329 / 37314-37700. Census ai_styles.json style=37.
 * Unreached enrage, despawn, mech-queen, HitEffect, and laser fire stay
 * fail-closed. */

#include "terraria/light.h"
#include "terraria/dust_cull.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style37_types[] = {
    134, 135, 136
};

int tr_npc_style37_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style37_types) / sizeof(k_style37_types[0]); i++) {
        if (k_style37_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_037_Destroyer NPC.cs %d", line);
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54531. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static int is_mech_queen_up(tr_tick_sim_t *sim)
{
    int32_t mq;
    tr_tick_npc_t *n;

    /* NPC.IsMechQueenUp. NPC.cs 958-969. */
    mq = sim->world.npc_mech_queen;
    if (mq >= 0 && mq < 200) {
        n = npc_at(sim, mq);
        if (n && n->active && n->type == 127)
            return 1;
        sim->world.npc_mech_queen = -1;
        return 0;
    }
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

static int style37_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    const tr_tick_player_t *pl;
    int32_t ti;

    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = player_at(sim, ti);
    if (!pl)
        return 0;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

static int spawn_chain(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num5;
    int32_t num6;
    int32_t j;
    int32_t segs;
    int32_t nx;
    int32_t ny;
    int rc;
    tr_tick_npc_t *child;
    tr_tick_npc_t *prev;

    /* NPC.cs 37378-37396. GetDestroyerSegmentsCount is 80. NPC.cs 38295-38300. */
    npc->ai[3] = (float)npc->who_am_i;
    npc->real_life = npc->who_am_i;
    num6 = npc->who_am_i;
    if (sim->world.get_good_world)
        segs = 100;
    else
        segs = 80;
    nx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2));
    ny = tr_f32_to_i32(npc->position.y + (float)npc->height);
    for (j = 0; j <= segs; j++) {
        int32_t num7 = 135;
        if (j == segs)
            num7 = 136;
        rc = tr_npc_new(sim, nx, ny, num7, npc->who_am_i,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &num5);
        if (rc != TR_TICK_OK)
            return rc;
        child = npc_at(sim, num5);
        if (!child)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_037 NewNPC slot %d NPC.cs 37389",
                                    (int)num5);
        child->ai[3] = (float)npc->who_am_i;
        child->real_life = npc->who_am_i;
        child->ai[1] = (float)num6;
        prev = npc_at(sim, num6);
        if (!prev)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_037 prev slot %d NPC.cs 37393",
                                    (int)num6);
        prev->ai[0] = (float)num5;
        /* NetMessage.SendData skipped at netMode 0. NPC.cs 37394. */
        num6 = num5;
    }
    return TR_TICK_OK;
}

static int body_laser(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    tr_tick_player_t *pl;
    float num8;
    float num9;
    float num10;

    /* NPC.cs 37399-37422. */
    npc->local_ai[0] += (float)tr_rng_next_max(&sim->main_rand, 4, 37400u);
    if (npc->local_ai[0] < (float)tr_rng_next_range(&sim->main_rand, 1400, 26000, 37401u))
        return TR_TICK_OK;
    npc->local_ai[0] = 0.0f;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    if (!style37_can_hit_player(sim, npc))
        return TR_TICK_OK;
    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_037 laser missing player NPC.cs 37406");
    num8 = pl->position.x + (float)pl->width * 0.5f
        - (npc->position.x + (float)npc->width * 0.5f)
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 37407u);
    num9 = pl->position.y + (float)pl->height * 0.5f
        - (npc->position.y + (float)(npc->height / 2))
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 37408u);
    num10 = (float)sqrt((double)(num8 * num8 + num9 * num9));
    num10 = 8.0f / num10;
    num8 *= num10;
    num9 *= num10;
    num8 += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 37412u) * 0.05f;
    num9 += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 37413u) * 0.05f;
    {
        /* NPC.cs 37414-37420 (critters lane). GetAttackDamage_ForProjectiles
         * (22, 18); classic amount 0. */
        int32_t dmg = tr_npc_expert_mode(sim)
            ? tr_f32_to_i32(22.0f + (18.0f - 22.0f) * 1.0f) : 22;
        float vx = npc->position.x + (float)npc->width * 0.5f + num8 * 5.0f;
        float vy = npc->position.y + (float)(npc->height / 2) + num9 * 5.0f;
        int32_t slot = -1;
        rc = tr_projectile_new(sim, vx, vy, num8, num9, 100, dmg, 0.0f, sim->world.my_player,
                               0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
            sim->projectiles[slot].time_left = 300;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_037(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t num2;
    int32_t type;
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    int32_t num13;
    int32_t num14;
    int32_t num15;
    int32_t num16;
    int flag2;
    const tr_world_t *w;
    float num18;
    float num19;
    float num20;
    float vector3_x;
    float vector3_y;
    float num21;
    float num22;
    float num23;
    int32_t parent_i;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_037 has no sim");
    type = npc->type;
    if (!tr_npc_style37_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=37 NPC.cs 20327",
                                (int)type);

    num = 0;
    num2 = 10;
    if (is_mech_queen_up(sim) && type != 134)
        return fail_line(sim, 37318);

    if (npc->ai[3] > 0.0f)
        npc->real_life = tr_f32_to_i32(npc->ai[3]);

    ti = npc->target;
    pl = player_at(sim, ti);
    if (ti < 0 || ti == 255 || !pl || pl->dead) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
    }
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_037 missing player NPC.cs 37343");

    if (type >= 134 && type <= 136) {
        /* velocity.Length() discarded. NPC.cs 37347. */
        if (type == 134 || (type != 134
                            && npc_at(sim, tr_f32_to_i32(npc->ai[1]))
                            && npc_at(sim, tr_f32_to_i32(npc->ai[1]))->alpha < 128)) {
            if (npc->alpha != 0) {
                /* NPC.cs 37350-37354 (critters lane: real Dust.NewDust). */
                int k;
                for (k = 0; k < 2; k++) {
                    int32_t ds = 6000;
                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 182, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f,
                                         &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            npc->alpha -= 42;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }
    }

    if (type > 134) {
        int flag = 0;
        if (npc->ai[1] <= 0.0f)
            flag = 1;
        else {
            tr_tick_npc_t *parent = npc_at(sim, tr_f32_to_i32(npc->ai[1]));
            if (!parent || parent->life <= 0)
                flag = 1;
        }
        if (flag) {
            /* NPC.cs 37370-37374 (critters lane). A segment whose parent
             * index is 0 (head in slot 0) takes this every tick. */
            npc->life = 0;
            rc = tr_npc_combat_hit_effect(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_check_dead(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (sim->world.net_mode != 1) {
        if (npc->ai[0] == 0.0f && type == 134) {
            rc = spawn_chain(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (type == 135) {
            rc = body_laser(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    num13 = tr_f32_to_i32(npc->position.x / 16.0f) - 1;
    num14 = tr_f32_to_i32((npc->position.x + (float)npc->width) / 16.0f) + 2;
    num15 = tr_f32_to_i32(npc->position.y / 16.0f) - 1;
    num16 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f) + 2;
    if (num13 < 0)
        num13 = 0;
    if (num14 > sim->world.max_tiles_x)
        num14 = sim->world.max_tiles_x;
    if (num15 < 0)
        num15 = 0;
    if (num16 > sim->world.max_tiles_y)
        num16 = sim->world.max_tiles_y;

    flag2 = 0;
    w = &sim->ck->world;
    {
        int32_t k;
        int32_t l;
        for (k = num13; k < num14; k++) {
            for (l = num15; l < num16; l++) {
                int nact;
                int32_t tt;
                float vx;
                float vy;

                if (!tile_in(w, k, l))
                    continue;
                nact = tile_nactive(w, k, l);
                tt = (int32_t)tile_type_at(w, k, l);
                if ((!nact || (!tile_solid(sim, tt)
                               && (!tile_solid_top(sim, tt)
                                   || tile_frame_y(w, k, l) != 0)))
                    && tile_liquid(w, k, l) <= 64)
                    continue;
                vx = (float)(k * 16);
                vy = (float)(l * 16);
                if (npc->position.x + (float)npc->width > vx
                    && npc->position.x < vx + 16.0f
                    && npc->position.y + (float)npc->height > vy
                    && npc->position.y < vy + 16.0f) {
                    flag2 = 1;
                    break;
                }
            }
            if (flag2)
                break;
        }
    }

    if (!flag2) {
        if (type != 135 || npc->ai[2] != 1.0f) {
            /* NPC.cs 37460-37461. */
            int lrc = tr_light_add(sim, (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                                   (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f),
                                   0.3f, 0.1f, 0.05f);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
        npc->local_ai[1] = 1.0f;
        if (type == 134) {
            int32_t rx = tr_f32_to_i32(npc->position.x);
            int32_t ry = tr_f32_to_i32(npc->position.y);
            int32_t num17 = 1000;
            int flag3 = 1;
            int32_t m;
            int32_t npl;

            if (npc->position.y > pl->position.y) {
                npl = sim->player_count;
                if (npl > TR_TICK_SIM_PLAYER_CAP)
                    npl = TR_TICK_SIM_PLAYER_CAP;
                for (m = 0; m < npl && m < 255; m++) {
                    tr_tick_player_t *p2 = &sim->players[m];
                    int32_t p2x;
                    int32_t p2y;
                    if (!p2->active)
                        continue;
                    p2x = tr_f32_to_i32(p2->position.x) - num17;
                    p2y = tr_f32_to_i32(p2->position.y) - num17;
                    if (rx < p2x + num17 * 2 && p2x < rx + npc->width
                        && ry < p2y + num17 * 2 && p2y < ry + npc->height) {
                        flag3 = 0;
                        break;
                    }
                }
                if (flag3)
                    flag2 = 1;
            }
        }
    } else {
        npc->local_ai[1] = 0.0f;
    }

    num18 = 16.0f;
    if (is_it_day(sim) || pl->dead) {
        /* NPC.cs 37489-37502: fall away; below the rock layer every NPC of
         * this aiStyle despawns (Main.npc[n].active = false). */
        flag2 = 0;
        npc->velocity.y += 1.0f;
        if ((double)npc->position.y > sim->world.world_surface * 16.0) {
            npc->velocity.y += 1.0f;
            num18 = 32.0f;
        }
        if ((double)npc->position.y > sim->world.rock_layer * 16.0) {
            int32_t n;

            for (n = 0; n < 200 && n < sim->npc_count; n++) {
                if (sim->npcs[n].ai_style == npc->ai_style)
                    sim->npcs[n].active = 0;
            }
        }
    }

    num19 = 0.1f;
    num20 = 0.15f;
    if (sim->world.get_good_world) {
        num19 *= 1.2f;
        num20 *= 1.2f;
    }

    vector3_x = npc->position.x + (float)npc->width * 0.5f;
    vector3_y = npc->position.y + (float)npc->height * 0.5f;
    num21 = pl->position.x + (float)(pl->width / 2);
    num22 = pl->position.y + (float)(pl->height / 2);
    num21 = (float)(tr_f32_to_i32(num21 / 16.0f) * 16);
    num22 = (float)(tr_f32_to_i32(num22 / 16.0f) * 16);
    vector3_x = (float)(tr_f32_to_i32(vector3_x / 16.0f) * 16);
    vector3_y = (float)(tr_f32_to_i32(vector3_y / 16.0f) * 16);
    num21 -= vector3_x;
    num22 -= vector3_y;
    num23 = (float)sqrt((double)(num21 * num21 + num22 * num22));

    parent_i = tr_f32_to_i32(npc->ai[1]);
    if (npc->ai[1] > 0.0f && npc->ai[1] < (float)TR_TICK_SIM_NPC_CAP) {
        int32_t num24 = tr_f32_to_i32(44.0f * npc->scale);
        tr_tick_npc_t *parent = npc_at(sim, parent_i);

        /* try { parent read } catch {} NPC.cs 37524-37530. */
        if (parent) {
            vector3_x = npc->position.x + (float)npc->width * 0.5f;
            vector3_y = npc->position.y + (float)npc->height * 0.5f;
            num21 = parent->position.x + (float)(parent->width / 2) - vector3_x;
            num22 = parent->position.y + (float)(parent->height / 2) - vector3_y;
        }
        if (num > 0)
            return fail_line(sim, 37532);
        npc->rotation = (float)atan2((double)num22, (double)num21) + 1.57f;
        num23 = (float)sqrt((double)(num21 * num21 + num22 * num22));
        if (num > 0)
            num24 = num24 / num2 * num;
        num23 = (num23 - (float)num24) / num23;
        num21 *= num23;
        num22 *= num23;
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position.x += num21;
        npc->position.y += num22;
        if (parent) {
            num21 = parent->position.x + (float)(parent->width / 2) - vector3_x;
            num22 = parent->position.y + (float)(parent->height / 2) - vector3_y;
        }
        npc->rotation = (float)atan2((double)num22, (double)num21) + 1.57f;
        return TR_TICK_OK;
    }

    if (!flag2) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->velocity.y += 0.15f;
        if (npc->velocity.y > num18)
            npc->velocity.y = num18;
        if ((double)(fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
            < (double)num18 * 0.4) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x -= num19 * 1.1f;
            else
                npc->velocity.x += num19 * 1.1f;
        } else if (npc->velocity.y == num18) {
            if (npc->velocity.x < num21)
                npc->velocity.x += num19;
            else if (npc->velocity.x > num21)
                npc->velocity.x -= num19;
        } else if (npc->velocity.y > 4.0f) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x += num19 * 0.9f;
            else
                npc->velocity.x -= num19 * 0.9f;
        }
    } else {
        if (npc->sound_delay == 0) {
            float num26 = num23 / 40.0f;
            if (num26 < 10.0f)
                num26 = 10.0f;
            if (num26 > 20.0f)
                num26 = 20.0f;
            npc->sound_delay = tr_f32_to_i32(num26);
            /* SoundEngine.PlaySound skipped under dedServ. NPC.cs 37594. */
        }
        num23 = (float)sqrt((double)(num21 * num21 + num22 * num22));
        {
            float num27 = fabsf(num21);
            float num28 = fabsf(num22);
            float num29 = num18 / num23;

            num21 *= num29;
            num22 *= num29;
            if (((npc->velocity.x > 0.0f && num21 > 0.0f)
                 || (npc->velocity.x < 0.0f && num21 < 0.0f))
                && ((npc->velocity.y > 0.0f && num22 > 0.0f)
                    || (npc->velocity.y < 0.0f && num22 < 0.0f))) {
                if (npc->velocity.x < num21)
                    npc->velocity.x += num20;
                else if (npc->velocity.x > num21)
                    npc->velocity.x -= num20;
                if (npc->velocity.y < num22)
                    npc->velocity.y += num20;
                else if (npc->velocity.y > num22)
                    npc->velocity.y -= num20;
            }
            if ((npc->velocity.x > 0.0f && num21 > 0.0f)
                || (npc->velocity.x < 0.0f && num21 < 0.0f)
                || (npc->velocity.y > 0.0f && num22 > 0.0f)
                || (npc->velocity.y < 0.0f && num22 < 0.0f)) {
                if (npc->velocity.x < num21)
                    npc->velocity.x += num19;
                else if (npc->velocity.x > num21)
                    npc->velocity.x -= num19;
                if (npc->velocity.y < num22)
                    npc->velocity.y += num19;
                else if (npc->velocity.y > num22)
                    npc->velocity.y -= num19;
                if ((double)fabsf(num22) < (double)num18 * 0.2
                    && ((npc->velocity.x > 0.0f && num21 < 0.0f)
                        || (npc->velocity.x < 0.0f && num21 > 0.0f))) {
                    if (npc->velocity.y > 0.0f)
                        npc->velocity.y += num19 * 2.0f;
                    else
                        npc->velocity.y -= num19 * 2.0f;
                }
                if ((double)fabsf(num21) < (double)num18 * 0.2
                    && ((npc->velocity.y > 0.0f && num22 < 0.0f)
                        || (npc->velocity.y < 0.0f && num22 > 0.0f))) {
                    if (npc->velocity.x > 0.0f)
                        npc->velocity.x += num19 * 2.0f;
                    else
                        npc->velocity.x -= num19 * 2.0f;
                }
            } else if (num27 > num28) {
                if (npc->velocity.x < num21)
                    npc->velocity.x += num19 * 1.1f;
                else if (npc->velocity.x > num21)
                    npc->velocity.x -= num19 * 1.1f;
                if ((double)(fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
                    < (double)num18 * 0.5) {
                    if (npc->velocity.y > 0.0f)
                        npc->velocity.y += num19;
                    else
                        npc->velocity.y -= num19;
                }
            } else {
                if (npc->velocity.y < num22)
                    npc->velocity.y += num19 * 1.1f;
                else if (npc->velocity.y > num22)
                    npc->velocity.y -= num19 * 1.1f;
                if ((double)(fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
                    < (double)num18 * 0.5) {
                    if (npc->velocity.x > 0.0f)
                        npc->velocity.x += num19;
                    else
                        npc->velocity.x -= num19;
                }
            }
        }
    }

    npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x)
        + 1.57f;
    if (type == 134) {
        if (flag2) {
            if (npc->local_ai[0] != 1.0f)
                npc->net_update = 1;
            npc->local_ai[0] = 1.0f;
        } else {
            if (npc->local_ai[0] != 0.0f)
                npc->net_update = 1;
            npc->local_ai[0] = 0.0f;
        }
        if (((npc->velocity.x > 0.0f && npc->old_velocity.x < 0.0f)
             || (npc->velocity.x < 0.0f && npc->old_velocity.x > 0.0f)
             || (npc->velocity.y > 0.0f && npc->old_velocity.y < 0.0f)
             || (npc->velocity.y < 0.0f && npc->old_velocity.y > 0.0f))
            && !npc->just_hit)
            npc->net_update = 1;
    }

    if (is_mech_queen_up(sim) && type == 134) {
        /* Head-under-the-queen hold. NPC.cs 37688-37702. */
        const tr_tick_npc_t *q = npc_at(sim, sim->world.npc_mech_queen);
        float mqx, mqy, c, s, spx, spy, num30;
        if (!q)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_037 missing mech queen NPC.cs 37689");
        /* GetMechQueenCenter: Center + (0, -14) for the queen. NPC.cs 38303-38309. */
        mqx = q->position.x + (float)(q->width / 2);
        mqy = q->position.y + (float)(q->height / 2) - 14.0f;
        num30 = q->velocity.x * 0.025f;
        /* spinningpoint.RotatedBy(num30, mechQueenCenter). Utils.cs 966-974. */
        c = (float)cos((double)num30);
        s = (float)sin((double)num30);
        spx = mqx + (0.0f * c - 100.0f * s);
        spy = mqy + (0.0f * s + 100.0f * c);
        /* position = spinningpoint - Size / 2f + queen.velocity (float div). */
        npc->position.x = spx - (float)npc->width / 2.0f + q->velocity.x;
        npc->position.y = spy - (float)npc->height / 2.0f + q->velocity.y;
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->rotation = num30 * 0.75f + 3.14159265358979323846f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style37(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame NPC.cs 50535-50547: num is 1 under dedServ, else the
     * texture frame height. VanillaFindFrame has no 134/136 case; 135
     * shows frame 1 once its probe launched (NPC.cs 55762-55767). */
    int32_t num = 1;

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
    if (npc->type != 134 && npc->type != 135 && npc->type != 136) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame destroyer type NPC.cs 50557");
    }
    if (npc->type == 135)
        npc->frame.y = (npc->ai[2] == 0.0f) ? 0 : num;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
