/* Exact port of Projectile.VanillaAI aiStyle 96 (ProjAIStyleID.IchorSplash).
 * Oracle: Projectile.cs 25256-25280 inline body, OnTileCollide 14692-14699.
 * Census ai_styles.json projectile style=96 type 524 (Ichor Splash).
 *
 * Supported type: 524. Unknown types fail closed. Dust.NewDust is real.
 * Tile bounce and timeLeft Kill live in the Update shell.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

int tr_projectile_style96_supported_type(int32_t type)
{
    return type == 524;
}

static int style96_dust_write(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int num821)
{
    /* Projectile.cs 25263-25276. position += velocity/2 uses the projectile
     * velocity. */
    float cx;
    float cy;
    float px = 0.0f;
    float py = 0.0f;
    float num823;
    int32_t ds = 6000;
    int rc;

    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                         170, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
    if (rc != TR_TICK_OK)
        return rc;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    rc = tr_npc_dust_set_vec2(sim, ds, "position", (px + cx) / 2.0f, (py + cy) / 2.0f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
    if (rc == TR_TICK_OK && num821 == 1)
        rc = tr_npc_dust_add_position(sim, ds, proj->velocity.x / 2.0f, proj->velocity.y / 2.0f);
    num823 = (800.0f - proj->ai[0]) / 800.0f;
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_mul(sim, ds, num823 + 0.1f);
    return rc;
}

int tr_projectile_ai_style_096_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 96 OnTileCollide has no sim");
    if (!tr_projectile_style96_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 96 type=%d Projectile.cs 14692",
                                (int)proj->type);
    }

    /* Projectile.cs 14692-14699. 0f - v, not unary minus: +0 stays +0. */
    proj->ai[0] += 100.0f;
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    if (proj->velocity.y != last.y)
        proj->velocity.y = 0.0f - last.y;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_096(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num821;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 96 has no sim");
    if (!tr_projectile_style96_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 96 type=%d Projectile.cs 25256",
                                (int)proj->type);
    }

    /* Projectile.cs 25257-25279. Kill does not return; dust still runs. */
    proj->ai[0] += 0.6f;
    if (proj->ai[0] > 500.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (num821 = 0; num821 < 2; num821++) {
        if (tr_rng_next_max(&sim->main_rand, 3, 25262u) != 0) {
            rc = style96_dust_write(sim, proj, num821);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    proj->velocity.y += 0.008f;
    return TR_TICK_OK;
}
