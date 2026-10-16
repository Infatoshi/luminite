/* Exact port of Projectile.VanillaAI aiStyle 192 (JuminoAnimation).
 * Oracle: Projectile.cs 28809-28812 dispatch and AI_192_JuminoAnimation at
 * 29333-29444, AI_192_GetJuminoFall at 29318-29331. Census ai_styles.json
 * projectile style=192 type 995. Unknown types fail closed. Dust.NewDust
 * is real. Lighting and sound are absent from this body.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style192_types[] = { 995 };

int tr_projectile_style192_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style192_types) / sizeof(k_style192_types[0]); i++) {
        if (k_style192_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    /* (float)Math.PI. Projectile.cs 29385. */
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

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = pi_f() * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static float lerp_f32(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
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
    /* Utils.Remap clamped default. Utils.cs 224. */
    return lerp_f32(to_min, to_max, get_lerp_value(from_min, from_max, from_value));
}

static float clamp_f32(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float get_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 455-461. */
    return (float)(255 - proj->alpha) / 255.0f;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = clamp_f32(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t entity_center(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static void get_jumino_fall(const tr_tick_projectile_t *proj,
                            float *time_since_fall, float *fall)
{
    /* Projectile.AI_192_GetJuminoFall. Projectile.cs 29318-29331. */
    int32_t num = 420;
    int32_t num2 = 24;
    int32_t num3 = -4;
    float num4 = 0.2f;
    float t;
    float f;

    t = proj->ai[0] - (float)num;
    if (t < 0.0f)
        t = 0.0f;
    *time_since_fall = t;
    f = (float)num3 * t + num4 * (t * t) / 2.0f;
    if (f > (float)num2)
        f = (float)num2;
    *fall = f;
}

static tr_tick_vec2_t rotate_neg_unit_y(float ang)
{
    /* (-Vector2.UnitY).RotatedBy(ang). Utils.cs 966-974. */
    double rad = (double)ang;
    float c = (float)cos(rad);
    float s = (float)sin(rad);
    tr_tick_vec2_t r;
    r.x = 0.0f * c - (-1.0f) * s;
    r.y = 0.0f * s + (-1.0f) * c;
    return r;
}

typedef struct {
    float x;
    float y;
    int32_t w;
    int32_t h;
} rect192_t;

static rect192_t centered_rect(tr_tick_vec2_t center, float size_x, float size_y)
{
    /* Utils.CenteredRectangle. Utils.cs 559. */
    rect192_t r;
    r.x = (float)tr_f32_to_i32(center.x - size_x / 2.0f);
    r.y = (float)tr_f32_to_i32(center.y - size_y / 2.0f);
    r.w = tr_f32_to_i32(size_x);
    r.h = tr_f32_to_i32(size_y);
    return r;
}

static int dust192(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, float sy,
                   int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, float scale,
                   int32_t *ds)
{
    *ds = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, 263, 0.0f, sy, alpha, cr, cg, cb, ca, scale, ds);
}

static int dust_direct_rect(tr_tick_sim_t *sim, rect192_t r, float fade)
{
    /* NewDustDirect(r, 263, 0, 0, 100, (80,200,255), 0.6) then noGravity,
     * fadeIn, velocity (0, -0.3). Velocity is overwritten, so the NaN
     * guard has no effect. */
    int32_t ds;
    int rc = dust192(sim, r.x, r.y, r.w, r.h, 0.0f, 100, 80, 200, 255, 255, 0.6f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, -0.3f);
    return rc;
}

static int dust_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, tr_tick_vec2_t vel,
                        int32_t alpha, float scale, float fade)
{
    /* NewDustPerfect(pos, 263, vel, alpha, (80,200,255), scale). Dust.cs 98-105. */
    int32_t ds;
    int rc = dust192(sim, pos.x, pos.y, 0, 0, 0.0f, alpha, 80, 200, 255, 255, scale, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
    return rc;
}

static int dust_opacity_loop(tr_tick_sim_t *sim, tr_tick_vec2_t center)
{
    /* Projectile.cs 29338-29345. */
    tr_tick_vec2_t c;

    c.x = center.x;
    c.y = center.y + 20.0f;
    return dust_direct_rect(sim, centered_rect(c, 32.0f, 32.0f), 0.9f);
}

static int dust_rise_loop(tr_tick_sim_t *sim, tr_tick_vec2_t center, float num9)
{
    /* Projectile.cs 29374-29390. */
    tr_tick_vec2_t vel;
    float num10;
    float two_pi;
    float ang;
    float mag;
    int rc;

    two_pi = pi_f() * 2.0f;
    if (rng_next_float(sim, 29375u) < num9 * 0.5f) {
        rect192_t r = centered_rect(center, 70.0f * num9, 70.0f * num9);
        int32_t ds;

        rc = dust192(sim, r.x, r.y, r.w, r.h, 0.0f, 100, 80, 200, 255, 255, 0.6f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
        vel = next_vector2_circular(sim, 2.0f, 2.0f, 29380u);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y);
        if (rc != TR_TICK_OK)
            return rc;
    }

    for (num10 = 0.0f; num10 < 1.0f; num10 += 0.5f) {
        if (rng_next_float(sim, 29384u) < 0.5f) {
            ang = ((0.0f - num9) * (3.0f - num9 * 0.6f) + num10
                   + rng_next_float_direction(sim, 29385u) * 0.05f * (1.0f - num9))
                * two_pi;
            {
                /* One draw per statement: C leaves operand order unspecified. */
                float f1 = rng_next_float(sim, 29385u);
                float f2 = rng_next_float(sim, 29385u);

                mag = 2.0f + f1 + f2 * 3.0f * num9;
            }
            vel = rotate_neg_unit_y(ang);
            vel.x *= mag;
            vel.y *= mag;
            rc = dust_perfect(sim, center, vel, 30, 1.0f, 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int dust_early_loop(tr_tick_sim_t *sim, tr_tick_vec2_t center, float num11,
                           float ai0)
{
    /* Projectile.cs 29393-29409. */
    tr_tick_vec2_t vel;
    float num12;
    float num13;
    float two_pi;
    float ang;
    float mag;
    int rc;

    two_pi = pi_f() * 2.0f;
    for (num12 = 0.0f; num12 < 1.0f; num12 += 0.5f) {
        if (rng_next_float(sim, 29395u) < 0.5f) {
            ang = ((0.0f - num11) * 3.0f + num12
                   + rng_next_float_direction(sim, 29396u) * 0.05f)
                * two_pi;
            mag = 2.0f * num11 + rng_next_float(sim, 29396u) * num11;
            vel = rotate_neg_unit_y(ang);
            vel.x *= mag;
            vel.y *= mag;
            rc = dust_perfect(sim, center, vel, 100, 2.0f - num11, 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (ai0 == 58.0f) {
        for (num13 = 0.0f; num13 < 1.0f; num13 += 1.0f / 12.0f) {
            ang = ((0.0f - num11) * 2.0f + num13
                   + rng_next_float_direction(sim, 29404u) * 0.05f)
                * two_pi;
            mag = 1.0f * num11 + rng_next_float(sim, 29404u) * num11 * 2.0f;
            vel = rotate_neg_unit_y(ang);
            vel.x *= mag;
            vel.y *= mag;
            rc = dust_perfect(sim, center, vel, 100, 0.8f, 1.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int dust_fade_out(tr_tick_sim_t *sim, tr_tick_vec2_t center, float num14)
{
    /* Projectile.cs 29412-29428. Color(80,200,255) * 0.75f = (60,150,191,191). */
    tr_tick_vec2_t c;
    rect192_t r;
    float fade;
    int j;
    int rc;

    c.x = center.x;
    c.y = center.y + (30.0f + num14 * -20.0f);
    r = centered_rect(c, 82.0f * num14, 72.0f * num14);
    for (j = 0; j < 5; j++) {
        int32_t ds;

        rc = dust192(sim, r.x, r.y, r.w, r.h, num14 * -4.0f, 100, 60, 150, 191, 191, 0.1f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        fade = 0.6f + rng_next_float(sim, 29417u) * 0.3f;
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, -0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }

    c.x = center.x;
    c.y = center.y + 40.0f;
    return dust_direct_rect(sim, centered_rect(c, 32.0f, 32.0f), 0.9f);
}

static int dust_ambient(tr_tick_sim_t *sim, tr_tick_vec2_t center, float ai0,
                        float num2)
{
    /* Projectile.cs 29430-29437. Next(6) is the first && operand. */
    if (tr_rng_next_max(&sim->main_rand, 6, 29430u) != 0)
        return TR_TICK_OK;
    if (!(ai0 >= 90.0f && ai0 < num2))
        return TR_TICK_OK;
    return dust_direct_rect(sim, centered_rect(center, 104.0f, 104.0f), 0.9f);
}

static int jumino_drop_item(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 29439-29441. NewItem Vector2 overload uses randomBox
     * Vector2.Zero so width and height are 0. Item.cs 50443. */
    tr_tick_vec2_t c;
    int32_t x;
    int32_t y;
    int32_t slot;
    int rc;

    c = entity_center(proj);
    x = tr_f32_to_i32(c.x);
    y = tr_f32_to_i32(c.y + 12.0f);
    rc = tr_item_new_item(sim, x, y, 0, 0, 5276, 1, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Item.NewItem slot=%d Projectile.cs 29439",
                                (int)slot);
    sim->items[slot].velocity.x = 0.0f;
    sim->items[slot].velocity.y = 0.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_192(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    float num;
    float num2;
    float num3;
    float time_since_fall;
    float fall;
    float num6;
    float num8;
    float opacity;
    int32_t num4;
    int32_t num5;
    int32_t num7;
    int32_t dir;
    int32_t owner;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 192 has no sim");
    if (!tr_projectile_style192_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_192 type=%d Projectile.cs 29333",
                                (int)proj->type);
    }

    num = 120.0f;
    num2 = 420.0f + num;
    num3 = num2 - 150.0f;
    center = entity_center(proj);

    if (get_opacity(proj) > 0.0f && get_opacity(proj) < 1.0f) {
        rc = dust_opacity_loop(sim, center);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num4 = 20;
    num5 = 4;
    if (proj->frame == 1)
        num5 = 60;

    get_jumino_fall(proj, &time_since_fall, &fall);
    if (time_since_fall > 0.0f) {
        if (fall < 20.0f) {
            proj->frame = 0;
        } else if (++proj->frame_counter >= num5) {
            proj->frame_counter = 0;
            if (++proj->frame >= num4)
                proj->frame = num4 - 1;
        }
    } else {
        proj->frame = 1;
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_192 owner=%d Projectile.cs 29368",
                                (int)owner);
    }
    pl = &sim->players[owner];
    num6 = player_center_x(pl) - center.x;
    dir = (num6 >= 0.0f) ? 1 : -1;
    proj->sprite_direction = dir;
    proj->direction = dir;

    num7 = 30;
    num8 = num2 + (float)(num4 * num5) + (float)num7;
    opacity = remap(proj->ai[0], num3 + 0.0f, num3 + 20.0f, 0.0f, 1.0f)
        * remap(proj->ai[0], num8 - 5.0f, num8, 1.0f, 0.5f);
    set_opacity(proj, opacity);
    proj->ai[0] += 1.0f;

    if (proj->ai[0] <= 130.0f && proj->ai[0] >= 60.0f) {
        float num9 = remap(proj->ai[0], 60.0f, 130.0f, 0.0f, 1.0f);
        rc = dust_rise_loop(sim, center, num9);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->ai[0] <= 60.0f) {
        float num11 = remap(proj->ai[0], 0.0f, 60.0f, 0.0f, 1.0f);
        rc = dust_early_loop(sim, center, num11, proj->ai[0]);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->ai[0] >= num8 - 20.0f) {
        float num14 = remap(proj->ai[0], num8 - 20.0f, num8, 0.25f, 1.0f);
        rc = dust_fade_out(sim, center, num14);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = dust_ambient(sim, center, proj->ai[0], num2);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->ai[0] >= num8) {
        rc = jumino_drop_item(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
