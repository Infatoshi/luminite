/* Exact port of Projectile.VanillaAI aiStyle 66 (Optic Staff / Deadly Sphere).
 * Oracle: Projectile.cs 22473-22935, AI_066_TryInterceptingTarget 29823-29854.
 * Census: Retanimini 387, Spazmamini 388, DeadlySphere 533.
 *
 * Lighting is skipped under Main.dedServ. NewProjectile 389, 388/533 charge
 * (ai[0] 2 and 3-8), AI_066_TryInterceptingTarget, and on-screen 533 dust
 * stay fail-closed.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style66_types[] = { 387, 388, 533 };

int tr_projectile_style066_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style66_types) / sizeof(k_style66_types[0]); i++) {
        if (k_style66_types[i] == type)
            return 1;
    }
    return 0;
}

static double k_pi(void)
{
    return 3.14159265358979323846;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t d;
    d.x = a.x - b.x;
    d.y = a.y - b.y;
    return vec_len(d);
}

static float to_rotation(tr_tick_vec2_t v)
{
    return (float)atan2((double)v.y, (double)v.x);
}

static float clampf(float v, float lo, float hi)
{
    /* Utils.Clamp. Utils.cs 123. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile via GetTileSafely. WorldGen.cs 51917-51933.
     * OOB / empty tile is false. */
    const tr_world_t *w;
    uint32_t bits;
    uint16_t t;

    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t])
        return 0;
    if (sim->world.tile_solid_top[t])
        return 0;
    if (bits & TR_STATE_ACTUATED)
        return 0;
    if (bits & TR_STATE_HALF_BLOCK)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    return 1;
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

static int can_hit_line(tr_tick_sim_t *sim, tr_tick_vec2_t a, int32_t aw, int32_t ah,
                        tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;

    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

int tr_projectile_ai_style_066(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num555;
    float num556;
    float num557;
    float num558;
    int flag26;
    int32_t owner;
    tr_tick_player_t *pl;
    int32_t i;
    const tr_tick_projectile_t *other;
    int flag27;
    int flag28;
    tr_tick_vec2_t center;
    tr_tick_vec2_t center5;
    tr_tick_vec2_t zero;
    int flag29;
    int32_t tx, ty;
    int32_t tid;
    const tr_tick_npc_t *npc;
    float num567;
    float num568;
    float num570;
    float num571;
    int flag30;
    float num575;
    float num576;
    tr_tick_vec2_t center6;
    tr_tick_vec2_t vector45;
    float num577;
    float pvx;
    float pvy;
    int32_t num579;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 66 has no sim");
    if (!tr_projectile_style066_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 66 type=%d Projectile.cs 22473",
                                (int)proj->type);
    }

    /* Projectile.cs 22474-22503. */
    num555 = 0.0f;
    num556 = 0.0f;
    num557 = 0.0f;
    num558 = 0.0f;
    flag26 = proj->type == 387 || proj->type == 388;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 66 owner Projectile.cs 22484");
    pl = &sim->players[owner];
    if (flag26) {
        num555 = 2000.0f;
        num556 = 800.0f;
        num557 = 1200.0f;
        num558 = 150.0f;
        if (pl->dead)
            pl->twins_minion = 0;
        if (pl->twins_minion)
            proj->time_left = 2;
    }
    if (proj->type == 533) {
        num555 = 2000.0f;
        num556 = 900.0f;
        num557 = 1500.0f;
        num558 = 450.0f;
        if (pl->dead)
            pl->deadly_sphere_minion = 0;
        if (pl->deadly_sphere_minion)
            proj->time_left = 2;
        proj->local_ai[2] = clampf(proj->local_ai[2] - 1.0f, 0.0f, 60.0f);
    }

    /* Projectile.cs 22505-22522. */
    for (i = 0; i < 1000; i++) {
        if (i >= TR_TICK_SIM_PROJECTILE_CAP)
            break;
        other = &sim->projectiles[i];
        flag27 = (other->type == 387 || other->type == 388)
            && (proj->type == 387 || proj->type == 388);
        if (!flag27)
            flag27 = proj->type == 533 && other->type == 533;
        if (i != proj->who_am_i && other->active && other->owner == owner
            && flag27
            && fabsf(proj->position.x - other->position.x)
                + fabsf(proj->position.y - other->position.y)
                < (float)proj->width) {
            if (proj->position.x < other->position.x)
                proj->velocity.x -= 0.05f;
            else
                proj->velocity.x += 0.05f;
            if (proj->position.y < other->position.y)
                proj->velocity.y -= 0.05f;
            else
                proj->velocity.y += 0.05f;
        }
    }

    if (proj->type == 533) {
        /* Projectile.cs 22524-22528. */
        int lrc = ((int32_t)proj->ai[0] % 3 != 2)
                      ? tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.8f, 0.3f, 0.1f)
                      : tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.3f, 0.5f, 0.7f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    /* Projectile.cs 22531-22554. */
    flag28 = 0;
    if (proj->ai[0] == 2.0f && proj->type == 388) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 66 type 388 charge Projectile.cs 22532");
    }

    /* Projectile.cs 22557-22586. */
    if (proj->type == 533 && proj->ai[0] >= 3.0f && proj->ai[0] <= 5.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 66 type 533 spin Projectile.cs 22557");
    }

    /* Projectile.cs 22588-22636. */
    if (proj->type == 533 && proj->ai[0] >= 6.0f && proj->ai[0] <= 8.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 66 type 533 dash Projectile.cs 22588");
    }

    if (flag28)
        return TR_TICK_OK;

    /* Projectile.cs 22641-22651. */
    center = entity_center(proj->position, proj->width, proj->height);
    center5 = proj->position;
    zero.x = 0.0f;
    zero.y = 0.0f;
    flag29 = 0;
    if (proj->ai[0] != 1.0f && flag26)
        proj->tile_collide = 1;
    if (proj->type == 533 && proj->ai[0] < 9.0f)
        proj->tile_collide = 1;
    tx = tr_f32_to_i32(center.x) / 16;
    ty = tr_f32_to_i32(center.y) / 16;
    if (proj->tile_collide && solid_tile(sim, tx, ty))
        proj->tile_collide = 0;

    /* Projectile.cs 22653-22662. OwnerMinionAttackTargetNPC. */
    tid = pl->minion_attack_target_npc;
    if (tid >= 0) {
        if (tid >= 200 || tid >= TR_TICK_SIM_NPC_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented MinionAttackTargetNPC %d Projectile.cs 22653",
                                    (int)tid);
        npc = &sim->npcs[tid];
        if (npc_can_be_chased(npc)) {
            num567 = vec_dist(entity_center(npc->position, npc->width, npc->height),
                              center);
            num568 = num555 * 3.0f;
            if (num567 < num568 && !flag29
                && can_hit_line(sim, proj->position, proj->width, proj->height,
                                npc->position, npc->width, npc->height)) {
                num555 = num567;
                center5 = entity_center(npc->position, npc->width, npc->height);
                flag29 = 1;
            }
        }
    }

    /* Projectile.cs 22664-22676. */
    if (!flag29) {
        for (i = 0; i < 200; i++) {
            if (i >= TR_TICK_SIM_NPC_CAP)
                break;
            npc = &sim->npcs[i];
            if (!npc_can_be_chased(npc))
                continue;
            num570 = vec_dist(entity_center(npc->position, npc->width, npc->height),
                              center);
            if (!(num570 >= num555)
                && can_hit_line(sim, proj->position, proj->width, proj->height,
                                npc->position, npc->width, npc->height)) {
                num555 = num570;
                center5 = entity_center(npc->position, npc->width, npc->height);
                zero.x = npc->velocity.x;
                zero.y = npc->velocity.y;
                flag29 = 1;
            }
        }
    }

    /* Projectile.cs 22679-22693. */
    num571 = num556;
    if (flag29)
        num571 = num557;
    if (vec_dist(entity_center(pl->position, pl->width, pl->height), center)
        > num571) {
        if (flag26)
            proj->ai[0] = 1.0f;
        if (proj->type == 533 && proj->ai[0] < 9.0f)
            proj->ai[0] += (float)(3 * (3
                - tr_f32_to_i32(proj->ai[0] / 3.0f)));
        proj->tile_collide = 0;
        proj->net_update = 1;
    }

    /* Projectile.cs 22695-22782. */
    if (flag26 && flag29 && proj->ai[0] == 0.0f) {
        tr_tick_vec2_t vector44;
        float num572;
        float num573;
        float num574;
        vector44.x = center5.x - center.x;
        vector44.y = center5.y - center.y;
        num572 = vec_len(vector44);
        if (num572 != 0.0f) {
            /* FNA Vector2.Normalize multiplies by 1 / Length. */
            vector44.x *= 1.0f / num572;
            vector44.y *= 1.0f / num572;
        }
        if (num572 > 200.0f) {
            num573 = 6.0f;
            if (proj->type == 388)
                num573 = 14.0f;
            vector44.x *= num573;
            vector44.y *= num573;
            /* Vector2 / float is * (1/rhs). FNA Vector2.cs. */
            {
                float inv41 = 1.0f / 41.0f;
                proj->velocity.x = (proj->velocity.x * 40.0f + vector44.x) * inv41;
                proj->velocity.y = (proj->velocity.y * 40.0f + vector44.y) * inv41;
            }
        } else {
            num574 = 4.0f;
            vector44.x *= 0.0f - num574;
            vector44.y *= 0.0f - num574;
            {
                float inv41 = 1.0f / 41.0f;
                proj->velocity.x = (proj->velocity.x * 40.0f + vector44.x) * inv41;
                proj->velocity.y = (proj->velocity.y * 40.0f + vector44.y) * inv41;
            }
        }
    } else {
        flag30 = 0;
        if (!flag30 && flag26)
            flag30 = proj->ai[0] == 1.0f;
        if (!flag30 && proj->type == 533)
            flag30 = proj->ai[0] >= 9.0f;
        num575 = 6.0f;
        num576 = 40.0f;
        if (proj->type == 533)
            num575 = 12.0f;
        if (flag30)
            num575 = 15.0f;
        center6 = center;
        vector45.x = entity_center(pl->position, pl->width, pl->height).x
            - center6.x;
        vector45.y = entity_center(pl->position, pl->width, pl->height).y
            - center6.y - 60.0f;
        num577 = vec_len(vector45);
        if (num577 > 200.0f && num575 < 8.0f)
            num575 = 8.0f;
        pvx = fabsf(pl->velocity.x);
        pvy = fabsf(pl->velocity.y);
        if (num575 < pvx + pvy) {
            num576 = 30.0f;
            num575 = pvx + pvy;
            if (num577 > 200.0f) {
                num576 = 20.0f;
                num575 += 4.0f;
            } else if (num577 > 100.0f) {
                num575 += 3.0f;
            }
        }
        if (flag30 && num577 > 300.0f) {
            num575 += 6.0f;
            num576 -= 10.0f;
        }
        if (num577 < num558 && flag30) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Collision.SolidCollision Projectile.cs 22753");
        }
        if (num577 > 2000.0f) {
            proj->position.x = entity_center(pl->position, pl->width, pl->height).x
                - (float)(proj->width / 2);
            proj->position.y = entity_center(pl->position, pl->width, pl->height).y
                - (float)(proj->height / 2);
            proj->net_update = 1;
        }
        if (num577 > 70.0f) {
            if (num577 != 0.0f) {
                /* FNA Vector2.Normalize multiplies by 1 / Length. */
                vector45.x *= 1.0f / num577;
                vector45.y *= 1.0f / num577;
            }
            vector45.x *= num575;
            vector45.y *= num575;
            {
                float inv = 1.0f / (num576 + 1.0f);
                proj->velocity.x = (proj->velocity.x * num576 + vector45.x) * inv;
                proj->velocity.y = (proj->velocity.y * num576 + vector45.y) * inv;
            }
        } else if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
            proj->velocity.x = -0.15f;
            proj->velocity.y = -0.05f;
        }
        if (vec_len(proj->velocity) > num575) {
            proj->velocity.x *= 0.95f;
            proj->velocity.y *= 0.95f;
        }
    }

    /* Projectile.cs 22784-22795. */
    if (proj->type == 388)
        proj->rotation = to_rotation(proj->velocity) + (float)k_pi();
    if (proj->type == 387) {
        if (proj->ai[0] != 1.0f && flag29) {
            tr_tick_vec2_t d;
            d.x = center5.x - center.x;
            d.y = center5.y - center.y;
            proj->rotation = to_rotation(d) + (float)k_pi();
        } else {
            proj->rotation = to_rotation(proj->velocity) + (float)k_pi();
        }
    }
    if (proj->type == 533 && (proj->ai[0] < 3.0f || proj->ai[0] >= 9.0f))
        proj->rotation += proj->velocity.x * 0.04f;

    /* Projectile.cs 22797-22850. */
    if (proj->type == 388 || proj->type == 387) {
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 2)
            proj->frame = 0;
    } else if (proj->type == 533) {
        if (proj->ai[0] < 3.0f || proj->ai[0] >= 9.0f) {
            proj->frame_counter++;
            if (proj->frame_counter >= 24)
                proj->frame_counter = 0;
            num579 = proj->frame_counter / 4;
            proj->frame = 4 + num579;
            switch (tr_f32_to_i32(proj->ai[0])) {
            case 0:
            case 9:
                proj->frame = 4 + num579;
                break;
            case 1:
            case 10:
                num579 = proj->frame_counter / 8;
                proj->frame = 14 + num579;
                break;
            case 2:
            case 11:
                num579 = proj->frame_counter / 3;
                if (num579 >= 4)
                    num579 -= 4;
                proj->frame = 17 + num579;
                break;
            }
        }
        if (proj->ai[0] == 2.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 66 type 533 ai[0]==2 dust Projectile.cs 22835");
        }
    }

    /* Projectile.cs 22853-22873. */
    if (proj->ai[1] > 0.0f && flag26)
        proj->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 1, 4, 22854u);
    if (proj->ai[1] > 90.0f && proj->type == 387) {
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }
    if (proj->ai[1] > 40.0f && proj->type == 388) {
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }
    if (proj->ai[1] > 0.0f && proj->type == 533) {
        proj->ai[1] += 1.0f;
        if (proj->ai[1] > 10.0f) {
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }

    /* Projectile.cs 22875-22934. */
    if (proj->ai[0] == 0.0f && flag26) {
        if (proj->type == 387 && flag29 && proj->ai[1] == 0.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented NewProjectile type 389 Projectile.cs 22886");
        }
        if (proj->type == 388 && proj->ai[1] == 0.0f && flag29 && num555 < 500.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 66 type 388 intercept Projectile.cs 22892");
        }
    } else if (proj->type == 533 && proj->ai[0] < 9.0f) {
        if (proj->ai[1] == 0.0f && flag29 && num555 < 800.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 66 type 533 intercept Projectile.cs 22914");
        }
    }
    (void)zero;
    return TR_TICK_OK;
}
