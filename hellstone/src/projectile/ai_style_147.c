/* Exact port of Projectile.VanillaAI aiStyle 147 (Celeb2Rocket).
 * Oracle: Projectile.cs 28674-28676 dispatch, AI_147_Celeb2Rocket 37243-37416,
 * AI_147_Explosion 37447-37702, Kill 53344-53354.
 * Census ai_styles.json projectile style=147 types 715, 716, 717, 718.
 *
 * This lane names Celebration Mk2 rockets 715-718. Unknown types fail closed.
 * Fixtures reach ai[0]==0 (red rocket): localAI[0] timer, gravity after 20,
 * rotation, tile-collide Kill, and timeLeft Kill. Other ai[0] arms and
 * explosion cases stay fail-closed. Lighting.AddLight is skipped under
 * TerraRL_Headless. Dust.NewDust screen-culls before RNG; Gore.NewGore runs
 * at netMode 0. SoundEngine.PlaySound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style147_types[] = { 715, 716, 717, 718 };

int tr_projectile_style147_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style147_types) / sizeof(k_style147_types[0]); i++) {
        if (k_style147_types[i] == type)
            return 1;
    }
    return 0;
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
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

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (out)
        *out = NULL;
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
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_nogravity(tr_tick_sim_t *sim)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "noGravity");
    if (!v || v->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    v->b = 1u;
    return TR_TICK_OK;
}

static int dust_dummy_mul_vel(tr_tick_sim_t *sim, float s)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= s;
    v->u.vec2.y *= s;
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type, float scale, int32_t *out_slot)
{
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore. Gore.cs 1092-1151. netMode 2 returns 600 before RNG;
     * identity netMode is 0, so the body runs. ChildSafety.Disabled is true. */
    if (out_slot)
        *out_slot = 600;
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 37466");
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
    if (out_slot)
        *out_slot = num;
    if (num == 600)
        return TR_TICK_OK;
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
    if (type == 61 || type == 62 || type == 63)
        ck_set_bool(obj, "sticky", 0);
    return TR_TICK_OK;
}

static int gore_patch_vel(tr_tick_sim_t *sim, int32_t slot, float mul)
{
    tr_ck_field_t *f;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    int32_t rx;
    int32_t ry;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 37467");
    if (slot < 0 || slot >= f->value.n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore slot %d Projectile.cs 37467", (int)slot);
    obj = &f->value.u.seq.items[slot];
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore[%d].velocity Projectile.cs 37467", (int)slot);
    vel->u.vec2.x *= mul;
    vel->u.vec2.y *= mul;
    rx = tr_rng_next_range(&sim->main_rand, -10, 11, 37468u);
    ry = tr_rng_next_range(&sim->main_rand, -10, 11, 37469u);
    vel->u.vec2.x += (float)rx * 0.05f;
    vel->u.vec2.y += (float)ry * 0.05f;
    return TR_TICK_OK;
}

static int explosion_case0(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int n;
    int rc;
    int32_t nx;
    int32_t ny;
    int32_t gt;
    int32_t slot;
    float gx;
    float gy;

    /* Projectile.cs 37450-37471. NewDust culled off-screen before RNG.
     * Gore.NewGore runs at netMode 0. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_147_Explosion Dust.NewDust on-screen Projectile.cs 37452");
    }
    /* 4x type-31 NewDust: no post-writes. */
    for (n = 0; n < 20; n++) {
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_mul_vel(sim, 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_dummy_nogravity(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    nx = tr_rng_next_max(&sim->main_rand, 100, 37464u);
    ny = tr_rng_next_max(&sim->main_rand, 100, 37464u);
    gt = tr_rng_next_range(&sim->main_rand, 61, 64, 37466u);
    gx = proj->position.x + (float)(proj->width * nx) / 100.0f - 10.0f;
    gy = proj->position.y + (float)(proj->height * ny) / 100.0f - 10.0f;
    slot = 600;
    rc = gore_new(sim, gx, gy, 0.0f, 0.0f, gt, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    return gore_patch_vel(sim, slot, 0.3f);
}

int tr_projectile_ai_style_147_explosion(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t kind;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_147_Explosion has no sim");
    kind = tr_f32_to_i32(proj->ai[0]);
    /* Projectile.cs 37449. */
    if (kind == 0)
        return explosion_case0(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_147_Explosion ai[0]=%d Projectile.cs 37449",
                            (int)kind);
}

int tr_projectile_ai_style_147(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t kind;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 147 has no sim");
    if (!tr_projectile_style147_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 147 type=%d Projectile.cs 37243",
                                (int)proj->type);
    }

    /* Projectile.cs 37245-37252. Lighting.AddLight skipped under
     * TerraRL_Headless (Lighting.cs 178). GetCeleb2Color has no RNG. */
    proj->local_ai[0] += 1.0f;
    proj->alpha = 0;
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + pi_f() / 2.0f;
    kind = tr_f32_to_i32(proj->ai[0]);

    if (kind == 0) {
        /* Projectile.cs 37254-37263. */
        if (proj->local_ai[0] >= 20.0f) {
            proj->velocity.y += 0.12f;
            proj->max_penetrate = -1;
            proj->penetrate = -1;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        if (proj->local_ai[0] > 20.0f
            && fmodf(proj->local_ai[0], 20.0f) == 0.0f) {
            rc = tr_projectile_ai_style_147_explosion(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_147_Celeb2Rocket ai[0]=%d Projectile.cs 37253",
                            (int)kind);
}
