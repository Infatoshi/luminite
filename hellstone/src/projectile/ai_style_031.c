/* Exact port of Projectile.VanillaAI aiStyle 31 (ProjAIStyleID.Spear / Clentaminator).
 * Oracle: Projectile.cs 19907-19996 inline body. Census ai_styles.json
 * projectile style=31. Kill has no type-specific visuals for 145-149.
 *
 * Supported types: 145-149 (Pure, Hallow, Corrupt, Mushroom, Crimson Spray).
 * Types 1015-1017 (Sand/Snow/Dirt Spray) fail closed. Dust.NewDust
 * screen-culls before RNG; dummy slot 6000 still receives noGravity / scale
 * / velocity writes. WorldGen.Convert runs when owner == Main.myPlayer.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"

#include <string.h>

static const int32_t k_style31_types[] = { 145, 146, 147, 148, 149 };

int tr_projectile_style31_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style31_types) / sizeof(k_style31_types[0]); i++) {
        if (k_style31_types[i] == type)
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

static int dust_dummy_spray(tr_tick_sim_t *sim, float scale_a, float scale_b)
{
    /* Projectile.cs 19982-19988. Culled NewDust then dummy writes. */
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
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    v->u.f32 *= scale_a;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= 2.0f;
    v->u.vec2.y *= 2.0f;
    v = ck_obj_field(slot, "scale");
    if (!v || v->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");
    v->u.f32 *= scale_b;
    return TR_TICK_OK;
}

static int conversion_type_for(int32_t type, int32_t *out)
{
    /* Projectile.cs 19911-19944. Default arm is Pure Spray (0). */
    switch (type) {
    case 145:
        *out = 0;
        return 0;
    case 147:
        *out = 1;
        return 0;
    case 146:
        *out = 2;
        return 0;
    case 148:
        *out = 3;
        return 0;
    case 149:
        *out = 4;
        return 0;
    default:
        return -1;
    }
}

int tr_projectile_ai_style_031(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int flag11;
    int32_t num273;
    int32_t size;
    int32_t num274;
    int32_t num276;
    float num275;
    float cx;
    float cy;
    int32_t tx;
    int32_t ty;
    int rc;
    tr_tick_vec2_t dust_pos;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 31 has no sim");
    if (!tr_projectile_style31_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 31 type=%d Projectile.cs 19907",
                                (int)proj->type);
    }

    /* Projectile.cs 19908-19944. Dust type num272 is unused after the
     * screen cull. */
    flag11 = (proj->ai[1] == 1.0f);
    if (conversion_type_for(proj->type, &num273) != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 31 type=%d Projectile.cs 19911",
                                (int)proj->type);
    }

    /* Projectile.cs 19946-19953. */
    if (proj->owner == sim->world.my_player) {
        size = 2;
        if (flag11)
            size = 3;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        tx = tr_f32_to_i32(cx / 16.0f);
        ty = tr_f32_to_i32(cy / 16.0f);
        rc = tr_tick_worldgen_convert(sim, tx, ty, num273, size);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19955-19956. */
    if (proj->time_left > 133)
        proj->time_left = 133;

    /* Projectile.cs 19958-19993. */
    num274 = 7;
    if (flag11)
        num274 = 3;
    if (proj->ai[0] > (float)num274) {
        num275 = 1.0f;
        if (proj->ai[0] == (float)(num274 + 1))
            num275 = 0.2f;
        else if (proj->ai[0] == (float)(num274 + 2))
            num275 = 0.4f;
        else if (proj->ai[0] == (float)(num274 + 3))
            num275 = 0.6f;
        else if (proj->ai[0] == (float)(num274 + 4))
            num275 = 0.8f;
        num276 = 0;
        if (flag11) {
            num275 *= 1.2f;
            num276 = tr_f32_to_i32(12.0f * num275);
        }
        proj->ai[0] += 1.0f;
        /* for (num277 = 0; num277 < 1; num277++). Projectile.cs 19980. */
        dust_pos.x = proj->position.x - (float)num276;
        dust_pos.y = proj->position.y - (float)num276;
        if (dust_on_screen(sim, dust_pos)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 19981");
        }
        rc = dust_dummy_spray(sim, 1.75f, num275);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 19995. */
    proj->rotation += 0.3f * (float)proj->direction;
    return TR_TICK_OK;
}
