/* Exact port of Projectile.VanillaAI aiStyle 39 (chained chomper).
 * Oracle: Projectile.cs 20503-20706 inline body; Damage arm 10926-10936;
 * OnTileCollide 14939-14957. Census ai_styles.json projectile style=39.
 *
 * Supported types: Piranha Gun (190). Other style-39 types fail closed.
 * Type 190 has no Kill visual arm. Sound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style39_supported_type(int32_t type)
{
    return type == 190;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t width, int32_t height)
{
    /* Entity.Center. Entity.cs 75-77. Integer half-width / half-height. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(width / 2);
    c.y = pos.y + (float)(height / 2);
    return c;
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Vector2.Distance. FNA Vector2.cs. */
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    return !npc->immortal;
}

static int can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                       const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, width, height, npc.position, ...).
     * Projectile.cs 20613. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                proj->height, npc->position.x, npc->position.y, npc->width,
                                npc->height);
}

static void face_velocity(tr_tick_projectile_t *proj, int32_t neg_dir)
{
    /* Projectile.cs 20545-20552 pattern: sprite flip plus atan2 rotation. */
    if (proj->velocity.x < 0.0f) {
        proj->sprite_direction = neg_dir;
        proj->rotation = (float)atan2((double)(0.0f - proj->velocity.y),
                                      (double)(0.0f - proj->velocity.x));
    } else {
        proj->sprite_direction = -neg_dir;
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    }
}

int tr_projectile_ai_style_039(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    tr_tick_vec2_t pcenter;
    float num317;
    float num318;
    float num319;
    int mine;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 39 has no sim");
    if (!tr_projectile_style39_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 39 type=%d Projectile.cs 20503",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "unimplemented AI_039 owner=%d Projectile.cs 20508",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    mine = sim->world.my_player == proj->owner;

    /* Projectile.cs 20504-20511. */
    proj->alpha -= 50;
    if (proj->alpha < 0)
        proj->alpha = 0;
    pcenter = entity_center(pl->position, pl->width, pl->height);
    center = entity_center(proj->position, proj->width, proj->height);
    if (!proj->active || !pl->active || pl->dead || vec_dist(pcenter, center) > 2000.0f)
        return tr_projectile_kill(sim, proj);

    if (proj->active && proj->alpha == 0) {
        /* Projectile.cs 20513-20519. SetDummyItemTime(5), Player.cs 3096. */
        pl->item_animation = 5;
        pl->item_time = 5;
        pl->item_time_max = 6;
        rc = tr_player_change_dir(sim, pl, center.x > pcenter.x ? 1 : -1);
        if (rc != TR_TICK_OK)
            return rc;
        pcenter = entity_center(pl->position, pl->width, pl->height);
    }

    /* Projectile.cs 20521-20532. */
    num317 = pcenter.x - center.x;
    num318 = pcenter.y - center.y;
    num319 = (float)sqrt((double)(num317 * num317 + num318 * num318));
    if (!pl->channel && proj->active && proj->alpha == 0) {
        proj->ai[0] = 1.0f;
        proj->ai[1] = -1.0f;
    }
    if (proj->ai[1] > 0.0f && num319 > 1500.0f) {
        proj->ai[1] = 0.0f;
        proj->ai[0] = 1.0f;
    }

    if (proj->ai[1] > 0.0f) {
        int32_t num320 = (int32_t)proj->ai[1] - 1;
        const tr_tick_npc_t *tn;

        /* Projectile.cs 20534-20644. */
        proj->tile_collide = 0;
        if (num320 < 0 || num320 >= sim->npc_count || num320 >= TR_TICK_CS_MAX_NPCS)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "unimplemented AI_039 npc=%d Projectile.cs 20537",
                                    (int)num320);
        tn = &sim->npcs[num320];
        if (tn->active && tn->life > 0) {
            float num321 = 16.0f;
            tr_tick_vec2_t nc = entity_center(tn->position, tn->width, tn->height);

            center = entity_center(proj->position, proj->width, proj->height);
            num317 = nc.x - center.x;
            num318 = nc.y - center.y;
            num319 = (float)sqrt((double)(num317 * num317 + num318 * num318));
            if (num319 < num321) {
                proj->velocity.x = num317;
                proj->velocity.y = num318;
                if (num319 > num321 / 3.0f) {
                    face_velocity(proj, -1);
                    proj->velocity.x = 0.0f;
                    proj->velocity.y = 0.0f;
                }
            } else {
                if (num319 == 0.0f)
                    num319 = 0.0001f;
                num319 = num321 / num319;
                num317 *= num319;
                num318 *= num319;
                proj->velocity.x = num317;
                proj->velocity.y = num318;
                face_velocity(proj, -1);
            }

            /* Type 190 rides the target and spreads from siblings.
             * Projectile.cs 20578-20594. */
            {
                int32_t k;

                proj->position.x += tn->velocity.x;
                proj->position.y += tn->velocity.y;
                for (k = 0; k < sim->projectile_count && k < 1000; k++) {
                    const tr_tick_projectile_t *o = &sim->projectiles[k];

                    if (k != (int32_t)(proj - sim->projectiles) && o->active && o->owner == proj->owner
                        && o->type == 190
                        && vec_dist(entity_center(proj->position, proj->width, proj->height),
                                    entity_center(o->position, o->width, o->height))
                               < 8.0f) {
                        if (proj->position.x < o->position.x)
                            proj->velocity.x -= 4.0f;
                        else
                            proj->velocity.x += 4.0f;
                        if (proj->position.y < o->position.y)
                            proj->velocity.y -= 4.0f;
                        else
                            proj->velocity.y += 4.0f;
                    }
                }
            }
            if (mine) {
                float num323 = proj->ai[0];
                proj->ai[0] = 1.0f;
                if (num323 != proj->ai[0])
                    proj->net_update = 1;
            }
        } else if (mine) {
            float num324 = proj->ai[1];
            float num325 = proj->position.x;
            float num326 = proj->position.y;
            float num327 = 3000.0f;
            int32_t num328 = -1;
            int32_t n;

            /* Projectile.cs 20603-20643. */
            proj->ai[1] = 0.0f;
            if (num324 != proj->ai[1])
                proj->net_update = 1;
            for (n = 0; n < 200 && n < sim->npc_count; n++) {
                const tr_tick_npc_t *c = &sim->npcs[n];

                if (npc_can_be_chased(c)) {
                    tr_tick_vec2_t cc = entity_center(c->position, c->width, c->height);
                    tr_tick_vec2_t pc = entity_center(proj->position, proj->width, proj->height);
                    float num330 = fabsf(pc.x - cc.x) + fabsf(pc.y - cc.y);

                    if (num330 < num327 && can_hit_npc(sim, proj, c)) {
                        num327 = num330;
                        num325 = cc.x;
                        num326 = cc.y;
                        num328 = n;
                    }
                }
            }
            if (num328 >= 0) {
                float num331 = 16.0f;

                center = entity_center(proj->position, proj->width, proj->height);
                num317 = num325 - center.x;
                num318 = num326 - center.y;
                num319 = (float)sqrt((double)(num317 * num317 + num318 * num318));
                if (num319 == 0.0f)
                    num319 = 0.0001f;
                num319 = num331 / num319;
                num317 *= num319;
                num318 *= num319;
                proj->velocity.x = num317;
                proj->velocity.y = num318;
                proj->ai[0] = 0.0f;
                proj->ai[1] = (float)(num328 + 1);
                proj->net_update = 1;
            }
        }
    } else if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 20646-20659. */
        if (mine && num319 > 700.0f) {
            proj->ai[0] = 1.0f;
            proj->net_update = 1;
        }
        face_velocity(proj, -1);
    } else if (proj->ai[0] == 1.0f) {
        float num332 = 20.0f;

        /* Projectile.cs 20660-20697. The first flip is overwritten. */
        proj->tile_collide = 0;
        face_velocity(proj, 1);
        face_velocity(proj, -1);
        if (mine && num319 < 70.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        num319 = num332 / num319;
        num317 *= num319;
        num318 *= num319;
        proj->velocity.x = num317;
        proj->velocity.y = num318;
        proj->position.x += pl->velocity.x;
        proj->position.y += pl->velocity.y;
    }

    /* Projectile.cs 20699-20705. */
    proj->frame_counter++;
    if (proj->frame_counter >= 4) {
        proj->frame++;
        proj->frame_counter = 0;
    }
    if (proj->frame >= 4)
        proj->frame = 0;
    return TR_TICK_OK;
}
