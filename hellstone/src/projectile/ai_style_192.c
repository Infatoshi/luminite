/* Exact port of Projectile.VanillaAI aiStyle 192 (JuminoAnimation).
 * Oracle: Projectile.cs 28809-28812 dispatch and AI_192_JuminoAnimation at
 * 29333-29444, AI_192_GetJuminoFall at 29318-29331. Census ai_styles.json
 * projectile style=192 type 995. Unknown types fail closed. Dust.NewDust
 * screen-culls before its own RNG (Dust.cs 161-165); Main.rand draws that
 * sit before NewDust still run, and writes after a culled NewDust land on
 * Main.dust[6000]. Lighting and sound are absent from this body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style192_types[] = { 995 };

int tr_projectile_style192_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style192_types) / sizeof(k_style192_types[0]); i++) {
        if (k_style192_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    /* (float)Math.PI. Projectile.cs 29385. */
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

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = pi_f() * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static float lerp_f32(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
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

static float remap(float from_value, float from_min, float from_max,
                   float to_min, float to_max)
{
    /* Utils.Remap clamped default. Utils.cs 224. */
    return lerp_f32(to_min, to_max, get_lerp_value(from_min, from_max, from_value));
}

static float clamp_f32(float v, float lo, float hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float get_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 455-461. */
    return (float)(255 - proj->alpha) / 255.0f;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = clamp_f32(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t entity_center(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static void get_jumino_fall(const tr_tick_projectile_t *proj,
                            float *time_since_fall, float *fall)
{
    /* Projectile.AI_192_GetJuminoFall. Projectile.cs 29318-29331. */
    int32_t num = 420;
    int32_t num2 = 24;
    int32_t num3 = -4;
    float num4 = 0.2f;
    float t;
    float f;

    t = proj->ai[0] - (float)num;
    if (t < 0.0f)
        t = 0.0f;
    *time_since_fall = t;
    f = (float)num3 * t + num4 * (t * t) / 2.0f;
    if (f > (float)num2)
        f = (float)num2;
    *fall = f;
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim || !sim->ck)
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
                                "Main.dust missing for culled NewDust Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dummy_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dummy_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dummy_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int require_offscreen(tr_tick_sim_t *sim, tr_tick_vec2_t pos, uint32_t site)
{
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_192 Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int dust_direct_post(tr_tick_sim_t *sim, float fade, float vx, float vy,
                            uint32_t site)
{
    /* Culled NewDustDirect: dummy noGravity, fadeIn, velocity.
     * Projectile.cs 29341-29344 and siblings. */
    tr_ck_value_t *slot;
    int rc;

    (void)site;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dummy_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    if (dummy_set_f32(slot, "fadeIn", fade) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].fadeIn");
    if (dummy_set_vec2(slot, "velocity", vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    return TR_TICK_OK;
}

static int dust_perfect_post(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                             tr_tick_vec2_t vel, float fade, uint32_t site)
{
    /* Culled NewDustPerfect writes position and velocity, then caller
     * noGravity / fadeIn. Dust.cs 98-105. */
    tr_ck_value_t *slot;
    int rc;

    (void)site;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dummy_set_vec2(slot, "position", pos.x, pos.y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    if (dummy_set_vec2(slot, "velocity", vel.x, vel.y) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    if (dummy_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    if (dummy_set_f32(slot, "fadeIn", fade) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].fadeIn");
    return TR_TICK_OK;
}

static tr_tick_vec2_t rotate_neg_unit_y(float ang)
{
    /* (-Vector2.UnitY).RotatedBy(ang). Utils.cs 966-974. */
    double rad = (double)ang;
    float c = (float)cos(rad);
    float s = (float)sin(rad);
    tr_tick_vec2_t r;
    r.x = 0.0f * c - (-1.0f) * s;
    r.y = 0.0f * s + (-1.0f) * c;
    return r;
}

static void centered_rect(tr_tick_vec2_t center, float size_x, float size_y,
                          tr_tick_vec2_t *top_left)
{
    /* Utils.CenteredRectangle then TopLeft. Utils.cs 559 / 862. */
    int32_t x = tr_f32_to_i32(center.x - size_x / 2.0f);
    int32_t y = tr_f32_to_i32(center.y - size_y / 2.0f);
    top_left->x = (float)x;
    top_left->y = (float)y;
}

static int dust_opacity_loop(tr_tick_sim_t *sim, tr_tick_vec2_t center)
{
    /* Projectile.cs 29338-29345. One NewDustDirect then dummy writes. */
    tr_tick_vec2_t pos;
    tr_tick_vec2_t c;
    int rc;

    c.x = center.x;
    c.y = center.y + 20.0f;
    centered_rect(c, 32.0f, 32.0f, &pos);
    rc = require_offscreen(sim, pos, 29341u);
    if (rc != TR_TICK_OK)
        return rc;
    return dust_direct_post(sim, 0.9f, 0.0f, -0.3f, 29341u);
}

static int dust_rise_loop(tr_tick_sim_t *sim, tr_tick_vec2_t center, float num9)
{
    /* Projectile.cs 29374-29390. */
    tr_tick_vec2_t pos;
    tr_tick_vec2_t c;
    tr_tick_vec2_t vel;
    float num10;
    float two_pi;
    float ang;
    float mag;
    int rc;

    two_pi = pi_f() * 2.0f;
    if (rng_next_float(sim, 29375u) < num9 * 0.5f) {
        c.x = center.x;
        c.y = center.y;
        centered_rect(c, 70.0f * num9, 70.0f * num9, &pos);
        rc = require_offscreen(sim, pos, 29378u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_direct_post(sim, 0.9f, 0.0f, 0.0f, 29378u);
        if (rc != TR_TICK_OK)
            return rc;
        vel = next_vector2_circular(sim, 2.0f, 2.0f, 29380u);
        {
            tr_ck_value_t *slot;
            rc = dust_dummy_slot(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (dummy_set_vec2(slot, "velocity", vel.x, vel.y) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity Projectile.cs 29380");
        }
    }

    for (num10 = 0.0f; num10 < 1.0f; num10 += 0.5f) {
        if (rng_next_float(sim, 29384u) < 0.5f) {
            ang = ((0.0f - num9) * (3.0f - num9 * 0.6f) + num10
                   + rng_next_float_direction(sim, 29385u) * 0.05f * (1.0f - num9))
                * two_pi;
            mag = 2.0f + rng_next_float(sim, 29385u)
                + rng_next_float(sim, 29385u) * 3.0f * num9;
            vel = rotate_neg_unit_y(ang);
            vel.x *= mag;
            vel.y *= mag;
            rc = require_offscreen(sim, center, 29385u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_perfect_post(sim, center, vel, 1.1f, 29385u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int dust_early_loop(tr_tick_sim_t *sim, tr_tick_vec2_t center, float num11,
                           float ai0)
{
    /* Projectile.cs 29393-29409. */
    tr_tick_vec2_t vel;
    float num12;
    float num13;
    float two_pi;
    float ang;
    float mag;
    int rc;

    two_pi = pi_f() * 2.0f;
    for (num12 = 0.0f; num12 < 1.0f; num12 += 0.5f) {
        if (rng_next_float(sim, 29395u) < 0.5f) {
            ang = ((0.0f - num11) * 3.0f + num12
                   + rng_next_float_direction(sim, 29396u) * 0.05f)
                * two_pi;
            mag = 2.0f * num11 + rng_next_float(sim, 29396u) * num11;
            vel = rotate_neg_unit_y(ang);
            vel.x *= mag;
            vel.y *= mag;
            rc = require_offscreen(sim, center, 29396u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_perfect_post(sim, center, vel, 1.1f, 29396u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (ai0 == 58.0f) {
        for (num13 = 0.0f; num13 < 1.0f; num13 += 1.0f / 12.0f) {
            ang = ((0.0f - num11) * 2.0f + num13
                   + rng_next_float_direction(sim, 29404u) * 0.05f)
                * two_pi;
            mag = 1.0f * num11 + rng_next_float(sim, 29404u) * num11 * 2.0f;
            vel = rotate_neg_unit_y(ang);
            vel.x *= mag;
            vel.y *= mag;
            rc = require_offscreen(sim, center, 29404u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_perfect_post(sim, center, vel, 1.2f, 29404u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int dust_fade_out(tr_tick_sim_t *sim, tr_tick_vec2_t center, float num14)
{
    /* Projectile.cs 29412-29428. */
    tr_tick_vec2_t pos;
    tr_tick_vec2_t c;
    float fade;
    int j;
    int rc;

    c.x = center.x;
    c.y = center.y + (30.0f + num14 * -20.0f);
    centered_rect(c, 82.0f * num14, 72.0f * num14, &pos);
    for (j = 0; j < 5; j++) {
        rc = require_offscreen(sim, pos, 29416u);
        if (rc != TR_TICK_OK)
            return rc;
        fade = 0.6f + rng_next_float(sim, 29417u) * 0.3f;
        rc = dust_direct_post(sim, fade, 0.0f, -0.3f, 29416u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    c.x = center.x;
    c.y = center.y + 40.0f;
    centered_rect(c, 32.0f, 32.0f, &pos);
    rc = require_offscreen(sim, pos, 29423u);
    if (rc != TR_TICK_OK)
        return rc;
    return dust_direct_post(sim, 0.9f, 0.0f, -0.3f, 29423u);
}

static int dust_ambient(tr_tick_sim_t *sim, tr_tick_vec2_t center, float ai0,
                        float num2)
{
    /* Projectile.cs 29430-29437. Next(6) is the first && operand. */
    tr_tick_vec2_t pos;
    tr_tick_vec2_t c;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 6, 29430u) != 0)
        return TR_TICK_OK;
    if (!(ai0 >= 90.0f && ai0 < num2))
        return TR_TICK_OK;
    c.x = center.x;
    c.y = center.y;
    centered_rect(c, 104.0f, 104.0f, &pos);
    rc = require_offscreen(sim, pos, 29432u);
    if (rc != TR_TICK_OK)
        return rc;
    return dust_direct_post(sim, 0.9f, 0.0f, -0.3f, 29432u);
}

static int jumino_drop_item(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 29439-29441. NewItem Vector2 overload uses randomBox
     * Vector2.Zero so width and height are 0. Item.cs 50443. */
    tr_tick_vec2_t c;
    int32_t x;
    int32_t y;
    int32_t slot;
    int rc;

    c = entity_center(proj);
    x = tr_f32_to_i32(c.x);
    y = tr_f32_to_i32(c.y + 12.0f);
    rc = tr_item_new_item(sim, x, y, 0, 0, 5276, 1, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Item.NewItem slot=%d Projectile.cs 29439",
                                (int)slot);
    sim->items[slot].velocity.x = 0.0f;
    sim->items[slot].velocity.y = 0.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_192(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    float num;
    float num2;
    float num3;
    float time_since_fall;
    float fall;
    float num6;
    float num8;
    float opacity;
    int32_t num4;
    int32_t num5;
    int32_t num7;
    int32_t dir;
    int32_t owner;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 192 has no sim");
    if (!tr_projectile_style192_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_192 type=%d Projectile.cs 29333",
                                (int)proj->type);
    }

    num = 120.0f;
    num2 = 420.0f + num;
    num3 = num2 - 150.0f;
    center = entity_center(proj);

    if (get_opacity(proj) > 0.0f && get_opacity(proj) < 1.0f) {
        rc = dust_opacity_loop(sim, center);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num4 = 20;
    num5 = 4;
    if (proj->frame == 1)
        num5 = 60;

    get_jumino_fall(proj, &time_since_fall, &fall);
    if (time_since_fall > 0.0f) {
        if (fall < 20.0f) {
            proj->frame = 0;
        } else if (++proj->frame_counter >= num5) {
            proj->frame_counter = 0;
            if (++proj->frame >= num4)
                proj->frame = num4 - 1;
        }
    } else {
        proj->frame = 1;
    }

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_192 owner=%d Projectile.cs 29368",
                                (int)owner);
    }
    pl = &sim->players[owner];
    num6 = player_center_x(pl) - center.x;
    dir = (num6 >= 0.0f) ? 1 : -1;
    proj->sprite_direction = dir;
    proj->direction = dir;

    num7 = 30;
    num8 = num2 + (float)(num4 * num5) + (float)num7;
    opacity = remap(proj->ai[0], num3 + 0.0f, num3 + 20.0f, 0.0f, 1.0f)
        * remap(proj->ai[0], num8 - 5.0f, num8, 1.0f, 0.5f);
    set_opacity(proj, opacity);
    proj->ai[0] += 1.0f;

    if (proj->ai[0] <= 130.0f && proj->ai[0] >= 60.0f) {
        float num9 = remap(proj->ai[0], 60.0f, 130.0f, 0.0f, 1.0f);
        rc = dust_rise_loop(sim, center, num9);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->ai[0] <= 60.0f) {
        float num11 = remap(proj->ai[0], 0.0f, 60.0f, 0.0f, 1.0f);
        rc = dust_early_loop(sim, center, num11, proj->ai[0]);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->ai[0] >= num8 - 20.0f) {
        float num14 = remap(proj->ai[0], num8 - 20.0f, num8, 0.25f, 1.0f);
        rc = dust_fade_out(sim, center, num14);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = dust_ambient(sim, center, proj->ai[0], num2);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->ai[0] >= num8) {
        rc = jumino_drop_item(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_projectile_kill(sim, proj);
    }
    return TR_TICK_OK;
}
