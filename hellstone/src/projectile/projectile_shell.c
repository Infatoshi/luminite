/* Shared projectile shell: NewProjectile slot/eviction and Damage's
 * hostile player-hit arm. Player.Hurt is hurt.c (tr_player_hurt /
 * tr_player_hurt_from_projectile). Player.AddBuff is debuffs.c.
 *
 * Oracle: Projectile.FindOldestProjectile Projectile.cs 9126-9137,
 * NewProjectile free-slot search 9164-9173, Damage hostile player arm
 * 11767-11874, Damage_GetHitbox 11877-11898, Colliding 12151-12416,
 * StatusPlayer 9978-10144, CanParryAgainst Player.cs 25335,
 * Main.DamageVar Main.cs 57320-57341, CombinedHooks.cs 171-195.
 *
 * What the existing projectile phase already covers (projectile_update.c /
 * projectile_new.c) and stays fail-closed here:
 *   pre-AI / post-AI Update shell, timeLeft decrement and expiry Kill,
 *   Kill type-independent bookkeeping plus per-type visual/drop arms,
 *   Damage NPC-hit arm (live NPCs stay UNIMPLEMENTED at Projectile.cs
 *   10313), BombsHurtPlayers Hurt (11929), PvP player loop (11622).
 *
 * Player.Hurt overlap: player-hurt-residues owns hurt.c. This file
 * routes the hostile arm through that helper.
 */

#include "terraria/projectile/projectile.h"
#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>

enum {
    TR_PROJ_POOL = 1000,
    TR_PROJ_DAMAGE_VAR_SITE = 57327u,
    TR_PROJ_STATUS_PLAYER_SITE = 9978u
};

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void rect_inflate(int32_t *x, int32_t *y, int32_t *w, int32_t *h, int32_t n)
{
    /* Rectangle.Inflate. */
    *x -= n;
    *y -= n;
    *w += n * 2;
    *h += n * 2;
}

static int32_t rect_center_x(int32_t x, int32_t w)
{
    /* Rectangle.Center.X is integer. */
    return x + w / 2;
}

static int math_sign_i32(int32_t v)
{
    if (v > 0)
        return 1;
    if (v < 0)
        return -1;
    return 0;
}

static int damage_get_hitbox(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                             int32_t *x, int32_t *y, int32_t *w, int32_t *h)
{
    /* Projectile.Damage_GetHitbox Projectile.cs 11877-11898. */
    *x = tr_f32_to_i32(proj->position.x);
    *y = tr_f32_to_i32(proj->position.y);
    *w = proj->width;
    *h = proj->height;
    if (proj->type == 101)
        rect_inflate(x, y, w, h, 30);
    if (proj->type == 85)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage_GetHitbox type=%d Projectile.cs 11877",
                                (int)proj->type);
    if (proj->type == 188)
        rect_inflate(x, y, w, h, 20);
    if (proj->ai_style == 29)
        rect_inflate(x, y, w, h, 4);
    if (proj->type == 967)
        rect_inflate(x, y, w, h, 10);
    return TR_TICK_OK;
}

static void closest_in_rect(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                            float px, float py, float *ox, float *oy)
{
    /* Utils.ClosestPointInRect. Utils.cs 901-916. */
    float x = px;
    float y = py;

    if (x < (float)rx)
        x = (float)rx;
    if (x > (float)(rx + rw))
        x = (float)(rx + rw);
    if (y < (float)ry)
        y = (float)ry;
    if (y > (float)(ry + rh))
        y = (float)(ry + rh);
    *ox = x;
    *oy = y;
}

static tr_tick_vec2_t vec2_rotated_by(tr_tick_vec2_t v, float radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. */
    float c = (float)cos((double)radians);
    float s = (float)sin((double)radians);
    tr_tick_vec2_t r;

    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static int aabb_aabb_f(float ax, float ay, float aw, float ah, float bx, float by,
                       float bw, float bh)
{
    /* Collision.CheckAABBvAABBCollision. Collision.cs 153-159. */
    return ax < bx + bw && ay < by + bh && ax + aw > bx && ay + ah > by;
}

static int aabb_line_width(float ox, float oy, float ow, float oh, float lsx,
                           float lsy, float lex, float ley, float line_width)
{
    /* Collision.CheckAABBvLineCollision width overload. Collision.cs 224-310. */
    float num = line_width * 0.5f;
    float position_x = lsx;
    float position_y = lsy;
    float dimensions_x = lex - lsx;
    float dimensions_y = ley - lsy;
    float vector_x;
    float vector_y;
    tr_tick_vec2_t spinningpoint;
    tr_tick_vec2_t spinningpoint2;
    tr_tick_vec2_t spinningpoint3;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t array[4];
    float num2;
    float num3;
    float collision_point;
    int result;
    int i;
    int j;
    float vector3x;
    float vector3y;
    float vector4x;
    float vector4y;
    float vector5x;
    float vector5y;
    float vector6x;
    float vector6y;

    if (dimensions_x > 0.0f) {
        dimensions_x += line_width;
        position_x -= num;
    } else {
        position_x += dimensions_x - num;
        dimensions_x = 0.0f - dimensions_x + line_width;
    }
    if (dimensions_y > 0.0f) {
        dimensions_y += line_width;
        position_y -= num;
    } else {
        position_y += dimensions_y - num;
        dimensions_y = 0.0f - dimensions_y + line_width;
    }
    if (!aabb_aabb_f(ox, oy, ow, oh, position_x, position_y, dimensions_x,
                     dimensions_y))
        return 0;

    vector_x = ox - lsx;
    vector_y = oy - lsy;
    spinningpoint.x = vector_x + ow;
    spinningpoint.y = vector_y + oh;
    spinningpoint2.x = vector_x;
    spinningpoint2.y = spinningpoint.y;
    spinningpoint3.x = spinningpoint.x;
    spinningpoint3.y = vector_y;
    vector.x = lex - lsx;
    vector.y = ley - lsy;
    num2 = (float)sqrt((double)(vector.x * vector.x + vector.y * vector.y));
    num3 = (float)atan2((double)vector.y, (double)vector.x);
    vector.x = vector_x;
    vector.y = vector_y;
    array[0] = vec2_rotated_by(vector, 0.0f - num3);
    array[1] = vec2_rotated_by(spinningpoint3, 0.0f - num3);
    array[2] = vec2_rotated_by(spinningpoint, 0.0f - num3);
    array[3] = vec2_rotated_by(spinningpoint2, 0.0f - num3);
    collision_point = num2;
    result = 0;
    for (i = 0; i < 4; i++) {
        if (fabsf(array[i].y) < num && array[i].x < collision_point
            && array[i].x >= 0.0f) {
            collision_point = array[i].x;
            result = 1;
        }
    }
    vector3x = 0.0f;
    vector3y = num;
    vector4x = num2;
    vector4y = num;
    vector5x = 0.0f;
    vector5y = 0.0f - num;
    vector6x = num2;
    vector6y = 0.0f - num;
    for (j = 0; j < 4; j++) {
        int num4 = (j + 1) % 4;
        float v7x;
        float v7y;
        float v8x;
        float v8y;
        float num5;
        float num6;
        float num7;
        float num8;
        float num9;
        float v9x;
        float v9y;
        float v10x;
        float v10y;

        v7x = vector4x - vector3x;
        v7y = vector4y - vector3y;
        v8x = array[num4].x - array[j].x;
        v8y = array[num4].y - array[j].y;
        num5 = v7x * v8y - v7y * v8x;
        if (num5 != 0.0f) {
            v9x = array[j].x - vector3x;
            v9y = array[j].y - vector3y;
            num6 = (v9x * v8y - v9y * v8x) / num5;
            if (num6 >= 0.0f && num6 <= 1.0f) {
                num7 = (v9x * v7y - v9y * v7x) / num5;
                if (num7 >= 0.0f && num7 <= 1.0f) {
                    result = 1;
                    num8 = vector3x + num6 * v7x;
                    if (num8 < collision_point)
                        collision_point = num8;
                }
            }
        }
        v7x = vector6x - vector5x;
        v7y = vector6y - vector5y;
        num5 = v7x * v8y - v7y * v8x;
        if (num5 == 0.0f)
            continue;
        v10x = array[j].x - vector5x;
        v10y = array[j].y - vector5y;
        num8 = (v10x * v8y - v10y * v8x) / num5;
        if (num8 >= 0.0f && num8 <= 1.0f) {
            num9 = (v10x * v7y - v10y * v7x) / num5;
            if (num9 >= 0.0f && num9 <= 1.0f) {
                result = 1;
                num6 = vector5x + num8 * v7x;
                if (num6 < collision_point)
                    collision_point = num6;
            }
        }
    }
    (void)collision_point;
    return result;
}

static int colliding(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                     int32_t hx, int32_t hy, int32_t hw, int32_t hh, int32_t px,
                     int32_t py, int32_t pw, int32_t ph, int *hit)
{
    /* Projectile.Colliding Projectile.cs 12151-12416. ProjectileLoader
     * returns null so vanilla runs. */
    const tr_tick_player_t *owner;
    float mcx;
    float mcy;
    float cx;
    float cy;
    float vx;
    float vy;
    float len;
    float f;
    float pi;
    float num10;
    int32_t lx;
    int32_t ly;
    int32_t lw;
    int32_t lh;
    tr_tick_vec2_t dir;

    *hit = 0;
    if (proj->ai_style == 15) {
        if (proj->ai[0] == 0.0f) {
            /* Projectile.cs 12156-12163. */
            if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "Colliding aiStyle 15 owner=%d Projectile.cs 12158",
                                        (int)proj->owner);
            owner = &sim->players[proj->owner];
            mcx = owner->position.x + (float)(owner->width / 2);
            mcy = owner->position.y + 21.0f
                + (float)tr_mount_player_offset_hitbox(owner);
            closest_in_rect(px, py, pw, ph, mcx, mcy, &cx, &cy);
            vx = cx - mcx;
            vy = (cy - mcy) / 0.8f;
            len = (float)sqrt((double)(vx * vx + vy * vy));
            *hit = (len <= 55.0f) ? 1 : 0;
            return TR_TICK_OK;
        }
        /* ai[0] != 0 falls through to Intersects. Projectile.cs 12415. */
    } else if (proj->type == 973) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->type == 85) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->type == 985) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->ai_style == 190) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->type == 623) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->type == 933) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->type == 919 || proj->type == 932) {
        /* Ethereal lance. Projectile.cs 12276-12287 (critters lane). */
        float num13 = 40.0f;
        if (proj->type == 932)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Colliding type=932 Projectile.cs 12276");
        lw = sim->world.projectile_lance_hitbox_bounds.w;
        lh = sim->world.projectile_lance_hitbox_bounds.h;
        if (lw <= 0)
            lw = 300;
        if (lh <= 0)
            lh = 300;
        lx = tr_f32_to_i32(proj->position.x) - lw / 2;
        ly = tr_f32_to_i32(proj->position.y) - lh / 2;
        sim->world.projectile_lance_hitbox_bounds.x = lx;
        sim->world.projectile_lance_hitbox_bounds.y = ly;
        dir.x = (float)cos((double)proj->rotation);
        dir.y = (float)sin((double)proj->rotation);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        *hit = rect_intersects(lx, ly, lw, lh, px, py, pw, ph)
            && aabb_line_width((float)px, (float)py, (float)pw, (float)ph, cx - dir.x * num13,
                               cy - dir.y * num13, cx + dir.x * num13, cy + dir.y * num13, 8.0f);
        return TR_TICK_OK;
    } else if (proj->type == 923) {
        /* Sun dance ray. Projectile.cs 12289-12307 (critters lane). */
        float num14 = proj->scale * 0.7f;
        static const float k_len[3] = { 510.0f, 660.0f, 800.0f };
        static const float k_wid[3] = { 100.0f, 60.0f, 10.0f };
        int k;
        dir.x = (float)cos((double)proj->rotation);
        dir.y = (float)sin((double)proj->rotation);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        for (k = 0; k < 3; k++) {
            if (aabb_line_width((float)px, (float)py, (float)pw, (float)ph, cx, cy,
                                cx + dir.x * proj->scale * k_len[k],
                                cy + dir.y * proj->scale * k_len[k], num14 * k_wid[k])) {
                *hit = 1;
                return TR_TICK_OK;
            }
        }
        *hit = 0;
        return TR_TICK_OK;
    } else if (proj->type == 687) {
        /* Betsy's breath. Projectile.cs 12517-12533. */
        float num22 = proj->ai[0] / 25.0f, num23 = (proj->ai[0] - 38.0f) / 40.0f;

        if (num22 > 1.0f)
            num22 = 1.0f;
        if (num23 < 0.0f)
            num23 = 0.0f;
        dir.x = (float)cos((double)proj->rotation);
        dir.y = (float)sin((double)proj->rotation);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        *hit = aabb_line_width((float)px, (float)py, (float)pw, (float)ph,
                               cx + dir.x * 400.0f * num23, cy + dir.y * 400.0f * num23,
                               cx + dir.x * 400.0f * num22, cy + dir.y * 400.0f * num22,
                               40.0f * proj->scale);
        return TR_TICK_OK;
    } else if (proj->type == 686) {
        /* Betsy's fireball: only the trail. Projectile.cs 12535-12544. */
        int32_t j;

        for (j = 0; j < 20; j++) {
            tr_tick_vec2_t v;

            if (tr_projectile_old_pos_at(sim, proj, j, &v) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Colliding 686 oldPos[%d] Projectile.cs 12536", (int)j);
            if (v.x == 0.0f && v.y == 0.0f)
                break;
            if (rect_intersects(tr_f32_to_i32(v.x), tr_f32_to_i32(v.y), hw, hh, px, py, pw, ph)) {
                *hit = 1;
                return TR_TICK_OK;
            }
        }
        *hit = 0;
        return TR_TICK_OK;
    } else if (proj->type == 872) {
        /* Everlasting rainbow trail. Projectile.cs 12313-12326 (critters lane). */
        int32_t j;
        for (j = 0; j < 80; j += 2) {
            tr_tick_vec2_t v;
            if (tr_projectile_old_pos_at(sim, proj, j, &v) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Colliding 872 oldPos[%d] Projectile.cs 12317", (int)j);
            if (v.x == 0.0f && v.y == 0.0f)
                continue;
            if (rect_intersects(tr_f32_to_i32(v.x), tr_f32_to_i32(v.y), proj->width,
                                proj->height, px, py, pw, ph)) {
                *hit = 1;
                return TR_TICK_OK;
            }
        }
        *hit = 0;
        return TR_TICK_OK;
    } else if (proj->type == 871) {
        /* HallowBossSplitShotCore bullet storm. Projectile.cs 12329-12341:
         * 6 storms (AI_172_GetPelletStormsCount 32549) of 3 bullets
         * (AI_172_GetPelletStormInfo 32551-32562); the per-bullet progress
         * bonus is 0, so all 3 bullets share the storm progress. */
        int k;
        int l;
        float storm_pi = (float)3.14159265358979323846;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        for (k = 0; k < 6; k++) {
            /* AI_172_GetPelletStormInfo. Projectile.cs 32551-32562. */
            float from = (float)k * 10.0f;
            float to = 90.0f + (float)k * 10.0f;
            float start_angle = (float)k * (storm_pi / 3.0f) - storm_pi / 2.0f
                + (float)k * (storm_pi / 5.0f);
            float angle_per_bullet = storm_pi * 2.0f / 3.0f;
            /* Utils.GetLerpValue(from, to, localAI[0]), clamped. */
            float t = (proj->local_ai[0] - from) / (to - from);
            float progress;
            t = (t < 0.0f) ? 0.0f : t;
            t = (t > 1.0f) ? 1.0f : t;
            progress = t;
            for (l = 0; l < 3; l++) {
                /* IsValid: 0 <= progress <= 1 (Projectile.cs 51-56); the
                 * lerp is already clamped, so this holds. */
                if (progress < 0.0f || progress > 1.0f)
                    continue;
                /* GetBulletHitbox 61: CenteredRectangle(pos, (16, 16)),
                 * pos = Center + UnitX.RotatedBy(angle) * 500 * progress
                 * (GetBulletPosition 60). */
                float ang = start_angle + angle_per_bullet * (float)l;
                float bx = cx + (float)cos((double)ang) * 500.0f * progress;
                float by = cy + (float)sin((double)ang) * 500.0f * progress;
                int32_t bhx = tr_f32_to_i32(bx - 8.0f);
                int32_t bhy = tr_f32_to_i32(by - 8.0f);
                if (rect_intersects(bhx, bhy, 16, 16, px, py, pw, ph)) {
                    *hit = 1;
                    return TR_TICK_OK;
                }
            }
        }
        *hit = 0;
        return TR_TICK_OK;
    } else if (proj->type == 927 || proj->type == 974
               || proj->type == 598 || proj->type == 614 || proj->type == 963
               || proj->type == 758 || proj->type == 636 || proj->type == 607
               || proj->type == 661 || proj->ai_style == 137
               /* 877-879 (jousting lances) take their own branch below first,
                * as in the C# (Projectile.cs 12250 before 12389). */
               || (proj->ai_style == 19 && (proj->type < 877 || proj->type > 879))
               || proj->type == 461 || proj->type == 697 || proj->type == 707
               || (proj_type_ok(proj->type) && tr_proj_sets_is_awhip(proj->type))) {
        /* Special hitboxes not ported for hostile hits (critters lane). */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);
    } else if (proj->type == 877 || proj->type == 878 || proj->type == 879) {
        /* Projectile.cs 12250-12259. */
        pi = (float)3.14159265358979323846;
        f = proj->rotation - pi / 4.0f - pi / 2.0f
            - ((proj->sprite_direction == 1) ? pi : 0.0f);
        num10 = 95.0f;
        lw = sim->world.projectile_lance_hitbox_bounds.w;
        lh = sim->world.projectile_lance_hitbox_bounds.h;
        if (lw <= 0)
            lw = 300;
        if (lh <= 0)
            lh = 300;
        lx = tr_f32_to_i32(proj->position.x) - lw / 2;
        ly = tr_f32_to_i32(proj->position.y) - lh / 2;
        sim->world.projectile_lance_hitbox_bounds.x = lx;
        sim->world.projectile_lance_hitbox_bounds.y = ly;
        sim->world.projectile_lance_hitbox_bounds.w = lw;
        sim->world.projectile_lance_hitbox_bounds.h = lh;
        dir.x = (float)cos((double)f);
        dir.y = (float)sin((double)f);
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        if (rect_intersects(lx, ly, lw, lh, px, py, pw, ph)
            && aabb_line_width((float)px, (float)py, (float)pw, (float)ph, cx, cy,
                               cx + dir.x * num10, cy + dir.y * num10,
                               23.0f * proj->scale)) {
            *hit = 1;
            return TR_TICK_OK;
        }
        *hit = 0;
        return TR_TICK_OK;
    }

    *hit = rect_intersects(hx, hy, hw, hh, px, py, pw, ph);
    if (*hit)
        return TR_TICK_OK;
    if (proj->type == 466 || proj->type == 580 || proj->type == 686) {
        /* Lightning trails. Projectile.cs 12534-12542 (critters lane). */
        int32_t n;
        tr_tick_vec2_t o;
        for (n = 0; tr_projectile_old_pos_at(sim, proj, n, &o) == 0 && (o.x != 0.0f || o.y != 0.0f);
             n++) {
            if (rect_intersects((int32_t)o.x, (int32_t)o.y, hw, hh, px, py, pw, ph)) {
                *hit = 1;
                return TR_TICK_OK;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 464 && proj->ai[1] != 1.0f) {
        /* Ice Mist burst ring. Projectile.cs 12556-12565 (critters lane). */
        float rot = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        float c = (float)cos((double)rot), sn = (float)sin((double)rot);
        float v12x = 0.0f * c - -720.0f * sn, v12y = 0.0f * sn + -720.0f * c;
        float num25 = fmodf(proj->ai[0], 45.0f) / 45.0f;
        float spx = v12x * num25, spy = v12y * num25;
        int k;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        for (k = 0; k < 6; k++) {
            float a27 = (float)k * (3.1415927f * 2.0f) / 6.0f;
            float c2 = (float)cos((double)a27), s2 = (float)sin((double)a27);
            float qx = cx + (spx * c2 - spy * s2), qy = cy + (spx * s2 + spy * c2);
            if (rect_intersects((int32_t)(qx - 15.0f), (int32_t)(qy - 15.0f), 30, 30, px, py, pw,
                                ph)) {
                *hit = 1;
                return TR_TICK_OK;
            }
        }
        return TR_TICK_OK;
    }
    if (proj->type == 756 || proj->type == 961) {
        /* Center to Center + velocity.SafeNormalize(-UnitY) * 200 * scale, width
         * 22 * scale. Projectile.cs 12509-12515 (critters lane). */
        float bcx = proj->position.x + (float)(proj->width / 2);
        float bcy = proj->position.y + (float)(proj->height / 2);
        float sx = proj->velocity.x, sy = proj->velocity.y, ux = 0.0f, uy = -1.0f;
        float slen = (float)sqrt((double)(sx * sx + sy * sy));
        if (!(sx == 0.0f && sy == 0.0f) && sx == sx && sy == sy) {
            float sinv = 1.0f / slen;
            ux = sx * sinv;
            uy = sy * sinv;
        }
        *hit = aabb_line_width((float)px, (float)py, (float)pw, (float)ph, bcx, bcy,
                               bcx + ux * 200.0f * proj->scale, bcy + uy * 200.0f * proj->scale,
                               22.0f * proj->scale);
        return TR_TICK_OK;
    }
    if (proj->type == 461 || proj->type == 642 || proj->type == 632 || proj->type == 455
        || proj->type == 537) {
        /* Laser beams: Center to Center + velocity * localAI[1]. Projectile.cs
         * 12418-12424, 12452-12458, 12468-12474, 12476-12482, 12501-12507
         * (critters lane). */
        float w = proj->type == 642 ? 30.0f : (proj->type == 455 ? 36.0f : 22.0f);
        float bcx = proj->position.x + (float)(proj->width / 2);
        float bcy = proj->position.y + (float)(proj->height / 2);
        *hit = aabb_line_width((float)px, (float)py, (float)pw, (float)ph, bcx, bcy,
                               bcx + proj->velocity.x * proj->local_ai[1],
                               bcy + proj->velocity.y * proj->local_ai[1], w * proj->scale);
        return TR_TICK_OK;
    }
    if (proj->type == 461 || proj->type == 699 || proj->type == 642 || proj->type == 802
        || (proj->type >= 938 && proj->type <= 945) || proj->type == 842 || proj->type == 632
        || proj->type == 455 || proj->type == 611 || proj->type == 684 || proj->type == 537
        || proj->type == 756 || proj->type == 961 || proj->type == 687
        || proj->type == 711 || proj->type == 697
        || proj->type == 707)
        /* Post-Intersects special hitboxes. Projectile.cs 12420-12566. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12420",
                                (int)proj->type);
    return TR_TICK_OK;
}

static int can_parry_against(const tr_tick_player_t *p, int32_t px, int32_t py,
                             int32_t nx, int32_t ny, int32_t nwidth, int32_t nheight,
                             tr_tick_vec2_t nvel)
{
    /* Player.CanParryAgainst Player.cs 25335. Rectangle.Center is integer. */
    int32_t sign;
    int32_t pcx;
    int32_t ecx;

    if (p->shield_parry_time_left <= 0)
        return 0;
    pcx = rect_center_x(px, p->width);
    ecx = rect_center_x(nx, nwidth);
    sign = math_sign_i32(ecx - pcx);
    if (sign != p->direction)
        return 0;
    if (nvel.x == 0.0f && nvel.y == 0.0f)
        return 0;
    (void)py;
    (void)ny;
    (void)nheight;
    return p->immune ? 0 : 1;
}

int tr_projectile_status_player(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                                const tr_tick_projectile_t *proj)
{
    /* Projectile.StatusPlayer Projectile.cs 9978-10144. */
    int32_t roll;
    int rc;

    if (pl->creative_god_mode)
        return TR_TICK_OK;

    if (proj->type == 119)
        return tr_player_add_buff(sim, pl, 324, 240, 1);
    if (proj->type == 359)
        return tr_player_add_buff(sim, pl, 324, 420, 1);
    if (proj->type == 472) /* Projectile.cs 9989-9990. */
        return tr_player_add_buff(sim, pl, 149,
                                  tr_rng_next_range(&sim->main_rand, 30, 150, 9990u), 1);
    if (proj->type == 961)
        return tr_player_add_buff(sim, pl, 47, 20, 1);
    if (proj->type == 572) {
        /* Salamander spit poison. Projectile.cs 10024-10025 (critters lane). */
        if (tr_rng_next_max(&sim->main_rand, 3, 10024u) != 0)
            return tr_player_add_buff(sim, pl, 20,
                                      tr_rng_next_range(&sim->main_rand, 120, 240, 10025u), 1);
        return TR_TICK_OK;
    }
    if (proj->type == 467) {
        /* Projectile.cs 9995-9996 (critters lane). */
        return tr_player_add_buff(sim, pl, 24,
                                  tr_rng_next_range(&sim->main_rand, 30, 150,
                                                    TR_PROJ_STATUS_PLAYER_SITE),
                                  1);
    }
    if (proj->type == 581) {
        /* Projectile.cs 9998-10003. */
        if (tr_npc_expert_mode(sim))
            return tr_player_add_buff(sim, pl, 164,
                                      tr_rng_next_range(&sim->main_rand, 300, 540, 10000u), 1);
        if (tr_rng_next_max(&sim->main_rand, 2, 10001u) == 0)
            return tr_player_add_buff(sim, pl, 164,
                                      tr_rng_next_range(&sim->main_rand, 360, 720, 10002u), 1);
        return TR_TICK_OK;
    }
    if (proj->type == 436) { /* Projectile.cs 10021-10022. */
        if (tr_rng_next_max(&sim->main_rand, 5, 10021u) >= 2)
            return tr_player_add_buff(sim, pl, 31, 300, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 435) { /* Projectile.cs 10024-10025. */
        if (tr_rng_next_max(&sim->main_rand, 3, 10024u) != 0)
            return tr_player_add_buff(sim, pl, 144, 300, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 437) /* Projectile.cs 10030-10031. */
        return tr_player_add_buff(sim, pl, 144,
                                  60 * tr_rng_next_range(&sim->main_rand, 4, 9, 10031u), 1);
    if (proj->type == 348) {
        /* Ice Queen's frost shard. Projectile.cs 10033-10046. */
        int brc = tr_player_add_buff(sim, pl, 46,
                                     tr_rng_next_max(&sim->main_rand, 2, 10034u) == 0 ? 600
                                                                                      : 300,
                                     1);

        if (brc != TR_TICK_OK)
            return brc;
        if (tr_rng_next_max(&sim->main_rand, 3, 10039u) != 0) {
            if (tr_rng_next_max(&sim->main_rand, 16, 10040u) == 0)
                return tr_player_add_buff(sim, pl, 47, 60, 1);
            if (tr_rng_next_max(&sim->main_rand, 12, 10042u) == 0)
                return tr_player_add_buff(sim, pl, 47, 40, 1);
            if (tr_rng_next_max(&sim->main_rand, 8, 10044u) == 0)
                return tr_player_add_buff(sim, pl, 47, 20, 1);
        }
        return TR_TICK_OK;
    }
    if (proj->type == 349) {
        /* Ice Queen's frost wave. Projectile.cs 10049-10054. */
        if (tr_rng_next_max(&sim->main_rand, 3, 10050u) == 0)
            return tr_player_add_buff(sim, pl, 46, 600, 1);
        if (tr_rng_next_max(&sim->main_rand, 2, 10052u) == 0)
            return tr_player_add_buff(sim, pl, 46, 300, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 687) /* Betsy's breath. Projectile.cs 10005-10006. */
        return tr_player_add_buff(sim, pl, 24,
                                  60 * tr_rng_next_range(&sim->main_rand, 7, 11, 10006u), 1);
    if (proj->type == 682) /* Lightning bug zap. Projectile.cs 10027-10028. */
        return tr_player_add_buff(sim, pl, 196, 300, 1);
    if (proj->type >= 399 && proj->type <= 402 && !proj->hostile) /* Projectile.cs 10056-10057. */
        return tr_player_add_buff(sim, pl, 24,
                                  60 * tr_rng_next_range(&sim->main_rand, 3, 7, 10057u), 1);
    if (proj->type == 55 || proj->type == 719) {
        /* Stinger poison. Projectile.cs 10059-10064 (critters lane). */
        if (tr_rng_next_max(&sim->main_rand, 3, 10060u) == 0)
            return tr_player_add_buff(sim, pl, 20, 600, 1);
        if (tr_npc_expert_mode(sim)) /* Projectile.cs 10062-10063. */
            return tr_player_add_buff(sim, pl, 20,
                                      tr_rng_next_range(&sim->main_rand, 60, 300, 10063u), 1);
        return TR_TICK_OK;
    }
    if (proj->type == 44) {
        roll = tr_rng_next_max(&sim->main_rand, 3, TR_PROJ_STATUS_PLAYER_SITE);
        if (roll == 0)
            return tr_player_add_buff(sim, pl, 22, 900, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 293) /* Projectile.cs 10069-10070. */
        return tr_player_add_buff(sim, pl, 80,
                                  60 * tr_rng_next_range(&sim->main_rand, 2, 7, 10070u), 1);
    if (proj->type == 299) /* Projectile.cs 10072-10073. */
        return tr_player_add_buff(sim, pl, 23, 240, 1);
    if (proj->type == 82) {
        roll = tr_rng_next_max(&sim->main_rand, 3, TR_PROJ_STATUS_PLAYER_SITE);
        if (roll == 0)
            return tr_player_add_buff(sim, pl, 24, 420, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 258) {
        /* Golem fireball. Projectile.cs 10008-10009 (critters lane). */
        if (tr_rng_next_max(&sim->main_rand, 2, 10008u) == 0)
            return tr_player_add_buff(sim, pl,
                                      24, 60 * tr_rng_next_range(&sim->main_rand, 5, 8, 10009u), 1);
        return TR_TICK_OK;
    }
    if (proj->type == 276) {
        /* Poison seed. Projectile.cs 10014-10019 (critters lane). */
        if (tr_npc_expert_mode(sim))
            return tr_player_add_buff(sim, pl, 20,
                                      tr_rng_next_range(&sim->main_rand, 120, 540, 10016u), 1);
        if (tr_rng_next_max(&sim->main_rand, 2, 10017u) == 0)
            return tr_player_add_buff(sim, pl, 20,
                                      tr_rng_next_range(&sim->main_rand, 180, 420, 10018u), 1);
        return TR_TICK_OK;
    }
    if (proj->type == 288) /* Ichor. Projectile.cs 10093-10095 (critters lane). */
        return tr_player_add_buff(sim, pl, 69, 900, 1);
    if (proj->type == 96 || proj->type == 101) {
        if (tr_rng_next_max(&sim->main_rand, 6, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 39, 180, 1);
        if (tr_rng_next_max(&sim->main_rand, 4, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 39, 180, 1);
        if (tr_rng_next_max(&sim->main_rand, 2, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 39, 120, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 128) {
        if (tr_rng_next_max(&sim->main_rand, 3, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 44, 360, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 177) {
        rc = tr_player_add_buff(sim, pl, 46, 1500, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (!pl->frozen
            && tr_rng_next_max(&sim->main_rand, 10, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 47,
                                      tr_rng_next_range(&sim->main_rand, 30, 120,
                                                        TR_PROJ_STATUS_PLAYER_SITE),
                                      1);
        return TR_TICK_OK;
    }
    if (proj->type == 174) {
        /* Projectile.cs 10115-10121. */
        rc = tr_player_add_buff(sim, pl, 46, 1200, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (!pl->frozen
            && tr_rng_next_max(&sim->main_rand, 20, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 47, 90, 1);
        if (!pl->frozen && tr_npc_expert_mode(sim)
            && tr_rng_next_max(&sim->main_rand, 20, 10119u) == 0) /* Projectile.cs 10118-10119. */
            return tr_player_add_buff(sim, pl, 47, 60, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 257) {
        /* Projectile.cs 10123-10127. */
        rc = tr_player_add_buff(sim, pl, 46, 2700, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (!pl->frozen
            && tr_rng_next_max(&sim->main_rand, 5, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 47, 60, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 176) {
        /* Projectile.cs 10138-10143. */
        if (tr_rng_next_max(&sim->main_rand, 4, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 20, 1200, 1);
        if (tr_rng_next_max(&sim->main_rand, 2, TR_PROJ_STATUS_PLAYER_SITE) == 0)
            return tr_player_add_buff(sim, pl, 20, 300, 1);
        return TR_TICK_OK;
    }
    if (proj->type == 98) /* PoisonDartTrap. Projectile.cs 10103-10104. */
        return tr_player_add_buff(sim, pl, 20, 600, 1);
    if (proj->type == 285 && !proj->hostile) /* Projectile.cs 10078-10083. */
        return tr_player_add_buff(sim, pl, 31,
                                  tr_rng_next_max(&sim->main_rand, 3, 10079u) == 0 ? 180 : 60, 1);
    if (proj->type == 253 && !proj->hostile) /* Projectile.cs 10096-10097. */
        return tr_player_add_buff(sim, pl, 324, 600, 1);
    if (proj->type == 291 || proj->type == 292) /* Projectile.cs 10100-10101. */
        return tr_player_add_buff(sim, pl, 24,
                                  60 * tr_rng_next_range(&sim->main_rand, 8, 16, 10101u), 1);
    if (proj->type == 184) /* Projectile.cs 10106-10107. */
        return tr_player_add_buff(sim, pl, 20, 900, 1);
    if (proj->type == 980) /* Projectile.cs 10109-10110. */
        return tr_player_add_buff(sim, pl, 70, 300, 1);
    if (proj->type == 290) /* Projectile.cs 10112-10113. */
        return tr_player_add_buff(sim, pl, 32,
                                  60 * tr_rng_next_range(&sim->main_rand, 5, 16, 10113u), 1);
    return TR_TICK_OK;
}

int tr_projectile_find_oldest(const tr_tick_sim_t *sim)
{
    /* Projectile.FindOldestProjectile. Projectile.cs 9126-9137. */
    int32_t result;
    int32_t num;
    int32_t i;
    int32_t n;

    result = 1000;
    num = 9999999;
    if (!sim)
        return result;
    n = TR_PROJ_POOL;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->net_important && p->time_left < num) {
            result = i;
            num = p->time_left;
        }
    }
    return result;
}

int tr_projectile_damage_hostile_player(tr_tick_sim_t *sim,
                                        tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t my_player;
    int32_t owner;
    int32_t num49;
    int32_t num50;
    int32_t num51;
    int32_t num54;
    int32_t px;
    int32_t py;
    int32_t hit_x;
    int32_t hit_y;
    int32_t hit_w;
    int32_t hit_h;
    int32_t phx;
    int32_t phy;
    int flag28;
    int dodgeable;
    int hit;
    int player_index;
    double hurt;
    int rc;
    float luck;

    /* Projectile.Damage hostile player arm. Projectile.cs 11767-11874. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "Damage hostile has no sim");
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!proj->hostile)
        return TR_TICK_OK;
    my_player = sim->world.my_player;
    if (my_player >= 255)
        return TR_TICK_OK;
    if (proj->damage <= 0)
        return TR_TICK_OK;

    num49 = -1;
    switch (proj->type) {
    case 452:
    case 454:
    case 455:
    case 462:
    case 871:
    case 872:
    case 873:
    case 874:
    case 919:
    case 923:
    case 924:
        num49 = 1;
        break;
    default:
        break;
    }

    if (my_player < 0 || my_player >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Damage hostile myPlayer=%d Projectile.cs 11793",
                                (int)my_player);
    pl = &sim->players[my_player];
    flag28 = 0;
    if (pl->active && !pl->dead && (!pl->immune || num49 != -1))
        flag28 = 1;
    if (flag28 && proj->type == 281)
        flag28 = (proj->ai[1] - 1.0f == (float)my_player) ? 1 : 0;
    if (sim->world.get_good_world && proj->type == 281)
        flag28 = 1;

    rc = damage_get_hitbox(sim, proj, &hit_x, &hit_y, &hit_w, &hit_h);
    if (rc != TR_TICK_OK)
        return rc;

    px = tr_f32_to_i32(pl->position.x);
    py = tr_f32_to_i32(pl->position.y);
    if (!flag28)
        return TR_TICK_OK;
    rc = colliding(sim, proj, hit_x, hit_y, hit_w, hit_h, px, py, pl->width,
                   pl->height, &hit);
    if (rc != TR_TICK_OK)
        return rc;
    if (!hit)
        return TR_TICK_OK;

    /* CombinedHooks.CanBeHitByProjectile: no mods, always true.
     * Projectile.cs 11804. */

    num50 = 1;
    if (pl->position.x + (float)(pl->width / 2)
        < proj->position.x + (float)(proj->width / 2))
        num50 = -1;

    phx = tr_f32_to_i32(proj->position.x);
    phy = tr_f32_to_i32(proj->position.y);
    if (!can_parry_against(pl, px, py, phx, phy, proj->width, proj->height,
                           proj->velocity)) {
        owner = proj->owner;
        if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "Damage hostile owner=%d Projectile.cs 11810",
                                    (int)owner);
        luck = 0.0f - sim->players[owner].luck;
        num51 = tr_main_damage_var(sim, (float)proj->damage, luck,
                                   TR_PROJ_DAMAGE_VAR_SITE);

        /* CombinedHooks.ModifyHitByProjectile (banner, resistCold,
         * EnemyDamageMultiplier) runs inside Player.Hurt; see
         * tr_player_hurt_from_projectile in player/hurt.c. */

        /* Projectile.cs 11834 doubles, then CombinedHooks.ModifyHitByProjectile
         * multiplies SourceDamage by GameModeInfo.EnemyDamageMultiplier
         * (CombinedHooks.cs 184-193). Since strip 0081 the oracle has the
         * real GameModeData: 1 in classic. Expert and master scale a float
         * modifier inside Hurt and stay closed (critters lane). */
        num54 = num51 * 2;
        /* The SourceDamage multiply (and its fail-closed stop for expert,
         * master and getGoodWorld) lives in tr_player_hurt_from_projectile. */

        if (proj->type == 961) {
            if (proj->penetrate == 1) {
                proj->damage = 0;
                proj->penetrate = -1;
            } else {
                proj->damage = (int32_t)((double)proj->damage * 0.7);
            }
        }

        dodgeable = 1;
        if (((proj->type >= 871 && proj->type <= 874) || proj->type == 919
             || proj->type == 923 || proj->type == 924)
            && proj->damage == 9999)
            dodgeable = 0;

        player_index = -1;
        if (proj_type_ok(proj->type) && tr_proj_sets_is_agravestone(proj->type))
            player_index = (int32_t)proj->ai[0];
        tr_player_hurt_set_death_player(player_index);

        rc = tr_player_hurt_from_projectile(sim, pl, proj, num54, num50,
                                            num49, dodgeable, &hurt);
        if (rc != TR_TICK_OK)
            return rc;
        if (hurt > 0.0 && !pl->dead) {
            rc = tr_projectile_status_player(sim, pl, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->trap) {
            pl->trap_debuff_source = 1;
            if (pl->dead)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented trap AchievementsHelper Projectile.cs 11857");
        }
    }

    if (proj->type == 435 || proj->type == 682)
        proj->penetrate--;
    if (proj->type == 436)
        proj->penetrate--;
    if (proj->type == 681)
        proj->time_left = 0; /* Projectile.cs 11869. */
    if (proj->type == 437)
        proj->penetrate--;
    return TR_TICK_OK;
}
