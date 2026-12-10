/* Exact port of Projectile.VanillaAI aiStyle 116 (Solar Eruption pillar
 * 607). Oracle: Projectile.cs 26742-26766. Unknown types fail closed. */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

#define PI_F_116 3.14159274f

int tr_projectile_style116_supported_type(int32_t type)
{
    return type == 607;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. MathHelper.cs 120-133. */
    if (angle > PI_F_116)
        return angle - PI_F_116 * 2.0f;
    if (angle < -PI_F_116)
        return angle + PI_F_116 * 2.0f;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159; equal angles return cur unwrapped. */
    float angle, n;

    if (target < cur) {
        n = target + PI_F_116 * 2.0f;
        angle = (n - cur > cur - target) ? cur + (target - cur) * amount
                                         : cur + (n - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        n = target - PI_F_116 * 2.0f;
        angle = (target - cur > cur - n) ? cur + (n - cur) * amount
                                         : cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

int tr_projectile_ai_style_116(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_tick_player_t *pl;
    float angle, vx, vy;

    if (!tr_projectile_style116_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=116 type=%d Projectile.cs 26742",
                                (int)proj->type);
    if (proj->local_ai[0] == 0.0f) {
        proj->rotation = proj->ai[1];
        proj->local_ai[0] = 1.0f;
    }
    pl = &sim->players[proj->owner];
    if (pl->set_solar)
        proj->time_left = 2;
    angle = (float)pl->misc_counter / 300.0f * (PI_F_116 * 4.0f) + proj->ai[1];
    angle = wrap_angle(angle);
    proj->rotation = angle_lerp(proj->rotation, angle, 0.05f);
    proj->alpha -= 15;
    if (proj->alpha < 0)
        proj->alpha = 0;
    /* velocity = rotation.ToRotationVector2() * 100 - player.velocity. */
    vx = (float)cos((double)proj->rotation) * 100.0f - pl->velocity.x;
    vy = (float)sin((double)proj->rotation) * 100.0f - pl->velocity.y;
    proj->velocity.x = vx;
    proj->velocity.y = vy;
    /* base.Center = player.Center - velocity. */
    proj->position.x = pl->position.x + (float)(pl->width / 2) - vx
        - (float)(proj->width / 2);
    proj->position.y = pl->position.y + (float)(pl->height / 2) - vy
        - (float)(proj->height / 2);
    return TR_TICK_OK;
}
