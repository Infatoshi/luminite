/* Exact port of Projectile.VanillaAI aiStyle 46 (rainbow rod trail).
 * Oracle: Projectile.cs 21027-21107 inline body. Census types 250 (Rainbow
 * Front) and 251 (Rainbow Back). Other types fail closed.
 *
 * Type 250 flies, clamps timeLeft, and NewProjectile-spawns type 251
 * trail segments. Type 251 inits rotation / timeLeft, damps velocity, and
 * fades alpha. Lighting.AddLight (ProjLight) and GetAlpha colour cycling
 * are presentation; Dust and PlaySound are skipped under Main.dedServ.
 * Tile collision uses the shared HandleMovement Kill path.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style46_types[] = { 250, 251 };

int tr_projectile_style46_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style46_types) / sizeof(k_style46_types[0]); i++) {
        if (k_style46_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint8_t tile_liquid_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint8_t tile_liquid_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return (uint8_t)(w->liquid[tr_tile_id(w, x, y)].flags & TR_LIQUID_TYPE_MASK);
}

static int in_world_fluff(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t fluff)
{
    /* WorldGen.InWorld. WorldGen.cs 5069-5074. */
    return tr_worldgen_in_world(x, y, fluff, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
}

static int style46_new_trail(tr_tick_sim_t *sim, const tr_tick_projectile_t *parent)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;

    /* Projectile.cs 21046. GetProjectileSource_FromThis is EntitySource_Parent
     * (Projectile.cs 16486). ApplyStatsFromSource stacks parent crit /
     * armorPenetration. FindBannerToAssociateTo copies bannerIdToRespondTo. */
    rc = tr_projectile_new(sim, center_x(parent), center_y(parent),
                           parent->velocity.x * 0.001f,
                           parent->velocity.y * 0.001f, 251, parent->damage,
                           parent->knock_back, parent->owner, 0.0f, 0.0f, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 46 NewProjectile slot %d Projectile.cs 21046",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += parent->crit;
    child->armor_penetration += parent->armor_penetration;
    child->banner_id_to_respond_to = parent->banner_id_to_respond_to;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_046(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w;
    int32_t num361;
    int32_t num362;
    int32_t num363;
    int rc;
    float num364;
    float x3;
    float y3;
    float num365;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 46 has no sim");
    if (!tr_projectile_style46_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 46 type=%d Projectile.cs 21028",
                                (int)proj->type);
    }

    /* Projectile.cs 21029-21032. Shimmer Kill does not return. */
    w = &sim->ck->world;
    num361 = tr_f32_to_i32(center_x(proj) / 16.0f);
    num362 = tr_f32_to_i32(center_y(proj) / 16.0f);
    if (in_world_fluff(sim, num361, num362, 0) && tile_in_world(w, num361, num362)
        && tile_liquid_at(w, num361, num362) > 0
        && tile_liquid_type_at(w, num361, num362) == 3) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num363 = 2400;
    if (proj->type == 250) {
        int32_t point_x;
        int32_t point_y;

        /* Center.ToTileCoordinates. Same (int)(Center/16) as num361/num362. */
        point_x = num361;
        point_y = num362;
        if (!in_world_fluff(sim, point_x, point_y, 2)
            || !tile_in_world(w, point_x, point_y)) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }

        if (proj->owner == sim->world.my_player) {
            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] > 4.0f) {
                proj->local_ai[0] = 3.0f;
                rc = style46_new_trail(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (proj->time_left > num363)
                proj->time_left = num363;
        }

        num364 = 1.0f;
        if (proj->velocity.y < 0.0f)
            num364 -= proj->velocity.y / 3.0f;

        proj->ai[0] += num364;
        if (proj->ai[0] > 30.0f) {
            proj->velocity.y += 0.5f;
            if (proj->velocity.y > 0.0f)
                proj->velocity.x *= 0.95f;
            else
                proj->velocity.x *= 1.05f;
        }

        x3 = proj->velocity.x;
        y3 = proj->velocity.y;
        num365 = (float)sqrt((double)(x3 * x3 + y3 * y3));
        num365 = 15.95f * proj->scale / num365;
        x3 *= num365;
        y3 *= num365;
        proj->velocity.x = x3;
        proj->velocity.y = y3;
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            - 1.57f;
        return TR_TICK_OK;
    }

    /* Type 251 trail segment. Projectile.cs 21078-21106. */
    if (proj->local_ai[0] == 0.0f) {
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = -1;
        else
            proj->sprite_direction = 1;
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            - 1.57f;
        proj->local_ai[0] = 1.0f;
        proj->time_left = num363;
    }

    proj->velocity.x *= 0.98f;
    proj->velocity.y *= 0.98f;
    if (proj->rotation == 0.0f) {
        proj->alpha = 255;
    } else if (proj->time_left < 10) {
        proj->alpha = 255
            - tr_f32_to_i32(255.0f * (float)proj->time_left / 10.0f);
    } else if (proj->time_left > num363 - 10) {
        int32_t num366 = num363 - proj->time_left;
        proj->alpha = 255 - tr_f32_to_i32(255.0f * (float)num366 / 10.0f);
    } else {
        proj->alpha = 0;
    }
    return TR_TICK_OK;
}
