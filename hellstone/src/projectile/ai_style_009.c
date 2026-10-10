/* Exact port of Projectile.AI_009_MagicMissiles.
 * Oracle: Projectile.cs 30525-30721, OnTileCollide 14922-14937, Kill
 * 50966-51203. Census ai_styles.json projectile style=9.
 *
 * Supported types: Magic Missile 16, Flamelash 34, Rainbow Rod 79.
 * Type 491 uses AI_009_MagicMissiles_Old and stays fail-closed.
 *
 * Dedicated-server channel is false, so the owner releases the missile
 * (ai[0]=-1) and it flies free. Cursor steering stays unimplemented.
 * Dust.NewDust screen-culls before its own RNG; later dummy writes still
 * land on Main.dust[6000]. PlaySound and Lighting are skipped under
 * Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style9_types[] = { 16, 34, 79 };

static const float k_pi = (float)3.14159265358979323846;
static const float k_two_pi = (float)(3.14159265358979323846 * 2.0);

int tr_projectile_style9_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style9_types) / sizeof(k_style9_types[0]); i++) {
        if (k_style9_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_nan(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v, tr_tick_vec2_t fallback)
{
    float len;
    tr_tick_vec2_t o;
    if (vec_zero(v) || vec_nan(v))
        return fallback;
    len = vec_len(v);
    if (len == 0.0f || len != len)
        return fallback;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    o.x = v.x * (1.0f / len);
    o.y = v.y * (1.0f / len);
    return o;
}

static tr_tick_vec2_t vec_scale(tr_tick_vec2_t v, float s)
{
    tr_tick_vec2_t o;
    o.x = v.x * s;
    o.y = v.y * s;
    return o;
}

static tr_tick_vec2_t center_of(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + (float)(pl->height / 2);
    return c;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float angle;
    float num;
    if (target < cur) {
        num = target + k_pi * 2.0f;
        if (num - cur > cur - target)
            angle = cur + (target - cur) * amount;
        else
            angle = cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi * 2.0f;
        if (target - cur > cur - num)
            angle = cur + (num - cur) * amount;
        else
            angle = cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1175. */
    cur = wrap_angle(cur);
    target = wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    {
        float d = target - cur;
        float lo = 0.0f - max_change;
        if (d > max_change)
            d = max_change;
        if (d < lo)
            d = lo;
        cur += d;
    }
    return wrap_angle(cur);
}

static tr_tick_vec2_t move_towards(tr_tick_vec2_t cur, tr_tick_vec2_t target,
                                   float max_move)
{
    /* Utils.MoveTowards. Utils.cs 1022-1028. */
    tr_tick_vec2_t v;
    tr_tick_vec2_t z;
    float len;
    v.x = target.x - cur.x;
    v.y = target.y - cur.y;
    len = vec_len(v);
    if (len < max_move)
        return target;
    z.x = 0.0f;
    z.y = 0.0f;
    v = vec_safe_norm(v, z);
    cur.x += v.x * max_move;
    cur.y += v.y * max_move;
    return cur;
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

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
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
    return tr_ck_obj_field_fast(obj, name);
}

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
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
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int require_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t line)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 9 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static void dust_direct_fix_nan(tr_ck_value_t *slot)
{
    /* Dust.NewDustDirect Dust.cs 125-126. */
    tr_ck_value_t *vel;
    if (!slot)
        return;
    vel = ck_obj_field(slot, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        if (vel->u.vec2.x != vel->u.vec2.x || vel->u.vec2.y != vel->u.vec2.y) {
            vel->u.vec2.x = 0.0f;
            vel->u.vec2.y = 0.0f;
        }
    }
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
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

static int dust_set_vel(tr_ck_value_t *slot, float x, float y)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
    return 0;
}

static int dust_get_vel(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    *x = v->u.vec2.x;
    *y = v->u.vec2.y;
    return 0;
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

static int dust_add_pos(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int dust_get_pos(tr_ck_value_t *slot, float *x, float *y)
{
    tr_ck_value_t *v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    *x = v->u.vec2.x;
    *y = v->u.vec2.y;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 = s;
    return 0;
}

static int dust_mul_f32(tr_ck_value_t *slot, const char *name, float s)
{
    tr_ck_value_t *v = ck_obj_field(slot, name);
    if (!v || v->kind != TR_CK_KIND_F32)
        return -1;
    v->u.f32 *= s;
    return 0;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
    if (npc->active && npc->chaseable && npc->life_max > 5 && !npc->dont_take_damage
        && !npc->friendly)
        return !npc->immortal;
    return 0;
}

static int d_direct(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                    float sx, float sy, int32_t alpha, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                    float scale, int32_t *ds)
{
    /* Dust.NewDustDirect: NewDust, then a NaN velocity becomes zero.
     * Dust.cs 116-127. */
    float vx = 0.0f, vy = 0.0f;
    int rc;

    *ds = 6000;
    rc = tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, r, g, b, a, scale, ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, *ds, "velocity", &vx, &vy);
    if (rc == TR_TICK_OK && (isnan(vx) || isnan(vy)))
        rc = tr_npc_dust_set_vec2(sim, *ds, "velocity", 0.0f, 0.0f);
    return rc;
}

static int style9_type16_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int flag3)
{
    tr_tick_vec2_t circ;
    int rc;
    int32_t nx, ny, ds;
    int num10;
    int i;

    /* Projectile.cs 30662-30687. PlaySound skipped under dedServ. */
    if (proj->sound_delay == 0) {
        float ax = proj->velocity.x < 0.0f ? -proj->velocity.x : proj->velocity.x;
        float ay = proj->velocity.y < 0.0f ? -proj->velocity.y : proj->velocity.y;
        if (ax + ay > 2.0f)
            proj->sound_delay = 10;
    }
    if (tr_rng_next_max(&sim->main_rand, 9, 30668u) == 0) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 15, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
        nx = tr_rng_next_range(&sim->main_rand, -4, 5, 30671u);
        ny = tr_rng_next_range(&sim->main_rand, -4, 5, 30672u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  proj->position.x + (float)(proj->width / 2) + 4.0f + (float)nx,
                                  proj->position.y + (float)(proj->height / 2) + (float)ny);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 2.0f, 2.0f, 30674u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!flag3)
        return TR_TICK_OK;
    num10 = tr_rng_next_range(&sim->main_rand, 2, 5, 30678u);
    for (i = 0; i < num10; i++) {
        tr_tick_vec2_t c = center_of(proj);

        rc = d_direct(sim, proj->position.x, proj->position.y, proj->width, proj->height, 15,
                      0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x, c.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 0.5f, 0.5f, 30684u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style9_type34_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int flag3)
{
    tr_tick_vec2_t circ, c;
    float lerp;
    int rc;
    int num11, j;
    int32_t ds;
    uint8_t cr, cg, cb, ca;

    /* Projectile.cs 30693-30719. newColor = Color.Lerp(Transparent,
     * Crimson (220, 20, 60, 255), lerp): (int)MathHelper.Lerp per channel. */
    lerp = get_lerp_value(0.0f, 10.0f, proj->local_ai[0], 1);
    cr = (uint8_t)(int32_t)(0.0f + 220.0f * lerp);
    cg = (uint8_t)(int32_t)(0.0f + 20.0f * lerp);
    cb = (uint8_t)(int32_t)(0.0f + 60.0f * lerp);
    ca = (uint8_t)(int32_t)(0.0f + 255.0f * lerp);
    c = center_of(proj);
    if (tr_rng_next_max(&sim->main_rand, 6, 30695u) == 0) {
        rc = d_direct(sim, c.x, c.y, 0, 0, 6, proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                      100, cr, cg, cb, ca, 3.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 30699u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.15f,
                                          proj->velocity.y * 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 12, 30703u) == 0) {
        rc = d_direct(sim, c.x, c.y, 0, 0, 6, proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                      100, cr, cg, cb, ca, 1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 30705u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.15f,
                                          proj->velocity.y * 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!flag3)
        return TR_TICK_OK;
    num11 = tr_rng_next_range(&sim->main_rand, 2, 5 + (int)(lerp * 4.0f), 30710u);
    for (j = 0; j < num11; j++) {
        float px = 0.0f, py = 0.0f;

        rc = d_direct(sim, proj->position.x, proj->position.y, proj->width, proj->height, 6,
                      0.0f, 0.0f, 100, cr, cg, cb, ca, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x, c.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 0.5f, 0.5f, 30716u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (px - c.x) * lerp * 10.0f,
                                      py + (py - c.y) * lerp * 10.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_009(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *player;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int flag;
    int flag2;
    int flag3;
    int rc;
    int32_t owner;
    tr_tick_vec2_t z;
    tr_tick_vec2_t unit_y;
    float dot;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 9 has no sim");
    if (proj->type == 491) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_009_MagicMissiles_Old type=491 Projectile.cs 30528");
    }
    if (!tr_projectile_style9_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 9 type=%d Projectile.cs 30525",
                                (int)proj->type);
    }

    /* Projectile.cs 30532-30538. */
    num = 32;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_009 owner=%d Projectile.cs 30533",
                                (int)owner);
    player = &sim->players[owner];
    num2 = sim->world.max_tiles_y * 16;
    num3 = 0;
    if (proj->ai[0] >= 0.0f)
        num3 = (int)(proj->ai[1] / (float)num2);
    flag = (proj->ai[0] == -1.0f || proj->ai[0] == -2.0f);

    /* Projectile.cs 30540-30559. Type 34 frame and penetrate. */
    if (proj->type == 34) {
        if (proj->frame_counter++ >= 4) {
            int32_t frames;
            proj->frame_counter = 0;
            proj->frame += 1;
            frames = 0;
            if (proj->type >= 0 && proj->type < 1022)
                frames = sim->world.proj_frames[proj->type];
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        if (proj->penetrate == 1 && proj->ai[0] >= 0.0f && num3 == 0) {
            proj->ai[1] += (float)num2;
            num3 = 1;
            proj->net_update = 1;
        }
        if (proj->penetrate == 1 && proj->ai[0] == -1.0f) {
            proj->ai[0] = -2.0f;
            proj->net_update = 1;
        }
        if (num3 > 0 || proj->ai[0] == -2.0f)
            proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 30562-30594. */
    if (owner == sim->world.my_player) {
        if (proj->ai[0] >= 0.0f) {
            const tr_tick_item_t *held = (player->selected_item >= 0 && player->selected_item < 59)
                ? &player->inventory[player->selected_item] : NULL;

            if (player->channel && held && held->shoot == proj->type) {
                /* Main.MouseWorld, LimitPointToPlayerReachableArea. */
                tr_tick_vec2_t mw = tr_projectile_mouse_world(sim, player);
                tr_tick_vec2_t pc = player_center(player);
                float dx = mw.x - pc.x, dy = mw.y - pc.y, num3l = 1.0f;

                if (fabsf(dx) > 960.0f && num3l > 960.0f / fabsf(dx))
                    num3l = 960.0f / fabsf(dx);
                if (fabsf(dy) > 600.0f && num3l > 600.0f / fabsf(dy))
                    num3l = 600.0f / fabsf(dy);
                mw.x = pc.x + dx * num3l;
                mw.y = pc.y + dy * num3l;
                if (proj->ai[0] != mw.x || proj->ai[1] != mw.y) {
                    proj->net_update = 1;
                    proj->ai[0] = mw.x;
                    proj->ai[1] = mw.y + (float)(num2 * num3);
                }
            } else {
                int32_t num4 = -1;

                proj->net_update = 1;
                proj->ai[0] = -1.0f;
                proj->ai[1] = -1.0f;
                rc = tr_projectile_find_target_los(sim, proj, &num4);
                if (rc != TR_TICK_OK)
                    return rc;
                z.x = 0.0f;
                z.y = 0.0f;
                if (num4 != -1) {
                    proj->ai[1] = (float)num4;
                } else if (vec_len(proj->velocity) < 2.0f) {
                    /* DirectionFrom(player.Center) = Normalize(Center - pc). */
                    tr_tick_vec2_t pc = player_center(player);
                    tr_tick_vec2_t cc = center_of(proj);
                    float dx = cc.x - pc.x, dy = cc.y - pc.y;
                    float inv = 1.0f / vec_len((tr_tick_vec2_t){ dx, dy });

                    proj->velocity.x = dx * inv * (float)num;
                    proj->velocity.y = dy * inv * (float)num;
                } else {
                    proj->velocity = vec_scale(vec_safe_norm(proj->velocity, z), (float)num);
                }
            }
        }
        if (flag && proj->ai[1] == -1.0f) {
            int32_t num5 = -1;

            rc = tr_projectile_find_target_los(sim, proj, &num5);
            if (rc != TR_TICK_OK)
                return rc;
            if (num5 != -1) {
                proj->ai[1] = (float)num5;
                proj->net_update = 1;
            }
        }
    }

    {
        /* Projectile.cs 30596-30651. */
        int has_vec = 0;
        tr_tick_vec2_t vec = { 0.0f, 0.0f };
        float amount = 1.0f;

        if (proj->ai[0] > 0.0f && proj->ai[1] > 0.0f) {
            has_vec = 1;
            vec.x = proj->ai[0];
            vec.y = fmodf(proj->ai[1], (float)num2);
        }
        if (flag && proj->ai[1] >= 0.0f) {
            int32_t num6 = (int32_t)proj->ai[1];

            if (num6 >= 0 && num6 < 200) {
                const tr_tick_npc_t *n = &sim->npcs[num6];

                if (num6 < sim->npc_count && npc_can_be_chased(n)) {
                    tr_tick_vec2_t cc = center_of(proj);
                    float t, num7;

                    has_vec = 1;
                    vec.x = n->position.x + (float)(n->width / 2);
                    vec.y = n->position.y + (float)(n->height / 2);
                    t = vec_len((tr_tick_vec2_t){ cc.x - vec.x, cc.y - vec.y });
                    num7 = get_lerp_value(0.0f, 100.0f, t, 1) * get_lerp_value(600.0f, 400.0f, t, 1);
                    amount = 0.0f + (0.2f - 0.0f) * get_lerp_value(200.0f, 20.0f, 1.0f - num7, 1);
                } else {
                    proj->ai[1] = -1.0f;
                    proj->net_update = 1;
                }
            }
        }
        flag2 = flag ? 1 : 0;
        if (has_vec) {
            tr_tick_vec2_t cc = center_of(proj);
            tr_tick_vec2_t v = { vec.x - cc.x, vec.y - cc.y };

            if (vec_len(v) >= 64.0f) {
                tr_tick_vec2_t v2;
                float num8 = vec_len(v);

                z.x = 0.0f;
                z.y = 0.0f;
                flag2 = 1;
                v2 = vec_safe_norm(v, z);
                if ((float)num < num8)
                    num8 = (float)num;
                v2.x *= num8;
                v2.y *= num8;
                if (vec_len(proj->velocity) < 4.0f) {
                    /* velocity += SafeNormalize(velocity).RotatedBy(pi/4)
                     * .SafeNormalize * 4. */
                    tr_tick_vec2_t sn = vec_safe_norm(proj->velocity, z), r;
                    float c = (float)cos(0.7853981852531433), sd = (float)sin(0.7853981852531433);

                    r.x = 0.0f + (sn.x * c - sn.y * sd);
                    r.y = 0.0f + (sn.x * sd + sn.y * c);
                    r = vec_safe_norm(r, z);
                    proj->velocity.x += r.x * 4.0f;
                    proj->velocity.y += r.y * 4.0f;
                }
                if (isnan(proj->velocity.x) || isnan(proj->velocity.y)) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                /* Vector2.Lerp. */
                proj->velocity.x = proj->velocity.x + (v2.x - proj->velocity.x) * amount;
                proj->velocity.y = proj->velocity.y + (v2.y - proj->velocity.y) * amount;
            } else {
                proj->velocity.x *= 0.3f;
                proj->velocity.y *= 0.3f;
                proj->velocity.x += v.x * 0.3f;
                proj->velocity.y += v.y * 0.3f;
                flag2 = vec_len(proj->velocity) >= 2.0f;
            }
            if (proj->time_left < 60)
                proj->time_left = 60;
        }
    }

    if (flag && proj->ai[1] < 0.0f) {
        z.x = 0.0f;
        z.y = 0.0f;
        unit_y.x = 0.0f;
        unit_y.y = 1.0f;
        if (vec_len(proj->velocity) != (float)num) {
            tr_tick_vec2_t want = vec_scale(vec_safe_norm(proj->velocity, unit_y),
                                            (float)num);
            proj->velocity = move_towards(proj->velocity, want, 4.0f);
        }
        if (proj->time_left > 300)
            proj->time_left = 300;
    }

    z.x = 0.0f;
    z.y = 0.0f;
    if (flag2 && !vec_zero(proj->velocity))
        proj->rotation = angle_towards(proj->rotation,
                                       (float)atan2((double)proj->velocity.y,
                                                    (double)proj->velocity.x),
                                       k_pi / 4.0f);
    else
        proj->rotation = angle_lerp(proj->rotation, 0.0f, 0.2f);

    /* Projectile.cs 30661. */
    z.x = 0.0f;
    z.y = 0.0f;
    {
        tr_tick_vec2_t a = vec_safe_norm(proj->old_velocity, z);
        tr_tick_vec2_t b = vec_safe_norm(proj->velocity, z);
        dot = a.x * b.x + a.y * b.y;
    }
    flag3 = vec_len(proj->velocity) > 0.1f && dot < 0.2f;

    if (proj->type == 16) {
        rc = style9_type16_dust(sim, proj, flag3);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type != 34)
        return TR_TICK_OK;
    return style9_type34_dust(sim, proj, flag3);
}

int tr_projectile_ai_style_009_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int flag13;
    int flag14;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 9 collide has no sim");
    if (!tr_projectile_style9_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 9 type=%d Projectile.cs 14922",
                                (int)proj->type);
    }
    /* Projectile.cs 14922-14937. */
    flag13 = (proj->owner == sim->world.my_player);
    if (proj->type == 79) {
        flag14 = (proj->ai[0] >= 0.0f);
        flag13 = flag13 && !flag14;
        if (flag14) {
            if (proj->velocity.x != last.x)
                proj->velocity.x *= 0.1f;
            if (proj->velocity.y != last.y)
                proj->velocity.y *= 0.1f;
        }
    }
    if (flag13)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}

static int kill_oldpos_loop_16(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t trail_len)
{
    int32_t num40;
    tr_tick_vec2_t target4;
    int rc;

    /* Projectile.cs 51044-51096. hslToRgb NextFloat still runs. */
    target4 = center_of(proj);
    for (num40 = 0; num40 < trail_len; num40++) {
        tr_tick_vec2_t vector10;
        int32_t num41;
        float num42;
        tr_tick_vec2_t vector11;
        float num43;
        if (num40 < 10)
            vector10 = proj->old_pos[num40];
        else {
            vector10.x = 0.0f;
            vector10.y = 0.0f;
        }
        if (vec_zero(vector10))
            break;
        (void)rng_next_float(sim, 51050u);
        num41 = tr_rng_next_range(&sim->main_rand, 1, 4, 51051u);
        num42 = 0.3f + (1.0f - 0.3f)
            * get_lerp_value((float)trail_len, 0.0f, (float)num40, 1);
        if ((float)num40 >= (float)trail_len * 0.3f)
            num41--;
        if ((float)num40 >= (float)trail_len * 0.75f)
            num41 -= 2;
        {
            tr_tick_vec2_t d;
            float ln;
            d.x = target4.x - vector10.x;
            d.y = target4.y - vector10.y;
            ln = vec_len(d);
            /* DirectionTo(...).SafeNormalize(Vector2.Zero): Normalize
             * multiplies by 1 / Length (NaN for a zero delta), then
             * SafeNormalize renormalizes (zero for NaN). FNA Vector2. */
            {
                tr_tick_vec2_t u, zero;
                float inv = 1.0f / ln;
                u.x = d.x * inv;
                u.y = d.y * inv;
                zero.x = 0.0f;
                zero.y = 0.0f;
                vector11 = vec_safe_norm(u, zero);
            }
        }
        target4 = vector10;
        for (num43 = 0.0f; num43 < (float)num41; num43 += 1.0f) {
            tr_ck_value_t *slot;
            if (tr_rng_next_max(&sim->main_rand, 3, 51062u) == 0) {
                rc = require_culled(sim, vector10, 51063);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (dust_mul_vel(slot, rng_next_float(sim, 51065u) * 0.8f) != 0
                    || dust_set_bool(slot, "noGravity", 1) != 0
                    || dust_set_f32(slot, "scale", rng_next_float(sim, 51067u) * 0.8f)
                    != 0
                    || dust_set_f32(slot, "fadeIn",
                                    rng_next_float(sim, 51068u) * 1.2f * num42)
                    != 0
                    || dust_add_vel(slot, vector11.x * 6.0f, vector11.y * 6.0f) != 0
                    || dust_mul_f32(slot, "scale", num42) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000] Projectile.cs 51063");
                /* num44 == 6000: CloneDust skipped. Projectile.cs 51073. */
            } else {
                rc = require_culled(sim, vector10, 51083);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                dust_direct_fix_nan(slot);
                (void)tr_rng_next_max(&sim->main_rand, 2, 51084u);
                if (dust_set_bool(slot, "noGravity", 1) != 0
                    || dust_mul_vel(slot, 2.0f) != 0
                    || dust_add_vel(slot, vector11.x * 9.0f, vector11.y * 9.0f) != 0
                    || dust_mul_f32(slot, "scale", num42) != 0
                    || dust_set_f32(slot, "fadeIn",
                                    (0.6f + rng_next_float(sim, 51092u) * 0.4f)
                                        * num42)
                    != 0
                    || dust_set_bool(slot, "noLight", 1) != 0
                    || dust_set_bool(slot, "noLightEmittence", 1) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000] Projectile.cs 51083");
            }
        }
    }
    return TR_TICK_OK;
}

static int kill_burst_16(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num45;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t circ;
    float vx;
    float vy;
    int32_t n;

    /* Projectile.cs 51098-51118. */
    for (num45 = 0; num45 < 20; num45++) {
        rc = require_culled(sim, proj->position, 51099);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_direct_fix_nan(slot);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 51100");
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 51101u);
        if (dust_set_vel(slot, circ.x * 1.5f, circ.y * 1.5f) != 0
            || dust_set_f32(slot, "scale",
                            1.2f + rng_next_float(sim, 51102u) * 0.5f)
            != 0
            || dust_set_bool(slot, "noLight", 1) != 0
            || dust_set_bool(slot, "noLightEmittence", 1) != 0
            || dust_add_vel(slot, proj->velocity.x * 0.01f,
                            proj->velocity.y * 0.01f)
            != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 51101");
        if (dust_get_vel(slot, &vx, &vy) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 51107");
        n = tr_rng_next_range(&sim->main_rand, 1, 16, 51107u);
        if (dust_add_pos(slot, vx * (float)n, vy * (float)n) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 51107");

        rc = require_culled(sim, proj->position, 51108);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_direct_fix_nan(slot);
        if (dust_mul_vel(slot, 1.2f) != 0
            || dust_set_bool(slot, "noLight", 1) != 0
            || dust_set_bool(slot, "noLightEmittence", 1) != 0
            || dust_add_vel(slot, proj->velocity.x * 0.01f,
                            proj->velocity.y * 0.01f)
            != 0
            || dust_mul_f32(slot, "scale",
                            0.8f + rng_next_float(sim, 51115u) * 0.2f)
            != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 51108");
        if (dust_get_vel(slot, &vx, &vy) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 51117");
        n = tr_rng_next_range(&sim->main_rand, 1, 16, 51117u);
        if (dust_add_pos(slot, vx * (float)n, vy * (float)n) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 51117");
    }
    return TR_TICK_OK;
}

static int kill_oldpos_loop_34(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t trail_len)
{
    int32_t num46;
    tr_tick_vec2_t target5;
    int rc;

    /* Projectile.cs 51129-51183. */
    target5 = center_of(proj);
    for (num46 = 0; num46 < trail_len; num46++) {
        tr_tick_vec2_t vector12;
        int32_t num47;
        float num48;
        tr_tick_vec2_t vector13;
        float num49;
        if (num46 < 10)
            vector12 = proj->old_pos[num46];
        else {
            vector12.x = 0.0f;
            vector12.y = 0.0f;
        }
        if (vec_zero(vector12))
            break;
        (void)rng_next_float(sim, 51135u);
        num47 = tr_rng_next_range(&sim->main_rand, 1, 5, 51136u);
        num48 = 0.3f + (1.0f - 0.3f)
            * get_lerp_value((float)trail_len, 0.0f, (float)num46, 1);
        if ((float)num46 >= (float)trail_len * 0.3f)
            num47--;
        if ((float)num46 >= (float)trail_len * 0.75f)
            num47 -= 2;
        {
            tr_tick_vec2_t d;
            float ln;
            d.x = target5.x - vector12.x;
            d.y = target5.y - vector12.y;
            ln = vec_len(d);
            /* DirectionTo(...).SafeNormalize(Vector2.Zero): Normalize
             * multiplies by 1 / Length (NaN for a zero delta), then
             * SafeNormalize renormalizes (zero for NaN). FNA Vector2. */
            {
                tr_tick_vec2_t u, zero;
                float inv = 1.0f / ln;
                u.x = d.x * inv;
                u.y = d.y * inv;
                zero.x = 0.0f;
                zero.y = 0.0f;
                vector13 = vec_safe_norm(u, zero);
            }
        }
        target5 = vector12;
        for (num49 = 0.0f; num49 < (float)num47; num49 += 1.0f) {
            tr_ck_value_t *slot;
            if (tr_rng_next_max(&sim->main_rand, 3, 51147u) == 0) {
                rc = require_culled(sim, vector12, 51148);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (dust_mul_vel(slot, rng_next_float(sim, 51150u) * 0.8f) != 0
                    || dust_set_bool(slot, "noGravity", 1) != 0
                    || dust_set_f32(slot, "scale", rng_next_float(sim, 51152u) * 1.0f)
                    != 0
                    || dust_set_f32(slot, "fadeIn", rng_next_float(sim, 51153u) * 2.0f)
                    != 0
                    || dust_add_vel(slot, vector13.x * 8.0f, vector13.y * 8.0f) != 0
                    || dust_mul_f32(slot, "scale", num48) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000] Projectile.cs 51148");
            } else {
                rc = require_culled(sim, vector12, 51168);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = dust_dummy(sim, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                dust_direct_fix_nan(slot);
                if (tr_rng_next_max(&sim->main_rand, 2, 51170u) == 0) {
                    if (dust_set_bool(slot, "noGravity", 1) != 0
                        || dust_mul_f32(slot, "scale", 2.5f) != 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "Main.dust[6000] Projectile.cs 51170");
                }
                if (dust_mul_vel(slot, 2.0f) != 0
                    || dust_add_vel(slot, vector13.x * 6.0f, vector13.y * 6.0f) != 0
                    || dust_mul_f32(slot, "scale", num48) != 0
                    || dust_set_bool(slot, "noLight", 1) != 0
                    || dust_set_bool(slot, "noLightEmittence", 1) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Main.dust[6000] Projectile.cs 51176");
            }
        }
    }
    return TR_TICK_OK;
}

static int kill_burst_34(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num51;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t circ;

    /* Projectile.cs 51187-51201. */
    for (num51 = 0; num51 < 20; num51++) {
        rc = require_culled(sim, proj->position, 51188);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_direct_fix_nan(slot);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 51189");
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 51190u);
        if (dust_set_vel(slot, circ.x * 6.0f, circ.y * 6.0f) != 0
            || dust_set_f32(slot, "scale", 1.6f) != 0
            || dust_set_f32(slot, "fadeIn",
                            1.3f + rng_next_float(sim, 51192u) * 1.0f)
            != 0
            || dust_set_bool(slot, "noLight", 1) != 0
            || dust_set_bool(slot, "noLightEmittence", 1) != 0
            || dust_add_vel(slot, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f)
            != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 51190");
        rc = require_culled(sim, proj->position, 51196);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        dust_direct_fix_nan(slot);
        if (dust_mul_vel(slot, 2.0f) != 0
            || dust_set_bool(slot, "noLight", 1) != 0
            || dust_set_bool(slot, "noLightEmittence", 1) != 0
            || dust_add_vel(slot, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f)
            != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 51196");
    }
    return TR_TICK_OK;
}

static int kill_oldpos_loop_79(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t trail_len)
{
    int32_t num32;
    tr_tick_vec2_t target3;
    int rc;
    float num31;

    /* Projectile.cs 50975-51018. ParticleOrchestrator is clientOnly. */
    target3 = center_of(proj);
    num31 = rng_next_float(sim, 50976u);
    (void)num31;
    for (num32 = 0; num32 < trail_len; num32++) {
        tr_tick_vec2_t vector7;
        int32_t num33;
        float lerp_value;
        float num34;
        tr_tick_vec2_t vector8;
        float num35;
        if (num32 < 10)
            vector7 = proj->old_pos[num32];
        else {
            vector7.x = 0.0f;
            vector7.y = 0.0f;
        }
        if (vec_zero(vector7))
            break;
        num33 = tr_rng_next_range(&sim->main_rand, 1, 4, 50983u);
        lerp_value = get_lerp_value((float)trail_len, 0.0f, (float)num32, 1);
        num34 = 0.3f + (1.0f - 0.3f) * lerp_value;
        if ((float)num32 >= (float)trail_len * 0.3f)
            num33--;
        if ((float)num32 >= (float)trail_len * 0.65f)
            num33 -= 2;
        if ((float)num32 >= (float)trail_len * 0.85f)
            num33 -= 3;
        {
            tr_tick_vec2_t d;
            float ln;
            d.x = target3.x - vector7.x;
            d.y = target3.y - vector7.y;
            ln = vec_len(d);
            /* DirectionTo(...).SafeNormalize(Vector2.Zero): Normalize
             * multiplies by 1 / Length (NaN for a zero delta), then
             * SafeNormalize renormalizes (zero for NaN). FNA Vector2. */
            {
                tr_tick_vec2_t u, zero;
                float inv = 1.0f / ln;
                u.x = d.x * inv;
                u.y = d.y * inv;
                zero.x = 0.0f;
                zero.y = 0.0f;
                vector8 = vec_safe_norm(u, zero);
            }
        }
        target3 = vector7;
        for (num35 = 0.0f; num35 < (float)num33; num35 += 1.0f) {
            tr_ck_value_t *slot;
            float px;
            float py;
            tr_tick_vec2_t size_half;
            rc = require_culled(sim, vector7, 50999);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dust_mul_vel(slot, rng_next_float(sim, 51001u) * 0.8f) != 0
                || dust_set_bool(slot, "noGravity", 1) != 0
                || dust_set_f32(slot, "scale",
                                0.9f + rng_next_float(sim, 51003u) * 1.2f)
                != 0
                || dust_set_f32(slot, "fadeIn",
                                rng_next_float(sim, 51004u) * 1.2f * num34)
                != 0
                || dust_add_vel(slot, vector8.x * 6.0f, vector8.y * 6.0f) != 0
                || dust_mul_f32(slot, "scale", num34) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000] Projectile.cs 50999");
            size_half.x = (float)proj->width / 2.0f;
            size_half.y = (float)proj->height / 2.0f;
            if (dust_get_pos(slot, &px, &py) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].position Projectile.cs 51009");
            px = vector7.x + size_half.x
                + (px - (vector7.x + size_half.x)) * lerp_value;
            py = vector7.y + size_half.y
                + (py - (vector7.y + size_half.y)) * lerp_value;
            if (dust_set_pos(slot, px, py) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].position Projectile.cs 51009");
        }
    }
    return TR_TICK_OK;
}

static int kill_burst_79(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num38;
    int rc;
    tr_ck_value_t *slot;

    /* Projectile.cs 51021-51033. ParticleOrchestra is clientOnly.
     * hslToRgb(NextFloat) still draws. */
    for (num38 = 0; num38 < 14; num38++) {
        (void)rng_next_float(sim, 51029u);
        rc = require_culled(sim, proj->position, 51029);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_bool(slot, "noGravity", 1) != 0
            || dust_mul_vel(slot, 3.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] Projectile.cs 51030");
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_009_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int32_t trail_len;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 9 Kill has no sim");
    if (!tr_projectile_style9_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 9 type=%d Projectile.cs 50966",
                                (int)proj->type);
    }
    trail_len = tr_proj_sets_trail_cache_length(proj->type);
    if (trail_len <= 0)
        trail_len = 10;
    /* SoundEngine.PlaySound skipped under Main.dedServ. */
    if (proj->type == 16) {
        rc = kill_oldpos_loop_16(sim, proj, trail_len);
        if (rc != TR_TICK_OK)
            return rc;
        return kill_burst_16(sim, proj);
    }
    if (proj->type == 34) {
        rc = kill_oldpos_loop_34(sim, proj, trail_len);
        if (rc != TR_TICK_OK)
            return rc;
        return kill_burst_34(sim, proj);
    }
    rc = kill_oldpos_loop_79(sim, proj, trail_len);
    if (rc != TR_TICK_OK)
        return rc;
    return kill_burst_79(sim, proj);
}
