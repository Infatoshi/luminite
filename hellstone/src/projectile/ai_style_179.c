/* Exact port of Projectile.VanillaAI aiStyle 179 (ProjAIStyleID.EtherealLance).
 * Oracle: Projectile.cs 28770-28772 dispatch and AI_179_FairyQueenLance at
 * 32043-32066. Census ai_styles.json projectile style=179 type 919
 * (FairyQueenLance). Unknown types fail closed.
 *
 * localAI[0] is the telegraph timer. At 60 the lance launches along
 * ai[0].ToRotationVector2() * 40. Dust.NewDustPerfect (type 267) goes
 * through the shared dust pool. Lighting and sound are absent from this body.
 * localAI[0] >= 360 Kill is ported; default timeLeft 240 dies first.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style179_supported_type(int32_t type)
{
    return type == 919;
}



static int dust_set_vec2(tr_tick_dust_t *slot, const char *name, float x, float y)
{
    if (strcmp(name, "position") == 0) {
        slot->position_x = x;
        slot->position_y = y;
    } else if (strcmp(name, "velocity") == 0) {
        slot->velocity_x = x;
        slot->velocity_y = y;
    } else {
        return -1;
    }
    return 0;
}

static int dust_set_f32(tr_tick_dust_t *slot, const char *name, float value)
{
    if (strcmp(name, "scale") == 0)
        slot->scale = value;
    else if (strcmp(name, "fadeIn") == 0)
        slot->fade_in = value;
    else if (strcmp(name, "rotation") == 0)
        slot->rotation = value;
    else
        return -1;
    return 0;
}

static int dust_mul_f32(tr_tick_dust_t *slot, const char *name, float mul)
{
    if (strcmp(name, "scale") == 0)
        slot->scale *= mul;
    else if (strcmp(name, "fadeIn") == 0)
        slot->fade_in *= mul;
    else if (strcmp(name, "rotation") == 0)
        slot->rotation *= mul;
    else
        return -1;
    return 0;
}

static int dust_set_i32(tr_tick_dust_t *slot, const char *name, int32_t value)
{
    if (strcmp(name, "alpha") == 0)
        slot->alpha = value;
    else if (strcmp(name, "type") == 0)
        slot->type = value;
    else
        return -1;
    return 0;
}

static int dust_set_bool(tr_tick_dust_t *slot, const char *name, int value)
{
    if (strcmp(name, "noGravity") == 0)
        slot->no_gravity = value ? 1u : 0u;
    else if (strcmp(name, "noLight") == 0)
        slot->no_light = value ? 1u : 0u;
    else if (strcmp(name, "noLightEmittence") == 0)
        slot->no_light_emittence = value ? 1u : 0u;
    else
        return -1;
    return 0;
}

static int dust_set_color(tr_tick_dust_t *slot, uint8_t r, uint8_t g, uint8_t b,
                          uint8_t a)
{
    slot->color_r = r;
    slot->color_g = g;
    slot->color_b = b;
    slot->color_a = a;
    return 0;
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

static void color_lerp(uint8_t a_r, uint8_t a_g, uint8_t a_b, uint8_t a_a,
                       uint8_t b_r, uint8_t b_g, uint8_t b_b, uint8_t b_a,
                       float amount, uint8_t *o_r, uint8_t *o_g, uint8_t *o_b,
                       uint8_t *o_a)
{
    /* Color.Lerp. FNA Color.cs 1716-1724. */
    float t;

    t = amount;
    if (t > 1.0f)
        t = 1.0f;
    if (t < 0.0f)
        t = 0.0f;
    *o_r = clamp_u8_from_i32(tr_f32_to_i32((float)a_r + ((float)b_r - (float)a_r) * t));
    *o_g = clamp_u8_from_i32(tr_f32_to_i32((float)a_g + ((float)b_g - (float)a_g) * t));
    *o_b = clamp_u8_from_i32(tr_f32_to_i32((float)a_b + ((float)b_b - (float)a_b) * t));
    *o_a = clamp_u8_from_i32(tr_f32_to_i32((float)a_a + ((float)b_a - (float)a_a) * t));
}

static void color_mul(uint8_t r, uint8_t g, uint8_t b, uint8_t a, float scale,
                      uint8_t *o_r, uint8_t *o_g, uint8_t *o_b, uint8_t *o_a)
{
    /* Color operator *. FNA Color.cs 1838-1845. */
    *o_r = clamp_u8_from_i32(tr_f32_to_i32((float)r * scale));
    *o_g = clamp_u8_from_i32(tr_f32_to_i32((float)g * scale));
    *o_b = clamp_u8_from_i32(tr_f32_to_i32((float)b * scale));
    *o_a = clamp_u8_from_i32(tr_f32_to_i32((float)a * scale));
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-218. */
    if (clamped) {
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
    }
    return (t - from) / (to - from);
}

static float projectile_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 455-457. */
    return 1.0f - (float)proj->alpha / 255.0f;
}

static tr_tick_vec2_t entity_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 79-80. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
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

static uint8_t round_byte(double x)
{
    /* (byte)Math.Round(x), MidpointRounding.ToEven; x is in [0, 255]. */
    double fl = floor(x), frac = x - fl;
    int32_t n = (int32_t)fl;
    if (frac > 0.5 || (frac == 0.5 && (n % 2) != 0))
        n++;
    return (uint8_t)n;
}

static void hsl_rgb(float hue, float sat, float lum, uint8_t *r, uint8_t *g, uint8_t *b)
{
    double num = (double)hue, num2, t;
    if (sat == 0.0f) {
        *r = *g = *b = round_byte((double)lum * 255.0);
        return;
    }
    num2 = !((double)lum < 0.5) ? (double)(lum + sat - lum * sat) : (double)lum * (1.0 + (double)sat);
    t = 2.0 * (double)lum - num2;
    *r = round_byte(hue2rgb(num + 1.0 / 3.0, t, num2) * 255.0);
    *g = round_byte(hue2rgb(num, t, num2) * 255.0);
    *b = round_byte(hue2rgb(num - 1.0 / 3.0, t, num2) * 255.0);
}

static int ai_171_get_color(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                            uint8_t *o_r, uint8_t *o_g, uint8_t *o_b, uint8_t *o_a)
{
    float opacity;
    float lerp_value;
    uint8_t lr, lg, lb, la;

    /* Projectile.AI_171_GetColor. Projectile.cs 32506-32513. */
    if (sim->world.remix_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_171_GetColor remixWorld Projectile.cs 32508");
    }
    opacity = projectile_opacity(proj);
    if (sim->world.day_time) {
        /* NPC.ShouldEmpressBeEnraged is Main.dayTime. NPC.cs 34063. */
        lerp_value = get_lerp_value(0.0f, 60.0f,
                                    (float)tr_f64_to_i32(sim->world.time), 1);
        color_lerp(255, 255, 255, 255, 255, 231, 69, 255, lerp_value,
                   &lr, &lg, &lb, &la);
        color_mul(lr, lg, lb, la, opacity, o_r, o_g, o_b, o_a);
        return TR_TICK_OK;
    }
    {
        /* Main.hslToRgb((ai[1] + 0.5f) % 1f, 1f, 0.5f) * Opacity (critters
         * lane). Main.cs 41242-41267. */
        uint8_t hr, hg, hb;
        hsl_rgb(fmodf(proj->ai[1] + 0.5f, 1.0f), 1.0f, 0.5f, &hr, &hg, &hb);
        color_mul(hr, hg, hb, 255, opacity, o_r, o_g, o_b, o_a);
        return TR_TICK_OK;
    }
}

static int lance_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_dust_t *slot;
    float amount;
    uint8_t cr;
    uint8_t cg;
    uint8_t cb;
    uint8_t ca;
    uint8_t lr;
    uint8_t lg;
    uint8_t lb;
    uint8_t la;
    int32_t ds;
    int rc;

    slot = NULL;
    cr = 0;
    cg = 0;
    cb = 0;
    ca = 0;

    /* Projectile.cs 32047-32056. Next(3) is before NewDustPerfect. */
    if (tr_rng_next_max(&sim->main_rand, 3, 32047u) != 0)
        return TR_TICK_OK;

    center = entity_center(proj);
    {
        /* Real NewDust (6000 when culled), critters lane. */
        ds = 6000;
        rc = tr_npc_dust_new(sim, center.x, center.y, 0, 0, 267, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                             1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        slot = tr_npc_dust_obj(sim, ds);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] Projectile.cs 32049",
                                    (int)ds);
    }
    /* Dust.NewDustPerfect. Dust.cs 100-105. Velocity is null. */
    if (dust_set_vec2(slot, "position", center.x, center.y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    if (dust_set_f32(slot, "fadeIn", 1.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].fadeIn");
    if (dust_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    if (dust_set_i32(slot, "alpha", 100) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].alpha");

    amount = (float)tr_rng_next_double(&sim->main_rand, 32053u) * 0.4f;
    rc = ai_171_get_color(sim, proj, &cr, &cg, &cb, &ca);
    if (rc != TR_TICK_OK)
        return rc;
    color_lerp(cr, cg, cb, ca, 255, 255, 255, 255, amount, &lr, &lg, &lb, &la);
    if (dust_set_color(slot, lr, lg, lb, la) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].color");
    if (dust_set_bool(slot, "noLightEmittence", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noLightEmittence");
    if (dust_mul_f32(slot, "scale", 1.5f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    return TR_TICK_OK;
}

int tr_projectile_ai_style_179(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t dir;
    float amount;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 179 has no sim");
    if (!tr_projectile_style179_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_179 type=%d Projectile.cs 32043",
                                (int)proj->type);
    }

    /* Projectile.cs 32045-32066. */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 60.0f) {
        /* Utils.ToRotationVector2. Utils.cs 964. Then * 40f. */
        dir.x = (float)cos((double)proj->ai[0]);
        dir.y = (float)sin((double)proj->ai[0]);
        proj->velocity.x = dir.x * 40.0f;
        proj->velocity.y = dir.y * 40.0f;
        rc = lance_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->local_ai[0] >= 360.0f)
        return tr_projectile_kill(sim, proj);

    amount = get_lerp_value(0.0f, 20.0f, proj->local_ai[0], 1);
    proj->alpha = tr_f32_to_i32(255.0f + (0.0f - 255.0f) * amount);
    proj->rotation = proj->ai[0];
    return TR_TICK_OK;
}
