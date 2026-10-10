/* Exact port of Projectile.VanillaAI aiStyle 27 (ProjAIStyleID.Beam).
 * Oracle: Projectile.cs 19444-19549 inline body. Census ai_styles.json
 * projectile style=27. Kill visuals at Projectile.cs 56910-56996.
 *
 * Supported types: 114, 115, 116, 132, 156, 157, 173. Unknown types fail
 * closed. Dust.NewDust screen-culls before RNG; PlaySound and ProjLight
 * are skipped under Main.dedServ / presentation. Type 173 draws
 * Main.rand.Next(3) before each culled NewDust.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style27_types[] = { 114, 115, 116, 132, 156, 157, 173 };

int tr_projectile_style27_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style27_types) / sizeof(k_style27_types[0]); i++) {
        if (k_style27_types[i] == type)
            return 1;
    }
    return 0;
}

static int nd(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
              float sx, float sy, int32_t alpha, float scale, int32_t *ds)
{
    *ds = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, 0, 0, 0, 0, scale, ds);
}

static int style27_dust_115_spawn(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num220;
    int rc;

    /* Projectile.cs 19452-19464. */
    proj->local_ai[1] = 5.0f;
    for (num220 = 5; num220 < 25; num220++) {
        float num221 = proj->velocity.x * (30.0f / (float)num220);
        float num222 = proj->velocity.y * (30.0f / (float)num220);
        int32_t ds;

        num221 *= 80.0f;
        num222 *= 80.0f;
        rc = nd(sim, proj->position.x - num221, proj->position.y - num222, 8, 8, 27,
                proj->old_velocity.x, proj->old_velocity.y, 100, 0.9f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -(proj->velocity.x * 5.0f),
                                          -(proj->velocity.y * 5.0f));
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style27_dust_173_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t pick, ds;
    int rc;

    /* Projectile.cs 19467-19483. */
    pick = tr_rng_next_max(&sim->main_rand, 3, 19469u);
    rc = nd(sim, proj->position.x - proj->velocity.x * 4.0f + 2.0f,
            proj->position.y + 2.0f - proj->velocity.y * 4.0f, 8, 8,
            pick == 0 ? 15 : pick == 1 ? 57 : 58, 0.0f, 0.0f, 100, 1.25f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
    return rc;
}

static int style27_dust_132_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t ds;
    int rc;
    float x = proj->position.x - proj->velocity.x * 4.0f + 2.0f;
    float y = proj->position.y + 2.0f - proj->velocity.y * 4.0f;

    /* Projectile.cs 19486-19494. */
    rc = nd(sim, x, y, 8, 8, 107, proj->old_velocity.x, proj->old_velocity.y, 100, 1.25f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, -0.25f, -0.25f);
    if (rc != TR_TICK_OK)
        return rc;
    rc = nd(sim, x, y, 8, 8, 107, proj->old_velocity.x, proj->old_velocity.y, 100, 1.25f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, -0.25f, -0.25f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_add_position(sim, ds, -(proj->velocity.x * 0.5f),
                                      -(proj->velocity.y * 0.5f));
    return rc;
}

static int style27_dust_cruise(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t ds;
    int rc;

    /* Projectile.cs 19501-19511. */
    if (proj->type == 114 || proj->type == 115) {
        rc = nd(sim, proj->position.x, proj->position.y + 4.0f, 8, 8, 27, proj->old_velocity.x,
                proj->old_velocity.y, 100, 0.6f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, -0.25f, -0.25f);
        return rc;
    }
    if (proj->type == 116) {
        rc = nd(sim, proj->position.x - proj->velocity.x * 5.0f + 2.0f,
                proj->position.y + 2.0f - proj->velocity.y * 5.0f, 8, 8, 64,
                proj->old_velocity.x, proj->old_velocity.y, 100, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, -0.25f, -0.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        return rc;
    }
    return TR_TICK_OK;
}

static int style27_kill_pair(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int use_old_pos,
                             int32_t dtype, int32_t alpha, float s1, int ng1, float m1, float s2,
                             int ng2, float m2)
{
    /* Projectile.cs 56912-56985: for 4..30 two NewDust at pos - oldVel * 30 / n. */
    int32_t n;
    int rc;

    for (n = 4; n < 31; n++) {
        float ox = proj->old_velocity.x * (30.0f / (float)n);
        float oy = proj->old_velocity.y * (30.0f / (float)n);
        float px = (use_old_pos ? proj->old_position.x : proj->position.x) - ox;
        float py = (use_old_pos ? proj->old_position.y : proj->position.y) - oy;
        int32_t ds;

        rc = nd(sim, px, py, 8, 8, dtype, proj->old_velocity.x, proj->old_velocity.y, alpha, s1,
                &ds);
        if (rc == TR_TICK_OK && ng1)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK && m1 != 1.0f)
            rc = tr_npc_dust_scale_velocity(sim, ds, m1, m1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = nd(sim, px, py, 8, 8, dtype, proj->old_velocity.x, proj->old_velocity.y, alpha, s2,
                &ds);
        if (rc == TR_TICK_OK && ng2)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK && m2 != 1.0f)
            rc = tr_npc_dust_scale_velocity(sim, ds, m2, m2);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_027_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int rc;
    int32_t n;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 27 Kill has no sim");
    if (!tr_projectile_style27_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 27 type=%d Projectile.cs 56910",
                                (int)proj->type);
    }

    /* Projectile.cs 56910-56996. PlaySound skipped under dedServ. */
    if (proj->type == 114 || proj->type == 115)
        return style27_kill_pair(sim, proj, 0, 27, 100, 1.4f, 1, 0.5f, 0.9f, 0, 0.5f);
    if (proj->type == 116)
        return style27_kill_pair(sim, proj, 0, 64, 100, 1.8f, 1, 1.0f, 1.4f, 1, 1.0f);
    if (proj->type == 132)
        return style27_kill_pair(sim, proj, 1, 107, 100, 1.8f, 1, 0.5f, 1.4f, 0, 0.05f);
    if (proj->type == 156)
        return style27_kill_pair(sim, proj, 1, 73, 255, 1.8f, 1, 0.5f, 1.4f, 1, 0.05f);
    if (proj->type == 173) {
        for (n = 4; n < 24; n++) {
            float ox = proj->old_velocity.x * (30.0f / (float)n);
            float oy = proj->old_velocity.y * (30.0f / (float)n);
            int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 56941u);
            int32_t ds;

            rc = nd(sim, proj->position.x - ox, proj->position.y - oy, 8, 8,
                    pick == 0 ? 15 : pick == 1 ? 57 : 58, proj->old_velocity.x * 0.2f,
                    proj->old_velocity.y * 0.2f, 100, 1.8f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 157) {
        for (n = 4; n < 31; n++) {
            int32_t ds;

            rc = nd(sim, proj->position.x, proj->position.y, proj->width, proj->height, 107,
                    proj->old_velocity.x, proj->old_velocity.y, 100, 1.8f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Kill aiStyle 27 type=%d Projectile.cs 56910",
                            (int)proj->type);
}

int tr_projectile_ai_style_027(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 27 has no sim");
    if (!tr_projectile_style27_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 27 type=%d Projectile.cs 19446",
                                (int)proj->type);
    }

    /* Projectile.cs 19446-19450. */
    if (proj->type == 115) {
        proj->ai[0] += 1.0f;
        if (proj->ai[0] < 30.0f) {
            proj->velocity.x *= 1.125f;
            proj->velocity.y *= 1.125f;
        }
    }

    /* Projectile.cs 19452-19464. */
    if (proj->type == 115 && proj->local_ai[1] < 5.0f) {
        rc = style27_dust_115_spawn(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19467-19483. */
    if (proj->local_ai[1] > 7.0f && proj->type == 173) {
        rc = style27_dust_173_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19486-19494. */
    if (proj->local_ai[1] > 7.0f && proj->type == 132) {
        rc = style27_dust_132_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 19497-19528. */
    if (proj->local_ai[1] < 15.0f) {
        proj->local_ai[1] += 1.0f;
    } else {
        rc = style27_dust_cruise(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        if (proj->local_ai[0] == 0.0f) {
            proj->scale -= 0.02f;
            proj->alpha += 30;
            if (proj->alpha >= 250) {
                proj->alpha = 255;
                proj->local_ai[0] = 1.0f;
            }
        } else if (proj->local_ai[0] == 1.0f) {
            proj->scale += 0.02f;
            proj->alpha -= 30;
            if (proj->alpha <= 0) {
                proj->alpha = 0;
                proj->local_ai[0] = 0.0f;
            }
        }
    }

    /* Projectile.cs 19531-19537. PlaySound skipped under dedServ. */
    if (proj->ai[1] == 0.0f)
        proj->ai[1] = 1.0f;

    /* Projectile.cs 19539-19545. */
    if (proj->type == 157) {
        proj->rotation += (float)proj->direction * 0.4f;
        proj->sprite_direction = proj->direction;
    } else {
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 0.785f;
    }

    /* Projectile.cs 19547-19548. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}
