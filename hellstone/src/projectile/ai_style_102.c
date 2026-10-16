/* Exact port of Projectile.VanillaAI aiStyle 102.
 * Oracle: Projectile.cs 25436-25640. Census: StardustJellyfishSmall 539,
 * NebulaBolt 573, NebulaEye 574.
 *
 * Lighting skipped under Main.dedServ. Dust.NewDust screen-culls before
 * RNG. Real on-screen dust and the 576 bolt (critters lane).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style102_types[] = { 539, 573, 574 };

int tr_projectile_style102_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style102_types) / sizeof(k_style102_types[0]); i++) {
        if (k_style102_types[i] == type)
            return 1;
    }
    return 0;
}

static double k_pi(void)
{
    return 3.14159265358979323846;
}

static int math_sign_f(float x)
{
    /* Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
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

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    float inv;
    float len;

    len = vec_len(v);
    if (len == 0.0f || len != len)
        return v;
    inv = 1.0f / len;
    v.x *= inv;
    v.y *= inv;
    return v;
}

static int vec_has_nans(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    float pi = (float)k_pi();
    float two_pi = (float)(k_pi() * 2.0);
    if (angle > -pi && angle <= pi)
        return angle;
    angle = fmodf(angle, two_pi);
    if (angle <= -pi)
        return angle + two_pi;
    if (angle > pi)
        return angle - two_pi;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float angle;
    float num;
    float pi2 = (float)k_pi() * 2.0f;

    if (target < cur) {
        num = target + pi2;
        if (num - cur > cur - target)
            angle = cur + (target - cur) * amount;
        else
            angle = cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - pi2;
        if (target - cur > cur - num)
            angle = cur + (num - cur) * amount;
        else
            angle = cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

static float to_rotation(tr_tick_vec2_t v)
{
    return (float)atan2((double)v.y, (double)v.x);
}





static uint8_t player_find_closest(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   int32_t width, int32_t height)
{
    /* Player.FindClosest. Player.cs 3342-3363. */
    uint8_t result;
    int32_t i;
    float num;
    float num2;
    const tr_tick_player_t *pl;

    result = 0;
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (pl->active) {
            result = (uint8_t)i;
            break;
        }
    }
    num = -1.0f;
    for (i = 0; i < 255; i++) {
        pl = &sim->players[i];
        if (!pl->active || pl->dead)
            continue;
        num2 = fabsf(pl->position.x + (float)(pl->width / 2)
                     - (pos.x + (float)(width / 2)))
            + fabsf(pl->position.y + (float)(pl->height / 2)
                    - (pos.y + (float)(height / 2)));
        if (num == -1.0f || num2 < num) {
            num = num2;
            result = (uint8_t)i;
        }
    }
    return result;
}

/* Dust.NewDust(Center, 8, 8, type); position = Center; velocity = vel (set)
 * or velocity *= vmul; noGravity; scale (0 = leave). Projectile.cs
 * 25508-25541, 25630-25636 (critters lane: real on-screen dust). */
static int dust_center(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type,
                       const tr_tick_vec2_t *vel, float vmul, float scale)
{
    tr_tick_vec2_t pos = entity_center(proj->position, proj->width, proj->height);
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, pos.x, pos.y, 8, 8, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y);
    if (rc == TR_TICK_OK)
        rc = vel ? tr_npc_dust_set_vec2(sim, ds, "velocity", vel->x, vel->y)
                 : tr_npc_dust_scale_velocity(sim, ds, vmul, vmul);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK && scale != 0.0f)
        rc = tr_npc_dust_set_f32(sim, ds, "scale", scale);
    return rc;
}

static int dust_539_dash(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type,
                         float add, uint32_t site)
{
    /* Projectile.cs 25613-25629 (critters lane). */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             type, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_plus(sim, ds,
                                    add + (float)tr_rng_next_max(&sim->main_rand, 50, site) * 0.01f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                 (float)tr_rng_next_double(&sim->main_rand, site + 6u) * 1.5f);
    return rc;
}

int tr_projectile_ai_style_102(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num833;
    float num834;
    float x6;
    float y5;
    int32_t num835;
    int32_t num836;
    float num837;
    int flag42;
    int flag43;
    int flag44;
    int rc;
    int32_t num838;
    int32_t num839;
    int flag45;
    const tr_tick_npc_t *npc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t ncenter;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 102 has no sim");
    if (!tr_projectile_style102_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 102 type=%d Projectile.cs 25436",
                                (int)proj->type);
    }

    /* Projectile.cs 25437-25475. */
    num833 = 0;
    num834 = 0.0f;
    x6 = 0.0f;
    y5 = 0.0f;
    num835 = -1;
    num836 = 0;
    num837 = 0.0f;
    flag42 = 1;
    flag43 = 0;
    flag44 = 0;
    if (proj->type == 539) {
        num833 = 407;
        num834 = 210.0f;
        x6 = 0.15f;
        y5 = 0.075f;
        num837 = 16.0f;
    } else if (proj->type == 573) {
        num833 = 424;
        num834 = 90.0f;
        num837 = 20.0f;
        flag42 = 0;
        flag43 = 1;
    } else if (proj->type == 574) {
        num833 = 420;
        num834 = 180.0f;
        x6 = 0.15f;
        y5 = 0.075f;
        num837 = 8.0f;
        flag42 = 0;
        num835 = 576;
        num836 = 65;
        flag44 = 1;
    }

    if (flag44) {
        num838 = tr_f32_to_i32(proj->ai[1]);
        if (num838 < 0 || num838 >= TR_TICK_SIM_NPC_CAP
            || !sim->npcs[num838].active
            || sim->npcs[num838].type != num833) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        proj->time_left = 2;
    }

    proj->ai[0] += 1.0f;
    if (proj->ai[0] < num834) {
        flag45 = 1;
        num839 = tr_f32_to_i32(proj->ai[1]);
        npc = NULL;
        if (num839 >= 0 && num839 < TR_TICK_SIM_NPC_CAP
            && sim->npcs[num839].active
            && sim->npcs[num839].type == num833) {
            npc = &sim->npcs[num839];
            if (!flag43
                && (npc->old_pos[1].x != 0.0f || npc->old_pos[1].y != 0.0f)) {
                proj->position.x += npc->position.x - npc->old_pos[1].x;
                proj->position.y += npc->position.y - npc->old_pos[1].y;
            }
        } else {
            proj->ai[0] = num834;
            flag45 = 0;
        }
        if (flag45 && !flag43 && npc) {
            ncenter = entity_center(npc->position, npc->width, npc->height);
            center = entity_center(proj->position, proj->width, proj->height);
            proj->velocity.x += (float)math_sign_f(ncenter.x - center.x) * x6;
            proj->velocity.y += (float)math_sign_f(ncenter.y - center.y) * y5;
            if (vec_len(proj->velocity) > 6.0f) {
                float s = 6.0f / vec_len(proj->velocity);
                proj->velocity.x *= s;
                proj->velocity.y *= s;
            }
        }
        if (proj->type == 539) {
            if (tr_rng_next_max(&sim->main_rand, 12, 25507u) == 0) {
                rc = dust_center(sim, proj, 180, NULL, 0.2f, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            proj->frame_counter++;
            if (proj->frame_counter >= 4) {
                int32_t frames;
                proj->frame_counter = 0;
                proj->frame++;
                frames = sim->world.proj_frames[proj->type];
                if (proj->frame >= frames)
                    proj->frame = 0;
            }
            proj->rotation = proj->velocity.x * 0.1f;
        }
        if (proj->type == 573) {
            if (tr_rng_next_max(&sim->main_rand, 2, 25525u) == 0) {
                rc = dust_center(sim, proj, 242, &proj->velocity, 1.0f, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            proj->alpha = 255;
        }
        if (proj->type == 574) {
            if (tr_rng_next_max(&sim->main_rand, 10, 25537u) == 0) {
                rc = dust_center(sim, proj, 242, &proj->velocity, 1.0f, 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (flag45 && npc) {
                int32_t target = npc->target;
                float num843 = to_rotation(proj->velocity);
                if (target >= 0 && target < TR_TICK_SIM_PLAYER_CAP) {
                    tr_collision_query_t cq;
                    tr_tick_vec2_t pc;
                    pc = entity_center(sim->players[target].position,
                                       sim->players[target].width,
                                       sim->players[target].height);
                    center = entity_center(proj->position, proj->width, proj->height);
                    tr_collision_query_init(&cq, &sim->ck->world);
                    if (tr_collision_can_hit_line(&cq, center.x, center.y, 0, 0,
                                                  pc.x, pc.y, 0, 0)) {
                        /* DirectionTo normalizes before ToRotation. */
                        tr_tick_vec2_t d;
                        float inv;
                        d.x = pc.x - center.x;
                        d.y = pc.y - center.y;
                        inv = 1.0f / (float)sqrt((double)(d.x * d.x + d.y * d.y));
                        d.x *= inv;
                        d.y *= inv;
                        num843 = to_rotation(d);
                    }
                }
                proj->rotation = angle_lerp(proj->rotation,
                                            num843 + (float)k_pi() / 2.0f, 0.2f);
            }
            proj->frame = 1;
        }
    }

    if (proj->ai[0] == num834) {
        int flag46 = 1;
        int32_t num844 = -1;
        if (!flag42) {
            int32_t num845 = tr_f32_to_i32(proj->ai[1]);
            if (num845 >= 0 && num845 < TR_TICK_SIM_NPC_CAP
                && sim->npcs[num845].active
                && sim->npcs[num845].type == num833)
                num844 = sim->npcs[num845].target;
            else
                flag46 = 0;
        } else {
            flag46 = 0;
        }
        if (!flag46)
            num844 = (int32_t)player_find_closest(sim, proj->position,
                                                  proj->width, proj->height);
        if (num844 < 0 || num844 >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "aiStyle 102 FindClosest Projectile.cs 25573");
        {
            tr_tick_vec2_t value13;
            tr_tick_vec2_t vector105;
            tr_tick_vec2_t pc;
            pc = entity_center(sim->players[num844].position,
                               sim->players[num844].width,
                               sim->players[num844].height);
            center = entity_center(proj->position, proj->width, proj->height);
            value13.x = pc.x - center.x;
            value13.y = pc.y - center.y;
            value13.x += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 25576u);
            value13.y += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 25577u);
            value13.x *= (float)tr_rng_next_range(&sim->main_rand, 80, 121, 25578u) * 0.01f;
            value13.y *= (float)tr_rng_next_range(&sim->main_rand, 80, 121, 25579u) * 0.01f;
            vector105 = vec_normalize(value13);
            if (vec_has_nans(vector105)) {
                vector105.x = 0.0f;
                vector105.y = 1.0f;
            }
            if (num835 == -1) {
                proj->velocity.x = vector105.x * num837;
                proj->velocity.y = vector105.y * num837;
                proj->net_update = 1;
            } else {
                /* Nebula Eye bolt. Projectile.cs 25589-25590 (critters lane). */
                tr_collision_query_t cq2;
                tr_collision_query_init(&cq2, &sim->ck->world);
                if (sim->world.net_mode != 1
                    && tr_collision_can_hit_line(&cq2, center.x, center.y, 0, 0, pc.x, pc.y, 0, 0)) {
                    int32_t slot = -1;
                    rc = tr_projectile_new(sim, center.x, center.y, vector105.x * num837,
                                           vector105.y * num837, num835, num836, 1.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                        /* Parent projectile source: ApplyStatsFromSource
                         * (Projectile.TML.cs 119-150) and FindBannerToAssociateTo
                         * (Projectile.cs 9381-9388). */
                        tr_tick_projectile_t *child = &sim->projectiles[slot];
                        child->crit += proj->crit;
                        child->armor_penetration += proj->armor_penetration;
                        child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
                    }
                }
                proj->ai[0] = 0.0f;
            }
        }
    }

    if (!(proj->ai[0] >= num834))
        return TR_TICK_OK;

    proj->rotation = angle_lerp(proj->rotation,
                                to_rotation(proj->velocity) + (float)k_pi() / 2.0f,
                                0.4f);
    if (proj->type == 539) {
        /* Projectile.cs 25600-25630 (critters lane). */
        if (++proj->frame_counter >= 2) {
            proj->frame_counter = 0;
            if (++proj->frame >= sim->world.proj_frames[proj->type])
                proj->frame = 0;
        }
        if (tr_rng_next_max(&sim->main_rand, 2, 25612u) == 0) {
            rc = dust_539_dash(sim, proj, 180, 0.0f, 25615u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 25622u) == 0) {
            rc = dust_539_dash(sim, proj, 176, 0.3f, 25625u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 573) {
        if (tr_rng_next_max(&sim->main_rand, 4, 25629u) == 0) {
            rc = dust_center(sim, proj, 242, NULL, 0.2f, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->alpha = 0;
    }
    return TR_TICK_OK;
}
