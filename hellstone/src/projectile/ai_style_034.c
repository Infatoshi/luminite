/* Exact port of Projectile.VanillaAI aiStyle 34 (ProjAIStyleID.FireWork).
 * Oracle: Projectile.cs 20179-20233 inline body. Kill visuals 55522-55904.
 * Census ai_styles.json projectile style=34.
 *
 * Supported types: RocketFireworkRed/Green/Blue/Yellow 167-170 and
 * RocketFireworksBoxRed/Green/Blue/Yellow 415-418. Other types fail closed.
 * Dust.NewDust screen-culls before RNG (netMode is 0 so the dedicated-server
 * early return is skipped). SoundEngine.PlaySound is skipped under dedServ.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style34_types[] = {
    167, 168, 169, 170, 415, 416, 417, 418
};

int tr_projectile_style34_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style34_types) / sizeof(k_style34_types[0]); i++) {
        if (k_style34_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static float two_pi_f(void)
{
    return pi_f() * 2.0f;
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians,
                                     float cx, float cy)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c;
    float s;
    float vx;
    float vy;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    vx = p.x - cx;
    vy = p.y - cy;
    r.x = cx + (vx * c - vy * s);
    r.y = cy + (vx * s + vy * c);
    return r;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    return vec2((float)cos((double)f), (float)sin((double)f));
}

static float math_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 235-238. */
    return a + (b - a) * t;
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    return vec2(math_lerp(a.x, b.x, t), math_lerp(a.y, b.y, t));
}

static float math_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. FNA MathHelper.cs 150-160. */
    if (v > hi)
        v = hi;
    if (v < lo)
        v = lo;
    return v;
}

static float math_hermite(float v1, float t1, float v2, float t2, float amount)
{
    /* MathHelper.Hermite. FNA MathHelper.cs 182-217. Tangents 0 in SmoothStep. */
    double dv1 = (double)v1;
    double dv2 = (double)v2;
    double dt1 = (double)t1;
    double dt2 = (double)t2;
    double s = (double)amount;
    double s2 = s * s;
    double s3 = s2 * s;
    double result;

    result = ((2.0 * dv1 - 2.0 * dv2 + dt2 + dt1) * s3)
        + ((3.0 * dv2 - 3.0 * dv1 - 2.0 * dt1 - dt2) * s2)
        + (dt1 * s) + dv1;
    return (float)result;
}

static float math_smoothstep(float a, float b, float amount)
{
    /* MathHelper.SmoothStep. FNA MathHelper.cs 269-278. */
    float t = math_clamp(amount, 0.0f, 1.0f);
    return math_hermite(a, 0.0f, b, 0.0f, t);
}

static tr_tick_vec2_t vec_smoothstep(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    return vec2(math_smoothstep(a.x, b.x, t), math_smoothstep(a.y, b.y, t));
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}



static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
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

/* Dust.NewDust; *slot is Main.dust[result] (the 6000 dummy when culled). */
static int nd(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type, float sx,
              float sy, float scale, tr_ck_value_t **slot, int32_t *out_ds)
{
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, 100, 0, 0, 0, 0, scale, &ds);

    if (rc != TR_TICK_OK)
        return rc;
    *slot = tr_npc_dust_obj(sim, ds);
    if (!*slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[%d] missing", (int)ds);
    *out_ds = ds;
    return TR_TICK_OK;
}

static int dummy_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dummy_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dummy_mul_vel(tr_ck_value_t *slot, float s)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x *= s;
    f->u.vec2.y *= s;
    return 0;
}

static int dummy_add_vel(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += x;
    f->u.vec2.y += y;
    return 0;
}

static int dummy_add_pos(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "position");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += x;
    f->u.vec2.y += y;
    return 0;
}

static int dummy_get_vel(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *f;
    if (!slot) {
        *x = 0.0f;
        *y = 0.0f;
        return TR_TICK_OK;
    }
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    *x = f->u.vec2.x;
    *y = f->u.vec2.y;
    return 0;
}

static int dummy_rotate_pos(tr_ck_value_t *slot, float rotation, float cx, float cy)
{
    tr_ck_value_t *f;
    tr_tick_vec2_t p;
    tr_tick_vec2_t r;
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "position");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    p.x = f->u.vec2.x;
    p.y = f->u.vec2.y;
    r = vec_rotated_by(p, (double)rotation, cx, cy);
    f->u.vec2.x = r.x;
    f->u.vec2.y = r.y;
    return 0;
}

static int dummy_fail(tr_tick_sim_t *sim, const char *what)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs 20179", what);
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    return vec2(proj->position.x + (float)proj->width * 0.5f,
                proj->position.y + (float)proj->height * 0.5f);
}

static int trail_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      tr_ck_value_t *slot, float yoff, uint32_t site)
{
    /* slot is replaced by the new dust. Projectile.cs 20199-20232. */
    tr_tick_vec2_t pos;
    tr_tick_vec2_t c;
    int32_t ds;
    int rc;

    pos = vec2(proj->position.x + 2.0f, proj->position.y + yoff);
    (void)site;
    rc = nd(sim, pos.x, pos.y, 8, 8, 6, proj->velocity.x, proj->velocity.y, 1.2f, &slot, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (dummy_set_bool(slot, "noGravity", 1) != 0)
        return dummy_fail(sim, "noGravity");
    if (dummy_mul_vel(slot, 0.2f) != 0)
        return dummy_fail(sim, "velocity");
    c = proj_center(proj);
    if (dummy_rotate_pos(slot, proj->rotation, c.x, c.y) != 0)
        return dummy_fail(sim, "position");
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_034(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_tick_player_t *pl;
    int32_t ds;
    int rc;
    int i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 34 has no sim");
    if (!tr_projectile_style34_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 34 type=%d Projectile.cs 20180",
                                (int)proj->type);
    }

    /* Projectile.cs 20181. velocity.ToRotation() + PI/2. Utils.cs 964. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + pi_f() / 2.0f;

    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->ai[1] == 1.0f) {
        /* Projectile.cs 20182-20215. Child fragment (Celebration ai[1]=1). */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] == 1.0f) {
            if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "aiStyle 34 owner=%d Projectile.cs 20194",
                                        (int)proj->owner);
            }
            pl = &sim->players[proj->owner];
            for (i = 0; i < 8; i++) {
                /* Projectile.cs 20186. */
                rc = nd(sim, proj->position.x, proj->position.y, proj->width, proj->height, 6,
                        0.0f, 0.0f, 1.8f, &slot, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                if (dummy_set_bool(slot, "noGravity", 1) != 0)
                    return dummy_fail(sim, "noGravity");
                if (dummy_mul_vel(slot, 3.0f) != 0)
                    return dummy_fail(sim, "velocity");
                if (dummy_set_f32(slot, "fadeIn", 0.5f) != 0)
                    return dummy_fail(sim, "fadeIn");
                if (dummy_add_pos(slot, proj->velocity.x / 2.0f,
                                  proj->velocity.y / 2.0f) != 0)
                    return dummy_fail(sim, "position");
                if (dummy_add_vel(slot,
                                  proj->velocity.x / 4.0f
                                      + pl->velocity.x * 0.1f,
                                  proj->velocity.y / 4.0f
                                      + pl->velocity.y * 0.1f) != 0)
                    return dummy_fail(sim, "velocity");
                /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
            }
        }
        if (proj->ai[0] > 2.0f) {
            rc = trail_dust(sim, proj, slot, 20.0f, 20199u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = trail_dust(sim, proj, slot, 15.0f, 20204u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = trail_dust(sim, proj, slot, 10.0f, 20209u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type >= 415 && proj->type <= 418) {
        /* Projectile.cs 20216-20225. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 4.0f) {
            rc = trail_dust(sim, proj, slot, 20.0f, 20219u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        /* Projectile.cs 20226-20232. Parent rockets 167-170. */
        rc = trail_dust(sim, proj, slot, 20.0f, 20227u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_scale_nogravity(tr_tick_sim_t *sim, tr_ck_value_t *slot)
{
    if (dummy_set_f32(slot, "scale", 1.3f) != 0)
        return dummy_fail(sim, "scale");
    if (dummy_set_bool(slot, "noGravity", 1) != 0)
        return dummy_fail(sim, "noGravity");
    return TR_TICK_OK;
}

static int kill_radial_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t dtype,
                            float speed, int scale_ng,
                            float xmul, float ymul, float vel_mul, tr_ck_value_t **out,
                            int32_t *out_ds)
{
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    /* Shared body of Kill type 167/168/170/418 dust: read dummy vel, replace
     * 0,0 with (1,0), scale to `speed`, dummy.velocity *= vel_mul, then add. */
    float vx;
    float vy;
    float len;
    int rc = nd(sim, proj->position.x, proj->position.y, 6, 6, dtype, 0.0f, 0.0f, 1.0f, &slot, &ds);

    if (rc != TR_TICK_OK)
        return rc;
    if (out)
        *out = slot;
    if (dummy_get_vel(slot, &vx, &vy) != 0)
        return dummy_fail(sim, "velocity");
    if (vx == 0.0f && vy == 0.0f)
        vx = 1.0f;
    len = (float)sqrt((double)(vx * vx + vy * vy));
    len = speed / len;
    vx *= len;
    vy *= len;
    vx *= xmul;
    vy *= ymul;
    if (dummy_mul_vel(slot, vel_mul) != 0)
        return dummy_fail(sim, "velocity");
    if (dummy_add_vel(slot, vx, vy) != 0)
        return dummy_fail(sim, "velocity");
    if (scale_ng) {
        rc = kill_scale_nogravity(sim, slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
    if (out_ds)
        *out_ds = ds;
    return TR_TICK_OK;
}

static int kill_type_167(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    int i;
    int rc;
    float speed;

    /* Projectile.cs 55527-55556. */
    for (i = 0; i < 400; i++) {
        speed = 16.0f;
        if (i < 300)
            speed = 12.0f;
        if (i < 200)
            speed = 8.0f;
        if (i < 100)
            speed = 4.0f;
        rc = kill_radial_dust(sim, proj, 130, speed, 1, 1.0f, 1.0f, 0.5f, NULL, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_type_168(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    int i;
    int rc;
    float speed;
    float xmul;
    float ymul;

    /* Projectile.cs 55559-55594. */
    for (i = 0; i < 400; i++) {
        speed = 2.0f * ((float)i / 100.0f);
        if (i > 100)
            speed = 10.0f;
        if (i > 250)
            speed = 13.0f;
        if (i <= 200) {
            xmul = 1.0f;
            ymul = 1.0f;
        } else {
            xmul = 1.25f;
            ymul = 0.75f;
        }
        rc = kill_radial_dust(sim, proj, 131, speed, i > 100, xmul, ymul, 0.5f, NULL, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_star_arm(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                         tr_tick_vec2_t *arm, float count, float inner,
                         float outer, float steps, int half)
{
    int side;
    int rc;
    float k;
    tr_tick_vec2_t edge;
    tr_tick_vec2_t lerp;
    float mag;
    float sign;
    tr_ck_value_t *slot = NULL;
    int32_t ds;

    for (side = 0; side < 2; side++) {
        sign = (side == 0) ? 1.0f : -1.0f;
        edge = vec_rotated_by(*arm, (double)(sign * two_pi_f() / (count * 2.0f)),
                              0.0f, 0.0f);
        for (k = 0.0f; k < steps; k += 1.0f) {
            lerp = vec_lerp(*arm, edge, k / steps);
            mag = math_lerp(inner, outer, k / steps);
            if (half)
                mag *= 0.5f;
            /* Projectile.cs 55609 / 55627. */
            {
                rc = nd(sim, proj->position.x, proj->position.y, 6, 6, 133, 0.0f, 0.0f, 1.3f,
                        &slot, &ds);

                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (dummy_mul_vel(slot, 0.1f) != 0)
                return dummy_fail(sim, "velocity");
            if (dummy_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity");
            if (dummy_add_vel(slot, lerp.x * mag, lerp.y * mag) != 0)
                return dummy_fail(sim, "velocity");
            /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
        }
    }
    *arm = vec_rotated_by(*arm, (double)(two_pi_f() / count), 0.0f, 0.0f);
    return TR_TICK_OK;
}

static int kill_type_169(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t arm;
    float count;
    float inner;
    float outer;
    float steps;
    float n;
    int i;
    int rc;

    /* Projectile.cs 55597-55658. NextDouble / Next run before any NewDust. */
    arm = to_rotation_vector2((float)tr_rng_next_double(&sim->main_rand, 55598u)
                              * two_pi_f());
    count = (float)tr_rng_next_range(&sim->main_rand, 5, 9, 55599u);
    inner = (float)tr_rng_next_range(&sim->main_rand, 12, 17, 55600u);
    outer = (float)tr_rng_next_range(&sim->main_rand, 3, 7, 55601u);
    steps = 20.0f;
    for (n = 0.0f; n < count; n += 1.0f) {
        rc = kill_star_arm(sim, proj, &arm, count, inner, outer, steps, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (n = 0.0f; n < count; n += 1.0f) {
        rc = kill_star_arm(sim, proj, &arm, count, inner, outer, steps, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 100; i++) {
        rc = kill_radial_dust(sim, proj, 132, inner, 1, 1.0f, 1.0f, 0.5f, NULL, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_type_170(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    int i;
    int rc;
    float speed;
    float xmul;
    float ymul;

    /* Projectile.cs 55661-55716. Next(3) runs after each culled NewDust. */
    for (i = 0; i < 400; i++) {
        speed = 16.0f;
        if (i > 100)
            speed = 11.0f;
        if (i > 200)
            speed = 8.0f;
        if (i > 300)
            speed = 5.0f;
        if (i > 300) {
            xmul = 0.7f;
            ymul = 1.0f;
        } else if (i > 200) {
            xmul = 1.0f;
            ymul = 0.7f;
        } else if (i > 100) {
            xmul = 0.7f;
            ymul = 1.0f;
        } else {
            xmul = 1.0f;
            ymul = 0.7f;
        }
        rc = kill_radial_dust(sim, proj, (i > 100 && i <= 200) || i > 300 ? 134 : 133, speed, 0, xmul, ymul, 0.5f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        /* Projectile.cs 55712. Next(3) is after the dummy velocity write. */
        if (tr_rng_next_max(&sim->main_rand, 3, 55712u) != 0) {
            rc = kill_scale_nogravity(sim, slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
    }
    return TR_TICK_OK;
}

static int kill_type_415(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    tr_tick_vec2_t arm;
    float count;
    float inner;
    float outer;
    int n;
    int i;
    int rc;
    float mag;

    /* Projectile.cs 55719-55762. */
    arm = to_rotation_vector2((float)tr_rng_next_double(&sim->main_rand, 55720u)
                              * two_pi_f());
    count = (float)tr_rng_next_range(&sim->main_rand, 5, 9, 55721u);
    inner = (float)tr_rng_next_range(&sim->main_rand, 10, 15, 55722u) * 0.66f;
    outer = (float)tr_rng_next_range(&sim->main_rand, 4, 7, 55723u) / 2.0f;
    for (n = 0; (float)n < 30.0f * count; n++) {
        if (n % 30 == 0)
            arm = vec_rotated_by(arm, (double)(two_pi_f() / count), 0.0f, 0.0f);
        mag = math_lerp(outer, inner, (float)(n % 30) / 30.0f);
        rc = nd(sim, proj->position.x, proj->position.y, 6, 6, 130, 0.0f, 0.0f, 1.0f, &slot, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (dummy_mul_vel(slot, 0.1f) != 0)
            return dummy_fail(sim, "velocity");
        if (dummy_add_vel(slot, arm.x * mag, arm.y * mag) != 0)
            return dummy_fail(sim, "velocity");
        if (dummy_set_f32(slot, "scale", 1.3f) != 0)
            return dummy_fail(sim, "scale");
        if (dummy_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity");
        /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
    }
    for (i = 0; i < 100; i++) {
        mag = inner;
        if (i < 30)
            mag = (outer + inner) / 2.0f;
        rc = kill_radial_dust(sim, proj, 130, mag, 1, 1.0f, 1.0f, 0.5f, NULL, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_type_416(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    tr_tick_vec2_t arm;
    tr_tick_vec2_t cur;
    float count;
    float sign;
    int flag;
    int n;
    int rc;
    int steps;
    float mag;
    float turn;

    /* Projectile.cs 55765-55794. */
    arm = to_rotation_vector2((float)tr_rng_next_double(&sim->main_rand, 55766u)
                              * two_pi_f());
    cur = arm;
    count = (float)(tr_rng_next_range(&sim->main_rand, 3, 6, 55768u) * 2);
    steps = 20;
    sign = (tr_rng_next_max(&sim->main_rand, 2, 55770u) == 0) ? 1.0f : -1.0f;
    flag = 1;
    for (n = 0; (float)n < (float)steps * count; n++) {
        if (n % steps == 0) {
            arm = vec_rotated_by(arm, (double)(sign * (two_pi_f() / count)),
                                 0.0f, 0.0f);
            cur = arm;
            flag = !flag;
        } else {
            turn = two_pi_f() / ((float)steps * count);
            cur = vec_rotated_by(cur, (double)(turn * sign * 3.0f), 0.0f, 0.0f);
        }
        mag = math_lerp(1.0f, 8.0f, (float)(n % steps) / (float)steps);
        {
            rc = nd(sim, proj->position.x, proj->position.y, 6, 6, 131, 0.0f, 0.0f, 1.4f,
                    &slot, &ds);

            if (rc != TR_TICK_OK)
                return rc;
        }
        if (dummy_mul_vel(slot, 0.1f) != 0)
            return dummy_fail(sim, "velocity");
        if (dummy_add_vel(slot, cur.x * mag, cur.y * mag) != 0)
            return dummy_fail(sim, "velocity");
        if (flag) {
            if (dummy_set_f32(slot, "scale", 0.9f) != 0)
                return dummy_fail(sim, "scale");
        }
        if (dummy_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity");
    }
    return TR_TICK_OK;
}

static int kill_type_417(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    float a;
    float b;
    float sa;
    float sb;
    float maxs;
    int i;
    int rc;
    float speed;
    tr_tick_vec2_t v;

    /* Projectile.cs 55797-55842. */
    a = (float)tr_rng_next_double(&sim->main_rand, 55798u) * two_pi_f();
    b = (float)tr_rng_next_double(&sim->main_rand, 55799u) * two_pi_f();
    sa = 4.0f + (float)tr_rng_next_double(&sim->main_rand, 55800u) * 3.0f;
    sb = 4.0f + (float)tr_rng_next_double(&sim->main_rand, 55801u) * 3.0f;
    maxs = sa;
    if (sb > maxs)
        maxs = sb;
    for (i = 0; i < 150; i++) {
        speed = maxs;
        if (i > 50)
            speed = sb;
        if (i > 100)
            speed = sa;
        {
            rc = nd(sim, proj->position.x, proj->position.y, 6, 6,
                    (i > 50 && i <= 100) ? 133 : 132, 0.0f, 0.0f, 1.0f, &slot, &ds);

            if (rc != TR_TICK_OK)
                return rc;
        }
        if (dummy_get_vel(slot, &v.x, &v.y) != 0)
            return dummy_fail(sim, "velocity");
        v = vec_normalize(v);
        v.x *= speed;
        v.y *= speed;
        if (i > 100) {
            v.x *= 0.5f;
            v = vec_rotated_by(v, (double)a, 0.0f, 0.0f);
        } else if (i > 50) {
            v.y *= 0.5f;
            v = vec_rotated_by(v, (double)b, 0.0f, 0.0f);
        }
        if (dummy_mul_vel(slot, 0.2f) != 0)
            return dummy_fail(sim, "velocity");
        if (dummy_add_vel(slot, v.x, v.y) != 0)
            return dummy_fail(sim, "velocity");
        if (i <= 200) {
            if (dummy_set_f32(slot, "scale", 1.3f) != 0)
                return dummy_fail(sim, "scale");
            if (dummy_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity");
        }
        /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
    }
    return TR_TICK_OK;
}

static int kill_type_418(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot = NULL;
    int32_t ds;
    tr_tick_vec2_t arm;
    float count;
    float inner;
    float outer;
    float steps;
    float n;
    int side;
    float k;
    float sign;
    tr_tick_vec2_t edge;
    tr_tick_vec2_t sm;
    float mag;
    int i;
    int rc;

    /* Projectile.cs 55845-55893. */
    arm = to_rotation_vector2((float)tr_rng_next_double(&sim->main_rand, 55846u)
                              * two_pi_f());
    count = (float)tr_rng_next_range(&sim->main_rand, 5, 12, 55847u);
    inner = (float)tr_rng_next_range(&sim->main_rand, 9, 14, 55848u) * 0.66f;
    outer = (float)tr_rng_next_range(&sim->main_rand, 2, 4, 55849u) * 0.66f;
    steps = 15.0f;
    for (n = 0.0f; n < count; n += 1.0f) {
        for (side = 0; side < 2; side++) {
            sign = (side == 0) ? 1.0f : -1.0f;
            edge = vec_rotated_by(arm,
                                  (double)(sign * two_pi_f() / (count * 2.0f)),
                                  0.0f, 0.0f);
            for (k = 0.0f; k < steps; k += 1.0f) {
                sm = vec_smoothstep(arm, edge, k / steps);
                mag = math_smoothstep(inner, outer, k / steps);
                rc = nd(sim, proj->position.x, proj->position.y, 6, 6, 134, 0.0f, 0.0f, 1.3f,
                        &slot, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                if (dummy_mul_vel(slot, 0.1f) != 0)
                    return dummy_fail(sim, "velocity");
                if (dummy_set_bool(slot, "noGravity", 1) != 0)
                    return dummy_fail(sim, "noGravity");
                if (dummy_add_vel(slot, sm.x * mag, sm.y * mag) != 0)
                    return dummy_fail(sim, "velocity");
                /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    rc = tr_world_dust_typed_sync_slot(sim, ds);
    if (rc != TR_TICK_OK)
        return rc;
            }
        }
        arm = vec_rotated_by(arm, (double)(two_pi_f() / count), 0.0f, 0.0f);
    }
    for (i = 0; i < 120; i++) {
        mag = inner;
        if (i < 80)
            mag = outer - 0.5f;
        rc = kill_radial_dust(sim, proj, i < 80 ? 133 : 131, mag, 1, 1.0f, 1.0f, 0.2f, NULL, NULL);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_034_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 34 Kill has no sim");
    if (!tr_projectile_style34_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 34 type=%d Projectile.cs 55522",
                                (int)proj->type);
    }

    /* Projectile.cs 55523-55524. owner == myPlayer for scenario spawns. */
    if (proj->owner != sim->world.my_player)
        proj->time_left = 60;

    /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 55526. */


    if (proj->type == 167) {
        rc = kill_type_167(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 168) {
        rc = kill_type_168(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 169) {
        rc = kill_type_169(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 170) {
        rc = kill_type_170(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 415) {
        rc = kill_type_415(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 416) {
        rc = kill_type_416(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 417) {
        rc = kill_type_417(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 418) {
        rc = kill_type_418(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 55896-55903. Integer half-width Resize then Damage. */
    tr_projectile_resize(proj, 192, 192);
    proj->penetrate = -1;
    return TR_TICK_OK;
}
