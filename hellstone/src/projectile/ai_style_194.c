/* Exact port of Projectile.VanillaAI aiStyle 194 (HorsemanPumpkin).
 * Oracle: Projectile.cs 28816-28818 dispatch and AI_194_HorsemanPumpkin at
 * 29145-29181. Census ai_styles.json projectile style=194 type 1001.
 * Unknown types fail closed. Dust.NewDust screen-culls before RNG; the
 * Next(3) draw always runs. NewDustDirect dummy writes still land on
 * Main.dust[6000]. Sound and Lighting are absent from this body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style194_types[] = { 1001 };

int tr_projectile_style194_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style194_types) / sizeof(k_style194_types[0]); i++) {
        if (k_style194_types[i] == type)
            return 1;
    }
    return 0;
}

static float math_clamp(float v, float lo, float hi)
{
    /* Utils.Clamp. Utils.cs 116-124. CompareTo max then min. */
    if (v > hi)
        return hi;
    if (v < lo)
        return lo;
    return v;
}

static int math_sign(float x)
{
    /* (float)Math.Sign. Sign(0) is 0. */
    if (x > 0.0f)
        return 1;
    if (x < 0.0f)
        return -1;
    return 0;
}

static float get_opacity(const tr_tick_projectile_t *proj)
{
    /* Projectile.Opacity getter. Projectile.cs 456-458. */
    return 1.0f - (float)proj->alpha / 255.0f;
}

static void set_opacity(tr_tick_projectile_t *proj, float value)
{
    /* Projectile.Opacity setter. Projectile.cs 455-461. */
    float a = (1.0f - value) * 255.0f;
    a = math_clamp(a, 0.0f, 255.0f);
    proj->alpha = tr_f32_to_i32(a);
}

static tr_tick_vec2_t entity_center(const tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center getter. Entity.cs 79. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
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

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    /* Culled NewDust returns 6000; later field writes still land. Dust.cs 164. */
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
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
    if (!arr)
        return TR_TICK_OK;
    if ((arr->kind != TR_CK_KIND_ARRAY && arr->kind != TR_CK_KIND_LIST)
        || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static void dust_direct_fix_nan(tr_ck_value_t *slot)
{
    /* Dust.NewDustDirect Dust.cs 125-126. */
    tr_ck_value_t *vel;
    if (!slot)
        return;
    vel = ck_obj_field(slot, "velocity");
    if (vel && vel->kind == TR_CK_KIND_VEC2) {
        if (vel->u.vec2.x != vel->u.vec2.x || vel->u.vec2.y != vel->u.vec2.y) {
            vel->u.vec2.x = 0.0f;
            vel->u.vec2.y = 0.0f;
        }
    }
}

static int dust_set_bool(tr_ck_value_t *slot, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int style194_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    int rc;

    /* Projectile.cs 29173-29180. Next(3) always. NewDust type 6 is culled
     * off-screen before its own RNG; dummy writes still run. */
    if (tr_rng_next_max(&sim->main_rand, 3, 29173u) == 0)
        return TR_TICK_OK;
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 29175");
    }
    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    dust_direct_fix_nan(slot);
    if (dust_set_f32(slot, "scale", 0.6f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].scale Projectile.cs 29176");
    if (dust_set_f32(slot, "fadeIn", 1.1f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].fadeIn Projectile.cs 29177");
    if (dust_set_bool(slot, "noGravity", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noGravity Projectile.cs 29178");
    if (dust_set_bool(slot, "noLight", 1) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].noLight Projectile.cs 29179");
    return TR_TICK_OK;
}

int tr_projectile_ai_style_194(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num;
    tr_tick_vec2_t self;
    tr_tick_vec2_t center;
    tr_tick_vec2_t vector;
    int32_t num2;
    float num3;
    float num4;
    float num5;
    float num6;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 194 has no sim");
    if (!tr_projectile_style194_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_194 type=%d Projectile.cs 29145",
                                (int)proj->type);
    }

    /* Projectile.cs 29147-29153. ai[0] is a player index. */
    num = tr_f32_to_i32(proj->ai[0]);
    self = entity_center(proj->position, proj->width, proj->height);
    center = self;
    if (num >= 0 && num < TR_TICK_SIM_PLAYER_CAP) {
        tr_tick_player_t *pl = &sim->players[num];
        if (pl->active && !pl->dead)
            center = entity_center(pl->position, pl->width, pl->height);
    }

    /* Projectile.cs 29155-29166. Y accel is skipped while |dy| < 30. */
    vector.x = center.x - self.x;
    vector.y = center.y - self.y;
    num2 = 30;
    num3 = 4.0f;
    num4 = 5.0f;
    num5 = 0.4f;
    num6 = 0.4f;
    if (!(vector.y < (float)num2) || !(vector.y > (float)(-num2))) {
        float num7 = (float)math_sign(vector.y) * num6;
        proj->velocity.y = math_clamp(proj->velocity.y + num7, 0.0f - num4, num4);
    }
    proj->velocity.x = math_clamp(proj->velocity.x + (float)math_sign(vector.x) * num5,
                                  0.0f - num3, num3);

    /* Projectile.cs 29167-29172. ToRotation then spriteDirection. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x);
    proj->sprite_direction = (proj->velocity.x < 0.0f) ? -1 : 1;
    if (proj->time_left < 6)
        set_opacity(proj, get_opacity(proj) - 0.1f);
    else
        set_opacity(proj, get_opacity(proj) + 1.0f / 30.0f);

    return style194_dust(sim, proj);
}
