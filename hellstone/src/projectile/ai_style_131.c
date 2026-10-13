/* Exact port of Projectile.AI_131_FlameBurstShot (ProjAIStyleID.DD2FlameBurst).
 * Oracle: Projectile.cs 28480-28482 dispatch, body 49277-49313.
 * Kill explosion at Projectile.cs 51541-51623.
 *
 * Supported types: Flameburst T1/T2/T3 shot 664, 666, 668. Unknown types
 * fail closed. Dust.NewDust is real.
 * SoundEngine is skipped under Main.dedServ. Gore.NewGore runs at
 * netMode 0 (Gore.cs 1094).
 */

#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style131_types[] = { 664, 666, 668 };

int tr_projectile_style131_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style131_types) / sizeof(k_style131_types[0]); i++) {
        if (k_style131_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_tick_vec2_t vec2(float x, float y)
{
    tr_tick_vec2_t v;
    v.x = x;
    v.y = y;
    return v;
}

static tr_tick_vec2_t proj_center(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 118. width/2 is integer division. */
    return vec2(proj->position.x + (float)(proj->width / 2),
                proj->position.y + (float)(proj->height / 2));
}

static float pi_f(void)
{
    return (float)3.14159265358979323846;
}

static double kill_pi(void)
{
    /* Projectile.cs 51570 literal 3.1415927410125732 ((double)(float)PI). */
    return 3.1415927410125732;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t p, double radians)
{
    /* Utils.RotatedBy with default center. Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;

    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = 0.0f + (p.x * c - p.y * s); /* center (0, 0) + ...: -0 becomes +0 */
    r.y = 0.0f + (p.x * s + p.y * c);
    return r;
}

static tr_tick_vec2_t vec_rotated_by_random(tr_tick_sim_t *sim, tr_tick_vec2_t p,
                                            double max_rad, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    return tr_rotated_by_random(sim, p.x, p.y, max_rad, site);
}

static int32_t math_sign_f(float v)
{
    /* System.Math.Sign(float). Zero stays 0. */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static float to_rotation(tr_tick_vec2_t v)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)v.y, (double)v.x);
}

static int dummy_fail(tr_tick_sim_t *sim, const char *what, uint32_t site)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                            "Main.dust[6000].%s Projectile.cs %u", what,
                            (unsigned)site);
}

static int style131_ai_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    float vy;
    int rc;
    int32_t r;

    /* Projectile.cs 49301-49309. Next(1) is always 0 but still draws. */
    r = tr_rng_next_max(&sim->main_rand, 2, 49301u);
    if (r == 0)
        return TR_TICK_OK;
    {
        int32_t ds = 6000;
        float vx = 0.0f;
        float fade = 0.0f;

        vy = 0.0f;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 6, proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                             100, 0, 0, 0, 0, 2.0f, &ds);
        /* NewDustDirect zeroes NaN velocity. Dust.cs 125-126. */
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK && (vx != vx || vy != vy))
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 1, 49305u) == 0) {
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx,
                                          vy + (float)math_sign_f(vy) * 1.2f);
            slot = tr_npc_dust_obj(sim, ds);
            if (rc == TR_TICK_OK && slot) {
                tr_ck_value_t *f = ck_obj_field(slot, "fadeIn");

                if (!f || f->kind != TR_CK_KIND_F32)
                    return dummy_fail(sim, "fadeIn", 49307u);
                fade = f->u.f32 + 0.5f;
                f->u.f32 = fade;
                /* The tree pool is still the live copy; mirror the slot into
                 * sim->dust[] for the typed readers landing later. */
                rc = tr_world_dust_typed_sync_slot(sim, ds);
            }
        }
        return rc;
    }
}

int tr_projectile_ai_style_131(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    int32_t num;
    int32_t i;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 131 has no sim");
    if (!tr_projectile_style131_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 131 type=%d Projectile.cs 49279",
                                (int)proj->type);
    }

    /* Projectile.cs 49279-49280. Types 664/666/668 only. */

    /* Projectile.cs 49282-49285. PlayTrackedSound skipped under dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    /* Projectile.cs 49287-49291. */
    if (proj->alpha > 0) {
        proj->alpha -= 25;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }

    /* Projectile.cs 49293-49310. */
    num = 1;
    if (proj->type == 666)
        num = 2;
    if (proj->type == 668)
        num = 3;
    for (i = 0; i < num; i++) {
        rc = style131_ai_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 49312. */
    proj->rotation = to_rotation(proj->velocity) + pi_f() / 2.0f;
    return TR_TICK_OK;
}

static int k131_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t type,
                     int32_t alpha, float scale, tr_tick_vec2_t unit, int rotate_by_vel,
                     int with_mag, float div, uint32_t site, int32_t *ds)
{
    /* Dust.NewDust(position, width, height, ...) then position = Center +
     * unit.RotatedByRandom(PI)[.RotatedBy(velocity.ToRotation())]
     * [* NextDouble] * width / div. Projectile.cs 51568-51608. */
    tr_tick_vec2_t dir, c;
    float m = 1.0f;
    int rc;

    *ds = 6000;
    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale, ds);
    if (rc != TR_TICK_OK)
        return rc;
    dir = vec_rotated_by_random(sim, unit, kill_pi(), site);
    if (rotate_by_vel)
        dir = vec_rotated_by(dir, (double)to_rotation(proj->velocity));
    if (with_mag) {
        m = (float)tr_rng_next_double(&sim->main_rand, site);
        dir.x *= m;
        dir.y *= m;
    }
    c = proj_center(proj);
    /* FNA Vector2 / float multiplies by the reciprocal. */
    return tr_npc_dust_set_vec2(sim, *ds, "position",
                                c.x + dir.x * (float)proj->width * (1.0f / div),
                                c.y + dir.y * (float)proj->width * (1.0f / div));
}

int tr_projectile_ai_style_131_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int32_t ds;
    int32_t num103 = 6;
    int32_t num95;
    int32_t num96;
    int32_t num97;
    int32_t num98;
    int32_t num99;
    int32_t num100;
    float num101;
    int32_t i;
    int rc;
    float vy;
    int t3;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 131 Kill has no sim");
    if (!tr_projectile_style131_supported_type(proj->type) && proj->type != 706) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 131 type=%d Projectile.cs 51541",
                                (int)proj->type);
    }

    /* Projectile.cs 51541-51623. PlaySound skipped under dedServ.
     * Resize and Damage run in tr_projectile_kill before this. */
    num95 = 4;
    num96 = 20;
    num97 = 10;
    num98 = 20;
    num99 = 20;
    num100 = 4;
    num101 = 1.5f;
    t3 = 0;
    if (proj->owner >= 0 && proj->owner < TR_TICK_SIM_PLAYER_CAP
        && sim->players[proj->owner].set_apprentice_t3)
        t3 = 1;
    if (t3) {
        num95 += 4;
        num99 += 10;
        num96 += 20;
        num98 += 30;
        num97 /= 2;
        num100 += 4;
        num101 += 0.5f;
        num103 = 270;
    }

    for (i = 0; i < num95; i++) {
        rc = k131_dust(sim, proj, 31, 100, 1.5f, vec2(0.0f, 1.0f), 0, 1, 2.0f, 51569u, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num96; i++) {
        float vx = 0.0f;

        rc = k131_dust(sim, proj, 6, 200, 2.5f, vec2(0.0f, 1.0f), 0, 1, 10.0f, 51574u, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 16.0f, 16.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK && vy > -2.0f)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, -0.4f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num98; i++) {
        rc = k131_dust(sim, proj, num103, 100, 1.5f, vec2(0.0f, 1.0f), 0, 1, 2.0f, 51586u,
                       &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", num101);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num97; i++) {
        rc = k131_dust(sim, proj, 6, 0, 2.7f, vec2(1.0f, 0.0f), 1, 0, 2.0f, 51595u, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num99; i++) {
        rc = k131_dust(sim, proj, 31, 0, 1.5f, vec2(1.0f, 0.0f), 1, 0, 2.0f, 51603u, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < num100; i++) {
        /* Projectile.cs 51610-51622. */
        int32_t wx = tr_rng_next_max(&sim->main_rand, 100, 51611u);
        int32_t hy = tr_rng_next_max(&sim->main_rand, 100, 51611u);
        int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 51611u);
        int32_t gs = 600;
        tr_tick_vec2_t dir, pos;
        float mag, gvx = 0.0f, gvy = 0.0f;

        rc = tr_npc_gore_new_slot(sim,
                                  proj->position.x + (float)(proj->width * wx) / 100.0f - 10.0f,
                                  proj->position.y + (float)(proj->height * hy) / 100.0f - 10.0f,
                                  0.0f, 0.0f, gt, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        dir = vec_rotated_by_random(sim, vec2(0.0f, 1.0f), kill_pi(), 51612u);
        mag = (float)tr_rng_next_double(&sim->main_rand, 51612u);
        pos = proj_center(proj);
        pos.x += dir.x * mag * (float)proj->width / 2.0f;
        pos.y += dir.y * mag * (float)proj->width / 2.0f;
        pos.x -= 16.0f;
        pos.y -= 16.0f;
        if (tr_rng_next_max(&sim->main_rand, 2, 51615u) == 0)
            pos.y -= 30.0f;
        rc = tr_npc_gore_set_vec2(sim, gs, "position", pos.x, pos.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
        if (rc != TR_TICK_OK)
            return rc;
        gvx *= 0.3f;
        gvy *= 0.3f;
        gvx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 51620u) * 0.05f;
        gvy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 51621u) * 0.05f;
        rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
