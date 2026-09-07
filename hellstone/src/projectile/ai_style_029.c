/* Exact port of Projectile.VanillaAI aiStyle 29 (ProjAIStyleID.GemStaffBolt).
 * Oracle: Projectile.cs 19631-19812 inline body. Census ai_styles.json
 * projectile style=29. Kill visuals at Projectile.cs 54648-54658.
 *
 * Supported types: 121-126 (Amethyst Bolt through Diamond Bolt). Other
 * census types (521, 522, 597, 619, 620, 731) fail closed. Dust.NewDust
 * screen-culls before RNG; PlaySound and Lighting.AddLight are skipped
 * under Main.dedServ / TerraRL_Headless.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style29_types[] = { 121, 122, 123, 124, 125, 126 };

int tr_projectile_style29_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style29_types) / sizeof(k_style29_types[0]); i++) {
        if (k_style29_types[i] == type)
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

static int dust_dummy_post(tr_tick_sim_t *sim, int set_nogravity,
                           float scale_mul, float vel_mul)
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
    if (set_nogravity) {
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity");
        v->b = 1;
    }
    if (scale_mul != 1.0f) {
        v = ck_obj_field(slot, "scale");
        if (!v || v->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
        v->u.f32 *= scale_mul;
    }
    if (vel_mul != 1.0f) {
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity");
        v->u.vec2.x *= vel_mul;
        v->u.vec2.y *= vel_mul;
    }
    return TR_TICK_OK;
}

static int style29_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int times, float scale_mul, float vel_mul,
                             uint32_t site)
{
    int i;
    int rc;

    /* Dust.NewDust Dust.cs 145-165. netMode is 0 so the dedicated-server
     * early return is skipped; off-screen culls before RNG. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs %u",
                                (unsigned)site);
    }
    for (i = 0; i < times; i++) {
        rc = dust_dummy_post(sim, 1, scale_mul, vel_mul);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_029_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 29 Kill has no sim");
    if (!tr_projectile_style29_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 29 type=%d Projectile.cs 54648",
                                (int)proj->type);
    }

    /* Projectile.cs 54648-54658. PlaySound skipped under dedServ.
     * 15 NewDust calls with oldVelocity; off-screen culls before RNG.
     * Dummy slot: noGravity, scale *= 1.25, velocity *= 0.5. */
    return style29_dust_loop(sim, proj, 15, 1.25f, 0.5f, 54652u);
}

int tr_projectile_ai_style_029(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 29 has no sim");
    if (!tr_projectile_style29_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 29 type=%d Projectile.cs 19632",
                                (int)proj->type);
    }

    /* Projectile.cs 19633-19794: types 619, 620, 521, 522, 731. Types
     * 121-126 take the default arm at 19795. */

    /* Projectile.cs 19795-19810. Dust type is type-121+86; unused after
     * the screen cull. PlaySound skipped under dedServ. */
    rc = style29_dust_loop(sim, proj, 2, 1.0f, 0.3f, 19801u);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->ai[1] == 0.0f)
        proj->ai[1] = 1.0f;
    return TR_TICK_OK;
}
