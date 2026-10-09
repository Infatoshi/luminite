/* Exact port of Projectile.VanillaAI aiStyle 186 (PrincessWeapon).
 * Oracle: Projectile.cs 28791-28793 dispatch and AI_186_PrincessWeapon at
 * 30055-30163. Census ai_styles.json projectile style=186 type 950
 * (Resonance Scepter bolt). Unknown types fail closed.
 *
 * ai[0] is a 60-tick lifetime. Opacity, scale, and localAI[0] are written
 * every live tick. Dust.NewDust screen-culls before RNG (Dust.cs 161-165);
 * later writes still land on Main.dust[6000]. ParticleOrchestrator is
 * clientOnly and netMode is 0, so Spawn_PrincessWeapon still consumes
 * Main.rand; PrettySparkleParticle is presentation and is not stored.
 * Lighting and sound are absent. Type 950 is tileCollide=false; movement,
 * timeLeft, and Kill live in the Update shell.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style186_supported_type(int32_t type)
{
    return type == 950;
}

static double k_pi(void)
{
    return 3.14159265358979323846;
}

static float two_pi_f(void)
{
    /* (float)Math.PI * 2f. Utils.cs 762 default and Projectile.cs 30083. */
    return (float)k_pi() * 2.0f;
}

static float half_pi_f(void)
{
    /* (float)Math.PI / 2f. Projectile.cs 30135. */
    return (float)k_pi() / 2.0f;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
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

static float math_helper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. */
    return a + (b - a) * t;
}

static float remap(float v, float from_min, float from_max, float to_min,
                   float to_max)
{
    /* Utils.Remap(..., clamped: true). Utils.cs 224. */
    return math_helper_lerp(to_min, to_max, get_lerp_value(from_min, from_max, v));
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t center_of(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 77-78. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static tr_tick_vec2_t rotated_by(tr_tick_vec2_t v, double radians)
{
    /* Utils.RotatedBy, center default (0,0). Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;
    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static tr_tick_vec2_t vec_mul(tr_tick_vec2_t v, float s)
{
    v.x *= s;
    v.y *= s;
    return v;
}

static tr_tick_vec2_t vec_add(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    a.x += b.x;
    a.y += b.y;
    return a;
}

static tr_tick_vec2_t unit_x_rotated(double radians)
{
    tr_tick_vec2_t x;
    x.x = 1.0f;
    x.y = 0.0f;
    return rotated_by(x, radians);
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float half_w,
                                            float half_h, uint32_t site)
{
    /* UnifiedRandom.NextVector2Circular. Utils.cs 762-763. */
    float theta;
    tr_tick_vec2_t unit;
    float mag;

    theta = 0.0f + two_pi_f() * rng_next_float(sim, site);
    unit = to_rotation_vector2(theta);
    unit.x *= half_w;
    unit.y *= half_h;
    mag = rng_next_float(sim, site);
    return vec_mul(unit, mag);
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
    return tr_ck_obj_field_fast(obj, name);
}

static int dummy_fail(tr_tick_sim_t *sim, const char *field, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", field,
                            (unsigned)site);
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

static int require_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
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

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = v.x;
    f->u.vec2.y = v.y;
    return 0;
}

static int dust_get_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t *out)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2 || !out)
        return -1;
    out->x = f->u.vec2.x;
    out->y = f->u.vec2.y;
    return 0;
}

static int dust_scale_mul(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *f = ck_obj_field(slot, "scale");
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 *= s;
    return 0;
}

static int32_t s_186_ds = 6000;

static int dummy_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         tr_tick_vec2_t pos, tr_tick_vec2_t spin_dir,
                         float scale, float vel_sign, int add_pos, uint32_t site)
{
    /* Culled NewDust then the post-writes in AI_186. Projectile.cs 30088-30097
     * and 30116-30122. vel_sign is -num13 for the first loop and +num13 for
     * the second. */
    tr_ck_value_t *slot;
    tr_tick_vec2_t vel;
    float fade;
    int rc;

    {
        /* newColor = Main.hslToRgb(0.92f, 1f, 0.5f) * Opacity (Projectile.cs
         * 30077); Color * float clamps each channel (FNA Color.cs 1838). */
        uint8_t hr, hg, hb;
        float op = 1.0f - (float)proj->alpha / 255.0f;
        int32_t cr, cg, cb, ca;

        tr_projectile_hsl_full_sat_half_lum(0.92f, &hr, &hg, &hb);
        cr = tr_f32_to_i32((float)hr * op);
        cg = tr_f32_to_i32((float)hg * op);
        cb = tr_f32_to_i32((float)hb * op);
        ca = tr_f32_to_i32(255.0f * op);
        cr = cr < 0 ? 0 : cr > 255 ? 255 : cr;
        cg = cg < 0 ? 0 : cg > 255 ? 255 : cg;
        cb = cb < 0 ? 0 : cb > 255 ? 255 : cb;
        ca = ca < 0 ? 0 : ca > 255 ? 255 : ca;
        s_186_ds = 6000;
        rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 267, 0.0f, 0.0f, 0, (uint8_t)cr,
                             (uint8_t)cg, (uint8_t)cb, (uint8_t)ca, 1.0f, &s_186_ds);
        if (rc != TR_TICK_OK)
            return rc;
        slot = tr_npc_dust_obj(sim, s_186_ds);
    }
    fade = rng_next_float(sim, site) * 1.2f * scale;
    vel = vec_mul(spin_dir, scale * vel_sign);
    if (!slot)
        return TR_TICK_OK;
    if (dust_set_vec2(slot, "position", pos) != 0)
        return dummy_fail(sim, "position", site);
    if (dust_set_bool(slot, "noGravity", 1) != 0)
        return dummy_fail(sim, "noGravity", site);
    if (dust_set_f32(slot, "scale", 0.3f) != 0)
        return dummy_fail(sim, "scale", site);
    if (dust_set_f32(slot, "fadeIn", fade) != 0)
        return dummy_fail(sim, "fadeIn", site);
    if (dust_set_vec2(slot, "velocity", vel) != 0)
        return dummy_fail(sim, "velocity", site);
    if (dust_scale_mul(slot, scale) != 0)
        return dummy_fail(sim, "scale", site);
    if (add_pos) {
        vel.x += proj->velocity.x * 0.5f;
        vel.y += proj->velocity.y * 0.5f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
        pos.x += vel.x * -5.0f;
        pos.y += vel.y * -5.0f;
        if (dust_set_vec2(slot, "position", pos) != 0)
            return dummy_fail(sim, "position", site);
    } else {
        vel.x = proj->velocity.x * 0.5f;
        vel.y = proj->velocity.y * 0.5f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
    }
    if (s_186_ds != 6000) {
        /* Dust.CloneDust; scale /= 2, fadeIn *= 0.85, white. Projectile.cs 30097-30102. */
        int32_t cl = s_186_ds;
        tr_ck_value_t *o;

        rc = tr_npc_dust_clone(sim, s_186_ds, &cl);
        if (rc != TR_TICK_OK)
            return rc;
        o = tr_npc_dust_obj(sim, cl);
        if (!o)
            return dummy_fail(sim, "clone", site);
        {
            tr_ck_value_t *v = ck_obj_field(o, "scale");

            if (!v || v->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "clone scale", site);
            v->u.f32 /= 2.0f;
            v = ck_obj_field(o, "fadeIn");
            if (!v || v->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "clone fadeIn", site);
            v->u.f32 *= 0.85f;
        }
        rc = tr_npc_dust_set_color(sim, cl, "color", 255, 255, 255, 255);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int spawn_princess_weapon(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                 tr_tick_vec2_t movement, uint32_t site)
{
    /* ParticleOrchestrator.Spawn_PrincessWeapon. ParticleOrchestrator.cs
     * 1113-1163. PrettySparkleParticle is presentation. Dust.NewDust is
     * culled off-screen; dummy writes still land. */
    float num2;
    float num3;
    int i;
    int rc;
    tr_ck_value_t *slot;


    /* num = NextFloat() * twoPi. Sparkle only. */
    (void)rng_next_float(sim, site);
    num2 = 1.0f;
    for (num3 = 0.0f; num3 < 1.0f; num3 += 1.0f / num2) {
        (void)rng_next_float(sim, site);
        (void)rng_next_float(sim, site);
        (void)rng_next_float(sim, site);
        (void)next_vector2_circular(sim, 8.0f, 8.0f, site);
        (void)rng_next_float(sim, site);
        (void)rng_next_float(sim, site);
    }
    for (i = 0; i < 2; i++) {
        /* ParticleOrchestrator.cs 1150-1162: NewDust with the hsl colour,
         * velocity/position writes, then CloneDust. */
        tr_tick_vec2_t vel;
        tr_tick_vec2_t add;
        tr_tick_vec2_t cur;
        float nf;
        float hue = fmodf(0.92f + rng_next_float(sim, site) * 0.02f, 1.0f);
        float lum = 0.4f + rng_next_float(sim, site) * 0.25f;
        uint8_t cr, cg, cb;
        int32_t ds = 6000;

        tr_projectile_hsl_to_rgb(hue, 1.0f, lum, &cr, &cg, &cb);
        rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 267, 0.0f, 0.0f, 0, cr, cg, cb, 255, 1.0f,
                             &ds);
        if (rc != TR_TICK_OK)
            return rc;
        slot = tr_npc_dust_obj(sim, ds);
        if (!slot)
            return dummy_fail(sim, "slot", site);
        vel = next_vector2_circular(sim, 2.0f, 2.0f, site);
        nf = rng_next_float(sim, site);
        vel = vec_add(vel, vec_mul(movement, (0.5f + 0.5f * nf) * 1.4f));
        if (dust_set_vec2(slot, "velocity", vel) != 0
            || dust_set_bool(slot, "noGravity", 1) != 0
            || dust_set_f32(slot, "scale", 0.1f) != 0
            || dust_get_vec2(slot, "position", &cur) != 0)
            return dummy_fail(sim, "writes", site);
        add = next_vector2_circular(sim, 16.0f, 16.0f, site);
        cur = vec_add(cur, add);
        if (dust_set_vec2(slot, "position", cur) != 0
            || dust_set_vec2(slot, "velocity", movement) != 0)
            return dummy_fail(sim, "writes", site);
        if (ds != 6000) {
            int32_t cl = ds;
            tr_ck_value_t *v;

            rc = tr_npc_dust_clone(sim, ds, &cl);
            if (rc != TR_TICK_OK)
                return rc;
            slot = tr_npc_dust_obj(sim, cl);
            if (!slot)
                return dummy_fail(sim, "clone", site);
            v = ck_obj_field(slot, "scale");
            if (!v || v->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "clone scale", site);
            v->u.f32 /= 2.0f;
            v = ck_obj_field(slot, "fadeIn");
            if (!v || v->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "clone fadeIn", site);
            v->u.f32 *= 0.75f;
            rc = tr_npc_dust_set_color(sim, cl, "color", 255, 255, 255, 255);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_186(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float num6;
    float num7;
    float num8;
    float num9;
    float num10;
    float num12;
    float num13;
    int32_t num11;
    int i;
    int j;
    float num16;
    int rc;
    tr_tick_vec2_t c;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 186 has no sim");
    if (!tr_projectile_style186_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_186 type=%d Projectile.cs 30055",
                                (int)proj->type);
    }

    /* Projectile.cs 30057-30062. */
    num = 60.0f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= num)
        return tr_projectile_kill(sim, proj);

    /* Projectile.cs 30064-30075. */
    set_opacity(proj, remap(proj->ai[0], 0.0f, num, 1.0f, 0.0f));
    num2 = proj->ai[0] / num;
    num3 = 1.0f - (1.0f - num2) * (1.0f - num2);
    num4 = 1.0f - (1.0f - num3) * (1.0f - num3);
    num5 = remap(proj->ai[0], num - 15.0f, num, 0.0f, 1.0f);
    num6 = num5 * num5;
    num7 = 1.0f - num6;
    proj->scale = (0.4f + 0.6f * num4) * num7;
    num8 = remap(proj->ai[0], 20.0f, num, 0.0f, 1.0f);
    num9 = 1.0f - (1.0f - num8) * (1.0f - num8);
    num10 = 1.0f - (1.0f - num9) * (1.0f - num9);
    proj->local_ai[0] = (0.4f + 0.6f * num10) * num7;
    num11 = proj->width / 2;
    num12 = 6.0f;
    num13 = 2.0f;
    c = center_of(proj);

    if (num2 < 0.9f) {
        for (i = 0; i < 3; i++) {
            tr_tick_vec2_t vector;
            tr_tick_vec2_t vector2;
            tr_tick_vec2_t vector3;
            tr_tick_vec2_t vector4;
            if (tr_rng_next_max(&sim->main_rand, 2, 30082u) != 0)
                continue;
            vector = unit_x_rotated((double)(rng_next_float(sim, 30083u) * two_pi_f()));
            vector2 = vec_mul(vector, (float)num11 * proj->scale);
            vector3 = vec_add(c, vector2);
            vector4 = rotated_by(vector, 0.7853981852531433);
            vector3 = vec_add(vector3, vec_mul(vector4, num12));
            rc = dummy_ai_dust(sim, proj, vector3, vector4, proj->scale,
                               0.0f - num13, 1, 30088u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (num2 < 0.9f) {
        for (j = 0; j < 3; j++) {
            tr_tick_vec2_t vector5;
            tr_tick_vec2_t vector6;
            tr_tick_vec2_t vector7;
            tr_tick_vec2_t vector8;
            if (tr_rng_next_max(&sim->main_rand, 2, 30109u) != 0)
                continue;
            vector5 = unit_x_rotated((double)(rng_next_float(sim, 30110u) * two_pi_f()));
            vector6 = vec_mul(vector5, (float)num11 * proj->scale);
            vector7 = vec_add(c, vector6);
            vector8 = rotated_by(vector5, 0.7853981852531433);
            vector7 = vec_add(vector7, vec_mul(vector8, 0.0f - num12));
            rc = dummy_ai_dust(sim, proj, vector7, vector8, proj->scale,
                               num13, 0, 30115u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (num2 < 0.95f) {
        for (num16 = 0.0f; num16 < 0.8f; num16 += 1.0f) {
            tr_tick_vec2_t vector9;
            tr_tick_vec2_t world;
            float ang;
            if (tr_rng_next_max(&sim->main_rand, 4, 30135u) != 0)
                continue;
            ang = rng_next_float(sim, 30136u) * two_pi_f() + half_pi_f();
            vector9 = vec_mul(unit_x_rotated((double)ang),
                              (float)num11 * proj->scale);
            world = vec_add(c, vector9);
            rc = spawn_princess_weapon(sim, world, proj->velocity, 30138u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->ai[0] == num - 10.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_186 ai[0]==50 ParticleOrchestrator Projectile.cs 30146");
    }
    return TR_TICK_OK;
}
