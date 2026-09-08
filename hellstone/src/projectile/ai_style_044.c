/* Exact port of Projectile.VanillaAI aiStyle 44 (short movers).
 * Oracle: Projectile.cs 20860-20900 inline body. Kill dust at 53187-53197
 * (type 732) and 54007-54014 (type 229). Census types 228, 229, 732.
 *
 * Supported types: Chlorophyte Orb 228, Chlorophyte Jackhammer 229,
 * type 732. Other style-44 types fail closed. SoundEngine and
 * Lighting.AddLight are skipped under Main.dedServ / TerraRL_Headless.
 * Dust.NewDust screen-culls before its own RNG; writes after a culled
 * call still land on Main.dust[6000].
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style44_types[] = { 228, 229, 732 };

int tr_projectile_style44_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style44_types) / sizeof(k_style44_types[0]); i++) {
        if (k_style44_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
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
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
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

static tr_ck_value_t *dummy_dust(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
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
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return NULL;
    if (arr->n < 6001)
        return NULL;
    return &arr->u.seq.items[6000];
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

static void dust_add_vel_y(tr_ck_value_t *obj, float dy)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2)
        vel->u.vec2.y += dy;
}

static void dust_set_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *sc;
    if (!obj)
        return;
    sc = ck_obj_field(obj, "scale");
    if (sc && sc->kind == TR_CK_KIND_F32)
        sc->u.f32 = s;
}

static void dust_zero_vel_if_nan(tr_ck_value_t *obj)
{
    /* Dust.NewDustDirect HasNaNs. Dust.cs 125-126. */
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return;
    if (vel->u.vec2.x != vel->u.vec2.x || vel->u.vec2.y != vel->u.vec2.y) {
        vel->u.vec2.x = 0.0f;
        vel->u.vec2.y = 0.0f;
    }
}

static void dust_kill732_vel(tr_ck_value_t *obj, tr_tick_vec2_t pvel,
                             int32_t i, int32_t n)
{
    /* Projectile.cs 53191-53194. */
    tr_ck_value_t *vel;
    float frac;

    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return;
    frac = ((float)i / (float)n) * 0.7f;
    vel->u.vec2.x = vel->u.vec2.x * 0.5f + pvel.x * frac;
    vel->u.vec2.y = vel->u.vec2.y * 0.5f + pvel.y * frac;
}

static void dust_lerp_pos_center(tr_ck_value_t *obj, float cx, float cy)
{
    /* Vector2.Lerp(position, Center, 0.5). Projectile.cs 53195. */
    tr_ck_value_t *pos;
    if (!obj)
        return;
    pos = ck_obj_field(obj, "position");
    if (!pos || pos->kind != TR_CK_KIND_VEC2)
        return;
    pos->u.vec2.x = pos->u.vec2.x + (cx - pos->u.vec2.x) * 0.5f;
    pos->u.vec2.y = pos->u.vec2.y + (cy - pos->u.vec2.y) * 0.5f;
}

static int require_culled_dust(tr_tick_sim_t *sim, float x, float y, int32_t line)
{
    if (dust_on_screen(sim, x, y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 44 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static int32_t proj_frames(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 1022)
        return 0;
    return sim->world.proj_frames[type];
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static int type732_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    tr_ck_value_t *dust;

    /* Projectile.cs 20875-20880. Next(5) always runs. */
    if (tr_rng_next_max(&sim->main_rand, 5, 20875u) != 0)
        return TR_TICK_OK;
    rc = require_culled_dust(sim, proj->position.x, proj->position.y, 20876);
    if (rc != TR_TICK_OK)
        return rc;
    dust = dummy_dust(sim);
    dust_zero_vel_if_nan(dust);
    dust_set_no_gravity(dust);
    dust_mul_vel(dust, 1.2f);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_044_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    int i;
    tr_ck_value_t *dust;
    float cx;
    float cy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 44 Kill has no sim");
    if (proj->type == 228)
        return TR_TICK_OK;
    if (proj->type == 732) {
        /* Projectile.cs 53187-53197. Next(5, 10) always runs. */
        n = tr_rng_next_range(&sim->main_rand, 5, 10, 53188u);
        cx = center_x(proj);
        cy = center_y(proj);
        rc = require_culled_dust(sim, cx, cy, 53190);
        if (rc != TR_TICK_OK)
            return rc;
        for (i = 0; i < n; i++) {
            dust = dummy_dust(sim);
            dust_mul_vel(dust, 1.6f);
            dust_add_vel_y(dust, -1.0f);
            dust_kill732_vel(dust, proj->velocity, i, n);
            dust_lerp_pos_center(dust, cx, cy);
            dust_set_no_gravity(dust);
        }
        return TR_TICK_OK;
    }
    if (proj->type == 229) {
        /* Projectile.cs 54007-54014. 25 culled NewDust writes. */
        rc = require_culled_dust(sim, proj->position.x, proj->position.y, 54009);
        if (rc != TR_TICK_OK)
            return rc;
        for (i = 0; i < 25; i++) {
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 1.5f);
            dust_set_scale(dust, 1.5f);
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill type=%d Projectile.cs 50708",
                            (int)proj->type);
}

int tr_projectile_ai_style_044(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num349;
    int32_t frames;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 44 has no sim");
    if (!tr_projectile_style44_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 44 type=%d Projectile.cs 20860",
                                (int)proj->type);
    }

    /* Projectile.cs 20861-20894. */
    num349 = 6;
    if (proj->type == 228) {
        proj->velocity.x *= 0.96f;
        proj->velocity.y *= 0.96f;
        proj->alpha += 2;
        if (proj->alpha > 200) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 732) {
        num349 = 3;
        proj->alpha += 20;
        if (proj->alpha > 255) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = type732_ai_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        proj->rotation = to_rotation(proj->velocity);
        /* Lighting.AddLight skipped under TerraRL_Headless. Projectile.cs 20883. */
    } else if (proj->type == 229) {
        /* SoundEngine.PlaySound skipped under Main.dedServ when ai[0]==0.
         * Projectile.cs 20886-20887. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 20.0f) {
            proj->velocity.y += 0.3f;
            proj->velocity.x *= 0.98f;
        }
    }

    /* Projectile.cs 20896-20899. Frame step still runs after Kill. */
    proj->frame_counter += 1;
    if (proj->frame_counter >= num349) {
        proj->frame_counter = 0;
        proj->frame += 1;
        frames = proj_frames(sim, proj->type);
        if (proj->frame >= frames)
            proj->frame = 0;
    }
    return TR_TICK_OK;
}
