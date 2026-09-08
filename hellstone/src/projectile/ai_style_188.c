/* Exact port of Projectile.VanillaAI aiStyle 188 (LightsBane).
 * Oracle: Projectile.cs 28797-28799 dispatch and AI_188_LightsBane at
 * 29724-29753. Census ai_styles.json projectile style=188 type 974.
 * Unknown types fail closed.
 *
 * PlaySound is a no-op under the headless stub (SoundEngine.TML.cs 36-38)
 * and under Main.dedServ. Dust.NewDust screen-culls before its own RNG
 * (Dust.cs 161-165); NewDustPerfect still writes Main.dust[6000] and the
 * caller writes noGravity / noLight / noLightEmittence. NextFloatDirection
 * and NextFloat in the velocity argument always run when num2 is in [0, 1].
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style188_types[] = { 974 };

int tr_projectile_style188_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style188_types) / sizeof(k_style188_types[0]); i++) {
        if (k_style188_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 29748. */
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

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center getter. Entity.cs 76-77. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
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

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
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

static int dust_dummy_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                              tr_tick_vec2_t vel)
{
    /* NewDustPerfect writes Main.dust[6000] after a culled NewDust.
     * Dust.cs 98-105. Caller then sets noGravity / noLight. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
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
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x = pos.x;
    v->u.vec2.y = pos.y;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "noLight");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noLight");
    v->b = 1;
    v = ck_obj_field(slot, "noLightEmittence");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noLightEmittence");
    v->b = 1;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_188(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t from;
    tr_tick_vec2_t to;
    tr_tick_vec2_t dust_pos;
    tr_tick_vec2_t dust_vel;
    float f;
    float num;
    float num2;
    float amount;
    float dir;
    float nf;
    float ang;
    int rc;

    if (!tr_projectile_style188_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_188 type=%d Projectile.cs 29724",
                                (int)proj->type);
    }

    /* Projectile.cs 29726-29731. PlaySound is a no-op; soundDelay still
     * becomes -1. Volume multiply is skipped when the instance is null. */
    if (proj->sound_delay == 0)
        proj->sound_delay = -1;

    /* Projectile.cs 29733-29741. */
    proj->scale = proj->ai[0];
    proj->local_ai[0] += 1.0f;
    proj->frame_counter += 1;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame += 1;
        if (proj->frame >= 12)
            return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 29743-29747. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x);
    f = proj->rotation;
    num = 46.0f * proj->scale;
    vector = to_rotation_vector2(f);
    num2 = proj->local_ai[0] / 36.0f * 4.0f;
    if (num2 < 0.0f || num2 > 1.0f)
        return TR_TICK_OK;

    /* Projectile.cs 29748-29751. Argument RNG before NewDustPerfect. */
    center = proj_center(proj);
    from.x = center.x - vector.x * num;
    from.y = center.y - vector.y * num;
    to.x = center.x + vector.x * num;
    to.y = center.y + vector.y * num;
    amount = proj->local_ai[0] / 36.0f;
    dust_pos.x = math_lerp(from.x, to.x, amount);
    dust_pos.y = math_lerp(from.y, to.y, amount);
    dir = rng_next_float_direction(sim, 29748u);
    ang = k_pi() * 2.0f * dir * 0.02f;
    dust_vel = vec_rotated_by(vector, (double)ang);
    nf = rng_next_float(sim, 29748u);
    dust_vel.x = dust_vel.x * 8.0f * nf;
    dust_vel.y = dust_vel.y * 8.0f * nf;
    if (dust_on_screen(sim, dust_pos.x, dust_pos.y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen Projectile.cs 29748");
    }
    rc = dust_dummy_perfect(sim, dust_pos, dust_vel);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
