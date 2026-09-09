/* Exact port of the inline aiStyle 28 body (Wall of Flesh eye).
 * Oracle: NPC.cs 17902-18042. Census type 114. Unknown types fail closed.
 * FindFrame: NPC.cs 55820-55836. Projectile.NewProjectile type 83 at 18039. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style28_types[] = {
    114
};

int tr_npc_style28_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style28_types) / sizeof(k_style28_types[0]); i++) {
        if (k_style28_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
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
    return &sim->players[i];
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Collision.CanHit(position, width, height, player.position, ...). NPC.cs 18003. */
static int style28_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                  const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

/* Item.NPCtoBanner. Item.cs 1897. Type 114 is not in the switch; default 0. */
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

static int style28_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        float x, float y, float vx, float vy,
                        int32_t damage)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile type 83 (Death Laser). NPC.cs 18039.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). */
    rc = tr_projectile_new(sim, x, y, vx, vy, 83, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_028 NewProjectile slot %d NPC.cs 18039",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource for an NPC parent. Projectile.TML.cs 119-123. */
    proj->original_damage = proj->damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    /* NetMessage.SendData skipped at netMode 0. Projectile.cs 9375. */
    return TR_TICK_OK;
}

int tr_npc_ai_style_028(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t wof;
    tr_tick_npc_t *wall;
    tr_tick_player_t *pl;
    int32_t ti;
    float num391;
    float vector39_x;
    float vector39_y;
    float num392;
    float num393;
    float num394;
    float num395;
    int flag27;
    int32_t num396;
    float num397;
    int32_t num398;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_028 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_028 has no checkpoint");
    if (!tr_npc_style28_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=28 NPC.cs 17902",
                                (int)npc->type);

    /* NPC.cs 17904-17907. No wall: despawn and leave AI. */
    wof = sim->world.wof_npc_index;
    if (wof < 0) {
        npc->active = 0;
        return TR_TICK_OK;
    }

    wall = npc_at(sim, wof);
    if (!wall)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_028 wofNPCIndex %d NPC.cs 17909", (int)wof);

    npc->real_life = wof;
    if (wall->life > 0)
        npc->life = wall->life;

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    npc->position.x = wall->position.x;
    npc->direction = wall->direction;
    npc->sprite_direction = npc->direction;

    /* Integer division, then float. NPC.cs 17917. */
    num391 = (float)((sim->world.wof_draw_area_bottom
                      + sim->world.wof_draw_area_top) / 2);
    if (!(npc->ai[0] > 0.0f))
        num391 = (num391 + (float)sim->world.wof_draw_area_bottom) / 2.0f;
    else
        num391 = (num391 + (float)sim->world.wof_draw_area_top) / 2.0f;
    num391 -= (float)(npc->height / 2);
    if (npc->position.y > num391 + 1.0f)
        npc->velocity.y = -1.0f;
    else if (npc->position.y < num391 - 1.0f)
        npc->velocity.y = 1.0f;
    else {
        npc->velocity.y = 0.0f;
        npc->position.y = num391;
    }

    if (npc->velocity.y > 5.0f)
        npc->velocity.y = 5.0f;
    if (npc->velocity.y < -5.0f)
        npc->velocity.y = -5.0f;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_028 missing player NPC.cs 17938");

    vector39_x = npc->position.x + (float)npc->width * 0.5f;
    vector39_y = npc->position.y + (float)npc->height * 0.5f;
    num392 = pl->position.x + (float)(pl->width / 2) - vector39_x;
    num393 = pl->position.y + (float)(pl->height / 2) - vector39_y;
    num394 = (float)sqrt((double)(num392 * num392 + num393 * num393));
    num395 = num394;
    (void)num395;
    num392 *= num394;
    num393 *= num394;
    flag27 = 1;
    if (npc->direction > 0) {
        if (pl->position.x + (float)(pl->width / 2)
            > npc->position.x + (float)(npc->width / 2)) {
            npc->rotation = (float)atan2((double)(0.0f - num393),
                                         (double)(0.0f - num392))
                + 3.14f;
        } else {
            npc->rotation = 0.0f;
            flag27 = 0;
        }
    } else if (pl->position.x + (float)(pl->width / 2)
               < npc->position.x + (float)(npc->width / 2)) {
        npc->rotation = (float)atan2((double)num393, (double)num392) + 3.14f;
    } else {
        npc->rotation = 0.0f;
        flag27 = 0;
    }

    /* Nested Main.netMode == 1 return. NPC.cs 17962. Fixtures are netMode 0. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    num396 = 4;
    npc->local_ai[1] += 1.0f;
    if ((double)wall->life < (double)wall->life_max * 0.75) {
        npc->local_ai[1] += 1.0f;
        num396++;
    }
    if ((double)wall->life < (double)wall->life_max * 0.5) {
        npc->local_ai[1] += 1.0f;
        num396++;
    }
    if ((double)wall->life < (double)wall->life_max * 0.25) {
        npc->local_ai[1] += 1.0f;
        num396 += 2;
    }
    if ((double)wall->life < (double)wall->life_max * 0.1) {
        npc->local_ai[1] += 2.0f;
        num396 += 3;
    }
    if (expert_mode(sim)) {
        npc->local_ai[1] += 0.5f;
        num396++;
        if ((double)wall->life < (double)wall->life_max * 0.1) {
            npc->local_ai[1] += 2.0f;
            num396 += 3;
        }
    }

    if (npc->local_ai[2] == 0.0f) {
        if (npc->local_ai[1] > 600.0f) {
            npc->local_ai[2] = 1.0f;
            npc->local_ai[1] = 0.0f;
        }
    } else {
        if (!(npc->local_ai[1] > 45.0f)
            || !style28_can_hit_player(sim, npc, pl))
            return TR_TICK_OK;

        npc->local_ai[1] = 0.0f;
        npc->local_ai[2] += 1.0f;
        if (npc->local_ai[2] >= (float)num396)
            npc->local_ai[2] = 0.0f;

        if (flag27) {
            num397 = 9.0f;
            num398 = 11;
            if ((double)wall->life < (double)wall->life_max * 0.5) {
                num398++;
                num397 += 1.0f;
            }
            if ((double)wall->life < (double)wall->life_max * 0.25) {
                num398++;
                num397 += 1.0f;
            }
            if ((double)wall->life < (double)wall->life_max * 0.1) {
                num398 += 2;
                num397 += 2.0f;
            }
            vector39_x = npc->position.x + (float)npc->width * 0.5f;
            vector39_y = npc->position.y + (float)npc->height * 0.5f;
            num392 = pl->position.x + (float)pl->width * 0.5f - vector39_x;
            num393 = pl->position.y + (float)pl->height * 0.5f - vector39_y;
            num394 = (float)sqrt((double)(num392 * num392 + num393 * num393));
            num394 = num397 / num394;
            num392 *= num394;
            num393 *= num394;
            vector39_x += num392;
            vector39_y += num393;
            rc = style28_fire(sim, npc, vector39_x, vector39_y,
                              num392, num393, num398);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style28(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* VanillaFindFrame Wall of Flesh / eye. NPC.cs 55820-55836.
     * dedServ keeps frame height 1. NPC.cs 50535-50547. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (!tr_npc_style28_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-28 type NPC.cs 55820");
    }
    if (npc->ai[2] == 0.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 12.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 55829");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
    } else {
        npc->frame.y = 0;
        npc->frame_counter = -60.0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
