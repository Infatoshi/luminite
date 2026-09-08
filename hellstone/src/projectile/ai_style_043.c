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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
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
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; caller writes still land on the dummy. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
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
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int require_culled(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                          uint32_t site)
{
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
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

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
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

static int dust_vel_mul(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x *= s;
    f->u.vec2.y *= s;
    return 0;
}

static int dust_vel_add(tr_ck_value_t *slot, float dx, float dy)
{
    tr_ck_value_t *f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += dx;
    f->u.vec2.y += dy;
    return 0;
}

static int dust_zero_vel_if_nan(tr_ck_value_t *slot)
{
    /* Dust.NewDustDirect Dust.cs 125-126. */
    tr_ck_value_t *f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    if (f->u.vec2.x != f->u.vec2.x || f->u.vec2.y != f->u.vec2.y) {
        f->u.vec2.x = 0.0f;
        f->u.vec2.y = 0.0f;
    }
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

static int dummy_fail(tr_tick_sim_t *sim, const char *field, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", field,
                            (unsigned)site);
}

int tr_projectile_ai_style_043_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    tr_ck_value_t *slot;

    /* Projectile.cs 54060-54068. PlaySound skipped under Main.dedServ. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 43 Kill has no sim");
    if (!tr_projectile_style43_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 43 type=%d Projectile.cs 54060",
                                (int)proj->type);
    }
    for (n = 0; n < 15; n++) {
        float nf;
        rc = require_culled(sim, proj, 54063u);
        if (rc != TR_TICK_OK)
            return rc;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", 54064u);
        nf = rng_next_float(sim, 54066u);
        if (dust_vel_add(slot, proj->old_velocity.x * nf,
                         proj->old_velocity.y * nf) != 0)
            return dummy_fail(sim, "velocity", 54066u);
        if (dust_set_f32(slot, "scale", 1.5f) != 0)
            return dummy_fail(sim, "scale", 54067u);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_043(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    tr_ck_value_t *slot;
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
            rc = require_culled(sim, proj, 20822u);
            if (rc != TR_TICK_OK)
                return rc;
            slot = NULL;
            rc = dust_dummy_slot(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (!slot)
                continue;
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", 20823u);
            if (dust_vel_mul(slot, 3.0f) != 0)
                return dummy_fail(sim, "velocity", 20825u);
            if (dust_set_f32(slot, "scale", 1.5f) != 0)
                return dummy_fail(sim, "scale", 20826u);
            nf = rng_next_float(sim, 20828u);
            if (dust_vel_add(slot, proj->velocity.x * nf, proj->velocity.y * nf) != 0)
                return dummy_fail(sim, "velocity", 20828u);
        }
    }

    /* Projectile.cs 20832-20836. Color feeds dummy dust when Next(5)==0. */
    value3 = leaf_shot_color(proj->time_left);

    /* Projectile.cs 20837-20844. ParticleOrchestrator is presentation and
     * draws no Main.rand. UniqueInfoPiece is a call argument only. */
    if (proj->frame_counter++ >= 1)
        proj->frame_counter = 0;

    /* Lighting.AddLight skipped under TerraRL_Headless. Projectile.cs 20846. */

    /* Projectile.cs 20847-20858. */
    if (tr_rng_next_max(&sim->main_rand, 5, 20847u) == 0) {
        float nf;
        rc = require_culled(sim, proj, 20848u);
        if (rc != TR_TICK_OK)
            return rc;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            if (dust_zero_vel_if_nan(slot) != 0)
                return dummy_fail(sim, "velocity", 20848u);
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", 20849u);
            if (dust_vel_mul(slot, 0.1f) != 0)
                return dummy_fail(sim, "velocity", 20851u);
            if (dust_set_f32(slot, "scale", 1.5f) != 0)
                return dummy_fail(sim, "scale", 20852u);
            nf = rng_next_float(sim, 20854u);
            if (dust_vel_add(slot, proj->velocity.x * nf, proj->velocity.y * nf) != 0)
                return dummy_fail(sim, "velocity", 20854u);
            value3.a = (uint8_t)(value3.a / 4);
            if (dust_set_color(slot, value3.r, value3.g, value3.b, value3.a) != 0)
                return dummy_fail(sim, "color", 20855u);
            if (dust_set_i32(slot, "alpha", 100) != 0)
                return dummy_fail(sim, "alpha", 20857u);
            if (dust_set_bool(slot, "noLight", 1) != 0)
                return dummy_fail(sim, "noLight", 20858u);
        }
    }
    return TR_TICK_OK;
}
