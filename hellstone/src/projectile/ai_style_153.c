/* Exact port of Projectile.AI_153_ToiletPop.
 * Oracle: Projectile.cs 28692-28694 dispatch and body 36753-36788.
 * Census ai_styles.json projectile style=153 type 733 (ToiletEffect).
 *
 * Supported type: 733. Unknown types fail closed. Dust.NewDust screen-culls
 * before RNG (Dust.cs 161-165); culled NewDustDirect still writes dummy
 * slot 6000. Gore.NewGore runs at netMode 0. PlaySound / Lighting are
 * absent from this body. Kill has no type-733 visual arm.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static float f32_neg_abs(float x)
{
    /* C# `0f - Math.Abs(x)`. 0-0 is +0; unary-minus of +0 is -0. */
    float a = fabsf(x);
    float ny;
    uint32_t bits;

    ny = 0.0f - a;
    memcpy(&bits, &ny, sizeof(bits));
    if (bits == 0x80000000u) {
        bits = 0;
        memcpy(&ny, &bits, sizeof(ny));
    }
    return ny;
}

static const int32_t k_style153_types[] = { 733 };

int tr_projectile_style153_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style153_types) / sizeof(k_style153_types[0]); i++) {
        if (k_style153_types[i] == type)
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
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any RNG. */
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

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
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

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 73-74. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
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

static int dust_dummy_toilet(tr_tick_sim_t *sim)
{
    /* Projectile.cs 36777-36781 after culled NewDustDirect. Dust.cs 122-128. */
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 36778");
    v->u.vec2.x *= 0.5f;
    v->u.vec2.y = f32_neg_abs(v->u.vec2.y);
    {
        tr_ck_value_t *pos = ck_obj_field(slot, "position");
        if (!pos || pos->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 36780");
        pos->u.vec2.x -= v->u.vec2.x;
        pos->u.vec2.y -= v->u.vec2.y;
    }
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs 36781");
    v->u.f32 = 0.8f;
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

    /* Gore.NewGore. Gore.cs 1092-1260. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_index)
        *out_index = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 36785");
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
    /* Gore.cs 1141-1151. Types 580-582 take the sticky/timeLeft arm. */
    if (type == 61 || type == 62 || type == 63) {
        ck_set_bool(obj, "sticky", 0);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", 600);
    }
    ck_set_vec2(obj, "drawOffset", 0.0f, 0.0f);
    ck_set_i32(obj, "realType", 0);

    /* Gore.DeactivateIfOutsideOfWorld. Gore.cs 245-258.
     * ToTileCoordinates is (int)x >> 4. Utils.cs 1035. */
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

static int gore_abs_y(tr_tick_sim_t *sim, int32_t index)
{
    /* Projectile.cs 36786. 0f - Math.Abs so +0 stays +0. */
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 36786");
    if (index < 0 || index >= f->value.n)
        return TR_TICK_OK;
    obj = &f->value.u.seq.items[index];
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore.velocity Projectile.cs 36786");
    vel->u.vec2.y = f32_neg_abs(vel->u.vec2.y);
    return TR_TICK_OK;
}

static int toilet_dust(tr_tick_sim_t *sim, tr_tick_vec2_t center, int32_t times)
{
    int i;
    int rc;

    /* Projectile.cs 36776-36782. NewDustDirect Dust.cs 122-128. */
    if (dust_on_screen(sim, center)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 36777");
    }
    for (i = 0; i < times; i++) {
        rc = dust_dummy_toilet(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int toilet_gore(tr_tick_sim_t *sim, tr_tick_vec2_t center)
{
    tr_tick_vec2_t circ;
    int32_t type;
    int32_t idx;
    int rc;

    /* Projectile.cs 36785. Args evaluate left to right: NextVector2Circular
     * then Next(580, 583), then NewGore. */
    circ = next_vector2_circular(sim, 1.0f, 1.0f, 36785u);
    type = tr_rng_next_range(&sim->main_rand, 580, 583, 36785u);
    idx = 600;
    rc = gore_new(sim, center.x, center.y, circ.x, -3.0f + circ.y, type, 1.0f,
                  &idx);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_abs_y(sim, idx);
}

int tr_projectile_ai_style_153(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t center;
    int32_t num;
    int32_t num2;
    int32_t j;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 153 has no sim");
    if (!tr_projectile_style153_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_153 type=%d Projectile.cs 36753",
                                (int)proj->type);
    }

    /* Projectile.cs 36755-36773. */
    center = proj_center(proj);
    num = 0;
    num2 = 0;
    if (proj->ai[0] == 0.0f) {
        num = 6;
        num2 = 1;
    } else {
        if (!(proj->ai[0] <= 10.0f))
            return tr_projectile_kill(sim, proj);
        if (tr_rng_next_max(&sim->main_rand, 5, 36769u) == 0)
            num2 = 1;
        num = 2;
    }

    /* Projectile.cs 36775-36787. */
    proj->ai[0] += 1.0f;
    rc = toilet_dust(sim, center, num);
    if (rc != TR_TICK_OK)
        return rc;
    for (j = 0; j < num2; j++) {
        rc = toilet_gore(sim, center);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
