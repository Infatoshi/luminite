/* Exact port of Projectile.VanillaAI aiStyle 159 (PaperPlane).
 * Oracle: Projectile.cs 28711-28712 dispatch and AI_159_PaperAirplanes at
 * 34651-34704. Census ai_styles.json projectile style=159 types 761, 762.
 * Unknown types fail closed. Main.rand.Next sites: 34657, 34672, 34697.
 * SoundEngine in Kill is skipped under Main.dedServ. No dust or light in
 * this body. Kill item drop for 761/762 lives in projectile_update.c.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style159_types[] = { 761, 762 };

int tr_projectile_style159_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style159_types) / sizeof(k_style159_types[0]); i++) {
        if (k_style159_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 34666 and 34677. */
    return (float)3.14159265358979323846;
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Vector2.cs. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    float len;
    tr_tick_vec2_t n;

    if ((v.x == 0.0f && v.y == 0.0f) || v.x != v.x || v.y != v.y)
        return def;
    len = vec_len(v);
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    n.x = v.x * (1.0f / len);
    n.y = v.y * (1.0f / len);
    return n;
}

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static float math_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int32_t math_sign_f32(float v)
{
    /* Math.Sign(float). */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

int tr_projectile_ai_style_159(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float wind;
    float y;
    float frac;
    float speed;
    float num3;
    double rem;
    int flag;
    int num;
    int num2;
    int rc;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t v;
    tr_tick_vec2_t unit_y;
    tr_tick_vec2_t nrm;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 159 has no sim");
    if (!tr_projectile_style159_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_159 type=%d Projectile.cs 34651",
                                (int)proj->type);
    }

    /* Projectile.cs 34653-34659. */
    if (proj->ai[1] == 0.0f) {
        proj->direction = (proj->velocity.x > 0.0f) ? 1 : (-1);
        proj->rotation = to_rotation(proj->velocity);
        proj->ai[1] = 1.0f;
        proj->ai[0] = -(float)tr_rng_next_range(&sim->main_rand, 30, 80, 34657u);
        proj->net_update = 1;
    }

    /* Projectile.cs 34661-34662. Kill does not return from this method. */
    if (proj->wet && proj->owner == sim->world.my_player) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 34664-34668. UnitX * direction is discarded. */
    proj->ai[0] += 1.0f;
    vector = to_rotation_vector2(proj->rotation);
    vector.x *= 8.0f;
    vector.y *= 8.0f;
    wind = sim->world.wind_speed_current;
    rem = fmod(sim->world.time_for_visual_effects, 90.0);
    frac = (float)(rem / 90.0);
    y = (float)sin((double)(k_pi() * 2.0f * frac))
        * (float)proj->direction * wind;
    v.x = vector.x + wind;
    v.y = vector.y + y;

    /* Projectile.cs 34669-34674. */
    flag = (proj->direction == math_sign_f32(wind) && vec_len(proj->velocity) > 3.0f);
    num = (proj->ai[0] >= 20.0f && proj->ai[0] <= 69.0f);
    if (proj->ai[0] == 70.0f)
        proj->ai[0] = -(float)tr_rng_next_range(&sim->main_rand, 120, 600, 34672u);

    /* Projectile.cs 34675-34678. RotatedBy uses Math.Cos/Sin; libm is not
     * bit-identical to the oracle, so this branch stays fail-closed. */
    num2 = num && flag;
    if (num2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_159 wind-turn RotatedBy Projectile.cs 34676");
    }

    /* Projectile.cs 34680. SafeNormalize(UnitY) * velocity.Length(). */
    unit_y.x = 0.0f;
    unit_y.y = 1.0f;
    speed = vec_len(proj->velocity);
    nrm = vec_safe_normalize(v, unit_y);
    proj->velocity.x = nrm.x * speed;
    proj->velocity.y = nrm.y * speed;

    /* Projectile.cs 34681-34700. */
    if (!num2) {
        num3 = math_lerp(0.15f, 0.05f, fabsf(wind));
        if (proj->time_left % 40 < 20)
            proj->velocity.y -= num3;
        else
            proj->velocity.y += num3;

        if (proj->velocity.y < -2.0f)
            proj->velocity.y = -2.0f;
        if (proj->velocity.y > 2.0f)
            proj->velocity.y = 2.0f;

        proj->velocity.x = math_clamp(proj->velocity.x + wind * 0.006f,
                                      -6.0f, 6.0f);
        if (proj->velocity.x * proj->old_velocity.x < 0.0f) {
            proj->direction *= -1;
            proj->ai[0] = -(float)tr_rng_next_range(&sim->main_rand, 120, 300,
                                                    34697u);
            proj->net_update = 1;
        }
    }

    /* Projectile.cs 34702-34703. */
    proj->rotation = to_rotation(proj->velocity);
    proj->sprite_direction = proj->direction;
    return TR_TICK_OK;
}
