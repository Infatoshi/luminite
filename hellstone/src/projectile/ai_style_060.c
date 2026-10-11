/* Exact port of Projectile.VanillaAI aiStyle 60 (Water Gun 358, Slime Gun
 * 406). Oracle: Projectile.cs 22093-22227; Kill visuals 53675-53745.
 * NewProjectile rolls ai[1] (Projectile.cs 9212-9217). Players other than
 * the owner do not exist in single player, so the player buff loop is a
 * no-op. Dust.NewDust is real.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

int tr_projectile_style60_supported_type(int32_t type)
{
    return type == 358 || type == 406;
}

static int alpha_rolls(tr_tick_sim_t *sim, int32_t ds, int32_t alpha, uint32_t site)
{
    /* Three independent Next(2) == 0 rolls, each alpha += 25. */
    int32_t k, a = alpha;

    for (k = 0; k < 3; k++)
        if (tr_rng_next_max(&sim->main_rand, 2, site) == 0)
            a += 25;
    if (a == alpha)
        return TR_TICK_OK;
    return tr_npc_dust_set_i32(sim, ds, "alpha", a);
}

static int trail_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int is406 = proj->type == 406;
    int32_t dtype = is406 ? 4 : 211, alpha = is406 ? 175 : 75;
    uint8_t cr = 0, cg = is406 ? 80 : 0, cb = is406 ? 255 : 0, ca = is406 ? 100 : 0;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int32_t k;
    int rc;

    for (k = 0; k < 6; k++) {
        int32_t ds = 6000;
        float ox, oy;

        if (is406) {
            /* velocity * num524 / 6f (Projectile.cs 22185). */
            ox = proj->velocity.x * (float)k / 6.0f;
            oy = proj->velocity.y * (float)k / 6.0f;
        } else {
            /* velocity.X / 6f * num516 (Projectile.cs 22135). */
            ox = proj->velocity.x / 6.0f * (float)k;
            oy = proj->velocity.y / 6.0f * (float)k;
        }
        rc = tr_npc_dust_new(sim, proj->position.x + 6.0f, proj->position.y + 6.0f,
                             proj->width - 12, proj->height - 12, dtype, 0.0f, 0.0f, alpha, cr,
                             cg, cb, ca, 1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = alpha_rolls(sim, ds, alpha, is406 ? 22188u : 22140u);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                          proj->velocity.y * 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - ox, cy - oy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 4, is406 ? 22216u : 22166u) == 0) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x + 6.0f, proj->position.y + 6.0f,
                             proj->width - 12, proj->height - 12, dtype, 0.0f, 0.0f, alpha, cr,
                             cg, cb, ca, is406 ? 1.2f : 0.65f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.5f,
                                          proj->velocity.y * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_060(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 60 has no sim");
    if (!tr_projectile_style60_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 60 type=%d Projectile.cs 22093",
                                (int)proj->type);
    /* Projectile.cs 22094-22099. Kill() does not return. */
    proj->scale -= 0.015f;
    if (proj->scale <= 0.0f) {
        proj->velocity.x *= 5.0f;
        proj->velocity.y *= 5.0f;
        proj->old_velocity = proj->velocity;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!(proj->ai[0] > 3.0f)) {
        proj->ai[0] += 1.0f;
        return TR_TICK_OK;
    }
    if (proj->owner == sim->world.my_player) {
        /* Projectile.cs 22106-22127. */
        int32_t buff = proj->type == 406 ? 137 : 103, n;
        int32_t rx = (int32_t)proj->position.x, ry = (int32_t)proj->position.y;

        for (n = 0; n < 200 && n < sim->npc_count; n++) {
            tr_tick_npc_t *npc = &sim->npcs[n];
            int32_t nx, ny;

            if (!npc->active || npc->dont_take_damage || npc->life_max <= 1)
                continue;
            nx = (int32_t)npc->position.x;
            ny = (int32_t)npc->position.y;
            if (rx < nx + npc->width && nx < rx + proj->width && ry < ny + npc->height
                && ny < ry + proj->height) {
                rc = tr_npc_add_buff(sim, npc, buff, 1500, 0);
                if (rc == TR_TICK_OK)
                    rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    proj->ai[0] += proj->ai[1];
    if (proj->ai[0] > 30.0f)
        proj->velocity.y += 0.1f;
    return trail_dust(sim, proj);
}

/* Kill visuals. Projectile.cs 53675-53745. */
int tr_projectile_style60_kill_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int is406 = proj->type == 406;
    int32_t dtype = is406 ? 4 : 211, alpha = is406 ? 175 : 75, n = is406 ? 40 : 100, k;
    uint8_t cg = is406 ? 80 : 0, cb = is406 ? 255 : 0, ca = is406 ? 100 : 0;
    float cx, cy;
    int rc;

    proj->velocity.x = proj->old_velocity.x * 0.2f;
    proj->velocity.y = proj->old_velocity.y * 0.2f;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    for (k = 0; k < n; k++) {
        int32_t ds = 6000;
        float m;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, dtype, 0.0f, 0.0f, alpha, 0, cg, cb, ca,
                             is406 ? 1.6f : 1.2f, &ds);
        if (rc == TR_TICK_OK)
            rc = alpha_rolls(sim, ds, alpha, is406 ? 53720u : 53680u);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, is406 ? 53734u : 53694u) == 0)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
        else
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x, proj->velocity.y);
        if (rc != TR_TICK_OK)
            return rc;
        m = 1.0f + (float)tr_rng_next_range(&sim->main_rand, -100, 101, 53702u) * 0.01f;
        rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
        if (rc == TR_TICK_OK) {
            float vx = 0.0f, vy = 0.0f;
            float ax = (float)tr_rng_next_range(&sim->main_rand, -50, 51, 53703u) * 0.015f;
            float ay = (float)tr_rng_next_range(&sim->main_rand, -50, 51, 53704u) * 0.015f;

            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx + ax, vy + ay);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
