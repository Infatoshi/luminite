/* Exact port of Projectile.VanillaAI aiStyle 73 (firework fountain).
 * Oracle: Projectile.cs 23223-23356. Census types 419, 420, 421, 422.
 * Unknown types fail closed. Dust.NewDust screen-culls before its own RNG
 * (Dust.cs 161-165); later writes still land on Main.dust[6000]. Sound and
 * Lighting are absent. Kill has no type-419..422 visual arm.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style73_types[] = { 419, 420, 421, 422 };

int tr_projectile_style73_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style73_types) / sizeof(k_style73_types[0]); i++) {
        if (k_style73_types[i] == type)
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

static tr_tick_vec2_t rotated_by(tr_tick_vec2_t v, double radians)
{
    /* Utils.RotatedBy, center default (0,0). Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int fountain_alive(const tr_tick_sim_t *sim, int32_t tx, int32_t ty)
{
    /* Projectile.cs 23227. null tile or inactive or type != 338 kills. */
    const tr_world_t *w;
    uint32_t bits;
    uint16_t t;

    w = &sim->ck->world;
    if (!tile_in(w, tx, ty))
        return 0;
    bits = w->state[tr_tile_id(w, tx, ty)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[tr_tile_id(w, tx, ty)];
    return t == 338;
}

static int fountain_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         float num622, double rot_span, float vel_mul,
                         float y_mul, int type_arm)
{
    /* One of the two-iteration dust arms. Projectile.cs 23237-23355.
     * type_arm: 419, 420, 421, 422. */
    int n;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *vf;
    tr_ck_value_t *pf;
    tr_ck_value_t *sf;
    tr_tick_vec2_t spin;
    double nd;
    float sc;

    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 23242");
    }
    for (n = 0; n < 2; n++) {
        spin.x = 0.0f;
        spin.y = 0.0f - num622;
        nd = tr_rng_next_double(&sim->main_rand, 23240u);
        spin.x *= 0.85f + (float)nd * 0.2f;
        spin.y *= 0.85f + (float)nd * 0.2f;
        nd = tr_rng_next_double(&sim->main_rand, 23241u);
        spin = rotated_by(spin, (nd - 0.5) * rot_span);
        if (type_arm == 420)
            (void)tr_rng_next_max(&sim->main_rand, 5, 23266u);
        else if (type_arm == 422)
            (void)tr_rng_next_max(&sim->main_rand, 5, 23340u);
        /* Dust.NewDust culled. Dust.cs 161-165. */
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        nd = tr_rng_next_double(&sim->main_rand, 23244u);
        sc = 1.0f + (float)nd * 0.3f;
        if (slot) {
            vf = ck_obj_field(slot, "velocity");
            if (!vf || vf->kind != TR_CK_KIND_VEC2)
                return dummy_fail(sim, "velocity", 23246u);
            vf->u.vec2.x *= vel_mul;
            vf->u.vec2.y *= vel_mul;
            if (vf->u.vec2.y > 0.0f)
                vf->u.vec2.y *= -1.0f;
        }
        {
            int32_t dx = tr_rng_next_range(&sim->main_rand, -2, 3, 23251u);
            if (slot) {
                pf = ck_obj_field(slot, "position");
                if (!pf || pf->kind != TR_CK_KIND_VEC2)
                    return dummy_fail(sim, "position", 23251u);
                pf->u.vec2.x -= (float)(2 + dx);
            }
        }
        if (slot) {
            vf = ck_obj_field(slot, "velocity");
            if (!vf || vf->kind != TR_CK_KIND_VEC2)
                return dummy_fail(sim, "velocity", 23253u);
            vf->u.vec2.x += spin.x;
            vf->u.vec2.y += spin.y;
            if (type_arm == 420)
                vf->u.vec2.x *= 0.5f;
            vf->u.vec2.y *= y_mul;
            sf = ck_obj_field(slot, "scale");
            if (!sf || sf->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "scale", 23254u);
            sf->u.f32 = 0.6f;
            sf = ck_obj_field(slot, "fadeIn");
            if (!sf || sf->kind != TR_CK_KIND_F32)
                return dummy_fail(sim, "fadeIn", 23255u);
            sf->u.f32 = 0.6f + 0.2f;
            (void)sc;
        } else {
            (void)sc;
        }
    }
    return TR_TICK_OK;
}

static int type421_burst(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         float num622)
{
    /* Projectile.cs 23310-23330. timeLeft % 10 == 0. */
    float num631;
    int num632;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *vf;
    tr_ck_value_t *pf;
    tr_ck_value_t *sf;
    double nd;
    tr_tick_vec2_t vec;

    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 23315");
    }
    nd = tr_rng_next_double(&sim->main_rand, 23311u);
    num631 = 0.85f + (float)nd * 0.2f;
    for (num632 = 0; num632 < 9; num632++) {
        vec.x = (float)(num632 - 4) / 5.0f;
        vec.y = (0.0f - num622) * num631;
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        nd = tr_rng_next_double(&sim->main_rand, 23317u);
        (void)nd;
        if (slot) {
            vf = ck_obj_field(slot, "velocity");
            if (!vf || vf->kind != TR_CK_KIND_VEC2)
                return dummy_fail(sim, "velocity", 23319u);
            vf->u.vec2.x *= 0.0f;
            vf->u.vec2.y *= 0.0f;
            if (vf->u.vec2.y > 0.0f)
                vf->u.vec2.y *= -1.0f;
        }
        {
            int32_t dx = tr_rng_next_range(&sim->main_rand, -2, 3, 23323u);
            if (slot) {
                pf = ck_obj_field(slot, "position");
                if (!pf || pf->kind != TR_CK_KIND_VEC2)
                    return dummy_fail(sim, "position", 23323u);
                pf->u.vec2.x -= (float)(2 + dx);
                vf = ck_obj_field(slot, "velocity");
                if (!vf || vf->kind != TR_CK_KIND_VEC2)
                    return dummy_fail(sim, "velocity", 23325u);
                vf->u.vec2.x += vec.x;
                vf->u.vec2.y += vec.y;
                vf->u.vec2.y *= 2.0f;
                sf = ck_obj_field(slot, "scale");
                if (!sf || sf->kind != TR_CK_KIND_F32)
                    return dummy_fail(sim, "scale", 23326u);
                sf->u.f32 = 0.6f;
                sf = ck_obj_field(slot, "fadeIn");
                if (!sf || sf->kind != TR_CK_KIND_F32)
                    return dummy_fail(sim, "fadeIn", 23327u);
                sf->u.f32 = 0.6f + 0.2f;
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_073(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num620;
    int32_t num621;
    float num622;
    float num623;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 73 has no sim");
    if (!tr_projectile_style73_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle=73 type=%d Projectile.cs 23223",
                                (int)proj->type);
    }

    /* Projectile.cs 23224-23230. */
    num620 = tr_f32_to_i32(proj->ai[0]);
    num621 = tr_f32_to_i32(proj->ai[1]);
    if (!fountain_alive(sim, num620, num621))
        return tr_projectile_kill(sim, proj);

    num622 = 2.0f;
    num623 = (float)proj->time_left / 60.0f;
    if (num623 < 1.0f)
        num622 *= num623;

    if (proj->type == 419) {
        rc = fountain_dust(sim, proj, num622, 1.5707963705062866, 0.5f, 2.0f,
                           419);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 420) {
        rc = fountain_dust(sim, proj, num622, 1.5707963705062866, 0.5f, 2.0f,
                           420);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 421) {
        rc = fountain_dust(sim, proj, num622, 0.7853981852531433, 0.1f, 2.5f,
                           421);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->time_left % 10 == 0) {
            rc = type421_burst(sim, proj, num622);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type != 422)
        return TR_TICK_OK;
    return fountain_dust(sim, proj, num622, 1.5707963705062866, 0.5f, 2.0f,
                         422);
}
