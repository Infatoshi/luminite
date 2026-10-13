/* Exact port of Projectile.VanillaAI aiStyle 191 (True Night's Edge).
 * Oracle: Projectile.cs 28807-28809 dispatch and AI_191_TrueNightsEdge at
 * 29446-29598. Census ai_styles.json projectile style=191 types 973, 985.
 * This lane names True Night's Edge (973) and Terra Blade shot (985).
 * Unknown types fail closed. SoundEngine is skipped under Main.dedServ.
 * Lighting.AddLight is presentation. Dust.NewDustPerfect screen-culls
 * before NewDust RNG; argument and post-call Main.rand draws still run,
 * and writes land on Main.dust[6000]. customData is schema-skipped.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world/dust_update.h"

#include <math.h>
#include <string.h>

static const int32_t k_style191_types[] = { 973, 985 };

int tr_projectile_style191_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style191_types) / sizeof(k_style191_types[0]); i++) {
        if (k_style191_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 29490. */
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

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static float remap(float from_value, float from_min, float from_max,
                   float to_min, float to_max)
{
    /* Utils.Remap clamped. Utils.cs 224. */
    return math_lerp(to_min, to_max,
                     get_lerp_value(from_min, from_max, from_value));
}

static float math_helper_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-160. Max first. */
    if (v > hi)
        v = hi;
    if (v < lo)
        v = lo;
    return v;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_helper_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static float opacity_of(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 455-458. */
    return 1.0f - (float)proj->alpha / 255.0f;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *p)
{
    tr_tick_vec2_t c;
    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + (float)(p->height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *p, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. Integer half-size. */
    p->position.x = cx - (float)(p->width / 2);
    p->position.y = cy - (float)(p->height / 2);
}

static tr_tick_vec2_t mounted_center(const tr_tick_player_t *pl)
{
    /* Player.MountedCenter. Player.cs 2304-2307. HeightOffsetHitboxCenter is
     * 0 without a mount or stool. */
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + 21.0f;
    return c;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                                  tr_tick_vec2_t pos, tr_tick_vec2_t *out)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false,
     * addGfxOffY: true). Player.cs 2941-2964. fullRotation 0 makes
     * RotatedBy a no-op and the mount offset pair cancel. */
    if (pl->full_rotation != 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint fullRotation Projectile.cs 29506");
    }
    if (pl->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Projectile.cs 29506");
    }
    if (pl->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Projectile.cs 29506");
    }
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Projectile.cs 29506");
    }
    pos.y += pl->gfx_off_y;
    *out = pos;
    return TR_TICK_OK;
}

static tr_tick_vec2_t to_rot_vec2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)f);
    v.y = (float)sin((double)f);
    return v;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Vector2.ToRotation. Utils.cs 963. Atan2(Y, X). */
    return (float)atan2((double)v.y, (double)v.x);
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Vector2.cs 181-184. */
    return (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
}

static tr_tick_vec2_t vec_safe_norm_unitx(tr_tick_vec2_t v)
{
    /* Vector2.SafeNormalize(Vector2.UnitX). Utils.cs 1046-1051. */
    tr_tick_vec2_t z;
    float len;
    z.x = 1.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    if (v.x != v.x || v.y != v.y)
        return z;
    len = vec_len(v);
    if (len == 0.0f || len != len)
        return z;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    z.x = v.x * (1.0f / len);
    z.y = v.y * (1.0f / len);
    return z;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. center defaults to 0. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}



static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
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

static int dust_get_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t *out)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    out->x = v->u.vec2.x;
    out->y = v->u.vec2.y;
    return 0;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, uint8_t b)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = b;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float x)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = x;
    return 0;
}

static int dust_get_f32(tr_ck_value_t *slot, const char *name, float *out)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    *out = v->u.f32;
    return 0;
}

static int new_dust_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t type,
                            const tr_tick_vec2_t *vel, int32_t alpha, float scale,
                            tr_ck_value_t **slot_out, int32_t *out_ds)
{
    /* Dust.NewDustPerfect. Dust.cs 98-106. Colour is default(Color) at
     * every AI_191 site. A culled dust writes the Main.dust[6000] dummy. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, type, 0.0f, 0.0f, alpha, 0, 0, 0, 0,
                             scale, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y);
    if (rc == TR_TICK_OK && vel)
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vel->x, vel->y);
    if (rc != TR_TICK_OK)
        return rc;
    *slot_out = tr_npc_dust_obj(sim, ds);
    if (!*slot_out)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing Dust.cs 100",
                                (int)ds);
    *out_ds = ds;
    return TR_TICK_OK;
}

static int style191_dust_973(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t rot;
    tr_tick_vec2_t nrm;
    tr_tick_vec2_t dvel;
    float f;
    float op;
    int i;
    int rc;
    int32_t ds;

    /* Projectile.cs 29509-29522. NextFloatDirection always. */
    f = proj->rotation + rng_next_float_direction(sim, 29509u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(f);
    vector.x = center.x + rot.x * 84.0f * proj->scale;
    vector.y = center.y + rot.y * 84.0f * proj->scale;
    if (tr_rng_next_max(&sim->main_rand, 5, 29511u) == 0) {
        rc = new_dust_perfect(sim, vector, 14, NULL, 150, 1.4f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noLightEmittence", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLightEmittence Projectile.cs 29513");
        if (dust_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs 29513");
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    op = opacity_of(proj);
    nrm = vec_safe_norm_unitx(proj->velocity);
    for (i = 0; (float)i < 3.0f * op; i++) {
        int32_t num11;
        /* Projectile.cs 29517-29521. */
        num11 = (rng_next_float(sim, 29518u) < op) ? 75 : 27;
        dvel.x = proj->velocity.x * 0.2f + nrm.x * 3.0f;
        dvel.y = proj->velocity.y * 0.2f + nrm.y * 3.0f;
        rc = new_dust_perfect(sim, vector, num11, &dvel, 100, 1.4f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 29520");
        /* Projectile.cs 29521: customData = Opacity * 0.2f, outside the
         * schema; dust 75's light reads it (Dust.cs 844-845). */
        tr_world_dust_custom_set_float(sim, (int32_t)(slot - tr_npc_dust_obj(sim, 0)), op * 0.2f);
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style191_dust_985(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             const tr_tick_player_t *pl, float from_value)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t dvel;
    tr_tick_vec2_t dpos;
    tr_tick_vec2_t rot;
    float num14;
    float op;
    float scale;
    int j;
    int rc;
    int32_t ds;

    /* Projectile.cs 29563-29577. Color.Lerp is discarded; NextFloat still
     * runs. */
    (void)from_value;
    num14 = proj->rotation + rng_next_float_direction(sim, 29563u)
        * (k_pi() / 2.0f) * 0.9f;
    center = proj_center(proj);
    rot = to_rot_vec2(num14);
    vector3.x = center.x + rot.x * 85.0f * proj->scale;
    vector3.y = center.y + rot.y * 85.0f * proj->scale;
    (void)to_rot_vec2(num14 + proj->ai[0] * (k_pi() / 2.0f));
    {
        /* Lighting.AddLight(Center + rotation.ToRotationVector2() * 85 * scale,
         * new Color(64, 220, 96).ToVector3()). Projectile.cs 29568. */
        tr_tick_vec2_t rv = to_rot_vec2(proj->rotation);
        rc = tr_light_add_pos(sim, center.x + rv.x * 85.0f * proj->scale,
                              center.y + rv.y * 85.0f * proj->scale, 64.0f / 255.0f,
                              220.0f / 255.0f, 96.0f / 255.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    op = opacity_of(proj);
    for (j = 0; j < 3; j++) {
        if (!(rng_next_float(sim, 29570u) < op + 0.1f))
            continue;
        (void)rng_next_float(sim, 29571u);
        dvel.x = proj->velocity.x * 0.7f;
        dvel.y = proj->velocity.y * 0.7f;
        rc = new_dust_perfect(sim, vector3, 107, &dvel, 100, 0.8f * op, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_get_f32(slot, "scale", &scale) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 29573");
        if (dust_set_f32(slot, "scale", scale * 0.7f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 29573");
        if (dust_get_vec2(slot, "velocity", &dvel) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 29574");
        dvel.x += pl->velocity.x * 0.1f;
        dvel.y += pl->velocity.y * 0.1f;
        if (dust_set_vec2(slot, "velocity", dvel.x, dvel.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 29574");
        if (dust_get_vec2(slot, "position", &dpos) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 29575");
        dpos.x -= dvel.x * 6.0f;
        dpos.y -= dvel.y * 6.0f;
        if (dust_set_vec2(slot, "position", dpos.x, dpos.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 29575");
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style191_dust_985_extra(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                   const tr_tick_player_t *pl, float from_value)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t dvel;
    tr_tick_vec2_t dpos;
    tr_tick_vec2_t rotv;
    tr_tick_vec2_t spun;
    float num14;
    float num15;
    float num16;
    float off;
    int k;
    int rc;
    int32_t ds;

    /* Projectile.cs 29587-29596. */
    (void)from_value;
    center = proj_center(proj);
    for (k = 0; k < 4; k++) {
        num15 = rng_next_float_direction(sim, 29588u);
        num16 = 1.0f - fabsf(num15);
        num14 = proj->rotation + num15 * (k_pi() / 2.0f) * 0.9f;
        rotv = to_rot_vec2(num14);
        vector3.x = center.x + rotv.x * 85.0f * proj->scale;
        vector3.y = center.y + rotv.y * 85.0f * proj->scale;
        (void)rng_next_float(sim, 29592u);
        spun = vec_rotated_by(proj->velocity, (double)(num15 * (k_pi() / 4.0f)));
        off = rng_next_float(sim, 29593u);
        dvel.x = spun.x * 0.2f * off;
        dvel.y = spun.y * 0.2f * off;
        rc = new_dust_perfect(sim, vector3, 107, &dvel, 100, 1.4f * num16, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_get_vec2(slot, "velocity", &dvel) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 29594");
        dvel.x += pl->velocity.x * 0.1f;
        dvel.y += pl->velocity.y * 0.1f;
        if (dust_set_vec2(slot, "velocity", dvel.x, dvel.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 29594");
        if (dust_get_vec2(slot, "position", &dpos) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 29595");
        off = rng_next_float(sim, 29595u);
        dpos.x -= dvel.x * off * 3.0f;
        dpos.y -= dvel.y * off * 3.0f;
        if (dust_set_vec2(slot, "position", dpos.x, dpos.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 29595");
        /* The tree pool is still the live copy; mirror the slot into
         * sim->dust[] for the typed readers landing later. */
        rc = tr_world_dust_typed_sync_slot(sim, ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style191_can_hit(tr_tick_sim_t *sim, tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_collision_query_t cq;

    /* Collision.CanHit(position, 0, 0, position2, 0, 0). */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, a.x, a.y, 0, 0, b.x, b.y, 0, 0);
}

int tr_projectile_ai_style_191_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    /* Projectile.cs 50803-50857. Type 973 has no Kill visual body.
     * Type 985 dust runs only when localAI[1] != 1; this lane's 985
     * fixtures do not reach Kill. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 191 kill has no sim");
    if (proj->type == 973)
        return TR_TICK_OK;
    if (proj->type == 985) {
        if (proj->local_ai[1] == 1.0f)
            return TR_TICK_OK;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_191 type=985 Kill dust Projectile.cs 50803");
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_191 Kill type=%d Projectile.cs 50708",
                            (int)proj->type);
}

int tr_projectile_ai_style_191(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    tr_tick_vec2_t mounted;
    tr_tick_vec2_t arm;
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    float from_value;
    float num6;
    float from_value2;
    float pi;
    int dir;
    int rc;

    arm.x = 0.0f;
    arm.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 191 has no sim");
    if (!tr_projectile_style191_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_191 type=%d Projectile.cs 29446",
                                (int)proj->type);
    }

    /* Projectile.cs 29448-29458. */
    num = 50.0f;
    num2 = 15.0f;
    num3 = proj->ai[1] + num;
    num4 = num3 + num2;
    num5 = 77.0f;
    if (proj->type == 985) {
        num = 0.0f;
        num3 = proj->ai[1];
        num4 = proj->ai[1] + 25.0f;
        num5 = num4;
    }
    (void)num;
    (void)num2;

    /* Projectile.cs 29460-29461. SoundEngine skipped under dedServ. */
    proj->local_ai[0] += 1.0f;
    if (proj->type == 985 && proj->local_ai[1] == 1.0f)
        proj->local_ai[0] += 2.0f;

    if (proj->type == 973 && proj->damage == 0
        && proj->local_ai[0] < math_lerp(num3, num4, 0.5f))
        proj->local_ai[0] += 6.0f;

    set_opacity(proj, remap(proj->local_ai[0], 0.0f, proj->ai[1], 0.0f, 1.0f)
                * remap(proj->local_ai[0], num3, num4, 1.0f, 0.0f));
    if (proj->local_ai[0] >= num4) {
        proj->local_ai[1] = 1.0f;
        return tr_projectile_kill(sim, proj);
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_191 owner=%d Projectile.cs 29477",
                                (int)owner);
    }
    pl = &sim->players[owner];

    from_value = proj->local_ai[0] / proj->ai[1];
    num6 = remap(proj->local_ai[0], proj->ai[1] * 0.4f, num4, 0.0f, 1.0f);
    dir = tr_f32_to_i32(proj->ai[0]);
    proj->direction = dir;
    proj->sprite_direction = dir;

    if (proj->type == 973) {
        /* Projectile.cs 29481-29523. */
        if (proj->damage != 0 && proj->local_ai[0] >= num5 + 3.0f)
            proj->damage = 0;
        if (proj->damage != 0) {
            /* Projectile.cs 29484-29498. */
            int flag = 0;
            float num9 = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            float num10;
            tr_collision_query_t cq;
            int solid = 0;

            tr_collision_query_init(&cq, &sim->ck->world);
            cq.max_tiles_x = sim->world.max_tiles_x;
            cq.max_tiles_y = sim->world.max_tiles_y;
            cq.tile_solid = sim->world.tile_solid;
            cq.tile_solid_len = 699;
            cq.tile_solid_top = sim->world.tile_solid_top;
            cq.tile_solid_top_len = 699;
            for (num10 = -1.0f; num10 <= 1.0f; num10 += 0.5f) {
                float a = num9 + num10 * (k_pi() / 4.0f) * 0.25f;
                float ux = (float)cos((double)a), uy = (float)sin((double)a);
                tr_tick_vec2_t p1, p2;
                int rcs;

                p1.x = cx + ux * 80.0f * 0.5f * proj->scale;
                p1.y = cy + uy * 80.0f * 0.5f * proj->scale;
                p2.x = cx + ux * 80.0f * proj->scale;
                p2.y = cy + uy * 80.0f * proj->scale;
                /* Collision.SolidTiles(Center, 0, 0). Collision.cs 2470. */
                rcs = tr_collision_solid_tiles(&cq, (int32_t)(cx / 16.0f), (int32_t)((cx + 0.0f) / 16.0f),
                                               (int32_t)(cy / 16.0f), (int32_t)((cy + 0.0f) / 16.0f),
                                               &solid);
                if (rcs != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Collision.SolidTiles Projectile.cs 29488");
                if (!solid && style191_can_hit(sim, p1, p2)) {
                    flag = 1;
                    break;
                }
            }
            if (!flag)
                proj->damage = 0;
        }
        from_value = proj->local_ai[0] / proj->ai[1];
        proj->local_ai[1] += 1.0f;
        num6 = remap(proj->local_ai[1], proj->ai[1] * 0.4f, num4, 0.0f, 1.0f);
        mounted = mounted_center(pl);
        rc = rotated_relative_point(sim, pl, mounted, &arm);
        if (rc != TR_TICK_OK)
            return rc;
        set_center(proj,
                   arm.x - proj->velocity.x
                   + proj->velocity.x * num6 * num6 * num5,
                   arm.y - proj->velocity.y
                   + proj->velocity.y * num6 * num6 * num5);
        pi = k_pi();
        proj->rotation += proj->ai[0] * (pi * 2.0f)
            * (4.0f + opacity_of(proj) * 4.0f) / 90.0f;
        proj->scale = remap(proj->local_ai[0], proj->ai[1] + 2.0f, num4,
                            1.12f, 1.0f)
            * proj->ai[2];
        rc = style191_dust_973(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type != 985)
        return TR_TICK_OK;

    /* Projectile.cs 29525-29597. */
    proj->owner_hit_check = (proj->local_ai[0] <= 6.0f) ? 1u : 0u;
    if (proj->local_ai[0] >= math_lerp(num3, num4, 0.65f))
        proj->damage = 0;
    from_value2 = 1.0f - (1.0f - num6) * (1.0f - num6);
    proj->rotation = to_rotation(proj->velocity);
    proj->scale = remap(from_value2, 0.0f, 1.0f, 1.5f, 1.0f) * proj->ai[2];
    num6 = remap(proj->local_ai[0], proj->ai[1] / 2.0f, num4, 0.0f, 1.0f);
    set_opacity(proj,
                remap(proj->local_ai[0], 0.0f, proj->ai[1] * 0.5f, 0.0f, 1.0f)
                * remap(proj->local_ai[0], num4 - 12.0f, num4, 1.0f, 0.0f));
    if (vec_len(proj->velocity) > 8.0f) {
        proj->velocity.x *= 0.94f;
        proj->velocity.y *= 0.94f;
        if (proj->local_ai[1] == 0.0f) {
            int flag2 = 0;
            float num12;
            float num13;
            tr_tick_vec2_t position3;
            tr_tick_vec2_t position4;
            tr_tick_vec2_t rv;
            float ang;
            /* Projectile.cs 29540. new Vector2(32f, 32f) discarded. */
            num12 = remap(from_value, 0.7f, 1.0f, 110.0f, 110.0f);
            for (num13 = -1.0f; num13 <= 1.0f; num13 += 0.5f) {
                ang = proj->rotation + num13 * (k_pi() / 4.0f) * 0.25f;
                rv = to_rot_vec2(ang);
                position3.x = proj_center(proj).x
                    + rv.x * num12 * 0.5f * proj->scale;
                position3.y = proj_center(proj).y
                    + rv.y * num12 * 0.5f * proj->scale;
                position4.x = proj_center(proj).x + rv.x * num12 * proj->scale;
                position4.y = proj_center(proj).y + rv.y * num12 * proj->scale;
                if (style191_can_hit(sim, position3, position4)) {
                    flag2 = 1;
                    break;
                }
            }
            if (!flag2)
                proj->local_ai[1] = 1.0f;
        }
        if (proj->local_ai[1] == 1.0f && vec_len(proj->velocity) > 8.0f) {
            proj->velocity.x *= 0.8f;
            proj->velocity.y *= 0.8f;
        }
        if (proj->local_ai[1] == 1.0f) {
            proj->velocity.x *= 0.88f;
            proj->velocity.y *= 0.88f;
        }
    }

    rc = style191_dust_985(sim, proj, pl, from_value);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->damage == 0) {
        proj->local_ai[0] += 3.0f;
        proj->velocity.x *= 0.76f;
        proj->velocity.y *= 0.76f;
    }

    if (proj->local_ai[0] < 10.0f
        && (proj->local_ai[1] == 1.0f || proj->damage == 0)) {
        proj->local_ai[0] += 1.0f;
        proj->velocity.x *= 0.85f;
        proj->velocity.y *= 0.85f;
        rc = style191_dust_985_extra(sim, proj, pl, from_value);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
