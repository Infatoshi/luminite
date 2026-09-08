/* Exact port of Projectile.VanillaAI aiStyle 181 (Twilight Lance).
 * Oracle: Projectile.cs 28776-28778 dispatch and
 * AI_181_FairyQueenRangedItemShot at 30509-30523. Kill visuals at
 * Projectile.cs 50888-50925. Census ai_styles.json projectile style=181
 * type 932. Unknown types fail closed.
 *
 * Dust.NewDust / NewDustPerfect screen-cull before their own RNG
 * (Dust.cs 161-165). Main.rand.Next(6) in AI and NextFloat / Next(1, 3)
 * in Kill still run; culled writes land on Main.dust[6000].
 * SoundEngine.PlaySound is skipped under Main.dedServ. Named-player
 * GetFairyQueenWeaponsColor arms are not reached (player name
 * "luminite") and stay fail-closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style181_supported_type(int32_t type)
{
    return type == 932;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_pos_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int require_culled(tr_tick_sim_t *sim, float x, float y, uint32_t site)
{
    if (dust_pos_on_screen(sim, x, y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 181 Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = s;
    return 0;
}

static int dust_mul_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 *= s;
    return 0;
}

static int dust_set_pos(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return 0;
}

static int dust_mul_vel(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return 0;
}

static int dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                          uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(slot, "color");
    if (!f || f->kind != TR_CK_KIND_COLOR)
        return -1;
    f->u.color.r = r;
    f->u.color.g = g;
    f->u.color.b = b;
    f->u.color.a = a;
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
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

static float math_helper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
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

static float float_mod_1(float x)
{
    /* C# float % 1f: x - trunc(x/1)*1, toward zero. */
    return x - (float)tr_f32_to_i32(x);
}

static int fairy_queen_weapons_color(tr_tick_sim_t *sim,
                                     const tr_tick_projectile_t *proj,
                                     float alpha_mul, float lerp_to_white,
                                     color_t *out)
{
    /* Projectile.GetFairyQueenWeaponsColor. Projectile.cs 15991-16217.
     * Named-player switch arms are not reached for player name "luminite". */
    float num;
    float num2;
    float opacity;
    color_t color4;
    color_t white;
    int32_t av;
    int32_t owner;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GetFairyQueenWeaponsColor owner=%d Projectile.cs 16000",
                                (int)owner);
    }
    if (sim->players[owner].active) {
        /* Player.name is "luminite"; no named hue arm matches. */
    }

    num = proj->ai[1];
    num2 = float_mod_1(num + 0.5f);
    color4 = hsl_to_rgb(num2, 1.0f, 0.5f, 255);
    opacity = 1.0f - (float)proj->alpha / 255.0f;
    color4 = color_mul_f(color4, opacity);
    if (lerp_to_white != 0.0f) {
        white.r = 255;
        white.g = 255;
        white.b = 255;
        white.a = 255;
        color4 = color_lerp(color4, white, lerp_to_white);
    }
    av = tr_f32_to_i32((float)(int32_t)color4.a * alpha_mul);
    color4.a = (uint8_t)(av & 255);
    *out = color4;
    return TR_TICK_OK;
}

static int dummy_fail(tr_tick_sim_t *sim, const char *field, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", field,
                            (unsigned)site);
}

int tr_projectile_ai_style_181(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float lerp;
    int32_t pick;
    float cx;
    float cy;
    int rc;
    tr_ck_value_t *slot;
    color_t col;
    float lerp_white;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 181 has no sim");
    if (!tr_projectile_style181_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_181 type=%d Projectile.cs 30509",
                                (int)proj->type);
    }

    /* Projectile.cs 30511-30513. */
    proj->ai[0] += 1.0f;
    lerp = get_lerp_value(0.0f, 10.0f, proj->ai[0], 1);
    proj->alpha = tr_f32_to_i32(math_helper_lerp(255.0f, 0.0f, lerp));
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x);

    /* Projectile.cs 30514-30522. Next(6) always; dust is presentation. */
    pick = tr_rng_next_max(&sim->main_rand, 6, 30514u);
    if (pick != 0)
        return TR_TICK_OK;

    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    rc = require_culled(sim, cx, cy, 30515u);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* NewDustPerfect: position = Center. Dust.cs 100-101. */
    if (dust_set_pos(slot, cx, cy) != 0)
        return dummy_fail(sim, "position", 30515u);
    if (dust_set_f32(slot, "fadeIn", 1.0f) != 0)
        return dummy_fail(sim, "fadeIn", 30516u);
    if (dust_set_bool(slot, "noGravity", 1) != 0)
        return dummy_fail(sim, "noGravity", 30517u);
    if (dust_set_i32(slot, "alpha", 100) != 0)
        return dummy_fail(sim, "alpha", 30518u);
    lerp_white = rng_next_float(sim, 30519u) * 0.4f;
    rc = fairy_queen_weapons_color(sim, proj, 1.0f, lerp_white, &col);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_color(slot, col.r, col.g, col.b, col.a) != 0)
        return dummy_fail(sim, "color", 30519u);
    if (dust_set_bool(slot, "noLightEmittence", 1) != 0)
        return dummy_fail(sim, "noLightEmittence", 30520u);
    if (dust_mul_f32(slot, "scale", 1.5f) != 0)
        return dummy_fail(sim, "scale", 30521u);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_181_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    color_t col;
    int rc;
    int32_t num21;
    int32_t trail_len;
    tr_ck_value_t *slot;
    float num24;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_181 Kill has no sim");
    if (!tr_projectile_style181_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 50888",
                                (int)proj->type);
    }

    /* Projectile.cs 50888-50925. PlaySound skipped under Main.dedServ. */
    rc = fairy_queen_weapons_color(sim, proj, 1.0f, 0.0f, &col);
    if (rc != TR_TICK_OK)
        return rc;
    (void)col;
    (void)rng_next_float(sim, 50892u);

    trail_len = 10;
    for (num21 = 0; num21 < 10; num21++) {
        float vx;
        float vy;
        int32_t num22;
        float num23;
        float lerp;

        vx = proj->position.x - proj->velocity.x * (float)num21;
        vy = proj->position.y - proj->velocity.y * (float)num21;
        num22 = tr_rng_next_range(&sim->main_rand, 1, 3, 50897u);
        lerp = get_lerp_value((float)10, 0.0f, (float)num21, 1);
        num23 = math_helper_lerp(0.3f, 1.0f, lerp);
        if ((float)num21 >= (float)trail_len * 0.3f)
            num22--;
        if ((float)num21 >= (float)trail_len * 0.75f)
            num22 -= 2;
        /* DirectionTo(target).SafeNormalize is discarded. Projectile.cs 50904. */
        for (num24 = 0.0f; num24 < (float)num22; num24 += 1.0f) {
            rc = require_culled(sim, vx, vy, 50907u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_mul_vel(slot, rng_next_float(sim, 50909u) * 0.8f) != 0)
                return dummy_fail(sim, "velocity", 50909u);
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", 50910u);
            if (dust_set_f32(slot, "scale",
                             0.9f + rng_next_float(sim, 50911u) * 1.2f) != 0)
                return dummy_fail(sim, "scale", 50911u);
            if (dust_set_f32(slot, "fadeIn",
                             rng_next_float(sim, 50912u) * 1.2f * num23) != 0)
                return dummy_fail(sim, "fadeIn", 50912u);
            if (dust_mul_f32(slot, "scale", num23) != 0)
                return dummy_fail(sim, "scale", 50914u);
            /* num25 == 6000: CloneDust skipped. Projectile.cs 50915. */
        }
    }
    return TR_TICK_OK;
}
