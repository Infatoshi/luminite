/* Exact port of the inline aiStyle 132 body (Old One's Army defeat scene).
 * Oracle: Projectile.cs 28483-28583. Type 672 (spawned by the Eternia
 * Crystal loss scene, NPC.cs 31855). Unknown types fail closed. Sound,
 * scene filters and light are presentation; the dedicated server skips the
 * localAI[1] == 1 lift (Main.dedServ). Dust.NewDust screen-culls before its
 * own RNG; writes after a culled NewDust land on Main.dust[6000].
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style132_supported_type(int32_t type)
{
    return type == 672;
}

static float next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int shard_gores(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 28488-28504. */
    static const int32_t k_gore[4] = { 1027, 1028, 1029, 1030 };
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int32_t k;

    for (k = 0; k < 20; k++) {
        float num1063 = (float)k / 20.0f;
        float len = next_float(sim, 28490u) * 10.0f;
        float rot = num1063 * -3.14159265358979323846f + next_float(sim, 28490u) * 0.1f - 0.05f;
        float c = (float)cos((double)rot), sn = (float)sin((double)rot);
        float vx = len * c - 0.0f * sn, vy = len * sn + 0.0f * c;
        int32_t gt = k_gore[tr_rng_next_max(&sim->main_rand, 4, 28491u)];
        int32_t gs = 600;
        float gvx, gvy;
        int rc = tr_npc_gore_new_slot(sim, cx + vx * 3.0f, cy + vy * 3.0f, vx, vy, gt, 1.0f,
                                      &gs);

        if (rc != TR_TICK_OK)
            return rc;
        tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
        if (gvy > 0.0f) {
            gvx *= -0.5f;
            gvy *= -0.5f;
        }
        if (gvy < -5.0f)
            gvy *= 0.8f;
        gvy *= 1.1f;
        gvx *= 0.88f;
        tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
    }
    return TR_TICK_OK;
}

static int rise_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 28561-28580. */
    int32_t n = 1 + tr_f32_to_i32(0.0f - proj->velocity.y);
    int32_t k;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);

    for (k = 0; k < n; k++) {
        float num1069, x, y, lerp_from, t;
        int32_t ds = 6000;
        int rc;

        if (tr_rng_next_max(&sim->main_rand, 2, 28562u) != 0)
            continue;
        num1069 = next_float(sim, 28563u) * (0.0f - proj->velocity.y);
        x = next_float(sim, 28564u) * 0.1f - 0.05f;
        y = 0.0f;
        x += (float)sin((double)((proj->position.y + num1069) * 0.01f)
                        + 6.2831854820251465
                            * ((double)tr_rng_next_max(&sim->main_rand, 3, 28565u) / 3.0))
            * 0.5f;
        lerp_from = next_float(sim, 28566u) - 0.5f;
        t = 0.0f - proj->velocity.y;
        if (t < 0.0f)
            t = 0.0f;
        if (t > 1.0f)
            t = 1.0f;
        x = lerp_from + (x - lerp_from) * t;
        y = 0.5f - fabsf(x);
        x *= 100.0f;
        y *= 50.0f;
        y += num1069;
        rc = tr_npc_dust_new(sim, cx + x, cy + y, 0, 0, 27, 0.0f, 0.0f, 0, 25, 25, 25, 25,
                             1.1f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + x, cy + y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, next_float(sim, 28575u) * 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_132(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!tr_projectile_style132_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_132 type=%d Projectile.cs 28483",
                                (int)proj->type);
    if (proj->local_ai[1] == 0.0f) {
        if (proj->local_ai[0] == 105.0f) {
            rc = shard_gores(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->local_ai[0] == 120.0f) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] += 1.0f;
        }
    } else if (proj->local_ai[1] == 1.0f) {
        if (!sim->world.ded_serv) {
            /* Projectile.cs 28523-28526; the scene filters are presentation. */
            float num1066 = proj->local_ai[0] / 150.0f;

            if (num1066 > 1.0f)
                num1066 = 1.0f;
            proj->velocity.y = num1066 * -0.25f;
        }
        if (proj->local_ai[0] == 300.0f) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] += 1.0f;
        }
    } else if (proj->local_ai[1] == 2.0f) {
        if (sim->world.net_mode != 2 && sim->world.ignore_errors) {
            /* Filters.Scene[...] throws on the dedicated oracle (no
             * graphics); Main.ignoreErrors resets the slot. Projectile.cs
             * 28539-28541, Main.cs 15381-15386. */
            tr_projectile_construct_new(proj);
            return TR_TICK_OK;
        }
        proj->velocity.y -= 1.0f;
        if (proj->local_ai[0] == 60.0f) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] += 1.0f;
        }
    } else if (proj->local_ai[1] == 3.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[1] >= 1.0f) {
        rc = rise_dust(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->local_ai[0] += 1.0f;
    return TR_TICK_OK;
}
