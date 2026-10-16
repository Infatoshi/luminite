/* Exact port of Projectile.VanillaAI aiStyle 43 (crystal leaf shot).
 * Oracle: Projectile.cs 20816-20859 inline body. Census ai_styles.json
 * projectile style=43 type 227. Kill visuals at Projectile.cs 54060-54068.
 *
 * Supported type: Crystal Leaf shot 227. Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165); later writes
 * still land on Main.dust[6000]. SoundEngine, Lighting.AddLight, and
 * ParticleOrchestrator (no Main.rand) are skipped under Main.dedServ /
 * TerraRL_Headless. Straight flight, wet, timeLeft, and Kill live in
 * the Update shell. Type 227 is tileCollide=false, extraUpdates=180,
 * timeLeft=180.
 */

#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style43_supported_type(int32_t type)
{
    return type == 227;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} color_t;

static int32_t round_even_to_i32(double x)
{
    /* Math.Round(double) MidpointRounding.ToEven. Main.cs 41248. */
    double fl;
    double frac;
    int32_t n;

    if (x < 0.0)
        return -round_even_to_i32(-x);
    fl = floor(x);
    frac = x - fl;
    n = (int32_t)fl;
    if (frac > 0.5)
        return n + 1;
    if (frac < 0.5)
        return n;
    if ((n & 1) == 0)
        return n;
    return n + 1;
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

static double hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb. Main.cs 41270-41287. */
    if (c < 0.0)
        c += 1.0;
    if (c > 1.0)
        c -= 1.0;
    if (6.0 * c < 1.0)
        return t1 + (t2 - t1) * 6.0 * c;
    if (2.0 * c < 1.0)
        return t2;
    if (3.0 * c < 2.0)
        return t1 + (t2 - t1) * (2.0 / 3.0 - c) * 6.0;
    return t1;
}

static color_t hsl_to_rgb(float hue, float sat, float lum, uint8_t a)
{
    /* Main.hslToRgb. Main.cs 41242-41267. */
    color_t out;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    double num;
    double num2;
    double t;
    double c;
    double c2;
    double num3;

    out.a = a;
    if (sat == 0.0f) {
        r = clamp_u8_from_i32(round_even_to_i32((double)lum * 255.0));
        out.r = r;
        out.g = r;
        out.b = r;
        return out;
    }
    num = (double)hue;
    if (!((double)lum < 0.5))
        num2 = (double)(lum + sat - lum * sat);
    else
        num2 = (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    c = num + 1.0 / 3.0;
    c2 = num;
    num3 = num - 1.0 / 3.0;
    c = hue2rgb(c, t, num2);
    c2 = hue2rgb(c2, t, num2);
    num3 = hue2rgb(num3, t, num2);
    r = clamp_u8_from_i32(round_even_to_i32(c * 255.0));
    g = clamp_u8_from_i32(round_even_to_i32(c2 * 255.0));
    b = clamp_u8_from_i32(round_even_to_i32(num3 * 255.0));
    out.r = r;
    out.g = g;
    out.b = b;
    return out;
}

static color_t color_lerp(color_t a, color_t b, float amount)
{
    /* Color.Lerp. FNA Color.cs 1716-1724. */
    color_t out;
    float t;

    t = amount;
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

static float remap_033_07(float t)
{
    /* Utils.Remap(t, 0.33f, 0.7f, 0f, 1f). Utils.cs 224 then GetLerpValue 200. */
    if (t < 0.33f)
        return 0.0f;
    if (t > 0.7f)
        return 1.0f;
    return (t - 0.33f) / (0.7f - 0.33f);
}

static color_t leaf_shot_color(int32_t time_left)
{
    /* Projectile.cs 20832-20836. */
    float num347;
    float num348;
    color_t value3;
    color_t lime_gold;
    color_t red;
    color_t lime;
    color_t gold;

    num347 = 1.0f - (float)time_left / 180.0f;
    num348 = fmodf(num347 * -6.0f * 0.85f + 0.33f, 1.0f);
    num348 = fmodf(num348 + 1.0f, 1.0f);
    value3 = hsl_to_rgb(num348, 1.0f, 0.5f, 255);
    red.r = 255;
    red.g = 0;
    red.b = 0;
    red.a = 255;
    value3 = color_lerp(value3, red, remap_033_07(num348));
    lime.r = 50;
    lime.g = 205;
    lime.b = 50;
    lime.a = 255;
    gold.r = 255;
    gold.g = 215;
    gold.b = 0;
    gold.a = 255;
    lime_gold = color_lerp(lime, gold, 0.3f);
    value3 = color_lerp(value3, lime_gold, (float)(int)value3.r / 255.0f * 1.0f);
    return value3;
}

int tr_projectile_ai_style_043_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    /* Projectile.cs 54060-54068. PlaySound skipped under Main.dedServ. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 43 Kill has no sim");
    if (!tr_projectile_style43_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 43 type=%d Projectile.cs 54060",
                                (int)proj->type);
    }
    for (n = 0; n < 15; n++) {
        /* Projectile.cs 54061-54068. Sound skipped. */
        float nf;
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 157, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        nf = rng_next_float(sim, 54066u);
        rc = tr_npc_dust_add_velocity(sim, ds, proj->old_velocity.x * nf,
                                      proj->old_velocity.y * nf);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_043(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    color_t value3;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 43 has no sim");
    if (!tr_projectile_style43_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 43 type=%d Projectile.cs 20816",
                                (int)proj->type);
    }

    /* Projectile.cs 20817. 3.14f, not PI. */
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        + 3.14f;

    /* Projectile.cs 20818-20829. PlaySound skipped under Main.dedServ. */
    if (proj->sound_delay == 0 && proj->type == 227) {
        proj->sound_delay = -1;
        for (n = 0; n < 8; n++) {
            float nf;
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 157, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
            nf = rng_next_float(sim, 20828u);
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * nf, proj->velocity.y * nf);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 20832-20836. Color feeds dummy dust when Next(5)==0. */
    value3 = leaf_shot_color(proj->time_left);

    /* Projectile.cs 20837-20844. ParticleOrchestrator is presentation and
     * draws no Main.rand. UniqueInfoPiece is a call argument only. */
    if (proj->frame_counter++ >= 1)
        proj->frame_counter = 0;

    {
        /* Lighting.AddLight(Center, (0.05, 0.2, 0.1) * 1.5). Projectile.cs 20846. */
        int lrc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.05f * 1.5f, 0.2f * 1.5f, 0.1f * 1.5f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    /* Projectile.cs 20847-20858. */
    if (tr_rng_next_max(&sim->main_rand, 5, 20847u) == 0) {
        float nf, vx = 0.0f, vy = 0.0f;
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 63, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        /* NewDustDirect zeroes a NaN velocity (Dust.cs 125-126). */
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK && (vx != vx || vy != vy))
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc != TR_TICK_OK)
            return rc;
        nf = rng_next_float(sim, 20854u);
        rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * nf, proj->velocity.y * nf);
        value3.a = (uint8_t)(value3.a / 4);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_color(sim, ds, "color", value3.r, value3.g, value3.b, value3.a);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_i32(sim, ds, "alpha", 100);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
