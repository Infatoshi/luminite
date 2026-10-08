/* Exact port of Projectile.VanillaAI aiStyle 187 (ShadowHand).
 * Oracle: Projectile.cs 28794-28796 dispatch and AI_187_ShadowHand at
 * 29907-29984, AI_187_ShadowHand_GetVariation at 29986-30022. Census
 * ai_styles.json projectile style=187 types 964 (friendly Insanity Shadow)
 * and 965 (hostile). Unknown types fail closed.
 *
 * PlayTrackedSound / GetActiveSound are presentation. The TML PlaySound
 * stub returns SlotId.Invalid and GetActiveSound is null under Main.dedServ,
 * so localAI[1] is always SlotId.Invalid.ToFloat(). No Main.rand in this
 * body. Dust and light are absent. Kill visuals are empty for 964/965.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>
#include <stdint.h>

static const int32_t k_style187_types[] = { 964, 965 };

/* (float)Math.PI and TwoPi. MathHelper.cs 45, 60. */
static const float k_pi = 3.14159274f;
static const float k_two_pi = 6.28318548f;

int tr_projectile_style187_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style187_types) / sizeof(k_style187_types[0]); i++) {
        if (k_style187_types[i] == type)
            return 1;
    }
    return 0;
}

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60. */
    conv.u = 65535u;
    return conv.f;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static void to_rotation_vector2(float ang, float *ox, float *oy)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    *ox = (float)cos((double)ang);
    *oy = (float)sin((double)ang);
}

static void vec_rotated_by(float x, float y, double radians, float *ox, float *oy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c;
    float s;

    c = (float)cos(radians);
    s = (float)sin(radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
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

static float remap(float from_value, float from_min, float from_max,
                   float to_min, float to_max)
{
    /* Utils.Remap clamped default true. Utils.cs 224. */
    float t;

    t = get_lerp_value(from_min, from_max, from_value);
    return to_min + (to_max - to_min) * t;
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

static void set_center(tr_tick_projectile_t *proj, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
}

static void get_variation(float ai0, int *variation, float *fake_counter,
                          float *counter_max)
{
    /* AI_187_ShadowHand_GetVariation. Projectile.cs 29986-30022.
     * Variation 2 does not return; variation 3 is still tested against the
     * already-shifted fakeCounter. */
    float num;
    float num2;

    *fake_counter = ai0;
    *variation = 0;
    num = 0.0f;
    num2 = (*counter_max = 180.0f);
    if (*fake_counter >= num && *fake_counter < num2) {
        *variation = 0;
        *counter_max = num2;
        return;
    }

    num = num2;
    num2 += 120.0f;
    if (*fake_counter >= num && *fake_counter < num2) {
        *variation = 1;
        *fake_counter -= num;
        *counter_max = num2 - num;
        return;
    }

    num = num2;
    num2 += 90.0f;
    if (*fake_counter >= num && *fake_counter < num2) {
        *variation = 2;
        *fake_counter -= num;
        *counter_max = num2 - num;
    }

    num = num2;
    num2 += 90.0f;
    if (*fake_counter >= num && *fake_counter < num2) {
        *variation = 3;
        *fake_counter -= num;
        *counter_max = num2 - num;
    }
}

static void face_velocity(tr_tick_projectile_t *proj)
{
    /* Projectile.cs 29939 / 29947 / 29968 / 29977. */
    int32_t d;

    d = (proj->velocity.x > 0.0f) ? 1 : -1;
    proj->sprite_direction = d;
    proj->direction = d;
}

static void rotation_from_velocity(tr_tick_projectile_t *proj)
{
    /* Projectile.cs 29940-29942 / 29969-29971 / 29978-29980. */
    proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y);
    if (proj->sprite_direction == -1)
        proj->rotation += k_pi;
}

int tr_projectile_ai_style_187(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int variation;
    float fake_counter;
    float counter_max;
    float from_value;
    float num;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 187 has no sim");
    if (!tr_projectile_style187_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_187 type=%d Projectile.cs 29907",
                                (int)proj->type);
    }

    get_variation(proj->ai[0], &variation, &fake_counter, &counter_max);
    from_value = fake_counter / counter_max;

    /* Projectile.cs 29911-29918. PlayTrackedSound returns SlotId.Invalid
     * (TML stub). GetActiveSound is null under Main.dedServ. */
    if (fake_counter == 0.0f)
        proj->local_ai[1] = slot_id_invalid_float();
    proj->local_ai[1] = slot_id_invalid_float();

    /* Projectile.cs 29920-29930. */
    num = counter_max - 15.0f;
    if (fake_counter > num) {
        proj->alpha += 25;
        if (proj->alpha > 255)
            proj->alpha = 255;
    } else {
        proj->alpha -= 25;
        if (proj->alpha < 50)
            proj->alpha = 50;
    }

    /* Projectile.cs 29932-29935. */
    if (fake_counter >= counter_max - 1.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    if (variation == 0) {
        /* Projectile.cs 29937-29943. Drift. */
        proj->velocity.x *= 0.98f;
        proj->velocity.y *= 0.98f;
        face_velocity(proj);
        rotation_from_velocity(proj);
    }

    if (variation == 1) {
        float num2;
        float rx;
        float ry;
        float vx;
        float vy;
        float num3;
        float num4;
        float num5;

        /* Projectile.cs 29945-29959. Pivot about a point 70px along rotation. */
        num2 = 70.0f;
        face_velocity(proj);
        if (vec2_len(proj->velocity.x, proj->velocity.y) > 0.1f) {
            proj->velocity.x *= 0.95f;
            proj->velocity.y *= 0.95f;
        }
        num2 *= (float)proj->direction;
        to_rotation_vector2(proj->rotation, &rx, &ry);
        vx = center_x(proj) - rx * num2;
        vy = center_y(proj) - ry * num2;
        num3 = remap(from_value, 0.3f, 0.5f, 0.0f, 1.0f)
            * remap(from_value, 0.45f, 0.5f, 1.0f, 0.0f);
        num4 = remap(from_value, 0.5f, 0.55f, 0.0f, 1.0f)
            * remap(from_value, 0.5f, 1.0f, 1.0f, 0.0f);
        num5 = num3 * k_pi * 1.0f / 60.0f;
        num5 += num4 * (-k_pi) * 8.0f / 60.0f;
        proj->rotation += num5 * (float)(-proj->direction);
        proj->rotation = wrap_angle(proj->rotation);
        to_rotation_vector2(proj->rotation, &rx, &ry);
        set_center(proj, vx + rx * num2, vy + ry * num2);
    }

    if (variation == 2) {
        float f;
        float num6;
        float num7;
        float num8;
        float rx;
        float ry;

        /* Projectile.cs 29962-29971. Speed from ai[1] heading. */
        f = proj->ai[1];
        num6 = remap(from_value, 0.0f, 0.4f, 1.0f, 0.0f);
        num7 = remap(from_value, 0.3f, 0.4f, 0.0f, 1.0f)
            * remap(from_value, 0.4f, 1.0f, 1.0f, 0.0f);
        num8 = num6 * 2.0f + num7 * 8.0f + 0.01f;
        to_rotation_vector2(f, &rx, &ry);
        proj->velocity.x = rx * num8;
        proj->velocity.y = ry * num8;
        face_velocity(proj);
        rotation_from_velocity(proj);
    }

    if (variation == 3) {
        float num9;
        float nx;
        float ny;

        /* Projectile.cs 29974-29980. Spiral by ai[1]. */
        num9 = proj->ai[1];
        vec_rotated_by(proj->velocity.x, proj->velocity.y, (double)num9, &nx, &ny);
        proj->velocity.x = nx;
        proj->velocity.y = ny;
        face_velocity(proj);
        rotation_from_velocity(proj);
    }

    /* Projectile.cs 29983. */
    proj->ai[0] += 1.0f;
    return TR_TICK_OK;
}
