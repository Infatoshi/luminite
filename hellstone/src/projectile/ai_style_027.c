/* Exact port of Projectile.VanillaAI aiStyle 27 (ProjAIStyleID.Beam).
 * Oracle: Projectile.cs 19444-19549 inline body. Census ai_styles.json
 * projectile style=27. Kill visuals at Projectile.cs 56910-56996.
 *
 * Supported types: 114, 115, 116, 132, 156, 157, 173. Unknown types fail
 * closed. Dust.NewDust screen-culls before RNG; PlaySound and ProjLight
 * are skipped under Main.dedServ / presentation. Type 173 draws
 * Main.rand.Next(3) before each culled NewDust.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style27_types[] = { 114, 115, 116, 132, 156, 157, 173 };

int tr_projectile_style27_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style27_types) / sizeof(k_style27_types[0]); i++) {
        if (k_style27_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_pos_on_screen(const tr_tick_sim_t *sim, float x, float y)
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

static int dust_dummy_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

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
    return TR_TICK_OK;
}

static int dust_dummy_vel_mul(tr_tick_sim_t *sim, float mul)
{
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= mul;
    v->u.vec2.y *= mul;
    return TR_TICK_OK;
}

static int dust_dummy_vel_sub(tr_tick_sim_t *sim, float x, float y)
{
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x -= x;
    v->u.vec2.y -= y;
    return TR_TICK_OK;
}

static int dust_dummy_pos_sub(tr_tick_sim_t *sim, float x, float y)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x -= x;
    v->u.vec2.y -= y;
    return TR_TICK_OK;
}

static int newdust_or_dummy(tr_tick_sim_t *sim, float x, float y, uint32_t site)
{
    if (dust_pos_on_screen(sim, x, y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int style27_dust_115_spawn(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num220;
    int rc;

    /* Projectile.cs 19452-19464. localAI[1] = 5 then 20 NewDust writes. */
    proj->local_ai[1] = 5.0f;
    for (num220 = 5; num220 < 25; num220++) {
        float num221 = proj->velocity.x * (30.0f / (float)num220);
        float num222 = proj->velocity.y * (30.0f / (float)num220);
        num221 *= 80.0f;
        num222 *= 80.0f;
        rc = newdust_or_dummy(sim, proj->position.x - num221,
                              proj->position.y - num222, 19459u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_vel_mul(sim, 0.25f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_vel_sub(sim, proj->velocity.x * 5.0f,
                                proj->velocity.y * 5.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style27_dust_173_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t pick;
    int rc;
    float x;
    float y;

    /* Projectile.cs 19467-19483. Next(3) before NewDust. */
    pick = tr_rng_next_max(&sim->main_rand, 3, 19469u);
    (void)pick;
    x = proj->position.x - proj->velocity.x * 4.0f + 2.0f;
    y = proj->position.y + 2.0f - proj->velocity.y * 4.0f;
    rc = newdust_or_dummy(sim, x, y, 19481u);
    if (rc != TR_TICK_OK)
        return rc;
    return dust_dummy_vel_mul(sim, 0.1f);
}

static int style27_dust_132_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float x;
    float y;

    /* Projectile.cs 19486-19494. */
    x = proj->position.x - proj->velocity.x * 4.0f + 2.0f;
    y = proj->position.y + 2.0f - proj->velocity.y * 4.0f;
    rc = newdust_or_dummy(sim, x, y, 19487u);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy_vel_mul(sim, -0.25f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = newdust_or_dummy(sim, x, y, 19490u);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy_vel_mul(sim, -0.25f);
    if (rc != TR_TICK_OK)
        return rc;
    return dust_dummy_pos_sub(sim, proj->velocity.x * 0.5f,
                              proj->velocity.y * 0.5f);
}

static int style27_dust_cruise(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float x;
    float y;

    /* Projectile.cs 19501-19511. */
    if (proj->type == 114 || proj->type == 115) {
        rc = newdust_or_dummy(sim, proj->position.x, proj->position.y + 4.0f,
                              19502u);
        if (rc != TR_TICK_OK)
            return rc;
        return dust_dummy_vel_mul(sim, -0.25f);
    }
    if (proj->type == 116) {
        x = proj->position.x - proj->velocity.x * 5.0f + 2.0f;
        y = proj->position.y + 2.0f - proj->velocity.y * 5.0f;
        rc = newdust_or_dummy(sim, x, y, 19507u);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_vel_mul(sim, -0.25f);
        if (rc != TR_TICK_OK)
            return rc;
        return dust_dummy_nogravity(sim);
    }
    return TR_TICK_OK;
}

static int style27_kill_offset_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                    int32_t start, int32_t end, uint32_t site,
                                    int use_old_pos, int first_ng, float first_mul,
                                    int second, int second_ng, float second_mul)
{
    int32_t n;
    int rc;
    float ox;
    float oy;
    float px;
    float py;

    for (n = start; n < end; n++) {
        ox = proj->old_velocity.x * (30.0f / (float)n);
        oy = proj->old_velocity.y * (30.0f / (float)n);
        if (use_old_pos) {
            px = proj->old_position.x - ox;
            py = proj->old_position.y - oy;
        } else {
            px = proj->position.x - ox;
            py = proj->position.y - oy;
        }
        rc = newdust_or_dummy(sim, px, py, site);
        if (rc != TR_TICK_OK)
            return rc;
        if (first_ng) {
            rc = dust_dummy_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (first_mul != 1.0f) {
            rc = dust_dummy_vel_mul(sim, first_mul);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (!second)
            continue;
        rc = newdust_or_dummy(sim, px, py, site);
        if (rc != TR_TICK_OK)
            return rc;
        if (second_ng) {
            rc = dust_dummy_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (second_mul != 1.0f) {
            rc = dust_dummy_vel_mul(sim, second_mul);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_027_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int rc;
    int32_t n;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 27 Kill has no sim");
    if (!tr_projectile_style27_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 27 type=%d Projectile.cs 56910",
                                (int)proj->type);
    }

    /* Projectile.cs 56910-56996. PlaySound skipped under dedServ. */
    if (proj->type == 114 || proj->type == 115) {
        return style27_kill_offset_loop(sim, proj, 4, 31, 56916u, 0, 1, 0.5f,
                                        1, 0, 0.5f);
    }
    if (proj->type == 116) {
        return style27_kill_offset_loop(sim, proj, 4, 31, 56929u, 0, 1, 1.0f,
                                        1, 1, 1.0f);
    }
    if (proj->type == 173) {
        for (n = 4; n < 24; n++) {
            float ox = proj->old_velocity.x * (30.0f / (float)n);
            float oy = proj->old_velocity.y * (30.0f / (float)n);
            (void)tr_rng_next_max(&sim->main_rand, 3, 56941u);
            rc = newdust_or_dummy(sim, proj->position.x - ox,
                                  proj->position.y - oy, 56953u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_vel_mul(sim, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 132) {
        return style27_kill_offset_loop(sim, proj, 4, 31, 56964u, 1, 1, 0.5f,
                                        1, 0, 0.05f);
    }
    if (proj->type == 156) {
        return style27_kill_offset_loop(sim, proj, 4, 31, 56978u, 1, 1, 0.5f,
                                        1, 1, 0.05f);
    }
    if (proj->type == 157) {
        for (n = 4; n < 31; n++) {
            rc = newdust_or_dummy(sim, proj->position.x, proj->position.y,
                                  56991u);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_nogravity(sim);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_dummy_vel_mul(sim, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill aiStyle 27 type=%d Projectile.cs 56910",
                            (int)proj->type);
}

int tr_projectile_ai_style_027(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 27 has no sim");
    if (!tr_projectile_style27_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 27 type=%d Projectile.cs 19446",
                                (int)proj->type);
    }

    /* Projectile.cs 19446-19450. */
    if (proj->type == 115) {
        proj->ai[0] += 1.0f;
        if (proj->ai[0] < 30.0f) {
            proj->velocity.x *= 1.125f;
            proj->velocity.y *= 1.125f;
        }
    }

    /* Projectile.cs 19452-19464. */
    if (proj->type == 115 && proj->local_ai[1] < 5.0f) {
        rc = style27_dust_115_spawn(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19467-19483. */
    if (proj->local_ai[1] > 7.0f && proj->type == 173) {
        rc = style27_dust_173_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19486-19494. */
    if (proj->local_ai[1] > 7.0f && proj->type == 132) {
        rc = style27_dust_132_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19497-19528. */
    if (proj->local_ai[1] < 15.0f) {
        proj->local_ai[1] += 1.0f;
    } else {
        rc = style27_dust_cruise(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->local_ai[0] == 0.0f) {
            proj->scale -= 0.02f;
            proj->alpha += 30;
            if (proj->alpha >= 250) {
                proj->alpha = 255;
                proj->local_ai[0] = 1.0f;
            }
        } else if (proj->local_ai[0] == 1.0f) {
            proj->scale += 0.02f;
            proj->alpha -= 30;
            if (proj->alpha <= 0) {
                proj->alpha = 0;
                proj->local_ai[0] = 0.0f;
            }
        }
    }

    /* Projectile.cs 19531-19537. PlaySound skipped under dedServ. */
    if (proj->ai[1] == 0.0f)
        proj->ai[1] = 1.0f;

    /* Projectile.cs 19539-19545. */
    if (proj->type == 157) {
        proj->rotation += (float)proj->direction * 0.4f;
        proj->sprite_direction = proj->direction;
    } else {
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 0.785f;
    }

    /* Projectile.cs 19547-19548. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}
