/* Exact port of Projectile.VanillaAI aiStyle 65 (SharknadoBolt).
 * Oracle: Projectile.cs 22410-22472 inline body. Census ai_styles.json
 * projectile style=65. Kill at Projectile.cs 53466-53516.
 *
 * Supported type: Sharknado bolt 385. Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG; SoundEngine is skipped under
 * Main.dedServ. Kill with ai[1] < 1 and owner == myPlayer spawns type 384.
 * The ai[1] >= 1 Cthulhunado spawn stays fail-closed until a fixture
 * reaches it.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style65_types[] = { 385 };

int tr_projectile_style65_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style65_types) / sizeof(k_style65_types[0]); i++) {
        if (k_style65_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float vec_len(tr_tick_vec2_t v)
{
    /* FNA Vector2.Length. Vector2.cs 188-191. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Center default is zero. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = p.x * c - p.y * s;
    r.y = p.x * s + p.y * c;
    return r;
}

static tr_tick_vec2_t to_rotation_vector2(float f)
{
    /* Utils.ToRotationVector2. Utils.cs 965. */
    tr_tick_vec2_t r;
    r.x = (float)cos((double)f);
    r.y = (float)sin((double)f);
    return r;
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

static int dust_dummy_post_ai(tr_tick_sim_t *sim, tr_tick_vec2_t proj_vel)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    /* Projectile.cs 22422-22428. Culled NewDust returns 6000. */
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "noLight");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noLight");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x /= 4.0f;
    v->u.vec2.y /= 4.0f;
    v->u.vec2.x -= proj_vel.x;
    v->u.vec2.y -= proj_vel.y;
    return TR_TICK_OK;
}

static int dust_dummy_post_kill(tr_tick_sim_t *sim, tr_tick_vec2_t vel)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    /* Projectile.cs 53474-53476. Culled NewDust returns 6000. */
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1;
    v = ck_obj_field(slot, "noLight");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noLight");
    v->b = 1;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = vel.x;
    v->u.vec2.y = vel.y;
    return TR_TICK_OK;
}

static int require_culled_dust(tr_tick_sim_t *sim, float x, float y, int32_t line)
{
    if (dust_on_screen(sim, x, y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 65 Dust.NewDust on-screen Projectile.cs %d",
                                (int)line);
    }
    return TR_TICK_OK;
}

static void fade_and_spin(tr_tick_projectile_t *proj)
{
    /* Projectile.cs 22430-22435 and 22459-22464. */
    proj->alpha -= 5;
    if (proj->alpha < 100)
        proj->alpha = 100;
    proj->rotation += proj->velocity.x * 0.1f;
    proj->frame = tr_f32_to_i32(proj->local_ai[0] / 3.0f) % 3;
}

static int homing_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num548;
    int32_t num549;
    int rc;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t nvel;
    tr_tick_vec2_t vector42;
    float ang;
    int32_t mag;
    double rad;
    float px;
    float py;

    /* Projectile.cs 22416-22428. NextDouble and Next(3,8) run before NewDust. */
    num548 = 6;
    nvel = vec_normalize(proj->velocity);
    spinning.x = nvel.x * ((float)proj->width / 2.0f) * 0.75f;
    spinning.y = nvel.y * (float)proj->height * 0.75f;
    for (num549 = 0; num549 < num548; num549++) {
        rad = (double)(num549 - (num548 / 2 - 1)) * 3.14159265358979323846
            / (double)num548;
        nvel = vec_rotated_by(spinning, rad);
        nvel.x += center_x(proj);
        nvel.y += center_y(proj);
        ang = (float)(tr_rng_next_double(&sim->main_rand, 22420u)
                      * 3.1415927410125732)
            - ((float)3.14159265358979323846) / 2.0f;
        vector42 = to_rotation_vector2(ang);
        mag = tr_rng_next_range(&sim->main_rand, 3, 8, 22420u);
        vector42.x *= (float)mag;
        vector42.y *= (float)mag;
        px = nvel.x + vector42.x;
        py = nvel.y + vector42.y;
        rc = require_culled_dust(sim, px, py, 22421);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_post_ai(sim, proj->velocity);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int kill_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num412;
    int32_t num413;
    int rc;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t nvel;
    tr_tick_vec2_t vector46;
    double rad;
    float px;
    float py;

    /* Projectile.cs 53468-53476. Sound skipped under Main.dedServ. */
    num412 = 36;
    nvel = vec_normalize(proj->velocity);
    spinning.x = nvel.x * ((float)proj->width / 2.0f) * 0.75f;
    spinning.y = nvel.y * (float)proj->height * 0.75f;
    for (num413 = 0; num413 < num412; num413++) {
        rad = (double)((float)(num413 - (num412 / 2 - 1))
                       * (((float)3.14159265358979323846) * 2.0f)
                       / (float)num412);
        nvel = vec_rotated_by(spinning, rad);
        nvel.x += center_x(proj);
        nvel.y += center_y(proj);
        vector46.x = nvel.x - center_x(proj);
        vector46.y = nvel.y - center_y(proj);
        px = nvel.x + vector46.x;
        py = nvel.y + vector46.y;
        rc = require_culled_dust(sim, px, py, 53473);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_post_kill(sim, vector46);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_style65_kill_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t slot;
    int32_t dmg;
    float sx;
    float sy;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style 65 Kill has no sim");
    if (!tr_projectile_style65_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 65 type=%d Projectile.cs 53466",
                                (int)proj->type);
    }

    rc = kill_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->owner != sim->world.my_player)
        return TR_TICK_OK;

    /* Projectile.cs 53479-53515. */
    if (proj->ai[1] < 1.0f) {
        dmg = expert_mode(sim) ? 25 : 40;
        sx = center_x(proj) - (float)(proj->direction * 30);
        sy = center_y(proj) - 4.0f;
        rc = tr_projectile_new(sim, sx, sy,
                               (float)(-proj->direction) * 0.01f, 0.0f,
                               384, dmg, 4.0f, proj->owner, 16.0f, 15.0f, 0.0f,
                               &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "Kill type 385 NewProjectile slot Projectile.cs 53482");
        sim->projectiles[slot].net_update = 1;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill type 385 ai[1]>=1 Cthulhunado Projectile.cs 53485");
}

int tr_projectile_ai_style_065(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float num552;
    float num553;
    float num554;
    float num551;
    int32_t num547;
    tr_tick_vec2_t value6;
    tr_tick_vec2_t nvel;
    tr_tick_player_t *pl;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 65 has no sim");
    if (!tr_projectile_style65_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 65 type=%d Projectile.cs 22410",
                                (int)proj->type);
    }

    if (proj->ai[1] > 0.0f) {
        /* Projectile.cs 22411-22447. */
        num547 = tr_f32_to_i32(proj->ai[1]) - 1;
        if (num547 < 255) {
            if (num547 < 0 || num547 >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "style 65 player index %d Projectile.cs 22438",
                                        (int)num547);
            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] > 10.0f) {
                rc = homing_dust(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                fade_and_spin(proj);
            }
            pl = &sim->players[num547];
            value6.x = player_center_x(pl) - center_x(proj);
            value6.y = player_center_y(pl) - center_y(proj);
            num551 = 4.0f;
            if (proj->ai[2] == 1.0f)
                num551 += 12.0f;
            num551 += proj->local_ai[0] / 20.0f;
            nvel = vec_normalize(value6);
            proj->velocity.x = nvel.x * num551;
            proj->velocity.y = nvel.y * num551;
            if (vec_len(value6) < 50.0f) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else {
        /* Projectile.cs 22449-22465. */
        num552 = ((float)3.14159265358979323846) / 15.0f;
        num553 = 4.0f;
        num554 = (float)(cos((double)(num552 * proj->ai[0])) - 0.5) * num553;
        proj->velocity.y -= num554;
        proj->ai[0] += 1.0f;
        num554 = (float)(cos((double)(num552 * proj->ai[0])) - 0.5) * num553;
        proj->velocity.y += num554;
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 10.0f)
            fade_and_spin(proj);
    }

    if (proj->wet) {
        /* Projectile.cs 22468-22470. */
        proj->position.y -= 16.0f;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
