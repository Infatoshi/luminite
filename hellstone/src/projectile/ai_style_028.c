/* Exact port of Projectile.VanillaAI aiStyle 28 (cold bolts).
 * Oracle: Projectile.cs 19549-19631. Census ai_styles.json projectile style=28.
 *
 * Supported types: Frost Bolt 118, Ice Blade 119, Frozen Bolt 128,
 * Ice Elemental blast 129, Ice Spike 177, Frost Hydra blast 309,
 * Ice Rod 359, type 967. Other style-28 types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165);
 * Main.rand draws in NewDust arguments and in writes after the call still
 * run, and those writes land on Main.dust[6000]. SoundEngine is skipped
 * under Main.dedServ. Straight flight and tile Kill live in the Update
 * shell (HandleMovement default OnTileCollide).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style28_types[] = { 118, 119, 128, 129, 177, 309, 359, 967 };

int tr_projectile_style28_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style28_types) / sizeof(k_style28_types[0]); i++) {
        if (k_style28_types[i] == type)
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

static void dust_mul_vel(tr_ck_value_t *obj, float sx, float sy)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= sx;
        vel->u.vec2.y *= sy;
    }
}

static void dust_set_vel(tr_ck_value_t *obj, float x, float y)
{
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x = x;
        vel->u.vec2.y = y;
    }
}

static void dust_mul_scale(tr_ck_value_t *obj, float s)
{
    tr_ck_value_t *sc;
    if (!obj)
        return;
    sc = ck_obj_field(obj, "scale");
    if (sc && sc->kind == TR_CK_KIND_F32)
        sc->u.f32 *= s;
}

static int require_culled_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               int32_t line)
{
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 28 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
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

int tr_projectile_ai_style_028(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int n;
    tr_ck_value_t *dust;
    int32_t frames;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 28 has no sim");
    if (!tr_projectile_style28_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 28 type=%d Projectile.cs 19549",
                                (int)proj->type);
    }

    /* Projectile.cs 19551-19566. Type 967 frame and delayed dust. */
    if (proj->type == 967) {
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 5.0f && (proj->time_left % 3) == 0) {
            proj->local_ai[0] = 5.0f;
            /* Scale argument evaluates before NewDust. Projectile.cs 19555. */
            (void)tr_rng_next_range(&sim->main_rand, -5, 5, 19555u);
            rc = require_culled_dust(sim, proj, 19555);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            dust_set_vel(dust, proj->velocity.x * 1.5f, proj->velocity.y * 1.5f);
        }
        proj->frame_counter += 1;
        if (proj->frame_counter > 6) {
            proj->frame_counter = 0;
            proj->frame += 1;
            frames = 0;
            if (proj->type >= 0 && proj->type < 1022)
                frames = sim->world.proj_frames[proj->type];
            if (proj->frame >= frames)
                proj->frame = 0;
        }
    }

    /* Projectile.cs 19568-19575. Ice Spike. */
    if (proj->type == 177) {
        for (n = 0; n < 3; n++) {
            (void)tr_rng_next_range(&sim->main_rand, 0, 101, 19570u);
            (void)tr_rng_next_range(&sim->main_rand, -20, 40, 19570u);
            rc = require_culled_dust(sim, proj, 19570);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
        }
    }

    /* Projectile.cs 19577-19584. Frost Bolt. */
    if (proj->type == 118) {
        for (n = 0; n < 2; n++) {
            rc = require_culled_dust(sim, proj, 19579);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
        }
    }

    /* Projectile.cs 19586-19593. Ice Blade / Frozen Bolt / Ice Rod. */
    if (proj->type == 119 || proj->type == 128 || proj->type == 359) {
        for (n = 0; n < 3; n++) {
            rc = require_culled_dust(sim, proj, 19588);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
        }
    }

    /* Projectile.cs 19595-19602. Frost Hydra blast. */
    if (proj->type == 309) {
        for (n = 0; n < 3; n++) {
            rc = require_culled_dust(sim, proj, 19597);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            dust_mul_vel(dust, 0.3f, 0.3f);
        }
    }

    /* Projectile.cs 19604-19613. Ice Elemental blast. */
    if (proj->type == 129) {
        for (n = 0; n < 6; n++) {
            int32_t nv;
            int32_t ns;
            rc = require_culled_dust(sim, proj, 19606);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            nv = tr_rng_next_max(&sim->main_rand, 4, 19609u);
            dust_mul_vel(dust, 0.1f + (float)nv * 0.1f,
                         0.1f + (float)nv * 0.1f);
            ns = tr_rng_next_max(&sim->main_rand, 5, 19611u);
            dust_mul_scale(dust, 1.0f + (float)ns * 0.1f);
        }
    }

    /* Projectile.cs 19615-19630. First-tick sound / type 967 burst. */
    if (proj->ai[1] != 0.0f)
        return TR_TICK_OK;

    proj->ai[1] = 1.0f;
    if (proj->type == 967) {
        for (n = 0; n < 10; n++) {
            tr_tick_vec2_t spun;
            (void)tr_rng_next_range(&sim->main_rand, -20, 40, 19621u);
            rc = require_culled_dust(sim, proj, 19621);
            if (rc != TR_TICK_OK)
                return rc;
            dust = dummy_dust(sim);
            dust_set_no_gravity(dust);
            spun = rotated_by_random(sim, proj->velocity.x * 0.5f,
                                     proj->velocity.y * 0.5f, 0.5, 19623u);
            dust_set_vel(dust, spun.x, spun.y);
        }
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 19626. */
    } else {
        /* SoundEngine.PlaySound skipped under Main.dedServ. Projectile.cs 19629. */
    }
    return TR_TICK_OK;
}
