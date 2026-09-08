/* Exact port of Projectile.VanillaAI aiStyle 177 (IceWhipSlicer).
 * Oracle: Projectile.cs 28765-28766 dispatch and AI_177_IceWhipSlicer at
 * 32122-32244. Census ai_styles.json projectile style=177 types 917
 * (Cool Whip snowflake) and 969. Unknown types fail closed.
 *
 * Type 917 is the fixture path: nearest-NPC homing, ai[0] target slot,
 * velocity lerp in the oracle float order, rotation, Main.rand.Next(3)
 * dust, timeLeft, and Kill. Type 969 sound, lifetime, frames, and dust
 * stay fail-closed. Dust.NewDust screen-culls before its own RNG;
 * writes after a culled NewDustDirect still land on Main.dust[6000].
 * SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style177_types[] = { 917, 969 };

int tr_projectile_style177_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style177_types) / sizeof(k_style177_types[0]); i++) {
        if (k_style177_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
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

static float center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return pos_x + (float)(width / 2);
}

static float center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float math_abs_f(float v)
{
    /* System.Math.Abs(float). */
    return (v < 0.0f) ? -v : v;
}

static int vec_has_nans(float x, float y)
{
    /* Vector2.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static float vec_distance(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 712-716. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * inv;
    *oy = y * inv;
}

static tr_tick_vec2_t vec_lerp(tr_tick_vec2_t a, tr_tick_vec2_t b, float t)
{
    /* Vector2.Lerp via MathHelper.Lerp. */
    tr_tick_vec2_t o;
    o.x = a.x + (b.x - a.x) * t;
    o.y = a.y + (b.y - a.y) * t;
    return o;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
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
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &arr->u.seq.items[6000];
}

static void dust_zero_vel_if_nan(tr_ck_value_t *obj)
{
    /* Dust.NewDustDirect HasNaNs. Dust.cs 125-126. */
    tr_ck_value_t *vel;
    if (!obj)
        return;
    vel = ck_obj_field(obj, "velocity");
    if (!vel || vel->kind != TR_CK_KIND_VEC2)
        return;
    if (vel->u.vec2.x != vel->u.vec2.x || vel->u.vec2.y != vel->u.vec2.y) {
        vel->u.vec2.x = 0.0f;
        vel->u.vec2.y = 0.0f;
    }
}

static void dust_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *v;
    if (!obj)
        return;
    v = ck_obj_field(obj, name);
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return;
    v->u.vec2.x = x;
    v->u.vec2.y = y;
}

static int find_target_within_range(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                    float max_range, int check_can_hit,
                                    int32_t *out_who)
{
    float num;
    float pcx;
    float pcy;
    int32_t i;

    /* Projectile.FindTargetWithinRange. Projectile.cs 32104-32120. */
    *out_who = -1;
    if (check_can_hit) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindTargetWithinRange checkCanHit Projectile.cs 32110");
    }
    num = max_range;
    pcx = center_x(proj->position.x, proj->width);
    pcy = center_y(proj->position.y, proj->height);
    for (i = 0; i < 200; i++) {
        const tr_tick_npc_t *npc;
        float ncx;
        float ncy;
        float num2;

        if (i >= sim->npc_count || i >= TR_TICK_SIM_NPC_CAP)
            break;
        npc = &sim->npcs[i];
        if (!npc_can_be_chased(npc))
            continue;
        if (proj->local_npc_immunity[i] != 0)
            continue;
        ncx = center_x(npc->position.x, npc->width);
        ncy = center_y(npc->position.y, npc->height);
        num2 = vec_distance(pcx, pcy, ncx, ncy);
        if (!(num <= num2)) {
            num = num2;
            *out_who = i;
        }
    }
    return TR_TICK_OK;
}

static int style177_type917_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float cx;
    float cy;
    tr_tick_vec2_t vector3;
    tr_ck_value_t *dust;

    /* Projectile.cs 32236-32242. Next(3) always runs. */
    if (tr_rng_next_max(&sim->main_rand, 3, 32237u) != 0)
        return TR_TICK_OK;
    cx = center_x(proj->position.x, proj->width);
    cy = center_y(proj->position.y, proj->height);
    /* NewDustDirect(Center, 0, 0, ...). Dust.cs 122-128. */
    if (dust_on_screen(sim, cx, cy)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDust on-screen Projectile.cs 32238");
    }
    dust = dummy_dust(sim);
    dust_zero_vel_if_nan(dust);
    vector3 = next_vector2_circular(sim, 1.0f, 1.0f, 32239u);
    dust_set_vec2(dust, "position", cx + vector3.x * 10.0f, cy + vector3.y * 10.0f);
    dust_set_vec2(dust, "velocity", vector3.x, vector3.y);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_177(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int32_t num2;
    float num3;
    float amount;
    float num4;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 177 has no sim");
    if (!tr_projectile_style177_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 177 type=%d Projectile.cs 32122",
                                (int)proj->type);
    }

    /* Projectile.cs 32124. */
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 177 owner=%d Projectile.cs 32124",
                                (int)owner);
    }
    pl = &sim->players[owner];

    /* Projectile.cs 32125-32132. */
    if (proj->type == 917 && (!pl->active || pl->dead)) {
        pl->cool_whip_buff = 0;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (proj->type == 917 && pl->cool_whip_buff)
        proj->time_left = 2;

    if (proj->type == 969) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 177 type 969 Projectile.cs 32134");
    }

    /* Projectile.cs 32165-32168. */
    num2 = tr_f32_to_i32(proj->ai[0]) - 1;
    if (num2 != -1) {
        const tr_tick_npc_t *npc;
        if (num2 < 0 || num2 >= 200 || num2 >= sim->npc_count
            || num2 >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 177 target index=%d Projectile.cs 32166",
                                    (int)num2);
        }
        npc = &sim->npcs[num2];
        if (!npc_can_be_chased(npc) || proj->local_npc_immunity[num2] > 0) {
            proj->ai[0] = 0.0f;
            num2 = -1;
        }
    }

    /* Projectile.cs 32171-32181. checkCanHit is false for type 917. */
    if (num2 == -1) {
        int32_t found;

        found = -1;
        rc = find_target_within_range(sim, proj, 400.0f, 0, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found != -1) {
            num2 = found;
            proj->ai[0] = (float)(num2 + 1);
            proj->net_update = 1;
        }
    }

    /* Projectile.cs 32184-32191. Type 969 overrides stay behind the
     * type-969 fail-closed return. */
    num3 = 18.0f;
    amount = 0.1f;
    num4 = 0.0f;

    if (num2 != -1) {
        const tr_tick_npc_t *npc2;
        float num5;
        float pcx;
        float pcy;
        float ncx;
        float ncy;
        float dx;
        float dy;
        float nx;
        float ny;

        /* Projectile.cs 32193-32201. */
        if (num2 < 0 || num2 >= 200 || num2 >= sim->npc_count
            || num2 >= TR_TICK_SIM_NPC_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 177 home index=%d Projectile.cs 32194",
                                    (int)num2);
        }
        npc2 = &sim->npcs[num2];
        pcx = center_x(proj->position.x, proj->width);
        pcy = center_y(proj->position.y, proj->height);
        ncx = center_x(npc2->position.x, npc2->width);
        ncy = center_y(npc2->position.y, npc2->height);
        num5 = vec_distance(pcx, pcy, ncx, ncy);
        if (num3 > num5)
            num3 = num5;
        /* Entity.DirectionTo. Entity.cs 181. Vector2.Normalize of
         * (npc.Center - projectile.Center). */
        dx = ncx - pcx;
        dy = ncy - pcy;
        vec_normalize(dx, dy, &nx, &ny);
        if (!vec_has_nans(nx, ny) && num5 >= num4) {
            tr_tick_vec2_t want;
            want.x = nx * num3;
            want.y = ny * num3;
            proj->velocity = vec_lerp(proj->velocity, want, amount);
        }
    } else {
        /* Projectile.cs 32208-32209. Type 969 no-target lerp is behind
         * the type-969 fail-closed return. */
        proj->velocity.x *= 0.92f;
        proj->velocity.y *= 0.92f;
    }

    /* Projectile.cs 32235-32242. Type 969 rotation/frames/dust is behind
     * the type-969 fail-closed return. */
    proj->rotation += 0.020943953f + math_abs_f(proj->velocity.x) * 0.2f;
    return style177_type917_dust(sim, proj);
}
