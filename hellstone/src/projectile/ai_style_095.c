/* Exact port of Projectile.VanillaAI aiStyle 95 (ProjAIStyleID.ToxicBubble).
 * Oracle: Projectile.cs 25224-25255 inline body. Census ai_styles.json
 * projectile style=95. Kill visuals at Projectile.cs 52967-52978.
 *
 * Supported type: 523 (Toxic Bubble). Unknown types fail closed.
 * Dust.NewDust screen-culls before RNG; PlaySound is skipped under
 * Main.dedServ. Dummy-slot writes after a culled NewDust still run, as
 * do the Main.rand draws that build the dummy velocity. Tile Kill uses
 * the Update shell default OnTileCollide (10x10 collide box at
 * Projectile.cs 13795).
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style95_types[] = { 523 };

int tr_projectile_style95_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style95_types) / sizeof(k_style95_types[0]); i++) {
        if (k_style95_types[i] == type)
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

static tr_ck_value_t *dummy_dust(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    /* Dust.NewDust cull returns 6000; later writes still land. Dust.cs 164. */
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
    if (!arr || (arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST))
        return NULL;
    if (arr->n < 6001)
        return NULL;
    return &arr->u.seq.items[6000];
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 198-203. Zero becomes NaN. */
    float val = 1.0f / (float)sqrt((double)(v.x * v.x + v.y * v.y));
    v.x *= val;
    v.y *= val;
    return v;
}

int tr_projectile_ai_style_095_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    tr_tick_vec2_t vel;
    float mag;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 95 Kill has no sim");
    if (!tr_projectile_style95_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 95 type=%d Projectile.cs 52967",
                                (int)proj->type);
    }

    /* Projectile.cs 52967-52978. PlaySound skipped under Main.dedServ.
     * 25 NewDust calls; off-screen culls before NewDust RNG. Dummy writes
     * and the three Main.rand draws that build velocity still run. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 52970");
    }
    slot = dummy_dust(sim);
    for (n = 0; n < 25; n++) {
        if (slot && slot->kind == TR_CK_KIND_OBJECT) {
            v = ck_obj_field(slot, "noGravity");
            if (!v || v->kind != TR_CK_KIND_BOOL)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].noGravity");
            v->b = 1u;
            v = ck_obj_field(slot, "position");
            if (!v || v->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].position");
            v->u.vec2.x = (v->u.vec2.x + proj->position.x) * 0.5f;
            v->u.vec2.y = (v->u.vec2.y + proj->position.y) * 0.5f;
        }
        vel.x = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52973u);
        vel.y = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52973u);
        vel = vec_normalize(vel);
        mag = (float)tr_rng_next_range(&sim->main_rand, 1, 30, 52976u) * 0.1f;
        vel.x *= mag;
        vel.y *= mag;
        if (slot && slot->kind == TR_CK_KIND_OBJECT) {
            v = ck_obj_field(slot, "velocity");
            if (!v || v->kind != TR_CK_KIND_VEC2)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].velocity");
            v->u.vec2.x = vel.x;
            v->u.vec2.y = vel.y;
            v = ck_obj_field(slot, "alpha");
            if (!v || v->kind != TR_CK_KIND_I32)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "Main.dust[6000].alpha");
            v->u.i32 = proj->alpha;
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_095(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 95 has no sim");
    if (!tr_projectile_style95_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 95 type=%d Projectile.cs 25225",
                                (int)proj->type);
    }

    /* Projectile.cs 25226-25233. */
    if (proj->local_ai[0] > 2.0f) {
        proj->alpha -= 20;
        if (proj->alpha < 100)
            proj->alpha = 100;
    } else {
        proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 25235-25243. */
    if (proj->ai[0] > 30.0f) {
        if (proj->velocity.y > -8.0f)
            proj->velocity.y -= 0.05f;
        proj->velocity.x *= 0.98f;
    } else {
        proj->ai[0] += 1.0f;
    }

    /* Projectile.cs 25245-25254. */
    proj->rotation = proj->velocity.x * 0.1f;
    if (proj->wet) {
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.98f;
        if (proj->velocity.y > -8.0f)
            proj->velocity.y -= 0.2f;
        proj->velocity.x *= 0.94f;
    }
    return TR_TICK_OK;
}
