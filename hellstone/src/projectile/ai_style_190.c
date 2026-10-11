/* Exact port of Projectile.VanillaAI aiStyle 190 (Night's Edge swing).
 * Oracle: Projectile.cs 28803-28806 dispatch and AI_190_NightsEdge at
 * 29600-29721. Census ai_styles.json projectile style=190 types 972, 982,
 * 983, 984, 997. This lane names Night's Edge (972) and Terra Blade (982).
 * Unknown types fail closed. SoundEngine is skipped under Main.dedServ.
 * Dust.NewDustPerfect goes through tr_npc_dust_new (screen cull inside).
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

static const int32_t k_style190_types[] = { 972, 982, 983, 984, 997 };

int tr_projectile_style190_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style190_types) / sizeof(k_style190_types[0]); i++) {
        if (k_style190_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 29613. */
    return (float)3.14159265358979323846;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection: (float)NextDouble * 2f - 1f. Utils.cs 755. */
    return (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f - 1.0f;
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

static float remap_01(float from_value, float from_min, float from_max)
{
    /* Utils.Remap(..., 0f, 1f) clamped. Utils.cs 224. Lerp(0,1,t) is t. */
    return get_lerp_value(from_min, from_max, from_value);
}

static float opacity_of(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 455-458. */
    return 1.0f - (float)proj->alpha / 255.0f;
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

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false,
     * addGfxOffY: true). Player.cs 2941-2964. fullRotation 0 makes
     * RotatedBy a no-op and the mount offset pair cancel. */
    if (pl->full_rotation != 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint fullRotation Projectile.cs 29633");
    }
    if (pl->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Projectile.cs 29633");
    }
    if (pl->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Projectile.cs 29633");
    }
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Projectile.cs 29633");
    }
    pos.y += pl->gfx_off_y;
    *out = pos;
    return TR_TICK_OK;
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
    /* Vector2.ToRotation. FNA Vector2.cs Atan2(Y, X). */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    /* Vector2.SafeNormalize(Vector2.Zero). */
    tr_tick_vec2_t z;
    float len;
    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    len = (float)sqrt((double)(v.x * v.x + v.y * v.y));
    if (len == 0.0f || len != len)
        return z;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    z.x = v.x * (1.0f / len);
    z.y = v.y * (1.0f / len);
    return z;
}

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} color_t;

static color_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    color_t c;
    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    return c;
}

static uint8_t clamp_u8_from_i32(int32_t v)
{
    /* MathHelper.Clamp then (byte). Color.cs 1641. */
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
}

static color_t color_lerp(color_t a, color_t b, float amount)
{
    /* Color.Lerp. FNA Color.cs 1716-1724. */
    color_t out;
    float t = amount;

    if (t > 1.0f)
        t = 1.0f;
    if (t < 0.0f)
        t = 0.0f;
    out.r = clamp_u8_from_i32(tr_f32_to_i32((float)a.r + ((float)b.r - (float)a.r) * t));
    out.g = clamp_u8_from_i32(tr_f32_to_i32((float)a.g + ((float)b.g - (float)a.g) * t));
    out.b = clamp_u8_from_i32(tr_f32_to_i32((float)a.b + ((float)b.b - (float)a.b) * t));
    out.a = clamp_u8_from_i32(tr_f32_to_i32((float)a.a + ((float)b.a - (float)a.a) * t));
    return out;
}

static color_t color_mul_f(color_t value, float scale)
{
    /* Color operator *. FNA Color.cs 1838-1845 then Clamp ctor 1638. */
    color_t out;
    out.r = clamp_u8_from_i32(tr_f32_to_i32((float)value.r * scale));
    out.g = clamp_u8_from_i32(tr_f32_to_i32((float)value.g * scale));
    out.b = clamp_u8_from_i32(tr_f32_to_i32((float)value.b * scale));
    out.a = clamp_u8_from_i32(tr_f32_to_i32((float)value.a * scale));
    return out;
}

static int dust_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t type,
                        const tr_tick_vec2_t *vel, int32_t alpha, color_t c, float scale,
                        int32_t *out)
{
    /* Dust.NewDustPerfect. Dust.cs 98-106: NewDust(pos, 0, 0, ...), then
     * position = pos and velocity = Velocity when given. */
    int rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, type, 0.0f, 0.0f, alpha, c.r, c.g, c.b,
                             c.a, scale, out);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *out, "position", pos.x, pos.y);
    if (rc == TR_TICK_OK && vel)
        rc = tr_npc_dust_set_vec2(sim, *out, "velocity", vel->x, vel->y);
    return rc;
}

static int style190_dust_972(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             const tr_tick_player_t *pl)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t dvel;
    tr_tick_vec2_t rot;
    int32_t ds;
    float f;
    int rc;

    /* Projectile.cs 29643-29653. */
    if (tr_rng_next_max(&sim->main_rand, 2, 29643u) != 0)
        return TR_TICK_OK;
    f = proj->rotation + rng_next_float_direction(sim, 29644u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(f);
    vector.x = center.x + rot.x * 84.0f * proj->scale;
    vector.y = center.y + rot.y * 84.0f * proj->scale;
    if (tr_rng_next_max(&sim->main_rand, 5, 29646u) == 0) {
        rc = dust_perfect(sim, vector, 14, NULL, 150, rgba(0, 0, 0, 0), 1.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 29651u) == 0) {
        dvel.x = pl->velocity.x * 0.2f + (float)(pl->direction * 3);
        dvel.y = pl->velocity.y * 0.2f;
        rc = dust_perfect(sim, vector, 27, &dvel, 100, rgba(0, 0, 0, 0), 1.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* Types 982 and 983 share one shape. Projectile.cs 29656-29667 (982,
 * Gold, chance x2) and 29681-29692 (983, HotPink, chance x1). */
static int style190_dust_982_983(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t rot;
    tr_tick_vec2_t dpos;
    int32_t ds;
    float num8;
    float op;
    int rc;
    int is983 = proj->type == 983;

    num8 = proj->rotation + rng_next_float_direction(sim, 29657u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(num8);
    vector2.x = center.x + rot.x * 84.0f * proj->scale;
    vector2.y = center.y + rot.y * 84.0f * proj->scale;
    vector3 = to_rot_vec2(num8 + proj->ai[0] * (k_pi() / 2.0f));
    op = opacity_of(proj);
    if ((is983 ? rng_next_float(sim, 29684u) : rng_next_float(sim, 29660u) * 2.0f) < op) {
        float off = rng_next_float(sim, 29661u) * 80.0f * proj->scale + 20.0f * proj->scale;
        color_t c = color_lerp(is983 ? rgba(255, 105, 180, 255) : rgba(255, 215, 0, 255),
                               rgba(255, 255, 255, 255),
                               rng_next_float(sim, 29661u) * 0.3f);

        dpos.x = center.x + rot.x * off;
        dpos.y = center.y + rot.y * off;
        rc = dust_perfect(sim, dpos, 278, &vector3, 100, c, 0.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                     0.4f + rng_next_float(sim, 29662u) * 0.15f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (rng_next_float(sim, 29666u) * 1.5f < op) {
        rc = dust_perfect(sim, vector2, 43, &vector3, 100,
                          color_mul_f(rgba(255, 255, 255, 255), op), 1.2f * op, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style190_dust_997(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t rot;
    tr_tick_vec2_t v4;
    tr_tick_vec2_t dpos;
    int32_t ds;
    float num9;
    int rc;

    /* Projectile.cs 29670-29678. */
    num9 = proj->rotation + rng_next_float_direction(sim, 29671u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(num9);
    v4 = to_rot_vec2(num9 + proj->ai[0] * (k_pi() / 2.0f));
    v4.x *= 4.0f;
    v4.y *= 4.0f;
    if (rng_next_float(sim, 29674u) * 2.0f < opacity_of(proj)) {
        float off = rng_next_float(sim, 29675u) * 80.0f * proj->scale + 20.0f * proj->scale;

        dpos.x = center.x + rot.x * off;
        dpos.y = center.y + rot.y * off;
        rc = dust_perfect(sim, dpos, 6, &v4, 0, rgba(0, 0, 0, 0), 0.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style190_dust_984(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             const tr_tick_player_t *pl, float num)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t rot;
    tr_tick_vec2_t vector7;
    tr_tick_vec2_t vector8;
    tr_tick_vec2_t dpos;
    color_t value = rgba(64, 220, 96, 255);
    color_t value2 = rgba(15, 84, 125, 255);
    int32_t ds;
    float num11;
    float op;
    int rc;

    /* Projectile.cs 29695-29718. */
    num11 = proj->rotation + rng_next_float_direction(sim, 29696u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(num11);
    vector7.x = center.x + rot.x * 85.0f * proj->scale;
    vector7.y = center.y + rot.y * 85.0f * proj->scale;
    vector8 = to_rot_vec2(num11 + proj->ai[0] * (k_pi() / 2.0f));
    /* Lighting.AddLight(Center, value2.ToVector3()). Projectile.cs 29701. */
    rc = tr_light_add_pos(sim, center.x, center.y, (float)value2.r / 255.0f,
                          (float)value2.g / 255.0f, (float)value2.b / 255.0f);
    if (rc != TR_TICK_OK)
        return rc;
    op = opacity_of(proj);
    if (rng_next_float(sim, 29702u) * 2.0f < op) {
        color_t value3 = color_lerp(value2, value, remap_01(num, 0.0f, 0.6f));
        float off;
        color_t c;

        value3 = color_lerp(value3, rgba(255, 255, 255, 255),
                            0.5f * get_lerp_value(0.6f, 0.8f, num));
        off = rng_next_float(sim, 29705u) * 80.0f * proj->scale + 20.0f * proj->scale;
        c = color_lerp(value3, rgba(255, 255, 255, 255), rng_next_float(sim, 29705u) * 0.3f);
        dpos.x = center.x + rot.x * off;
        dpos.y = center.y + rot.y * off;
        rc = dust_perfect(sim, dpos, 278, &vector8, 100, c, 0.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                     0.4f + rng_next_float(sim, 29706u) * 0.15f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (rng_next_float(sim, 29710u) < op) {
        tr_tick_vec2_t v;
        tr_tick_vec2_t p;

        /* The discarded Color.Lerp still draws NextFloat. Projectile.cs 29711. */
        (void)rng_next_float(sim, 29711u);
        v.x = vector8.x * 3.0f;
        v.y = vector8.y * 3.0f;
        rc = dust_perfect(sim, vector7, 107, &v, 100, rgba(0, 0, 0, 0), 0.8f * op, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, pl->velocity.x * 0.1f, pl->velocity.y * 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, (float)pl->direction, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &v.x, &v.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &p.x, &p.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", p.x - v.x * 6.0f, p.y - v.y * 6.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_190(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t arm;
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float num6;
    float pi;
    int rc;

    arm.x = 0.0f;
    arm.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 190 has no sim");
    if (!tr_projectile_style190_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=%d Projectile.cs 29600",
                                (int)proj->type);
    }

    /* Projectile.cs 29602-29606. SoundEngine skipped under dedServ. */
    proj->local_ai[0] += 1.0f;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 owner=%d Projectile.cs 29609",
                                (int)owner);
    }
    pl = &sim->players[owner];

    pi = k_pi();
    num = proj->local_ai[0] / proj->ai[1];
    num2 = proj->ai[0];
    num3 = to_rotation(proj->velocity);
    num4 = pi * num2 * num + num3 + num2 * pi + pl->full_rotation;
    proj->rotation = num4;

    num5 = 0.2f;
    num6 = 1.0f;
    /* Projectile.cs 29617-29631. */
    switch (proj->type) {
    case 982: num5 = 0.6f; break;
    case 997: num5 = 0.6f; break;
    case 983: num5 = 1.0f; num6 = 1.2f; break;
    case 984: num5 = 0.6f; break;
    default: break;
    }

    mounted = mounted_center(pl);
    rc = rotated_relative_point(sim, pl, mounted, &arm);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.cs 29633. Center = arm - velocity. */
    set_center(proj, arm.x - proj->velocity.x, arm.y - proj->velocity.y);
    proj->scale = num6 + num * num5;

    if (proj->type == 972) {
        if (fabsf(num2) < 0.2f) {
            /* Projectile.cs 29636-29640. */
            proj->rotation += pi * 4.0f * num2 * 10.0f * num;
            {
                float num7 = remap_01(proj->local_ai[0], 10.0f,
                                      proj->ai[1] - 5.0f);
                tr_tick_vec2_t nrm = vec_safe_norm(proj->velocity);
                proj->position.x += nrm.x * (45.0f * num7);
                proj->position.y += nrm.y * (45.0f * num7);
                proj->scale += num7 * 0.4f;
            }
        }
        rc = style190_dust_972(sim, proj, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 982 || proj->type == 983) {
        rc = style190_dust_982_983(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 997) {
        rc = style190_dust_997(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 984) {
        rc = style190_dust_984(sim, proj, pl, num);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 29719. */
    proj->scale *= proj->ai[2];
    if (proj->local_ai[0] >= proj->ai[1])
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
