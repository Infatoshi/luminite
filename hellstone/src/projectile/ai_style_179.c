/* Exact port of Projectile.VanillaAI aiStyle 179 (ProjAIStyleID.EtherealLance).
 * Oracle: Projectile.cs 28770-28772 dispatch and AI_179_FairyQueenLance at
 * 32043-32066. Census ai_styles.json projectile style=179 type 919
 * (FairyQueenLance). Unknown types fail closed.
 *
 * localAI[0] is the telegraph timer. At 60 the lance launches along
 * ai[0].ToRotationVector2() * 40. Dust.NewDustPerfect (type 267) is
 * screen-culled before NewDust RNG; dummy writes still land on
 * Main.dust[6000]. Lighting and sound are absent from this body.
 * localAI[0] >= 360 Kill is ported; default timeLeft 240 dies first.
 */

#include "terraria/projectile/projectile_ai.h"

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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **out)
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
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float value)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = value;
    return 0;
}

static int dust_mul_f32(tr_ck_value_t *slot, const char *name, float mul)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 *= mul;
    return 0;
}

static int dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t value)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_I32)
        return -1;
    v->u.i32 = value;
    return 0;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int value)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = value ? 1u : 0u;
    return 0;
}

static int dust_set_color(tr_ck_value_t *slot, uint8_t r, uint8_t g, uint8_t b,
                          uint8_t a)
{
    tr_ck_value_t *v = ck_obj_field(slot, "color");
    if (!v || v->kind != TR_CK_KIND_COLOR)
        return -1;
    v->u.color.r = r;
    v->u.color.g = g;
    v->u.color.b = b;
    v->u.color.a = a;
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
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_171_GetColor night hslToRgb Projectile.cs 32513");
}

static int lance_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_ck_value_t *slot;
    float amount;
    uint8_t cr;
    uint8_t cg;
    uint8_t cb;
    uint8_t ca;
    uint8_t lr;
    uint8_t lg;
    uint8_t lb;
    uint8_t la;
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
    if (dust_on_screen(sim, center)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen Projectile.cs 32049");
    }

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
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
