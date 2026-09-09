/* Exact port of Projectile.VanillaAI aiStyle 162 (ProjAIStyleID.TigerPounce).
 * Oracle: Projectile.cs 28719-28721 dispatch and AI_162_TigerPounce at
 * 33446-33507. Census type 818 WhiteTigerPounce. Unknown types fail closed.
 * Dust.NewDust screen-culls before its own RNG; Next/NextDouble arguments
 * to NewDustPerfect still draw. Lighting and PlaySound are absent from
 * this body. Kill visuals stay fail-closed (Projectile.cs 51305).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style162_types[] = { 818 };

int tr_projectile_style162_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style162_types) / sizeof(k_style162_types[0]); i++) {
        if (k_style162_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    return (float)3.14159265358979323846;
}

static tr_tick_vec2_t entity_center(const tr_tick_projectile_t *p)
{
    /* Entity.Center getter. Entity.cs 76-77. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = p->position.x + (float)(p->width / 2);
    c.y = p->position.y + (float)(p->height / 2);
    return c;
}

static void set_center(tr_tick_projectile_t *p, tr_tick_vec2_t c)
{
    /* Entity.Center setter. Entity.cs 79-80. */
    p->position.x = c.x - (float)(p->width / 2);
    p->position.y = c.y - (float)(p->height / 2);
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. MathHelper.Clamp. */
    float a = (1.0f - value) * 255.0f;
    if (a > 255.0f)
        a = 255.0f;
    if (a < 0.0f)
        a = 0.0f;
    proj->alpha = tr_f32_to_i32(a);
}

static float get_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 457-458. */
    return 1.0f - (float)proj->alpha / 255.0f;
}

static float vec_distance(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    /* Vector2.Distance. FNA Vector2.cs 387-390. */
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float sum = (dx * dx) + (dy * dy);
    return (float)sqrt((double)sum);
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp / MathHelper.Lerp. FNA Vector2.cs 555-560. */
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
}

static float utils_clamp_f32(float value, float lo, float hi)
{
    /* Utils.Clamp<float>. Utils.cs 116-124. */
    if (value > hi)
        return hi;
    if (value < lo)
        return lo;
    return value;
}

static float catmull_rom(float v1, float v2, float v3, float v4, float amount)
{
    /* MathHelper.CatmullRom. FNA MathHelper.cs 115-134. amount*amount is
     * float; the 0.5 / 2.0 / 5.0 coefficients are doubles. */
    double amount_squared = (double)(amount * amount);
    double amount_cubed = amount_squared * (double)amount;
    double t = 0.5 * (
        ((2.0 * (double)v2 + (double)((v3 - v1) * amount))
         + ((2.0 * (double)v1 - 5.0 * (double)v2 + 4.0 * (double)v3
             - (double)v4) * amount_squared)
         + ((3.0 * (double)v2 - (double)v1 - 3.0 * (double)v3 + (double)v4)
            * amount_cubed))
    );
    return (float)t;
}

static tr_tick_vec2_t vec_catmull_rom(tr_tick_vec2_t v1, tr_tick_vec2_t v2,
                                      tr_tick_vec2_t v3, tr_tick_vec2_t v4,
                                      float amount)
{
    /* Vector2.CatmullRom. FNA Vector2.cs 315-325. */
    tr_tick_vec2_t o;
    o.x = catmull_rom(v1.x, v2.x, v3.x, v4.x, amount);
    o.y = catmull_rom(v1.y, v2.y, v3.y, v4.y, amount);
    return o;
}

static int math_sign_f32(float v)
{
    /* System.Math.Sign(float). */
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t next_vec2_square(tr_tick_sim_t *sim, float min, float max,
                                       uint32_t site)
{
    /* Utils.NextVector2Square. Utils.cs 760. */
    tr_tick_vec2_t o;
    float span = max - min;
    o.x = span * rng_next_float(sim, site) + min;
    o.y = span * rng_next_float(sim, site) + min;
    return o;
}

static tr_tick_vec2_t next_vec2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                         uint32_t site)
{
    /* Utils.NextVector2Circular via NextVector2Unit. Utils.cs 762-764. */
    float ang = k_pi() * 2.0f * rng_next_float(sim, site);
    tr_tick_vec2_t u;
    float s;
    u.x = (float)cos((double)ang);
    u.y = (float)sin((double)ang);
    u.x *= hw;
    u.y *= hh;
    s = rng_next_float(sim, site);
    u.x *= s;
    u.y *= s;
    return u;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. */
    float val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    v.x *= val;
    v.y *= val;
    return v;
}

static tr_tick_vec2_t vec_safe_normalize(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1051. */
    if ((v.x == 0.0f && v.y == 0.0f) || v.x != v.x || v.y != v.y)
        return def;
    return vec_normalize(v);
}

static tr_tick_vec2_t direction_to(const tr_tick_projectile_t *p, tr_tick_vec2_t dest)
{
    /* Entity.DirectionTo. Entity.cs 181. */
    tr_tick_vec2_t c = entity_center(p);
    tr_tick_vec2_t d;
    d.x = dest.x - c.x;
    d.y = dest.y - c.y;
    return vec_normalize(d);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Cull rect is 10x10 at Position. */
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
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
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

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1 : 0;
    return 0;
}

static int dust_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += ax;
    f->u.vec2.y += ay;
    return 0;
}

static int style162_dust_perfect(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                 tr_tick_vec2_t vector3)
{
    /* Projectile.cs 33481-33492. Next(19) always draws. On hit, NextVector2
     * Square/Circular and Next(5) draw even when NewDust is culled. */
    tr_tick_vec2_t center;
    tr_tick_vec2_t unit_y;
    tr_tick_vec2_t dir;
    tr_tick_vec2_t vector4;
    tr_tick_vec2_t sq;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t circ;
    tr_tick_vec2_t vel;
    tr_ck_value_t *slot;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 19, 33482u) != 0)
        return TR_TICK_OK;

    center = entity_center(proj);
    unit_y.x = 0.0f;
    unit_y.y = 1.0f;
    dir = direction_to(proj, vector3);
    dir = vec_safe_normalize(dir, unit_y);
    vector4.x = center.x + dir.x * 100.0f;
    vector4.y = center.y + dir.y * 100.0f;
    sq = next_vec2_square(sim, 0.0f, 1.0f, 33484u);
    pos.x = center.x + (float)proj->width * sq.x;
    pos.y = center.y + (float)proj->height * sq.y;
    circ = next_vec2_circular(sim, 3.0f, 3.0f, 33484u);
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen Projectile.cs 33484");
    }
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_vec2(slot, "position", pos) != 0
        || dust_set_vec2(slot, "velocity", circ) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] pos/vel Projectile.cs 33484");
    /* velocity.Y += -0.6f; velocity += this.velocity * 0.1f. Then overwrite. */
    if (dust_add_vel(slot, 0.0f, -0.6f) != 0
        || dust_add_vel(slot, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 33486");
    (void)tr_rng_next_max(&sim->main_rand, 5, 33488u);
    vel.x = (vector4.x - center.x) * 0.05f;
    vel.y = (vector4.y - center.y) * 0.05f;
    if (dust_set_vec2(slot, "velocity", vel) != 0
        || dust_set_f32(slot, "fadeIn", 0.0f) != 0
        || dust_set_f32(slot, "scale", 0.7f) != 0
        || dust_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] post Projectile.cs 33489");
    return TR_TICK_OK;
}

static int style162_dust_269(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 33495-33501. Next(2) always draws. Culled NewDust still
     * receives fadeIn/scale/velocity/noLight writes on Main.dust[6000]. */
    tr_ck_value_t *slot;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 2, 33495u) != 0)
        return TR_TICK_OK;
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 33496");
    }
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_f32(slot, "fadeIn", 0.7f) != 0
        || dust_set_f32(slot, "scale", 0.4f) != 0
        || dust_add_vel(slot, proj->velocity.x * 0.001f, proj->velocity.y * 0.001f) != 0
        || dust_set_bool(slot, "noLight", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] type 269 Projectile.cs 33497");
    return TR_TICK_OK;
}

int tr_projectile_ai_style_162(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    tr_tick_vec2_t value;
    tr_tick_vec2_t value2;
    tr_tick_vec2_t vector3;
    float y;
    float num;
    float amount;
    int32_t num2;
    float num3;
    int rc;

    if (!tr_projectile_style162_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_162 type=%d Projectile.cs 33446",
                                (int)proj->type);
    }

    /* Projectile.cs 33448-33451. Hidden spawn-in. */
    if (proj->ai[0] < 0.0f) {
        set_opacity(proj, 0.0f);
        proj->ai[0] += 1.0f;
        return TR_TICK_OK;
    }

    /* Projectile.cs 33454-33461. flag is assigned true, then the first-frame
     * arm sets it true again. The dust loop always runs. */
    flag = 1;
    if (proj->frame_counter == 0) {
        proj->frame_counter = 1;
        {
            tr_tick_vec2_t c = entity_center(proj);
            proj->local_ai[0] = c.x;
            proj->local_ai[1] = c.y;
        }
        flag = 1;
    }

    vector.x = proj->local_ai[0];
    vector.y = proj->local_ai[1];
    vector2.x = vector.x + proj->velocity.x;
    vector2.y = vector.y + proj->velocity.y;
    y = vec_distance(vector, vector2) * 1.5f;
    num = 0.1f;
    value = vec_lerp(vector, vector2, 0.0f - num);
    value.y += y;
    value2 = vec_lerp(vector, vector2, 1.0f + num);
    value2.y += y;
    if (get_opacity(proj) < 1.0f)
        set_opacity(proj, get_opacity(proj) + 0.1f);

    num2 = math_sign_f32(vector2.x - vector.x);
    proj->rotation += (float)num2 * -0.2f;
    proj->sprite_direction = num2;
    if (proj->ai[1] < 1.0f)
        proj->ai[1] = 60.0f;

    proj->ai[0] += 1.0f / proj->ai[1];
    amount = utils_clamp_f32(proj->ai[0], 0.0f, 1.0f);
    vector3 = vec_catmull_rom(value, vector, vector2, value2, amount);
    if (flag) {
        for (num3 = 0.0f; num3 < 1.0f; num3 += 0.5f) {
            rc = style162_dust_perfect(sim, proj, vector3);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = style162_dust_269(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    set_center(proj, vector3);
    if (proj->ai[0] >= 1.0f)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}
