/* Exact port of the inline aiStyle 35 body (Prime Cannon).
 * Oracle: NPC.cs 19941-20134. Census ai_styles.json style=35.
 * Type 128 Prime Cannon. Unknown types fail closed.
 * Fixtures reach the limb anchored on a live Skeletron Prime head
 * (aiStyle 32), a hover tick beside the head, the player on the
 * other side, and the ai[2]==0 bomb shot (Projectile 102). Parent-dead
 * HitEffect, EncourageDespawn, the ai[2]==1 chase, and unreached
 * arms stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style35_types[] = {
    128
};

int tr_npc_style35_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style35_types) / sizeof(k_style35_types[0]); i++) {
        if (k_style35_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_035 NPC.cs %d", line);
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static int fire_bomb(tr_tick_sim_t *sim, float *x, float *y, float *vx, float *vy,
                     uint32_t site_x, uint32_t site_y, int32_t line)
{
    int32_t slot;
    int rc;

    /* NPC.cs 20054-20058 / 20126-20130. Two Next(-40, 41) draws. */
    *vx += (float)tr_rng_next_range(&sim->main_rand, -40, 41, site_x) * 0.01f;
    *vy += (float)tr_rng_next_range(&sim->main_rand, -40, 41, site_y) * 0.01f;
    *x += *vx * 4.0f;
    *y += *vy * 4.0f;
    /* Projectile.NewProjectile type 102 (BombSkeletronPrime). NPC.cs 20058.
     * The captured after-state keeps bannerIdToRespondTo at 0. */
    rc = tr_projectile_new(sim, *x, *y, *vx, *vy, 102, 0, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_035 NewProjectile slot %d NPC.cs %d",
                                slot, line);
    return TR_TICK_OK;
}

int tr_npc_ai_style_035(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_npc_t *parent;
    int32_t pi;
    int rc;
    float vector66_x;
    float vector66_y;
    float num545;
    float num546;
    float num547;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_035 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_035 has no checkpoint");
    if (!tr_npc_style35_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=35 NPC.cs 19941",
                                (int)npc->type);

    /* NPC.cs 19943. spriteDirection = -(int)ai[0]. */
    npc->sprite_direction = -tr_f32_to_i32(npc->ai[0]);

    /* NPC.cs 19944-19951. Parent index is (int)ai[1]. */
    pi = tr_f32_to_i32(npc->ai[1]);
    parent = npc_at(sim, pi);
    if (!parent)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_035 parent slot NPC.cs 19944");

    /* NPC.cs 19944-19951. Parent-dead HitEffect stays fail-closed. */
    if (!parent->active || parent->ai_style != 32) {
        /* NPC.cs 19944-19951 (critters lane). netMode != 2: dies, and the
         * update carries on with the arm inactive. */
        npc->ai[2] += 10.0f;
        npc->life = -1;
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }

    if (npc->ai[2] == 0.0f) {
        /* NPC.cs 19954-19955. Head despawn phase. */
        if (parent->ai[1] == 3.0f) {
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
        }

        if (parent->ai[1] != 0.0f) {
            /* NPC.cs 19957-19992. Tighter hover while the head is not idle. */
            npc->local_ai[0] += 2.0f;
            if (npc->position.y > parent->position.y - 100.0f) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y -= 0.07f;
                if (npc->velocity.y > 6.0f)
                    npc->velocity.y = 6.0f;
            } else if (npc->position.y < parent->position.y - 100.0f) {
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y += 0.07f;
                if (npc->velocity.y < -6.0f)
                    npc->velocity.y = -6.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                > parent->position.x + (float)(parent->width / 2)
                    - 120.0f * npc->ai[0]) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > 8.0f)
                    npc->velocity.x = 8.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2)
                    - 120.0f * npc->ai[0]) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < -8.0f)
                    npc->velocity.x = -8.0f;
            }
        } else {
            /* NPC.cs 19994-20036. Hover / anchor to the right of the head. */
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 1100.0f) {
                npc->local_ai[0] = 0.0f;
                npc->ai[2] = 1.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
            if (npc->position.y > parent->position.y - 150.0f) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y -= 0.04f;
                if (npc->velocity.y > 3.0f)
                    npc->velocity.y = 3.0f;
            } else if (npc->position.y < parent->position.y - 150.0f) {
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y += 0.04f;
                if (npc->velocity.y < -3.0f)
                    npc->velocity.y = -3.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                > parent->position.x + (float)(parent->width / 2) + 200.0f) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x -= 0.2f;
                if (npc->velocity.x > 8.0f)
                    npc->velocity.x = 8.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2) + 160.0f) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x += 0.2f;
                if (npc->velocity.x < -8.0f)
                    npc->velocity.x = -8.0f;
            }
        }

        /* NPC.cs 20039-20043. Rotation toward the parent offset. */
        vector66_x = npc->position.x + (float)npc->width * 0.5f;
        vector66_y = npc->position.y + (float)npc->height * 0.5f;
        num545 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector66_x;
        num546 = parent->position.y + 230.0f - vector66_y;
        num547 = (float)sqrt((double)(num545 * num545 + num546 * num546));
        npc->rotation = (float)atan2((double)num546, (double)num545) + 1.57f;
        if (sim->world.net_mode != 1) {
            /* NPC.cs 20045-20059. Shot timer and bomb. */
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] > 140.0f) {
                npc->local_ai[0] = 0.0f;
                num547 = 12.0f / num547;
                num545 = (0.0f - num545) * num547;
                num546 = (0.0f - num546) * num547;
                rc = fire_bomb(sim, &vector66_x, &vector66_y,
                               &num545, &num546, 20054u, 20055u, 20058);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 20063-20064. */
    if (npc->ai[2] != 1.0f)
        return TR_TICK_OK;

    {
        /* Chase and rapid bombs. NPC.cs 20066-20132 (critters lane). */
        const tr_tick_player_t *pl;
        float vx, vy, dx, dy, len;
        int32_t ti;
        npc->ai[3] += 1.0f;
        if (npc->ai[3] >= 300.0f) {
            npc->local_ai[0] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 20077);
        pl = &sim->players[ti];
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = parent->position.x + (float)(parent->width / 2) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - 80.0f - vy;
        len = (float)sqrt((double)(dx * dx + dy * dy));
        len = 6.0f / len;
        dx *= len;
        dy *= len;
        if (npc->velocity.x > dx) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.9f;
            npc->velocity.x -= 0.04f;
        }
        if (npc->velocity.x < dx) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.9f;
            npc->velocity.x += 0.04f;
        }
        if (npc->velocity.y > dy) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.9f;
            npc->velocity.y -= 0.08f;
        }
        if (npc->velocity.y < dy) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.9f;
            npc->velocity.y += 0.08f;
        }
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            return fail_line(sim, 20112);
        pl = &sim->players[ti];
        vx = npc->position.x + (float)npc->width * 0.5f;
        vy = npc->position.y + (float)npc->height * 0.5f;
        dx = pl->position.x + (float)(pl->width / 2) - vx;
        dy = pl->position.y + (float)(pl->height / 2) - vy;
        len = (float)sqrt((double)(dx * dx + dy * dy));
        npc->rotation = (float)atan2((double)dy, (double)dx) - 1.57f;
        if (sim->world.net_mode != 1) {
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] > 40.0f) {
                npc->local_ai[0] = 0.0f;
                len = 10.0f / len;
                dx *= len;
                dy *= len;
                rc = fire_bomb(sim, &vx, &vy, &dx, &dy, 20125u, 20126u, 20130);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style35(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaFindFrame has no type 128 case. NPC.cs 50549-58685.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style35_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-35 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
