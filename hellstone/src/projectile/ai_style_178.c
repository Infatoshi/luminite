/* Exact port of Projectile.VanillaAI aiStyle 178 (FireCracker).
 * Oracle: Projectile.cs 28768-28770 dispatch and AI_178_FireExplosion at
 * 32246-32293. Census ai_styles.json projectile style=178 type 918.
 * Unknown types fail closed.
 *
 * First tick (localAI[0] == 0): SoundEngine.PlaySound is skipped under
 * Main.dedServ (SoundEngine.cs 87). Dust.NewDust screen-culls before its
 * own RNG (Dust.cs 161-165); RotatedByRandom / NextDouble writes still
 * land on Main.dust[6000]. Gore.NewGore runs at netMode 0 (Gore.cs 1094).
 * Later ticks increment localAI[0] and Kill at >= 10. Kill visuals for
 * type 918 are empty; the explosion dust/gore live here, not in Kill.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

int tr_projectile_style178_supported_type(int32_t type)
{
    return type == 918;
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

static tr_ck_value_t *dummy_dust(tr_tick_sim_t *sim)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
    if (!sim || !sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || (f->value.kind != TR_CK_KIND_ARRAY && f->value.kind != TR_CK_KIND_LIST))
        return NULL;
    arr = &f->value;
    if (arr->n < 6001)
        return NULL;
    return &arr->u.seq.items[6000];
}

static void dust_set_pos(tr_ck_value_t *obj, float x, float y)
{
    tr_ck_value_t *p;
    if (!obj)
        return;
    p = ck_obj_field(obj, "position");
    if (p && p->kind == TR_CK_KIND_VEC2) {
        p->u.vec2.x = x;
        p->u.vec2.y = y;
    }
}

static void dust_set_no_gravity(tr_ck_value_t *obj)
{
    tr_ck_value_t *ng;
    if (!obj)
        return;
    ng = ck_obj_field(obj, "noGravity");
    if (ng && ng->kind == TR_CK_KIND_BOOL)
        ng->b = 1u;
}

static void dust_mul_vel(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= s;
        vel->u.vec2.y *= s;
    }
}

static void dust_set_fade_in(tr_ck_value_t *obj, float v)
{
    tr_ck_value_t *f;
    if (!obj)
        return;
    f = ck_obj_field(obj, "fadeIn");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static tr_tick_vec2_t rotated_by(float x, float y, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t out;

    c = (float)cos(radians);
    s = (float)sin(radians);
    out.x = x * c - y * s;
    out.y = x * s + y * c;
    return out;
}

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, float x, float y,
                                        double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 then RotatedBy 966-974. */
    double rad;

    rad = tr_rng_next_double(&sim->main_rand, site) * max_radians
        - tr_rng_next_double(&sim->main_rand, site) * max_radians;
    return rotated_by(x, y, rad);
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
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
    if (out_slot)
        *out_slot = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 32282");
    arr = &f->value;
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
    if (out_slot)
        *out_slot = num;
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
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        ck_set_bool(obj, "sticky", 0);
    } else if (type >= 375 && type <= 377) {
        ck_set_bool(obj, "sticky", 0);
        ck_set_i32(obj, "alpha", 100);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *gore_slot_obj(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_field_t *f;

    if (slot < 0 || slot >= 600)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot >= f->value.n)
        return NULL;
    return &f->value.u.seq.items[slot];
}

static void gore_set_pos(tr_ck_value_t *obj, float x, float y)
{
    tr_ck_value_t *p;
    if (!obj)
        return;
    p = ck_obj_field(obj, "position");
    if (p && p->kind == TR_CK_KIND_VEC2) {
        p->u.vec2.x = x;
        p->u.vec2.y = y;
    }
}

static void gore_mul_vel(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= s;
        vel->u.vec2.y *= s;
    }
}

static void gore_add_vel(tr_ck_value_t *obj, float dx, float dy)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x += dx;
        vel->u.vec2.y += dy;
    }
}

static float proj_center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 79. Integer half-size. */
    return proj->position.x + (float)(proj->width / 2);
}

static float proj_center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int first_tick_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const double k_pi = 3.1415927410125732;
    tr_ck_value_t *dust;
    tr_tick_vec2_t spin;
    tr_tick_vec2_t spin2;
    float cx;
    float cy;
    float half_w;
    float nd;
    float rot;
    int i;
    int rc;
    int32_t gore_type;
    int32_t gore_slot;
    int32_t nx;
    int32_t ny;
    int32_t dx;
    int32_t dy;

    /* SoundEngine.PlaySound(Item14). SoundEngine.cs 87. skipped under dedServ. */

    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 32251");
    }

    cx = proj_center_x(proj);
    cy = proj_center_y(proj);
    half_w = (float)proj->width / 2.0f;
    dust = dummy_dust(sim);

    /* Projectile.cs 32250-32253. Four smoke dusts. NewDust culled. */
    for (i = 0; i < 4; i++) {
        spin = rotated_by_random(sim, 0.0f, 1.0f, k_pi, 32252u);
        nd = (float)tr_rng_next_double(&sim->main_rand, 32252u);
        dust_set_pos(dust, cx + spin.x * nd * half_w, cy + spin.y * nd * half_w);
    }

    /* Projectile.cs 32255-32265. Thirty fire dust pairs. */
    for (i = 0; i < 30; i++) {
        spin = rotated_by_random(sim, 0.0f, 1.0f, k_pi, 32257u);
        nd = (float)tr_rng_next_double(&sim->main_rand, 32257u);
        dust_set_pos(dust, cx + spin.x * nd * half_w, cy + spin.y * nd * half_w);
        dust_set_no_gravity(dust);
        dust_mul_vel(dust, 3.0f);

        spin = rotated_by_random(sim, 0.0f, 1.0f, k_pi, 32261u);
        nd = (float)tr_rng_next_double(&sim->main_rand, 32261u);
        dust_set_pos(dust, cx + spin.x * nd * half_w, cy + spin.y * nd * half_w);
        dust_mul_vel(dust, 2.0f);
        dust_set_no_gravity(dust);
        dust_set_fade_in(dust, 2.5f);
    }

    /* Projectile.cs 32267-32272. Ten fire dusts along velocity. */
    rot = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
    for (i = 0; i < 10; i++) {
        spin = rotated_by_random(sim, 1.0f, 0.0f, k_pi, 32269u);
        spin2 = rotated_by(spin.x, spin.y, (double)rot);
        dust_set_pos(dust, cx + spin2.x * half_w, cy + spin2.y * half_w);
        dust_set_no_gravity(dust);
        dust_mul_vel(dust, 3.0f);
    }

    /* Projectile.cs 32274-32279. Ten smoke dusts along velocity. */
    for (i = 0; i < 10; i++) {
        spin = rotated_by_random(sim, 1.0f, 0.0f, k_pi, 32276u);
        spin2 = rotated_by(spin.x, spin.y, (double)rot);
        dust_set_pos(dust, cx + spin2.x * half_w, cy + spin2.y * half_w);
        dust_set_no_gravity(dust);
        dust_mul_vel(dust, 3.0f);
    }

    /* Projectile.cs 32281-32287. Two smoke gores. */
    for (i = 0; i < 2; i++) {
        nx = tr_rng_next_max(&sim->main_rand, 100, 32282u);
        ny = tr_rng_next_max(&sim->main_rand, 100, 32282u);
        gore_type = tr_rng_next_range(&sim->main_rand, 61, 64, 32282u);
        gore_slot = 600;
        rc = gore_new(sim,
                      proj->position.x + (float)(proj->width * nx) / 100.0f
                          - 10.0f,
                      proj->position.y + (float)(proj->height * ny) / 100.0f
                          - 10.0f,
                      0.0f, 0.0f, gore_type, 1.0f, &gore_slot);
        if (rc != TR_TICK_OK)
            return rc;
        {
            tr_ck_value_t *gore = gore_slot_obj(sim, gore_slot);
            spin = rotated_by_random(sim, 0.0f, 1.0f, k_pi, 32283u);
            nd = (float)tr_rng_next_double(&sim->main_rand, 32283u);
            gore_set_pos(gore, cx + spin.x * nd * half_w,
                         cy + spin.y * nd * half_w);
            gore_mul_vel(gore, 0.3f);
            dx = tr_rng_next_range(&sim->main_rand, -10, 11, 32285u);
            dy = tr_rng_next_range(&sim->main_rand, -10, 11, 32286u);
            gore_add_vel(gore, (float)dx * 0.05f, (float)dy * 0.05f);
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_178(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 178 has no sim");
    if (!tr_projectile_style178_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_178 type=%d Projectile.cs 32246",
                                (int)proj->type);
    }

    /* Projectile.cs 32248-32288. First-tick explosion visuals. */
    if (proj->local_ai[0] == 0.0f) {
        rc = first_tick_visuals(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 32290-32292. */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= 10.0f)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
