/* Exact port of the inline aiStyle 46 Golem-head body.
 * Oracle: NPC.cs 22073-22259. Census type 246.
 * Fixtures reach the head anchored on an active Golem body (type 245,
 * golemBoss), the ai[0]==0 fireball (projectile 258) when ai[1] hits 300,
 * a player on the far side of the head, and a tick where the head is more
 * than 100 pixels from the attach point. getGoodWorld, scaled GetMyBalance,
 * golemBoss < 0 StrikeNPCNoInteraction, and ai[0]==1 (life < lifeMax/2)
 * stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style46_types[] = {
    246
};

int tr_npc_style46_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style46_types) / sizeof(k_style46_types[0]); i++) {
        if (k_style46_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

/* NPC.GetMyBalance. NPC.cs 11791-11797. Classic / 1-player returns 1. */
static int style46_get_my_balance(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  float *out)
{
    if (npc->stats_are_scaled_for_this_many_players <= 1) {
        *out = 1.0f;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented GetMyBalance scaled NPC.cs 11795");
}

static void fill_query(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Collision.CanHit(base.Center, 1, 1, player.Center, 1, 1). NPC.cs 22201. */
static int style46_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_query(sim, &cq);
    return tr_collision_can_hit(&cq,
                                entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height),
                                1, 1,
                                entity_center_x(pl->position.x, pl->width),
                                entity_center_y(pl->position.y, pl->height),
                                1, 1);
}

/* Item.NPCtoBanner. Item.cs 1897 default. Type 246 is not in the switch. */
static int32_t npc_to_banner(int32_t id)
{
    (void)id;
    return 0;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int fire_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                    float x, float y, float vx, float vy,
                    int32_t proj_type, int32_t damage, int set_time_left,
                    int32_t line)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Nested Main.netMode != 1. NPC.cs 22140 / 22186 / 22225 / 22247. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = tr_projectile_new(sim, x, y, vx, vy, proj_type, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_046 NewProjectile slot %d NPC.cs %d",
                                (int)slot, line);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. already original_damage. */
    proj->original_damage = damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    proj->banner_id_to_respond_to = npc_to_banner(npc_banner_id(npc));
    if (set_time_left)
        proj->time_left = 300;
    /* NetMessage.SendData skipped at netMode 0. */
    return TR_TICK_OK;
}

int tr_npc_ai_style_046(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num706;
    float num707;
    float num708;
    float num709;
    float num710;
    float cx;
    float cy;
    int32_t ti;
    int32_t gb;
    int rc;
    tr_tick_player_t *pl;
    tr_tick_npc_t *body;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_046 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_046 has no checkpoint");
    if (!tr_npc_style46_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=46 NPC.cs 22073",
                                (int)npc->type);

    rc = style46_get_my_balance(sim, npc, &num706);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld AI_046 NPC.cs 22076");

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_046 target %d NPC.cs 22079", (int)ti);

    /* NPC.cs 22079-22080. ZoneLihzhardTemple zone4 bit 5, ZoneJungle zone1 bit 4. */
    if (((pl->zone4.value & (uint8_t)(1u << 5)) == 0
         && (pl->zone1.value & (uint8_t)(1u << 4)) == 0)
        || (double)entity_center_y(pl->position.y, pl->height)
            < sim->world.world_surface * 16.0)
        num706 *= 2.0f;

    /* NPC.cs 22082. */
    npc->no_tile_collide = 1;

    /* NPC.cs 22083-22086. */
    gb = sim->world.npc_golem_boss;
    if (gb < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPCNoInteraction AI_046 NPC.cs 22084");
    if (gb >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_046 golemBoss %d NPC.cs 22090", (int)gb);
    body = &sim->npcs[gb];

    /* NPC.cs 22088-22105. */
    num707 = 100.0f;
    cx = entity_center_x(npc->position.x, npc->width);
    cy = entity_center_y(npc->position.y, npc->height);
    num708 = entity_center_x(body->position.x, body->width) - cx;
    num709 = entity_center_y(body->position.y, body->height) - cy;
    num709 -= 57.0f * npc->scale;
    num708 -= 3.0f * npc->scale;
    num710 = (float)sqrt((double)(num708 * num708 + num709 * num709));
    if (num710 < num707) {
        npc->rotation = 0.0f;
        npc->velocity.x = num708;
        npc->velocity.y = num709;
    } else {
        num710 = num707 / num710;
        npc->velocity.x = num708 * num710;
        npc->velocity.y = num709 * num710;
        npc->rotation = npc->velocity.x * 0.1f;
    }

    /* NPC.cs 22107-22113. */
    if (npc->alpha > 0) {
        npc->alpha -= 10;
        if (npc->alpha < 0)
            npc->alpha = 0;
        npc->ai[1] = 30.0f;
    }

    if (npc->ai[0] == 0.0f) {
        float num712;
        float num713;
        float num714;
        float num715;
        float shot_x;
        float shot_y;
        int32_t num711;

        /* NPC.cs 22115-22143. */
        npc->ai[1] += 1.0f;
        num711 = 300;
        if (npc->ai[1] < 20.0f || npc->ai[1] > (float)(num711 - 20)) {
            npc->ai[1] += 2.0f * (num706 - 1.0f) / 3.0f;
            npc->local_ai[0] = 1.0f;
        } else {
            npc->ai[1] += 1.0f * (num706 - 1.0f) / 2.0f;
            npc->local_ai[0] = 0.0f;
        }
        if (npc->ai[1] >= (float)num711) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[1] = 0.0f;
            shot_x = entity_center_x(npc->position.x, npc->width);
            shot_y = entity_center_y(npc->position.y, npc->height)
                + 10.0f * npc->scale;
            num712 = 8.0f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "AI_046 fire target NPC.cs 22132");
            num713 = pl->position.x + (float)pl->width * 0.5f - shot_x;
            num714 = pl->position.y + (float)pl->height * 0.5f - shot_y;
            num715 = (float)sqrt((double)(num713 * num713 + num714 * num714));
            num715 = num712 / num715;
            num713 *= num715;
            num714 *= num715;
            rc = fire_proj(sim, npc, shot_x, shot_y, num713, num714,
                           258, 18, 0, 22141);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (npc->ai[0] == 1.0f) {
        float num719;
        float vector91_x;
        float vector91_y;
        int32_t num720;
        int hit;

        /* NPC.cs 22145-22252. life < lifeMax/2 is the only way into this
         * arm; fixtures stay at full life so this is reached only if a
         * later capture damages the head. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_046 ai[0]==1 target NPC.cs 22146");
        vector91_x = entity_center_x(npc->position.x, npc->width);
        vector91_y = entity_center_y(npc->position.y, npc->height)
            + 10.0f * npc->scale;
        if (entity_center_x(pl->position.x, pl->width)
            < entity_center_x(npc->position.x, npc->width) - (float)npc->width) {
            npc->local_ai[1] = -1.0f;
            vector91_x -= 40.0f * npc->scale;
        } else if (entity_center_x(pl->position.x, pl->width)
                   > entity_center_x(npc->position.x, npc->width)
                       + (float)npc->width) {
            npc->local_ai[1] = 1.0f;
            vector91_x += 40.0f * npc->scale;
        } else {
            npc->local_ai[1] = 0.0f;
        }

        num719 = (num706 + 3.0f) / 4.0f;
        npc->ai[1] += num719;
        if ((double)npc->life < (double)npc->life_max * 0.4)
            npc->ai[1] += num719;
        if ((double)npc->life < (double)npc->life_max * 0.2)
            npc->ai[1] += num719;

        num720 = 300;
        if (npc->ai[1] < 20.0f || npc->ai[1] > (float)(num720 - 20))
            npc->local_ai[0] = 1.0f;
        else
            npc->local_ai[0] = 0.0f;

        if (npc->ai[1] >= (float)num720) {
            float num721;
            float num722;
            float num723;
            float num724;

            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[1] = 0.0f;
            num721 = 8.0f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "AI_046 phase1 fire target NPC.cs 22178");
            num722 = pl->position.x + (float)pl->width * 0.5f - vector91_x;
            num723 = pl->position.y + (float)pl->height * 0.5f - vector91_y;
            num724 = (float)sqrt((double)(num722 * num722 + num723 * num723));
            num724 = num721 / num724;
            num722 *= num724;
            num723 *= num724;
            rc = fire_proj(sim, npc, vector91_x, vector91_y, num722, num723,
                           258, 24, 0, 22187);
            if (rc != TR_TICK_OK)
                return rc;
        }

        npc->ai[2] += num719;
        if (npc->life < npc->life_max / 3)
            npc->ai[2] += num719;
        if (npc->life < npc->life_max / 4)
            npc->ai[2] += num719;
        if (npc->life < npc->life_max / 5)
            npc->ai[2] += num719;

        hit = style46_can_hit_centers(sim, npc, pl);
        if (!hit)
            npc->ai[2] += 4.0f;

        if (npc->ai[2] > (float)(60 + tr_rng_next_max(&sim->main_rand, 600, 22204u))) {
            int32_t num728 = 28;
            int32_t num729 = 259;

            npc->ai[2] = 0.0f;
            if (npc->local_ai[1] == 0.0f) {
                int32_t num730;
                for (num730 = 0; num730 < 2; num730++) {
                    float num731;
                    float num732;
                    float num733;
                    float num734;
                    float lx;
                    float ly;

                    lx = entity_center_x(npc->position.x, npc->width);
                    ly = entity_center_y(npc->position.y, npc->height)
                        - 22.0f * npc->scale;
                    if (num730 == 0)
                        lx -= 18.0f * npc->scale;
                    else
                        lx += 18.0f * npc->scale;
                    num731 = 11.0f;
                    pl = player_at(sim, npc->target);
                    if (!pl)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                                "AI_046 laser target NPC.cs 22217");
                    num732 = pl->position.x + (float)pl->width * 0.5f - lx;
                    num733 = pl->position.y + (float)pl->height * 0.5f - ly;
                    num734 = (float)sqrt((double)(num732 * num732 + num733 * num733));
                    num734 = num731 / num734;
                    num732 *= num734;
                    num733 *= num734;
                    lx += num732 * 3.0f;
                    ly += num733 * 3.0f;
                    rc = fire_proj(sim, npc, lx, ly, num732, num733,
                                   num729, num728, 1, 22226);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (npc->local_ai[1] != 0.0f) {
                float num736;
                float num737;
                float num738;
                float num739;
                float lx;
                float ly;

                lx = entity_center_x(npc->position.x, npc->width);
                ly = entity_center_y(npc->position.y, npc->height)
                    - 22.0f * npc->scale;
                if (npc->local_ai[1] == -1.0f)
                    lx -= 30.0f * npc->scale;
                else if (npc->local_ai[1] == 1.0f)
                    lx += 30.0f * npc->scale;
                num736 = 12.0f;
                pl = player_at(sim, npc->target);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "AI_046 side laser target NPC.cs 22239");
                num737 = pl->position.x + (float)pl->width * 0.5f - lx;
                num738 = pl->position.y + (float)pl->height * 0.5f - ly;
                num739 = (float)sqrt((double)(num737 * num737 + num738 * num738));
                num739 = num736 / num739;
                num737 *= num739;
                num738 *= num739;
                lx += num737 * 3.0f;
                ly += num738 * 3.0f;
                rc = fire_proj(sim, npc, lx, ly, num737, num738,
                               num729, num728, 1, 22248);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* NPC.cs 22255-22258. Integer division. */
    if (npc->life < npc->life_max / 2)
        npc->ai[0] = 1.0f;
    else
        npc->ai[0] = 0.0f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style46(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 246. NPC.cs 55420-55438. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style46_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-46 type NPC.cs 55420");
    }
    if (npc->ai[0] == 0.0f) {
        if (npc->local_ai[0] == 1.0f)
            npc->frame.y = num;
        else
            npc->frame.y = 0;
    } else if (npc->ai[0] == 1.0f) {
        if (npc->local_ai[0] == 1.0f)
            npc->frame.y = num;
        else
            npc->frame.y = 0;
        if (npc->local_ai[1] == -1.0f)
            npc->frame.y += num * 4;
        if (npc->local_ai[1] == 1.0f)
            npc->frame.y += num * 2;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
