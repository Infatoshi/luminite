/* Exact port of the inline aiStyle 36 body (Prime Laser).
 * Oracle: NPC.cs 20134-20326. Census type 131.
 * Type 131 Prime Laser. Unknown types fail closed.
 * Fixtures reach the limb anchored on a live Skeletron Prime head
 * (aiStyle 32), a hover tick with parent.ai[1]==0, the player on the
 * other side, the ai[2]==0 shot, and the ai[2]==1 chase. Parent-dead
 * HitEffect, EncourageDespawn, and the parent.ai[1]!=0 enrage hover
 * stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style36_types[] = {
    131
};

int tr_npc_style36_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style36_types) / sizeof(k_style36_types[0]); i++) {
        if (k_style36_types[i] == type)
            return 1;
    }
    return 0;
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
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

/* Missing player slot matches a default Player at the origin. */
static void player_xywh(tr_tick_sim_t *sim, int32_t ti,
                        float *px, float *py, int32_t *pw, int32_t *ph)
{
    tr_tick_player_t *pl;

    pl = player_at(sim, ti);
    if (!pl) {
        *px = 0.0f;
        *py = 0.0f;
        *pw = 20;
        *ph = 42;
        return;
    }
    *px = pl->position.x;
    *py = pl->position.y;
    *pw = pl->width;
    *ph = pl->height;
}

static int32_t npc_to_banner(int32_t type)
{
    /* Item.NPCtoBanner. Item.cs 2636-2640. Type 131 has no case, default 0. */
    (void)type;
    return 0;
}

static int fire_death_laser(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            float x, float y, float vx, float vy,
                            uint32_t site)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile type 100 (DeathLaser). NPC.cs 20251 / 20322.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). */
    rc = tr_projectile_new(sim, x, y, vx, vy, 100, 25, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_036 NewProjectile slot %d NPC.cs %u",
                                (int)slot, site);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. originalDamage = damage. */
    proj->original_damage = 25;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    banner = npc_to_banner(npc->type);
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

int tr_npc_ai_style_036(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_npc_t *parent;
    int32_t pi;
    int rc;
    float px;
    float py;
    int32_t pw;
    int32_t ph;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_036 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_036 has no checkpoint");
    if (!tr_npc_style36_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=36 NPC.cs 20135",
                                (int)npc->type);

    /* NPC.cs 20136. spriteDirection = -(int)ai[0]. */
    npc->sprite_direction = -tr_f32_to_i32(npc->ai[0]);

    /* NPC.cs 20137. Parent index is (int)ai[1]. */
    pi = tr_f32_to_i32(npc->ai[1]);
    parent = npc_at(sim, pi);
    if (!parent)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_036 parent slot NPC.cs 20137");

    /* NPC.cs 20137-20143. Parent-dead HitEffect stays fail-closed.
     * netMode 0 takes the HitEffect arm whenever the parent is gone. */
    if (!parent->active || parent->ai_style != 32) {
        /* NPC.cs 20137-20143 (critters lane). netMode != 2 always takes the
         * death arm; the update carries on with the arm inactive. */
        npc->ai[2] += 10.0f;
        npc->life = -1;
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }

    if (npc->ai[2] == 0.0f || npc->ai[2] == 3.0f) {
        float vector68_x;
        float vector68_y;
        float num559;
        float num560;
        float num561;

        /* NPC.cs 20147-20148. Head despawn phase. */
        if (parent->ai[1] == 3.0f) {
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
        }

        if (parent->ai[1] != 0.0f) {
            /* Head spin / rage. NPC.cs 20150-20185 (critters lane). */
            npc->local_ai[0] += 3.0f;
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
                > parent->position.x + (float)(parent->width / 2) - 120.0f * npc->ai[0]) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > 8.0f)
                    npc->velocity.x = 8.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2) - 120.0f * npc->ai[0]) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < -8.0f)
                    npc->velocity.x = -8.0f;
            }
        } else {
        /* NPC.cs 20187-20228. Hover beside the idle head. */
        npc->ai[3] += 1.0f;
        if (npc->ai[3] >= 800.0f) {
            npc->ai[2] += 1.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }

        if (npc->position.y > parent->position.y - 100.0f) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.96f;
            npc->velocity.y -= 0.1f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
        } else if (npc->position.y < parent->position.y - 100.0f) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.96f;
            npc->velocity.y += 0.1f;
            if (npc->velocity.y < -3.0f)
                npc->velocity.y = -3.0f;
        }

        if (npc->position.x + (float)(npc->width / 2)
            > parent->position.x + (float)(parent->width / 2)
            - 180.0f * npc->ai[0]) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.96f;
            npc->velocity.x -= 0.14f;
            if (npc->velocity.x > 8.0f)
                npc->velocity.x = 8.0f;
        }

        if (npc->position.x + (float)(npc->width / 2)
            < parent->position.x + (float)(parent->width / 2)
            - 180.0f * npc->ai[0]) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.96f;
            npc->velocity.x += 0.14f;
            if (npc->velocity.x < -8.0f)
                npc->velocity.x = -8.0f;
        }
        }

        /* NPC.cs 20231-20236. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        vector68_x = npc->position.x + (float)npc->width * 0.5f;
        vector68_y = npc->position.y + (float)npc->height * 0.5f;
        num559 = px + (float)(pw / 2) - vector68_x;
        num560 = py + (float)(ph / 2) - vector68_y;
        num561 = (float)sqrt((double)(num559 * num559 + num560 * num560));
        npc->rotation = (float)atan2((double)num560, (double)num559) - 1.57f;

        /* NPC.cs 20237-20252. netMode 0 is not a client. */
        if (sim->world.net_mode != 1) {
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] > 200.0f) {
                float num562 = 8.0f;
                int32_t rx;
                int32_t ry;

                npc->local_ai[0] = 0.0f;
                num561 = num562 / num561;
                num559 *= num561;
                num560 *= num561;
                rx = tr_rng_next_range(&sim->main_rand, -40, 41, 20247u);
                ry = tr_rng_next_range(&sim->main_rand, -40, 41, 20248u);
                num559 += (float)rx * 0.05f;
                num560 += (float)ry * 0.05f;
                vector68_x += num559 * 8.0f;
                vector68_y += num560 * 8.0f;
                rc = fire_death_laser(sim, npc, vector68_x, vector68_y,
                                      num559, num560, 20251u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 20255-20257. */
    if (npc->ai[2] != 1.0f)
        return TR_TICK_OK;

    {
        float vector69_x;
        float vector69_y;
        float num566;
        float num567;
        float num568;

        /* NPC.cs 20259-20265. */
        npc->ai[3] += 1.0f;
        if (npc->ai[3] >= 200.0f) {
            npc->local_ai[0] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }

        /* NPC.cs 20267-20300. Chase toward player offset. */
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        vector69_x = npc->position.x + (float)npc->width * 0.5f;
        vector69_y = npc->position.y + (float)npc->height * 0.5f;
        num566 = px + (float)(pw / 2) - 350.0f - vector69_x;
        num567 = py + (float)(ph / 2) - 20.0f - vector69_y;
        num568 = (float)sqrt((double)(num566 * num566 + num567 * num567));
        num568 = 7.0f / num568;
        num566 *= num568;
        num567 *= num568;
        if (npc->velocity.x > num566) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.9f;
            npc->velocity.x -= 0.1f;
        }
        if (npc->velocity.x < num566) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.9f;
            npc->velocity.x += 0.1f;
        }
        if (npc->velocity.y > num567) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.9f;
            npc->velocity.y -= 0.03f;
        }
        if (npc->velocity.y < num567) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.9f;
            npc->velocity.y += 0.03f;
        }

        /* NPC.cs 20302-20307. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        vector69_x = npc->position.x + (float)npc->width * 0.5f;
        vector69_y = npc->position.y + (float)npc->height * 0.5f;
        num566 = px + (float)(pw / 2) - vector69_x;
        num567 = py + (float)(ph / 2) - vector69_y;
        num568 = (float)sqrt((double)(num566 * num566 + num567 * num567));
        npc->rotation = (float)atan2((double)num567, (double)num566) - 1.57f;

        /* NPC.cs 20308-20323. TML: netMode != MultiplayerClient. */
        if (sim->world.net_mode != 1) {
            npc->local_ai[0] += 1.0f;
            if (npc->local_ai[0] > 80.0f) {
                float num569 = 10.0f;
                int32_t rx;
                int32_t ry;

                npc->local_ai[0] = 0.0f;
                num568 = num569 / num568;
                num566 *= num568;
                num567 *= num568;
                rx = tr_rng_next_range(&sim->main_rand, -40, 41, 20318u);
                ry = tr_rng_next_range(&sim->main_rand, -40, 41, 20319u);
                num566 += (float)rx * 0.05f;
                num567 += (float)ry * 0.05f;
                vector69_x += num566 * 8.0f;
                vector69_y += num567 * 8.0f;
                rc = fire_death_laser(sim, npc, vector69_x, vector69_y,
                                      num566, num567, 20322u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style36(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 131 has no VanillaFindFrame case. NPC.cs 58637-58685. */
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
    if (!tr_npc_style36_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-36 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
