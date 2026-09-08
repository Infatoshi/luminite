/* Exact port of Projectile.VanillaAI aiStyle 157 (ProjAIStyleID.SharpTears).
 * Oracle: Projectile.cs 28704-28706 dispatch, AI_157_SharpTears 36040-36118,
 * Kill dust 50859-50877. Census ai_styles.json projectile style=157 types
 * 756 (Blood Thorn) and 961 (Deerclops ice spike). Unknown types fail
 * closed. Dust.NewDust screen-culls before RNG; NewDustPerfect still writes
 * Main.dust[6000]. PlaySound and Lighting.AddLight are skipped under
 * Main.dedServ / TerraRL_Headless.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style157_types[] = { 756, 961 };

int tr_projectile_style157_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style157_types) / sizeof(k_style157_types[0]); i++) {
        if (k_style157_types[i] == type)
            return 1;
    }
    return 0;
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

static float math_helper_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs. */
    return a + (b - a) * t;
}

static float get_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 456-458. */
    return 1.0f - (float)proj->alpha / 255.0f;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 459-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t entity_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center getter. Entity.cs 75-78. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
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

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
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
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDustPerfect Dust.cs 100");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_pos_vel(tr_ck_value_t *slot, tr_tick_vec2_t pos, tr_tick_vec2_t vel)
{
    tr_ck_value_t *p = ck_obj_field(slot, "position");
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!p || p->kind != TR_CK_KIND_VEC2 || !v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    p->u.vec2.x = pos.x;
    p->u.vec2.y = pos.y;
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    return 0;
}

static int dust_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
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

static int dust_set_scale(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = scale;
    return 0;
}

static int dust_set_fade_in(tr_ck_value_t *slot, float fade)
{
    tr_ck_value_t *v = ck_obj_field(slot, "fadeIn");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = fade;
    return 0;
}

static int dust_set_alpha(tr_ck_value_t *slot, int32_t alpha)
{
    tr_ck_value_t *v = ck_obj_field(slot, "alpha");
    if (!v || v->kind != TR_CK_KIND_I32)
        return -1;
    v->u.i32 = alpha;
    return 0;
}

static int new_dust_perfect_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   tr_tick_vec2_t vel, uint32_t site,
                                   tr_ck_value_t **slot_out)
{
    /* Dust.NewDustPerfect. Dust.cs 98-105. NewDust screen-culls at
     * Dust.cs 161-165 (netMode 0 skips the dedicated-server return). */
    int rc;
    tr_ck_value_t *slot = NULL;

    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_pos_vel(slot, pos, vel) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] pos/vel Projectile.cs %u",
                                (unsigned)site);
    if (slot_out)
        *slot_out = slot;
    return TR_TICK_OK;
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. FNA Vector2.Normalize
     * at Vector2.cs 712-716. */
    float inv;

    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static int style157_first_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t dust_type, float num2, int32_t num3,
                               int32_t num4)
{
    tr_tick_vec2_t center;
    int32_t i;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t circ;
    tr_tick_vec2_t vel;
    tr_tick_vec2_t add;
    float lerp;
    float scale;

    center = entity_center(proj);

    /* Projectile.cs 36073-36077. */
    for (i = 0; i < num3; i++) {
        circ = next_vector2_circular(sim, 24.0f, 24.0f, 36074u);
        pos.x = center.x + circ.x;
        pos.y = center.y + circ.y;
        lerp = math_helper_lerp(0.2f, 0.7f, rng_next_float(sim, 36074u));
        vel.x = proj->velocity.x * num2 * lerp;
        vel.y = proj->velocity.y * num2 * lerp;
        rc = new_dust_perfect_culled(sim, pos, vel, 36074u, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        add = next_vector2_circular(sim, 0.5f, 0.5f, 36075u);
        if (dust_add_vel(slot, add.x, add.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 36075");
        scale = 0.8f + rng_next_float(sim, 36076u) * 0.5f;
        if (dust_set_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 36076");
        (void)dust_type;
    }

    /* Projectile.cs 36079-36084. */
    for (i = 0; i < num4; i++) {
        circ = next_vector2_circular(sim, 24.0f, 24.0f, 36080u);
        pos.x = center.x + circ.x;
        pos.y = center.y + circ.y;
        vel = next_vector2_circular(sim, 2.0f, 2.0f, 36080u);
        lerp = math_helper_lerp(0.2f, 0.5f, rng_next_float(sim, 36080u));
        vel.x += proj->velocity.x * num2 * lerp;
        vel.y += proj->velocity.y * num2 * lerp;
        rc = new_dust_perfect_culled(sim, pos, vel, 36080u, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        add = next_vector2_circular(sim, 0.5f, 0.5f, 36081u);
        if (dust_add_vel(slot, add.x, add.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 36081");
        scale = 0.8f + rng_next_float(sim, 36082u) * 0.5f;
        if (dust_set_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 36082");
        if (dust_set_fade_in(slot, 1.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].fadeIn Projectile.cs 36083");
    }
    return TR_TICK_OK;
}

static int style157_growth_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                int32_t dust_type, float num2, int32_t times,
                                uint32_t site)
{
    tr_tick_vec2_t center;
    int32_t k;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t circ;
    tr_tick_vec2_t vel;
    tr_tick_vec2_t add;
    float lerp;
    float scale;

    center = entity_center(proj);
    for (k = 0; k < times; k++) {
        circ = next_vector2_circular(sim, 16.0f, 16.0f, site);
        pos.x = center.x + circ.x;
        pos.y = center.y + circ.y;
        lerp = math_helper_lerp(0.2f, 0.5f, rng_next_float(sim, site));
        vel.x = proj->velocity.x * num2 * lerp;
        vel.y = proj->velocity.y * num2 * lerp;
        rc = new_dust_perfect_culled(sim, pos, vel, site, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        add = next_vector2_circular(sim, 0.5f, 0.5f, site);
        if (dust_add_vel(slot, add.x, add.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u",
                                    (unsigned)site);
        if (dust_mul_vel(slot, 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity*0.5 Projectile.cs %u",
                                    (unsigned)site);
        scale = 0.8f + rng_next_float(sim, site) * 0.5f;
        if (dust_set_scale(slot, scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs %u",
                                    (unsigned)site);
        (void)dust_type;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_157_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t dir;
    float num;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t circ;
    tr_tick_vec2_t vel;
    float step;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_157 Kill has no sim");
    if (!tr_projectile_style157_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 157 type=%d Projectile.cs 50859",
                                (int)proj->type);
    }

    center = entity_center(proj);
    vec2_safe_normalize(proj->velocity.x, proj->velocity.y, 0.0f, 1.0f,
                        &dir.x, &dir.y);

    if (proj->type == 756) {
        /* Projectile.cs 50859-50867. */
        step = 0.025f;
        for (num = 0.0f; num < 1.0f; num += step) {
            circ = next_vector2_circular(sim, 16.0f, 16.0f, 50861u);
            pos.x = center.x + circ.x * proj->scale
                + dir.x * num * 200.0f * proj->scale;
            pos.y = center.y + circ.y * proj->scale
                + dir.y * num * 200.0f * proj->scale;
            vel = next_vector2_circular(sim, 3.0f, 3.0f, 50861u);
            rc = new_dust_perfect_culled(sim, pos, vel, 50861u, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_add_vel(slot, 0.0f, -0.3f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity.Y Projectile.cs 50862");
            if (dust_add_vel(slot, proj->velocity.x * 0.2f,
                             proj->velocity.y * 0.2f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Projectile.cs 50864");
            if (dust_set_scale(slot, 1.0f) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].scale Projectile.cs 50865");
            if (dust_set_alpha(slot, 100) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].alpha Projectile.cs 50866");
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 50869-50877. Type 961. */
    step = 0.25f;
    for (num = 0.0f; num < 1.0f; num += step) {
        circ = next_vector2_circular(sim, 16.0f, 16.0f, 50871u);
        pos.x = center.x + circ.x * proj->scale
            + dir.x * num * 200.0f * proj->scale;
        pos.y = center.y + circ.y * proj->scale
            + dir.y * num * 200.0f * proj->scale;
        vel = next_vector2_circular(sim, 3.0f, 3.0f, 50871u);
        rc = new_dust_perfect_culled(sim, pos, vel, 50871u, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_add_vel(slot, 0.0f, -0.3f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity.Y Projectile.cs 50872");
        if (dust_add_vel(slot, proj->velocity.x * 0.2f,
                         proj->velocity.y * 0.2f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 50874");
        if (dust_set_scale(slot, 1.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 50875");
        if (dust_set_alpha(slot, 100) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].alpha Projectile.cs 50876");
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_157(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num;
    float num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t max_value;
    int flag;
    int flag2;
    int flag3;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_157 has no sim");
    if (!tr_projectile_style157_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_157 type=%d Projectile.cs 36040",
                                (int)proj->type);
    }

    /* Projectile.cs 36042-36063. */
    num = 5;
    num2 = 1.0f;
    num3 = 30;
    num4 = 30;
    num5 = 2;
    num6 = 2;
    num7 = 20;
    num8 = 30;
    num9 = 35;
    max_value = 6;
    if (proj->type == 961) {
        num = 16;
        num2 = 0.75f;
        num3 = 5;
        num4 = 5;
        num5 = 0;
        num6 = 0;
        num7 = 10;
        num8 = 10;
        num9 = 20;
        max_value = 5;
    }

    flag = proj->ai[0] < (float)num7;
    flag2 = proj->ai[0] >= (float)num8;
    flag3 = proj->ai[0] >= (float)num9;
    proj->ai[0] += 1.0f;

    if (proj->local_ai[0] == 0.0f) {
        proj->local_ai[0] = 1.0f;
        /* velocity.ToRotation. Utils.cs 963. */
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x);
        proj->frame = tr_rng_next_max(&sim->main_rand, max_value, 36072u);
        rc = style157_first_dust(sim, proj, num, num2, num3, num4);
        if (rc != TR_TICK_OK)
            return rc;
        /* SoundEngine.PlaySound skipped under Main.dedServ.
         * Projectile.cs 36086-36089. */
    }

    if (flag) {
        set_opacity(proj, get_opacity(proj) + 0.1f);
        proj->scale = get_opacity(proj) * proj->ai[1];
        rc = style157_growth_dust(sim, proj, num, num2, num5, 36096u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (flag2) {
        set_opacity(proj, get_opacity(proj) - 0.2f);
        rc = style157_growth_dust(sim, proj, num, num2, num6, 36105u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (flag3) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Lighting.AddLight skipped under TerraRL_Headless. Projectile.cs 36116. */
    (void)num;
    return TR_TICK_OK;
}
