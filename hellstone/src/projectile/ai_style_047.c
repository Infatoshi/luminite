/* Exact port of Projectile.AI_047_MagnetSphere and its TryAttacking.
 * Oracle: Projectile.cs 21108-21110 dispatch, 29234-29316 body; SetDefaults
 * type 254 at 3178-3185; OnTileCollide bounce 14510-14516.
 *
 * Supported type: 254 (Magnet Sphere). It shoots 255 (AI_048 beam).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style47_supported_type(int32_t type)
{
    return type == 254;
}

static int try_attacking(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 29268-29316. */
    int32_t array[20], num = 0, i;
    float num2 = 300.0f;
    int flag = 0;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    tr_collision_query_t cq;

    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    for (i = 0; i < 200 && i < sim->npc_count; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float num5, num6;

        /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
        if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
              && !n->friendly && !n->immortal))
            continue;
        num5 = n->position.x + (float)(n->width / 2);
        num6 = n->position.y + (float)(n->height / 2);
        if (fabsf(cx - num5) + fabsf(cy - num6) < num2
            && tr_collision_can_hit(&cq, cx, cy, 1, 1, num5, num6, 1, 1)) {
            if (num < 20)
                array[num++] = i;
            flag = 1;
        }
    }
    if (proj->time_left < 30)
        flag = 0;
    if (flag) {
        int32_t num7 = array[tr_rng_next_max(&sim->main_rand, num, 29298u)];
        const tr_tick_npc_t *n = &sim->npcs[num7];
        float num3 = n->position.x + (float)(n->width / 2);
        float num4 = n->position.y + (float)(n->height / 2);

        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 8.0f) {
            float vx = proj->position.x + (float)proj->width * 0.5f + proj->velocity.x * 4.0f;
            float vy = proj->position.y + (float)proj->height * 0.5f + proj->velocity.y * 4.0f;
            float num8 = num3 - vx, num9 = num4 - vy, num10;
            int32_t slot = -1;
            tr_tick_projectile_t *child;
            int rc;

            proj->local_ai[0] = 0.0f;
            num10 = (float)sqrt((double)(num8 * num8 + num9 * num9));
            num10 = 6.0f / num10;
            num8 *= num10;
            num9 *= num10;
            rc = tr_projectile_new(sim, vx, vy, num8, num9, 255, proj->damage, proj->knock_back,
                                   proj->owner, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            child = &sim->projectiles[slot];
            child->who_am_i = slot;
            /* ApplyStatsFromSource, parent projectile (Projectile.TML.cs 119-160). */
            child->original_damage = child->damage;
            child->crit += proj->crit;
            child->armor_penetration += proj->armor_penetration;
            child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
            if (proj->owner >= 0 && proj->owner < sim->player_count) {
                tr_tick_player_t *pl = &sim->players[proj->owner];

                if (pl->channel_shot_cache.projectile_type_expected == child->type)
                    pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_047(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 29234-29266. */
    int32_t i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 47 has no sim");
    if (!tr_projectile_style47_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 47 type=%d Projectile.cs 21108",
                                (int)proj->type);
    if (proj->ai[0] == 0.0f) {
        proj->ai[0] = proj->velocity.x;
        proj->ai[1] = proj->velocity.y;
    }
    if (proj->velocity.x > 0.0f)
        proj->rotation += (fabsf(proj->velocity.y) + fabsf(proj->velocity.x)) * 0.001f;
    else
        proj->rotation -= (fabsf(proj->velocity.y) + fabsf(proj->velocity.x)) * 0.001f;
    proj->frame_counter++;
    if (proj->frame_counter > 6) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame > 4)
            proj->frame = 0;
    }
    if ((float)sqrt((double)(proj->velocity.x * proj->velocity.x
                             + proj->velocity.y * proj->velocity.y)) > 2.0f) {
        proj->velocity.x *= 0.98f;
        proj->velocity.y *= 0.98f;
    }
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        tr_tick_projectile_t *o = &sim->projectiles[i];

        if (i != proj->who_am_i && o->active && o->owner == proj->owner && o->type == proj->type
            && proj->time_left > o->time_left && o->time_left > 30)
            o->time_left = 30;
    }
    return try_attacking(sim, proj);
}
