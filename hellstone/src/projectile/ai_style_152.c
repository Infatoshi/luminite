/* Exact port of Projectile.VanillaAI aiStyle 152 (SuperStarBeam).
 * Oracle: Projectile.cs 28690-28691 dispatch and AI_152_SuperStarSlash at
 * 16509-16591. Kill dust at Projectile.cs 54463-54469. Census types 729,
 * 976, 977. This lane names Super Star Cannon beam (729). Types 976 and
 * 977 fail closed. Dust.NewDust screen-culls before RNG; PlaySound is
 * skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/tile_collision.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style152_types[] = { 729, 976, 977 };

int tr_projectile_style152_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style152_types) / sizeof(k_style152_types[0]); i++) {
        if (k_style152_types[i] == type)
            return 1;
    }
    return 0;
}

static float k_pi(void)
{
    /* (float)Math.PI. Projectile.cs 16511. */
    return (float)3.14159265358979323846;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy. Utils.cs 966-974. Cos/Sin of double, then float. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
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
    return tr_ck_obj_field_fast(obj, name);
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

static int dust_dummy_kill729(tr_tick_sim_t *sim)
{
    /* Projectile.cs 54466-54468. NewDustDirect then noGravity and
     * velocity.X *= 2. Culled NewDust leaves dummy contents in place. */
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
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x *= 2.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_152_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 152 Kill has no sim");
    if (proj->type == 976)
        return TR_TICK_OK; /* No 976 arm in Projectile.Kill (50708-57404). */
    if (proj->type != 729) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 152 type=%d Projectile.cs 54463",
                                (int)proj->type);
    }

    /* Projectile.cs 54463-54469. PlaySound skipped under dedServ.
     * 10 NewDustDirect calls; off-screen culls before RNG. Dummy slot:
     * noGravity, velocity.X *= 2. */
    if (dust_on_screen(sim, proj->position)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill Dust.NewDust on-screen Projectile.cs 54466");
    }
    for (i = 0; i < 10; i++) {
        rc = dust_dummy_kill729(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static float remap01c(float v, float from_min, float from_max, float to_min, float to_max)
{
    /* Utils.Remap clamped: GetLerpValue clamped (Utils.cs 198-218) then Lerp. */
    float t;

    if (from_min < from_max)
        t = v < from_min ? 0.0f : v > from_max ? 1.0f : (v - from_min) / (from_max - from_min);
    else
        t = v < from_max ? 1.0f : v > from_min ? 0.0f : (v - from_min) / (from_max - from_min);
    return to_min + (to_max - to_min) * t;
}

static tr_tick_vec2_t safe_norm_unit_y(tr_tick_vec2_t v)
{
    /* SafeNormalize(Vector2.UnitY). */
    float len = (float)sqrt((double)(v.x * v.x + v.y * v.y));

    if ((v.x == 0.0f && v.y == 0.0f) || v.x != v.x || v.y != v.y) {
        v.x = 0.0f;
        v.y = 1.0f;
        return v;
    }
    v.x *= 1.0f / len;
    v.y *= 1.0f / len;
    return v;
}

static int ai152_976(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 16509-16591, type 976 arms. flag is false (no alpha
     * clamp); sound is presentation. */
    tr_vec2_t lp;
    float from_value, from_max, num4, op, a;
    tr_tick_vec2_t n;
    int32_t ds;
    int rc;

    if (proj->sound_delay == 0)
        proj->sound_delay = -1;
    if (proj->ai[0] != 0.0f)
        proj->velocity = vec_rotated_by(proj->velocity, (double)proj->ai[0]);
    lp.x = proj->position.x;
    lp.y = proj->position.y;
    if (tr_tick_lava_collision(sim, lp, proj->width, proj->height))
        return tr_projectile_kill(sim, proj);
    if (++proj->frame_counter >= 2) {
        proj->frame_counter = 0;
        if (++proj->frame >= 7)
            proj->frame = 0;
    }
    from_value = (float)(60 - proj->time_left);
    from_max = proj->ai[1] + 20.0f;
    num4 = remap01c(from_value, proj->ai[1], from_max, 0.0f, 1.0f)
        * remap01c(from_value, proj->ai[1], proj->ai[1] + 60.0f, 1.0f, 0.0f);
    n = safe_norm_unit_y(proj->velocity);
    proj->velocity.x = n.x * (4.0f + 12.0f * (1.0f - num4));
    proj->velocity.y = n.y * (4.0f + 12.0f * (1.0f - num4));
    op = remap01c(from_value, 0.0f, 10.0f, 0.0f, 1.0f)
        * remap01c(from_value, 30.0f, 60.0f, 1.0f, 0.0f);
    a = (1.0f - op) * 255.0f; /* Opacity setter: (int)Clamp((1 - v) * 255, 0, 255). */
    proj->alpha = (int32_t)(a < 0.0f ? 0.0f : a > 255.0f ? 255.0f : a);
    if (tr_rng_next_max(&sim->main_rand, 3, 16555u) == 0) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             40, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.5f,
                                      proj->velocity.y * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[1] == 0.0f) {
        int i;

        proj->local_ai[1] = 1.0f;
        for (i = 0; i < 10; i++) {
            tr_tick_vec2_t v;
            float k;

            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 40, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0.7f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            v = vec_rotated_by(safe_norm_unit_y(proj->velocity),
                               (double)((float)tr_rng_next_double(&sim->main_rand, 16566u)
                                        * (k_pi() * 2.0f) * 0.25f));
            k = (float)tr_rng_next_double(&sim->main_rand, 16566u) * 3.0f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", v.x * k, v.y * k);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x) + 0.0f;
    proj->tile_collide = 0;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_152(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float num;
    int32_t num3;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 152 has no sim");
    if (!tr_projectile_style152_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 152 type=%d Projectile.cs 16509",
                                (int)proj->type);
    }
    if (proj->type == 976)
        return ai152_976(sim, proj);
    if (proj->type == 977) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_152 type 977 Projectile.cs 16524");
    }

    /* Projectile.cs 16511. Type 729 keeps PI/2. */
    num = k_pi() / 2.0f;

    /* Projectile.cs 16516-16521. flag is true for type 729. */
    proj->alpha -= 10;
    if (proj->alpha < 100)
        proj->alpha = 100;

    /* Projectile.cs 16523-16534. Type 729 takes the else arm. PlaySound
     * skipped under Main.dedServ. */
    if (proj->sound_delay == 0)
        proj->sound_delay = 20 + tr_rng_next_max(&sim->main_rand, 40, 16532u);

    /* Projectile.cs 16537-16545. Type 729 rotates by ai[0] / (10*MaxUpdates). */
    if (proj->ai[0] != 0.0f) {
        num3 = 10 * (proj->extra_updates + 1);
        proj->velocity = vec_rotated_by(proj->velocity,
                                        (double)(proj->ai[0] / (float)num3));
    }

    /* Projectile.cs 16589-16590. */
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        + num;
    proj->tile_collide = 0;
    return TR_TICK_OK;
}
