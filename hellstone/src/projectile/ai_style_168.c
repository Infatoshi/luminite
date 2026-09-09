/* Exact port of Projectile.VanillaAI aiStyle 168 (ProjAIStyleID.FirstFractal).
 * Oracle: Projectile.cs 28737-28739 dispatch and AI_168_FirstFractal at
 * 33297-33328. Census ai_styles.json projectile style=168 type 857.
 * Unknown types fail closed.
 *
 * localAI[0] is the swing timer (Kill at >= 59). velocity.RotatedBy(ai[0])
 * is the per-update turn. Opacity, direction, spriteDirection, and rotation
 * follow the oracle float order. Dust.NewDustPerfect is screen-culled
 * before its own RNG (Dust.cs 161-165); Main.rand.Next(15) and NextFloat
 * still run, and culled writes land on Main.dust[6000]. Sound and light
 * are absent from this body. Kill visuals are empty for type 857.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style168_types[] = { 857 };

int tr_projectile_style168_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style168_types) / sizeof(k_style168_types[0]); i++) {
        if (k_style168_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 33313. */
    return (float)3.14159265358979323846;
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

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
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

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "dust dummy has no checkpoint");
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
                                "Main.dust missing for dummy write Dust.cs 164");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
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

static int dust_set_scale(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = s;
    return 0;
}

static int dust_set_nogravity(tr_ck_value_t *slot)
{
    tr_ck_value_t *v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = 1u;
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

static int dust_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 73-74. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static int first_fractal_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33317-33326. Next(15) always; NextFloat only on hit.
     * GetFirstFractalColor / Color.Lerp have no RNG. NewDustPerfect is
     * culled off-screen; post-call writes still land on dust[6000]. */
    tr_tick_vec2_t center;
    tr_ck_value_t *slot = NULL;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 15, 33320u) != 0)
        return TR_TICK_OK;

    (void)rng_next_float(sim, 33321u);

    center = proj_center(proj);
    if (dust_on_screen(sim, center)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_168 Dust.NewDustPerfect on-screen Projectile.cs 33321");
    }

    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_pos(slot, center.x, center.y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs 33321");
    if (dust_set_scale(slot, 0.7f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs 33322");
    if (dust_set_nogravity(slot) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 33323");
    if (dust_mul_vel(slot, 0.5f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 33324");
    if (dust_add_vel(slot, proj->velocity.x * 2.0f, proj->velocity.y * 2.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 33325");
    return TR_TICK_OK;
}

int tr_projectile_ai_style_168(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    float opacity;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 168 has no sim");
    if (!tr_projectile_style168_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_168 type=%d Projectile.cs 33297",
                                (int)proj->type);
    }

    /* Projectile.cs 33298-33301. */
    num = 60.0f;
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= num - 1.0f)
        return tr_projectile_kill(sim, proj);

    /* Projectile.cs 33304-33307. */
    if (proj->frame_counter == 0) {
        proj->frame_counter = 1;
        proj->frame = tr_rng_next_max(&sim->main_rand, 15, 33306u);
    }

    /* Projectile.cs 33309. ai[0] promotes to double for RotatedBy. */
    proj->velocity = vec_rotated_by(proj->velocity, (double)proj->ai[0]);

    /* Projectile.cs 33310. GetLerpValue(0, 12) * GetLerpValue(60, 48). */
    opacity = get_lerp_value(0.0f, 12.0f, proj->local_ai[0])
        * get_lerp_value(num, num - 12.0f, proj->local_ai[0]);
    set_opacity(proj, opacity);

    /* Projectile.cs 33311-33315. velocity.X > 0 is +1, else -1. */
    proj->direction = (proj->velocity.x > 0.0f) ? 1 : -1;
    proj->sprite_direction = proj->direction;
    proj->rotation = k_pi() / 4.0f * (float)proj->sprite_direction
        + vec2_to_rotation(proj->velocity.x, proj->velocity.y);
    if (proj->sprite_direction == -1)
        proj->rotation += k_pi();

    /* Projectile.cs 33317-33326. Discarded Center-5 vector has no writes. */
    if (proj->local_ai[0] > 7.0f) {
        rc = first_fractal_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
