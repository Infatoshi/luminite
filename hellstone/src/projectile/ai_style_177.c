/* Exact port of Projectile.VanillaAI aiStyle 177 (IceWhipSlicer).
 * Oracle: Projectile.cs 28765-28766 dispatch and AI_177_IceWhipSlicer at
 * 32122-32244. Census ai_styles.json projectile style=177 types 917
 * (Cool Whip snowflake) and 969. Unknown types fail closed.
 *
 * Type 917 is the fixture path: nearest-NPC homing, ai[0] target slot,
 * velocity lerp in the oracle float order, rotation, Main.rand.Next(3)
 * dust, timeLeft, and Kill. Type 969 adds the lifetime cap, the CanHitLine
 * target search, the no-target lerp, frames and dust. Dust.NewDust is real.
 * SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/tables/proj_sets.h"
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
    return tr_ck_obj_field_fast(obj, name);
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
    tr_collision_query_t cq;

    *out_who = -1;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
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
        if (check_can_hit
            && !tr_collision_can_hit_line(&cq, proj->position.x, proj->position.y, proj->width,
                                          proj->height, npc->position.x, npc->position.y,
                                          npc->width, npc->height))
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

static int style177_type969_head(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 32134-32163. PlayTrackedSound returns SlotId.Invalid
     * under Main.dedServ and GetActiveSound(Invalid) is null, so localAI[1]
     * is SlotId.Invalid.ToFloat() on both paths. Kill() does not return. */
    int32_t self = (int32_t)(proj - sim->projectiles);
    int32_t i;
    float num = 555.0f;

    if (proj->sound_delay == 0) {
        proj->sound_delay = -1;
        proj->local_ai[1] = slot_id_invalid_float();
    }
    proj->local_ai[1] = slot_id_invalid_float();
    proj->ai[1] += 1.0f;
    if (proj->ai[1] > 560.0f)
        proj->alpha = (int32_t)(0.0f + (250.0f - 0.0f) * ((proj->ai[1] - 560.0f) / 10.0f));
    if (proj->ai[1] >= 570.0f) {
        int rc = tr_projectile_kill(sim, proj);

        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 1000 && i < sim->projectile_count; i++) {
        tr_tick_projectile_t *o = &sim->projectiles[i];

        if (i != self && o->active && o->owner == proj->owner && o->type == proj->type
            && proj->time_left > o->time_left && o->ai[1] < num) {
            o->ai[1] = num;
            o->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int style177_type969_tail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 32213-32233. */
    int32_t j;
    int rc;

    proj->rotation = proj->velocity.x * 0.0125f;
    if (++proj->frame_counter > 4) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame >= tr_proj_sets_main_proj_frames(proj->type))
            proj->frame = 0;
    }
    if (proj->time_left % 3 == 0) {
        int32_t ds = 6000;
        tr_tick_vec2_t c;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 16, proj->velocity.x, proj->velocity.y, 120, 0, 0, 0,
                             0, 0.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f);
        if (rc != TR_TICK_OK)
            return rc;
        c = next_vector2_circular(sim, 2.0f, 2.0f, 32228u);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", c.x + 0.0f + proj->velocity.x * 0.75f,
                                  c.y + -2.0f + proj->velocity.y * 0.75f);
        if (rc != TR_TICK_OK)
            return rc;
        for (j = 0; j < 2; j++) {
            float px, py;

            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 16, proj->velocity.x, proj->velocity.y, 60, 0, 0,
                                 0, 0, 0.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dust_zero_vel_if_nan(tr_npc_dust_obj(sim, ds));
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, ds);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f);
            if (rc != TR_TICK_OK)
                return rc;
            c = next_vector2_circular(sim, 2.0f, 2.0f, 32231u);
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      c.x * 0.2f + 0.0f + proj->velocity.x * 1.5f,
                                      c.y * 0.2f + -0.4f + proj->velocity.y * 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px - proj->velocity.x * 3.0f,
                                          py - proj->velocity.y * 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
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
    int32_t ds;

    /* Projectile.cs 32236-32242. Next(3) always runs. */
    if (tr_rng_next_max(&sim->main_rand, 3, 32237u) != 0)
        return TR_TICK_OK;
    cx = center_x(proj->position.x, proj->width);
    cy = center_y(proj->position.y, proj->height);
    /* NewDustDirect(Center, 0, 0, ...). Dust.cs 122-128. */
    {
        int rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 43, proj->velocity.x, proj->velocity.y, 254,
                                 255, 255, 255, 255, 0.5f, &ds);

        if (rc != TR_TICK_OK)
            return rc;
        dust = tr_npc_dust_obj(sim, ds);
    }
    dust_zero_vel_if_nan(dust);
    vector3 = next_vector2_circular(sim, 1.0f, 1.0f, 32239u);
    dust_set_vec2(dust, "position", cx + vector3.x * 10.0f, cy + vector3.y * 10.0f);
    dust_set_vec2(dust, "velocity", vector3.x, vector3.y);
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, ds);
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
        rc = style177_type969_head(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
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
        rc = find_target_within_range(sim, proj, 400.0f, proj->type == 969, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found != -1) {
            num2 = found;
            proj->ai[0] = (float)(num2 + 1);
            proj->net_update = 1;
        }
    }

    /* Projectile.cs 32184-32191. */
    num3 = 18.0f;
    amount = 0.1f;
    num4 = 0.0f;
    if (proj->type == 969) {
        num3 = 8.0f;
        amount = 0.075f;
        num4 = 25.0f;
    }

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
    } else if (proj->type == 969) {
        /* Projectile.cs 32203-32206: DirectionTo(Center + velocity). */
        float pcx = center_x(proj->position.x, proj->width);
        float pcy = center_y(proj->position.y, proj->height);
        float nx, ny;

        vec_normalize((pcx + proj->velocity.x) - pcx, (pcy + proj->velocity.y) - pcy, &nx, &ny);
        if (!vec_has_nans(nx, ny)) {
            tr_tick_vec2_t want;

            want.x = nx * num3;
            want.y = ny * num3;
            proj->velocity = vec_lerp(proj->velocity, want, amount);
        }
    } else {
        /* Projectile.cs 32208-32209. */
        proj->velocity.x *= 0.92f;
        proj->velocity.y *= 0.92f;
    }

    if (proj->type == 969)
        return style177_type969_tail(sim, proj);
    /* Projectile.cs 32235-32242. */
    proj->rotation += 0.020943953f + math_abs_f(proj->velocity.x) * 0.2f;
    return style177_type917_dust(sim, proj);
}
