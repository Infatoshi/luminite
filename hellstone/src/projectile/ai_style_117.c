/* Exact port of Projectile.VanillaAI aiStyle 117 (daybreak / solar
 * explosion / stardust cell / helfire). Oracle: Projectile.cs 26762-26918
 * dispatch and Kill type 608 at 51885-51936. Census types 608, 612, 624,
 * 953. Unknown types fail closed. Dust.NewDust screen-culls before RNG
 * (Dust.cs 161-165); later writes land on Main.dust[6000]. PlaySound and
 * Lighting.AddLight return under dedServ / TerraRL_Headless before RNG.
 * Gore.NewGore runs at netMode 0.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style117_types[] = { 608, 612, 624, 953 };

int tr_projectile_style117_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style117_types) / sizeof(k_style117_types[0]); i++) {
        if (k_style117_types[i] == type)
            return 1;
    }
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    int32_t num;
    int32_t rx, ry, rw, rh, vx, vy;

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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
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

static int dummy_fail(tr_tick_sim_t *sim, const char *field, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", field,
                            (unsigned)site);
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *proj, tr_tick_vec2_t c)
{
    proj->position.x = c.x - (float)(proj->width / 2);
    proj->position.y = c.y - (float)(proj->height / 2);
}

static tr_tick_vec2_t rotated_by(tr_tick_vec2_t v, double radians)
{
    float c;
    float s;
    tr_tick_vec2_t r;
    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t v,
                                       double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988. Two NextDouble draws. */
    double a;
    double b;
    a = tr_rng_next_double(&sim->main_rand, site);
    b = tr_rng_next_double(&sim->main_rand, site);
    return rotated_by(v, a * max_radians - b * max_radians);
}

static tr_tick_vec2_t unit_y(void)
{
    tr_tick_vec2_t v;
    v.x = 0.0f;
    v.y = 1.0f;
    return v;
}

static tr_tick_vec2_t unit_x(void)
{
    tr_tick_vec2_t v;
    v.x = 1.0f;
    v.y = 0.0f;
    return v;
}

static float vec_length(tr_tick_vec2_t v)
{
    return sqrtf(v.x * v.x + v.y * v.y);
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. Zero yields NaN, matching XNA. */
    float len = vec_length(v);
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    v.x *= 1.0f / len;
    v.y *= 1.0f / len;
    return v;
}

static int require_culled(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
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

static int dust_get_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t *out)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2 || !out)
        return -1;
    out->x = f->u.vec2.x;
    out->y = f->u.vec2.y;
    return 0;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = v.x;
    f->u.vec2.y = v.y;
    return 0;
}

static int flag55_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 26793-26828. PlaySound skipped under dedServ. */
    int i;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t c;
    tr_tick_vec2_t spin;
    double nd;
    float half_w;
    uint32_t site = 26795u;

    rc = require_culled(sim, proj->position, site);
    if (rc != TR_TICK_OK)
        return rc;
    c = proj_center(proj);
    half_w = (float)proj->width / 2.0f;
    for (i = 0; i < 4; i++) {
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * (float)nd * half_w;
        spin.y = c.y + spin.y * (float)nd * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
    }
    for (i = 0; i < 10; i++) {
        tr_tick_vec2_t vel;
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            spin.x = c.x + spin.x * (float)nd * half_w;
            spin.y = c.y + spin.y * (float)nd * half_w;
            if (dust_set_vec2(slot, "position", spin) != 0)
                return dummy_fail(sim, "position", site);
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", site);
            if (dust_get_vec2(slot, "velocity", &vel) != 0)
                return dummy_fail(sim, "velocity", site);
            vel.x *= 3.0f;
            vel.y *= 3.0f;
            if (dust_set_vec2(slot, "velocity", vel) != 0)
                return dummy_fail(sim, "velocity", site);
        }
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * (float)nd * half_w;
        spin.y = c.y + spin.y * (float)nd * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", site);
        vel.x *= 2.0f;
        vel.y *= 2.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", site);
        if (dust_set_f32(slot, "fadeIn", 2.5f) != 0)
            return dummy_fail(sim, "fadeIn", site);
    }
    for (i = 0; i < 5; i++) {
        tr_tick_vec2_t vel;
        float rot = atan2f(proj->velocity.y, proj->velocity.x);
        spin = rotated_by_random(sim, unit_x(), 3.1415927410125732, site);
        spin = rotated_by(spin, (double)rot);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * half_w;
        spin.y = c.y + spin.y * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", site);
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", site);
        vel.x *= 3.0f;
        vel.y *= 3.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
    }
    for (i = 0; i < 10; i++) {
        tr_tick_vec2_t vel;
        float rot = atan2f(proj->velocity.y, proj->velocity.x);
        spin = rotated_by_random(sim, unit_x(), 3.1415927410125732, site);
        spin = rotated_by(spin, (double)rot);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * half_w;
        spin.y = c.y + spin.y * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", site);
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", site);
        vel.x *= 3.0f;
        vel.y *= 3.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
    }
    return TR_TICK_OK;
}

static int flag56_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 26834-26917. PlaySound skipped. Shader is presentation. */
    int i;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t c;
    tr_tick_vec2_t spin;
    double nd;
    float half_w;
    float num922;
    float num923;
    float num924;
    float num925;
    float num926;
    float num927;
    float num928;
    float two_pi;
    uint32_t site = 26835u;

    rc = require_culled(sim, proj->position, site);
    if (rc != TR_TICK_OK)
        return rc;
    c = proj_center(proj);
    half_w = (float)proj->width / 2.0f;
    for (i = 0; i < 20; i++) {
        tr_tick_vec2_t vel;
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * (float)nd * half_w;
        spin.y = c.y + spin.y * (float)nd * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", site);
        vel.x *= 2.0f;
        vel.y *= 2.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", site);
        if (dust_set_f32(slot, "fadeIn", 2.5f) != 0)
            return dummy_fail(sim, "fadeIn", site);
    }
    for (i = 0; i < 15; i++) {
        tr_tick_vec2_t vel;
        float rot = atan2f(proj->velocity.y, proj->velocity.x);
        spin = rotated_by_random(sim, unit_x(), 3.1415927410125732, site);
        spin = rotated_by(spin, (double)rot);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * half_w;
        spin.y = c.y + spin.y * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", site);
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", site);
        vel.x *= 3.0f;
        vel.y *= 3.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
    }
    two_pi = (float)3.14159265358979323846 * 2.0f;
    num922 = (float)tr_rng_next_double(&sim->main_rand, 26854u) * two_pi;
    num923 = (float)tr_rng_next_double(&sim->main_rand, 26855u) * two_pi;
    num924 = (float)tr_rng_next_double(&sim->main_rand, 26856u) * two_pi;
    num925 = 7.0f + (float)tr_rng_next_double(&sim->main_rand, 26857u) * 7.0f;
    num926 = 7.0f + (float)tr_rng_next_double(&sim->main_rand, 26858u) * 7.0f;
    num927 = 7.0f + (float)tr_rng_next_double(&sim->main_rand, 26859u) * 7.0f;
    num928 = num925;
    if (num926 > num928)
        num928 = num926;
    if (num927 > num928)
        num928 = num927;
    for (i = 0; i < 200; i++) {
        tr_tick_vec2_t vector143;
        tr_tick_vec2_t vel;
        float num931;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        num931 = num928;
        if (i > 50)
            num931 = num926;
        if (i > 100)
            num931 = num925;
        if (i > 150)
            num931 = num927;
        if (slot) {
            if (dust_get_vec2(slot, "velocity", &vector143) != 0)
                return dummy_fail(sim, "velocity", 26880u);
        } else {
            vector143.x = 0.0f;
            vector143.y = 0.0f;
        }
        if (slot) {
            if (dust_set_vec2(slot, "position", c) != 0)
                return dummy_fail(sim, "position", 26881u);
        }
        vector143 = vec_normalize(vector143);
        vector143.x *= num931;
        vector143.y *= num931;
        if (i > 150) {
            vector143.y *= 0.5f;
            vector143 = rotated_by(vector143, (double)num924);
        } else if (i > 100) {
            vector143.x *= 0.5f;
            vector143 = rotated_by(vector143, (double)num922);
        } else if (i > 50) {
            vector143.y *= 0.5f;
            vector143 = rotated_by(vector143, (double)num923);
        }
        if (slot) {
            if (dust_get_vec2(slot, "velocity", &vel) != 0)
                return dummy_fail(sim, "velocity", 26898u);
            vel.x *= 0.2f;
            vel.y *= 0.2f;
            vel.x += vector143.x;
            vel.y += vector143.y;
            if (dust_set_vec2(slot, "velocity", vel) != 0)
                return dummy_fail(sim, "velocity", 26900u);
        }
        {
            float fade = rng_next_float(sim, 26905u) * 2.0f;
            if (tr_rng_next_max(&sim->main_rand, 4, 26906u) == 0)
                fade = 2.5f;
            if (slot) {
                if (dust_set_f32(slot, "scale", 2.0f) != 0)
                    return dummy_fail(sim, "scale", 26903u);
                if (dust_set_bool(slot, "noGravity", 1) != 0)
                    return dummy_fail(sim, "noGravity", 26904u);
                if (dust_set_f32(slot, "fadeIn", fade) != 0)
                    return dummy_fail(sim, "fadeIn", 26905u);
                if (dust_set_bool(slot, "noLight", 1) != 0)
                    return dummy_fail(sim, "noLight", 26909u);
                if (i < 100) {
                    if (dust_get_vec2(slot, "velocity", &vel) != 0)
                        return dummy_fail(sim, "velocity", 26912u);
                    if (dust_get_vec2(slot, "position", &spin) != 0)
                        return dummy_fail(sim, "position", 26912u);
                    spin.x += vel.x * 20.0f;
                    spin.y += vel.y * 20.0f;
                    if (dust_set_vec2(slot, "position", spin) != 0)
                        return dummy_fail(sim, "position", 26912u);
                    vel.x *= -1.0f;
                    vel.y *= -1.0f;
                    if (dust_set_vec2(slot, "velocity", vel) != 0)
                        return dummy_fail(sim, "velocity", 26914u);
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_index)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;
    int32_t tx;
    int32_t ty;

    /* Gore.NewGore. Gore.cs 1092-1260. netMode 0 runs the body. */
    if (out_index)
        *out_index = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 51929");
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
    if (num == 600) {
        if (out_index)
            *out_index = 600;
        return TR_TICK_OK;
    }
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
    else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", 600);
    }
    ck_set_vec2(obj, "drawOffset", 0.0f, 0.0f);
    ck_set_i32(obj, "realType", 0);
    tx = tr_f32_to_i32(x) >> 4;
    ty = tr_f32_to_i32(y) >> 4;
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x
        || ty >= sim->world.max_tiles_y) {
        ck_set_bool(obj, "active", 0);
        if (out_index)
            *out_index = 600;
        return TR_TICK_OK;
    }
    if (out_index)
        *out_index = num;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_117_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    /* Projectile.cs 51889-51935. Type 608 only. PlaySound skipped. */
    int i;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t c;
    tr_tick_vec2_t spin;
    double nd;
    float half_w;
    uint32_t site = 51890u;
    tr_ck_field_t *gf;
    tr_ck_value_t *gobj;
    tr_ck_value_t *gvel;

    if (proj->type != 608)
        return TR_TICK_OK;
    rc = require_culled(sim, proj->position, site);
    if (rc != TR_TICK_OK)
        return rc;
    c = proj_center(proj);
    half_w = (float)proj->width / 2.0f;
    for (i = 0; i < 4; i++) {
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * (float)nd * half_w;
        spin.y = c.y + spin.y * (float)nd * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
    }
    for (i = 0; i < 30; i++) {
        tr_tick_vec2_t vel;
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            spin.x = c.x + spin.x * (float)nd * half_w;
            spin.y = c.y + spin.y * (float)nd * half_w;
            if (dust_set_vec2(slot, "position", spin) != 0)
                return dummy_fail(sim, "position", site);
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", site);
            if (dust_get_vec2(slot, "velocity", &vel) != 0)
                return dummy_fail(sim, "velocity", site);
            vel.x *= 3.0f;
            vel.y *= 3.0f;
            if (dust_set_vec2(slot, "velocity", vel) != 0)
                return dummy_fail(sim, "velocity", site);
        }
        /* Player.ArmorSetDye. Player.cs 8056. */
        (void)tr_rng_next_max(&sim->main_rand, 3, site);
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, site);
        nd = tr_rng_next_double(&sim->main_rand, site);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            spin.x = c.x + spin.x * (float)nd * half_w;
            spin.y = c.y + spin.y * (float)nd * half_w;
            if (dust_set_vec2(slot, "position", spin) != 0)
                return dummy_fail(sim, "position", site);
            if (dust_get_vec2(slot, "velocity", &vel) != 0)
                return dummy_fail(sim, "velocity", site);
            vel.x *= 2.0f;
            vel.y *= 2.0f;
            if (dust_set_vec2(slot, "velocity", vel) != 0)
                return dummy_fail(sim, "velocity", site);
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", site);
            if (dust_set_f32(slot, "fadeIn", 2.5f) != 0)
                return dummy_fail(sim, "fadeIn", site);
        }
        (void)tr_rng_next_max(&sim->main_rand, 3, site);
    }
    for (i = 0; i < 10; i++) {
        tr_tick_vec2_t vel;
        float rot = atan2f(proj->velocity.y, proj->velocity.x);
        spin = rotated_by_random(sim, unit_x(), 3.1415927410125732, site);
        spin = rotated_by(spin, (double)rot);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot) {
            spin.x = c.x + spin.x * half_w;
            spin.y = c.y + spin.y * half_w;
            if (dust_set_vec2(slot, "position", spin) != 0)
                return dummy_fail(sim, "position", site);
            if (dust_set_bool(slot, "noGravity", 1) != 0)
                return dummy_fail(sim, "noGravity", site);
            if (dust_get_vec2(slot, "velocity", &vel) != 0)
                return dummy_fail(sim, "velocity", site);
            vel.x *= 3.0f;
            vel.y *= 3.0f;
            if (dust_set_vec2(slot, "velocity", vel) != 0)
                return dummy_fail(sim, "velocity", site);
        }
        (void)tr_rng_next_max(&sim->main_rand, 3, site);
    }
    for (i = 0; i < 10; i++) {
        tr_tick_vec2_t vel;
        float rot = atan2f(proj->velocity.y, proj->velocity.x);
        spin = rotated_by_random(sim, unit_x(), 3.1415927410125732, site);
        spin = rotated_by(spin, (double)rot);
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        spin.x = c.x + spin.x * half_w;
        spin.y = c.y + spin.y * half_w;
        if (dust_set_vec2(slot, "position", spin) != 0)
            return dummy_fail(sim, "position", site);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", site);
        if (dust_get_vec2(slot, "velocity", &vel) != 0)
            return dummy_fail(sim, "velocity", site);
        vel.x *= 3.0f;
        vel.y *= 3.0f;
        if (dust_set_vec2(slot, "velocity", vel) != 0)
            return dummy_fail(sim, "velocity", site);
    }
    for (i = 0; i < 2; i++) {
        int32_t gx;
        int32_t gy;
        int32_t gtype;
        int32_t idx;
        float gx_f;
        float gy_f;
        gx = tr_rng_next_max(&sim->main_rand, 100, 51929u);
        gy = tr_rng_next_max(&sim->main_rand, 100, 51929u);
        gtype = tr_rng_next_range(&sim->main_rand, 61, 64, 51929u);
        gx_f = proj->position.x + (float)(proj->width * gx) / 100.0f - 10.0f;
        gy_f = proj->position.y + (float)(proj->height * gy) / 100.0f - 10.0f;
        idx = 600;
        rc = gore_new(sim, gx_f, gy_f, 0.0f, 0.0f, gtype, 1.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        spin = rotated_by_random(sim, unit_y(), 3.1415927410125732, 51930u);
        nd = tr_rng_next_double(&sim->main_rand, 51930u);
        gf = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
        if (!gf || gf->value.kind != TR_CK_KIND_ARRAY)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.gore missing Projectile.cs 51930");
        if (idx < 0 || idx >= gf->value.n)
            continue;
        gobj = &gf->value.u.seq.items[idx];
        ck_set_vec2(gobj, "position",
                    c.x + spin.x * (float)nd * half_w,
                    c.y + spin.y * (float)nd * half_w);
        gvel = ck_obj_field(gobj, "velocity");
        if (!gvel || gvel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.gore.velocity Projectile.cs 51932");
        gvel->u.vec2.x *= 0.3f;
        gvel->u.vec2.y *= 0.3f;
        gvel->u.vec2.x += (float)tr_rng_next_range(&sim->main_rand, -10, 11,
                                                   51933u) * 0.05f;
        gvel->u.vec2.y += (float)tr_rng_next_range(&sim->main_rand, -10, 11,
                                                   51934u) * 0.05f;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_117(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t frames;
    int flag55;
    int flag56;
    int rc;
    tr_tick_vec2_t saved;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 117 has no sim");
    if (!tr_projectile_style117_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=117 type=%d Projectile.cs 26762",
                                (int)proj->type);
    }

    /* Projectile.cs 26763-26917. */
    proj->ai[1] += 0.01f;
    proj->scale = proj->ai[1];
    proj->ai[0] += 1.0f;
    frames = tr_proj_sets_main_proj_frames(proj->type);
    if (frames < 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 117 projFrames type=%d Projectile.cs 26767",
                                (int)proj->type);
    }
    if (proj->ai[0] >= (float)(3 * frames))
        return tr_projectile_kill(sim, proj);

    proj->frame_counter++;
    if (proj->frame_counter >= 3) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= frames)
            proj->hide = 1;
    }

    proj->alpha -= 63;
    if (proj->alpha < 0)
        proj->alpha = 0;

    flag55 = proj->type == 612 || proj->type == 953 || proj->type == 978;
    flag56 = proj->type == 624;
    /* Lighting.AddLight skipped. Lighting.cs 178. */

    if (proj->ai[0] != 1.0f)
        return TR_TICK_OK;

    saved = proj_center(proj);
    proj->position = saved;
    {
        int32_t wh = tr_f32_to_i32(52.0f * proj->scale);
        proj->width = wh;
        proj->height = wh;
    }
    set_center(proj, proj->position);
    rc = tr_projectile_damage(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    if (flag55) {
        rc = flag55_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!flag56)
        return TR_TICK_OK;
    return flag56_dust(sim, proj);
}
