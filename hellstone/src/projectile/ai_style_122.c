/* Exact port of Projectile.VanillaAI aiStyle 122 for the Phantasm arrow 631.
 * Oracle: Projectile.cs 27145-27188 inline body; Kill visuals at
 * Projectile.cs 52265-52276. Type 629 (Shadowflame Bow tracker) stays
 * fail-closed. Sound and lighting are presentation.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style122_supported_type(int32_t type)
{
    return type == 631;
}

int tr_projectile_ai_style_122(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num950;
    const tr_tick_npc_t *npc = NULL;
    int flag61;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 122 has no sim");
    if (!tr_projectile_style122_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 122 type=%d Projectile.cs 27145",
                                (int)proj->type);
    num950 = (int32_t)proj->ai[0];
    if (num950 != -1 && (num950 < 0 || num950 >= 200))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "aiStyle 122 target %d Projectile.cs 27146", (int)num950);
    if (num950 != -1)
        npc = &sim->npcs[num950];
    flag61 = num950 == -1 || !npc->active;
    if (flag61 && proj->ai[0] != -1.0f) {
        proj->ai[0] = -1.0f;
        proj->net_update = 1;
    }
    if (!flag61) {
        int32_t px = (int32_t)proj->position.x, py = (int32_t)proj->position.y;
        int32_t nx = (int32_t)npc->position.x, ny = (int32_t)npc->position.y;

        if (px < nx + npc->width && nx < px + proj->width && py < ny + npc->height
            && ny < py + proj->height) {
            /* Projectile.cs 27163-27170: Kill, then localAI[1] = 1 and Damage. */
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            proj->local_ai[1] = 1.0f;
            return tr_projectile_damage(sim, proj);
        }
    }
    if (proj->ai[1] > 0.0f) {
        proj->ai[1] -= 1.0f;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        return TR_TICK_OK;
    }
    if (flag61) {
        if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->tile_collide = 1;
        proj->alpha += 10;
        if (proj->alpha > 255) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        float vx = npc->position.x + (float)(npc->width / 2)
            - (proj->position.x + (float)(proj->width / 2));
        float vy = npc->position.y + (float)(npc->height / 2)
            - (proj->position.y + (float)(proj->height / 2));
        /* Vector2.Normalize. FNA Vector2.cs 712. */
        float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));

        proj->velocity.x = vx * inv * 12.0f;
        proj->velocity.y = vy * inv * 12.0f;
        proj->alpha -= 15;
        if (proj->alpha < 0)
            proj->alpha = 0;
    }
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        - 1.57079637f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_122_kill(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 52265-52276. */
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int32_t n = tr_rng_next_range(&sim->main_rand, 5, 10, 52266u), k;

    for (k = 0; k < n; k++) {
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f;
        int rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 229, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.6f, 1.6f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK) {
            px -= 1.0f * 4.0f;
            py -= 1.0f * 4.0f;
            /* Vector2.Lerp. FNA Vector2.cs 640. */
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (cx - px) * 0.5f,
                                      py + (cy - py) * 0.5f);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
