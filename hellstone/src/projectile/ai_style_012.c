/* Exact port of Projectile.VanillaAI aiStyle 12 (ProjAIStyleID.WaterStream).
 * Oracle: Projectile.cs 18223-18311 inline body.
 * Census ai_styles.json projectile style=12 types 22 (Water Stream),
 * 280 (Golden Shower), 288 (Venom Stream). Other style-12 types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165).
 * Writes after a culled NewDust still land on Main.dust[6000]. Sound is
 * skipped under Main.dedServ. Tile Kill and timeLeft live in the Update
 * shell (HandleMovement default OnTileCollide).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style12_types[] = { 22, 280, 288 };

int tr_projectile_style12_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style12_types) / sizeof(k_style12_types[0]); i++) {
        if (k_style12_types[i] == type)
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

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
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
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 164");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_nogravity(tr_ck_value_t *slot)
{
    tr_ck_value_t *v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return -1;
    v->b = 1u;
    return 0;
}

static int dust_dummy_mul_vel(tr_ck_value_t *slot, float scale)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x *= scale;
    v->u.vec2.y *= scale;
    return 0;
}

static int dust_dummy_add_vel(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int dust_dummy_add_pos(tr_ck_value_t *slot, float ax, float ay)
{
    tr_ck_value_t *v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return -1;
    v->u.vec2.x += ax;
    v->u.vec2.y += ay;
    return 0;
}

static int require_culled(tr_tick_sim_t *sim, float x, float y, uint32_t line)
{
    tr_tick_vec2_t pos;
    pos.x = x;
    pos.y = y;
    if (dust_on_screen(sim, pos)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented style 12 Dust.NewDust on-screen Projectile.cs %u",
                                line);
    }
    return TR_TICK_OK;
}

static int stream_dust_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int32_t pad, float vel_mul, uint32_t line)
{
    /* Three NewDust calls, then Main.rand.Next(8). Projectile.cs 18240-18261
     * and 18283-18305. Culled NewDust writes accumulate on dust[6000]. */
    int n;
    int rc;
    tr_ck_value_t *slot;
    float pad_f = (float)pad;

    for (n = 0; n < 3; n++) {
        float ox = proj->velocity.x / 3.0f * (float)n;
        float oy = proj->velocity.y / 3.0f * (float)n;
        rc = require_culled(sim, proj->position.x + pad_f,
                            proj->position.y + pad_f, line);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_dummy_nogravity(slot) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs %u", line);
        if (dust_dummy_mul_vel(slot, vel_mul) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u", line);
        if (dust_dummy_add_vel(slot, proj->velocity.x * 0.5f,
                               proj->velocity.y * 0.5f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs %u", line);
        if (dust_dummy_add_pos(slot, -ox, -oy) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs %u", line);
    }
    return TR_TICK_OK;
}

static int stream_dust_extra(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int32_t pad, float vel_mul, uint32_t line)
{
    int rc;
    tr_ck_value_t *slot;
    float pad_f = (float)pad;

    rc = require_culled(sim, proj->position.x + pad_f,
                        proj->position.y + pad_f, line);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_dummy_mul_vel(slot, vel_mul) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u", line);
    if (dust_dummy_add_vel(slot, proj->velocity.x * 0.5f,
                           proj->velocity.y * 0.5f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs %u", line);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_012(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    float num129;
    float num130;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 12 has no sim");
    if (!tr_projectile_style12_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 12 type=%d Projectile.cs 18223",
                                (int)proj->type);
    }

    /* Projectile.cs 18225-18228. Sound skipped under Main.dedServ. */
    if (proj->type == 288 && proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    if (proj->type == 280 || proj->type == 288) {
        /* Projectile.cs 18230-18267. */
        proj->scale -= 0.002f;
        if (proj->scale <= 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->type == 288)
            proj->ai[0] = 4.0f;
        if (proj->ai[0] > 3.0f) {
            proj->velocity.y += 0.075f;
            rc = stream_dust_trail(sim, proj, 14, 0.1f, 18244u);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 8, 18254u) == 0) {
                rc = stream_dust_extra(sim, proj, 16, 0.25f, 18256u);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            proj->ai[0] += 1.0f;
        }
        return TR_TICK_OK;
    }

    /* Projectile.cs 18270-18310. Type 22 Water Stream. */
    num129 = 0.02f;
    num130 = 0.2f;
    if (proj->type == 22) {
        num129 = 0.01f;
        num130 = 0.15f;
    }
    proj->scale -= num129;
    if (proj->scale <= 0.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[0] > 3.0f) {
        proj->velocity.y += num130;
        /* for (num131 = 0; num131 < 1; num131++). Projectile.cs 18283. */
        rc = stream_dust_trail(sim, proj, 6, 0.3f, 18288u);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 8, 18298u) == 0) {
            rc = stream_dust_extra(sim, proj, 6, 0.5f, 18300u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        proj->ai[0] += 1.0f;
    }
    return TR_TICK_OK;
}
