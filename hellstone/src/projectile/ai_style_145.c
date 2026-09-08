/* Exact port of Projectile.VanillaAI aiStyle 145 (WisdomWhirlwind).
 * Oracle: Projectile.cs 28669-28670 dispatch, AI_145_BookStaffStorm at
 * 50472-50595. Census ai_styles.json projectile style=145 type 704.
 * Kill sound stop at Projectile.cs 51356-51361.
 *
 * Supported type: Book Staff whirlwind 704. Unknown types fail closed.
 * SoundEngine.PlayTrackedSound / GetActiveSound return Invalid / null
 * under Main.dedServ before any RNG. Dust.NewDust screen-culls before
 * its own RNG (Dust.cs 161-165); later writes still land on
 * Main.dust[6000]. Gore.NewGore runs at netMode 0.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

int tr_projectile_style145_supported_type(int32_t type)
{
    return type == 704;
}

static float slot_id_invalid_float(void)
{
    union {
        uint32_t u;
        float f;
    } conv;
    /* SlotId.Invalid = new SlotId(65535u). SlotId.cs 5, 60. */
    conv.u = 65535u;
    return conv.f;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float f32_lerp(float a, float b, float t)
{
    /* MathHelper.Lerp. */
    return a + (b - a) * t;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_pos_on_screen(const tr_tick_sim_t *sim, float x, float y)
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

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dust_set_i32(tr_ck_value_t *slot, const char *name, int32_t v)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, float x, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dust_vel_set_x(tr_ck_value_t *slot, float x)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    return 0;
}

static int dust_vel_set_y(tr_ck_value_t *slot, float y)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.y = y;
    return 0;
}

static int dust_vel_add_x(tr_ck_value_t *slot, float dx)
{
    tr_ck_value_t *f;
    if (!slot)
        return 0;
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x += dx;
    return 0;
}

static int dummy_fail(tr_tick_sim_t *sim, const char *field, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u",
                            field, (unsigned)site);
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
                                "Main.gore missing Projectile.cs 50574");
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
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        ck_set_bool(obj, "sticky", 0);
    } else if (type >= 375 && type <= 377) {
        ck_set_bool(obj, "sticky", 0);
        ck_set_i32(obj, "alpha", 100);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    return TR_TICK_OK;
}

static tr_ck_value_t *gore_slot_obj(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_field_t *f;

    if (slot < 0 || slot >= 600)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || slot >= f->value.n)
        return NULL;
    return &f->value.u.seq.items[slot];
}

static int style145_gore(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                         int32_t next_max, int32_t time_left, int32_t alpha,
                         int add_vel_x, uint32_t site)
{
    float nx;
    float ny;
    float gx;
    float gy;
    float vx;
    float vy;
    int32_t pick;
    int32_t gtype;
    int32_t slot;
    int rc;
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    static const int32_t k_types[3] = { 1007, 1008, 1008 };

    /* Projectile.cs 50571-50593. Next always; NewGore only on 0. */
    if (tr_rng_next_max(&sim->main_rand, next_max, site) != 0)
        return TR_TICK_OK;

    /* Utils.NextVector2Square(0, 1). Utils.cs 760. */
    nx = rng_next_float(sim, site);
    ny = rng_next_float(sim, site);
    gx = proj->position.x + nx * (float)proj->width;
    gy = proj->position.y + ny * (float)proj->height;
    vx = proj->velocity.x * 1.5f;
    vy = (0.0f - rng_next_float(sim, site)) * 16.0f;
    /* Utils.SelectRandom(Main.rand, 1007, 1008, 1008). Utils.cs 1441. */
    pick = tr_rng_next_max(&sim->main_rand, 3, site);
    gtype = k_types[pick];
    slot = 600;
    rc = gore_new(sim, gx, gy, vx, vy, gtype, 1.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    obj = gore_slot_obj(sim, slot);
    if (!obj)
        return TR_TICK_OK;
    if (ck_set_i32(obj, "timeLeft", time_left) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore timeLeft Projectile.cs %u",
                                (unsigned)site);
    if (ck_set_i32(obj, "alpha", alpha) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore alpha Projectile.cs %u",
                                (unsigned)site);
    if (add_vel_x) {
        vel = ck_obj_field(obj, "velocity");
        if (!vel || vel->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.gore velocity Projectile.cs %u",
                                    (unsigned)site);
        vel->u.vec2.x += proj->velocity.x;
    }
    return TR_TICK_OK;
}

static int style145_storm_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               tr_tick_vec2_t vector, tr_tick_vec2_t vector2)
{
    float amount;
    float lerp_x;
    tr_tick_vec2_t vector4;
    tr_tick_vec2_t scaled;
    tr_tick_vec2_t vector6;
    tr_ck_value_t *slot;
    int rc;

    /* Projectile.cs 50540-50561. NextFloat sites before NewDust. */
    amount = rng_next_float(sim, 50543u);
    lerp_x = rng_next_float(sim, 50544u);
    vector4.x = f32_lerp(0.1f, 1.0f, lerp_x);
    vector4.y = f32_lerp(-1.0f, 0.9f, amount);
    vector4.x *= f32_lerp(2.2f, 0.6f, amount);
    vector4.x *= -1.0f;
    /* vector2 * vector4 * 0.5f, then + vector + (6, 10). */
    scaled.x = vector2.x * vector4.x;
    scaled.y = vector2.y * vector4.y;
    scaled.x *= 0.5f;
    scaled.y *= 0.5f;
    vector6.x = vector.x + scaled.x + 6.0f;
    vector6.y = vector.y + scaled.y + 10.0f;
    if (dust_pos_on_screen(sim, vector6.x, vector6.y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 50549");
    }
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_vec2(slot, "position", vector6.x, vector6.y) != 0)
        return dummy_fail(sim, "position", 50550u);
    if (dust_set_f32(slot, "fadeIn", 1.3f) != 0)
        return dummy_fail(sim, "fadeIn", 50551u);
    if (dust_set_f32(slot, "scale", 0.87f) != 0)
        return dummy_fail(sim, "scale", 50552u);
    if (dust_set_i32(slot, "alpha", 211) != 0)
        return dummy_fail(sim, "alpha", 50553u);
    if (vector4.x > -1.2f) {
        if (dust_vel_set_x(slot, 1.0f + rng_next_float(sim, 50555u)) != 0)
            return dummy_fail(sim, "velocity", 50555u);
    }
    if (dust_set_bool(slot, "noGravity", 1) != 0)
        return dummy_fail(sim, "noGravity", 50557u);
    if (dust_vel_set_y(slot, rng_next_float(sim, 50558u) * -0.5f - 1.3f) != 0)
        return dummy_fail(sim, "velocity", 50558u);
    if (dust_vel_add_x(slot, proj->velocity.x * 2.1f) != 0)
        return dummy_fail(sim, "velocity", 50559u);
    if (dust_set_bool(slot, "noLight", 1) != 0)
        return dummy_fail(sim, "noLight", 50560u);
    return TR_TICK_OK;
}

static int style145_ground_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t vector7;
    tr_ck_value_t *slot;
    int k;
    int rc;

    /* Projectile.cs 50564-50568. Bottom + (-25, -25), 4 NewDustDirect. */
    vector7.x = center_x(proj) - 25.0f;
    vector7.y = proj->position.y + (float)proj->height - 25.0f;
    if (dust_pos_on_screen(sim, vector7.x, vector7.y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustDirect on-screen Projectile.cs 50566");
    }
    for (k = 0; k < 4; k++) {
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (dust_set_f32(slot, "fadeIn", 1.1f) != 0)
            return dummy_fail(sim, "fadeIn", 50567u);
        if (dust_set_bool(slot, "noGravity", 1) != 0)
            return dummy_fail(sim, "noGravity", 50568u);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_145(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    tr_tick_vec2_t top;
    tr_tick_vec2_t bottom;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;
    tr_collision_ctx_t ctx;
    tr_vec2_t probe;
    int32_t num2;
    int32_t num3;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 145 has no sim");
    if (!tr_projectile_style145_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 145 type=%d Projectile.cs 50472",
                                (int)proj->type);
    }

    num = 300.0f;
    /* Projectile.cs 50475-50487. PlayTrackedSound / GetActiveSound are
     * skipped under Main.dedServ and return Invalid / null. */
    if (proj->sound_delay == 0) {
        proj->sound_delay = -1;
        proj->local_ai[1] = slot_id_invalid_float();
    }
    proj->local_ai[1] = slot_id_invalid_float();

    /* Projectile.cs 50489-50494. */
    if (proj->local_ai[0] >= 16.0f && proj->ai[0] < num - 15.0f)
        proj->ai[0] = num - 15.0f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= num) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Entity.Top / Bottom. Entity.cs 102-131. */
    top.x = proj->position.x + (float)(proj->width / 2);
    top.y = proj->position.y;
    bottom.x = proj->position.x + (float)(proj->width / 2);
    bottom.y = proj->position.y + (float)proj->height;
    vector.x = f32_lerp(top.x, bottom.x, 0.5f);
    vector.y = f32_lerp(top.y, bottom.y, 0.5f);
    vector2.x = 0.0f;
    vector2.y = bottom.y - top.y;
    vector2.x = vector2.y * 0.2f;
    num2 = 16;
    num3 = 160;
    /* Projectile.cs 50503-50537. One-iteration probe. */
    probe.x = center_x(proj) - (float)(num2 / 2);
    probe.y = proj->position.y + (float)proj->height - (float)num3;
    fill_ctx(sim, &ctx);
    if (tr_collision_solid_collision(&ctx, probe, num2, num3)
        || tr_collision_wet_collision(&ctx, probe, num2, num3)) {
        if (proj->velocity.y > 0.0f)
            proj->velocity.y = 0.0f;
        if (proj->velocity.y > -4.0f) {
            proj->velocity.y -= 2.0f;
        } else {
            proj->velocity.y -= 4.0f;
            proj->local_ai[0] += 2.0f;
        }
        if (proj->velocity.y < -16.0f)
            proj->velocity.y = -16.0f;
    } else {
        proj->local_ai[0] -= 1.0f;
        if (proj->local_ai[0] < 0.0f)
            proj->local_ai[0] = 0.0f;
        if (proj->velocity.y < 0.0f)
            proj->velocity.y = 0.0f;
        if (proj->velocity.y < 4.0f)
            proj->velocity.y += 2.0f;
        else
            proj->velocity.y += 4.0f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
    }

    if (proj->ai[0] < num - 30.0f) {
        rc = style145_storm_dust(sim, proj, vector, vector2);
        if (rc != TR_TICK_OK)
            return rc;
    }

    rc = style145_ground_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    rc = style145_gore(sim, proj, 5, 60, 50, 1, 50572u);
    if (rc != TR_TICK_OK)
        return rc;
    rc = style145_gore(sim, proj, 7, 0, 80, 0, 50581u);
    if (rc != TR_TICK_OK)
        return rc;
    rc = style145_gore(sim, proj, 7, 0, 80, 0, 50589u);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
