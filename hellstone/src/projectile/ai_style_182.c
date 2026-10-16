/* Exact port of Projectile.VanillaAI aiStyle 182 (Zenith / FinalFractal).
 * Oracle: Projectile.cs 28779-28782 dispatch and AI_182_FinalFractal at
 * 30444-30507. Census ai_styles.json projectile style=182 type 933.
 * Unknown types fail closed. SoundEngine.PlaySound is a no-op under the
 * headless oracle (SoundEngine.TML.cs 36-38). Lighting.AddLight is
 * presentation. Dust.NewDustPerfect screen-culls before NewDust RNG;
 * argument and post-call Main.rand draws still run, and writes land on
 * Main.dust[6000]. FinalFractalHelper.GetRandomProfileIndex is spawn-time
 * (Player.cs 40548), not this AI; ai[1] is the already-chosen sword id.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style182_types[] = { 933 };

int tr_projectile_style182_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style182_types) / sizeof(k_style182_types[0]); i++) {
        if (k_style182_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 30464. */
    return (float)3.14159265358979323846;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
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

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs. */
    return a + (b - a) * t;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. FNA MathHelper.cs. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *p)
{
    tr_tick_vec2_t c;
    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + (float)(p->height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter is
     * 0 without a mount or stool. */
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static tr_tick_vec2_t to_rot_vec2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Vector2.ToRotation. Utils.cs 963. Atan2(Y, X). */
    return (float)atan2((double)v.y, (double)v.x);
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Vector2.cs. */
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static float fractal_trail_width(int32_t sword_id)
{
    /* FinalFractalHelper.GetFinalFractalProfile. FinalFractalHelper.cs 61-84,
     * 115-120. trailWidth = fullBladeLength / 2f. Color is lighting-only
     * after a culled NewDust. */
    switch (sword_id) {
    case 65:
    case 1123:
    case 46:
    case 989:
        return 24.0f;
    case 121:
    case 1826:
    case 3063:
        return 38.0f;
    case 190:
    case 368:
    case 674:
    case 273:
    case 675:
    case 2880:
    case 3065:
    case 757:
    case 155:
    case 795:
        return 35.0f;
    case 3018:
        return 40.0f;
    case 4144:
    case 3507:
        return 22.5f;
    case 4956:
        return 43.0f;
    default:
        return 25.0f;
    }
}

static void fractal_trail_color(int32_t sword_id, uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* FinalFractalHelper._fractalProfiles trailColor. FinalFractalHelper.cs
     * 61-84 (OurFavoriteColor Main.cs 663); default Color.White. */
    static const int32_t k_ids[22] = { 65, 1123, 46, 121, 190, 368, 674, 273, 675, 2880, 989,
                                       1826, 3063, 3065, 757, 155, 795, 3018, 4144, 3507,
                                       4956, -1 };
    static const uint8_t k_rgb[22][3] = {
        { 236, 62, 192 }, { 255, 231, 69 }, { 122, 66, 191 }, { 254, 158, 35 },
        { 107, 203, 0 }, { 236, 200, 19 }, { 236, 200, 19 }, { 179, 54, 201 },
        { 179, 54, 201 }, { 84, 234, 245 }, { 91, 158, 232 }, { 252, 95, 4 },
        { 254, 194, 250 }, { 237, 63, 133 }, { 80, 222, 122 }, { 56, 78, 210 },
        { 237, 28, 36 }, { 143, 215, 29 }, { 178, 255, 180 }, { 235, 166, 135 },
        { 178, 255, 180 }, { 255, 255, 255 }
    };
    int k;

    for (k = 0; k < 21 && k_ids[k] != sword_id; k++)
        ;
    *r = k_rgb[k][0];
    *g = k_rgb[k][1];
    *b = k_rgb[k][2];
}

static uint8_t lerp_u8(uint8_t a, uint8_t b, float t)
{
    /* Color.Lerp channel. FNA Color.cs 1716-1724 (t in [0, 0.3]). */
    int32_t v = tr_f32_to_i32((float)a + ((float)b - (float)a) * t);

    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static int strip_dust(tr_tick_sim_t *sim, tr_tick_vec2_t center, float rotation, int32_t sword)
{
    tr_tick_vec2_t add;
    int32_t n;
    int32_t i;
    int rc;
    uint8_t tr, tg, tb;

    /* FinalFractalHelper.StripDust. FinalFractalHelper.cs 34-45. */
    if (tr_rng_next_max(&sim->main_rand, 9, 36u) != 0)
        return TR_TICK_OK;
    fractal_trail_color(sword, &tr, &tg, &tb);
    n = tr_rng_next_range(&sim->main_rand, 1, 4, 37u);
    for (i = 0; i < n; i++) {
        float t = rng_next_float(sim, 39u) * 0.3f;
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, center.x, center.y, 0, 0, 278, 0.0f, 0.0f, 100,
                             lerp_u8(tr, 255, t), lerp_u8(tg, 255, t), lerp_u8(tb, 255, t),
                             255, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", center.x, center.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.4f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f + rng_next_float(sim, 41u) * 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        add = to_rot_vec2(rotation);
        {
            float mag = 3.0f + rng_next_float(sim, 43u) * 4.0f;

            rc = tr_npc_dust_add_velocity(sim, ds, add.x * mag, add.y * mag);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_182(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t vector4;
    tr_tick_vec2_t center;
    float lerp_value;
    float num;
    float lerp_value2;
    float num2;
    float num3;
    float num4;
    float num5;
    float num6;
    float num7;
    float num8;
    float num9;
    float num10;
    float pi;
    int dir;
    int32_t num11;
    int32_t i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 182 has no sim");
    if (!tr_projectile_style182_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_182 type=%d Projectile.cs 30444",
                                (int)proj->type);
    }

    /* Projectile.cs 30446-30448. PlaySound is a no-op. */
    if (proj->type == 933 && proj->local_ai[1] == 0.0f)
        proj->local_ai[1] = 1.0f;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_182 owner=%d Projectile.cs 30451",
                                (int)owner);
    }
    pl = &sim->players[owner];
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_182 stool MountedCenter Projectile.cs 30452");
    }

    mounted = mounted_center(pl);
    lerp_value = get_lerp_value(900.0f, 0.0f, vec_len(proj->velocity) * 2.0f);
    num = math_lerp(0.7f, 2.0f, lerp_value);
    proj->local_ai[0] += num;
    if (proj->local_ai[0] >= 120.0f)
        return tr_projectile_kill(sim, proj);

    pi = k_pi();
    lerp_value2 = get_lerp_value(0.0f, 1.0f, proj->local_ai[0] / 60.0f);
    num2 = proj->local_ai[0] / 60.0f;
    num3 = proj->ai[0];
    num4 = to_rotation(proj->velocity);
    num5 = pi;
    dir = (proj->velocity.x > 0.0f) ? 1 : -1;
    num6 = (float)dir;
    num7 = num5 + num6 * lerp_value2 * (pi * 2.0f);
    num8 = vec_len(proj->velocity)
        + get_lerp_value(0.5f, 1.0f, lerp_value2) * 40.0f;
    num9 = 60.0f;
    if (num8 < num9)
        num8 = num9;

    vector.x = mounted.x + proj->velocity.x;
    vector.y = mounted.y + proj->velocity.y;
    spinning = to_rot_vec2(num7);
    spinning.x *= num8;
    spinning.y *= num3 * math_lerp(2.0f, 1.0f, lerp_value);
    spinning = vec_rotated_by(spinning, (double)num4);
    vector2.x = vector.x + spinning.x;
    vector2.y = vector.y + spinning.y;
    {
        float fade = 1.0f - get_lerp_value(0.0f, 0.5f, lerp_value2);
        int sign = (proj->velocity.x > 0.0f) ? 1 : -1;
        vector3.x = fade * ((float)sign * (0.0f - num8) * 0.1f);
        vector3.y = fade * ((0.0f - proj->ai[0]) * 0.3f);
    }
    num10 = num7 + num4;
    proj->rotation = num10 + pi / 2.0f;
    set_center(proj, vector2.x + vector3.x, vector2.y + vector3.y);
    proj->direction = dir;
    proj->sprite_direction = dir;
    if (num3 < 0.0f) {
        proj->rotation = num5 + num6 * lerp_value2 * (pi * -2.0f) + num4;
        proj->rotation += pi / 2.0f;
        dir = (proj->velocity.x > 0.0f) ? -1 : 1;
        proj->direction = dir;
        proj->sprite_direction = dir;
    }

    if (num2 < 1.0f) {
        float trail = fractal_trail_width(tr_f32_to_i32(proj->ai[1]));
        vector4 = to_rot_vec2(proj->rotation - pi / 2.0f);
        center = proj_center(proj);
        num11 = 1 + tr_f32_to_i32(vec_len(proj->velocity) / 100.0f);
        num11 = tr_f32_to_i32((float)num11
                              * get_lerp_value(0.0f, 0.5f, lerp_value2)
                              * get_lerp_value(1.0f, 0.5f, lerp_value2));
        if (num11 < 1)
            num11 = 1;
        for (i = 0; i < num11; i++) {
            float off = math_lerp(0.5f, 1.0f, rng_next_float(sim, 30497u));
            tr_tick_vec2_t dpos;
            float drot;
            dpos.x = center.x + vector4.x * trail * off;
            dpos.y = center.y + vector4.y * trail * off;
            drot = proj->rotation - pi / 2.0f
                + (pi / 2.0f) * (float)proj->sprite_direction;
            rc = strip_dust(sim, dpos, drot, tr_f32_to_i32(proj->ai[1]));
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            /* Projectile.cs 30500-30503. Opacity is 1 - alpha / 255. */
            uint8_t cr, cg, cb;
            float v5[3], v6[3];
            float op = 1.0f - (float)proj->alpha / 255.0f;
            int k;

            fractal_trail_color(tr_f32_to_i32(proj->ai[1]), &cr, &cg, &cb);
            v5[0] = (float)cr / 255.0f;
            v5[1] = (float)cg / 255.0f;
            v5[2] = (float)cb / 255.0f;
            for (k = 0; k < 3; k++)
                v6[k] = 1.0f + (v5[k] - 1.0f) * 0.7f;
            rc = tr_light_add_pos(sim, center.x, center.y, v5[0] * 0.5f * op,
                                  v5[1] * 0.5f * op, v5[2] * 0.5f * op);
            if (rc == TR_TICK_OK)
                rc = tr_light_add_pos(sim, mounted.x, mounted.y, v6[0] * op * 0.15f,
                                      v6[1] * op * 0.15f, v6[2] * op * 0.15f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    set_opacity(proj,
                get_lerp_value(0.0f, 5.0f, proj->local_ai[0])
                    * get_lerp_value(120.0f, 115.0f, proj->local_ai[0]));
    return TR_TICK_OK;
}
