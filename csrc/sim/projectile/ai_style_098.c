/* Exact port of Projectile.VanillaAI aiStyle 98 (tablet sparks).
 * Oracle: Projectile.cs 25360-25378. Type 526, the Mysterious Tablet's
 * spark (critters lane). Other types fail closed. No Kill visual body.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style098_supported_type(int32_t type)
{
    return type == 526;
}

int tr_projectile_ai_style_098(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float cx, cy, vx, vy, inv;
    int k, rc;

    if (!tr_projectile_style098_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_098 type=%d Projectile.cs 25360",
                                (int)proj->type);
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    vx = proj->ai[0] - cx;
    vy = proj->ai[1] - cy;
    if ((float)sqrt((double)(vx * vx + vy * vy))
        < (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                               + proj->velocity.y * proj->velocity.y)))
        return tr_projectile_kill(sim, proj);
    inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
    vx = vx * inv * 15.0f;
    vy = vy * inv * 15.0f;
    /* Vector2.Lerp(velocity, value12, 0.1f). */
    proj->velocity.x = proj->velocity.x + (vx - proj->velocity.x) * 0.1f;
    proj->velocity.y = proj->velocity.y + (vy - proj->velocity.y) * 0.1f;
    for (k = 0; k < 2; k++) {
        int32_t ds = 6000;
        float sc;
        rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 228, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_position(sim, ds, 4.0f, 4.0f);
        if (rc != TR_TICK_OK)
            return rc;
        sc = (float)tr_rng_next_double(&sim->main_rand, 25376u) * 1.0f;
        rc = tr_npc_dust_scale_plus(sim, ds, sc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
