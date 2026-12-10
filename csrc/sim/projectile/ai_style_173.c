/* Exact port of Projectile.VanillaAI aiStyle 173 (HallowBossRainbowTrail).
 * Oracle: Projectile.cs 28752-28755 dispatch and AI_173_HallowBossRainbowTrail
 * at 32394-32404. Census ai_styles.json projectile style=173 type 872
 * EverlastingRainbow. Unknown types fail closed. No Main.rand draws. Dust,
 * light, and sound are absent from this body; presentation paths stay skipped
 * under Main.dedServ. Kill visuals are empty for type 872.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <stddef.h>

static const int32_t k_style173_types[] = { 872 };

int tr_projectile_style173_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style173_types) / sizeof(k_style173_types[0]); i++) {
        if (k_style173_types[i] == type)
            return 1;
    }
    return 0;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float get_lerp_value(float from, float to, float t)
{
    /* Utils.GetLerpValue clamped: true. Utils.cs 198-218. */
    if (from < to) {
        if (t < from)
            return 0.0f;
        if (t > to)
            return 1.0f;
    } else {
        if (t < to)
            return 1.0f;
        if (t > from)
            return 0.0f;
    }
    return (t - from) / (to - from);
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 32397 and 32403. */
    return (float)3.14159265358979323846;
}

int tr_projectile_ai_style_173(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float opacity;
    float num;
    float num2;
    float c;
    float s;
    float vx;
    float vy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 173 has no sim");
    if (!tr_projectile_style173_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_173 type=%d Projectile.cs 32394",
                                (int)proj->type);
    }

    /* Projectile.cs 32396. timeLeft is int; GetLerpValue takes float. */
    opacity = get_lerp_value(0.0f, 60.0f, (float)proj->time_left)
        * get_lerp_value(660.0f, 600.0f, (float)proj->time_left);
    set_opacity(proj, opacity);

    /* Projectile.cs 32397-32398. (float)Math.PI / 360f and 30f. */
    num = k_pi() / 360.0f;
    num2 = 30.0f;
    /* Projectile.cs 32399. velocity.RotatedBy(ai[0]). Utils.cs 966-974. */
    c = (float)cos((double)proj->ai[0]);
    s = (float)sin((double)proj->ai[0]);
    vx = proj->velocity.x;
    vy = proj->velocity.y;
    proj->velocity.x = 0.0f + (vx * c - vy * s);
    proj->velocity.y = 0.0f + (vx * s + vy * c);
    if (proj->ai[0] < num)
        proj->ai[0] += num / num2;

    /* Projectile.cs 32403. ToRotation + (float)Math.PI / 2f. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + k_pi() / 2.0f;
    return TR_TICK_OK;
}
