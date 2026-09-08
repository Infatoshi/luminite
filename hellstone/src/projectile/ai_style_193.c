/* Exact port of Projectile.VanillaAI aiStyle 193 (Flamethrower).
 * Oracle: Projectile.cs 28812-28814 dispatch and AI_193_Flamethrower at
 * 29183-29232. Census ai_styles.json projectile style=193 type 85.
 * Unknown types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165).
 * Argument draws and writes after a culled NewDust still land on
 * Main.dust[6000]. Lighting and sound are absent from this body.
 * Tile collide lives in the Update shell (Projectile.cs 14373-14376).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style193_types[] = { 85 };

int tr_projectile_style193_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style193_types) / sizeof(k_style193_types[0]); i++) {
        if (k_style193_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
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

static tr_ck_value_t *dummy_dust_obj(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim || !sim->ck)
        return NULL;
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
        return NULL;
    return &arr->u.seq.items[6000];
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-216. */
    if (clamped) {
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
    }
    return (t - from) / (to - from);
}

static float math_helper_lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float utils_remap(float value, float from_min, float from_max,
                         float to_min, float to_max)
{
    /* Utils.Remap clamped=true. Utils.cs 224. */
    return math_helper_lerp(to_min, to_max,
                            get_lerp_value(from_min, from_max, value, 1));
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

static int vec_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_has_nans(tr_tick_vec2_t v)
{
    /* Vector2.HasNaNs. Utils.cs 997-1001. */
    return v.x != v.x || v.y != v.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v)
{
    /* Utils.SafeNormalize -> Vector2.Normalize. Utils.cs 1046-1051,
     * FNA Vector2.cs 712-717. Reciprocal multiply, not divide. */
    tr_tick_vec2_t z;
    float val;
    z.x = 0.0f;
    z.y = 0.0f;
    if (vec_zero(v) || vec_has_nans(v))
        return z;
    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    z.x = v.x * val;
    z.y = v.y * val;
    return z;
}

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, float x, float y,
                                        double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 then RotatedBy 966-974. */
    double rad;
    float c;
    float s;
    tr_tick_vec2_t out;

    rad = tr_rng_next_double(&sim->main_rand, site) * max_radians
        - tr_rng_next_double(&sim->main_rand, site) * max_radians;
    c = (float)cos(rad);
    s = (float)sin(rad);
    out.x = x * c - y * s;
    out.y = x * s + y * c;
    return out;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t width, int32_t height)
{
    /* Entity.Center getter. Entity.cs 73-74. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(width / 2);
    c.y = pos.y + (float)(height / 2);
    return c;
}

static void dust_zero_if_nan(tr_ck_value_t *obj)
{
    /* Dust.NewDustDirect HasNaNs -> Vector2.Zero. Dust.cs 125-126. */
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2
        && (vel->u.vec2.x != vel->u.vec2.x || vel->u.vec2.y != vel->u.vec2.y)) {
        vel->u.vec2.x = 0.0f;
        vel->u.vec2.y = 0.0f;
    }
}

static int flame_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float local)
{
    tr_tick_vec2_t center;
    tr_tick_vec2_t circ;
    tr_tick_vec2_t pos;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *scale;
    tr_ck_value_t *ng;
    float remap;
    float factor;
    int boost;

    /* Projectile.cs 29203-29220. NextFloat then NextVector2Circular. */
    if (rng_next_float(sim, 29203u) >= 0.25f)
        return TR_TICK_OK;

    center = entity_center(proj->position, proj->width, proj->height);
    circ = next_vector2_circular(sim, 60.0f, 60.0f, 29205u);
    remap = utils_remap(local, 0.0f, 72.0f, 0.5f, 1.0f);
    pos.x = center.x + circ.x * remap;
    pos.y = center.y + circ.y * remap;

    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 29205");
    }

    obj = dummy_dust_obj(sim);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing Projectile.cs 29205");
    }
    dust_zero_if_nan(obj);

    boost = tr_rng_next_max(&sim->main_rand, 4, 29206u) == 0;
    vel = ck_obj_field(obj, "velocity");
    scale = ck_obj_field(obj, "scale");
    ng = ck_obj_field(obj, "noGravity");
    if (boost) {
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
        if (scale && scale->kind == TR_CK_KIND_F32)
            scale->u.f32 *= 3.0f;
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 2.0f;
            vel->u.vec2.y *= 2.0f;
        }
    } else if (scale && scale->kind == TR_CK_KIND_F32) {
        scale->u.f32 *= 1.5f;
    }
    if (scale && scale->kind == TR_CK_KIND_F32)
        scale->u.f32 *= 1.5f;
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= 1.2f;
        vel->u.vec2.y *= 1.2f;
        factor = utils_remap(local, 0.0f, 60.0f * 0.75f, 1.0f, 0.1f)
            * utils_remap(local, 0.0f, 60.0f * 0.1f, 0.1f, 1.0f);
        vel->u.vec2.x += proj->velocity.x * factor;
        vel->u.vec2.y += proj->velocity.y * factor;
    }
    return TR_TICK_OK;
}

static int smoke_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    tr_tick_vec2_t pcenter;
    tr_tick_vec2_t delta;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t circ;
    tr_tick_vec2_t pos;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *scale;
    tr_ck_value_t *ng;
    int32_t owner;

    /* Projectile.cs 29222-29230. */
    if (rng_next_float(sim, 29222u) >= 0.5f)
        return TR_TICK_OK;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "style 193 smoke owner=%d Projectile.cs 29223",
                                (int)owner);
    }
    pl = &sim->players[owner];
    pcenter = entity_center(pl->position, pl->width, pl->height);
    center = entity_center(proj->position, proj->width, proj->height);
    delta.x = center.x - pcenter.x;
    delta.y = center.y - pcenter.y;
    delta = vec_safe_norm(delta);
    vector = rotated_by_random(sim, delta.x, delta.y, 0.19634954631328583, 29224u);
    vector.x *= 7.0f;
    vector.y *= 7.0f;

    circ = next_vector2_circular(sim, 50.0f, 50.0f, 29226u);
    pos.x = center.x + circ.x - vector.x * 2.0f;
    pos.y = center.y + circ.y - vector.y * 2.0f;

    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 29226");
    }

    obj = dummy_dust_obj(sim);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing Projectile.cs 29226");
    }
    dust_zero_if_nan(obj);
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x = vector.x;
        vel->u.vec2.y = vector.y;
    }
    scale = ck_obj_field(obj, "scale");
    if (scale && scale->kind == TR_CK_KIND_F32)
        scale->u.f32 *= 1.1f + rng_next_float(sim, 29229u) * 0.2f;
    /* customData is schema-skipped (object). NextFloat still runs. */
    (void)rng_next_float(sim, 29230u);
    return TR_TICK_OK;
}

static tr_ck_value_t *proj_field(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                 const char *name)
{
    tr_ck_value_t *obj;
    int32_t slot;

    if (!sim || !sim->ck || !proj)
        return NULL;
    slot = proj->who_am_i;
    if (slot < 0 || slot >= sim->ck->projectiles.count)
        return NULL;
    obj = &sim->ck->projectiles.objects[slot];
    return ck_obj_field(obj, name);
}

static void seq_shift_from_10(tr_ck_value_t *arr)
{
    int32_t i;
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return;
    if (arr->n < 11)
        return;
    for (i = arr->n - 1; i > 10; i--)
        arr->u.seq.items[i] = arr->u.seq.items[i - 1];
}

static int seq_vec2(tr_ck_value_t *arr, int32_t i, float *x, float *y)
{
    tr_ck_value_t *v;
    if (!arr || i < 0 || i >= arr->n)
        return 0;
    v = &arr->u.seq.items[i];
    if (v->kind != TR_CK_KIND_VEC2)
        return 0;
    *x = v->u.vec2.x;
    *y = v->u.vec2.y;
    return 1;
}

static void seq_set_vec2(tr_ck_value_t *arr, int32_t i, float x, float y)
{
    tr_ck_value_t *v;
    if (!arr || i < 0 || i >= arr->n)
        return;
    v = &arr->u.seq.items[i];
    if (v->kind != TR_CK_KIND_VEC2)
        return;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
}

static void seq_set_f32(tr_ck_value_t *arr, int32_t i, float s)
{
    tr_ck_value_t *v;
    if (!arr || i < 0 || i >= arr->n)
        return;
    v = &arr->u.seq.items[i];
    if (v->kind == TR_CK_KIND_F32)
        v->u.f32 = s;
}

static void seq_set_i32(tr_ck_value_t *arr, int32_t i, int32_t s)
{
    tr_ck_value_t *v;
    if (!arr || i < 0 || i >= arr->n)
        return;
    v = &arr->u.seq.items[i];
    if (v->kind == TR_CK_KIND_I32)
        v->u.i32 = s;
}

int tr_projectile_style193_trail_tail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                      tr_tick_vec2_t saved_pos9, float saved_rot9,
                                      int32_t saved_dir9)
{
    tr_ck_value_t *old_pos;
    tr_ck_value_t *old_rot;
    tr_ck_value_t *old_dir;
    int32_t i;
    int32_t n;
    float amount;

    /* TrailingMode 3 over TrailCacheLength 60. Bind cap is 10; extra
     * slots live in the checkpoint array. Projectile.cs 13416-13437. */
    if (!sim || !proj)
        return TR_TICK_OK;
    old_pos = proj_field(sim, proj, "oldPos");
    old_rot = proj_field(sim, proj, "oldRot");
    old_dir = proj_field(sim, proj, "oldSpriteDirection");
    if (!old_pos || (old_pos->kind != TR_CK_KIND_ARRAY && old_pos->kind != TR_CK_KIND_LIST)
        || old_pos->n <= 10)
        return TR_TICK_OK;

    seq_shift_from_10(old_pos);
    seq_shift_from_10(old_rot);
    seq_shift_from_10(old_dir);
    seq_set_vec2(old_pos, 10, saved_pos9.x, saved_pos9.y);
    seq_set_f32(old_rot, 10, saved_rot9);
    seq_set_i32(old_dir, 10, saved_dir9);

    amount = 0.65f;
    n = old_pos->n;
    for (i = n - 1; i > 10; i--) {
        float ax, ay, bx, by, dx, dy, len, nx, ny, val;
        if (!seq_vec2(old_pos, i, &ax, &ay) || !seq_vec2(old_pos, i - 1, &bx, &by))
            continue;
        if (ax == 0.0f && ay == 0.0f)
            continue;
        dx = ax - bx;
        dy = ay - by;
        len = (float)sqrt((double)((dx * dx) + (dy * dy)));
        if (len > 2.0f) {
            ax = ax + (bx - ax) * amount;
            ay = ay + (by - ay) * amount;
            seq_set_vec2(old_pos, i, ax, ay);
        }
        dx = bx - ax;
        dy = by - ay;
        if (dx == 0.0f && dy == 0.0f) {
            seq_set_f32(old_rot, i, 0.0f);
        } else {
            val = 1.0f / (float)sqrt((double)((dx * dx) + (dy * dy)));
            nx = dx * val;
            ny = dy * val;
            seq_set_f32(old_rot, i, (float)atan2((double)ny, (double)nx));
        }
    }
    {
        float ax, ay, bx, by, dx, dy, len, nx, ny, val;
        bx = proj->old_pos[9].x;
        by = proj->old_pos[9].y;
        if (seq_vec2(old_pos, 10, &ax, &ay) && !(ax == 0.0f && ay == 0.0f)) {
            dx = ax - bx;
            dy = ay - by;
            len = (float)sqrt((double)((dx * dx) + (dy * dy)));
            if (len > 2.0f) {
                ax = ax + (bx - ax) * amount;
                ay = ay + (by - ay) * amount;
                seq_set_vec2(old_pos, 10, ax, ay);
            }
            dx = bx - ax;
            dy = by - ay;
            if (dx == 0.0f && dy == 0.0f) {
                seq_set_f32(old_rot, 10, 0.0f);
            } else {
                val = 1.0f / (float)sqrt((double)((dx * dx) + (dy * dy)));
                nx = dx * val;
                ny = dy * val;
                seq_set_f32(old_rot, 10, (float)atan2((double)ny, (double)nx));
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_193(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int flag;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 193 has no sim");
    if (!tr_projectile_style193_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 193 type=%d Projectile.cs 29183",
                                (int)proj->type);
    }

    /* Projectile.cs 29185-29193. */
    proj->local_ai[0] += 1.0f;
    num = 60;
    num2 = 12;
    num3 = num + num2;
    if (proj->local_ai[0] >= (float)num3) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[0] >= (float)num) {
        proj->velocity.x *= 0.95f;
        proj->velocity.y *= 0.95f;
    }

    /* Projectile.cs 29195-29231. */
    flag = proj->ai[0] == 1.0f;
    num4 = 50;
    num5 = num4;
    if (flag) {
        num4 = 0;
        num5 = num;
    }
    if (proj->local_ai[0] < (float)num5) {
        rc = flame_dust(sim, proj, proj->local_ai[0]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num4 > 0 && proj->local_ai[0] >= (float)num4) {
        rc = smoke_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
