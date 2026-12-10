/* Exact port of Projectile.AI_130_FlameBurstTower.
 * Oracle: Projectile.cs 28477-28478 dispatch, body 48999-49201,
 * AI_130_FlameBurstTower_FindTarget 49203-49237. Census types 663, 665, 667.
 *
 * Lighting.AddLight returns under TerraRL_Headless. Dust goes through the
 * shared Dust.NewDust port (tr_npc_dust_new, screen cull included).
 * SoundEngine is not used in the tower body. Unknown types
 * fail closed. Shot types 664/666/668 are spawned through projectile_new.c.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style130_types[] = { 663, 665, 667 };

int tr_projectile_style130_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style130_types) / sizeof(k_style130_types[0]); i++) {
        if (k_style130_types[i] == type)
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

static float bottom_y(const tr_tick_projectile_t *proj)
{
    /* Entity.Bottom.Y. Entity.cs 129-131. */
    return proj->position.y + (float)proj->height;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float vec_len(float x, float y)
{
    return (float)sqrt((double)(x * x + y * y));
}

static float vec_dist(float ax, float ay, float bx, float by)
{
    /* Vector2.Distance. */
    return vec_len(ax - bx, ay - by);
}

static int vec_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (x == x)
        return y != y;
    return 1;
}

static void vec_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. Multiply by inverse. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static void vec_safe_normalize(float x, float y, float def_x, float def_y,
                               float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((x == 0.0f && y == 0.0f) || vec_has_nans(x, y)) {
        *ox = def_x;
        *oy = def_y;
        return;
    }
    vec_normalize(x, y, ox, oy);
}

static int32_t math_sign_f32(float v)
{
    /* System.Math.Sign(float). NaN throws; fail closed at the caller. */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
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

static int style130_can_hit_line(tr_tick_sim_t *sim, float ax, float ay,
                                 float bx, float by)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(shootingSpot, 0, 0, npc.Center, 0, 0).
     * Projectile.cs 49215 / 49232. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, ax, ay, 0, 0, bx, by, 0, 0);
}

static int consider_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                           const tr_tick_npc_t *npc, float shot_range,
                           float angle_ratio_max, float sx, float sy,
                           int can_change_direction, int32_t *best)
{
    float dist;
    float vx;
    float vy;
    float nx;
    float ny;
    int32_t cur;

    if (!npc_can_be_chased(npc))
        return 0;
    nx = npc_center_x(npc);
    ny = npc_center_y(npc);
    dist = vec_dist(sx, sy, nx, ny);
    if (dist > shot_range)
        return 0;
    vec_safe_normalize(nx - sx, ny - sy, 0.0f, 1.0f, &vx, &vy);
    if (fabsf(vx) < fabsf(vy) * angle_ratio_max)
        return 0;
    if (!can_change_direction && (float)proj->direction * vx < 0.0f)
        return 0;
    cur = *best;
    if (cur != -1) {
        float other;
        if (cur < 0 || cur >= sim->npc_count || cur >= 200)
            return 0;
        other = vec_dist(sx, sy, npc_center_x(&sim->npcs[cur]),
                         npc_center_y(&sim->npcs[cur]));
        if (!(dist < other))
            return 0;
    }
    if (!style130_can_hit_line(sim, sx, sy, nx, ny))
        return 0;
    *best = npc->who_am_i;
    return 1;
}

static int find_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                       float shot_range, float angle_ratio_max,
                       float sx, float sy, int can_change_direction,
                       int32_t *out_idx)
{
    int32_t num;
    int32_t owner;
    int32_t n;
    int32_t j;

    /* AI_130_FlameBurstTower_FindTarget. Projectile.cs 49203-49237. */
    num = -1;
    owner = proj->owner;
    if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
        int32_t t = sim->players[owner].minion_attack_target_npc;
        if (t >= 0) {
            if (t >= 200)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented MinionAttackTargetNPC %d Projectile.cs 49206",
                                        (int)t);
            if (t < sim->npc_count) {
                const tr_tick_npc_t *tgt = &sim->npcs[t];
                /* Outer CanBeChasedBy then the decompiler's for-i<1 inner check. */
                if (npc_can_be_chased(tgt))
                    (void)consider_target(sim, proj, tgt, shot_range,
                                          angle_ratio_max, sx, sy,
                                          can_change_direction, &num);
            }
            if (num != -1) {
                *out_idx = num;
                return TR_TICK_OK;
            }
        }
    }

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (j = 0; j < n; j++) {
        (void)consider_target(sim, proj, &sim->npcs[j], shot_range,
                              angle_ratio_max, sx, sy, can_change_direction,
                              &num);
    }
    *out_idx = num;
    return TR_TICK_OK;
}

static int tower_dust_270(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                          int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                          uint32_t line)
{
    /* Projectile.cs 49024 / 49070 / 49117: Next(2), then NewDustDirect(270)
     * through the shared Dust.NewDust port (screen cull included). */
    int32_t d = 6000;
    float fade;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 2, line) != 0)
        return TR_TICK_OK;
    rc = tr_npc_dust_new(sim, (float)rx + -2.0f, (float)ry + -2.0f, rw + 4, rh + 4, 270,
                         (float)(-proj->direction * 2), -2.0f, 200, 255, 255, 255, 0, 1.0f,
                         &d);
    if (rc != TR_TICK_OK)
        return rc;
    fade = 0.6f + (float)tr_rng_next_double(&sim->main_rand, line) * 0.6f;
    if (tr_npc_dust_set_f32(sim, d, "fadeIn", fade) != 0
        || tr_npc_dust_set_f32(sim, d, "scale", 0.4f) != 0
        || tr_npc_dust_set_bool(sim, d, "noGravity", 1) != 0
        || tr_npc_dust_set_bool(sim, d, "noLight", 1) != 0
        || tr_npc_dust_set_vec2(sim, d, "velocity",
                                (float)(-proj->direction)
                                    * (float)tr_rng_next_double(&sim->main_rand, line) * fade,
                                0.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust Projectile.cs %u",
                                (unsigned)line);
    return TR_TICK_OK;
}

static int tower_dust_6(tr_tick_sim_t *sim, int32_t rx, int32_t ry,
                        int32_t rw, int32_t rh, float fade, float vel_mul,
                        uint32_t line)
{
    /* Projectile.cs 49042 / 49088 / 49134: Next(5), then NewDustDirect(6). */
    int32_t d = 6000;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 5, line) != 0)
        return TR_TICK_OK;
    rc = tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                         1.0f, &d);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_npc_dust_set_f32(sim, d, "fadeIn", fade) != 0
        || tr_npc_dust_set_f32(sim, d, "scale", 1.0f) != 0
        || tr_npc_dust_set_bool(sim, d, "noGravity", 1) != 0
        || tr_npc_dust_set_bool(sim, d, "noLight", 1) != 0
        || tr_npc_dust_scale_velocity(sim, d, vel_mul, vel_mul) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust Projectile.cs %u",
                                (unsigned)line);
    return TR_TICK_OK;
}

static int type_663_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float *shot_x, float *shot_y)
{
    int rc;
    int32_t r_x;
    int32_t r_y;
    int32_t r_w;
    int32_t r_h;

    /* Projectile.cs 49013-49051. Lighting skipped under TerraRL_Headless. */
    *shot_x = center_x(proj) + (float)(proj->direction * 6);
    *shot_y = bottom_y(proj) + -40.0f;
    if ((proj->local_ai[0] += 1.0f) >= 300.0f)
        proj->local_ai[0] = 0.0f;

    r_x = tr_f32_to_i32(proj->position.x) + proj->width / 4;
    r_y = tr_f32_to_i32(proj->position.y) + proj->height - 16;
    r_w = proj->width / 4 * 3;
    r_h = 6;
    if (proj->direction == 1)
        r_x -= proj->width / 4;
    rc = tower_dust_270(sim, proj, r_x, r_y, r_w, r_h, 49024u);
    if (rc != TR_TICK_OK)
        return rc;

    r_x = tr_f32_to_i32(center_x(proj));
    r_y = tr_f32_to_i32(bottom_y(proj));
    r_w = proj->width / 4;
    r_h = 10;
    if (proj->direction == -1)
        r_x -= r_w;
    r_x += proj->direction * 4;
    r_y -= proj->height - 10;
    return tower_dust_6(sim, r_x, r_y, r_w, r_h, 1.0f, 2.0f, 49042u);
}

static int type_665_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float *shot_x, float *shot_y)
{
    int rc;
    int32_t r_x;
    int32_t r_y;
    int32_t r_w;
    int32_t r_h;
    int l;

    /* Projectile.cs 49054-49097. */
    *shot_x = center_x(proj) + (float)(proj->direction * 6);
    *shot_y = bottom_y(proj) + -44.0f;
    if ((proj->local_ai[0] += 1.0f) >= 300.0f)
        proj->local_ai[0] = 0.0f;

    r_x = tr_f32_to_i32(proj->position.x) + proj->width / 4;
    r_y = tr_f32_to_i32(proj->position.y) + proj->height - 16;
    r_w = proj->width / 4 * 2;
    r_h = 6;
    if (proj->direction == 1)
        r_x -= proj->width / 4;
    rc = tower_dust_270(sim, proj, r_x, r_y, r_w, r_h, 49070u);
    if (rc != TR_TICK_OK)
        return rc;

    r_x = tr_f32_to_i32(center_x(proj));
    r_y = tr_f32_to_i32(bottom_y(proj));
    r_w = proj->width / 4;
    r_h = 10;
    if (proj->direction == -1)
        r_x -= r_w;
    r_x += proj->direction * 4;
    r_y -= proj->height - 10;
    for (l = 0; l < 2; l++) {
        rc = tower_dust_6(sim, r_x, r_y, r_w, r_h, 1.0f, 2.0f, 49088u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int type_667_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            float *shot_x, float *shot_y)
{
    int rc;
    int32_t r_x;
    int32_t r_y;
    int32_t r_w;
    int32_t r_h;
    int j;

    /* Projectile.cs 49100-49144. */
    *shot_x = center_x(proj) + (float)(proj->direction * 6);
    *shot_y = bottom_y(proj) + -46.0f;
    if ((proj->local_ai[0] += 1.0f) >= 300.0f)
        proj->local_ai[0] = 0.0f;

    r_x = tr_f32_to_i32(proj->position.x) + proj->width / 4;
    r_y = tr_f32_to_i32(proj->position.y) + proj->height - 16;
    r_w = proj->width / 4 * 2;
    r_h = 6;
    if (proj->direction == 1)
        r_x -= proj->width / 4;
    rc = tower_dust_270(sim, proj, r_x, r_y, r_w, r_h, 49117u);
    if (rc != TR_TICK_OK)
        return rc;

    r_x = tr_f32_to_i32(center_x(proj));
    r_y = tr_f32_to_i32(bottom_y(proj));
    r_w = proj->width / 4;
    r_h = 10;
    if (proj->direction == -1)
        r_x -= r_w;
    r_x += proj->direction * 4;
    r_y -= proj->height - 10;
    for (j = 0; j < 3; j++) {
        rc = tower_dust_6(sim, r_x, r_y, r_w, r_h, 1.1f, 2.4f, 49134u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int spawn_shot(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      float x, float y, float vx, float vy, int32_t type)
{
    int32_t slot;
    int rc;
    tr_tick_projectile_t *child;
    int32_t banner;

    /* Projectile.cs 49189. GetProjectileSource_FromThis is EntitySource_Parent.
     * ApplyStatsFromSource stacks parent crit / armorPenetration. */
    banner = proj->banner_id_to_respond_to;
    rc = tr_projectile_new(sim, x, y, vx, vy, type, proj->damage,
                           proj->knock_back, proj->owner,
                           0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 130 NewProjectile slot %d Projectile.cs 49189",
                                (int)slot);
    child = &sim->projectiles[slot];
    child->crit += proj->crit;
    child->armor_penetration += proj->armor_penetration;
    child->banner_id_to_respond_to = banner;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_130(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float num;
    float angle_ratio_max;
    float vector_x;
    float vector_y;
    int32_t num2;
    int32_t num3;
    float num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t owner;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 130 has no sim");
    if (!tr_projectile_style130_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 130 type=%d Projectile.cs 48999",
                                (int)proj->type);
    }

    /* Projectile.cs 49001-49009. */
    num = 900.0f;
    angle_ratio_max = 1.0f;
    vector_x = center_x(proj);
    vector_y = center_y(proj);
    num2 = 664;
    num3 = 12;
    num4 = 12.0f;
    num5 = 1;
    num6 = 6;
    num7 = 4;
    num8 = 80;

    if (proj->type == 663) {
        {
        /* Projectile.cs 49013-49014. */
        float bx = proj->position.x + (float)(proj->width / 2), by = proj->position.y + (float)proj->height;
        rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.4f * 1.0f, 0.2f * 1.0f, 0.1f * 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_light_add_pos(sim, bx, by - 10.0f, 0.4f * 1.0f, 0.2f * 1.0f, 0.1f * 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
        rc = type_663_visuals(sim, proj, &vector_x, &vector_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 665) {
        num8 = 70;
        num4 += 3.0f;
        num6 = 8;
        num2 = 666;
        {
        /* Projectile.cs 49055-49056. */
        float bx = proj->position.x + (float)(proj->width / 2), by = proj->position.y + (float)proj->height;
        rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.4f * 1.2f, 0.2f * 1.2f, 0.1f * 1.2f);
        if (rc == TR_TICK_OK)
            rc = tr_light_add_pos(sim, bx, by - 10.0f, 0.4f * 1.2f, 0.2f * 1.2f, 0.1f * 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
        rc = type_665_visuals(sim, proj, &vector_x, &vector_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 667) {
        num8 = 60;
        num4 += 6.0f;
        num6 = 8;
        num2 = 668;
        {
        /* Projectile.cs 49101-49102. */
        float bx = proj->position.x + (float)(proj->width / 2), by = proj->position.y + (float)proj->height;
        rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.4f * 1.5f, 0.2f * 1.5f, 0.1f * 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_light_add_pos(sim, bx, by - 10.0f, 0.4f * 1.5f, 0.2f * 1.5f, 0.1f * 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
        rc = type_667_visuals(sim, proj, &vector_x, &vector_y);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 130 type=%d Projectile.cs 49011",
                                (int)proj->type);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 130 owner=%d Projectile.cs 49148",
                                (int)owner);

    /* Projectile.cs 49148-49152. */
    if (sim->players[owner].set_apprentice_t2) {
        angle_ratio_max = 0.1f;
        num *= 1.5f;
        num4 *= 1.4f;
    }

    /* Projectile.cs 49154-49159. Sequential if, not else-if from 0 to 1. */
    if (proj->ai[0] == 0.0f) {
        proj->direction = sim->players[owner].direction;
        proj->sprite_direction = proj->direction;
        proj->ai[0] = 1.0f;
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }

    if (proj->ai[0] == 1.0f) {
        int flag;
        proj->frame = 0;
        flag = 0;
        if (proj->ai[1] > 0.0f)
            proj->ai[1] -= 1.0f;
        else
            flag = 1;
        if (flag && owner == sim->world.my_player) {
            int32_t num9;
            rc = find_target(sim, proj, num, angle_ratio_max, vector_x, vector_y,
                             1, &num9);
            if (rc != TR_TICK_OK)
                return rc;
            if (num9 != -1) {
                float dx;
                float dy;
                if (num9 < 0 || num9 >= sim->npc_count || num9 >= 200)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "aiStyle 130 target %d Projectile.cs 49172",
                                            (int)num9);
                /* DirectionTo uses projectile Center, not the shooting spot.
                 * Entity.cs 181 / Projectile.cs 49172. */
                vec_normalize(npc_center_x(&sim->npcs[num9]) - center_x(proj),
                              npc_center_y(&sim->npcs[num9]) - center_y(proj),
                              &dx, &dy);
                if (vec_has_nans(dx, dy)) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented DirectionTo NaN Projectile.cs 49172");
                }
                proj->direction = math_sign_f32(dx);
                proj->ai[0] = 2.0f;
                proj->ai[1] = 0.0f;
                proj->net_update = 1;
            }
        }
    } else if (proj->ai[0] == 2.0f) {
        proj->frame = num5 + tr_f32_to_i32(proj->ai[1] / (float)num7);
        if (proj->ai[1] == (float)num3) {
            float vector2_x = (float)proj->direction;
            float vector2_y = 0.0f;
            int32_t num10;
            rc = find_target(sim, proj, num, angle_ratio_max, vector_x, vector_y,
                             0, &num10);
            if (rc != TR_TICK_OK)
                return rc;
            if (num10 != -1) {
                if (num10 < 0 || num10 >= sim->npc_count || num10 >= 200)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                            "aiStyle 130 fire target %d Projectile.cs 49184",
                                            (int)num10);
                vec_safe_normalize(npc_center_x(&sim->npcs[num10]) - vector_x,
                                   npc_center_y(&sim->npcs[num10]) - vector_y,
                                   (float)proj->direction, 0.0f,
                                   &vector2_x, &vector2_y);
            }
            if (owner == sim->world.my_player) {
                rc = spawn_shot(sim, proj, vector_x, vector_y,
                                vector2_x * num4, vector2_y * num4, num2);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if ((proj->ai[1] += 1.0f) >= (float)(num6 * num7)) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = (float)num8;
        }
    }

    /* Projectile.cs 49198-49200. */
    proj->sprite_direction = proj->direction;
    proj->tile_collide = 1;
    proj->velocity.y += 0.2f;
    return TR_TICK_OK;
}
