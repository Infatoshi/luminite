/* Exact port of Projectile.VanillaAI aiStyle 96 (ProjAIStyleID.IchorSplash).
 * Oracle: Projectile.cs 25256-25280 inline body, OnTileCollide 14692-14699.
 * Census ai_styles.json projectile style=96 type 524 (Ichor Splash).
 *
 * Supported type: 524. Unknown types fail closed. Dust.NewDust is
 * screen-culled before its own RNG (Dust.cs 161-165); Main.rand.Next(3)
 * still runs, and writes after a culled NewDust land on Main.dust[6000].
 * Tile bounce and timeLeft Kill live in the Update shell.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

int tr_projectile_style96_supported_type(int32_t type)
{
    return type == 524;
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

static int style96_dust_write(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int num821)
{
    /* Projectile.cs 25263-25276. Culled NewDust returns 6000; later writes
     * still land. position += velocity/2 uses the projectile velocity. */
    tr_ck_value_t *slot = NULL;
    tr_ck_value_t *pos;
    tr_ck_value_t *vel;
    tr_ck_value_t *ng;
    tr_ck_value_t *sc;
    float cx;
    float cy;
    float num823;
    int rc;

    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 25263");
    }
    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    pos = ck_obj_field(slot, "position");
    if (!pos || pos->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].position Projectile.cs 25264");
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    pos->u.vec2.x = (pos->u.vec2.x + cx) / 2.0f;
    pos->u.vec2.y = (pos->u.vec2.y + cy) / 2.0f;
    ng = ck_obj_field(slot, "noGravity");
    if (!ng || ng->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 25265");
    ng->b = 1u;
    vel = ck_obj_field(slot, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity Projectile.cs 25267");
    vel->u.vec2.x *= 0.1f;
    vel->u.vec2.y *= 0.1f;
    if (num821 == 1) {
        pos->u.vec2.x += proj->velocity.x / 2.0f;
        pos->u.vec2.y += proj->velocity.y / 2.0f;
    }
    num823 = (800.0f - proj->ai[0]) / 800.0f;
    sc = ck_obj_field(slot, "scale");
    if (!sc || sc->kind != TR_CK_KIND_F32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs 25275");
    sc->u.f32 *= num823 + 0.1f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_096_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 96 OnTileCollide has no sim");
    if (!tr_projectile_style96_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 96 type=%d Projectile.cs 14692",
                                (int)proj->type);
    }

    /* Projectile.cs 14692-14699. 0f - v, not unary minus: +0 stays +0. */
    proj->ai[0] += 100.0f;
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    if (proj->velocity.y != last.y)
        proj->velocity.y = 0.0f - last.y;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_096(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num821;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 96 has no sim");
    if (!tr_projectile_style96_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 96 type=%d Projectile.cs 25256",
                                (int)proj->type);
    }

    /* Projectile.cs 25257-25279. Kill does not return; dust still runs. */
    proj->ai[0] += 0.6f;
    if (proj->ai[0] > 500.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (num821 = 0; num821 < 2; num821++) {
        if (tr_rng_next_max(&sim->main_rand, 3, 25262u) != 0) {
            rc = style96_dust_write(sim, proj, num821);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    proj->velocity.y += 0.008f;
    return TR_TICK_OK;
}
