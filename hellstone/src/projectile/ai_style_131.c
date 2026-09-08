/* Exact port of Projectile.AI_131_FlameBurstShot (ProjAIStyleID.DD2FlameBurst).
 * Oracle: Projectile.cs 28480-28482 dispatch, body 49277-49313.
 * Kill explosion at Projectile.cs 51541-51623.
 *
 * Supported types: Flameburst T1/T2/T3 shot 664, 666, 668. Unknown types
 * fail closed. Dust.NewDust screen-culls before its own RNG (Dust.cs
 * 161-165); writes after a culled NewDust land on Main.dust[6000].
 * SoundEngine is skipped under Main.dedServ. Gore.NewGore runs at
 * netMode 0 (Gore.cs 1094).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style131_types[] = { 664, 666, 668 };

int tr_projectile_style131_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style131_types) / sizeof(k_style131_types[0]); i++) {
        if (k_style131_types[i] == type)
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

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t vec_mul_f(tr_tick_vec2_t v, float s)
{
    v.x *= s;
    v.y *= s;
    return v;
}

static tr_tick_vec2_t vec_add(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    a.x += b.x;
    a.y += b.y;
    return a;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 118. width/2 is integer division. */
    return vec2(proj->position.x + (float)(proj->width / 2),
                proj->position.y + (float)(proj->height / 2));
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static double kill_pi(void)
{
    /* Projectile.cs 51570 literal 3.1415927410125732 ((double)(float)PI). */
    return 3.1415927410125732;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy with default center. Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static tr_tick_vec2_t vec_rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t p,
                                            double max_rad, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988. Two NextDouble draws. */
    double a;
    double b;

    a = tr_rng_next_double(&sim->main_rand, site) * max_rad;
    b = tr_rng_next_double(&sim->main_rand, site) * max_rad;
    return vec_rotated_by(p, a - b);
}

static int32_t math_sign_f(float v)
{
    /* System.Math.Sign(float). Zero stays 0. */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static int require_offscreen(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *dummy_dust_obj(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;

    if (!sim || !sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST)
        || f->value.n < 6001)
        return NULL;
    return &f->value.u.seq.items[6000];
}

static int dummy_fail(tr_tick_sim_t *sim, const char *what, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", what,
                            (unsigned)site);
}

static int dummy_set_bool(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                          const char *name, int v, uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, name, site);
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return dummy_fail(sim, name, site);
    f->b = v ? 1u : 0u;
    return TR_TICK_OK;
}

static int dummy_add_f32(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                         const char *name, float add, uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, name, site);
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return dummy_fail(sim, name, site);
    f->u.f32 += add;
    return TR_TICK_OK;
}

static int dummy_set_f32(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                         const char *name, float v, uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, name, site);
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return dummy_fail(sim, name, site);
    f->u.f32 = v;
    return TR_TICK_OK;
}

static int dummy_set_pos(tr_tick_sim_t *sim, tr_ck_value_t *slot,
                         tr_tick_vec2_t p, uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, "position", site);
    f = ck_obj_field(slot, "position");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return dummy_fail(sim, "position", site);
    f->u.vec2.x = p.x;
    f->u.vec2.y = p.y;
    return TR_TICK_OK;
}

static int dummy_mul_vel(tr_tick_sim_t *sim, tr_ck_value_t *slot, float s,
                         uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, "velocity", site);
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return dummy_fail(sim, "velocity", site);
    f->u.vec2.x *= s;
    f->u.vec2.y *= s;
    return TR_TICK_OK;
}

static int dummy_mul_vel_y(tr_tick_sim_t *sim, tr_ck_value_t *slot, float s,
                           uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, "velocity", site);
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return dummy_fail(sim, "velocity", site);
    f->u.vec2.y *= s;
    return TR_TICK_OK;
}

static int dummy_add_vel_y(tr_tick_sim_t *sim, tr_ck_value_t *slot, float dy,
                           uint32_t site)
{
    tr_ck_value_t *f;
    if (!slot)
        return dummy_fail(sim, "velocity", site);
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return dummy_fail(sim, "velocity", site);
    f->u.vec2.y += dy;
    return TR_TICK_OK;
}

static int dummy_vel_y(tr_ck_value_t *slot, float *out)
{
    tr_ck_value_t *f;
    if (!slot) {
        *out = 0.0f;
        return 0;
    }
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    *out = f->u.vec2.y;
    return 0;
}

static int style131_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    float vy;
    int rc;
    int32_t r;

    /* Projectile.cs 49301-49309. Next(2) always runs. NewDust is culled
     * off-screen; Next(1) is always 0 but still draws. */
    r = tr_rng_next_max(&sim->main_rand, 2, 49301u);
    if (r == 0)
        return TR_TICK_OK;
    rc = require_offscreen(sim, proj->position, 49302u);
    if (rc != TR_TICK_OK)
        return rc;
    slot = dummy_dust_obj(sim);
    rc = dummy_set_bool(sim, slot, "noGravity", 1, 49303u);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dummy_mul_vel(sim, slot, 0.3f, 49304u);
    if (rc != TR_TICK_OK)
        return rc;
    (void)tr_rng_next_max(&sim->main_rand, 1, 49305u);
    if (dummy_vel_y(slot, &vy) != 0)
        return dummy_fail(sim, "velocity", 49306u);
    rc = dummy_add_vel_y(sim, slot, (float)math_sign_f(vy) * 1.2f, 49306u);
    if (rc != TR_TICK_OK)
        return rc;
    return dummy_add_f32(sim, slot, "fadeIn", 0.5f, 49307u);
}

int tr_projectile_ai_style_131(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num;
    int32_t i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 131 has no sim");
    if (!tr_projectile_style131_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 131 type=%d Projectile.cs 49279",
                                (int)proj->type);
    }

    /* Projectile.cs 49279-49280. Types 664/666/668 only. */

    /* Projectile.cs 49282-49285. PlayTrackedSound skipped under dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    /* Projectile.cs 49287-49291. */
    if (proj->alpha > 0) {
        proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 49293-49310. */
    num = 1;
    if (proj->type == 666)
        num = 2;
    if (proj->type == 668)
        num = 3;
    for (i = 0; i < num; i++) {
        rc = style131_ai_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 49312. */
    proj->rotation = to_rotation(proj->velocity) + pi_f() / 2.0f;
    return TR_TICK_OK;
}

static int style131_kill_dust_pos(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                  tr_ck_value_t *slot, tr_tick_vec2_t unit,
                                  float span, int rotate_by_vel, int with_mag,
                                  uint32_t site)
{
    tr_tick_vec2_t dir;
    tr_tick_vec2_t pos;
    float scale;
    int rc;

    rc = require_offscreen(sim, proj->position, site);
    if (rc != TR_TICK_OK)
        return rc;
    dir = vec_rotated_by_random(sim, unit, kill_pi(), site);
    if (rotate_by_vel)
        dir = vec_rotated_by(dir, (double)to_rotation(proj->velocity));
    scale = span;
    if (with_mag)
        scale *= (float)tr_rng_next_double(&sim->main_rand, site);
    pos = vec_add(proj_center(proj), vec_mul_f(dir, scale));
    return dummy_set_pos(sim, slot, pos, site);
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_idx)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_idx)
        *out_idx = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 51611");
    arr = &f->value;
    if (arr->n < 601)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore too short Projectile.cs 51611");
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;
        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (out_idx)
        *out_idx = num;
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
    ck_set_bool(obj, "behindTiles", 0);
    ck_set_f32(obj, "light", 0.0f);
    ck_set_vec2(obj, "position", x, y);
    dy = tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    dx = tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    vy -= (float)dy * 0.1f;
    vx += (float)dx * 0.1f;
    ck_set_vec2(obj, "velocity", vx, vy);
    ck_set_i32(obj, "type", type);
    ck_set_bool(obj, "active", 1);
    ck_set_i32(obj, "alpha", 0);
    ck_set_f32(obj, "rotation", 0.0f);
    ck_set_f32(obj, "scale", scale);
    if (type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int style131_kill_gore(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              tr_ck_value_t *gore_arr)
{
    int32_t n;
    int32_t gt;
    int32_t idx;
    int32_t wx;
    int32_t hy;
    float x;
    float y;
    tr_tick_vec2_t dir;
    tr_tick_vec2_t pos;
    float mag;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    int rc;
    int32_t r;

    /* Projectile.cs 51610-51622. Next(100) twice and Next(61,64) run
     * before NewGore. NewGore then draws Next(10,31) and Next(-20,21). */
    wx = tr_rng_next_max(&sim->main_rand, 100, 51611u);
    hy = tr_rng_next_max(&sim->main_rand, 100, 51611u);
    x = proj->position.x + (float)(proj->width * wx) / 100.0f - 10.0f;
    y = proj->position.y + (float)(proj->height * hy) / 100.0f - 10.0f;
    gt = tr_rng_next_range(&sim->main_rand, 61, 64, 51611u);
    rc = gore_new(sim, x, y, 0.0f, 0.0f, gt, 1.0f, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    if (!gore_arr || gore_arr->kind != TR_CK_KIND_ARRAY || idx < 0
        || idx >= gore_arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore[%d] Projectile.cs 51612", (int)idx);
    obj = &gore_arr->u.seq.items[idx];
    dir = vec_rotated_by_random(sim, vec2(0.0f, 1.0f), kill_pi(), 51612u);
    mag = (float)tr_rng_next_double(&sim->main_rand, 51612u);
    pos = vec_add(proj_center(proj),
                  vec_mul_f(dir, mag * (float)proj->width / 2.0f));
    pos.x -= 16.0f;
    pos.y -= 16.0f;
    r = tr_rng_next_max(&sim->main_rand, 2, 51615u);
    if (r == 0)
        pos.y -= 30.0f;
    ck_set_vec2(obj, "position", pos.x, pos.y);
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore[%d].velocity Projectile.cs 51619",
                                (int)idx);
    vel->u.vec2.x *= 0.3f;
    vel->u.vec2.y *= 0.3f;
    n = tr_rng_next_range(&sim->main_rand, -10, 11, 51620u);
    vel->u.vec2.x += (float)n * 0.05f;
    n = tr_rng_next_range(&sim->main_rand, -10, 11, 51621u);
    vel->u.vec2.y += (float)n * 0.05f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_131_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    tr_ck_field_t *gf;
    int32_t num95;
    int32_t num96;
    int32_t num97;
    int32_t num98;
    int32_t num99;
    int32_t num100;
    float num101;
    int32_t i;
    int rc;
    float vy;
    int t3;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 131 Kill has no sim");
    if (!tr_projectile_style131_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 131 type=%d Projectile.cs 51541",
                                (int)proj->type);
    }

    /* Projectile.cs 51541-51623. PlaySound skipped under dedServ.
     * Resize and Damage run in tr_projectile_kill before this. */
    num95 = 4;
    num96 = 20;
    num97 = 10;
    num98 = 20;
    num99 = 20;
    num100 = 4;
    num101 = 1.5f;
    t3 = 0;
    if (proj->owner >= 0 && proj->owner < TR_TICK_SIM_PLAYER_CAP
        && sim->players[proj->owner].set_apprentice_t3)
        t3 = 1;
    if (t3) {
        num95 += 4;
        num99 += 10;
        num96 += 20;
        num98 += 30;
        num97 /= 2;
        num100 += 4;
        num101 += 0.5f;
    }

    slot = dummy_dust_obj(sim);

    for (i = 0; i < num95; i++) {
        rc = style131_kill_dust_pos(sim, proj, slot, vec2(0.0f, 1.0f),
                                    (float)proj->width / 2.0f, 0, 1, 51569u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num96; i++) {
        rc = style131_kill_dust_pos(sim, proj, slot, vec2(0.0f, 1.0f),
                                    (float)proj->width / 10.0f, 0, 1, 51574u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_mul_vel(sim, slot, 16.0f, 51577u);
        if (rc != TR_TICK_OK)
            return rc;
        if (dummy_vel_y(slot, &vy) != 0)
            return dummy_fail(sim, "velocity", 51578u);
        if (vy > -2.0f) {
            rc = dummy_mul_vel_y(sim, slot, -0.4f, 51579u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = dummy_set_bool(sim, slot, "noLight", 1, 51581u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_set_bool(sim, slot, "noGravity", 1, 51582u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num98; i++) {
        rc = style131_kill_dust_pos(sim, proj, slot, vec2(0.0f, 1.0f),
                                    (float)proj->width / 2.0f, 0, 1, 51586u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_mul_vel(sim, slot, 2.0f, 51589u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_set_bool(sim, slot, "noGravity", 1, 51590u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_set_f32(sim, slot, "fadeIn", num101, 51591u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num97; i++) {
        rc = style131_kill_dust_pos(sim, proj, slot, vec2(1.0f, 0.0f),
                                    (float)proj->width / 2.0f, 1, 0, 51595u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_set_bool(sim, slot, "noGravity", 1, 51597u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_mul_vel(sim, slot, 3.0f, 51599u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num99; i++) {
        rc = style131_kill_dust_pos(sim, proj, slot, vec2(1.0f, 0.0f),
                                    (float)proj->width / 2.0f, 1, 0, 51603u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_set_bool(sim, slot, "noGravity", 1, 51605u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dummy_mul_vel(sim, slot, 3.0f, 51607u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    gf = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!gf || gf->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 51611");
    for (i = 0; i < num100; i++) {
        rc = style131_kill_gore(sim, proj, &gf->value);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
