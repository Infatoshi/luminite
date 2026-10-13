/* Exact port of Projectile.VanillaAI aiStyle 154 (ProjAIStyleID.VoidBag).
 * Oracle: Projectile.cs 28695-28698 dispatch and AI_154_VoidLens at
 * 36716-36751, plus VoidLensHelper.Update / SpawnVoidLensDust at
 * GameContent/VoidLensHelper.cs 32-69. Census ai_styles.json projectile
 * style=154 type 734. Unknown types fail closed.
 *
 * Lighting.AddLight feeds the light map (Main.DrawDust kills unlit dust).
 * Dust.NewDust is real.
 * Sound is absent. Kill has no type-734 visual arm.
 */

#include "terraria/world/dust_update.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style154_supported_type(int32_t type)
{
    return type == 734;
}

static float math_helper_clamp(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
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

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *p)
{
    /* Entity.Center getter. Entity.cs 70-72. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + (float)(p->height / 2);
    return c;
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

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t p,
                                        double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    return tr_rotated_by_random(sim, p.x, p.y, max_radians, site);
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v)
{
    /* Utils.SafeNormalize(Vector2.Zero). Utils.cs 1046-1051.
     * FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val;
    tr_tick_vec2_t z;

    z.x = 0.0f;
    z.y = 0.0f;
    if ((v.x == 0.0f && v.y == 0.0f) || v.x != v.x || v.y != v.y)
        return z;
    val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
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

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int write_void_lens_dust(tr_tick_sim_t *sim, tr_tick_vec2_t position,
                                tr_tick_vec2_t dust_pos, int32_t dust_type,
                                tr_tick_vec2_t vector, int32_t dist_lo,
                                int32_t dist_hi, double rot, float vel_mul,
                                uint32_t dist_site, uint32_t scale_site)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t nrm;
    tr_tick_vec2_t vel;
    tr_tick_vec2_t pos;
    float dist;
    float scale;
    int32_t ds;
    int rc;

    /* SelectRandom already drawn by the caller. */
    {
        ds = 6000;

        rc = tr_npc_dust_new(sim, dust_pos.x, dust_pos.y, 0, 0, dust_type, 0.0f, 0.0f, 0, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        slot = tr_npc_dust_obj(sim, ds);
        /* customData = this (VoidLensHelper). VoidLensHelper.cs 51. */
        tr_world_dust_custom_set(sim, ds, TR_DUST_CUSTOM_LENS);
    }
    if (!slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing VoidLensHelper.cs 44");
    if (dust_zero_vel_if_nan(slot) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity VoidLensHelper.cs 44");
    if (dust_set_bool(slot, "noGravity", 1) != 0
        || dust_set_bool(slot, "noLightEmittence", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] flags VoidLensHelper.cs 45");
    nrm = vec_safe_normalize(vector);
    dist = (float)tr_rng_next_range(&sim->main_rand, dist_lo, dist_hi, dist_site);
    pos.x = position.x - nrm.x * dist;
    pos.y = position.y - nrm.y * dist;
    vel = vec_rotated_by(vector, rot);
    vel.x *= vel_mul;
    vel.y *= vel_mul;
    scale = 0.5f + (float)tr_rng_next_double(&sim->main_rand, scale_site);
    pos.x += vel.x * 10.0f;
    pos.y += vel.y * 10.0f;
    vel.x *= -1.0f;
    vel.y *= -1.0f;
    if (dust_set_vec2(slot, "position", pos.x, pos.y) != 0
        || dust_set_vec2(slot, "velocity", vel.x, vel.y) != 0
        || dust_set_f32(slot, "scale", scale) != 0
        || dust_set_f32(slot, "fadeIn", 0.5f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] pose VoidLensHelper.cs 47");
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, ds);
}

static int spawn_void_lens_dust(tr_tick_sim_t *sim, tr_tick_vec2_t position)
{
    tr_tick_vec2_t unit_y;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t dust_pos;
    double two_pi;
    double half_pi;
    int32_t dtype;

    /* VoidLensHelper.SpawnVoidLensDust. VoidLensHelper.cs 38-69. */
    if (tr_rng_next_max(&sim->main_rand, 3, 40u) != 0)
        return TR_TICK_OK;

    unit_y.x = 0.0f;
    unit_y.y = 1.0f;
    /* (float)Math.PI * 2 and (float)Math.PI / 2 as doubles. */
    two_pi = 6.2831854820251465;
    half_pi = 1.5707963705062866;

    if (tr_rng_next_max(&sim->main_rand, 2, 41u) == 0) {
        vector = rotated_by_random(sim, unit_y, two_pi, 42u);
        vector.x *= 0.5f;
        dust_pos.x = position.x - vector.x * 30.0f;
        dust_pos.y = position.y - vector.y * 30.0f;
        /* SelectRandom<int>(Main.rand, 86, 88). Utils.cs 1441. */
        dtype = tr_rng_next_max(&sim->main_rand, 2, 44u) == 0 ? 86 : 88;
        return write_void_lens_dust(sim, position, dust_pos, dtype, vector, 10, 21, half_pi,
                                    2.0f, 47u, 49u);
    }
    vector = rotated_by_random(sim, unit_y, two_pi, 56u);
    vector.x *= 0.5f;
    dust_pos.x = position.x - vector.x * 30.0f;
    dust_pos.y = position.y - vector.y * 30.0f;
    dtype = tr_rng_next_max(&sim->main_rand, 2, 58u) == 0 ? 86 : 88;
    return write_void_lens_dust(sim, position, dust_pos, dtype, vector, 5, 10, -half_pi,
                                3.0f, 61u, 63u);
}

static int kill_other_void_lenses(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t i;
    int rc;

    /* Projectile.cs 36719-36733. Owner-local duplicate despawn. */
    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;
    for (i = 0; i < TR_TICK_CS_MAX_PROJECTILES; i++) {
        tr_tick_projectile_t *other;
        if (i == proj->who_am_i)
            continue;
        if (i >= sim->projectile_count)
            continue;
        other = &sim->projectiles[i];
        if (!other->active || other->owner != proj->owner
            || other->type != proj->type)
            continue;
        if (proj->time_left < other->time_left) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        rc = tr_projectile_kill(sim, other);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_154(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float opacity;
    int32_t frames;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_154 has no sim");
    if (!tr_projectile_style154_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_154 type=%d Projectile.cs 36716",
                                (int)proj->type);
    }

    /* Main.CurrentFrameFlags.HadAnActiveInteractibleProjectile. Projectile.cs 36718. */
    sim->had_active_interactible_projectile = 1;

    rc = kill_other_void_lenses(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    if (!proj->active)
        return TR_TICK_OK;

    /* Projectile.cs 36736-36751. */
    proj->velocity.x *= 0.94f;
    proj->velocity.y *= 0.94f;
    proj->direction = 1;
    proj->frame_counter++;
    if (proj->frame_counter >= 5) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->type >= 0 && proj->type < 1022)
            frames = sim->world.proj_frames[proj->type];
        else
            frames = 0;
        if (proj->frame >= frames)
            proj->frame = 0;
    }

    opacity = get_opacity(proj);
    if (opacity < 1.0f) {
        opacity += 0.03f;
        if (opacity > 1.0f)
            opacity = 1.0f;
        set_opacity(proj, opacity);
    }

    /* new VoidLensHelper(this).Update(): Lighting.AddLight(Center, 0.4, 0.2,
     * 0.9) (VoidLensHelper.cs 34), then the dust. */
    rc = tr_light_add_pos(sim, proj_center(proj).x, proj_center(proj).y, 0.4f, 0.2f, 0.9f);
    if (rc != TR_TICK_OK)
        return rc;
    return spawn_void_lens_dust(sim, proj_center(proj));
}
