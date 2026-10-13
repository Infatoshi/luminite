/* Exact port of Projectile.VanillaAI aiStyle 168 (ProjAIStyleID.FirstFractal).
 * Oracle: Projectile.cs 28737-28739 dispatch and AI_168_FirstFractal at
 * 33297-33328. Census ai_styles.json projectile style=168 type 857.
 * Unknown types fail closed.
 *
 * localAI[0] is the swing timer (Kill at >= 59). velocity.RotatedBy(ai[0])
 * is the per-update turn. Opacity, direction, spriteDirection, and rotation
 * follow the oracle float order. Dust.NewDustPerfect is real. Sound and light
 * are absent from this body. Kill visuals are empty for type 857.
 */

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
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
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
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

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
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
     * GetFirstFractalColor / Color.Lerp have no RNG. */
    tr_tick_vec2_t center;
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 15, 33320u) != 0)
        return TR_TICK_OK;

    {
        /* Color.Lerp(GetFirstFractalColor(), White, NextFloat() * 0.3f).
         * Projectile.cs 50635, FNA Color.cs 1716-1724. */
        float amount = rng_next_float(sim, 33321u) * 0.3f;
        uint8_t c[3];
        uint8_t out[3];
        int k;
        ds = 6000;

        tr_projectile_hsl_full_sat_half_lum(proj->ai[1], &c[0], &c[1], &c[2]);
        if (amount < 0.0f)
            amount = 0.0f;
        if (amount > 1.0f)
            amount = 1.0f;
        for (k = 0; k < 3; k++) {
            int32_t n = (int32_t)((float)c[k] + (255.0f - (float)c[k]) * amount);

            out[k] = (uint8_t)(n < 0 ? 0 : n > 255 ? 255 : n);
        }
        center = proj_center(proj);
        rc = tr_npc_dust_new(sim, center.x, center.y, 0, 0, 278, 0.0f, 0.0f, 100, out[0], out[1],
                             out[2], 255, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        slot = tr_npc_dust_obj(sim, ds);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust Projectile.cs 33321");
    }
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
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, ds);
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
