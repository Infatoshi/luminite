/* Exact port of Projectile.VanillaAI aiStyle 163 (ProjAIStyleID.Chum).
 * Oracle: Projectile.cs 28722-28724 dispatch and AI_163_Chum at 37767-37867.
 * Census ai_styles.json projectile style=163 type 820 (Chum Bucket).
 * Unknown types fail closed. Gore.NewGore runs at netMode 0; PlaySound is
 * skipped under Main.dedServ. Main.instance.ChumBucketProjectileHelper is
 * an unbound Dictionary and is not in the tick schema; AddChumLocation is
 * a no-op for captured state. Kill has no type-820 visual body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style163_types[] = { 820 };

int tr_projectile_style163_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style163_types) / sizeof(k_style163_types[0]); i++) {
        if (k_style163_types[i] == type)
            return 1;
    }
    return 0;
}

static float abs_f32(float x)
{
    return (x < 0.0f) ? (0.0f - x) : x;
}

static float vec_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. (float)Math.Sqrt of the float sum. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float get_lerp_value_clamped(float from, float to, float t)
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

static void next_vector2_circular_edge(tr_tick_sim_t *sim, float half_w,
                                       float half_h, uint32_t site,
                                       float *out_x, float *out_y)
{
    /* Utils.NextVector2CircularEdge via NextVector2Unit. Utils.cs 762-764. */
    float angle;
    angle = ((float)3.14159265358979323846 * 2.0f) * rng_next_float(sim, site);
    *out_x = (float)cos((double)angle) * half_w;
    *out_y = (float)sin((double)angle) * half_h;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 75-78. Integer half-size. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint8_t tile_liquid_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in_world(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static float fishing_bobber_get_water_line(const tr_tick_projectile_t *proj,
                                           const tr_world_t *w, int32_t x,
                                           int32_t y)
{
    /* Projectile.AI_061_FishingBobber_GetWaterLine. Projectile.cs 38080-38106. */
    float result;
    uint8_t liq;

    result = proj->position.y + (float)proj->height;
    liq = tile_liquid_at(w, x, y - 1);
    if (liq > 0) {
        result = (float)(y * 16);
        result -= (float)((int)liq / 16);
        return result;
    }
    liq = tile_liquid_at(w, x, y);
    if (liq > 0) {
        result = (float)((y + 1) * 16);
        result -= (float)((int)liq / 16);
        return result;
    }
    liq = tile_liquid_at(w, x, y + 1);
    if (liq > 0) {
        result = (float)((y + 2) * 16);
        result -= (float)((int)liq / 16);
    }
    return result;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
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

static int gore_new_chum(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                         int32_t type, float scale, tr_ck_value_t **out,
                         int32_t *out_index)
{
    /* Gore.NewGore. Gore.cs 1092-1169. netMode is 0 so the dedicated-server
     * early return is skipped. ChildSafety.Disabled is true. Types 1201 and
     * 1208 set SpriteFrame(1, 4). */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    if (out)
        *out = NULL;
    if (out_index)
        *out_index = 600;
    if (tr_tick_cosmetic_server(sim)) { /* Gore.cs 1094; abort tapes, oracle 0123 */
        /* NewGoreDirect then hands back the Main.gore[600] dummy. */
        f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
        if (out && f && f->value.kind == TR_CK_KIND_ARRAY && f->value.n > 600)
            *out = &f->value.u.seq.items[600];
        return TR_TICK_OK;
    }
    if (type <= 0)
        return TR_TICK_OK;
    f = ck_find_field(&sim->ck->bin_section[3], "Main.gore");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Projectile.cs 37833");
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
    if (num == 600) {
        if (out && arr->n > 600)
            *out = &arr->u.seq.items[600];
        return TR_TICK_OK;
    }
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        if (type == 1201 || type == 1208)
            ck_set_u8(frame, "RowCount", 4);
        else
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
    ck_set_bool(obj, "sticky", 1);
    ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    if (out)
        *out = obj;
    tr_tick_gore_slot_load(sim, num);
    if (out_index)
        *out_index = num;
    return TR_TICK_OK;
}

static int splash_gore_1201(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 37833-37837. */
    tr_ck_value_t *obj;
    int32_t gi;
    float vx;
    float vy;
    int rc;

    rc = gore_new_chum(sim, proj->position.x, proj->position.y + 6.0f, 0.0f,
                       0.0f, 1201, proj->scale * 0.7f, &obj, &gi);
    if (rc != TR_TICK_OK)
        return rc;
    next_vector2_circular_edge(sim, 10.0f, 10.0f, 37835u, &vx, &vy);
    if (vy > 0.0f)
        vy *= -1.0f;
    if (obj && ck_set_vec2(obj, "velocity", vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore.velocity Projectile.cs 37835");
    tr_tick_gore_slot_load(sim, gi);
    return TR_TICK_OK;
}

static int splash_gore_1208(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 37840-37843. NextFloat is the NewGore scale argument. */
    tr_ck_value_t *obj;
    int32_t gi;
    float scale;
    float vx;
    float vy;
    int rc;

    scale = proj->scale * 0.7f + rng_next_float(sim, 37840u) * 0.15f;
    rc = gore_new_chum(sim, proj->position.x, proj->position.y + 6.0f, 0.0f,
                       0.0f, 1208, scale, &obj, &gi);
    if (rc != TR_TICK_OK)
        return rc;
    next_vector2_circular_edge(sim, 4.0f, 4.0f, 37841u, &vx, &vy);
    if (vy > 0.0f)
        vy *= -1.0f;
    if (obj && ck_set_vec2(obj, "velocity", vx, vy) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore.velocity Projectile.cs 37841");
    tr_tick_gore_slot_load(sim, gi);
    return TR_TICK_OK;
}

static int random_chum_gore(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 37851-37857. */
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    int32_t gi;
    float vx;
    float vy;
    int rc;

    rc = gore_new_chum(sim, proj->position.x, proj->position.y + 6.0f, 0.0f,
                       0.0f, 1201, proj->scale * 0.7f, &obj, &gi);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->wet) {
        vx = rng_next_float_direction(sim, 37854u) * 0.75f;
        vy = rng_next_float(sim, 37854u);
        if (obj && ck_set_vec2(obj, "velocity", vx, vy) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.gore.velocity Projectile.cs 37854");
        tr_tick_gore_slot_load(sim, gi);
        return TR_TICK_OK;
    }
    if (!obj)
        return TR_TICK_OK;
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore.velocity Projectile.cs 37855");
    if (vel->u.vec2.y < 0.0f)
        vel->u.vec2.y = 0.0f - vel->u.vec2.y;
    tr_tick_gore_slot_load(sim, gi);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_163(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    float num2;
    int32_t i;
    int flag;
    int32_t max_value;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 163 has no sim");
    if (!tr_projectile_style163_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 163 type=%d Projectile.cs 37767",
                                (int)proj->type);
    }

    /* Projectile.cs 37769-37783. Separate from other type-820 projectiles. */
    num = 0.05f;
    num2 = (float)(proj->width / 2);
    for (i = 0; i < 1000; i++) {
        tr_tick_projectile_t *other;
        if (i >= sim->projectile_count)
            break;
        other = &sim->projectiles[i];
        if (i == proj->who_am_i || !other->active || other->type != proj->type)
            continue;
        if (abs_f32(proj->position.x - other->position.x)
            + abs_f32(proj->position.y - other->position.y) < num2) {
            if (proj->position.x < other->position.x)
                proj->velocity.x -= num;
            else
                proj->velocity.x += num;
            if (proj->position.y < other->position.y)
                proj->velocity.y -= num;
            else
                proj->velocity.y += num;
        }
    }

    if (proj->wet) {
        int32_t tx;
        int32_t ty;
        float water_line;
        float cy;

        /* Projectile.cs 37785-37813. Tile null-fills are no-ops. */
        proj->velocity.x *= 0.9f;
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.5f;
        tx = tr_f32_to_i32(center_x(proj) / 16.0f);
        ty = tr_f32_to_i32(center_y(proj) / 16.0f);
        water_line = fishing_bobber_get_water_line(proj, &sim->ck->world, tx, ty);
        cy = center_y(proj);
        if (cy > water_line) {
            proj->velocity.y -= 0.1f;
            if (proj->velocity.y < -8.0f)
                proj->velocity.y = -8.0f;
            if (cy + proj->velocity.y < water_line)
                proj->velocity.y = water_line - cy;
        } else {
            proj->velocity.y = water_line - cy;
        }
    } else {
        /* Projectile.cs 37815-37823. */
        if (proj->velocity.y == 0.0f)
            proj->velocity.x *= 0.95f;
        proj->velocity.x *= 0.98f;
        proj->velocity.y += 0.3f;
        if (proj->velocity.y > 15.9f)
            proj->velocity.y = 15.9f;
    }

    /* Projectile.cs 37825-37828. */
    if (proj->frame_counter == 0) {
        proj->frame_counter = 1;
        proj->frame = tr_rng_next_max(&sim->main_rand, 4, 37827u);
    }

    /* Projectile.cs 37830-37845. Wet landing splash gores. */
    if (proj->frame_counter < 10 && proj->wet) {
        float n7;
        float n8;
        proj->frame_counter++;
        for (n7 = 0.0f; n7 < 1.0f; n7 += 0.5f) {
            rc = splash_gore_1201(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n8 = 0.0f; n8 < 2.0f; n8 += 1.0f) {
            rc = splash_gore_1208(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 37847-37848. */
    proj->scale = get_lerp_value_clamped(0.0f, 60.0f, (float)proj->time_left);
    proj->rotation += proj->velocity.x * 0.14f;

    /* Projectile.cs 37849-37857. */
    flag = !proj->wet && vec_len(proj->velocity) < 0.8f;
    max_value = proj->wet ? 90 : 5;
    if (tr_rng_next_max(&sim->main_rand, max_value, 37851u) == 0 && !flag) {
        rc = random_chum_gore(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 37859-37866. spot is unused after AddChumLocation, which
     * writes an unbound Dictionary (not in the tick schema). */
    if (proj->ai[0] >= 10.0f && proj->time_left > 60) {
        proj->time_left = 60;
        proj->net_update = 1;
    }
    /* Projectile.cs 37865-37866. AddChumLocation writes
     * ChumBucketProjectileHelper dictionaries, which are unbound. */
    return TR_TICK_OK;
}
