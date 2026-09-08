/* Exact port of Projectile.VanillaAI aiStyle 91 (ProjAIStyleID.ShadowFlame).
 * Oracle: Projectile.cs 24951-24990 inline body.
 * Census ai_styles.json projectile style=91 type 496 (Shadowflame).
 *
 * localAI[0] grows the shrink timer, scale/width/height recenter on Center,
 * velocity is steered by ai[0]/ai[1] and capped at length 16, then ai is
 * scaled. Kill() at localAI[0] >= 0.95 does not return. Dust.NewDust is
 * screen-culled before RNG (Dust.cs 161-165); writes after a culled NewDust
 * still land on Main.dust[6000]. Lighting is presentation. Other types fail
 * closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style91_types[] = { 496 };

int tr_projectile_style91_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style91_types) / sizeof(k_style91_types[0]); i++) {
        if (k_style91_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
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

static int dummy_dust(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    /* Culled Dust.NewDust returns 6000; later field writes still hit that slot. */
    if (!sim || !sim->ck)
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
                                "Main.dust missing for dummy write Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int style91_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float scale)
{
    tr_ck_value_t *slot = NULL;
    tr_ck_value_t *pos;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;
    tr_ck_value_t *fade;
    tr_ck_value_t *dscale;
    float cx;
    float cy;
    float vx_sub;
    float vy_sub;
    int rc;

    /* Projectile.cs 24977-24988. NewDust culled; dummy-slot writes remain. */
    rc = dummy_dust(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    pos = ck_obj_field(slot, "position");
    vel = ck_obj_field(slot, "velocity");
    ng = ck_obj_field(slot, "noGravity");
    fade = ck_obj_field(slot, "fadeIn");
    dscale = ck_obj_field(slot, "scale");
    if (!pos || pos->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    if (!ng || ng->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].noGravity");
    if (!fade || fade->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].fadeIn");
    if (!dscale || dscale->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].scale");

    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    pos->u.vec2.x = (pos->u.vec2.x + cx) / 2.0f;
    pos->u.vec2.y = (pos->u.vec2.y + cy) / 2.0f;
    ng->b = 1;
    vel->u.vec2.x *= 0.1f;
    vel->u.vec2.y *= 0.1f;
    vx_sub = proj->velocity.x * (1.3f - scale);
    vy_sub = proj->velocity.y * (1.3f - scale);
    vel->u.vec2.x -= vx_sub;
    vel->u.vec2.y -= vy_sub;
    fade->u.f32 = (float)(100 + proj->owner);
    dscale->u.f32 += scale * 0.75f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_091(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float scale;
    int32_t nw;
    float len;
    int num807;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 91 has no sim");
    if (!tr_projectile_style91_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 91 type=%d Projectile.cs 24951",
                                (int)proj->type);
    }

    /* Projectile.cs 24953-24958. Recenter after shrinking the hitbox. */
    scale = 1.0f - proj->local_ai[0];
    proj->scale = scale;
    nw = tr_f32_to_i32(20.0f * scale);
    tr_projectile_resize(proj, nw, nw);

    /* Projectile.cs 24959-24965. (double)localAI[0] < 0.1; Kill does not return. */
    if ((double)proj->local_ai[0] < 0.1)
        proj->local_ai[0] += 0.01f;
    else
        proj->local_ai[0] += 0.025f;
    if (proj->local_ai[0] >= 0.95f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 24967-24975. Length then FNA Vector2.Normalize. */
    proj->velocity.x += proj->ai[0] * 1.5f;
    proj->velocity.y += proj->ai[1] * 1.5f;
    len = vec_len(proj->velocity);
    if (len > 16.0f) {
        float inv;
        /* Vector2.Normalize. FNA Vector2.cs 200-202. *= 1/sqrt, not /= len. */
        inv = 1.0f / (float)sqrt((double)((proj->velocity.x * proj->velocity.x)
                                          + (proj->velocity.y * proj->velocity.y)));
        proj->velocity.x *= inv;
        proj->velocity.y *= inv;
        proj->velocity.x *= 16.0f;
        proj->velocity.y *= 16.0f;
    }
    proj->ai[0] *= 1.05f;
    proj->ai[1] *= 1.05f;

    /* Projectile.cs 24976-24989. Dust loop uses the scale from this tick. */
    if (scale < 1.0f) {
        if (dust_on_screen(sim, proj->position)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 91 Dust.NewDust on-screen Projectile.cs 24978");
        }
        for (num807 = 0; (float)num807 < scale * 10.0f; num807++) {
            rc = style91_dust(sim, proj, scale);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
