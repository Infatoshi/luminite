/* Exact port of the inline aiStyle 49 body (Angry Nimbus).
 * Oracle: NPC.cs 22470-22519. Census type 250. Unknown types fail closed.
 * FindFrame: NPC.cs 55390-55399. IdleSounds Next(700) is in npc_update.c. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style49_types[] = {
    250
};

int tr_npc_style49_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style49_types) / sizeof(k_style49_types[0]); i++) {
        if (k_style49_types[i] == type)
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

/* Collision.CanHit(position, width, height, player.position, ...). NPC.cs 22511. */
static int style49_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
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

/* Item.NPCtoBanner. Item.cs 1897-2640. Full switch lives in loot.c
 * (tr_item_npc_to_banner): named negative ids, table for vanilla ids,
 * default 0. */
static int32_t npc_to_banner(int32_t id)
{
    return tr_item_npc_to_banner(id);
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int style49_fire_rain(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t slot;
    int32_t banner;
    int32_t num771;
    int32_t num772;
    int32_t span;
    int rc;
    tr_tick_projectile_t *proj;

    /* Nested Main.netMode != 1. NPC.cs 22511. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    span = npc->width - 20;
    if (span <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_049 Next width NPC.cs 22516");
    /* NPC.cs 22516-22517. */
    num771 = tr_f32_to_i32(npc->position.x + 10.0f
                           + (float)tr_rng_next_max(&sim->main_rand, span, 22516u));
    num772 = tr_f32_to_i32(npc->position.y + (float)npc->height + 4.0f);
    /* Projectile.NewProjectile type 264 (nimbus rain). NPC.cs 22517.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). */
    rc = tr_projectile_new(sim, (float)num771, (float)num772, 0.0f, 5.0f,
                           264, 20, 0.0f, sim->world.my_player,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_049 NewProjectile slot %d NPC.cs 22517",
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

int tr_npc_ai_style_049(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    float num766;
    float num767;
    float num768;
    float num769;
    float num770;
    float cx;
    float cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_049 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_049 has no checkpoint");
    if (!tr_npc_style49_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=49 NPC.cs 22470",
                                (int)npc->type);

    /* NPC.cs 22471-22472. */
    npc->no_gravity = 1;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_049 missing player NPC.cs 22477");

    /* NPC.cs 22473-22478. Center is position + size * 0.5. */
    num766 = 4.0f;
    num767 = 0.25f;
    cx = npc->position.x + (float)npc->width * 0.5f;
    cy = npc->position.y + (float)npc->height * 0.5f;
    num768 = pl->position.x + (float)pl->width * 0.5f - cx;
    num769 = pl->position.y + (float)pl->height * 0.5f - cy - 200.0f;
    num770 = (float)sqrt((double)(num768 * num768 + num769 * num769));
    if (num770 < 20.0f) {
        num768 = npc->velocity.x;
        num769 = npc->velocity.y;
    } else {
        num770 = num766 / num770;
        num768 *= num770;
        num769 *= num770;
    }

    /* NPC.cs 22489-22508. */
    if (npc->velocity.x < num768) {
        npc->velocity.x += num767;
        if (npc->velocity.x < 0.0f && num768 > 0.0f)
            npc->velocity.x += num767 * 2.0f;
    } else if (npc->velocity.x > num768) {
        npc->velocity.x -= num767;
        if (npc->velocity.x > 0.0f && num768 < 0.0f)
            npc->velocity.x -= num767 * 2.0f;
    }

    if (npc->velocity.y < num769) {
        npc->velocity.y += num767;
        if (npc->velocity.y < 0.0f && num769 > 0.0f)
            npc->velocity.y += num767 * 2.0f;
    } else if (npc->velocity.y > num769) {
        npc->velocity.y -= num767;
        if (npc->velocity.y > 0.0f && num769 < 0.0f)
            npc->velocity.y -= num767 * 2.0f;
    }

    /* NPC.cs 22511-22518. */
    if (npc->position.x + (float)npc->width > pl->position.x
        && npc->position.x < pl->position.x + (float)pl->width
        && npc->position.y + (float)npc->height < pl->position.y
        && style49_can_hit_player(sim, npc, pl)
        && sim->world.net_mode != 1) {
        npc->ai[0] += 1.0f;
        if (npc->ai[0] > 8.0f) {
            npc->ai[0] = 0.0f;
            rc = style49_fire_rain(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style49(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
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
    if (!tr_npc_style49_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-49 type NPC.cs 55390");
    }
    /* VanillaFindFrame type 250. NPC.cs 55390-55399. */
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->type < 0 || npc->type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 55398");
    }
    count = sim->world.npc_frame_count[npc->type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
