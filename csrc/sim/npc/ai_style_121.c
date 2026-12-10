/* Exact port of NPC.AI_121_QueenSlime.
 * Oracle: NPC.cs 32031-32032 / 33374-33939. Census ai_styles.json style=121.
 * Type 657 Queen Slime. Unknown types fail closed.
 * Fixtures reach grounded wait (ai[0]==0), the case-3 jump, an airborne
 * hop, and the landing tick. Teleport, phase-2 flight, stomp, crystal
 * volley, enrage, and minion spawns stay fail-closed. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/world/dust_update.h"
#include "terraria/tile_query.h"
#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style121_types[] = {
    657
};

int tr_npc_style121_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style121_types) / sizeof(k_style121_types[0]); i++) {
        if (k_style121_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_121_QueenSlime NPC.cs %d", line);
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float npc_top_y(const tr_tick_npc_t *npc)
{
    /* Entity.Top.Y. Entity.cs 102-105. */
    return npc->position.y;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float player_bottom_y(const tr_tick_player_t *pl)
{
    /* Entity.Bottom.Y. Entity.cs 129-132. */
    return pl->position.y + (float)pl->height;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static int player_dead_or_far(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              float range_tiles)
{
    tr_tick_player_t *pl;
    float dx;

    /* NPC.cs 33391. Main.player[target] is a 256-slot array. */
    pl = player_at(sim, npc->target);
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    dx = npc_center_x(npc) - player_center_x(pl);
    if (fabsf(dx) / 16.0f > range_tiles)
        return 1;
    return 0;
}

static int can_hit_line_centers(tr_tick_sim_t *sim, float ax, float ay,
                                float bx, float by)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(Center, 0, 0, Center, 0, 0). NPC.cs 33471. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, ax, ay, 0, 0, bx, by, 0, 0);
}

static const tr_world_t *qs_world(tr_tick_sim_t *sim)
{
    return &sim->ck->world;
}

static int qs_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int qs_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t b;
    if (!qs_tile_in(w, x, y))
        return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    return (b & TR_STATE_ACTIVE) != 0 && (b & TR_STATE_ACTUATED) == 0;
}

static int qs_solid_not_top(tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t t;
    if (!qs_nactive(w, x, y))
        return 0;
    t = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    return sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

static int qs_can_hit_entity(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                             const tr_tick_player_t *pl)
{
    /* Collision.CanHit(Entity, Entity). */
    tr_collision_query_t cq;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                npc->height, pl->position.x, pl->position.y, pl->width,
                                pl->height);
}

static void qs_safe_normalize(float *x, float *y)
{
    /* Vector2.SafeNormalize(Vector2.Zero) then FNA Normalize (multiply by
     * 1 / length). Utils.cs SafeNormalize. */
    float len;
    if ((*x == 0.0f && *y == 0.0f) || *x != *x || *y != *y) {
        *x = 0.0f;
        *y = 0.0f;
        return;
    }
    len = 1.0f / (float)sqrt((double)(*x * *x + *y * *y));
    *x *= len;
    *y *= len;
}

static void qs_simple_fly(tr_tick_npc_t *npc, float dx, float dy, float m)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += m;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += m;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= m;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= m;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += m;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += m;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= m;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= m;
    }
}

/* NPC.AI_121_QueenSlime_FlyMovement. NPC.cs 33311-33372. */
static int qs_fly_movement(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num = 12.0f, num2 = 0.085f, num3 = 250.0f;
    float dx, dy, num5, num6;
    tr_tick_player_t *pl;
    int rc;
    npc->no_tile_collide = 1;
    npc->no_gravity = 1;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 33318);
    dx = npc_center_x(npc);
    dy = npc_center_y(npc);
    if (npc->time_left > 10) {
        if (!qs_can_hit_entity(sim, npc, pl)) {
            int found = 0, k;
            float cx = player_center_x(pl), cy = player_center_y(pl);
            const tr_world_t *w = qs_world(sim);
            for (k = 0; k < 16; k++) {
                float num4 = (float)(16 * k);
                int32_t tx = tr_f32_to_i32(cx / 16.0f);
                int32_t ty = tr_f32_to_i32((cy + (0.0f - num4)) / 16.0f);
                int sol = 0;
                if (qs_tile_in(w, tx, ty)) {
                    uint32_t b = w->state[tr_tile_id(w, tx, ty)].bits;
                    int32_t t = (int32_t)w->tile_type[tr_tile_id(w, tx, ty)];
                    sol = (b & TR_STATE_ACTIVE) != 0 && sim->world.tile_solid[t]
                        && !sim->world.tile_solid_top[t] && (b & TR_STATE_ACTUATED) == 0;
                }
                if (sol) {
                    dx = cx + 0.0f - npc_center_x(npc);
                    dy = cy + (0.0f - num4 + 16.0f) - npc_center_y(npc);
                    found = 1;
                    break;
                }
            }
            if (!found) {
                dx = cx - npc_center_x(npc);
                dy = cy - npc_center_y(npc);
            }
        } else {
            dx = player_center_x(pl) + 0.0f - npc_center_x(npc);
            dy = player_center_y(pl) + (0.0f - num3) - npc_center_y(npc);
        }
    } else {
        dx = npc_center_x(npc) + 500.0f * (float)npc->direction - npc_center_x(npc);
        dy = npc_center_y(npc) + (0.0f - num3) - npc_center_y(npc);
    }
    num5 = (float)sqrt((double)(dx * dx + dy * dy));
    if (fabsf(dx) < 40.0f)
        dx = npc->velocity.x;
    num6 = num - 2.0f;
    if (num5 > 100.0f && ((npc->velocity.x < 0.0f - num6 && dx > 0.0f)
                          || (npc->velocity.x > num6 && dx < 0.0f)))
        num2 *= 2.0f;
    if (num5 < 40.0f) {
        dx = npc->velocity.x;
        dy = npc->velocity.y;
    } else if (num5 < 80.0f) {
        float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
        dx *= inv;
        dy *= inv;
        dx *= num * 0.65f;
        dy *= num * 0.65f;
    } else {
        float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
        dx *= inv;
        dy *= inv;
        dx *= num;
        dy *= num;
    }
    qs_simple_fly(npc, dx, dy, num2);
    npc->rotation = npc->velocity.x * 0.1f;
    if (npc->rotation > 0.5f)
        npc->rotation = 0.5f;
    if (npc->rotation < -0.5f)
        npc->rotation = -0.5f;
    return TR_TICK_OK;
}

/* Dust 4 in a GetDustColor tint (A 150) over the body, cases 1 and 2.
 * NPC.cs 33589-33595 and 33617-33623. */
static int qs_cloud_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float vmul)
{
    uint8_t cr, cg, cb;
    int k, rc;
    tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
    for (k = 0; k < 10; k++) {
        int32_t ds = 6000;
        rc = tr_npc_dust_new(sim, npc->position.x + -20.0f, npc->position.y + 0.0f,
                             npc->width + 40, npc->height, 4, npc->velocity.x,
                             npc->velocity.y, 50, cr, cg, cb, 150, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, vmul, vmul);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_121(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t num4;
    int32_t num18;
    int32_t num29;
    int flag;
    int flag2;
    float num3;
    float num13;
    float num20;
    tr_tick_player_t *pl;
    int rc;
    int hit;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_121 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_121 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style121_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=121 NPC.cs 33374",
                                (int)type);

    /* NPC.cs 33376-33381. num/num2 are projectile damage; unused until
     * stomp/crystal. expertMode is a discarded read. */
    num3 = 1.0f;
    flag = 0;
    flag2 = npc->life <= npc->life_max / 2 ? 1 : 0;

    /* NPC.cs 33382-33387. */
    if (npc->local_ai[0] == 0.0f) {
        npc->ai[1] = -100.0f;
        npc->local_ai[0] = (float)npc->life_max;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }

    /* NPC.cs 33389. */
    rc = tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, 1.0f, 0.7f, 0.9f);
    if (rc != TR_TICK_OK)
        return rc;
    num4 = 500;
    if (player_dead_or_far(sim, npc, (float)num4)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (player_dead_or_far(sim, npc, (float)num4)) {
            /* NPC.cs 33394-33398. */
            encourage_despawn(npc, 10);
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 33395);
            if (player_center_x(pl) < npc_center_x(npc))
                npc->direction = 1;
            else
                npc->direction = -1;
        }
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 33402);

    /* Teleport search. NPC.cs 33402-33468 (critters lane). */
    if (!pl->dead && npc->time_left > 10 && !flag2 && npc->ai[3] >= 300.0f
        && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f) {
        npc->ai[0] = 2.0f;
        npc->ai[1] = 0.0f;
        if (sim->world.net_mode != 1) {
            const tr_world_t *w = qs_world(sim);
            int32_t px, py, p2x, p2y, num8 = 0;
            float vx, vy;
            int flag3 = 0;
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 33409);
            px = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
            py = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
            p2x = tr_f32_to_i32(player_center_x(pl) / 16.0f);
            p2y = tr_f32_to_i32(player_center_y(pl) / 16.0f);
            vx = player_center_x(pl) - npc_center_x(npc);
            vy = player_center_y(pl) - npc_center_y(npc);
            if (npc->ai[3] >= 360.0f || (float)sqrt((double)(vx * vx + vy * vy)) > 2000.0f) {
                if (npc->ai[3] > 360.0f)
                    npc->ai[3] = 360.0f;
                flag3 = 1;
                num8 = 100;
            }
            while (!flag3 && num8 < 100) {
                int32_t num9, num10, num11, i;
                num8++;
                num9 = tr_rng_next_range(&sim->main_rand, p2x - 10, p2x + 10 + 1, 33421u);
                num10 = tr_rng_next_range(&sim->main_rand, p2y - 10, p2y + 1, 33422u);
                if (!qs_tile_in(w, num9, num10))
                    return fail_line(sim, 33423);
                if ((num10 >= p2y - 7 && num10 <= p2y + 7 && num9 >= p2x - 7 && num9 <= p2x + 7)
                    || (num10 >= py && num10 <= py && num9 >= px && num9 <= px)
                    || qs_nactive(w, num9, num10))
                    continue;
                num11 = num10;
                i = 0;
                if (qs_solid_not_top(sim, w, num9, num11)) {
                    i = 1;
                } else {
                    for (; i < 150 && num11 + i < sim->world.max_tiles_y; i++) {
                        if (qs_solid_not_top(sim, w, num9, num11 + i)) {
                            i--;
                            break;
                        }
                    }
                }
                num10 += i;
                {
                    int flag4 = 1;
                    if (!qs_tile_in(w, num9, num10))
                        return fail_line(sim, 33447);
                    if (tr_worldgen_tile_lava(w, tr_tile_id(w, num9, num10)))
                        flag4 = 0;
                    if (flag4 && !can_hit_line_centers(sim, npc_center_x(npc), npc_center_y(npc),
                                                       player_center_x(pl), player_center_y(pl)))
                        flag4 = 0;
                    if (flag4) {
                        npc->local_ai[1] = (float)(num9 * 16 + 8);
                        npc->local_ai[2] = (float)(num10 * 16 + 16);
                        flag3 = 1;
                        break;
                    }
                }
            }
            if (num8 >= 100) {
                /* Player.FindClosest(position, width, height). Player.cs 3342-3363. */
                const tr_tick_player_t *fp;
                int32_t k, best_i = 0;
                float best = -1.0f;
                float cx = npc->position.x + (float)(npc->width / 2);
                float cy = npc->position.y + (float)(npc->height / 2);
                for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP && k < 255; k++) {
                    if (sim->players[k].active) {
                        best_i = k;
                        break;
                    }
                }
                for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP && k < 255; k++) {
                    const tr_tick_player_t *q = &sim->players[k];
                    float d;
                    if (!q->active || q->dead)
                        continue;
                    d = fabsf(q->position.x + (float)(q->width / 2) - cx)
                        + fabsf(q->position.y + (float)(q->height / 2) - cy);
                    if (best == -1.0f || d < best) {
                        best = d;
                        best_i = k;
                    }
                }
                fp = &sim->players[best_i];
                npc->local_ai[1] = fp->position.x + (float)(fp->width / 2);
                npc->local_ai[2] = fp->position.y + (float)fp->height;
                npc->ai[3] = 0.0f;
            }
        }
    }

    /* NPC.cs 33471-33483. */
    hit = can_hit_line_centers(sim, npc_center_x(npc), npc_center_y(npc),
                               player_center_x(pl), player_center_y(pl));
    if (!flag2 && (!hit
                   || fabsf(npc_top_y(npc) - player_bottom_y(pl)) > 320.0f)) {
        npc->ai[3] += 1.5f;
    } else {
        num13 = npc->ai[3];
        npc->ai[3] -= 1.0f;
        if (npc->ai[3] < 0.0f) {
            if (sim->world.net_mode != 1 && num13 > 0.0f)
                npc->net_update = 1;
            npc->ai[3] = 0.0f;
        }
    }

    /* NPC.cs 33485-33495 (critters lane). */
    if (npc->time_left <= 10
        && ((flag2 && npc->ai[0] != 0.0f) || (!flag2 && npc->ai[0] != 3.0f))) {
        npc->ai[0] = flag2 ? 0.0f : 3.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }

    npc->no_tile_collide = 0;
    npc->no_gravity = 0;

    /* NPC.cs 33499-33509 (critters lane). */
    if (flag2) {
        npc->local_ai[3] += 1.0f;
        if (npc->local_ai[3] >= 24.0f)
            npc->local_ai[3] = 0.0f;
        if (npc->ai[0] == 4.0f && npc->ai[2] == 1.0f)
            npc->local_ai[3] = 6.0f;
        if (npc->ai[0] == 5.0f && npc->ai[2] != 1.0f)
            npc->local_ai[3] = 7.0f;
    }

    switch ((int)npc->ai[0]) {
    case 0: {
        /* NPC.cs 33512-33569. */
        if (flag2) {
            rc = qs_fly_movement(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            npc->no_tile_collide = 0;
            npc->no_gravity = 0;
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= 0.8f;
                if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
                    npc->velocity.x = 0.0f;
            }
        }
        if (npc->time_left <= 10 || (!flag2 && npc->velocity.y != 0.0f))
            break;
        npc->ai[1] += 1.0f;
        num18 = 60;
        if (flag2)
            num18 = 120;
        if (!(npc->ai[1] > (float)num18))
            break;
        npc->ai[1] = 0.0f;
        if (flag2) {
            tr_tick_player_t *tp = player_at(sim, npc->target);
            int32_t num19 = tr_rng_next_max(&sim->main_rand, 2, 33540u);
            npc->ai[0] = num19 != 1 ? 4.0f : 5.0f;
            if (npc->ai[0] == 4.0f) {
                npc->ai[2] = 1.0f;
                if (tp && tp->active && !tp->dead
                    && (player_bottom_y(tp) < npc->position.y + (float)npc->height
                        || fabsf(player_center_x(tp) - npc_center_x(npc)) > 250.0f)) {
                    npc->ai[0] = 5.0f;
                    npc->ai[2] = 0.0f;
                }
            }
        } else {
            switch (tr_rng_next_max(&sim->main_rand, 3, 33555u)) {
            default:
                npc->ai[0] = 3.0f;
                break;
            case 1:
                npc->ai[0] = 4.0f;
                break;
            case 2:
                npc->ai[0] = 5.0f;
                break;
            }
        }
        npc->net_update = 1;
        break;
    }
    case 1:
        /* Reappear. NPC.cs 33571-33597 (critters lane). */
        npc->rotation = 0.0f;
        npc->ai[1] += 1.0f;
        num3 = npc->ai[1] / 30.0f;
        if (num3 < 0.0f) num3 = 0.0f;
        if (num3 > 1.0f) num3 = 1.0f;
        num3 = 0.5f + num3 * 0.5f;
        if (npc->ai[1] >= 30.0f && sim->world.net_mode != 1) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = qs_cloud_dust(sim, npc, 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 2:
        /* Vanish. NPC.cs 33599-33626 (critters lane). */
        npc->rotation = 0.0f;
        npc->ai[1] += 1.0f;
        num3 = (60.0f - npc->ai[1]) / 60.0f;
        if (num3 < 0.0f) num3 = 0.0f;
        if (num3 > 1.0f) num3 = 1.0f;
        num3 = 0.5f + num3 * 0.5f;
        if (npc->ai[1] >= 60.0f)
            flag = 1;
        if (npc->ai[1] == 60.0f) {
            rc = tr_npc_gore_new(sim, npc_center_x(npc) + -40.0f,
                                 npc_center_y(npc) + (float)(-npc->height / 2), npc->velocity.x,
                                 npc->velocity.y, 1258, 1.0f, NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] >= 60.0f && sim->world.net_mode != 1) {
            npc->position.x = npc->local_ai[1] - (float)(npc->width / 2);
            npc->position.y = npc->local_ai[2] - (float)npc->height;
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
        if (!flag) {
            rc = qs_cloud_dust(sim, npc, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 3:
        /* NPC.cs 33628-33685. Jump combo. */
        npc->rotation = 0.0f;
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.8f;
            if ((double)npc->velocity.x > -0.1
                && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            npc->ai[1] += 4.0f;
            if ((double)npc->life < (double)npc->life_max * 0.66)
                npc->ai[1] += 4.0f;
            if ((double)npc->life < (double)npc->life_max * 0.33)
                npc->ai[1] += 4.0f;
            if (!(npc->ai[1] >= 0.0f))
                break;
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (npc->ai[2] == 3.0f) {
                npc->velocity.y = -13.0f;
                npc->velocity.x += 3.5f * (float)npc->direction;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                if (npc->time_left > 10)
                    npc->ai[0] = 0.0f;
                else
                    npc->ai[1] = -60.0f;
            } else if (npc->ai[2] == 2.0f) {
                npc->velocity.y = -6.0f;
                npc->velocity.x += 4.5f * (float)npc->direction;
                npc->ai[1] = -40.0f;
                npc->ai[2] += 1.0f;
            } else {
                npc->velocity.y = -8.0f;
                npc->velocity.x += 4.0f * (float)npc->direction;
                npc->ai[1] = -40.0f;
                npc->ai[2] += 1.0f;
            }
        } else {
            if (npc->target >= 255)
                break;
            num20 = 3.0f;
            if (sim->world.get_good_world)
                num20 = 7.0f;
            if ((npc->direction == 1 && npc->velocity.x < num20)
                || (npc->direction == -1 && npc->velocity.x > 0.0f - num20)) {
                if ((npc->direction == -1 && (double)npc->velocity.x < 0.1)
                    || (npc->direction == 1 && (double)npc->velocity.x > -0.1))
                    npc->velocity.x += 0.2f * (float)npc->direction;
                else
                    npc->velocity.x *= 0.93f;
            }
        }
        break;
    case 4: {
        /* Stomp. NPC.cs 33686-33803 (critters lane). */
        npc->rotation *= 0.9f;
        npc->no_tile_collide = 1;
        npc->no_gravity = 1;
        if (npc->ai[2] == 1.0f) {
            int32_t num21 = 30;
            float num24;
            npc->no_tile_collide = 0;
            npc->no_gravity = 0;
            if (flag2)
                num21 = 10;
            if (sim->world.get_good_world)
                num21 = 0;
            if (npc->velocity.y == 0.0f) {
                int32_t slot = -1, k;
                float bx = npc->position.x + (float)(npc->width / 2);
                float by = npc->position.y + (float)npc->height;
                npc->ai[0] = 0.0f;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                npc->net_update = 1;
                if (sim->world.net_mode != 1) {
                    rc = tr_projectile_new(sim, bx, by, 0.0f, 0.0f, 922, 40, 0.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                for (k = 0; k < 20; k++) {
                    uint8_t cr, cg, cb;
                    int32_t ds = 6000;
                    tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
                    rc = tr_npc_dust_new(sim, bx - (float)(npc->width / 2), by - 30.0f,
                                         npc->width, 30, 31, npc->velocity.x, npc->velocity.y,
                                         40, cr, cg, cb, 255, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK) {
                        float nvy = -5.0f + (float)tr_rng_next_double(&sim->main_rand, 33718u) * -3.0f;
                        float cvx, cvy;
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &cvx, &cvy);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", cvx * 7.0f, nvy);
                    }
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            } else if (npc->ai[1] >= (float)num21) {
                int k;
                for (k = 0; k < 4; k++) {
                    uint8_t cr, cg, cb;
                    int32_t ds = 6000;
                    float ox = ((float)tr_rng_next_double(&sim->main_rand, 33723u) * 2.0f - 1.0f) * 16.0f;
                    float oy = (float)tr_rng_next_max(&sim->main_rand, 8, 33723u);
                    float v3x = npc->position.x + (float)(npc->width / 2) - ox;
                    float v3y = npc->position.y + (float)npc->height - oy;
                    tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
                    rc = tr_npc_dust_new(sim, v3x, v3y, 2, 2, 31, npc->velocity.x,
                                         npc->velocity.y, 40, cr, cg, cb, 255, 1.4f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "position", v3x, v3y);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK) {
                        float nvy = npc->velocity.y * 0.9f;
                        float nvx = (tr_rng_next_max(&sim->main_rand, 2, 33728u) == 0 ? -10.0f : 10.0f)
                            + ((float)tr_rng_next_double(&sim->main_rand, 33728u) * 2.0f - 1.0f) * 3.0f;
                        float cvx, cvy;
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &cvx, &cvy);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", cvx, nvy);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nvx, nvy);
                    }
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            npc->velocity.x *= 0.8f;
            num24 = npc->ai[1];
            npc->ai[1] += 1.0f;
            if (npc->ai[1] >= (float)num21) {
                float num25 = 14.0f;
                if (num24 < (float)num21)
                    npc->net_update = 1;
                if (flag2 && npc->ai[1] > (float)(num21 + 120)) {
                    npc->ai[0] = 0.0f;
                    npc->ai[1] = 0.0f;
                    npc->ai[2] = 0.0f;
                    npc->velocity.y *= 0.8f;
                    npc->net_update = 1;
                    break;
                }
                npc->velocity.y += 1.0f;
                if (sim->world.get_good_world) {
                    npc->velocity.y += 1.0f;
                    num25 = 15.99f;
                }
                if (npc->velocity.y == 0.0f)
                    npc->velocity.y = 0.01f;
                if (npc->velocity.y >= num25)
                    npc->velocity.y = num25;
            } else {
                npc->velocity.y *= 0.8f;
            }
            break;
        }
        if (sim->world.net_mode != 1 && npc->ai[1] == 0.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
        npc->ai[1] += 1.0f;
        if (!(npc->ai[1] >= 30.0f))
            break;
        if (npc->ai[1] >= 60.0f) {
            npc->ai[1] = 60.0f;
            if (sim->world.net_mode != 1) {
                npc->ai[1] = 0.0f;
                npc->ai[2] = 1.0f;
                npc->velocity.y = -3.0f;
                npc->net_update = 1;
            }
        }
        {
            tr_tick_player_t *tp = player_at(sim, npc->target);
            float cx = npc_center_x(npc), cy = npc_center_y(npc);
            if (!tp)
                return fail_line(sim, 33783);
            if (!tp->dead && tp->active
                && fabsf(npc_center_x(npc) - player_center_x(tp)) / 16.0f <= (float)num4) {
                cx = player_center_x(tp);
                cy = player_center_y(tp);
            }
            cy -= 384.0f;
            if (npc->velocity.y == 0.0f) {
                float vx = cx - npc_center_x(npc);
                float vy = cy - npc_center_y(npc);
                qs_safe_normalize(&vx, &vy);
                npc->velocity.x = vx * 20.0f;
                npc->velocity.y = vy * 20.0f;
            } else {
                npc->velocity.y *= 0.95f;
            }
        }
        break;
    }
    case 5: {
        /* Crystal volley. NPC.cs 33804-33875 (critters lane). */
        float num16 = 100.0f;
        int k;
        npc->rotation *= 0.9f;
        npc->no_tile_collide = 1;
        npc->no_gravity = 1;
        if (flag2)
            npc->ai[3] = 0.0f;
        if (npc->ai[2] == 1.0f) {
            npc->ai[1] += 1.0f;
            if (!(npc->ai[1] >= 10.0f))
                break;
            if (sim->world.net_mode != 1) {
                int32_t num14 = sim->world.get_good_world ? 15 : 10;
                int32_t num15 = flag2 ? num14 : 6;
                int32_t j;
                for (j = 0; j < num15; j++) {
                    float ang = (float)(-j) * (6.2831855f) / (float)num14;
                    float c = (float)cos((double)ang), s = (float)sin((double)ang);
                    float sx = 0.0f, sy = 0.0f;
                    int32_t slot = -1;
                    sx += 9.0f * c - 0.0f * s;
                    sy += 9.0f * s + 0.0f * c;
                    rc = tr_projectile_new(sim, npc_center_x(npc), npc_center_y(npc), sx, sy, 926,
                                           30, 0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_projectile_from_npc(sim, npc, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
            break;
        }
        if (sim->world.net_mode != 1 && npc->ai[1] == 0.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 50.0f) {
            npc->ai[1] = 50.0f;
            if (sim->world.net_mode != 1) {
                npc->ai[1] = 0.0f;
                npc->ai[2] = 1.0f;
                npc->net_update = 1;
            }
        }
        for (k = 0; k < 4; k++) {
            uint8_t cr, cg, cb;
            int32_t ds = 6000;
            float th = 0.0f + 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 33845u);
            float v2x = npc_center_x(npc) + (float)cos((double)th) * num16;
            float v2y = npc_center_y(npc) + (float)sin((double)th) * num16;
            float vx, vy;
            if (!flag2)
                v2y += 20.0f;
            vx = v2x - npc_center_x(npc);
            vy = v2y - npc_center_y(npc);
            qs_safe_normalize(&vx, &vy);
            vx *= -8.0f;
            vy *= -8.0f;
            tr_npc_queen_slime_dust_color(sim, &cr, &cg, &cb);
            rc = tr_npc_dust_new(sim, v2x, v2y, 2, 2, 31, vx, vy, 40, cr, cg, cb, 255, 1.8f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", v2x, v2y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 250);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
            tr_world_dust_custom_set_npc(sim, ds, npc->who_am_i);
        }
        if (flag2) {
            rc = qs_fly_movement(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    default:
        break;
    }

    /* NPC.cs 33877-33886. */
    npc->dont_take_damage = flag ? 1 : 0;
    npc->hide = flag ? 1 : 0;
    if (num3 != npc->scale) {
        npc->position.x += (float)(npc->width / 2);
        npc->position.y += (float)npc->height;
        npc->scale = num3;
        npc->width = (int)(114.0f * npc->scale);
        npc->height = (int)(100.0f * npc->scale);
        npc->position.x -= (float)(npc->width / 2);
        npc->position.y -= (float)npc->height;
    }

    if (npc->life <= 0)
        return TR_TICK_OK;

    /* NPC.cs 33891-33892. PlaySound is presentation; Next(360) still runs. */
    (void)tr_rng_next_max(&sim->main_rand, 360, 33891u);

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    /* NPC.cs 33897-33903 (critters lane). */
    if (npc->local_ai[0] >= (float)(npc->life_max / 2)
        && npc->life < npc->life_max / 2) {
        npc->local_ai[0] = (float)npc->life;
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->net_update = 1;
    }

    /* Minion spawns. NPC.cs 33905-33938 (critters lane). */
    num29 = (int)((float)npc->life_max * 0.02f);
    if (flag2)
        num29 = (int)((float)npc->life_max * 0.015f);
    if (!((float)(npc->life + num29) < npc->local_ai[0]))
        return TR_TICK_OK;
    npc->local_ai[0] = (float)npc->life;
    {
        int32_t num30 = tr_rng_next_range(&sim->main_rand, 1, 3, 33912u);
        int32_t m;
        for (m = 0; m < num30; m++) {
            int32_t x = (int32_t)(npc->position.x
                                  + (float)tr_rng_next_max(&sim->main_rand, npc->width - 32, 33914u));
            int32_t y = (int32_t)(npc->position.y
                                  + (float)tr_rng_next_max(&sim->main_rand, npc->height - 32, 33915u));
            int32_t num32 = 658, slot = -1;
            switch (tr_rng_next_max(&sim->main_rand, 3, 33917u)) {
            case 1:
                num32 = 659;
                break;
            case 2:
                num32 = 660;
                break;
            default:
                num32 = 658;
                break;
            }
            rc = tr_npc_new(sim, x, y, num32, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot < 0 || slot >= 200)
                return fail_line(sim, 33929);
            rc = tr_npc_set_defaults_keep_place(sim, &sim->npcs[slot], num32);
            if (rc != TR_TICK_OK)
                return rc;
            sim->npcs[slot].velocity.x
                = (float)tr_rng_next_range(&sim->main_rand, -15, 16, 33931u) * 0.1f;
            sim->npcs[slot].velocity.y
                = (float)tr_rng_next_range(&sim->main_rand, -30, 1, 33932u) * 0.1f;
            sim->npcs[slot].ai[0] = (float)(-500 * tr_rng_next_max(&sim->main_rand, 3, 33933u));
            sim->npcs[slot].ai[1] = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style121(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t num9;
    int32_t num10;
    int flag;
    int flag2;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 657. NPC.cs 50651-50748. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    num = 1;
    if (!sim->world.ded_serv) {
        /* Client frame height from the texture. NPC.cs 50539-50544. */
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style121_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-121 type NPC.cs 50651");
    }
    flag = npc->life <= npc->life_max / 2 ? 1 : 0;
    npc->frame.w = 180;
    num9 = npc->frame.y / num;
    if ((flag && npc->no_gravity) || npc->velocity.y < 0.0f) {
        if (num9 < 20 || num9 > 23) {
            if (num9 < 4 || num9 > 7) {
                num9 = 4;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= 4.0) {
                npc->frame_counter = 0.0;
                num9++;
                if (num9 >= 7)
                    num9 = (!flag) ? 7 : 22;
            }
        } else if ((npc->frame_counter += 1.0) >= 5.0) {
            npc->frame_counter = 0.0;
            num9++;
            if (num9 >= 24)
                num9 = 20;
        }
        npc->frame.y = num9 * num;
    } else if (npc->velocity.y > 0.0f) {
        if (num9 < 8 || num9 > 10) {
            num9 = 8;
            npc->frame_counter = -1.0;
        }
        if ((npc->frame_counter += 1.0) >= 8.0) {
            npc->frame_counter = 0.0;
            num9++;
            if (num9 >= 10)
                num9 = 10;
        }
        npc->frame.y = num9 * num;
    } else {
        if (npc->velocity.y != 0.0f) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 5.0f) {
            npc->frame_counter = 0.0;
            switch ((int)npc->ai[1] / 3 % 3) {
            default:
                num9 = 13;
                break;
            case 1:
                num9 = 14;
                break;
            case 2:
                num9 = 15;
                break;
            }
        } else if (npc->ai[0] == 4.0f) {
            npc->frame_counter = 0.0;
            switch ((int)npc->ai[1] / 15) {
            default:
                num9 = 12;
                break;
            case 1:
                num9 = 11;
                break;
            case 2:
            case 3:
                num9 = 10;
                break;
            }
        } else {
            flag2 = (num9 >= 10 && num9 <= 12) ? 1 : 0;
            num10 = 10;
            if (flag2)
                num10 = 6;
            if (!flag2 && num9 >= 4) {
                num9 = 0;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= (double)num10) {
                npc->frame_counter = 0.0;
                num9++;
                if ((!flag2 || num9 == 13) && num9 >= 4)
                    num9 = 0;
            }
        }
        npc->frame.y = num9 * num;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
