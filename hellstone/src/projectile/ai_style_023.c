/* Exact port of Projectile.VanillaAI aiStyle 23 (ProjAIStyleID.Flames).
 * Oracle: Projectile.cs 19239-19305 inline body.
 * Census ai_styles.json projectile style=23 types 101 (Flamethrower flame)
 * and 188 (Elf Melter flame). Other style-23 types fail closed.
 *
 * Dust.NewDust is screen-culled before its own RNG (Dust.cs 161-165).
 * Writes after a culled NewDust still land on Main.dust[6000]. Sound and
 * lighting are skipped under Main.dedServ. Projectile velocity is not
 * decayed in this style; the dust velocity/scale multiplies are.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style23_types[] = { 101, 188 };

int tr_projectile_style23_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style23_types) / sizeof(k_style23_types[0]); i++) {
        if (k_style23_types[i] == type)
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

static tr_ck_value_t *dummy_dust_obj(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (!sim || !sim->ck)
        return NULL;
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
        return NULL;
    return &arr->u.seq.items[6000];
}

static int spray_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                      int32_t num214, float num213)
{
    tr_ck_value_t *obj;
    tr_ck_value_t *vel;
    tr_ck_value_t *scale;
    tr_ck_value_t *ng;
    int boost;
    int32_t r;
    int nograv;

    /* Projectile.cs 19264-19297. NewDust is culled off-screen before RNG. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 19266");
    }

    r = tr_rng_next_max(&sim->main_rand, 3, 19268u);
    boost = 0;
    if (r != 0)
        boost = 1;
    else if (num214 == 75) {
        r = tr_rng_next_max(&sim->main_rand, 3, 19268u);
        if (r == 0)
            boost = 1;
    }

    obj = dummy_dust_obj(sim);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing Projectile.cs 19266");
    }
    vel = ck_obj_field(obj, "velocity");
    scale = ck_obj_field(obj, "scale");
    ng = ck_obj_field(obj, "noGravity");

    if (boost) {
        if (ng && ng->kind == TR_CK_KIND_BOOL)
            ng->b = 1u;
        if (scale && scale->kind == TR_CK_KIND_F32)
            scale->u.f32 *= 3.0f;
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 2.0f;
            vel->u.vec2.y *= 2.0f;
        }
    }

    if (scale && scale->kind == TR_CK_KIND_F32) {
        if (proj->type == 188)
            scale->u.f32 *= 1.25f;
        else
            scale->u.f32 *= 1.5f;
    }
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x *= 1.2f;
        vel->u.vec2.y *= 1.2f;
    }
    if (scale && scale->kind == TR_CK_KIND_F32)
        scale->u.f32 *= num213;
    if (num214 == 75 && vel && vel->kind == TR_CK_KIND_VEC2) {
        vel->u.vec2.x += proj->velocity.x;
        vel->u.vec2.y += proj->velocity.y;
        nograv = (ng && ng->kind == TR_CK_KIND_BOOL && ng->b);
        if (!nograv) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y *= 0.5f;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_023(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num213;
    int32_t num214;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 23 has no sim");
    if (!tr_projectile_style23_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 23 type=%d Projectile.cs 19239",
                                (int)proj->type);
    }

    /* Projectile.cs 19240-19245. */
    if (proj->type == 188) {
        if (proj->ai[0] < 8.0f)
            proj->ai[0] = 8.0f;
        proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 19247-19248. */
    if (proj->time_left > 60)
        proj->time_left = 60;

    /* Projectile.cs 19250-19302. */
    if (proj->ai[0] > 7.0f) {
        num213 = 1.0f;
        if (proj->ai[0] == 8.0f)
            num213 = 0.25f;
        else if (proj->ai[0] == 9.0f)
            num213 = 0.5f;
        else if (proj->ai[0] == 10.0f)
            num213 = 0.75f;

        proj->ai[0] += 1.0f;
        num214 = 6;
        if (proj->type == 101)
            num214 = 75;

        if (num214 == 6 || tr_rng_next_max(&sim->main_rand, 2, 19264u) == 0) {
            /* Projectile.cs 19265: for (num215 = 0; num215 < 1; num215++). */
            rc = spray_dust(sim, proj, num214, num213);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 19304. */
    proj->rotation += 0.3f * (float)proj->direction;
    return TR_TICK_OK;
}
