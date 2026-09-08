/* Exact port of Projectile.VanillaAI aiStyle 189 (Volcano).
 * Oracle: Projectile.cs 28800-28802 dispatch and AI_189_Volcano at
 * 29755-29821. Census ai_styles.json projectile style=189 type 978.
 *
 * Supported type: 978 (Volcano eruption). Other types fail closed.
 * Argument RNG for NewDustPerfect / NewGorePerfect always runs. Dust.NewDust
 * screen-culls before its own RNG (netMode is 0 so the dedicated-server
 * early return is skipped); culled calls still write Main.dust[6000].
 * Gore.NewGore runs (netMode 0). SoundEngine.PlaySound is skipped under
 * Main.dedServ. customData is presentation and is not captured.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style189_types[] = { 978 };
static const int32_t k_dust_types[] = { 6, 259, 158 };

int tr_projectile_style189_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style189_types) / sizeof(k_style189_types[0]); i++) {
        if (k_style189_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    return (float)3.14159265358979323846;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection. Utils.cs 755. */
    return rng_next_float(sim, site) * 2.0f - 1.0f;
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

static float math_helper_lerp(float a, float b, float amount)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * amount;
}

static float utils_remap(float from_value, float from_min, float from_max,
                         float to_min, float to_max)
{
    /* Utils.Remap clamped default. Utils.cs 224. */
    return math_helper_lerp(to_min, to_max,
                            get_lerp_value(from_min, from_max, from_value));
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t center_of(const tr_tick_projectile_t *p)
{
    /* Entity.Center. Entity.cs 75-78. Integer half-size. */
    return vec2(p->position.x + (float)(p->width / 2),
                p->position.y + (float)(p->height / 2));
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular via NextVector2Unit. Utils.cs 762-763. */
    float ang;
    float mag;
    tr_tick_vec2_t u;

    ang = k_pi() * 2.0f * rng_next_float(sim, site);
    u.x = (float)cos((double)ang);
    u.y = (float)sin((double)ang);
    mag = rng_next_float(sim, site);
    return vec2(u.x * hw * mag, u.y * hh * mag);
}

static float vec_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. 1f / (float)Sqrt(x*x+y*y). */
    float val;
    val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    return vec2(v.x * val, v.y * val);
}

static tr_tick_vec2_t direction_from(const tr_tick_projectile_t *p,
                                     tr_tick_vec2_t source)
{
    /* Entity.DirectionFrom. Entity.cs 182. */
    tr_tick_vec2_t c = center_of(p);
    return vec_normalize(vec2(c.x - source.x, c.y - source.y));
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; NewDustPerfect writes Main.dust[6000]. */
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
                                "Main.dust missing for NewDustPerfect Dust.cs 100");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_pos_vel(tr_ck_value_t *slot, tr_tick_vec2_t pos, tr_tick_vec2_t vel)
{
    tr_ck_value_t *p;
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    p = ck_obj_field(slot, "position");
    if (!p || p->kind != TR_CK_KIND_VEC2)
        return -1;
    p->u.vec2.x = pos.x;
    p->u.vec2.y = pos.y;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    return 0;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = s;
    return 0;
}

static int dust_mul_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 *= s;
    return 0;
}

static int dust_mul_vel(tr_ck_value_t *slot, float sx, float sy)
{
    tr_ck_value_t *v;
    if (!slot)
        return 0;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= sx;
    v->u.vec2.y *= sy;
    return 0;
}

static int require_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int new_dust_perfect_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   tr_tick_vec2_t vel, uint32_t site,
                                   tr_ck_value_t **slot_out)
{
    int rc;
    tr_ck_value_t *slot;

    rc = require_culled(sim, pos, site);
    if (rc != TR_TICK_OK)
        return rc;
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_pos_vel(slot, pos, vel) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] pos/vel Dust.cs 101");
    if (slot_out)
        *slot_out = slot;
    return TR_TICK_OK;
}

static int gore_new_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                            tr_tick_vec2_t vel, int32_t type)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    float jx;
    float jy;

    /* Gore.NewGorePerfect. Gore.cs 1063-1068 then NewGore 1092-1151.
     * netMode 2 would return 600 before RNG; identity netMode is 0.
     * ChildSafety.Disabled is true. Perfect overwrites pos/vel after jitter. */
    if (type <= 0)
        return TR_TICK_OK;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "gore has no checkpoint");
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 29790");
    arr = &f->value;
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;
        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (num == 600) {
        /* Gore.cs 1118-1119. No jitter RNG. Perfect still writes the dummy. */
        if (arr->n > 600 && arr->u.seq.items[600].kind == TR_CK_KIND_OBJECT) {
            obj = &arr->u.seq.items[600];
            ck_set_vec2(obj, "position", pos.x, pos.y);
            ck_set_vec2(obj, "velocity", vel.x, vel.y);
        }
        return TR_TICK_OK;
    }
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", pos.x, pos.y);
    jy = vel.y;
    jx = vel.x;
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    jy -= (float)dy * 0.1f;
    jx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", jx, jy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", 1.0f);
    if (type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    /* NewGorePerfect overwrites the jittered velocity. Gore.cs 1066-1067. */
    ck_set_vec2(obj, "position", pos.x, pos.y);
    ck_set_vec2(obj, "velocity", vel.x, vel.y);
    return TR_TICK_OK;
}

static int select_dust_type(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.SelectRandom<int>(Main.rand, 6, 259, 158). Utils.cs 1441. */
    int32_t idx = tr_rng_next_max(&sim->main_rand, 3, site);
    if (idx < 0 || idx > 2)
        idx = 0;
    return k_dust_types[idx];
}

static tr_tick_vec2_t burst_velocity_once(tr_tick_sim_t *sim, tr_tick_vec2_t vel,
                                          float angle_scale, float min_s, float span,
                                          uint32_t site)
{
    /* velocity.RotatedBy(NextFloatDirection * pi/4 * angle_scale) * (min_s + span * NextFloat). */
    float ang;
    float mag;
    tr_tick_vec2_t r;
    ang = rng_next_float_direction(sim, site) * (k_pi() / 4.0f) * angle_scale;
    mag = min_s + span * rng_next_float(sim, site);
    r = vec_rotated_by(vel, (double)ang);
    return vec2(r.x * mag, r.y * mag);
}

int tr_projectile_ai_style_189(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    float alpha_f;
    tr_tick_vec2_t center;
    int rc;
    int i;
    int32_t num4;
    tr_ck_value_t *slot;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 189 has no sim");
    if (!tr_projectile_style189_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 189 type=%d Projectile.cs 29755",
                                (int)proj->type);
    }

    /* Projectile.cs 29757-29760. PlaySound skipped under Main.dedServ. */
    if (proj->sound_delay == 0)
        proj->sound_delay = -1;

    /* Projectile.cs 29762-29766. */
    alpha_f = 255.0f * (1.0f
        - utils_remap(proj->ai[0], 0.0f, 2.0f, 0.0f, 1.0f)
            * utils_remap(proj->ai[0], 6.0f, 10.0f, 1.0f, 0.0f));
    proj->alpha = tr_f32_to_i32(alpha_f);
    num = 8.0f;
    proj->scale = 1.0f + 1.0f * (proj->ai[0] / 15.0f);

    /* Projectile.cs 29767-29773. */
    proj->frame_counter++;
    if (proj->frame_counter >= 2) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= 5)
            return tr_projectile_kill(sim, proj);
    }

    proj->ai[0] += 1.0f;
    center = center_of(proj);

    if (proj->ai[0] == 1.0f) {
        /* Projectile.cs 29776-29791. */
        for (i = 0; i < 20; i++) {
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            tr_tick_vec2_t off;
            (void)select_dust_type(sim, 29778u);
            off = next_vector2_circular(sim, num, num, 29778u);
            pos = vec2(center.x + off.x, center.y + off.y);
            vel = burst_velocity_once(sim, proj->velocity, 0.6f, 2.0f, 5.0f, 29778u);
            (void)rng_next_float(sim, 29778u);
            rc = new_dust_perfect_culled(sim, pos, vel, 29778u, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }

        num4 = tr_rng_next_range(&sim->main_rand, 3, 7, 29781u);
        for (i = 0; i < num4 * 5; i++) {
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            tr_tick_vec2_t off;
            off = next_vector2_circular(sim, num, num, 29783u);
            pos = vec2(center.x + off.x, center.y + off.y);
            vel = burst_velocity_once(sim, proj->velocity, 0.6f, 2.0f, 5.0f, 29783u);
            (void)rng_next_float(sim, 29783u);
            rc = new_dust_perfect_culled(sim, pos, vel, 29783u, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity Projectile.cs 29785");
            if (dust_mul_vel(slot, 3.0f, 3.0f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Projectile.cs 29786");
        }

        for (i = 0; i < num4; i++) {
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            tr_tick_vec2_t off;
            int32_t gtype;
            off = next_vector2_circular(sim, num, num, 29790u);
            pos = vec2(center.x + off.x - 16.0f, center.y + off.y - 16.0f);
            vel = burst_velocity_once(sim, proj->velocity, 0.6f, 0.0f, 4.0f, 29790u);
            gtype = 61 + tr_rng_next_max(&sim->main_rand, 3, 29790u);
            rc = gore_new_perfect(sim, pos, vel, gtype);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 29794-29810. */
    for (i = 0; i < 2; i++) {
        if (tr_rng_next_max(&sim->main_rand, 3, 29795u) < 2) {
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            tr_tick_vec2_t off;
            tr_tick_vec2_t dir;
            float len;
            off = next_vector2_circular(sim, num, num, 29795u);
            pos = vec2(center.x + off.x, center.y + off.y);
            vel = burst_velocity_once(sim, proj->velocity, 1.0f, 1.5f, 2.0f, 29795u);
            rc = new_dust_perfect_culled(sim, pos, vel, 29795u, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity Projectile.cs 29797");
            if (dust_set_f32(slot, "fadeIn", 1.0f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].fadeIn Projectile.cs 29798");
            if (tr_rng_next_max(&sim->main_rand, 6, 29798u) < 3) {
                if (dust_set_bool(slot, "noGravity", 0) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].noGravity Projectile.cs 29800");
                if (dust_set_bool(slot, "noLight", 1) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].noLight Projectile.cs 29801");
                if (dust_set_f32(slot, "fadeIn", 0.4f) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].fadeIn Projectile.cs 29802");
                if (dust_mul_f32(slot, "scale", 0.3f) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].scale Projectile.cs 29803");
            } else {
                dir = direction_from(proj, pos);
                len = vec_len(vel);
                vel = vec2(dir.x * len * 0.25f, dir.y * len * 0.25f);
                if (dust_set_pos_vel(slot, pos, vel) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000].velocity Projectile.cs 29806");
            }
        }
    }

    /* Projectile.cs 29813-29820. */
    for (i = 0; i < 2; i++) {
        if (!(rng_next_float(sim, 29814u) < 0.5f)) {
            tr_tick_vec2_t pos;
            tr_tick_vec2_t vel;
            tr_tick_vec2_t off;
            (void)select_dust_type(sim, 29815u);
            off = next_vector2_circular(sim, num, num, 29815u);
            pos = vec2(center.x + off.x, center.y + off.y);
            vel = burst_velocity_once(sim, proj->velocity, 0.5f, 1.0f, 2.0f, 29815u);
            (void)rng_next_float(sim, 29815u);
            rc = new_dust_perfect_culled(sim, pos, vel, 29815u, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_mul_vel(slot, 0.6f, 1.5f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Projectile.cs 29817");
        }
    }
    return TR_TICK_OK;
}
