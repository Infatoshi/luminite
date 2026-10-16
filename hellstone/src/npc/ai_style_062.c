/* Exact port of the inline aiStyle 62 body (Elf Copter).
 * Oracle: NPC.cs 24458-24508. Census ai_styles.json style=62.
 * Types: 347 Elf Copter. Fixtures reach type 347. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style62_types[] = {
    347
};

int tr_npc_style62_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style62_types) / sizeof(k_style62_types[0]); i++) {
        if (k_style62_types[i] == type)
            return 1;
    }
    return 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

/* Entity.Center. Entity.cs 75-78. */
static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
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

/* Collision.CanHit(base.Center, 1, 1, player.Center, 1, 1). NPC.cs 24471. */
static int style62_can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;

    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                entity_center_x(npc->position.x, npc->width),
                                entity_center_y(npc->position.y, npc->height),
                                1, 1,
                                entity_center_x(pl->position.x, pl->width),
                                entity_center_y(pl->position.y, pl->height),
                                1, 1);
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

static int style62_fire(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        float x, float y, float vx, float vy)
{
    int32_t slot;
    int32_t banner;
    int rc;
    tr_tick_projectile_t *proj;

    /* Projectile.NewProjectile type 180 (BulletDeadeye). NPC.cs 24505.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). */
    rc = tr_projectile_new(sim, x, y, vx, vy, 180, 32, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_062 NewProjectile slot %d NPC.cs 24505",
                                (int)slot);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. originalDamage = damage. */
    proj->original_damage = 32;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9387. */
    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    proj->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

int tr_npc_ai_style_062(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float num995;
    float vector132_x;
    float vector132_y;
    float num996;
    float num997;
    float num998;
    float num999;
    int flag49;
    tr_tick_player_t *pl;
    int32_t num1000;
    int32_t num1001;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_062 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_062 has no checkpoint");
    if (!tr_npc_style62_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=62 NPC.cs 24458",
                                (int)npc->type);

    /* NPC.cs 24460. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_062 missing player NPC.cs 24465");

    /* NPC.cs 24461-24470. */
    npc->rotation = fabsf(npc->velocity.x) * (float)npc->direction * 0.1f;
    npc->sprite_direction = npc->direction;
    num995 = 7.0f;
    vector132_x = entity_center_x(npc->position.x, npc->width)
        + (float)(npc->direction * 20);
    vector132_y = entity_center_y(npc->position.y, npc->height) + 6.0f;
    num996 = pl->position.x + (float)pl->width * 0.5f - vector132_x;
    num997 = pl->position.y - vector132_y;
    num998 = (float)sqrt((double)(num996 * num996 + num997 * num997));
    num999 = num995 / num998;
    num996 *= num999;
    num997 *= num999;
    flag49 = style62_can_hit_centers(sim, npc, pl);

    /* NPC.cs 24472-24477. */
    if (sim->world.day_time) {
        num1000 = 60;
        npc->velocity.x = (npc->velocity.x * (float)(num1000 - 1) - num996)
            / (float)num1000;
        npc->velocity.y = (npc->velocity.y * (float)(num1000 - 1) - num997)
            / (float)num1000;
        encourage_despawn(npc, 10);
        return TR_TICK_OK;
    }

    /* NPC.cs 24480-24484. */
    if (num998 > 600.0f || !flag49) {
        num1001 = 60;
        npc->velocity.x = (npc->velocity.x * (float)(num1001 - 1) + num996)
            / (float)num1001;
        npc->velocity.y = (npc->velocity.y * (float)(num1001 - 1) + num997)
            / (float)num1001;
        return TR_TICK_OK;
    }

    /* NPC.cs 24487-24506. */
    npc->velocity.x *= 0.98f;
    npc->velocity.y *= 0.98f;
    if (fabsf(npc->velocity.x) < 1.0f && fabsf(npc->velocity.y) < 1.0f
        && sim->world.net_mode != 1) {
        npc->local_ai[0] += 1.0f;
        if (npc->local_ai[0] >= 15.0f) {
            npc->local_ai[0] = 0.0f;
            num996 = pl->position.x + (float)pl->width * 0.5f - vector132_x;
            num997 = entity_center_y(pl->position.y, pl->height) - vector132_y;
            num996 += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 24494u);
            num997 += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 24495u);
            num996 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24496u)
                * 0.015f;
            num997 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24497u)
                * 0.015f;
            num998 = (float)sqrt((double)(num996 * num996 + num997 * num997));
            num995 = 10.0f;
            num999 = num995 / num998;
            num996 *= num999;
            num997 *= num999;
            num996 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24503u)
                * 0.0125f;
            num997 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 24504u)
                * 0.0125f;
            rc = style62_fire(sim, npc, vector132_x, vector132_y, num996, num997);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style62(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 347. NPC.cs 54986-54994. */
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
    if (npc->type != 347) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-62 type NPC.cs 54986");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter > 1.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y > num * 3)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
