/* Exact port of Projectile.VanillaAI aiStyle 190 (Night's Edge swing).
 * Oracle: Projectile.cs 28803-28806 dispatch and AI_190_NightsEdge at
 * 29600-29721. Census ai_styles.json projectile style=190 types 972, 982,
 * 983, 984, 997. This lane names Night's Edge (972) and Terra Blade (982).
 * Unknown types fail closed. SoundEngine is skipped under Main.dedServ.
 * Dust.NewDustPerfect screen-culls before NewDust RNG; argument and
 * post-call Main.rand draws still run, and writes land on Main.dust[6000].
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style190_types[] = { 972, 982 };

int tr_projectile_style190_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style190_types) / sizeof(k_style190_types[0]); i++) {
        if (k_style190_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 29613. */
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

static float remap_01(float from_value, float from_min, float from_max)
{
    /* Utils.Remap(..., 0f, 1f) clamped. Utils.cs 224. Lerp(0,1,t) is t. */
    return get_lerp_value(from_min, from_max, from_value);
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
                                "unimplemented RotatedRelativePoint fullRotation Projectile.cs 29633");
    }
    if (pl->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sleeping Projectile.cs 29633");
    }
    if (pl->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint sitting Projectile.cs 29633");
    }
    if (pl->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RotatedRelativePoint stool Projectile.cs 29633");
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
    /* Vector2.ToRotation. FNA Vector2.cs Atan2(Y, X). */
    return (float)atan2((double)v.y, (double)v.x);
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    /* Vector2.SafeNormalize(Vector2.Zero). */
    tr_tick_vec2_t z;
    float len;
    z.x = 0.0f;
    z.y = 0.0f;
    if (v.x == 0.0f && v.y == 0.0f)
        return z;
    len = (float)sqrt((double)(v.x * v.x + v.y * v.y));
    if (len == 0.0f || len != len)
        return z;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    z.x = v.x * (1.0f / len);
    z.y = v.y * (1.0f / len);
    return z;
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
                                "Main.dust missing for NewDustPerfect Dust.cs 100");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y,
                         uint32_t line)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    (void)line;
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

static int new_dust_perfect_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                   const tr_tick_vec2_t *vel, int write_vel,
                                   uint32_t line)
{
    tr_ck_value_t *slot;
    int rc;

    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen Projectile.cs %u",
                                (unsigned)line);
    }
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_vec2(slot, "position", pos.x, pos.y, line) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs %u",
                                (unsigned)line);
    if (write_vel) {
        if (dust_set_vec2(slot, "velocity", vel->x, vel->y, line) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u",
                                    (unsigned)line);
    }
    return TR_TICK_OK;
}

static int style190_dust_972(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             const tr_tick_player_t *pl)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t dvel;
    tr_tick_vec2_t rot;
    float f;
    int rc;

    /* Projectile.cs 29643-29653. Next(2) always; dust is culled. */
    if (tr_rng_next_max(&sim->main_rand, 2, 29643u) != 0)
        return TR_TICK_OK;
    f = proj->rotation + rng_next_float_direction(sim, 29644u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(f);
    vector.x = center.x + rot.x * 84.0f * proj->scale;
    vector.y = center.y + rot.y * 84.0f * proj->scale;
    if (tr_rng_next_max(&sim->main_rand, 5, 29646u) == 0) {
        rc = new_dust_perfect_culled(sim, vector, NULL, 0, 29647u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noLightEmittence", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLightEmittence Projectile.cs 29648");
        if (dust_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs 29648");
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 29651u) == 0) {
        dvel.x = pl->velocity.x * 0.2f + (float)(pl->direction * 3);
        dvel.y = pl->velocity.y * 0.2f;
        rc = new_dust_perfect_culled(sim, vector, &dvel, 1, 29652u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 29652");
    }
    return TR_TICK_OK;
}

static int style190_dust_982(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t rot;
    tr_tick_vec2_t dpos;
    float num8;
    float op;
    float fade;
    int rc;

    /* Projectile.cs 29656-29667. NextFloatDirection always. */
    num8 = proj->rotation + rng_next_float_direction(sim, 29657u)
        * (k_pi() / 2.0f) * 0.7f;
    center = proj_center(proj);
    rot = to_rot_vec2(num8);
    vector2.x = center.x + rot.x * 84.0f * proj->scale;
    vector2.y = center.y + rot.y * 84.0f * proj->scale;
    vector3 = to_rot_vec2(num8 + proj->ai[0] * (k_pi() / 2.0f));
    op = opacity_of(proj);
    if (rng_next_float(sim, 29660u) * 2.0f < op) {
        float off = rng_next_float(sim, 29661u) * 80.0f * proj->scale
            + 20.0f * proj->scale;
        (void)rng_next_float(sim, 29661u);
        dpos.x = center.x + rot.x * off;
        dpos.y = center.y + rot.y * off;
        rc = new_dust_perfect_culled(sim, dpos, &vector3, 1, 29661u);
        if (rc != TR_TICK_OK)
            return rc;
        fade = 0.4f + rng_next_float(sim, 29662u) * 0.15f;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_f32(slot, "fadeIn", fade) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].fadeIn Projectile.cs 29662");
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 29663");
    }
    if (rng_next_float(sim, 29666u) * 1.5f < op) {
        rc = new_dust_perfect_culled(sim, vector2, &vector3, 1, 29667u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_190(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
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
    float num6;
    float pi;
    int rc;

    arm.x = 0.0f;
    arm.y = 0.0f;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 190 has no sim");
    if (!tr_projectile_style190_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=%d Projectile.cs 29600",
                                (int)proj->type);
    }

    /* Projectile.cs 29602-29606. SoundEngine skipped under dedServ. */
    proj->local_ai[0] += 1.0f;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 owner=%d Projectile.cs 29609",
                                (int)owner);
    }
    pl = &sim->players[owner];

    pi = k_pi();
    num = proj->local_ai[0] / proj->ai[1];
    num2 = proj->ai[0];
    num3 = to_rotation(proj->velocity);
    num4 = pi * num2 * num + num3 + num2 * pi + pl->full_rotation;
    proj->rotation = num4;

    num5 = 0.2f;
    num6 = 1.0f;
    /* Projectile.cs 29617-29631. */
    if (proj->type == 982) {
        num5 = 0.6f;
    } else if (proj->type == 997) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=997 Projectile.cs 29621");
    } else if (proj->type == 983) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=983 Projectile.cs 29624");
    } else if (proj->type == 984) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=984 Projectile.cs 29628");
    }

    mounted = mounted_center(pl);
    rc = rotated_relative_point(sim, pl, mounted, &arm);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.cs 29633. Center = arm - velocity. */
    set_center(proj, arm.x - proj->velocity.x, arm.y - proj->velocity.y);
    proj->scale = num6 + num * num5;

    if (proj->type == 972) {
        if (fabsf(num2) < 0.2f) {
            /* Projectile.cs 29636-29640. */
            proj->rotation += pi * 4.0f * num2 * 10.0f * num;
            {
                float num7 = remap_01(proj->local_ai[0], 10.0f,
                                      proj->ai[1] - 5.0f);
                tr_tick_vec2_t nrm = vec_safe_norm(proj->velocity);
                proj->position.x += nrm.x * (45.0f * num7);
                proj->position.y += nrm.y * (45.0f * num7);
                proj->scale += num7 * 0.4f;
            }
        }
        rc = style190_dust_972(sim, proj, pl);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 982) {
        rc = style190_dust_982(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->type == 997) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=997 dust Projectile.cs 29670");
    }
    if (proj->type == 983) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=983 dust Projectile.cs 29681");
    }
    if (proj->type == 984) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_190 type=984 dust Projectile.cs 29695");
    }

    /* Projectile.cs 29719. */
    proj->scale *= proj->ai[2];
    if (proj->local_ai[0] >= proj->ai[1])
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
